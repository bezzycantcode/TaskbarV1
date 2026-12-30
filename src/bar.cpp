#include <set>
// The taskbar itself.

#include "tiles.h"
#include <atomic>
#include <thread>
int claudeLeft();
HWND gBar,gUi; // gBar = the main bar, which owns timers and messages; gUi = the bar a pop-up belongs to
static HWND cur; static HMONITOR hmon; static HWND fsWin; static std::atomic<unsigned> gen{1}; static unsigned drawn=0; static float maxS=1; static std::map<string,float> px;
static Canvas cv; static float S=1; static bool inside=false, fullscreen=false, tracking=false; static bool registered=false;
struct Item{ string id; string kind,owner; RectF r; AppP app; HWND win=0; };
static std::map<string,float> join; static vector<Item> its; static std::map<string,float> hov,ind; static string hotId; static DWORD hotAt; static bool hotShown;
static string downId; static POINT downPt; static bool dragging=false; static float slide=0,slideFrom=0,slideTo=0; static double slideAt=0,lastFrame=0,dt=.016; static DWORD leftAt=0; static Canvas strip; static int shownPx=0;
static std::atomic<bool> pend{false}; static HANDLE animEv;
static double now(){ static LARGE_INTEGER f; LARGE_INTEGER c; if(!f.QuadPart)QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart/f.QuadPart; }
// One frame per screen refresh: this thread sleeps until the screen has just updated, then asks for the next frame.
static DWORD WINAPI pacer(void*){ for(;;){ WaitForSingleObject(animEv,INFINITE); double t=now(); if(FAILED(DwmFlush())||now()-t<.001)Sleep(7); if(!pend.exchange(true))PostMessageW(gBar,WM_APP+1,1,0); } }
static float barX,barW; static HWND fgWin; static UINT msgCreated,msgHook; static PixP startPix; static wstring startPixPath;
static RECT mon; static RectF deskR;
void barInvalidate(){ gen++; if(gBar) PostMessageW(gBar,WM_APP+1,0,0); }
static float H(){ return cfg.height; }
static int stripH(){ return (int)ceilf((cfg.height+cfg.marginY)*S); }
static bool screenOf(HMONITOR h,MONITORINFO& m){
#ifdef BARSMITH_DEMO
  if(getenv("TWO")){ GetMonitorInfoW(MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY),&m); LONG c=m.rcMonitor.right/2; if(h==(HMONITOR)0x7777)m.rcMonitor.left=c; else m.rcMonitor.right=c; return true; }
#endif
  return GetMonitorInfoW(h,&m)!=0; }
static void monRect(){ MONITORINFO m={sizeof m}; if(screenOf(hmon?hmon:MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY),m))mon=m.rcMonitor; }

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
static void gearChip(float x,float y,Col back,Col c){ gfx::fill(RC(x-13.5f,y-13.5f,27,27),7,back); icoGear(x,y,c); }
static void winSettings(){ std::thread([]{ CoInitializeEx(0,COINIT_APARTMENTTHREADED); ShellExecuteW(0,0,L"ms-settings:",0,0,SW_SHOWNORMAL); CoUninitialize(); }).detach(); }

static wstring fmtTime(){ SYSTEMTIME t; GetLocalTime(&t); wchar_t b[64]=L""; if(!cfg.timeFormat.empty()&&GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,cfg.timeFormat.c_str(),b,64))return b; wstring f=cfg.clock24?L"HH:mm":L"h:mm"; if(cfg.seconds)f+=L":ss"; if(!cfg.clock24)f+=L" tt"; GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,f.c_str(),b,64); return b; }
static wstring fmtDate(){ SYSTEMTIME t; GetLocalTime(&t); wchar_t b[96]=L""; if(cfg.dateFormat.empty()||!GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,cfg.dateFormat.c_str(),b,96,0)) GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,DATE_SHORTDATE,&t,0,b,96,0); wstring r=b; if(cfg.showDay){ GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,L"ddd",b,96,0); r=wstring(b)+L" "+r; } return r; }
static int wt(){ return cfg.bold?700:400; }
static bool twoLine(){ return cfg.stack&&H()>=cfg.fontSize*2.5f+4; }
static wstring clockOne(){ return fmtTime()+(cfg.showDate?L"   "+fmtDate():L""); }
static wstring fmtDay(){ if(!cfg.dateFormat.empty())return fmtDate(); SYSTEMTIME t; GetLocalTime(&t); wchar_t b[64]=L""; GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,L"d MMM",b,64,0); return b; }
// The date for the clock that already spells out the day above it: the same date style, without "Mon" in it.
static wstring fmtDayOnly(){ wstring f=cfg.dateFormat,o; if(f.empty())return fmtDay(); bool q=false; for(size_t k=0;k<f.size();){ if(f[k]==L'\'')q=!q; size_t e=k; while(!q&&e<f.size()&&f[e]==L'd')e++; if(e-k>=3){ k=e; while(k<f.size()&&wcschr(L" ,.-/",f[k]))k++; continue; } if(e==k)e++; o+=f.substr(k,e-k); k=e; } while(!o.empty()&&wcschr(L" ,-/",o.back()))o.pop_back(); SYSTEMTIME t; GetLocalTime(&t); wchar_t b[96]=L""; if(o.empty()||!GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,o.c_str(),b,96,0))GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,L"d MMM",b,96,0); return b; }
static wstring fmtWk(){ SYSTEMTIME t; GetLocalTime(&t); wchar_t b[64]=L""; GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,L"dddd",b,64,0); return b; }
static wstring shortDur(int s){ int m=s/60; return m<60?std::to_wstring(m)+L"m":std::to_wstring(m/60)+L"h "+std::to_wstring(m%60)+L"m"; }
static wstring pct(int v){ return std::to_wstring(v)+L"%"; }

std::atomic<bool> gMediaKeys{false}; static int npHot=0; // which part of the music widget the mouse is on
static bool ease(float& v,float t,float tau=.055f){ if(!cfg.animate){ v=t; return false; } float d=t-v; if(fabsf(d)<.01f){ v=t; return false; } v+=d*(float)(1-exp(-dt*cfg.animSpeed/100/tau)); return true; }
static float textW(const wstring& t){ return gfx::measure(t,cfg.fontSize,wt(),cfg.font); }
// What the music widget shows: the song, or the playlist that played last, ready to carry on.
static const float NPB=28; struct Music{ bool on=false,live=false,playing=false,prev=false,next=false,many=false; wstring title,sub; PixP cover; float at=-1; };
static Music music(){ Music m; auto n=media::get(); if(n.on){ m.on=m.live=true; m.playing=n.playing; m.prev=n.canPrev; m.next=n.canNext; m.title=n.title.empty()?n.source:n.title; m.sub=n.artist; m.cover=n.cover; if(n.len>0)m.at=(float)std::min(1.0,n.pos/n.len); m.many=media::list().size()>1; return m; } static const auto none=spotify::Last(); auto l=spotify::get().on?spotify::last():none; if(l.uri.empty())return m; m.on=true; m.title=l.name; m.sub=L"Play it again"; m.cover=spotify::cover(l.art.empty()?l.song.img:l.art); return m; }
static float baseW(const string& id){
  if(id=="start"||id=="search"||id=="taskview") return cfg.btnWidth; if(id=="media") return 90; if(id=="desktop") return 14; if(id=="tray") return 30; if(id=="laptop"||id=="settings")return 38; if(id=="network") return 36;
  if(id=="volume") return 36+(cfg.volumeText?textW(L"100%"):0);
  if(id=="battery"){ if(shell::st.bat<0) return 0; return 38+(cfg.batteryText?textW(L"100%")+2:0); }
  if(id=="sysmon") return 78;
  if(id=="weather"){ auto w=weather::get(); return w.ok?40+textW(L"-00\u00b0"):38; } if(id=="notifications"||id=="shelf"||id=="brightness"||id=="notes"||id=="todo")return 36; if(id=="claude")return claudeLeft()?34+textW(L"4h 59m"):36; if(id=="screentime")return 36+(cfg.screentime?textW(L"10h 59m"):0);
  if(id=="nowplaying"){ auto q=music(); if(!q.on)return 38; float t=cfg.spText?8+cfg.fontSize*11.5f:0; /* always the same, so the buttons stay under the mouse when the song changes */ return 6+34+t+6+3*NPB+4+(q.many?24:0); }
  if(id=="clock"&&cfg.clockStyle!=1&&cfg.clockStyle!=2){ float b=cfg.fontSize*1.75f; if(cfg.clockStyle==0)return ceilf(gfx::measure(fmtTime(),b,700,cfg.font)/4)*4+20+(cfg.showDate?21+std::max(gfx::measure(fmtWk(),cfg.fontSize*.95f,700,cfg.font),gfx::measure(fmtDayOnly(),cfg.fontSize*.95f,400,cfg.font)):0); if(cfg.clockStyle==3)return 46+std::max(gfx::measure(fmtTime(),cfg.fontSize*1.15f,700,cfg.font),cfg.showDate?textW(fmtDay()):0)+12; return 52+gfx::measure(fmtTime(),cfg.fontSize*1.5f,700,cfg.font)+10; }
  if(id=="clock"){ float w= cfg.showDate&&cfg.clockStyle==1&&twoLine()?std::max(textW(fmtTime()),textW(fmtDate())):textW(clockOne()); return ceilf(w/4)*4+20; }
  if(auto t=tileOf(id)){ float w=t->width(H()); return w>0?w+(cfg.tiles?16:8):0; } if(auto c=customOf(id)) return c->type==0?(c->label.empty()||styleOf(id).icon.size()?cfg.btnWidth:textW(c->label)+24):c->type==1?textW(c->label)+18:c->type==2?13:24;
  return 0; }
