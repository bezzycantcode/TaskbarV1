// Hiding / restoring the Windows taskbar, plus volume, network and battery.
#include "app.h"
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <wlanapi.h>
#include <iphlpapi.h>
namespace shell {
Status st; static bool taken=false,peekOn=false; static DWORD peekStart=0,peekLast=0;
static wstring stateFile(){ return dataDir()+L"\\taskbar-hidden"; }
static bool cls(HWND h,const wchar_t* c){ wchar_t b[96]; return h&&GetClassNameW(h,b,96)&&!wcscmp(b,c); }
bool isTaskbar(HWND h){ return cls(h,L"Shell_TrayWnd"); }
static void trayAlpha(HWND,bool);
static HWND tray(){ return FindWindowW(L"Shell_TrayWnd",0); }
static UINT getState(){ APPBARDATA a={sizeof a}; a.hWnd=tray(); return (UINT)SHAppBarMessage(ABM_GETSTATE,&a); }
static void setState(UINT s){ APPBARDATA a={sizeof a}; a.hWnd=tray(); a.lParam=s; SHAppBarMessage(ABM_SETSTATE,&a); }
// The original auto-hide setting is written to disk BEFORE anything is hidden, so it can always be put back.
void takeOver(){
  if(!tray())return;
  if(GetFileAttributesW(stateFile().c_str())==INVALID_FILE_ATTRIBUTES){ char c='0'+(getState()&3); HANDLE h=CreateFileW(stateFile().c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); if(h==INVALID_HANDLE_VALUE)return; DWORD n; WriteFile(h,&c,1,&n,0); CloseHandle(h); }
  taken=true; if(!(getState()&ABS_AUTOHIDE)) setState(ABS_AUTOHIDE); keepHidden();
}
static void raise(HWND bar);
void keepHidden(){ if(!taken)return; HWND t=tray(); if(!t)return; trayAlpha(t,false); if(peekOn||!IsWindowVisible(t))return; if(gBar&&IsWindowVisible(gBar))raise(gBar); SetWindowPos(t,0,0,0,0,0,SWP_HIDEWINDOW|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS); }
void restore(){
  taken=false; char c='2'; bool had=false; HANDLE h=CreateFileW(stateFile().c_str(),GENERIC_READ,0,0,OPEN_EXISTING,0,0); if(h!=INVALID_HANDLE_VALUE){ DWORD n; ReadFile(h,&c,1,&n,0); CloseHandle(h); had=true; }
  HWND t=tray(); if(!t)return; if(had) setState((c-'0')&3); trayAlpha(t,true); ShowWindow(t,SW_SHOWNA); DeleteFileW(stateFile().c_str());
}
void combo(std::initializer_list<int> k){ vector<INPUT> v; for(int x:k){ INPUT i={}; i.type=INPUT_KEYBOARD; i.ki.wVk=x; if(x==VK_LWIN||(x>=VK_MEDIA_NEXT_TRACK&&x<=VK_MEDIA_PLAY_PAUSE)) i.ki.dwFlags=KEYEVENTF_EXTENDEDKEY; v.push_back(i);} for(int i=(int)k.size()-1;i>=0;i--){ INPUT u=v[i]; u.ki.dwFlags|=KEYEVENTF_KEYUP; v.push_back(u);} SendInput(v.size(),v.data(),sizeof(INPUT)); }
// "Hidden icons": wake the real taskbar invisibly and open its hidden-icons flyout. Our bar never moves.
static HWND peekPrev; static bool peekSent;
// Fully see-through and click-through, so even when Windows insists on showing its taskbar nothing appears.
static void trayAlpha(HWND t,bool visible){
  LONG_PTR ex=GetWindowLongPtrW(t,GWL_EXSTYLE),want=visible?ex&~(LONG_PTR)WS_EX_TRANSPARENT:ex|WS_EX_LAYERED|WS_EX_TRANSPARENT;
  if(visible&&!(ex&WS_EX_LAYERED))return; if(ex!=want)SetWindowLongPtrW(t,GWL_EXSTYLE,want);
  BYTE a=255; DWORD fl=0; COLORREF k; if(!GetLayeredWindowAttributes(t,&k,&a,&fl)||!(fl&LWA_ALPHA)||a!=(visible?255:0)) SetLayeredWindowAttributes(t,0,visible?255:0,LWA_ALPHA); }
static bool trayish(HWND h){ if(!h)return false; HWND r=GetAncestor(h,GA_ROOT); for(auto c:{L"Shell_TrayWnd",L"NotifyIconOverflowWindow",L"TopLevelWindowForOverflowXamlIsland",L"#32768",L"Xaml_WindowedPopupClass"}) if(cls(r,c))return true; return false; }
static bool flyoutOpen(){ for(auto c:{L"TopLevelWindowForOverflowXamlIsland",L"NotifyIconOverflowWindow"}){ HWND f=FindWindowW(c,0); DWORD ck=0; if(f&&IsWindowVisible(f)){ DwmGetWindowAttribute(f,DWMWA_CLOAKED,&ck,sizeof ck); if(!ck)return true; } } return false; }
static void raise(HWND bar){ SetWindowPos(bar,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); }
bool peeking(){ return peekOn; }
static void peekEnd(HWND bar){ HWND t=tray(); peekOn=false; KillTimer(bar,7); if(t&&GetForegroundWindow()==t&&IsWindow(peekPrev))SetForegroundWindow(peekPrev); keepHidden(); raise(bar); }
void peek(HWND bar){
  if(peekOn){ if(trayish(GetForegroundWindow()))combo({VK_ESCAPE}); peekEnd(bar); return; }
  HWND t=tray(); if(!t)return; peekPrev=GetForegroundWindow(); peekOn=true; peekSent=false; peekStart=peekLast=GetTickCount(); trayAlpha(t,false); ShowWindow(t,SW_SHOWNA); raise(bar); combo({VK_LWIN,'B'}); SetTimer(bar,7,40,0); }
void peekTick(HWND bar){
  DWORD n=GetTickCount(); HWND f=GetForegroundWindow(); POINT p; GetCursorPos(&p);
  // Enter is only ever sent once the Windows taskbar really has the keyboard, so it can never land in one of your apps.
  if(!peekSent){ if(cls(f,L"Shell_TrayWnd")&&n-peekStart>120){ peekSent=true; peekLast=n; if(!flyoutOpen())combo({VK_RETURN}); } else if(n-peekStart>1500)peekEnd(bar); return; }
  HWND u=WindowFromPoint(p); if(flyoutOpen()||(trayish(u)&&!cls(GetAncestor(u,GA_ROOT),L"Shell_TrayWnd")))peekLast=n; if(n-peekLast>700)peekEnd(bar); }
// ---- status ----
static IAudioEndpointVolume* ep; static DWORD epAt;
static IAudioEndpointVolume* vol(){
  DWORD n=GetTickCount(); if(ep&&n-epAt<3000)return ep; if(!ep&&epAt&&n-epAt<3000)return 0; epAt=n|1; if(ep){ep->Release();ep=0;}
  static IMMDeviceEnumerator* e; if(!e)CoCreateInstance(__uuidof(MMDeviceEnumerator),0,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),(void**)&e); IMMDevice* d=0; if(e&&SUCCEEDED(e->GetDefaultAudioEndpoint(eRender,eMultimedia,&d))&&d){ d->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_ALL,0,(void**)&ep); d->Release(); } return ep; }
