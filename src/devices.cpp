// Battery levels of Bluetooth devices and wireless game controllers.
#include "widgets.h"
#include <setupapi.h>
#include <mutex>
#include <thread>
namespace devices {
static std::mutex mx; static vector<Dev> now_; static HANDLE wake=0;
static const DEVPROPKEY kBattery={{0x104EA319,0x6EE2,0x4701,{0xBD,0x47,0x8D,0xDB,0xF4,0x25,0xBB,0xE5}},2},kConnected={{0x83DA6326,0x97A6,0x4088,{0x94,0x53,0xA1,0x92,0x3F,0x57,0x3B,0x29}},15},kContainer={{0x8c7ed206,0x3f8a,0x4827,{0xb3,0xab,0xae,0x9e,0x1f,0xae,0xfc,0x6c}},2},
  kFriendly={{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14},kDesc={{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},2},kClass={{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},9},kCod={{0x2bd67d8b,0x8beb,0x48d5,{0x87,0xe0,0x6c,0xda,0x34,0x28,0x04,0x0a}},10};
static bool prop(HDEVINFO s,SP_DEVINFO_DATA& d,const DEVPROPKEY& k,void* out,DWORD size,DWORD* got=0){ DEVPROPTYPE t=0; DWORD n=0; bool ok=SetupDiGetDevicePropertyW(s,&d,&k,&t,(BYTE*)out,size,&n,0)&&n; if(got)*got=n; return ok; }
static wstring text(HDEVINFO s,SP_DEVINFO_DATA& d,const DEVPROPKEY& k){ wchar_t b[256]=L""; return prop(s,d,k,b,sizeof b-2)?b:L""; }
static wstring low(wstring s){ if(!s.empty())CharLowerBuffW(&s[0],s.size()); return s; }
static bool has(const wstring& s,std::initializer_list<const wchar_t*> l){ for(auto k:l)if(s.find(k)!=wstring::npos)return true; return false; }
// "WH-1000XM4 Hands-Free AG" is a service of the headset, not its name
static wstring nice(wstring n){ for(bool cut=true;cut;){ cut=false; wstring l=low(n); for(const wchar_t* k:{L" hands-free ag audio",L" hands-free ag",L" hands-free",L" handsfree",L" avrcp transport",L" stereo",L" a2dp snk",L" a2dp source",L" a2dp"}){ size_t z=wcslen(k); if(l.size()>z&&l.compare(l.size()-z,z,k)==0){ n.resize(n.size()-z); cut=true; break; } } } while(!n.empty()&&iswspace(n.back()))n.pop_back(); return n; }
struct Box{ wstring name; int rank=0,percent=-1,prank=0,on=0; unsigned cod=0; bool mouse=false,keys=false,sound=false; }; // one physical thing; on: 1 connected, -1 not, 0 unknown
static Dev::T typeOf(const Box& b){
  unsigned major=b.cod>>8&31,minor=b.cod>>2&63; if(major==2)return Dev::PHONE; if(major==4)return Dev::HEADPHONES; if(major==5){ unsigned k=minor&15; if(k==1||k==2)return Dev::GAMEPAD; if(k==5||k==7)return Dev::PEN; if(minor&32)return Dev::MOUSE; if(minor&16)return Dev::KEYBOARD; }
  wstring n=low(b.name); if(has(n,{L"controller",L"gamepad",L"joy-con",L"dualsense",L"dualshock"}))return Dev::GAMEPAD; if(has(n,{L"mouse",L"trackball",L"mx master",L"mx anywhere"}))return Dev::MOUSE; if(has(n,{L"keyboard",L"keys"}))return Dev::KEYBOARD; if(has(n,{L"headphone",L"headset",L"earbud",L"buds",L"airpod",L"earphone",L"beats",L"wh-1000",L"wf-1000",L"jbl",L"soundcore",L"speaker"}))return Dev::HEADPHONES; if(has(n,{L"iphone",L"phone",L"galaxy s",L"pixel"}))return Dev::PHONE; if(has(n,{L"stylus",L"surface pen",L" pen"}))return Dev::PEN;
  return b.sound?Dev::HEADPHONES:b.mouse?Dev::MOUSE:b.keys?Dev::KEYBOARD:Dev::OTHER; }
static vector<Dev> bluetooth(){
  std::map<wstring,Box> m; HDEVINFO s=SetupDiGetClassDevsW(0,0,0,DIGCF_ALLCLASSES|DIGCF_PRESENT); vector<Dev> out; if(s==INVALID_HANDLE_VALUE)return out; SP_DEVINFO_DATA d={}; d.cbSize=sizeof d;
  for(DWORD i=0;i<5000&&SetupDiEnumDeviceInfo(s,i,&d);i++){
    wchar_t id[400]=L""; SetupDiGetDeviceInstanceIdW(s,&d,id,399,0); wstring lid=low(id),key=lid; GUID c={}; static const GUID pc={0,0,0,{0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff}}; // the "everything built in" container
    if(prop(s,d,kContainer,&c,sizeof c)&&!(c==pc)&&!(c==GUID{})){ wchar_t g[40]=L""; StringFromGUID2(c,g,40); key=g; } auto&b=m[key]; bool dev=lid.compare(0,12,L"bthenum\\dev_")==0||lid.compare(0,10,L"bthle\\dev_")==0;
    BYTE p=255; int pr=dev?2:1; if(prop(s,d,kBattery,&p,1)&&p<=100&&(b.percent<1||(p&&pr>b.prank))){ b.percent=p; b.prank=pr; }
    signed char on=0; if(prop(s,d,kConnected,&on,1)){ if(on)b.on=1; else if(!b.on)b.on=-1; } unsigned cod=0; if(prop(s,d,kCod,&cod,4)&&cod)b.cod=cod;
    wstring raw=text(s,d,kFriendly); int r=raw.empty()?1:2; if(r==1)raw=text(s,d,kDesc); wstring n=nice(raw); if(r==2&&n==raw)r=3; if(dev)r+=3; if(!n.empty()&&r>b.rank){ b.rank=r; b.name=n; }
    wstring cl=low(text(s,d,kClass)); if(cl==L"mouse")b.mouse=true; else if(cl==L"keyboard")b.keys=true; else if(cl==L"media"||cl==L"audioendpoint")b.sound=true; }
  SetupDiDestroyDeviceInfoList(s); for(auto&x:m){ auto&b=x.second; if(b.percent<0||b.on<0)continue; Dev v; v.name=b.name.empty()?L"Bluetooth device":b.name; v.percent=b.percent; v.type=typeOf(b); out.push_back(v); } return out; }
static void pads(vector<Dev>& out){
  struct Bat{ BYTE type,level; }; typedef DWORD(WINAPI*F)(DWORD,BYTE,Bat*); static F f=[]{ for(auto n:{L"xinput1_4.dll",L"xinput9_1_0.dll",L"xinput1_3.dll"}){ HMODULE m=LoadLibraryExW(n,0,LOAD_LIBRARY_SEARCH_SYSTEM32); F g=m?(F)(void*)GetProcAddress(m,"XInputGetBatteryInformation"):0; if(g)return g; } return (F)0; }(); if(!f)return;
  int known=0,n=0; for(auto&d:out)if(d.type==Dev::GAMEPAD)known++; static const int pc[]={5,25,60,100}; for(DWORD i=0;i<4;i++){ Bat b={}; if(f(i,0,&b)||(b.type!=2&&b.type!=3)||b.level>3)continue; if(known-->0)continue; // a Bluetooth pad already gave its exact level
    Dev d; d.type=Dev::GAMEPAD; d.percent=pc[b.level]; d.name=++n>1?L"Controller "+std::to_wstring(n):L"Controller"; out.push_back(d); } }
static void scan(){ vector<Dev> v=bluetooth(); pads(v); std::stable_sort(v.begin(),v.end(),[](const Dev&a,const Dev&b){ return a.name<b.name; }); bool same; { std::lock_guard<std::mutex> l(mx); same=v.size()==now_.size(); for(size_t i=0;same&&i<v.size();i++)same=v[i].name==now_[i].name&&v[i].percent==now_[i].percent&&v[i].type==now_[i].type; if(!same)now_=v; } if(!same)popRedraw(); }
void start(){ if(wake)return; wake=CreateEventW(0,0,0,0); std::thread([]{ for(;;){ scan(); WaitForSingleObject(wake,60000); } }).detach(); }
vector<Dev> list(){ std::lock_guard<std::mutex> l(mx); return now_; }
void refresh(){ if(wake)SetEvent(wake); }
}
