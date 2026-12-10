#include "../src/refresh_window.h"
#include <cassert>
#include <stdio.h>
static void rect(const RefreshWindow& r,int x,int y,int w,int h) {
  assert(!r.empty() && r.x==x && r.y==y && r.width()==w && r.height()==h);
}
int main() {
  DisplayFrame a;
  assert(parseTime("2026-12-09 18:42:00",a.time));
  a.rtcOK=true; a.bars=3;
  strcpy(a.temp,"24.6"); strcpy(a.humid,"48.0");
  auto b=a;
  assert(changes(a,b).empty());
  b.time.minute=43;
  rect(changes(a,b),154,16,38,64);
  b.time.minute=50;
  rect(changes(a,b),112,16,80,64);
  strcpy(b.humid,"48.1");
  rect(changes(a,b),112,16,175,88);
  b=a; b.bars=4;
  rect(changes(a,b),168,96,25,24);
  b=a; strcpy(b.temp,"-45.0");
  rect(changes(a,b),210,24,77,32);
  b=a; b.rtcOK=false;
  rect(changes(a,b),12,16,181,104);
  b=a; assert(parseTime("2026-12-10 00:00:00",b.time));
  rect(changes(a,b),13,16,179,104);
}
