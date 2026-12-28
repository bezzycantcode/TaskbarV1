// Laptop settings: the screens. Changes that could leave the picture black are tried first and go back by themselves after 15 seconds.
#include "pc.h"
#include <mutex>
#include <thread>
#include <set>
namespace pc {
namespace {
struct Scr{ wstring dev,name; DEVMODEW dm={}; bool main=false,inside=false,twin=false; int nw=0,nh=0; vector<std::pair<int,int>> sizes; vector<int> rates; // nw, nh = the sharpest size, as it was built; twin = several screens show this picture
  bool scaleOk=false; int scale=0,best=0; vector<int> scales; LUID ad={}; UINT32 src=0; int bri=-2,lo=0,hi=100; // bri: -2 not asked yet, -1 the screen does not answer
  int x()const{ return dm.dmPosition.x; } int y()const{ return dm.dmPosition.y; } int w()const{ return dm.dmPelsWidth; } int h()const{ return dm.dmPelsHeight; } };
struct State{ vector<Scr> s; int have=0,topo=0; }; typedef std::shared_ptr<const State> StateP; // have = screens that are plugged in, topo = SDC_TOPOLOGY_*
std::mutex mu; StateP cur; std::map<wstring,int> briOf; std::map<wstring,std::pair<int,int>> briRange; int sel=0;
StateP get(){ std::lock_guard<std::mutex> g(mu); return cur; } void put(const State& s){ { std::lock_guard<std::mutex> g(mu); cur=std::make_shared<State>(s); } redraw(); }
typedef vector<DISPLAYCONFIG_PATH_INFO> Paths; typedef vector<DISPLAYCONFIG_MODE_INFO> Modes;
bool query(UINT32 fl,Paths& p,Modes& m,int* topo=0){ for(int i=0;i<4;i++){ UINT32 a=0,b=0; if(GetDisplayConfigBufferSizes(fl,&a,&b))return false; p.resize(a); m.resize(b); DISPLAYCONFIG_TOPOLOGY_ID t=(DISPLAYCONFIG_TOPOLOGY_ID)0; LONG r=QueryDisplayConfig(fl,&a,p.data(),&b,m.data(),topo?&t:0); if(r==ERROR_INSUFFICIENT_BUFFER)continue; if(r)return false; p.resize(a); m.resize(b); if(topo)*topo=t; return true; } return false; }
wstring devOf(const DISPLAYCONFIG_PATH_INFO& p){ DISPLAYCONFIG_SOURCE_DEVICE_NAME n={}; n.header={DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME,sizeof n,p.sourceInfo.adapterId,p.sourceInfo.id}; return DisplayConfigGetDeviceInfo(&n.header)?L"":n.viewGdiDeviceName; }
bool insideTech(DISPLAYCONFIG_VIDEO_OUTPUT_TECHNOLOGY t){ return t==DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL||t==DISPLAYCONFIG_OUTPUT_TECHNOLOGY_LVDS||t==DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED||t==DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED; }
// ---- the size of text and icons ---- Windows has no official call for this. Its own settings app uses these two, which count in steps from the recommended size.
const int kScale[]={100,125,150,175,200,225,250,300,350,400,450,500}; const int kScales=12;
#pragma pack(push,4)
struct ScaleGet{ DISPLAYCONFIG_DEVICE_INFO_HEADER h; INT32 lo,now,hi; }; struct ScaleSet{ DISPLAYCONFIG_DEVICE_INFO_HEADER h; INT32 to; };
#pragma pack(pop)
void readScale(Scr& s){ ScaleGet g={}; g.h={(DISPLAYCONFIG_DEVICE_INFO_TYPE)-3,sizeof g,s.ad,s.src}; if(DisplayConfigGetDeviceInfo(&g.h))return; int rec=-g.lo; if(g.lo>0||g.hi<0||g.now<g.lo||g.now>g.hi||rec>=kScales||rec+g.hi>=kScales)return; s.scaleOk=true; s.best=kScale[rec]; s.scale=kScale[rec+g.now]; for(int i=0;i<=rec+g.hi;i++)s.scales.push_back(kScale[i]); }
// ---- brightness of screens outside the laptop, over their cable ---- slow, so asked once per screen
struct __attribute__((packed)) Phys{ HANDLE h; WCHAR name[128]; };
template<class F> bool physical(const wstring& dev,F f){ typedef BOOL(WINAPI*N)(HMONITOR,DWORD*); typedef BOOL(WINAPI*G)(HMONITOR,DWORD,Phys*); typedef BOOL(WINAPI*D)(DWORD,Phys*); static HMODULE m=LoadLibraryW(L"dxva2.dll"); auto cnt=(N)(void*)GetProcAddress(m,"GetNumberOfPhysicalMonitorsFromHMONITOR"); auto all=(G)(void*)GetProcAddress(m,"GetPhysicalMonitorsFromHMONITOR"); auto end=(D)(void*)GetProcAddress(m,"DestroyPhysicalMonitors"); if(!cnt||!all||!end)return false;
  struct Find{ const wstring* d; HMONITOR m; } q={&dev,0}; EnumDisplayMonitors(0,0,[](HMONITOR h,HDC,LPRECT,LPARAM l)->BOOL{ auto q=(Find*)l; MONITORINFOEXW i={}; i.cbSize=sizeof i; if(GetMonitorInfoW(h,&i)&&*q->d==i.szDevice){ q->m=h; return FALSE; } return TRUE; },(LPARAM)&q); DWORD n=0; if(!q.m||!cnt(q.m,&n)||!n||n>8)return false; vector<Phys> v(n); if(!all(q.m,n,v.data()))return false; bool ok=false; for(auto&p:v)if(f(p.h))ok=true; end(n,v.data()); return ok; }
bool ddcGet(const wstring& dev,int& lo,int& v,int& hi){ typedef BOOL(WINAPI*F)(HANDLE,DWORD*,DWORD*,DWORD*); auto f=(F)(void*)GetProcAddress(LoadLibraryW(L"dxva2.dll"),"GetMonitorBrightness"); return f&&physical(dev,[&](HANDLE h){ DWORD a=0,b=0,c=0; if(!f(h,&a,&b,&c)||c<=a||b<a||b>c)return false; lo=a; v=b; hi=c; return true; }); }
bool ddcSet(const wstring& dev,int v){ typedef BOOL(WINAPI*F)(HANDLE,DWORD); auto f=(F)(void*)GetProcAddress(LoadLibraryW(L"dxva2.dll"),"SetMonitorBrightness"); return f&&physical(dev,[&](HANDLE h){ return f(h,v)!=0; }); }
void setBri(const wstring& dev,int percent,bool done){ int lo=0,hi=100; { std::lock_guard<std::mutex> g(mu); auto i=briRange.find(dev); if(i!=briRange.end()){ lo=i->second.first; hi=i->second.second; } briOf[dev]=percent; }
#ifndef BARSMITH_DEMO
  job("ddcset",[=]{ if(!ddcSet(dev,lo+(int)roundf(percent*(hi-lo)/100.f))&&done)say(L"The screen didn't answer. Try its own buttons"); });
#else
  (void)lo; (void)hi; (void)done;
#endif
}
#ifdef BARSMITH_DEMO
State sample(){ State z; z.have=2; z.topo=SDC_TOPOLOGY_EXTEND; auto add=[&](const wchar_t* dev,const wchar_t* n,int w,int h,int hz,int x,int y,int sc,int best,bool in,vector<int> r){ Scr s; s.dev=dev; s.name=n; s.dm.dmPelsWidth=w; s.dm.dmPelsHeight=h; s.dm.dmDisplayFrequency=hz; s.dm.dmPosition={x,y}; s.main=in; s.inside=in; s.nw=w; s.nh=h; s.rates=r; s.scaleOk=true; s.scale=sc; s.best=best; for(int v:kScale)if(v<=best+100)s.scales.push_back(v); for(int k:{100,89,75,67,56,50}){ s.sizes.push_back({w*k/800*8,h*k/800*8}); } s.sizes.push_back({1280,1024}); s.sizes.push_back({1024,768}); s.bri=in?-1:55; z.s.push_back(s); }; add(L"\\\\.\\D1",L"Laptop screen",2880,1800,120,0,0,200,200,true,{120,60}); add(L"\\\\.\\D2",L"DELL U2723QE",3840,2160,60,2880,-300,150,150,false,{60,30}); return z; }
#endif
void load(){
#ifdef BARSMITH_DEMO
  if(!get())put(sample()); return;
#endif
  State z; Paths p; Modes m; std::map<wstring,vector<int>> on; if(query(QDC_ONLY_ACTIVE_PATHS,p,m))for(size_t i=0;i<p.size();i++)on[devOf(p[i])].push_back(i);
  { Paths a; Modes b; std::set<std::pair<long long,UINT32>> t; if(query(QDC_ALL_PATHS,a,b))for(auto&q:a)if(q.targetInfo.targetAvailable)t.insert({(long long)q.targetInfo.adapterId.HighPart<<32|q.targetInfo.adapterId.LowPart,q.targetInfo.id}); z.have=t.size(); Paths c; Modes d; if(!query(QDC_DATABASE_CURRENT,c,d,&z.topo))z.topo=0; }
  DISPLAY_DEVICEW d={sizeof d}; int other=0; for(DWORD i=0;EnumDisplayDevicesW(0,i,&d,0);i++){ if(!(d.StateFlags&DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)||(d.StateFlags&DISPLAY_DEVICE_MIRRORING_DRIVER))continue; Scr s; s.dev=d.DeviceName; s.dm.dmSize=sizeof s.dm; if(!EnumDisplaySettingsExW(d.DeviceName,ENUM_CURRENT_SETTINGS,&s.dm,0))continue; s.main=d.StateFlags&DISPLAY_DEVICE_PRIMARY_DEVICE;
    for(int k:on[s.dev]){ DISPLAYCONFIG_TARGET_DEVICE_NAME n={}; n.header={DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME,sizeof n,p[k].targetInfo.adapterId,p[k].targetInfo.id}; wstring t; bool in=insideTech(p[k].targetInfo.outputTechnology); if(!DisplayConfigGetDeviceInfo(&n.header)){ t=n.monitorFriendlyDeviceName; in=in||insideTech(n.outputTechnology); } if(in){ s.inside=true; t=L"Laptop screen"; } if(t.empty())t=L"Other screen"; s.twin=!s.name.empty(); s.name+=(s.twin?L" and ":L"")+t; s.ad=p[k].sourceInfo.adapterId; s.src=p[k].sourceInfo.id;
      DISPLAYCONFIG_TARGET_PREFERRED_MODE f={}; f.header={DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_PREFERRED_MODE,sizeof f,p[k].targetInfo.adapterId,p[k].targetInfo.id}; if(!s.nw&&!DisplayConfigGetDeviceInfo(&f.header)){ s.nw=f.width; s.nh=f.height; } }
    if(!on[s.dev].empty())readScale(s); if(s.name.empty())s.name=L"Screen "+std::to_wstring(z.s.size()+1);
    bool turned=s.dm.dmDisplayOrientation&1; if(turned)std::swap(s.nw,s.nh); std::set<int,std::greater<int>> hz; DEVMODEW q={}; q.dmSize=sizeof q; for(DWORD n=0;EnumDisplaySettingsExW(d.DeviceName,n,&q,0);n++){ if(q.dmBitsPerPel<32)continue; std::pair<int,int> v={(int)q.dmPelsWidth,(int)q.dmPelsHeight}; if(v.first*v.second>=1024*768&&std::find(s.sizes.begin(),s.sizes.end(),v)==s.sizes.end())s.sizes.push_back(v); if(v.first==s.w()&&v.second==s.h()&&q.dmDisplayFrequency>1)hz.insert(q.dmDisplayFrequency); }
    std::pair<int,int> now={s.w(),s.h()}; if(std::find(s.sizes.begin(),s.sizes.end(),now)==s.sizes.end())s.sizes.push_back(now); if(s.dm.dmDisplayFrequency>1)hz.insert(s.dm.dmDisplayFrequency); s.rates.assign(hz.begin(),hz.end());
    float shape=s.nh?(float)s.nw/s.nh:(float)s.w()/s.h(); auto same=[&](const std::pair<int,int>& v){ return fabsf((float)v.first/v.second-shape)<.03f; }; std::stable_sort(s.sizes.begin(),s.sizes.end(),[&](auto&a,auto&b){ return same(a)!=same(b)?same(a):a.first*a.second>b.first*b.second; }); if(!s.inside)other++; z.s.push_back(s); }
  std::stable_sort(z.s.begin(),z.s.end(),[](const Scr& a,const Scr& b){ return a.x()<b.x(); }); if(z.have<(int)z.s.size())z.have=z.s.size(); { std::lock_guard<std::mutex> g(mu); for(auto&s:z.s){ auto i=briOf.find(s.dev+s.name); s.bri=i==briOf.end()?-2:i->second; } } put(z);
  for(auto&s:z.s)if(!s.inside&&s.bri==-2){ int lo=0,v=0,hi=0,b=-1; if(ddcGet(s.dev,lo,v,hi))b=(int)roundf((v-lo)*100.f/(hi-lo)); std::lock_guard<std::mutex> g(mu); briOf[s.dev+s.name]=b; briRange[s.dev]={lo,hi}; briOf[s.dev]=b; } }
void again(){ job("screens",load); }

// ---- "Keep this?" ---- a small window of its own on the screen that changed. A thread counts down, so it also goes back when nothing can be drawn.
HWND aw; Canvas ac_; wstring askText,askDev; std::atomic<bool> asking{false}; std::atomic<int> answer{0}; std::atomic<ULONGLONG> until{0}; HANDLE answered; int hot=-1,focus_=1; // buttons: 0 keep, 1 go back
const float AW=430,AH=186; const int ASK_S=15;
RectF askBtn(int i){ return i==0?RC(AW-22-108,AH-56,108,36):RC(AW-22-108-10-108,AH-56,108,36); }
void askSay(int a){ answer=a; if(answered)SetEvent(answered); if(aw)ShowWindow(aw,SW_HIDE); }
void askPlace(){ struct Q{ RECT r,first; bool got; } q={{},{},false}; EnumDisplayMonitors(0,0,[](HMONITOR h,HDC,LPRECT,LPARAM l)->BOOL{ auto q=(Q*)l; MONITORINFOEXW i={}; i.cbSize=sizeof i; if(!GetMonitorInfoW(h,&i))return TRUE; if(i.dwFlags&MONITORINFOF_PRIMARY)q->first=i.rcMonitor; if(askDev==i.szDevice){ q->r=i.rcMonitor; q->got=true; } return TRUE; },(LPARAM)&q); RECT m=q.got?q.r:q.first; if(m.right<=m.left)return;
  for(int i=0;i<2;i++){ float s=GetDpiForWindow(aw)/96.f; int w=(int)(AW*s),h=(int)(AH*s); RECT t={(m.left+m.right-w)/2,(m.top+m.bottom-h)/2,0,0},o; t.right=t.left+w; t.bottom=t.top+h; GetWindowRect(aw,&o); if(!EqualRect(&o,&t))SetWindowPos(aw,HWND_TOPMOST,t.left,t.top,w,h,SWP_NOACTIVATE); } }
void askPaint(){ RECT rc; GetClientRect(aw,&rc); float s=GetDpiForWindow(aw)/96.f; if(rc.right<10||!ac_.begin(rc.right,rc.bottom,s))return; ULONGLONG n=GetTickCount64(),u=until; float left=u>n?(u-n)/1000.f:0; gfx::clear(k.card); gfx::stroke(RC(0,0,rc.right/s,rc.bottom/s),0,k.line,1); tl::ring(52,58,27,6,left/ASK_S,ac(),k.tx); gfx::text(std::to_wstring((int)ceilf(left)),RC(25,31,54,54),19,k.tx,gfx::C,700);
  gfx::text(L"Keep this?",RC(98,24,AW-120,28),20,k.tx,gfx::L,700); gfx::text(askText+L" It goes back by itself if you do nothing.",RC(98,56,AW-120,60),13,k.dim,gfx::L,400,L"",true);
  for(int i=0;i<2;i++){ RectF r=askBtn(i); Col c=i==0?ac():k.hov; if(hot==i)c=mix(c,k.lite&&i?0xFF000000:0xFFFFFFFF,.12f); gfx::fill(r,18,c); if(focus_==i)gfx::stroke(RC(r.left-3,r.top-3,r.right-r.left+6,r.bottom-r.top+6),21,k.tx,1.4f); gfx::text(i==0?L"Keep it":L"Go back",r,13,i==0?onAc():k.tx,gfx::C,600); } ac_.end(); }
LRESULT CALLBACK askProc(HWND h,UINT m,WPARAM a,LPARAM l){ auto at=[&]{ float s=GetDpiForWindow(h)/96.f,x=GET_X_LPARAM(l)/s,y=GET_Y_LPARAM(l)/s; for(int i=0;i<2;i++)if(inR(askBtn(i),x,y))return i; return -1; };
  switch(m){
  case WM_ERASEBKGND:return 1; case WM_PAINT:{ PAINTSTRUCT ps; HDC d=BeginPaint(h,&ps); askPaint(); BitBlt(d,0,0,ac_.w,ac_.h,ac_.dc,0,0,SRCCOPY); EndPaint(h,&ps); return 0; }
  case WM_APP+1: if(a){ hot=-1; focus_=1; askPlace(); SetTimer(h,1,100,0); ShowWindow(h,SW_SHOW); SetForegroundWindow(h); InvalidateRect(h,0,0); } else { KillTimer(h,1); ShowWindow(h,SW_HIDE); } return 0;
  case WM_TIMER: askPlace(); InvalidateRect(h,0,0); return 0; case WM_DISPLAYCHANGE: case WM_DPICHANGED: if(IsWindowVisible(h))askPlace(); return 0;
  case WM_MOUSEMOVE: hot=at(); InvalidateRect(h,0,0); return 0; case WM_LBUTTONUP:{ int i=at(); if(i>=0)askSay(i==0?1:2); return 0; }
  case WM_KEYDOWN: if(a==VK_ESCAPE)askSay(2); else if(a==VK_TAB||a==VK_LEFT||a==VK_RIGHT){ focus_=!focus_; InvalidateRect(h,0,0); } else if(a==VK_RETURN||a==VK_SPACE)askSay(focus_==0?1:2); return 0;
  case WM_CLOSE: askSay(2); return 0; }
  return DefWindowProcW(h,m,a,l); }
// change does it for now, keep makes it last, back undoes it. Call on the UI thread.
void tryOut(const wstring& text,const wstring& dev,std::function<bool()> change,std::function<bool()> keep,std::function<void()> back){ if(asking.exchange(true)){ say(L"Answer the question on the screen first"); return; }
  if(!aw){ WNDCLASSW c={}; c.lpfnWndProc=askProc; c.hInstance=gInst; c.hCursor=LoadCursor(0,IDC_ARROW); c.lpszClassName=L"BarsmithKeep"; RegisterClassW(&c); aw=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,L"BarsmithKeep",L"Keep this?",WS_POPUP|WS_CLIPCHILDREN,0,0,(int)AW,(int)AH,0,0,gInst,0); int round=2; DwmSetWindowAttribute(aw,(DWMWINDOWATTRIBUTE)33,&round,sizeof round); answered=CreateEventW(0,FALSE,FALSE,0); }
  askText=text; askDev=dev; answer=0; ResetEvent(answered); HWND h=aw;
  std::thread([=]{ if(!change()){ asking=false; say(L"This screen can't do that"); again(); return; } until=GetTickCount64()+ASK_S*1000; PostMessageW(h,WM_APP+1,1,0); again(); WaitForSingleObject(answered,ASK_S*1000); bool yes=answer==1; PostMessageW(h,WM_APP+1,0,0); if(yes){ if(!keep())say(L"It works now, but Windows may forget it after a restart"); else say(L"Kept"); } else { back(); say(L"Back to how it was"); } asking=false; Sleep(300); again(); }).detach(); }

// ---- the changes themselves ----
#ifndef BARSMITH_DEMO
bool cds(const wstring& dev,DEVMODEW d,DWORD fl){ return ChangeDisplaySettingsExW(dev.c_str(),&d,0,fl,0)==DISP_CHANGE_SUCCESSFUL; }
#endif
void setMode(const Scr& s,int w,int h,int hz,int turn,const wstring& text){
#ifdef BARSMITH_DEMO
  State old=*get(),n=old; for(auto&t:n.s)if(t.dev==s.dev){ if((turn^t.dm.dmDisplayOrientation)&1){ for(auto&z:t.sizes)std::swap(z.first,z.second); std::swap(t.nw,t.nh); } t.dm.dmPelsWidth=w; t.dm.dmPelsHeight=h; if(hz)t.dm.dmDisplayFrequency=hz; t.dm.dmDisplayOrientation=turn; } tryOut(text,s.dev,[n]{ put(n); return true; },[]{ return true; },[old]{ put(old); });
#else
  DEVMODEW old=s.dm,n=s.dm; n.dmPelsWidth=w; n.dmPelsHeight=h; n.dmDisplayOrientation=turn; n.dmFields=DM_PELSWIDTH|DM_PELSHEIGHT|DM_DISPLAYORIENTATION; if(hz){ n.dmDisplayFrequency=hz; n.dmFields|=DM_DISPLAYFREQUENCY; } old.dmFields=DM_PELSWIDTH|DM_PELSHEIGHT|DM_DISPLAYORIENTATION|DM_DISPLAYFREQUENCY; wstring dev=s.dev;
  tryOut(text,dev,[=]{ return cds(dev,n,CDS_TEST)&&cds(dev,n,0); },[=]{ return cds(dev,n,CDS_UPDATEREGISTRY); },[=]{ if(!cds(dev,old,0))ChangeDisplaySettingsExW(0,0,0,0,0); });
#endif
}
int bestRate(const Scr& s,int w,int h){ int best=0; DEVMODEW q={}; q.dmSize=sizeof q; for(DWORD n=0;EnumDisplaySettingsExW(s.dev.c_str(),n,&q,0);n++)if((int)q.dmPelsWidth==w&&(int)q.dmPelsHeight==h&&q.dmBitsPerPel>=32){ if(q.dmDisplayFrequency==s.dm.dmDisplayFrequency)return q.dmDisplayFrequency; best=std::max(best,(int)q.dmDisplayFrequency); } return best>1?best:0; }
void setTopo(int t){ const wchar_t* say_=t==SDC_TOPOLOGY_CLONE?L"All screens now show the same.":t==SDC_TOPOLOGY_EXTEND?L"Your desktop now runs over all screens.":L"Only one screen is on now.";
#ifdef BARSMITH_DEMO
  State old=*get(),n=sample(); n.topo=t; if(t==SDC_TOPOLOGY_INTERNAL)n.s.resize(1); else if(t==SDC_TOPOLOGY_EXTERNAL){ n.s.erase(n.s.begin()); n.s[0].main=true; } else if(t==SDC_TOPOLOGY_CLONE){ n.s.resize(1); n.s[0].twin=true; n.s[0].name+=L" and DELL U2723QE"; } tryOut(say_,L"",[n]{ put(n); return true; },[]{ return true; },[old]{ put(old); });
#else
  // One screen only: made from the screens that are on now, and not written down until it is kept. For the rest Windows picks the last sizes it used, and then every screen has a picture.
  struct Set{ Paths p,op; Modes m,om; bool own=false; }; auto z=std::make_shared<Set>(); const UINT32 US=SDC_USE_SUPPLIED_DISPLAY_CONFIG|SDC_ALLOW_CHANGES;
  tryOut(say_,L"",[=]{ if(!query(QDC_ONLY_ACTIVE_PATHS,z->op,z->om))return false; if(t==SDC_TOPOLOGY_INTERNAL||t==SDC_TOPOLOGY_EXTERNAL){ for(auto&q:z->op)if(insideTech(q.targetInfo.outputTechnology)==(t==SDC_TOPOLOGY_INTERNAL)){ z->p.push_back(q); break; } z->m=z->om; if(!z->p.empty()&&z->p.size()<z->op.size()){ UINT32 i=z->p[0].sourceInfo.modeInfoIdx; if(i<z->m.size())z->m[i].sourceMode.position={0,0}; if(!SetDisplayConfig(1,z->p.data(),z->m.size(),z->m.data(),SDC_VALIDATE|US)&&!SetDisplayConfig(1,z->p.data(),z->m.size(),z->m.data(),SDC_APPLY|US)){ z->own=true; return true; } } }
      return !SetDisplayConfig(0,0,0,0,SDC_VALIDATE|t)&&!SetDisplayConfig(0,0,0,0,SDC_APPLY|t); },
    [=]{ return !z->own||!SetDisplayConfig(1,z->p.data(),z->m.size(),z->m.data(),SDC_APPLY|SDC_SAVE_TO_DATABASE|US); },
    [=]{ if(SetDisplayConfig(z->op.size(),z->op.data(),z->om.size(),z->om.data(),SDC_APPLY|SDC_SAVE_TO_DATABASE|US))SetDisplayConfig(0,0,0,0,SDC_APPLY|SDC_USE_DATABASE_CURRENT); });
#endif
}
// Puts the screens at new places; the main one is the one at 0,0. No picture is lost by this, so there is no question.
void setPlaces(std::map<wstring,POINT> at){
#ifdef BARSMITH_DEMO
  State n=*get(); for(auto&s:n.s){ s.dm.dmPosition={at[s.dev].x,at[s.dev].y}; s.main=!s.x()&&!s.y(); } put(n);
#else
  job("places",[at]{ Paths p; Modes m; bool ok=query(QDC_ONLY_ACTIVE_PATHS,p,m); std::set<UINT32> did; if(ok)for(auto&q:p){ auto i=at.find(devOf(q)); UINT32 n=q.sourceInfo.modeInfoIdx; if(i!=at.end()&&n<m.size()&&m[n].infoType==DISPLAYCONFIG_MODE_INFO_TYPE_SOURCE&&did.insert(n).second)m[n].sourceMode.position={i->second.x,i->second.y}; } const UINT32 US=SDC_USE_SUPPLIED_DISPLAY_CONFIG|SDC_ALLOW_CHANGES;
    ok=ok&&!did.empty()&&!SetDisplayConfig(p.size(),p.data(),m.size(),m.data(),SDC_VALIDATE|US)&&!SetDisplayConfig(p.size(),p.data(),m.size(),m.data(),SDC_APPLY|SDC_SAVE_TO_DATABASE|US); if(!ok)say(L"Windows did not take that arrangement"); Sleep(200); load(); });
#endif
}
void setScale(const Scr& s,int v){
#ifdef BARSMITH_DEMO
  State n=*get(); for(auto&t:n.s)if(t.dev==s.dev)t.scale=v; put(n);
#else
  Scr c=s; job("scale",[c,v]{ int a=std::find(kScale,kScale+kScales,v)-kScale,b=std::find(kScale,kScale+kScales,c.best)-kScale; ScaleSet q={}; q.h={(DISPLAYCONFIG_DEVICE_INFO_TYPE)-4,sizeof q,c.ad,c.src}; q.to=a-b; bool ok=a<kScales&&b<kScales&&!DisplayConfigSetDeviceInfo(&q.h); Scr t=c; t.scales.clear(); if(ok){ Sleep(150); readScale(t); ok=t.scale==v; } if(!ok)say(L"Windows did not take that size"); load(); });
#endif
}
POINT mouse(){ POINT p; GetCursorPos(&p); ScreenToClient(window(),&p); float s=gfx::scale(); return {(LONG)(p.x/s),(LONG)(p.y/s)}; }
// The drawing of the screens. They can be dragged; let go, and the screen snaps to the nearest edge of another one.
void picture(const State& z){ bool many=z.s.size()>1; RectF b=block(many?224:176); int l=1<<30,t=l,r=-l,o=-l; for(auto&s:z.s){ l=std::min(l,s.x()); t=std::min(t,s.y()); r=std::max(r,s.x()+s.w()); o=std::max(o,s.y()+s.h()); } float H=(many?224:176)-(many?54:40),q=std::min((CW-(many?90:200))/(r-l),H/(o-t)); if(many)q*=.94f; float ox=(b.left+b.right-(r-l)*q)/2,oy=b.top+20+(H-(o-t)*q)/2;
  static wstring held; static POINT from; static bool moved; bool dn=GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON)?VK_RBUTTON:VK_LBUTTON)<0; POINT m=mouse();
  auto draw=[&](size_t i,float dx,float dy){ auto&s=z.s[i]; RectF c=RC(ox+(s.x()-l)*q+dx+2,oy+(s.y()-t)*q+dy+2,s.w()*q-4,s.h()*q-4); bool on=(int)i==sel; Col a=on?ac():k.lite?0xFFCDD1D9:0xFF3B3E46,f=on?onAc():k.tx; if(s.inside&&!(s.dm.dmDisplayOrientation&1)&&!many){ float y=c.bottom+4; gfx::fill(RC(c.left-22,y,c.right-c.left+44,8),4,k.lite?0xFFB6BAC3:0xFF555962); } if(over(c)||held==s.dev)a=mix(a,k.lite&&!on?0xFF000000:0xFFFFFFFF,.07f); gfx::gradient(c,11,mix(a,0xFFFFFFFF,on?.18f:.06f),a,false); gfx::stroke(c,11,alpha(0xFF000000,.14f),1);
    float w=c.right-c.left,y=(c.top+c.bottom)/2; bool room=gfx::measure(s.name,13.5f,650)<w-8; gfx::text(room?s.name:std::to_wstring(i+1),RC(c.left+6,y-20,w-12,20),13.5f,f,gfx::C,650); gfx::text(std::to_wstring(s.w())+L" \u00d7 "+std::to_wstring(s.h()),RC(c.left+4,y,w-8,18),w>96?12:10.5f,alpha(f,.78f),gfx::C); if(s.main&&many&&c.bottom-c.top>74){ RectF p=RC((c.left+c.right)/2-26,c.bottom-25,52,18); gfx::fill(p,9,alpha(f,.16f)); gfx::text(L"Main",p,11,f,gfx::C,600); } return c; };
  int grab=-1; for(size_t i=0;i<z.s.size();i++){ auto&s=z.s[i]; if(held==s.dev){ grab=i; continue; } RectF c=draw(i,0,0); if(press(c)){ sel=i; if(many&&z.s[i].twin==false){ held=s.dev; from=m; moved=false; } } }
  if(grab>=0){ float dx=m.x-from.x,dy=m.y-from.y; if(fabsf(dx)+fabsf(dy)>5)moved=true; if(!moved)dx=dy=0; if(dn){ draw(grab,dx,dy); redraw(); } else { held=L""; redraw(); if(moved){ auto&s=z.s[grab]; int x=s.x()+dx/q,y=s.y()+dy/q,w=s.w(),h=s.h(); long long bd=-1; POINT to={s.x(),s.y()}; const int snap=(int)(12/q);
      for(size_t j=0;j<z.s.size();j++)if((int)j!=grab){ auto&u=z.s[j]; auto al=[&](int v,int n,int a,int m){ int e=std::min(80,std::min(n,m)/2); v=std::max(a-n+e,std::min(a+m-e,v)); for(int g:{a,a+m-n,a+(m-n)/2})if(abs(v-g)<snap)return g; return v; }; POINT c[4]={{u.x()-w,al(y,h,u.y(),u.h())},{u.x()+u.w(),al(y,h,u.y(),u.h())},{al(x,w,u.x(),u.w()),u.y()-h},{al(x,w,u.x(),u.w()),u.y()+u.h()}}; for(auto&p:c){ bool hit=false; for(size_t n=0;n<z.s.size();n++)if((int)n!=grab){ auto&v=z.s[n]; if(p.x<v.x()+v.w()&&p.x+w>v.x()&&p.y<v.y()+v.h()&&p.y+h>v.y())hit=true; } long long d=(long long)(p.x-x)*(p.x-x)+(long long)(p.y-y)*(p.y-y); if(!hit&&(bd<0||d<bd)){ bd=d; to=p; } } }
      if(to.x!=s.x()||to.y!=s.y()){ std::map<wstring,POINT> at; POINT zero={0,0}; for(auto&v:z.s){ at[v.dev]=v.dev==s.dev?to:POINT{v.x(),v.y()}; if(v.main)zero=at[v.dev]; } for(auto&v:at){ v.second.x-=zero.x; v.second.y-=zero.y; } setPlaces(at); } } else draw(grab,0,0); if(moved)draw(grab,dx,dy); } }
  else if(!dn)held=L"";
  if(many)gfx::text(L"Click a screen to change it. Drag it to where it stands on your desk.",RC(b.left+18,b.bottom-30,CW-36,18),12,k.dim,gfx::C); }
