// Menus, tooltips and window previews.
#include "app.h"
enum Kind{ NONE,TIP,MENU,PREV,TRAY };
static vector<int> tv; static DWORD trayClosed=0,closeAt=0; static const float TC=42,TF=26; static const int TCOLS=5;
static void trayList(){ tv.clear(); for(size_t i=0;i<tray::icons.size();i++) if(!tray::icons[i].hidden&&tray::icons[i].msg)tv.push_back(i); }
static HWND w; static Kind kind; static vector<MenuItem> items; static wstring tip; static AppP papp; static vector<HWND> pw; static vector<HTHUMBNAIL> th; static int hot=-1; static bool hotX; static POINT anc; static Canvas cv; static float S=1; static bool armed; static int PW,PH;
static const float CW=208,CHH=150,RH=34;
static bool darkUI(){ Col c=cfg.fg; return (((c>>16)&255)*3+((c>>8)&255)*6+(c&255))>1275; }
static Col bgc(){ Col base=darkUI()?0xFF2B2B2B:0xFFF7F7F7; return cfg.bg>>24>150?mix(0xFF000000|(cfg.bg&0xFFFFFF),darkUI()?0xFFFFFFFF:0xFFFFFFFF,darkUI()?.07f:.45f):base; }
static void paint(){
  if(!cv.begin(PW,PH,S))return; float W=PW/S,H=PH/S; gfx::clear(bgc()); Col fg=cfg.fg|0xFF000000,hv=alpha(fg,.10f);
  if(kind==TIP) gfx::text(tip,RC(0,0,W,H),12,fg,gfx::C);
  if(kind==MENU){ float y=5; for(size_t i=0;i<items.size();i++){ if(items[i].sep){ gfx::fill(RC(10,y+4,W-20,1),0,alpha(fg,.15f)); y+=9; continue; } if((int)i==hot)gfx::fill(RC(5,y,W-10,RH),5,hv); gfx::text(items[i].text,RC(16,y,W-32,RH),13,fg); y+=RH; } }
  if(kind==TRAY){ trayList(); if(tv.empty()) gfx::text(L"No hidden icons",RC(0,0,W,H),12.5f,alpha(fg,.7f),gfx::C); RECT wr; GetWindowRect(w,&wr);
    for(size_t k=0;k<tv.size();k++){ auto&t=tray::icons[tv[k]]; RectF r=RC(6+(k%TCOLS)*TC,6+(k/TCOLS)*TC,TC,TC); t.rect=RECT{(LONG)(wr.left+r.left*S),(LONG)(wr.top+r.top*S),(LONG)(wr.left+r.right*S),(LONG)(wr.top+r.bottom*S)}; if((int)k==hot)gfx::fill(RC(r.left+2,r.top+2,TC-4,TC-4),6,hv); RectF q=RC(r.left+(TC-18)/2,r.top+(TC-18)/2,18,18); if(t.pix)gfx::image(t.pix,q); else gfx::text(t.tip.substr(0,1),q,12,fg,gfx::C,600); }
    if(!tv.empty()){ gfx::fill(RC(10,H-TF-2,W-20,1),0,alpha(fg,.12f)); if(hot>=0&&hot<(int)tv.size())gfx::text(tray::icons[tv[hot]].tip,RC(12,H-TF,W-24,TF-2),11.5f,alpha(fg,.85f)); } }
  if(kind==PREV) for(size_t i=0;i<pw.size();i++){ RectF r=RC(6+i*CW,6,CW-4,CHH); if((int)i==hot)gfx::fill(r,7,hv); gfx::text(winTitle(pw[i]),RC(r.left+10,r.top+4,CW-44,24),12,fg);
    RectF x=RC(r.right-28,r.top+4,24,24); if((int)i==hot){ if(hotX)gfx::fill(x,5,0xFFC42B1C); Col xc=hotX?0xFFFFFFFF:fg; gfx::line(x.left+8,x.top+8,x.right-8,x.bottom-8,xc,1.3f); gfx::line(x.right-8,x.top+8,x.left+8,x.bottom-8,xc,1.3f); }
    if(!th[i]&&papp->icon) gfx::image(papp->icon,RC(r.left+CW/2-26,r.top+58,48,48)); }
  gfx::stroke(RC(0,0,W,H),winBuild()>=22000?8:0,alpha(fg,.16f),1); cv.end();
}
static int hit(POINT p,bool& x){ x=false; float px=p.x/S,py=p.y/S; if(kind==MENU){ float y=5; for(size_t i=0;i<items.size();i++){ if(items[i].sep){y+=9;continue;} if(py>=y&&py<y+RH)return i; y+=RH; } } if(kind==TRAY){ int c=(int)floorf((px-6)/TC),r=(int)floorf((py-6)/TC); int i=r*TCOLS+c; return c>=0&&c<TCOLS&&r>=0&&i<(int)tv.size()?i:-1; } if(kind==PREV){ int i=(int)floorf((px-6)/CW); if(px>=6&&i<(int)pw.size()){ x=px>6+i*CW+CW-32&&py<34; return i; } } return -1; }
static void clearThumbs(){ for(auto t:th) if(t)DwmUnregisterThumbnail(t); th.clear(); }
void popClose(){ if(kind==NONE)return; KillTimer(w,1); clearThumbs(); if(kind==TRAY)trayClosed=GetTickCount()|1; closeAt=0; kind=NONE; ShowWindow(w,SW_HIDE); items.clear(); papp=0; pw.clear(); hot=-1; barInvalidate(); }
bool popOpen(){ return kind!=NONE; } bool popIsMenu(){ return kind==MENU||kind==TRAY; } App* popApp(){ return kind==PREV?papp.get():0; }
bool popContains(POINT p){ RECT r; if(kind==NONE||!GetWindowRect(w,&r))return false; return PtInRect(&r,p); }
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM a,LPARAM l){
  switch(m){
  case WM_MOUSEACTIVATE:return MA_NOACTIVATE; case WM_ERASEBKGND:return 1;
  case WM_PAINT:{ PAINTSTRUCT ps; HDC d=BeginPaint(h,&ps); if(kind){ paint(); BitBlt(d,0,0,cv.w,cv.h,cv.dc,0,0,SRCCOPY);} EndPaint(h,&ps); return 0; }
  case WM_MOUSEMOVE:{ bool x; int i=hit({GET_X_LPARAM(l),GET_Y_LPARAM(l)},x); if(i!=hot||x!=hotX){ hot=i;hotX=x; InvalidateRect(h,0,0);} TRACKMOUSEEVENT t={sizeof t,TME_LEAVE,h,0}; TrackMouseEvent(&t); return 0; }
  case WM_MOUSELEAVE: hot=-1; InvalidateRect(h,0,0); return 0;
  case WM_LBUTTONDBLCLK: case WM_RBUTTONUP: if(kind!=TRAY)return 0; [[fallthrough]];
  case WM_LBUTTONUP: case WM_MBUTTONUP:{ bool x; int i=hit({GET_X_LPARAM(l),GET_Y_LPARAM(l)},x); if(i<0)return 0;
      if(kind==TRAY){ auto ic=tray::icons[tv[i]]; POINT p; GetCursorPos(&p); if(m==WM_LBUTTONUP)closeAt=(GetTickCount()+GetDoubleClickTime())|1; else popClose(); tray::mouse(ic,m,p); return 0; } if(kind==MENU){ auto f=items[i].fn; popClose(); if(f)f(); } else if(kind==PREV){ HWND t=pw[i]; popClose(); if(x||m==WM_MBUTTONUP) PostMessageW(t,WM_SYSCOMMAND,SC_CLOSE,0); else activateWin(t); } return 0; }
  case WM_TIMER:{ if(closeAt&&(int)(GetTickCount()-closeAt)>=0){ popClose(); return 0; } POINT p; GetCursorPos(&p); bool dn=(GetAsyncKeyState(VK_LBUTTON)|GetAsyncKeyState(VK_RBUTTON))&0x8000; if(!dn)armed=true; if((armed&&dn&&!popContains(p))||(GetAsyncKeyState(VK_ESCAPE)&0x8000)) popClose();
      else if(kind==PREV) for(HWND x:pw) if(!IsWindow(x)){ popClose(); break; } return 0; }
  }
  return DefWindowProcW(h,m,a,l);
}
static void show(float W,float H,POINT a){
  if(!w){ WNDCLASSW c={}; c.style=CS_DROPSHADOW|CS_DBLCLKS; c.lpfnWndProc=proc; c.hInstance=gInst; c.hCursor=LoadCursor(0,IDC_ARROW); c.lpszClassName=L"BarsmithPopup"; RegisterClassW(&c); w=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"BarsmithPopup",L"",WS_POPUP,0,0,10,10,0,0,gInst,0); int r=2; DwmSetWindowAttribute(w,(DWMWINDOWATTRIBUTE)33,&r,sizeof r); }
  PW=(int)ceilf(W*S);PH=(int)ceilf(H*S); anc=a; MONITORINFO mi={sizeof mi}; GetMonitorInfoW(MonitorFromPoint(a,MONITOR_DEFAULTTONEAREST),&mi); RECT m=mi.rcMonitor; int x=std::max((int)m.left+6,std::min((int)m.right-PW-6,(int)a.x-PW/2)); int gap=(int)(8*S); int y=cfg.edge?a.y+gap:a.y-PH-gap; armed=false; hot=-1;
  SetWindowPos(w,HWND_TOPMOST,x,y,PW,PH,SWP_NOACTIVATE|SWP_SHOWWINDOW); InvalidateRect(w,0,0); UpdateWindow(w); SetTimer(w,1,30,0);
}
static void pre(){ S=GetDpiForWindow(gBar)/96.f; clearThumbs(); pw.clear(); papp=0; }
void popMenu(vector<MenuItem> v,POINT a){ pre(); kind=MENU; items=v; float W=170,H=10; for(auto&i:items){ H+=i.sep?9:RH; W=std::max(W,std::min(360.f,gfx::measure(i.text,13)+36)); } show(W,H,a); }
void popTip(const wstring& t,POINT a){ pre(); kind=TIP; tip=t; show(gfx::measure(t,12)+20,28,a); }
void popPreview(AppP app,POINT a){
  pre(); kind=PREV; papp=app; pw=app->wins; MONITORINFO mi={sizeof mi}; GetMonitorInfoW(MonitorFromPoint(a,MONITOR_DEFAULTTONEAREST),&mi); size_t mx=std::max(1,(int)((mi.rcMonitor.right-mi.rcMonitor.left)/S/CW)-1); if(pw.size()>mx)pw.resize(mx); th.assign(pw.size(),0);
  show(pw.size()*CW+8,CHH+12,a);
  for(size_t i=0;i<pw.size();i++){ HTHUMBNAIL t=0; if(FAILED(DwmRegisterThumbnail(w,pw[i],&t))||!t)continue; SIZE s={}; DwmQueryThumbnailSourceSize(t,&s); if(s.cx<1||s.cy<1){ DwmUnregisterThumbnail(t); continue; } th[i]=t;
    float bw=CW-20,bh=CHH-42,k=std::min(bw/s.cx,bh/s.cy),tw=s.cx*k,tt=s.cy*k,x=6+i*CW+8+(bw-tw)/2,y=6+34+(bh-tt)/2; DWM_THUMBNAIL_PROPERTIES p={}; p.dwFlags=DWM_TNP_RECTDESTINATION|DWM_TNP_VISIBLE|DWM_TNP_OPACITY; p.fVisible=TRUE;p.opacity=255; p.rcDestination=RECT{(LONG)(x*S),(LONG)(y*S),(LONG)((x+tw)*S),(LONG)((y+tt)*S)}; DwmUpdateThumbnailProperties(t,&p); }
  InvalidateRect(w,0,0);
}
void popTray(POINT a){ if(trayClosed&&GetTickCount()-trayClosed<350){ trayClosed=0; return; } tray::prune(); pre(); trayList(); kind=TRAY; int n=tv.size(),c=std::max(1,std::min(n,TCOLS)),r=(n+TCOLS-1)/TCOLS; if(!n)show(160,44,a); else show(std::max(c*TC,TC*4)+12,r*TC+12+TF,a); }
void popTrayChanged(){ if(kind!=TRAY)return; size_t n=tv.size(); trayList(); if(tv.size()!=n){ POINT a=anc; popClose(); trayClosed=0; popTray(a); } else InvalidateRect(w,0,0); }
