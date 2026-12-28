// Laptop settings: battery and power.
#include "pc.h"
#include <mutex>
#include <thread>
#include <setupapi.h>
#include <ctime>
namespace pc {
static wstring sys32(){ wchar_t b[MAX_PATH]=L""; GetSystemDirectoryW(b,MAX_PATH); return b; } // full paths, so nothing else can pose as a Windows tool
namespace {
// ---- the battery itself ----
struct Bat{ bool ok=false,have=false,ac=false,chg=false,saver=false; int pct=0,left=-1; unsigned long long design=0,full=0,now=0; int cycles=0,rate=0; int count=0; }; // capacities in mWh, rate in mW, left in minutes
enum Set{ SCREEN,SLEEP,LID,BUTTON,SETS }; struct Pow{ bool ok=false,lid=false,s3=false,s4=false,hiber=false,btn=false; int v[2][SETS]={{-1,-1,-1,-1},{-1,-1,-1,-1}}; int saver=-1,mode=-1; }; // first index: 0 on battery, 1 plugged in; -1 = not readable
struct Pt{ long long t; int pct; bool ac; };
std::mutex mu; Bat bat; Pow pw; vector<Pt> hist; bool histRead=false;
const GUID kBat={0x72631e54,0x78a4,0x11d0,{0xbc,0xf7,0x00,0xaa,0x00,0xb7,0xb3,0x2a}};
const GUID gVideo={0x7516b95f,0xf776,0x4464,{0x8c,0x53,0x06,0x16,0x7f,0x40,0xcc,0x99}},gOff={0x3c0bc021,0xc8a8,0x4e07,{0xa9,0x73,0x6b,0x14,0xcb,0xcb,0x2b,0x7e}},gSleep={0x238c9fa8,0x0aad,0x41ed,{0x83,0xf4,0x97,0xbe,0x24,0x2c,0x8f,0x20}},gStand={0x29f6c1db,0x86da,0x48c5,{0x9f,0xdb,0xf2,0xb6,0x7b,0x1f,0x44,0xda}},
  gButtons={0x4f971e89,0xeebd,0x4455,{0xa8,0xde,0x9e,0x59,0x04,0x0e,0x73,0x47}},gLid={0x5ca83367,0x6e45,0x459f,{0xa2,0x7b,0x47,0x6b,0x1d,0x01,0xc9,0x36}},gPower={0x7648efa3,0xdd9c,0x4e3e,{0xb5,0x66,0x50,0xf9,0x29,0x38,0x62,0x80}},gSaver={0xde830923,0xa562,0x41af,{0xa0,0x86,0xe3,0xa2,0xc6,0xba,0xd2,0xda}},gSaverAt={0xe69653ca,0xcf7f,0x4f05,{0xaa,0x73,0xcb,0x83,0x3f,0xa9,0x0a,0xd4}};
const GUID *kSub[SETS]={&gVideo,&gSleep,&gButtons,&gButtons},*kSet[SETS]={&gOff,&gStand,&gLid,&gPower};
void* fn(const char* n){ static HMODULE m=LoadLibraryW(L"powrprof.dll"); return (void*)GetProcAddress(m,n); }
struct Scheme{ GUID* g=0; Scheme(){ auto f=(DWORD(WINAPI*)(HKEY,GUID**))fn("PowerGetActiveScheme"); if(!f||f(0,&g))g=0; } ~Scheme(){ if(g)LocalFree(g); } };
int readVal(const GUID* s,const GUID& a,const GUID& b,bool ac){ auto f=(DWORD(WINAPI*)(HKEY,const GUID*,const GUID*,const GUID*,DWORD*))fn(ac?"PowerReadACValueIndex":"PowerReadDCValueIndex"); DWORD v=0; return f&&s&&!f(0,s,&a,&b,&v)?(int)std::min(v,(DWORD)0x7fffffff):-1; }
bool writeVal(const GUID& a,const GUID& b,bool ac,int v){ Scheme s; auto f=(DWORD(WINAPI*)(HKEY,const GUID*,const GUID*,const GUID*,DWORD))fn(ac?"PowerWriteACValueIndex":"PowerWriteDCValueIndex"); auto on=(DWORD(WINAPI*)(HKEY,const GUID*))fn("PowerSetActiveScheme"); return s.g&&f&&on&&!f(0,s.g,&a,&b,v)&&!on(0,s.g)&&readVal(s.g,a,b,ac)==v; }
void askBattery(Bat& z){ // health and wear come from the battery's own driver
  struct Info{ ULONG caps; UCHAR tech,res[3],chem[4]; ULONG design,full,a1,a2,bias,cycles; }; struct Q{ ULONG tag; int level; LONG at; }; struct W{ ULONG tag,wait,state,lo,hi; }; struct St{ ULONG state,cap,volt; LONG rate; };
  HDEVINFO d=SetupDiGetClassDevsW(&kBat,0,0,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE); if(d==INVALID_HANDLE_VALUE)return; bool odd=false; for(int i=0;i<8;i++){ SP_DEVICE_INTERFACE_DATA f={sizeof f}; if(!SetupDiEnumDeviceInterfaces(d,0,&kBat,i,&f))break; DWORD n=0; SetupDiGetDeviceInterfaceDetailW(d,&f,0,0,&n,0); if(!n)continue; vector<BYTE> b(n); auto p=(SP_DEVICE_INTERFACE_DETAIL_DATA_W*)b.data(); p->cbSize=sizeof *p; if(!SetupDiGetDeviceInterfaceDetailW(d,&f,p,n,&n,0))continue;
    HANDLE h=CreateFileW(p->DevicePath,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE)continue; ULONG wait=0,tag=0; Q q={}; Info in={}; if(DeviceIoControl(h,0x294040,&wait,sizeof wait,&tag,sizeof tag,&n,0)&&tag){ q.tag=tag; if(DeviceIoControl(h,0x294044,&q,sizeof q,&in,sizeof in,&n,0)&&(in.caps&0x80000000)){ if(in.caps&0x40000000||!in.design||in.design==0xFFFFFFFF||in.full==0xFFFFFFFF)odd=true; else { z.design+=in.design; z.full+=in.full; } z.cycles=std::max(z.cycles,(int)std::min(in.cycles,(ULONG)99999)); z.count++; W w={tag}; St s={}; if(DeviceIoControl(h,0x29404C,&w,sizeof w,&s,sizeof s,&n,0)){ if(!(in.caps&0x40000000)&&s.rate!=(LONG)0x80000000)z.rate+=s.rate; if(s.cap!=0xFFFFFFFF)z.now+=s.cap; } } } CloseHandle(h); }
  SetupDiDestroyDeviceInfoList(d); if(odd)z.design=z.full=0; }
wstring histPath(){ return dataDir()+L"\\battery.txt"; }
Bat quick(){ Bat z; SYSTEM_POWER_STATUS p; if(!GetSystemPowerStatus(&p))return z; z.ok=true; z.ac=p.ACLineStatus==1; z.have=p.BatteryFlag!=255&&!(p.BatteryFlag&128)&&p.BatteryLifePercent<=100; z.pct=z.have?p.BatteryLifePercent:0; z.chg=z.have&&(p.BatteryFlag&8); z.saver=p.SystemStatusFlag==1; if(!z.ac&&p.BatteryLifeTime!=(DWORD)-1)z.left=p.BatteryLifeTime/60; return z; }
// ---- how full it was ---- one line every five minutes in a small file, kept for a week
void histLoad(){ std::lock_guard<std::mutex> g(mu); if(histRead)return; histRead=true; if(FILE* f=_wfopen(histPath().c_str(),L"rb")){ long long t; int p,a; long long old=time(0)-7*86400; while(fscanf(f,"%lld %d %d",&t,&p,&a)==3)if(t>old&&t<=time(0)&&p>=0&&p<=100)hist.push_back({t,p,a!=0}); fclose(f); } }
void histAdd(){ Bat z=quick(); if(!z.have)return; histLoad(); std::lock_guard<std::mutex> g(mu); long long t=time(0); if(!hist.empty()&&t-hist.back().t<240)return; hist.push_back({t,z.pct,z.ac}); bool cut=hist.size()>2300; if(cut)hist.erase(hist.begin(),hist.begin()+300); if(FILE* f=_wfopen(histPath().c_str(),cut?L"wb":L"ab")){ for(size_t i=cut?0:hist.size()-1;i<hist.size();i++)fprintf(f,"%lld %d %d\n",hist[i].t,hist[i].pct,(int)hist[i].ac); fclose(f); } }
#ifndef BARSMITH_DEMO
struct Watch{ Watch(){ HANDLE t=CreateThread(0,64*1024,[](void*)->DWORD{ Sleep(60000); for(;;){ histAdd(); Sleep(300000); } },0,STACK_SIZE_PARAM_IS_A_RESERVATION,0); if(t)CloseHandle(t); } } watch; // starts with Barsmith; a short run such as --quit is gone long before it does anything
#endif
void load(){
#ifdef BARSMITH_DEMO
  { std::lock_guard<std::mutex> g(mu); if(!bat.ok){ bat.ok=bat.have=true; bat.pct=64; bat.left=252; bat.design=57500; bat.full=52300; bat.now=33500; bat.cycles=214; bat.rate=-7900; bat.count=1; pw.ok=pw.lid=pw.s3=pw.s4=pw.hiber=pw.btn=true; int d[2][SETS]={{300,600,1,1},{900,1800,1,1}}; memcpy(pw.v,d,sizeof d); pw.saver=20; pw.mode=1; long long t=time(0); float p=88; for(int i=288;i>=0;i--){ bool ac=(i>190&&i<232)||(i>60&&i<82); p+=ac?1.6f:-.55f; p=std::max(6.f,std::min(100.f,p)); if(i>120&&i<160)continue; hist.push_back({t-i*300,(int)p,ac}); } bat.pct=hist.back().pct; } } return;
#endif
  Bat z=quick(); if(z.have)askBattery(z); if(z.chg&&z.rate>0&&z.full>z.now)z.left=(int)((z.full-z.now)*60/z.rate); { std::lock_guard<std::mutex> g(mu); bat=z; } if(z.have)histAdd();
  Pow p; Scheme s; if(s.g){ p.ok=true; for(int a=0;a<2;a++)for(int i=0;i<SETS;i++)p.v[a][i]=readVal(s.g,*kSub[i],*kSet[i],a==1); p.saver=readVal(s.g,gSaver,gSaverAt,false); } SYSTEM_POWER_CAPABILITIES c={}; auto f=(BOOLEAN(WINAPI*)(SYSTEM_POWER_CAPABILITIES*))fn("GetPwrCapabilities"); if(f&&f(&c)){ p.lid=c.LidPresent; p.btn=c.PowerButtonPresent; p.s4=c.SystemS4; p.hiber=c.HiberFilePresent; p.s3=c.SystemS1||c.SystemS2||c.SystemS3||((BYTE*)&c)[20]; } p.mode=power::mode(); std::lock_guard<std::mutex> g(mu); pw=p; }
void again(){ job("battery",load); }
void change(const GUID& a,const GUID& b,bool ac,int v,std::function<void(Pow&)> show){ { std::lock_guard<std::mutex> g(mu); show(pw); }
#ifndef BARSMITH_DEMO
  GUID x=a,y=b; std::thread([=]{ static std::mutex one; { std::lock_guard<std::mutex> g(one); if(!writeVal(x,y,ac,v))say(L"Windows did not take that. Your organisation may have fixed it"); } again(); }).detach();
#else
  (void)a; (void)b; (void)ac; (void)v;
#endif
}
wstring span(int s){ if(!s)return L"Never"; auto n=[](int v,const wchar_t* w){ return std::to_wstring(v)+L" "+w+(v==1?L"":L"s"); }; if(s<60)return n(s,L"second"); if(s<3600||s%3600)return s<3600||s%60?n(s/60,L"minute"):n(s/3600,L"hour")+L" "+std::to_wstring(s/60%60)+L" min"; return n(s/3600,L"hour"); }
wstring hm(int m){ return m<60?std::to_wstring(m)+L" min":std::to_wstring(m/60)+L" h"+(m%60?L" "+std::to_wstring(m%60)+L" min":L""); }
wstring one(double v){ wchar_t b[32]; swprintf(b,32,L"%.1f",v); return b; }
void timePick(const char* id,const wchar_t* t,const wstring& d,int a,Set i,int now){ if(now<0)return; vector<int> v={60,120,180,300,600,900,1200,1800,2700,3600,7200,10800,18000}; if(now&&std::find(v.begin(),v.end(),now)==v.end()){ v.push_back(now); std::sort(v.begin(),v.end()); } v.push_back(0); vector<wstring> o; int s=-1; for(size_t n=0;n<v.size();n++){ o.push_back(span(v[n])); if(v[n]==now)s=n; } if(pick(id,t,s,o,d)){ int to=v[s]; change(*kSub[i],*kSet[i],a==1,to,[=](Pow& p){ p.v[a][i]=to; }); } }
void actPick(const char* id,const wchar_t* t,const wstring& d,int a,Set i,const Pow& p){ int now=p.v[a][i]; if(now<0)return; const wchar_t* n[]={L"Nothing",L"Sleep",L"Hibernate",L"Shut down",L"Only the screen goes off"}; vector<int> v={0}; if(p.s3||now==1)v.push_back(1); if((p.s4&&p.hiber)||now==2)v.push_back(2); v.push_back(3); if(now==4)v.push_back(4); vector<wstring> o; int s=-1; for(size_t q=0;q<v.size();q++){ o.push_back(n[v[q]]); if(v[q]==now)s=q; } if(pick(id,t,s,o,d)){ int to=v[s]; change(*kSub[i],*kSet[i],a==1,to,[=](Pow& q){ q.v[a][i]=to; }); } }
void hero(const Bat& z){ RectF b=block(136); float x=b.left+26,y=b.top+31,w=138,h=72; Col c=z.chg||z.ac?good():z.pct<=20?bad():ac(); gfx::fill(RC(x+w+4,y+h/2-13,7,26),3.5f,alpha(k.dim,.55f)); gfx::stroke(RC(x,y,w,h),20,alpha(k.dim,.55f),3); float p=ani("batfill",z.pct/100.f),iw=std::max(22.f,(w-14)*p); gfx::gradient(RC(x+7,y+7,iw,h-14),14,mix(c,0xFFFFFFFF,.2f),c,false);
  if(z.chg){ float X0=x+w/2,Y0=y+h/2; vector<D2D1_POINT_2F> f={{X0+4,Y0-19},{X0-12,Y0+3},{X0-1,Y0+3},{X0-4,Y0+19},{X0+12,Y0-3},{X0+1,Y0-3}}; gfx::poly(f,p>.45f?0xFFFFFFFF:k.tx,true); }
  float tx=x+w+36; gfx::text(std::to_wstring(z.pct)+L"%",RC(tx,b.top+22,170,52),42,k.tx,gfx::L,700); wstring t=z.chg?(z.left>0?L"Charging, full in about "+hm(z.left):L"Charging"):z.ac?(z.pct>=99?L"Full, and plugged in":L"Plugged in, not charging right now"):z.left>0?L"About "+hm(z.left)+L" left":L"Working out how long is left"; gfx::text(t,RC(tx,b.top+72,b.right-tx-16,22),14.5f,k.tx,gfx::L,550); float W=abs(z.rate)/1000.f; wstring u=z.saver?L"Battery saver is on":W>.05f?(z.rate<0?L"Using ":L"Taking in ")+one(W)+L" watts right now":L""; gfx::text(u,RC(tx,b.top+94,b.right-tx-16,20),12.5f,k.dim); }
// The last day. A gap means the laptop was asleep, or Barsmith was not running.
void chart(const vector<Pt>& v){ long long now=time(0),from=now-86400; vector<Pt> q; for(auto&p:v)if(p.t>=from)q.push_back(p); if(q.size()<3)return; RectF b=block(172); gfx::text(L"The last 24 hours",RC(b.left+18,b.top+12,200,20),13.5f,k.tx,gfx::L,500); float lx=b.right-18-68; gfx::circle(lx,b.top+22,4,good(),true); gfx::text(L"Plugged in",RC(lx+9,b.top+12,70,20),11.5f,k.dim); gfx::circle(lx-76,b.top+22,4,ac(),true); gfx::text(L"On battery",RC(lx-67,b.top+12,64,20),11.5f,k.dim);
  RectF g={b.left+18,b.top+44,b.right-52,b.bottom-30}; float W=g.right-g.left,H=g.bottom-g.top; for(int i=0;i<=2;i++){ float y=g.bottom-H*i/2; gfx::fill(RC(g.left,y,W,1),0,k.line); gfx::text(std::to_wstring(i*50)+L"%",RC(g.right+6,y-8,40,16),10.5f,k.dim); }
  time_t tn=now; tm lt=*localtime(&tn); long long hour=now-lt.tm_min*60-lt.tm_sec; for(int i=0;i<=24;i++){ long long t=hour-i*3600; int hh=((lt.tm_hour-i)%24+24)%24; if(hh%6||t<from)continue; float x=g.left+W*(t-from)/86400.f; gfx::fill(RC(x,g.top,1,H),0,alpha(k.line,.7f)); if(x<g.left+12||x>g.right-12)continue; wchar_t s[8]; swprintf(s,8,L"%02d:00",hh); gfx::text(s,RC(x-24,g.bottom+6,48,16),10.5f,k.dim,gfx::C); }
  auto PX=[&](const Pt& p){ return g.left+W*(p.t-from)/86400.f; }; auto PY=[&](const Pt& p){ return g.bottom-H*p.pct/100.f; }; for(size_t i=0;i<q.size();){ size_t j=i; while(j+1<q.size()&&q[j+1].ac==q[i].ac&&q[j+1].t-q[j].t<1500)j++; size_t e=j+1<q.size()&&q[j+1].t-q[j].t<1500?j+1:j; Col c=q[i].ac?good():ac(); if(e>i){ vector<D2D1_POINT_2F> l,a; for(size_t n=i;n<=e;n++)l.push_back({PX(q[n]),PY(q[n])}); a=l; a.push_back({l.back().x,g.bottom}); a.push_back({l[0].x,g.bottom}); gfx::poly(a,alpha(c,.14f),true); for(size_t n=1;n<l.size();n++)gfx::line(l[n-1].x,l[n-1].y,l[n].x,l[n].y,c,2); } else gfx::circle(PX(q[i]),PY(q[i]),1.5f,c,true); i=j+1; }
  if(over(g)){ POINT m; GetCursorPos(&m); ScreenToClient(window(),&m); float x=m.x/gfx::scale(); const Pt* n=0; for(auto&p:q)if(!n||fabsf(PX(p)-x)<fabsf(PX(*n)-x))n=&p; if(n&&fabsf(PX(*n)-x)<14){ float px=PX(*n),py=PY(*n); gfx::fill(RC(px,g.top,1,H),0,alpha(k.dim,.6f)); gfx::circle(px,py,5,k.card,true); gfx::circle(px,py,3.4f,n->ac?good():ac(),true); time_t t=n->t; tm z=*localtime(&t); wchar_t s[48]; swprintf(s,48,L"%02d:%02d   %d%%",z.tm_hour,z.tm_min,n->pct); float w=94,tx=std::max(g.left,std::min(g.right-w,px-w/2)),ty=py-34<g.top-6?py+10:py-34; gfx::fill(RC(tx,ty,w,24),12,k.lite?0xFF202227:0xFFF3F4F6); gfx::text(s,RC(tx,ty,w,24),12,k.lite?0xFFFFFFFF:0xFF17181B,gfx::C,600); } } }
void report(){ say(L"Writing the report\u2026"); job("report",[]{ wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH,t); wstring f=wstring(t)+L"battery-report.html",c=L"\""+sys32()+L"\\powercfg.exe\" /batteryreport /output \""+f+L"\""; DeleteFileW(f.c_str()); STARTUPINFOW s={sizeof s}; PROCESS_INFORMATION p={}; if(CreateProcessW(0,&c[0],0,0,FALSE,CREATE_NO_WINDOW,0,0,&s,&p)){ WaitForSingleObject(p.hProcess,30000); CloseHandle(p.hThread); CloseHandle(p.hProcess); } if(GetFileAttributesW(f.c_str())==INVALID_FILE_ATTRIBUTES)say(L"Windows could not make the report"); else ShellExecuteW(0,0,f.c_str(),0,0,SW_SHOWNORMAL); }); }
}
void batteryPOpen(){ again(); }
void batteryP(){ if(every("battery",5000))again(); Bat z; Pow p; vector<Pt> h; { std::lock_guard<std::mutex> g(mu); z=bat; p=pw; if(!searching())h=hist; }
  heading(L""); if(!z.ok)note(L"Looking at your battery\u2026"); else if(!z.have)note(L"This computer has no battery, or Windows can't see it. It runs on mains power."); else { if(!searching()){ hero(z); chart(h); }
    if(z.design&&z.full){ int q=(int)std::min(100.0,z.full*100.0/z.design+.5); info(L"Battery health",std::to_wstring(q)+L"%  \u00b7  "+(q>=80?L"Good":q>=60?L"Worn":L"Very worn"),L"Full, it now holds "+one(z.full/1000.0)+L" Wh. New, it held "+one(z.design/1000.0)+L" Wh"); } if(z.cycles>0)info(L"Times charged",std::to_wstring(z.cycles),L"Full charge cycles so far. Many batteries are made for 500 to 1000"); }
  heading(L"Saving power"); if(p.mode>=0){ int m=p.mode; if(choice(L"Power mode",m,{L"Save power",L"Balanced",L"Fast"},L"Longer battery life, or more speed")){ { std::lock_guard<std::mutex> g(mu); pw.mode=m; }
#ifndef BARSMITH_DEMO
      job("pmode",[m]{ power::setMode(m); Sleep(100); if(power::mode()!=m)say(L"Windows did not take that mode"); load(); });
#endif
    } }
  if(z.have&&p.saver>=0){ vector<int> v={0,10,20,30,40,50,100}; if(std::find(v.begin(),v.end(),p.saver)==v.end()){ v.push_back(p.saver); std::sort(v.begin(),v.end()); } vector<wstring> o; int s=0; for(size_t i=0;i<v.size();i++){ o.push_back(!v[i]?L"Never":v[i]>=100?L"Always, on battery":L"At "+std::to_wstring(v[i])+L"%"); if(v[i]==p.saver)s=i; } if(pick("bsaver",L"Battery saver starts by itself",s,o,z.saver?L"It is on now":L"Dims the screen a little and calms apps down")){ int to=v[s]; change(gSaver,gSaverAt,false,to,[=](Pow& q){ q.saver=to; }); } }
  if(z.have)link(L"Battery saver on or off",z.saver?L"On now":L"Off now",L"ms-settings:batterysaver"); if(toggle(L"Stay awake",sys::awake(),L"No sleep and no dark screen, until you turn this off or close Barsmith"))sys::setAwake(!sys::awake());
  for(int a=0;a<2;a++){ if(!a&&!z.have)continue; bool any=false; for(int v:p.v[a])if(v>=0)any=true; if(!any)continue; wstring d=searching()?(a?L"When plugged in":L"On battery"):L""; heading(a?z.have?L"When plugged in":L"Screen and sleep":L"On battery"); timePick(a?"tsa":"tsd",L"Screen turns off after",d,a,SCREEN,p.v[a][SCREEN]); if(p.s3)timePick(a?"tla":"tld",L"Laptop goes to sleep after",d,a,SLEEP,p.v[a][SLEEP]); if(p.lid)actPick(a?"lia":"lid",L"Closing the lid",d,a,LID,p); if(p.btn)actPick(a?"pba":"pbd",L"Pressing the power button",d,a,BUTTON,p); }
  heading(L"More"); if(p.s4&&toggle(L"Hibernate",p.hiber,L"Saves your open apps to disk and uses no power at all. Off also turns off fast start-up. Windows asks for permission")){ bool on=!p.hiber;
#ifdef BARSMITH_DEMO
    std::lock_guard<std::mutex> g(mu); pw.hiber=on;
#else
    job("hiber",[on]{ if(!runAdmin(sys32()+L"\\powercfg.exe",on?L"/hibernate on":L"/hibernate off",true))say(L"Nothing was changed"); load(); });
#endif
  }
  if(z.have){ link(L"Which apps use the battery",L"For the last day or week",L"ms-settings:batterysaver-usagedetails"); if(rowBtn(L"Full battery report",L"Everything Windows knows about your battery, as a page in your browser",L"Make it"))report(); } link(L"Power plans",L"The old window with every last detail",L"powercfg.cpl"); }
}