static float scaleOf(const string& id){ return cfg.glyph/100.f*styleOf(id).size/100.f; }
static float width(const string& id){ float b=baseW(id); if(!b)return 0; if(cfg.tiles&&(tileOf(id)||id=="clock"||id=="nowplaying"||id=="sysmon"||id=="screentime"||id=="weather"||id=="claude"))b+=cfg.tileGap+(id=="clock"?4:0); auto s=styleOf(id); float k=id=="clock"?styleOf(id).size/100.f:scaleOf(id); return std::max(6.f,b*k+s.extra+(s.label.empty()?0:textW(s.label)+8)); }
struct AB{ AppP a; HWND w; bool label; };
static bool placed(const vector<Group>& G,const string& id){ for(auto&g:G)for(auto&i:g.ids)if(i==id)return true; return false; }
static AppP appBy(const string& id){ for(auto&a:apps)if(appId(*a)==id)return a; return 0; }
static bool moveBar=false; // the empty part of the bar is held, to carry it to the other edge
static AppP foldInto,foldNear; static DWORD nearAt=0,restAt=0; static float restX=-1e6; // while dragging: the app or folder the dragged one will join, and the one the mouse is resting on
static bool kidFlash(const App& f){ for(auto&a:folderApps(f))if(a->flash)return true; return false; }
static vector<AB> buttonsOf(const AppP& a){ vector<AB> v; if(a->wins.empty()||cfg.combine) v.push_back({a,0,cfg.labels&&!a->wins.empty()}); else for(HWND h:a->wins) v.push_back({a,h,cfg.labels!=0}); return v; }
static string hx(const void* p){ char b[32]; snprintf(b,32,"%p",p); return b; }
struct El{ string id; float x0,x1; }; struct GR{ int g; float x0,x1; vector<El> el; }; static vector<GR> grs;
static vector<Group> liveG; static bool useLive=false; static string dragId; static float dragX=0,grabDx=0; static AppP dragApp;
static std::set<string> noRoom; // live widgets that do not fit right now
// Works out where every item goes. Groups hug the left, the centre or the right, or float exactly where they were dropped.
static void layout(const vector<Group>& G,const string& skip,vector<Item>& out,vector<GR>& gr){
  out.clear(); gr.clear(); vector<AB> ab; for(auto&a:apps){ if(!a->fold.empty())continue; string id=appId(*a); if(id==skip||placed(G,id))continue; for(auto&b:buttonsOf(a))ab.push_back(b); }
  auto bw=[&](const AB& b){ return b.label?(float)cfg.labelWidth:cfg.btnWidth*styleOf(appId(*b.a)).size/100.f; }; float want=0; for(auto&b:ab)want+=bw(b)+cfg.gap;
  auto single=[&](const string& id){ if(id.compare(0,4,"app:"))return noRoom.count(id)?0.f:width(id); AppP a=appBy(id); if(!a||id==skip)return 0.f; float w=0; for(auto&b:buttonsOf(a))w+=bw(b)+cfg.gap; return w-cfg.gap; };
  noRoom.clear();
  float full=(mon.right-mon.left)/S-2*cfg.marginX,other=0; int gaps=0; for(auto&g:G){ bool any=false; for(auto&w:g.ids)if(w!="apps"){ float q=single(w); if(q)other+=q+cfg.gap; any=true; } gaps+=any?10:0; }
  // apps come first: before their icons get tiny, the widest live widgets step aside until there is room again
  for(auto left=[&]{ return full-other-cfg.pad*2-gaps-14; };want*.8f>left();){ string big; float bw2=0; for(auto&g:G)for(auto&w:g.ids)if(w!=dragId&&tileOf(w)&&!noRoom.count(w)){ float q=width(w); if(q>bw2){ bw2=q; big=w; } } if(big.empty())break; noRoom.insert(big); other-=bw2+cfg.gap; }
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
static void aim(float cx,bool final=false){
  vector<Group> base=cfg.groups; for(auto&g:base)g.ids.erase(std::remove(g.ids.begin(),g.ids.end(),dragId),g.ids.end()); for(size_t i=3;i<base.size();)if(base[i].ids.empty())base.erase(base.begin()+i);else i++;
  vector<Item> t; vector<GR> gr; layout(base,dragId,t,gr);
  // The middle of an app means "put these two together", as on a phone; the space between two apps means "move it here".
  // Apps only move aside once the mouse rests, so that the one being aimed at does not slip away.
  if(dragApp&&!dragApp->folder){ DWORD now=GetTickCount(); if(fabsf(cx-restX)>6){ restX=cx; restAt=now; } AppP over; for(auto&i:its)if(i.app&&i.app!=dragApp&&fabsf(cx-(i.r.left+i.r.right)/2)<std::min((i.r.right-i.r.left)*.3f,cfg.iconSize*.6f))over=i.app;
    if(over!=foldNear){ foldNear=over; nearAt=now; } foldInto=over&&(final||now-nearAt>=90)?over:0; if(over||(!final&&useLive&&now-restAt<110))return; }
  useLive=true; liveG=base;
  for(auto&g:gr){ if(g.el.empty()||cx<g.x0-16||cx>g.x1+(dragApp&&g.el.back().id=="apps"?32:16))continue;
    if(dragApp) for(auto&e:g.el) if(e.id=="apps"&&cx>=e.x0-12&&cx<=e.x1+(&e==&g.el.back()?32:12)){ App* before=0; for(auto&i:its) if(i.app&&i.app!=dragApp&&!placed(base,i.owner)&&cx<(i.r.left+i.r.right)/2){ before=i.app.get(); break; } auto f=std::find(apps.begin(),apps.end(),dragApp); if(f!=apps.end())apps.erase(f); auto at=apps.end(); if(before)for(auto q=apps.begin();q!=apps.end();++q)if(q->get()==before){at=q;break;} apps.insert(at,dragApp); return; }
    size_t n=0; for(auto&e:g.el){ if(cx<(e.x0+e.x1)/2)break; n++; } auto&v=liveG[g.g].ids; auto it=n<g.el.size()?std::find(v.begin(),v.end(),g.el[n].id):v.end(); v.insert(it,dragId); return; }
  auto empty=[&](int g){ return gr[g].el.empty(); };
  if(cx<barX+50&&empty(0)){ liveG[0].ids.push_back(dragId); return; } if(cx>barX+barW-50&&empty(Z_RIGHT)){ liveG[Z_RIGHT].ids.push_back(dragId); return; } if(fabsf(cx-barX-barW/2)<26&&empty(Z_CENTER)){ liveG[Z_CENTER].ids.push_back(dragId); return; }
  Group g; g.pos=std::max(0,std::min(1000,(int)((cx-barX)/barW*1000+.5f))); g.ids={dragId}; liveG.push_back(g);
}
static bool appActive(const Item& i){ if(i.app->folder){ for(auto&a:folderApps(*i.app))for(HWND h:a->wins)if(h==fgWin)return true; return false; } if(i.win) return i.win==fgWin; for(HWND h:i.app->wins) if(h==fgWin)return true; return false; }
static PixP picture(const wstring& p){ static std::map<wstring,PixP> c; auto i=c.find(p); if(i==c.end())i=c.insert({p,gfx::loadImage(p,128)}).first; return i->second; }
static void fitImage(const PixP& p,float cx,float cy,float n){ float k=n/std::max(p->w,p->h),w=p->w*k,h=p->h*k; gfx::image(p,RC(cx-w/2,cy-h/2,w,h)); }
// An app's icon in one colour: its light and dark parts stay, its own colours go.
static PixP oneColour(const PixP& p,Col c){ static std::map<std::pair<const Pix*,Col>,std::pair<PixP,PixP>> m; auto k=std::make_pair((const Pix*)p.get(),c&0xFFFFFF); auto i=m.find(k); if(i!=m.end())return i->second.second; if(m.size()>300)m.clear(); auto o=std::make_shared<Pix>(*p); int n[3]={(int)(c&255),(int)((c>>8)&255),(int)((c>>16)&255)}; for(auto&v:o->px){ int a=v>>24; if(!a)continue; float l=((v&255)*.11f+((v>>8)&255)*.59f+((v>>16)&255)*.30f)/255; unsigned r=(unsigned)a<<24; for(int q=0;q<3;q++)r|=(unsigned)std::min((float)a,n[q]*(a/255.f*.38f+l*.62f))<<(8*q); v=r; } m[k]={p,o}; return o; }
static bool drawItem(Item& i,float dx,bool lifted){
  bool anim=false; auto st=styleOf(i.owner); float& h=hov[i.id]; if(ease(h,(lifted||i.id==hotId||(i.app&&popApp()==i.app.get()))?1:0))anim=true; float in=std::min(5.f,H()*.1f); RectF r=i.r; r.left+=dx; r.right+=dx; r.top+=in; r.bottom-=in; float cx=(r.left+r.right)/2,cy=(r.top+r.bottom)/2,fs=cfg.fontSize; Col fg=st.fg?st.fg:cfg.fg; float hz=1+cfg.hoverZoom/100.f*h; const Custom* cu=customOf(i.id);
  if(i.kind=="desktop"){ gfx::fill(RC(cx-1.5f,cy-H()*.17f,3,H()*.34f),1.5f,alpha(fg,.3f+.6f*h)); return anim; }
  if(cu&&cu->type==2){ gfx::fill(RC(cx-.75f,cy-H()*.2f,1.5f,H()*.4f),.75f,alpha(fg,.28f+.4f*h)); return anim; } if(cu&&cu->type==3){ if(lifted||h>.02f)gfx::stroke(r,cfg.btnRadius,alpha(fg,.25f*h),1); return anim; }
  if(st.bg)gfx::fill(r,cfg.btnRadius,st.bg); if(lifted)gfx::fill(r,cfg.btnRadius,alpha(cfg.accent,.30f));
  bool act=i.app&&appActive(i); if(act) gfx::fill(r,cfg.btnRadius,cfg.active); if(h>0) gfx::fill(r,cfg.btnRadius,alpha(cfg.hover,h)); if(i.app&&(i.app->flash||(i.app->folder&&kidFlash(*i.app)))) gfx::fill(r,cfg.btnRadius,alpha(cfg.accent,.35f)); if(i.id==downId&&!dragging) gfx::fill(r,cfg.btnRadius,alpha(cfg.hover,.8f));
  if(i.app){ float ks=st.size/100.f; if(!i.app->folder)requestIcon(i.app,(int)roundf(cfg.iconSize*ks*(1+cfg.hoverZoom/100.f)*maxS)); bool lab=r.right-r.left>cfg.btnWidth*ks+4&&!i.app->wins.empty()&&cfg.labels; float z=std::min(cfg.iconSize*ks,std::min(H()-6,r.right-r.left-4)); float ic=lab?r.left+9+z/2:cx,zz=std::min(z*hz,H()-4),up=cfg.indicator?1:0; RectF q=RC(ic-zz/2,cy-zz/2-up,zz,zz); PixP own=st.icon.empty()?0:picture(st.icon);
    static float still; still=0; float& jn=dragging?join[i.id]:still; if(ease(jn,dragging&&dragApp&&(lifted?(bool)foldInto:foldInto==i.app)?1:0))anim=true; float zf=std::min(zz*1.24f,H()-10); if(jn>.01f){ if(!i.app->folder&&!lifted)gfx::fill(RC(ic-zf*.5f*(1+.12f*jn),cy-up-zf*.5f*(1+.12f*jn),zf*(1+.12f*jn),zf*(1+.12f*jn)),zf*.29f,alpha(fg,.24f*jn)); zz*=1-(lifted?.40f:i.app->folder?0:.34f)*jn; zf*=1+.14f*jn; q=RC(ic-zz/2,cy-zz/2-up,zz,zz); }
    if(own)fitImage(own,ic,cy-up,zz); else if(i.app->folder)folderIcon(*i.app,RC(ic-zf/2,cy-up-zf/2,zf,zf),fg); else if(i.app->icon){ if(cfg.appLook==1){ gfx::fill(q,zz*.27f,alpha(fg,.13f)); gfx::stroke(q,zz*.27f,alpha(fg,.12f),1); float g=zz*.15f; q=RectF{q.left+g,q.top+g,q.right-g,q.bottom-g}; } gfx::image(cfg.appLook==2?oneColour(i.app->icon,fg):i.app->icon,q); } else { gfx::fill(q,z*.28f,alpha(fg,.18f)); gfx::text(appName(*i.app).substr(0,1),q,z*.5f,fg,gfx::C,600); }
    if(lab){ wstring t=!st.label.empty()?st.label:i.win?winTitle(i.win):i.app->wins.size()==1&&(i.app->folder||givenName(i.owner).empty())?winTitle(i.app->wins[0]):appName(*i.app); gfx::text(t,RectF{ic+z/2+8,r.top,r.right-8,r.bottom},fs,fg,gfx::L,wt(),cfg.font); }
    int n=i.win?1:(int)i.app->wins.size(); if(i.app->folder)for(auto&a:folderApps(*i.app))n+=!a->wins.empty(); float& w=ind[i.id]; if(ease(w,!n?0:act?1:.38f))anim=true;
    if(cfg.indicator&&w>.02f){ Col c=act||i.app->flash||(i.app->folder&&kidFlash(*i.app))?cfg.accent:cfg.idle; float mh=cfg.markerH,t=cfg.edge?r.top+1:r.bottom-1-mh; if(cfg.indicator==3){ int k=std::min(3,std::max(1,n)); float d=mh*1.35f; for(int j=0;j<k;j++) gfx::circle(cx+(j-(k-1)/2.f)*d*1.6f,t+mh/2,d/2,c,true); } else { float l=cfg.indicator==2?(r.right-r.left)-cfg.btnRadius:cfg.markerW*w; gfx::fill(RC(cx-l/2,t,l,mh),mh/2,c); } }
    return anim; }
  // everything else is drawn at its natural size and then scaled
  float k=i.owner=="clock"?st.size/100.f:scaleOf(i.owner),b=i.owner=="media"?30:baseW(i.owner),lw=st.label.empty()||i.owner=="media"?0:textW(st.label)+8; float ox=r.left+((r.right-r.left)-b*k-lw)/2+b*k/2; if(lw)gfx::text(st.label,RC(ox+b*k/2-4,r.top,lw+4,r.bottom-r.top),fs,fg,gfx::L,wt(),cfg.font);
  float zk=k*(i.kind=="clock"||i.kind=="nowplaying"||i.kind=="sysmon"||tileOf(i.kind)||(cu&&cu->type==1)?1:hz); float hh=(r.bottom-r.top)/k; cx=ox; r=RC(cx-b/2,cy-hh/2,b,hh); PixP own=st.icon.empty()?0:picture(st.icon); if(own){ fitImage(own,cx,cy,std::min(cfg.iconSize*zk*(i.kind=="start"||cu?1.f:.8f),H()-6)); return anim; }
  gfx::zoom(cx,cy,zk); Col acc=cfg.accent; if(st.fg&&i.kind=="start")cfg.accent=st.fg;
  if(i.kind=="start")icoStart(r,fg); else if(i.kind=="search")icoSearch(cx,cy,fg); else if(i.kind=="taskview")icoTask(cx,cy-1,fg); else if(i.kind=="tray")icoChev(cx,cy,fg); else if(i.kind=="network")icoWifi(cx,cy,fg); else if(i.kind=="settings"||i.kind=="laptop")gearChip(cx,cy,i.kind=="settings"?0xFF2F7CF6:0xFF5B6472,st.fg?fg:0xFFFFFFFF); // blue = Barsmith, grey = Windows
  else if(i.kind=="volume"){ icoVol(r.left+18,cy,fg); if(cfg.volumeText) gfx::text(pct((int)roundf(shell::st.vol*100)),RectF{r.left+31,r.top,r.right+8,r.bottom},fs,fg,gfx::L,wt(),cfg.font); }
  else if(i.kind=="battery"){ icoBat(r.left+19,cy,fg); if(cfg.batteryText) gfx::text(pct(shell::st.bat),RectF{r.left+34,r.top,r.right+8,r.bottom},fs,fg,gfx::L,wt(),cfg.font); }
  else if(i.kind=="sysmon"){ auto row=[&](float yy,const wchar_t* n,int v){ gfx::text(n,RC(r.left+8,yy-7,26,14),9,alpha(fg,.75f),gfx::L,600); RectF t=RC(r.left+34,yy-2,36,4); gfx::fill(t,2,alpha(fg,.2f)); t.right=t.left+std::max(4.f,36*v/100.f); gfx::fill(t,2,v>85?0xFFE5484D:cfg.accent); }; row(cy-7,L"CPU",shell::st.cpu); row(cy+7,L"RAM",shell::st.ram); }
  else if(i.kind=="mprev"||i.kind=="mnext"){ float d=i.kind=="mnext"?1:-1; gfx::poly({{cx-4*d,cy-5},{cx+3*d,cy},{cx-4*d,cy+5}},fg,true); gfx::line(cx+5*d,cy-4.3f,cx+5*d,cy+4.3f,fg,1.6f); }
  else if(i.kind=="mplay"){ gfx::poly({{cx-7,cy-5},{cx,cy},{cx-7,cy+5}},fg,true); gfx::line(cx+3,cy-4.3f,cx+3,cy+4.3f,fg,1.9f); gfx::line(cx+7,cy-4.3f,cx+7,cy+4.3f,fg,1.9f); }
  else if(i.kind=="clock"&&cfg.clockStyle==0){ float big=fs*1.75f,tw=gfx::measure(fmtTime(),big,700,cfg.font); gfx::text(fmtTime(),RC(r.left+10,cy-big,tw+6,big*2),big,fg,gfx::L,700,cfg.font); if(cfg.showDate){ float x=r.left+10+tw+10; gfx::fill(RC(x,cy-fs*1.15f,2,fs*2.3f),1,cfg.accent); float l=fs*1.3f; gfx::text(fmtWk(),RC(x+10,cy-l,130,l),fs*.95f,fg,gfx::L,700,cfg.font); gfx::text(fmtDayOnly(),RC(x+10,cy,130,l),fs*.95f,alpha(fg,.72f),gfx::L,400,cfg.font); } }
  else if(i.kind=="clock"&&cfg.clockStyle==3){ SYSTEMTIME t; GetLocalTime(&t); float x=r.left+22,R=13; gfx::circle(x,cy,R,alpha(fg,.14f),true); gfx::circle(x,cy,R,alpha(fg,.5f),false,1.3f); float m=(t.wMinute*6-90)*.01745f,hh=((t.wHour%12+t.wMinute/60.f)*30-90)*.01745f; gfx::line(x,cy,x+6.5f*cosf(hh),cy+6.5f*sinf(hh),fg,2.2f); gfx::line(x,cy,x+9.8f*cosf(m),cy+9.8f*sinf(m),cfg.accent,1.7f); float l=fs*1.35f; if(cfg.showDate){ gfx::text(fmtTime(),RC(r.left+43,cy-l,150,l),fs*1.15f,fg,gfx::L,700,cfg.font); gfx::text(fmtDay(),RC(r.left+43,cy,150,l),fs,alpha(fg,.72f),gfx::L,wt(),cfg.font); } else gfx::text(fmtTime(),RC(r.left+43,cy-l,150,l*2),fs*1.15f,fg,gfx::L,700,cfg.font); }
  else if(i.kind=="clock"&&cfg.clockStyle==4){ SYSTEMTIME t; GetLocalTime(&t); wchar_t b[32]=L""; GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,L"MMM",b,32,0); wstring mo=b; CharUpperBuffW(&mo[0],mo.size()); RectF q=RC(r.left+8,cy-17,34,34); gfx::fill(q,8,0xFFF7F8FA); gfx::clip(RC(q.left,q.top,34,12)); gfx::fill(RC(q.left,q.top,34,26),8,0xFFE5484D); gfx::unclip(); gfx::text(mo,RC(q.left,q.top,34,12),8,0xFFFFFFFF,gfx::C,700); gfx::text(std::to_wstring(t.wDay),RC(q.left,q.top+11,34,22),16,0xFF1B1D22,gfx::C,700); gfx::text(fmtTime(),RC(r.left+52,cy-18,150,36),fs*1.5f,fg,gfx::L,700,cfg.font); }
  else if(i.kind=="weather"){ auto w=weather::get(); weather::icon(w.ok?w.code:2,w.ok?w.day:true,r.left+19,cy,11.5f); if(w.ok)gfx::text(std::to_wstring((int)roundf(w.temp))+L"\u00b0",RectF{r.left+36,r.top,r.right+6,r.bottom},fs*1.08f,fg,gfx::L,600,cfg.font); }
  else if(i.kind=="notifications"){ gfx::poly({{cx-7,cy+4},{cx-5.2f,cy+1.5f},{cx-5.2f,cy-2},{cx-3.6f,cy-5.6f},{cx,cy-7.2f},{cx+3.6f,cy-5.6f},{cx+5.2f,cy-2},{cx+5.2f,cy+1.5f},{cx+7,cy+4},{cx-7,cy+4}},fg,false,1.6f); gfx::arc(cx,cy+5,2.4f,10,170,fg,1.6f); int n=notif::unread(); if(n){ wstring t=n>9?L"9+":std::to_wstring(n); float bw=n>9?18:14; gfx::fill(RC(cx+1,cy-12,bw,14),7,0xFFE5484D); gfx::text(t,RC(cx+1,cy-12,bw,14),9,0xFFFFFFFF,gfx::C,700); } }
  else if(i.kind=="notes"){ gfx::poly({{cx+2,cy-7},{cx-7,cy-7},{cx-7,cy+7},{cx+7,cy+7},{cx+7,cy-1}},fg,false,1.6f); gfx::line(cx-1.5f,cy+1.5f,cx+7.5f,cy-7.5f,cfg.accent,2.2f); }
  else if(i.kind=="todo"){ gfx::stroke(RC(cx-7.5f,cy-7.5f,15,15),4.5f,fg,1.6f); gfx::poly({{cx-3.6f,cy+.2f},{cx-.9f,cy+3},{cx+4,cy-3}},cfg.accent,false,2); int n=jot::open(); if(n){ wstring t=n>9?L"9+":std::to_wstring(n); float bw=n>9?18:14; gfx::fill(RC(cx+2,cy-12,bw,14),7,cfg.accent); Col a=cfg.accent; bool lt=(((a>>16)&255)*3+((a>>8)&255)*6+(a&255))>1500; gfx::text(t,RC(cx+2,cy-12,bw,14),9,lt?0xFF111111:0xFFFFFFFF,gfx::C,700); } }
  else if(i.kind=="shelf"){ gfx::stroke(RC(cx-6.5f,cy-6,13,14),3,fg,1.6f); gfx::fill(RC(cx-3.5f,cy-8.5f,7,4.5f),1.8f,fg); gfx::line(cx-3,cy,cx+3,cy,fg,1.4f); gfx::line(cx-3,cy+3.5f,cx+1.5f,cy+3.5f,fg,1.4f); }
  else if(i.kind=="brightness"){ gfx::circle(cx,cy,3.8f,fg,false,1.6f); for(int q=0;q<8;q++){ float a=q*.7854f; gfx::line(cx+6.4f*cosf(a),cy+6.4f*sinf(a),cx+8.4f*cosf(a),cy+8.4f*sinf(a),fg,1.6f); } }
  else if(i.kind=="screentime"){ float x=r.left+18; gfx::circle(x,cy,7.5f,alpha(fg,.3f),false,2.2f); float g=std::min(1.f,screentime::today()/28800.f); if(g>.01f)gfx::arc(x,cy,7.5f,-90,-90+359.f*g,cfg.accent,2.2f); gfx::line(x,cy-3.5f,x,cy,fg,1.6f); gfx::line(x,cy,x+2.6f,cy+1.6f,fg,1.6f); if(cfg.screentime)gfx::text(shortDur(screentime::today()),RectF{r.left+32,r.top,r.right+8,r.bottom},fs,fg,gfx::L,wt(),cfg.font); }
  else if(i.kind=="claude"){ int l=claudeLeft(); float x=l?r.left+17:cx; gfx::arc(x,cy+2,7.5f,160,380,alpha(fg,.3f),2.4f); if(l)gfx::arc(x,cy+2,7.5f,160,160+220*(1-l/18000.f)+1,cfg.accent,2.4f); float a=(160+220*(l?1-l/18000.f:.35f))*.01745f; gfx::line(x,cy+2,x+5*cosf(a),cy+2+5*sinf(a),fg,1.7f); if(l)gfx::text(shortDur(l),RectF{r.left+31,r.top,r.right+8,r.bottom},fs,fg,gfx::L,wt(),cfg.font); }
  else if(i.kind=="nowplaying"){ auto m=music(); if(!m.on)gfx::icon(gfx::NOTE,cx,cy,19,fg); else { float z=std::min(34.f,hh-4); RectF q=RC(r.left+6,cy-z/2,z,z); if(m.cover)gfx::imageRound(m.cover,q,6); else { gfx::fill(q,6,alpha(fg,.16f)); gfx::icon(gfx::NOTE,(q.left+q.right)/2,cy,z*.5f,alpha(fg,.6f)); } float bx=r.right-4-3*NPB-(m.many?24:0),tx=q.right+8,tw=bx-6-tx;
      if(cfg.spText){ bool bar=m.at>=0&&hh>=fs*2.5f+4; float l=fs*1.3f,up=bar?3:0; if(hh<fs*2.45f)gfx::text(m.title,RC(tx,r.top,tw,hh),fs,fg,gfx::L,600,cfg.font); else { gfx::text(m.title,RC(tx,cy-l-up,tw,l),fs,fg,gfx::L,600,cfg.font); gfx::text(m.sub,RC(tx,cy-up,tw,l),fs*.94f,alpha(fg,.68f),gfx::L,400,cfg.font); } if(bar){ float by=cy+l-up+1.5f; gfx::fill(RC(tx,by,tw,2.5f),1.25f,alpha(fg,.18f)); gfx::fill(RC(tx,by,std::max(2.5f,tw*m.at),2.5f),1.25f,cfg.accent); } }
      bool on=i.id==hotId; for(int k=0;k<3;k++){ float x=bx+NPB*(k+.5f); bool en=k==1||(m.live&&(k?m.next:m.prev)); if(on&&en&&npHot==k+1)gfx::fill(RC(x-13,cy-13,26,26),7,alpha(fg,i.id==downId?.24f:.16f)); gfx::icon(k==0?gfx::PREV:k==2?gfx::NEXT:m.playing?gfx::PAUSE:gfx::PLAY,x,cy,18,en?fg:alpha(fg,.35f)); } if(m.many){ float sx=r.right-15; if(on&&npHot==4)gfx::fill(RC(sx-10,cy-13,20,26),7,alpha(fg,.16f)); gfx::poly({{sx-3.4f,cy-2.6f},{sx,cy-6},{sx+3.4f,cy-2.6f}},alpha(fg,.7f),false,1.5f); gfx::poly({{sx-3.4f,cy+2.6f},{sx,cy+6},{sx+3.4f,cy+2.6f}},alpha(fg,.7f),false,1.5f); } } }
  else if(i.kind=="clock"){ if(cfg.showDate&&cfg.clockStyle==1&&twoLine()){ float l=fs*1.36f; gfx::text(fmtTime(),RC(r.left+6,cy-l,b-12,l),fs,fg,gfx::C,cfg.bold?700:600,cfg.font); gfx::text(fmtDate(),RC(r.left+6,cy,b-12,l),fs,alpha(fg,.78f),gfx::C,wt(),cfg.font);} else gfx::text(clockOne(),r,fs,fg,gfx::C,wt(),cfg.font); }
  else if(auto t=tileOf(i.kind)){ TileIn q; float p=cfg.tiles?8:4; q.r=RectF{r.left+p,r.top+3,r.right-p,r.bottom-3}; q.fg=fg; q.down=i.id==downId; q.lite=(((fg>>16)&255)+((fg>>8)&255)+(fg&255))<380; if(i.id==hotId){ POINT mp; GetCursorPos(&mp); q.mx=((mp.x-mon.left)/S-ox)/k+ox; } t->draw(q); }
  else if(cu){ if(cu->label.empty()){ gfx::stroke(RC(cx-8,cy-8,16,16),5,fg,1.5f); gfx::line(cx-3,cy+3,cx+3,cy-3,fg,1.5f); gfx::line(cx-1.5f,cy-3,cx+3,cy-3,fg,1.5f); gfx::line(cx+3,cy+1.5f,cx+3,cy-3,fg,1.5f); } else gfx::text(cu->label,r,fs,fg,gfx::C,wt(),cfg.font); }
  cfg.accent=acc; gfx::offset(0,0); return anim; }
