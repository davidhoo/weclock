#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <Wire.h>
#include <EEPROM.h>
#include <GxEPD2_BW.h>
#include "clock_core.h"
#include "clock_calibration.h"
#include "refresh_window.h"
#include "display_glyphs.h"
#include "c5_glyphs.h"

namespace {
constexpr uint8_t RTC=0x51, SENSOR=0x44;
constexpr uint8_t PARTIAL_LIMIT=29;
constexpr uint32_t MAGIC=0x57434c32, ANCHOR_MAGIC=0x43414c31, RTC_COOKIE_WORD=72;
// Opt-in bench test only: this assembled board did not wake reliably over INT/RST.
#ifndef WECLOCK_RTC_DEEP_SLEEP
#define WECLOCK_RTC_DEEP_SLEEP 0
#endif
constexpr bool EXTERNAL_RTC_SLEEP=WECLOCK_RTC_DEEP_SLEEP!=0;
constexpr uint32_t INVALID_REDRAW_MS=60000, SERIAL_HOLD_MS=15000;
ClockAnchor anchor{};
bool displayReady=false, resumed=false, maintenance=false;
uint32_t nextPoll=0, serialUntil=0, shownBeforeSleep=0;
uint32_t lastSerialChar=0;
bool shownBeforeSleepValid=false;
struct SavedAnchor { uint32_t magic; uint32_t check; ClockAnchor clocks; };
struct SleepCookie { uint32_t magic; uint32_t minute; uint32_t check; };
uint32_t anchorCheck(const ClockAnchor& a) {
  const uint64_t x=a.rawMs,y=a.civilMs;
  return ANCHOR_MAGIC ^ uint32_t(x) ^ uint32_t(x>>32) ^ uint32_t(y) ^ uint32_t(y>>32);
}
GxEPD2_BW<GxEPD2_290_GDEY029T94, GxEPD2_290_GDEY029T94::HEIGHT>
  screen(GxEPD2_290_GDEY029T94(D8,D2,D0,D1));
uint8_t partials=0;
DisplayFrame lastFrame;
bool rendered=false, previousValid=false, forceDraw=true;
uint32_t previousMinute=0, lastUpdate=0;
char serialLine[40]; size_t serialLen=0;
bool discardLine=false;

bool writeBytes(uint8_t addr, uint8_t reg, const uint8_t* data, size_t len) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (len) Wire.write(data,len);
  return Wire.endTransmission()==0;
}
bool readBytes(uint8_t addr, uint8_t* dst, uint8_t len) {
  if (Wire.requestFrom(addr,len)!=len) {
    while (Wire.available()) Wire.read();
    return false;
  }
  for (uint8_t i=0;i<len;i++) dst[i]=Wire.read();
  return true;
}
bool rtcRegister(uint8_t reg,uint8_t& value) {
  Wire.beginTransmission(RTC);
  Wire.write(reg);
  return Wire.endTransmission(false)==0 && readBytes(RTC,&value,1);
}
bool rtcWrite(uint8_t reg,uint8_t value) { return writeBytes(RTC,reg,&value,1); }
void loadAnchor() {
  // USB observations at Beijing 14:44:22.548: the raw RTC led by ~14.791 s.
  const int64_t civil=clockMs({2026,12,10,14,44,22})+548;
  anchor={civil+14791,civil};
  EEPROM.begin(sizeof(SavedAnchor));
  SavedAnchor record{};
  EEPROM.get(0,record);
  if(record.magic==ANCHOR_MAGIC && record.check==anchorCheck(record.clocks)
     && record.clocks.rawMs>=0 && record.clocks.rawMs<CENTURY_MS
     && record.clocks.civilMs>=0 && record.clocks.civilMs<CENTURY_MS) anchor=record.clocks;
}
bool saveAnchor(const ClockTime& raw,const ClockTime& reference) {
  anchor={clockMs(raw),clockMs(reference)};
  const SavedAnchor record{ANCHOR_MAGIC,anchorCheck(anchor),anchor};
  EEPROM.put(0,record);
  return EEPROM.commit();
}
bool readClock(ClockTime& t) {
  uint8_t raw[7];
  Wire.beginTransmission(RTC); Wire.write(uint8_t(0x02));
  if (Wire.endTransmission(false)!=0 || !readBytes(RTC,raw,7)) return false;
  if (raw[0]&0x80 || raw[5]&0x80) return false;
  const int s=decodeBCD(raw[0]&0x7f), m=decodeBCD(raw[1]&0x7f), h=decodeBCD(raw[2]&0x3f);
  const int d=decodeBCD(raw[3]&0x3f), mon=decodeBCD(raw[5]&0x1f), y=decodeBCD(raw[6]);
  if (s<0 || m<0 || h<0 || d<0 || mon<0 || y<0) return false;
  t={uint16_t(2000+y),uint8_t(mon),uint8_t(d),uint8_t(h),uint8_t(m),uint8_t(s)};
  return valid(t);
}
bool wakeClockWithoutAlarm() {
  const uint8_t noTimer=0, noIRQ=0, run=0;
  const bool stopped=writeBytes(RTC,0x0e,&noTimer,1);
  const bool cleared=writeBytes(RTC,0x01,&noIRQ,1);
  const bool running=writeBytes(RTC,0x00,&run,1);
  return stopped && cleared && running;
}
bool armWakeTimer(uint8_t seconds) {
  if(seconds<3 || seconds>64) return false;
  uint8_t control=0, status=0, count=0;
  // Clear stale interrupt, enable 1 Hz, load the count, then enable pulse IRQ.
  return rtcWrite(0x0e,0x02) && rtcWrite(0x01,0x10) &&
    rtcWrite(0x0e,0x82) && rtcWrite(0x0f,seconds) && rtcWrite(0x01,0x11) &&
    rtcRegister(0x0e,control) && rtcRegister(0x01,status) && rtcRegister(0x0f,count) &&
    (control&0x83)==0x82 && (status&0x1f)==0x11 && count<=seconds && count>=seconds-1;
}
void recoverSleepState() {
  uint8_t status=0;
  SleepCookie cookie{};
  const bool read=rtcRegister(0x01,status);
  resumed=read && (status&0x15)==0x15 &&
    ESP.rtcUserMemoryRead(RTC_COOKIE_WORD,reinterpret_cast<uint32_t*>(&cookie),sizeof(cookie)) &&
    cookie.magic==MAGIC && cookie.check==(cookie.magic ^ cookie.minute ^ 0x7a92c10eUL);
  if(resumed) { shownBeforeSleepValid=true; shownBeforeSleep=cookie.minute; }
}
bool rememberFrame(uint32_t minute) {
  SleepCookie cookie{MAGIC,minute,MAGIC ^ minute ^ 0x7a92c10eUL};
  return ESP.rtcUserMemoryWrite(RTC_COOKIE_WORD,reinterpret_cast<uint32_t*>(&cookie),sizeof(cookie));
}
void initDisplayIfNeeded() {
  if(displayReady) return;
  // Full draws write both buffers, so disable the driver's extra blanking refresh.
  screen.init(74880,false);
  screen.setRotation(1);
  Wire.begin(2,12); // SPI initialization temporarily claims GPIO12 as MISO.
  Wire.setClock(100000);
  displayReady=true;
}
bool setClock(const ClockTime& t) {
  uint8_t fields[]={encodeBCD(t.second), encodeBCD(t.minute), encodeBCD(t.hour),
    encodeBCD(t.day),weekday(t),encodeBCD(t.month),encodeBCD(t.year-2000)};
  const bool written=writeBytes(RTC,0x02,fields,sizeof(fields));
  const bool running=wakeClockWithoutAlarm();
  return written && running;
}
bool readSensor(float& temperature, float& humidity) {
  uint8_t raw[6];
  if (!writeBytes(SENSOR,0xfd,nullptr,0)) return false;
  delay(12);
  if (!readBytes(SENSOR,raw,6) || shtCRC(raw)!=raw[2] || shtCRC(raw+3)!=raw[5]) return false;
  uint16_t tr=(uint16_t(raw[0])<<8)|raw[1], hr=(uint16_t(raw[3])<<8)|raw[4];
  temperature=-45.0f+175.0f*tr/65535.0f;
  humidity=constrain(-6.0f+125.0f*hr/65535.0f,0.0f,100.0f);
  return true;
}
int sampleBattery() {
  uint16_t samples[7];
  for (uint8_t i=0;i<7;i++) {
    uint16_t x=analogRead(A0); int j=i;
    while (j>0 && samples[j-1]>x) { samples[j]=samples[j-1]; j--; }
    samples[j]=x;
    delay(6);
  }
  return batteryBars(samples[3]);
}
void dateText(int x, int y,const char* s) {
  for (;*s;s++,x+=9) {
    const int n=*s=='/' ? 11 : (*s=='-' ? 10 : *s-'0');
    if (n>=0 && n<=11) screen.drawBitmap(x,y,dateGlyph[n],9,14,GxEPD_BLACK);
  }
}
void drawClock(const ClockTime& t,bool ok) {
  const int x[]={13,55,112,154};
  if (ok) {
    unsigned digits[]={unsigned(t.hour/10),unsigned(t.hour%10),unsigned(t.minute/10),unsigned(t.minute%10)};
    for (int j=0;j<4;j++) screen.drawBitmap(x[j],22,clockGlyph[digits[j]],38,56,GxEPD_BLACK);
  } else {
    for (auto left:x) screen.fillRoundRect(left+4,46,28,7,3,GxEPD_BLACK);
  }
  screen.drawBitmap(100,38,clockColon,6,26,GxEPD_BLACK);
}
void drawBattery(int n) {
  // Use one anchor so every part of the icon moves together.
  constexpr int top=102; // Center visually on the date and weekday ink.
  screen.drawRect(168,top,23,11,GxEPD_BLACK);
  screen.fillRect(191,top+3,2,5,GxEPD_BLACK);
  if (n<0) {
    screen.drawLine(172,top+8,185,top+2,GxEPD_BLACK);
  } else for (int i=0;i<n;i++) screen.fillRect(170+5*i,top+2,4,7,GxEPD_BLACK);
}
int valueGlyph(char c) {
  if (c=='-') return 11;
  if (c=='.') return 10;
  return (c>='0' && c<='9') ? c-'0' : -1;
}
int valueWidth(const char* s, const uint8_t* widths) {
  int width=0;
  for (;*s;s++) {
    const int n=valueGlyph(*s);
    if (n>=0) width+=pgm_read_byte(widths+n);
  }
  return width;
}
void drawValue(const char* value,int baseline,bool celsius,bool hasReading) {
  constexpr int numericRight=267;
  const int bigWidth=valueWidth(value,c5BigWidths);
  const bool large=bigWidth<=54;
  const auto widths=large?c5BigWidths:c5SmallWidths;
  int x=numericRight-(large?bigWidth:valueWidth(value,widths));
  for (const char* cur=value;*cur;cur++) {
    const int n=valueGlyph(*cur);
    if (n<0) continue;
    const auto glyph=large?c5BigGlyphs[n]:c5SmallGlyphs[n];
    screen.drawBitmap(x,baseline-(large?22:17),glyph,16,large?24:19,GxEPD_BLACK);
    x+=pgm_read_byte(widths+n);
  }
  if (hasReading)
    screen.drawBitmap(271,baseline-13,celsius?c5Celsius:c5Percent,16,15,GxEPD_BLACK);
}
void refresh(const ClockTime& t, bool ok, bool goodSensor, float c, float rh, int bars) {
  const bool full=!rendered || partials>=PARTIAL_LIMIT;
  DisplayFrame current;
  current.time=t; current.rtcOK=ok; current.bars=bars;
  char date[16];
  auto& temp=current.temp;
  auto& humid=current.humid;
  if (ok) snprintf(date,sizeof(date),"%04u/%02u/%02u",unsigned(t.year),unsigned(t.month),unsigned(t.day));
  else strlcpy(date,"----------",sizeof(date));
  if (goodSensor) {
    snprintf(temp,sizeof(temp),"%.1f",double(c));
    snprintf(humid,sizeof(humid),"%.1f",double(rh));
  } else {
    strlcpy(temp,"--",sizeof(temp)); strlcpy(humid,"--",sizeof(humid));
  }
  const auto dirty=changes(lastFrame,current);
  if (!full && dirty.empty()) return;
  initDisplayIfNeeded();
  if (full) screen.setFullWindow();
  else screen.setPartialWindow(dirty.x,dirty.y,dirty.width(),dirty.height());
  const uint32_t started=millis();
  screen.firstPage();
  do {
    screen.fillScreen(GxEPD_WHITE);
    drawClock(t,ok);
    screen.drawFastHLine(13,93,180,GxEPD_BLACK);
    screen.drawFastVLine(207,13,102,GxEPD_BLACK);
    screen.drawFastHLine(219,63,65,GxEPD_BLACK);
    if (ok) dateText(13,103,date);
    else {
      screen.setFont(nullptr); screen.setTextWrap(false);
      screen.setTextSize(1); screen.setTextColor(GxEPD_BLACK);
      screen.setCursor(13,105); screen.print(F("RTC INVALID / SET VIA USB"));
    }
    if (ok) {
      screen.drawBitmap(108,101,weekdayGlyph[0],16,16,GxEPD_BLACK);
      screen.drawBitmap(123,101,weekdayGlyph[1],16,16,GxEPD_BLACK);
      screen.drawBitmap(138,101,weekdayGlyph[2+weekday(t)],16,16,GxEPD_BLACK);
    }
    drawBattery(bars);
    drawValue(temp,49,true,goodSensor);
    drawValue(humid,96,false,goodSensor);
  } while (screen.nextPage());
  screen.powerOff();
  lastFrame=current;
  partials=full ? 0 : partials+1;
  Serial.printf_P(PSTR("EPD %s x=%d y=%d w=%d h=%d ms=%lu\n"),
    full ? "full" : "partial", full ? 0 : dirty.x, full ? 0 : dirty.y,
    full ? 296 : dirty.width(), full ? 128 : dirty.height(), (unsigned long)(millis()-started));
}
void handleLine(const char* line) {
  ClockTime t{};
  serialUntil=millis()+SERIAL_HOLD_MS;
  if (!strcmp(line,"awake")) {
    maintenance=true; Serial.println(F("OK awake; send sleep to resume"));
  } else if (!strcmp(line,"sleep")) {
    maintenance=false; serialUntil=millis(); nextPoll=millis();
    Serial.println(F("OK automatic sleep"));
  } else if (!strncmp(line,"set ",4)) {
    if (!parseTime(line+4,t)) Serial.println(F("ERR use: set YYYY-MM-DD HH:MM:SS (2000-2099)"));
    else if (!setClock(t)) Serial.println(F("ERR RTC write failed"));
    else {
      ClockTime actual{};
      if (readClock(actual) && clockMs(actual)>=clockMs(t) &&
          clockMs(actual)-clockMs(t)<=1000) {
        const bool saved=saveAnchor(t,t);
        Serial.println(saved ? F("OK RTC set and anchor saved") : F("ERR RTC set; anchor not persisted"));
        forceDraw=true; shownBeforeSleepValid=false; nextPoll=millis();
      } else Serial.println(F("ERR RTC readback failed"));
    }
  } else if (!strcmp(line,"show") || !strcmp(line,"time")) {
    const bool raw=!strcmp(line,"show");
    bool ok=readClock(t);
    if(ok && !raw) ok=civilFromMs(correctedMs(clockMs(t),anchor),t);
    if (ok) Serial.printf("%04u-%02u-%02u %02u:%02u:%02u\n",
      unsigned(t.year),unsigned(t.month),unsigned(t.day),unsigned(t.hour),unsigned(t.minute),unsigned(t.second));
    else Serial.println(F("RTC invalid or unreachable; set time over USB"));
  } else if (*line) Serial.println(F("Commands: show (raw) | time | awake | sleep | set YYYY-MM-DD HH:MM:SS"));
}
void pollSerial() {
  for (unsigned i=0;i<64 && Serial.available();i++) {
    char c=Serial.read();
    lastSerialChar=millis();
    if (c=='\n' || c=='\r') {
      if (discardLine) Serial.println(F("ERR command too long"));
      else if (serialLen) { serialLine[serialLen]=0; handleLine(serialLine); }
      discardLine=false; serialLen=0;
    } else if (!discardLine) {
      if (serialLen+1>=sizeof(serialLine)) discardLine=true;
      else serialLine[serialLen++]=c;
    }
  }
}
}
void setup() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);
  if(!EXTERNAL_RTC_SLEEP) WiFi.forceSleepBegin();
  delay(1);
  Serial.begin(74880);
  Wire.begin(2,12);
  Wire.setClock(100000);
  recoverSleepState();
  if (!wakeClockWithoutAlarm()) Serial.println(F("WARN RTC initialization not acknowledged"));
  loadAnchor();
  nextPoll=millis();
  serialUntil=millis()+(resumed?0:2500);
  Serial.printf("WeClock ready: ppm=%ld wake=%s mode=%s\n",long(RTC_FAST_PPM),resumed?"RTC":"boot",EXTERNAL_RTC_SLEEP?"RTC-deep":"adaptive");
}
void loop() {
  pollSerial();
  const uint32_t now=millis();
  if(!forceDraw && int32_t(now-nextPoll)<0) { delay(10); return; }
  nextPoll=now+1000;
  ClockTime raw{},t{};
  const bool gotRaw=readClock(raw);
  const bool ok=gotRaw && civilFromMs(correctedMs(clockMs(raw),anchor),t);
  const uint32_t minute=ok ? minuteKey(t) : 0;
  const bool alreadyShown=ok && shownBeforeSleepValid && shownBeforeSleep==minute;
  if ((!rendered && !alreadyShown) || (rendered && (forceDraw || ok!=previousValid ||
      (ok && minute!=previousMinute) || (!ok && now-lastUpdate>=INVALID_REDRAW_MS)))) {
    float c=0,h=0;
    const bool sensor=readSensor(c,h);
    const int bars=sampleBattery();
    refresh(t,ok,sensor,c,h,bars);
    previousValid=ok; previousMinute=minute; lastUpdate=now;
    rendered=true;
    if(ok) { shownBeforeSleepValid=true; shownBeforeSleep=minute; }
    else shownBeforeSleepValid=false;
  }
  forceDraw=false;
  // Let USB commands queued while the display was busy run before sleeping.
  pollSerial();
  if(forceDraw || !ok || maintenance || int32_t(millis()-serialUntil)<0 || serialLen || discardLine) {
    // Timeout incomplete input instead of keeping display or RTC permanently awake.
    if (uint32_t(millis()-lastSerialChar)>1000 && (serialLen || discardLine)) {
      serialLen=0; discardLine=false;
    }
    return;
  }
  ClockTime after{},current{};
  if(!readClock(after) || !civilFromMs(correctedMs(clockMs(after),anchor),current)) return;
  if(minuteKey(current)!=minute) { nextPoll=millis(); return; }
  const uint8_t seconds=secondsUntilRawMinute(clockMs(after),anchor);
  if(seconds<3) { nextPoll=millis()+160; return; } // no reset loop right at the boundary
  if(!EXTERNAL_RTC_SLEEP) {
    // Stay available over USB, but do not touch I2C again until close to the boundary.
    nextPoll=millis()+1000UL*(seconds-2);
    return;
  }
  if(!rememberFrame(minute) || !armWakeTimer(seconds)) {
    (void)wakeClockWithoutAlarm();
    Serial.println(F("WARN RTC wake timer not verified; staying awake"));
    nextPoll=millis()+2000;
    return;
  }
  Serial.printf("RTC sleep %u s after %02u:%02u:%02u\n",unsigned(seconds),
                unsigned(current.hour),unsigned(current.minute),unsigned(current.second));
  Serial.flush();
  delay(100);
  ESP.deepSleep(0);
  delay(100);
}
