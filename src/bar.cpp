// The taskbar itself.
#include "app.h"
#include <atomic>
HWND gBar;
static Canvas cv; static float S=1; static bool dirty=true, inside=false, fullscreen=false, tracking=false; static bool registered=false;
struct Item{ string id; string kind; RectF r; AppP app; HWND win=0; };
static vector<Item> its; static std::map<string,float> hov,ind; static string hotId; static DWORD hotAt; static bool hotShown;
static string downId; static POINT downPt; static bool dragging=false; static float slide=0,slideFrom=0,slideTo=0; static double slideAt=0,lastFrame=0,dt=.016; static DWORD leftAt=0; static Canvas strip; static int shownPx=0;
static std::atomic<bool> pend{false}; static HANDLE animEv;
static double now(){ static LARGE_INTEGER f; LARGE_INTEGER c; if(!f.QuadPart)QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart/f.QuadPart; }
// One frame per screen refresh: this thread sleeps until the screen has just updated, then asks for the next frame.
static DWORD WINAPI pacer(void*){ for(;;){ WaitForSingleObject(animEv,INFINITE); double t=now(); if(FAILED(DwmFlush())||now()-t<.001)Sleep(7); if(!pend.exchange(true))PostMessageW(gBar,WM_APP+1,1,0); } }
static float barX,barW; static HWND fgWin; static UINT msgCreated,msgHook; static PixP startPix; static wstring startPixPath;
static RECT mon; static RectF deskR;
void barInvalidate(){ dirty=true; if(gBar) PostMessageW(gBar,WM_APP+1,0,0); }
static float H(){ return cfg.height; }
static int stripH(){ return (int)ceilf((cfg.height+cfg.marginY)*S); }
static void monRect(){ MONITORINFO m={sizeof m}; GetMonitorInfoW(MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY),&m); mon=m.rcMonitor; }

// ---- icons drawn as shapes, so they take any colour and size ----
static void icoStart(RectF b,Col fg){
  float cx=(b.left+b.right)/2,cy=(b.top+b.bottom)/2,z=std::min(cfg.iconSize*.84f,H()*.6f),h=z/2; Col a=cfg.accent;
  if(cfg.startIcon==3){ if(startPixPath!=cfg.startImage){ startPixPath=cfg.startImage; startPix=gfx::loadImage(cfg.startImage); } if(startPix){ float n=std::min((float)cfg.iconSize,H()-6),k=n/std::max(startPix->w,startPix->h); float w=startPix->w*k,q=startPix->h*k; gfx::image(startPix,RC(cx-w/2,cy-q/2,w,q)); return; } }
  if(cfg.startIcon==1){ gfx::circle(cx,cy,h-1,a,false,2.4f); gfx::circle(cx,cy,h*.38f,a,true); return; }
  if(cfg.startIcon==2){ for(int y=0;y<3;y++)for(int x=0;x<3;x++) gfx::circle(cx+(x-1)*h*.72f,cy+(y-1)*h*.72f,h*.2f,fg,true); return; }
  float g=std::max(1.f,z*.07f),q=(z-g)/2; for(int i=0;i<4;i++) gfx::fill(RC(cx-h+(i&1)*(q+g),cy-h+(i>>1)*(q+g),q,q),1.5f,a);
}
static void icoSearch(float x,float y,Col c){ gfx::circle(x-1.5f,y-1.5f,6,c,false,1.7f); gfx::line(x+3,y+3,x+7.5f,y+7.5f,c,1.9f); }
static void icoTask(float x,float y,Col c){ gfx::fill(RC(x-9,y-7,12,14),2.5f,alpha(c,.45f)); gfx::stroke(RC(x-4,y-5,13,14),2.5f,c,1.5f); }
static void icoChev(float x,float y,Col c){ float d=cfg.edge?-1:1; gfx::poly({{x-4.5f,y+2.2f*d},{x,y-2.3f*d},{x+4.5f,y+2.2f*d}},c,false,1.5f); }
static void icoWifi(float x,float y,Col c){ auto&s=shell::st; y+=5.5f; if(s.wifi<0&&s.net){ gfx::stroke(RC(x-7,y-12,14,10),1.5f,c,1.4f); gfx::line(x,y-2,x,y+.5f,c,1.4f); gfx::line(x-4,y+1,x+4,y+1,c,1.4f); return; }
  int n=s.wifi<0?0:s.wifi>70?3:s.wifi>40?2:1; Col off=alpha(c,.3f); for(int i=0;i<3;i++) gfx::arc(x,y,4+i*4,-135,-45,i<n?c:off,1.5f); gfx::circle(x,y,1.4f,n?c:off,true); if(!n){ gfx::line(x+3,y-4,x+8,y+1,c,1.4f); gfx::line(x+8,y-4,x+3,y+1,c,1.4f);} }
