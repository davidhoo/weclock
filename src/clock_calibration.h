#pragma once
#include "clock_core.h"

// Milliseconds since 2000-01-01, local civil time (WeClock does not apply DST).
constexpr int64_t CLOCK_SCALE=1000000;
constexpr int32_t RTC_FAST_PPM=191;
constexpr int64_t CENTURY_MS=36525LL*86400000LL;

inline int monthDays(unsigned year, unsigned month) {
  static const uint8_t ds[]={31,28,31,30,31,30,31,31,30,31,30,31};
  return ds[month-1] + (month==2 && leap(year));
}
inline int64_t clockMs(const ClockTime& t) {
  uint32_t days=0;
  for(unsigned y=2000;y<t.year;y++) days+=365+leap(y);
  for(unsigned m=1;m<t.month;m++) days+=monthDays(t.year,m);
  days+=t.day-1;
  return (((int64_t(days)*24+t.hour)*60+t.minute)*60+t.second)*1000;
}
inline bool civilFromMs(int64_t ms, ClockTime& t) {
  if(ms<0 || ms>=CENTURY_MS) return false;
  uint32_t sec=ms/1000, days=sec/86400;
  unsigned y=2000,m=1;
  while(days>=unsigned(365+leap(y))) { days-=365+leap(y); ++y; }
  while(days>=unsigned(monthDays(y,m))) { days-=monthDays(y,m); ++m; }
  t={uint16_t(y),uint8_t(m),uint8_t(days+1),uint8_t(sec/3600%24),
     uint8_t(sec/60%60),uint8_t(sec%60)};
  return true;
}
struct ClockAnchor { int64_t rawMs, civilMs; };
inline int64_t correctedMs(int64_t raw, const ClockAnchor& a) {
  return a.civilMs+(raw-a.rawMs)*CLOCK_SCALE/(CLOCK_SCALE+RTC_FAST_PPM);
}
inline int64_t nextRawMinuteMs(int64_t civil, const ClockAnchor& a) {
  const int64_t target=(civil/60000+1)*60000;
  const int64_t n=(target-a.civilMs)*(CLOCK_SCALE+RTC_FAST_PPM);
  return a.rawMs+n/CLOCK_SCALE+(n%CLOCK_SCALE>0);
}
inline uint8_t secondsUntilRawMinute(int64_t raw, const ClockAnchor& a) {
  const auto shown=correctedMs(raw,a);
  if(shown<0 || shown>=CENTURY_MS) return 0;
  const int64_t wait=nextRawMinuteMs(shown,a)-raw;
  return wait>0 && wait<=64000 ? (wait+999)/1000 : 0;
}