wstring hzName(int h){ return h==59?L"59.94 Hz":h==119?L"119.88 Hz":h==29?L"29.97 Hz":h==23?L"23.98 Hz":std::to_wstring(h)+L" Hz"; }
}
void screenPOpen(){ { std::lock_guard<std::mutex> g(mu); for(auto i=briOf.begin();i!=briOf.end();)if(i->second<0)i=briOf.erase(i); else ++i; } again(); }
void screenP(){ if(every("screens",4000)&&!asking)again(); StateP z=get(); if(!z||z->s.empty()){ heading(L""); note(z?L"Windows does not tell which screens there are right now.":L"Looking at your screens\u2026"); }
  else { sel=std::max(0,std::min(sel,(int)z->s.size()-1)); Scr s=z->s[sel]; bool many=z->s.size()>1; if(!searching()){ heading(L""); picture(*z); } else if(many&&rowBtn(L"Arrange the screens",L"Put them in the order they stand on your desk",L"Open"))go("screen");
    heading(many||s.twin||z->have>1?s.name:L"");
    if(s.inside){ int b=power::level(); if(b>=0&&slider("scbri",L"Brightness",b,1,100))power::want(b); }
    else { int b; { std::lock_guard<std::mutex> g(mu); auto i=briOf.find(s.dev); b=i==briOf.end()?s.bri:i->second; } if(b>=0){ int r=slider("sxbri",L"Brightness",b,0,100); if(r)setBri(s.dev,b,r==2); } else if(b==-1)row(L"Brightness",L"This screen only lets you change it with its own buttons",20); }
    if(s.scaleOk){ vector<wstring> o; int v=-1; for(size_t i=0;i<s.scales.size();i++){ o.push_back(std::to_wstring(s.scales[i])+L"%"+(s.scales[i]==s.best?L"  \u00b7  recommended":L"")); if(s.scales[i]==s.scale)v=i; } if(pick("scale",L"Size of text and apps",v,o,L"Bigger is easier to read, smaller fits more (scale)"))setScale(s,s.scales[v]); }
    else link(L"Size of text and apps",L"Bigger is easier to read, smaller fits more (scale)",L"ms-settings:display");
    { vector<wstring> o; int v=-1; float shape=s.nh?(float)s.nw/s.nh:0; for(size_t i=0;i<s.sizes.size();i++){ auto&q=s.sizes[i]; bool odd=shape&&fabsf((float)q.first/q.second-shape)>=.03f; o.push_back(std::to_wstring(q.first)+L" \u00d7 "+std::to_wstring(q.second)+(q.first==s.nw&&q.second==s.nh?L"  \u00b7  recommended":odd?L"  \u00b7  another shape, may look stretched":L"")); if(q.first==s.w()&&q.second==s.h())v=i; }
      if(pick("res",L"Sharpness (resolution)",v,o,L"The recommended one is the sharpest")){ auto q=s.sizes[v]; setMode(s,q.first,q.second,bestRate(s,q.first,q.second),s.dm.dmDisplayOrientation,L"The screen now shows "+std::to_wstring(q.first)+L" \u00d7 "+std::to_wstring(q.second)+L"."); } }
    if(!s.rates.empty()){ vector<wstring> o; int v=-1; for(size_t i=0;i<s.rates.size();i++){ o.push_back(hzName(s.rates[i])+(i==0&&s.rates.size()>1?L"  \u00b7  smoothest":L"")); if(s.rates[i]==(int)s.dm.dmDisplayFrequency)v=i; } if(s.rates.size()==1)info(L"Smoothness (refresh rate)",hzName(s.rates[0]),L"The only one this screen has at this sharpness"); else if(pick("hz",L"Smoothness (refresh rate)",v,o,L"Higher moves more smoothly and uses a bit more battery"))setMode(s,s.w(),s.h(),s.rates[v],s.dm.dmDisplayOrientation,L"The screen now runs at "+hzName(s.rates[v])+L"."); }
    { int v=s.dm.dmDisplayOrientation; if(v>3)v=0; int was=v; if(pick("turn",L"Turn the picture",v,{L"Normal",L"On its side",L"Upside down",L"On its other side"},L"Orientation: for a screen that stands upright"))setMode(s,(v^was)&1?s.h():s.w(),(v^was)&1?s.w():s.h(),0,v,L"The picture is turned."); }
    if(many&&toggle(L"Main screen",s.main,s.main?L"Your bar and new windows show up here. Choose another screen to move them":L"Your bar and new windows show up here",!s.main)){ std::map<wstring,POINT> at; for(auto&v:z->s)at[v.dev]={v.x()-s.x(),v.y()-s.y()}; setPlaces(at); }
    heading(z->have>1?L"Several screens":L""); if(z->have>1){ const int id[]={SDC_TOPOLOGY_EXTEND,SDC_TOPOLOGY_CLONE,SDC_TOPOLOGY_INTERNAL,SDC_TOPOLOGY_EXTERNAL}; bool lap=shell::st.bat>=0; int v=-1; for(int i=0;i<4;i++)if(z->topo==id[i])v=i; if(pick("topo",L"What the screens show",v,{L"One big desktop",L"The same on every screen",lap?L"Only the laptop screen":L"Only the first screen",lap?L"Only the other screen":L"Only the second screen"},L"Extend, duplicate, or use just one"))setTopo(id[v]); }
    link(L"Connect a screen without a cable",L"A TV or a wireless screen nearby",L"ms-settings-connectabledevices:devicediscovery"); }
  heading(L"Easier on your eyes"); link(L"Night light",L"Warmer colours in the evening",L"ms-settings:nightlight"); link(L"HDR",L"Brighter highlights in films and games, if your screen can do it",L"ms-settings:display-hdr"); link(L"Make text sharper",L"Pick what looks best to you in a few steps (ClearType)",L"cttune.exe"); link(L"Colour balance",L"Set up your screen's colours in a few steps",L"dccw.exe");
  heading(L"More"); if(rowBtn(L"When the screen turns off",L"With the other battery and sleep settings",L"Open"))go("battery"); link(L"Which graphics chip apps use",L"Save power, or run faster",L"ms-settings:display-advancedgraphics"); link(L"All screen details",L"Colour depth, variable refresh and more",L"ms-settings:display-advanced"); }
}
