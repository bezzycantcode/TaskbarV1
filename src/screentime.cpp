// Screen time: which app (and, in a browser, which website) is in front, second by second. Everything stays on this PC, and for websites only the bare domain is ever kept.
#include "widgets.h"
#include <uiautomation.h>
#include <mmdeviceapi.h>
#include <mutex>
#include <thread>
#include <atomic>
#include <set>
namespace screentime {
void flush();
typedef long long ll; static const ll DAYMS=86400000; static const int KEEP=60;
struct AppT{ ll ms=0; wstring name; }; struct DayT{ std::map<wstring,AppT> apps; std::map<wstring,ll> sites; bool loaded=false,dirty=false; };
static std::mutex mx,iox; static std::map<int,DayT> days; // mx: the numbers, held for moments only. iox: the files; always taken before mx
static HANDLE wakeIo=0,wakeWeb=0; static bool started=false;
static std::atomic<bool> wantSave{false},wantAudio{false}; static std::atomic<DWORD> heard{0};

// ---- dates ----
static ll serial(int d){ int y=d/10000,m=d/100%100; if(m<=2){ y--; m+=12; } return 365LL*y+y/4-y/100+y/400+(153*(m-3)+2)/5+d%100; }
static int dateAdd(int d,int n){ SYSTEMTIME s={}; s.wYear=d/10000; s.wMonth=d/100%100; s.wDay=d%100; FILETIME f; if(!SystemTimeToFileTime(&s,&f))return d; ULARGE_INTEGER u; u.LowPart=f.dwLowDateTime; u.HighPart=f.dwHighDateTime; u.QuadPart+=n*864000000000LL; f.dwLowDateTime=u.LowPart; f.dwHighDateTime=u.HighPart; if(!FileTimeToSystemTime(&f,&s))return d; return s.wYear*10000+s.wMonth*100+s.wDay; }
static int dateNow(ll* ms=0){ SYSTEMTIME s; GetLocalTime(&s); if(ms)*ms=((s.wHour*60+s.wMinute)*60+s.wSecond)*1000LL+s.wMilliseconds; return s.wYear*10000+s.wMonth*100+s.wDay; }
static wstring low(wstring s){ if(!s.empty())CharLowerBuffW(&s[0],s.size()); return s; }

// ---- the address bar text -> a bare domain ----
enum Web{ UNCLEAR,NOTWEB,SITE };
static Web domainOf(wstring s,wstring& out){
  out.clear(); wstring t; for(wchar_t c:s) if(!(c>=0x200B&&c<=0x200F)&&!(c>=0x202A&&c<=0x202E)&&!(c>=0x2060&&c<=0x2069)&&c!=0xFEFF)t+=c;
  size_t a=0,b=t.size(); while(a<b&&iswspace(t[a]))a++; while(b>a&&iswspace(t[b-1]))b--; s=t.substr(a,b-a); if(s.empty())return NOTWEB;
  size_t c=s.find_first_of(L":/?#"); bool scheme=false;
  if(c!=wstring::npos&&s[c]==L':'){ wstring k=low(s.substr(0,c)); bool slashes=s.compare(c,3,L"://")==0;
    if(slashes){ if(k==L"http"||k==L"https"){ scheme=true; s=s.substr(c+3); } else return k.find(L' ')==wstring::npos?NOTWEB:UNCLEAR; }
    else { size_t e=c+1; while(e<s.size()&&s[e]>=L'0'&&s[e]<=L'9')e++; bool port=e>c+1&&e-c<=6&&(e==s.size()||wcschr(L"/?#",s[e])); if(!port){ static const std::set<wstring> k0={L"about",L"file",L"data",L"blob",L"javascript",L"view-source",L"mailto",L"chrome",L"edge"}; return k0.count(k)||(k.size()==1&&iswalpha(k[0]))?NOTWEB:UNCLEAR; } } }
  s=s.substr(0,s.find_first_of(L"/?#\\")); size_t at=s.rfind(L'@'); if(at!=wstring::npos){ if(!scheme)return UNCLEAR; s=s.substr(at+1); }
  if(!s.empty()&&s[0]==L'[')return UNCLEAR; size_t p=s.find(L':'); bool port=p!=wstring::npos; s=low(s.substr(0,p)); while(!s.empty()&&s.back()==L'.')s.pop_back();
  if(s.compare(0,4,L"www.")==0&&s.find(L'.',4)!=wstring::npos)s=s.substr(4); if(s.empty()||s.size()>253)return UNCLEAR;
  if(s==L"localhost"){ if(!scheme&&!port)return UNCLEAR; out=s; return SITE; }
  vector<wstring> l(1); for(wchar_t ch:s){ if(ch==L'.'){ l.push_back(L""); continue; } if(!(ch==L'-'||ch==L'_'||(ch<128?iswalnum(ch)!=0:(iswalpha(ch)||ch>=0x300))))return UNCLEAR; l.back()+=ch; }
  if(l.size()<2)return UNCLEAR; for(auto&x:l)if(x.empty()||x.size()>63||x[0]==L'-'||x.back()==L'-')return UNCLEAR;
  bool num=true; for(auto&x:l)for(wchar_t ch:x)if(ch<L'0'||ch>L'9')num=false; if(num){ if(l.size()!=4)return UNCLEAR; for(auto&x:l)if(x.size()>3||_wtoi(x.c_str())>255)return UNCLEAR; out=s; return SITE; }
  auto&z=l.back(); if(z.compare(0,4,L"xn--")){ if(z.size()<2&&z[0]<128)return UNCLEAR; for(wchar_t ch:z)if(ch<128&&!iswalpha(ch))return UNCLEAR; } out=s; return SITE; }
// Titles and buttons that mark a private window. Being wrong here only means a site is not counted.
static bool isPrivate(const wstring& text,bool button){ wstring s=low(text); for(auto k:{L"inprivate",L"incognito",L"private browsing",L"inkognito",L"inc\u00f3gnito",L"navigation priv\u00e9e",L"privater modus",L"navegaci\u00f3n privada",L"navega\u00e7\u00e3o privada",L"navigazione anonima",L"(private)"})if(s.find(k)!=wstring::npos)return true; if(button)for(auto k:{L"private window",L"private tab",L"window with tor"})if(s.find(k)!=wstring::npos)return true; return false; }

// ---- files: one plain text file a day ----
static wstring folder(){ return dataDir()+L"\\screentime"; }
static wstring fileOf(int d){ return folder()+L"\\"+std::to_wstring(d)+L".txt"; }
static wstring clean(wstring s){ for(auto&c:s)if(c<32)c=L' '; return s; }
static void parse(const string& t,DayT& d){ size_t i=0,rows=0; while(i<t.size()&&rows++<20000){ size_t e=t.find('\n',i); if(e==string::npos)e=t.size(); string l=t.substr(i,e-i); i=e+1; if(!l.empty()&&l.back()=='\r')l.pop_back();
    if(l.size()<5||l.size()>6000||l[1]!='\t'||(l[0]!='A'&&l[0]!='S')||l[2]<'0'||l[2]>'9')continue; char* q; ll ms=strtoll(l.c_str()+2,&q,10); if(*q!='\t'||ms<=0||ms>DAYMS)continue; wstring r=widen(string(q+1));
    if(l[0]=='S'){ wstring c; if(domainOf(L"https://"+r,c)==SITE&&c==r)d.sites[r]=std::min(DAYMS,d.sites[r]+ms); }
    else { size_t k=r.find(L'\t'); if(k==wstring::npos||k+1>=r.size())continue; auto&a=d.apps[r.substr(k+1)]; a.ms=std::min(DAYMS,a.ms+ms); if(a.name.empty())a.name=r.substr(0,k); } } }
static bool readAll(const wstring& p,string& s){ HANDLE h=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE)return false; LARGE_INTEGER z={}; bool ok=GetFileSizeEx(h,&z)&&z.QuadPart<4000000; if(ok){ s.resize((size_t)z.QuadPart); DWORD n=0; ok=s.empty()||ReadFile(h,&s[0],s.size(),&n,0); s.resize(n); } CloseHandle(h); return ok; }
static void ensure(int date){ // iox held. Adds what is on disk to what was counted since, once
  { std::lock_guard<std::mutex> l(mx); auto i=days.find(date); if(i!=days.end()&&i->second.loaded)return; } DayT f; string s; if(readAll(fileOf(date),s))parse(s,f);
  std::lock_guard<std::mutex> l(mx); auto&d=days[date]; for(auto&a:f.apps){ auto&x=d.apps[a.first]; x.ms+=a.second.ms; if(x.name.empty())x.name=a.second.name; } for(auto&a:f.sites)d.sites[a.first]+=a.second; d.loaded=true; }
