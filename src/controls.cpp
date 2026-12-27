// The controls behind Barsmith's own Wi-Fi, volume and battery windows.
#include "app.h"
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <audiopolicy.h>
#include <wlanapi.h>
#ifndef WLAN_AVAILABLE_NETWORK_CONNECTED
#define WLAN_AVAILABLE_NETWORK_CONNECTED 1
#endif
#include <thread>
#include <mutex>
#include <atomic>
namespace net {
static std::mutex mx; static State st; static std::atomic<int> jobs{0};
State get(){ std::lock_guard<std::mutex> l(mx); State s=st; s.busy=jobs>0; return s; }
static void say(const wstring& m){ { std::lock_guard<std::mutex> l(mx); st.msg=m; } popRedraw(); }
struct Wl{ HANDLE h=0; GUID g={}; bool ok=false; WLAN_INTERFACE_STATE state=wlan_interface_state_not_ready; Wl(){ DWORD v; if(WlanOpenHandle(2,0,&v,&h)){h=0;return;} WLAN_INTERFACE_INFO_LIST* l=0; if(!WlanEnumInterfaces(h,0,&l)&&l){ if(l->dwNumberOfItems){ g=l->InterfaceInfo[0].InterfaceGuid; state=l->InterfaceInfo[0].isState; ok=true; } WlanFreeMemory(l);} } ~Wl(){ if(h)WlanCloseHandle(h,0); } };
static wstring ssidOf(const DOT11_SSID& s){ return widen(string((const char*)s.ucSSID,std::min<ULONG>(s.uSSIDLength,32))); }
static void read(){
  Wl w; State n; n.has=w.ok; if(w.ok){
    WLAN_RADIO_STATE* r=0; DWORD sz=0; if(!WlanQueryInterface(w.h,&w.g,wlan_intf_opcode_radio_state,0,&sz,(void**)&r,0)&&r){ if(r->dwNumberOfPhys){ n.radio=false; for(DWORD i=0;i<r->dwNumberOfPhys&&i<64;i++) if(r->PhyRadioState[i].dot11SoftwareRadioState==dot11_radio_state_on&&r->PhyRadioState[i].dot11HardwareRadioState==dot11_radio_state_on)n.radio=true; } WlanFreeMemory(r); }
    WLAN_AVAILABLE_NETWORK_LIST* l=0; DWORD e=WlanGetAvailableNetworkList(w.h,&w.g,0,0,&l); if(e==ERROR_ACCESS_DENIED)n.denied=true;
    if(!e&&l){ for(DWORD i=0;i<l->dwNumberOfItems;i++){ auto&a=l->Network[i]; Net t; t.ssid=ssidOf(a.dot11Ssid); if(t.ssid.empty())continue; t.profile=a.strProfileName; t.q=a.wlanSignalQuality; t.secure=a.bSecurityEnabled; t.on=a.dwFlags&WLAN_AVAILABLE_NETWORK_CONNECTED; t.auth=a.dot11DefaultAuthAlgorithm; bool dup=false; for(auto&x:n.list) if(x.ssid==t.ssid){ dup=true; x.on|=t.on; x.q=std::max(x.q,t.q); if(x.profile.empty())x.profile=t.profile; } if(!dup)n.list.push_back(t); } WlanFreeMemory(l); }
    std::sort(n.list.begin(),n.list.end(),[](const Net&a,const Net&b){ if(a.on!=b.on)return a.on; bool x=!a.profile.empty(),y=!b.profile.empty(); if(x!=y)return x; return a.q>b.q; }); }
#ifdef BARSMITH_DEMO
  n.has=n.radio=true; n.denied=false; n.list={{L"Home",L"Home",92,true,true,7},{L"Guest",L"Guest",61,false,false,1},{L"Neighbour 5G",L"",48,true,false,9},{L"Free WiFi",L"",22,false,false,1}};
#endif
  std::lock_guard<std::mutex> l(mx); n.msg=st.msg; st=n; }
static void job(std::function<void()> f){ jobs++; std::thread([f]{ f(); read(); jobs--; popRedraw(); }).detach(); }
void refresh(bool scan){ if(jobs>0)return; job([scan]{ if(scan){ read(); popRedraw(); Wl w; if(w.ok&&!WlanScan(w.h,&w.g,0,0,0))Sleep(3500); } }); }
static wstring esc(const wstring& s){ wstring o; for(wchar_t c:s){ if(c==L'&')o+=L"&amp;"; else if(c==L'<')o+=L"&lt;"; else if(c==L'>')o+=L"&gt;"; else if(c==L'"')o+=L"&quot;"; else o+=c; } return o; }
void connect(const Net& n,const wstring& pw){ say(L"Connecting to "+n.ssid+L"..."); job([n,pw]{
    Wl w; if(!w.ok){ say(L"Wi-Fi is not available"); return; } wstring prof=n.profile; bool made=false;
    if(prof.empty()||!pw.empty()){ wstring sec=n.secure?wstring(L"<authEncryption><authentication>")+(n.auth==9?L"WPA3SAE":n.auth==4?L"WPAPSK":L"WPA2PSK")+L"</authentication><encryption>AES</encryption><useOneX>false</useOneX></authEncryption><sharedKey><keyType>passPhrase</keyType><protected>false</protected><keyMaterial>"+esc(pw)+L"</keyMaterial></sharedKey>":L"<authEncryption><authentication>open</authentication><encryption>none</encryption><useOneX>false</useOneX></authEncryption>";
      wstring x=L"<?xml version=\"1.0\"?><WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\"><name>"+esc(n.ssid)+L"</name><SSIDConfig><SSID><name>"+esc(n.ssid)+L"</name></SSID></SSIDConfig><connectionType>ESS</connectionType><connectionMode>auto</connectionMode><MSM><security>"+sec+L"</security></MSM></WLANProfile>";
      DWORD why=0,e=WlanSetProfile(w.h,&w.g,0,x.c_str(),0,TRUE,0,&why); if(e)e=WlanSetProfile(w.h,&w.g,2,x.c_str(),0,TRUE,0,&why); if(e){ say(n.secure?L"That password was not accepted":L"Could not set up that network"); return; } made=prof.empty(); prof=n.ssid; }
    WLAN_CONNECTION_PARAMETERS p={}; p.wlanConnectionMode=wlan_connection_mode_profile; p.strProfile=prof.c_str(); p.dot11BssType=dot11_BSS_type_any; bool ok=false; if(!WlanConnect(w.h,&w.g,&p,0)) for(int i=0;i<24&&!ok;i++){ Sleep(500); Wl q; if(i>1&&q.ok&&q.state==wlan_interface_state_connected){ WLAN_CONNECTION_ATTRIBUTES* a=0; DWORD sz=0; if(!WlanQueryInterface(q.h,&q.g,wlan_intf_opcode_current_connection,0,&sz,(void**)&a,0)&&a){ ok=ssidOf(a->wlanAssociationAttributes.dot11Ssid)==n.ssid; WlanFreeMemory(a);} } }
    if(!ok&&made)WlanDeleteProfile(w.h,&w.g,prof.c_str(),0); say(ok?L"":n.secure?L"Could not connect. Check the password":L"Could not connect"); }); }
void disconnect(){ say(L""); job([]{ Wl w; if(w.ok)WlanDisconnect(w.h,&w.g,0); Sleep(600); }); }
void setRadio(bool on){ say(L""); job([on]{ Wl w; if(!w.ok)return; WLAN_RADIO_STATE* r=0; DWORD sz=0,e=1; if(!WlanQueryInterface(w.h,&w.g,wlan_intf_opcode_radio_state,0,&sz,(void**)&r,0)&&r){ e=0; for(DWORD i=0;i<r->dwNumberOfPhys&&i<64;i++){ WLAN_PHY_RADIO_STATE p=r->PhyRadioState[i]; p.dot11SoftwareRadioState=on?dot11_radio_state_on:dot11_radio_state_off; e|=WlanSetInterface(w.h,&w.g,wlan_intf_opcode_radio_state,sizeof p,&p,0); } WlanFreeMemory(r);} if(e)say(L"Windows would not let Barsmith switch Wi-Fi"); Sleep(on?2500:700); }); }
}
namespace audio {
vector<Dev> devs; vector<Ses> sess;
struct DECLSPEC_UUID("f8679f50-850a-41cf-9c72-430f290290c8") IPolicyConfig:public IUnknown{ virtual HRESULT WINAPI a1()=0; virtual HRESULT WINAPI a2()=0; virtual HRESULT WINAPI a3()=0; virtual HRESULT WINAPI a4()=0; virtual HRESULT WINAPI a5()=0; virtual HRESULT WINAPI a6()=0; virtual HRESULT WINAPI a7()=0; virtual HRESULT WINAPI a8()=0; virtual HRESULT WINAPI a9()=0; virtual HRESULT WINAPI a10()=0; virtual HRESULT WINAPI SetDefaultEndpoint(PCWSTR,ERole)=0; virtual HRESULT WINAPI SetEndpointVisibility(PCWSTR,INT)=0; };
static const PROPERTYKEY kName={{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14};
void load(){
#ifdef BARSMITH_DEMO
  devs={{L"a",L"Speakers (Realtek Audio)",true},{L"b",L"Headphones (Bluetooth)",false}}; return;
#endif
  for(auto&s:sess)((ISimpleAudioVolume*)s.v)->Release(); sess.clear(); devs.clear(); IMMDeviceEnumerator* e=0; CoCreateInstance(__uuidof(MMDeviceEnumerator),0,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),(void**)&e); if(!e)return; IMMDevice* d=0; wstring def; LPWSTR id=0;
  if(SUCCEEDED(e->GetDefaultAudioEndpoint(eRender,eMultimedia,&d))&&d){ if(SUCCEEDED(d->GetId(&id))){ def=id; CoTaskMemFree(id);} IAudioSessionManager2* m=0; d->Activate(__uuidof(IAudioSessionManager2),CLSCTX_ALL,0,(void**)&m); IAudioSessionEnumerator* en=0; if(m)m->GetSessionEnumerator(&en); int n=0; if(en)en->GetCount(&n);
    for(int i=0;i<n;i++){ IAudioSessionControl* c=0; en->GetSession(i,&c); if(!c)continue; IAudioSessionControl2* c2=0; ISimpleAudioVolume* v=0; c->QueryInterface(__uuidof(IAudioSessionControl2),(void**)&c2); c->QueryInterface(__uuidof(ISimpleAudioVolume),(void**)&v); AudioSessionState st=AudioSessionStateExpired; c->GetState(&st);
      if(c2&&v&&st!=AudioSessionStateExpired){ Ses s; DWORD pid=0; c2->GetProcessId(&pid); if(c2->IsSystemSoundsSession()==S_OK)s.name=L"System sounds"; else { HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,0,pid); wchar_t b[1024]; DWORD z=1024; if(p){ if(QueryFullProcessImageNameW(p,0,b,&z))s.name=exeName(b); CloseHandle(p);} }
        bool dup=false; for(auto&x:sess)if(x.name==s.name)dup=true; if(!s.name.empty()&&!dup){ BOOL mu=0; v->GetMasterVolume(&s.vol); v->GetMute(&mu); s.mute=mu; s.v=v; v=0; sess.push_back(s);} } if(v)v->Release(); if(c2)c2->Release(); c->Release(); }
    if(en)en->Release(); if(m)m->Release(); d->Release(); }
  IMMDeviceCollection* col=0; if(SUCCEEDED(e->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,&col))&&col){ UINT n=0; col->GetCount(&n); for(UINT i=0;i<n;i++){ IMMDevice* q=0; col->Item(i,&q); if(!q)continue; Dev v; if(SUCCEEDED(q->GetId(&id))){ v.id=id; CoTaskMemFree(id);} v.on=v.id==def; IPropertyStore* ps=0; q->OpenPropertyStore(STGM_READ,&ps); if(ps){ PROPVARIANT p; PropVariantInit(&p); if(SUCCEEDED(ps->GetValue(kName,&p))&&p.vt==VT_LPWSTR)v.name=p.pwszVal; PropVariantClear(&p); ps->Release(); } devs.push_back(v); q->Release(); } col->Release(); } e->Release(); }