static void icoVol(float x,float y,Col c){ auto&s=shell::st; x-=2; gfx::poly({{x-7,y-2.5f},{x-4,y-2.5f},{x,y-6},{x,y+6},{x-4,y+2.5f},{x-7,y+2.5f}},c,true); if(!s.audio||s.muted||s.vol<.005f){ gfx::line(x+3.5f,y-2.8f,x+9,y+2.8f,c,1.4f); gfx::line(x+9,y-2.8f,x+3.5f,y+2.8f,c,1.4f); return; }
  int n=s.vol>.66f?3:s.vol>.33f?2:1; for(int i=0;i<3;i++) gfx::arc(x+1,y,3+i*3,-42,42,i<n?c:alpha(c,.3f),1.4f); }
static void icoBat(float x,float y,Col c){ auto&s=shell::st; float p=s.bat<0?1:s.bat/100.f; gfx::stroke(RC(x-10,y-5.5f,18,11),3,c,1.3f); gfx::fill(RC(x+9,y-2,1.8f,4),1,c); Col f=s.charging?0xFF4CC26B:p<=.2f?0xFFE5484D:c; gfx::fill(RC(x-8,y-3.5f,std::max(1.5f,14*p),7),1.4f,f); if(s.charging) gfx::poly({{x+.6f,y-6.5f},{x-4,y+1},{x-1.2f,y+1},{x-2.6f,y+6.5f},{x+2,y-1},{x-.8f,y-1}},c,true); }
static void icoGear(float x,float y,Col c){ for(int i=0;i<8;i++){ float a=i*.7853982f; gfx::line(x+5.6f*cosf(a),y+5.6f*sinf(a),x+7.6f*cosf(a),y+7.6f*sinf(a),c,2.4f);} gfx::circle(x,y,5.2f,c,false,1.6f); gfx::circle(x,y,1.8f,c,false,1.3f); }

static wstring fmtTime(){ SYSTEMTIME t; GetLocalTime(&t); wchar_t b[64]; wstring f=cfg.clock24?L"HH:mm":L"h:mm"; if(cfg.seconds)f+=L":ss"; if(!cfg.clock24)f+=L" tt"; GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,f.c_str(),b,64); return b; }
static wstring fmtDate(){ SYSTEMTIME t; GetLocalTime(&t); wchar_t b[96]=L""; if(cfg.dateFormat.empty()||!GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,cfg.dateFormat.c_str(),b,96,0)) GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,DATE_SHORTDATE,&t,0,b,96,0); wstring r=b; if(cfg.showDay){ GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,L"ddd",b,96,0); r=wstring(b)+L" "+r; } return r; }
static int wt(){ return cfg.bold?700:400; }
static bool twoLine(){ return H()>=cfg.fontSize*2.5f+4; }
static wstring clockOne(){ return fmtTime()+(cfg.showDate?L"   "+fmtDate():L""); }
static wstring pct(int v){ return std::to_wstring(v)+L"%"; }

