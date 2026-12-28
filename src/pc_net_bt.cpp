// Laptop settings: Bluetooth, printers, USB drives.
#include "pc_net_kit.h"
#include <setupapi.h>
#include <cfgmgr32.h>
#include <winioctl.h>
#include <winspool.h>
#include <bluetoothapis.h>
#include <mmdeviceapi.h>
#include <devicetopology.h>
#include <asyncinfo.h>
#include <mutex>
namespace pc {
typedef devices::Dev::T Kind;
struct Bt{ unsigned long long addr=0; wstring name,id; Kind type=devices::Dev::OTHER; int on=-1; /* -1 not known */ bool le=false,known=false; unsigned cod=0; GUID box={}; bool sound=false; int percent=-1; }; // sound = Windows can connect and disconnect it for us
struct Printer{ wstring name; bool def=false,off=false; int jobs=0; };
struct Usb{ wstring letters,name; char root=0; unsigned long long free=0,total=0; DWORD disk=0; };
struct Things{ vector<Bt> bt; vector<Printer> pr; vector<Usb> usb; bool btRead=false,prRead=false,usbRead=false,winPrinter=true,autoplay=true; };
static std::mutex mx; static Things cur; static Things things(){ std::lock_guard<std::mutex> l(mx); return cur; }
template<class F> static void change(F f){ std::lock_guard<std::mutex> l(mx); f(cur); }
static const wchar_t *kAuto=L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\AutoplayHandlers",*kPrn=L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Windows";
// ---- Bluetooth: Windows lists older devices itself, the low energy ones are found among the drivers ----
static const DEVPROPKEY kName={{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14},kConn={{0x83DA6326,0x97A6,0x4088,{0x94,0x53,0xA1,0x92,0x3F,0x57,0x3B,0x29}},15},kBox={{0x8c7ed206,0x3f8a,0x4827,{0xb3,0xab,0xae,0x9e,0x1f,0xae,0xfc,0x6c}},2};
static bool has(const wstring& s,std::initializer_list<const wchar_t*> l){ for(auto k:l)if(s.find(k)!=wstring::npos)return true; return false; }
static Kind kindOf(const Bt& b){ using D=devices::Dev; unsigned major=b.cod>>8&31,minor=b.cod>>2&63; if(major==2)return D::PHONE; if(major==4)return D::HEADPHONES; if(major==5){ unsigned k=minor&15; if(k==1||k==2)return D::GAMEPAD; if(k==5||k==7)return D::PEN; if(minor&32)return D::MOUSE; if(minor&16)return D::KEYBOARD; } wstring n=lowT(b.name);
  if(has(n,{L"controller",L"gamepad",L"joy-con",L"dualsense"}))return D::GAMEPAD; if(has(n,{L"mouse",L"trackball",L"mx master",L"mx anywhere"}))return D::MOUSE; if(has(n,{L"keyboard",L"keys"}))return D::KEYBOARD; if(has(n,{L"phones",L"headset",L"buds",L"airpod",L"speaker",L"soundcore",L"jbl"}))return D::HEADPHONES; if(has(n,{L"phone",L"galaxy s",L"pixel"}))return D::PHONE; if(has(n,{L" pen",L"stylus"}))return D::PEN; return D::OTHER; }
static void addDrivers(const wchar_t* bus,bool le,std::map<unsigned long long,Bt>& m){
  HDEVINFO s=SetupDiGetClassDevsW(0,bus,0,DIGCF_ALLCLASSES|DIGCF_PRESENT); if(s==INVALID_HANDLE_VALUE)return; SP_DEVINFO_DATA d={}; d.cbSize=sizeof d; for(DWORD i=0;i<2000&&SetupDiEnumDeviceInfo(s,i,&d);i++){ wchar_t id[400]=L""; SetupDiGetDeviceInstanceIdW(s,&d,id,399,0); wstring l=lowT(id); size_t p=l.find(L"\\dev_"); if(p==wstring::npos)continue; unsigned long long a=wcstoull(l.c_str()+p+5,0,16); if(!a)continue; auto& b=m[a]; b.addr=a; b.le=b.le||(le&&!b.known);
    DEVPROPTYPE t; DWORD n; wchar_t nm[256]=L""; if(b.name.empty()&&SetupDiGetDevicePropertyW(s,&d,&kName,&t,(BYTE*)nm,sizeof nm-2,&n,0))b.name=nm; signed char on=0; if(!b.known&&SetupDiGetDevicePropertyW(s,&d,&kConn,&t,(BYTE*)&on,1,&n,0))b.on=on?1:0; GUID g={}; if(SetupDiGetDevicePropertyW(s,&d,&kBox,&t,(BYTE*)&g,sizeof g,&n,0))b.box=g; } SetupDiDestroyDeviceInfoList(s); }
// Sound devices have a hidden "connect" and "disconnect" in their driver. f gets it for every one that is found
struct KsC:public IUnknown{ virtual HRESULT WINAPI Property(void*,ULONG,void*,ULONG,ULONG*)=0; virtual HRESULT WINAPI Method(void*,ULONG,void*,ULONG,ULONG*)=0; virtual HRESULT WINAPI Event(void*,ULONG,void*,ULONG,ULONG*)=0; }; struct KsId{ GUID set; ULONG id,flags; };
template<class F> static void soundEnds(F f){ // f(container, the driver part)
  IMMDeviceEnumerator* e=0; CoCreateInstance(__uuidof(MMDeviceEnumerator),0,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),(void**)&e); if(!e)return; IMMDeviceCollection* c=0; e->EnumAudioEndpoints(eAll,DEVICE_STATE_ACTIVE|DEVICE_STATE_UNPLUGGED,&c); UINT n=0; if(c)c->GetCount(&n);
  for(UINT i=0;i<n;i++){ IMMDevice* d=0; c->Item(i,&d); if(!d)continue; GUID g={}; IPropertyStore* ps=0; d->OpenPropertyStore(STGM_READ,&ps); if(ps){ PROPVARIANT v; PropVariantInit(&v); PROPERTYKEY k={kBox.fmtid,kBox.pid}; if(SUCCEEDED(ps->GetValue(k,&v))&&v.vt==VT_CLSID&&v.puuid)g=*v.puuid; PropVariantClear(&v); ps->Release(); }
    if(!(g==GUID{})){ IDeviceTopology* t=0; IConnector* p=0; LPWSTR id=0; d->Activate(__uuidof(IDeviceTopology),CLSCTX_ALL,0,(void**)&t); if(t)t->GetConnector(0,&p); if(p&&SUCCEEDED(p->GetDeviceIdConnectedTo(&id))&&id){ if(lowT(id).find(L"bth")!=wstring::npos)f(g,e,id); CoTaskMemFree(id); } if(p)p->Release(); if(t)t->Release(); } d->Release(); }
  if(c)c->Release(); e->Release(); }
static bool soundLink(const GUID& box,bool on){ static const GUID set={0x7fa06c40,0xb8f6,0x4c7e,{0x85,0x56,0xe8,0xc3,0x3a,0x12,0xe5,0x4d}},ksc={0x28f54685,0x06fd,0x11d2,{0xb2,0x7a,0x00,0xa0,0xc9,0x22,0x31,0x96}}; bool ok=false; soundEnds([&](const GUID& g,IMMDeviceEnumerator* e,const wchar_t* id){ if(!(g==box))return; IMMDevice* d=0; KsC* k=0; if(FAILED(e->GetDevice(id,&d))||!d)return; d->Activate(ksc,CLSCTX_ALL,0,(void**)&k); if(k){ KsId p={set,on?0u:1u,1}; ULONG n=0; if(SUCCEEDED(k->Property(&p,sizeof p,0,0,&n)))ok=true; k->Release(); } d->Release(); }); return ok; }
static void readBt(){
#ifdef BARSMITH_DEMO
  change([](Things& t){ if(t.btRead)return; t.btRead=true; using D=devices::Dev; auto add=[&](const wchar_t* n,Kind k,int on,int p,bool s){ Bt b; b.addr=t.bt.size()+1; b.name=n; b.type=k; b.on=on; b.percent=p; b.sound=s; t.bt.push_back(b); }; add(L"Sony WH-1000XM5",D::HEADPHONES,1,80,true); add(L"MX Master 3S",D::MOUSE,1,45,false); add(L"Keychron K3",D::KEYBOARD,1,15,false); add(L"JBL Flip 6",D::HEADPHONES,0,-1,true); add(L"Lily's iPhone",D::PHONE,0,-1,false); }); return;
#endif
  std::map<unsigned long long,Bt> m; typedef HANDLE(WINAPI*F1)(const BLUETOOTH_DEVICE_SEARCH_PARAMS*,BLUETOOTH_DEVICE_INFO*); typedef BOOL(WINAPI*F2)(HANDLE,BLUETOOTH_DEVICE_INFO*); typedef BOOL(WINAPI*F3)(HANDLE); F1 first; F2 next; F3 shut; if(dll(L"bluetoothapis.dll","BluetoothFindFirstDevice",first)&&dll(L"bluetoothapis.dll","BluetoothFindNextDevice",next)&&dll(L"bluetoothapis.dll","BluetoothFindDeviceClose",shut)){
    BLUETOOTH_DEVICE_SEARCH_PARAMS p={sizeof p}; p.fReturnAuthenticated=p.fReturnRemembered=p.fReturnConnected=TRUE; BLUETOOTH_DEVICE_INFO d={}; d.dwSize=sizeof d; HANDLE h=first(&p,&d); if(h){ do{ if(d.fAuthenticated||d.fRemembered){ auto& b=m[d.Address.ullLong]; b.addr=d.Address.ullLong; b.name=d.szName; b.on=d.fConnected?1:0; b.cod=d.ulClassofDevice; b.known=true; } }while(next(h,&d)); shut(h); } }
  addDrivers(L"BTHENUM",false,m); addDrivers(L"BTHLE",true,m); vector<GUID> snd; soundEnds([&](const GUID& g,IMMDeviceEnumerator*,const wchar_t*){ snd.push_back(g); }); auto bat=devices::list(); vector<Bt> v; for(auto&x:m){ Bt b=x.second; if(b.name.empty())b.name=L"Unnamed device"; b.type=kindOf(b); for(auto&d:bat)if(d.name==b.name){ b.percent=d.percent; if(b.type==devices::Dev::OTHER)b.type=d.type; } for(auto&g:snd)if(g==b.box&&!(g==GUID{}))b.sound=true; v.push_back(b); }
  for(auto&d:bat){ bool dup=false; for(auto&b:v)if(b.name==d.name)dup=true; if(!dup){ Bt b; b.name=d.name; b.type=d.type; b.percent=d.percent; b.on=1; v.push_back(b); } } // wireless game controllers have no Bluetooth address
  std::stable_sort(v.begin(),v.end(),[](const Bt&a,const Bt&b){ return a.on!=b.on?a.on>b.on:lowT(a.name)<lowT(b.name); }); change([&](Things& t){ t.bt=v; t.btRead=true; }); }
// Low energy devices are only unpaired properly by WinRT; the slot numbers and ids are from Microsoft's metadata
typedef void* HStr; template<class... A> static HRESULT call(IUnknown* p,int slot,A... a){ return ((HRESULT(WINAPI*)(void*,A...))(*(void***)p)[slot])(p,a...); }
static bool waitFor(IUnknown* op,int ms){ static const GUID id={0x36,0,0,{0xc0,0,0,0,0,0,0,0x46}}; IAsyncInfo* a=0; if(FAILED(op->QueryInterface(id,(void**)&a))||!a)return false; ULONGLONG end=GetTickCount64()+ms; int s=0; for(;;){ AsyncStatus q=(AsyncStatus)3; if(FAILED(a->get_Status(&q)))q=(AsyncStatus)3; s=(int)q; if(s||GetTickCount64()>end)break; Sleep(10); } if(!s)a->Cancel(); a->Release(); return s==1; }
static bool unpairLe(unsigned long long addr){
  static const GUID st={0xc8cf1a19,0xf0b6,0x4bf0,{0x86,0x89,0x41,0x30,0x3d,0xe2,0xd9,0xf4}},le2={0x26f062b3,0x7aee,0x4d31,{0xba,0xba,0xb1,0xb9,0x77,0x5f,0x59,0x16}},di2={0xf156a638,0x7997,0x48d9,{0xa1,0x0c,0x26,0x9d,0x46,0x53,0x3f,0x48}},pr2={0xf68612fd,0x0aee,0x4328,{0x85,0xcc,0x1c,0x74,0x2b,0xb1,0x79,0x0d}};
  HRESULT(WINAPI*fac)(HStr,REFIID,void**); HRESULT(WINAPI*mk)(const wchar_t*,UINT32,HStr*); HRESULT(WINAPI*del)(HStr); if(!dll(L"combase.dll","RoGetActivationFactory",fac)||!dll(L"combase.dll","WindowsCreateString",mk)||!dll(L"combase.dll","WindowsDeleteString",del))return false; const wchar_t* cn=L"Windows.Devices.Bluetooth.BluetoothLEDevice"; HStr n=0; mk(cn,(UINT32)wcslen(cn),&n); bool ok=false; IUnknown *s=0,*op=0,*dev=0,*d2=0,*inf=0,*i2=0,*pa=0,*p2=0,*un=0,*res=0;
  if(SUCCEEDED(fac(n,st,(void**)&s))&&s&&SUCCEEDED(call(s,7,addr,(void**)&op))&&op&&waitFor(op,6000)&&SUCCEEDED(call(op,8,(void**)&dev))&&dev&&SUCCEEDED(dev->QueryInterface(le2,(void**)&d2))&&SUCCEEDED(call(d2,6,(void**)&inf))&&inf&&SUCCEEDED(inf->QueryInterface(di2,(void**)&i2))&&SUCCEEDED(call(i2,7,(void**)&pa))&&pa&&SUCCEEDED(pa->QueryInterface(pr2,(void**)&p2))&&SUCCEEDED(call(p2,9,(void**)&un))&&un&&waitFor(un,15000)&&SUCCEEDED(call(un,8,(void**)&res))&&res){ int r=9; ok=SUCCEEDED(call(res,6,&r))&&r<2; }
  for(IUnknown* u:{res,un,p2,pa,i2,inf,d2,dev,op,s})if(u)u->Release(); if(n)del(n); return ok; }
static void removeBt(const Bt& b){
#ifdef BARSMITH_DEMO
  change([&](Things& t){ for(size_t i=0;i<t.bt.size();i++)if(t.bt[i].addr==b.addr){ t.bt.erase(t.bt.begin()+i); break; } }); say(b.name+L" was removed"); return;
#endif
  say(L"Removing "+b.name+L"..."); job("bt-remove-"+std::to_string(b.addr),[b]{ typedef DWORD(WINAPI*F)(const BLUETOOTH_ADDRESS*); F f; BLUETOOTH_ADDRESS a={}; a.ullLong=b.addr; bool ok=b.le&&unpairLe(b.addr); if(!ok&&dll(L"bluetoothapis.dll","BluetoothRemoveDevice",f))ok=!f(&a); if(!ok&&!b.le)ok=unpairLe(b.addr); say(ok?b.name+L" was removed":L"Windows would not remove "+b.name+L". Try it on its Bluetooth page"); Sleep(500); readBt(); }); }
static void connectBt(const Bt& b,bool on){
#ifdef BARSMITH_DEMO
  change([&](Things& t){ for(auto&x:t.bt)if(x.addr==b.addr){ x.on=on; if(on)x.percent=70; else x.percent=-1; } }); return;
#endif
  say(on?L"Connecting to "+b.name+L"...":L"Disconnecting "+b.name+L"..."); job("bt-link-"+std::to_string(b.addr),[b,on]{ bool ok=soundLink(b.box,on); for(int i=0;ok&&i<8;i++){ Sleep(1000); readBt(); bool now=!on; for(auto&x:things().bt)if(x.addr==b.addr)now=x.on==1; if(now==on){ say(on?b.name+L" is connected":b.name+L" is disconnected"); return; } } say(on?L"Could not connect. Is "+b.name+L" switched on and close by?":L"Windows would not disconnect it"); }); }
// Windows' own small pairing window; its settings page when that is missing
static void addDevice(){ job("bt-add",[]{ wchar_t d[MAX_PATH]=L""; GetSystemDirectoryW(d,MAX_PATH); wstring p=wstring(d)+L"\\DevicePairingWizard.exe"; if(GetFileAttributesW(p.c_str())==INVALID_FILE_ATTRIBUTES||(INT_PTR)ShellExecuteW(0,0,p.c_str(),0,0,SW_SHOWNORMAL)<=32)ShellExecuteW(0,0,L"ms-settings:bluetooth",0,0,SW_SHOWNORMAL); }); }
// ---- printers ----
static void readPrinters(){
  vector<Printer> v; typedef BOOL(WINAPI*E)(DWORD,LPWSTR,DWORD,BYTE*,DWORD,DWORD*,DWORD*); typedef BOOL(WINAPI*G)(LPWSTR,DWORD*); E en; G gd; wchar_t def[300]=L""; DWORD z=300; if(dll(L"winspool.drv","GetDefaultPrinterW",gd))gd(def,&z); if(dll(L"winspool.drv","EnumPrintersW",en)){ DWORD need=0,n=0; en(PRINTER_ENUM_LOCAL|PRINTER_ENUM_CONNECTIONS,0,2,0,0,&need,&n); vector<BYTE> b(need+4096); if(need&&en(PRINTER_ENUM_LOCAL|PRINTER_ENUM_CONNECTIONS,0,2,b.data(),(DWORD)b.size(),&need,&n)){ auto p=(PRINTER_INFO_2W*)b.data(); for(DWORD i=0;i<n;i++){ Printer q; q.name=p[i].pPrinterName?p[i].pPrinterName:L""; q.def=q.name==def; q.off=(p[i].Attributes&PRINTER_ATTRIBUTE_WORK_OFFLINE)||(p[i].Status&PRINTER_STATUS_OFFLINE); q.jobs=(int)p[i].cJobs; if(!q.name.empty())v.push_back(q); } } }
  DWORD own=0; regNum(HKEY_CURRENT_USER,kPrn,L"LegacyDefaultPrinterMode",own);
#ifdef BARSMITH_DEMO
  { auto t=things(); if(t.prRead)return; } own=0; v={{L"HP LaserJet Pro M404",true,false,2},{L"Canon PIXMA TS5350",false,true,0},{L"Microsoft Print to PDF",false,false,0}};
#endif
  std::stable_sort(v.begin(),v.end(),[](const Printer&a,const Printer&b){ return a.def>b.def; }); change([&](Things& t){ t.pr=v; t.prRead=true; t.winPrinter=own!=1; }); }
static void usePrinter(const wstring& name){
#ifdef BARSMITH_DEMO
  change([&](Things& t){ for(auto&p:t.pr)p.def=p.name==name; t.winPrinter=false; }); return;
#endif
  job("printers",[name]{ typedef BOOL(WINAPI*F)(LPCWSTR); F f; regSet(HKEY_CURRENT_USER,kPrn,L"LegacyDefaultPrinterMode",(DWORD)1); bool ok=dll(L"winspool.drv","SetDefaultPrinterW",f)&&f(name.c_str()); say(ok?name+L" is now the default":L"Windows would not change the default printer"); readPrinters(); }); } // Windows must stop choosing by itself first
// ---- USB drives ----
static bool diskOf(char c,DWORD& n,bool& usb){ wchar_t p[]=L"\\\\.\\X:"; p[4]=c; HANDLE h=CreateFileW(p,0,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE)return false; STORAGE_DEVICE_NUMBER d={}; DWORD g=0; bool ok=DeviceIoControl(h,IOCTL_STORAGE_GET_DEVICE_NUMBER,0,0,&d,sizeof d,&g,0)&&d.DeviceType==FILE_DEVICE_DISK; n=d.DeviceNumber; STORAGE_PROPERTY_QUERY q={StorageDeviceProperty,PropertyStandardQuery}; BYTE b[1024]={}; usb=ok&&DeviceIoControl(h,IOCTL_STORAGE_QUERY_PROPERTY,&q,sizeof q,b,sizeof b,&g,0)&&((STORAGE_DEVICE_DESCRIPTOR*)b)->BusType==BusTypeUsb; CloseHandle(h); return ok; }
static void readUsb(){
  vector<Usb> v; DWORD m=GetLogicalDrives(); wchar_t win[MAX_PATH]=L"C:\\"; GetSystemWindowsDirectoryW(win,MAX_PATH); for(int i=0;i<26;i++){ if(!(m>>i&1)||(wchar_t)(L'A'+i)==towupper(win[0]))continue; wchar_t r[]={(wchar_t)(L'A'+i),L':',L'\\',0}; UINT t=GetDriveTypeW(r); if(t!=DRIVE_REMOVABLE&&t!=DRIVE_FIXED)continue; DWORD n=0; bool usb=false; if(!diskOf((char)('A'+i),n,usb)||!usb)continue; ULARGE_INTEGER a={},b={}; if(!GetDiskFreeSpaceExW(r,&a,&b,0)||!b.QuadPart)continue; wchar_t l[80]=L""; GetVolumeInformationW(r,l,80,0,0,0,0,0); Usb* u=0; for(auto&x:v)if(x.disk==n)u=&x; if(!u){ v.push_back(Usb()); u=&v.back(); u->disk=n; u->root=(char)('A'+i); u->name=*l?l:L"USB drive"; } u->letters+=(u->letters.empty()?L"":L" ")+wstring(r,2); u->free+=a.QuadPart; u->total+=b.QuadPart; }
  DWORD off=0; regNum(HKEY_CURRENT_USER,kAuto,L"DisableAutoplay",off);
#ifdef BARSMITH_DEMO
  { auto t=things(); if(t.usbRead)return; } off=0; v.clear(); Usb u; u.letters=L"E:"; u.name=L"Holiday photos"; u.root='E'; u.total=64000000000ULL; u.free=21000000000ULL; v.push_back(u);
#endif
  change([&](Things& t){ t.usb=v; t.usbRead=true; t.autoplay=!off; }); }
static void eject(const Usb& u){
#ifdef BARSMITH_DEMO
  change([](Things& t){ t.usb.clear(); }); say(L"You can unplug "+u.name+L" now"); return;
#endif
  say(L"Closing "+u.name+L"..."); job("eject",[u]{ static const GUID kDisk={0x53f56307,0xb6bf,0x11d0,{0x94,0xf2,0x00,0xa0,0xc9,0x1e,0xfb,0x8b}}; HDEVINFO s=SetupDiGetClassDevsW(&kDisk,0,0,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE); DEVINST at=0; if(s!=INVALID_HANDLE_VALUE){ SP_DEVICE_INTERFACE_DATA f={}; f.cbSize=sizeof f; for(DWORD i=0;!at&&SetupDiEnumDeviceInterfaces(s,0,&kDisk,i,&f);i++){ DWORD n=0; SetupDiGetDeviceInterfaceDetailW(s,&f,0,0,&n,0); if(!n)continue; vector<BYTE> b(n); auto d=(SP_DEVICE_INTERFACE_DETAIL_DATA_W*)b.data(); d->cbSize=sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W); SP_DEVINFO_DATA i2={}; i2.cbSize=sizeof i2; if(!SetupDiGetDeviceInterfaceDetailW(s,&f,d,n,0,&i2))continue; HANDLE h=CreateFileW(d->DevicePath,0,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE)continue; STORAGE_DEVICE_NUMBER q={}; DWORD g; if(DeviceIoControl(h,IOCTL_STORAGE_GET_DEVICE_NUMBER,0,0,&q,sizeof q,&g,0)&&q.DeviceNumber==u.disk)at=i2.DevInst; CloseHandle(h); } SetupDiDestroyDeviceInfoList(s); }
    bool ok=false; DEVINST up=0; if(at&&CM_Get_Parent(&up,at,0)==CR_SUCCESS)for(int i=0;i<3&&!ok;i++){ if(i)Sleep(400); PNP_VETO_TYPE v=PNP_VetoTypeUnknown; wchar_t w[MAX_PATH]=L""; ok=CM_Request_Device_EjectW(up,&v,w,MAX_PATH,0)==CR_SUCCESS&&v==PNP_VetoTypeUnknown; } say(ok?L"You can unplug "+u.name+L" now":u.name+L" is still in use. Close its files and windows, then try again"); readUsb(); }); }
