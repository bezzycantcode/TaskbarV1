// The taskbar itself.
#include "app.h"
#include "extras.h"
#include <atomic>
int claudeLeft();
HWND gBar;
static Canvas cv; static float S=1; static bool dirty=true, inside=false, fullscreen=false, tracking=false; static bool registered=false;
struct Item{ string id; string kind,owner; RectF r; AppP app; HWND win=0; };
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

static wstring fmtTime(){ SYSTEMTIME t; GetLocalTime(&t); wchar_t b[64]=L""; if(!cfg.timeFormat.empty()&&GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,cfg.timeFormat.c_str(),b,64))return b; wstring f=cfg.clock24?L"HH:mm":L"h:mm"; if(cfg.seconds)f+=L":ss"; if(!cfg.clock24)f+=L" tt"; GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,f.c_str(),b,64); return b; }
static wstring fmtDate(){ SYSTEMTIME t; GetLocalTime(&t); wchar_t b[96]=L""; if(cfg.dateFormat.empty()||!GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,cfg.dateFormat.c_str(),b,96,0)) GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,DATE_SHORTDATE,&t,0,b,96,0); wstring r=b; if(cfg.showDay){ GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,L"ddd",b,96,0); r=wstring(b)+L" "+r; } return r; }
static int wt(){ return cfg.bold?700:400; }
static bool twoLine(){ return cfg.stack&&H()>=cfg.fontSize*2.5f+4; }
static wstring clockOne(){ return fmtTime()+(cfg.showDate?L"   "+fmtDate():L""); }
static wstring fmtDay(){ if(!cfg.dateFormat.empty())return fmtDate(); SYSTEMTIME t; GetLocalTime(&t); wchar_t b[64]=L""; GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,L"d MMM",b,64,0); return b; }
static wstring fmtWk(){ SYSTEMTIME t; GetLocalTime(&t); wchar_t b[64]=L""; GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,L"dddd",b,64,0); return b; }
static wstring shortDur(int s){ int m=s/60; return m<60?std::to_wstring(m)+L"m":std::to_wstring(m/60)+L"h "+std::to_wstring(m%60)+L"m"; }
static wstring pct(int v){ return std::to_wstring(v)+L"%"; }

static bool ease(float& v,float t,float tau=.055f){ if(!cfg.animate){ v=t; return false; } float d=t-v; if(fabsf(d)<.01f){ v=t; return false; } v+=d*(float)(1-exp(-dt*cfg.animSpeed/100/tau)); return true; }
static float textW(const wstring& t){ return gfx::measure(t,cfg.fontSize,wt(),cfg.font); }
static float baseW(const string& id){
  if(id=="start"||id=="search"||id=="taskview") return cfg.btnWidth; if(id=="media") return 90; if(id=="desktop") return 14; if(id=="tray") return 30; if(id=="settings"||id=="network") return 36;
  if(id=="volume") return 36+(cfg.volumeText?textW(L"100%"):0);
  if(id=="battery"){ if(shell::st.bat<0) return 0; return 38+(cfg.batteryText?textW(L"100%")+2:0); }
  if(id=="sysmon") return 78;
  if(id=="weather"){ auto w=weather::get(); return w.ok?40+textW(L"-00\u00b0"):38; } if(id=="notifications"||id=="shelf"||id=="brightness")return 36; if(id=="claude")return claudeLeft()?34+textW(L"4h 59m"):36; if(id=="screentime")return 36+(cfg.screentime?textW(L"10h 59m"):0);
  if(id=="nowplaying"){ auto n=media::get(); if(!n.on)return 38; return 46+std::max(60.f,std::min(150.f,std::max(gfx::measure(n.title,cfg.fontSize,600,cfg.font),textW(n.artist))))+34+(media::list().size()>1?28:0); }
  if(id=="clock"&&cfg.clockStyle!=1&&cfg.clockStyle!=2){ float b=cfg.fontSize*1.75f; if(cfg.clockStyle==0)return ceilf(gfx::measure(fmtTime(),b,700,cfg.font)/4)*4+20+(cfg.showDate?21+std::max(gfx::measure(fmtWk(),cfg.fontSize*.95f,700,cfg.font),gfx::measure(fmtDay(),cfg.fontSize*.95f,400,cfg.font)):0); if(cfg.clockStyle==3)return 46+std::max(gfx::measure(fmtTime(),cfg.fontSize*1.15f,700,cfg.font),cfg.showDate?textW(fmtDay()):0)+12; return 52+gfx::measure(fmtTime(),cfg.fontSize*1.5f,700,cfg.font)+10; }
  if(id=="clock"){ float w= cfg.showDate&&cfg.clockStyle==1&&twoLine()?std::max(textW(fmtTime()),textW(fmtDate())):textW(clockOne()); return ceilf(w/4)*4+20; }
  if(auto c=customOf(id)) return c->type==0?(c->label.empty()||styleOf(id).icon.size()?cfg.btnWidth:textW(c->label)+24):c->type==1?textW(c->label)+18:c->type==2?13:24;
  return 0; }
