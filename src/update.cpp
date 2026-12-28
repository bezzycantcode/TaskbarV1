// Updates: fetch Barsmith-Setup.exe from the user's own GitHub project and run it if it is newer.
#include "signing.h"
#include <winhttp.h>
#include <atomic>
#include <thread>
#include <mutex>
namespace update {
static std::atomic<bool> working{false}; static std::mutex mx; static wstring msg;
static void say(const wstring& s){ { std::lock_guard<std::mutex> l(mx); msg=s; } settingsInvalidate(); }
bool busy(){ return working; } wstring status(){ std::lock_guard<std::mutex> l(mx); return msg; } void setStatus(const wstring& s){ say(s); }
// Accepts a full GitHub link or just owner/project.
static bool parse(wstring s,wstring& out){
  while(!s.empty()&&iswspace(s.back()))s.pop_back(); while(!s.empty()&&iswspace(s[0]))s.erase(0,1);
  size_t g=s.find(L"github.com/"); if(g!=wstring::npos)s=s.substr(g+11); else if(s.find(L"://")!=wstring::npos)return false;
  size_t a=s.find(L'/'); if(a==wstring::npos||!a)return false; size_t b=s.find_first_of(L"/?#",a+1); if(b!=wstring::npos)s=s.substr(0,b); if(s.size()>4&&s.substr(s.size()-4)==L".git")s.resize(s.size()-4); if(s.size()<=a+1)return false;
  for(wchar_t c:s) if(!((c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9')||c==L'-'||c==L'_'||c==L'.'||c==L'/'))return false; out=s; return true; }
enum Res{ OK, MISSING, OFFLINE };
static Res fetch(const wstring& host,const wstring& path,string& out){
#ifdef BARSMITH_DEMO
  const wchar_t* H=L"127.0.0.1"; INTERNET_PORT port=8099; DWORD fl=0;
#else
  const wchar_t* H=host.c_str(); INTERNET_PORT port=443; DWORD fl=WINHTTP_FLAG_SECURE;
#endif
  Res r=OFFLINE; HINTERNET s=WinHttpOpen(L"Barsmith",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,0,0,0); if(!s)return r; WinHttpSetTimeouts(s,8000,8000,15000,20000);
  HINTERNET c=WinHttpConnect(s,H,port,0),q=c?WinHttpOpenRequest(c,L"GET",path.c_str(),0,0,0,fl):0;
  if(q&&WinHttpSendRequest(q,L"Cache-Control: no-cache",-1,0,0,0,0)&&WinHttpReceiveResponse(q,0)){ DWORD code=0,n=4; WinHttpQueryHeaders(q,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,0,&code,&n,0); r=MISSING;
    if(code==200){ string d; char b[16384]; DWORD g=0; bool good=true; for(;;){ if(!WinHttpReadData(q,b,sizeof b,&g)){good=false;break;} if(!g)break; d.append(b,g); if(d.size()>100u<<20){good=false;break;} }
      if(!good)r=OFFLINE; else { out=d; r=OK; } } }
  if(q)WinHttpCloseHandle(q); if(c)WinHttpCloseHandle(c); WinHttpCloseHandle(s); return r; }
static ULONGLONG version(const wstring& f){ DWORD z,n=GetFileVersionInfoSizeW(f.c_str(),&z); if(!n)return 0; vector<BYTE> b(n); VS_FIXEDFILEINFO* v; UINT l; if(!GetFileVersionInfoW(f.c_str(),0,n,b.data())||!VerQueryValueW(b.data(),L"\\",(void**)&v,&l))return 0; return ((ULONGLONG)v->dwFileVersionMS<<32)|v->dwFileVersionLS; }
static wstring text(ULONGLONG v){ return std::to_wstring(v>>48)+L"."+std::to_wstring(v>>32&0xFFFF)+L"."+std::to_wstring(v>>16&0xFFFF); }
static ULONGLONG parseVer(const string& t){ unsigned a=0,b=0,c=0; if(sscanf(t.c_str(),"%u.%u.%u",&a,&b,&c)!=3)return 0; return ((ULONGLONG)a<<48)|((ULONGLONG)b<<32)|((ULONGLONG)c<<16); }
static string slurp(const wstring& f){ string s; HANDLE h=CreateFileW(f.c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0); if(h!=INVALID_HANDLE_VALUE){ char b[4096]; DWORD n=0; if(ReadFile(h,b,sizeof b,&n,0))s.assign(b,n); CloseHandle(h);} return s; }
static bool spill(const wstring& f,const string& d){ HANDLE h=CreateFileW(f.c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); if(h==INVALID_HANDLE_VALUE)return false; DWORD w=0; bool ok=WriteFile(h,d.data(),d.size(),&w,0)&&w==d.size(); CloseHandle(h); return ok; }
// ---- going back ---- every version is kept in the project's "versions" folder; versions/list.txt names them, newest first
static vector<Old> olds; static wstring mark(){ return dataDir()+L"\\went-back"; } static wstring stash(){ return dataDir()+L"\\settings-before-going-back.txt"; }
vector<Old> old(){ std::lock_guard<std::mutex> l(mx); return olds; }
void loadOld(){ static std::atomic<bool> on{false}; wstring repo; if(!parse(cfg.repo.empty()?UPDATE_REPO:cfg.repo,repo)||on.exchange(true))return; std::thread([repo]{ string t; vector<Old> v;
#ifdef BARSMITH_DEMO
    t=slurp(L"C:\\list.txt"); if(!t.empty()){
#else
    if(fetch(L"raw.githubusercontent.com",L"/"+repo+L"/HEAD/versions/list.txt",t)==OK){
#endif
     size_t p=0; while(p<t.size()){ size_t e=t.find('\n',p); if(e==string::npos)e=t.size(); string ln=t.substr(p,e-p); p=e+1; size_t b=ln.find('|'); string n=ln.substr(0,b); if(parseVer(n)&&n.find_first_not_of("0123456789.")==string::npos){ string d=b==string::npos?"":ln.substr(b+1); while(!d.empty()&&(unsigned char)d.back()<33)d.pop_back(); v.push_back({widen(n),widen(d)}); } } } { std::lock_guard<std::mutex> l(mx); olds=v; } on=false; settingsInvalidate(); }).detach(); }
void goBack(const wstring& ver){ wstring repo; if(!parse(cfg.repo.empty()?UPDATE_REPO:cfg.repo,repo)||working.exchange(true))return; say(L"Fetching version "+ver+L"..."); std::thread([repo,ver]{ string d; wstring f=dataDir()+L"\\update.exe"; Res r=fetch(L"raw.githubusercontent.com",L"/"+repo+L"/HEAD/versions/"+ver+L"/Barsmith-Setup.exe",d);
    bool ok=true; if(r==OK&&signing::wanted()){ string sha=signing::sha256(d),sg; ok=signing::oldGood(ver,sha)||(fetch(L"raw.githubusercontent.com",L"/"+repo+L"/HEAD/versions/"+ver+L"/signature.txt",sg)==OK&&signing::good(ver,sha,sg)); }
    if(!ok) say(L"Refused: version "+ver+L" on GitHub is not the approved one"); else if(r!=OK||d.size()<50000||d.compare(0,2,"MZ")||!spill(f,d)||version(f)!=parseVer(narrow(ver))) say(L"Could not fetch that version. Try again in a minute");
    else PostMessageW(gBar,WM_APP+21,0,(LPARAM)new wstring(ver)); working=false; settingsInvalidate(); }).detach(); }
// On the UI thread: keep today's settings safe, because an older version may not understand all of them, and pause automatic updates.
void install(const wstring& ver){ cfg.autoUpdate=0; cfgSave(cfgPath()); cfgSave(stash()); spill(mark(),narrow(ver)); SHELLEXECUTEINFOW s={sizeof s}; s.fMask=SEE_MASK_NOASYNC|SEE_MASK_FLAG_NO_UI; wstring f=dataDir()+L"\\update.exe"; s.lpFile=f.c_str(); s.lpParameters=L"/S"; if(!ShellExecuteExW(&s)){ cfg.autoUpdate=1; cfgSave(cfgPath()); DeleteFileW(mark().c_str()); say(L"Windows blocked the installer"); } else quitApp(); }
// At start: after going back, or after returning to a newer version, put the kept settings back.
void arrived(){ string m=slurp(mark()); if(m.empty())return; bool there=parseVer(m)==parseVer(narrow(APP_VER)); if(GetFileAttributesW(stash().c_str())!=INVALID_FILE_ATTRIBUTES){ cfgLoad(stash()); DeleteFileW(stash().c_str()); } if(!there){ cfg.autoUpdate=1; DeleteFileW(mark().c_str()); } cfgSave(cfgPath()); }
// ---- approving ---- only used on the laptop that holds the key
static Pending pend; Pending pending(){ std::lock_guard<std::mutex> l(mx); return pend; } static void setPend(const Pending& p){ { std::lock_guard<std::mutex> l(mx); pend=p; } settingsInvalidate(); }
void lookPending(){ wstring repo; Pending p=pending(); if(p.st==Pending::LOOKING||!parse(cfg.repo.empty()?UPDATE_REPO:cfg.repo,repo))return; p=Pending(); p.st=Pending::LOOKING; setPend(p); std::thread([repo]{ Pending p; const wstring host=L"raw.githubusercontent.com",base=L"/"+repo+L"/HEAD/"; string v,d,sg; ULONGLONG n=fetch(host,base+L"version.txt",v)==OK?parseVer(v):0;
    if(!n||fetch(host,base+L"versions/"+text(n)+L"/Barsmith-Setup.exe",d)!=OK||d.size()<50000||d.compare(0,2,"MZ"))p.st=Pending::FAILED; else { p.ver=text(n); p.sha=signing::sha256(d); p.code=signing::code(p.sha); p.st=fetch(host,base+L"versions/"+p.ver+L"/signature.txt",sg)==OK&&signing::good(p.ver,p.sha,sg)?Pending::DONE:Pending::READY; } setPend(p); }).detach(); }
// version.txt is checked first, so a normal check downloads only a few bytes.
void run(bool automatic){
  wstring repo; if(!parse(cfg.repo.empty()?UPDATE_REPO:cfg.repo,repo)){ if(!automatic)say(L"That does not look like a GitHub link"); return; } if(working.exchange(true))return; if(!automatic)say(L"Checking GitHub...");
  std::thread([repo,automatic]{
    auto tell=[&](const wstring& s){ if(!automatic)say(s); }; const wstring host=L"raw.githubusercontent.com",base=L"/"+repo+L"/HEAD/",tried=dataDir()+L"\\update-tried"; wchar_t me[MAX_PATH]; GetModuleFileNameW(0,me,MAX_PATH); ULONGLONG mine=version(me); string v,d; Res r=fetch(host,base+L"version.txt",v); ULONGLONG nv=r==OK?parseVer(v):0;
    if(r==OFFLINE) tell(L"Could not reach GitHub. Check your internet"); else if(!nv) tell(L"Nothing to download there. Is the project public?"); else if(nv<=mine) tell(L"You have the latest version ("+text(mine)+L")");
    else if(automatic&&parseVer(slurp(tried))==nv) {}   // this version was already tried once by itself; never loop
    else { string sg; if(signing::wanted()&&fetch(host,base+L"versions/"+text(nv)+L"/signature.txt",sg)!=OK){ tell(L"Version "+text(nv)+L" is there, but not approved yet"); working=false; settingsInvalidate(); return; }
      if(!automatic)say(L"Downloading version "+text(nv)+L"..."); wstring f=dataDir()+L"\\update.exe"; r=fetch(host,base+L"Barsmith-Setup.exe",d);
      if(r==OK&&signing::wanted()&&!signing::good(text(nv),signing::sha256(d),sg)){ say(L"Refused: this update does not match its approval"); working=false; settingsInvalidate(); return; }
      if(r!=OK||d.size()<50000||d.compare(0,2,"MZ")||!spill(f,d)) tell(L"The download failed. Try again in a minute"); else if(version(f)<=mine||(signing::wanted()&&version(f)!=nv)) tell(L"GitHub is still catching up. Try again in 5 minutes");
      else if(automatic&&!barIdle()) {}   // in use: wait for the next check
      else { spill(tried,narrow(text(nv))); say(L"Installing version "+text(nv)+L"..."); SHELLEXECUTEINFOW s={sizeof s}; s.fMask=SEE_MASK_NOASYNC|SEE_MASK_FLAG_NO_UI; s.lpFile=f.c_str(); s.lpParameters=automatic?L"/S /AUTO":L"/S"; if(!ShellExecuteExW(&s))say(L"Windows blocked the installer"); else PostMessageW(gBar,WM_CLOSE,0,0); } }
    working=false; settingsInvalidate(); }).detach();
}
}
