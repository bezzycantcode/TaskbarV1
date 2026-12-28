// The focus timer and the world clocks: what they know. The tiles are in tiles_time.cpp, their windows in panels_time.inl.
#pragma once
#include "tiles.h"
namespace focus {
  struct State{ bool on=false,brk=false,fresh=true,flash=false,done=false; int round=1; double left=0,len=1; }; // seconds; fresh = this phase has not begun; flash = a phase has just ended; done = all rounds are finished
  State get(); void toggle(); void skip(); void reset(); bool step(); // step moves on when a phase is over; true = something happened
  struct Day{ int date=0,rounds=0,minutes=0; }; vector<Day> week(); // oldest first, today last
  bool quiet(); void setQuiet(bool); Col colour(bool brk); wstring clock(double seconds); wstring endsAt();
}
namespace cities {
  struct City{ wstring name,key; }; struct Known{ const wchar_t *name,*code,*country,*key; };
  vector<City> list(); void set(const vector<City>&); vector<const Known*> find(const wstring& typed,size_t max); wstring code(const City&);
  bool now(const wstring& key,SYSTEMTIME& t); int ahead(const SYSTEMTIME& there); wstring apart(const SYSTEMTIME& there); // minutes ahead of this PC, and in words
  void dial(float x,float y,float r,const SYSTEMTIME& t,Col face,Col hands,Col edge,bool seconds=false);
  inline bool day(const SYSTEMTIME& t){ return t.wHour>=6&&t.wHour<18; } void dial(float x,float y,float r,const SYSTEMTIME& t); // light by day, dark by night
}
wstring shortTime(const SYSTEMTIME& t); // follows the 24-hour setting