void use(const wstring& id){ static const CLSID c={0x870af99c,0x171d,0x4f9e,{0xaf,0x0d,0xe6,0x3d,0xf4,0x0c,0x2b,0xc9}}; static const IID ii={0xf8679f50,0x850a,0x41cf,{0x9c,0x72,0x43,0x0f,0x29,0x02,0x90,0xc8}}; IPolicyConfig* p=0; if(SUCCEEDED(CoCreateInstance(c,0,CLSCTX_ALL,ii,(void**)&p))&&p){ p->SetDefaultEndpoint(id.c_str(),eConsole); p->SetDefaultEndpoint(id.c_str(),eMultimedia); p->SetDefaultEndpoint(id.c_str(),eCommunications); p->Release(); } shell::audioReset(); shell::pollFast(); load(); }
void setSes(size_t i,float v){ auto&s=sess[i]; s.vol=v; ((ISimpleAudioVolume*)s.v)->SetMasterVolume(v,0); if(s.mute&&v>0){ s.mute=false; ((ISimpleAudioVolume*)s.v)->SetMute(0,0);} }
void muteSes(size_t i){ auto&s=sess[i]; s.mute=!s.mute; ((ISimpleAudioVolume*)s.v)->SetMute(s.mute,0); }
}
namespace power {
static const GUID G[3]={{0x961cc777,0x2547,0x4f9d,{0x81,0x74,0x7d,0x86,0x18,0x1b,0x8a,0x7a}},{},{0xded574b5,0x45a0,0x4f42,{0x87,0x37,0x46,0x34,0x5c,0x09,0xc2,0x38}}};
static HMODULE pp(){ static HMODULE m=LoadLibraryW(L"powrprof.dll"); return m; }
int mode(){
#ifdef BARSMITH_DEMO
  return 1;
#endif
  typedef DWORD(WINAPI*F)(GUID*); auto f=(F)(void*)GetProcAddress(pp(),"PowerGetEffectiveOverlayScheme"); GUID g={}; if(!f||f(&g))return -1; for(int i=0;i<3;i++)if(g==G[i])return i; return 1; }
void setMode(int i){ typedef DWORD(WINAPI*F)(GUID); auto f=(F)(void*)GetProcAddress(pp(),"PowerSetActiveOverlayScheme"); if(f)f(G[i]); }
struct Br{ BYTE policy,ac,dc; }; static HANDLE lcd(){ return CreateFileW(L"\\\\.\\LCD",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,0,0); }
int brightness(){
#ifdef BARSMITH_DEMO
  return 70;
#endif
  HANDLE h=lcd(); if(h==INVALID_HANDLE_VALUE)return -1; Br b={}; DWORD n=0; bool ok=DeviceIoControl(h,0x230498,0,0,&b,sizeof b,&n,0)&&n; CloseHandle(h); if(!ok)return -1; int v=b.policy==2?b.dc:b.policy==1?b.ac:std::max(b.ac,b.dc); return v>100?-1:v; }
void setBrightness(int v){ HANDLE h=lcd(); if(h==INVALID_HANDLE_VALUE)return; Br b={3,(BYTE)v,(BYTE)v}; DWORD n; DeviceIoControl(h,0x23049C,&b,sizeof b,0,0,&n,0); CloseHandle(h); }
// Brightness runs on its own thread because Windows can take a moment to answer.
static std::atomic<int> lvl{-2},goal{-1}; static HANDLE wake;
static DWORD WINAPI lvlRun(void*){ CoInitializeEx(0,COINIT_MULTITHREADED); for(;;){ WaitForSingleObject(wake,INFINITE); int g=goal.exchange(-1);
#ifdef BARSMITH_DEMO
    lvl=g>=0?g:lvl<0?70:lvl.load(); popRedraw(); continue;
#endif
    if(g>=0){ if(!wmiSetBrightness(g))setBrightness(g); } else { int v=wmiBrightness(); if(v<0)v=brightness(); lvl=v; popRedraw(); barInvalidate(); } } }
void refreshLevel(){ if(!wake){ wake=CreateEventW(0,FALSE,FALSE,0); HANDLE t=CreateThread(0,0,lvlRun,0,0,0); if(t)CloseHandle(t); } SetEvent(wake); }
int level(){ if(lvl==-2){ lvl=-1; refreshLevel(); } return lvl; } void want(int v){ if(lvl<0)return; v=std::max(1,std::min(100,v)); lvl=v; goal=v; refreshLevel(); }
int minutesLeft(){ SYSTEM_POWER_STATUS p; return GetSystemPowerStatus(&p)&&p.ACLineStatus!=1&&p.BatteryLifeTime!=(DWORD)-1?p.BatteryLifeTime/60:-1; }
}
