// The system tiles: processor, memory, busiest apps, Task Manager, storage, internet speed, quick switches, microphone, power and recycle bin.
#include "sysinfo.h"
#include <thread>
float procPanel(bool mem); float storagePanel(); float speedPanel(); float quickPanel(); float powerPanel(); void sysOpened(); // panels_sys.inl
namespace sys {
// Symbols on a 24 grid, z wide.
void sym(Sym s,float x,float y,float z,Col c,bool off,float w){
  float k=z/24; if(w<=0)w=std::max(1.2f,k*2.1f); auto X=[&](float v){ return x+(v-12)*k; }; auto Y=[&](float v){ return y+(v-12)*k; }; auto ln=[&](float a,float b,float d,float e){ gfx::line(X(a),Y(b),X(d),Y(e),c,w); }; auto box=[&](float a,float b,float d,float e,float r,bool full){ RectF q={X(a),Y(b),X(d),Y(e)}; if(full)gfx::fill(q,r*k,c); else gfx::stroke(q,r*k,c,w); }; auto arc=[&](float a,float b,float r,float f,float t){ gfx::arc(X(a),Y(b),r*k,f,t,c,w); }; auto poly=[&](std::initializer_list<D2D1_POINT_2F> p,bool full){ vector<D2D1_POINT_2F> v; for(auto&q:p)v.push_back({X(q.x),Y(q.y)}); gfx::poly(v,c,full,w); };
  switch(s){
  case CHIP: box(6,6,18,18,3,false); box(9.6f,9.6f,14.4f,14.4f,1.2f,true); for(float p:z<16?vector<float>{8.8f,15.2f}:vector<float>{8.4f,12.f,15.6f}){ ln(p,2.6f,p,6); ln(p,18,p,21.4f); ln(2.6f,p,6,p); ln(18,p,21.4f,p); } break;
  case MEM: box(2.5f,6,21.5f,15.5f,1.8f,true); for(float p:z<16?vector<float>{4.8f,12.f,19.2f}:vector<float>{5.f,8.5f,12.f,15.5f,19.f})ln(p,15.5f,p,19.5f); break;
  case DISK: box(3,6,21,18,3.4f,false); ln(6.8f,14.4f,12.6f,14.4f); gfx::circle(X(17),Y(14.4f),1.5f*k,c,true); break;
  case WIFI: gfx::circle(X(12),Y(18.4f),1.9f*k,c,true); arc(12,18.4f,5.6f,-135,-45); arc(12,18.4f,10,-135,-45); arc(12,18.4f,14.4f,-135,-45); break;
  case BT: poly({{6.8f,7.6f},{17,16.2f},{12,20.8f},{12,3.2f},{17,7.8f},{6.8f,16.4f}},false); break;
  case MOON:{ vector<D2D1_POINT_2F> v; for(int i=0;i<=26;i++){ float a=(6+i*(260.f/26))*.0174533f; v.push_back({X(11.6f+8.8f*cosf(a)),Y(12.4f+8.8f*sinf(a))}); } auto e=v.back(),b=v.front(); for(int i=1;i<14;i++){ float t=i/14.f,u=1-t; v.push_back({u*u*e.x+2*u*t*X(9.6f)+t*t*b.x,u*u*e.y+2*u*t*Y(14.4f)+t*t*b.y}); } gfx::poly(v,c,true); break; }
  case MICRO: box(8.6f,2.6f,15.4f,14,3.4f,true); arc(12,10.8f,6.8f,0,180); ln(12,17.6f,12,21); ln(8.8f,21,15.2f,21); break;
  case CUP: poly({{4.5f,10},{4.5f,16},{5.2f,18},{7,19.4f},{13,19.4f},{14.8f,18},{15.5f,16},{15.5f,10},{4.5f,10}},false); arc(15.6f,13.2f,3.2f,-85,85); ln(7.6f,3.6f,7.6f,6.6f); ln(12.2f,3.6f,12.2f,6.6f); break;
  case POWER: arc(12,13,8,-52,232); ln(12,3.2f,12,11.6f); break;
  case TRASH: ln(4,6.4f,20,6.4f); poly({{9,6},{9.6f,3.4f},{14.4f,3.4f},{15,6}},false); poly({{5.8f,6.4f},{6.9f,20.6f},{17.1f,20.6f},{18.2f,6.4f}},false); ln(10,10.4f,10.3f,16.8f); ln(14,10.4f,13.7f,16.8f); break;
  case LOCK: box(5,10.6f,19,20.6f,2.6f,true); arc(12,9.6f,4.5f,180,360); ln(7.5f,9.4f,7.5f,11.4f); ln(16.5f,9.4f,16.5f,11.4f); break;
  case RESTART: arc(12,12.6f,8,-40,250); poly({{18.9f,2.8f},{18.4f,7.7f},{13.5f,7.2f}},false); break;
  case LEAVE: poly({{13.5f,4},{5,4},{5,20},{13.5f,20}},false); ln(10,12,20.4f,12); poly({{16.4f,7.8f},{20.6f,12},{16.4f,16.2f}},false); break;
  case DOWN: ln(12,4,12,19); poly({{6,13.4f},{12,19.4f},{18,13.4f}},false); break;
  case UP: ln(12,5,12,20); poly({{6,10.6f},{12,4.6f},{18,10.6f}},false); break;
  case PULSE: box(2.8f,4,21.2f,20,3,false); poly({{5.8f,12.6f},{8.8f,12.6f},{11,8},{13.6f,16.2f},{15.4f,12.6f},{18.2f,12.6f}},false); break;
  case MORE: poly({{7,14.6f},{12,9.4f},{17,14.6f}},false); break; }
  if(off)ln(4,4,20.4f,20.4f); }
void curve(RectF r,const vector<float>& v,float top,Col c,bool area){ size_t n=v.size(); if(n<2||top<=0)return; vector<D2D1_POINT_2F> p; for(size_t i=0;i<n;i++)p.push_back({r.left+(r.right-r.left)*i/(n-1),r.bottom-(r.bottom-r.top)*std::max(0.f,std::min(1.f,v[i]/top))}); for(size_t i=1;i<n;i++)gfx::line(p[i-1].x,p[i-1].y,p[i].x,p[i].y,c,1.7f); if(area){ p.push_back({r.right,r.bottom}); p.push_back({r.left,r.bottom}); gfx::poly(p,alpha(c,.18f),true); } }
}
using namespace sys;
static float hOf(RectF r){ return r.bottom-r.top; } static float mid(RectF r){ return (r.top+r.bottom)/2; } static float inner(float h){ return std::max(18.f,h-12); }
static bool dif(wstring& was,const wstring& now){ if(was==now)return false; was=now; return true; } // did what the tile shows change?
static float wide(const wchar_t* t,float size,int weight=700){ return ceilf(gfx::measure(t,size,weight,cfg.font)); }
// ---- processor, memory ----
static float dialW(float h){ float k=inner(h); return k+k*.2f+std::max(wide(L"88%",k*.43f),wide(L"RAM",k*.27f,600))+2; }
static void dial(const TileIn& in,int p,Sym s,const wchar_t* name){
  RectF r=in.r; float k=std::min(hOf(r),inner(cfg.height)),w=std::max(3.f,k*.115f),R=k/2-w/2-.5f,cx=r.left+k/2,cy=mid(r); tl::ring(cx,cy,R,w,p/100.f,tl::level(p),in.fg); sym(s,cx,cy+(s==MEM?k*.012f:0),k*.46f,in.fg); float x=r.left+k*1.2f; wstring t=p>99?L"100":std::to_wstring(p)+L"%"; float z=k*.43f,l=k*.27f; tl::num(t,RectF{x,cy-z*1.13f,r.right+12,cy+z*.17f},z,in.fg); tl::txt(name,RectF{x+.5f,cy+z*.12f,r.right+12,cy+z*.12f+l*1.4f},l,alpha(in.fg,.62f),0,600); }
