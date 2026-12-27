// The Windows key opens Barsmith's own Start menu. If the Windows one is opened anyway, the bar steps aside so they never overlap.
#include "app.h"
namespace startmenu {
static bool blocked_=false; static HHOOK hook; static bool winDown=false,other=false;
bool blocked(){ return blocked_; }
static bool isStart(HWND h){ DWORD pid=0; if(!h||!GetWindowThreadProcessId(h,&pid))return false; HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,0,pid); if(!p)return false; wchar_t b[1024]; DWORD n=1024; bool ok=QueryFullProcessImageNameW(p,0,b,&n); CloseHandle(p); if(!ok)return false; wstring s=b; s=s.substr(s.find_last_of(L'\\')+1); for(auto e:{L"StartMenuExperienceHost.exe",L"SearchHost.exe",L"SearchApp.exe",L"SearchUI.exe"}) if(!lstrcmpiW(s.c_str(),e))return true; return false; }
void check(){ static HWND last; HWND f=GetForegroundWindow(); if(f==last)return; last=f; bool b=isStart(f); if(b!=blocked_){ blocked_=b; barKick(); } }
// While one of our text boxes is open, typing goes straight to it. Relying on Windows to hand over the keyboard proved unreliable.
static bool typed(const KBDLLHOOKSTRUCT* k,bool up){
  static bool took[256]; BYTE v=(BYTE)k->vkCode; if(up){ bool t=took[v]; took[v]=false; return t; } HWND to=gKeysTo; if(!to)return false; auto dn=[](int q){ return (GetAsyncKeyState(q)&0x8000)!=0; }; bool ctrl=dn(VK_CONTROL),alt=dn(VK_MENU); if(dn(VK_LWIN)||dn(VK_RWIN))return false;
  auto give=[&](UINT m,WPARAM w){ PostMessageW(to,m,w,0); took[v]=true; return true; }; if(alt&&!ctrl)return false; if(ctrl&&!alt){ if(v=='V')return give(WM_CHAR,22); if(v==VK_BACK)return give(WM_CHAR,127); return false; }
  if(v==VK_BACK)return give(WM_CHAR,8); if(v==VK_RETURN){ if(dn(VK_SHIFT))return give(WM_CHAR,10); PostMessageW(to,WM_KEYDOWN,v,0); return give(WM_CHAR,13); } if(v==VK_ESCAPE||v==VK_UP||v==VK_DOWN)return give(WM_KEYDOWN,v);
  BYTE st[256]={}; if(dn(VK_SHIFT))st[VK_SHIFT]=0x80; GetKeyState(0); if(GetKeyState(VK_CAPITAL)&1)st[VK_CAPITAL]=1; if(GetKeyState(VK_NUMLOCK)&1)st[VK_NUMLOCK]=1; if(ctrl&&alt)st[VK_CONTROL]=st[VK_MENU]=0x80; wchar_t b[8]={}; int n=ToUnicodeEx(v,k->scanCode,st,b,8,4,GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(),0))); if(n<1||b[0]<32)return false; for(int i=0;i<n;i++)give(WM_CHAR,b[i]); return true; }
static LRESULT CALLBACK key(int c,WPARAM m,LPARAM l){
  if(c==HC_ACTION&&!(((KBDLLHOOKSTRUCT*)l)->flags&LLKHF_INJECTED)&&typed((KBDLLHOOKSTRUCT*)l,m==WM_KEYUP||m==WM_SYSKEYUP))return 1;
  auto k=(KBDLLHOOKSTRUCT*)l; if(c!=HC_ACTION||(k->flags&LLKHF_INJECTED)||!cfg.ownStart||!cfg.winKey)return CallNextHookEx(hook,c,m,l); bool up=m==WM_KEYUP||m==WM_SYSKEYUP,win=k->vkCode==VK_LWIN||k->vkCode==VK_RWIN;
  if(win&&!up){ if(!winDown){ winDown=true; other=false; } } else if(!win&&!up&&winDown)other=true;
  else if(win&&up){ bool alone=winDown&&!other&&!(GetAsyncKeyState(VK_LBUTTON)&0x8000); winDown=false; if(alone){ // a harmless extra key stops Windows from treating this as "open Start"
      INPUT i[3]={}; for(auto&q:i)q.type=INPUT_KEYBOARD; i[0].ki.wVk=i[1].ki.wVk=0xE8; i[1].ki.dwFlags=KEYEVENTF_KEYUP; i[2].ki.wVk=(WORD)k->vkCode; i[2].ki.dwFlags=KEYEVENTF_KEYUP|KEYEVENTF_EXTENDEDKEY; SendInput(3,i,sizeof(INPUT)); PostMessageW(gBar,WM_APP+20,0,0); return 1; } }
  return CallNextHookEx(hook,c,m,l); }
static DWORD WINAPI run(void*){ hook=SetWindowsHookExW(WH_KEYBOARD_LL,key,gInst,0); MSG m; while(GetMessageW(&m,0,0,0)>0)DispatchMessageW(&m); return 0; }
void start(){ HANDLE t=CreateThread(0,0,run,0,0,0); if(t){ SetThreadPriority(t,THREAD_PRIORITY_HIGHEST); CloseHandle(t); } }
}
