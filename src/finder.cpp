// Instant search. Every file name lives in memory in a compact, already lower-cased form, so a keystroke only has to scan plain bytes.
// Files are never opened (only folder listings are read), so OneDrive files that live online are listed but not downloaded.
#include "widgets.h"
#include <thread>
#include <mutex>
#include <atomic>
#include <condition_variable>
#include <unordered_map>
#include <unordered_set>
#include <bitset>
#include <cstdint>
#include <ctime>
#include <emmintrin.h>
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
namespace finder {
typedef uint32_t u32; typedef uint64_t u64; typedef uint8_t u8; typedef uint16_t u16;
// ---- text: lower case, accents removed, kept as UTF-8 (lone surrogates survive, Windows allows them in names) ----
static wchar_t lowT[65536],foldT[65536];
static void tables(){ static std::once_flag once; std::call_once(once,[]{
  vector<wchar_t> src(65536); for(int i=0;i<65536;i++)src[i]=foldT[i]=lowT[i]=(wchar_t)i;
  for(int i=1;i<65536;i++) if(i<0xD800||i>0xDFFF){ wchar_t o=0; if(LCMapStringEx(LOCALE_NAME_INVARIANT,LCMAP_LOWERCASE,&src[i],1,&o,1,0,0,0)==1&&o)lowT[i]=o; foldT[i]=lowT[i]; }
  for(int i=0xC0;i<0x2000;i++){ if(i>=0x300&&i<0x370){ foldT[i]=0; continue; } wchar_t d[16]; int n=FoldStringW(MAP_COMPOSITE,&src[i],1,d,16); if(n>1&&d[0]&&d[1]>=0x300&&d[1]<0x370)foldT[i]=lowT[(u16)d[0]]; }
  foldT[0xF8]=foldT[0xD8]=L'o'; foldT[0x142]=foldT[0x141]=L'l'; foldT[0xA0]=L' '; foldT[0x2019]=L'\''; foldT[0x2013]=foldT[0x2014]=L'-'; }); }
static void put(string& o,u32 c){ if(c<0x80)o+=(char)c; else if(c<0x800){ o+=(char)(0xC0|c>>6); o+=(char)(0x80|(c&63)); } else if(c<0x10000){ o+=(char)(0xE0|c>>12); o+=(char)(0x80|(c>>6&63)); o+=(char)(0x80|(c&63)); } else { o+=(char)(0xF0|c>>18); o+=(char)(0x80|(c>>12&63)); o+=(char)(0x80|(c>>6&63)); o+=(char)(0x80|(c&63)); } }
static string u8of(const wchar_t* s,size_t n,const wchar_t* t=0){ string o; o.reserve(n+4); for(size_t i=0;i<n;i++){ u32 c=(u16)s[i]; if(c>=0xD800&&c<0xDC00&&i+1<n&&(u16)s[i+1]>=0xDC00&&(u16)s[i+1]<0xE000){ c=0x10000+((c-0xD800)<<10)+((u16)s[++i]-0xDC00); put(o,c); continue; } if(t){ c=(u16)t[c]; if(!c)continue; } put(o,c); } return o; }
static wstring wide(const char* s,size_t n){ wstring o; o.reserve(n); for(size_t i=0;i<n;){ u8 c=s[i]; int k=c<0x80?1:c<0xE0?2:c<0xF0?3:4; if(i+k>n)break; u32 v=k==1?c:c&(0xFF>>(k+1)); for(int j=1;j<k;j++)v=v<<6|((u8)s[i+j]&63); i+=k; if(v>=0x10000){ v-=0x10000; o+=(wchar_t)(0xD800+(v>>10)); o+=(wchar_t)(0xDC00+(v&1023)); } else o+=(wchar_t)v; } return o; }
static string fold(const wstring& s){ tables(); return u8of(s.data(),s.size(),foldT); }
static wstring low(wstring s){ tables(); for(auto&c:s)c=lowT[(u16)c]; return s; }
static u32 maskOf(const char* s,size_t n){ u32 m=0; for(size_t i=0;i<n;i++){ u8 c=s[i]; m|=c>='a'&&c<='z'?1u<<(c-'a'):c>='0'&&c<='9'?1u<<(26+(c&3)):c>=128?1u<<30:1u<<31; } return m; }
static u32 maskOf(const string& s){ return maskOf(s.data(),s.size()); }
static u64 hashW(const wstring& s,u64 h=1469598103934665603ull){ for(wchar_t c:s)h=(h^(u16)c)*1099511628211ull; return h; }
static u32 unixTime(const FILETIME& f){ u64 t=(u64)f.dwHighDateTime<<32|f.dwLowDateTime; if(t<116444736000000000ull)return 0; t=(t-116444736000000000ull)/10000000; return t>0xFFFFFFFFull?0xFFFFFFFF:(u32)t; }

static inline float lg(float x){ union{ float f; u32 i; } u={x}; float e=(float)((int)(u.i>>23)-127); u.i=(u.i&0x7FFFFF)|0x3F800000; return e+(-0.33582878f*u.f+2.f)*u.f-1.65871022f; }   // log2 to about 0.01; the library one is slow here

// ---- file types ----
enum Group{ G_NONE,G_PDF,G_WORD,G_SHEET,G_SLIDE,G_TEXT }; struct Ext{ const char* e; Kind k; Group g; };
enum{ X_OTHER,X_DIR,X_APP,X_FIRST };
static const Ext kExt[]={ {"",FILE_,G_NONE},{"",FOLDER,G_NONE},{"",APP,G_NONE},
 {"pdf",DOC,G_PDF},{"doc",DOC,G_WORD},{"docx",DOC,G_WORD},{"docm",DOC,G_WORD},{"dotx",DOC,G_WORD},{"odt",DOC,G_WORD},{"rtf",DOC,G_WORD},{"pages",DOC,G_WORD},{"xls",DOC,G_SHEET},{"xlsx",DOC,G_SHEET},{"xlsm",DOC,G_SHEET},{"xlsb",DOC,G_SHEET},{"csv",DOC,G_SHEET},{"ods",DOC,G_SHEET},{"numbers",DOC,G_SHEET},
 {"ppt",DOC,G_SLIDE},{"pptx",DOC,G_SLIDE},{"ppsx",DOC,G_SLIDE},{"pptm",DOC,G_SLIDE},{"odp",DOC,G_SLIDE},{"key",DOC,G_SLIDE},{"txt",DOC,G_TEXT},{"md",DOC,G_TEXT},{"epub",DOC,G_NONE},{"mobi",DOC,G_NONE},{"one",DOC,G_NONE},{"xps",DOC,G_NONE},{"tex",DOC,G_TEXT},{"log",DOC,G_TEXT},{"eml",DOC,G_NONE},{"msg",DOC,G_NONE},{"pub",DOC,G_NONE},
 {"jpg",IMAGE,G_NONE},{"jpeg",IMAGE,G_NONE},{"png",IMAGE,G_NONE},{"gif",IMAGE,G_NONE},{"webp",IMAGE,G_NONE},{"bmp",IMAGE,G_NONE},{"heic",IMAGE,G_NONE},{"heif",IMAGE,G_NONE},{"avif",IMAGE,G_NONE},{"tif",IMAGE,G_NONE},{"tiff",IMAGE,G_NONE},{"svg",IMAGE,G_NONE},{"ico",IMAGE,G_NONE},{"psd",IMAGE,G_NONE},{"raw",IMAGE,G_NONE},{"cr2",IMAGE,G_NONE},{"nef",IMAGE,G_NONE},{"arw",IMAGE,G_NONE},{"dng",IMAGE,G_NONE},{"xcf",IMAGE,G_NONE},{"ai",IMAGE,G_NONE},{"jfif",IMAGE,G_NONE},
 {"mp4",VIDEO,G_NONE},{"mkv",VIDEO,G_NONE},{"mov",VIDEO,G_NONE},{"avi",VIDEO,G_NONE},{"wmv",VIDEO,G_NONE},{"webm",VIDEO,G_NONE},{"m4v",VIDEO,G_NONE},{"flv",VIDEO,G_NONE},{"mpg",VIDEO,G_NONE},{"mpeg",VIDEO,G_NONE},{"3gp",VIDEO,G_NONE},{"mts",VIDEO,G_NONE},{"m2ts",VIDEO,G_NONE},
 {"mp3",AUDIO,G_NONE},{"wav",AUDIO,G_NONE},{"flac",AUDIO,G_NONE},{"m4a",AUDIO,G_NONE},{"aac",AUDIO,G_NONE},{"ogg",AUDIO,G_NONE},{"wma",AUDIO,G_NONE},{"opus",AUDIO,G_NONE},{"aiff",AUDIO,G_NONE},{"mid",AUDIO,G_NONE},
 {"zip",ARCHIVE,G_NONE},{"rar",ARCHIVE,G_NONE},{"7z",ARCHIVE,G_NONE},{"tar",ARCHIVE,G_NONE},{"gz",ARCHIVE,G_NONE},{"tgz",ARCHIVE,G_NONE},{"xz",ARCHIVE,G_NONE},{"bz2",ARCHIVE,G_NONE},{"iso",ARCHIVE,G_NONE},{"cab",ARCHIVE,G_NONE},
 {"c",CODE,G_NONE},{"cpp",CODE,G_NONE},{"cc",CODE,G_NONE},{"h",CODE,G_NONE},{"hpp",CODE,G_NONE},{"cs",CODE,G_NONE},{"java",CODE,G_NONE},{"js",CODE,G_NONE},{"ts",CODE,G_NONE},{"jsx",CODE,G_NONE},{"tsx",CODE,G_NONE},{"py",CODE,G_NONE},{"rb",CODE,G_NONE},{"go",CODE,G_NONE},{"rs",CODE,G_NONE},{"php",CODE,G_NONE},{"html",CODE,G_NONE},{"htm",CODE,G_NONE},{"css",CODE,G_NONE},{"json",CODE,G_NONE},{"xml",CODE,G_NONE},{"yml",CODE,G_NONE},{"yaml",CODE,G_NONE},{"sql",CODE,G_NONE},{"sh",CODE,G_NONE},{"ps1",CODE,G_NONE},{"bat",CODE,G_NONE},{"cmd",CODE,G_NONE},{"lua",CODE,G_NONE},{"kt",CODE,G_NONE},{"swift",CODE,G_NONE},{"ipynb",CODE,G_NONE},{"ini",CODE,G_NONE},{"toml",CODE,G_NONE},
 {"exe",APP,G_NONE},{"msi",APP,G_NONE},{"lnk",FILE_,G_NONE},{"url",FILE_,G_NONE} };
enum{ kExtN=sizeof(kExt)/sizeof(kExt[0]) }; static_assert(kExtN<256,"");
static int extId(const string& e){ static const std::unordered_map<string,int> m=[]{ std::unordered_map<string,int> t; for(int i=X_FIRST;i<kExtN;i++)t[kExt[i].e]=i; return t; }(); auto i=m.find(e); return i==m.end()?0:i->second; }
static int extOf(const string& f){ size_t d=f.rfind('.'); return d==string::npos||!d||f.size()-d>8?0:extId(f.substr(d+1)); }

struct View{ const char* f; int L; const u8* up; bool app; };
static inline bool dig(u8 c){ return c>='0'&&c<='9'; } static inline bool aln(u8 c){ return (c>='a'&&c<='z')||dig(c)||c>=128; }
static inline bool wordAt(const View& v,int p){ if(!p)return true; u8 a=v.f[p-1],b=v.f[p]; if(!aln(a))return aln(b)||a==' '; if(a<128&&b<128&&dig(a)!=dig(b))return true; if(v.up&&(v.up[p/8]>>(p&7)&1)){ bool pu=v.up[(p-1)/8]>>((p-1)&7)&1; if(!pu)return true; if(p+1<v.L&&!(v.up[(p+1)/8]>>((p+1)&7)&1)&&v.f[p+1]>='a'&&v.f[p+1]<='z')return true; } return false; }
static u32 startsOf(const View& v){ u32 m=0; for(int p=0;p<v.L;p++)if(wordAt(v,p))m|=maskOf(v.f+p,1); return m; }

// ---- the index ----
enum{ F_DIR=1,F_DEAD=2,F_ROOT=4,F_CASE=8,F_FULL=16,F_HID=32 };
struct Ent{ u32 name,orig,parent,mtime,size; u16 len; u8 ext,flags; }; static_assert(sizeof(Ent)==24,"");
static wstring profile; enum{ Z_OWN=1,Z_JUNK=2,Z_OUT=4,Z_HOME=8 };
static const u32 NOPAR=0xFFFFFFFF; enum{ MAXENT=4000000 };
static u32 packSize(u64 s){ return s<0x80000000ull?(u32)s:0x80000000u|(u32)std::min<u64>(s>>12,0x7FFFFFFF); }
static u64 unpackSize(u32 s){ return s&0x80000000u?(u64)(s&0x7FFFFFFF)<<12:s; }
struct Index{
  vector<Ent> e; vector<u32> m,wm; /* letters in the name; letters that begin a word in it */ vector<u32> dir; /* folder number -> entry */ vector<u8> zone; string nm,og; int live=0;
  // Names that are plain ASCII only store which letters are capitals; the rest keep their original spelling as well.
  View view(const Ent&x)const{ return {&nm[x.name],x.len,x.flags&F_CASE?(const u8*)&og[x.orig]:0,false}; }
  u32 add(const wstring& n,u32 parent,u32 mt,u64 size,bool isDir,int fl){ string f=u8of(n.data(),n.size(),foldT); Ent x; x.name=(u32)nm.size(); x.orig=(u32)og.size(); x.parent=parent; x.mtime=mt; x.size=isDir?0:packSize(size); x.len=(u16)std::min<size_t>(f.size(),65535); x.ext=isDir?X_DIR:extOf(f); x.flags=(u8)(fl|(isDir?F_DIR:0));
    bool asc=!(fl&F_ROOT),up=false; for(wchar_t c:n){ if((u16)c>=128)asc=false; if(c>='A'&&c<='Z')up=true; }
    if(!asc){ string o=u8of(n.data(),n.size()); u16 k=(u16)o.size(); og.append((char*)&k,2); og+=o; x.flags|=F_FULL; } else if(up){ size_t at=og.size(); og.resize(at+(n.size()+7)/8,0); for(size_t i=0;i<n.size();i++) if(n[i]>='A'&&n[i]<='Z')og[at+i/8]|=(char)(1<<(i&7)); x.flags|=F_CASE; }
    nm+=f; m.push_back(fl&F_ROOT?0:maskOf(f)); wm.push_back(fl&F_ROOT?0:startsOf(view(x))); e.push_back(x); live++; if(isDir){ dir.push_back((u32)e.size()-1); zone.push_back(zoneOf((u32)dir.size()-1)); return (u32)dir.size()-1; } return (u32)e.size()-1; }
  // What kind of place a folder is: the user's own Desktop, Documents and so on; machine-made files; outside the user's folder.
  u8 zoneOf(u32 fid){ const Ent&x=e[dir[fid]]; if(x.flags&F_ROOT)return !_wcsicmp(name(x).c_str(),profile.c_str())?Z_HOME:Z_OUT; u8 up=zone[x.parent],z=up&~Z_HOME; string f(nm,x.name,x.len); static const std::unordered_set<string> bad={"venv","site-packages","vendor","build","dist","obj","target","cache","caches","logs","temp","tmp","packages"},own={"desktop","documents","downloads","pictures","videos","music"}; if(f[0]=='.'||bad.count(f))z|=Z_JUNK; if((up&Z_HOME)&&(own.count(f)||!f.compare(0,8,"onedrive")))z|=Z_OWN; return z; }
  wstring name(const Ent&x)const{ if(x.flags&F_FULL){ u16 k; memcpy(&k,&og[x.orig],2); return wide(&og[x.orig]+2,k); } wstring o(nm.begin()+x.name,nm.begin()+x.name+x.len); if(x.flags&F_CASE)for(size_t i=0;i<o.size();i++) if(og[x.orig+i/8]>>(i&7)&1)o[i]-=32; return o; }
  wstring path(const Ent&x)const{ if(x.flags&F_ROOT||x.parent==NOPAR)return name(x); return path(e[dir[x.parent]])+L"\\"+name(x); }
  bool valid(){ if(m.size()!=e.size()||wm.size()!=e.size()||e.size()>MAXENT)return false; size_t d=0; for(size_t i=0;i<e.size();i++){ auto&x=e[i]; if((u64)x.name+x.len>nm.size()||x.ext>=kExtN)return false; if(x.flags&F_FULL){ if((u64)x.orig+2>og.size())return false; u16 k; memcpy(&k,&og[x.orig],2); if((u64)x.orig+2+k>og.size())return false; } else if(x.flags&F_CASE&&(u64)x.orig+(x.len+7)/8>og.size())return false;
      if(x.flags&F_ROOT){ if(!(x.flags&F_DIR)||x.parent!=NOPAR||!(x.flags&F_FULL))return false; } else if(x.parent>=d)return false;   // a parent always comes before its children, so there can be no loops
      if(x.flags&F_DIR){ if(d>=dir.size()||dir[d]!=i)return false; d++; } } return d==dir.size(); }
};
typedef std::shared_ptr<Index> IndexP;
static IndexP cur=std::make_shared<Index>(); static SRWLOCK ixLock=SRWLOCK_INIT;   // only the index thread writes, so it may read without the lock
struct Rd{ Rd(){AcquireSRWLockShared(&ixLock);} ~Rd(){ReleaseSRWLockShared(&ixLock);} }; struct Wr{ bool on; Wr(bool b=true):on(b){ if(on)AcquireSRWLockExclusive(&ixLock);} ~Wr(){ if(on)ReleaseSRWLockExclusive(&ixLock);} };
static std::atomic<int> count{0}; static std::atomic<bool> firstRun{false};
static std::unordered_map<u64,u32> dirMap; static bool mapOk=false;   // (parent folder, name) -> folder, for live updates
static u64 keyOf(u32 parent,const wstring& n){ return hashW(low(n),(1469598103934665603ull^parent)*1099511628211ull); }

// ---- saving ----
struct Head{ char magic[8]; u32 ver,entSize; u64 nE,nD,nN,nO,sum; }; enum{ IXVER=4 };
static u64 sum(const void* p,size_t n,u64 h){ const u8* b=(const u8*)p; for(;n>=8;n-=8,b+=8){ u64 v; memcpy(&v,b,8); h=(h^v)*0x9E3779B97F4A7C15ull; h^=h>>29; } for(;n;n--,b++)h=(h^*b)*1099511628211ull; return h; }
static u64 sumOf(const Index& x){ u64 h=sum(x.e.data(),x.e.size()*sizeof(Ent),kExtN); h=sum(x.m.data(),x.m.size()*4,h); h=sum(x.wm.data(),x.wm.size()*4,h); h=sum(x.dir.data(),x.dir.size()*4,h); h=sum(x.nm.data(),x.nm.size(),h); return sum(x.og.data(),x.og.size(),h); }
static bool io(HANDLE h,void* p,u64 n,bool wr){ u8* b=(u8*)p; while(n){ DWORD k=(DWORD)std::min<u64>(n,1<<24),d=0; if(!(wr?WriteFile(h,b,k,&d,0):ReadFile(h,b,k,&d,0))||!d)return false; b+=d; n-=d; } return true; }
static void saveIndex(const Index& x){ static u64 last=0; Head hd={}; memcpy(hd.magic,"BARSMIX",8); hd.ver=IXVER; hd.entSize=sizeof(Ent); hd.nE=x.e.size(); hd.nD=x.dir.size(); hd.nN=x.nm.size(); hd.nO=x.og.size(); hd.sum=sumOf(x); if(hd.sum==last)return;
  wstring p=dataDir()+L"\\index.bin",t=p+L".tmp"; HANDLE h=CreateFileW(t.c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); if(h==INVALID_HANDLE_VALUE)return; auto&y=(Index&)x;
  bool ok=io(h,&hd,sizeof hd,1)&&io(h,y.e.data(),hd.nE*sizeof(Ent),1)&&io(h,y.m.data(),hd.nE*4,1)&&io(h,y.wm.data(),hd.nE*4,1)&&io(h,y.dir.data(),hd.nD*4,1)&&io(h,&y.nm[0],hd.nN,1)&&io(h,&y.og[0],hd.nO,1); CloseHandle(h); if(ok&&MoveFileExW(t.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING))last=hd.sum; else DeleteFileW(t.c_str()); }
static IndexP loadIndex(){ HANDLE h=CreateFileW((dataDir()+L"\\index.bin").c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,0); if(h==INVALID_HANDLE_VALUE)return 0; IndexP r; Head hd; LARGE_INTEGER sz={};
  try{ if(GetFileSizeEx(h,&sz)&&io(h,&hd,sizeof hd,0)&&!memcmp(hd.magic,"BARSMIX",8)&&hd.ver==IXVER&&hd.entSize==sizeof(Ent)&&hd.nE<=MAXENT&&hd.nD<=hd.nE&&hd.nN<0xFFFFFFFFull&&hd.nO<0xFFFFFFFFull&&(u64)sz.QuadPart==sizeof hd+hd.nE*(sizeof(Ent)+8)+hd.nD*4+hd.nN+hd.nO){
      auto x=std::make_shared<Index>(); x->e.resize(hd.nE); x->m.resize(hd.nE); x->wm.resize(hd.nE); x->dir.resize(hd.nD); x->nm.resize(hd.nN); x->og.resize(hd.nO);
      if(io(h,x->e.data(),hd.nE*sizeof(Ent),0)&&io(h,x->m.data(),hd.nE*4,0)&&io(h,x->wm.data(),hd.nE*4,0)&&io(h,x->dir.data(),hd.nD*4,0)&&io(h,&x->nm[0],hd.nN,0)&&io(h,&x->og[0],hd.nO,0)&&sumOf(*x)==hd.sum&&x->valid()){ for(u32 i=0;i<x->dir.size();i++)x->zone.push_back(x->zoneOf(i)); for(auto&q:x->e)if(!(q.flags&F_DEAD))x->live++; if(x->live)r=x; } } }catch(...){ r=0; }
  CloseHandle(h); return r; }

// ---- reading the disk ----
static wstring longPath(const wstring& p){ return p.compare(0,2,L"\\\\")?L"\\\\?\\"+p:p; }
static bool wanted(const WIN32_FIND_DATAW& d,const wstring& parent){ // parent without a trailing backslash
  const wchar_t* n=d.cFileName; if(n[0]=='.'&&(!n[1]||(n[1]=='.'&&!n[2])))return false; DWORD a=d.dwFileAttributes; if((a&FILE_ATTRIBUTE_HIDDEN)&&(a&FILE_ATTRIBUTE_SYSTEM))return false;
  if((a&FILE_ATTRIBUTE_REPARSE_POINT)&&(d.dwReserved0&0x20000000))return false;   // junctions and links point elsewhere; OneDrive's placeholders do not carry this bit
  if(!(a&FILE_ATTRIBUTE_DIRECTORY))return !(n[0]=='~'&&n[1]=='$')&&_wcsicmp(n,L"desktop.ini")&&_wcsicmp(n,L"thumbs.db")&&_wcsnicmp(n,L"ntuser.",7);
  static const wchar_t* any[]={L"node_modules",L".git",L"__pycache__",L"AppData",L"$Recycle.Bin",L"System Volume Information",L"dosdevices"}; for(auto s:any)if(!_wcsicmp(n,s))return false;
  if(parent.size()==2){ static const wchar_t* top[]={L"Windows",L"Windows.old",L"ProgramData",L"Recovery",L"PerfLogs",L"MSOCache"}; for(auto s:top)if(!_wcsicmp(n,s))return false; if(!_wcsnicmp(n,L"Program Files",13)||n[0]=='$')return false; }
  return true; }
static void pump(); static void nudge(bool force);
struct Todo{ u32 fid; wstring path; };
static HANDLE firstFile(const wstring& p,WIN32_FIND_DATAW* d,DWORD fl){ return FindFirstFileExW(longPath(p).c_str(),FindExInfoBasic,d,FindExSearchNameMatch,0,fl); }
static void walk(Index& ix,bool live,u32 fid,const wstring& path){
  vector<Todo> st={{fid,path}}; vector<WIN32_FIND_DATAW> got; int n=0;
  while(!st.empty()&&ix.e.size()<MAXENT){ Todo t=std::move(st.back()); st.pop_back(); if(std::count(t.path.begin(),t.path.end(),L'\\')>24)continue; /* a link that loops back on itself */ got.clear(); WIN32_FIND_DATAW d; HANDLE h=firstFile(t.path+L"\\*",&d,FIND_FIRST_EX_LARGE_FETCH); if(h==INVALID_HANDLE_VALUE)continue;
    do{ if(wanted(d,t.path)&&(t.path.size()>=profile.size()||_wcsicmp((t.path+L"\\"+d.cFileName).c_str(),profile.c_str())))got.push_back(d); /* the profile was read first */ }while(FindNextFileW(h,&d)); FindClose(h);
    size_t at=st.size(); { Wr w(live); for(auto&f:got){ bool dr=f.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY; if(ix.e.size()>=MAXENT)break; wstring nm=f.cFileName; u32 id=ix.add(nm,t.fid,unixTime(f.ftLastWriteTime),(u64)f.nFileSizeHigh<<32|f.nFileSizeLow,dr,f.dwFileAttributes&FILE_ATTRIBUTE_HIDDEN?F_HID:0); if(dr){ st.push_back({id,t.path+L"\\"+nm}); if(live&&mapOk)dirMap[keyOf(t.fid,nm)]=id; } } }
    if(t.path==profile){ auto rank=[](const Todo& q){ static const wchar_t* o[]={L"Desktop",L"Documents",L"Downloads",L"Pictures",L"Videos",L"Music"}; wstring b=q.path.substr(q.path.rfind(L'\\')+1); for(int i=0;i<6;i++)if(!_wcsicmp(b.c_str(),o[i]))return i; return _wcsnicmp(b.c_str(),L"OneDrive",8)?9:7; }; std::stable_sort(st.begin()+at,st.end(),[&](const Todo&a,const Todo&b){ return rank(a)>rank(b); }); }
    if(live){ count=ix.live; if(!(++n&63))nudge(false); } else if(!(++n&63))pump(); } }
static void fullScan(Index& ix,bool live){
  auto root=[&](const wstring& p){ u32 f; { Wr w(live); f=ix.add(p,NOPAR,0,0,true,F_ROOT); } walk(ix,live,f,p); };
  if(!profile.empty())root(profile); DWORD drv=GetLogicalDrives(); for(int i=0;i<26;i++) if(drv>>i&1){ wchar_t p[]={(wchar_t)('A'+i),':','\\',0}; if(GetDriveTypeW(p)==DRIVE_FIXED)root(wstring(p,2)); } }

// ---- staying up to date ----
static std::mutex evMx; static std::condition_variable evCv; static std::unordered_set<wstring> events; static bool lostEvents=false; static vector<wstring> replay; static bool replaying=false;
static bool skipRel(const wstring& r){ size_t a=0; while(a<=r.size()){ size_t b=r.find(L'\\',a); if(b==wstring::npos)b=r.size(); size_t n=b-a; auto is=[&](const wchar_t* s){ return wcslen(s)==n&&!_wcsnicmp(r.c_str()+a,s,n); }; if(is(L"AppData")||is(L"node_modules")||is(L".git")||is(L"__pycache__")||is(L"dosdevices"))return true; a=b+1; } return !_wcsnicmp(r.c_str(),L"ntuser",6); }
static void watcher(){ try{ vector<DWORD> buf(65536); int tries=0;
  for(;;){ HANDLE h=CreateFileW(profile.c_str(),FILE_LIST_DIRECTORY,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,0,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,0);
    if(h!=INVALID_HANDLE_VALUE){ DWORD n=0; while(ReadDirectoryChangesW(h,buf.data(),(DWORD)buf.size()*4,TRUE,FILE_NOTIFY_CHANGE_FILE_NAME|FILE_NOTIFY_CHANGE_DIR_NAME|FILE_NOTIFY_CHANGE_LAST_WRITE|FILE_NOTIFY_CHANGE_SIZE,&n,0,0)){ bool any=false; { std::lock_guard<std::mutex> l(evMx); if(!n){ lostEvents=true; any=true; }
            for(u8* p=(u8*)buf.data();n;){ auto f=(FILE_NOTIFY_INFORMATION*)p; wstring r(f->FileName,f->FileNameLength/2); if(!skipRel(r)){ if(events.size()<20000)events.insert(profile+L"\\"+r); else lostEvents=true; any=true; } if(!f->NextEntryOffset)break; p+=f->NextEntryOffset; } }
          if(any)evCv.notify_one(); } CloseHandle(h); }
    { std::lock_guard<std::mutex> l(evMx); lostEvents=true; } Sleep(tries++<5?2000:60000); } }catch(...){} }
static void apply(const vector<wstring>& paths){
  Index& ix=*cur; u32 rootF=NOPAR; for(u32 i=0;i<ix.dir.size()&&rootF==NOPAR;i++){ auto&x=ix.e[ix.dir[i]]; if(x.flags&F_ROOT&&!_wcsicmp(ix.name(x).c_str(),profile.c_str()))rootF=i; } if(rootF==NOPAR)return;
  if(!mapOk){ dirMap.clear(); dirMap.reserve(ix.dir.size()); for(u32 i=0;i<ix.dir.size();i++){ auto&x=ix.e[ix.dir[i]]; if(!(x.flags&(F_ROOT|F_DEAD)))dirMap[keyOf(x.parent,ix.name(x))]=i; } mapOk=true; }
  struct It{ u32 parent; wstring name,path; u32 have=NOPAR; }; std::unordered_map<u64,It> todo; vector<bool> hot(ix.dir.size());
  for(auto&p:paths){ if(p.size()<=profile.size()+1)continue; u32 f=rootF; size_t a=profile.size()+1; for(;;){ size_t b=p.find(L'\\',a); wstring c=p.substr(a,b==wstring::npos?b:b-a); if(c.empty())break; u64 k=keyOf(f,c); if(b!=wstring::npos){ auto i=dirMap.find(k); if(i!=dirMap.end()){ f=i->second; a=b+1; continue; } }   // an unknown folder on the way: read that folder as a whole
        It t; t.parent=f; t.name=c; t.path=p.substr(0,b); todo[k]=t; hot[f]=true; break; } }
  if(todo.empty())return;
  for(u32 i=0;i<ix.e.size();i++){ auto&x=ix.e[i]; if(x.parent==NOPAR||(x.flags&F_DEAD)||!hot[x.parent])continue; auto t=todo.find(keyOf(x.parent,ix.name(x))); if(t!=todo.end())t->second.have=i; }
  bool deadDirs=false; auto kill=[&](u32 i,u64 k){ Wr w; auto&x=ix.e[i]; if(x.flags&F_DIR){ deadDirs=true; dirMap.erase(k); } x.flags|=F_DEAD; ix.m[i]=0; ix.live--; };
  for(auto&kv:todo){ auto&t=kv.second; WIN32_FIND_DATAW d; HANDLE h=firstFile(t.path,&d,0); bool on=h!=INVALID_HANDLE_VALUE; if(on)FindClose(h); if(on&&!wanted(d,t.path.substr(0,t.path.rfind(L'\\'))))on=false; bool dr=on&&d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY; u64 sz=on?(u64)d.nFileSizeHigh<<32|d.nFileSizeLow:0;
    if(t.have!=NOPAR){ auto&x=ix.e[t.have]; if(on&&dr==!!(x.flags&F_DIR)&&ix.name(x)==d.cFileName){ Wr w; x.mtime=unixTime(d.ftLastWriteTime); if(!dr)x.size=packSize(sz); continue; } kill(t.have,kv.first); }
    if(on&&ix.e.size()<MAXENT){ u32 id; { Wr w; id=ix.add(d.cFileName,t.parent,unixTime(d.ftLastWriteTime),sz,dr,d.dwFileAttributes&FILE_ATTRIBUTE_HIDDEN?F_HID:0); } if(dr){ dirMap[kv.first]=id; walk(ix,true,id,t.path); } } }
  if(deadDirs){ vector<char> dead(ix.dir.size()); Wr w; for(u32 i=0;i<ix.dir.size();i++){ auto&x=ix.e[ix.dir[i]]; dead[i]=(x.flags&F_DEAD)||(x.parent!=NOPAR&&dead[x.parent]); } for(u32 i=0;i<ix.e.size();i++){ auto&x=ix.e[i]; if(x.parent!=NOPAR&&dead[x.parent]&&!(x.flags&F_DEAD)){ x.flags|=F_DEAD; ix.m[i]=0; ix.live--; } } }
  count=ix.live; nudge(true); }
static void pump(){ vector<wstring> v; { std::lock_guard<std::mutex> l(evMx); v.assign(events.begin(),events.end()); events.clear(); } if(v.empty())return; if(replaying)replay.insert(replay.end(),v.begin(),v.end()); apply(v); }
static void rebuild(){ auto n=std::make_shared<Index>(); n->e.reserve(cur->e.size()+1000); n->m.reserve(cur->e.size()+1000); n->wm.reserve(cur->e.size()+1000); n->nm.reserve(cur->nm.size()+65536); replaying=true; fullScan(*n,false); replaying=false; if(!n->live)return; { Wr w; std::swap(cur,n); } n=0; mapOk=false; count=cur->live; apply(replay); replay.clear(); replay.shrink_to_fit(); saveIndex(*cur); nudge(true); }
static void indexer(){ try{ SetThreadErrorMode(SEM_FAILCRITICALERRORS|SEM_NOOPENFILEERRORBOX,0); std::thread(watcher).detach();
  if(IndexP x=loadIndex()){ { Wr w; std::swap(cur,x); } count=cur->live; nudge(true); Sleep(4000); SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL); rebuild(); SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_NORMAL); }
  else { firstRun=true; fullScan(*cur,true); firstRun=false; count=cur->live; nudge(true); saveIndex(*cur); }
  ULONGLONG last=GetTickCount64(); for(;;){ bool lost; { std::unique_lock<std::mutex> l(evMx); evCv.wait_for(l,std::chrono::seconds(60),[]{ return !events.empty(); }); lost=lostEvents; }
    Sleep(600); pump(); ULONGLONG age=GetTickCount64()-last; if(age>30*60000||(lost&&age>5*60000)){ { std::lock_guard<std::mutex> l(evMx); lostEvents=false; } SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_BEGIN); rebuild(); SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_END); last=GetTickCount64(); } } }catch(...){ firstRun=false; } }

