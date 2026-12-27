// The settings window. Every control writes straight into cfg and the bar updates live.
#include "app.h"
#include <commdlg.h>
static HWND w,ed; static Canvas cv; static float S=1; static int page=0; static float scroll=0,contentH=0; static float mx=-1,my=-1; static bool down=false,clicked=false; static string act,openCol,edId; static bool edSeen; static HFONT edFont; static HBRUSH edBr; static bool changed; static RectF view; static wstring edInit; static bool confirmReset=false; static float hsvH=0;
static const Col BG=0xFF17181B,SIDE=0xFF101113,CARD=0xFF212327,LINE=0xFF33363C,TX=0xFFF1F2F4,DIM=0xFF9BA1AB,HOV=0xFF2C2F35;
static Col ac(){ return cfg.accent|0xFF000000; }
static Col onAc(){ Col c=ac(); return ((c>>16&255)*3+(c>>8&255)*6+(c&255))>1500?0xFF111111:0xFFFFFFFF; }
bool settingsOpen(){ return w&&IsWindowVisible(w)&&!IsIconic(w); }
void settingsInvalidate(){ if(w&&IsWindowVisible(w)) InvalidateRect(w,0,0); }
static bool hovr(RectF r){ return inR(r,mx,my)&&(r.top<view.top?true:true); }
static bool inView(RectF r){ return inR(r,mx,my)&&my>=view.top&&my<view.bottom; }
static bool press(RectF r){ return clicked&&inView(r); }
static float X,Y,CW;     // current row cursor
static const float RW=48;
static void heading(const wchar_t* t,const wchar_t* d=0){ Y+=10; gfx::text(t,RC(X,Y,CW,24),15,TX,gfx::L,600); Y+=26; if(d){ gfx::text(d,RC(X,Y,CW,20),12,DIM); Y+=24; } Y+=2; }
static RectF row(const wchar_t* t,const wchar_t* d=0){ RectF r=RC(X,Y,CW,RW); gfx::fill(r,7,CARD); if(d){ gfx::text(t,RC(X+14,Y+6,CW*.55f,19),13,TX); gfx::text(d,RC(X+14,Y+24,CW*.55f,17),11,DIM); } else gfx::text(t,RC(X+14,Y,CW*.5f,RW),13,TX); Y+=RW+4; return r; }
static void toggle(const wchar_t* t,int& v,const wchar_t* d=0){ RectF r=row(t,d); RectF k=RC(r.right-54,r.top+14,40,20); gfx::fill(k,10,v?ac():0xFF3A3D44); gfx::circle(v?k.right-10:k.left+10,k.top+10,6.5f,v?onAc():0xFFC9CDD4,true); if(press(r)){ v=!v; changed=true; } }
static bool button(RectF b,const wstring& t,bool primary=false,Col c=0){ bool h=inView(b); gfx::fill(b,6,primary?(c?c:ac()):h?0xFF3D4148:0xFF33363D); gfx::text(t,b,12.5f,primary&&!c?onAc():TX,gfx::C,500); return press(b); }
static void slider(const char* id,const wchar_t* t,int& v,int lo,int hi,const wchar_t* unit=L" px",const wchar_t* d=0){
  RectF r=row(t,d); float tw=190; RectF k=RC(r.right-tw-70,r.top,tw,RW); float cy=r.top+RW/2; float f=(float)(std::max(lo,std::min(hi,v))-lo)/(hi-lo);
  if(clicked&&inView(RC(k.left-8,k.top,tw+16,RW)))act=id; if(act==id){ float q=std::max(0.f,std::min(1.f,(mx-k.left)/tw)); int n=lo+(int)roundf(q*(hi-lo)); if(n!=v){ v=n; changed=true; } f=(float)(v-lo)/(hi-lo); }
  gfx::fill(RC(k.left,cy-2,tw,4),2,0xFF44484F); gfx::fill(RC(k.left,cy-2,tw*f,4),2,ac()); gfx::circle(k.left+tw*f,cy,act==id?8:7,0xFFFFFFFF,true); gfx::text(std::to_wstring(v)+unit,RC(r.right-62,r.top,50,RW),12,DIM,gfx::R);
}
static void choice(const wchar_t* t,int& v,vector<const wchar_t*> o,const wchar_t* d=0,float bw=78){ RectF r=row(t,d); float tw=bw*o.size(); float x=r.right-12-tw; gfx::fill(RC(x,r.top+9,tw,30),6,0xFF16171A); for(size_t i=0;i<o.size();i++){ RectF b=RC(x+i*bw+2,r.top+11,bw-4,26); if((int)i==v)gfx::fill(b,5,ac()); else if(inView(b))gfx::fill(b,5,HOV); gfx::text(o[i],b,12,(int)i==v?onAc():TX,gfx::C); if(press(b)&&v!=(int)i){ v=i; changed=true; } } }
static void field(const char* id,RectF b,wstring& v,const wchar_t* hint){
  gfx::fill(b,5,0xFF16171A); gfx::stroke(b,5,edId==id?ac():LINE,1); bool vis=b.top>=view.top&&b.bottom<=view.bottom;
  if(edId==id&&vis){ edSeen=true; int n=GetWindowTextLengthW(ed); wstring s(n+1,0); GetWindowTextW(ed,&s[0],n+1); s.resize(n); if(s!=v){ v=s; changed=true; } MoveWindow(ed,(int)((b.left+8)*S),(int)((b.top+6)*S),(int)((b.right-b.left-16)*S),(int)((b.bottom-b.top-10)*S),TRUE); }
  else gfx::text(v.empty()?hint:v,RectF{b.left+8,b.top,b.right-8,b.bottom},12.5f,v.empty()?DIM:TX);
  if(press(b)&&edId!=id){ edId=id; edSeen=true; SetWindowTextW(ed,v.c_str()); MoveWindow(ed,(int)((b.left+8)*S),(int)((b.top+6)*S),(int)((b.right-b.left-16)*S),(int)((b.bottom-b.top-10)*S),TRUE); ShowWindow(ed,SW_SHOW); SetFocus(ed); SendMessageW(ed,EM_SETSEL,0,-1); }
}
static void toHSV(Col c,float& h,float& s,float& v){ float r=(c>>16&255)/255.f,g=(c>>8&255)/255.f,b=(c&255)/255.f,M=std::max({r,g,b}),m=std::min({r,g,b}),d=M-m; v=M; s=M?d/M:0; if(!d)return; if(M==r)h=fmodf((g-b)/d+6,6); else if(M==g)h=(b-r)/d+2; else h=(r-g)/d+4; h/=6; }
static Col fromHSV(float h,float s,float v){ float x=h*6; int i=(int)x%6; float f=x-floorf(x),p=v*(1-s),q=v*(1-s*f),t=v*(1-s*(1-f)),r,g,b; switch(i){case 0:r=v;g=t;b=p;break;case 1:r=q;g=v;b=p;break;case 2:r=p;g=v;b=t;break;case 3:r=p;g=q;b=v;break;case 4:r=t;g=p;b=v;break;default:r=v;g=p;b=q;} return ((Col)(r*255+.5f)<<16)|((Col)(g*255+.5f)<<8)|(Col)(b*255+.5f); }
static wstring hexs; static Col hexOf=1;
static void colour(const char* id,const wchar_t* t,Col& c,const wchar_t* d=0){
  RectF r=row(t,d); RectF sw=RC(r.right-62,r.top+11,48,26); for(int i=0;i<6;i++) gfx::fill(RC(sw.left+i*8,sw.top+(i&1)*13,8,13),0,0xFF777777); gfx::fill(sw,0,0xAA2A2C30); gfx::fill(sw,0,c); gfx::stroke(sw,0,0xFF6A6F78,1);
  wchar_t b[16]; swprintf(b,16,L"#%06X",c&0xFFFFFF); gfx::text(wstring(b)+L"  "+std::to_wstring((int)roundf((c>>24)/2.55f))+L"%",RC(r.right-210,r.top,136,RW),12,DIM,gfx::R);
  bool open=openCol==id; if(press(r)){ openCol=open?"":id; float s,v; hsvH=0; toHSV(c,hsvH,s,v); hexOf=c+1; edId=""; settingsInvalidate(); return; } if(!open)return;
  Y-=4; RectF p=RC(X,Y,CW,176); gfx::fill(p,7,0xFF1C1E22); float h=hsvH,s=0,v=0; toHSV(c,h,s,v); if(s<.01f||v<.01f)h=hsvH; else if(fabsf(h-hsvH)>.01f&&!(h<.01f&&hsvH>.99f))hsvH=h; h=hsvH; Col A=c&0xFF000000;
  RectF q=RC(X+14,Y+14,230,148); Col pure=0xFF000000|fromHSV(h,1,1); gfx::gradient(q,0,0xFFFFFFFF,pure,true); gfx::gradient(q,0,0x00000000,0xFF000000,false);
  string a=id; if(clicked){ if(inView(q))act=a+"q"; } float rx=q.right+22,rw=p.right-14-rx; RectF hu=RC(rx,Y+34,rw,14),al=RC(rx,Y+82,rw,14); if(clicked&&inView(RC(rx-6,hu.top-6,rw+12,26)))act=a+"h"; if(clicked&&inView(RC(rx-6,al.top-6,rw+12,26)))act=a+"a";
  auto cl=[](float f){return std::max(0.f,std::min(1.f,f));};
  if(act==a+"q"){ float ns=cl((mx-q.left)/230),nv=1-cl((my-q.top)/148); Col n=A|fromHSV(h,ns,nv); if(n!=c){ c=n; changed=true; } s=ns;v=nv; } if(act==a+"h"){ hsvH=std::min(.999f,cl((mx-rx)/rw)); Col n=A|fromHSV(hsvH,s,v); if(n!=c){ c=n; } changed=true; h=hsvH; } if(act==a+"a"){ Col n=((Col)roundf(cl((mx-rx)/rw)*255)<<24)|(c&0xFFFFFF); if(n!=c){ c=n; changed=true; } }
  float qx=q.left+s*230,qy=q.top+(1-v)*148; gfx::circle(qx,qy,7,0xFF000000,false,1); gfx::circle(qx,qy,6,0xFFFFFFFF,false,2);
  gfx::text(L"Hue",RC(rx,Y+12,80,18),11.5f,DIM); gfx::hue(hu); gfx::circle(rx+h*rw,hu.top+7,8,0xFFFFFFFF,true); gfx::circle(rx+h*rw,hu.top+7,5.5f,0xFF000000|fromHSV(h,1,1),true);
  gfx::text(L"Opacity",RC(rx,Y+60,80,18),11.5f,DIM); gfx::fill(al,6,0xFF3A3D44); gfx::gradient(al,6,c&0xFFFFFF,c|0xFF000000,true); float ax=rx+(c>>24)/255.f*rw; gfx::circle(ax,al.top+7,8,0xFFFFFFFF,true); gfx::circle(ax,al.top+7,5.5f,c|0xFF000000,true);
  gfx::text(L"Hex",RC(rx,Y+122,34,30),11.5f,DIM); if(hexOf!=c&&edId!=a+"x"){ swprintf(b,16,L"#%06X",c&0xFFFFFF); hexs=b; hexOf=c; } wstring before=hexs; field((a+"x").c_str(),RC(rx+36,Y+122,110,30),hexs,L"#RRGGBB"); if(hexs!=before){ wstring z=hexs; if(!z.empty()&&z[0]==L'#')z=z.substr(1); if(z.size()==6&&z.find_first_not_of(L"0123456789abcdefABCDEF")==wstring::npos){ c=(c&0xFF000000)|wcstoul(z.c_str(),0,16); hexOf=c; changed=true; } }
  Y+=182;
}
static void pgLook(){
  heading(L"Themes",L"A starting point. Everything a theme sets can be changed afterwards.");
  float g=10,tw=(CW-g*3)/4; Config keep=cfg; for(size_t i=0;i<kThemes.size();i++){ RectF r=RC(X+(i%4)*(tw+g),Y+(i/4)*88,tw,80); applyTheme(i); Config t=cfg; cfg=keep; gfx::fill(r,8,inView(r)?HOV:CARD); RectF s=RC(r.left+8,r.top+8,tw-16,40); gfx::gradient(s,5,0xFF4B6A8F,0xFF8A6F9B,true); float bh=t.height*.3f,bw=t.fit?(tw-16)*.62f:tw-16-(t.marginX?8:0); RectF b=RC(s.left+(tw-16-bw)/2,s.bottom-bh-(t.marginY?3:0),bw,bh); if(t.gradient)gfx::gradient(b,t.radius*.35f,t.bg,t.bg2,false); else gfx::fill(b,t.radius*.35f,t.bg); if(t.borderW)gfx::stroke(b,t.radius*.35f,t.border,1); for(int k=0;k<4;k++) gfx::fill(RC((b.left+b.right)/2-22+k*12,(b.top+b.bottom)/2-3.5f,7,7),2,k?alpha(t.fg,.75f):t.accent); gfx::text(kThemes[i],RC(r.left,r.top+52,tw,24),12,TX,gfx::C); if(press(r)){ applyTheme(i); keep=cfg; changed=true; openCol=""; } }
  Y+=182; heading(L"Colours",L"Click a colour to change it. Opacity is in the same panel.");
  colour("bg",L"Bar background",cfg.bg); toggle(L"Fade into a second colour",cfg.gradient); if(cfg.gradient)colour("bg2",L"Second colour",cfg.bg2);
  colour("fg",L"Text and icons",cfg.fg); colour("accent",L"Accent",cfg.accent,L"Start button, active app marker"); colour("active",L"Active app highlight",cfg.active); colour("hover",L"Mouse-over highlight",cfg.hover); colour("idle",L"Running app marker",cfg.idle); colour("border",L"Border",cfg.border); slider("bw",L"Border thickness",cfg.borderW,0,6);
  heading(L"Text"); RectF r=row(L"Font",cfg.font.c_str()); if(button(RC(r.right-112,r.top+9,100,30),L"Choose...")){ LOGFONTW lf={}; lstrcpynW(lf.lfFaceName,cfg.font.c_str(),LF_FACESIZE); lf.lfHeight=-16; CHOOSEFONTW cf={sizeof cf}; cf.hwndOwner=w; cf.lpLogFont=&lf; cf.Flags=CF_SCREENFONTS|CF_INITTOLOGFONTSTRUCT|CF_NOVERTFONTS|CF_NOSCRIPTSEL; clicked=false; if(ChooseFontW(&cf)){ cfg.font=lf.lfFaceName; changed=true; } }
  slider("fs",L"Text size",cfg.fontSize,8,28); toggle(L"Bold text",cfg.bold);
}
static void pgSize(){
  heading(L"Position"); choice(L"Screen edge",cfg.edge,{L"Bottom",L"Top"}); choice(L"Width",cfg.fit,{L"Full width",L"Fit content"},L"Fit content makes a compact dock",96);
  slider("mx",L"Gap at the sides",cfg.marginX,0,400); slider("my",L"Gap from the edge",cfg.marginY,0,60,L" px",L"Lifts the bar so it floats"); 
  heading(L"Size"); slider("h",L"Bar height",cfg.height,24,120); slider("rad",L"Corner rounding",cfg.radius,0,60); slider("pad",L"Padding at the ends",cfg.pad,0,40);
  heading(L"Buttons"); slider("ic",L"Icon size",cfg.iconSize,12,96); slider("bwid",L"Button width",cfg.btnWidth,20,140); slider("gap",L"Space between buttons",cfg.gap,0,30); slider("br",L"Button corner rounding",cfg.btnRadius,0,40);
  heading(L"Behaviour"); toggle(L"Hide the bar when the mouse is not on it",cfg.autohide); toggle(L"Stop windows from covering the bar",cfg.reserve); toggle(L"Hide during full-screen games and videos",cfg.hideFullscreen); toggle(L"Smooth animations",cfg.animate);
}
static void pgWidgets(){
  heading(L"What is on the bar",L"Pick a side for each item, and use the arrows to reorder.");
  const wchar_t* zn[]={L"Left",L"Centre",L"Right",L"Off"}; vector<string> off; for(auto&k:kWidgets){ bool u=false; for(auto&z:cfg.zone)for(auto&s:z)if(s==k.id)u=true; if(!u)off.push_back(k.id); }
  int mvZ=-1,mvI=0,mvTo=0,dir=0; string mvId;
  for(int z=0;z<4;z++){ auto& L=z<3?cfg.zone[z]:off; gfx::text(zn[z],RC(X,Y+2,CW,22),12,DIM,gfx::L,600); Y+=26; if(L.empty()){ gfx::text(L"Nothing here",RC(X+14,Y,CW,24),12,0xFF666C76); Y+=30; }
    for(size_t i=0;i<L.size();i++){ const wchar_t* d=L""; for(auto&k:kWidgets)if(L[i]==k.id)d=k.desc; RectF r=row(widgetName(L[i]),d); float bw=58,x=r.right-12-bw*4; gfx::fill(RC(x,r.top+9,bw*4,30),6,0xFF16171A);
      for(int k=0;k<4;k++){ RectF b=RC(x+k*bw+2,r.top+11,bw-4,26); if(k==z)gfx::fill(b,5,ac()); else if(inView(b))gfx::fill(b,5,HOV); gfx::text(zn[k],b,12,k==z?onAc():TX,gfx::C); if(press(b)&&k!=z){ mvZ=z;mvI=i;mvTo=k;mvId=L[i]; } }
      if(z<3)for(int k=0;k<2;k++){ RectF b=RC(x-64+k*28,r.top+11,26,26); bool en=k?i+1<L.size():i>0; if(en&&inView(b))gfx::fill(b,5,HOV); float cx=b.left+13,cy=b.top+13,s=k?1:-1; gfx::poly({{cx-4.5f,cy-2.2f*s},{cx,cy+2.3f*s},{cx+4.5f,cy-2.2f*s}},en?TX:0xFF50545C,false,1.6f); if(en&&press(b)){ mvZ=z;mvI=i;dir=k?1:-1; } } }
    Y+=6; }
  if(dir){ std::swap(cfg.zone[mvZ][mvI],cfg.zone[mvZ][mvI+dir]); changed=true; } else if(mvZ>=0){ if(mvZ<3)cfg.zone[mvZ].erase(cfg.zone[mvZ].begin()+mvI); if(mvTo<3){ auto&t=cfg.zone[mvTo]; if(!t.empty()&&t.back()=="desktop")t.insert(t.end()-1,mvId); else t.push_back(mvId);} changed=true; }
}
static void pgApps(){
  heading(L"App buttons"); toggle(L"Show names next to icons",cfg.labels); if(cfg.labels)slider("lw",L"Name width",cfg.labelWidth,60,400); toggle(L"Combine windows of the same app",cfg.combine); choice(L"Running marker",cfg.indicator,{L"None",L"Pill",L"Line",L"Dots"},0,62); toggle(L"Show window previews",cfg.previews,L"When the mouse rests on an app");
  heading(L"Pinned apps",L"Right-click an app on the bar to pin or unpin it. Drag to reorder."); RectF r=row(L"Add an app",L"Choose a program or shortcut"); if(button(RC(r.right-112,r.top+9,100,30),L"Browse...")){ clicked=false; wchar_t b[1024]=L""; OPENFILENAMEW o={sizeof o}; o.hwndOwner=w; o.lpstrFilter=L"Programs and shortcuts\0*.exe;*.lnk\0All files\0*.*\0"; o.lpstrFile=b; o.nMaxFile=1024; o.Flags=OFN_NODEREFERENCELINKS|OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR; wchar_t sm[MAX_PATH]; SHGetFolderPathW(0,CSIDL_COMMON_PROGRAMS,0,0,sm); o.lpstrInitialDir=sm; if(GetOpenFileNameW(&o)){ pinFile(b); changed=true; } }
  AppP rm; for(auto&a:apps) if(a->pinned){ RectF q=row((L"        "+a->name).c_str()); if(a->icon)gfx::image(a->icon,RC(q.left+12,q.top+12,24,24)); if(button(RC(q.right-82,q.top+9,70,30),L"Unpin"))rm=a; } if(rm){ rm->pinned=false; savePinsFromApps(); refreshApps(); changed=true; }
  heading(L"Start button"); choice(L"Icon",cfg.startIcon,{L"Tiles",L"Ring",L"Dots",L"Picture"},0,72); if(cfg.startIcon==3){ RectF q=row(L"Picture",cfg.startImage.empty()?L"None chosen":cfg.startImage.c_str()); if(button(RC(q.right-112,q.top+9,100,30),L"Browse...")){ clicked=false; wchar_t b[1024]=L""; OPENFILENAMEW o={sizeof o}; o.hwndOwner=w; o.lpstrFilter=L"Pictures\0*.png;*.jpg;*.jpeg;*.ico;*.bmp;*.gif\0"; o.lpstrFile=b; o.nMaxFile=1024; o.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR; if(GetOpenFileNameW(&o)){ cfg.startImage=b; changed=true; } } }
}
static void pgClock(){
  heading(L"Clock"); toggle(L"24-hour time",cfg.clock24); toggle(L"Show seconds",cfg.seconds); toggle(L"Show the date",cfg.showDate); toggle(L"Show the day of the week",cfg.showDay); RectF r=row(L"Date format",L"d MMM yyyy gives 27 Dec 2026"); field("df",RC(r.right-192,r.top+9,180,30),cfg.dateFormat,L"Same as Windows");
  heading(L"Status icons"); toggle(L"Show battery percentage",cfg.batteryText); toggle(L"Show volume percentage",cfg.volumeText); slider("vs",L"Volume step per scroll",cfg.volumeStep,1,20,L"%");
}
static bool fileDlg(bool save,wstring& out){ wchar_t b[1024]=L"my-taskbar.txt"; if(!save)b[0]=0; OPENFILENAMEW o={sizeof o}; o.hwndOwner=w; o.lpstrFilter=L"Barsmith settings\0*.txt\0"; o.lpstrFile=b; o.nMaxFile=1024; o.lpstrDefExt=L"txt"; o.Flags=OFN_NOCHANGEDIR|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST); bool ok=save?GetSaveFileNameW(&o):GetOpenFileNameW(&o); out=b; return ok; }
static void pgSystem(){
  heading(L"Barsmith"); static int su=-1; if(su<0)su=startupGet(); int o=su; toggle(L"Start when I sign in to Windows",su); if(o!=su)startupSet(su);
  RectF r=row(L"Save this design",L"Writes a file you can keep or share"); if(button(RC(r.right-112,r.top+9,100,30),L"Save...")){ clicked=false; wstring p; if(fileDlg(true,p))cfgSave(p); }
  r=row(L"Load a design",L"Pinned apps stay as they are"); if(button(RC(r.right-112,r.top+9,100,30),L"Load...")){ clicked=false; wstring p; if(fileDlg(false,p)){ auto pins=cfg.pins; auto repo=cfg.repo; if(cfgLoad(p)){ cfg.pins=pins; cfg.repo=repo; changed=true; } else MessageBoxW(w,L"That file is not a Barsmith design.",APP_NAME,MB_ICONINFORMATION); } }
  r=row(L"Reset everything",confirmReset?L"Click again to confirm. Pinned apps are kept.":L"Back to how it was on day one"); if(button(RC(r.right-112,r.top+9,100,30),confirmReset?L"Confirm":L"Reset",confirmReset,0xFFC42B1C)){ if(confirmReset){ auto pins=cfg.pins; auto repo=cfg.repo; cfgDefaults(cfg); cfg.pins=pins; cfg.repo=repo; changed=true; confirmReset=false; } else confirmReset=true; settingsInvalidate(); }
  heading(L"Updates"); toggle(L"Update by itself",cfg.autoUpdate,L"Checks every 10 minutes, installs when the bar is not in use"); r=row(L"GitHub link"); field("repo",RC(r.right-392,r.top+9,380,30),cfg.repo,UPDATE_REPO);
  { static wstring st; st=update::status(); if(st.empty())st=wstring(L"You are on version ")+APP_VER; r=row(L"Update now",st.c_str()); if(button(RC(r.right-112,r.top+9,100,30),update::busy()?L"Working...":L"Update",!update::busy())&&!update::busy()) update::run(); }
  heading(L"Windows taskbar"); r=row(L"Exit Barsmith",L"Brings the normal taskbar straight back"); if(button(RC(r.right-112,r.top+9,100,30),L"Exit")){ PostMessageW(gBar,WM_CLOSE,0,0); } r=row(L"Emergency exit",L"Works from anywhere, even if the bar is off screen"); gfx::text(L"Ctrl + Alt + Shift + B",RC(r.right-190,r.top,176,RW),12.5f,TX,gfx::R,600);
  Y+=8; gfx::text(wstring(L"Version ")+APP_VER,RC(X,Y,CW,20),12,DIM); Y+=24;
}
static void frame(){
  RECT rc; GetClientRect(w,&rc); if(rc.right<10)return; S=GetDpiForWindow(w)/96.f; if(!cv.begin(rc.right,rc.bottom,S))return; float W=rc.right/S,H=rc.bottom/S; gfx::clear(BG); gfx::fill(RC(0,0,190,H),0,SIDE); view=RC(0,0,W,H);
  gfx::text(APP_NAME,RC(22,16,150,30),17,TX,gfx::L,700); const wchar_t* pg[]={L"Look",L"Size and position",L"Widgets",L"Apps and Start",L"Clock and status",L"System"};
  for(int i=0;i<6;i++){ RectF r=RC(10,60+i*40,170,36); if(i==page)gfx::fill(r,7,0xFF26282D); else if(inView(r))gfx::fill(r,7,0xFF1B1D20); if(i==page)gfx::fill(RC(10,r.top+10,3,16),1.5f,ac()); gfx::text(pg[i],RC(26,r.top,150,36),13,i==page?TX:DIM,gfx::L,i==page?600:400); if(press(r)){ page=i;scroll=0;openCol="";edId="";confirmReset=false;clicked=false; settingsInvalidate(); } }
  view=RC(190,0,W-190,H); CW=std::min(720.f,W-190-52); X=190+std::max(24.f,(W-190-CW)/2-4); Y=14-scroll; edSeen=false; gfx::clip(view);
  void(*p[])()={pgLook,pgSize,pgWidgets,pgApps,pgClock,pgSystem}; p[page](); contentH=Y+scroll+20; 
  if(contentH>H){ float th=std::max(30.f,H*H/contentH),ty=scroll/(contentH-H)*(H-th); gfx::fill(RC(W-9,ty+2,5,th-4),2.5f,0xFF4A4E56); } gfx::unclip(); cv.end();
  if(!edSeen&&IsWindowVisible(ed)){ edId=""; ShowWindow(ed,SW_HIDE); SetFocus(w); }
  clicked=false; if(changed){ changed=false; barApply(); cfgSaveSoon(); InvalidateRect(w,0,0); }
}
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM a,LPARAM l){
  switch(m){
  case WM_ERASEBKGND:return 1;
  case WM_PAINT:{ PAINTSTRUCT ps; HDC d=BeginPaint(h,&ps); static bool in; if(!in){ in=true; frame(); in=false; } BitBlt(d,0,0,cv.w,cv.h,cv.dc,0,0,SRCCOPY); EndPaint(h,&ps); return 0; }
  case WM_MOUSEMOVE: mx=GET_X_LPARAM(l)/S;my=GET_Y_LPARAM(l)/S; if(down&&act.empty()&&mx>cv.w/S-16)act="sb"; if(act=="sb"){ float H=cv.h/S; scroll=std::max(0.f,std::min(contentH-H,my/H*(contentH-H))); } InvalidateRect(h,0,0); { TRACKMOUSEEVENT t={sizeof t,TME_LEAVE,h,0}; TrackMouseEvent(&t);} return 0;
  case WM_MOUSELEAVE: if(!down){ mx=my=-1; InvalidateRect(h,0,0);} return 0;
  case WM_LBUTTONDOWN: SetFocus(h); if(!edId.empty()){ edId=""; } SetCapture(h); down=clicked=true; act=""; mx=GET_X_LPARAM(l)/S;my=GET_Y_LPARAM(l)/S; frame(); InvalidateRect(h,0,0); return 0;
  case WM_LBUTTONUP: down=false; act=""; if(GetCapture()==h)ReleaseCapture(); InvalidateRect(h,0,0); return 0;
  case WM_CAPTURECHANGED: down=false; act=""; return 0;
  case WM_MOUSEWHEEL: scroll-=GET_WHEEL_DELTA_WPARAM(a)*.6f; scroll=std::max(0.f,std::min(std::max(0.f,contentH-cv.h/S),scroll)); InvalidateRect(h,0,0); return 0;
  case WM_COMMAND: if(HIWORD(a)==EN_CHANGE)InvalidateRect(h,0,0); return 0;
  case WM_CTLCOLOREDIT: SetTextColor((HDC)a,RGB(241,242,244)); SetBkColor((HDC)a,RGB(22,23,26)); return (LRESULT)edBr;
  case WM_SIZE: scroll=std::max(0.f,std::min(std::max(0.f,contentH-HIWORD(l)/S),scroll)); InvalidateRect(h,0,0); return 0;
  case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize={(LONG)(760*S),(LONG)(420*S)}; return 0;
  case WM_DPICHANGED:{ RECT* r=(RECT*)l; SetWindowPos(h,0,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE); return 0; }
  case WM_CLOSE: ShowWindow(h,SW_HIDE); cfgSave(cfgPath()); return 0;
  }
  return DefWindowProcW(h,m,a,l);
}
void openSettings(int p){
  if(!w){ WNDCLASSW c={}; c.lpfnWndProc=proc; c.hInstance=gInst; c.hCursor=LoadCursor(0,IDC_ARROW); c.hIcon=LoadIconW(gInst,MAKEINTRESOURCEW(1)); c.lpszClassName=L"BarsmithSettings"; RegisterClassW(&c); S=GetDpiForSystem()/96.f; RECT wa; SystemParametersInfoW(SPI_GETWORKAREA,0,&wa,0); { MONITORINFO mi={sizeof mi}; GetMonitorInfoW(MonitorFromWindow(gBar,MONITOR_DEFAULTTOPRIMARY),&mi); int bh=(int)((cfg.height+cfg.marginY)*S)+4; if(cfg.edge)wa.top=std::max(wa.top,mi.rcMonitor.top+bh); else wa.bottom=std::min(wa.bottom,mi.rcMonitor.bottom-bh); } int W=std::min((int)(980*S),(int)(wa.right-wa.left)-20),H=std::min((int)(700*S),(int)(wa.bottom-wa.top)-20);
    w=CreateWindowExW(0,L"BarsmithSettings",L"Barsmith settings",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,wa.left+(wa.right-wa.left-W)/2,wa.top+(wa.bottom-wa.top-H)/2,W,H,0,0,gInst,0); BOOL dk=TRUE; DwmSetWindowAttribute(w,(DWMWINDOWATTRIBUTE)20,&dk,sizeof dk);
    edBr=CreateSolidBrush(RGB(22,23,26)); ed=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|ES_AUTOHSCROLL,0,0,10,10,w,(HMENU)1,gInst,0); edFont=CreateFontW(-(int)(13*S),0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI"); SendMessageW(ed,WM_SETFONT,(WPARAM)edFont,0); }
  if(p)page=p; ShowWindow(w,IsIconic(w)?SW_RESTORE:SW_SHOW); SetForegroundWindow(w); InvalidateRect(w,0,0);
}