static bool save(int date){ ensure(date); string o; { std::lock_guard<std::mutex> l(mx); auto&d=days[date]; d.dirty=false; for(auto&a:d.apps)o+="A\t"+std::to_string(a.second.ms)+"\t"+narrow(clean(a.second.name))+"\t"+narrow(a.first)+"\n"; for(auto&a:d.sites)o+="S\t"+std::to_string(a.second)+"\t"+narrow(a.first)+"\n"; }
  CreateDirectoryW(folder().c_str(),0); wstring p=fileOf(date),t=p+L".tmp"; HANDLE h=CreateFileW(t.c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); bool ok=h!=INVALID_HANDLE_VALUE; if(ok){ DWORD n=0; ok=WriteFile(h,o.data(),o.size(),&n,0)&&n==o.size()&&FlushFileBuffers(h); CloseHandle(h); ok=ok&&MoveFileExW(t.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING); }
  if(!ok){ DeleteFileW(t.c_str()); std::lock_guard<std::mutex> l(mx); days[date].dirty=true; } return ok; }
static void saveDirty(){ vector<int> v; { std::lock_guard<std::mutex> l(mx); for(auto&d:days)if(d.second.dirty)v.push_back(d.first); } for(int d:v)save(d); }
static vector<int> onDisk(){ vector<int> v; WIN32_FIND_DATAW f; HANDLE h=FindFirstFileW((folder()+L"\\*.txt").c_str(),&f); if(h!=INVALID_HANDLE_VALUE){ do{ wstring n=f.cFileName; if(n.size()==12&&n.find_first_not_of(L"0123456789")==8){ int d=_wtoi(n.c_str()),m=d/100%100,q=d%100; if(d>16010101&&m>=1&&m<=12&&q>=1&&q<=31)v.push_back(d); } }while(FindNextFileW(h,&f)); FindClose(h); } return v; }
static void prune(int now){ for(int d:onDisk())if(serial(now)-serial(d)>=KEEP)DeleteFileW(fileOf(d).c_str()); std::lock_guard<std::mutex> l(mx); for(auto i=days.begin();i!=days.end();)if(serial(now)-serial(i->first)>=KEEP)i=days.erase(i); else ++i; }
void flush(){ std::lock_guard<std::mutex> f(iox); saveDirty(); }
void clear(){ std::lock_guard<std::mutex> f(iox); for(int d:onDisk()){ DeleteFileW(fileOf(d).c_str()); DeleteFileW((fileOf(d)+L".tmp").c_str()); } std::lock_guard<std::mutex> l(mx); days.clear(); days[dateNow()].loaded=true; }