// ---- installed apps ----
struct AppE{ Hit h; string f; u32 m; vector<u8> up; }; typedef std::shared_ptr<vector<AppE>> AppsP; static AppsP appList=std::make_shared<vector<AppE>>(); static std::mutex appMx;
static AppsP appsNow(){ std::lock_guard<std::mutex> l(appMx); return appList; }
static bool junkApp(const string& n,const string& p){ for(auto s:{"uninstall","readme","read me","release notes","documentation","license"})if(n.find(s)!=string::npos)return true; if(!p.compare(0,4,"http"))return true; size_t d=p.rfind('.'); string e=d==string::npos?"":p.substr(d+1); for(auto s:{"txt","chm","htm","html","url","pdf","rtf","hlp"})if(e==s)return true; return false; }
static void addApp(vector<AppE>& v,const wstring& name,const wstring& path,const wstring& id){ AppE a; a.f=fold(name); if(name.empty()||junkApp(a.f,fold(id)))return; a.h.name=name; a.h.path=path; a.h.kind=APP; a.m=maskOf(a.f); if(a.f.size()==name.size()){ a.up.resize((name.size()+7)/8); for(size_t i=0;i<name.size();i++)if(lowT[(u16)name[i]]!=name[i])a.up[i/8]|=1<<(i&7); } v.push_back(a); }
static void menuApps(vector<AppE>& v,const wstring& dir,int depth){ WIN32_FIND_DATAW d; HANDLE h=FindFirstFileW((dir+L"\\*").c_str(),&d); if(h==INVALID_HANDLE_VALUE)return; do{ wstring n=d.cFileName; if(n[0]=='.')continue; if(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY){ if(depth<5)menuApps(v,dir+L"\\"+n,depth+1); } else if(n.size()>4&&low(n.substr(n.size()-4))==L".lnk")addApp(v,n.substr(0,n.size()-4),dir+L"\\"+n,n); }while(FindNextFileW(h,&d)); FindClose(h); }
static void appsThread(){ try{ for(int round=0;;round++){ auto v=std::make_shared<vector<AppE>>(); bool com=SUCCEEDED(CoInitializeEx(0,COINIT_APARTMENTTHREADED));
    { IShellItem* f=0; IEnumShellItems* en=0; if(SUCCEEDED(SHCreateItemFromParsingName(L"shell:AppsFolder",0,__uuidof(IShellItem),(void**)&f))&&f){ if(SUCCEEDED(f->BindToHandler(0,BHID_EnumItems,__uuidof(IEnumShellItems),(void**)&en))&&en){ IShellItem* i=0; while(en->Next(1,&i,0)==S_OK&&i){ PWSTR n=0,p=0; if(SUCCEEDED(i->GetDisplayName(SIGDN_NORMALDISPLAY,&n))&&n&&SUCCEEDED(i->GetDisplayName(SIGDN_PARENTRELATIVEPARSING,&p))&&p&&*p)addApp(*v,n,wstring(L"shell:AppsFolder\\")+p,p); if(n)CoTaskMemFree(n); if(p)CoTaskMemFree(p); i->Release(); i=0; } en->Release(); } f->Release(); } }
    if(v->empty())for(int c:{CSIDL_PROGRAMS,CSIDL_COMMON_PROGRAMS}){ wchar_t b[MAX_PATH]=L""; if(SHGetFolderPathW(0,c,0,0,b)==S_OK)menuApps(*v,b,0); }   // the shell was not ready: use the Start menu's shortcuts
    if(com)CoUninitialize(); std::stable_sort(v->begin(),v->end(),[](const AppE&a,const AppE&b){ return a.f<b.f; }); std::unordered_set<wstring> seen; v->erase(std::remove_if(v->begin(),v->end(),[&](const AppE&a){ return !seen.insert(low(a.h.path)).second; }),v->end());
    bool none=v->empty(); if(!none){ bool ch; { std::lock_guard<std::mutex> l(appMx); ch=appList->size()!=v->size(); for(size_t i=0;!ch&&i<v->size();i++)ch=(*appList)[i].h.path!=(*v)[i].h.path; appList=v; } if(ch)nudge(true); } Sleep(none&&round<10?30000:600000); } }catch(...){} }