static float scaleOf(const string& id){ return cfg.glyph/100.f*styleOf(id).size/100.f; }
static float width(const string& id){ float b=baseW(id); if(!b)return 0; auto s=styleOf(id); float k=id=="clock"?styleOf(id).size/100.f:scaleOf(id); return std::max(6.f,b*k+s.extra+(s.label.empty()?0:textW(s.label)+8)); }
struct AB{ AppP a; HWND w; bool label; };
static bool placed(const vector<Group>& G,const string& id){ for(auto&g:G)for(auto&i:g.ids)if(i==id)return true; return false; }
static AppP appBy(const string& id){ for(auto&a:apps)if(appId(*a)==id)return a; return 0; }
static vector<AB> buttonsOf(const AppP& a){ vector<AB> v; if(a->wins.empty()||cfg.combine) v.push_back({a,0,cfg.labels&&!a->wins.empty()}); else for(HWND h:a->wins) v.push_back({a,h,cfg.labels!=0}); return v; }
static string hx(const void* p){ char b[32]; snprintf(b,32,"%p",p); return b; }
struct El{ string id; float x0,x1; }; struct GR{ int g; float x0,x1; vector<El> el; }; static vector<GR> grs;
static vector<Group> liveG; static bool useLive=false; static string dragId; static float dragX=0,grabDx=0; static AppP dragApp;
// Works out where every item goes. Groups hug the left, the centre or the right, or float exactly where they were dropped.
static void layout(const vector<Group>& G,const string& skip,vector<Item>& out,vector<GR>& gr){
  out.clear(); gr.clear(); vector<AB> ab; for(auto&a:apps){ string id=appId(*a); if(id==skip||placed(G,id))continue; for(auto&b:buttonsOf(a))ab.push_back(b); }
  auto bw=[&](const AB& b){ return b.label?(float)cfg.labelWidth:cfg.btnWidth*styleOf(appId(*b.a)).size/100.f; }; float want=0; for(auto&b:ab)want+=bw(b)+cfg.gap;
  auto single=[&](const string& id){ if(id.compare(0,4,"app:"))return width(id); AppP a=appBy(id); if(!a||id==skip)return 0.f; float w=0; for(auto&b:buttonsOf(a))w+=bw(b)+cfg.gap; return w-cfg.gap; };
  float full=(mon.right-mon.left)/S-2*cfg.marginX,other=0; int gaps=0; for(auto&g:G){ bool any=false; for(auto&w:g.ids)if(w!="apps"){ float q=single(w); if(q)other+=q+cfg.gap; any=true; } gaps+=any?10:0; }
  float room=std::max(60.f,full-other-cfg.pad*2-gaps-14),k=want>room?room/want:1,appW=std::max(0.f,want*k-cfg.gap*k); size_t N=G.size(); vector<float> gw(N,0),gx(N,0);
  for(size_t i=0;i<N;i++){ for(auto&w:G[i].ids){ float q=w=="apps"?appW:single(w); if(q)gw[i]+=q+cfg.gap; } if(gw[i])gw[i]-=cfg.gap; }
  vector<int> mid; for(size_t i=1;i<N;i++)if(i!=Z_RIGHT&&gw[i])mid.push_back(i); auto pos=[&](int i){ return i==Z_CENTER?500:G[i].pos; }; std::stable_sort(mid.begin(),mid.end(),[&](int a,int b){return pos(a)<pos(b);});
  if(cfg.fit){ float t=cfg.pad*2; int n=0; for(size_t i=0;i<N;i++)if(gw[i]){ t+=gw[i]; n++; } t+=std::max(0,n-1)*12; barW=std::min(full,std::max(t,60.f)); barX=cfg.marginX+(full-barW)/2; float x=barX+cfg.pad; vector<int> o={0}; o.insert(o.end(),mid.begin(),mid.end()); o.push_back(Z_RIGHT); for(int i:o)if(gw[i]){ gx[i]=x; x+=gw[i]+12; } }
  else { barW=full; barX=cfg.marginX; float L=barX+cfg.pad,R=barX+barW-cfg.pad; gx[0]=L; gx[Z_RIGHT]=R-gw[Z_RIGHT]; float lo=gw[0]?L+gw[0]+8:L; for(int i:mid){ gx[i]=std::max(lo,barX+barW*pos(i)/1000.f-gw[i]/2); lo=gx[i]+gw[i]+8; } float hi=gw[Z_RIGHT]?gx[Z_RIGHT]-8:R; for(int j=(int)mid.size()-1;j>=0;j--){ int i=mid[j]; gx[i]=std::max(L,std::min(gx[i],hi-gw[i])); hi=gx[i]-8; } }
  float y=cfg.edge?cfg.marginY:0;
  for(size_t i=0;i<N;i++){ GR r; r.g=i; r.x0=gx[i]; r.x1=gx[i]+gw[i]; float x=gx[i];
    auto putApps=[&](const vector<AB>& v,float kk){ for(auto&b:v){ float w=bw(b)*kk; Item it; it.id="a"+hx(b.a.get())+(b.w?hx(b.w):""); it.kind="app"; it.r=RC(x,y,w,H()); it.app=b.a; it.win=b.w; it.owner=appId(*b.a); out.push_back(it); x+=w+cfg.gap*kk; } };
    for(auto&w:G[i].ids){ float x0=x; if(w=="apps"){ if(ab.empty())continue; putApps(ab,k); r.el.push_back({w,x0,x-cfg.gap*k}); x=x0+appW+cfg.gap; continue; }
      float q=single(w); if(!q)continue; if(w.compare(0,4,"app:")==0){ AppP a=appBy(w); putApps(buttonsOf(a),1); r.el.push_back({w,x0,x-cfg.gap}); continue; }
      if(w=="media"){ const char* n[]={"mprev","mplay","mnext"}; for(int j=0;j<3;j++){ Item it; it.id=it.kind=n[j]; it.owner=w; it.r=RC(x+j*q/3,y,q/3,H()); out.push_back(it);} } else { Item it; it.id=it.owner=w; it.kind=customOf(w)?"custom":w; it.r=RC(x,y,q,H()); out.push_back(it); }
      r.el.push_back({w,x0,x0+q}); x+=q+cfg.gap; }
    gr.push_back(r); }
}
// Decides what dropping at cx would mean: into a group, into the app row, or a brand new spot of its own.
static void aim(float cx){
  vector<Group> base=cfg.groups; for(auto&g:base)g.ids.erase(std::remove(g.ids.begin(),g.ids.end(),dragId),g.ids.end()); for(size_t i=3;i<base.size();)if(base[i].ids.empty())base.erase(base.begin()+i);else i++;
  vector<Item> t; vector<GR> gr; layout(base,dragId,t,gr); useLive=true; liveG=base;
  for(auto&g:gr){ if(g.el.empty()||cx<g.x0-16||cx>g.x1+16)continue;
    if(dragApp) for(auto&e:g.el) if(e.id=="apps"&&cx>=e.x0-12&&cx<=e.x1+12){ App* before=0; for(auto&i:t) if(i.app&&!placed(base,i.owner)&&cx<(i.r.left+i.r.right)/2){ before=i.app.get(); break; } auto f=std::find(apps.begin(),apps.end(),dragApp); if(f!=apps.end())apps.erase(f); auto at=apps.end(); if(before)for(auto q=apps.begin();q!=apps.end();++q)if(q->get()==before){at=q;break;} apps.insert(at,dragApp); return; }
    size_t n=0; for(auto&e:g.el){ if(cx<(e.x0+e.x1)/2)break; n++; } auto&v=liveG[g.g].ids; auto it=n<g.el.size()?std::find(v.begin(),v.end(),g.el[n].id):v.end(); v.insert(it,dragId); return; }
  auto empty=[&](int g){ return gr[g].el.empty(); };
  if(cx<barX+50&&empty(0)){ liveG[0].ids.push_back(dragId); return; } if(cx>barX+barW-50&&empty(Z_RIGHT)){ liveG[Z_RIGHT].ids.push_back(dragId); return; } if(fabsf(cx-barX-barW/2)<26&&empty(Z_CENTER)){ liveG[Z_CENTER].ids.push_back(dragId); return; }
  Group g; g.pos=std::max(0,std::min(1000,(int)((cx-barX)/barW*1000+.5f))); g.ids={dragId}; liveG.push_back(g);
}
static bool appActive(const Item& i){ if(i.win) return i.win==fgWin; for(HWND h:i.app->wins) if(h==fgWin)return true; return false; }
static PixP picture(const wstring& p){ static std::map<wstring,PixP> c; auto i=c.find(p); if(i==c.end())i=c.insert({p,gfx::loadImage(p,128)}).first; return i->second; }
static void fitImage(const PixP& p,float cx,float cy,float n){ float k=n/std::max(p->w,p->h),w=p->w*k,h=p->h*k; gfx::image(p,RC(cx-w/2,cy-h/2,w,h)); }
static bool drawItem(Item& i,float dx,bool lifted){
  bool anim=false; auto st=styleOf(i.owner); float& h=hov[i.id]; if(ease(h,(lifted||i.id==hotId||(i.app&&popApp()==i.app.get()))?1:0))anim=true; float in=std::min(5.f,H()*.1f); RectF r=i.r; r.left+=dx; r.right+=dx; r.top+=in; r.bottom-=in; float cx=(r.left+r.right)/2,cy=(r.top+r.bottom)/2,fs=cfg.fontSize; Col fg=st.fg?st.fg:cfg.fg; float hz=1+cfg.hoverZoom/100.f*h; const Custom* cu=customOf(i.id);
  if(i.kind=="desktop"){ gfx::fill(RC(cx-1.5f,cy-H()*.17f,3,H()*.34f),1.5f,alpha(fg,.3f+.6f*h)); return anim; }
  if(cu&&cu->type==2){ gfx::fill(RC(cx-.75f,cy-H()*.2f,1.5f,H()*.4f),.75f,alpha(fg,.28f+.4f*h)); return anim; } if(cu&&cu->type==3){ if(lifted||h>.02f)gfx::stroke(r,cfg.btnRadius,alpha(fg,.25f*h),1); return anim; }
  if(st.bg)gfx::fill(r,cfg.btnRadius,st.bg); if(lifted)gfx::fill(r,cfg.btnRadius,alpha(cfg.accent,.30f));
  bool act=i.app&&appActive(i); if(act) gfx::fill(r,cfg.btnRadius,cfg.active); if(h>0) gfx::fill(r,cfg.btnRadius,alpha(cfg.hover,h)); if(i.app&&i.app->flash) gfx::fill(r,cfg.btnRadius,alpha(cfg.accent,.35f)); if(i.id==downId&&!dragging) gfx::fill(r,cfg.btnRadius,alpha(cfg.hover,.8f));
  if(i.app){ float ks=st.size/100.f; requestIcon(i.app,(int)roundf(cfg.iconSize*ks*(1+cfg.hoverZoom/100.f)*S)); bool lab=r.right-r.left>cfg.btnWidth*ks+4&&!i.app->wins.empty()&&cfg.labels; float z=std::min(cfg.iconSize*ks,std::min(H()-6,r.right-r.left-4)); float ic=lab?r.left+9+z/2:cx,zz=std::min(z*hz,H()-4),up=cfg.indicator?1:0; RectF q=RC(ic-zz/2,cy-zz/2-up,zz,zz); PixP own=st.icon.empty()?0:picture(st.icon);
    if(own)fitImage(own,ic,cy-up,zz); else if(i.app->icon) gfx::image(i.app->icon,q); else { gfx::fill(q,z*.28f,alpha(fg,.18f)); gfx::text(i.app->name.substr(0,1),q,z*.5f,fg,gfx::C,600); }
    if(lab){ wstring t=!st.label.empty()?st.label:i.win?winTitle(i.win):i.app->wins.size()==1?winTitle(i.app->wins[0]):i.app->name; gfx::text(t,RectF{ic+z/2+8,r.top,r.right-8,r.bottom},fs,fg,gfx::L,wt(),cfg.font); }
    int n=i.win?1:(int)i.app->wins.size(); float& w=ind[i.id]; if(ease(w,!n?0:act?1:.38f))anim=true;
    if(cfg.indicator&&w>.02f){ Col c=act||i.app->flash?cfg.accent:cfg.idle; float mh=cfg.markerH,t=cfg.edge?r.top+1:r.bottom-1-mh; if(cfg.indicator==3){ int k=std::min(3,std::max(1,n)); float d=mh*1.35f; for(int j=0;j<k;j++) gfx::circle(cx+(j-(k-1)/2.f)*d*1.6f,t+mh/2,d/2,c,true); } else { float l=cfg.indicator==2?(r.right-r.left)-cfg.btnRadius:cfg.markerW*w; gfx::fill(RC(cx-l/2,t,l,mh),mh/2,c); } }
    return anim; }
  // everything else is drawn at its natural size and then scaled
  float k=i.owner=="clock"?st.size/100.f:scaleOf(i.owner),b=i.owner=="media"?30:baseW(i.owner),lw=st.label.empty()||i.owner=="media"?0:textW(st.label)+8; float ox=r.left+((r.right-r.left)-b*k-lw)/2+b*k/2; if(lw)gfx::text(st.label,RC(ox+b*k/2-4,r.top,lw+4,r.bottom-r.top),fs,fg,gfx::L,wt(),cfg.font);
  float zk=k*(i.kind=="clock"||i.kind=="nowplaying"||i.kind=="sysmon"||(cu&&cu->type==1)?1:hz); float hh=(r.bottom-r.top)/k; cx=ox; r=RC(cx-b/2,cy-hh/2,b,hh); PixP own=st.icon.empty()?0:picture(st.icon); if(own){ fitImage(own,cx,cy,std::min(cfg.iconSize*zk*(i.kind=="start"||cu?1.f:.8f),H()-6)); return anim; }
  gfx::zoom(cx,cy,zk); Col acc=cfg.accent; if(st.fg&&i.kind=="start")cfg.accent=st.fg;
  if(i.kind=="start")icoStart(r,fg); else if(i.kind=="search")icoSearch(cx,cy,fg); else if(i.kind=="taskview")icoTask(cx,cy-1,fg); else if(i.kind=="tray")icoChev(cx,cy,fg); else if(i.kind=="network")icoWifi(cx,cy,fg); else if(i.kind=="settings")icoGear(cx,cy,fg);
  else if(i.kind=="volume"){ icoVol(r.left+18,cy,fg); if(cfg.volumeText) gfx::text(pct((int)roundf(shell::st.vol*100)),RectF{r.left+31,r.top,r.right+8,r.bottom},fs,fg,gfx::L,wt(),cfg.font); }
  else if(i.kind=="battery"){ icoBat(r.left+19,cy,fg); if(cfg.batteryText) gfx::text(pct(shell::st.bat),RectF{r.left+34,r.top,r.right+8,r.bottom},fs,fg,gfx::L,wt(),cfg.font); }
  else if(i.kind=="sysmon"){ auto row=[&](float yy,const wchar_t* n,int v){ gfx::text(n,RC(r.left+8,yy-7,26,14),9,alpha(fg,.75f),gfx::L,600); RectF t=RC(r.left+34,yy-2,36,4); gfx::fill(t,2,alpha(fg,.2f)); t.right=t.left+std::max(4.f,36*v/100.f); gfx::fill(t,2,v>85?0xFFE5484D:cfg.accent); }; row(cy-7,L"CPU",shell::st.cpu); row(cy+7,L"RAM",shell::st.ram); }
  else if(i.kind=="mprev"||i.kind=="mnext"){ float d=i.kind=="mnext"?1:-1; gfx::poly({{cx-4*d,cy-5},{cx+3*d,cy},{cx-4*d,cy+5}},fg,true); gfx::line(cx+5*d,cy-4.3f,cx+5*d,cy+4.3f,fg,1.6f); }
  else if(i.kind=="mplay"){ gfx::poly({{cx-7,cy-5},{cx,cy},{cx-7,cy+5}},fg,true); gfx::line(cx+3,cy-4.3f,cx+3,cy+4.3f,fg,1.9f); gfx::line(cx+7,cy-4.3f,cx+7,cy+4.3f,fg,1.9f); }
  else if(i.kind=="clock"&&cfg.clockStyle==0){ float big=fs*1.75f,tw=gfx::measure(fmtTime(),big,700,cfg.font); gfx::text(fmtTime(),RC(r.left+10,cy-big,tw+6,big*2),big,fg,gfx::L,700,cfg.font); if(cfg.showDate){ float x=r.left+10+tw+10; gfx::fill(RC(x,cy-fs*1.15f,2,fs*2.3f),1,cfg.accent); float l=fs*1.3f; gfx::text(fmtWk(),RC(x+10,cy-l,130,l),fs*.95f,fg,gfx::L,700,cfg.font); gfx::text(fmtDay(),RC(x+10,cy,130,l),fs*.95f,alpha(fg,.72f),gfx::L,400,cfg.font); } }
  else if(i.kind=="clock"&&cfg.clockStyle==3){ SYSTEMTIME t; GetLocalTime(&t); float x=r.left+22,R=13; gfx::circle(x,cy,R,alpha(fg,.14f),true); gfx::circle(x,cy,R,alpha(fg,.5f),false,1.3f); float m=(t.wMinute*6-90)*.01745f,hh=((t.wHour%12+t.wMinute/60.f)*30-90)*.01745f; gfx::line(x,cy,x+6.5f*cosf(hh),cy+6.5f*sinf(hh),fg,2.2f); gfx::line(x,cy,x+9.8f*cosf(m),cy+9.8f*sinf(m),cfg.accent,1.7f); float l=fs*1.35f; if(cfg.showDate){ gfx::text(fmtTime(),RC(r.left+43,cy-l,150,l),fs*1.15f,fg,gfx::L,700,cfg.font); gfx::text(fmtDay(),RC(r.left+43,cy,150,l),fs,alpha(fg,.72f),gfx::L,wt(),cfg.font); } else gfx::text(fmtTime(),RC(r.left+43,cy-l,150,l*2),fs*1.15f,fg,gfx::L,700,cfg.font); }
  else if(i.kind=="clock"&&cfg.clockStyle==4){ SYSTEMTIME t; GetLocalTime(&t); wchar_t b[32]=L""; GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,L"MMM",b,32,0); wstring mo=b; CharUpperBuffW(&mo[0],mo.size()); RectF q=RC(r.left+8,cy-17,34,34); gfx::fill(q,8,0xFFF7F8FA); gfx::clip(RC(q.left,q.top,34,12)); gfx::fill(RC(q.left,q.top,34,26),8,0xFFE5484D); gfx::unclip(); gfx::text(mo,RC(q.left,q.top,34,12),8,0xFFFFFFFF,gfx::C,700); gfx::text(std::to_wstring(t.wDay),RC(q.left,q.top+11,34,22),16,0xFF1B1D22,gfx::C,700); gfx::text(fmtTime(),RC(r.left+52,cy-18,150,36),fs*1.5f,fg,gfx::L,700,cfg.font); }
  else if(i.kind=="weather"){ auto w=weather::get(); weather::icon(w.ok?w.code:2,w.ok?w.day:true,r.left+19,cy,11.5f); if(w.ok)gfx::text(std::to_wstring((int)roundf(w.temp))+L"\u00b0",RectF{r.left+36,r.top,r.right+6,r.bottom},fs*1.08f,fg,gfx::L,600,cfg.font); }
  else if(i.kind=="notifications"){ gfx::poly({{cx-7,cy+4},{cx-5.2f,cy+1.5f},{cx-5.2f,cy-2},{cx-3.6f,cy-5.6f},{cx,cy-7.2f},{cx+3.6f,cy-5.6f},{cx+5.2f,cy-2},{cx+5.2f,cy+1.5f},{cx+7,cy+4},{cx-7,cy+4}},fg,false,1.6f); gfx::arc(cx,cy+5,2.4f,10,170,fg,1.6f); int n=notif::unread(); if(n){ wstring t=n>9?L"9+":std::to_wstring(n); float bw=n>9?18:14; gfx::fill(RC(cx+1,cy-12,bw,14),7,0xFFE5484D); gfx::text(t,RC(cx+1,cy-12,bw,14),9,0xFFFFFFFF,gfx::C,700); } }
  else if(i.kind=="shelf"){ gfx::stroke(RC(cx-6.5f,cy-6,13,14),3,fg,1.6f); gfx::fill(RC(cx-3.5f,cy-8.5f,7,4.5f),1.8f,fg); gfx::line(cx-3,cy,cx+3,cy,fg,1.4f); gfx::line(cx-3,cy+3.5f,cx+1.5f,cy+3.5f,fg,1.4f); }
  else if(i.kind=="brightness"){ gfx::circle(cx,cy,3.8f,fg,false,1.6f); for(int q=0;q<8;q++){ float a=q*.7854f; gfx::line(cx+6.4f*cosf(a),cy+6.4f*sinf(a),cx+8.4f*cosf(a),cy+8.4f*sinf(a),fg,1.6f); } }
  else if(i.kind=="screentime"){ float x=r.left+18; gfx::circle(x,cy,7.5f,alpha(fg,.3f),false,2.2f); float g=std::min(1.f,screentime::today()/28800.f); if(g>.01f)gfx::arc(x,cy,7.5f,-90,-90+359.f*g,cfg.accent,2.2f); gfx::line(x,cy-3.5f,x,cy,fg,1.6f); gfx::line(x,cy,x+2.6f,cy+1.6f,fg,1.6f); if(cfg.screentime)gfx::text(shortDur(screentime::today()),RectF{r.left+32,r.top,r.right+8,r.bottom},fs,fg,gfx::L,wt(),cfg.font); }
  else if(i.kind=="claude"){ int l=claudeLeft(); float x=l?r.left+17:cx; gfx::arc(x,cy+2,7.5f,160,380,alpha(fg,.3f),2.4f); if(l)gfx::arc(x,cy+2,7.5f,160,160+220*(1-l/18000.f)+1,cfg.accent,2.4f); float a=(160+220*(l?1-l/18000.f:.35f))*.01745f; gfx::line(x,cy+2,x+5*cosf(a),cy+2+5*sinf(a),fg,1.7f); if(l)gfx::text(shortDur(l),RectF{r.left+31,r.top,r.right+8,r.bottom},fs,fg,gfx::L,wt(),cfg.font); }
  else if(i.kind=="nowplaying"){ auto n=media::get(); float z=std::min(34.f,hh-6); if(!n.on){ gfx::circle(cx-4,cy+5,2.6f,fg,true); gfx::circle(cx+5,cy+3,2.6f,fg,true); gfx::line(cx-1.7f,cy+5,cx-1.7f,cy-5,fg,1.5f); gfx::line(cx+7.3f,cy+3,cx+7.3f,cy-7,fg,1.5f); gfx::line(cx-1.7f,cy-5,cx+7.3f,cy-7,fg,2); } else { RectF q=RC(r.left+6,cy-z/2,z,z); if(n.cover)gfx::imageRound(n.cover,q,7); else gfx::fill(q,7,alpha(fg,.18f)); float tx=q.right+8,many=media::list().size()>1?28:0,tw=r.right-36-many-tx,l=fs*1.32f; gfx::text(n.title,RC(tx,cy-l,tw,l),fs,fg,gfx::L,600,cfg.font); gfx::text(n.artist,RC(tx,cy,tw,l),fs*.94f,alpha(fg,.72f),gfx::L,400,cfg.font); if(many){ float sx=r.right-47; gfx::circle(sx,cy,12,alpha(fg,.14f),true); gfx::poly({{sx-3.6f,cy-2},{sx,cy-5.6f},{sx+3.6f,cy-2}},fg,false,1.5f); gfx::poly({{sx-3.6f,cy+2},{sx,cy+5.6f},{sx+3.6f,cy+2}},fg,false,1.5f); } float px=r.right-19; gfx::circle(px,cy,12,alpha(fg,.14f),true); if(n.playing){ gfx::fill(RC(px-4,cy-4.5f,2.8f,9),1,fg); gfx::fill(RC(px+1.2f,cy-4.5f,2.8f,9),1,fg); } else gfx::poly({{px-3,cy-5},{px+5,cy},{px-3,cy+5}},fg,true); } }
  else if(i.kind=="clock"){ if(cfg.showDate&&cfg.clockStyle==1&&twoLine()){ float l=fs*1.36f; gfx::text(fmtTime(),RC(r.left+6,cy-l,b-12,l),fs,fg,gfx::C,cfg.bold?700:600,cfg.font); gfx::text(fmtDate(),RC(r.left+6,cy,b-12,l),fs,alpha(fg,.78f),gfx::C,wt(),cfg.font);} else gfx::text(clockOne(),r,fs,fg,gfx::C,wt(),cfg.font); }
  else if(cu){ if(cu->label.empty()){ gfx::stroke(RC(cx-8,cy-8,16,16),5,fg,1.5f); gfx::line(cx-3,cy+3,cx+3,cy-3,fg,1.5f); gfx::line(cx-1.5f,cy-3,cx+3,cy-3,fg,1.5f); gfx::line(cx+3,cy+1.5f,cx+3,cy-3,fg,1.5f); } else gfx::text(cu->label,r,fs,fg,gfx::C,wt(),cfg.font); }
  cfg.accent=acc; gfx::offset(0,0); return anim; }