// ---- adding up ----
static void addTo(int date,ll ms,const wstring& exe,const wstring& name,const wstring& site){ if(ms<=0)return; auto&d=days[date]; if(!exe.empty()){ auto&a=d.apps[exe]; a.ms+=ms; if(!name.empty())a.name=name; } if(!site.empty())d.sites[site]+=ms; d.dirty=true; }
// intoDay = ms since midnight: a tick that straddles midnight is split between the two days
static void add(int date,ll intoDay,ll ms,const wstring& exe,const wstring& name,const wstring& site){ std::lock_guard<std::mutex> l(mx); if(intoDay<ms){ addTo(dateAdd(date,-1),ms-intoDay,exe,name,site); ms=intoDay; } addTo(date,ms,exe,name,site); }
int today(){ int t=dateNow(); std::lock_guard<std::mutex> l(mx); auto i=days.find(t); ll n=0; if(i!=days.end())for(auto&a:i->second.apps)n+=a.second.ms; return n/1000; }
static vector<Row> sorted(std::map<wstring,std::pair<ll,Row>>& m){ vector<Row> v; for(auto&x:m){ x.second.second.seconds=x.second.first/1000; if(x.second.second.seconds>0)v.push_back(x.second.second); } std::stable_sort(v.begin(),v.end(),[](const Row&a,const Row&b){ return a.seconds>b.seconds; }); return v; }
template<class F> static void each(int n,F f){ int t=dateNow(),from=dateAdd(t,1-std::max(1,std::min(n,3660))); for(auto i=days.rbegin();i!=days.rend();++i)if(i->first>=from&&i->first<=t)f(i->second); }
// Grouped by name, so an app that changes folder with every update is still one row; the newest folder wins
vector<Row> apps(int n){ std::map<wstring,std::pair<ll,Row>> m; std::lock_guard<std::mutex> l(mx); each(n,[&](DayT& d){ std::map<wstring,ll> best; for(auto&a:d.apps){ wstring k=low(a.second.name); bool isNew=!m.count(k); auto&r=m[k]; if(isNew||(best.count(k)&&a.second.ms>best[k])){ r.second.name=a.second.name; r.second.exe=a.first; best[k]=a.second.ms; } r.first+=a.second.ms; } }); return sorted(m); }
vector<Row> sites(int n){ std::map<wstring,std::pair<ll,Row>> m; std::lock_guard<std::mutex> l(mx); each(n,[&](DayT& d){ for(auto&a:d.sites){ auto&r=m[a.first]; r.second.name=a.first; r.first+=a.second; } }); return sorted(m); }
vector<Day> lastDays(int n){ n=std::max(1,std::min(n,3660)); int t=dateNow(); vector<Day> v; std::lock_guard<std::mutex> l(mx); for(int i=n-1;i>=0;i--){ Day d; d.date=dateAdd(t,-i); auto k=days.find(d.date); ll s=0; if(k!=days.end())for(auto&a:k->second.apps)s+=a.second.ms; d.seconds=s/1000; v.push_back(d); } return v; }