vector<Hit> apps(){ vector<Hit> r; for(auto&a:*appsNow())r.push_back(a.h); return r; }

// ---- what was opened before ----
struct Used{ wstring path,name; Kind kind=FILE_; int n=0; long long last=0; }; static std::unordered_map<wstring,Used> used; static std::mutex usMx; static bool usDirty=false;
static float worth(const Used& u,long long now){ float d=std::max<float>(0,(now-u.last)/86400.f); return std::min(20.f,6*log2f(1.f+u.n))*(.35f+.65f/(1+d/14)); }
static void loadUsed(){ HANDLE h=CreateFileW((dataDir()+L"\\opened.txt").c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE)return; string s; char b[8192]; DWORD n; while(s.size()<4000000&&ReadFile(h,b,sizeof b,&n,0)&&n)s.append(b,n); CloseHandle(h);
  std::lock_guard<std::mutex> l(usMx); size_t a=0; while(a<s.size()&&used.size()<500){ size_t e=s.find('\n',a); if(e==string::npos)e=s.size(); string f[5]; int k=0; for(size_t i=a;i<e;i++){ if(s[i]=='\t'){ if(++k>4)break; } else f[k]+=s[i]; } a=e+1; if(k!=4||f[3].empty())continue; Used u; u.n=std::max(1,atoi(f[0].c_str())); u.last=atoll(f[1].c_str()); int kd=atoi(f[2].c_str()); u.kind=kd>=APP&&kd<=FILE_?(Kind)kd:FILE_; u.path=wide(f[3].data(),f[3].size()); u.name=wide(f[4].data(),f[4].size()); used.emplace(low(u.path),u); } }