bool pollFast(){ Status o=st; auto v=vol(); st.audio=v!=0; if(v){ float f=0; BOOL m=0; v->GetMasterVolumeLevelScalar(&f); v->GetMute(&m); st.vol=f; st.muted=m; } return fabsf(o.vol-st.vol)>.004f||o.muted!=st.muted||o.audio!=st.audio; }
void setVolume(float f){ auto v=vol(); if(v){ f=std::max(0.f,std::min(1.f,f)); v->SetMasterVolumeLevelScalar(f,0); if(f>0)v->SetMute(0,0); } pollFast(); }
void toggleMute(){ auto v=vol(); if(v)v->SetMute(!st.muted,0); pollFast(); }
bool pollSlow(){
  Status o=st;
  SYSTEM_POWER_STATUS p; if(GetSystemPowerStatus(&p)){ st.bat=(p.BatteryFlag&128)||p.BatteryLifePercent>100?-1:p.BatteryLifePercent; st.charging=p.ACLineStatus==1; }
  DWORD idx=0; st.net=GetBestInterface(0x08080808,&idx)==NO_ERROR;
  st.wifi=-1; st.ssid.clear(); static HANDLE wl; DWORD ver; if(!wl&&WlanOpenHandle(2,0,&ver,&wl))wl=0;
  WLAN_INTERFACE_INFO_LIST* il=0; if(wl){ DWORD r=WlanEnumInterfaces(wl,0,&il); if(r){ WlanCloseHandle(wl,0); wl=0; } }
  if(il){ for(DWORD i=0;i<il->dwNumberOfItems;i++) if(il->InterfaceInfo[i].isState==wlan_interface_state_connected){ WLAN_CONNECTION_ATTRIBUTES* a=0; DWORD sz=0; if(!WlanQueryInterface(wl,&il->InterfaceInfo[i].InterfaceGuid,wlan_intf_opcode_current_connection,0,&sz,(void**)&a,0)&&a){ st.wifi=a->wlanAssociationAttributes.wlanSignalQuality; auto&s=a->wlanAssociationAttributes.dot11Ssid; st.ssid=widen(string((char*)s.ucSSID,s.uSSIDLength)); WlanFreeMemory(a);} } WlanFreeMemory(il); }
  static ULONGLONG li,lt; FILETIME a,b,c; GetSystemTimes(&a,&b,&c); auto u=[](FILETIME f){return ((ULONGLONG)f.dwHighDateTime<<32)|f.dwLowDateTime;}; ULONGLONG id=u(a),tot=u(b)+u(c); if(lt&&tot>lt) st.cpu=std::max(0,std::min(100,(int)(100-(id-li)*100/(tot-lt)))); li=id;lt=tot;
  MEMORYSTATUSEX m={sizeof m}; GlobalMemoryStatusEx(&m); st.ram=m.dwMemoryLoad;
#ifdef BARSMITH_DEMO
  st.bat=63; st.charging=false; st.wifi=82; st.net=true; st.ssid=L"Home"; st.audio=true; st.vol=.5f; st.cpu=37; st.ram=61;
#endif
  return o.bat!=st.bat||o.charging!=st.charging||o.net!=st.net||o.wifi!=st.wifi||o.ssid!=st.ssid||o.cpu!=st.cpu||o.ram!=st.ram;
}
}
