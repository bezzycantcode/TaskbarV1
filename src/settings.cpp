// The settings window. Every control writes straight into cfg and the bar updates live.
#include "tiles.h"
#include "signing.h"
#include <commdlg.h>
#include "extras.h"
static HWND w,ed; static Canvas cv; static float S=1; static int page=0; static float scroll=0,contentH=0; static float mx=-1,my=-1; static bool down=false,clicked=false; static string act,openCol,edId; static bool edSeen; static HFONT edFont; static HBRUSH edBr; static bool changed; static RectF view; static wstring edInit; static bool confirmReset=false; static float hsvH=0;
static const Col BG=0xFF131417,CARD=0xFF1E2025,LINE=0xFF33363C,TX=0xFFF1F2F4,DIM=0xFF9BA1AB,HOV=0xFF2C2F35;
static Col ac(){ return cfg.accent|0xFF000000; }
static Col onAc(){ Col c=ac(); return ((c>>16&255)*3+(c>>8&255)*6+(c&255))>1500?0xFF111111:0xFFFFFFFF; }
bool settingsOpen(){ return w&&IsWindowVisible(w)&&!IsIconic(w); }
void settingsInvalidate(){ if(w&&IsWindowVisible(w)) InvalidateRect(w,0,0); }
static wstring flt;
static bool match(const wchar_t* t,const wchar_t* d){ wstring h=wstring(t)+L" "+(d?d:L""),n=flt; CharLowerBuffW(&h[0],h.size()); CharLowerBuffW(&n[0],n.size()); return h.find(n)!=wstring::npos; }
static bool inView(RectF r){ return inR(r,mx,my)&&my>=view.top&&my<view.bottom; }
static bool press(RectF r){ return clicked&&inView(r); }
static float X,Y,CW;     // current row cursor
static const float RW=52;
static void heading(const wchar_t* t,const wchar_t* d=0){ if(!flt.empty())return; Y+=14; gfx::text(t,RC(X+2,Y,CW,26),16,TX,gfx::L,700); Y+=28; if(d){ gfx::text(d,RC(X+2,Y,CW,20),12.5f,DIM); Y+=24; } Y+=4; }
static RectF row(const wchar_t* t,const wchar_t* d=0){ if(!flt.empty()&&!match(t,d))return RC(-9999,-9999,CW,RW); RectF r=RC(X,Y,CW,RW); gfx::fill(r,11,inView(r)?0xFF23262C:CARD); if(d&&*d){ gfx::text(t,RC(X+16,Y+8,CW*.55f,19),13,TX,gfx::L,500); gfx::text(d,RC(X+16,Y+27,CW*.52f,17),11.5f,DIM); } else gfx::text(t,RC(X+16,Y,CW*.5f,RW),13,TX,gfx::L,500); Y+=RW+5; return r; }
static void toggle(const wchar_t* t,int& v,const wchar_t* d=0){ RectF r=row(t,d); RectF k=RC(r.right-56,r.top+16,40,20); gfx::fill(k,10,v?ac():0xFF3A3D44); gfx::circle(v?k.right-10:k.left+10,k.top+10,6.5f,v?onAc():0xFFC9CDD4,true); if(press(r)){ v=!v; changed=true; } }
static bool button(RectF b,const wstring& t,bool primary=false,Col c=0){ bool h=inView(b); gfx::fill(b,10,primary?(c?c:ac()):h?0xFF3D4148:0xFF33363D); gfx::text(t,b,12.5f,primary&&!c?onAc():TX,gfx::C,500); return press(b); }
static void slider(const string& id,const wchar_t* t,int& v,int lo,int hi,const wchar_t* unit=L" px",const wchar_t* d=0){
  RectF r=row(t,d); float tw=190; RectF k=RC(r.right-tw-70,r.top,tw,RW); float cy=r.top+RW/2; float f=(float)(std::max(lo,std::min(hi,v))-lo)/(hi-lo);
  if(clicked&&inView(RC(k.left-8,k.top,tw+16,RW)))act=id; if(act==id){ float q=std::max(0.f,std::min(1.f,(mx-k.left)/tw)); int n=lo+(int)roundf(q*(hi-lo)); if(n!=v){ v=n; changed=true; } f=(float)(v-lo)/(hi-lo); }
  gfx::fill(RC(k.left,cy-2,tw,4),2,0xFF44484F); gfx::fill(RC(k.left,cy-2,tw*f,4),2,ac()); gfx::circle(k.left+tw*f,cy,act==id?8:7,0xFFFFFFFF,true); gfx::text(std::to_wstring(v)+unit,RC(r.right-62,r.top,50,RW),12,DIM,gfx::R);
}
static void choice(const wchar_t* t,int& v,vector<const wchar_t*> o,const wchar_t* d=0,float bw=78){ RectF r=row(t,d); float tw=bw*o.size(); float x=r.right-12-tw; gfx::fill(RC(x,r.top+10,tw,32),10,0xFF16171A); for(size_t i=0;i<o.size();i++){ RectF b=RC(x+i*bw+2,r.top+12,bw-4,28); if((int)i==v)gfx::fill(b,8,ac()); else if(inView(b))gfx::fill(b,8,HOV); gfx::text(o[i],b,12,(int)i==v?onAc():TX,gfx::C); if(press(b)&&v!=(int)i){ v=i; changed=true; } } }
static void field(const char* id,RectF b,wstring& v,const wchar_t* hint){
  gfx::fill(b,10,0xFF0E0F11); gfx::stroke(b,10,edId==id?ac():LINE,1); bool vis=b.top>=view.top&&b.bottom<=view.bottom;
  if(edId==id&&vis){ edSeen=true; int n=GetWindowTextLengthW(ed); wstring s(n+1,0); GetWindowTextW(ed,&s[0],n+1); s.resize(n); if(s!=v){ v=s; changed=true; } MoveWindow(ed,(int)((b.left+8)*S),(int)((b.top+6)*S),(int)((b.right-b.left-16)*S),(int)((b.bottom-b.top-10)*S),TRUE); }
  else gfx::text(v.empty()?hint:v,RectF{b.left+8,b.top,b.right-8,b.bottom},12.5f,v.empty()?DIM:TX);
  if(press(b)&&edId!=id){ edId=id; edSeen=true; SetWindowTextW(ed,v.c_str()); MoveWindow(ed,(int)((b.left+8)*S),(int)((b.top+6)*S),(int)((b.right-b.left-16)*S),(int)((b.bottom-b.top-10)*S),TRUE); ShowWindow(ed,SW_SHOW); SetFocus(ed); SendMessageW(ed,EM_SETSEL,0,-1); }
}
static void toHSV(Col c,float& h,float& s,float& v){ float r=(c>>16&255)/255.f,g=(c>>8&255)/255.f,b=(c&255)/255.f,M=std::max({r,g,b}),m=std::min({r,g,b}),d=M-m; v=M; s=M?d/M:0; if(!d)return; if(M==r)h=fmodf((g-b)/d+6,6); else if(M==g)h=(b-r)/d+2; else h=(r-g)/d+4; h/=6; }
static Col fromHSV(float h,float s,float v){ float x=h*6; int i=(int)x%6; float f=x-floorf(x),p=v*(1-s),q=v*(1-s*f),t=v*(1-s*(1-f)),r,g,b; switch(i){case 0:r=v;g=t;b=p;break;case 1:r=q;g=v;b=p;break;case 2:r=p;g=v;b=t;break;case 3:r=p;g=q;b=v;break;case 4:r=t;g=p;b=v;break;default:r=v;g=p;b=q;} return ((Col)(r*255+.5f)<<16)|((Col)(g*255+.5f)<<8)|(Col)(b*255+.5f); }
static wstring hexs; static Col hexOf=1;
static void colour(const char* id,const wchar_t* t,Col& c,const wchar_t* d=0){
  RectF r=row(t,d); RectF sw=RC(r.right-62,r.top+11,48,26); gfx::fill(sw,8,0xFF4A4D55); for(int i=0;i<4;i++) gfx::fill(RC(sw.left+6+i*9,sw.top+3+(i&1)*10,9,10),2,0xFF8A8E97); gfx::fill(sw,8,c); gfx::stroke(sw,8,0xFF6A6F78,1);
  wchar_t b[16]; swprintf(b,16,L"#%06X",c&0xFFFFFF); gfx::text(wstring(b)+L"  "+std::to_wstring((int)roundf((c>>24)/2.55f))+L"%",RC(r.right-210,r.top,136,RW),12,DIM,gfx::R);
  bool open=openCol==id; if(press(r)){ openCol=open?"":id; float s,v; hsvH=0; toHSV(c,hsvH,s,v); hexOf=c+1; edId=""; settingsInvalidate(); return; } if(!open||r.left<-9000)return;
  Y-=4; RectF p=RC(X,Y,CW,176); gfx::fill(p,11,0xFF191B1F); float h=hsvH,s=0,v=0; toHSV(c,h,s,v); if(s<.01f||v<.01f)h=hsvH; else if(fabsf(h-hsvH)>.01f&&!(h<.01f&&hsvH>.99f))hsvH=h; h=hsvH; Col A=c&0xFF000000;
  RectF q=RC(X+14,Y+14,230,148); Col pure=0xFF000000|fromHSV(h,1,1); gfx::gradient(q,8,0xFFFFFFFF,pure,true); gfx::gradient(q,8,0x00000000,0xFF000000,false);
  string a=id; if(clicked){ if(inView(q))act=a+"q"; } float rx=q.right+22,rw=p.right-14-rx; RectF hu=RC(rx,Y+34,rw,14),al=RC(rx,Y+82,rw,14); if(clicked&&inView(RC(rx-6,hu.top-6,rw+12,26)))act=a+"h"; if(clicked&&inView(RC(rx-6,al.top-6,rw+12,26)))act=a+"a";
  auto cl=[](float f){return std::max(0.f,std::min(1.f,f));};
  if(act==a+"q"){ float ns=cl((mx-q.left)/230),nv=1-cl((my-q.top)/148); Col n=A|fromHSV(h,ns,nv); if(n!=c){ c=n; changed=true; } s=ns;v=nv; } if(act==a+"h"){ hsvH=std::min(.999f,cl((mx-rx)/rw)); Col n=A|fromHSV(hsvH,s,v); if(n!=c){ c=n; } changed=true; h=hsvH; } if(act==a+"a"){ Col n=((Col)roundf(cl((mx-rx)/rw)*255)<<24)|(c&0xFFFFFF); if(n!=c){ c=n; changed=true; } }
  float qx=q.left+s*230,qy=q.top+(1-v)*148; gfx::circle(qx,qy,7,0xFF000000,false,1); gfx::circle(qx,qy,6,0xFFFFFFFF,false,2);
  gfx::text(L"Hue",RC(rx,Y+12,80,18),11.5f,DIM); gfx::hue(hu); gfx::circle(rx+h*rw,hu.top+7,8,0xFFFFFFFF,true); gfx::circle(rx+h*rw,hu.top+7,5.5f,0xFF000000|fromHSV(h,1,1),true);
  gfx::text(L"Opacity",RC(rx,Y+60,80,18),11.5f,DIM); gfx::fill(al,6,0xFF3A3D44); gfx::gradient(al,6,c&0xFFFFFF,c|0xFF000000,true); float ax=rx+(c>>24)/255.f*rw; gfx::circle(ax,al.top+7,8,0xFFFFFFFF,true); gfx::circle(ax,al.top+7,5.5f,c|0xFF000000,true);
  gfx::text(L"Hex",RC(rx,Y+122,34,30),11.5f,DIM); if(hexOf!=c&&edId!=a+"x"){ swprintf(b,16,L"#%06X",c&0xFFFFFF); hexs=b; hexOf=c; } wstring before=hexs; field((a+"x").c_str(),RC(rx+36,Y+122,110,30),hexs,L"#RRGGBB"); if(hexs!=before){ wstring z=hexs; if(!z.empty()&&z[0]==L'#')z=z.substr(1); if(z.size()==6&&z.find_first_not_of(L"0123456789abcdefABCDEF")==wstring::npos){ c=(c&0xFF000000)|wcstoul(z.c_str(),0,16); hexOf=c; changed=true; } }
  Y+=182;
}
static string openItem; static bool jump=false;
static void gap(float g){ if(flt.empty())Y+=g; }
static wstring pick(const wchar_t* filter,bool programs=false){ clicked=false; wchar_t b[1024]=L"",sm[MAX_PATH]=L""; OPENFILENAMEW o={sizeof o}; o.hwndOwner=w; o.lpstrFilter=filter; o.lpstrFile=b; o.nMaxFile=1024; o.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|(programs?OFN_NODEREFERENCELINKS:0); if(programs){ SHGetFolderPathW(0,CSIDL_COMMON_PROGRAMS,0,0,sm); o.lpstrInitialDir=sm; } return GetOpenFileNameW(&o)?b:L""; }
static const wchar_t* PICS=L"Pictures\0*.png;*.jpg;*.jpeg;*.ico;*.bmp;*.gif\0"; static const wchar_t* PROGS=L"Programs and shortcuts\0*.exe;*.lnk\0All files\0*.*\0";
static bool rowBtn(const wchar_t* t,const wchar_t* d,const wchar_t* b,bool main=false,Col c=0){ RectF r=row(t,d); return button(RC(r.right-116,r.top+10,104,32),b,main,c); }
static void opacity(const char* id,const wchar_t* t,Col& c,const wchar_t* d){ int v=(int)roundf((c>>24)/2.55f),o=v; slider(id,t,v,0,100,L"%",d); if(v!=o)c=((Col)roundf(v*2.55f)<<24)|(c&0xFFFFFF); }
static void pgThemes(){
  if(!flt.empty())return; heading(L"Themes",L"A starting point. Everything can be changed afterwards, and Undo brings your old look back.");
  static const wchar_t* about[]={L"Dark and calm",L"Light and calm",L"See-through",L"Big icons",L"No bar at all",L"Names beside icons",L"Warm brown",L"Loud and bright",L"Bends your wallpaper",L"Thin clear glass",L"Soft white glass",L"Pure black dock",L"Pure white, full width",L"Blue glowing glass",L"Sunset glass",L"Green frosted glass"};
  float g=12,tw=(CW-g*3)/4,ih=84,ch=ih+62; Config keep=cfg; static std::map<size_t,std::pair<Config,PixP>> pics; static float picS=0,picW=0; if(picS!=S||picW!=tw){ pics.clear(); picS=S; picW=tw; }
  for(size_t n=0;n<kThemes.size();n++){ size_t i=(n+8)%kThemes.size(); RectF r=RC(X+(n%4)*(tw+g),Y+(n/4)*(ch+g),tw,ch); /* the glass ones first */ if(r.bottom<view.top||r.top>view.bottom)continue; bool h=inView(r); gfx::fill(r,14,h?HOV:CARD); RectF s=RC(r.left+7,r.top+7,tw-14,ih); auto&q=pics[i]; if(!q.second){ applyTheme(i); q.first=cfg; cfg=keep; } const Config& t=q.first;
    // a tiny screen: the bar at a bit under half size, with its cards, apps and clock
    const float k=.46f; float bh=t.height*k,bw=t.fit?(tw-14)*.80f:tw-14-t.marginX*k*2,rad=std::min(t.radius*k,bh/2); RectF b=RC(s.left+(tw-14-bw)/2,s.bottom-bh-(t.fit||t.marginY?5:0),bw,bh);
    if(!q.second)q.second=glass::sample(t,(int)roundf((tw-14)*S),(int)roundf(ih*S),RECT{(LONG)roundf((b.left-s.left)*S),(LONG)roundf((b.top-s.top)*S),(LONG)roundf((b.right-s.left)*S),(LONG)roundf((b.bottom-s.top)*S)},rad*S,S*.62f); gfx::imageRound(q.second,s,9);
    if(!t.glass){ if(t.gradient)gfx::gradient(b,rad,t.bg,t.bg2,false); else gfx::fill(b,rad,t.bg); } if(t.borderW)gfx::stroke(b,rad,t.border,.8f);
    float cy=(b.top+b.bottom)/2,m=3.5f,z=t.iconSize*k*.80f,st=z+4,ax=(b.left+b.right)/2-2*st+2; auto card=[&](RectF c){ float cr=std::min(t.tileRadius*k,bh/2-m); if(t.tiles)gfx::fill(c,cr,t.tileBg); if(t.tiles==2)gfx::stroke(c,cr,t.tileLine,.8f); }; float cw=std::min(36.f,ax-b.left-m-5);
    RectF c1=RC(b.left+m+1,b.top+m,cw,bh-2*m),c2=RC(b.right-m-1-cw,b.top+m,cw,bh-2*m); card(c1); card(c2); gfx::circle(c1.left+7.5f,cy,3.6f,t.accent|0xFF000000,true); gfx::fill(RC(c1.left+14,cy-3.6f,cw-19,2.2f),1.1f,alpha(t.fg,.92f)); gfx::fill(RC(c1.left+14,cy+1.2f,(cw-19)*.65f,2),1,alpha(t.fg,.5f)); SYSTEMTIME lt; GetLocalTime(&lt); wchar_t tm[8]; swprintf(tm,8,L"%d:%02d",lt.wHour,lt.wMinute); gfx::text(tm,c2,8.6f,t.fg,gfx::C,700);
    static const Col app[]={0,0xFFFFC44D,0xFF3E9BFF,0xFF35C983}; for(int j=0;j<4;j++){ RectF a=RC(ax+j*st,cy-z/2,z,z); if(j)gfx::fill(a,z*.26f,app[j]); else { float d=z*.44f; for(int n=0;n<4;n++)gfx::fill(RC(a.left+(n&1)*(z-d),a.top+(n>>1)*(z-d),d,d),1.2f,t.accent|0xFF000000); } }
    gfx::text(kThemes[i],RC(r.left+12,r.top+ih+13,tw-20,19),13,TX,gfx::L,600); if(i<sizeof about/sizeof*about)gfx::text(about[i],RC(r.left+12,r.top+ih+32,tw-18,17),11.5f,DIM);
    if(press(r)){ applyTheme(i); keep=cfg; changed=true; openCol=""; } }
  Y+=(kThemes.size()+3)/4*(ch+g)+6; if(rowBtn(L"Save this design",L"Writes a file you can keep or share",L"Save...")){ clicked=false; wchar_t b[1024]=L"my-taskbar.txt"; OPENFILENAMEW o={sizeof o}; o.hwndOwner=w; o.lpstrFilter=L"Barsmith design\0*.txt\0"; o.lpstrFile=b; o.nMaxFile=1024; o.lpstrDefExt=L"txt"; o.Flags=OFN_NOCHANGEDIR|OFN_OVERWRITEPROMPT; if(GetSaveFileNameW(&o)){ Config was=cfg; cfg.spotifyId=cfg.town=cfg.lat=cfg.lon=cfg.claudeStart=cfg.repo=L""; cfg.pins.clear(); cfgSave(b); cfg=was; } }
  if(rowBtn(L"Load a design",L"Your pinned apps stay as they are",L"Load...")){ wstring p=pick(L"Barsmith design\0*.txt\0"); if(!p.empty()){ auto was=cfg; if(cfgLoad(p)){ cfgKeepMine(was); cfg.claudeStart=was.claudeStart; changed=true; } else MessageBoxW(w,L"That file is not a Barsmith design.",APP_NAME,MB_ICONINFORMATION); } }
}
static void layouts(){
  heading(L"Layouts",L"Keep several bars, for example one for work and one for games, and switch from the bar's right-click menu."); static wstring nm; RectF r=row(L"Save this bar as a layout",L"Look and widgets; pinned apps are shared by all"); field("lay",RC(r.right-332,r.top+10,204,32),nm,L"Name"); if(button(RC(r.right-116,r.top+10,104,32),L"Save",true)&&!nm.empty()){ profiles::save(nm); nm=L""; edId=""; changed=true; }
  wstring go,rm; static wstring sure; for(auto&n:profiles::list()){ RectF q=row(n.c_str(),n==cfg.profile?L"In use. Changes you make are kept in it when you switch":0); if(n!=cfg.profile&&button(RC(q.right-116,q.top+10,104,32),L"Use",true))go=n; if(button(RC(q.right-204,q.top+10,80,32),sure==n?L"Sure?":L"Delete")){ if(sure==n)rm=n; else sure=n; } }
  if(!rm.empty()){ profiles::drop(rm); sure=L""; } if(!go.empty()){ clicked=false; edId=""; profiles::use(go); }
}
static void pgWidgets(){
  layouts(); if(!flt.empty())return; heading(L"Widgets",L"Switch each one on or off. Drag them on the bar to place them, and click the name to style one. When the bar is full, the widest live widgets hide so your apps keep their size."); float g=10,cw=(CW-g)/2; int k=0,part=0; for(auto&q:kWidgets){ string id=q.id; { int p=0; for(auto&t:timeTiles())if(id==t.id)p=1; for(auto&t:sysTiles())if(id==t.id)p=2; if(p!=part){ Y+=((k+1)/2)*74+6; k=0; part=p; heading(p==1?L"Time, focus and weather":L"This computer"); } } bool on=cfgWhere(id)>=0; RectF r=RC(X+(k&1)*(cw+g),Y+(k/2)*74,cw,66); gfx::fill(r,13,inView(r)?0xFF262A31:CARD); if(on)gfx::stroke(r,13,alpha(ac(),.7f),1.3f); gfx::text(q.name,RC(r.left+16,r.top+12,cw-86,20),13.5f,TX,gfx::L,600); gfx::text(q.desc,RC(r.left+16,r.top+34,cw-82,18),11.5f,DIM); RectF t=RC(r.right-58,r.top+22,42,22); gfx::fill(t,11,on?ac():0xFF3A3D44); gfx::circle(on?t.right-11:t.left+11,t.top+11,7.2f,on?onAc():0xFFC9CDD4,true);
    if(press(RC(r.right-70,r.top,70,66))){ if(on)cfgRemove(id); else { auto&v=cfg.groups[Z_RIGHT].ids; int at=0; if(id=="start")cfgPlace(id,Z_CENTER,0); else if(id=="apps"||id=="taskview")cfgPlace(id,Z_CENTER); else if(id=="nowplaying"||id=="weather"||id=="search")cfgPlace(id,Z_LEFT); else { (void)v; cfgPlace(id,Z_RIGHT,at); } } changed=true; clicked=false; } else if(press(r)&&on){ page=4; openItem=id; jump=true; scroll=0; clicked=false; settingsInvalidate(); } k++; } Y+=((k+1)/2)*74+6;
}
static void pgBar(){
  heading(L"Transparency and colour"); opacity("bgo",L"Bar opacity",cfg.bg,L"0% is fully see-through"); if(cfg.gradient)opacity("bgo2",L"Second colour opacity",cfg.bg2,0); colour("bg",L"Bar colour",cfg.bg); toggle(L"Fade into a second colour",cfg.gradient); if(cfg.gradient)colour("bg2",L"Second colour",cfg.bg2); colour("fg",L"Text and symbols",cfg.fg); colour("accent",L"Accent colour",cfg.accent,L"Start button, sliders and the active app marker");
  heading(L"Glass",cfg.glass?L"The bar colour above tints the glass. Lower its opacity to see more of your wallpaper.":L"Shows your wallpaper through the bar."); int was=cfg.glass; choice(L"Glass style",cfg.glass,{L"Off",L"Frosted",L"Clear",L"Liquid"},cfg.glass==1?L"Soft and blurred":cfg.glass==2?L"Sharp, like a window":cfg.glass==3?L"Bends what is behind it":0,68);
  if(!was!=!cfg.glass)for(Col*c:{&cfg.bg,&cfg.bg2}){ int a=*c>>24; if(cfg.glass?a>0x99:a<0x99)*c=(*c&0xFFFFFF)|(cfg.glass?0x59000000:0xEB000000); } // a solid colour would hide the glass, and a thin one is hard to read without it
  if(cfg.glass==1||cfg.glass==3)slider("gbl",L"Blur",cfg.glassBlur,0,100,L"%"); if(cfg.glass==3)slider("gbe",L"Bend",cfg.glassBend,0,100,L"%",L"How strongly the edges act as a lens"); if(cfg.glass)slider("gsh",L"Shine",cfg.glassShine,0,100,L"%",L"Light along the rim");
  heading(L"Shape"); slider("rad",L"Corner rounding",cfg.radius,0,60); slider("h",L"Bar height",cfg.height,24,120); choice(L"Bar width",cfg.fit,{L"Full width",L"Fit content"},L"Fit content makes a compact dock",96); slider("mx",L"Gap at the sides",cfg.marginX,0,600); slider("my",L"Gap from the screen edge",cfg.marginY,0,60); slider("pad",L"Padding inside the ends",cfg.pad,0,40);
  heading(L"Border"); slider("bw",L"Border thickness",cfg.borderW,0,6); colour("border",L"Border colour",cfg.border);
  heading(L"Position"); choice(L"Screen edge",cfg.edge,{L"Bottom",L"Top"}); toggle(L"Show the bar on every screen",cfg.allScreens,L"Off keeps it on your main screen only");
}
static void pgButtons(){
  heading(L"Boxes behind widgets",cfg.tiles?L"On the bar, drag the left or right edge of a box to stretch it over its neighbours or make it shorter.":0); choice(L"Box style",cfg.tiles,{L"None",L"Filled",L"Outline"}); if(cfg.tiles==1)colour("tbg",L"Box colour",cfg.tileBg,L"Its opacity sets how strong the boxes are"); if(cfg.tiles){ colour("tln",L"Box outline",cfg.tileLine); slider("trd",L"Box corner rounding",cfg.tileRadius,0,40); slider("tgp",L"Space between boxes",cfg.tileGap,0,20);
    bool mine=false; for(auto&q:cfg.items)if(q.second.box)mine=true; if(mine&&rowBtn(L"Boxes you stretched",L"Goes back to the automatic boxes",L"Reset")){ for(auto q=cfg.items.begin();q!=cfg.items.end();){ q->second.box=0; if(q->second.plain())q=cfg.items.erase(q); else ++q; } changed=true; } }
  heading(L"Size and spacing"); choice(L"App icons",cfg.appLook,{L"As they are",L"On cards",L"One colour"},0,92); slider("ic",L"App icon size",cfg.iconSize,12,96); slider("gly",L"Symbol size",cfg.glyph,50,250,L"%",L"Wi-Fi, volume, battery and other symbols"); slider("bwid",L"Button width",cfg.btnWidth,20,140); slider("gap",L"Space between buttons",cfg.gap,0,30); slider("br",L"Button corner rounding",cfg.btnRadius,0,40);
  heading(L"Mouse-over"); colour("hover",L"Highlight colour",cfg.hover); slider("hz",L"Grow when the mouse is over it",cfg.hoverZoom,0,60,L"%"); toggle(L"Show names",cfg.tooltips); toggle(L"Show window previews",cfg.previews);
  heading(L"Open and active apps"); colour("active",L"Active app background",cfg.active); choice(L"Marker style",cfg.indicator,{L"None",L"Pill",L"Line",L"Dots"},0,62); slider("mw",L"Marker width",cfg.markerW,2,60); slider("mh",L"Marker thickness",cfg.markerH,1,12); colour("idle",L"Marker colour for open apps",cfg.idle); toggle(L"Show names next to icons",cfg.labels); slider("lw",L"Name width",cfg.labelWidth,60,400); toggle(L"Combine windows of the same app",cfg.combine);
  heading(L"Pinned apps",L"Right-click any app on the bar to pin or unpin it."); if(rowBtn(L"Pin another app",L"Choose a program or shortcut",L"Browse...")){ wstring p=pick(PROGS,true); if(!p.empty()){ pinFile(p); changed=true; } }
  AppP rm; for(auto&a:apps) if(a->pinned&&!a->folder){ RectF q=row((L"         "+appName(*a)).c_str()); if(a->icon)gfx::image(a->icon,RC(q.left+14,q.top+14,24,24)); if(button(RC(q.right-86,q.top+10,74,32),L"Unpin"))rm=a; } if(rm){ rm->pinned=false; savePinsFromApps(); refreshApps(); changed=true; }
}
static void editItem(const string& id){
  int g=cfgWhere(id); string p=id+"."; ItemStyle s=styleOf(id); Custom* cu=0; for(auto&c:cfg.customs)if(c.id==id)cu=&c; auto K=[&](const char* k){ static string b[12]; static int n; n=(n+1)%12; b[n]=p+k; return b[n].c_str(); };
  if(g>=0){ int z=g<3?g:3,o=z; choice(L"   Side",z,{L"Left",L"Centre",L"Right",L"Free"},L"   Free means exactly where you dropped it",66); if(z!=o&&z<3)cfgPlace(id,z); else if(z!=o)z=o; g=cfgWhere(id); RectF r=row(L"   Order"); auto&v=cfg.groups[g].ids; int at=std::find(v.begin(),v.end(),id)-v.begin(); if(button(RC(r.right-196,r.top+10,88,32),L"Earlier")&&at>0){ std::swap(v[at],v[at-1]); changed=true; } if(button(RC(r.right-100,r.top+10,88,32),L"Later")&&at+1<(int)v.size()){ std::swap(v[at],v[at+1]); changed=true; } }
  if(cfg.tiles)choice(L"   Box behind it",s.box,{L"Automatic",L"Joined",L"Its own",L"None"},L"   Joined shares the box on its left",80);
  if(id=="apps"){ if(s.plain())cfg.items.erase(id); else cfg.items[id]=s; return; }
  if(cu){ choice(L"   Kind",cu->type,{L"Button",L"Text",L"Divider",L"Space"},0,66); if(cu->type<2){ RectF r=row(L"   Text",L"   What it says on the bar"); field(K("t"),RC(r.right-272,r.top+10,260,32),cu->label,L"Leave empty for a symbol"); r=row(L"   Opens",L"   A program, folder or website"); field(K("o"),RC(r.right-392,r.top+10,270,32),cu->target,L"https://..."); if(button(RC(r.right-114,r.top+10,102,32),L"Browse...")){ wstring q=pick(PROGS,true); if(!q.empty()){ cu->target=q; edId=""; changed=true; } } } }
  if(id=="start"){ int v=cfg.startIcon==3?0:cfg.startIcon,o=v; choice(L"   Symbol",v,{L"Tiles",L"Ring",L"Dots"},0,66); if(v!=o)cfg.startIcon=v; }
  if(id=="battery")toggle(L"   Show percentage",cfg.batteryText); if(id=="volume"){ toggle(L"   Show percentage",cfg.volumeText); slider("vs",L"   Change per scroll",cfg.volumeStep,1,20,L"%"); }
  if(canName(id)){ AppP f; for(auto&a:apps)if(a->folder&&appId(*a)==id)f=a; wstring def=f?wstring(L"Folder"):itemName(id,false),n=f?f->name:givenName(id),n0=n; RectF r=row(L"   Name",f||n.empty()?L"   What it is called on the bar":(L"   Normally "+def).c_str()); if(!f&&!n.empty()&&button(RC(r.right-366,r.top+10,86,32),L"Reset")){ giveName(id,L""); edId=""; n=n0=L""; } field(K("nm"),RC(r.right-272,r.top+10,260,32),n,def.c_str()); if(n!=n0){ if(f){ f->name=n.empty()?def:n; savePinsFromApps(); } else if(n.empty())giveName(id,n); else cfg.names[id]=n; } }
  slider(K("size"),L"   Size",s.size,40,300,L"%"); slider(K("ex"),L"   Extra width",s.extra,-20,300);
  bool app=id.compare(0,4,"app:")==0; if(!app&&id!="desktop"&&!cu&&id!="media"){ RectF r=row(L"   Text beside it"); field(K("l"),RC(r.right-272,r.top+10,260,32),s.label,L"None"); }
  int own=s.fg!=0,o=own; toggle(L"   Use its own colour",own); if(own!=o)s.fg=own?cfg.fg|0xFF000000:0; if(s.fg){ colour(K("fg"),L"   Colour",s.fg); if(!s.fg)s.fg=0x01000000; } int bk=s.bg!=0,b0=bk; toggle(L"   Give it a background",bk); if(bk!=b0)s.bg=bk?(cfg.accent&0xFFFFFF)|0x55000000:0; if(s.bg){ colour(K("bg"),L"   Background",s.bg); if(!s.bg)s.bg=0x01000000; }
  if(id!="desktop"&&(!cu||cu->type==0)){ RectF r=row(L"   Own picture",s.icon.empty()?L"   Replaces the symbol or icon":s.icon.c_str()); if(button(RC(r.right-114,r.top+10,102,32),L"Choose...")){ wstring q=pick(PICS); if(!q.empty()){ s.icon=q; changed=true; } } if(!s.icon.empty()&&button(RC(r.right-204,r.top+10,82,32),L"Remove")){ s.icon=L""; changed=true; } }
  if(!s.plain())cfg.items[id]=s; else cfg.items.erase(id);
  if(cu&&rowBtn(L"   Delete this item",0,L"Delete",true,0xFFC42B1C)){ cfgRemove(id); cfg.items.erase(id); cfg.customs.erase(cfg.customs.begin()+(cu-&cfg.customs[0])); openItem=""; changed=true; }
  gap(8);
}
static void pgItems(){
  if(!flt.empty()){ return; } heading(L"Everything on the bar",L"Click an item to change it. You can also drag things straight on the bar.");
  vector<int> order={0}; vector<int> mid; for(size_t i=1;i<cfg.groups.size();i++)if(i!=2)mid.push_back(i); std::stable_sort(mid.begin(),mid.end(),[](int a,int b){ return (a==1?500:cfg.groups[a].pos)<(b==1?500:cfg.groups[b].pos); }); order.insert(order.end(),mid.begin(),mid.end()); order.push_back(2);
  vector<string> on,off; for(int g:order)for(auto&i:cfg.groups[g].ids)on.push_back(i); for(auto&k:kWidgets)if(std::find(on.begin(),on.end(),string(k.id))==on.end())off.push_back(k.id); for(auto&c:cfg.customs)if(std::find(on.begin(),on.end(),c.id)==on.end())off.push_back(c.id); if(!openItem.empty()&&openItem.compare(0,4,"app:")==0&&std::find(on.begin(),on.end(),openItem)==on.end())on.insert(on.begin(),openItem);
  auto line=[&](const string& id,bool is){ wstring d; for(auto&k:kWidgets)if(id==k.id)d=k.desc; if(id.compare(0,4,"app:")==0)d=L"App"; if(auto c=customOf(id))d=c->target.empty()?L"Your own item":c->target; wstring n=itemName(id); if(jump&&id==openItem){ jump=false; scroll=std::max(0.f,Y+scroll-90); settingsInvalidate(); } bool op=openItem==id; RectF r=row(n.c_str(),d.c_str()); if(op)gfx::stroke(r,11,ac(),1.5f); bool isApp=id.compare(0,4,"app:")==0; RectF k=RC(r.right-88,r.top+16,40,20);
    if(!isApp){ gfx::fill(k,10,is?ac():0xFF3A3D44); gfx::circle(is?k.right-10:k.left+10,k.top+10,6.5f,is?onAc():0xFFC9CDD4,true); if(press(RC(k.left-6,r.top,52,RW))){ if(is)cfgRemove(id); else cfgPlace(id,Z_RIGHT); clicked=false; changed=true; return; } }
    float x=r.right-24,y=r.top+26,s=op?-1:1; gfx::poly({{x-5,y-2.5f*s},{x,y+2.5f*s},{x+5,y-2.5f*s}},DIM,false,1.7f); if(press(r)){ openItem=op?"":id; openCol="";edId=""; clicked=false; settingsInvalidate(); } if(openItem==id)editItem(id); };
  for(auto&i:on)line(i,true);
  heading(L"Add your own",L"A button that opens anything, some text, a divider, or empty space."); float bw=(CW-24)/4; const wchar_t* t[]={L"+ Button",L"+ Text",L"+ Divider",L"+ Space"}; for(int i=0;i<4;i++) if(button(RC(X+i*(bw+8),Y,bw,38),t[i])){ int n=1; string id; do id="my"+std::to_string(n++); while(customOf(id)); Custom c; c.id=id; c.type=i; if(i==1)c.label=L"Hello"; cfg.customs.push_back(c); cfgPlace(id,Z_LEFT); openItem=id; jump=true; clicked=false; changed=true; } Y+=46;
  if(!off.empty())heading(L"Not on the bar"); for(auto&i:off)line(i,false);
}
static void pgPop(){
  heading(L"Windows that open from the bar",L"Wi-Fi, sound, battery, date, menus, previews and hidden icons."); slider("po",L"Window opacity",cfg.panelOpacity,15,100,L"%",L"Lower is more see-through"); slider("pr",L"Window corner rounding",cfg.panelRadius,0,40); toggle(L"Use the same colours as the bar",cfg.panelMatch); if(!cfg.panelMatch){ colour("pbg",L"Window colour",cfg.panelBg); colour("pfg",L"Window text colour",cfg.panelFg); } toggle(L"Thin outline",cfg.panelBorder); toggle(L"Glass windows",cfg.glassPanels,cfg.glass?L"The same glass as the bar":L"Works when the bar is glass too");
  gap(10); if(flt.empty()){ gfx::text(L"Try them",RC(X,Y,CW,22),12,DIM,gfx::L,600); Y+=28; const char* id[]={"network","volume","battery","time","calendar","sysmon"}; const wchar_t* n[]={L"Wi-Fi",L"Sound",L"Battery",L"Time",L"Date",L"System"}; float bw=(CW-40)/6; for(int i=0;i<6;i++) if(button(RC(X+i*(bw+8),Y,bw,36),n[i])){ RECT r; GetWindowRect(gBar,&r); gUi=gBar; POINT p={r.right-200,cfg.edge?r.bottom:r.top}; popPanel(id[i],p); } Y+=44; }
}
static void pgText(){
  heading(L"Text"); if(rowBtn(L"Font",cfg.font.c_str(),L"Choose...")){ LOGFONTW lf={}; lstrcpynW(lf.lfFaceName,cfg.font.c_str(),LF_FACESIZE); lf.lfHeight=-16; CHOOSEFONTW cf={sizeof cf}; cf.hwndOwner=w; cf.lpLogFont=&lf; cf.Flags=CF_SCREENFONTS|CF_INITTOLOGFONTSTRUCT|CF_NOVERTFONTS|CF_NOSCRIPTSEL; clicked=false; if(ChooseFontW(&cf)){ cfg.font=lf.lfFaceName; changed=true; } } slider("fs",L"Text size",cfg.fontSize,8,28); toggle(L"Bold text",cfg.bold);
  heading(L"Clock"); choice(L"Clock style",cfg.clockStyle,{L"Modern",L"Stacked",L"One line",L"Dial",L"Tile"},0,72); toggle(L"24-hour time",cfg.clock24); toggle(L"Show seconds",cfg.seconds); toggle(L"Show the date",cfg.showDate); toggle(L"Show the day of the week",cfg.showDay); if(cfg.clockStyle==1)toggle(L"Put the date under the time",cfg.stack); RectF r=row(L"Date style",L"d MMM yyyy gives 27 Dec 2026"); field("df",RC(r.right-212,r.top+10,200,32),cfg.dateFormat,L"Same as Windows"); r=row(L"Time style",L"HH:mm gives 19:05"); field("tf",RC(r.right-212,r.top+10,200,32),cfg.timeFormat,L"Automatic");
}
static void pgBehave(){
  heading(L"Start menu"); toggle(L"Use the Barsmith Start menu",cfg.ownStart,L"Off uses the Windows one"); toggle(L"Open it with the Windows key too",cfg.winKey); heading(L"Privacy"); toggle(L"Keep track of screen time",cfg.screentime,L"Saved on this laptop only"); toggle(L"Keep recent copies on the shelf",cfg.shelf,L"In memory only, emptied when Barsmith closes"); int fh=cfg.fahrenheit; toggle(L"Weather in Fahrenheit",cfg.fahrenheit); if(fh!=cfg.fahrenheit)weather::refresh();
  heading(L"Weather"); { static wstring q; static wstring asked; RectF r=row(L"Your town",cfg.town.empty()?L"Type it, then pick from the list":(L"Now showing "+cfg.town).c_str()); field("town",RC(r.right-272,r.top+10,260,32),q,L"Type your town"); if(q!=asked){ asked=q; weather::search(q); SetTimer(w,2,300,0); } if(q.size()>1&&flt.empty()) for(auto&p:weather::places()) if(rowBtn(p.name.c_str(),p.where.c_str(),L"Choose",true)){ weather::choose(p); q=asked=L""; edId=""; changed=true; break; } }
  heading(L"Hiding"); toggle(L"Hide the bar when the mouse is not on it",cfg.autohide); slider("hd",L"Wait before hiding",cfg.hideDelay,0,5000,L" ms"); toggle(L"Hide during full-screen games and videos",cfg.hideFullscreen); toggle(L"Stop windows from covering the bar",cfg.reserve,L"Only when the bar does not hide itself");
  heading(L"Movement"); toggle(L"Smooth animations",cfg.animate); slider("as",L"Animation speed",cfg.animSpeed,25,400,L"%");
}
static bool copyText(const wstring& t){ bool ok=false; if(!OpenClipboard(w))return false; EmptyClipboard(); if(HGLOBAL g=GlobalAlloc(GMEM_MOVEABLE,(t.size()+1)*2)){ memcpy(GlobalLock(g),t.c_str(),(t.size()+1)*2); GlobalUnlock(g); ok=SetClipboardData(CF_UNICODETEXT,g)!=0; if(!ok)GlobalFree(g); } CloseClipboard(); return ok; }
// For whoever makes Barsmith: the key that approves updates lives on this laptop only.
static void approving(){
  static bool open=false; static int copied=0; static wstring done; static bool failed=false; bool have=signing::haveKey(); if(rowBtn(L"Approve updates",have?L"This laptop holds the approval key":L"Only for whoever makes Barsmith",open?L"Hide":L"Show")){ open=!open; copied=0; failed=false; settingsInvalidate(); } if(!open)return;
  if(!have){ if(rowBtn(L"   Create the approval key",failed?L"   Windows could not create it":L"   Once, on your own laptop. The secret part never leaves it",L"Create",true)){ failed=!signing::makeKey(); settingsInvalidate(); } return; }
  if(rowBtn(L"   Public key",copied==1?L"   Copied. This half is safe to share":L"   Safe to share. It goes into Barsmith once",L"Copy")){ copied=copyText(signing::publicKey())?1:0; settingsInvalidate(); }
  auto p=update::pending(); typedef update::Pending Q; if(rowBtn(L"   Newest version on GitHub",p.st==Q::LOOKING?L"   Looking...":p.st==Q::FAILED?L"   Could not reach it. Try again in a minute":p.st==Q::DONE?(L"   Version "+p.ver+L" is already approved").c_str():p.st==Q::READY?(L"   Version "+p.ver+L" is waiting for you").c_str():L"   Look before you approve",L"Look")){ update::lookPending(); done=L""; } if(p.st!=Q::READY)return;
  RectF r=row(L"   Its code",L"   Approve only if you were given exactly this code"); gfx::text(p.code,RC(r.right-334,r.top,320,RW),17,TX,gfx::R,700);
  if(rowBtn((L"   Approve version "+p.ver).c_str(),done==p.ver?L"   Approval copied. Paste it where you make Barsmith":L"   Copies the approval, ready to paste",done==p.ver?L"Copy again":L"Approve",true)){ string s=signing::sign(p.ver,p.sha); if(!s.empty()&&copyText(widen("APPROVE "+narrow(p.ver)+" "+s)))done=p.ver; else MessageBoxW(w,L"The approval could not be made or copied.",APP_NAME,MB_ICONWARNING); settingsInvalidate(); }
}
static void pgSystem(){
  heading(L"Barsmith"); static int su=-1; if(su<0)su=startupGet(); int o=su; toggle(L"Start when I sign in to Windows",su); if(o!=su)startupSet(su);
  if(rowBtn(L"Reset everything",confirmReset?L"Click again to confirm. Pinned apps are kept.":L"Back to how it was on day one",confirmReset?L"Confirm":L"Reset",confirmReset,0xFFC42B1C)){ if(confirmReset){ auto was=cfg; cfgDefaults(cfg); cfgKeepMine(was); changed=true; confirmReset=false; } else confirmReset=true; settingsInvalidate(); }
  heading(L"Updates"); toggle(L"Update by itself",cfg.autoUpdate,L"Checks every 10 minutes. Turn it off on a work computer"); RectF r=row(L"GitHub link"); field("repo",RC(r.right-392,r.top+10,380,32),cfg.repo,UPDATE_REPO); { wstring st=update::status(); if(st.empty())st=wstring(L"You are on version ")+APP_VER; if(rowBtn(L"Update now",st.c_str(),update::busy()?L"Working...":L"Update",!update::busy())&&!update::busy()) update::run(); }
  if(flt.empty()){ static bool open=false; static wstring sure; if(rowBtn(L"Go back to an earlier version",L"Every version since 0.1.3 is on your GitHub. Your settings are kept too.",open?L"Hide":L"Show")){ open=!open; sure=L""; if(open)update::loadOld(); settingsInvalidate(); }
    if(open){ auto v=update::old(); if(v.empty()){ gfx::text(L"Getting the list...",RC(X+16,Y,CW,30),12.5f,DIM); Y+=36; } for(auto&o:v){ bool here=o.ver==APP_VER; if(here){ RectF q=row((L"   Version "+o.ver).c_str(),(L"   "+o.date).c_str()); gfx::text(L"You are here",RC(q.right-160,q.top,146,RW),12.5f,ac(),gfx::R,600); } else if(rowBtn((L"   Version "+o.ver).c_str(),sure==o.ver?L"   Barsmith restarts, and stops updating itself until you update again":(L"   "+o.date).c_str(),sure==o.ver?L"Confirm":L"Use this",sure==o.ver)){ if(sure==o.ver){ sure=L""; update::goBack(o.ver); } else sure=o.ver; settingsInvalidate(); } } } }
  if(flt.empty())approving();
  heading(L"Windows taskbar"); if(rowBtn(L"Exit Barsmith",L"Brings the normal taskbar straight back",L"Exit"))PostMessageW(gBar,WM_CLOSE,0,0); r=row(L"Emergency exit",L"Works from anywhere, even if the bar is off screen"); gfx::text(L"Ctrl + Alt + Shift + B",RC(r.right-200,r.top,186,RW),12.5f,TX,gfx::R,600);
}
// ---- undo ----
static vector<string> hist; static size_t hpos=0;
static void remember(){ string t=cfgText(false); if(!hist.empty()&&hist[hpos]==t)return; hist.resize(hist.empty()?0:hpos+1); hist.push_back(t); if(hist.size()>80)hist.erase(hist.begin()); hpos=hist.size()-1; }
static void travel(int d){ remember(); if((d<0&&!hpos)||(d>0&&hpos+1>=hist.size()))return; hpos+=d; auto pins=cfg.pins; auto names=cfg.names; auto repo=cfg.repo; cfgParse(hist[hpos]); cfg.pins=pins; cfg.names=names; cfg.repo=repo; edId="";openCol=""; barApply(); cfgSaveSoon(); settingsInvalidate(); }
static void frame(){
  RECT rc; GetClientRect(w,&rc); if(rc.right<10)return; S=GetDpiForWindow(w)/96.f; if(!cv.begin(rc.right,rc.bottom,S))return; if(hist.empty())remember(); float W=rc.right/S,H=rc.bottom/S; gfx::clear(BG); view=RC(0,0,W,H); const float SB=206,TOP=66;
  gfx::text(APP_NAME,RC(24,18,150,32),19,TX,gfx::L,700); const wchar_t* pg[]={L"Themes",L"Widgets",L"Bar",L"Buttons and apps",L"Items",L"Pop-up windows",L"Text and clock",L"Behaviour",L"System"};
  for(int i=0;i<9;i++){ RectF r=RC(12,TOP+i*42,SB-20,38); bool on=i==page&&flt.empty(); if(on)gfx::fill(r,11,ac()); else if(inView(r))gfx::fill(r,11,CARD); gfx::text(pg[i],RC(28,r.top,SB-44,38),13,on?onAc():TX,gfx::L,on?700:400); if(press(r)){ page=i;scroll=0;openCol="";edId="";flt=L"";confirmReset=false;clicked=false; settingsInvalidate(); } }
  edSeen=false; CW=std::min(760.f,W-SB-44); X=SB+std::max(14.f,(W-SB-CW)/2-6); field("find",RC(X,16,CW-188,36),flt,L"Search every setting"); if(edId!="find"&&!flt.empty()&&button(RC(X+CW-222,20,30,28),L"\u00d7"))flt=L"";
  if(button(RC(X+CW-180,16,86,36),L"Undo")){ clicked=false; act="undo"; } if(button(RC(X+CW-86,16,86,36),L"Redo")){ clicked=false; act="redo"; } string nav=act=="undo"||act=="redo"?act:""; if(!nav.empty())act="";
  view=RC(SB,TOP,W-SB,H-TOP); Y=TOP-6-scroll; gfx::clip(view); void(*p[])()={pgThemes,pgWidgets,pgBar,pgButtons,pgItems,pgPop,pgText,pgBehave,pgSystem}; if(flt.empty())p[page](); else { Y+=10; float y0=Y; for(auto f:p)f(); if(Y==y0)gfx::text(L"Nothing matches that",RC(X,Y,CW,40),14,DIM,gfx::C); } contentH=Y+scroll+24;
  if(contentH>H){ float vh=H-TOP,th=std::max(34.f,vh*vh/(contentH-TOP)),ty=TOP+scroll/(contentH-H)*(vh-th); gfx::fill(RC(W-9,ty+2,5,th-4),2.5f,0xFF4A4E56); } gfx::unclip(); cv.end();
  if(!edSeen&&IsWindowVisible(ed)){ edId=""; ShowWindow(ed,SW_HIDE); SetFocus(w); } if(scroll>std::max(0.f,contentH-H)){ scroll=std::max(0.f,contentH-H); InvalidateRect(w,0,0); }
  clicked=false; if(!nav.empty()){ changed=false; travel(nav=="undo"?-1:1); return; } if(changed){ changed=false; barApply(); popRedraw(); cfgSaveSoon(); SetTimer(w,1,450,0); InvalidateRect(w,0,0); }
}
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM a,LPARAM l){
  switch(m){
  case WM_ERASEBKGND:return 1;
  case WM_PAINT:{ PAINTSTRUCT ps; HDC d=BeginPaint(h,&ps); static bool in; if(!in){ in=true; frame(); in=false; } BitBlt(d,0,0,cv.w,cv.h,cv.dc,0,0,SRCCOPY); EndPaint(h,&ps); return 0; }
  case WM_MOUSEMOVE: mx=GET_X_LPARAM(l)/S;my=GET_Y_LPARAM(l)/S; if(down&&act.empty()&&mx>cv.w/S-16)act="sb"; if(act=="sb"){ float H=cv.h/S; scroll=std::max(0.f,std::min(contentH-H,my/H*(contentH-H))); } InvalidateRect(h,0,0); { TRACKMOUSEEVENT t={sizeof t,TME_LEAVE,h,0}; TrackMouseEvent(&t);} return 0;
  case WM_MOUSELEAVE: if(!down){ mx=my=-1; InvalidateRect(h,0,0);} return 0;
  case WM_LBUTTONDOWN: SetFocus(h); if(!edId.empty()){ edId=""; } popClose(); SetCapture(h); down=clicked=true; act=""; mx=GET_X_LPARAM(l)/S;my=GET_Y_LPARAM(l)/S; frame(); InvalidateRect(h,0,0); return 0;
  case WM_LBUTTONUP: down=false; act=""; if(GetCapture()==h)ReleaseCapture(); InvalidateRect(h,0,0); return 0;
  case WM_CAPTURECHANGED: down=false; act=""; return 0;
  case WM_MOUSEWHEEL: scroll-=GET_WHEEL_DELTA_WPARAM(a)*.6f; scroll=std::max(0.f,std::min(std::max(0.f,contentH-cv.h/S),scroll)); InvalidateRect(h,0,0); return 0;
  case WM_COMMAND: if(HIWORD(a)==EN_CHANGE)InvalidateRect(h,0,0); return 0;
  case WM_CTLCOLOREDIT: SetTextColor((HDC)a,RGB(241,242,244)); SetBkColor((HDC)a,RGB(14,15,17)); return (LRESULT)edBr;
  case WM_SIZE: scroll=std::max(0.f,std::min(std::max(0.f,contentH-HIWORD(l)/S),scroll)); InvalidateRect(h,0,0); return 0;
  case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize={(LONG)(820*S),(LONG)(460*S)}; return 0;
  case WM_DPICHANGED:{ RECT* r=(RECT*)l; SetWindowPos(h,0,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE); return 0; }
  case WM_TIMER: if(a==2){ static int n; InvalidateRect(h,0,0); if(++n>20){ n=0; KillTimer(h,2); } return 0; } KillTimer(h,1); if(down)SetTimer(h,1,450,0); else remember(); return 0;
  case WM_KEYDOWN: if(GetKeyState(VK_CONTROL)<0){ if(a=='Z')travel(-1); if(a=='Y')travel(1); } return 0;
  case WM_CLOSE: ShowWindow(h,SW_HIDE); barKick(); cfgSave(cfgPath()); return 0;
  }
  return DefWindowProcW(h,m,a,l);
}
void openSettings(int p,const string& item){
  if(!item.empty()){ openItem=item; jump=true; scroll=0; flt=L""; edId=""; openCol=""; }
  if(!w){ WNDCLASSW c={}; c.lpfnWndProc=proc; c.hInstance=gInst; c.hCursor=LoadCursor(0,IDC_ARROW); c.hIcon=LoadIconW(gInst,MAKEINTRESOURCEW(1)); c.lpszClassName=L"BarsmithSettings"; RegisterClassW(&c); S=GetDpiForSystem()/96.f; RECT wa; SystemParametersInfoW(SPI_GETWORKAREA,0,&wa,0); { MONITORINFO mi={sizeof mi}; GetMonitorInfoW(MonitorFromWindow(gBar,MONITOR_DEFAULTTOPRIMARY),&mi); int bh=(int)((cfg.height+cfg.marginY)*S)+4; if(cfg.edge)wa.top=std::max(wa.top,mi.rcMonitor.top+bh); else wa.bottom=std::min(wa.bottom,mi.rcMonitor.bottom-bh); } int W=std::min((int)(1040*S),(int)(wa.right-wa.left)-20),H=std::min((int)(740*S),(int)(wa.bottom-wa.top)-20);
    w=CreateWindowExW(0,L"BarsmithSettings",L"Barsmith settings",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,wa.left+(wa.right-wa.left-W)/2,wa.top+(wa.bottom-wa.top-H)/2,W,H,0,0,gInst,0); BOOL dk=TRUE; DwmSetWindowAttribute(w,(DWMWINDOWATTRIBUTE)20,&dk,sizeof dk);
    edBr=CreateSolidBrush(RGB(14,15,17)); ed=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|ES_AUTOHSCROLL,0,0,10,10,w,(HMENU)1,gInst,0); edFont=CreateFontW(-(int)(13*S),0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI"); SendMessageW(ed,WM_SETFONT,(WPARAM)edFont,0); }
  if(p)page=p; barInvalidate(); ShowWindow(w,IsIconic(w)?SW_RESTORE:SW_SHOW); SetForegroundWindow(w); InvalidateRect(w,0,0);
}