static bool draw(){
  bool anim=false; monRect(); int W=mon.right-mon.left,Hh=stripH(); if(!cv.begin(W,Hh,S))return false; gfx::clear(0); layout(useLive?liveG:cfg.groups,"",its,grs);
  float y=cfg.edge?cfg.marginY:0; RectF b=RC(barX,y,barW,H());
  if(cfg.gradient) gfx::gradient(b,cfg.radius,cfg.bg,cfg.bg2,false); else gfx::fill(b,cfg.radius,(cfg.bg>>24)?cfg.bg:0x01000000);
  if(cfg.gradient&&!(cfg.bg>>24)&&!(cfg.bg2>>24)) gfx::fill(b,cfg.radius,0x01000000); gfx::stroke(b,cfg.radius,cfg.border,cfg.borderW);
  static std::map<string,float> px; for(auto&i:its){ bool me=dragging&&i.owner==dragId; auto f=px.find(i.id); if(f==px.end()||!cfg.animate||slide==1)f=px.insert({i.id,i.r.left}).first,f->second=i.r.left; if(me){ float first=i.r.left; for(auto&j:its)if(j.owner==dragId){first=j.r.left;break;} f->second=dragX-grabDx+(i.r.left-first); continue; } if(ease(f->second,i.r.left,.07f))anim=true; if(drawItem(i,f->second-i.r.left,false))anim=true; }
  for(auto&i:its) if(dragging&&i.owner==dragId) if(drawItem(i,px[i.id]-i.r.left,true))anim=true;
  cv.end(); return anim;
}
// Sliding only shows more or less of the finished picture, so it costs almost nothing per frame.
static bool present(){
  bool hide=startmenu::blocked()||(cfg.autohide&&!inside&&!popOpen()&&!dragging&&!settingsOpen()&&(int)(GetTickCount()-leftAt)>cfg.hideDelay); float to=hide?1:0; double t=now();
  if(to!=slideTo){ slideFrom=slide; slideTo=to; slideAt=t-.008; }
  if(slide!=slideTo){ float k=cfg.animate?(float)std::min(1.0,(t-slideAt)/((slideTo?.28:.24)*100/cfg.animSpeed)):1; float e=slideTo?(k<.5f?4*k*k*k:1-powf(-2*k+2,3)/2):1-powf(1-k,4); slide=k>=1?slideTo:slideFrom+(slideTo-slideFrom)*e; }
  int W=cv.w,Hh=cv.h; int vis=(int)roundf(Hh*(1-slide)); HDC from=cv.dc; if(vis<3){ vis=3; if(strip.begin(W,3,S)){ gfx::clear(0); gfx::fill(RC(barX,0,barW,3),0,0x01000000); strip.end(); from=strip.dc; } } shownPx=vis;
  POINT src={0,cfg.edge&&from==cv.dc?Hh-vis:0},dst={mon.left,cfg.edge?mon.top:mon.bottom-vis}; SIZE sz={W,vis}; BLENDFUNCTION bf={AC_SRC_OVER,0,255,AC_SRC_ALPHA}; UpdateLayeredWindow(gBar,0,&dst,&sz,from,&src,0,&bf,ULW_ALPHA);
  return slide!=slideTo;
}
static bool contentAnim=false;
static void frame(){ double t=now(); dt=t-lastFrame; if(dt>.05)dt=.016; lastFrame=t; if(dirty||contentAnim||!cv.dc){ dirty=false; contentAnim=draw(); } bool a=present(); bool p=popFrame(); if(a||contentAnim||p) SetEvent(animEv); else ResetEvent(animEv); }
// Where the mouse really is decides whether the bar is wanted; checked often so it reacts at once.
void barKick(){ if(animEv)SetEvent(animEv); }
static void checkInside(){ POINT p; GetCursorPos(&p); int h=slide>.5f&&slideTo?3:stripH(); bool in=p.x>=mon.left&&p.x<mon.right&&(cfg.edge?p.y>=mon.top&&p.y<mon.top+h:p.y<mon.bottom&&p.y>=mon.bottom-h)&&!fullscreen; if(in!=inside){ inside=in; if(!in)leftAt=GetTickCount(); } startmenu::check(); if(startmenu::blocked()!=(slideTo==1)&&startmenu::blocked())frame(); if(cfg.autohide&&!startmenu::blocked()&&(inside||popOpen()||settingsOpen()||dragging)!=(slideTo==0))frame(); }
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
  if(i.app)return i.win?winTitle(i.win):i.app->name; if(i.kind=="start")return L"Start"; if(i.kind=="search")return L"Search"; if(i.kind=="taskview")return L"Task view"; if(i.kind=="tray")return L"Show hidden icons"; if(i.kind=="settings")return L"Barsmith settings"; if(auto c=customOf(i.id))return c->type==0?(c->label.empty()?c->target:c->label):L""; if(i.kind=="desktop")return L"Show desktop";
  if(i.kind=="network")return s.wifi>=0?s.ssid+L"  "+pct(s.wifi):s.net?L"Connected":L"No internet"; if(i.kind=="volume")return !s.audio?L"No audio device":s.muted?L"Muted":L"Volume "+pct((int)roundf(s.vol*100)); if(i.kind=="battery")return pct(s.bat)+(s.charging?L", plugged in":L" remaining"); if(i.kind=="sysmon")return L"Processor "+pct(s.cpu)+L", memory "+pct(s.ram);
  if(i.kind=="clock"){ wchar_t b[120]; SYSTEMTIME t; GetLocalTime(&t); GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,DATE_LONGDATE,&t,0,b,120,0); return b; } if(i.kind=="weather"){ auto w=weather::get(); return w.ok?cfg.town+L": "+weather::words(w.code):L"Weather"; } if(i.kind=="notifications")return L"Notifications"; if(i.kind=="shelf")return L"Shelf"; if(i.kind=="brightness"){ int b=power::level(); return b<0?L"Brightness":L"Brightness "+pct(b); } if(i.kind=="screentime")return L"Screen time today"; if(i.kind=="claude")return L"Claude limit"; if(i.kind=="nowplaying"){ auto n=media::get(); return n.on?n.source+L": "+n.title+(n.artist.empty()?L"":L" \u2013 "+n.artist):L"Nothing playing"; } if(i.kind=="mprev")return L"Previous"; if(i.kind=="mnext")return L"Next"; if(i.kind=="mplay")return L"Play / pause"; return L""; }