static void saveUsed(){ string s; { std::lock_guard<std::mutex> l(usMx); if(!usDirty)return; usDirty=false; for(auto&k:used){ auto&u=k.second; s+=std::to_string(u.n)+"\t"+std::to_string(u.last)+"\t"+std::to_string((int)u.kind)+"\t"+u8of(u.path.data(),u.path.size())+"\t"+u8of(u.name.data(),u.name.size())+"\n"; } }
  wstring p=dataDir()+L"\\opened.txt",t=p+L".tmp"; HANDLE h=CreateFileW(t.c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); if(h==INVALID_HANDLE_VALUE)return; bool ok=s.empty()||io(h,&s[0],s.size(),1); CloseHandle(h); if(!ok||!MoveFileExW(t.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING))DeleteFileW(t.c_str()); }

// ---- understanding the question ----
struct Alt{ string s; u32 m; float pen; u32 first; }; struct Term{ vector<Alt> a; vector<u64> pm; int slack=0; u32 first=0; };
struct Hint{ enum T{ KIND,TIME,SIZE,PLACE } t=KIND; std::bitset<256> ext; string rawExt; long long t0=0,t1=0; u64 s0=0,s1=~0ull; string place; vector<Term> words; bool telling=false; /* "essay" in a name says more than "photo" does */ bool named=false; /* a year or month: a file with it in its name is about that time */ };
struct Ask{ vector<Term> terms; vector<Hint> hints; bool recent=false; int size=0; string phrase; wstring desc; bool shots=false; int rawLen=0; };
static Term mk(const string& s){ Term t; t.a.push_back({s,maskOf(s),0,maskOf(s.data(),1)}); return t; }
static void also(Term& t,const string& s,float pen){ t.a.push_back({s,maskOf(s),pen,maskOf(s.data(),1)}); }
static Term smart(const string& s){ Term t=mk(s); size_t n=s.size(); if(n>=5&&s[n-1]=='s'&&s[n-2]!='s')also(t,s.substr(0,n-1),3);
  static const vector<vector<const char*>> same={{"cv","resume","curriculum vitae"},{"browser","chrome","edge","firefox"},{"terminal","command prompt","powershell"},{"bill","invoice"},{"invoice","bill"},{"calc","calculator"},{"resume","cv"},{"spec","specification"},{"assignment","coursework","tma"},{"budget","finances"}}; for(auto&v:same)if(s==v[0]||s==string(v[0])+"s")for(size_t i=1;i<v.size();i++)also(t,v[i],10); return t; }
