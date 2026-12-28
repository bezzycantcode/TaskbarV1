// What is playing, and Windows' notifications. Both only exist as WinRT, which MinGW has no headers for, so the calls are made by vtable slot.
#include "extras.h"
#include <asyncinfo.h>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <chrono>
#include <deque>
#include <set>
namespace {
// ---- slots and ids, taken from Microsoft's own metadata (windows crate 0.58); the first six of every interface are IUnknown + IInspectable ----
namespace Manager{ enum{ GetCurrentSession=6,GetSessions=7 }; }
namespace Session{ enum{ SourceAppUserModelId=6,TryGetMediaPropertiesAsync=7,GetTimelineProperties=8,GetPlaybackInfo=9,TrySkipNextAsync=16,TrySkipPreviousAsync=17,TryTogglePlayPauseAsync=20,TryChangeAutoRepeatModeAsync=21,TryChangeShuffleActiveAsync=23,TryChangePlaybackPositionAsync=24 }; }
namespace Props{ enum{ Title=6,Artist=9,AlbumTitle=10,Thumbnail=15 }; }
namespace Info{ enum{ Controls=6,PlaybackStatus=7,AutoRepeatMode=9,PlaybackRate=10,IsShuffleActive=11 }; }
namespace Controls{ enum{ IsNextEnabled=12,IsPreviousEnabled=13,IsPlaybackPositionEnabled=20 }; }
namespace Timeline{ enum{ StartTime=6,EndTime=7,Position=10,LastUpdatedTime=11 }; }
namespace StreamRef{ enum{ OpenReadAsync=6 }; }
namespace Listener{ enum{ RequestAccessAsync=6,GetAccessStatus=7,GetNotificationsAsync=10,ClearNotifications=12,RemoveNotification=13 }; }
namespace UserNote{ enum{ Notification=6,AppInfo=7,Id=8,CreationTime=9 }; }
namespace Toast{ enum{ Visual=8 }; }
namespace Visual{ enum{ Bindings=8,GetBinding=9 }; }
namespace Binding{ enum{ GetTextElements=11 }; }
namespace Text{ enum{ Text=6 }; }
namespace AppInf{ enum{ AppUserModelId=7,DisplayInfo=8 }; }
namespace AppDisp{ enum{ DisplayName=6 }; }
namespace Statics{ enum{ RequestAsync=6,Current=6 }; }
namespace Vec{ enum{ GetAt=6,Size=7 }; }
namespace Ref{ enum{ Value=6 }; }
namespace Async{ enum{ GetResults=8 }; }
#define G(n,a,b,c,d,e,f,g,h,i,j,k) const GUID n={a,b,c,{d,e,f,g,h,i,j,k}}
G(I_ManagerStatics,0x2050c4ee,0x11a0,0x57de,0xae,0xd7,0xc9,0x7c,0x70,0x33,0x82,0x45);
G(I_Manager,0xcace8eac,0xe86e,0x504a,0xab,0x31,0x5f,0xf8,0xff,0x1b,0xce,0x49);
G(I_Session,0x7148c835,0x9b14,0x5ae2,0xab,0x85,0xdc,0x9b,0x1c,0x14,0xe1,0xa8);
G(I_Props,0x68856cf6,0xadb4,0x54b2,0xac,0x16,0x05,0x83,0x79,0x07,0xac,0xb6);
G(I_Info,0x94b4b6cf,0xe8ba,0x51ad,0x87,0xa7,0xc1,0x0a,0xde,0x10,0x61,0x27);
G(I_Controls,0x6501a3e6,0xbc7a,0x503a,0xbb,0x1b,0x68,0xf1,0x58,0xf3,0xfb,0x03);
G(I_Timeline,0xede34136,0x6f25,0x588d,0x8e,0xcf,0xea,0x5b,0x67,0x35,0xaa,0xa5);
G(I_StreamRef,0x33ee3134,0x1dd6,0x4e3a,0x80,0x67,0xd1,0xc1,0x62,0xe8,0x64,0x2b);
G(I_ListenerStatics,0xff6123cf,0x4386,0x4aa3,0xb7,0x3d,0xb8,0x04,0xe5,0xb6,0x3b,0x23);
G(I_Listener,0x62553e41,0x8a06,0x4cef,0x82,0x15,0x60,0x33,0xa5,0xbe,0x4b,0x03);
G(I_UserNote,0xadf7e52f,0x4e53,0x42d5,0x9c,0x33,0xeb,0x5e,0xa5,0x15,0xb2,0x3e);
G(I_Toast,0x108037fe,0xeb76,0x4f82,0x97,0xbc,0xda,0x07,0x53,0x0a,0x2e,0x20);
G(I_Visual,0x68835b8e,0xaa56,0x4e11,0x86,0xd3,0x5f,0x9a,0x69,0x57,0xbc,0x5b);
G(I_Binding,0xf29e4b85,0x0370,0x4ad3,0xb4,0xea,0xda,0x9e,0x35,0xe7,0xea,0xbf);
G(I_Text,0x46d4a3be,0x609a,0x4326,0xa4,0x0b,0xbf,0xde,0x87,0x20,0x34,0xa3);
G(I_AppInf,0xcf7f59b3,0x6a09,0x4de8,0xa6,0xc0,0x57,0x92,0xd5,0x68,0x80,0xd1);
G(I_AppDisp,0x1aeb1103,0xe4d4,0x41aa,0xa4,0xf6,0xc4,0xa2,0x76,0xe7,0x9e,0xac);
G(I_AsyncInfo,0x00000036,0,0,0xc0,0,0,0,0,0,0,0x46);
#undef G
// ---- just enough WinRT ----
typedef void* HStr;
struct Rt{ bool ok=false; HRESULT (WINAPI*init)(int)=0,(WINAPI*factory)(HStr,REFIID,void**)=0,(WINAPI*make)(const wchar_t*,UINT32,HStr*)=0,(WINAPI*del)(HStr)=0,(WINAPI*stream)(IUnknown*,REFIID,void**)=0; const wchar_t* (WINAPI*raw)(HStr,UINT32*)=0; };
template<class F> bool sym(HMODULE m,const char* n,F& f){ f=m?(F)(void*)GetProcAddress(m,n):0; return f!=0; }
const Rt& rt(){ static const Rt r=[]{ Rt r; HMODULE m=LoadLibraryExW(L"combase.dll",0,LOAD_LIBRARY_SEARCH_SYSTEM32); r.ok=sym(m,"RoInitialize",r.init)&&sym(m,"RoGetActivationFactory",r.factory)&&sym(m,"WindowsCreateString",r.make)&&sym(m,"WindowsDeleteString",r.del)&&sym(m,"WindowsGetStringRawBuffer",r.raw);
    sym(LoadLibraryExW(L"shcore.dll",0,LOAD_LIBRARY_SEARCH_SYSTEM32),"CreateStreamOverRandomAccessStream",r.stream); return r; }(); return r; }
struct Obj{ IUnknown* p=0; Obj(){} Obj(const Obj&)=delete; Obj& operator=(const Obj&)=delete; Obj(Obj&& o):p(o.p){ o.p=0; } Obj& operator=(Obj&& o){ std::swap(p,o.p); return *this; } ~Obj(){ drop(); } void drop(){ if(p)p->Release(); p=0; } explicit operator bool()const{ return p!=0; }
  template<class... A> HRESULT call(int slot,A... a)const{ return p?((HRESULT(WINAPI*)(void*,A...))(*(void***)p)[slot])(p,a...):E_POINTER; }
  // everything handed back is asked for its interface by id before use, so a surprise ends in "no" and not in a wild jump
  Obj as(REFIID iid)const{ Obj o; if(p&&FAILED(p->QueryInterface(iid,(void**)&o.p)))o.p=0; return o; }
  template<class... A> Obj get(int slot,REFIID iid,A... a)const{ return raw(slot,a...).as(iid); }
  template<class... A> Obj raw(int slot,A... a)const{ Obj o; if(FAILED(call(slot,a...,(void**)&o.p)))o.p=0; return o; }
  template<class T> T val(int slot,T def)const{ T v=def; return SUCCEEDED(call(slot,&v))?v:def; }
  bool flag(int slot)const{ return val<BYTE>(slot,0)!=0; }
  wstring str(int slot)const{ HStr h=0; wstring s; if(SUCCEEDED(call(slot,&h))&&h){ UINT32 n=0; const wchar_t* b=rt().raw(h,&n); if(b)s.assign(b,n); rt().del(h); } return s; } };
struct Hs{ HStr h=0; Hs(const wchar_t* s){ if(FAILED(rt().make(s,(UINT32)wcslen(s),&h)))h=0; } ~Hs(){ if(h)rt().del(h); } };
HRESULT factory(const wchar_t* cls,REFIID iid,Obj& o){ o.drop(); Hs n(cls); return rt().factory(n.h,iid,(void**)&o.p); }
bool missing(HRESULT h){ return h==REGDB_E_CLASSNOTREG||h==E_NOTIMPL||h==E_NOINTERFACE||h==HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND)||h==HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND)||h==(HRESULT)0x8000000BL; }
// Waits for an IAsyncOperation by looking at it, with a limit: a player that hangs must not take this thread with it.
bool wait(const Obj& op,int ms){ Obj i=op.as(I_AsyncInfo); if(!i)return false; IAsyncInfo* a=(IAsyncInfo*)i.p; ULONGLONG end=GetTickCount64()+ms; for(;;){ AsyncStatus s=(AsyncStatus)3; if(FAILED(a->get_Status(&s)))return false; if((int)s==1)return true; if((int)s)return false; if(GetTickCount64()>end){ a->Cancel(); return false; } Sleep(4); } }
long long nowTicks(){ FILETIME f; GetSystemTimeAsFileTime(&f); return ((long long)f.dwHighDateTime<<32)|f.dwLowDateTime; } // the same clock as WinRT's DateTime

