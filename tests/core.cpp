#include "../src/clock_core.h"
#include <cassert>
int main() {
  ClockTime t{};
  assert(parseTime("2026-12-09 08:47:00",t) && weekday(t)==3);
  auto a=minuteKey(t);
  assert(parseTime("2026-12-09 08:47:59",t) && minuteKey(t)==a);
  assert(parseTime("2026-12-09 08:48:00",t) && minuteKey(t)==a+1);
  assert(parseTime("2026-12-31 23:59:59",t)); a=minuteKey(t);
  assert(parseTime("2027-01-01 00:00:00",t) && weekday(t)==5 && minuteKey(t)==a+1);
  assert(parseTime("2024-02-29 23:59:00",t) && weekday(t)==4);
  assert(parseTime("2024-03-01 00:00:00",t) && weekday(t)==5);
  assert(!parseTime("2025-02-29 08:47:00",t));
  assert(!parseTime("2026-04-31 08:47:00",t));
  assert(!parseTime("2026-00-01 08:47:00",t));
  assert(!parseTime("2026-12-01 24:00:00",t));
  assert(!parseTime("2026-12-01 08:00:60",t));
  assert(!parseTime("2026-12-01 08:00:00x",t));
  assert(!parseTime("1999-12-31 23:59:59",t));
  assert(decodeBCD(0x59)==59 && decodeBCD(0x3f)==-1 && encodeBCD(59)==0x59);
  const uint8_t data[]={0xbe,0xef};
  assert(shtCRC(data)==0x92);
  assert(batteryBars(0)==-1 && batteryBars(1023)==-1 && batteryBars(760)==0);
  assert(batteryBars(860)==1 && batteryBars(905)==2 && batteryBars(949)==3 && batteryBars(1000)==4);
}
