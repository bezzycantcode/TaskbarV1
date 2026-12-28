// Measures the PC for the system tiles and does the jobs behind their buttons. Nothing here waits on the UI thread.
#include <winsock2.h>
#include <ws2tcpip.h>
#include "sysinfo.h"
#include <iphlpapi.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <wlanapi.h>
#include <asyncinfo.h>
#include <mutex>
#include <thread>
namespace sys {
static std::mutex mx; static std::shared_ptr<Snap> cur=std::make_shared<Snap>(); static HANDLE wake=0;
static const int N=7; static std::atomic<ULONGLONG> asked[N]; static std::atomic<ULONGLONG> due[N],hold[N]; // hold = a button was just pressed: believe it and do not measure until then
SnapP get(){ std::lock_guard<std::mutex> l(mx); return cur; }
template<class F> static void change(F f){ std::lock_guard<std::mutex> l(mx); auto n=std::make_shared<Snap>(*cur); f(*n); n->ver++; cur=n; }
static ULONGLONG now(){ return GetTickCount64(); }
static void job(std::function<void()> f){ std::thread([f]{ CoInitializeEx(0,COINIT_APARTMENTTHREADED); f(); CoUninitialize(); popRedraw(); }).detach(); }
static void again(int bit){ for(int i=0;i<N;i++)if(bit>>i&1)due[i]=0; if(wake)SetEvent(wake); }
static wstring lower(wstring s){ if(!s.empty())CharLowerBuffW(&s[0],s.size()); return s; }
static std::mutex sayMx; static wstring sayT; static ULONGLONG sayAt=0;
void say(const wstring& t){ { std::lock_guard<std::mutex> l(sayMx); sayT=t; sayAt=now(); } popRedraw(); } wstring word(){ std::lock_guard<std::mutex> l(sayMx); return now()-sayAt<6000?sayT:L""; }
// ---- words ----
wstring size(unsigned long long b){ const wchar_t* u[]={L"bytes",L"KB",L"MB",L"GB",L"TB"}; double v=(double)b; int i=0; while(v>=999.5&&i<4){ v/=1024; i++; } wchar_t t[40]; swprintf(t,40,i&&v<9.95?L"%.1f %ls":L"%.0f %ls",v,u[i]); return t; }
wstring speed(float b){ if(b<1024)return b>0?L"1 KB/s":L"0 KB/s"; return size((unsigned long long)b)+L"/s"; }
wstring percent(float p){ wchar_t t[24]; swprintf(t,24,p>=9.95f||p<.05f?L"%.0f%%":L"%.1f%%",p); return t; }
wstring upFor(){ ULONGLONG u=GetTickCount64()/60000; auto n=[](ULONGLONG v){ return std::to_wstring(v); }; return (u>=1440?n(u/1440)+L" d ":L"")+(u>=60?n(u/60%24)+L" h ":L"")+(u<1440?n(u%60)+L" min":L""); }
// ---- processor and memory ----
static void addTo(vector<float>& v,float f,int max=60){ v.push_back(f); if((int)v.size()>max)v.erase(v.begin(),v.begin()+(v.size()-max)); }
static void cpu(){
  static ULONGLONG li,lt,at; FILETIME a,b,c; auto u=[](FILETIME f){ return ((ULONGLONG)f.dwHighDateTime<<32)|f.dwLowDateTime; }; GetSystemTimes(&a,&b,&c); ULONGLONG id=u(a),tot=u(b)+u(c),t=now(); if(at&&t-at<400)return; bool fresh=!at||t-at>5000; int p=-1; if(lt&&tot>lt)p=std::max(0,std::min(100,(int)(100-(id-li)*100.0/(tot-lt)+.5))); li=id; lt=tot; at=t;
  MEMORYSTATUSEX m={sizeof m}; GlobalMemoryStatusEx(&m); static int cores=std::max(1,(int)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)); change([&](Snap& s){ if(fresh){ s.cpus.clear(); s.rams.clear(); } s.cores=cores; if(p>=0){ s.cpu=p; addTo(s.cpus,(float)p); } s.ram=m.dwMemoryLoad; s.memAll=m.ullTotalPhys; s.memUsed=m.ullTotalPhys-m.ullAvailPhys; addTo(s.rams,(float)s.ram); }); if(fresh)due[0]=now()+500; }