static long long at(int y,int mo,int d){ struct tm t={}; t.tm_year=y-1900; t.tm_mon=mo; t.tm_mday=d; t.tm_isdst=-1; long long r=mktime(&t); return r<0?0:r; }
static int num(const string& s){ if(s.empty()||s.size()>6)return -1; for(char c:s)if(c<'0'||c>'9')return -1; return atoi(s.c_str()); }
static Ask parse(const wstring& text){
  Ask q; string raw=fold(text); while(!raw.empty()&&raw.back()==' ')raw.pop_back(); raw.erase(0,raw.find_first_not_of(' ')==string::npos?raw.size():raw.find_first_not_of(' ')); if(raw.size()>200)raw.resize(200); q.phrase=raw; q.rawLen=(int)raw.size();
  vector<string> w; { string c; auto end=[&]{ if(!c.empty()&&c!="."&&w.size()<24){ size_t d=c.rfind('.'); if(d!=string::npos&&d>0&&extId(c.substr(d+1))){ w.push_back(c.substr(0,d)); w.push_back(c.substr(d)); } else w.push_back(c); } c.clear(); }; for(size_t i=0;i<raw.size();i++){ char ch=raw[i]; if(ch=='\''){ if(raw[i+1]=='s'&&(i+2>=raw.size()||raw[i+2]==' '))i++; continue; } if(ch=='*'&&i+1<raw.size()&&raw[i+1]=='.')continue; if((u8)ch<=' '||strchr("\\/,\":;?!()[]-_|*",ch))end(); else if((ch=='>'||ch=='<')){ end(); w.push_back(string(1,ch)); } else c+=ch; } end(); }
  static const std::unordered_set<string> filler={"find","me","my","the","a","an","file","files","that","which","i","ive","made","about","of","for","from","with","in","on","to","show","all","any","was","is","it","please","where","called","named","some","and","by","created","saved","wrote","written","edited","opened","worked","get","open","search","looking","look","have","had","are","were","this","at","inside","within","im","can","you","titled","something","like","used","using","taken","took","did","do","s"};
  static const std::unordered_map<string,int> months={{"january",0},{"february",1},{"march",2},{"april",3},{"may",4},{"june",5},{"july",6},{"august",7},{"september",8},{"october",9},{"november",10},{"december",11},{"jan",0},{"feb",1},{"mar",2},{"apr",3},{"jun",5},{"jul",6},{"aug",7},{"sep",8},{"sept",8},{"oct",9},{"nov",10},{"dec",11}};
  static const std::unordered_map<string,int> days={{"sunday",0},{"monday",1},{"tuesday",2},{"wednesday",3},{"thursday",4},{"friday",5},{"saturday",6}};
  static const wchar_t* MN[]={L"January",L"February",L"March",L"April",L"May",L"June",L"July",L"August",L"September",L"October",L"November",L"December"}; static const wchar_t* DN[]={L"Sunday",L"Monday",L"Tuesday",L"Wednesday",L"Thursday",L"Friday",L"Saturday"};
  time_t now=time(0); struct tm T={}; localtime_s(&T,&now); int Y=T.tm_year+1900,M=T.tm_mon,D=T.tm_mday,wd=(T.tm_wday+6)%7; const long long INF=0x7FFFFFFFFFFFLL;
  wstring dKind,dTime,dPlace,dSize; vector<string> fill; size_t i=0,n=w.size(); auto W=[&](size_t k)->const string&{ static const string e; return k<n?w[k]:e; }; auto is=[&](size_t k,std::initializer_list<const char*> l){ for(auto s:l)if(W(k)==s)return true; return false; };
  auto words=[&](Hint& h,size_t a,size_t k){ for(size_t j=a;j<a+k;j++)if(!filler.count(W(j)))h.words.push_back(mk(W(j))); };
  auto time_=[&](long long a,long long b,const wstring& d,size_t k,bool named=false){ Hint h; h.named=named; h.t=Hint::TIME; h.t0=a; h.t1=b; words(h,i,k); q.hints.push_back(h); if(dTime.empty())dTime=d; i+=k; };
  auto kind_=[&](std::function<bool(int)> f,const wchar_t* d,size_t k,const string& rx=""){ Hint h; h.t=Hint::KIND; for(int x=0;x<kExtN;x++)if(f(x))h.ext.set(x); h.rawExt=rx; h.telling=is(i,{"essay","essays","presentation","presentations","spreadsheet","spreadsheets","slides","movie","clip","song"}); words(h,i,k); q.hints.push_back(h); if(dKind.empty())dKind=d; i+=k; };
  auto K=[](Kind k){ return [k](int x){ return x!=X_OTHER&&kExt[x].k==k; }; }; auto Gx=[](Group g){ return [g](int x){ return kExt[x].g==g; }; };
  while(i<n){ const string& s=w[i]; bool prep=i&&is(i-1,{"in","from","during","since","last","this"}); int v=num(s);
    // when
    if(s=="today"||(s=="this"&&is(i+1,{"morning","afternoon","evening"}))){ time_(at(Y,M,D),INF,L"from today",s=="today"?1:2); continue; }
    if(s=="yesterday"){ time_(at(Y,M,D-1),at(Y,M,D),L"from yesterday",1); continue; }
    if(s=="this"){ if(W(i+1)=="week"){ time_(at(Y,M,D-wd),INF,L"from this week",2); continue; } if(W(i+1)=="month"){ time_(at(Y,M,1),INF,L"from this month",2); continue; } if(W(i+1)=="year"){ time_(at(Y,0,1),INF,L"from this year",2); continue; } }
    if(s=="last"||s=="past"||s=="previous"){ bool roll=s=="past"; if(W(i+1)=="night"){ time_(at(Y,M,D-1),INF,L"from last night",2); continue; }
      if(W(i+1)=="week"){ if(roll)time_(now-7*86400,INF,L"from the past week",2); else time_(at(Y,M,D-wd-7),wd>4?INF:at(Y,M,D-wd),L"from last week",2); continue; } if(W(i+1)=="month"){ if(roll)time_(now-31*86400,INF,L"from the past month",2); else time_(at(Y,M-1,1),at(Y,M,1),L"from last month",2); continue; } if(W(i+1)=="year"){ if(roll)time_(now-365*86400,INF,L"from the past year",2); else time_(at(Y-1,0,1),at(Y,0,1),L"from last year",2); continue; }
      int k=num(W(i+1)); if(is(i+1,{"few","couple"}))k=3; if(k>0&&k<1000){ int u=is(i+2,{"day","days"})?1:is(i+2,{"week","weeks"})?7:is(i+2,{"month","months"})?31:is(i+2,{"year","years"})?366:0; if(u){ time_(now-(long long)k*u*86400,INF,L"from the last "+std::to_wstring(k)+L" "+widen(W(i+2)),3); continue; } if(is(i+2,{"hour","hours"})){ time_(now-k*3600,INF,L"from the last "+std::to_wstring(k)+L" hours",3); continue; } }
      auto d=days.find(W(i+1)); if(d!=days.end()){ int b=(T.tm_wday-d->second+7)%7; if(!b)b=7; time_(at(Y,M,D-b),at(Y,M,D-b+1),wstring(L"from last ")+DN[d->second],2); continue; }
      auto m=months.find(W(i+1)); if(m!=months.end()){ int y=m->second<M?Y:Y-1; time_(at(y,m->second,1),at(y,m->second+1,1),wstring(L"from ")+MN[m->second]+L" "+std::to_wstring(y),2,true); continue; } }
    { int k=v>0?v:is(i,{"a","one"})?1:s=="two"?2:s=="three"?3:is(i,{"few","couple"})?3:0; size_t u=i+1; if(W(u)=="of")u++; if(k>0&&k<1000&&W(u+1)=="ago"){ wstring d=L"from "+widen(s)+L" "+widen(W(u))+L" ago"; size_t c=u+2-i; bool few=is(i,{"few","couple"}); if(is(u,{"day","days"})){ time_(at(Y,M,D-k-(few?2:0)),at(Y,M,D-k+(few?2:1)),d,c); continue; } if(is(u,{"week","weeks"})){ time_(at(Y,M,D-7*k-4),at(Y,M,D-7*k+4),d,c); continue; } if(is(u,{"month","months"})){ time_(at(Y,M-k,1),at(Y,M-k+1,1),d,c); continue; } if(is(u,{"year","years"})){ time_(at(Y-k,0,1),at(Y-k+1,0,1),d,c); continue; } if(is(u,{"hour","hours"})){ time_(now-(k+1)*3600,INF,d,c); continue; } } }
    { auto m=months.find(s); int next=num(W(i+1)); if(m!=months.end()&&(prep||(s.size()>3&&s!="may"&&s!="sept")||(next>=1990&&next<=Y)||(next>=1&&next<=31))){ int y=m->second<=M?Y:Y-1; size_t c=1; int d=0; if(next>=1&&next<=31){ d=next; c=2; next=num(W(i+2)); } if(next>=1990&&next<=Y){ y=next; c++; } if(d)time_(at(y,m->second,d),at(y,m->second,d+1),L"from "+std::to_wstring(d)+L" "+MN[m->second]+L" "+std::to_wstring(y),c,true); else time_(at(y,m->second,1),at(y,m->second+1,1),wstring(L"from ")+MN[m->second]+L" "+std::to_wstring(y),c,true); continue; } }
    { auto d=days.find(s); if(d!=days.end()){ int b=(T.tm_wday-d->second+7)%7; time_(at(Y,M,D-b),at(Y,M,D-b+1),wstring(L"from ")+DN[d->second],1); continue; } }
    if(v>=1990&&v<=Y&&s.size()==4){ time_(at(v,0,1),at(v+1,0,1),L"from "+widen(s),1,true); continue; }
    if(n>1&&is(i,{"recent","recently","latest","newest","new","last"})){ if(s!="new"||i==0){ q.recent=true; i++; continue; } }
    // how big
    { size_t c=i; int dir=0; if(is(c,{"over","above",">"})||(is(c,{"bigger","larger","more","greater"})&&W(c+1)=="than"))dir=1; else if(is(c,{"under","below","<"})||(is(c,{"smaller","less"})&&W(c+1)=="than"))dir=-1; if(dir){ c+=W(c+1)=="than"?2:1; string a=W(c); size_t z=0; while(z<a.size()&&((a[z]>='0'&&a[z]<='9')||a[z]=='.'))z++; string unit=a.substr(z); size_t used_=1; if(z&&unit.empty()){ unit=W(c+1); used_=2; } double x=z?atof(a.substr(0,z).c_str()):0; u64 mul=unit=="kb"||unit=="k"?1ull<<10:unit=="mb"||unit=="m"||unit=="megabytes"||unit=="meg"?1ull<<20:unit=="gb"||unit=="g"||unit=="gigabytes"||unit=="gig"?1ull<<30:0; if(x>0&&mul){ Hint h; h.t=Hint::SIZE; u64 b=(u64)(x*mul); wstring U=mul==1ull<<10?L" KB":mul==1ull<<20?L" MB":L" GB"; if(dir>0)h.s0=b; else h.s1=b; q.hints.push_back(h); q.size=dir; dSize=(dir>0?L"over ":L"under ")+widen(a.substr(0,z))+U; i=c+used_; continue; } } }
    if(n>1&&is(i,{"big","large","huge","biggest","largest","small","tiny","smallest"})){ bool sm=is(i,{"small","tiny","smallest"}); Hint h; h.t=Hint::SIZE; if(sm)h.s1=1<<20; else h.s0=s=="huge"?250ull<<20:is(i,{"biggest","largest"})?1ull<<20:25ull<<20; words(h,i,1); q.hints.push_back(h); q.size=sm?-1:1; dSize=sm?L"small":L"large"; i++; continue; }
    // where
    { static const std::map<string,std::pair<const char*,const wchar_t*>> P={{"downloads",{"downloads",L"Downloads"}},{"download",{"downloads",L"Downloads"}},{"downloaded",{"downloads",L"Downloads"}},{"desktop",{"desktop",L"the desktop"}},{"documents",{"documents",L"Documents"}},{"pictures",{"pictures",L"Pictures"}},{"videos",{"videos",L"Videos"}},{"music",{"music",L"Music"}},{"onedrive",{"onedrive",L"OneDrive"}}};
      size_t b=i; while(b&&is(b-1,{"my","the"}))b--; bool in=b&&is(b-1,{"in","on","from","inside","within"}); auto p=P.find(s); if(p!=P.end()&&n>1&&(in||is(i,{"downloads","downloaded"}))){ Hint h; h.t=Hint::PLACE; h.place=p->second.first; words(h,i,1); q.hints.push_back(h); dPlace=wstring(s=="desktop"?L"on ":L"in ")+p->second.second; i++; if(W(i)=="folder")i++; continue; }
      if(in&&!filler.count(s)&&W(i+1)=="folder"){ Hint h; h.t=Hint::PLACE; h.place=s; words(h,i,1); q.hints.push_back(h); dPlace=L"in the "+widen(s)+L" folder"; i+=2; continue; } }
    // what
    if(s[0]=='.'&&s.size()>1&&s.size()<9){ string x=s.substr(1); int id=extId(x); wstring d=widen(s)+L" files"; Hint h; if(id)h.ext.set(id); else h.rawExt=s; q.hints.push_back(h); if(dKind.empty())dKind=d; i++; continue; }
    if(is(i,{"screenshot","screenshots","screengrab","screengrabs"})||(s=="screen"&&is(i+1,{"shot","shots"}))){ Term t=mk("screenshot"); also(t,"screen shot",1); also(t,"snip",12); also(t,"screen capture",4); q.terms.push_back(t); q.shots=true; if(dKind.empty())dKind=L"Screenshots"; i+=s=="screen"?2:1; continue; }
    if(is(i,{"photo","photos","picture","pictures","image","images","pic","pics"})){ kind_(K(IMAGE),L"Pictures",1); continue; } if(is(i,{"video","videos","clip","clips","movie","movies"})){ kind_(K(VIDEO),L"Videos",1); continue; }
    if(is(i,{"song","songs","music","audio","mp3s"})){ kind_(K(AUDIO),L"Music",1); continue; } if(is(i,{"pdf","pdfs"})){ kind_(Gx(G_PDF),L"PDFs",1); continue; }
    if(s=="word"||is(i,{"docx","doc","docs"})){ kind_(Gx(G_WORD),L"Word documents",s=="word"&&is(i+1,{"doc","docs","document","documents","file","files"})?2:1); continue; }
    if(is(i,{"excel","spreadsheet","spreadsheets"})){ kind_(Gx(G_SHEET),L"Spreadsheets",s=="excel"&&is(i+1,{"sheet","sheets","file","files","spreadsheet"})?2:1); continue; } if(is(i,{"powerpoint","powerpoints","slides","slideshow","presentation","presentations"})){ kind_(Gx(G_SLIDE),L"Presentations",1); continue; }
    if(is(i,{"document","documents","essay","essays"})){ kind_([](int x){ return kExt[x].k==DOC&&kExt[x].g!=G_SHEET&&kExt[x].g!=G_SLIDE; },L"Documents",1); continue; }
    if(is(i,{"zip","zips","archive","archives"})){ kind_(K(ARCHIVE),L"Archives",1); continue; } if(is(i,{"folder","folders","directory"})){ kind_([](int x){ return x==X_DIR; },L"Folders",1); continue; }
    if(is(i,{"app","apps","program","programs","application"})){ int lk=extId("lnk"); kind_([lk](int x){ return x==lk||(x!=X_OTHER&&kExt[x].k==APP); },L"Apps",1); continue; }
    if(filler.count(s))fill.push_back(s); else if(q.terms.size()<8)q.terms.push_back(smart(s)); i++; }
  if(q.terms.empty()&&q.hints.empty()&&!q.recent)for(auto&f:fill)if(q.terms.size()<8)q.terms.push_back(mk(f));   // "to do": nothing but small words, so they are what is wanted
  if(q.hints.size()>6)q.hints.resize(6);
  if(!dKind.empty()||!dTime.empty()||!dPlace.empty()||!dSize.empty()||q.recent){ bool range=dSize.compare(0,4,L"over")==0||dSize.compare(0,5,L"under")==0; wstring d=dKind.empty()?L"Files":dKind; if(!dSize.empty()&&!range){ if(d!=L"PDFs"&&d[0]!=L'.'&&d!=L"Word documents")d[0]=lowT[(u16)d[0]]; d=dSize+L" "+d; d[0]=towupper(d[0]); } if(range)d+=L" "+dSize; if(!dPlace.empty())d+=L" "+dPlace; if(!dTime.empty())d+=L" "+dTime; if(q.recent)d+=L", newest first"; q.desc=d; }
  return q; }