static float width(const string& id,float appW){
  if(id=="start"||id=="search"||id=="taskview") return cfg.btnWidth;
  if(id=="apps") return appW; if(id=="media") return 84; if(id=="desktop") return 10; if(id=="tray") return 26; if(id=="settings") return 34;
  if(id=="network") return 32;
  if(id=="volume") return 32+(cfg.volumeText?gfx::measure(L"100%",cfg.fontSize,wt(),cfg.font):0);
  if(id=="battery"){ if(shell::st.bat<0) return 0; return 34+(cfg.batteryText?gfx::measure(L"100%",cfg.fontSize,wt(),cfg.font)+2:0); }
  if(id=="sysmon") return 74;
  if(id=="clock"){ float w= cfg.showDate&&twoLine()?std::max(gfx::measure(fmtTime(),cfg.fontSize,wt(),cfg.font),gfx::measure(fmtDate(),cfg.fontSize,wt(),cfg.font)):gfx::measure(clockOne(),cfg.fontSize,wt(),cfg.font); return ceilf(w/4)*4+18; }
  return 0;
}
struct AB{ AppP a; HWND w; bool label; };
static vector<AB> appButtons(){ vector<AB> v; for(auto&a:apps){ if(a->wins.empty()){ v.push_back({a,0,false}); } else if(cfg.combine) v.push_back({a,0,cfg.labels!=0}); else for(HWND h:a->wins) v.push_back({a,h,cfg.labels!=0}); } return v; }
static string hx(const void* p){ char b[32]; snprintf(b,32,"%p",p); return b; }
static void layout(){
  its.clear(); auto ab=appButtons(); float want=0; for(auto&b:ab) want+=(b.label?cfg.labelWidth:cfg.btnWidth)+cfg.gap;
  float full=(mon.right-mon.left)/S-2*cfg.marginX; float other=0; for(auto&z:cfg.zone)for(auto&w:z) if(w!="apps"){ float q=width(w,0); if(q)other+=q+cfg.gap; }
  float room=std::max(60.f,full-other-cfg.pad*2-24), k=want>room?room/want:1, appW=want*k;
  float zw[3]={0,0,0}; for(int i=0;i<3;i++){ for(auto&w:cfg.zone[i]){ float q=width(w,appW); if(q) zw[i]+=q+(w=="apps"?0:cfg.gap); } }
  float total=zw[0]+zw[1]+zw[2]+cfg.pad*2+((zw[0]&&zw[1])?10:0)+(((zw[0]||zw[1])&&zw[2])?10:0);
  barW=cfg.fit?std::min(full,total):full; barX=cfg.marginX+(full-barW)/2;
  bool deskEnd=!cfg.zone[2].empty()&&cfg.zone[2].back()=="desktop"&&!cfg.fit; float pr=deskEnd?0:cfg.pad;
  float x0=barX+cfg.pad,x2=barX+barW-pr-zw[2]+(deskEnd?cfg.gap:0); float x1=cfg.fit?(zw[0]?x0+zw[0]+10:x0):barX+(barW-zw[1])/2; x1=std::max(zw[0]?x0+zw[0]+6:x0,std::min(x1,x2-zw[1]-6)); float xs[3]={x0,x1,x2};
  float y=cfg.edge?cfg.marginY:0;
  for(int i=0;i<3;i++){ float x=xs[i]; for(auto&w:cfg.zone[i]){ float q=width(w,appW); if(!q)continue;
      if(w=="apps"){ for(auto&b:ab){ float bw=(b.label?cfg.labelWidth:cfg.btnWidth)*k; its.push_back({"a"+hx(b.a.get())+(b.w?hx(b.w):""),"app",RC(x,y,bw,H()),b.a,b.w}); x+=bw+cfg.gap*k; } continue; }
      if(w=="media"){ const char* n[]={"mprev","mplay","mnext"}; for(int j=0;j<3;j++) its.push_back({n[j],n[j],RC(x+j*28,y,28,H())}); x+=q+cfg.gap; continue; }
      its.push_back({w,w,RC(x,y,q,H())}); x+=q+cfg.gap; } }
}
static bool ease(float& v,float t){ if(!cfg.animate){ bool c=v!=t; v=t; return c&&false; } float d=t-v; if(fabsf(d)<.01f){ v=t; return false; } v+=d*(float)(1-exp(-dt/.055)); return true; }
static bool appActive(const Item& i){ if(i.win) return i.win==fgWin; for(HWND h:i.app->wins) if(h==fgWin)return true; return false; }
static bool draw(){
  bool anim=false; monRect(); int W=mon.right-mon.left,Hh=stripH(); if(!cv.begin(W,Hh,S))return false; gfx::clear(0); layout();
  float y=cfg.edge?cfg.marginY:0; RectF b=RC(barX,y,barW,H());
  if(cfg.gradient) gfx::gradient(b,cfg.radius,cfg.bg,cfg.bg2,false); else gfx::fill(b,cfg.radius,(cfg.bg>>24)?cfg.bg:0x01000000);
  if(cfg.gradient&&!(cfg.bg>>24)&&!(cfg.bg2>>24)) gfx::fill(b,cfg.radius,0x01000000);
  if(cfg.borderW){ if(cfg.radius||cfg.marginX||cfg.marginY||cfg.fit) gfx::stroke(b,cfg.radius,cfg.border,cfg.borderW); else gfx::fill(cfg.edge?RC(b.left,b.bottom-cfg.borderW,barW,cfg.borderW):RC(b.left,b.top,barW,cfg.borderW),0,cfg.border); }
  Col fg=cfg.fg; int px=(int)roundf(cfg.iconSize*S); float fs=cfg.fontSize;
  for(auto&i:its){
    float& h=hov[i.id]; if(ease(h,(i.id==hotId||(i.app&&popApp()==i.app.get()))?1:0))anim=true; float in=std::min(4.f,H()*.09f); RectF r=i.r; r.top+=in; r.bottom-=in; float cx=(r.left+r.right)/2,cy=(r.top+r.bottom)/2;
    if(i.kind=="desktop"){ gfx::fill(RC(i.r.left+4,cy-H()*.18f,1,H()*.36f),0,alpha(fg,.3f+.6f*h)); continue; }
    bool act=i.app&&appActive(i); if(act) gfx::fill(r,cfg.btnRadius,cfg.active); if(h>0) gfx::fill(r,cfg.btnRadius,alpha(cfg.hover,h)); if(i.app&&i.app->flash) gfx::fill(r,cfg.btnRadius,alpha(cfg.accent,.35f));
    if(i.id==downId&&!dragging) gfx::fill(r,cfg.btnRadius,alpha(cfg.hover,.8f));
    if(i.app){ requestIcon(i.app,px); bool lab=i.r.right-i.r.left>cfg.btnWidth+4&&!i.app->wins.empty()&&cfg.labels; float z=std::min((float)cfg.iconSize,std::min(H()-4,r.right-r.left-2)); float ix=lab?r.left+8:cx-z/2; RectF q=RC(ix,cy-z/2-(cfg.indicator==0?0:1),z,z);
      if(i.app->icon) gfx::image(i.app->icon,q); else { gfx::fill(q,5,alpha(fg,.18f)); wstring n=i.app->name.substr(0,1); gfx::text(n,q,z*.5f,fg,gfx::C,600); }
      if(lab){ wstring t=i.win?winTitle(i.win):i.app->wins.size()==1?winTitle(i.app->wins[0]):i.app->name; gfx::text(t,RectF{ix+z+7,r.top,r.right-6,r.bottom},fs,fg,gfx::L,wt(),cfg.font); }
      int n=i.win?1:(int)i.app->wins.size(); float& w=ind[i.id]; float target=!n?0:act?1:.36f; if(ease(w,target))anim=true;
      if(cfg.indicator&&w>.02f){ Col c=act||i.app->flash?cfg.accent:cfg.idle; float t=cfg.edge?r.top+1:r.bottom-3; float l=cfg.indicator==2?r.right-r.left:16; if(cfg.indicator==3){ int k=std::min(3,std::max(1,n)); for(int j=0;j<k;j++) gfx::circle(cx+(j-(k-1)/2.f)*6,t,2,c,true); } else gfx::fill(RC(cx-l*(cfg.indicator==2?1:w)/2,t-(cfg.indicator==2?0:.5f),l*(cfg.indicator==2?1:w),cfg.indicator==2?2:3),cfg.indicator==2?0:1.5f,c); }
      continue; }
    if(i.kind=="start")icoStart(r,fg); else if(i.kind=="search")icoSearch(cx,cy,fg); else if(i.kind=="taskview")icoTask(cx,cy-1,fg); else if(i.kind=="tray")icoChev(cx,cy,fg); else if(i.kind=="network")icoWifi(cx,cy,fg); else if(i.kind=="settings")icoGear(cx,cy,fg);
    else if(i.kind=="volume"){ icoVol(r.left+16,cy,fg); if(cfg.volumeText) gfx::text(pct((int)roundf(shell::st.vol*100)),RectF{r.left+28,r.top,r.right,r.bottom},fs,fg,gfx::L,wt(),cfg.font); }
    else if(i.kind=="battery"){ icoBat(r.left+17,cy,fg); if(cfg.batteryText) gfx::text(pct(shell::st.bat),RectF{r.left+31,r.top,r.right,r.bottom},fs,fg,gfx::L,wt(),cfg.font); }
    else if(i.kind=="sysmon"){ auto row=[&](float yy,const wchar_t* n,int v){ gfx::text(n,RC(r.left+6,yy-7,26,14),9,alpha(fg,.75f),gfx::L,600); RectF t=RC(r.left+32,yy-2,36,4); gfx::fill(t,2,alpha(fg,.2f)); t.right=t.left+std::max(3.f,36*v/100.f); gfx::fill(t,2,v>85?0xFFE5484D:cfg.accent); }; row(cy-7,L"CPU",shell::st.cpu); row(cy+7,L"RAM",shell::st.ram); }
    else if(i.kind=="mprev"||i.kind=="mnext"){ float d=i.kind=="mnext"?1:-1; gfx::poly({{cx-4*d,cy-5},{cx+3*d,cy},{cx-4*d,cy+5}},fg,true); gfx::line(cx+5*d,cy-4.3f,cx+5*d,cy+4.3f,fg,1.6f); }
    else if(i.kind=="mplay"){ gfx::poly({{cx-7,cy-5},{cx,cy},{cx-7,cy+5}},fg,true); gfx::line(cx+3,cy-4.3f,cx+3,cy+4.3f,fg,1.9f); gfx::line(cx+7,cy-4.3f,cx+7,cy+4.3f,fg,1.9f); }
    else if(i.kind=="clock"){ if(cfg.showDate&&twoLine()){ float l=fs*1.32f; gfx::text(fmtTime(),RC(r.left+8,cy-l,r.right-r.left-16,l),fs,fg,gfx::R,wt(),cfg.font); gfx::text(fmtDate(),RC(r.left+8,cy,r.right-r.left-16,l),fs,fg,gfx::R,wt(),cfg.font);} else gfx::text(clockOne(),r,fs,fg,gfx::C,wt(),cfg.font); }
  }
  cv.end(); return anim;
}
// Sliding only shows more or less of the finished picture, so it costs almost nothing per frame.
static bool present(){
  bool hide=cfg.autohide&&!inside&&!popOpen()&&!dragging&&(int)(GetTickCount()-leftAt)>350; float to=hide?1:0; double t=now();
  if(!cfg.autohide){ slide=slideTo=slideFrom=0; } else if(to!=slideTo){ slideFrom=slide; slideTo=to; slideAt=t-.008; }
  if(slide!=slideTo){ float k=cfg.animate?(float)std::min(1.0,(t-slideAt)/(slideTo?.26:.22)):1; float e=slideTo?(k<.5f?4*k*k*k:1-powf(-2*k+2,3)/2):1-powf(1-k,4); slide=k>=1?slideTo:slideFrom+(slideTo-slideFrom)*e; }
  int W=cv.w,Hh=cv.h; int vis=(int)roundf(Hh*(1-slide)); HDC from=cv.dc; if(vis<3){ vis=3; if(strip.begin(W,3,S)){ gfx::clear(0); gfx::fill(RC(barX,0,barW,3),0,0x01000000); strip.end(); from=strip.dc; } } shownPx=vis;
  POINT src={0,cfg.edge&&from==cv.dc?Hh-vis:0},dst={mon.left,cfg.edge?mon.top:mon.bottom-vis}; SIZE sz={W,vis}; BLENDFUNCTION bf={AC_SRC_OVER,0,255,AC_SRC_ALPHA}; UpdateLayeredWindow(gBar,0,&dst,&sz,from,&src,0,&bf,ULW_ALPHA);
  return slide!=slideTo;
}
static bool contentAnim=false;
static void frame(){ double t=now(); dt=t-lastFrame; if(dt>.05)dt=.016; lastFrame=t; if(dirty||contentAnim||!cv.dc){ dirty=false; contentAnim=draw(); } bool a=present(); if(a||contentAnim) SetEvent(animEv); else ResetEvent(animEv); }
// Where the mouse really is decides whether the bar is wanted; checked often so it reacts at once.
static void checkInside(){ POINT p; GetCursorPos(&p); int h=slide>.5f&&slideTo?3:stripH(); bool in=p.x>=mon.left+barX*S&&p.x<mon.left+(barX+barW)*S&&(cfg.edge?p.y>=mon.top&&p.y<mon.top+h:p.y<mon.bottom&&p.y>=mon.bottom-h)&&!fullscreen; if(in!=inside){ inside=in; if(!in)leftAt=GetTickCount(); } if(cfg.autohide&&(inside||popOpen())!=(slideTo==0))frame(); }
// ---- reserving screen space so maximised windows stop at the bar ----
static void appbar(){
  APPBARDATA a={sizeof a}; a.hWnd=gBar; a.uCallbackMessage=WM_APP+2; monRect();
  if(!cfg.reserve||cfg.autohide){ if(registered){ SHAppBarMessage(ABM_REMOVE,&a); registered=false; } return; }
  if(!registered) registered=SHAppBarMessage(ABM_NEW,&a)!=0;
  a.uEdge=cfg.edge?ABE_TOP:ABE_BOTTOM; a.rc=mon; int h=stripH(); if(cfg.edge)a.rc.bottom=mon.top+h; else a.rc.top=mon.bottom-h; SHAppBarMessage(ABM_SETPOS,&a);
}
void barApply(){ S=GetDpiForSystem()/96.f; if(gBar){ UINT d=GetDpiForWindow(gBar); if(d)S=d/96.f; } static int ph=-1,pm,pe,pr,pa; if(ph!=cfg.height||pm!=cfg.marginY||pe!=cfg.edge||pr!=cfg.reserve||pa!=cfg.autohide){ ph=cfg.height;pm=cfg.marginY;pe=cfg.edge;pr=cfg.reserve;pa=cfg.autohide; SetTimer(gBar,8,150,0);} leftAt=GetTickCount()+1200; barInvalidate(); }
static void checkFull(){
  HWND f=GetForegroundWindow(); bool fs=false; if(f&&cfg.hideFullscreen){ wchar_t c[64]=L""; GetClassNameW(f,c,64); DWORD pid; GetWindowThreadProcessId(f,&pid);
    if(pid!=GetCurrentProcessId()&&f!=GetDesktopWindow()&&f!=GetShellWindow()&&wcscmp(c,L"Progman")&&wcscmp(c,L"WorkerW")&&wcsncmp(c,L"Windows.UI.Core",15)&&wcsncmp(c,L"XamlExplorerHost",16)&&wcsncmp(c,L"Shell_",6)&&wcsncmp(c,L"MultitaskingView",16)&&wcsncmp(c,L"ForegroundStaging",17)&&wcsncmp(c,L"TaskManagerWindow",17)){ RECT r; GetWindowRect(f,&r); LONG st=GetWindowLongW(f,GWL_STYLE); fs=r.left<=mon.left&&r.top<=mon.top&&r.right>=mon.right&&r.bottom>=mon.bottom&&!(IsZoomed(f)&&(st&(WS_CAPTION|WS_THICKFRAME))); } }
  if(fs!=fullscreen){ fullscreen=fs; popClose(); ShowWindow(gBar,fs?SW_HIDE:SW_SHOWNA); if(!fs){ SetWindowPos(gBar,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); barInvalidate(); } }
}
static Item* at(float x,float y){ for(auto&i:its) if(inR(i.r,x,y))return &i; return 0; }
static POINT anchorOf(const Item& i){ int e=stripH()-(int)(cfg.edge?0:0); return POINT{(LONG)(mon.left+(i.r.left+i.r.right)/2*S),cfg.edge?mon.top+e:mon.bottom-e}; }
static wstring tipOf(const Item& i){ auto&s=shell::st;
  if(i.app)return i.win?winTitle(i.win):i.app->name; if(i.kind=="start")return L"Start"; if(i.kind=="search")return L"Search"; if(i.kind=="taskview")return L"Task view"; if(i.kind=="tray")return L"Show hidden icons"; if(i.kind=="settings")return L"Barsmith settings"; if(i.kind=="desktop")return L"Show desktop";
  if(i.kind=="network")return s.wifi>=0?s.ssid+L"  "+pct(s.wifi):s.net?L"Connected":L"No internet"; if(i.kind=="volume")return !s.audio?L"No audio device":s.muted?L"Muted":L"Volume "+pct((int)roundf(s.vol*100)); if(i.kind=="battery")return pct(s.bat)+(s.charging?L", plugged in":L" remaining"); if(i.kind=="sysmon")return L"Processor "+pct(s.cpu)+L", memory "+pct(s.ram);
  if(i.kind=="clock"){ wchar_t b[120]; SYSTEMTIME t; GetLocalTime(&t); GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,DATE_LONGDATE,&t,0,b,120,0); return b; } if(i.kind=="mprev")return L"Previous"; if(i.kind=="mnext")return L"Next"; if(i.kind=="mplay")return L"Play / pause"; return L""; }