// ---- websites: a slow browser only ever holds up this thread ----
struct Tab{ wstring title,site; bool known=false; ll owed=0; }; static std::map<HWND,Tab> tabs; // under mx. owed = time since the title changed, credited once the site is known
struct Ask{ HWND h=0; wstring title; }; static Ask ask;
struct Win{ IUIAutomationElement* bar=0; bool priv=false; ULONGLONG again=0; };
static wstring bs(BSTR b){ wstring s=b?wstring(b,SysStringLen(b)):L""; SysFreeString(b); return s; }
static wstring titleOf(HWND h){ wchar_t b[300]=L""; InternalGetWindowText(h,b,300); return b; }
// Looks through the browser's own buttons only: never inside the page or the tab strip
static void scan(IUIAutomation* ui,HWND h,Win& w){
  IUIAutomationCacheRequest* cr=0; IUIAutomationCondition* all=0; IUIAutomationElement* root=0; ui->CreateCacheRequest(&cr); ui->get_ControlViewCondition(&all); if(cr&&all&&SUCCEEDED(ui->ElementFromHandle(h,&root))&&root){
    for(int p:{UIA_ControlTypePropertyId,UIA_NamePropertyId,UIA_AutomationIdPropertyId,UIA_AcceleratorKeyPropertyId,UIA_AccessKeyPropertyId,UIA_IsValuePatternAvailablePropertyId})cr->AddProperty(p);
    vector<std::pair<IUIAutomationElement*,int>> q; q.push_back({root,0}); root=0; int best=0; ULONGLONG t0=GetTickCount64();
    for(size_t i=0;i<q.size()&&q.size()<700&&GetTickCount64()-t0<4000;i++){ IUIAutomationElementArray* a=0; if(q[i].second>16||FAILED(q[i].first->FindAllBuildCache(TreeScope_Children,all,cr,&a))||!a)continue; int n=0; a->get_Length(&n);
      for(int j=0;j<n&&j<200;j++){ IUIAutomationElement* e=0; if(FAILED(a->GetElement(j,&e))||!e)continue; CONTROLTYPEID ct=0; e->get_CachedControlType(&ct); BSTR b=0; e->get_CachedName(&b); wstring name=bs(b);
        if((ct==UIA_ButtonControlTypeId||ct==UIA_MenuItemControlTypeId||ct==UIA_SplitButtonControlTypeId)&&name.size()<60&&low(name).compare(0,4,L"new ")&&isPrivate(name,true))w.priv=true;
        if(ct==UIA_EditControlTypeId||ct==UIA_ComboBoxControlTypeId){ VARIANT v; VariantInit(&v); e->GetCachedPropertyValue(UIA_IsValuePatternAvailablePropertyId,&v); bool val=v.vt==VT_BOOL&&v.boolVal; VariantClear(&v);
          if(val){ b=0; e->get_CachedAutomationId(&b); wstring id=low(bs(b)); b=0; e->get_CachedAcceleratorKey(&b); wstring key=low(bs(b)); b=0; e->get_CachedAccessKey(&b); key+=L" "+low(bs(b)); wstring nm=low(name);
            int s=id.find(L"urlbar")!=wstring::npos||key.find(L"ctrl+l")!=wstring::npos?4:nm.find(L"address")!=wstring::npos?3:id.find(L"search")!=wstring::npos||nm.find(L"find")!=wstring::npos?1:2; if(s>best){ best=s; if(w.bar)w.bar->Release(); w.bar=e; e->AddRef(); } } }
        if(ct==UIA_DocumentControlTypeId||ct==UIA_TabItemControlTypeId||ct==UIA_MenuItemControlTypeId||ct==UIA_ButtonControlTypeId||ct==UIA_TextControlTypeId||ct==UIA_ImageControlTypeId)e->Release(); else q.push_back({e,q[i].second+1}); }
      a->Release(); }
    for(auto&e:q)e.first->Release(); }
  if(root)root->Release(); if(all)all->Release(); if(cr)cr->Release(); }