// ---- apps ---- one call gives every process with its times and memory; names and paths are looked up once and kept
struct Raw{ ULONG next,threads; LONGLONG ownMem; ULONG hard,peakThreads; ULONGLONG cycles; LONGLONG born,user,kernel; USHORT nl,nm; wchar_t* name; LONG pri; HANDLE pid,parent; ULONG handles,session; ULONG_PTR key; SIZE_T peakVirt,virt; ULONG faults; SIZE_T peakSet,set; }; // SYSTEM_PROCESS_INFORMATION
struct Seen{ LONGLONG born=0,used=0; wstring path,file; bool mark=false; }; static std::map<DWORD,Seen> seen;
struct Pid{ DWORD id; LONGLONG born; }; static std::map<wstring,vector<Pid>> groups; // under mx; what "End" ends
static wstring nameOf(const wstring& path,const wstring& file){
  static std::map<wstring,wstring> known; wstring k=lower(path.empty()?file:path); auto i=known.find(k); if(i!=known.end())return i->second; wstring out,f=lower(file); if(f==L"svchost.exe")out=L"Windows services"; else if(f==L"dwm.exe")out=L"Windows desktop"; else if(f==L"system"||f==L"registry"||f==L"secure system")out=L"Windows"; else if(f==L"memory compression")out=L"Compressed memory"; else if(f==L"msmpeng.exe")out=L"Microsoft Defender"; else if(f==L"csrss.exe")out=L"Windows (core)";
  if(out.empty()&&!path.empty()){ DWORD z,n=GetFileVersionInfoSizeW(path.c_str(),&z); vector<BYTE> b(n); struct LP{ WORD l,c; }*t; UINT tl=0,sl=0; wchar_t* s=0; if(n&&GetFileVersionInfoW(path.c_str(),0,n,b.data())&&VerQueryValueW(b.data(),L"\\VarFileInfo\\Translation",(void**)&t,&tl)&&tl>=4)for(auto q:{L"FileDescription",L"ProductName"}){ wchar_t w[80]; swprintf(w,80,L"\\StringFileInfo\\%04x%04x\\%ls",t->l,t->c,q); if(VerQueryValueW(b.data(),w,(void**)&s,&sl)&&s&&sl>1&&*s){ out=s; break; } } }
  while(!out.empty()&&iswspace(out.back()))out.pop_back(); if(out.empty()){ out=file; if(out.size()>4&&lower(out.substr(out.size()-4))==L".exe")out.resize(out.size()-4); if(!out.empty())CharUpperBuffW(&out[0],1); } if(known.size()>2000)known.clear(); return known[k]=out; }