static void hoverTick(){ if(hotId.empty()||hotShown||dragging||!downId.empty()||popIsMenu())return; if(GetTickCount()-hotAt<(DWORD)(popOpen()?120:420))return; hotShown=true; for(auto&i:its) if(i.id==hotId){ if(i.app&&!i.app->wins.empty()&&cfg.previews) popPreview(i.app,anchorOf(i)); else popTip(tipOf(i),anchorOf(i)); break; } }
static void setHot(const string& id){ if(id==hotId)return; hotId=id; hotAt=GetTickCount(); hotShown=false; barInvalidate(); }
static void barMenu(POINT a){ popMenu({{L"Barsmith settings",[]{openSettings();}},{L"Task Manager",[]{ShellExecuteW(0,0,L"taskmgr.exe",0,0,SW_SHOW);}},{L"Show desktop",[]{shell::combo({VK_LWIN,'D'});}},{L"",0,true},{L"Exit and bring back Windows taskbar",[]{quitApp();}}},a); }
static void click(const Item& i){
  popClose(); hotShown=true; string k=i.kind;
  if(i.app){ AppP a=i.app; a->flash=false; if(GetKeyState(VK_SHIFT)<0||a->wins.empty()){ launchApp(a); return; } HWND t=i.win?i.win:a->wins.size()==1?a->wins[0]:0;
    if(t){ if(t==fgWin&&!IsIconic(t)) ShowWindowAsync(t,SW_MINIMIZE); else activateWin(t); } else popPreview(a,anchorOf(i)); return; }
  if(k=="start")shell::combo({VK_LWIN}); else if(k=="search")shell::combo({VK_LWIN,'S'}); else if(k=="taskview")shell::combo({VK_LWIN,VK_TAB}); else if(k=="desktop")shell::combo({VK_LWIN,'D'});
  else if(k=="network"||k=="volume"||k=="battery")shell::combo({VK_LWIN,'A'}); else if(k=="clock"){ if(winBuild()>=22000)shell::combo({VK_LWIN,'N'}); else shell::combo({VK_LWIN,VK_MENU,'D'}); }
  else if(k=="tray")popTray(anchorOf(i)); else if(k=="settings")openSettings(); else if(k=="sysmon")ShellExecuteW(0,0,L"taskmgr.exe",0,0,SW_SHOW);
  else if(k=="mprev")shell::combo({VK_MEDIA_PREV_TRACK}); else if(k=="mnext")shell::combo({VK_MEDIA_NEXT_TRACK}); else if(k=="mplay")shell::combo({VK_MEDIA_PLAY_PAUSE});
}
static void rclick(Item* i,POINT p){
  if(!i||!i->app){ POINT a={p.x,cfg.edge?mon.top+stripH():mon.bottom-stripH()}; if(i&&i->kind=="start"){ shell::combo({VK_LWIN,'X'}); return; } barMenu(a); hotShown=true; return; }
  AppP a=i->app; HWND one=i->win; vector<MenuItem> m; m.push_back({a->name.empty()?L"Open":a->name,[a]{launchApp(a);}}); m.push_back({L"Run as administrator",[a]{launchApp(a,true);}}); m.push_back({L"",0,true});
  m.push_back({a->pinned?L"Unpin from taskbar":L"Pin to taskbar",[a]{ a->pinned=!a->pinned; savePinsFromApps(); refreshApps(); barInvalidate(); }});
  if(!a->wins.empty()) m.push_back({one||a->wins.size()==1?L"Close window":L"Close all windows",[a,one]{ if(one)PostMessageW(one,WM_SYSCOMMAND,SC_CLOSE,0); else for(HWND h:a->wins)PostMessageW(h,WM_SYSCOMMAND,SC_CLOSE,0); }});
  hotShown=true; popMenu(m,anchorOf(*i));
}
static void drag(float x){ Item* s=0; for(auto&i:its) if(i.id==downId)s=&i; if(!s||!s->app)return; for(auto&t:its) if(t.app&&t.app!=s->app&&x>=t.r.left&&x<t.r.right){ float mid=(t.r.left+t.r.right)/2; auto f=std::find(apps.begin(),apps.end(),s->app),g=std::find(apps.begin(),apps.end(),t.app); if((f<g&&x>mid)||(f>g&&x<mid)){ AppP a=*f; int gi=g-apps.begin(); apps.erase(f); apps.insert(apps.begin()+gi,a); barInvalidate(); } return; } }
static void CALLBACK winEvent(HWINEVENTHOOK,DWORD ev,HWND h,LONG obj,LONG,DWORD,DWORD){
  if(obj!=OBJID_WINDOW||!h)return; if(ev==EVENT_OBJECT_SHOW){ if(shell::isTaskbar(h)) shell::keepHidden(); return; }
  if(ev==EVENT_SYSTEM_FOREGROUND) SetTimer(gBar,5,30,0);
}
static void track(){ HWND f=GetForegroundWindow(); HWND o; while(f&&(o=GetWindow(f,GW_OWNER))&&IsWindowVisible(o))f=o; if(f&&IsIconic(f))f=0; if(f!=fgWin){ fgWin=f; for(auto&a:apps)for(HWND h:a->wins)if(h==f)a->flash=false; if(!fullscreen)SetWindowPos(gBar,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); barInvalidate(); } checkFull(); }
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
  float x=GET_X_LPARAM(l)/S,y=GET_Y_LPARAM(l)/S; if(cfg.edge)y+=(stripH()-shownPx)/S;
  if(m==msgCreated&&msgCreated){ if(tray::ownBroadcast())return 0; registered=false; shell::takeOver(); tray::explorerRestarted(); SetTimer(h,8,500,0); barInvalidate(); return 0; }
  if(m==msgHook&&msgHook){ int c=(int)w&0x7FFF; if(w==0x8006){ for(auto&a:apps)for(HWND q:a->wins)if(q==(HWND)l&&q!=fgWin){a->flash=true;barInvalidate();} } else if(c==1||c==2||c==6||c==13) SetTimer(h,5,40,0); return 0; }
  switch(m){
  case WM_APP+1: if(w)pend=false; if(dirty||w)frame(); return 0;
  case WM_ICONS: if(drainIcons())barInvalidate(); return 0;
  case WM_APP+2: if(w==ABN_POSCHANGED)barInvalidate(); return 0;
  case WM_APP+9: openSettings(); return 0;
  case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
  case WM_TIMER:
    if(w==11)checkInside(); if(w==2){ shell::keepHidden(); tray::keepFirst(); hoverTick(); if(tracking||popOpen()){ POINT p; GetCursorPos(&p); RECT r; GetWindowRect(h,&r); if(!PtInRect(&r,p)&&!popContains(p)&&popOpen()&&!popIsMenu()){ static DWORD out; DWORD n=GetTickCount(); if(!out||n-out>2000)out=n; if(n-out>350){ out=0; popClose(); } } } }
    if(w==3){ static wstring last; wstring n=fmtTime()+fmtDate(); if(shell::pollFast()|(n!=last)){ last=n; barInvalidate(); } track(); if(refreshApps())barInvalidate(); }
    if(w==4){ tray::prune(); if(shell::pollSlow())barInvalidate(); }
    if(w==12){ SetTimer(h,12,10*60*1000,0); if(cfg.autoUpdate)update::run(true); }
    if(w==5){ KillTimer(h,5); track(); if(refreshApps())barInvalidate(); }
    if(w==8){ KillTimer(h,8); appbar(); barInvalidate(); } if(w==9){ KillTimer(h,9); cfgSave(cfgPath()); }
    if(w==10){ KillTimer(h,10); appbar(); if(!fullscreen)SetWindowPos(h,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); }
    return 0;
  case WM_MOUSEMOVE:{ if(!tracking){ TRACKMOUSEEVENT t={sizeof t,TME_LEAVE,h,0}; TrackMouseEvent(&t); tracking=true; } checkInside();
    if(!downId.empty()&&(w&MK_LBUTTON)){ if(!dragging&&abs(GET_X_LPARAM(l)-downPt.x)>8*S&&downId[0]=='a'&&downId!="apps"){ dragging=true; SetCapture(h); popClose(); } if(dragging){ drag(x); return 0; } }
    Item* i=at(x,y); setHot(i?i->id:""); if(!i&&popOpen()&&!popIsMenu())popClose(); return 0; }
  case WM_MOUSELEAVE: tracking=false; checkInside(); if(!dragging)downId=""; setHot(""); barInvalidate(); return 0;
  case WM_LBUTTONDOWN:{ Item* i=at(x,y); downId=i?i->id:""; downPt={GET_X_LPARAM(l),GET_Y_LPARAM(l)}; barInvalidate(); return 0; }
  case WM_LBUTTONUP:{ if(dragging){ dragging=false; downId=""; ReleaseCapture(); savePinsFromApps(); barInvalidate(); return 0; } string d=downId; downId=""; Item* i=at(x,y); if(i&&i->id==d){ Item c=*i; click(c);} barInvalidate(); return 0; }
  case WM_MBUTTONUP:{ Item* i=at(x,y); if(i&&i->app)launchApp(i->app); else if(i&&i->kind=="volume"){ shell::toggleMute(); barInvalidate(); } return 0; }
  case WM_RBUTTONUP:{ POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)}; ClientToScreen(h,&p); Item* i=at(x,y); if(i){ Item c=*i; rclick(&c,p);} else rclick(0,p); return 0; }
  case WM_MOUSEWHEEL:{ POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)}; ScreenToClient(h,&p); Item* i=at(p.x/S,p.y/S); if(i&&i->kind=="volume"){ shell::setVolume(shell::st.vol+(GET_WHEEL_DELTA_WPARAM(w)>0?1:-1)*cfg.volumeStep/100.f); popTip(tipOf(*i),anchorOf(*i)); hotShown=true; barInvalidate(); } return 0; }
  case WM_DROPFILES:{ HDROP d=(HDROP)w; wchar_t b[1024]; UINT n=DragQueryFileW(d,~0u,0,0); for(UINT i=0;i<n;i++) if(DragQueryFileW(d,i,b,1024))pinFile(b); DragFinish(d); barInvalidate(); return 0; }
  case WM_DISPLAYCHANGE: case WM_DPICHANGED: barApply(); SetTimer(h,8,300,0); return 0;
  case WM_TIMECHANGE: barInvalidate(); return 0;
  case WM_HOTKEY: quitApp(); return 0;
  case WM_ENDSESSION: if(w){ cfgSave(cfgPath()); shell::restore(); } return 0;
  case WM_CLOSE: quitApp(); return 0;
  case WM_DESTROY:{ tray::stop(); APPBARDATA a={sizeof a}; a.hWnd=h; if(registered)SHAppBarMessage(ABM_REMOVE,&a); shell::restore(); PostQuitMessage(0); return 0; }
  }
  return DefWindowProcW(h,m,w,l);
}
bool barIdle(){ return !inside&&!popOpen()&&!dragging&&!fullscreen&&!settingsOpen(); }
void quitApp(){ cfgSave(cfgPath()); DestroyWindow(gBar); }
bool barCreate(){
  WNDCLASSW c={}; c.lpfnWndProc=proc; c.hInstance=gInst; c.hCursor=LoadCursor(0,IDC_ARROW); c.lpszClassName=L"BarsmithBar"; RegisterClassW(&c); monRect();
  gBar=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_ACCEPTFILES,L"BarsmithBar",L"Barsmith",WS_POPUP,mon.left,mon.bottom-48,mon.right-mon.left,48,0,0,gInst,0); if(!gBar)return false;
  S=GetDpiForWindow(gBar)/96.f; if(S<=0)S=1;
  for(auto&p:cfg.pins){ auto a=std::make_shared<App>(); a->aumid=p.aumid;a->exe=p.exe;a->name=p.name;a->launch=p.launch;a->pinned=true; apps.push_back(a); }
  refreshApps(); shell::pollFast(); shell::pollSlow(); fgWin=GetForegroundWindow();
  msgCreated=RegisterWindowMessageW(L"TaskbarCreated"); msgHook=RegisterWindowMessageW(L"SHELLHOOK"); RegisterShellHookWindow(gBar);
  animEv=CreateEventW(0,TRUE,FALSE,0); CloseHandle(CreateThread(0,0,pacer,0,0,0)); leftAt=GetTickCount(); shell::takeOver(); appbar(); frame(); tray::start(); SetTimer(gBar,11,30,0);
#ifdef BARSMITH_DEMO
  SetTimer(gBar,12,4000,0);
#else
  SetTimer(gBar,12,45000,0);
#endif
 ShowWindow(gBar,SW_SHOWNA);
  SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,0,winEvent,0,0,WINEVENT_OUTOFCONTEXT); SetWinEventHook(EVENT_OBJECT_SHOW,EVENT_OBJECT_SHOW,0,winEvent,0,0,WINEVENT_OUTOFCONTEXT);
  RegisterHotKey(gBar,1,MOD_CONTROL|MOD_ALT|MOD_SHIFT,'B');
  SetTimer(gBar,2,100,0); SetTimer(gBar,3,500,0); SetTimer(gBar,4,3000,0); SetTimer(gBar,10,1500,0); return true;
}