static Web look(IUIAutomation* ui,HWND h,Win& w,wstring& site){
  if(w.priv)return NOTWEB; ULONGLONG now=GetTickCount64(); if(!w.bar){ if(now<w.again)return UNCLEAR; w.again=now+15000; scan(ui,h,w); if(w.priv)return NOTWEB; if(!w.bar)return UNCLEAR; }
  IUIAutomationElement* root=0; BSTR b=0; if(SUCCEEDED(ui->ElementFromHandle(h,&root))&&root){ root->get_CurrentName(&b); root->Release(); if(isPrivate(bs(b),false))return NOTWEB; }
  BOOL typing=FALSE; if(FAILED(w.bar->get_CurrentHasKeyboardFocus(&typing))){ w.bar->Release(); w.bar=0; return UNCLEAR; } if(typing)return UNCLEAR; // an address being typed is not a visit
  IUIAutomationValuePattern* v=0; HRESULT r=w.bar->GetCurrentPatternAs(UIA_ValuePatternId,__uuidof(IUIAutomationValuePattern),(void**)&v); b=0; if(SUCCEEDED(r)&&v)r=v->get_CurrentValue(&b); if(v)v->Release(); else r=E_FAIL;
  if(FAILED(r)){ w.bar->Release(); w.bar=0; return UNCLEAR; } return domainOf(bs(b),site); }
