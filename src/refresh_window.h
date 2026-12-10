#pragma once
#include "clock_core.h"

struct DisplayFrame {
  ClockTime time{};
  bool rtcOK=false;
  char temp[16]{}, humid[16]{};
  int bars=-1;
};
struct RefreshWindow {
  int x=296, y=128, right=0, bottom=0; // exclusive ends
  bool empty() const { return x>=right || y>=bottom; }
  int width() const { return right-x; }
  int height() const { return bottom-y; }
  void include(int l,int t,int r,int b) {
    if(l<x) x=l;
    if(t<y) y=t;
    if(r>right) right=r;
    if(b>bottom) bottom=b;
  }
  void alignY() {
    if (!empty()) { y &= ~7; bottom=(bottom+7)&~7; }
  }
};
inline RefreshWindow changes(const DisplayFrame& before,const DisplayFrame& after) {
  RefreshWindow w;
  if (before.rtcOK!=after.rtcOK) {
    w.include(12,20,193,117); // including colon, date, weekday or invalid status
  } else if (after.rtcOK) {
    const auto& a=before.time;
    const auto& b=after.time;
    const int da[]={a.hour/10,a.hour%10,a.minute/10,a.minute%10};
    const int db[]={b.hour/10,b.hour%10,b.minute/10,b.minute%10};
    const int columns[]={13,55,112,154};
    for(int i=0;i<4;i++) if (da[i]!=db[i])
      w.include(columns[i],22,columns[i]+38,78);
    if (a.year!=b.year || a.month!=b.month || a.day!=b.day)
      w.include(13,101,154,117);
  }
  if (strcmp(before.temp,after.temp)) w.include(210,27,287,51);
  if (strcmp(before.humid,after.humid)) w.include(210,74,287,98);
  if (before.bars!=after.bars) w.include(168,102,193,113);
  // Controller addresses bytes across the physical width. Our landscape
  // rotation maps that axis to logical y.
  w.alignY();
  return w;
}
