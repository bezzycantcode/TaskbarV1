// The Windows key opens Barsmith's own Start menu. If the Windows one is opened anyway, the bar steps aside so they never overlap.
#include "app.h"
namespace startmenu {
static bool blocked_=false; static HHOOK hook; static bool winDown=false,other=false;
bool blocked(){ return blocked_; }
static bool isStart(HWND h){ DWORD pid=0; if(!h||!GetWindowThreadProcessId(h,&pid))return false; HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,0,pid); if(!p)return false; wchar_t b[1024]; DWORD n=1024; bool ok=QueryFullProcessImageNameW(p,0,b,&n); CloseHandle(p); if(!ok)return false; wstring s=b; s=s.substr(s.find_last_of(L'\\')+1); for(auto e:{L"StartMenuExperienceHost.exe",L"SearchHost.exe",L"SearchApp.exe",L"SearchUI.exe"}) if(!lstrcmpiW(s.c_str(),e))return true; return false; }
void check(){ static HWND last; HWND f=GetForegroundWindow(); if(f==last)return; last=f; bool b=isStart(f); if(b!=blocked_){ blocked_=b; barKick(); } }
static LRESULT CALLBACK key(int c,WPARAM m,LPARAM l){
  auto k=(KBDLLHOOKSTRUCT*)l; if(c!=HC_ACTION||(k->flags&LLKHF_INJECTED)||!cfg.ownStart||!cfg.winKey)return CallNextHookEx(hook,c,m,l); bool up=m==WM_KEYUP||m==WM_SYSKEYUP,win=k->vkCode==VK_LWIN||k->vkCode==VK_RWIN;
  if(win&&!up){ if(!winDown){ winDown=true; other=false; } } else if(!win&&!up&&winDown)other=true;
  else if(win&&up){ bool alone=winDown&&!other&&!(GetAsyncKeyState(VK_LBUTTON)&0x8000); winDown=false; if(alone){ // a harmless extra key stops Windows from treating this as "open Start"
      INPUT i[3]={}; for(auto&q:i)q.type=INPUT_KEYBOARD; i[0].ki.wVk=i[1].ki.wVk=0xE8; i[1].ki.dwFlags=KEYEVENTF_KEYUP; i[2].ki.wVk=(WORD)k->vkCode; i[2].ki.dwFlags=KEYEVENTF_KEYUP|KEYEVENTF_EXTENDEDKEY; SendInput(3,i,sizeof(INPUT)); PostMessageW(gBar,WM_APP+20,0,0); return 1; } }
  return CallNextHookEx(hook,c,m,l); }
static DWORD WINAPI run(void*){ hook=SetWindowsHookExW(WH_KEYBOARD_LL,key,gInst,0); MSG m; while(GetMessageW(&m,0,0,0)>0)DispatchMessageW(&m); return 0; }
void start(){ HANDLE t=CreateThread(0,0,run,0,0,0); if(t){ SetThreadPriority(t,THREAD_PRIORITY_HIGHEST); CloseHandle(t); } }
}