static void hoverTick(){ if(hotId.empty()||hotShown||dragging||!downId.empty()||popIsMenu())return; if(GetTickCount()-hotAt<(DWORD)(popOpen()?120:420))return; hotShown=true; for(auto&i:its) if(i.id==hotId){ if(i.app&&!i.app->wins.empty()&&cfg.previews) popPreview(i.app,anchorOf(i)); else if(cfg.tooltips){ wstring t=tipOf(i); if(!t.empty())popTip(t,anchorOf(i)); } break; } }
static void setHot(const string& id){ if(id==hotId)return; hotId=id; hotAt=GetTickCount(); hotShown=false; barInvalidate(); }
static void barMenu(POINT a){ popMenu({{L"Barsmith settings",[]{openSettings();}},{L"Task Manager",[]{ShellExecuteW(0,0,L"taskmgr.exe",0,0,SW_SHOW);}},{L"Show desktop",[]{shell::combo({VK_LWIN,'D'});}},{L"",0,true},{L"Exit and bring back Windows taskbar",[]{quitApp();}}},a); }
static void runTarget(const wstring& t){ if(t.empty())return; HANDLE h=CreateThread(0,0,[](void* p)->DWORD{ wstring* s=(wstring*)p; CoInitializeEx(0,COINIT_APARTMENTTHREADED); ShellExecuteW(0,0,s->c_str(),0,0,SW_SHOWNORMAL); CoUninitialize(); delete s; return 0; },new wstring(t),0,0); if(h)CloseHandle(h); }
static void click(const Item& i,float x,float y){
  popClose(); hotShown=true; string k=i.kind;
  if(i.app){ AppP a=i.app; a->flash=false; if(GetKeyState(VK_SHIFT)<0||a->wins.empty()){ launchApp(a); return; } HWND t=i.win?i.win:a->wins.size()==1?a->wins[0]:0;
    if(t){ if(t==fgWin&&!IsIconic(t)) ShowWindowAsync(t,SW_MINIMIZE); else activateWin(t); } else popPreview(a,anchorOf(i)); return; }
  if(auto c=customOf(i.id)){ if(!c->target.empty())runTarget(c->target); else if(c->type==0)openSettings(4,i.id); return; }
  if(k=="nowplaying"&&x>i.r.right-36*scaleOf("nowplaying")&&media::get().on){ media::toggle(); return; }
  if(k=="nowplaying"&&media::list().size()>1&&x>i.r.right-64*scaleOf("nowplaying")){ media::cycle(1); return; }
  if(k=="start"){ if(cfg.ownStart)popPanel("start",anchorOf(i)); else shell::combo({VK_LWIN}); } else if(k=="taskview")shell::combo({VK_LWIN,VK_TAB}); else if(k=="desktop")shell::combo({VK_LWIN,'D'});
  else if(k=="network"||k=="volume"||k=="battery"||k=="sysmon"||k=="search"||k=="nowplaying"||k=="weather"||k=="notifications"||k=="screentime"||k=="shelf"||k=="brightness"||k=="claude")popPanel(k,anchorOf(i));
  else if(k=="clock"){ float f=(x-i.r.left)/(i.r.right-i.r.left); bool date=cfg.clockStyle==4?f<.45f:cfg.showDate&&(cfg.clockStyle==3?f>.38f&&y>(i.r.top+i.r.bottom)/2:cfg.clockStyle==1&&twoLine()?y>(i.r.top+i.r.bottom)/2:f>.55f); popPanel(date?"calendar":"time",anchorOf(i)); }
  else if(k=="tray")popTray(anchorOf(i)); else if(k=="settings")openSettings();
  else if(k=="mprev")shell::combo({VK_MEDIA_PREV_TRACK}); else if(k=="mnext")shell::combo({VK_MEDIA_NEXT_TRACK}); else if(k=="mplay")shell::combo({VK_MEDIA_PLAY_PAUSE});
}
static void rclick(Item* i,POINT p){
  hotShown=true; if(!i){ barMenu(POINT{p.x,cfg.edge?mon.top+stripH():mon.bottom-stripH()}); return; } string own=i->owner; vector<MenuItem> m;
  if(i->app){ AppP a=i->app; HWND one=i->win; m.push_back({a->name.empty()?L"Open":a->name,[a]{launchApp(a);}}); m.push_back({L"Run as administrator",[a]{launchApp(a,true);}}); m.push_back({L"",0,true});
    m.push_back({a->pinned?L"Unpin from taskbar":L"Pin to taskbar",[a]{ a->pinned=!a->pinned; savePinsFromApps(); refreshApps(); barInvalidate(); }});
    if(cfgWhere(own)>=0)m.push_back({L"Move back to the other apps",[own]{ cfgRemove(own); cfgSaveSoon(); barInvalidate(); }}); m.push_back({L"Customise this button",[own]{openSettings(4,own);}});
    if(!a->wins.empty()) m.push_back({one||a->wins.size()==1?L"Close window":L"Close all windows",[a,one]{ if(one)PostMessageW(one,WM_SYSCOMMAND,SC_CLOSE,0); else for(HWND h:a->wins)PostMessageW(h,WM_SYSCOMMAND,SC_CLOSE,0); }}); }
  else { if(i->kind=="start")m.push_back({L"Open the Windows Start menu",[]{shell::combo({VK_LWIN});}}); if(i->kind=="start")m.push_back({L"Windows power menu",[]{shell::combo({VK_LWIN,'X'});}}); if(i->kind=="nowplaying"){ auto v=media::list(); for(auto&q:v){ wstring key=q.key,t=q.source+L": "+q.title.substr(0,34); m.push_back({(q.playing?L"Pause ":L"Play ")+t,[key]{ media::toggle(key); }}); } if(v.size()>1)m.push_back({L"Pause everything",[]{ for(auto&q:media::list())if(q.playing)media::toggle(q.key); }}); if(!v.empty())m.push_back({L"",0,true}); } if(i->kind=="volume")m.push_back({shell::st.muted?L"Unmute":L"Mute",[]{shell::toggleMute(); barInvalidate();}});
    m.push_back({L"Customise "+itemName(own),[own]{openSettings(4,own);}}); m.push_back({L"Remove from the bar",[own]{ cfgRemove(own); cfgSaveSoon(); barInvalidate(); settingsInvalidate(); }}); m.push_back({L"",0,true}); m.push_back({L"Barsmith settings",[]{openSettings();}}); }
  popMenu(m,anchorOf(*i));
}
static void drag(float x){ dragX=x; vector<Item> t; float w=0; for(auto&i:its)if(i.owner==dragId)w=std::max(w,i.r.right); float first=1e9; for(auto&i:its)if(i.owner==dragId)first=std::min(first,i.r.left); aim(x-grabDx+(w-first)/2); barInvalidate(); }
static void dropped(){ if(useLive)cfg.groups=liveG; useLive=false; dragging=false; dragApp=0; dragId=""; downId=""; savePinsFromApps(); cfgSaveSoon(); settingsInvalidate(); barInvalidate(); }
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
  case WM_ICONS: if(drainIcons()){ barInvalidate(); popRedraw(); } return 0;
  case WM_APP+2: if(w==ABN_POSCHANGED)barInvalidate(); return 0;
  case WM_APP+9: openSettings(); return 0;
  case WM_APP+20:{ POINT a={(mon.left+mon.right)/2,cfg.edge?mon.top+stripH():mon.bottom-stripH()}; for(auto&i:its)if(i.kind=="start")a=anchorOf(i); if(popOpen()){ popClose(); if(popJustClosed("start"))return 0; } popPanel("start",a); return 0; }
  case WM_CLIPBOARDUPDATE: shelf::onClipboard(); return 0;
  case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
  case WM_TIMER:
    if(w==11)checkInside(); if(w==2){ shell::keepHidden(); tray::keepFirst(); hoverTick(); if(tracking||popOpen()){ POINT p; GetCursorPos(&p); RECT r; GetWindowRect(h,&r); if(!PtInRect(&r,p)&&!popContains(p)&&popOpen()&&!popIsMenu()){ static DWORD out; DWORD n=GetTickCount(); if(!out||n-out>2000)out=n; if(n-out>350){ out=0; popClose(); } } } }
    if(w==3){ static wstring last; wstring n=fmtTime()+fmtDate(); panelTick(); if(shell::pollFast()|(n!=last)){ last=n; barInvalidate(); } track(); if(refreshApps())barInvalidate(); }
    if(w==4){ tray::prune(); if(shell::pollSlow())barInvalidate(); }
    if(w==14){ if(cfg.screentime)screentime::tick(); static int n; if(++n%30==0){ if(!cfg.lat.empty())weather::tick(); if(cfgWhere("screentime")>=0||cfgWhere("claude")>=0)barInvalidate(); } }
    if(w==13){ extern void ringTick(); ringTick(); }
    if(w==12){ SetTimer(h,12,10*60*1000,0); if(cfg.autoUpdate)update::run(true); }
    if(w==5){ KillTimer(h,5); track(); if(refreshApps())barInvalidate(); }
    if(w==8){ KillTimer(h,8); appbar(); barInvalidate(); } if(w==9){ KillTimer(h,9); cfgSave(cfgPath()); }
    if(w==10){ KillTimer(h,10); appbar(); if(!fullscreen)SetWindowPos(h,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); }
    return 0;
  case WM_MOUSEMOVE:{ if(!tracking){ TRACKMOUSEEVENT t={sizeof t,TME_LEAVE,h,0}; TrackMouseEvent(&t); tracking=true; } checkInside();
    if(!downId.empty()&&(w&MK_LBUTTON)){ if(!dragging&&abs(GET_X_LPARAM(l)-downPt.x)>7*S){ Item* s0=0; for(auto&q:its)if(q.id==downId)s0=&q; if(s0){ dragId=s0->owner; dragApp=s0->app; float first=1e9; for(auto&q:its)if(q.owner==dragId)first=std::min(first,q.r.left); grabDx=downPt.x/S-first; dragging=true; SetCapture(h); popClose(); } } if(dragging){ drag(x); return 0; } }
    Item* i=at(x,y); setHot(i?i->id:""); if(!i&&popOpen()&&!popIsMenu())popClose(); return 0; }
  case WM_CAPTURECHANGED: if(dragging)dropped(); return 0;
  case WM_MOUSELEAVE: tracking=false; checkInside(); if(!dragging)downId=""; setHot(""); barInvalidate(); return 0;
  case WM_LBUTTONDOWN:{ Item* i=at(x,y); downId=i?i->id:""; downPt={GET_X_LPARAM(l),GET_Y_LPARAM(l)}; barInvalidate(); return 0; }
  case WM_LBUTTONUP:{ if(dragging){ dropped(); ReleaseCapture(); checkInside(); return 0; } string d=downId; downId=""; Item* i=at(x,y); if(i&&i->id==d){ Item c=*i; click(c,x,y);} barInvalidate(); return 0; }
  case WM_MBUTTONUP:{ Item* i=at(x,y); if(i&&i->app)launchApp(i->app); else if(i&&i->kind=="volume"){ shell::toggleMute(); barInvalidate(); } return 0; }
  case WM_RBUTTONUP:{ POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)}; ClientToScreen(h,&p); Item* i=at(x,y); if(i){ Item c=*i; rclick(&c,p);} else rclick(0,p); return 0; }
  case WM_MOUSEWHEEL:{ POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)}; ScreenToClient(h,&p); Item* i=at(p.x/S,p.y/S); if(i&&i->kind=="nowplaying"&&media::list().size()>1){ media::cycle(GET_WHEEL_DELTA_WPARAM(w)>0?-1:1); return 0; } if(i&&i->kind=="brightness"){ int b=power::level(); if(b>=0){ if(popIsMenu())popClose(); power::want(b+(GET_WHEEL_DELTA_WPARAM(w)>0?5:-5)); popTip(tipOf(*i),anchorOf(*i)); hotShown=true; } return 0; } if(i&&i->kind=="volume"){ if(popIsMenu())popClose(); shell::setVolume(shell::st.vol+(GET_WHEEL_DELTA_WPARAM(w)>0?1:-1)*cfg.volumeStep/100.f); popTip(tipOf(*i),anchorOf(*i)); hotShown=true; barInvalidate(); } return 0; }
  case WM_DROPFILES:{ HDROP d=(HDROP)w; wchar_t b[1024]; UINT n=DragQueryFileW(d,~0u,0,0); for(UINT i=0;i<n;i++) if(DragQueryFileW(d,i,b,1024))pinFile(b); DragFinish(d); barInvalidate(); return 0; }
  case WM_DISPLAYCHANGE: case WM_DPICHANGED: barApply(); SetTimer(h,8,300,0); return 0;
  case WM_TIMECHANGE: barInvalidate(); return 0;
  case WM_HOTKEY: quitApp(); return 0;
  case WM_ENDSESSION: if(w){ screentime::flush(); cfgSave(cfgPath()); shell::restore(); } return 0;
  case WM_CLOSE: quitApp(); return 0;
  case WM_DESTROY:{ tray::stop(); APPBARDATA a={sizeof a}; a.hWnd=h; if(registered)SHAppBarMessage(ABM_REMOVE,&a); shell::restore(); PostQuitMessage(0); return 0; }
  }
  return DefWindowProcW(h,m,w,l);
}
bool barIdle(){ return !inside&&!popOpen()&&!dragging&&!fullscreen&&!settingsOpen(); }
void quitApp(){ screentime::flush(); cfgSave(cfgPath()); DestroyWindow(gBar); }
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
 ShowWindow(gBar,SW_SHOWNA); startmenu::start(); media::start(); spotify::start(); notif::start(); finder::start(); screentime::start(); devices::start(); power::refreshLevel(); AddClipboardFormatListener(gBar); SetTimer(gBar,14,1000,0); if(!cfg.lat.empty())weather::tick();
  SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,0,winEvent,0,0,WINEVENT_OUTOFCONTEXT); SetWinEventHook(EVENT_OBJECT_SHOW,EVENT_OBJECT_SHOW,0,winEvent,0,0,WINEVENT_OUTOFCONTEXT);
  RegisterHotKey(gBar,1,MOD_CONTROL|MOD_ALT|MOD_SHIFT,'B');
  SetTimer(gBar,2,100,0); SetTimer(gBar,3,500,0); SetTimer(gBar,4,3000,0); SetTimer(gBar,10,1500,0); return true;
}
