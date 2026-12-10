#include "../src/clock_calibration.h"
#include <cassert>
int main() {
  ClockTime out{};
  assert(clockMs({2000,1,1,0,0,0})==0);
  assert(clockMs({2000,3,1,0,0,0})==60LL*86400000);
  assert(civilFromMs(CENTURY_MS-1,out) && out.year==2099 && out.month==12 && out.day==31 && out.second==59);
  assert(!civilFromMs(CENTURY_MS,out) && !civilFromMs(-1,out));
  const int64_t ref=clockMs({2026,12,10,14,44,22})+548;
  const ClockAnchor a{ref+14791,ref};
  assert(correctedMs(a.rawMs,a)==ref);
  assert(correctedMs(a.rawMs+86400000,a)==ref+86383500 || correctedMs(a.rawMs+86400000,a)==ref+86383500+1);
  assert(civilFromMs(nextRawMinuteMs(ref,a)-14791,out));
  for (int64_t day=0;day<30;day++) {
    for (int64_t i=0;i<180;i++) {
      int64_t raw=clockMs({2026,12,10,14,44,0})+day*86400000+i*1000;
      auto shown=correctedMs(raw,a), next=nextRawMinuteMs(shown,a);
      auto wait=secondsUntilRawMinute(raw,a);
      assert(wait>=1 && wait<=61 && next>raw);
      assert(correctedMs(raw+1000LL*wait,a)/60000>shown/60000);
    }
  }
}