static bool mayEnd(const wstring& file){ static const wchar_t* no[]={L"svchost.exe",L"csrss.exe",L"wininit.exe",L"winlogon.exe",L"services.exe",L"lsass.exe",L"lsaiso.exe",L"smss.exe",L"dwm.exe",L"system",L"registry",L"secure system",L"memory compression",L"memcompression",L"vmmem",L"sihost.exe",L"fontdrvhost.exe",L"explorer.exe",L"logonui.exe",L"msmpeng.exe",L"ctfmon.exe",L"taskhostw.exe",L"runtimebroker.exe",L"spoolsv.exe",L"audiodg.exe",L"conhost.exe",L"rpcss.exe",L"plugplay.exe",L"winedevice.exe"}; wstring f=lower(file); for(auto n:no)if(f==n)return false; return true; }
static void procs(){
  typedef LONG(WINAPI*Q)(int,void*,ULONG,ULONG*); static Q q=(Q)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtQuerySystemInformation"); static vector<BYTE> buf(512*1024); ULONG got=0; LONG r=-1; if(!q)return; for(int i=0;i<4;i++){ r=q(5,buf.data(),(ULONG)buf.size(),&got); if(r!=(LONG)0xC0000004)break; buf.resize(std::max<size_t>(got+128*1024,buf.size()*2)); } if(r<0)return;
  static LONGLONG at; static DWORD me=GetCurrentProcessId(),mine=[]{ DWORD s=0; ProcessIdToSessionId(GetCurrentProcessId(),&s); return s; }(); FILETIME ft; GetSystemTimeAsFileTime(&ft); LONGLONG t=((LONGLONG)ft.dwHighDateTime<<32)|ft.dwLowDateTime,wall=t-at; bool fresh=!at||wall<=0||wall>80000000; at=t; double all=(double)wall*std::max(1,(int)get()->cores); for(auto&s:seen)s.second.mark=false;
  std::map<wstring,Proc> g; std::map<wstring,vector<Pid>> gp; std::map<wstring,wstring> files; BYTE* p=buf.data(),*last=p+buf.size()-sizeof(Raw);
  for(;p<=last;){ Raw& w=*(Raw*)p; DWORD id=(DWORD)(ULONG_PTR)w.pid; if(id){ auto& s=seen[id]; LONGLONG used=w.user+w.kernel; bool had=s.born==w.born&&(s.used||!s.file.empty()); if(!had){ s=Seen(); s.born=w.born; if(w.name)s.file.assign(w.name,w.nl/2); if(s.file.empty())s.file=L"System"; HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,0,id); if(h){ wchar_t b[1024]; DWORD n=1024; if(QueryFullProcessImageNameW(h,0,b,&n))s.path=b; CloseHandle(h); } }
      wstring k=lower(s.path.empty()?s.file:s.path); auto& o=g[k]; if(o.key.empty()){ o.key=k; o.path=s.path; o.end=true; files[k]=s.file; } if(!fresh&&had&&used>s.used)o.cpu+=(float)((used-s.used)*100.0/all); o.mem+=w.ownMem>0?w.ownMem:w.set; if(id==me||id==4||w.session!=mine||!mayEnd(s.file))o.end=false; gp[k].push_back({id,w.born}); s.used=used; s.mark=true; }
    if(!w.next)break; p+=w.next; }
  for(auto i=seen.begin();i!=seen.end();)if(i->second.mark)++i; else i=seen.erase(i);
  vector<Proc> v; for(auto&x:g)v.push_back(x.second); auto top=[&](bool mem){ size_t n=std::min<size_t>(8,v.size()); std::partial_sort(v.begin(),v.begin()+n,v.end(),[mem](const Proc&a,const Proc&b){ return mem||a.cpu==b.cpu?a.mem>b.mem:a.cpu>b.cpu; }); vector<Proc> o(v.begin(),v.begin()+n); for(auto&x:o){ x.name=nameOf(x.path,files[x.key]); x.cpu=std::min(100.f,x.cpu); } return o; }; auto c=top(false),m=top(true); if(fresh)due[1]=now()+700;
  { std::lock_guard<std::mutex> l(mx); groups.swap(gp); } change([&](Snap& s){ if(!fresh||!s.procs)s.byCpu=c; s.byMem=m; s.procs=true; }); }
void endApp(const wstring& key,const wstring& name){ job([key,name]{ vector<Pid> v; { std::lock_guard<std::mutex> l(mx); auto i=groups.find(key); if(i!=groups.end())v=i->second; } int bad=0; for(auto&p:v){ if(p.id==GetCurrentProcessId())continue; HANDLE h=OpenProcess(PROCESS_TERMINATE|PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,0,p.id); if(!h){ if(GetLastError()!=ERROR_INVALID_PARAMETER)bad++; continue; } FILETIME a={},b,c,d; GetProcessTimes(h,&a,&b,&c,&d); LONGLONG born=((LONGLONG)a.dwHighDateTime<<32)|a.dwLowDateTime; // the number may belong to another program by now
      if(born==p.born&&!TerminateProcess(h,1)&&WaitForSingleObject(h,0)!=WAIT_OBJECT_0)bad++; CloseHandle(h); } say(bad?L"Windows would not let Barsmith end "+name:name+L" was ended"); Sleep(300); again(PROC); }); }
// ---- drives ---- network drives are only listed: asking one that is gone can hang for a minute
static void drives(){
  wchar_t win[MAX_PATH]=L"C:\\"; GetSystemWindowsDirectoryW(win,MAX_PATH); vector<Drive> v; DWORD m=GetLogicalDrives(); for(int i=0;i<26;i++)if(m>>i&1){ wchar_t r[]={(wchar_t)(L'A'+i),L':',L'\\',0}; UINT t=GetDriveTypeW(r); if(t!=DRIVE_FIXED&&t!=DRIVE_REMOVABLE&&t!=DRIVE_REMOTE&&t!=DRIVE_RAMDISK)continue; Drive d; d.root=r; d.sys=towupper(win[0])==r[0]; d.remote=t==DRIVE_REMOTE; wstring n=d.remote?L"Network drive":t==DRIVE_REMOVABLE?L"Removable drive":L"Local disk"; if(!d.remote){ ULARGE_INTEGER a={},b={}; if(!GetDiskFreeSpaceExW(r,&a,&b,0)||!b.QuadPart)continue; d.free=a.QuadPart; d.total=b.QuadPart; wchar_t l[80]=L""; if(GetVolumeInformationW(r,l,80,0,0,0,0,0)&&*l)n=l; } d.name=n+L" ("+wstring(r,2)+L")"; v.push_back(d); }
  std::stable_sort(v.begin(),v.end(),[](const Drive&a,const Drive&b){ return a.sys>b.sys; }); change([&](Snap& s){ s.drives=v; }); }
