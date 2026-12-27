// Keeps the Windows Start menu (and Search) clear of the bar. Start is Windows' own window, so: measure what is
// really visible, lift it above the bar, and if Windows will not let it move, ask the bar to step aside instead.
#include "app.h"
#include <uiautomationclient.h>
#include <atomic>
namespace startmenu {
static std::atomic<bool> aside{false}; static HANDLE wake; static std::atomic<HWND> cur{0};
bool blocked(){ return aside; }
static bool isStart(HWND h){ DWORD pid=0; if(!h||!GetWindowThreadProcessId(h,&pid))return false; HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,0,pid); if(!p)return false; wchar_t b[1024]; DWORD n=1024; bool ok=QueryFullProcessImageNameW(p,0,b,&n); CloseHandle(p); if(!ok)return false; wstring s=b; s=s.substr(s.find_last_of(L'\\')+1); for(auto e:{L"StartMenuExperienceHost.exe",L"SearchHost.exe",L"SearchApp.exe",L"SearchUI.exe"}) if(!lstrcmpiW(s.c_str(),e))return true; return false; }
// The window can be far larger than the menu inside it, so look at the menu's own parts.
static bool visible(IUIAutomation* ui,IUIAutomationCacheRequest* cr,HWND h,float S,RECT& out){
  RECT w; if(!GetWindowRect(h,&w)||IsRectEmpty(&w))return false; out=w; IUIAutomationElement* e=0; if(!ui||FAILED(ui->ElementFromHandle(h,&e))||!e)return true; IUIAutomationCondition* c=0; ui->get_ControlViewCondition(&c); IUIAutomationElementArray* a=0; if(c)e->FindAllBuildCache(TreeScope_Descendants,c,cr,&a); RECT u={}; int n=0; if(a)a->get_Length(&n);
  LONG ww=w.right-w.left,wh=w.bottom-w.top; for(int i=0;i<n;i++){ IUIAutomationElement* x=0; a->GetElement(i,&x); if(!x)continue; RECT r={}; BOOL off=FALSE; x->get_CachedBoundingRectangle(&r); x->get_CachedIsOffscreen(&off); x->Release(); if(off||IsRectEmpty(&r)||(r.right-r.left>=ww-4&&r.bottom-r.top>=wh-4))continue; UnionRect(&u,&u,&r); }
  if(a)a->Release(); if(c)c->Release(); e->Release(); if(!IsRectEmpty(&u)){ InflateRect(&u,(int)(14*S),(int)(14*S)); IntersectRect(&out,&u,&w); } return true; }
static DWORD WINAPI run(void*){
  CoInitializeEx(0,COINIT_MULTITHREADED); IUIAutomation* ui=0; static const CLSID C={0xff48dba4,0x60ef,0x4201,{0xaa,0x87,0x54,0x10,0x3e,0xef,0x59,0x4e}}; static const IID Q={0x30cbe57d,0xd9d0,0x452a,{0xab,0x13,0x7a,0xc5,0xac,0x48,0x25,0xee}}; CoCreateInstance(C,0,CLSCTX_INPROC_SERVER,Q,(void**)&ui); IUIAutomationCacheRequest* cr=0; if(ui){ ui->CreateCacheRequest(&cr); if(cr){ cr->AddProperty(UIA_BoundingRectanglePropertyId); cr->AddProperty(UIA_IsOffscreenPropertyId); } else { ui->Release(); ui=0; } }
  for(;;){ WaitForSingleObject(wake,INFINITE); HWND h=cur; int stuck=0; bool moved=false;
    while(h&&GetForegroundWindow()==h&&IsWindowVisible(h)){
      MONITORINFO mi={sizeof mi}; GetMonitorInfoW(MonitorFromWindow(gBar,MONITOR_DEFAULTTOPRIMARY),&mi); float S=GetDpiForWindow(gBar)/96.f; int bar=(int)((cfg.height+cfg.marginY+8)*S); RECT v; if(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST)!=MonitorFromWindow(gBar,MONITOR_DEFAULTTOPRIMARY)||!visible(ui,cr,h,S,v)){ Sleep(80); continue; }
      int over=cfg.edge?(int)(mi.rcMonitor.top+bar-v.top):(int)(v.bottom-(mi.rcMonitor.bottom-bar)); if(over>1){
        int room=cfg.edge?(int)(mi.rcMonitor.bottom-v.bottom):(int)(v.top-mi.rcMonitor.top); int d=std::min(over,std::max(0,room)); RECT w; GetWindowRect(h,&w); if(d>0&&stuck<3){ SetWindowPos(h,0,w.left,w.top+(cfg.edge?d:-d),0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS); moved=true; }
        if(++stuck>=3||d<=0){ if(!aside.exchange(true))barKick(); } Sleep(moved?45:80); }
      else { stuck=0; Sleep(aside?250:70); } }
    if(aside.exchange(false))barKick(); if(cur==h)ResetEvent(wake); }
}
void check(){ static HWND last; HWND f=GetForegroundWindow(); if(f==last)return; last=f; if(!wake){ wake=CreateEventW(0,TRUE,FALSE,0); HANDLE t=CreateThread(0,0,run,0,0,0); if(t)CloseHandle(t); } if(isStart(f)){ cur=f; SetEvent(wake); } }
}
