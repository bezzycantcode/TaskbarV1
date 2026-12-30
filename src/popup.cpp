// Every window that opens from the bar: menus, names, previews, hidden icons and the control panels.
#include "app.h"
enum Kind{ NONE,TIP,MENU,PREV,TRAY,PANEL };
static HWND w; static Kind kind; static vector<MenuItem> items; static wstring tip; static AppP papp; static vector<HWND> pw; static vector<HTHUMBNAIL> th; static int hot=-1; static bool hotX; static POINT anc; static Canvas cv; static float S=1; static bool armed; static int PW,PH,PX,PY;
static string pid,closedId; static DWORD closedAt=0,closeAt=0; static In in; static bool dirty=false; static float fade=0; static bool opening=false,closing=false; static double lastT=0; static int focusTries=0;
static const float CW=214,CHH=156,RH=36,TC=44,TF=28; static const int TCOLS=5; static vector<int> tv;
static double secs(){ LARGE_INTEGER f,c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart/f.QuadPart; }
std::atomic<HWND> gKeysTo{0}; std::atomic<int> gKeysAll{0};
static void trayList(){ tv.clear(); for(size_t i=0;i<tray::icons.size();i++) if(!tray::icons[i].hidden&&tray::icons[i].msg)tv.push_back(i); }
static float P(){ return std::max(6.f,cfg.panelRadius*.45f); }
Col popFg(){ return (cfg.panelMatch?cfg.fg:cfg.panelFg)|0xFF000000; }
Col popBg(){ Col b=cfg.panelMatch?cfg.bg:cfg.panelBg; return ((Col)(cfg.panelOpacity*255/100)<<24)|(b&0xFFFFFF); }
static float radius(){ return kind==TIP?std::min(10,cfg.panelRadius):cfg.panelRadius; }
static void paint(){
  if(kind==PANEL){ static bool had; struct Ask{ ~Ask(){ bool n=kind==PANEL&&in.wantKeys; gKeysTo=n?w:0; if(n&&!had)focusTries=0; had=n; if(n&&GetForegroundWindow()==w)focusTries=99; else if(n&&focusTries<12&&IsWindowVisible(w)){ focusTries++; PostMessageW(w,WM_APP+1,0,0); } } } ask; // panels say how tall they need to be; follow them
    { int nw=(int)ceilf(panelWidth(pid)*S); if(nw!=PW){ MONITORINFO mi={sizeof mi}; GetMonitorInfoW(MonitorFromPoint(anc,MONITOR_DEFAULTTONEAREST),&mi); int side=(int)(std::max(8,cfg.marginX)*S); PX=std::max((int)mi.rcMonitor.left+side,std::min((int)mi.rcMonitor.right-nw-side,PX+(PW-nw)/2)); PW=nw; } }
    for(int k=0;k<2;k++){ if(!cv.begin(PW,PH,S))return; float W=PW/S,H=PH/S; gfx::clear(0); if(!panelLook(pid,RC(0,0,W,H),radius())&&!glass::panel(RECT{PX,PY,PX+PW,PY+PH},RC(0,0,W,H),radius()))gfx::fill(RC(0,0,W,H),radius(),popBg()); float h=panelRun(pid,W,in); in.clicked=in.rclicked=false; in.chars.clear(); in.enter=false; in.wheel=0; in.keys.clear(); in.combo=0; if(cfg.panelBorder)gfx::stroke(RC(0,0,W,H),radius(),alpha(popFg(),.14f),1); cv.end(); int nh=(int)ceilf(h*S); if(nh==PH)break; if(!cfg.edge)PY+=PH-nh; PH=nh; }
    if(in.after){ auto f=in.after; in.after=0; f(); } return; }
  if(!cv.begin(PW,PH,S))return; float W=PW/S,H=PH/S,p=P(),R=radius(); gfx::clear(0); if(!glass::panel(RECT{PX,PY,PX+PW,PY+PH},RC(0,0,W,H),R))gfx::fill(RC(0,0,W,H),R,popBg()); Col fg=popFg(),hv=alpha(fg,.10f); float ir=std::max(4.f,R-p);
  if(kind==TIP) gfx::text(tip,RC(0,0,W,H),12,fg,gfx::C);
  if(kind==MENU){ float y=p; for(size_t i=0;i<items.size();i++){ if(items[i].sep){ gfx::fill(RC(p+8,y+4,W-2*p-16,1),0,alpha(fg,.13f)); y+=9; continue; } if((int)i==hot)gfx::fill(RC(p,y,W-2*p,RH),ir,hv); gfx::text(items[i].text,RC(p+12,y,W-2*p-24,RH),13,fg); y+=RH; } }
  if(kind==TRAY){ trayList(); if(tv.empty()) gfx::text(L"No hidden icons",RC(0,0,W,H),12.5f,alpha(fg,.7f),gfx::C); int n=tv.size();
    for(int k=0;k<n;k++){ auto&t=tray::icons[tv[k]]; RectF r=RC(p+(k%TCOLS)*TC,p+(k/TCOLS)*TC,TC,TC); t.rect=RECT{(LONG)(PX+r.left*S),(LONG)(PY+r.top*S),(LONG)(PX+r.right*S),(LONG)(PY+r.bottom*S)}; if(k==hot)gfx::fill(RC(r.left+2,r.top+2,TC-4,TC-4),ir,hv); RectF q=RC(r.left+(TC-18)/2,r.top+(TC-18)/2,18,18); if(t.pix)gfx::image(t.pix,q); else gfx::text(t.tip.substr(0,1),q,12,fg,gfx::C,600); }
    if(n){ gfx::fill(RC(p+6,H-TF-3,W-2*p-12,1),0,alpha(fg,.12f)); gfx::text(hot>=0&&hot<n?tray::icons[tv[hot]].tip:L"Hidden icons",RC(p+8,H-TF-1,W-2*p-16,TF-2),11.5f,alpha(fg,hot>=0?.9f:.5f)); } }
  if(kind==PREV) for(size_t i=0;i<pw.size();i++){ RectF r=RC(p+i*CW,p,CW-4,CHH); if((int)i==hot)gfx::fill(r,ir,hv); gfx::text(papp&&!givenName(appId(*papp)).empty()?pw.size()==1?appName(*papp):appName(*papp)+L": "+winTitle(pw[i]):winTitle(pw[i]),RC(r.left+11,r.top+5,CW-48,24),12,fg);
    RectF x=RC(r.right-30,r.top+5,24,24); if((int)i==hot){ if(hotX)gfx::fill(x,7,0xFFC42B1C); Col xc=hotX?0xFFFFFFFF:fg; gfx::line(x.left+8,x.top+8,x.right-8,x.bottom-8,xc,1.3f); gfx::line(x.right-8,x.top+8,x.left+8,x.bottom-8,xc,1.3f); }
    if(papp->icon) gfx::image(papp->icon,RC(r.left+CW/2-24,r.top+66,44,44)); }   // sits behind the live preview
  if(cfg.panelBorder)gfx::stroke(RC(0,0,W,H),R,alpha(fg,.14f),1); cv.end();
}
static void present(){ POINT s={0,0},d={PX,PY+(LONG)roundf((1-fade)*10*S*(cfg.edge?-1:1))}; SIZE z={cv.w,cv.h}; BLENDFUNCTION b={AC_SRC_OVER,0,(BYTE)roundf(255*fade),AC_SRC_ALPHA}; UpdateLayeredWindow(w,0,&d,&z,cv.dc,&s,0,&b,ULW_ALPHA); }
void popRedraw(){ dirty=true; barKick(); }
bool popFrame(){
  if(!w||(kind==NONE&&!closing))return false; double t=secs(),dt=std::min(.05,t-lastT); lastT=t; bool move=false; float to=closing?0:1; if(fade!=to){ if(!cfg.animate)fade=to; else { fade+=(to?1:-1)*(float)(dt*cfg.animSpeed/100/(to?.13:.09)); fade=std::max(0.f,std::min(1.f,fade)); } move=true; }
  if(dirty&&!closing){ dirty=false; paint(); if(kind==NONE)return closing; move=true; } if(move)present(); if(closing&&fade<=0){ closing=false; ShowWindow(w,SW_HIDE); } return fade!=to||dirty; }
