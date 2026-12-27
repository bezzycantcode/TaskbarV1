// Barsmith's own notification area. Apps announce their tray icons to a window called "Shell_TrayWnd";
// we stand in front of the Windows one, keep a copy of every icon, and pass each message on so Windows stays in step.
#include "app.h"
namespace tray {
vector<Icon> icons; static HWND win; static UINT created; static DWORD lastCast=0;
#pragma pack(push,4)
struct Nid{ DWORD cb,hwnd,id,flags,msg,icon; WCHAR tip[128]; DWORD state,stateMask; WCHAR info[256]; DWORD version; WCHAR title[64]; DWORD infoFlags; GUID guid; DWORD balloon; };
struct Wire{ DWORD magic,op; Nid n; };
struct Ident{ DWORD magic,op,cb,pad,hwnd,id; GUID guid; };
#pragma pack(pop)
static_assert(sizeof(Nid)==956,"wire format");
static HWND H(DWORD v){ return (HWND)(LONG_PTR)(int)v; }
static Icon* find(HWND h,UINT id,const GUID& g,bool useG){ for(auto&i:icons) if((useG&&i.hasGuid&&i.guid==g)||(!(useG&&i.hasGuid)&&i.hwnd==h&&i.id==id))return &i; return 0; }
static bool builtIn(const GUID& g){ return g.Data1>=0x7820AE73&&g.Data1<=0x7820AE78; }   // volume, network, battery: the bar already has these
static PixP grab(DWORD h){ HICON i=(HICON)(LONG_PTR)(int)h; if(!i)return 0; int px=(int)roundf(16*GetDpiForWindow(gBar)/96.f); ICONINFO ii; if(GetIconInfo(i,&ii)){ BITMAP b; if(GetObject(ii.hbmMask,sizeof b,&b))px=std::max(px,(int)b.bmWidth); DeleteObject(ii.hbmMask); if(ii.hbmColor)DeleteObject(ii.hbmColor); } return gfx::fromHICON(i,std::min(px,64)); }
static PixP programIcon(HWND h){ DWORD pid=0; GetWindowThreadProcessId(h,&pid); HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,0,pid); if(!p)return 0; wchar_t b[1024]; DWORD n=1024; bool ok=QueryFullProcessImageNameW(p,0,b,&n); CloseHandle(p); if(!ok)return 0; int px=(int)roundf(18*GetDpiForWindow(gBar)/96.f); HICON i=0; UINT id; if(PrivateExtractIconsW(b,0,px,px,&i,&id,1,0)<1||!i)return 0; PixP r=gfx::fromHICON(i,px); DestroyIcon(i); return r; }
static bool notify(const Wire& w){
  const Nid& n=w.n; HWND h=H(n.hwnd); bool g=(n.flags&NIF_GUID)!=0; if(g&&builtIn(n.guid))return false; Icon* i=find(h,n.id,n.guid,g);
  if(w.op==NIM_DELETE){ if(!i)return false; icons.erase(icons.begin()+(i-&icons[0])); popTrayChanged(); return true; }
  if(w.op==NIM_SETVERSION){ if(!i)return false; i->version=n.version; return true; }
  if(w.op!=NIM_ADD&&w.op!=NIM_MODIFY)return i!=0;
  if(!IsWindow(h))return false; if(!i){ icons.push_back({}); i=&icons.back(); i->hwnd=h; i->id=n.id; }
  i->hwnd=h; i->id=n.id; if(g){ i->guid=n.guid; i->hasGuid=true; } if(n.flags&NIF_MESSAGE)i->msg=n.msg; if(n.flags&NIF_ICON){ PixP p=grab(n.icon); if(!p&&!i->pix)p=programIcon(h); if(p)i->pix=p; }
  if(n.flags&NIF_TIP){ wchar_t t[129]; memcpy(t,n.tip,256); t[128]=0; i->tip=t; for(auto&c:i->tip)if(c==L'\n'||c==L'\r')c=L' '; }
  if(n.flags&NIF_STATE)i->hidden=n.stateMask&NIS_HIDDEN?(n.state&NIS_HIDDEN)!=0:i->hidden; popTrayChanged(); return true; }
