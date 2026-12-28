// The laptop settings window: its frame, side list, search and controls. The pages are in pc_*.cpp.
#include "pc.h"
#include <thread>
#include <mutex>
namespace pc {
#define P(n) void n(); void n##Open();
P(homeP) P(netP) P(btP) P(screenP) P(soundP) P(lookP) P(appsP) P(batteryP) P(storageP) P(inputP) P(timeP) P(peopleP) P(privacyP) P(accessP) P(aboutP)
#undef P
const vector<Page> pages={
 {"home",L"Home",L"Your laptop at a glance",I_HOME,0xFF0A84FF,homeP,homePOpen},
 {"net",L"Wi-Fi and internet",L"Networks and connection details",I_NET,0xFF0A84FF,netP,netPOpen},
 {"bt",L"Bluetooth and devices",L"Headphones, mice, printers",I_BT,0xFF3D7BFF,btP,btPOpen},
 {"screen",L"Screen",L"Brightness, size, night light",I_SCREEN,0xFF5E5CE6,screenP,screenPOpen},
 {"sound",L"Sound",L"Speakers, microphone, app volumes",I_SOUND,0xFFFF375F,soundP,soundPOpen},
 {"look",L"Look and wallpaper",L"Dark mode, colours, background",I_PAINT,0xFFBF5AF2,lookP,lookPOpen},
 {"apps",L"Apps",L"Remove, start-up, defaults",I_APPS,0xFFFF9500,appsP,appsPOpen},
 {"battery",L"Battery and power",L"Saving power, sleep, the lid",I_BATTERY,0xFF30B14A,batteryP,batteryPOpen},
 {"storage",L"Storage",L"Free space and clean-up",I_DISK,0xFF8E8E93,storageP,storagePOpen},
 {"input",L"Mouse and keyboard",L"Pointer, touchpad, typing",I_KEYS,0xFF64748B,inputP,inputPOpen},
 {"time",L"Time and language",L"Clock, time zone, region",I_CLOCK,0xFF00A5B8,timeP,timePOpen},
 {"people",L"Your account",L"Sign-in and other people",I_PERSON,0xFF8A6D4B,peopleP,peoplePOpen},
 {"privacy",L"Privacy and safety",L"Camera, microphone, location, protection",I_SHIELD,0xFF2F6FED,privacyP,privacyPOpen},
 {"access",L"Easier to use",L"Text size, contrast, captions",I_ACCESS,0xFF0F9D8A,accessP,accessPOpen},
 {"about",L"Updates and about",L"Windows Update and this laptop",I_INFO,0xFF6B7280,aboutP,aboutPOpen}};
Look k; float X,Y,CW;
static HWND w,ed; static WNDPROC edOld; static HFONT edFont; static HBRUSH edBr; static Canvas cv; static float S=1,scroll=0,contentH=0,mx=-1,my=-1; static int page=0,shown=-1; static bool down,clicked,released,enter,fast; static string act,edId,openList,sureId; static ULONGLONG sureAt; static bool edSeen,edSecret; static RectF view; static wstring flt; static ULONGLONG frameAt; static float dt=.016f;
static string wantEd; void focus(const string& id){ wantEd=id; fast=true; }
static std::mutex mu; static wstring toast; static ULONGLONG toastAt; static bool searchOpened;
static wstring low(wstring s){ s.erase(std::remove(s.begin(),s.end(),L'-'),s.end()); /* "wifi" also finds Wi-Fi */  if(!s.empty())CharLowerBuffW(&s[0],s.size()); return s; }
Col ac(){ return cfg.accent|0xFF000000; } Col onAc(){ return tl::onC(ac()); } Col good(){ return k.lite?0xFF1F9D45:0xFF34C759; } Col warn(){ return k.lite?0xFFC26A00:0xFFFF9F0A; } Col bad(){ return k.lite?0xFFD70015:0xFFFF453A; }
HWND window(){ return w; }
static bool fits(const wstring& in){ wstring f=low(flt); size_t a=0; while(a<f.size()){ size_t b=f.find(L' ',a); if(b==wstring::npos)b=f.size(); if(b>a&&in.find(f.substr(a,b-a))==wstring::npos)return false; a=b+1; } return true; } // every typed word is in there
bool searching(){ return !flt.empty(); }
bool over(RectF r){ return inR(r,mx,my)&&inR(view,mx,my); } bool press(RectF r){ return clicked&&over(r); }
void redraw(){ if(w)PostMessageW(w,WM_APP+1,0,0); }
void say(const wstring& t){ { std::lock_guard<std::mutex> g(mu); toast=t; toastAt=GetTickCount64(); } redraw(); }
void job(const string& key,std::function<void()> f){ struct Q{ bool busy=false; std::function<void()> next; }; static std::map<string,Q> q; static std::mutex m; std::lock_guard<std::mutex> g(m); q[key].next=f; if(q[key].busy)return; q[key].busy=true;
  std::thread([key]{ CoInitializeEx(0,COINIT_MULTITHREADED); for(;;){ std::function<void()> f; { std::lock_guard<std::mutex> g(m); auto& z=q[key]; if(!z.next){ z.busy=false; break; } f=z.next; z.next=0; } f(); f=0; redraw(); } CoUninitialize(); }).detach(); }
bool every(const string& id,int ms){ static std::map<string,ULONGLONG> m; ULONGLONG t=GetTickCount64(); auto& v=m[id]; if(v&&t-v<(ULONGLONG)ms)return false; v=t; return true; }
float ani(const string& id,float to){ static std::map<string,float> m; auto i=m.find(id); if(i==m.end())i=m.insert({id,to}).first; float& v=i->second; if(!cfg.animate||fabsf(to-v)<.01f)v=to; else { v+=(to-v)*(1-expf(-dt/.055f)); fast=true; } return v; }
void openUri(const wstring& u){ job("open",[u]{ ShellExecuteW(0,0,u.c_str(),0,0,SW_SHOWNORMAL); }); }
bool runAdmin(const wstring& tool,const wstring& args,bool wait){ wstring exe=tool; if(exe.find(L'\\')==wstring::npos){ wchar_t b[MAX_PATH]=L""; GetSystemDirectoryW(b,MAX_PATH); exe=wstring(b)+(low(tool)==L"powershell.exe"?L"\\WindowsPowerShell\\v1.0\\":L"\\")+tool; } /* full paths, so nothing else can pose as a Windows tool */ SHELLEXECUTEINFOW s={sizeof s}; s.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC; s.lpVerb=L"runas"; s.lpFile=exe.c_str(); s.lpParameters=args.c_str(); s.nShow=SW_HIDE; if(!ShellExecuteExW(&s))return false; bool ok=true; if(s.hProcess){ if(wait){ DWORD c=1; WaitForSingleObject(s.hProcess,60000); GetExitCodeProcess(s.hProcess,&c); ok=c==0; } CloseHandle(s.hProcess); } return ok; }
bool regNum(HKEY r,const wchar_t* p,const wchar_t* n,DWORD& v){ DWORD z=4,q; if(RegGetValueW(r,p,n,RRF_RT_REG_DWORD|RRF_SUBKEY_WOW6464KEY,0,&q,&z))return false; v=q; return true; }
bool regStr(HKEY r,const wchar_t* p,const wchar_t* n,wstring& v){ DWORD z=0; DWORD fl=RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ|RRF_SUBKEY_WOW6464KEY; if(RegGetValueW(r,p,n,fl,0,0,&z)||!z)return false; wstring s(z/2+1,0); z=s.size()*2; if(RegGetValueW(r,p,n,fl,0,&s[0],&z))return false; v=s.c_str(); return true; }
bool regSet(HKEY r,const wchar_t* p,const wchar_t* n,DWORD v){ return !RegSetKeyValueW(r,p,n,REG_DWORD,&v,4); } bool regSet(HKEY r,const wchar_t* p,const wchar_t* n,const wstring& v){ return !RegSetKeyValueW(r,p,n,REG_SZ,v.c_str(),(v.size()+1)*2); }
void tellWindows(const wchar_t* what){ DWORD_PTR r; SendMessageTimeoutW(HWND_BROADCAST,WM_SETTINGCHANGE,0,(LPARAM)what,SMTO_ABORTIFHUNG,500,&r); }

// ---- small drawings ----
void ico(Ico i,float x,float y,float z,Col c){ float q=z/24,lw=std::max(1.3f,q*1.9f); auto PX=[&](float v){ return x+(v-12)*q; }; auto PY=[&](float v){ return y+(v-12)*q; }; auto ln=[&](float a,float b,float d,float e){ gfx::line(PX(a),PY(b),PX(d),PY(e),c,lw); }; auto box=[&](float a,float b,float d,float e,float r,bool f){ RectF t={PX(a),PY(b),PX(d),PY(e)}; if(f)gfx::fill(t,r*q,c); else gfx::stroke(t,r*q,c,lw); }; auto arc=[&](float a,float b,float r,float f,float t){ gfx::arc(PX(a),PY(b),r*q,f,t,c,lw); }; auto dot=[&](float a,float b,float r){ gfx::circle(PX(a),PY(b),r*q,c,true); }; auto ring=[&](float a,float b,float r){ gfx::circle(PX(a),PY(b),r*q,c,false,lw); }; auto poly=[&](std::initializer_list<D2D1_POINT_2F> p,bool f){ vector<D2D1_POINT_2F> v; for(auto&t:p)v.push_back({PX(t.x),PY(t.y)}); gfx::poly(v,c,f,lw); };
  switch(i){
  case I_HOME: poly({{3.5f,11.5f},{12,4},{20.5f,11.5f}},false); poly({{6,9.8f},{6,19.5f},{18,19.5f},{18,9.8f}},false); ln(12,15,12,19.5f); break;
  case I_NET: sys::sym(sys::WIFI,x,y,z,c,false,lw); break; case I_BT: sys::sym(sys::BT,x,y,z,c,false,lw); break; case I_DISK: sys::sym(sys::DISK,x,y,z,c,false,lw); break;
  case I_SCREEN: box(3,4.5f,21,16,2.2f,false); ln(12,16,12,20); ln(8,20,16,20); break;
  case I_SOUND: poly({{4,9.5f},{7.5f,9.5f},{12,5.5f},{12,18.5f},{7.5f,14.5f},{4,14.5f}},true); arc(12.5f,12,4,-45,45); arc(12.5f,12,7.6f,-48,48); break;
  case I_PAINT: ring(12,12,8.6f); dot(8.4f,10,1.5f); dot(12.3f,7.6f,1.5f); dot(15.9f,10.4f,1.5f); dot(14.8f,15,2.1f); break;
  case I_APPS: box(4,4,10.6f,10.6f,1.9f,false); box(13.4f,4,20,10.6f,1.9f,true); box(4,13.4f,10.6f,20,1.9f,false); box(13.4f,13.4f,20,20,1.9f,false); break;
  case I_BATTERY: box(2.8f,7.5f,18.8f,16.5f,2.4f,false); box(5.3f,10,13,14,1,true); ln(21.3f,10.6f,21.3f,13.4f); break;
  case I_KEYS: box(2.8f,6.5f,21.2f,17.5f,2.4f,false); for(float a:{6.6f,10.2f,13.8f,17.4f})dot(a,10.2f,1.05f); ln(7.8f,14.2f,16.2f,14.2f); break;
  case I_CLOCK: ring(12,12,8.6f); ln(12,7,12,12); ln(12,12,15.4f,13.8f); break;
  case I_PERSON: ring(12,8.2f,3.9f); arc(12,20.6f,7.4f,-168,-12); break;
  case I_SHIELD: poly({{12,3.2f},{19,6},{19,11.5f},{17.2f,16.4f},{12,20.8f},{6.8f,16.4f},{5,11.5f},{5,6},{12,3.2f}},false); poly({{8.7f,11.8f},{11.2f,14.3f},{15.5f,9.6f}},false); break;
  case I_ACCESS: ring(12,12,9); dot(12,7.4f,1.5f); ln(7.6f,10.4f,16.4f,10.4f); ln(12,10.4f,12,13.4f); ln(12,13.4f,9.6f,17.6f); ln(12,13.4f,14.4f,17.6f); break;
  case I_INFO: ring(12,12,8.8f); dot(12,8,1.25f); ln(12,11.4f,12,16.4f); break;
  case I_GEAR: for(int n=0;n<8;n++){ float a=n*.7853982f; gfx::line(x+7*q*cosf(a),y+7*q*sinf(a),x+9.6f*q*cosf(a),y+9.6f*q*sinf(a),c,3.4f*q); } gfx::circle(x,y,6.5f*q,c,false,2.1f*q); gfx::circle(x,y,2.2f*q,c,false,1.8f*q); break; default:break; } }
static Col lighter(Col c,float t){ return mix(c,0xFFFFFFFF,t); }
static void chip(RectF r,Col c,Ico i){ float rad=(r.right-r.left)*.29f; gfx::gradient(r,rad,lighter(c,.22f),c,false); ico(i,(r.left+r.right)/2,(r.top+r.bottom)/2,(r.right-r.left)*.62f,0xFFFFFFFF); }
void pcChip(RectF r,Col c,Ico i){ chip(r,c,i); }

// ---- groups: the card behind the rows is as high as the rows were in the last frame ----
static std::map<string,float> cardH; static string grp; static float grpY=0; static int grpN=0,rowN=0;
void endGroup(){ if(grp.empty())return; float h=Y-grpY; auto& o=cardH[grp]; if(fabsf(o-h)>.5f){ o=h; fast=true; } if(h>0)Y+=10; grp=""; }
static void startGroup(){ grp=pages[page].id+std::to_string(++grpN); grpY=Y; rowN=0; float h=cardH[grp]; if(h>1){ gfx::fill(RC(X,Y,CW,h),16,k.card); gfx::stroke(RC(X,Y,CW,h),16,k.line,1); } }
void heading(const wstring& t,const wstring& d){ if(searching())return; endGroup(); Y+=10; if(!t.empty()){ gfx::text(t,RC(X+4,Y,CW,22),14,k.tx,gfx::L,650); Y+=24; } if(!d.empty()){ float h=gfx::height(d,12.5f,CW-8); gfx::text(d,RC(X+4,Y,CW-8,h+2),12.5f,k.dim,gfx::L,400,L"",true); Y+=h+4; } Y+=4; startGroup(); }
RectF block(float h){ if(searching())return RC(-9999,-9999,CW,h); if(grp.empty())startGroup(); if(rowN++)gfx::fill(RC(X+18,Y,CW-36,1),0,k.line); RectF r=RC(X,Y,CW,h); Y+=h; return r; }
static const Page* foundOn; static const Page* running;
RectF row(const wstring& t,const wstring& d,float right){
  float tw=std::max(120.f,CW-36-right),dh=d.empty()?0:gfx::height(d,12,tw),h=d.empty()?50:std::max(58.f,dh+36);
  if(searching()){ if(!fits(low(t+L" "+d)))return RC(-9999,-9999,CW,h);
    if(foundOn!=running){ foundOn=running; Y+=12; RectF q=RC(X,Y,CW,28); chip(RC(X+4,Y+4,20,20),running->col,running->ico); gfx::text(running->name,RC(X+32,Y,CW-32,28),13,over(q)?ac():k.tx,gfx::L,650); if(press(q))go(running->id); Y+=32; } gfx::fill(RC(X,Y,CW,h),14,k.card); RectF r=RC(X,Y,CW,h); gfx::text(t,RC(X+18,Y+(d.empty()?0:9),tw,d.empty()?h:20),13.5f,k.tx,gfx::L,500); if(!d.empty())gfx::text(d,RC(X+18,Y+30,tw,dh+2),12,k.dim,gfx::L,400,L"",true); Y+=h+6; return r; }
  RectF r=block(h); gfx::text(t,RC(X+18,r.top+(d.empty()?0:9),tw,d.empty()?h:20),13.5f,k.tx,gfx::L,500); if(!d.empty())gfx::text(d,RC(X+18,r.top+30,tw,dh+2),12,k.dim,gfx::L,400,L"",true); return r; }
static bool off(RectF r){ return r.left<-5000; }
static void sw(RectF q,float p,bool en,bool hov){ Col c=mix(k.lite?0xFFC9CCD3:0xFF4A4D55,ac(),p); gfx::fill(q,12,alpha(c,en?1:.4f)); float x=q.left+12+p*(q.right-q.left-24); gfx::circle(x,q.top+12,hov?10:9.4f,0xFFFFFFFF,true); }
bool toggle(const wstring& t,bool on,const wstring& d,bool en){ RectF r=row(t,d,70); if(off(r))return false; float cy=(r.top+r.bottom)/2; bool h=en&&over(r); sw(RC(r.right-62,cy-12,44,24),ani(string(running->id)+narrow(t),on?1:0),en,h); return en&&press(r); }
bool button(RectF r,const wstring& t,Style s,bool en){ if(off(r))return false; bool h=en&&over(r); Col b=s==MAIN?ac():s==DANGER?bad():k.hov; if(h)b=mix(b,k.lite&&s==PLAIN?0xFF000000:0xFFFFFFFF,.1f); if(h&&down)b=mix(b,0xFF000000,.12f); gfx::fill(r,(r.bottom-r.top)/2,alpha(b,en?1:.5f)); gfx::text(t,r,12.5f,alpha(s==MAIN?onAc():s==DANGER?0xFFFFFFFF:k.tx,en?1:.5f),gfx::C,600); return en&&press(r); }
static float btnW(const wstring& t){ return std::max(84.f,gfx::measure(t,12.5f,600)+34); }
bool rowBtn(const wstring& t,const wstring& d,const wstring& l,Style s,bool en){ float b=btnW(l); RectF r=row(t,d,b+16); float cy=(r.top+r.bottom)/2; return button(off(r)?r:RC(r.right-18-b,cy-16,b,32),l,s,en); }
bool rowSure(const char* id,const wstring& t,const wstring& d,const wstring& l,const wstring& ask){ bool a=sureId==id&&GetTickCount64()-sureAt<6000; if(!rowBtn(t,a?ask:d,a?L"Yes, do it":l,a?DANGER:PLAIN))return false; if(a){ sureId=""; return true; } sureId=id; sureAt=GetTickCount64(); fast=true; return false; }
int slider(const string& id,const wstring& t,int& v,int lo,int hi,const wstring& u,const wstring& d){ RectF r=row(t,d,CW*.42f+60); if(off(r))return 0; float cy=(r.top+r.bottom)/2,tw=CW*.42f-20; RectF q=RC(r.right-tw-76,cy-3,tw,6); int res=0; if(clicked&&over(RC(q.left-10,r.top,tw+20,r.bottom-r.top)))act=id; static std::map<string,int> held; if(act==id){ float f=std::max(0.f,std::min(1.f,(mx-q.left)/tw)); int n=lo+(int)roundf(f*(hi-lo)); if(!held.count(id)||held[id]!=n){ held[id]=n; res=1; } v=n; if(released){ res=2; held.erase(id); act=""; } }
  float f=(float)(std::max(lo,std::min(hi,v))-lo)/std::max(1,hi-lo); gfx::fill(q,3,k.lite?0xFFD5D8DE:0xFF44474F); gfx::fill(RC(q.left,q.top,std::max(6.f,tw*f),6),3,ac()); gfx::circle(q.left+tw*f,cy,act==id?11:10,alpha(0xFF000000,.18f),true); gfx::circle(q.left+tw*f,cy,act==id?9.5f:8.5f,0xFFFFFFFF,true); gfx::text(std::to_wstring(v)+u,RC(r.right-66,r.top,48,r.bottom-r.top),12.5f,k.dim,gfx::R,500); return res; }
bool choice(const wstring& t,int& v,const vector<wstring>& o,const wstring& d){ float b=60; for(auto&s:o)b=std::max(b,gfx::measure(s,12.5f,600)+26); float tw=b*o.size(); RectF r=row(t,d,tw+16); if(off(r))return false; float cy=(r.top+r.bottom)/2,x=r.right-18-tw; bool c=false; gfx::fill(RC(x-3,cy-17,tw+6,34),17,k.well); float at=ani("c"+string(running->id)+narrow(t),v<0?0:v/std::max(1.f,(float)o.size()-1)); if(v>=0)gfx::fill(RC(x+at*(tw-b),cy-14,b,28),14,ac()); for(size_t i=0;i<o.size();i++){ RectF q=RC(x+i*b,cy-14,b,28); if((int)i!=v&&over(q))gfx::fill(q,14,k.hov); gfx::text(o[i],q,12.5f,(int)i==v?onAc():k.tx,gfx::C,(int)i==v?600:500); if(press(q)&&(int)i!=v){ v=i; c=true; } } return c; }
static void chev(float x,float y,int way,Col c){ if(way==0){ gfx::line(x-2.5f,y-5,x+2.5f,y,c,1.7f); gfx::line(x+2.5f,y,x-2.5f,y+5,c,1.7f); } else { float s=way==1?1:-1; gfx::line(x-5,y-2.5f*s,x,y+2.5f*s,c,1.7f); gfx::line(x,y+2.5f*s,x+5,y-2.5f*s,c,1.7f); } }
bool pick(const string& id,const wstring& t,int& v,const vector<wstring>& o,const wstring& d){ wstring now=v>=0&&v<(int)o.size()?o[v]:L""; float vw=std::min(CW*.5f,gfx::measure(now,13,500)+8); RectF r=row(t,d,vw+30); if(off(r))return false; float cy=(r.top+r.bottom)/2; bool open=openList==id; gfx::text(now,RC(r.right-42-vw,r.top,vw,r.bottom-r.top),13,over(r)?k.tx:k.dim,gfx::R,500); chev(r.right-26,cy,open?-1:1,k.dim); if(press(r)){ openList=open?"":id; clicked=false; fast=true; return false; } if(!open)return false;
  bool c=false; for(size_t i=0;i<o.size();i++){ RectF q=RC(X+10,Y,CW-20,36); if(q.bottom>view.top&&q.top<view.bottom){ if(over(q))gfx::fill(q,10,k.hov); gfx::text(o[i],RC(q.left+26,q.top,q.right-q.left-50,36),13,(int)i==v?ac():k.tx,gfx::L,(int)i==v?600:400); if((int)i==v){ float x=q.left+12,y=q.top+18; gfx::line(x-4,y,x-1,y+3.5f,ac(),2); gfx::line(x-1,y+3.5f,x+5,y-4,ac(),2); } if(press(q)){ v=i; c=true; openList=""; } } Y+=36; } Y+=8; if(c){ clicked=false; fast=true; } return c; }
bool field(const string& id,RectF r,wstring& v,const wchar_t* hint,bool secret){ if(off(r))return false; bool on=edId==id; gfx::fill(r,std::min(17.f,(r.bottom-r.top)/2),k.well); gfx::stroke(r,std::min(17.f,(r.bottom-r.top)/2),on?ac():k.line,on?1.6f:1); bool vis=id=="find"||(r.top>=view.top&&r.bottom<=view.bottom),ret=false; float pad=id=="find"?38:14,y=(r.top+r.bottom)/2; auto place=[&]{ MoveWindow(ed,(int)((r.left+pad)*S),(int)((y-9)*S),(int)((r.right-r.left-pad-14)*S),(int)(19*S),TRUE); };
  if(on&&vis){ edSeen=true; int n=GetWindowTextLengthW(ed); wstring s(n+1,0); GetWindowTextW(ed,&s[0],n+1); s.resize(n); v=s; place(); if(enter){ enter=false; ret=true; } } else gfx::text(v.empty()?hint:secret?wstring(v.size(),L'\u2022'):v,RectF{r.left+pad,r.top,r.right-12,r.bottom},13,v.empty()?k.dim:k.tx);
  if(!on&&(press(r)||(vis&&wantEd==id))){ wantEd="";  edId=id; edSeen=true; SendMessageW(ed,EM_SETPASSWORDCHAR,secret?0x2022:0,0); SetWindowTextW(ed,v.c_str()); place(); ShowWindow(ed,SW_SHOW); SetFocus(ed); SendMessageW(ed,EM_SETSEL,0,-1); fast=true; } return ret; }
static void copy(const wstring& t){ if(!OpenClipboard(w))return; EmptyClipboard(); if(HGLOBAL g=GlobalAlloc(GMEM_MOVEABLE,(t.size()+1)*2)){ memcpy(GlobalLock(g),t.c_str(),(t.size()+1)*2); GlobalUnlock(g); if(!SetClipboardData(CF_UNICODETEXT,g))GlobalFree(g); } CloseClipboard(); say(L"Copied"); }
void info(const wstring& t,const wstring& v,const wstring& d){ float vw=std::min(CW*.6f,gfx::measure(v,13,500)+6); RectF r=row(t,d,vw+10); if(off(r))return; gfx::text(v,RC(r.right-18-vw,r.top,vw,r.bottom-r.top),13,over(r)?k.tx:k.dim,gfx::R,500); if(!v.empty()&&press(r))copy(v); }
bool link(const wstring& t,const wstring& d,const wchar_t* uri){ RectF r=row(t,d,50); if(off(r))return false; bool h=over(r); float x=r.right-26,y=(r.top+r.bottom)/2; Col c=h?ac():k.dim; gfx::line(x-4,y+4,x+4,y-4,c,1.7f); gfx::line(x-2,y-4,x+4,y-4,c,1.7f); gfx::line(x+4,y-4,x+4,y+2,c,1.7f); if(!press(r))return false; if(uri&&*uri)openUri(uri); return true; }
void note(const wstring& t,Col c){ if(searching())return; float h=gfx::height(t,12.5f,CW-48); RectF r=block(h+26); if(c)gfx::fill(RC(r.left+16,r.top+12,4,h+2),2,c); gfx::text(t,RC(r.left+(c?30:18),r.top+12,CW-48,h+4),12.5f,k.dim,gfx::L,400,L"",true); }

// ---- everything the Windows app has, so the search always finds a way ----
struct W{ const wchar_t *name,*uri,*more; };
#include "pc_links.inl"

void go(const string& id){ for(size_t i=0;i<pages.size();i++)if(id==pages[i].id)page=i; flt=L""; edId=""; scroll=0; openList=sureId=""; clicked=false; shown=-1; cardH.clear(); redraw(); }
static void colours(){ DWORD l=1; regNum(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",l); if(l)k={0xFFF3F4F7,0xFFE9EBF0,0xFFFFFFFF,0xFFE6E8ED,0xFFE2E4EA,0xFF17181B,0xFF676C76,0xFFEDEFF3,true}; else k={0xFF111215,0xFF17181C,0xFF1D1F24,0xFF31343B,0xFF2A2C32,0xFFF3F4F6,0xFF9AA0AB,0xFF0D0E10,false}; k.bg=0xFF000000|mix(k.bg,ac(),.03f); k.side=0xFF000000|mix(k.side,ac(),.045f);
  static Col was; if(w&&was!=k.side){ was=k.side; auto cr=[](Col c){ return RGB(c>>16&255,c>>8&255,c&255); }; if(edBr)DeleteObject(edBr); edBr=CreateSolidBrush(cr(k.well)); COLORREF c=cr(k.side),t=cr(k.tx); BOOL dk=!k.lite; DwmSetWindowAttribute(w,(DWMWINDOWATTRIBUTE)20,&dk,sizeof dk); DwmSetWindowAttribute(w,(DWMWINDOWATTRIBUTE)35,&c,4); DwmSetWindowAttribute(w,(DWMWINDOWATTRIBUTE)36,&t,4); InvalidateRect(ed,0,TRUE); } }
static void frame(){
  RECT rc; GetClientRect(w,&rc); if(rc.right<10)return; S=GetDpiForWindow(w)/96.f; colours(); if(!cv.begin(rc.right,rc.bottom,S))return; ULONGLONG n=GetTickCount64(); dt=std::min(.05f,(n-frameAt)/1000.f); frameAt=n; fast=false; edSeen=false; grpN=0; grp=""; float Wd=rc.right/S,H=rc.bottom/S; const float SB=Wd<900?64:244,TOP=0; bool slim=SB<100; view=RC(0,0,Wd,H); gfx::clear(k.bg); gfx::fill(RC(0,0,SB,H),0,k.side);
  // the list at the side
  running=&pages[page]; float y=14; if(!slim){ RectF f=RC(14,y,SB-28,36); if(field("find",f,flt,L"Find a setting"))scroll=0; gfx::icon(gfx::SEARCH,f.left+20,y+18,15,k.dim,1.6f); if(!flt.empty()){ RectF q=RC(f.right-32,y+4,28,28); if(over(q))gfx::circle(q.left+14,q.top+14,12,k.hov,true); gfx::icon(gfx::CLEAR,q.left+14,q.top+14,10,k.dim,1.6f); if(press(q)){ flt=L""; edId=""; clicked=false; } } y+=50; } else { RectF q=RC(12,y,40,36); if(over(q))gfx::fill(q,12,k.hov); gfx::icon(gfx::SEARCH,32,y+18,16,k.tx,1.7f); if(press(q)){ RECT r; GetWindowRect(w,&r); SetWindowPos(w,0,0,0,(int)(1040*S),r.bottom-r.top,SWP_NOMOVE|SWP_NOZORDER); fast=true; } y+=46; }
  static wstring lastF; if(flt!=lastF){ if(lastF.empty()&&!searchOpened){ searchOpened=true; for(auto&p:pages)p.open(); } lastF=flt; scroll=0; } if(flt.empty())searchOpened=false;
  float ih=std::max(26.f,std::min(42.f,(H-y-10)/pages.size())); static float selY=-1; if(selY<0)selY=y; float to=y+page*ih; float d=to-selY; if(!cfg.animate||fabsf(d)<.4f)selY=to; else { selY+=d*(1-expf(-dt/.05f)); fast=true; } if(!searching())gfx::fill(RC(10,selY+1,SB-20,ih-2),12,k.lite?0xFFFFFFFF:0xFF2A2D34);
  int next=-1; for(size_t i=0;i<pages.size();i++){ RectF r=RC(10,y+i*ih,SB-20,ih); bool on=(int)i==page&&!searching(); if(!on&&over(r))gfx::fill(RC(10,r.top+1,SB-20,ih-2),12,alpha(k.hov,.6f)); float c=std::min(26.f,ih-8); chip(RC(r.left+(slim?9:10),r.top+(ih-c)/2,c,c),pages[i].col,pages[i].ico); if(!slim)gfx::text(pages[i].name,RC(r.left+20+c,r.top,SB-50-c,ih),13,k.tx,gfx::L,on?650:450); if(press(r))next=i; }
  if(next>=0){ go(pages[next].id); }
  // the page
  view=RC(SB,TOP,Wd-SB,H); CW=std::min(780.f,Wd-SB-56); X=SB+(Wd-SB-CW)/2-3; gfx::clip(view); if(searching()){ Y=24-scroll; gfx::text(L"Results for \u201c"+flt+L"\u201d",RC(X+2,Y,CW,34),22,k.tx,gfx::L,700); Y+=42; float y0=Y; foundOn=0; for(size_t i=1;i<pages.size();i++){ auto& p=pages[i]; if(!fits(low(wstring(p.name)+L" "+p.desc)))continue; RectF r=RC(X,Y,CW,60); gfx::fill(r,14,over(r)?k.hov:k.card); chip(RC(X+14,Y+13,34,34),p.col,p.ico); gfx::text(p.name,RC(X+62,Y+10,CW-110,20),13.5f,k.tx,gfx::L,600); gfx::text(p.desc,RC(X+62,Y+31,CW-110,18),12,k.dim); chev(r.right-24,Y+30,0,k.dim); if(press(r)){ next=i; clicked=false; } Y+=66; } for(auto&p:pages){ running=&p; p.run(); } if(next>=0)go(pages[next].id); bool any=Y>y0; bool head=false; int count=0; for(auto&l:kLinks){ if(count>11||!fits(low(wstring(l.name)+L" "+l.more)))continue; count++; if(!head){ head=true; Y+=14; gfx::text(L"In the Windows settings app",RC(X+4,Y,CW,24),13,k.dim,gfx::L,650); Y+=30; } RectF r=RC(X,Y,CW,42); gfx::fill(r,14,over(r)?k.hov:k.card); gfx::text(l.name,RC(X+18,Y,CW-60,42),13.5f,k.tx,gfx::L,500); chev(r.right-24,Y+21,0,k.dim); if(press(r))openUri(l.uri); Y+=48; any=true; } if(!any)gfx::text(L"Nothing matches that",RC(X,Y+30,CW,40),14,k.dim,gfx::C); }
  else { if(shown!=page){ shown=page; pages[page].open(); } running=&pages[page]; Y=24-scroll; if(page){ gfx::text(running->name,RC(X+2,Y,CW,34),25,k.tx,gfx::L,700); gfx::text(running->desc,RC(X+3,Y+35,CW,20),13,k.dim); Y+=62; } running->run(); endGroup(); }
  contentH=Y+scroll+30; if(contentH>H){ float th=std::max(36.f,H*H/contentH),ty=scroll/(contentH-H)*(H-th); gfx::fill(RC(Wd-9,ty+3,5,th-6),2.5f,alpha(k.dim,act=="sb"?.8f:.45f)); } gfx::unclip();
  { wstring t; ULONGLONG at; { std::lock_guard<std::mutex> g(mu); t=toast; at=toastAt; } float p=ani("toast",!t.empty()&&n-at<3200?1:0); if(p>.01f&&!t.empty()){ float tw=std::min(CW,gfx::measure(t,13,600)+48); RectF r=RC(X+(CW-tw)/2,H-58*p,tw,38); gfx::fill(r,19,alpha(k.lite?0xFF202227:0xFFF3F4F6,p)); gfx::text(t,r,13,alpha(k.lite?0xFFFFFFFF:0xFF17181B,p),gfx::C,600); } }
  cv.end(); if(!edSeen&&IsWindowVisible(ed)){ edId=""; ShowWindow(ed,SW_HIDE); SetFocus(w); } float mxs=std::max(0.f,contentH-H); if(scroll>mxs){ scroll=mxs; fast=true; } clicked=released=enter=false; if(fast)SetTimer(w,3,15,0); else KillTimer(w,3); }
static void click(int x,int y){ mx=x/S; my=y/S; }
static LRESULT CALLBACK edProc(HWND h,UINT m,WPARAM a,LPARAM l){ if(m==WM_KEYDOWN&&a==VK_RETURN){ enter=true; InvalidateRect(w,0,0); return 0; } if(m==WM_KEYDOWN&&a==VK_ESCAPE){ if(edId=="find")flt=L""; edId=""; SetWindowTextW(h,L""); InvalidateRect(w,0,0); return 0; } if(m==WM_CHAR&&(a==13||a==27||a==9))return 0; if(m==WM_MOUSEWHEEL)return SendMessageW(w,m,a,l); return CallWindowProcW(edOld,h,m,a,l); }
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM a,LPARAM l){
  switch(m){
  case WM_ERASEBKGND:return 1;
  case WM_PAINT:{ PAINTSTRUCT ps; HDC d=BeginPaint(h,&ps); static bool in; if(!in){ in=true; frame(); in=false; } BitBlt(d,0,0,cv.w,cv.h,cv.dc,0,0,SRCCOPY); EndPaint(h,&ps); return 0; }
  case WM_MOUSEMOVE:{ click(GET_X_LPARAM(l),GET_Y_LPARAM(l)); if(act=="sb"){ float H=cv.h/S; scroll=std::max(0.f,std::min(contentH-H,(my/H)*contentH-H/2)); } InvalidateRect(h,0,0); TRACKMOUSEEVENT t={sizeof t,TME_LEAVE,h,0}; TrackMouseEvent(&t); return 0; }
  case WM_MOUSELEAVE: if(!down){ mx=my=-1; InvalidateRect(h,0,0); } return 0;
  case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: SetFocus(h); edId=""; popClose(); SetCapture(h); down=true; act=""; click(GET_X_LPARAM(l),GET_Y_LPARAM(l)); if(mx>cv.w/S-14&&contentH>cv.h/S)act="sb"; else clicked=true; InvalidateRect(h,0,0); UpdateWindow(h); return 0;
  case WM_LBUTTONUP: down=false; click(GET_X_LPARAM(l),GET_Y_LPARAM(l)); released=true; if(GetCapture()==h)ReleaseCapture(); InvalidateRect(h,0,0); UpdateWindow(h); act=""; return 0;
  case WM_CAPTURECHANGED: down=false; return 0;
  case WM_MOUSEWHEEL: scroll=std::max(0.f,std::min(std::max(0.f,contentH-cv.h/S),scroll-GET_WHEEL_DELTA_WPARAM(a)*.7f)); InvalidateRect(h,0,0); return 0;
  case WM_COMMAND: if(HIWORD(a)==EN_CHANGE)InvalidateRect(h,0,0); return 0;
  case WM_CTLCOLOREDIT:{ auto cr=[](Col c){ return RGB(c>>16&255,c>>8&255,c&255); }; SetTextColor((HDC)a,cr(k.tx)); SetBkColor((HDC)a,cr(k.well)); return (LRESULT)edBr; }
  case WM_SIZE: InvalidateRect(h,0,0); return 0;
  case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize={(LONG)(700*S),(LONG)(480*S)}; return 0;
  case WM_DPICHANGED:{ RECT* r=(RECT*)l; SetWindowPos(h,0,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE); if(edFont)DeleteObject(edFont); edFont=CreateFontW(-(int)(13*LOWORD(a)/96.f),0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI"); SendMessageW(ed,WM_SETFONT,(WPARAM)edFont,0); return 0; }
  case WM_SETTINGCHANGE: case WM_APP+1: InvalidateRect(h,0,0); return 0;
  case WM_TIMER: if(a==1&&(!IsWindowVisible(h)||IsIconic(h)))return 0; InvalidateRect(h,0,0); return 0;
  case WM_CHAR: if(a>32&&edId.empty()&&cv.w/S>=900){ flt=wstring(1,(wchar_t)a); edId="find"; SendMessageW(ed,EM_SETPASSWORDCHAR,0,0); SetWindowTextW(ed,flt.c_str()); ShowWindow(ed,SW_SHOW); SetFocus(ed); SendMessageW(ed,EM_SETSEL,1,1); InvalidateRect(h,0,0); } return 0; // just start typing to search
  case WM_KEYDOWN: if(a==VK_ESCAPE){ if(searching())go(pages[page].id); else SendMessageW(h,WM_CLOSE,0,0); } return 0;
  case WM_CLOSE: ShowWindow(h,SW_HIDE); KillTimer(h,1); KillTimer(h,3); shown=-1; edId=""; barKick(); return 0; }
  return DefWindowProcW(h,m,a,l); }
}
bool pcOpen(){ return pc::w&&IsWindowVisible(pc::w)&&!IsIconic(pc::w); }
void pcShow(const string& id){ using namespace pc;
  if(!w){ WNDCLASSW c={}; c.style=CS_DBLCLKS; c.lpfnWndProc=proc; c.hInstance=gInst; c.hCursor=LoadCursor(0,IDC_ARROW); c.hIcon=LoadIconW(gInst,MAKEINTRESOURCEW(1)); c.lpszClassName=L"BarsmithLaptop"; RegisterClassW(&c); MONITORINFO mi={sizeof mi}; GetMonitorInfoW(MonitorFromWindow(gBar,MONITOR_DEFAULTTOPRIMARY),&mi); S=GetDpiForWindow(gBar)/96.f; RECT wa=mi.rcWork; int bh=(int)((cfg.height+cfg.marginY)*S)+4; if(cfg.edge)wa.top=std::max(wa.top,mi.rcMonitor.top+bh); else wa.bottom=std::min(wa.bottom,mi.rcMonitor.bottom-bh); int W=std::min((int)(1120*S),(int)(wa.right-wa.left)-20),H=std::min((int)(760*S),(int)(wa.bottom-wa.top)-20);
    w=CreateWindowExW(0,L"BarsmithLaptop",L"Laptop settings",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,wa.left+(wa.right-wa.left-W)/2,wa.top+(wa.bottom-wa.top-H)/2,W,H,0,0,gInst,0); ed=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|ES_AUTOHSCROLL,0,0,10,10,w,(HMENU)1,gInst,0); edOld=(WNDPROC)SetWindowLongPtrW(ed,GWLP_WNDPROC,(LONG_PTR)edProc); edFont=CreateFontW(-(int)(13*S),0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI"); SendMessageW(ed,WM_SETFONT,(WPARAM)edFont,0); colours(); }
  if(!id.empty())go(id); SetTimer(w,1,1000,0); ShowWindow(w,IsIconic(w)?SW_RESTORE:SW_SHOW); SetForegroundWindow(w); InvalidateRect(w,0,0); }