// ---- internet ----
static void internet(){
  static ULONGLONG at,li,lo,ipAt; static DWORD was; static wstring ip; DWORD idx=0; if(GetBestInterface(0x08080808,&idx))idx=0; MIB_IF_ROW2 r={}; r.InterfaceIndex=idx; ULONGLONG t=now(); if(!idx||GetIfEntry2(&r)){ at=0; change([](Snap& s){ s.net=false; s.down=s.up=0; addTo(s.downs,0); addTo(s.ups,0); }); return; }
  if(at&&t-at<400)return; bool same=at&&was==idx&&r.InOctets>=li&&r.OutOctets>=lo,fresh=!at||t-at>5000; ULONGLONG di=same?r.InOctets-li:0,dn=same?r.OutOctets-lo:0; float sec=(t-at)/1000.f; if(was!=idx||t-ipAt>15000){ ipAt=t; ip=L""; ULONG z=0; GetIpAddrTable(0,&z,0); vector<BYTE> b(z+sizeof(MIB_IPADDRROW)*4); z=(ULONG)b.size(); auto a=(MIB_IPADDRTABLE*)b.data(); if(!GetIpAddrTable(a,&z,0))for(DWORD i=0;i<a->dwNumEntries;i++)if(a->table[i].dwIndex==idx&&a->table[i].dwAddr){ BYTE* q=(BYTE*)&a->table[i].dwAddr; wchar_t w[20]; swprintf(w,20,L"%d.%d.%d.%d",q[0],q[1],q[2],q[3]); ip=w; break; } }
  was=idx; at=t; li=r.InOctets; lo=r.OutOctets; r.Alias[IF_MAX_STRING_SIZE]=r.Description[IF_MAX_STRING_SIZE]=0; change([&](Snap& s){ if(fresh){ s.downs.clear(); s.ups.clear(); } if(s.since.empty()){ wchar_t w[40]=L""; SYSTEMTIME c; GetLocalTime(&c); GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT,TIME_NOSECONDS,&c,cfg.clock24?L"HH:mm":L"h:mm tt",w,40); s.since=w; } s.net=true; s.gotDown+=di; s.gotUp+=dn; s.down=same&&!fresh?di/sec:0; s.up=same&&!fresh?dn/sec:0; addTo(s.downs,s.down); addTo(s.ups,s.up); s.ip=ip; s.adapter=r.Alias; s.device=r.Description; }); }
// ---- microphone ---- Windows can have one for calls and one for the rest; both are switched, and "muted" means both are
template<class F> static int mics(F f){ static const ERole roles[]={eConsole,eCommunications}; IMMDeviceEnumerator* e=0; CoCreateInstance(__uuidof(MMDeviceEnumerator),0,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),(void**)&e); int n=0; if(e){ for(auto r:roles){ IMMDevice* d=0; if(FAILED(e->GetDefaultAudioEndpoint(eCapture,r,&d))||!d)continue; IAudioEndpointVolume* v=0; d->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_ALL,0,(void**)&v); d->Release(); if(v){ f(v); v->Release(); n++; } } e->Release(); } return n; }
static void mic(){
#ifdef BARSMITH_DEMO
  change([](Snap& s){ s.mic=true; }); return;
#endif
  bool all=true; int n=mics([&](IAudioEndpointVolume* v){ BOOL m=0; v->GetMute(&m); if(!m)all=false; }); auto o=get(); if(o->mic!=(n>0)||o->muted!=(n>0&&all))change([&](Snap& s){ s.mic=n>0; s.muted=n>0&&all; }); }