static LRESULT forward(UINT m,WPARAM w,LPARAM l){ HWND r=shell::realTaskbar(); DWORD_PTR out=0; if(r)SendMessageTimeoutW(r,m,w,l,SMTO_ABORTIFHUNG,3000,&out); return out; }
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
  if(m==WM_COPYDATA&&l){ auto c=(COPYDATASTRUCT*)l;
    if(c->dwData==1&&c->lpData&&c->cbData>=32){ Wire d={}; memcpy(&d,c->lpData,std::min<size_t>(c->cbData,sizeof d)); bool mine=notify(d); LRESULT r=forward(m,w,l); return mine?1:r; }
    if(c->dwData==3&&c->lpData&&c->cbData>=sizeof(Ident)){ Ident d; memcpy(&d,c->lpData,sizeof d); GUID z={}; Icon* i=find(H(d.hwnd),d.id,d.guid,!(d.guid==z)); if(i&&!IsRectEmpty(&i->rect)) return d.op==1?MAKELONG(i->rect.left,i->rect.top):MAKELONG(i->rect.right,i->rect.bottom); }
    return forward(m,w,l); }
  if(m==WM_COMMAND||m==WM_ACTIVATEAPP||(m>=WM_USER&&m<0xC000)) return forward(m,w,l);
  return DefWindowProcW(h,m,w,l); }
static void announce(){ lastCast=GetTickCount(); SendNotifyMessageW(HWND_BROADCAST,created,0,0); }
bool ownBroadcast(){ return lastCast&&GetTickCount()-lastCast<4000; }
void start(){
  created=RegisterWindowMessageW(L"TaskbarCreated"); WNDCLASSW c={}; c.lpfnWndProc=proc; c.hInstance=gInst; c.lpszClassName=L"Shell_TrayWnd"; RegisterClassW(&c); c.lpfnWndProc=DefWindowProcW; c.lpszClassName=L"TrayNotifyWnd"; RegisterClassW(&c);
  win=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE,L"Shell_TrayWnd",L"",WS_POPUP|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,0,0,0,0,0,0,gInst,0); if(!win)return; SetPropW(win,L"BarsmithTray",(HANDLE)1); CreateWindowExW(0,L"TrayNotifyWnd",0,WS_CHILD,0,0,0,0,win,0,gInst,0);
  typedef BOOL(WINAPI*F)(HWND,UINT,DWORD,void*); auto f=(F)(void*)GetProcAddress(GetModuleHandleW(L"user32"),"ChangeWindowMessageFilterEx"); if(f)f(win,WM_COPYDATA,1,0);
  keepFirst(); announce(); }   // the announcement makes every running app hand over its icon again
void keepFirst(){ if(win&&FindWindowW(L"Shell_TrayWnd",0)!=win) SetWindowPos(win,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); }
void explorerRestarted(){ keepFirst(); announce(); }
void stop(){ if(win){ DestroyWindow(win); win=0; } }
void prune(){ size_t n=icons.size(); icons.erase(std::remove_if(icons.begin(),icons.end(),[](Icon&i){return !IsWindow(i.hwnd);}),icons.end()); if(n!=icons.size())popTrayChanged(); }
static void send(const Icon& i,UINT ev,POINT p){ if(!i.msg)return; if(i.version>=4) SendNotifyMessageW(i.hwnd,i.msg,MAKEWPARAM(p.x,p.y),MAKELPARAM(ev,i.id)); else SendNotifyMessageW(i.hwnd,i.msg,i.id,ev); }
void mouse(Icon i,UINT ev,POINT p){ DWORD pid=0; GetWindowThreadProcessId(i.hwnd,&pid); AllowSetForegroundWindow(pid);
  if(ev==WM_LBUTTONUP){ send(i,WM_LBUTTONDOWN,p); send(i,WM_LBUTTONUP,p); if(i.version>=3)send(i,NIN_SELECT,p); } else if(ev==WM_LBUTTONDBLCLK){ send(i,WM_LBUTTONDBLCLK,p); send(i,WM_LBUTTONUP,p); }
  else if(ev==WM_RBUTTONUP){ send(i,WM_RBUTTONDOWN,p); send(i,WM_RBUTTONUP,p); if(i.version>=3)send(i,WM_CONTEXTMENU,p); } else if(ev==WM_MBUTTONUP){ send(i,WM_MBUTTONDOWN,p); send(i,WM_MBUTTONUP,p); } else send(i,ev,p); }
}