// ---- matching ----
static inline int stem(const View& v){ if(!v.app)for(int i=v.L-1;i>0&&i>v.L-8;i--)if(v.f[i]=='.')return i; return v.L; }
static float match(const View& v,const string& s){
  int n=(int)s.size(); if(n>v.L)return 0; float best=0; char c=s[0]; const char* f=v.f; int last=v.L-n;
  // 16 places at a time: where do its first two letters stand next to each other? (Reading past the end is harmless inside one memory page.)
  const __m128i c0=_mm_set1_epi8(c),c1=_mm_set1_epi8(n>1?s[1]:0);
  for(int at=0;at<=last;at+=16){ u32 hit; if(((uintptr_t)(f+at)&4095)<=4096-17){ __m128i h=_mm_cmpeq_epi8(_mm_loadu_si128((const __m128i*)(f+at)),c0); if(n>1)h=_mm_and_si128(h,_mm_cmpeq_epi8(_mm_loadu_si128((const __m128i*)(f+at+1)),c1)); hit=_mm_movemask_epi8(h); } else { hit=0; for(int k=0;k<16&&at+k<=last;k++)if(f[at+k]==c&&(n<2||f[at+k+1]==s[1]))hit|=1u<<k; }
   if(last-at<15)hit&=(2u<<(last-at))-1; for(;hit;hit&=hit-1){ int p=at+__builtin_ctz(hit); if(n>2&&memcmp(f+p+2,s.data()+2,n-2))continue; bool end=p+n==v.L||wordAt(v,p+n)||!aln(f[p+n]);
    if(!p){ best=n==v.L||n==stem(v)?100:end?84:78; goto found; } if(wordAt(v,p)){ best=std::max(best,end?72.f:66.f); if(end)goto found; } else if(n>1&&best<40)best=40; } }
 found:
  if(best<62&&n>=2&&n<=6&&f[0]==c){ int k=1,p=1; for(;p<v.L&&k<n;p++)if(aln(f[p])&&wordAt(v,p)){ if(f[p]!=s[k])break; k++; } if(k==n){ bool more=false; int e=stem(v); for(;p<e;p++)if(aln(f[p])&&wordAt(v,p)){ more=true; break; } best=(v.app?72.f:60.f)+(more?0:6); } }
  return best?best+12.f*n/v.L:0; }