// ---- drawings ----
static void devIco(Kind k,float x,float y,float z,Col c){ using D=devices::Dev; float q=z/24,w=std::max(1.4f,q*1.9f); auto box=[&](float a,float b,float d,float e,float r){ gfx::stroke({x+(a-12)*q,y+(b-12)*q,x+(d-12)*q,y+(e-12)*q},r*q,c,w); }; auto full=[&](float a,float b,float d,float e,float r){ gfx::fill({x+(a-12)*q,y+(b-12)*q,x+(d-12)*q,y+(e-12)*q},r*q,c); }; auto ln=[&](float a,float b,float d,float e){ gfx::line(x+(a-12)*q,y+(b-12)*q,x+(d-12)*q,y+(e-12)*q,c,w); };
  switch(k){ case D::HEADPHONES: gfx::arc(x,y+1*q,8*q,180,360,c,w); full(2.8f,12.6f,7,19.4f,1.8f); full(17,12.6f,21.2f,19.4f,1.8f); break; case D::MOUSE: box(6.5f,3.5f,17.5f,20.5f,5.5f); ln(12,7.4f,12,10.4f); break; case D::KEYBOARD: ico(I_KEYS,x,y,z,c); break; case D::PHONE: box(7,3,17,21,2.4f); ln(10.8f,18,13.2f,18); break; case D::GAMEPAD: box(2.6f,7,21.4f,18,5.2f); ln(6,12.5f,10,12.5f); ln(8,10.5f,8,14.5f); gfx::circle(x+3.6f*q,y+1.8f*q,1.3f*q,c,true); gfx::circle(x+6*q,y-.8f*q,1.3f*q,c,true); break; case D::PEN: ln(5,19,17,7); ln(17,7,19,5); ln(5,19,5.6f,16); break; default: ico(I_BT,x,y,z,c); } }