static void webThread(){
  if(FAILED(CoInitializeEx(0,COINIT_MULTITHREADED)))return; IUIAutomation* ui=0; IUIAutomation2* u2=0; if(SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation8),0,CLSCTX_INPROC_SERVER,__uuidof(IUIAutomation2),(void**)&u2))&&u2){ u2->put_ConnectionTimeout(1500); u2->put_TransactionTimeout(1500); ui=u2; } else CoCreateInstance(__uuidof(CUIAutomation),0,CLSCTX_INPROC_SERVER,__uuidof(IUIAutomation),(void**)&ui);
  if(!ui)return; std::map<HWND,Win> wins;
  for(;;){ WaitForSingleObject(wakeWeb,INFINITE); Ask a; { std::lock_guard<std::mutex> l(mx); a=ask; ask.h=0; } if(!a.h||!IsWindow(a.h)||IsHungAppWindow(a.h)||titleOf(a.h)!=a.title)continue;
    for(auto i=wins.begin();i!=wins.end();)if(!IsWindow(i->first)){ if(i->second.bar)i->second.bar->Release(); i=wins.erase(i); } else ++i;
    wstring site; Web r=look(ui,a.h,wins[a.h],site); if(r==UNCLEAR||titleOf(a.h)!=a.title)continue; ll in; int t=dateNow(&in);
    std::lock_guard<std::mutex> l(mx); auto i=tabs.find(a.h); if(i==tabs.end()||i->second.title!=a.title)continue; auto&k=i->second; k.known=true; k.site=r==SITE?site:L""; if(r==SITE&&k.owed)addTo(t,std::min(in,k.owed),L"",L"",site); k.owed=0; } }

// ---- files and "is something playing?" ----
struct IMeter:public IUnknown{ virtual HRESULT WINAPI GetPeakValue(float*)=0; }; static const IID kMeter={0xc02216f6,0x8c67,0x4b5b,{0x9d,0x00,0xd0,0x08,0xe7,0x3e,0x00,0x64}}; // the first method of IAudioMeterInformation, which some compiler headers lack
static bool playing(){ bool on=false; IMMDeviceEnumerator* e=0; IMMDevice* d=0; IMeter* m=0; if(SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator),0,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),(void**)&e))&&e){ if(SUCCEEDED(e->GetDefaultAudioEndpoint(eRender,eMultimedia,&d))&&d){ float p=0; if(SUCCEEDED(d->Activate(kMeter,CLSCTX_ALL,0,(void**)&m))&&m){ on=SUCCEEDED(m->GetPeakValue(&p))&&p>.0005f; m->Release(); } d->Release(); } e->Release(); } return on; }
static void ioThread(){
  CoInitializeEx(0,COINIT_MULTITHREADED); int day=dateNow(); { std::lock_guard<std::mutex> f(iox); prune(day); for(int d:onDisk())ensure(d); }
  for(;;){ WaitForSingleObject(wakeIo,INFINITE); if(wantAudio.exchange(false)&&playing())heard=GetTickCount()|1; if(wantSave.exchange(false)){ std::lock_guard<std::mutex> f(iox); saveDirty(); int t=dateNow(); if(t!=day)prune(day=t); } } }
void start(){ if(started)return; started=true; { std::lock_guard<std::mutex> f(iox); ensure(dateNow()); } wakeIo=CreateEventW(0,0,0,0); wakeWeb=CreateEventW(0,0,0,0); std::thread(ioThread).detach(); std::thread(webThread).detach(); }

// ---- once a second ----
static wstring exeOf(DWORD pid){ struct P{ wstring exe; ULONGLONG t; }; static std::map<DWORD,P> cache; ULONGLONG now=GetTickCount64(); auto i=cache.find(pid); if(i!=cache.end()&&now-i->second.t<30000)return i->second.exe; if(cache.size()>200)cache.clear(); // ids are reused, so look again now and then
  wstring s; HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,0,pid); if(p){ wchar_t b[1024]; DWORD n=1024; if(QueryFullProcessImageNameW(p,0,b,&n))s=b; CloseHandle(p); } cache[pid]={s,now}; return s; }