// Smallest number of slips (wrong, missing, extra or swapped letters) between s and the start of any word in the name.
static void typoReady(Term& t){ auto&s=t.a[0].s; int n=(int)s.size(); bool digits=false; for(char c:s)digits|=dig(c); t.slack=n>40||digits?0:n>=8?2:n>=4?1:0; t.pm.assign(256,0); if(n>1)t.first=maskOf(s.data(),1)|maskOf(s.data()+1,1); for(int i=0;i<n&&i<64;i++)t.pm[(u8)s[i]]|=1ull<<i; }
// Only words that begin with its first or second letter are tried: people rarely get the first letter wrong.
static int slips(const View& v,const string& s,const u64* pm,int maxD){ int n=(int)s.size(); int best=99; u64 top=1ull<<(n-1);
  for(int p=0;p+n-maxD<=v.L;p++){ if((v.f[p]!=s[0]&&v.f[p]!=s[1])||!wordAt(v,p))continue; u64 VP=~0ull,VN=0,D0=0,old=0; int d=n,e=std::min(v.L,p+n+maxD); for(int i=p;i<e;i++){ u64 m=pm[(u8)v.f[i]],tr=(((~D0)&m)<<1)&old; D0=((((m&VP)+VP)^VP)|m|VN)|tr; u64 HP=VN|~(D0|VP),HN=D0&VP; if(HP&top)d++; if(HN&top)d--; HP=HP<<1|1; HN<<=1; VP=HN|~(D0|HP); VN=HP&D0; old=m; if(d<best)best=d; if(!best)return 0; } } return best; }
struct Fold{ u16 own,all; };
static inline int lacks(u32 want,u32 have){ u32 x=want&~have; int n=0; while(x&&n<3){ x&=x-1; n++; } return n; }
static float termScore(const View& v,u32 m,const Term& t,bool typo){ float b=0; for(auto&a:t.a)if((m&a.m)==a.m){ float s=match(v,a.s); if(s)b=std::max(b,s-a.pen); } if(!b&&typo){ auto&a=t.a[0]; int n=(int)a.s.size(),mx=t.slack; if(mx&&lacks(a.m,m)<=mx){ int d=slips(v,a.s,t.pm.data(),mx); if(d<=mx)b=36.f-6*d+8.f*n/v.L; } } return b; }
static const float TIER=300;
struct Cand{ float s; u32 i; bool viaHint; };
struct Scan{ const Ask* q; const Index* ix; const vector<Fold>* fd; long long now; u32 req=0; std::bitset<4096> bloom; const std::unordered_map<wstring,float>* usedW; };
static u32 bloomKey(const char* f,int L){ return ((u8)f[0]*131u+(u8)f[L-1]*31u+(u8)f[L/2]*7u+L*17u)&4095; }
static float finish(const Ask& q,float sum,int units,bool allHint,long long now,u32 mt,u64 size,bool dir){ float base=units?sum/units:50,h=(float)std::max<long long>(0,now-mt)/3600,date=100-6*lg(1+h);
  if(q.size)return base*.35f+(q.size>0?10*lg(1+size/1048576.f):60-6*lg(1+size/1024.f)); if(q.recent)return base*.35f+date-(dir?25:0); if((q.terms.empty()&&allHint)||(q.shots&&q.terms.size()==1))return (q.shots?base*.2f:0)+40+date*.4f-(dir?15:0); return base+10/(1+h/336); }
// Returns a negative number when the file is not a match. A hint word counts either by what it means or by being in the name.
static float eval(const Scan& S,const View& v,u32 m,int ext,u32 mt,u64 size,Fold fo,bool isApp,bool typo,bool away,bool& via){ const Ask& q=*S.q; float sum=0; int units=0,bit=0; bool all=true,meant=true; float extra=0; via=false; int nt=(int)q.terms.size();
  for(size_t k=0;k<q.hints.size();k++){ auto&h=q.hints[k]; bool ok=false; switch(h.t){ case Hint::KIND: ok=h.ext[ext]||(!h.rawExt.empty()&&v.L>(int)h.rawExt.size()&&!memcmp(v.f+v.L-h.rawExt.size(),h.rawExt.data(),h.rawExt.size())); break; case Hint::TIME: ok=!isApp&&mt>=h.t0&&mt<h.t1; break; case Hint::SIZE: ok=!isApp&&ext!=X_DIR&&size>=h.s0&&size<h.s1; break; case Hint::PLACE: ok=fo.all>>(8+k)&1; }
    float lit=0; if(!h.words.empty()){ for(auto&t:h.words){ float s=0; if((m&t.a[0].m)==t.a[0].m)s=match(v,t.a[0].s); if(s<60){ lit=0; break; } lit+=s; } lit/=h.words.size(); if(!lit&&h.t==Hint::TIME&&(fo.all>>(8+k)&1))lit=45; }
    if(!ok&&!lit)return -1; if(ok)via=true; else{ all=false; if(!h.named||lit<72)meant=false; } sum+=ok?50.f:lit; units++; if(ok&&h.telling&&lit)extra=40; }
  for(bit=0;bit<nt;bit++){ float s=termScore(v,m,q.terms[bit],typo); if(fo.all>>bit&1)s=std::max(s,fo.own>>bit&1?27.f:20.f); if(s<=0)return -1; sum+=s; units++; }
  float r=extra+finish(q,sum,units,all,S.now,mt,size,ext==X_DIR); int nh=(int)q.hints.size(); float ph=(nt+nh>1||nh)&&(int)q.phrase.size()<=v.L?match(v,q.phrase):0; if(nt+nh>1&&ph)r+=ph>=78?25:q.phrase.size()>2?15:0;
  if(nh&&(meant||(!away&&(nt+nh>1?ph>=60:ph>=100))))r+=TIER;   // what was meant comes first; mere mentions of "pdf" or "today" only fill in, unless the name holds the whole question
  return r; }