// Which box an item gets by itself: 0 none, 1 its own, 2 one it shares with the small symbols next to it.
static int cardOf(const Item& i){ if(!cfg.tiles||i.app)return 0; const string& k=i.kind; if(styleOf(i.owner).bg)return 0; if(k=="start"||k=="taskview"||k=="desktop"||k=="search"||k=="settings"||k=="laptop"||k=="custom"){ auto c=customOf(i.id); return c&&c->type<2&&!c->label.empty()?1:0; } if(tileOf(k)||k=="clock"||k=="nowplaying"||k=="sysmon"||k=="screentime"||k=="weather"||k=="claude")return 1; return 2; }
// ---- boxes ---- which neighbours share one. The apps in the app row count as one, so the box keeps up when apps open and close.
struct Unit{ string id; int g,kind; size_t a,b; int box; }; // items a to b; box = which box it is in, -1 for none
static int groupOf(const string& id){ auto&G=useLive?liveG:cfg.groups; for(size_t g=0;g<G.size();g++)for(auto&i:G[g].ids)if(i==id)return g; return -1; }
// What a choice comes down to after the unit before it: 0 no box, 1 a new box, 2 the same box
static int boxStep(int choice,int kind,bool open,int before){ if(choice==3)return 0; if(open&&(choice==1||(!choice&&kind==2&&before==2)))return 2; return choice==2||kind?1:0; }
static vector<Unit> units(){ vector<Unit> v; int n=-1; bool open=false; for(size_t i=0;i<its.size();i++){ int g=groupOf(its[i].owner); string id=its[i].owner; if(g<0&&its[i].app){ id="apps"; g=groupOf(id); }
    if(!v.empty()&&v.back().id==id){ v.back().b=i; continue; } bool beside=!v.empty()&&v.back().g==g; Unit u={id,g,cardOf(its[i]),i,i,-1}; int s=boxStep(styleOf(id).box,u.kind,open&&beside,beside?v.back().kind:0); if(s==1)n++; if(s)u.box=n; open=s!=0; v.push_back(u); } if(!cfg.tiles)for(auto&u:v)u.box=-1; return v; }