static void cpuDraw(const TileIn& in){ need(CPU); dial(in,get()->cpu,CHIP,L"CPU"); } static void ramDraw(const TileIn& in){ need(CPU); dial(in,get()->ram,MEM,L"RAM"); }
static wstring cpuTip(){ auto s=get(); return L"Processor "+std::to_wstring(s->cpu)+L"%"; } static wstring ramTip(){ auto s=get(); return L"Memory: "+size(s->memUsed)+L" of "+size(s->memAll); }
static bool cpuTick(){ static wstring w; need(CPU); return dif(w,std::to_wstring(get()->cpu)); } static bool ramTick(){ static wstring w; need(CPU); return dif(w,std::to_wstring(get()->ram)); }
static void openTasks(){ std::thread([]{ CoInitializeEx(0,COINIT_APARTMENTTHREADED); ShellExecuteW(0,0,L"taskmgr.exe",0,0,SW_SHOWNORMAL); CoUninitialize(); }).detach(); }
static void taskMenu(vector<MenuItem>& m){ m.push_back({L"Task Manager",[]{ openTasks(); }}); }
// ---- busiest apps ----
static float topW(float h){ return 118+std::min(60.f,inner(h)*.9f); }
static void topDraw(const TileIn& in){
  need(CPU|sys::PROC); auto s=get(); RectF r=in.r; float h=std::min(hOf(r)-2,56.f); int n=h>=25?3:2; float rh=h/n,z=std::min(12.5f,rh*.8f),y=mid(r)-h/2; if(!s->procs){ tl::txt(L"Looking...",r,11.5f,alpha(in.fg,.6f),1); return; }
  static const Col spare[]={0xFF5AA2FF,0xFF34C759,0xFFFF9F0A}; for(int i=0;i<n&&i<(int)s->byCpu.size();i++,y+=rh){ auto&p=s->byCpu[i]; float q=std::min(16.f,rh*.86f),cy=y+rh/2; PixP ic=p.path.empty()?0:pathIcon(p.path,p.name,(int)ceilf(q*GetDpiForWindow(gBar)/96.f)); if(ic)gfx::image(ic,RC(r.left,cy-q/2,q,q)); else gfx::fill(RC(r.left+1,cy-q/2+1,q-2,q-2),q*.28f,spare[i%3]); wstring v=percent(p.cpu); float vw=wide(v.c_str(),z)+3; gfx::clip(RectF{r.left,y,r.right-vw-3,y+rh+1}); tl::txt(p.name,RectF{r.left+q+7,y,r.right-vw-3,y+rh},z,in.fg); gfx::unclip(); tl::num(v,RectF{r.right-vw-6,y,r.right,y+rh},z,alpha(in.fg,i?.75f:1),2); } }