static wstring fileName(const wstring& p){ return low(p.substr(p.find_last_of(L'\\')+1)); }
static bool fullScreen(HWND h){ RECT r; MONITORINFO m={sizeof m}; LONG s=GetWindowLongW(h,GWL_STYLE); if(IsZoomed(h)&&(s&WS_THICKFRAME))return false; return GetWindowRect(h,&r)&&GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&m)&&r.left<=m.rcMonitor.left&&r.top<=m.rcMonitor.top&&r.right>=m.rcMonitor.right&&r.bottom>=m.rcMonitor.bottom; }
static bool counts(HWND h,wstring& exe,wstring& file){
  if(!h||h==GetShellWindow())return false; DWORD pid=0; GetWindowThreadProcessId(h,&pid); if(!pid||pid==GetCurrentProcessId())return false; exe=exeOf(pid); file=fileName(exe);
  if(file==L"applicationframehost.exe"){ HWND c=FindWindowExW(h,0,L"Windows.UI.Core.CoreWindow",0); if(!c)return false; GetWindowThreadProcessId(c,&pid); exe=exeOf(pid); file=fileName(exe); } if(exe.empty())return false;
  static const std::set<wstring> skip={L"applicationframehost.exe",L"lockapp.exe",L"logonui.exe",L"searchhost.exe",L"searchapp.exe",L"searchui.exe",L"startmenuexperiencehost.exe",L"shellexperiencehost.exe",L"shellhost.exe",L"textinputhost.exe",L"dwm.exe",L"consent.exe"}; if(skip.count(file)||(file.size()>4&&file.substr(file.size()-4)==L".scr"))return false;
  if(file==L"explorer.exe"){ wchar_t c[64]=L""; GetClassNameW(h,c,64); return !wcscmp(c,L"CabinetWClass")||!wcscmp(c,L"ExploreWClass")||!wcscmp(c,L"OperationStatusWindow")||!wcscmp(c,L"#32770"); } return true; } // folders count, the desktop and taskbar do not
void tick(){
  if(!started)return; static ULONGLONG last=0,saved=0,asked=0; static int lastDate=0; ULONGLONG now=GetTickCount64(); if(!last){ last=saved=now; return; } ll ms=std::min<ULONGLONG>(now-last,5000); last=now;
  ll in; int date=dateNow(&in); if(now-saved>=60000||(lastDate&&date!=lastDate)){ saved=now; wantSave=true; SetEvent(wakeIo); } lastDate=date;
  HWND h=GetForegroundWindow(); wstring exe,file; if(!counts(h,exe,file))return;
  LASTINPUTINFO li={sizeof li}; DWORD idle=GetLastInputInfo(&li)?GetTickCount()-li.dwTime:0; if(idle>90000&&idle<10800000&&(now/1000)%2==0){ wantAudio=true; SetEvent(wakeIo); }
  if(idle>120000){ DWORD a=heard; if(idle>10800000||!(fullScreen(h)||(a&&GetTickCount()-a<30000)))return; }
  static const std::set<wstring> web={L"chrome.exe",L"msedge.exe",L"firefox.exe",L"brave.exe",L"opera.exe",L"vivaldi.exe",L"arc.exe"}; wstring site;
  if(web.count(file)){ wstring t=titleOf(h); if(!t.empty()&&!isPrivate(t,false)){ std::lock_guard<std::mutex> l(mx); if(tabs.size()>40){ for(auto i=tabs.begin();i!=tabs.end();)if(!IsWindow(i->first))i=tabs.erase(i); else ++i; }
      auto&k=tabs[h]; if(k.title!=t){ k=Tab(); k.title=t; } site=k.site; if(!k.known)k.owed=std::min<ll>(k.owed+ms,6000); if(now-asked>=1900){ asked=now; ask.h=h; ask.title=t; SetEvent(wakeWeb); } } }
  add(date,in,ms,exe,exeName(exe),site); }
}