// Writes down the boxes as they should be, with as few choices as possible: what already happens by itself stays automatic.
static void setBoxes(const vector<Unit>& v){ bool open=false; for(size_t i=0;i<v.size();i++){ bool beside=i&&v[i-1].g==v[i].g; int want=v[i].box<0?0:beside&&v[i-1].box==v[i].box?2:1; for(int c=0;c<4;c++)if(boxStep(c,v[i].kind,open&&beside,beside?v[i-1].kind:0)==want){ auto s=styleOf(v[i].id); s.box=c; if(s.plain())cfg.items.erase(v[i].id); else cfg.items[v[i].id]=s; break; } open=want!=0; } }
static void boxOne(const string& id,bool in){ auto v=units(); for(auto&u:v)if(u.id==id)u.box=in?9999:-1; int cut=10000; for(size_t i=1;i+1<v.size();i++)if(v[i].id==id&&v[i-1].box>=0&&v[i-1].box==v[i+1].box){ int b=v[i+1].box; for(size_t k=i+1;k<v.size()&&v[k].box==b;k++)v[k].box=cut; } setBoxes(v); cfgSaveSoon(); barInvalidate(); settingsInvalidate(); }
// Stretching: an edge is named by the unit at the stay end of its box, which stays put, and the side being moved.
struct Edge{ string stay; bool right=false; bool on() const{ return !stay.empty(); } bool operator==(const Edge& o) const{ return stay==o.stay&&right==o.right; } }; static Edge edgeHot,edgeDown; static HWND edgeWnd; static bool stretching=false; static vector<Unit> before0; static vector<std::pair<float,float>> spots;
static Edge edgeAt(float x,float y){ Edge e; if(!cfg.tiles||dragging||y<0||y>stripH()/S)return e; auto v=units(); float best=5.5f; for(size_t a=0;a<v.size();a++){ if(v[a].box<0)continue; size_t b=a; while(b+1<v.size()&&v[b+1].box==v[a].box)b++;
    float l=its[v[a].a].r.left+cfg.tileGap/2.f,r=its[v[b].b].r.right-cfg.tileGap/2.f; if((a<b||(a&&v[a-1].g==v[a].g))&&fabsf(x-l)<best){ best=fabsf(x-l); e.stay=v[b].id; e.right=false; } if((a<b||(b+1<v.size()&&v[b+1].g==v[b].g))&&fabsf(x-r)<best){ best=fabsf(x-r); e.stay=v[a].id; e.right=true; } a=b; } return e; }
static void stretchTo(float x){ auto v=before0; size_t n=v.size(),f=0; while(f<n&&v[f].id!=edgeDown.stay)f++; if(f==n)return; int me=v[f].box; size_t a=f,b=f; auto mid=[&](size_t k){ return (spots[k].first+spots[k].second)/2; };
  if(edgeDown.right)while(b+1<n&&v[b+1].g==v[f].g&&x>mid(b+1))b++; else while(a>0&&v[a-1].g==v[f].g&&x<mid(a-1))a--;
  for(size_t k=0;k<n;k++){ if(k>=a&&k<=b)v[k].box=100000; else if(v[k].box==me)v[k].box=v[k].kind?200000:-1; } setBoxes(v); barInvalidate(); }
static void cards(){ auto v=units(); for(size_t a=0;a<v.size();a++){ if(v[a].box<0)continue; size_t b=a; while(b+1<v.size()&&v[b+1].box==v[a].box)b++; if(dragging&&v[a].id==dragId&&a==b)continue; size_t i=v[a].a,j=v[b].b;
  auto at=[&](size_t q){ auto f=px.find(its[q].id); return f==px.end()||(dragging&&its[q].owner==dragId)?its[q].r.left:f->second; }; float in=std::min(5.f,H()*.1f); RectF r={at(i)+cfg.tileGap/2.f,its[i].r.top+in,at(j)+its[j].r.right-its[j].r.left-cfg.tileGap/2.f,its[i].r.bottom-in}; float rad=std::min(cfg.tileRadius*1.f,(r.bottom-r.top)/2); if(cfg.tiles==1)gfx::fill(r,rad,cfg.tileBg); if(cfg.tileLine>>24)gfx::stroke(r,rad,cfg.tileLine,1);
  Edge e=stretching?edgeDown:edgeHot; if(e.on()&&edgeWnd==cur&&e.stay==v[e.right?a:b].id){ gfx::stroke(r,rad,alpha(cfg.accent,stretching?1.f:.55f),1.5f); float x=e.right?r.right:r.left,h=(r.bottom-r.top)*.42f; gfx::fill(RC(x-2,(r.top+r.bottom)/2-h/2,4,h),2,cfg.accent|0xFF000000); } a=b; } }