static wstring topTip(){ auto s=get(); return s->procs&&!s->byCpu.empty()?L"Busiest: "+s->byCpu[0].name:L"Busiest apps"; }
static bool topTick(){ static wstring w; need(CPU|sys::PROC); auto s=get(); wstring t; for(size_t i=0;i<s->byCpu.size()&&i<3;i++)t+=s->byCpu[i].name+percent(s->byCpu[i].cpu); return dif(w,t); }
// ---- storage ----
static const Drive* sysDrive(const SnapP& s){ for(auto&d:s->drives)if(d.sys&&d.total)return &d; return 0; }
static float stoW(float h){ float k=inner(h); return std::max(92.f,wide(L"888 GB",k*.42f)+5+wide(L"free",k*.3f,500)+4); }
static void stoDraw(const TileIn& in){ need(DRIVES); auto s=get(); auto d=sysDrive(s); RectF r=in.r; float k=std::min(hOf(r),inner(cfg.height)),z=k*.42f,cy=mid(r),bh=std::max(4.f,k*.15f); wstring t=d?size(d->free):L"..."; float w=wide(t.c_str(),z); RectF a={r.left,cy-k*.47f,r.right+6,cy+k*.13f}; tl::num(t,a,z,in.fg); a.left+=w+5; a.top+=z*.12f; tl::txt(L"free",a,k*.3f,alpha(in.fg,.6f)); float used=d?1-(float)((double)d->free/d->total):0; tl::bar(RC(r.left,cy+k*.24f,r.right-r.left,bh),used,used>.9f?tl::bad():used>.8f?tl::warn():tl::acc(),in.fg); }
static wstring stoTip(){ auto s=get(); auto d=sysDrive(s); return d?d->name+L": "+size(d->free)+L" free of "+size(d->total):L"Storage"; }
static bool stoTick(){ static wstring w; need(DRIVES); auto s=get(); auto d=sysDrive(s); return dif(w,d?size(d->free):L""); }
// ---- internet speed ----
extern const Col kUp; const Col kUp=0xFFA77BFF;
static float netZ(float h){ return std::min(14.f,inner(h)*.33f); }
static float netW(float h){ float z=netZ(h); return z+6+wide(L"888 KB/s",z)+10+std::max(44.f,inner(h)*1.25f); }
static void netDraw(const TileIn& in){ need(NET); auto s=get(); RectF r=in.r; float z=netZ(cfg.height),cy=mid(r),g=z*.78f,x=r.left+z+6,tw=wide(L"888 KB/s",z); auto row=[&](float y,Sym a,Col c,float v){ sym(a,r.left+z*.5f,y,z*1.12f,c,false,std::max(1.6f,z*.15f)); tl::num(s->net?speed(v):L"-",RectF{x,y-z,x+tw+8,y+z},z,s->net?in.fg:alpha(in.fg,.5f)); }; row(cy-g,DOWN,tl::acc(),s->down); row(cy+g,UP,kUp,s->up);
  RectF c={x+tw+10,cy-g-z*.5f,r.right,cy+g+z*.5f}; float top=20*1024; vector<float> a=s->downs,b=s->ups; if(a.size()>30){ a.erase(a.begin(),a.end()-30); b.erase(b.begin(),b.end()-30); } for(float f:a)top=std::max(top,f); for(float f:b)top=std::max(top,f); gfx::fill(RC(c.left,c.bottom-.5f,c.right-c.left,1),0,alpha(in.fg,.18f)); if(a.size()>1){ float w=(c.right-c.left)*(a.size()-1)/29; RectF q=c; q.left=c.right-w; q.bottom-=1; curve(q,b,top*1.05f,kUp,false); curve(q,a,top*1.05f,tl::acc()); } }
