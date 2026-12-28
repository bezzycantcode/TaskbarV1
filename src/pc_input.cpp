// Laptop settings: mouse, touchpad and keyboard, and the things that make Windows easier to see, hear and use. The clock and languages are in pc_input_time.cpp.
#include "pc.h"
#include <mutex>
namespace pc {
// A change is made off the UI thread. Until Windows reports it back, the control shows what was asked for.
struct Want{ int v; ULONGLONG at; }; static std::map<string,Want> wants;
static int real(const string& id,int v){ auto i=wants.find(id); return i!=wants.end()&&GetTickCount64()-i->second.at<1500?i->second.v:v; }
static void ask(const string& id,int v,std::function<bool()> f){ wants[id]={v,GetTickCount64()}; job("in-"+id,[f]{ if(!f())say(L"Windows did not accept that change"); }); }
static UINT num(UINT what){ UINT v=0; SystemParametersInfoW(what,0,&v,0); return v; }
static bool spi(UINT what,UINT u,void* p){
#ifdef BARSMITH_DEMO
  if(what==SPI_SETMOUSESPEED)u=(UINT)(UINT_PTR)p; /* wine looks for it in the wrong place */ SystemParametersInfoW(what,u,p,SPIF_SENDCHANGE); return true;
#else
  return SystemParametersInfoW(what,u,p,SPIF_UPDATEINIFILE|SPIF_SENDCHANGE);
#endif
}
static bool flip(const string& id,const wstring& t,bool now,const wstring& d,std::function<bool(bool)> f){ bool on=real(id,now); if(!toggle(t,on,d))return false; ask(id,!on,[f,on]{ return f(!on); }); return true; }
static bool flipSpi(const string& id,const wstring& t,UINT get,UINT set,const wstring& d){ BOOL v=FALSE; SystemParametersInfoW(get,0,&v,0); return flip(id,t,v!=0,d,[set](bool on){ return spi(set,0,(void*)(INT_PTR)(on?1:0)); }); }
static int slide(const string& id,const wstring& t,int now,int lo,int hi,const wstring& u,const wstring& d,std::function<bool(int)> f){ int v=real(id,now); int r=slider(id,t,v,lo,hi,u,d); if(r)ask(id,v,[f,v]{ return f(v); }); return v; }
#ifndef WHEEL_PAGESCROLL
#define WHEEL_PAGESCROLL UINT_MAX
#endif

// ---- touchpad: Windows 11 24H2 and later can change it for real. The layout below is checked against what Windows itself has saved before it is trusted. ----
struct Pad{ UINT version,contacts,legacy; UINT present:1,oldPresent:1,mouse:1,enabled:1,active:1,feel:1,force:1,r1:25; UINT withMouse:1,feelOn:1,tap:1,tapDrag:1,tap2:1,corner:1,accel:1,pan:1,zoom:1,reversed:1,r2:22; UINT sense,speed,feelStrength,forceLevel,cornerW,cornerH; };
static std::mutex mu; static Pad pad; static bool padOk=false; static const wchar_t* PTP=L"Software\\Microsoft\\Windows\\CurrentVersion\\PrecisionTouchPad";
static bool padRead(Pad& p){
#ifdef BARSMITH_DEMO
  static Pad d=[]{ Pad p={}; p.version=1; p.contacts=5; p.present=p.enabled=p.active=1; p.withMouse=p.tap=p.tapDrag=p.tap2=p.corner=p.pan=p.zoom=1; p.sense=2; p.speed=10; return p; }(); if(padOk)return p=pad,true; p=d; return true;
#else
  p={}; if(winBuild()<26100)return false; p.version=1; if(!SystemParametersInfoW(0xAE,sizeof p,&p,0)||!p.present||p.contacts<1||p.contacts>20||p.sense>4||p.speed>20)return false;
  struct{ const wchar_t* n; bool v; } same[]={{L"TapsEnabled",(bool)p.tap},{L"TapAndDrag",(bool)p.tapDrag},{L"TwoFingerTapEnabled",(bool)p.tap2},{L"PanEnabled",(bool)p.pan},{L"ZoomEnabled",(bool)p.zoom},{L"LeaveOnWithMouse",(bool)p.withMouse}}; for(auto&s:same){ DWORD v=1; regNum(HKEY_CURRENT_USER,PTP,s.n,v); if((v!=0)!=s.v)return false; } return true;
#endif
}
static void padLook(){ job("pad",[]{ Pad p; bool ok=padRead(p); std::lock_guard<std::mutex> g(mu); if(ok)pad=p; padOk=ok; }); }
static void padSet(const string& id,int v,std::function<void(Pad&)> f){ ask(id,v,[f]{ Pad p; if(!padRead(p))return false; f(p);
#ifdef BARSMITH_DEMO
  std::lock_guard<std::mutex> g(mu); pad=p; return true;
#else
  bool ok=SystemParametersInfoW(0xAF,sizeof p,&p,SPIF_UPDATEINIFILE|SPIF_SENDCHANGE); padLook(); return ok;
#endif
  }); }
static void padFlip(const string& id,const wstring& t,bool now,const wstring& d,std::function<void(Pad&,bool)> f){ bool on=real(id,now); if(toggle(t,on,d))padSet(id,!on,[f,on](Pad& p){ f(p,!on); }); }

void inputPOpen(){ padLook(); }
static void doubleClickSpot(){ // two quick clicks change the folder's colour
  static ULONGLONG last=0; static bool lit=false; static int took=0; RectF r=block(86); if(r.left<-5000)return; RectF q=RC(r.left+18,r.top+13,r.right-r.left-36,60); float p=ani("dblspot",lit?1:0); gfx::fill(q,14,mix(k.well,ac(),p)); if(over(q))gfx::stroke(q,14,ac(),1.4f); Col c=mix(k.dim,onAc(),p);
  float x=q.left+34,y=q.top+30; gfx::fill(RC(x-13,y-11,12,8),2.5f,c); gfx::fill(RC(x-13,y-7,26,18),3.5f,c); gfx::text(lit?L"That worked":L"Double-click here to try it",RC(q.left+62,q.top+(took?11:20),300,20),13.5f,mix(k.tx,onAc(),p),gfx::L,600); if(took)gfx::text(L"Your last double-click took "+std::to_wstring(took/10/100.0).substr(0,4)+L" seconds",RC(q.left+62,q.top+30,360,18),12,c);
  if(press(q)){ ULONGLONG n=GetTickCount64(); if(last&&n-last<2500)took=(int)(n-last); if(last&&n-last<=GetDoubleClickTime()){ lit=!lit; last=0; } else last=n; } }
void inputP(){
  if(!searching()&&every("pad",3000))padLook();
  heading(L"Mouse"); int sp=10; SystemParametersInfoW(SPI_GETMOUSESPEED,0,&sp,0); slide("mspeed",L"Pointer speed",sp,1,20,L"",L"",[](int v){ return spi(SPI_SETMOUSESPEED,0,(void*)(INT_PTR)v); });
  int acc[3]={}; SystemParametersInfoW(SPI_GETMOUSE,0,acc,0); flip("macc",L"Go further when I move quickly",acc[2]!=0,L"Precise when slow, quick when fast. Many players turn it off for games",[](bool on){ int a[3]={on?6:0,on?10:0,on?1:0}; return spi(SPI_SETMOUSE,0,a); });
  int side=real("mside",GetSystemMetrics(SM_SWAPBUTTON)?1:0); if(choice(L"Main button",side,{L"Left",L"Right"},L"Choose Right to use the mouse with your left hand"))ask("mside",side,[side]{ return spi(SPI_SETMOUSEBUTTONSWAP,side,0); });
  slide("mdbl",L"Double-click speed",10-std::max(0,std::min(9,((int)GetDoubleClickTime()-200)/78)),1,10,L"",L"Lower gives you more time between the two clicks",[](int v){ return spi(SPI_SETDOUBLECLICKTIME,200+(10-v)*78,0); }); if(!searching())doubleClickSpot();
  heading(L"Scrolling"); UINT ln=num(SPI_GETWHEELSCROLLLINES); int pg=real("wpage",ln==WHEEL_PAGESCROLL?1:0); static int lines=3; if(ln!=WHEEL_PAGESCROLL&&ln)lines=(int)ln; if(choice(L"One turn of the wheel moves",pg,{L"A few lines",L"A whole page"})){ int l=lines; ask("wpage",pg,[pg,l]{ return spi(SPI_SETWHEELSCROLLLINES,pg?WHEEL_PAGESCROLL:(UINT)l,0); }); }
  if(!pg)slide("wlines",L"How many lines",lines,1,20,L"",L"",[](int v){ return spi(SPI_SETWHEELSCROLLLINES,v,0); });
  flip("wroute",L"Scroll whatever the mouse is over",num(SPI_GETMOUSEWHEELROUTING)!=0,L"Without clicking that window first",[](bool on){ DWORD v=on?2:0; if(spi(SPI_SETMOUSEWHEELROUTING,0,(void*)(INT_PTR)v)&&num(SPI_GETMOUSEWHEELROUTING)==v)return true; return spi(SPI_SETMOUSEWHEELROUTING,0,&v)&&num(SPI_GETMOUSEWHEELROUTING)==v; });
  heading(L"Finding the pointer"); UINT tr=num(SPI_GETMOUSETRAILS); int tv=real("mtrail",tr<2?0:tr<5?1:2); if(choice(L"Trail behind the pointer",tv,{L"Off",L"Short",L"Long"}))ask("mtrail",tv,[tv]{ return spi(SPI_SETMOUSETRAILS,tv==0?0:tv==1?3:7,0); });
  flipSpi("msonar",L"Show where it is when I press Ctrl",SPI_GETMOUSESONAR,SPI_SETMOUSESONAR,L"Circles close in on the pointer"); flipSpi("mhide",L"Hide it while I type",SPI_GETMOUSEVANISH,SPI_SETMOUSEVANISH,L"");
  BOOL snap=FALSE; SystemParametersInfoW(SPI_GETSNAPTODEFBUTTON,0,&snap,0); flip("msnap",L"Jump to the suggested button",snap!=0,L"When a window asks something, the pointer moves to its main button",[](bool on){ return spi(SPI_SETSNAPTODEFBUTTON,on,0); }); link(L"Size and colour of the pointer",L"",L"ms-settings:easeofaccess-mousepointer");
  Pad p; bool ok; { std::lock_guard<std::mutex> g(mu); p=pad; ok=padOk; } heading(L"Touchpad"); if(ok){
    slide("pspeed",L"Touchpad speed",p.speed/2,0,10,L"",L"",[](int v){ Pad p; if(!padRead(p))return false; p.speed=v*2;
#ifdef BARSMITH_DEMO
      std::lock_guard<std::mutex> g(mu); pad=p; return true;
#else
      bool ok=SystemParametersInfoW(0xAF,sizeof p,&p,SPIF_UPDATEINIFILE|SPIF_SENDCHANGE); padLook(); return ok;
#endif
    });
    padFlip("ptap",L"Tap to click",p.tap,L"One finger clicks",[](Pad& p,bool on){ p.tap=on; }); padFlip("ptap2",L"Tap with two fingers to right-click",p.tap2,L"",[](Pad& p,bool on){ p.tap2=on; }); padFlip("pdrag",L"Tap twice and hold to drag",p.tapDrag,L"",[](Pad& p,bool on){ p.tapDrag=on; });
    int dir=real("pdir",p.reversed?1:0); if(choice(L"Move two fingers down",dir,{L"Page goes up",L"Page goes down"},L"The second one feels like a phone"))padSet("pdir",dir,[dir](Pad& q){ q.reversed=dir; }); padFlip("pzoom",L"Pinch to zoom",p.zoom,L"",[](Pad& p,bool on){ p.zoom=on; });
    int se=real("psense",p.sense<1?0:p.sense<2?1:p.sense<3?2:3); if(choice(L"Reacts to touch",se,{L"Lightly",L"Easily",L"Normally",L"Firmly"},L"Choose Firmly if your palm moves the pointer while you type"))padSet("psense",se,[se](Pad& q){ q.sense=se; }); padFlip("pmouse",L"Keep it on when a mouse is connected",p.withMouse,L"",[](Pad& p,bool on){ p.withMouse=on; }); }
  link(ok?L"Three- and four-finger gestures":L"Touchpad settings",ok?L"Swipe to switch apps and desktops":L"Tapping, scrolling and gestures",L"ms-settings:devices-touchpad");
  heading(L"Keyboard"); int dl=0; SystemParametersInfoW(SPI_GETKEYBOARDDELAY,0,&dl,0); dl=real("kdelay",dl); if(choice(L"Before a held key repeats",dl,{L"Shortest",L"Short",L"Long",L"Longest"}))ask("kdelay",dl,[dl]{ return spi(SPI_SETKEYBOARDDELAY,dl,0); });
  DWORD ks=0; SystemParametersInfoW(SPI_GETKEYBOARDSPEED,0,&ks,0); slide("kspeed",L"Then it repeats this fast",1+(int)roundf(ks*9/31.f),1,10,L"",L"",[](int v){ return spi(SPI_SETKEYBOARDSPEED,(UINT)roundf((v-1)*31/9.f),0); });
  if(!searching()){ static wstring tried; RectF r=row(L"Try it",L"",CW*.62f); field("ktry",RC(r.right-CW*.6f-18,r.top+8,CW*.6f,34),tried,L"Click here and hold a key down"); }
  flipSpi("kcues",L"Always underline shortcut letters",SPI_GETKEYBOARDCUES,SPI_SETKEYBOARDCUES,L"In menus, the letter you can press with Alt");
  wstring ind=L"0"; bool has=regStr(HKEY_CURRENT_USER,L"Control Panel\\Keyboard",L"InitialKeyboardIndicators",ind); if(has){ unsigned long iv=wcstoul(ind.c_str(),0,10); flip("knum",L"Num Lock on when I sign in",(iv&2)!=0,L"",[iv](bool on){ return regSet(HKEY_CURRENT_USER,L"Control Panel\\Keyboard",L"InitialKeyboardIndicators",std::to_wstring(on?iv|2:iv&~2ul)); }); }
  heading(L"More"); link(L"Typing suggestions and spelling",L"Words suggested while you type",L"ms-settings:typing"); if(!searching()&&rowBtn(L"Languages and keyboard layouts",L"On the page Time and language",L"Open"))go("time"); link(L"Pen",L"",L"ms-settings:pen"); if(!searching()&&rowBtn(L"Sticky keys and other helpers",L"On the page Easier to use",L"Open"))go("access");
}

// ================ easier to use ================
static int textSize=100;
void accessPOpen(){ DWORD v=100; if(regNum(HKEY_CURRENT_USER,L"Software\\Microsoft\\Accessibility",L"TextScaleFactor",v)&&v>=100&&v<=225)textSize=v; else textSize=100; }
static void launch(const wchar_t* exe,const wstring& name){ wstring e=exe; job("launch",[e,name]{ if((INT_PTR)ShellExecuteW(0,0,e.c_str(),0,0,SW_SHOWNORMAL)<=32)say(name+L" could not be opened"); }); }
static DWORD keyFlags(int kind){ DWORD f=0; if(kind==0){ STICKYKEYS s={sizeof s}; SystemParametersInfoW(SPI_GETSTICKYKEYS,sizeof s,&s,0); f=s.dwFlags; } else if(kind==1){ FILTERKEYS s={sizeof s}; SystemParametersInfoW(SPI_GETFILTERKEYS,sizeof s,&s,0); f=s.dwFlags; } else if(kind==2){ TOGGLEKEYS s={sizeof s}; SystemParametersInfoW(SPI_GETTOGGLEKEYS,sizeof s,&s,0); f=s.dwFlags; } else { MOUSEKEYS s={sizeof s}; SystemParametersInfoW(SPI_GETMOUSEKEYS,sizeof s,&s,0); f=s.dwFlags; } return f; }
static bool keySet(int kind,DWORD bit,bool on){ auto z=[&](DWORD& f){ f=on?f|bit:f&~bit; }; // everything else in it stays as it was
  if(kind==0){ STICKYKEYS s={sizeof s}; if(!SystemParametersInfoW(SPI_GETSTICKYKEYS,sizeof s,&s,0))return false; z(s.dwFlags); return spi(SPI_SETSTICKYKEYS,sizeof s,&s); }
  if(kind==1){ FILTERKEYS s={sizeof s}; if(!SystemParametersInfoW(SPI_GETFILTERKEYS,sizeof s,&s,0))return false; z(s.dwFlags); return spi(SPI_SETFILTERKEYS,sizeof s,&s); }
  if(kind==2){ TOGGLEKEYS s={sizeof s}; if(!SystemParametersInfoW(SPI_GETTOGGLEKEYS,sizeof s,&s,0))return false; z(s.dwFlags); return spi(SPI_SETTOGGLEKEYS,sizeof s,&s); }
  MOUSEKEYS s={sizeof s}; if(!SystemParametersInfoW(SPI_GETMOUSEKEYS,sizeof s,&s,0))return false; z(s.dwFlags); return spi(SPI_SETMOUSEKEYS,sizeof s,&s); }
struct Tool{ const wchar_t *name,*what,*exe; int pic; };
static void toolPic(int i,float x,float y,Col c){ const float w=2; if(i==0){ gfx::circle(x-2,y-2,8,c,false,w); gfx::line(x+4,y+4,x+10,y+10,c,w+.6f); gfx::line(x-5.5f,y-2,x+1.5f,y-2,c,w); gfx::line(x-2,y-5.5f,x-2,y+1.5f,c,w); } else if(i==1){ gfx::fill(RC(x-9,y-5,5,10),1.5f,c); gfx::poly({{x-5,y-5},{x+1,y-10},{x+1,y+10},{x-5,y+5}},c,true); gfx::arc(x+1,y,6,-50,50,c,w); gfx::arc(x+1,y,10.5f,-50,50,c,w); } else if(i==2)ico(I_KEYS,x,y,26,c); else { gfx::stroke(RC(x-11,y-8,22,16),4,c,w); gfx::line(x-6,y-.5f,x-1,y-.5f,c,w); gfx::line(x+2,y-.5f,x+6,y-.5f,c,w); gfx::line(x-6,y+4,x+3,y+4,c,w); } }
void accessP(){
  static const Tool T[]={{L"Magnifier",L"Makes a part of the screen bigger",L"magnify.exe",0},{L"Narrator",L"Reads the screen aloud",L"narrator.exe",1},{L"Screen keyboard",L"Type with the mouse or by touch",L"osk.exe",2},{L"Live captions",L"Text for everything you hear",L"livecaptions.exe",3}}; int n=winBuild()>=22621?4:3;
  if(searching()){ for(int i=0;i<n;i++)if(rowBtn(T[i].name,T[i].what,L"Start"))launch(T[i].exe,T[i].name); }
  else { Y+=6; float g=10,w=(CW-g*(n-1))/n; for(int i=0;i<n;i++){ RectF r=RC(X+i*(w+g),Y,w,118); bool o=over(r); gfx::fill(r,18,o?mix(k.card,ac(),.12f):k.card); gfx::stroke(r,18,o?alpha(ac(),.5f):k.line,1); gfx::circle(r.left+35,r.top+35,19,alpha(ac(),k.lite?.14f:.24f),true); toolPic(T[i].pic,r.left+35,r.top+35,k.lite?mix(ac(),0xFF000000,.15f):mix(ac(),0xFFFFFFFF,.35f)); gfx::text(T[i].name,RC(r.left+16,r.top+63,w-24,20),13.5f,k.tx,gfx::L,600); gfx::text(T[i].what,RC(r.left+16,r.top+83,w-26,36),11.5f,k.dim,gfx::L,400,L"",true); if(press(r))launch(T[i].exe,T[i].name); } Y+=130; }
  heading(L"Seeing"); link(L"Text size",textSize>100?L"Text is "+std::to_wstring(textSize)+L"% of its normal size":L"Makes only the words bigger, everywhere",L"ms-settings:easeofaccess-display"); link(L"Size and colour of the pointer",L"",L"ms-settings:easeofaccess-mousepointer"); link(L"High contrast",L"A few strong colours that are easy to tell apart",L"ms-settings:easeofaccess-highcontrast"); link(L"Colour filters",L"For colour blindness, or everything in grey",L"ms-settings:easeofaccess-colorfilter");
  DWORD cw=1; SystemParametersInfoW(SPI_GETCARETWIDTH,0,&cw,0); slide("caret",L"Thickness of the typing line",std::max(1,(int)cw),1,12,L"",L"The blinking line that shows where you type",[](int v){ return spi(SPI_SETCARETWIDTH,0,(void*)(INT_PTR)v); });
  heading(L"Movement and time"); flipSpi("anim",L"Windows open and close with movement",SPI_GETCLIENTAREAANIMATION,SPI_SETCLIENTAREAANIMATION,L"Turn this off for a calmer, quicker screen");
  DWORD ds=1; regNum(HKEY_CURRENT_USER,L"Control Panel\\Accessibility",L"DynamicScrollbars",ds); flip("bars",L"Always show scroll bars",!ds,L"Instead of hiding them until you move the mouse",[](bool on){ return regSet(HKEY_CURRENT_USER,L"Control Panel\\Accessibility",L"DynamicScrollbars",(DWORD)!on); });
  static const int secs[]={5,7,15,30,60,300}; ULONG ms=5; SystemParametersInfoW(SPI_GETMESSAGEDURATION,0,&ms,0); int mi=0; for(int i=0;i<6;i++)if(abs(secs[i]-(int)ms)<abs(secs[mi]-(int)ms))mi=i; mi=real("msgs",mi); if(pick("msgs",L"Messages stay on the screen for",mi,{L"5 seconds",L"7 seconds",L"15 seconds",L"30 seconds",L"1 minute",L"5 minutes"}))ask("msgs",mi,[mi]{ return spi(SPI_SETMESSAGEDURATION,0,(void*)(INT_PTR)secs[mi]); });
  heading(L"Hearing"); SOUNDSENTRYW ss={sizeof ss}; SystemParametersInfoW(SPI_GETSOUNDSENTRY,sizeof ss,&ss,0); int fl=real("flash",ss.dwFlags&SSF_SOUNDSENTRYON?(int)std::min<DWORD>(3,ss.iWindowsEffect):0); if(choice(L"Flash when there is a sound",fl,{L"Off",L"Title",L"Window",L"Screen"}))ask("flash",fl,[fl]{ SOUNDSENTRYW s={sizeof s}; SystemParametersInfoW(SPI_GETSOUNDSENTRY,sizeof s,&s,0); s.dwFlags=fl?s.dwFlags|SSF_SOUNDSENTRYON:s.dwFlags&~SSF_SOUNDSENTRYON; s.iWindowsEffect=fl; return spi(SPI_SETSOUNDSENTRY,sizeof s,&s); });
  link(L"The same sound in both ears",L"Mono audio, for one earphone or one good ear",L"ms-settings:easeofaccess-audio"); link(L"How captions look",L"",L"ms-settings:easeofaccess-closedcaptioning");
  heading(L"Keyboard"); bool hot=(keyFlags(0)&SKF_HOTKEYACTIVE)||(keyFlags(1)&FKF_HOTKEYACTIVE)||(keyFlags(2)&TKF_HOTKEYACTIVE); flip("khot",L"Ask about Sticky keys when I press Shift five times",hot,L"Turn this off if that question keeps interrupting you. It also stops the ones for holding Shift or Num Lock",[](bool on){ bool a=keySet(0,SKF_HOTKEYACTIVE,on),b=keySet(1,FKF_HOTKEYACTIVE,on),c=keySet(2,TKF_HOTKEYACTIVE,on); return a&&b&&c; });
  flip("ksticky",L"Sticky keys",keyFlags(0)&SKF_STICKYKEYSON,L"Press Ctrl, Alt or Shift first and the other key after it, instead of together",[](bool on){ return keySet(0,SKF_STICKYKEYSON,on); }); flip("kslow",L"Ignore short or repeated presses",keyFlags(1)&FKF_FILTERKEYSON,L"Filter keys, for hands that shake",[](bool on){ return keySet(1,FKF_FILTERKEYSON,on); });
  flip("kbeep",L"Beep for Caps Lock, Num Lock and Scroll Lock",keyFlags(2)&TKF_TOGGLEKEYSON,L"",[](bool on){ return keySet(2,TKF_TOGGLEKEYSON,on); }); flip("kmouse",L"Move the pointer with the number keys",keyFlags(3)&MKF_MOUSEKEYSON,L"The number block on the right of a full keyboard",[](bool on){ return keySet(3,MKF_MOUSEKEYSON,on); });
  heading(L"More"); link(L"Talk instead of typing",L"Voice typing and voice control",L"ms-settings:easeofaccess-speechrecognition"); link(L"Everything about ease of use in Windows",L"",L"ms-settings:easeofaccess");
}
}