static bool draw(){
  bool anim=false; monRect(); int W=mon.right-mon.left,Hh=stripH(); if(!cv.begin(W,Hh,S))return false; gfx::clear(0); layout(useLive?liveG:cfg.groups,"",its,grs);
  float y=cfg.edge?cfg.marginY:0; RectF b=RC(barX,y,barW,H());
  if(glass::on()) glass::bar(cur,RECT{mon.left,cfg.edge?mon.top:mon.bottom-Hh,mon.right,cfg.edge?mon.top+Hh:mon.bottom},b,cfg.radius); else if(cfg.gradient) gfx::gradient(b,cfg.radius,cfg.bg,cfg.bg2,false); else gfx::fill(b,cfg.radius,(cfg.bg>>24)?cfg.bg:0x01000000);
  if(!cfg.glass&&cfg.gradient&&!(cfg.bg>>24)&&!(cfg.bg2>>24)) gfx::fill(b,cfg.radius,0x01000000); gfx::stroke(b,cfg.radius,cfg.border,cfg.borderW);
  cards();
  for(auto&i:its){ bool me=dragging&&i.owner==dragId; auto f=px.find(i.id); if(f==px.end()||!cfg.animate||slide==1)f=px.insert({i.id,i.r.left}).first,f->second=i.r.left; if(me){ float first=i.r.left; for(auto&j:its)if(j.owner==dragId){first=j.r.left;break;} f->second=dragX-grabDx+(i.r.left-first); continue; } if(ease(f->second,i.r.left,.07f))anim=true; if(drawItem(i,f->second-i.r.left,false))anim=true; }
  for(auto&i:its) if(dragging&&i.owner==dragId) if(drawItem(i,px[i.id]-i.r.left,true))anim=true;
  cv.end(); return anim;
}
// Sliding only shows more or less of the finished picture, so it costs almost nothing per frame.
static bool present(){
  bool hide=startmenu::blocked()||(cfg.autohide&&!inside&&!(popOpen()&&gUi==cur)&&!dragging&&!stretching&&!settingsOpen()&&(int)(GetTickCount()-leftAt)>cfg.hideDelay); float to=hide?1:0; double t=now();
  if(to!=slideTo){ slideFrom=slide; slideTo=to; slideAt=t-.008; }
  if(slide!=slideTo){ float k=cfg.animate?(float)std::min(1.0,(t-slideAt)/((slideTo?.28:.24)*100/cfg.animSpeed)):1; float e=slideTo?(k<.5f?4*k*k*k:1-powf(-2*k+2,3)/2):1-powf(1-k,4); slide=k>=1?slideTo:slideFrom+(slideTo-slideFrom)*e; }
  int W=cv.w,Hh=cv.h; int vis=(int)roundf(Hh*(1-slide)); HDC from=cv.dc; if(vis<3){ vis=3; if(strip.begin(W,3,S)){ gfx::clear(0); gfx::fill(RC(barX,0,barW,3),0,0x01000000); strip.end(); from=strip.dc; } } shownPx=vis;
  POINT src={0,cfg.edge&&from==cv.dc?Hh-vis:0},dst={mon.left,cfg.edge?mon.top:mon.bottom-vis}; SIZE sz={W,vis}; BLENDFUNCTION bf={AC_SRC_OVER,0,255,AC_SRC_ALPHA}; UpdateLayeredWindow(cur,0,&dst,&sz,from,&src,0,&bf,ULW_ALPHA);
  return slide!=slideTo;
}
static bool contentAnim=false;
// ---- one bar per screen ----
// Everything above works on "the current bar". Each screen keeps its own copy of that state, and it is swapped in while that screen is dealt with.
struct View{ HWND cur=0; HMONITOR hmon=0; HWND fsWin=0; unsigned drawn=0; std::map<string,float> px,hov,ind; Canvas cv,strip; float S=1; bool inside=false,fullscreen=false,tracking=false,registered=false,hotShown=false,dragging=false,contentAnim=false,useLive=false; vector<Item> its; string hotId,downId,dragId; DWORD hotAt=0,leftAt=0; POINT downPt={}; float slide=0,slideFrom=0,slideTo=0,barX=0,barW=0,dragX=0,grabDx=0; double slideAt=0; int shownPx=0; RECT mon={}; vector<GR> grs; vector<Group> liveG; AppP dragApp; };
static vector<std::unique_ptr<View>> views; static size_t act=0;
static void swapCanvas(Canvas& a,Canvas& b){ std::swap(a.dc,b.dc); std::swap(a.bmp,b.bmp); std::swap(a.old,b.old); std::swap(a.w,b.w); std::swap(a.h,b.h); std::swap(a.s,b.s); }
static void exchange(View& v){
#define X(n) std::swap(n,v.n);
  X(cur)X(hmon)X(fsWin)X(drawn)X(px)X(hov)X(ind)X(S)X(inside)X(fullscreen)X(tracking)X(registered)X(hotShown)X(dragging)X(contentAnim)X(useLive)X(its)X(hotId)X(downId)X(dragId)X(hotAt)X(leftAt)X(downPt)X(slide)X(slideFrom)X(slideTo)X(barX)X(barW)X(dragX)X(grabDx)X(slideAt)X(shownPx)X(mon)X(grs)X(liveG)X(dragApp)
#undef X
  swapCanvas(cv,v.cv); swapCanvas(strip,v.strip); }
static void swapTo(size_t i){ if(i==act||i>=views.size())return; exchange(*views[act]); exchange(*views[i]); act=i; }
template<class F> static void each(F f){ size_t was=act; for(size_t i=0;i<views.size();i++){ swapTo(i); f(); } swapTo(was); }
struct Use{ size_t was; Use(HWND h):was(act){ if(h==cur)return; for(size_t i=0;i<views.size();i++)if(i!=act&&views[i]->cur==h){ swapTo(i); break; } } ~Use(){ swapTo(was<views.size()?was:0); } };
static unsigned seenGen=0;
static void frame(){ double t=now(); dt=t-lastFrame; if(dt>.05)dt=.016; lastFrame=t; seenGen=gen; bool any=false; each([&]{ if(drawn!=gen||contentAnim||!cv.dc){ drawn=gen; contentAnim=draw(); } if(present())any=true; any|=contentAnim; }); if(popFrame())any=true; if(any)SetEvent(animEv); else ResetEvent(animEv); }
// Where the mouse really is decides whether the bar is wanted; checked often so it reacts at once.
void barKick(){ if(animEv)SetEvent(animEv); }
static void checkInside(){ POINT p; GetCursorPos(&p); int h=slide>.5f&&slideTo?3:stripH(); bool in=p.x>=mon.left&&p.x<mon.right&&(cfg.edge?p.y>=mon.top&&p.y<mon.top+h:p.y<mon.bottom&&p.y>=mon.bottom-h)&&!fullscreen; if(in!=inside){ inside=in; if(!in)leftAt=GetTickCount(); } startmenu::check(); if(startmenu::blocked()!=(slideTo==1)&&startmenu::blocked())frame(); if(cfg.autohide&&!startmenu::blocked()&&(inside||(popOpen()&&gUi==cur)||settingsOpen()||dragging||stretching)!=(slideTo==0))frame(); }
// ---- reserving screen space so maximised windows stop at the bar ----
static void appbar(){
  APPBARDATA a={sizeof a}; a.hWnd=cur; a.uCallbackMessage=WM_APP+2; monRect();
  if(!cfg.reserve||cfg.autohide){ if(registered){ SHAppBarMessage(ABM_REMOVE,&a); registered=false; } return; }
  if(!registered) registered=SHAppBarMessage(ABM_NEW,&a)!=0;
  a.uEdge=cfg.edge?ABE_TOP:ABE_BOTTOM; a.rc=mon; int h=stripH(); if(cfg.edge)a.rc.bottom=mon.top+h; else a.rc.top=mon.bottom-h; SHAppBarMessage(ABM_SETPOS,&a);
}
static void syncViews();
void barApply(){ syncViews(); maxS=1; each([]{ UINT d=cur?GetDpiForWindow(cur):0; if(d)S=d/96.f; maxS=std::max(maxS,S); leftAt=GetTickCount()+1200; }); static int ph=-1,pm,pe,pr,pa; if(ph!=cfg.height||pm!=cfg.marginY||pe!=cfg.edge||pr!=cfg.reserve||pa!=cfg.autohide){ ph=cfg.height;pm=cfg.marginY;pe=cfg.edge;pr=cfg.reserve;pa=cfg.autohide; SetTimer(gBar,8,150,0);} barInvalidate(); }
static bool covers(HWND f){ if(!f||!IsWindowVisible(f)||IsIconic(f))return false; wchar_t c[64]=L""; GetClassNameW(f,c,64); DWORD pid; GetWindowThreadProcessId(f,&pid); if(pid==GetCurrentProcessId()||f==GetDesktopWindow()||f==GetShellWindow()||!wcscmp(c,L"Progman")||!wcscmp(c,L"WorkerW"))return false; for(auto p:{L"Windows.UI.Core",L"XamlExplorerHost",L"Shell_",L"MultitaskingView",L"ForegroundStaging",L"TaskManagerWindow"})if(!wcsncmp(c,p,wcslen(p)))return false;
  RECT r; GetWindowRect(f,&r); LONG st=GetWindowLongW(f,GWL_STYLE); return r.left<=mon.left&&r.top<=mon.top&&r.right>=mon.right&&r.bottom>=mon.bottom&&!(IsZoomed(f)&&(st&(WS_CAPTION|WS_THICKFRAME))); }
static void checkFull(){
  HWND f=GetForegroundWindow(); bool fs=false; if(cfg.hideFullscreen){ fs=covers(f); if(fs)fsWin=f; else if(fsWin&&views.size()>1&&f&&MonitorFromWindow(f,MONITOR_DEFAULTTONEAREST)!=hmon&&covers(fsWin))fs=true; else fsWin=0; } // a film on one screen stays full-screen while you work on the other
  if(fs!=fullscreen){ fullscreen=fs; if(gUi==cur)popClose(); ShowWindow(cur,fs?SW_HIDE:SW_SHOWNA); if(!fs){ SetWindowPos(cur,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); barInvalidate(); } }
}
static Item* at(float x,float y){ for(auto&i:its) if(inR(i.r,x,y))return &i; return 0; }
// Which part of the music widget is at x: 0 the song, 1 previous, 2 play, 3 next, 4 another player
static int npPart(const Item& i,float x){ auto m=music(); if(!m.on)return 0; auto st=styleOf("nowplaying"); float k=scaleOf("nowplaying"),b=baseW("nowplaying"),lw=st.label.empty()?0:textW(st.label)+8,w=i.r.right-i.r.left,u=(x-(i.r.left+(w-b*k-lw)/2))/k; if(u>b)return 0; if(m.many){ if(u>b-26)return 4; b-=24; } u-=b-4-3*NPB; return u<0||u>=3*NPB+4?0:std::min(3,1+(int)(u/NPB)); }
static bool npPress(int part){ if(!part)return false; auto m=music(); if(part==4)media::cycle(1); else if(part==2){ if(m.live)media::toggle(); else spotify::resumeLast(); } else if(m.live){ if(part==1)media::prev(); else media::next(); } barInvalidate(); return true; }
static POINT anchorOf(const Item& i){ gUi=cur; int e=stripH()-(int)(cfg.edge?0:0); return POINT{(LONG)(mon.left+(i.r.left+i.r.right)/2*S),cfg.edge?mon.top+e:mon.bottom-e}; }
static wstring liveTip(const Item& i){ auto&s=shell::st;
  if(auto t=tileOf(i.kind))return t->tip?t->tip():t->name; if(i.app)return i.win?winTitle(i.win):appName(*i.app); if(i.kind=="start")return L"Start"; if(i.kind=="search")return L"Search"; if(i.kind=="taskview")return L"Task view"; if(i.kind=="tray")return L"Show hidden icons"; if(i.kind=="settings")return L"Barsmith settings"; if(i.kind=="laptop")return L"Laptop settings"; if(auto c=customOf(i.id))return c->type==0?(c->label.empty()?c->target:c->label):L""; if(i.kind=="desktop")return L"Show desktop";
  if(i.kind=="network")return s.wifi>=0?s.ssid+L"  "+pct(s.wifi):s.net?L"Connected":L"No internet"; if(i.kind=="volume")return !s.audio?L"No audio device":s.muted?L"Muted":L"Volume "+pct((int)roundf(s.vol*100)); if(i.kind=="battery")return pct(s.bat)+(s.charging?L", plugged in":L" remaining"); if(i.kind=="sysmon")return L"Processor "+pct(s.cpu)+L", memory "+pct(s.ram);
  if(i.kind=="clock"){ wchar_t b[120]; SYSTEMTIME t; GetLocalTime(&t); GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,DATE_LONGDATE,&t,0,b,120,0); return b; } if(i.kind=="weather"){ auto w=weather::get(); return w.ok?cfg.town+L": "+weather::words(w.code):L"Weather"; } if(i.kind=="notifications")return L"Notifications"; if(i.kind=="shelf")return L"Shelf"; if(i.kind=="notes")return L"Notes"; if(i.kind=="todo"){ int n=jot::open(); return n?std::to_wstring(n)+(n==1?L" thing to do":L" things to do"):L"To-do list"; } if(i.kind=="brightness"){ int b=power::level(); return b<0?L"Brightness":L"Brightness "+pct(b); } if(i.kind=="screentime")return L"Screen time today"; if(i.kind=="claude")return L"Claude limit"; if(i.kind=="nowplaying"){ auto n=media::get(); return n.on?n.source+L": "+n.title+(n.artist.empty()?L"":L" \u2013 "+n.artist):music().on?L"Play "+music().title+L" again":L"Nothing playing"; } if(i.kind=="mprev")return L"Previous"; if(i.kind=="mnext")return L"Next"; if(i.kind=="mplay")return L"Play / pause"; return L""; }
