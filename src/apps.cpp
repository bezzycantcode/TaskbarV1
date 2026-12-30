// Which apps are pinned / running, and their icons.
#include "app.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <set>
vector<AppP> apps;
static wstring lower(wstring s){ CharLowerBuffW(&s[0],s.size()); return s; }
static wstring baseName(const wstring& p){ size_t a=p.find_last_of(L"\\/"); wstring b=a==wstring::npos?p:p.substr(a+1); size_t d=b.rfind(L'.'); return d==wstring::npos?b:b.substr(0,d); }
wstring winTitle(HWND h){ wchar_t b[300]=L""; InternalGetWindowText(h,b,300); return b; }
static wstring explorerExe(){ wchar_t b[MAX_PATH]; GetWindowsDirectoryW(b,MAX_PATH); return wstring(b)+L"\\explorer.exe"; }

string appId(const App& a){ wstring k=lower(!a.aumid.empty()?a.aumid:!a.exe.empty()?a.exe:a.launch); unsigned h=2166136261u; for(wchar_t c:k){ h^=c; h*=16777619u; } char b[20]; snprintf(b,20,"app:%08x",h); return b; }
static bool webApp(const wstring& id){ return id.find(L"_crx_")!=wstring::npos; } // a website installed as an app by Brave, Chrome and the like: it runs inside the browser but has a name of its own
struct WinInfo{ wstring aumid,exe,name,site; DWORD pid=0; DWORD born=0; bool settled=false; };
static std::map<HWND,WinInfo> info;
static wstring storeStr(IPropertyStore* ps,const PROPERTYKEY& k){ wstring r; PROPVARIANT v; PropVariantInit(&v); if(SUCCEEDED(ps->GetValue(k,&v))&&v.vt==VT_LPWSTR&&v.pwszVal) r=v.pwszVal; PropVariantClear(&v); return r; }
static wstring fileDesc(const wstring& exe){
  static std::map<wstring,wstring> cache; auto i=cache.find(exe); if(i!=cache.end())return i->second; wstring out;
  DWORD z,n=GetFileVersionInfoSizeW(exe.c_str(),&z); if(n){ vector<BYTE> b(n); struct LP{WORD l,c;}*t; UINT tl; wchar_t* s; UINT sl;
    if(GetFileVersionInfoW(exe.c_str(),0,n,b.data())&&VerQueryValueW(b.data(),L"\\VarFileInfo\\Translation",(void**)&t,&tl)&&tl>=4){ wchar_t q[80]; swprintf(q,80,L"\\StringFileInfo\\%04x%04x\\FileDescription",t->l,t->c); if(VerQueryValueW(b.data(),q,(void**)&s,&sl)&&sl>1) out=s; } }
  while(!out.empty()&&iswspace(out.back()))out.pop_back();
  if(out.empty())out=baseName(exe); return cache[exe]=out;
}
wstring exeName(const wstring& e){ return fileDesc(e); }
static WinInfo& winInfo(HWND h){
  WinInfo& w=info[h]; DWORD now=GetTickCount(); if(!w.born)w.born=now|1; if(w.settled)return w;
  if(now-w.born>4000)w.settled=true;   // apps may set their identity just after opening
  IPropertyStore* ps=0; if(SUCCEEDED(SHGetPropertyStoreForWindow(h,__uuidof(IPropertyStore),(void**)&ps))&&ps){ w.aumid=storeStr(ps,PKEY_AppUserModel_ID); if(webApp(w.aumid)){ wstring n=storeStr(ps,PKEY_AppUserModel_RelaunchDisplayNameResource); if(!n.empty()&&n[0]!=L'@')w.site=n; } ps->Release(); }
  if(w.exe.empty()){ GetWindowThreadProcessId(h,&w.pid); HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,0,w.pid);
    if(p){ wchar_t b[1024]; DWORD n=1024; if(QueryFullProcessImageNameW(p,0,b,&n)) w.exe=b;
      if(w.aumid.empty()){ typedef LONG(WINAPI*G)(HANDLE,UINT32*,PWSTR); static G g=(G)(void*)GetProcAddress(GetModuleHandleW(L"kernel32"),"GetApplicationUserModelId"); UINT32 l=1024; if(g&&g(p,&l,b)==0) w.aumid=b; }
      CloseHandle(p); } }
  if(!w.exe.empty()) w.name=fileDesc(w.exe);
  if(!w.site.empty())w.name=w.site; else if(w.name.empty()||lower(baseName(w.exe))==L"applicationframehost") w.name=winTitle(h);
  return w;
}
static bool taskWindow(HWND h){
  if(!IsWindowVisible(h))return false; LONG ex=GetWindowLongW(h,GWL_EXSTYLE); if((ex&WS_EX_TOOLWINDOW)&&!(ex&WS_EX_APPWINDOW))return false; if((ex&WS_EX_NOACTIVATE)&&!(ex&WS_EX_APPWINDOW))return false;
  HWND o=GetWindow(h,GW_OWNER); if(o&&IsWindowVisible(o)&&!(ex&WS_EX_APPWINDOW))return false;
  DWORD ck=0; DwmGetWindowAttribute(h,DWMWA_CLOAKED,&ck,sizeof ck); if(ck)return false;
  if(!GetWindowTextLengthW(h))return false; wchar_t c[64]; GetClassNameW(h,c,64);
  static const wchar_t* skip[]={L"Progman",L"WorkerW",L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd",L"Windows.UI.Core.CoreWindow"}; for(auto s:skip) if(!wcscmp(c,s))return false;
  return true;
}
static BOOL CALLBACK enumCb(HWND h,LPARAM l){ if(taskWindow(h))((vector<HWND>*)l)->push_back(h); return TRUE; }
static bool matches(const App& a,const WinInfo& w){
  if(!a.aumid.empty()&&!w.aumid.empty()) return !lstrcmpiW(a.aumid.c_str(),w.aumid.c_str());
  return !a.exe.empty()&&!lstrcmpiW(a.exe.c_str(),w.exe.c_str());
}
bool refreshApps(){
  vector<HWND> v; EnumWindows(enumCb,(LPARAM)&v); std::reverse(v.begin(),v.end());
  std::set<HWND> live(v.begin(),v.end()); bool ch=false;
  static std::map<HWND,wstring> titles;
  for(auto i=info.begin();i!=info.end();) if(!IsWindow(i->first)){ titles.erase(i->first); i=info.erase(i);} else ++i;
  for(size_t i=0;i<apps.size();){ auto&w=apps[i]->wins; size_t n=w.size(); w.erase(std::remove_if(w.begin(),w.end(),[&](HWND h){ return !live.count(h)||!matches(*apps[i],winInfo(h)); }),w.end()); if(w.size()!=n){ ch=true; if(w.empty())apps[i]->flash=false; } if(w.empty()&&!apps[i]->pinned){ apps.erase(apps.begin()+i); ch=true; } else i++; }
  for(HWND h:v){ WinInfo& w=winInfo(h); wstring t=winTitle(h); if(titles[h]!=t){ titles[h]=t; ch=true; }
    App* f=0; for(auto&a:apps) if(matches(*a,w)){ f=a.get(); break; }
    if(!f){ auto a=std::make_shared<App>(); a->aumid=w.aumid;a->exe=w.exe;a->name=w.name; apps.push_back(a); f=a.get(); ch=true; }
    if(f->exe.empty()&&!w.exe.empty()) f->exe=w.exe; if(!w.site.empty()&&f->name!=w.site&&f->name==fileDesc(w.exe)){ f->name=w.site; if(f->pinned)savePinsFromApps(); ch=true; }
    if(std::find(f->wins.begin(),f->wins.end(),h)==f->wins.end()){ f->wins.push_back(h); ch=true; } }
  return ch;
}
// ---- icons, loaded on a background thread so the bar never stutters ----
struct Job{ AppP app; wstring aumid,exe,launch; HWND win; int px; }; struct Done{ AppP app; PixP pix; int px; };
static std::deque<Job> jobs; static vector<Done> done; static std::mutex mx; static std::condition_variable cv;
static PixP shellIcon(const wstring& name,int px){ IShellItemImageFactory* f=0; if(FAILED(SHCreateItemFromParsingName(name.c_str(),0,__uuidof(IShellItemImageFactory),(void**)&f))||!f)return 0; HBITMAP b=0; SIZE s={px,px}; HRESULT hr=f->GetImage(s,(SIIGBF)(SIIGBF_ICONONLY|SIIGBF_BIGGERSIZEOK),&b); f->Release(); PixP p; if(SUCCEEDED(hr)&&b)p=gfx::fromHBITMAP(b); if(b)DeleteObject(b); return p; }
static PixP winIcon(HWND h,int px){ DWORD_PTR r=0; for(int k:{ICON_BIG,ICON_SMALL2,ICON_SMALL}) if(!r) SendMessageTimeoutW(h,WM_GETICON,k,0,SMTO_ABORTIFHUNG,200,&r); if(!r)r=GetClassLongPtrW(h,GCLP_HICON); if(!r)r=GetClassLongPtrW(h,GCLP_HICONSM); return gfx::fromHICON((HICON)r,px); }
static PixP exeIcon(const wstring& p,int px){ HICON i=0; UINT id; if(PrivateExtractIconsW(p.c_str(),0,px,px,&i,&id,1,0)>=1&&i){ PixP r=gfx::fromHICON(i,px); DestroyIcon(i); return r; } return 0; }
// Store-style apps: read the app's own clean icon. The one Windows hands out has a coloured plate behind it.
static wstring packageDir(const wstring& family){
#ifdef BARSMITH_DEMO
  return L"C:\\pkg";
#endif
  typedef LONG(WINAPI*G)(PCWSTR,UINT32*,PWSTR*,UINT32*,WCHAR*); typedef LONG(WINAPI*P)(PCWSTR,UINT32*,PWSTR); HMODULE k=GetModuleHandleW(L"kernel32"); auto g=(G)(void*)GetProcAddress(k,"GetPackagesByPackageFamily"); auto q=(P)(void*)GetProcAddress(k,"GetPackagePathByFullName"); if(!g||!q)return L"";
  UINT32 n=0,l=0; g(family.c_str(),&n,0,&l,0); if(!n||!l)return L""; vector<PWSTR> names(n); vector<wchar_t> buf(l); if(g(family.c_str(),&n,names.data(),&l,buf.data())||!n)return L""; wchar_t path[1024]; UINT32 pl=1024; return q(names[0],&pl,path)?L"":path; }
static PixP packageIcon(const wstring& aumid,int px){
  size_t b=aumid.find(L'!'); if(b==wstring::npos)return 0; wstring dir=packageDir(aumid.substr(0,b)); if(dir.empty())return 0;
  HANDLE h=CreateFileW((dir+L"\\AppxManifest.xml").c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE)return 0; string x; char c[8192]; DWORD n; while(ReadFile(h,c,sizeof c,&n,0)&&n)x.append(c,n); CloseHandle(h);
  size_t at=x.find("<Application "); while(at!=string::npos){ size_t e=x.find('>',at); if(x.substr(at,e-at).find("Id=\""+narrow(aumid.substr(b+1))+"\"")!=string::npos)break; at=x.find("<Application ",at+5); } if(at==string::npos)at=0;
  const string key="Square44x44Logo=\""; at=x.find(key,at); if(at==string::npos)return 0; at+=key.size(); wstring logo=widen(x.substr(at,x.find('"',at)-at)); for(auto&q:logo)if(q==L'/')q=L'\\';
  size_t sl=logo.rfind(L'\\'),dot=logo.rfind(L'.'); wstring sub=dir+L"\\"+(sl==wstring::npos?L"":logo.substr(0,sl+1)),stem=logo.substr(sl==wstring::npos?0:sl+1,dot-(sl==wstring::npos?0:sl+1)); wstring best; int bestN=0; WIN32_FIND_DATAW fd; HANDLE f=FindFirstFileW((sub+stem+L".*").c_str(),&fd);
  if(f!=INVALID_HANDLE_VALUE){ do{ wstring nm=lower(fd.cFileName); size_t t=nm.find(L"targetsize-"); if(t==wstring::npos||nm.find(L"altform-unplated")==wstring::npos||nm.find(L"contrast")!=wstring::npos)continue; int z=_wtoi(nm.c_str()+t+11); if(!bestN||(bestN<px?z>bestN:(z>=px&&z<bestN))){ bestN=z; best=fd.cFileName; } }while(FindNextFileW(f,&fd)); FindClose(f); }
  return best.empty()?0:gfx::loadImage(sub+best,px); }
// Last resort: if the picture is a solid plate with an icon on it, clear the plate inwards from the corners.
static void removePlate(PixP p){ if(!p||p->w<8)return; int W=p->w,H=p->h; auto&v=p->px; unsigned k=v[0]; if((k>>24)<250)return; auto nr=[&](unsigned a,int tol){ for(int s=0;s<32;s+=8) if(abs((int)(a>>s&255)-(int)(k>>s&255))>tol)return false; return true; }; for(int i:{W-1,(H-1)*W,H*W-1}) if(!nr(v[i],6))return;
  vector<int> st={0,W-1,(H-1)*W,H*W-1}; vector<char> seen(W*H); while(!st.empty()){ int i=st.back(); st.pop_back(); if(seen[i]||!nr(v[i],40))continue; seen[i]=1; v[i]=0; int x=i%W,y=i/W; if(x)st.push_back(i-1); if(x<W-1)st.push_back(i+1); if(y)st.push_back(i-W); if(y<H-1)st.push_back(i+W); } }
static void iconThread(){
  CoInitializeEx(0,COINIT_APARTMENTTHREADED);
  for(;;){ Job j; { std::unique_lock<std::mutex> l(mx); cv.wait(l,[]{return !jobs.empty();}); j=jobs.front(); jobs.pop_front(); }
    PixP p; wstring b=lower(baseName(j.exe)); bool host=b==L"javaw"||b==L"java"||b==L"python"||b==L"pythonw"||b==L"applicationframehost"||b==L"mmc"||b==L"rundll32";
    if(!j.exe.empty()&&j.exe[0]==L'*'){ SHFILEINFOW fi={}; if(SHGetFileInfoW(j.exe.c_str()+1,FILE_ATTRIBUTE_NORMAL,&fi,sizeof fi,SHGFI_ICON|SHGFI_LARGEICON|SHGFI_USEFILEATTRIBUTES)&&fi.hIcon){ p=gfx::fromHICON(fi.hIcon,32); DestroyIcon(fi.hIcon); } { std::lock_guard<std::mutex> l(mx); done.push_back({j.app,p,j.px}); } PostMessageW(gBar,WM_ICONS,0,0); continue; }
    bool pkg=j.aumid.find(L'!')!=wstring::npos; if(pkg){ p=packageIcon(j.aumid,j.px); if(!p&&!host&&!j.exe.empty())p=exeIcon(j.exe,j.px); if(!p){ p=shellIcon(L"shell:AppsFolder\\"+j.aumid,j.px); removePlate(p); } }
    if(!p&&j.launch.size()>4&&j.launch!=j.exe&&j.launch.compare(0,6,L"shell:")) p=shellIcon(j.launch,j.px);
    if(!p&&j.aumid.find(L'\\')==wstring::npos&&!j.aumid.empty()) p=shellIcon(L"shell:AppsFolder\\"+j.aumid,j.px);
    if(!p&&host&&j.win) p=winIcon(j.win,j.px);
    if(!p&&!j.exe.empty()){ p=exeIcon(j.exe,j.px); if(!p&&!j.win)p=shellIcon(j.exe,j.px); }
    if(!p&&j.win) p=winIcon(j.win,j.px);
    if(!p&&!j.exe.empty()) p=shellIcon(j.exe,j.px);
    { std::lock_guard<std::mutex> l(mx); done.push_back({j.app,p,j.px}); } PostMessageW(gBar,WM_ICONS,0,0); }
}
void requestIcon(const AppP& a,int px){ if(a->iconPx==px)return; a->iconPx=px; static bool st=false; if(!st){ st=true; std::thread(iconThread).detach(); } { std::lock_guard<std::mutex> l(mx); jobs.push_back({a,a->aumid,a->exe,a->launch,a->wins.empty()?0:a->wins[0],px}); } cv.notify_one(); }
bool drainIcons(){ std::lock_guard<std::mutex> l(mx); bool any=!done.empty(); for(auto&d:done) if(d.pix&&d.app->iconPx==d.px)d.app->icon=d.pix; done.clear(); return any; }
PixP pathIcon(const wstring& path,const wstring& name,int px){ if(path.empty())return 0; static std::map<wstring,AppP> m; wstring k=path; size_t d=path.rfind(L'.'),b=path.rfind(L'\\'); bool app=path.compare(0,6,L"shell:")==0,exe=false; if(!app){ wstring e=d!=wstring::npos&&(b==wstring::npos||d>b)?lower(path.substr(d)):L""; exe=e==L".exe"||e==L".lnk"; if(!exe)k=L"*"+(e.empty()?L".file":e); } k+=L"|"+std::to_wstring(px); if(m.size()>900)m.clear(); auto&q=m[k]; if(!q){ q=std::make_shared<App>(); q->name=name; if(app)q->aumid=path.substr(path.find_last_of(L'\\')+1); else q->exe=exe?path:k.substr(0,k.find(L'|')); } requestIcon(q,px); return q->icon; }
// ---- pins ----
static void foldersTidy();
// Averages the pixels, so that a tiny picture of an icon stays smooth.
static PixP shrink(const PixP& p,int n){ n=std::max(1,n); if(p->w<=n||p->h!=p->w)return p; auto o=std::make_shared<Pix>(); o->w=o->h=n; o->px.resize(n*n); float k=(float)p->w/n; for(int y=0;y<n;y++)for(int x=0;x<n;x++){ float s[4]={},t=0; float x0=x*k,x1=x0+k,y0=y*k,y1=y0+k; for(int v=(int)y0;v<p->h&&v<y1;v++)for(int u=(int)x0;u<p->w&&u<x1;u++){ float w=(std::min(x1,u+1.f)-std::max(x0,(float)u))*(std::min(y1,v+1.f)-std::max(y0,(float)v)); if(w<=0)continue; unsigned c=p->px[v*p->w+u]; for(int i=0;i<4;i++)s[i]+=w*((c>>(8*i))&255); t+=w; } unsigned c=0; for(int i=0;i<4;i++)c|=(unsigned)std::min(255.f,s[i]/std::max(t,.001f)+.5f)<<(8*i); o->px[y*n+x]=c; } return o; }
static Pin readLnk(const wstring& path){
  Pin p; p.launch=path; p.name=baseName(path); IShellLinkW* l=0; CoCreateInstance(CLSID_ShellLink,0,CLSCTX_INPROC_SERVER,__uuidof(IShellLinkW),(void**)&l); if(!l)return p;
  IPersistFile* f=0; l->QueryInterface(__uuidof(IPersistFile),(void**)&f); if(f&&SUCCEEDED(f->Load(path.c_str(),STGM_READ))){ wchar_t b[MAX_PATH]=L""; if(l->GetPath(b,MAX_PATH,0,0)==S_OK)p.exe=b; IPropertyStore* ps=0; l->QueryInterface(__uuidof(IPropertyStore),(void**)&ps); if(ps){ p.aumid=storeStr(ps,PKEY_AppUserModel_ID); ps->Release(); } }
  if(f)f->Release(); l->Release();
  if(p.exe.empty()&&(p.aumid==L"Microsoft.Windows.Explorer"||p.name==L"File Explorer")) p.exe=p.launch=explorerExe();
  if(!lstrcmpiW(p.exe.c_str(),explorerExe().c_str())) p.aumid=L"";
  return p;
}
void importWindowsPins(){
  wchar_t b[MAX_PATH]=L""; SHGetFolderPathW(0,CSIDL_APPDATA,0,0,b); wstring dir=wstring(b)+L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar\\"; wstring mine=dataDir()+L"\\Pins"; CreateDirectoryW(mine.c_str(),0);
  WIN32_FIND_DATAW fd; HANDLE h=FindFirstFileW((dir+L"*.lnk").c_str(),&fd); vector<Pin> v;
  if(h!=INVALID_HANDLE_VALUE){ do{ wstring to=mine+L"\\"+fd.cFileName; CopyFileW((dir+fd.cFileName).c_str(),to.c_str(),FALSE); v.push_back(readLnk(to)); }while(FindNextFileW(h,&fd)); FindClose(h); }
  bool ex=false; for(auto&p:v) if(!lstrcmpiW(p.exe.c_str(),explorerExe().c_str()))ex=true; if(!ex) v.insert(v.begin(),Pin{explorerExe(),L"",explorerExe(),L"File Explorer"});
  cfg.pins=v;
}
void savePinsFromApps(){ cfg.pins.clear(); foldersTidy(); for(auto&a:apps) if(a->pinned){ if(a->folder){ Pin f; f.aumid=a->aumid; f.name=a->name; f.folder=true; cfg.pins.push_back(f); continue; } wstring l=a->launch; if(l.empty()) l=(!a->aumid.empty()&&a->aumid.find(L'!')!=wstring::npos)?L"shell:AppsFolder\\"+a->aumid:a->exe; a->launch=l; cfg.pins.push_back({l,a->aumid,a->exe,a->name,a->fold}); } cfgSaveSoon(); }
void pinFile(const wstring& path){
  Pin p; wstring lo=lower(path); if(lo.size()>4&&lo.substr(lo.size()-4)==L".lnk"){ wstring mine=dataDir()+L"\\Pins"; CreateDirectoryW(mine.c_str(),0); wstring to=mine+path.substr(path.find_last_of(L'\\')); CopyFileW(path.c_str(),to.c_str(),FALSE); p=readLnk(to); }
  else { p.launch=path; p.name=baseName(path); if(lo.size()>4&&lo.substr(lo.size()-4)==L".exe"){ p.exe=path; p.name=fileDesc(path);} }
  auto a=std::make_shared<App>(); a->aumid=p.aumid;a->exe=p.exe;a->name=p.name;a->launch=p.launch;a->pinned=true; size_t at=0; for(size_t i=0;i<apps.size();i++) if(apps[i]->pinned)at=i+1; apps.insert(apps.begin()+at,a); savePinsFromApps(); refreshApps();
}
// ---- folders ----
vector<AppP> folderApps(const App& f){ vector<AppP> v; for(auto&a:apps)if(!a->folder&&a->fold==f.aumid)v.push_back(a); return v; }
AppP folderOf(const App& a){ if(!a.fold.empty())for(auto&f:apps)if(f->folder&&f->aumid==a.fold)return f; return 0; }
static void toEnd(const AppP& a){ auto i=std::find(apps.begin(),apps.end(),a); if(i!=apps.end())apps.erase(i); apps.push_back(a); }
void folderPut(const AppP& a,const AppP& f){ AppP k=a; cfgRemove(appId(*k)); k->fold=f->aumid; k->pinned=true; k->iconPx=0; toEnd(k); }
AppP folderMake(const AppP& t,const AppP& add){ AppP a=t; auto f=std::make_shared<App>(); static std::atomic<unsigned> n{0}; wchar_t b[40]; swprintf(b,40,L"folder:%08x%02x",(unsigned)GetTickCount64()^(GetCurrentProcessId()<<16),++n&255); f->aumid=b; f->name=L"Folder"; f->folder=f->pinned=true;
  string was=appId(*a),id=appId(*f); for(auto&g:cfg.groups)for(auto&i:g.ids)if(i==was)i=id; // it takes the place of the app it was made on
  apps.insert(std::find(apps.begin(),apps.end(),a),f); folderPut(a,f); folderPut(add,f); return f; }
static void drop(const AppP& f){ string id=appId(*f); cfgRemove(id); cfg.items.erase(id); apps.erase(std::remove(apps.begin(),apps.end(),f),apps.end()); }
void folderDissolve(const AppP& ff){ AppP f=ff; auto v=folderApps(*f); string id=appId(*f); for(auto&g:cfg.groups){ auto i=std::find(g.ids.begin(),g.ids.end(),id); if(i!=g.ids.end()){ vector<string> n; for(auto&a:v)n.push_back(appId(*a)); g.ids.insert(i,n.begin(),n.end()); break; } }
  auto at=std::find(apps.begin(),apps.end(),f)-apps.begin(); for(auto&a:v){ auto i=std::find(apps.begin(),apps.end(),a); if(i-apps.begin()<at)at--; apps.erase(i); } for(auto&a:v){ a->fold=L""; a->iconPx=0; apps.insert(apps.begin()+at++,a); } drop(f); }
// An app that is no longer pinned, or whose folder is gone, is not in a folder; and a folder without apps goes away.
static void foldersTidy(){ for(auto&a:apps)if(!a->fold.empty()&&(!a->pinned||!folderOf(*a)))a->fold=L""; vector<AppP> e; for(auto&f:apps)if(f->folder&&folderApps(*f).empty())e.push_back(f); for(auto&f:e)drop(f); }
void folderIcon(const App& f,RectF r,Col fg,float op){ float z=r.right-r.left; gfx::fill(r,z*.27f,alpha(fg,.20f*op)); gfx::stroke(r,z*.27f,alpha(fg,.16f*op),1); auto v=folderApps(f); int k=v.size()>4?3:2; float pad=z*(k==3?.13f:.12f),gap=z*(k==3?.05f:.06f),m=(z-2*pad-(k-1)*gap)/k,down=v.size()<3?(m+gap)/2:0;
  for(int i=0;i<(int)v.size()&&i<k*k;i++){ auto&a=*v[i]; requestIcon(v[i],folderIconPx()); RectF q=RC(r.left+pad+(i%k)*(m+gap),r.top+pad+down+(i/k)*(m+gap),m,m); if(a.icon){ int px=(int)ceilf(m*folderIconPx()/46.f); if(a.miniOf!=a.icon.get()||!a.mini||abs(a.mini->w-px)>1){ a.mini=shrink(a.icon,px); a.miniOf=a.icon.get(); } gfx::image(a.mini,q,op); } else gfx::fill(q,m*.28f,alpha(fg,.35f*op)); } }
// A website app is opened through its own Start menu entry, or else by handing the browser its id. Starting the browser by itself would only show the browser.
static wstring siteArgs(const wstring& aumid){ size_t p=aumid.find(L"_crx_"); if(p==wstring::npos)return L""; wstring id=aumid.substr(p+5,32); if(id.size()!=32)return L""; for(wchar_t c:id)if(c<L'a'||c>L'p')return L""; return L"--app-id="+id; }
void launchApp(const AppP& a,bool admin){ if(a->folder)return;
  wstring t=a->launch; if(t.empty()) t=(!a->aumid.empty()&&a->aumid.find(L'!')!=wstring::npos)?L"shell:AppsFolder\\"+a->aumid:a->exe; if(t.empty())return;
  bool web=webApp(a->aumid)&&!lstrcmpiW(t.c_str(),a->exe.c_str()); wstring site=web&&!admin?L"shell:AppsFolder\\"+a->aumid:L"",args=web?siteArgs(a->aumid):L"";
  std::thread([t,admin,site,args]{ CoInitializeEx(0,COINIT_APARTMENTTHREADED); auto run=[&](const wstring& f,const wstring& p,bool quiet){ SHELLEXECUTEINFOW s={sizeof s}; s.fMask=SEE_MASK_NOASYNC|(quiet?SEE_MASK_FLAG_NO_UI:0); s.lpVerb=admin?L"runas":0; s.lpFile=f.c_str(); s.lpParameters=p.empty()?0:p.c_str(); s.nShow=SW_SHOWNORMAL; return ShellExecuteExW(&s)!=0; };
    bool done=false; if(!site.empty()){ PIDLIST_ABSOLUTE id=0; if(SUCCEEDED(SHParseDisplayName(site.c_str(),0,&id,0,0))&&id){ CoTaskMemFree(id); done=run(site,L"",true); } } if(!done)run(t,args,false); CoUninitialize(); }).detach();
}
void activateWin(HWND h){ HWND p=GetLastActivePopup(h); if(IsIconic(h)) ShowWindowAsync(h,SW_RESTORE); if(p&&IsWindowVisible(p))h=p; SetForegroundWindow(h); }
