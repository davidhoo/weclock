#pragma once
#include <stdint.h>
#include <string.h>

struct ClockTime { uint16_t year; uint8_t month, day, hour, minute, second; };

inline bool leap(uint16_t y) { return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0); }
inline bool valid(const ClockTime& t) {
  static const uint8_t days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
  if (t.year < 2000 || t.year > 2099 || t.month < 1 || t.month > 12) return false;
  return t.day >= 1 && t.day <= days[t.month-1] + (t.month == 2 && leap(t.year))
    && t.hour < 24 && t.minute < 60 && t.second < 60;
}
inline uint8_t weekday(const ClockTime& t) {
  static const uint8_t offsets[] = {0,3,2,5,0,3,5,1,4,6,2,4};
  unsigned y = t.year - (t.month < 3);
  return (y + y/4 - y/100 + y/400 + offsets[t.month-1] + t.day) % 7;
}
inline uint32_t minuteKey(const ClockTime& t) {
  return (((((uint32_t(t.year) - 2000) * 12 + t.month - 1) * 31 + t.day - 1)
    * 24 + t.hour) * 60 + t.minute);
}
inline int numberAt(const char* s, unsigned n) {
  int v=0;
  while (n--) { if (*s<'0' || *s>'9') return -1; v=v*10+(*s++-'0'); }
  return v;
}
inline bool parseTime(const char* s, ClockTime& t) {
  if (strlen(s)!=19 || s[4]!='-' || s[7]!='-' || s[10]!=' ' || s[13]!=':' || s[16]!=':') return false;
  int y=numberAt(s,4), m=numberAt(s+5,2), d=numberAt(s+8,2);
  int h=numberAt(s+11,2), mi=numberAt(s+14,2), sec=numberAt(s+17,2);
  if (y<0 || m<0 || d<0 || h<0 || mi<0 || sec<0) return false;
  const ClockTime candidate{uint16_t(y),uint8_t(m),uint8_t(d),uint8_t(h),uint8_t(mi),uint8_t(sec)};
  if (!valid(candidate)) return false;
  t=candidate;
  return true;
}
inline int decodeBCD(uint8_t b) {
  if ((b >> 4) > 9 || (b & 15) > 9) return -1;
  return (b >> 4) * 10 + (b & 15);
}
inline uint8_t encodeBCD(uint8_t x) { return (x/10)*16 + x%10; }
inline uint8_t shtCRC(const uint8_t* data) {
  uint8_t crc=0xff;
  for (int i=0;i<2;i++) {
    crc^=data[i];
    for (int j=0;j<8;j++) crc=(crc&0x80) ? (crc<<1)^0x31 : crc<<1;
  }
  return crc;
}
inline int batteryBars(uint16_t adc) {
  if (adc < 512 || adc >= 1023) return -1;
  const uint16_t millivolts=(uint32_t(adc)*4167+500)/1000;
  if (millivolts < 3300) return 0;
  if (millivolts < 3600) return 1;
  if (millivolts < 3780) return 2;
  if (millivolts < 4000) return 3;
  return 4;
}