static void battery(float right,float y,int p){ Col c=p<=20?bad():p<=35?warn():good(); gfx::text(std::to_wstring(p)+L"%",RC(right-90,y-10,58,20),12.5f,k.dim,gfx::R,600); gfx::stroke(RC(right-26,y-6,22,12),3.5f,alpha(k.dim,.7f),1.3f); gfx::fill(RC(right-24,y-4,std::max(2.f,18*p/100.f),8),2,c); gfx::fill(RC(right-3,y-2.5f,2,5),1,alpha(k.dim,.7f)); }
static void disc(float x,float y,bool on){ gfx::circle(x,y,18,on?alpha(ac(),k.lite?.22f:.24f):k.well,true); }
// ---- the page ----
void btPOpen(){ devices::refresh(); job("bt-read",readBt); job("printers",readPrinters); job("usb",readUsb); }
void btP(){
  sys::need(sys::QUICK); auto q=sys::get(); if(every("bt-read",4000))job("bt-read",readBt); if(every("bt-pr",12000))job("printers",readPrinters); if(every("bt-usb",3000))job("usb",readUsb); if(every("bt-bat",30000))devices::refresh(); auto t=things(); bool hunt=searching(); static string open; static string sure; static ULONGLONG sureAt;
  heading(L""); if(q->bt){ if(toggle(L"Bluetooth",q->btOn,q->btOn?L"Wireless headphones, mice, keyboards and phones":L"Switch it on to use wireless headphones, mice and keyboards"))sys::setBt(!q->btOn); if(rowBtn(L"Add a device",L"Put it in pairing mode first: usually by holding its Bluetooth button until a light blinks",L"Add",MAIN,q->btOn))addDevice(); } else if(!hunt)note(L"No Bluetooth was found in this laptop. If it should be there, look for it in Device Manager.");
  if(!t.bt.empty()){ heading(L"Your devices"); for(auto&b:t.bt){ string id=std::to_string(b.addr)+narrow(b.name); bool on=b.on==1,op=open==id&&b.addr; if(hunt){ if(rowBtn(b.name,on?L"Bluetooth device, connected":L"Bluetooth device",L"Show")){ open=id; go("bt"); } continue; }
    RectF r=block(58); if(b.addr&&over(r)&&!op)gfx::fill(RC(r.left+8,r.top+4,CW-16,50),12,alpha(k.hov,.5f)); disc(X+36,r.top+29,on); devIco(b.type,X+36,r.top+29,21,on?k.tx:k.dim); gfx::text(b.name,RC(X+68,r.top+10,CW-220,20),13.5f,k.tx,gfx::L,on?650:500); gfx::text(on?L"Connected":b.on==0?L"Not connected":L"Paired",RC(X+68,r.top+30,CW-220,18),12,on?good():k.dim); if(b.percent>=0)battery(r.right-46,r.top+29,b.percent); if(!b.addr)continue; chevron(r.right-26,r.top+29,op,k.dim); if(press(r)){ open=op?"":id; sure=""; redraw(); break; } if(!op)continue;
    float x=X+68; if(b.sound&&q->btOn){ if(button(RC(x,Y,110,32),on?L"Disconnect":L"Connect",on?PLAIN:MAIN)){ connectBt(b,!on); break; } x+=118; } bool a=sure==id&&GetTickCount64()-sureAt<6000; if(button(RC(x,Y,a?130:96,32),a?L"Really remove?":L"Remove",a?DANGER:PLAIN)){ if(a){ sure=open=""; removeBt(b); break; } sure=id; sureAt=GetTickCount64(); } x+=(a?142:108); gfx::text(a?L"You will have to pair it again to use it":b.sound||on?L"":L"It connects by itself when you switch it on",RC(x,Y,r.right-x-18,32),12,k.dim); Y+=46; } }
  else if(q->bt&&t.btRead&&!hunt)note(L"Nothing is paired yet.");
  if(!t.usb.empty()||hunt){ heading(L"USB drives"); for(auto&u:t.usb){ float y=Y; bool gone; { Inset in(50); gone=rowBtn(u.name+L" ("+u.letters+L")",sys::size(u.free)+L" free of "+sys::size(u.total)+L". Remove it safely before you unplug it",L"Remove safely"); } if(!hunt){ disc(X+36,(y+Y)/2,true); ico(I_DISK,X+36,(y+Y)/2,21,k.tx); } if(gone){ eject(u); break; } } if(hunt&&t.usb.empty())row(L"Remove a USB drive safely",L"No USB drive is plugged in right now"); }
  if(t.prRead){ heading(L"Printers"); for(auto&p:t.pr){ wstring d=p.def?L"Default printer":L""; if(p.jobs)d+=(d.empty()?L"":L"  \u00b7  ")+std::to_wstring(p.jobs)+(p.jobs==1?L" print waiting":L" prints waiting"); if(p.off)d+=(d.empty()?L"":L"  \u00b7  ")+wstring(L"Not reachable"); if(d.empty())d=L"Ready"; RectF r; { Inset in(50); r=row(p.name,d,p.def?100:216); } if(r.left<-5000)continue; float cy=(r.top+r.bottom)/2; if(!hunt){ disc(X+36,cy,p.def); float x=X+36; Col c=p.def?k.tx:k.dim; gfx::stroke(RC(x-9,cy-3,18,9),2.5f,c,1.6f); gfx::line(x-5,cy-3,x-5,cy-9,c,1.6f); gfx::line(x-5,cy-9,x+5,cy-9,c,1.6f); gfx::line(x+5,cy-9,x+5,cy-3,c,1.6f); gfx::fill(RC(x-5,cy+2,10,8),1,c); }
      if(button(RC(r.right-18-78,cy-16,78,32),L"Queue")){ wstring a=L"printui.dll,PrintUIEntry /o /n \""+p.name+L"\""; job("prq",[a]{ ShellExecuteW(0,0,L"rundll32.exe",a.c_str(),0,SW_SHOWNORMAL); }); } if(!p.def&&button(RC(r.right-18-78-8-112,cy-16,112,32),L"Make default")){ usePrinter(p.name); break; } }
    if(t.pr.empty()&&!hunt)note(L"No printers are set up."); if(!t.pr.empty()&&toggle(L"Let Windows pick the default printer",t.winPrinter,L"It takes the one you used last in each place. Picking one above switches this off")){ bool on=!t.winPrinter; change([&](Things& c){ c.winPrinter=on; });
#ifndef BARSMITH_DEMO
      job("printers",[on]{ if(!regSet(HKEY_CURRENT_USER,kPrn,L"LegacyDefaultPrinterMode",(DWORD)!on))say(L"Windows would not change that"); readPrinters(); });
#endif
    } link(L"Add a printer or scanner",L"Windows looks for one nearby",L"ms-settings:printers"); }
  heading(L"More"); if(t.usbRead&&toggle(L"Ask what to do when something is plugged in",t.autoplay,L"For USB sticks, memory cards and cameras (AutoPlay)")){ bool on=!t.autoplay; change([&](Things& c){ c.autoplay=on; });
#ifndef BARSMITH_DEMO
    job("usb",[on]{ if(!regSet(HKEY_CURRENT_USER,kAuto,L"DisableAutoplay",(DWORD)!on))say(L"Windows would not change that"); readUsb(); });
#endif
  } link(L"Your phone",L"Photos, messages and calls from your phone",L"ms-settings:mobile-devices"); link(L"Cameras",L"Brightness and picture of the built-in camera",L"ms-settings:camera"); if(rowBtn(L"Touchpad, mouse and keyboard",L"They have a page of their own here",L"Open"))go("input"); link(L"All devices",L"Everything that is or was connected, in Windows",L"ms-settings:connecteddevices");
}
}