// ---- the search thread ----
static std::mutex qMx; static std::condition_variable qCv; static wstring qText; static int qMax=0; static bool qNew=false,qAgain=false; static std::atomic<int> qGen{0}; static ULONGLONG qTime=0,nudged=0;
static std::mutex rMx; static vector<Hit> rHits; static wstring rText,rDesc;
static void nudge(bool force){ ULONGLONG t=GetTickCount64(); { std::lock_guard<std::mutex> l(qMx); if(!force&&t-nudged<1000)return; nudged=t; if(!qMax||t-qTime>120000)return; qAgain=true; } qCv.notify_one(); }
static bool search(const wstring& text,int maxN,int gen,vector<Hit>& out,wstring& desc){
  out.clear(); desc.clear(); long long now=time(0); Ask q=parse(text); auto stale=[&]{ return qGen.load(std::memory_order_relaxed)!=gen; };
  std::unordered_map<wstring,float> us; std::bitset<4096> bloom; vector<Used> uv; { std::lock_guard<std::mutex> l(usMx); for(auto&u:used){ us[u.first]=worth(u.second,now); uv.push_back(u.second); } }
  if(q.terms.empty()&&q.hints.empty()&&!q.recent){ // nothing typed: offer what is used most
    if(!q.phrase.empty())return true; std::sort(uv.begin(),uv.end(),[&](const Used&a,const Used&b){ return worth(a,now)>worth(b,now); }); for(auto&u:uv){ if((int)out.size()>=maxN||stale())break; Hit h; h.name=u.name; h.path=u.path; h.kind=u.kind; h.score=worth(u,now); if(u.path.compare(0,6,L"shell:")){ WIN32_FILE_ATTRIBUTE_DATA d; if(!GetFileAttributesExW(longPath(u.path).c_str(),GetFileExInfoStandard,&d))continue; h.size=(long long)d.nFileSizeHigh<<32|d.nFileSizeLow; h.modified=unixTime(d.ftLastWriteTime); } out.push_back(h); } return true; }
  for(auto&u:uv){ string f=fold(u.path.substr(u.path.rfind(L'\\')+1)); if(!f.empty())bloom.set(bloomKey(f.data(),(int)f.size())); }
  AppsP ap=appsNow(); struct AC{ float s; int i; }; vector<AC> ac; vector<Cand> best; bool via=false; size_t K=std::max(1,maxN)+256;
  Rd lock; const Index& ix=*cur; u32 N=(u32)ix.e.size(); Scan S; S.q=&q; S.ix=&ix; S.now=now; S.bloom=bloom; S.usedW=&us;
  // Which folders match, and pass that on to everything inside them.
  int nt=N<30000?1:std::min(8u,std::max(1u,std::thread::hardware_concurrency()));
  auto par=[&](u32 total,u32 step,const std::function<void(int,u32,u32)>& f){ std::atomic<u32> next{0}; auto run=[&](int id){ for(;;){ u32 a=next.fetch_add(step); if(a>=total||stale())return; f(id,a,std::min(total,a+step)); } }; vector<std::thread> th; for(int i=1;i<nt&&(u32)i*step<total;i++){ try{ th.emplace_back(run,i); }catch(...){ break; } } run(0); for(auto&t:th)t.join(); };
  vector<Fold> fd(ix.dir.size()); u16 seen=0; bool any=!q.terms.empty(); for(auto&h:q.hints)any|=h.t==Hint::PLACE||h.t==Hint::TIME;
  if(any){ par((u32)fd.size(),8192,[&](int,u32 a,u32 b){ for(u32 i=a;i<b;i++){ const Ent&x=ix.e[ix.dir[i]]; u32 m=ix.m[ix.dir[i]]; u16 own=0; if(x.parent==NOPAR||!m)continue; View v=ix.view(x);
      for(size_t t=0;t<q.terms.size();t++)for(auto&a:q.terms[t].a)if((m&a.m)==a.m&&a.s.size()>1&&(ix.wm[ix.dir[i]]&a.first)&&match(v,a.s)>=60)own|=1<<t;
      for(size_t k=0;k<q.hints.size();k++){ auto&h=q.hints[k]; if(h.t==Hint::PLACE){ if(((size_t)v.L==h.place.size()&&!memcmp(v.f,h.place.data(),v.L))||(h.place=="onedrive"&&v.L>8&&!memcmp(v.f,"onedrive",8)))own|=256<<k; } else if(h.t==Hint::TIME&&!h.words.empty()){ bool ok=true; for(auto&t:h.words)if((m&t.a[0].m)!=t.a[0].m||match(v,t.a[0].s)<60){ ok=false; break; } if(ok)own|=256<<k; } } fd[i].own=own; } });
    if(stale())return false; for(u32 i=0;i<fd.size();i++){ u32 p=ix.e[ix.dir[i]].parent; fd[i].all=fd[i].own; if(p!=NOPAR)fd[i].all|=fd[p].all; seen|=fd[i].own; } } S.fd=&fd;
  for(size_t t=0;t<q.terms.size();t++)if(!(seen>>t&1)){ u32 c=~0u; for(auto&a:q.terms[t].a)c&=a.m; S.req|=c; }
  bool canTypo=false; for(auto&t:q.terms){ typoReady(t); if(t.slack)canTypo=true; }
  // The letters each word needs, side by side, so that most names are ruled out without being looked at.
  struct Quick{ u32 m[4],first; int n,slack; bool one; } qk[8]; int nq=(int)q.terms.size(); for(int t=0;t<nq;t++){ auto&T=q.terms[t]; auto&z=qk[t]; z.n=(int)std::min<size_t>(4,T.a.size()); for(int k=0;k<z.n;k++)z.m[k]=T.a[k].m; z.one=T.a[0].s.size()==1; z.first=T.first; z.slack=T.slack; }
  struct QH{ Hint::T t; const Hint* h; u32 w; } qh[6]; int nh=(int)q.hints.size(); for(int k=0;k<nh;k++){ auto&h=q.hints[k]; qh[k]={h.t,&h,0}; for(auto&t:h.words)qh[k].w|=t.a[0].m; if(h.words.empty())qh[k].w=~0u; }
  bool uz=!us.empty();
  for(int pass=0;pass<2;pass++){ bool typo=pass; if(typo)S.req=0; ac.clear(); best.clear(); std::atomic<int> total{0};
    for(size_t i=0;i<ap->size();i++){ auto&a=(*ap)[i]; View v{a.f.data(),(int)a.f.size(),a.up.empty()?0:a.up.data(),true}; bool h; float s=eval(S,v,a.m,X_APP,0,0,{0,0},true,typo,false,h); if(s<0)continue; total++; s+=(s>=60?q.rawLen<=12?25:15:4); auto u=us.find(low(a.h.path)); if(u!=us.end())s+=u->second; ac.push_back({s,(int)i}); }
    vector<vector<Cand>> part(nt); vector<vector<std::pair<u64,float>>> seenOut(nt); auto less=[](const Cand&a,const Cand&b){ return a.s>b.s; };
    par(N,16384,[&](int id,u32 a,u32 b){ auto&hp=part[id]; hp.reserve(K+1); if(seenOut[id].empty())seenOut[id].resize(1024); int got=0;
        for(u32 i=a;i<b;i++){ u32 mm=ix.m[i]; if((mm&S.req)!=S.req)continue; u32 miss=0,ws=ix.wm[i]; for(int t=0;t<nq;t++){ auto&z=qk[t]; bool no=true; for(int k=0;k<z.n;k++)if((mm&z.m[k])==z.m[k]&&(!z.one||(ws&z.m[k]))){ no=false; break; } if(no&&typo&&(ws&z.first)&&lacks(z.m[0],mm)<=z.slack)no=false; if(no)miss|=1u<<t; }
          if(miss){ if(miss&~seen)continue; u32 par=ix.e[i].parent; if(par==NOPAR||(miss&~fd[par].all))continue; } const Ent&x=ix.e[i]; if(x.flags&(F_DEAD|F_ROOT)||!x.len)continue; Fold fo=fd[x.parent]; bool out_=false; u64 sz=unpackSize(x.size);
          for(int k=0;k<nh&&!out_;k++){ auto&z=qh[k]; if((mm&z.w)==z.w)continue; const Hint&h=*z.h; out_=z.t==Hint::KIND?!h.ext[x.ext]&&h.rawExt.empty():z.t==Hint::TIME?(x.mtime<h.t0||x.mtime>=h.t1)&&!(fo.all>>(8+k)&1):z.t==Hint::SIZE?sz<h.s0||sz>=h.s1:!(fo.all>>(8+k)&1); } if(out_)continue; View v=ix.view(x); bool h; u8 z=ix.zone[x.parent]; float s=eval(S,v,mm,x.ext,x.mtime,sz,fo,false,typo,z&Z_OUT,h); if(s<0)continue; got++;
          s+=(z&Z_OWN?15:0)-(z&Z_JUNK?12:0)-(z&Z_OUT?30:0); if(x.flags&F_HID||v.f[0]=='.')s-=8; if(x.ext==X_DIR)s+=3; else if(!x.ext)s-=3; else if(kExt[x.ext].k==CODE)s-=2;
          if(uz&&S.bloom[bloomKey(v.f,v.L)]){ auto u=us.find(low(ix.path(x))); if(u!=us.end())s+=u->second; }
          if(hp.size()>=K&&s<=hp[0].s)continue; if(z&Z_OUT){ u64 k=sum(v.f,v.L,x.ext==X_DIR); auto&o=seenOut[id][k&1023]; if(o.first==k&&s<=o.second)continue; o={k,s}; }   // hundreds of files with one name must not crowd out the rest
          if(hp.size()<K){ hp.push_back({s,i,h}); std::push_heap(hp.begin(),hp.end(),less); } else if(s>hp[0].s){ std::pop_heap(hp.begin(),hp.end(),less); hp.back()={s,i,h}; std::push_heap(hp.begin(),hp.end(),less); } }
        total+=got; });
    if(stale())return false;
    for(auto&p:part)best.insert(best.end(),p.begin(),p.end()); if(total>=5||!canTypo||typo)break; }
  std::sort(best.begin(),best.end(),[](const Cand&a,const Cand&b){ return a.s!=b.s?a.s>b.s:a.i<b.i; }); std::stable_sort(ac.begin(),ac.end(),[](const AC&a,const AC&b){ return a.s>b.s; });
  std::unordered_set<wstring> dup; std::unordered_set<string> appN; size_t a=0,b=0; int lnk=extId("lnk"),url=extId("url"); for(auto&c:ac)appN.insert((*ap)[c.i].f);
  while((int)out.size()<maxN&&(a<ac.size()||b<best.size())){ if(a<ac.size()&&(b>=best.size()||ac[a].s>=best[b].s)){ auto&x=(*ap)[ac[a].i]; Hit h=x.h; h.score=ac[a++].s; if(dup.insert(L"app|"+low(h.name)).second)out.push_back(h); continue; }
    auto&c=best[b++]; const Ent&x=ix.e[c.i]; Hit h; h.name=ix.name(x); h.path=ix.path(x); if(!dup.insert(low(h.path)).second)continue; if((ix.zone[x.parent]&Z_OUT)&&!dup.insert(L"out|"+std::to_wstring((int)kExt[x.ext].k)+L"|"+low(h.name)).second)continue; if(x.ext==lnk||x.ext==url){ h.name.resize(h.name.size()-4); if(x.ext==lnk&&appN.count(fold(h.name)))continue; } h.kind=kExt[x.ext].k; h.size=(long long)unpackSize(x.size); h.modified=x.mtime; h.score=c.s; via|=c.viaHint; out.push_back(h); }
  if(via||out.empty()||q.recent||q.shots)desc=q.desc; return true; }
static void searcher(){ for(;;){ wstring t; int mx,gen; bool re; { std::unique_lock<std::mutex> l(qMx); qCv.wait(l,[]{ return qNew||qAgain||usDirty; }); re=!qNew; if(!qNew&&!qAgain){ l.unlock(); saveUsed(); continue; } qNew=qAgain=false; t=qText; mx=qMax; gen=qGen; }
    vector<Hit> v; wstring d; bool ok=false; try{ ok=search(t,mx,gen,v,d); }catch(...){ v.clear(); d.clear(); ok=!re; } if(!ok)continue;
    { std::lock_guard<std::mutex> l(rMx); if(re&&t==rText&&d==rDesc&&v.size()==rHits.size()){ bool same=true; for(size_t i=0;same&&i<v.size();i++)same=v[i].path==rHits[i].path&&v[i].size==rHits[i].size&&v[i].modified==rHits[i].modified; if(same)continue; } rHits.swap(v); rText=t; rDesc=d; } popRedraw(); } }

void start(){ static bool on=false; if(on)return; on=true; std::thread([]{ try{ tables(); loadUsed(); PWSTR p=0; if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile,0,0,&p))&&p)profile=p; if(p)CoTaskMemFree(p); while(!profile.empty()&&profile.back()==L'\\')profile.pop_back(); std::thread(searcher).detach(); std::thread(appsThread).detach(); indexer(); }catch(...){} }).detach(); }
void query(const wstring& text,int max){ { std::lock_guard<std::mutex> l(qMx); qText=text; qMax=std::max(1,std::min(max,500)); qNew=true; qGen++; qTime=GetTickCount64(); } qCv.notify_one(); }
vector<Hit> results(wstring* forText){ std::lock_guard<std::mutex> l(rMx); if(forText)*forText=rText; return rHits; }
int fileCount(){ return count; } bool indexing(){ return firstRun; }
wstring understood(){ std::lock_guard<std::mutex> l(rMx); return rDesc; }
void opened(const Hit& h){ if(h.path.empty())return; tables(); { std::lock_guard<std::mutex> l(usMx); long long now=time(0); auto&u=used[low(h.path)]; u.path=h.path; u.name=h.name; u.kind=h.kind; u.n++; u.last=now; while(used.size()>500){ auto w=used.end(); float lo=1e9; for(auto i=used.begin();i!=used.end();++i){ float s=worth(i->second,now); if(s<lo){ lo=s; w=i; } } used.erase(w); } } { std::lock_guard<std::mutex> l(qMx); usDirty=true; } qCv.notify_one(); }
}