void setMic(bool m){ change([m](Snap& s){ s.muted=m; }); hold[4]=now()+700; job([m]{ mics([m](IAudioEndpointVolume* v){ v->SetMute(m,0); }); }); }
// ---- recycle bin ----
static std::atomic<bool> demoEmptied{false}; // the demo's bin was emptied
static void bin(){ SHQUERYRBINFO q={sizeof q}; ULONGLONG t=now(); HRESULT r=SHQueryRecycleBinW(0,&q); if(FAILED(r)){ q.i64NumItems=q.i64Size=0; }
#ifdef BARSMITH_DEMO
  static int left=12; if(demoEmptied.exchange(false))left=0; q.i64NumItems=left; q.i64Size=left*31000000LL;
#endif
  auto o=get(); if(o->binItems!=q.i64NumItems||o->binBytes!=q.i64Size)change([&](Snap& s){ s.binItems=q.i64NumItems; s.binBytes=q.i64Size; }); due[5]=now()+std::max<ULONGLONG>(4000,(now()-t)*200); } // a huge bin is slow to count: look less often
void emptyBin(){ job([]{ HRESULT r=SHEmptyRecycleBinW(0,0,SHERB_NOCONFIRMATION|SHERB_NOPROGRESSUI|SHERB_NOSOUND); demoEmptied=true; say(SUCCEEDED(r)||r==E_UNEXPECTED?L"Recycle bin emptied":L"Some of it could not be deleted"); again(BIN|DRIVES); }); }
void openBin(){ job([]{ ShellExecuteW(0,0,L"shell:RecycleBinFolder",0,0,SW_SHOWNORMAL); }); }
// ---- Bluetooth ---- only WinRT can switch it, and MinGW has no headers for that, so the calls are made by vtable slot (numbers and ids from Microsoft's metadata)
typedef void* HStr; struct Rt{ bool ok=false; HRESULT(WINAPI*init)(int)=0,(WINAPI*factory)(HStr,REFIID,void**)=0,(WINAPI*make)(const wchar_t*,UINT32,HStr*)=0,(WINAPI*del)(HStr)=0; };
static const Rt& rt(){ static const Rt r=[]{ Rt r; HMODULE m=LoadLibraryExW(L"combase.dll",0,LOAD_LIBRARY_SEARCH_SYSTEM32); auto f=[&](const char* n,auto& p){ p=m?(typename std::remove_reference<decltype(p)>::type)(void*)GetProcAddress(m,n):0; return p!=0; }; r.ok=f("RoInitialize",r.init)&&f("RoGetActivationFactory",r.factory)&&f("WindowsCreateString",r.make)&&f("WindowsDeleteString",r.del); return r; }(); return r; }
template<class... A> static HRESULT call(IUnknown* p,int slot,A... a){ return ((HRESULT(WINAPI*)(void*,A...))(*(void***)p)[slot])(p,a...); }
static bool waitFor(IUnknown* op,int ms){ static const GUID id={0x36,0,0,{0xc0,0,0,0,0,0,0,0x46}}; IAsyncInfo* a=0; if(FAILED(op->QueryInterface(id,(void**)&a))||!a)return false; ULONGLONG end=now()+ms; int s=0; for(;;){ AsyncStatus q=(AsyncStatus)3; if(FAILED(a->get_Status(&q)))q=(AsyncStatus)3; s=(int)q; if(s||now()>end)break; Sleep(5); } if(!s)a->Cancel(); a->Release(); return s==1; }
template<class F> static bool radios(F f,bool ask=false){ // calls f with every Bluetooth radio; false = could not look
  static const GUID stat={0x5fb6a12e,0x67cb,0x46ae,{0xaa,0xe9,0x65,0x91,0x9f,0x86,0xef,0xf4}},rad={0x252118df,0xb33e,0x416a,{0x87,0x5f,0x1c,0xf3,0x8a,0xe2,0xd8,0x3e}}; if(!rt().ok)return false; HStr n=0; const wchar_t* c=L"Windows.Devices.Radios.Radio"; rt().make(c,(UINT32)wcslen(c),&n); IUnknown* s=0,*op=0,*list=0; bool ok=false; if(SUCCEEDED(rt().factory(n,stat,(void**)&s))&&s&&ask&&SUCCEEDED(call(s,9,(void**)&op))&&op){ waitFor(op,4000); op->Release(); op=0; } if(s&&SUCCEEDED(call(s,6,(void**)&op))&&op&&waitFor(op,4000)&&SUCCEEDED(call(op,8,(void**)&list))&&list){ ok=true; UINT32 k=0; call(list,7,&k); for(UINT32 i=0;i<k&&i<32;i++){ IUnknown* o=0,*r=0; if(FAILED(call(list,6,i,(void**)&o))||!o)continue; if(SUCCEEDED(o->QueryInterface(rad,(void**)&r))&&r){ int kind=0; if(SUCCEEDED(call(r,11,&kind))&&kind==3)f(r); r->Release(); } o->Release(); } }
  if(list)list->Release(); if(op)op->Release(); if(s)s->Release(); if(n)rt().del(n); return ok; }