string slurp(const wstring& f){ char b[64]={}; DWORD n=0; HANDLE h=CreateFileW(f.c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE)return ""; ReadFile(h,b,63,&n,0); CloseHandle(h); return string(b,n); }
void spit(const wstring& f,const string& s){ DWORD n; HANDLE h=CreateFileW(f.c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); if(h==INVALID_HANDLE_VALUE)return; WriteFile(h,s.data(),(DWORD)s.size(),&n,0); FlushFileBuffers(h); CloseHandle(h); }
// If a call ever brings Barsmith down, the marker left behind keeps that feature off until the next update. A crash we saw ourselves counts at once;
// a marker that was merely left over could also be a shutdown in those seconds, so that needs to happen twice.
// Each kind of call (a bit) is on trial the first time a version makes it, for 20 seconds; "winrt-ok" remembers which ones passed.
struct Trial{ wstring name; int ok=0,armed=0,strikes=0; ULONGLONG since=0; std::atomic<bool> marked{false};
  wstring marker()const{ return dataDir()+L"\\winrt-trying-"+name; } wstring good()const{ return dataDir()+L"\\winrt-ok-"+name; }
  bool allowed(){ string v=narrow(APP_VER)+" ",a=slurp(marker()),b=slurp(good()); if(a.compare(0,v.size(),v)==0)strikes=atoi(a.c_str()+v.size()); if(strikes>1)return false; if(b.compare(0,v.size(),v)==0)ok=atoi(b.c_str()+v.size()); return true; }
  void arm(int bit){ if((ok|armed)&bit)return; armed|=bit; since=GetTickCount64(); marked=true; mark(strikes+1); }
  void mark(int n){ spit(marker(),narrow(APP_VER)+" "+std::to_string(n)); }
  void settle(){ if(!armed||GetTickCount64()-since<20000)return; ok|=armed; armed=strikes=0; spit(good(),narrow(APP_VER)+" "+std::to_string(ok)); DeleteFileW(marker().c_str()); marked=false; }
  void quit(){ if(marked)DeleteFileW(marker().c_str()); } }; // a normal exit during the trial is not a crash
}
void winrtQuit(); // called on a normal exit
namespace {
// One background thread that runs queued jobs at once and otherwise calls tick() every few hundred ms.
struct Worker{ std::mutex m; std::condition_variable cv; std::deque<std::function<void()>> q; bool begun=false; std::atomic<DWORD> tid{0}; Trial trial; void (*off)()=0;
  void post(std::function<void()> f){ { std::lock_guard<std::mutex> l(m); if(!begun||q.size()>50)return; q.push_back(std::move(f)); } cv.notify_one(); }
  void begin(const wchar_t* name,int(*tick)(),void(*whenOff)()); };
Worker& wMedia=*new Worker; Worker& wNotif=*new Worker; // leaked on purpose: the threads still use them while the program exits
// Second net: a crash inside one of these two threads parks that thread instead of closing the taskbar. Only sees what nobody else handled.
LPTOP_LEVEL_EXCEPTION_FILTER prevFilter=0;
void park(){ DWORD t=GetCurrentThreadId(); Worker& w=t==wMedia.tid?wMedia:wNotif; w.trial.marked=false; w.off(); for(;;)Sleep(INFINITE); }
LONG WINAPI crashed(EXCEPTION_POINTERS* e){ DWORD t=GetCurrentThreadId(),c=e->ExceptionRecord->ExceptionCode;
  if((t==wMedia.tid||t==wNotif.tid)&&(c==EXCEPTION_ACCESS_VIOLATION||c==EXCEPTION_ILLEGAL_INSTRUCTION||c==EXCEPTION_PRIV_INSTRUCTION||c==EXCEPTION_INT_DIVIDE_BY_ZERO)){ Worker& w=t==wMedia.tid?wMedia:wNotif; w.trial.marked=false; w.trial.mark(9); e->ContextRecord->Rip=(DWORD64)(void*)park; e->ContextRecord->Rsp=((e->ContextRecord->Rsp-256)&~15ull)-8; return EXCEPTION_CONTINUE_EXECUTION; }
  return prevFilter?prevFilter(e):EXCEPTION_CONTINUE_SEARCH; }
void Worker::begin(const wchar_t* name,int(*tick)(),void(*whenOff)()){ { std::lock_guard<std::mutex> l(m); if(begun)return; begun=true; } trial.name=name; off=whenOff; dataDir(); // made here, on the UI thread, once
  static bool once=false; if(!once){ once=true; prevFilter=SetUnhandledExceptionFilter(crashed); atexit(winrtQuit); }
  try{ std::thread([this,tick]{ tid=GetCurrentThreadId(); if(!trial.allowed()||!rt().ok){ off(); return; } trial.arm(1); rt().init(1); CoInitializeEx(0,COINIT_MULTITHREADED);
      for(;;){ int ms=1000; try{ ms=tick(); }catch(...){} trial.settle();
        std::unique_lock<std::mutex> l(m); cv.wait_for(l,std::chrono::milliseconds(ms),[this]{ return !q.empty(); }); while(!q.empty()){ auto f=std::move(q.front()); q.pop_front(); l.unlock(); try{ f(); }catch(...){} l.lock(); } } }).detach(); }catch(...){ off(); } }
void changed(){ popRedraw(); barInvalidate(); }
wstring low(wstring s){ for(auto&c:s)c=towlower(c); return s; }
}
void winrtQuit(){ wMedia.trial.quit(); wNotif.trial.quit(); }
namespace media {
// Every player Windows knows about, each with its own state; "pick" is the one the bar shows and controls.
struct Src{ Now n; ULONGLONG at=0,holdPos=0,holdPlay=0,nextCover=0; ULONGLONG holdMode=0; wstring track; int tries=0; unsigned long long hash=0; };
static std::mutex& mx=*new std::mutex; static vector<Src>& all_=*new vector<Src>; static std::map<wstring,Src>& own_=*new std::map<wstring,Src>; static std::atomic<ULONGLONG> quick{0}; static wstring pick,autoPick; // at = when n.pos was true; hold* = trust our own click until the player catches up
static double posNow(const Src& s){ double p=s.n.pos+(s.n.playing&&!s.n.hold?(GetTickCount64()-s.at)/1000.0:0); return s.n.len>0?std::min(p,s.n.len):p; }
// Everything that can be shown: what spotify.cpp plays or sees, then what Windows reports. The Spotify app on this laptop is known to both, and is listed once.
static vector<Src*> every(){ vector<Src*> v; for(auto&i:own_){ Src& s=i.second; bool twice=false; if(i.first==L"own#remote")for(auto&q:all_)if(q.n.spotify&&(q.n.title==s.n.title||!s.n.playing))twice=true; if(!twice)v.push_back(&s); } for(auto&s:all_)v.push_back(&s); return v; }
static Src* byKey(const wstring& k){ auto o=own_.find(k); if(o!=own_.end())return &o->second; for(auto&s:all_)if(s.n.key==k)return &s; return 0; }
static Src* chosen(){ // a choice the user made stays; otherwise stay with whatever is playing, Spotify first
  auto v=every(); auto in=[&](const wstring& k)->Src*{ for(auto s:v)if(s->n.key==k)return s; return 0; }; auto better=[](Src* a,Src* b){ return !b||(a->n.spotify&&!b->n.spotify); }; if(Src* s=in(pick))return s;
  if(pick==L"spotify"){ Src* b=0; for(auto s:v)if(s->n.spotify&&(!b||(s->n.playing&&!b->n.playing)))b=s; if(b){ if(b->n.playing)pick=b->n.key; return b; } }
  Src* a=in(autoPick); if(!a||!a->n.playing){ Src* b=0; for(auto s:v)if(s->n.playing&&better(s,b))b=s; if(b)a=b; if(!a)for(auto s:v)if(better(s,a))a=s; } if(a)autoPick=a->n.key; return a; }
static void dress(Now& n){ if(n.own){ if(!n.cover)n.cover=spotify::cover(n.img); } else if(n.spotify)spotify::enrich(n); } // never while holding mx
Now get(){ Now n; { std::lock_guard<std::mutex> l(mx); Src* s=chosen(); if(!s)return n; n=s->n; n.pos=posNow(*s); } dress(n); return n; }
vector<Now> list(){ vector<Now> v; { std::lock_guard<std::mutex> l(mx); for(auto s:every()){ v.push_back(s->n); v.back().pos=posNow(*s); } } for(auto&n:v)if(n.own)dress(n); return v; }
void select(const wstring& k){ { std::lock_guard<std::mutex> l(mx); pick=k; } changed(); }
void cycle(int d){ { std::lock_guard<std::mutex> l(mx); auto v=every(); int n=(int)v.size(); if(n<2)return; Src* s=chosen(); int i=0; for(int k=0;k<n;k++)if(v[k]==s)i=k; pick=v[((i+d)%n+n)%n]->n.key; } changed(); }
void selectSpotify(){ { std::lock_guard<std::mutex> l(mx); pick=L"spotify"; } changed(); }
void setOwn(const wstring& key,const Now* n){ { std::lock_guard<std::mutex> l(mx); if(!n){ if(!own_.erase(key))return; } else { Src& s=own_[key]; ULONGLONG t=GetTickCount64(); bool same=s.n.title==n->title&&!s.n.hold; double p=posNow(s); bool was=s.n.playing,sh=s.n.shuffle; int rp=s.n.repeat; s.n=*n; s.n.key=key; s.at=t; if(same){ if(t<s.holdPlay)s.n.playing=was; if(t<s.holdPos)s.n.pos=p; if(t<s.holdMode){ s.n.shuffle=sh; s.n.repeat=rp; } } else s.holdPos=s.holdPlay=0; } } changed(); }
void showVolume(const wstring& key,float v){ { std::lock_guard<std::mutex> l(mx); auto i=own_.find(key); if(i!=own_.end())i->second.n.vol=v; } popRedraw(); }
static void off(){ { std::lock_guard<std::mutex> l(mx); if(all_.empty())return; all_.clear(); } changed(); }
static PixP decode(BYTE* data,unsigned len,bool spotify){
  static IWICImagingFactory* wic=0; if(!wic)CoCreateInstance(CLSID_WICImagingFactory,0,CLSCTX_INPROC_SERVER,__uuidof(IWICImagingFactory),(void**)&wic); if(!wic)return 0; // only this thread gets here
  PixP out; IWICStream* s=0; IWICBitmapDecoder* d=0; IWICBitmapFrameDecode* f=0; IWICFormatConverter* c=0; IWICBitmapClipper* cl=0; IWICBitmapScaler* sc=0; UINT w=0,h=0;
  if(SUCCEEDED(wic->CreateStream(&s))&&SUCCEEDED(s->InitializeFromMemory(data,len))&&SUCCEEDED(wic->CreateDecoderFromStream(s,0,WICDecodeMetadataCacheOnDemand,&d))&&SUCCEEDED(d->GetFrame(0,&f))&&SUCCEEDED(wic->CreateFormatConverter(&c))
    &&SUCCEEDED(c->Initialize(f,GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,0,0,WICBitmapPaletteTypeCustom))&&SUCCEEDED(c->GetSize(&w,&h))&&w&&h&&w<=8192&&h<=8192){
    IWICBitmapSource* src=c;
    // Spotify can hand over the cover with its logo below and clear margins beside it; keep just the cover
    if(spotify&&w==300&&h==300){ vector<unsigned> t(300*300); bool pad=SUCCEEDED(c->CopyPixels(0,1200,360000,(BYTE*)t.data())); for(int y=0;y<300&&pad;y++)for(int x=0;x<30;x++)if((t[y*300+x]>>24)>8||(t[y*300+299-x]>>24)>8){ pad=false; break; }
      WICRect r={33,0,234,234}; if(pad&&SUCCEEDED(wic->CreateBitmapClipper(&cl))&&SUCCEEDED(cl->Initialize(c,&r))){ src=cl; w=h=234; } }
    UINT m=std::max(w,h); if(m>320){ UINT a=std::max(1u,w*320/m),b=std::max(1u,h*320/m); if(SUCCEEDED(wic->CreateBitmapScaler(&sc))&&SUCCEEDED(sc->Initialize(src,a,b,WICBitmapInterpolationModeFant))){ src=sc; w=a; h=b; } }
    auto p=std::make_shared<Pix>(); p->w=w; p->h=h; p->px.resize((size_t)w*h); if(SUCCEEDED(src->CopyPixels(0,w*4,w*h*4,(BYTE*)p->px.data())))out=p; }
  if(sc)sc->Release(); if(cl)cl->Release(); if(c)c->Release(); if(f)f->Release(); if(d)d->Release(); if(s)s->Release(); return out; }
// The manager lives as long as the thread. S_OK with an empty list means nothing is playing.
static Obj& mgr=*new Obj;
static HRESULT sessions(vector<Obj>& out){
  if(!mgr){ Obj f; HRESULT h=factory(L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager",I_ManagerStatics,f); if(FAILED(h))return h; Obj op; h=f.call(Statics::RequestAsync,(void**)&op.p); if(FAILED(h)){ op.p=0; return h; } if(!wait(op,5000))return E_FAIL; mgr=op.get(Async::GetResults,I_Manager); if(!mgr)return E_FAIL; }
  Obj all; HRESULT h=mgr.call(Manager::GetSessions,(void**)&all.p); if(FAILED(h)||!all){ if(FAILED(h))all.p=0; mgr.drop(); return FAILED(h)&&!missing(h)?h:E_FAIL; }
  UINT32 n=all.val<UINT32>(Vec::Size,0); for(UINT32 i=0;i<n&&i<8;i++){ Obj x=all.get(Vec::GetAt,I_Session,i); if(x)out.push_back(std::move(x)); } return S_OK; }
static Obj propsOf(const Obj& s){ Obj op=s.raw(Session::TryGetMediaPropertiesAsync); if(op&&wait(op,2000))return op.get(Async::GetResults,I_Props); return Obj(); }
static wstring nice(const wstring& id){ wstring l=low(id); static const wchar_t* m[][2]={{L"spotify",L"Spotify"},{L"chrome",L"Chrome"},{L"msedge",L"Edge"},{L"microsoftedge",L"Edge"},{L"firefox",L"Firefox"},{L"308046b0af4a39cb",L"Firefox"},{L"brave",L"Brave"},{L"opera",L"Opera"},{L"vivaldi",L"Vivaldi"},{L"vlc",L"VLC"},{L"zunemusic",L"Media Player"},{L"zunevideo",L"Films and TV"},{L"capcut",L"CapCut"},{L"itunes",L"iTunes"},{L"applemusic",L"Apple Music"}}; for(auto&x:m)if(l.find(x[0])!=wstring::npos)return x[1]; size_t b=id.rfind(L'!'); wstring s=b==wstring::npos?id:id.substr(0,id.find(L'_')); size_t p=s.find_last_of(L"\\"); if(p!=wstring::npos)s=s.substr(p+1); if(s.size()>4&&low(s.substr(s.size()-4))==L".exe")s=s.substr(0,s.size()-4); return s.empty()?L"Player":s; }
static vector<BYTE> thumb(const Obj& props){ vector<BYTE> v; if(!rt().stream)return v; Obj r=props.get(Props::Thumbnail,I_StreamRef); if(!r)return v; Obj op=r.raw(StreamRef::OpenReadAsync); if(!op||!wait(op,3000))return v; Obj ra=op.raw(Async::GetResults); if(!ra)return v;
  IStream* s=0; if(FAILED(rt().stream(ra.p,IID_IStream,(void**)&s))||!s)return v; BYTE b[16384]; ULONG n=0; while(SUCCEEDED(s->Read(b,sizeof b,&n))&&n&&v.size()<(16u<<20)){ v.insert(v.end(),b,b+n); n=0; } s->Release(); return v; }
static Src read(const Obj& s,const Obj& props){ Src r; Now& n=r.n; n.on=true; n.app=s.str(Session::SourceAppUserModelId); n.source=nice(n.app); n.title=props.str(Props::Title); n.artist=props.str(Props::Artist); n.album=props.str(Props::AlbumTitle); n.spotify=low(n.app).find(L"spotify")!=wstring::npos; double rate=1;
  if(Obj i=s.get(Session::GetPlaybackInfo,I_Info)){ n.playing=i.val<int>(Info::PlaybackStatus,0)==4; n.shuffle=i.raw(Info::IsShuffleActive).flag(Ref::Value); n.repeat=std::clamp(i.raw(Info::AutoRepeatMode).val<int>(Ref::Value,0),0,2); rate=i.raw(Info::PlaybackRate).val<double>(Ref::Value,1); if(!(rate>0&&rate<16))rate=1;
    Obj c=i.get(Info::Controls,I_Controls); n.canNext=c.flag(Controls::IsNextEnabled); n.canPrev=c.flag(Controls::IsPreviousEnabled); n.canSeek=c.flag(Controls::IsPlaybackPositionEnabled); }
  if(Obj l=s.get(Session::GetTimelineProperties,I_Timeline)){ long long a=l.val<long long>(Timeline::StartTime,0),u=l.val<long long>(Timeline::LastUpdatedTime,0); n.len=std::max(0.0,(l.val<long long>(Timeline::EndTime,0)-a)/1e7); n.pos=(l.val<long long>(Timeline::Position,0)-a)/1e7;
    if(n.playing&&u>116444736000000000ll)n.pos+=std::max(0.0,(nowTicks()-u)/1e7)*rate; // players report a position now and then; a date before 1970 means they never did
    n.pos=std::max(0.0,n.len>0?std::min(n.pos,n.len):n.pos); }
  r.at=GetTickCount64(); return r; }
static int tick(){
  static int fails=0; vector<Obj> ss; HRESULT h=sessions(ss); if(missing(h))return 60000; if(FAILED(h)){ if(++fails<6)return 500; }
  vector<Src> was; { std::lock_guard<std::mutex> l(mx); was=all_; } vector<Src> v; vector<Obj> ps; bool bad=false; if(!ss.empty())wMedia.trial.arm(2);
  for(auto&s:ss){ Obj p=propsOf(s); if(!p){ bad=true; continue; } v.push_back(read(s,p)); ps.push_back(std::move(p)); }
  if(SUCCEEDED(h)){ if(bad){ if(++fails<6&&v.size()<was.size())return 500; } else fails=0; } // a short failure should not blink the widget away
  // Two players can come from one program (two browser windows), so tell them apart by what they are playing and keep each one's name steady.
  vector<char> used(was.size(),0); auto take=[&](Src& s,size_t j){ used[j]=1; Src& o=was[j]; s.n.key=o.n.key; s.n.cover=o.n.cover; s.track=o.track; s.tries=o.tries; s.nextCover=o.nextCover; s.hash=o.hash; };
  for(auto&s:v)for(size_t j=0;j<was.size();j++)if(!used[j]&&was[j].n.app==s.n.app&&was[j].n.title==s.n.title){ take(s,j); break; }
  for(auto&s:v)if(s.n.key.empty())for(size_t j=0;j<was.size();j++)if(!used[j]&&was[j].n.app==s.n.app){ take(s,j); break; }
  for(auto&s:v)if(s.n.key.empty()){ int k=1; auto clash=[&](const wstring& x){ for(auto&q:v)if(q.n.key==x)return true; return false; }; wstring key; do key=low(s.n.app)+L"#"+std::to_wstring(k++); while(clash(key)); s.n.key=key; }
  for(size_t i=0;i<v.size();i++){ Src& s=v[i]; ULONGLONG t=GetTickCount64(); wstring k=s.n.title+L"\n"+s.n.artist+L"\n"+s.n.album; if(k!=s.track){ s.track=k; s.tries=0; s.nextCover=0; }
    // players often announce the title before its picture, so look again after one and four seconds, then leave it
    if(s.tries<3&&t>=s.nextCover){ auto d=thumb(ps[i]); s.tries++; s.nextCover=GetTickCount64()+(s.tries==1?1000:3000);
      if(d.empty()){ if(s.tries==1){ s.n.cover=0; s.hash=0; } } else { unsigned long long x=1469598103934665603ull; for(BYTE b:d)x=(x^b)*1099511628211ull; if(x!=s.hash||!s.n.cover){ s.n.cover=decode(d.data(),(unsigned)d.size(),s.n.spotify); s.hash=x; } } } }
  std::stable_sort(v.begin(),v.end(),[](const Src&a,const Src&b){ return a.n.key<b.n.key; }); // a fixed order, so nothing jumps about under the mouse
  bool diff; { std::lock_guard<std::mutex> l(mx); diff=v.size()!=all_.size(); for(auto&s:v){ Src* o=byKey(s.n.key); if(!o){ diff=true; continue; } double p=posNow(*o); ULONGLONG t=GetTickCount64(); s.holdPos=o->holdPos; s.holdPlay=o->holdPlay; s.holdMode=o->holdMode; if(s.n.title==o->n.title){ if(t<o->holdPos){ s.n.pos=p; s.at=t; } if(t<o->holdPlay)s.n.playing=o->n.playing; if(t<o->holdMode){ s.n.shuffle=o->n.shuffle; s.n.repeat=o->n.repeat; } } const Now&a=s.n,&b=o->n;
      diff=diff||a.playing!=b.playing||a.canNext!=b.canNext||a.canPrev!=b.canPrev||a.canSeek!=b.canSeek||a.shuffle!=b.shuffle||a.repeat!=b.repeat||a.title!=b.title||a.artist!=b.artist||a.album!=b.album||a.cover!=b.cover||fabs(a.len-b.len)>.5||fabs(posNow(s)-p)>1.5; } all_.swap(v); }
  if(diff)changed(); return GetTickCount64()<quick?90:500; } // just after a button was pressed, look more often
void start(){ wMedia.begin(L"media",tick,off); }
// Finds the live session behind a key again, because Windows may have replaced it since the last look.
static bool live(const wstring& key,Obj& out){ wstring app,title; { std::lock_guard<std::mutex> l(mx); Src* s=byKey(key); if(!s)return false; app=s->n.app; title=s->n.title; } vector<Obj> ss; if(FAILED(sessions(ss)))return false; vector<size_t> m; for(size_t i=0;i<ss.size();i++)if(ss[i].str(Session::SourceAppUserModelId)==app)m.push_back(i); if(m.empty())return false; size_t w=m[0]; if(m.size()>1)for(size_t i:m){ Obj p=propsOf(ss[i]); if(p&&p.str(Props::Title)==title){ w=i; break; } } out=std::move(ss[w]); return true; }
static wstring keyOr(const wstring& k){ if(!k.empty())return k; std::lock_guard<std::mutex> l(mx); Src* s=chosen(); return s?s->n.key:L""; }
template<class... A> static void send(const wstring& key,int slot,int bit,A... a){ wMedia.post([=]{ Obj s; if(!live(key,s))return; wMedia.trial.arm(bit); quick=GetTickCount64()+2000; wait(s.raw(slot,a...),2000); }); } // the thread polls again right after
static bool own(const wstring& k){ return k.compare(0,4,L"own#")==0; }
void toggle(const wstring& k0){ wstring k=keyOr(k0); bool on; { std::lock_guard<std::mutex> l(mx); Src* s=byKey(k); if(!s)return; s->n.pos=posNow(*s); s->at=GetTickCount64(); on=s->n.playing=!s->n.playing; s->holdPlay=s->at+(own(k)?1500:800); if(k0.empty())pick=k; } if(own(k))spotify::control(k,spotify::TOGGLE,on); else send(k,Session::TryTogglePlayPauseAsync,4); changed(); }
void next(){ wstring k=keyOr(L""); if(own(k))spotify::control(k,spotify::NEXT); else send(k,Session::TrySkipNextAsync,8); }
void prev(){ wstring k=keyOr(L""); if(own(k))spotify::control(k,spotify::PREV); else send(k,Session::TrySkipPreviousAsync,16); }
void seek(double t){ if(!(t>0))t=0; wstring k=keyOr(L""); { std::lock_guard<std::mutex> l(mx); Src* s=byKey(k); if(!s||!s->n.canSeek)return; if(s->n.len>0)t=std::min(t,s->n.len); s->n.pos=t; s->at=GetTickCount64(); s->holdPos=s->at+1500; } changed(); if(own(k)){ spotify::control(k,spotify::SEEK,t); return; }
  wMedia.post([t,k]{ Obj x; if(!live(k,x))return; long long a=x.get(Session::GetTimelineProperties,I_Timeline).val<long long>(Timeline::StartTime,0); wMedia.trial.arm(32); wait(x.raw(Session::TryChangePlaybackPositionAsync,a+(long long)(t*1e7)),2000); }); }
void setShuffle(bool on){ wstring k=keyOr(L""); { std::lock_guard<std::mutex> l(mx); Src* s=byKey(k); if(!s)return; s->n.shuffle=on; s->holdMode=GetTickCount64()+1500; } changed(); if(own(k))spotify::control(k,spotify::SHUFFLE,on); else send(k,Session::TryChangeShuffleActiveAsync,64,(BYTE)on); }
void setRepeat(int r){ r=std::clamp(r,0,2); wstring k=keyOr(L""); { std::lock_guard<std::mutex> l(mx); Src* s=byKey(k); if(!s)return; s->n.repeat=r; s->holdMode=GetTickCount64()+1500; } changed(); if(own(k))spotify::control(k,spotify::REPEAT,r); else send(k,Session::TryChangeAutoRepeatModeAsync,128,r); }
void setVolume(float v){ wstring k=keyOr(L""); spotify::volume(v,k==L"own#engine"); }
}
namespace notif {
static std::mutex& mx=*new std::mutex; static vector<Note>& notes=*new vector<Note>; static std::set<unsigned>& gone=*new std::set<unsigned>; // gone = dismissed here, Windows may still list it for a moment
static Access acc=UNKNOWN; static long long seen=0; static Obj& lis=*new Obj;
Access access(){ std::lock_guard<std::mutex> l(mx); return acc; }
vector<Note> list(){ std::lock_guard<std::mutex> l(mx); return notes; }
int unread(){ std::lock_guard<std::mutex> l(mx); int n=0; for(auto&x:notes)n+=x.time>seen; return n; }
static wstring file(){ return dataDir()+L"\\notif-read"; }
static void setAccess(Access a){ bool d; { std::lock_guard<std::mutex> l(mx); d=acc!=a||(a!=ALLOWED&&!notes.empty()); acc=a; if(a!=ALLOWED)notes.clear(); } if(d)changed(); }
static void off(){ setAccess(UNSUPPORTED); }
static Note read(const Obj& u){ Note o; o.id=u.val<UINT32>(UserNote::Id,0); long long t=u.val<long long>(UserNote::CreationTime,0); o.time=t>116444736000000000ll?(t-116444736000000000ll)/10000000:0;
  if(Obj a=u.get(UserNote::AppInfo,I_AppInf)){ o.aumid=a.str(AppInf::AppUserModelId); o.app=a.get(AppInf::DisplayInfo,I_AppDisp).str(AppDisp::DisplayName); }
  Obj v=u.get(UserNote::Notification,I_Toast).get(Toast::Visual,I_Visual); Hs g(L"ToastGeneric"); Obj b=v.get(Visual::GetBinding,I_Binding,g.h); if(!b)b=v.raw(Visual::Bindings).get(Vec::GetAt,I_Binding,(UINT32)0); // older templates have another name
  Obj t2=b.raw(Binding::GetTextElements); UINT32 n=t2.val<UINT32>(Vec::Size,0); bool first=true; for(UINT32 i=0;i<n&&i<16;i++){ wstring s=t2.get(Vec::GetAt,I_Text,i).str(Text::Text); if(s.empty())continue; if(first){ o.title=s; first=false; } else o.body+=(o.body.empty()?L"":L"\n")+s; } return o; }
static int tick(){
  static bool asked=false; static int fails=0; auto fail=[&](HRESULT h){ if(missing(h)){ off(); return 60000; } if(++fails>4)off(); return 3000; };
  if(!asked){ long long v=strtoll(slurp(file()).c_str(),0,10); std::lock_guard<std::mutex> l(mx); seen=std::max(seen,v); }
  if(!lis){ Obj f; HRESULT h=factory(L"Windows.UI.Notifications.Management.UserNotificationListener",I_ListenerStatics,f); if(FAILED(h)){ asked=true; return fail(h); } lis=f.get(Statics::Current,I_Listener); if(!lis){ asked=true; return fail(E_FAIL); } }
  int a=0; HRESULT h=lis.call(Listener::GetAccessStatus,&a); if(FAILED(h)){ asked=true; lis.drop(); return fail(h); }
  if(!a&&!asked){ asked=true; Obj op=lis.raw(Listener::RequestAccessAsync); if(op&&wait(op,60000))a=op.val<int>(Async::GetResults,0); } asked=true; // Windows may show a question here, so leave time for an answer
  if(a!=1){ fails=0; setAccess(a==2?DENIED:UNKNOWN); return 3000; }
  Obj op; h=lis.call(Listener::GetNotificationsAsync,(UINT32)1,(void**)&op.p); if(FAILED(h)){ op.p=0; return fail(h); } if(!wait(op,5000))return fail(E_FAIL); Obj all=op.raw(Async::GetResults); if(!all)return fail(E_FAIL); fails=0; // some Windows versions say "allowed" and then refuse the list
  UINT32 n=all.val<UINT32>(Vec::Size,0); vector<Note> v; if(n)wNotif.trial.arm(2); for(UINT32 i=0;i<n&&i<300;i++)if(Obj u=all.get(Vec::GetAt,I_UserNote,i))v.push_back(read(u));
  std::stable_sort(v.begin(),v.end(),[](const Note&p,const Note&q){ return p.time>q.time; });
  bool d; { std::lock_guard<std::mutex> l(mx); std::set<unsigned> still; for(auto&x:v)if(gone.count(x.id))still.insert(x.id); gone=still; v.erase(std::remove_if(v.begin(),v.end(),[](const Note&x){ return gone.count(x.id)>0; }),v.end());
    d=acc!=ALLOWED||v.size()!=notes.size(); for(size_t i=0;i<v.size()&&!d;i++)d=v[i].id!=notes[i].id||v[i].time!=notes[i].time||v[i].title!=notes[i].title||v[i].body!=notes[i].body||v[i].app!=notes[i].app; acc=ALLOWED; notes.swap(v); }
  if(d)changed(); return 3000; }
void start(){ wNotif.begin(L"notif",tick,off); }
// Read up to the newest one we have shown, not up to "now": one that arrived since the last look must still count.
void markRead(){ bool d=false; long long v; { std::lock_guard<std::mutex> l(mx); for(auto&x:notes)if(x.time>seen){ seen=x.time; d=true; } v=seen; } if(d){ wNotif.post([v]{ spit(file(),std::to_string(v)); }); changed(); } }
static void drop(unsigned id){ if(FAILED(lis.call(Listener::RemoveNotification,(UINT32)id))){ std::lock_guard<std::mutex> l(mx); gone.erase(id); } }
void dismiss(unsigned id){ { std::lock_guard<std::mutex> l(mx); notes.erase(std::remove_if(notes.begin(),notes.end(),[=](const Note&x){ return x.id==id; }),notes.end()); gone.insert(id); } wNotif.post([id]{ wNotif.trial.arm(4); drop(id); }); changed(); }
void clearAll(){ vector<unsigned> ids; { std::lock_guard<std::mutex> l(mx); for(auto&x:notes){ ids.push_back(x.id); gone.insert(x.id); } notes.clear(); }
  wNotif.post([ids]{ wNotif.trial.arm(8); if(SUCCEEDED(lis.call(Listener::ClearNotifications)))return; for(auto i:ids)drop(i); }); changed(); } // refused all at once on some systems; one by one then
}
