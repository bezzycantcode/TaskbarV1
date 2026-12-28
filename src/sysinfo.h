#pragma once
// What the system tiles show. One background thread measures, and only the things that something on the screen asked for in the last few seconds.
#include "tiles.h"
namespace sys {
  enum Need{ CPU=1,PROC=2,DRIVES=4,NET=8,MIC=16,BIN=32,QUICK=64 };
  void need(int what);                       // "this is on the screen now"; call it every second or so
  struct Proc{ wstring key,path,name; float cpu=0; unsigned long long mem=0; bool end=false; }; // one app, all its processes together
  struct Drive{ wstring root,name; unsigned long long free=0,total=0; bool sys=false,remote=false; };
  struct Snap{ // never changes once handed out
    int cpu=0,ram=0,cores=1; unsigned long long memUsed=0,memAll=0; vector<float> cpus,rams; unsigned ver=0; // the last minute, newest last
    vector<Proc> byCpu,byMem; bool procs=false; vector<Drive> drives;
    float down=0,up=0; vector<float> downs,ups; unsigned long long gotDown=0,gotUp=0; wstring since,ip,adapter,device; bool net=false; // bytes a second; bytes since the time in "since"
    bool mic=false,muted=false; long long binItems=-1,binBytes=0; bool wifi=false,wifiOn=false,bt=false,btOn=false,dark=false; };
  typedef std::shared_ptr<const Snap> SnapP; SnapP get();
  struct Clean{ enum{ IDLE,LOOKING,READY,CLEANING,DONE } st=IDLE; unsigned long long bytes=0; int files=0; bool odd=false; }; Clean clean(); void cleanLook(); void cleanGo(); void cleanReset();
  void endApp(const wstring& key,const wstring& name); wstring word(); void say(const wstring&); // word = what the last job had to say, for a few seconds
  void emptyBin(); void openBin(); void setMic(bool mute); void setDark(bool); void setWifi(bool); void setBt(bool); bool awake(); void setAwake(bool);
  void doPower(int what);                    // 0 lock, 1 sleep, 2 restart, 3 shut down, 4 sign out
  wstring size(unsigned long long b); wstring speed(float b); wstring percent(float p); wstring upFor();
  void curve(RectF r,const vector<float>& v,float top,Col c,bool area=true); // like tl::spark, but drawn piece by piece: the pointed corners of one long line shoot out sideways where it turns sharply
  enum Sym{ CHIP,MEM,DISK,WIFI,BT,MOON,MICRO,CUP,POWER,TRASH,LOCK,RESTART,LEAVE,DOWN,UP,MORE,PULSE }; void sym(Sym s,float x,float y,float z,Col c,bool off=false,float w=0); // tiles_sys.cpp; z = size, off = crossed out
}