static int hit(POINT q,bool& x){ x=false; float p=P(),px=q.x/S-p,py=q.y/S-p;
  if(kind==MENU){ float y=0; for(size_t i=0;i<items.size();i++){ if(items[i].sep){y+=9;continue;} if(py>=y&&py<y+RH)return i; y+=RH; } }
  if(kind==TRAY){ int c=(int)floorf(px/TC),r=(int)floorf(py/TC),i=r*TCOLS+c; return c>=0&&c<TCOLS&&r>=0&&i<(int)tv.size()?i:-1; }
  if(kind==PREV){ int i=(int)floorf(px/CW); if(px>=0&&i<(int)pw.size()){ x=px>i*CW+CW-36&&py<32; return i; } } return -1; }
static void clearThumbs(){ for(auto t:th) if(t)DwmUnregisterThumbnail(t); th.clear(); }
// Esc goes one step back inside a window that has steps, and otherwise closes it. Two places notice the key, so one press is counted once.
static DWORD escAt=0; void popEscSeen(){ escAt=GetTickCount()|1; }
// Takes the picture that shows softly through a glass window. The window itself must not be on it, so it steps aside for a moment when it is open.
void popGlass(){ float gh=kind==PANEL?panelGlass(pid):0; if(!gh)return; bool up=IsWindowVisible(w); if(up){ ShowWindow(w,SW_HIDE); DwmFlush(); Sleep(20); } int h=(int)ceilf(gh*S); RECT q={PX,cfg.edge?PY:PY+PH-h,PX+PW,cfg.edge?PY+h:PY+PH}; panelBehind(gfx::frost(q)); if(up)ShowWindow(w,SW_SHOWNA); popRedraw(); }
static void escape(){ DWORD t=GetTickCount(),was=escAt; escAt=t|1; if(was&&t-was<220)return; if(kind==PANEL&&panelBack(pid))popRedraw(); else popClose(); }
void popClose(){ gKeysTo=0; gKeysAll=0; if(kind==NONE)return; KillTimer(w,1); clearThumbs(); closedId=kind==TRAY?"tray":kind==PANEL?pid:""; closedAt=GetTickCount(); closeAt=0; kind=NONE; closing=true; items.clear(); papp=0; pw.clear(); hot=-1; pid=""; if(GetCapture()==w)ReleaseCapture(); barKick(); barInvalidate(); }
bool popJustClosed(const string& id){ if(closedId==id&&GetTickCount()-closedAt<350){ closedId=""; return true; } return false; }
bool popOpen(){ return kind!=NONE; } bool popIsMenu(){ return kind==MENU||kind==TRAY||kind==PANEL; } App* popApp(){ return kind==PREV?papp.get():0; }
bool popContains(POINT p){ return kind!=NONE&&p.x>=PX&&p.y>=PY&&p.x<PX+PW&&p.y<PY+PH; }
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM a,LPARAM l){
  auto xy=[&]{ in.mx=GET_X_LPARAM(l)/S; in.my=GET_Y_LPARAM(l)/S; };
  switch(m){
  case WM_APP+1: if(kind==PANEL&&in.wantKeys)popFocus(); return 0;
  case WM_MOUSEACTIVATE:return kind==PANEL&&(in.wantKeys||panelKeys(pid))?MA_ACTIVATE:MA_NOACTIVATE; case WM_ERASEBKGND:return 1;
  case WM_MOUSEMOVE:{ TRACKMOUSEEVENT t={sizeof t,TME_LEAVE,h,0}; TrackMouseEvent(&t); if(kind==PANEL){ xy(); popRedraw(); return 0; } bool x; int i=hit({GET_X_LPARAM(l),GET_Y_LPARAM(l)},x); if(i!=hot||x!=hotX){ hot=i;hotX=x; popRedraw(); } return 0; }
  case WM_MOUSELEAVE: if(!in.down){ in.mx=in.my=-1; hot=-1; popRedraw(); } return 0;
  case WM_LBUTTONDOWN: if(kind==PANEL){ xy(); in.down=in.clicked=true; SetCapture(h); if(GetForegroundWindow()!=h)focusTries=0; popRedraw(); barKick(); } return 0;
  case WM_MOUSEWHEEL: if(kind==PANEL){ in.wheel+=GET_WHEEL_DELTA_WPARAM(a); popRedraw(); } return 0;
  case WM_KEYDOWN: if(a==VK_ESCAPE){ escape(); return 0; } if(kind==PANEL){ in.keys.push_back((int)a); popRedraw(); } return 0;
  case WM_APP+3: if(kind==PANEL){ in.combo=(int)a; popRedraw(); } return 0;
  case WM_CHAR: if(kind==PANEL&&in.wantKeys){ if(a==22){ if(OpenClipboard(h)){ HANDLE d=GetClipboardData(CF_UNICODETEXT); if(d){ auto t=(const wchar_t*)GlobalLock(d); if(t){ in.chars+=t; GlobalUnlock(d);} } CloseClipboard(); } } else if(a==13)in.enter=true; else in.chars+=(wchar_t)a; popRedraw(); } return 0;
  case WM_LBUTTONDBLCLK: if(kind==PANEL){ xy(); in.down=in.clicked=true; SetCapture(h); popRedraw(); return 0; } [[fallthrough]];
  case WM_RBUTTONUP: if(kind==PANEL){ xy(); in.rclicked=true; popRedraw(); return 0; } if(kind!=TRAY)return 0; [[fallthrough]];
  case WM_LBUTTONUP: case WM_MBUTTONUP:{ if(kind==PANEL){ in.down=false; if(GetCapture()==h)ReleaseCapture(); popRedraw(); return 0; } bool x; int i=hit({GET_X_LPARAM(l),GET_Y_LPARAM(l)},x); if(i<0)return 0;
      if(kind==TRAY){ auto ic=tray::icons[tv[i]]; POINT p; GetCursorPos(&p); if(m==WM_LBUTTONUP)closeAt=(GetTickCount()+GetDoubleClickTime())|1; else popClose(); tray::mouse(ic,m,p); return 0; }
      if(kind==MENU){ auto f=items[i].fn; popClose(); if(f)f(); } else if(kind==PREV){ HWND t=pw[i]; popClose(); if(x||m==WM_MBUTTONUP) PostMessageW(t,WM_SYSCOMMAND,SC_CLOSE,0); else activateWin(t); } return 0; }
  case WM_CAPTURECHANGED: in.down=false; return 0;
  case WM_TIMER:{ if(closeAt&&(int)(GetTickCount()-closeAt)>=0){ popClose(); return 0; } POINT p; GetCursorPos(&p); bool dn=(GetAsyncKeyState(VK_LBUTTON)|GetAsyncKeyState(VK_RBUTTON))&0x8000; if(!dn)armed=true; if(armed&&dn&&!in.down&&!popContains(p)&&!(kind==PANEL&&pid=="nowplaying"&&barMusicAt(p))) popClose(); else if(GetAsyncKeyState(VK_ESCAPE)&0x8001){ if(gKeysAll==2)popEscSeen(); else escape(); }
      else if(kind==PREV){ for(HWND x:pw) if(!IsWindow(x)){ popClose(); break; } } else if(kind==PANEL){ static bool had; bool f=GetForegroundWindow()==w; if(!armed&&!f)had=false; if(had&&!f&&panelKeys(pid)&&GetForegroundWindow()!=gBar){ had=false; popClose(); return 0; } had=f; static DWORD last; DWORD n=GetTickCount(); if(n-last>(panelLively(pid)?30u:500u)){ last=n; popRedraw(); } } return 0; }
  }
  return DefWindowProcW(h,m,a,l);
}
static void show(float W,float H,POINT a){
  if(!w){ WNDCLASSW c={}; c.style=CS_DBLCLKS; c.lpfnWndProc=proc; c.hInstance=gInst; c.hCursor=LoadCursor(0,IDC_ARROW); c.lpszClassName=L"BarsmithPopup"; RegisterClassW(&c); w=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"BarsmithPopup",L"",WS_POPUP,0,0,10,10,0,0,gInst,0); }
  PW=(int)ceilf(W*S);PH=(int)ceilf(H*S); anc=a; MONITORINFO mi={sizeof mi}; GetMonitorInfoW(MonitorFromPoint(a,MONITOR_DEFAULTTONEAREST),&mi); RECT m=mi.rcMonitor; int side=(int)(std::max(8,cfg.marginX)*S); PX=std::max((int)m.left+side,std::min((int)m.right-PW-side,(int)a.x-PW/2)); int gap=(int)(8*S); PY=cfg.edge?a.y+gap:a.y-PH-gap; armed=false; GetAsyncKeyState(VK_ESCAPE); hot=-1; closing=false; closeAt=0; fade=cfg.animate?.0f:1; lastT=secs();
  { LONG_PTR ex=GetWindowLongPtrW(w,GWL_EXSTYLE),q=kind==PANEL&&panelKeys(pid)?ex&~(LONG_PTR)WS_EX_NOACTIVATE:ex|WS_EX_NOACTIVATE; if(q!=ex)SetWindowLongPtrW(w,GWL_EXSTYLE,q); }
  { RECT q={PX,PY,PX+PW,PY+PH}; if(kind==PANEL){ int up=(int)(in.maxH*S),side=(int)(120*S); if(cfg.edge)q.bottom=q.top+up; else q.top=q.bottom-up; q.left-=side; q.right+=side; } glass::behind(w,q); } // a panel only finds its height while drawing
  if(kind==PANEL&&panelGlass(pid)>0){ ShowWindow(w,SW_HIDE); DwmFlush(); popGlass(); }
  paint(); present(); SetWindowPos(w,HWND_TOPMOST,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW); SetTimer(w,1,30,0); dirty=false; barKick();
}
static void pre(){ gKeysTo=0; gKeysAll=0; focusTries=0; S=GetDpiForWindow(gUi&&IsWindow(gUi)?gUi:gBar)/96.f; clearThumbs(); pw.clear(); papp=0; pid=""; in=In(); }
void popMenu(vector<MenuItem> v,POINT a){ pre(); kind=MENU; items=v; float p=P(),W=180,H=2*p; for(auto&i:items){ H+=i.sep?9:RH; W=std::max(W,std::min(380.f,gfx::measure(i.text,13)+26+2*p)); } show(W,H,a); }
void popTip(const wstring& t,POINT a){ pre(); kind=TIP; tip=t; show(std::min(420.f,gfx::measure(t,12)+24),30,a); }
void popPanel(const string& id,POINT a){ if(popJustClosed(id))return; pre(); kind=PANEL; pid=id; in.anchor=a; panelOpened(id); { MONITORINFO mi={sizeof mi}; GetMonitorInfoW(MonitorFromPoint(a,MONITOR_DEFAULTTONEAREST),&mi); in.maxH=(mi.rcMonitor.bottom-mi.rcMonitor.top)/S-cfg.height-cfg.marginY-30; } show(panelWidth(id),200,a); if(panelKeys(id))popFocus(); }
// Typing needs keyboard focus, which Windows only hands over politely; joining the front window's input first makes it reliable.
void popFocus(){
  if(!w||GetForegroundWindow()==w){ if(w&&GetFocus()!=w)SetFocus(w); return; } LONG_PTR ex=GetWindowLongPtrW(w,GWL_EXSTYLE); if(ex&WS_EX_NOACTIVATE)SetWindowLongPtrW(w,GWL_EXSTYLE,ex&~(LONG_PTR)WS_EX_NOACTIVATE); // Windows refuses the keyboard to a window marked "never activate"
  SetForegroundWindow(w); if(GetForegroundWindow()!=w){ DWORD me=GetCurrentThreadId(),t=GetWindowThreadProcessId(GetForegroundWindow(),0); bool j=t&&t!=me&&AttachThreadInput(me,t,TRUE); BringWindowToTop(w); SetForegroundWindow(w); if(j)AttachThreadInput(me,t,FALSE); }
  if(GetForegroundWindow()!=w){ INPUT i[2]={}; i[0].type=i[1].type=INPUT_KEYBOARD; i[0].ki.wVk=i[1].ki.wVk=0xE8; i[1].ki.dwFlags=KEYEVENTF_KEYUP; SendInput(2,i,sizeof(INPUT)); SetForegroundWindow(w); } // an unused key marks us as the program being used right now
  SetActiveWindow(w); SetFocus(w); }
