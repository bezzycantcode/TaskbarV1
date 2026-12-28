// The focus timer. It remembers when a phase ends by the clock on the wall, so sleep and restarts do not disturb it.
#include "timekit.h"
#include "extras.h"
namespace focus {
static const long long MIN=60000; static bool loaded=false,on=false,brk=false,quietBreaks=false,weStopped=false,done=false; static int rnd=1; static long long endAt=0,left=-1,seen=0; static ULONGLONG flashTo=0; static std::map<int,Day> days; // left -1 = the whole phase is still to come; seen = when step last ran
static long long now(){ FILETIME f; GetSystemTimeAsFileTime(&f); return (long long)(((ULONGLONG)f.dwHighDateTime<<32|f.dwLowDateTime)/10000); }
static long long len(){ return (brk?cfg.focusBreak:cfg.focusLen)*MIN; }
static SYSTEMTIME local(long long ms){ ULONGLONG u=(ULONGLONG)ms*10000; FILETIME f={(DWORD)u,(DWORD)(u>>32)}; SYSTEMTIME a={},b={}; FileTimeToSystemTime(&f,&a); SystemTimeToTzSpecificLocalTime(0,&a,&b); return b; }
static int dateOf(const SYSTEMTIME& t){ return t.wYear*10000+t.wMonth*100+t.wDay; }
static wstring file(){ return dataDir()+L"\\focus.txt"; }
static void save(){ char b[160]; snprintf(b,160,"now %d %d %d %lld %lld %d %d\r\n",on,brk,rnd,endAt,left,quietBreaks,weStopped); string o=b; int skip=std::max(0,(int)days.size()-400); for(auto&d:days)if(skip--<=0){ snprintf(b,160,"day %d %d %d\r\n",d.second.date,d.second.rounds,d.second.minutes); o+=b; }
  wstring f=file(),t=f+L".tmp"; HANDLE h=CreateFileW(t.c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); if(h==INVALID_HANDLE_VALUE)return; DWORD n=0; bool ok=WriteFile(h,o.data(),(DWORD)o.size(),&n,0)&&n==o.size(); CloseHandle(h); if(ok)MoveFileExW(t.c_str(),f.c_str(),MOVEFILE_REPLACE_EXISTING); }
static void load(){ if(loaded)return; loaded=true; seen=now(); HANDLE h=CreateFileW(file().c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE)return; string t; char b[4096]; DWORD n; while(ReadFile(h,b,sizeof b,&n,0)&&n&&t.size()<1u<<20)t.append(b,n); CloseHandle(h);
  for(size_t p=0;p<t.size();){ size_t e=t.find('\n',p); if(e==string::npos)e=t.size(); string l=t.substr(p,e-p); p=e+1; int o=0,k=0,r=1,q=0,w=0; long long a=0,c=-1; Day d; if(sscanf(l.c_str(),"now %d %d %d %lld %lld %d %d",&o,&k,&r,&a,&c,&q,&w)==7){ on=o; brk=k; rnd=std::max(1,r); endAt=a; left=c; quietBreaks=q; weStopped=w; } else if(sscanf(l.c_str(),"day %d %d %d",&d.date,&d.rounds,&d.minutes)==3)days[d.date]=d; } }
// Pauses what is playing when a break begins and carries on afterwards, but only if it was us who stopped it.
static void music(){ if(brk&&on&&quietBreaks&&!weStopped){ if(media::get().playing){ media::toggle(); weStopped=true; } } else if(!brk&&weStopped){ weStopped=false; auto n=media::get(); if(on&&n.on&&!n.playing)media::toggle(); } }
static void next(bool run,long long from){ bool last=!brk&&rnd>=cfg.focusRounds; done=last; if(last){ rnd=1; run=false; } else { if(brk)rnd++; brk=!brk; } on=run; left=-1; endAt=from+len(); music(); }
State get(){ load(); State s; s.on=on; s.brk=brk; s.round=std::min(rnd,cfg.focusRounds); s.len=len()/1000.0; s.fresh=!on&&left<0; long long l=on?endAt-now():left<0?len():left; if(on)l=std::min(l,len()); s.left=std::max(0LL,l)/1000.0; s.flash=GetTickCount64()<flashTo; s.done=done&&!on; return s; }
void toggle(){ load(); if(on){ left=std::max(1000LL,std::min(len(),endAt-now())); on=false; } else { endAt=now()+(left<0?len():std::min(left,len())); on=true; done=false; } flashTo=0; seen=now(); save(); }
void skip(){ load(); flashTo=0; next(on,now()); done=false; save(); }
void reset(){ load(); on=brk=done=false; rnd=1; left=-1; flashTo=0; music(); save(); }
bool step(){ load(); long long t=now(),was=seen; seen=t; if(!on)return false; if(endAt-t>len()){ endAt=t+len(); save(); return true; } if(t<endAt)return false;
  // Rounds spent asleep or switched off are not counted, and after a long absence the next phase waits for you.
  bool away=t-endAt>10*MIN||endAt-was>MIN,late=t-endAt>MIN; if(!brk&&!away){ SYSTEMTIME e=local(endAt); Day& d=days[dateOf(e)]; d.date=dateOf(e); d.rounds++; d.minutes+=cfg.focusLen; } next(!late,late?t:endAt); flashTo=GetTickCount64()+6000; MessageBeep(MB_ICONASTERISK); save(); return true; }
vector<Day> week(){ load(); vector<Day> v; for(int i=6;i>=0;i--){ SYSTEMTIME t; GetLocalTime(&t); t.wHour=12; FILETIME f; SystemTimeToFileTime(&t,&f); ULONGLONG u=((ULONGLONG)f.dwHighDateTime<<32|f.dwLowDateTime)-i*864000000000ULL; f={(DWORD)u,(DWORD)(u>>32)}; FileTimeToSystemTime(&f,&t); Day d; d.date=dateOf(t); auto k=days.find(d.date); if(k!=days.end())d=k->second; v.push_back(d); } return v; }
bool quiet(){ load(); return quietBreaks; } void setQuiet(bool b){ load(); quietBreaks=b; save(); }
Col colour(bool b){ return b?0xFF30C26B:0xFFFF5B4D; }
wstring clock(double s){ int t=(int)ceil(s); wchar_t b[24]; if(t>=3600)swprintf(b,24,L"%d:%02d:%02d",t/3600,t/60%60,t%60); else swprintf(b,24,L"%02d:%02d",t/60,t%60); return b; }
wstring endsAt(){ load(); return shortTime(local(on?endAt:now()+(left<0?len():left))); }
}