static wstring tipOf(const Item& i){ wstring t=liveTip(i),n=i.app?L"":givenName(i.owner); if(n.empty()||!canName(i.owner))return t; auto q=tileOf(i.kind); static const std::set<string> live={"network","volume","battery","sysmon","clock","weather","todo","brightness","nowplaying"}; return !t.empty()&&(q?q->tick!=0:live.count(i.kind)>0)?n+L": "+t:n; } // what it shows right now stays in view
static void hoverTick(){ if(hotId.empty()||hotShown||dragging||!downId.empty()||popIsMenu())return; if(GetTickCount()-hotAt<(DWORD)(popOpen()?120:420))return; hotShown=true; for(auto&i:its) if(i.id==hotId){ if(i.app&&!i.app->wins.empty()&&cfg.previews) popPreview(i.app,anchorOf(i)); else if(cfg.tooltips){ wstring t=tipOf(i); if(!t.empty())popTip(t,anchorOf(i)); } break; } }
static void setHot(const string& id){ if(id==hotId)return; hotId=id; hotAt=GetTickCount(); hotShown=false; barInvalidate(); }
static void barMenu(POINT a){ vector<MenuItem> m={{L"Barsmith settings",[]{openSettings();}},{L"Add or remove widgets",[]{openSettings(1);}},{L"",0,true}}; auto v=profiles::list(); for(size_t i=0;i<v.size()&&i<6;i++){ wstring n=v[i]; m.push_back({(n==cfg.profile?L"\u2713  ":L"Layout: ")+n,[n]{ profiles::use(n); }}); } if(!v.empty())m.push_back({L"",0,true}); for(auto&i:vector<MenuItem>{{L"Task Manager",[]{ShellExecuteW(0,0,L"taskmgr.exe",0,0,SW_SHOW);}},{L"Show desktop",[]{shell::combo({VK_LWIN,'D'});}},{L"",0,true},{L"Exit and bring back Windows taskbar",[]{quitApp();}}})m.push_back(i); popMenu(m,a); }
static void runTarget(const wstring& t){ if(t.empty())return; HANDLE h=CreateThread(0,0,[](void* p)->DWORD{ wstring* s=(wstring*)p; CoInitializeEx(0,COINIT_APARTMENTTHREADED); ShellExecuteW(0,0,s->c_str(),0,0,SW_SHOWNORMAL); CoUninitialize(); delete s; return 0; },new wstring(t),0,0); if(h)CloseHandle(h); }
static void click(const Item& i,float x,float y){
  string k=i.kind; if(k=="nowplaying"&&npPress(npPart(i,x))){ hotShown=true; if(popOpen()&&!popIsMenu())popClose(); return; }
  popClose(); hotShown=true;
  if(i.app&&i.app->folder){ popPanel(folderPanel(*i.app),anchorOf(i)); return; }
  if(i.app){ AppP a=i.app; a->flash=false; if(GetKeyState(VK_SHIFT)<0||a->wins.empty()){ launchApp(a); return; } HWND t=i.win?i.win:a->wins.size()==1?a->wins[0]:0;
    if(t){ if(t==fgWin&&!IsIconic(t)) ShowWindowAsync(t,SW_MINIMIZE); else activateWin(t); } else popPreview(a,anchorOf(i)); return; }
  if(auto t=tileOf(k)){ auto st=styleOf(i.owner); float z=scaleOf(i.owner),b=baseW(i.owner),lw=st.label.empty()?0:textW(st.label)+8,p=cfg.tiles?8:4,ox=i.r.left+((i.r.right-i.r.left)-b*z-lw)/2+b*z/2; // the same place and size it is drawn with
    if(!(t->click&&t->click((x-ox)/z+ox,RectF{ox-b/2+p,i.r.top,ox+b/2-p,i.r.bottom})))if(*t->panel)popPanel(t->panel,anchorOf(i)); barInvalidate(); return; }
  if(auto c=customOf(i.id)){ if(!c->target.empty())runTarget(c->target); else if(c->type==0)openSettings(4,i.id); return; }
  if(k=="start"){ if(cfg.ownStart)popPanel("start",anchorOf(i)); else shell::combo({VK_LWIN}); } else if(k=="taskview")shell::combo({VK_LWIN,VK_TAB}); else if(k=="desktop")shell::combo({VK_LWIN,'D'});
  else if(k=="network"||k=="volume"||k=="battery"||k=="sysmon"||k=="search"||k=="nowplaying"||k=="weather"||k=="notifications"||k=="screentime"||k=="shelf"||k=="brightness"||k=="claude"||k=="notes"||k=="todo")popPanel(k,anchorOf(i));
  else if(k=="clock"){ float f=(x-i.r.left)/(i.r.right-i.r.left); bool date=cfg.clockStyle==4?f<.45f:cfg.showDate&&(cfg.clockStyle==3?f>.38f&&y>(i.r.top+i.r.bottom)/2:cfg.clockStyle==1&&twoLine()?y>(i.r.top+i.r.bottom)/2:f>.55f); popPanel(date?"calendar":"time",anchorOf(i)); }
  else if(k=="tray")popTray(anchorOf(i)); else if(k=="settings")openSettings(); else if(k=="laptop")winSettings();
  else if(k=="mprev"||k=="mnext"||k=="mplay"){ if(media::get().on){ if(k=="mprev")media::prev(); else if(k=="mnext")media::next(); else media::toggle(); } else shell::combo({k=="mprev"?VK_MEDIA_PREV_TRACK:k=="mnext"?VK_MEDIA_NEXT_TRACK:VK_MEDIA_PLAY_PAUSE}); }
}
static void rclick(Item* i,POINT p){
  hotShown=true; gUi=cur; if(!i){ barMenu(POINT{p.x,cfg.edge?mon.top+stripH():mon.bottom-stripH()}); return; } string own=i->owner; POINT at=anchorOf(*i); vector<MenuItem> m;
  if(i->app&&i->app->folder){ AppP f=i->app; m.push_back({L"Rename folder",[f,at]{ string p=folderPanel(*f); folderRename(p); popPanel(p,at); }}); m.push_back({L"Open everything in it",[f]{ for(auto&a:folderApps(*f))if(a->wins.empty())launchApp(a); }}); if(cfgWhere(own)>=0)m.push_back({L"Move back to the other apps",[own]{ cfgRemove(own); cfgSaveSoon(); barInvalidate(); }}); m.push_back({L"Customise this button",[own]{openSettings(4,own);}}); m.push_back({L"",0,true}); m.push_back({L"Ungroup",[f]{ folderDissolve(f); savePinsFromApps(); barInvalidate(); }}); }
  else if(i->app){ AppP a=i->app; HWND one=i->win; m.push_back({appName(*a).empty()?L"Open":appName(*a),[a]{launchApp(a);}}); m.push_back({L"Run as administrator",[a]{launchApp(a,true);}}); m.push_back({L"",0,true});
    m.push_back({a->pinned?L"Unpin from taskbar":L"Pin to taskbar",[a]{ a->pinned=!a->pinned; savePinsFromApps(); refreshApps(); barInvalidate(); }});
    if(cfgWhere(own)>=0)m.push_back({L"Move back to the other apps",[own]{ cfgRemove(own); cfgSaveSoon(); barInvalidate(); }}); m.push_back({L"Rename",[own,at]{ popRename(own,at); }}); m.push_back({L"Customise this button",[own]{openSettings(4,own);}});
    if(!a->wins.empty()) m.push_back({one||a->wins.size()==1?L"Close window":L"Close all windows",[a,one]{ if(one)PostMessageW(one,WM_SYSCOMMAND,SC_CLOSE,0); else for(HWND h:a->wins)PostMessageW(h,WM_SYSCOMMAND,SC_CLOSE,0); }}); }
  else { if(i->kind=="start")m.push_back({L"Open the Windows Start menu",[]{shell::combo({VK_LWIN});}}); if(i->kind=="start")m.push_back({L"Windows power menu",[]{shell::combo({VK_LWIN,'X'});}}); if(i->kind=="nowplaying"){ auto v=media::list(); for(auto&q:v){ wstring key=q.key,t=q.source+L": "+q.title.substr(0,34); m.push_back({(q.playing?L"Pause ":L"Play ")+t,[key]{ media::toggle(key); }}); } if(v.size()>1)m.push_back({L"Pause everything",[]{ for(auto&q:media::list())if(q.playing)media::toggle(q.key); }}); if(!v.empty())m.push_back({L"",0,true}); } if(i->kind=="volume")m.push_back({shell::st.muted?L"Unmute":L"Mute",[]{shell::toggleMute(); barInvalidate();}});
    if(auto t=tileOf(i->kind))if(t->menu){ t->menu(m); m.push_back({L"",0,true}); } if(canName(own))m.push_back({L"Rename",[own,at]{ popRename(own,at); }}); m.push_back({L"Customise "+itemName(own),[own]{openSettings(4,own);}}); m.push_back({L"Remove from the bar",[own]{ cfgRemove(own); cfgSaveSoon(); barInvalidate(); settingsInvalidate(); }}); m.push_back({L"",0,true}); m.push_back({L"Barsmith settings",[]{openSettings();}}); }
  if(cfg.tiles)for(auto&u:units())if(u.id==own||(u.id=="apps"&&i->app&&cfgWhere(own)<0)){ string id=u.id; bool in=u.box>=0; m.insert(i->app?m.end():m.end()-2,{in?id=="apps"?L"No box behind the apps":L"No box behind this":id=="apps"?L"Put a box behind the apps":L"Put a box behind this",[id,in]{ boxOne(id,!in); }}); break; }
  popMenu(m,anchorOf(*i));
}
static AppP freshFold; static void drag(float x,bool final=false){ dragX=x; vector<Item> t; float w=0; for(auto&i:its)if(i.owner==dragId)w=std::max(w,i.r.right); float first=1e9; for(auto&i:its)if(i.owner==dragId)first=std::min(first,i.r.left); aim(x-grabDx+(w-first)/2,final); barInvalidate(); }
static void dropped(){ if(dragApp)drag(dragX,true); join.clear(); if(useLive)cfg.groups=liveG; AppP made,to=foldInto,a=dragApp; foldInto=foldNear=0; if(to&&a){ if(to->folder)folderPut(a,to); else made=folderMake(to,a); }
  if(made){ freshFold=made; SetTimer(gBar,15,60,0); } useLive=false; dragging=false; dragApp=0; dragId=""; downId=""; savePinsFromApps(); cfgSaveSoon(); settingsInvalidate(); barInvalidate(); }