void popPreview(AppP app,POINT a){
  pre(); kind=PREV; papp=app; pw=app->wins; float p=P(); MONITORINFO mi={sizeof mi}; GetMonitorInfoW(MonitorFromPoint(a,MONITOR_DEFAULTTONEAREST),&mi); size_t mx=std::max(1,(int)((mi.rcMonitor.right-mi.rcMonitor.left)/S/CW)-1); if(pw.size()>mx)pw.resize(mx);
  show(pw.size()*CW-4+2*p,CHH+2*p,a); th.assign(pw.size(),0);
  for(size_t i=0;i<pw.size();i++){ HTHUMBNAIL t=0; if(FAILED(DwmRegisterThumbnail(w,pw[i],&t))||!t)continue; SIZE s={}; DwmQueryThumbnailSourceSize(t,&s); if(s.cx<1||s.cy<1){ DwmUnregisterThumbnail(t); continue; } th[i]=t;
    float bw=CW-22,bh=CHH-44,k=std::min(bw/s.cx,bh/s.cy),tw=s.cx*k,tt=s.cy*k,x=p+i*CW+9+(bw-tw)/2,y=p+34+(bh-tt)/2; DWM_THUMBNAIL_PROPERTIES q={}; q.dwFlags=DWM_TNP_RECTDESTINATION|DWM_TNP_VISIBLE|DWM_TNP_OPACITY; q.fVisible=TRUE;q.opacity=255; q.rcDestination=RECT{(LONG)(x*S),(LONG)(y*S),(LONG)((x+tw)*S),(LONG)((y+tt)*S)}; DwmUpdateThumbnailProperties(t,&q); }
}
void popTray(POINT a){ if(popJustClosed("tray"))return; tray::prune(); pre(); trayList(); kind=TRAY; float p=P(); int n=tv.size(),c=std::max(1,std::min(n,TCOLS)),r=(n+TCOLS-1)/TCOLS; if(!n)show(170,46,a); else show(std::max(c*TC,TC*4)+2*p,r*TC+2*p+TF-2,a); }
void popTrayChanged(){ if(kind!=TRAY)return; size_t n=tv.size(); trayList(); if(tv.size()!=n){ POINT a=anc; popClose(); closedId=""; popTray(a); fade=1; } else popRedraw(); }