static wstring netTip(){ auto s=get(); return s->net?L"Down "+speed(s->down)+L", up "+speed(s->up):L"Not connected"; }
static bool netTick(){ static wstring w; static bool moved=false; need(NET); auto s=get(); wstring t=speed(s->down)+speed(s->up)+(s->net?L"1":L"0"); static unsigned n; bool any=false; for(float f:s->downs)if(f>200)any=true; for(float f:s->ups)if(f>200)any=true; bool step=(any||moved)&&n!=s->ver; n=s->ver; moved=any; return dif(w,t)|step; } // the chart only moves while it has something in it
// ---- quick switches ----
bool quickOn(int i){ auto s=get(); return i==0?s->wifiOn&&s->wifi:i==1?s->btOn:i==2?s->dark:i==3?s->muted&&s->mic:awake(); }
bool quickHas(int i){ auto s=get(); return i==0?s->wifi:i==1?s->bt:i==3?s->mic:true; }
void quickPress(int i){ bool on=quickOn(i); if(!quickHas(i)){ const wchar_t* t=i==0?L"ms-settings:network-wifi":i==1?L"ms-settings:bluetooth":L"ms-settings:sound"; std::thread([t]{ CoInitializeEx(0,COINIT_APARTMENTTHREADED); ShellExecuteW(0,0,t,0,0,SW_SHOWNORMAL); CoUninitialize(); }).detach(); } else if(i==0)setWifi(!on); else if(i==1)setBt(!on); else if(i==2)setDark(!on); else if(i==3)setMic(!on); else setAwake(!on); barInvalidate(); popRedraw(); }
extern const Sym kQuick[5]; const Sym kQuick[5]={WIFI,BT,MOON,MICRO,CUP}; static const int QN=6; // five switches and the arrow, all in cells of the same width
static float togW(float h){ return QN*(inner(h)*.86f+5); }
static int togAt(float x,RectF r){ float f=(x-r.left)/(r.right-r.left); return std::max(0,std::min(QN-1,(int)(f*QN))); }
static void togDraw(const TileIn& in){ need(QUICK|MIC); RectF r=in.r; float cw=(r.right-r.left)/QN,cy=mid(r),R=std::min(inner(cfg.height)*.43f,cw/2-1.5f); int hot=in.mx>=r.left&&in.mx<r.right?togAt(in.mx,r):-1; for(int i=0;i<QN;i++){ float cx=r.left+cw*(i+.5f); if(i==5){ if(hot==5)tl::round(cx,cy,R,alpha(in.fg,.12f)); sym(MORE,cx,cy,R*1.15f,alpha(in.fg,hot==5?1:.65f),false,1.8f); break; } bool on=quickOn(i),has=quickHas(i); Col c=i==3?tl::bad():tl::acc(); tl::round(cx,cy,R,on?c:alpha(in.fg,hot==i?.20f:.11f)); if(on&&hot==i)tl::round(cx,cy,R,0x22FFFFFF); sym(kQuick[i],cx,cy,R*(i==0?1.12f:1.16f),on?tl::onC(c):alpha(in.fg,has?.92f:.35f),(i==3&&on)||(i<2&&has&&!on)); } }
static bool togClick(float x,RectF r){ int i=togAt(x,r); if(i==5)return false; quickPress(i); return true; }
static bool togTick(){ static wstring w; need(QUICK|MIC); wstring t; for(int i=0;i<5;i++)t+=quickHas(i)?quickOn(i)?L"2":L"1":L"0"; return dif(w,t); }
static wstring togTip(){ wstring t; const wchar_t* n[]={L"Wi-Fi",L"Bluetooth",L"dark mode",L"microphone muted",L"kept awake"}; for(int i=0;i<5;i++)if(quickOn(i))t+=(t.empty()?L"On: ":L", ")+wstring(n[i]); return t.empty()?L"Quick switches":t; }
// ---- microphone, Task Manager, power, recycle bin ----
static float oneW(float h){ return inner(h)*.92f; }
static void badge(RectF r,float& cx,float& cy,float& R){ cx=(r.left+r.right)/2; cy=mid(r); R=std::min(inner(cfg.height)*.46f,hOf(r)/2); }
static void micDraw(const TileIn& in){ need(MIC); auto s=get(); float cx,cy,R; badge(in.r,cx,cy,R); bool m=s->mic&&s->muted; tl::round(cx,cy,R,m?tl::bad():alpha(in.fg,in.mx>=0?.18f:.10f)); sym(MICRO,cx,cy,R*1.15f,m?0xFFFFFFFF:alpha(in.fg,s->mic?.95f:.35f),m||!s->mic); }
static bool micClick(float,RectF){ auto s=get(); if(s->mic)setMic(!s->muted); return true; } static wstring micTip(){ auto s=get(); return !s->mic?L"No microphone found":s->muted?L"Microphone is muted. Click to turn it on":L"Microphone is on. Click to mute"; }
static bool micTick(){ static wstring w; need(MIC); auto s=get(); return dif(w,s->mic?s->muted?L"2":L"1":L"0"); } static void micMenu(vector<MenuItem>& m){ m.push_back({L"Sound settings",[]{ ShellExecuteW(0,0,L"ms-settings:sound",0,0,SW_SHOWNORMAL); }}); }
static void tmDraw(const TileIn& in){ float cx,cy,R; badge(in.r,cx,cy,R); tl::round(cx,cy,R,alpha(in.fg,in.mx>=0?.18f:.10f)); sym(PULSE,cx,cy,R*1.15f,in.fg); } static wstring tmTip(){ return L"Task Manager"; } static bool tmClick(float,RectF){ openTasks(); return true; }
static void powDraw(const TileIn& in){ float cx,cy,R; badge(in.r,cx,cy,R); tl::round(cx,cy,R,alpha(in.fg,in.mx>=0?.18f:.10f)); sym(POWER,cx,cy,R*1.12f,in.fg); } static wstring powTip(){ return L"Lock, sleep, restart or shut down"; }
static void binDraw(const TileIn& in){ need(BIN); auto s=get(); float cx,cy,R; badge(in.r,cx,cy,R); long long n=std::max(0LL,s->binItems); if(in.mx>=0)tl::round(cx,cy,R,alpha(in.fg,.10f)); sym(TRASH,cx,cy+R*.04f,R*1.5f,alpha(in.fg,n?1:.6f)); if(n){ wstring t=n>99?L"99+":std::to_wstring(n); float z=std::max(8.f,R*.46f),bw=std::max(z*1.45f,wide(t.c_str(),z)+z*.7f),x=std::min(cx+R*.52f,in.r.right+5-bw/2); RectF b=RC(x-bw/2,cy-R*.95f,bw,z*1.45f); gfx::fill(b,z*.725f,tl::acc()); tl::num(t,b,z,tl::onC(tl::acc()),1); } }
static wstring binTip(){ auto s=get(); return s->binItems<1?L"Recycle bin is empty":L"Recycle bin: "+std::to_wstring(s->binItems)+(s->binItems==1?L" item, ":L" items, ")+size(s->binBytes); }
static bool binTick(){ static wstring w; need(BIN); return dif(w,std::to_wstring(get()->binItems)); } static bool binClick(float,RectF){ openBin(); return true; }
static void binMenu(vector<MenuItem>& m){ m.push_back({L"Open",[]{ openBin(); }}); if(get()->binItems<1)return; POINT p; GetCursorPos(&p); RECT b={}; GetWindowRect(gUi,&b); p.y=cfg.edge?b.bottom:b.top; m.push_back({L"Empty recycle bin",[p]{ popMenu({{L"Really empty it? ("+size(get()->binBytes)+L")",[]{ emptyBin(); }},{L"Keep it",[]{}}},p); }}); }
static float cpuP(){ return procPanel(false); } static float ramP(){ return procPanel(true); }
const vector<Tile>& sysTiles(){
  static const vector<Tile> v=[]{ vector<Tile> v; auto add=[&](const char* id,const wchar_t* n,const wchar_t* d,float(*w)(float),void(*dr)(const TileIn&),wstring(*tip)(),bool(*tick)())->Tile&{ Tile t{id,n,d,w,dr}; t.tip=tip; t.tick=tick; v.push_back(t); return v.back(); }; auto win=[](Tile& t,const char* p,float(*run)(),float w=320){ t.panel=p; t.panelRun=run; t.panelW=w; t.panelOpen=sysOpened; };
    { auto&t=add("cpu",L"Processor",L"How busy the processor is; click for the busiest apps",dialW,cpuDraw,cpuTip,cpuTick); win(t,"cpu",cpuP); t.menu=taskMenu; } { auto&t=add("ram",L"Memory",L"How full the memory is; click for the biggest apps",dialW,ramDraw,ramTip,ramTick); win(t,"ram",ramP); t.menu=taskMenu; }
    { auto&t=add("topapps",L"Busiest apps",L"The three apps that use the processor most",topW,topDraw,topTip,topTick); t.panel="cpu"; t.menu=taskMenu; } { auto&t=add("taskmgr",L"Task Manager",L"Opens Task Manager with a click",oneW,tmDraw,tmTip,0); t.click=tmClick; } win(add("storage",L"Storage",L"Free space; click for all drives and cleaning up",stoW,stoDraw,stoTip,stoTick),"storage",storagePanel,330); win(add("netspeed",L"Internet speed",L"Download and upload right now",netW,netDraw,netTip,netTick),"netspeed",speedPanel);
    { auto&t=add("toggles",L"Quick switches",L"Wi-Fi, Bluetooth, dark mode, microphone and keep awake",togW,togDraw,togTip,togTick); win(t,"toggles",quickPanel,352); t.click=togClick; } { auto&t=add("mic",L"Microphone",L"Mute or unmute with a click",oneW,micDraw,micTip,micTick); t.click=micClick; t.menu=micMenu; } win(add("power",L"Power",L"Lock, sleep, restart, shut down, sign out",oneW,powDraw,powTip,0),"power",powerPanel,300); { auto&t=add("bin",L"Recycle bin",L"How much is in it; right-click to empty",oneW,binDraw,binTip,binTick); t.click=binClick; t.menu=binMenu; } return v; }();
  return v; }