static void CALLBACK winEvent(HWINEVENTHOOK,DWORD ev,HWND h,LONG obj,LONG,DWORD,DWORD){
  if(obj!=OBJID_WINDOW||!h)return; if(ev==EVENT_OBJECT_SHOW){ if(shell::isTaskbar(h)) shell::keepHidden(); return; }
  if(ev==EVENT_SYSTEM_FOREGROUND) SetTimer(gBar,5,30,0);
}
static std::atomic<bool> idle{false};
static void track(){ HWND f=GetForegroundWindow(); HWND o; while(f&&(o=GetWindow(f,GW_OWNER))&&IsWindowVisible(o))f=o; if(f&&IsIconic(f))f=0; if(f!=fgWin){ fgWin=f; for(auto&a:apps)for(HWND h:a->wins)if(h==f)a->flash=false; each([]{ if(!fullscreen)SetWindowPos(cur,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); }); barInvalidate(); } bool q=!popOpen()&&!settingsOpen(); each([&]{ checkFull(); if(inside||dragging||stretching||fullscreen)q=false; }); idle=q; }
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
  Use use_(h);
  float x=GET_X_LPARAM(l)/S,y=GET_Y_LPARAM(l)/S; if(cfg.edge)y+=(stripH()-shownPx)/S;
  if(m==msgCreated&&msgCreated){ if(tray::ownBroadcast())return 0; registered=false; shell::takeOver(); tray::explorerRestarted(); SetTimer(h,8,500,0); barInvalidate(); return 0; }
  if(m==msgHook&&msgHook){ int c=(int)w&0x7FFF; if(w==0x8006){ for(auto&a:apps)for(HWND q:a->wins)if(q==(HWND)l&&q!=fgWin){a->flash=true;barInvalidate();} } else if(c==1||c==2||c==6||c==13) SetTimer(h,5,40,0); return 0; }
  switch(m){
  case WM_APP+1: if(w)pend=false; if(seenGen!=gen||w)frame(); return 0;
  case WM_ICONS: if(drainIcons()){ barInvalidate(); popRedraw(); } return 0;
  case WM_APP+2: if(w==ABN_POSCHANGED)barInvalidate(); return 0;
  case WM_APP+9: openSettings(); return 0;
  case WM_APP+20:{ POINT cp; GetCursorPos(&cp); size_t k=act; for(size_t i=0;i<views.size();i++)if(i!=act&&PtInRect(&views[i]->mon,cp))k=i; swapTo(k); gUi=cur; POINT a={(mon.left+mon.right)/2,cfg.edge?mon.top+stripH():mon.bottom-stripH()}; for(auto&i:its)if(i.kind=="start")a=anchorOf(i); if(popOpen()){ popClose(); if(popJustClosed("start"))return 0; } popPanel("start",a); return 0; }
  case WM_APP+21:{ wstring* v=(wstring*)l; wstring n=*v; delete v; update::install(n); return 0; }
  case WM_CLIPBOARDUPDATE: shelf::onClipboard(); return 0;
  case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
  case WM_TIMER:
    if(w==11){ each(checkInside); each([]{ if(dragging&&dragApp&&!dragApp->folder&&!(foldNear&&foldInto==foldNear))drag(dragX); }); }
    if(w==15){ KillTimer(h,15); AppP f=freshFold; freshFold=0; if(f){ frame(); each([&]{ if(gUi!=cur&&views.size()>1)return; for(auto&i:its)if(i.app==f){ string p=folderPanel(*f); folderRename(p); POINT at=anchorOf(i); popPanel(p,at); break; } }); } } // a new folder opens at once, ready to be named
    if(w==2){ shell::keepHidden(); tray::keepFirst(); each(hoverTick); each([]{ if(gUi==cur&&popOpen()){ POINT p; GetCursorPos(&p); RECT r; GetWindowRect(cur,&r); if(!PtInRect(&r,p)&&!popContains(p)&&popOpen()&&!popIsMenu()){ static DWORD out; DWORD n=GetTickCount(); if(!out||n-out>2000)out=n; if(n-out>350){ out=0; popClose(); } } } }); }
    if(w==3){ for(auto&g:cfg.groups)for(auto&id:g.ids)if(auto t=tileOf(id))if(t->tick&&t->tick())barInvalidate();
      static wstring last; wstring n=fmtTime()+fmtDate(); panelTick(); musicTick(); if(shell::pollFast()|(n!=last)){ last=n; barInvalidate(); } track(); if(refreshApps())barInvalidate(); }
    if(w==4){ tray::prune(); if(shell::pollSlow())barInvalidate(); }
    if(w==14){ if(cfg.screentime)screentime::tick(); static int n; if(++n%30==0){ if(!cfg.lat.empty())weather::tick(); if(cfgWhere("screentime")>=0||cfgWhere("claude")>=0)barInvalidate(); } }
    if(w==13){ extern void ringTick(); ringTick(); }
    if(w==12){ SetTimer(h,12,10*60*1000,0); if(cfg.autoUpdate)update::run(true); }
    if(w==5){ KillTimer(h,5); track(); if(refreshApps())barInvalidate(); }
    if(w==8){ KillTimer(h,8); syncViews(); each(appbar); barInvalidate(); } if(w==9){ KillTimer(h,9); cfgSave(cfgPath()); }
    if(w==10){ KillTimer(h,10); each(appbar); each([]{ if(!fullscreen)SetWindowPos(cur,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); }); }
    return 0;
  case WM_SETCURSOR: if(LOWORD(l)==HTCLIENT&&(stretching||(edgeHot.on()&&edgeWnd==cur))){ SetCursor(LoadCursor(0,IDC_SIZEWE)); return TRUE; } break;
  case WM_MOUSEMOVE:{ if(stretching){ stretchTo(x); return 0; } if(edgeDown.on()&&(w&MK_LBUTTON)&&abs(GET_X_LPARAM(l)-downPt.x)>4*S){ stretching=true; downId=""; before0=units(); spots.clear(); for(auto&u:before0)spots.push_back({its[u.a].r.left,its[u.b].r.right}); SetCapture(h); popClose(); setHot(""); stretchTo(x); return 0; }
    if(moveBar){ if(abs(GET_Y_LPARAM(l)-downPt.y)>12*S)SetCursor(LoadCursor(0,IDC_SIZENS)); return 0; } if(!tracking){ TRACKMOUSEEVENT t={sizeof t,TME_LEAVE,h,0}; TrackMouseEvent(&t); tracking=true; } checkInside();
    if(!downId.empty()&&(w&MK_LBUTTON)){ if(!dragging&&abs(GET_X_LPARAM(l)-downPt.x)>7*S){ Item* s0=0; for(auto&q:its)if(q.id==downId)s0=&q; if(s0){ gUi=cur; dragId=s0->owner; dragApp=s0->app; float first=1e9; for(auto&q:its)if(q.owner==dragId)first=std::min(first,q.r.left); grabDx=downPt.x/S-first; dragging=true; SetCapture(h); popClose(); } } if(dragging){ drag(x); return 0; } }
    { Edge e=w&MK_LBUTTON?edgeDown:edgeAt(x,y); if(!(e==edgeHot)||edgeWnd!=cur){ edgeHot=e; edgeWnd=cur; barInvalidate(); } if(e.on())SetCursor(LoadCursor(0,IDC_SIZEWE)); } Item* i=at(x,y); if(i&&i->kind=="nowplaying"){ int p=npPart(*i,x); if(p!=npHot){ npHot=p; barInvalidate(); } } setHot(i?i->id:""); if(!i&&popOpen()&&!popIsMenu())popClose(); return 0; }
  case WM_CAPTURECHANGED: if(stretching){ stretching=false; edgeDown=edgeHot=Edge(); cfgSaveSoon(); settingsInvalidate(); barInvalidate(); } moveBar=false; if(dragging)dropped(); return 0;
  case WM_MOUSELEAVE: tracking=false; if(!stretching)edgeDown=edgeHot=Edge(); checkInside(); if(!dragging)downId=""; setHot(""); barInvalidate(); return 0;
  case WM_LBUTTONDOWN:{ edgeDown=edgeAt(x,y); edgeWnd=cur; Item* i=at(x,y); if(!i&&!edgeDown.on()){ popClose(); moveBar=true; SetCapture(h); } downId=i?i->id:""; downPt={GET_X_LPARAM(l),GET_Y_LPARAM(l)}; barInvalidate(); return 0; }
  case WM_LBUTTONUP:{ if(stretching){ ReleaseCapture(); checkInside(); return 0; } edgeDown=Edge(); if(moveBar){ moveBar=false; ReleaseCapture(); SetCursor(LoadCursor(0,IDC_ARROW)); POINT p; GetCursorPos(&p); int e=p.y<(mon.top+mon.bottom)/2?1:0; if(e!=cfg.edge&&abs(GET_Y_LPARAM(l)-downPt.y)>60*S){ cfg.edge=e; barApply(); cfgSaveSoon(); settingsInvalidate(); } checkInside(); return 0; } if(dragging){ dropped(); ReleaseCapture(); checkInside(); return 0; } string d=downId; downId=""; Item* i=at(x,y); if(i&&i->id==d){ Item c=*i; click(c,x,y);} barInvalidate(); return 0; }
  case WM_MBUTTONUP:{ Item* i=at(x,y); if(i&&i->app)launchApp(i->app); else if(i&&i->kind=="nowplaying")npPress(2); else if(i&&i->kind=="volume"){ shell::toggleMute(); barInvalidate(); } return 0; }
  case WM_RBUTTONUP:{ POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)}; ClientToScreen(h,&p); Item* i=at(x,y); if(i){ Item c=*i; rclick(&c,p);} else rclick(0,p); return 0; }
  case WM_MOUSEWHEEL:{ POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)}; ScreenToClient(h,&p); Item* i=at(p.x/S,p.y/S); if(i)if(auto t=tileOf(i->kind)){ if(t->wheel){ t->wheel(GET_WHEEL_DELTA_WPARAM(w)>0?1:-1); barInvalidate(); } return 0; } if(i&&i->kind=="nowplaying"){ int d=GET_WHEEL_DELTA_WPARAM(w)>0?1:-1; auto n=media::get(); if(media::list().size()>1&&npPart(*i,p.x/S)==4)media::cycle(-d); else if(n.vol>=0){ float v=std::max(0.f,std::min(1.f,n.vol+d*cfg.volumeStep/100.f)); media::setVolume(v); if(!popIsMenu())popTip(L"Music volume "+pct((int)roundf(v*100)),anchorOf(*i)); hotShown=true; } else if(media::list().size()>1)media::cycle(-d); return 0; } if(i&&i->kind=="brightness"){ int b=power::level(); if(b>=0){ if(popIsMenu())popClose(); power::want(b+(GET_WHEEL_DELTA_WPARAM(w)>0?5:-5)); popTip(tipOf(*i),anchorOf(*i)); hotShown=true; } return 0; } if(i&&i->kind=="volume"){ if(popIsMenu())popClose(); shell::setVolume(shell::st.vol+(GET_WHEEL_DELTA_WPARAM(w)>0?1:-1)*cfg.volumeStep/100.f); popTip(tipOf(*i),anchorOf(*i)); hotShown=true; barInvalidate(); } return 0; }
  case WM_DROPFILES:{ HDROP d=(HDROP)w; wchar_t b[1024]; UINT n=DragQueryFileW(d,~0u,0,0); for(UINT i=0;i<n;i++) if(DragQueryFileW(d,i,b,1024))pinFile(b); DragFinish(d); barInvalidate(); return 0; }
  case WM_DISPLAYCHANGE: case WM_DPICHANGED: barApply(); SetTimer(gBar,8,300,0); return 0;
  case WM_SETTINGCHANGE: if(w==SPI_SETDESKWALLPAPER||(l&&!wcscmp((const wchar_t*)l,L"ImmersiveColorSet")))glass::changed(); return 0;
  case WM_TIMECHANGE: barInvalidate(); return 0;
  case WM_HOTKEY:{ int i=(int)w-20; if(i<0){ quitApp(); return 0; } if(i==0)npPress(2); else if(i==1)media::next(); else if(i==2)media::prev(); else { auto n=media::get(); if(n.vol>=0)media::setVolume(std::max(0.f,std::min(1.f,n.vol+(i==3?.05f:-.05f)))); } return 0; }
  case WM_APP+22: if(w==VK_MEDIA_NEXT_TRACK)media::next(); else if(w==VK_MEDIA_PREV_TRACK)media::prev(); else if(w==VK_MEDIA_PLAY_PAUSE)npPress(2); else { auto n=media::get(); if(n.on&&n.playing)media::toggle(); } return 0;
  case WM_ENDSESSION: if(w&&h==gBar){ screentime::flush(); cfgSave(cfgPath()); shell::restore(); } return 0;
  case WM_CLOSE: quitApp(); return 0;
  case WM_DESTROY:{ if(h!=gBar)return 0; tray::stop(); each([]{ APPBARDATA a={sizeof a}; a.hWnd=cur; if(registered)SHAppBarMessage(ABM_REMOVE,&a); registered=false; }); shell::restore(); PostQuitMessage(0); return 0; }
  }
  return DefWindowProcW(h,m,w,l);
}
// The progress line on the bar moves a pixel at a time, so the bar is only drawn again when there is a new pixel to show.
void musicTick(){ static int last=-1; static bool was; auto n=media::get(); bool sp=spotify::get().on; gMediaKeys=cfg.spKeys&&sp&&(!n.on||n.spotify); int at=n.on&&n.len>0?(int)(300*n.pos/n.len):-1; if(at!=last||n.playing!=was){ last=at; was=n.playing; if(cfgWhere("nowplaying")>=0)barInvalidate(); } static bool first=true; if(first){ first=false; hotkeys(true); } }
bool barMusicAt(POINT p){ bool r=false; each([&]{ if(p.x<mon.left||p.x>=mon.right||slideTo)return; int y0=cfg.edge?mon.top:mon.bottom-stripH(); Item* i=at((p.x-mon.left)/S,(p.y-y0)/S); if(i&&i->kind=="nowplaying"&&npPart(*i,(p.x-mon.left)/S))r=true; }); return r; }
// Dragging an app out of its folder: the bar takes over the drag, as if it had started there.
void barDragOut(const AppP& a){ Use use_(gUi&&IsWindow(gUi)?gUi:gBar); popClose(); a->fold=L""; a->iconPx=0; POINT p; GetCursorPos(&p); float x=(p.x-mon.left)/S; dragId=appId(*a); dragApp=a; downId="a"+hx(a.get()); grabDx=cfg.btnWidth/2.f; dragX=x; dragging=true; foldInto=foldNear=0; px[downId]=x-grabDx; useLive=true; liveG=cfg.groups; SetCapture(cur); if(!(GetAsyncKeyState(VK_LBUTTON)&0x8000)){ dropped(); ReleaseCapture(); return; } aim(x); barInvalidate(); }
void barTell(const AppP& a,POINT at){ popPreview(a,at); }
int folderIconPx(){ return (int)ceilf(46*maxS); }
// ---- the user's own shortcuts ---- Windows does the matching, so no other key press is seen
const wchar_t* const kHotkeys[5]={L"Play or pause",L"Next",L"Previous",L"Volume up",L"Volume down"}; static bool refused[5],held[5];
int& hotkeyOf(int i){ int* k[]={&cfg.spKeyPlay,&cfg.spKeyNext,&cfg.spKeyPrev,&cfg.spKeyUp,&cfg.spKeyDown}; return *k[i]; }
bool hotkeyRefused(int i){ return refused[i]; }
void hotkeys(bool on){ for(int i=0;i<5;i++){ if(held[i])UnregisterHotKey(gBar,20+i); held[i]=refused[i]=false; int k=hotkeyOf(i); if(!on||!k)continue; held[i]=RegisterHotKey(gBar,20+i,(k>>8)|(i<3?MOD_NOREPEAT:0),k&255)!=0; refused[i]=!held[i]; } }
wstring comboName(int c){ wstring s; int m=c>>8,v=c&255; if(m&MOD_CONTROL)s+=L"Ctrl+"; if(m&MOD_ALT)s+=L"Alt+"; if(m&MOD_SHIFT)s+=L"Shift+"; if(m&MOD_WIN)s+=L"Win+"; if(v>=VK_F1&&v<=VK_F24)return s+L"F"+std::to_wstring(v-VK_F1+1); switch(v){ case VK_LEFT:return s+L"\u2190"; case VK_UP:return s+L"\u2191"; case VK_RIGHT:return s+L"\u2192"; case VK_DOWN:return s+L"\u2193"; case VK_PRIOR:return s+L"PgUp"; case VK_NEXT:return s+L"PgDn"; case VK_HOME:return s+L"Home"; case VK_END:return s+L"End"; case VK_INSERT:return s+L"Ins"; case VK_DELETE:return s+L"Del"; case VK_SPACE:return s+L"Space"; } wchar_t b[64]=L""; int n=GetKeyNameTextW(MapVirtualKeyW(v,MAPVK_VK_TO_VSC)<<16,b,64); return s+(n>0?wstring(b,n):L"Key "+std::to_wstring(v)); }
bool barIdle(){ return idle; } // asked from the update thread, so only this flag is touched
void quitApp(){ screentime::flush(); cfgSave(cfgPath()); DestroyWindow(gBar); }
static HWND newBar(const RECT& m){ return CreateWindowExW(WS_EX_LAYERED|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_ACCEPTFILES,L"BarsmithBar",L"Barsmith",WS_POPUP,m.left,m.bottom-48,m.right-m.left,48,0,0,gInst,0); }
static BOOL CALLBACK monCb(HMONITOR m,HDC,LPRECT,LPARAM l){ ((vector<HMONITOR>*)l)->push_back(m); return TRUE; }
// Matches the bars to the screens that are plugged in right now. The first one is always the main screen.
static void syncViews(){
  static bool busy=false; if(busy||views.empty()||!gBar)return; busy=true; size_t was=act; HWND keep=cur; swapTo(0); hmon=MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY); monRect(); vector<HMONITOR> ms; if(cfg.allScreens)EnumDisplayMonitors(0,0,monCb,(LPARAM)&ms);