static void bluetooth(){
  static vector<IUnknown*> mine; static ULONGLONG lookAt; if(!mine.empty()||now()>lookAt){ bool lost=false,on=false; for(auto r:mine){ int st=0; if(FAILED(call(r,9,&st))||!st)lost=true; if(st==1)on=true; } if(mine.empty()||lost){ for(auto r:mine)r->Release(); mine.clear(); on=false; lookAt=now()+60000; radios([&](IUnknown* r){ r->AddRef(); mine.push_back(r); int st=0; call(r,9,&st); if(st==1)on=true; }); } if(now()>hold[6])change([&](Snap& s){ s.bt=!mine.empty(); s.btOn=on; }); } }
void setBt(bool on){ change([on](Snap& s){ s.btOn=on; }); hold[6]=now()+3500; std::thread([on]{
#ifndef BARSMITH_DEMO
    if(rt().ok)rt().init(1); bool ok=true; radios([&](IUnknown* r){ IUnknown* op=0; int res=0; if(FAILED(call(r,6,on?1:2,(void**)&op))||!op){ ok=false; return; } if(!waitFor(op,8000)||FAILED(call(op,8,&res))||res!=1)ok=false; op->Release(); },true); if(!ok)say(L"Windows would not let Barsmith switch Bluetooth"); hold[6]=0; again(QUICK);
#endif
  }).detach(); }
// ---- Wi-Fi radio, dark mode ----
static const wchar_t* kTheme=L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
static void quick(){
  bool has=false,on=false;
#ifdef BARSMITH_DEMO
  has=true; change([](Snap& s){ if(!s.bt){ s.bt=true; s.btOn=true; } if(!s.wifi){ s.wifi=s.wifiOn=true; } }); on=get()->wifiOn;
#else
  static HANDLE wl; DWORD ver; if(!wl&&WlanOpenHandle(2,0,&ver,&wl))wl=0; WLAN_INTERFACE_INFO_LIST* il=0; if(wl&&WlanEnumInterfaces(wl,0,&il)){ WlanCloseHandle(wl,0); wl=0; il=0; } if(il){ if(il->dwNumberOfItems){ has=true; WLAN_RADIO_STATE* r=0; DWORD z=0; if(!WlanQueryInterface(wl,&il->InterfaceInfo[0].InterfaceGuid,wlan_intf_opcode_radio_state,0,&z,(void**)&r,0)&&r){ for(DWORD i=0;i<r->dwNumberOfPhys&&i<64;i++)if(r->PhyRadioState[i].dot11SoftwareRadioState==dot11_radio_state_on&&r->PhyRadioState[i].dot11HardwareRadioState==dot11_radio_state_on)on=true; WlanFreeMemory(r); } } WlanFreeMemory(il); }
  static ULONGLONG btAt; if(now()>btAt){ btAt=now()+4000; bluetooth(); }
#endif
  DWORD light=1,z=4; RegGetValueW(HKEY_CURRENT_USER,kTheme,L"AppsUseLightTheme",RRF_RT_REG_DWORD,0,&light,&z); static std::atomic<ULONGLONG>& h=hold[3]; auto o=get(); if(o->wifi!=has||o->dark!=!light||(o->wifiOn!=on&&now()>h))change([&](Snap& s){ s.wifi=has; if(now()>h)s.wifiOn=on; s.dark=!light; }); }
