// Saved layouts: the whole look and every widget's place, under a name. Pinned apps, accounts and shortcuts stay the same in all of them.
#include "tiles.h"
static DWORD listAt=0; // 0 = look again
static wstring dir(){ wstring d=dataDir()+L"\\layouts"; CreateDirectoryW(d.c_str(),0); return d; }
static wstring safe(wstring n){ for(auto&c:n)if(c<32||wcschr(L"\\/:*?\"<>|=",c))c=L' '; while(!n.empty()&&(n.back()==L' '||n.back()==L'.'))n.pop_back(); while(!n.empty()&&n[0]==L' ')n.erase(0,1); return n.substr(0,40); }
static wstring file(const wstring& n){ return dir()+L"\\"+safe(n)+L".txt"; }
static void write(const wstring& n){ string t=cfgText(false); wstring f=file(n),tmp=f+L".tmp"; HANDLE h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); if(h==INVALID_HANDLE_VALUE)return; DWORD w=0; bool ok=WriteFile(h,t.data(),t.size(),&w,0)&&w==t.size(); CloseHandle(h); if(ok)MoveFileExW(tmp.c_str(),f.c_str(),MOVEFILE_REPLACE_EXISTING); else DeleteFileW(tmp.c_str()); }
vector<wstring> profiles::list(){ static vector<wstring> v; DWORD n=GetTickCount(); if(listAt&&n-listAt<1500)return v; listAt=n|1; v.clear(); WIN32_FIND_DATAW f; HANDLE h=FindFirstFileW((dir()+L"\\*.txt").c_str(),&f); if(h!=INVALID_HANDLE_VALUE){ do{ wstring s=f.cFileName; if(s.size()>4)v.push_back(s.substr(0,s.size()-4)); }while(FindNextFileW(h,&f)); FindClose(h); } std::sort(v.begin(),v.end(),[](const wstring&a,const wstring&b){ return lstrcmpiW(a.c_str(),b.c_str())<0; }); return v; }
wstring profiles::current(){ return cfg.profile; }
void profiles::save(const wstring& n){ wstring s=safe(n); if(s.empty())return; cfg.profile=s; write(s); listAt=0; cfgSaveSoon(); }
void profiles::use(const wstring& n){ if(!cfg.profile.empty()&&cfg.profile!=n&&GetFileAttributesW(file(cfg.profile).c_str())!=INVALID_FILE_ATTRIBUTES)write(cfg.profile); else if(cfg.profile.empty()&&n!=L"Last used"){ write(L"Last used"); listAt=0; } // changes made since then belong to the layout that was open
  Config was=cfg; if(!cfgLoad(file(n)))return; cfgKeepMine(was); cfg.claudeStart=was.claudeStart; cfg.profile=n; barApply(); glass::changed(); cfgSaveSoon(); settingsInvalidate(); }
void profiles::drop(const wstring& n){ DeleteFileW(file(n).c_str()); listAt=0; if(cfg.profile==n)cfg.profile=L""; cfgSaveSoon(); }