#ifdef BARSMITH_DEMO
  if(getenv("TWO")&&cfg.allScreens)ms.push_back((HMONITOR)0x7777);
#endif

  for(size_t i=1;i<views.size();){ View& v=*views[i]; if(std::find(ms.begin(),ms.end(),v.hmon)!=ms.end()&&v.hmon!=hmon){ MONITORINFO q={sizeof q}; if(screenOf(v.hmon,q))v.mon=q.rcMonitor; i++; continue; } if(gUi==v.cur){ popClose(); gUi=gBar; } if(v.registered){ APPBARDATA a={sizeof a}; a.hWnd=v.cur; SHAppBarMessage(ABM_REMOVE,&a); } HWND dead=v.cur; views.erase(views.begin()+i); DestroyWindow(dead); }
  for(HMONITOR m:ms){ if(m==hmon)continue; bool have=false; for(size_t i=1;i<views.size();i++)if(views[i]->hmon==m)have=true; MONITORINFO q={sizeof q}; if(have||!screenOf(m,q))continue; auto v=std::make_unique<View>(); v->hmon=m; v->mon=q.rcMonitor; v->leftAt=GetTickCount()+1200; v->cur=newBar(q.rcMonitor); if(!v->cur)continue; UINT d=GetDpiForWindow(v->cur); v->S=d?d/96.f:1; ShowWindow(v->cur,SW_SHOWNA); views.push_back(std::move(v)); SetTimer(gBar,8,300,0); }
  for(size_t i=0;i<views.size();i++)if(i&&views[i]->cur==keep&&was)swapTo(i); busy=false; gen++; }
bool barCreate(){
  WNDCLASSW c={}; c.lpfnWndProc=proc; c.hInstance=gInst; c.hCursor=LoadCursor(0,IDC_ARROW); c.lpszClassName=L"BarsmithBar"; RegisterClassW(&c); monRect();
  hmon=MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY); gBar=cur=gUi=newBar(mon); if(!gBar)return false;
  S=GetDpiForWindow(gBar)/96.f; if(S<=0)S=1; maxS=S; views.push_back(std::make_unique<View>());
  for(auto&p:cfg.pins){ auto a=std::make_shared<App>(); a->aumid=p.aumid;a->exe=p.exe;a->name=p.name;a->launch=p.launch;a->pinned=true;a->fold=p.fold;a->folder=p.folder; apps.push_back(a); }
  for(auto&a:apps)if(!a->fold.empty()&&!folderOf(*a))a->fold=L"";
  refreshApps(); shell::pollFast(); shell::pollSlow(); fgWin=GetForegroundWindow();
  msgCreated=RegisterWindowMessageW(L"TaskbarCreated"); msgHook=RegisterWindowMessageW(L"SHELLHOOK"); RegisterShellHookWindow(gBar);
  animEv=CreateEventW(0,TRUE,FALSE,0); CloseHandle(CreateThread(0,0,pacer,0,0,0)); leftAt=GetTickCount(); shell::takeOver(); appbar(); frame(); tray::start(); SetTimer(gBar,11,30,0);
#ifdef BARSMITH_DEMO
  SetTimer(gBar,12,4000,0);
#else
  SetTimer(gBar,12,45000,0);
#endif
 ShowWindow(gBar,SW_SHOWNA); startmenu::start(); media::start(); spotify::start(); jot::start(); notif::start(); finder::start(); screentime::start(); devices::start(); power::refreshLevel(); AddClipboardFormatListener(gBar); SetTimer(gBar,14,1000,0); if(!cfg.lat.empty())weather::tick();
  SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,0,winEvent,0,0,WINEVENT_OUTOFCONTEXT); SetWinEventHook(EVENT_OBJECT_SHOW,EVENT_OBJECT_SHOW,0,winEvent,0,0,WINEVENT_OUTOFCONTEXT);
  RegisterHotKey(gBar,1,MOD_CONTROL|MOD_ALT|MOD_SHIFT,'B');
  SetTimer(gBar,2,100,0); SetTimer(gBar,3,500,0); SetTimer(gBar,4,3000,0); SetTimer(gBar,10,1500,0); barApply(); return true;
}