void setWifi(bool on){ change([on](Snap& s){ s.wifiOn=on; }); hold[3]=now()+4000; net::setRadio(on); } // hold[3]: the network speed needs none of its own
void setDark(bool on){ change([on](Snap& s){ s.dark=on; }); job([on]{ DWORD v=!on; for(auto n:{L"AppsUseLightTheme",L"SystemUsesLightTheme"})RegSetKeyValueW(HKEY_CURRENT_USER,kTheme,n,REG_DWORD,&v,4); DWORD_PTR r; for(UINT m:{(UINT)WM_SETTINGCHANGE,(UINT)WM_THEMECHANGED})SendMessageTimeoutW(HWND_BROADCAST,m,0,m==WM_SETTINGCHANGE?(LPARAM)L"ImmersiveColorSet":0,SMTO_ABORTIFHUNG|SMTO_NOTIMEOUTIFNOTHUNG,500,&r); }); }
static bool up=false; bool awake(){ return up; } void setAwake(bool on){ up=on; SetThreadExecutionState(on?ES_CONTINUOUS|ES_SYSTEM_REQUIRED|ES_DISPLAY_REQUIRED:ES_CONTINUOUS); } // belongs to the UI thread, so it ends with Barsmith
// ---- lock, sleep and the rest ----
void doPower(int w){ job([w]{ if(w==0)LockWorkStation(); else if(w==1){ typedef BOOLEAN(WINAPI*F)(BOOLEAN,BOOLEAN,BOOLEAN); HMODULE m=LoadLibraryExW(L"powrprof.dll",0,LOAD_LIBRARY_SEARCH_SYSTEM32); F f=m?(F)(void*)GetProcAddress(m,"SetSuspendState"):0; if(f)f(FALSE,FALSE,FALSE); } else if(w==4)ExitWindowsEx(EWX_LOGOFF,SHTDN_REASON_FLAG_PLANNED); else ShellExecuteW(0,0,L"shutdown.exe",w==2?L"/r /t 0":L"/s /t 0",0,SW_HIDE); }); }
// ---- temporary files ----
// Only inside the user's own temporary folder, only files that were neither made nor changed in the last day and that nobody has open. Links are never followed or touched, and a folder with a file in use is left whole: a program may still be living in it.
static std::mutex cleanMx; static Clean cl; Clean clean(){ std::lock_guard<std::mutex> l(cleanMx); return cl; } static void setClean(const Clean& c){ { std::lock_guard<std::mutex> l(cleanMx); cl=c; } popRedraw(); }
struct Walk{ bool del=false; ULONGLONG bytes=0,before=0; int files=0; bool busy=false; };
static ULONGLONG q8(FILETIME f){ return ((ULONGLONG)f.dwHighDateTime<<32)|f.dwLowDateTime; }
static bool isOld(const Walk& w,FILETIME made,FILETIME changed){ return std::max(q8(made),q8(changed))<w.before; }
static HANDLE holdDir(const wstring& p){ HANDLE h=CreateFileW(p.c_str(),FILE_LIST_DIRECTORY|FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,0); BY_HANDLE_FILE_INFORMATION i; if(h!=INVALID_HANDLE_VALUE&&GetFileInformationByHandle(h,&i)&&(i.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&!(i.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))return h; if(h!=INVALID_HANDLE_VALUE)CloseHandle(h); return 0; } // while it is held nobody can swap the folder for a link
static void walk(Walk& w,const wstring& dir,int depth){
  HANDLE keep=holdDir(dir); if(!keep)return; WIN32_FIND_DATAW f; HANDLE h=FindFirstFileExW((dir+L"\\*").c_str(),FindExInfoBasic,&f,FindExSearchNameMatch,0,FIND_FIRST_EX_LARGE_FETCH); if(h!=INVALID_HANDLE_VALUE){ do{ if(!wcscmp(f.cFileName,L".")||!wcscmp(f.cFileName,L"..")||(f.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))continue; wstring p=dir+L"\\"+f.cFileName;
      if(f.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY){ if(depth>40)continue; bool old=isOld(w,f.ftCreationTime,f.ftLastWriteTime); if(depth==0){ Walk look; look.before=w.before; walk(look,p,1); if(look.busy)continue; if(!w.del){ w.bytes+=look.bytes; w.files+=look.files; continue; } } walk(w,p,depth+1); if(w.del&&old)RemoveDirectoryW(p.c_str()); if(w.busy&&!w.del)break; continue; } // only goes when it is empty
      if(!isOld(w,f.ftCreationTime,f.ftLastWriteTime))continue; HANDLE o=CreateFileW(p.c_str(),DELETE|FILE_WRITE_DATA|FILE_READ_ATTRIBUTES,0,0,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,0); if(o==INVALID_HANDLE_VALUE){ if(GetLastError()==ERROR_SHARING_VIOLATION){ if(depth)w.busy=true; if(depth&&!w.del)break; } continue; }
      BY_HANDLE_FILE_INFORMATION i; if(GetFileInformationByHandle(o,&i)&&!(i.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))&&isOld(w,i.ftCreationTime,i.ftLastWriteTime)){ FILE_DISPOSITION_INFO d={TRUE}; if(!w.del||SetFileInformationByHandle(o,FileDispositionInfo,&d,sizeof d)){ w.bytes+=((ULONGLONG)i.nFileSizeHigh<<32)|i.nFileSizeLow; w.files++; } } CloseHandle(o);
    }while(FindNextFileW(h,&f)); FindClose(h); } CloseHandle(keep); }
// The real place of %TEMP%, or empty when it does not look like a temporary folder: somebody may have set it to a whole drive.
static wstring tempRoot(){ wchar_t b[MAX_PATH+2]=L""; DWORD n=GetTempPathW(MAX_PATH+1,b); if(!n||n>MAX_PATH)return L""; HANDLE h=CreateFileW(b,FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,0,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,0); if(h==INVALID_HANDLE_VALUE)return L""; wchar_t r[2048]=L""; n=GetFinalPathNameByHandleW(h,r,2048,0); CloseHandle(h); if(!n||n>=2048)return L""; wstring p=lower(r); if(p.compare(0,4,L"\\\\?\\")||p.size()<7||p[5]!=L':')return L""; // a drive of this PC
  size_t e=p.rfind(L'\\'); wstring last=p.substr(e+1); if(!last.empty()&&last.find_first_not_of(L"0123456789")==wstring::npos){ size_t q=p.rfind(L'\\',e-1); last=p.substr(q+1,e-q-1); } /* remote sessions get Temp\1 */ return last==L"temp"||last==L"tmp"?wstring(r):L""; }
static void cleanRun(bool del){ Clean c=clean(); if(c.st==Clean::LOOKING||c.st==Clean::CLEANING)return; c=Clean(); c.st=del?Clean::CLEANING:Clean::LOOKING; setClean(c); job([del]{ SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_BEGIN); Clean c; wstring t=tempRoot(); Walk w; w.del=del; FILETIME f; GetSystemTimeAsFileTime(&f); w.before=q8(f)-864000000000ULL; if(t.empty())c.odd=true; else walk(w,t,0); c.st=del||t.empty()||!w.files?Clean::DONE:Clean::READY; c.bytes=w.bytes; c.files=w.files; setClean(c); again(DRIVES); }); }
void cleanLook(){ cleanRun(false); } void cleanGo(){ if(clean().st==Clean::READY)cleanRun(true); } void cleanReset(){ Clean c=clean(); if(c.st==Clean::READY||c.st==Clean::DONE)setClean(Clean()); }
// ---- the thread ----
static void run(){
  if(rt().ok)rt().init(1); else CoInitializeEx(0,COINIT_MULTITHREADED); SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL); SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOOPENFILEERRORBOX); static void(*const f[N])()={cpu,procs,drives,internet,mic,bin,quick}; static const int every[N]={1000,2000,5000,1000,2000,4000,1500};
  for(;;){ ULONGLONG t=now(),next=0; bool any=false; for(int i=0;i<N;i++){ if(!asked[i]||t-asked[i]>4000)continue; any=true; if(t+60>=due[i]&&!(i==4&&t<hold[i])){ due[i]=t+every[i]; f[i](); } ULONGLONG d=due[i]; if(!next||d<next)next=d; } if(!any){ WaitForSingleObject(wake,INFINITE); continue; } t=now(); WaitForSingleObject(wake,next>t+30?(DWORD)std::min<ULONGLONG>(1000,next-t):30); } }
void need(int what){ ULONGLONG t=now(); bool fresh=false; for(int i=0;i<N;i++)if(what>>i&1){ if(!asked[i]||t-asked[i]>4000){ fresh=true; due[i]=0; } asked[i]=t; } if(!wake){ wake=CreateEventW(0,0,0,0); std::thread(run).detach(); } if(fresh)SetEvent(wake); }
}
