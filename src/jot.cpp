// Quick notes and to-dos: two plain text files beside the settings, saved the moment anything changes.
#include "extras.h"
namespace jot {
vector<Item> notes,todos; static unsigned next=1;
static wstring file(bool todo){ return dataDir()+(todo?L"\\todo.txt":L"\\notes.txt"); }
static string enc(const wstring& s){ string o; for(char c:narrow(s)){ if(c=='\\')o+="\\\\"; else if(c=='\n')o+="\\n"; else if(c!='\r')o+=c; } return o; }
static wstring dec(const string& s){ string o; for(size_t i=0;i<s.size();i++){ if(s[i]=='\\'&&i+1<s.size()){ i++; o+=s[i]=='n'?'\n':s[i]; } else o+=s[i]; } return widen(o); }
static void load(vector<Item>& v,bool todo){ v.clear(); HANDLE h=CreateFileW(file(todo).c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE)return; string t; char b[8192]; DWORD n; while(ReadFile(h,b,sizeof b,&n,0)&&n&&t.size()<8u<<20)t.append(b,n); CloseHandle(h); size_t p=0; while(p<t.size()){ size_t e=t.find('\n',p); if(e==string::npos)e=t.size(); string ln=t.substr(p,e-p); p=e+1; if(!ln.empty()&&ln.back()=='\r')ln.pop_back(); Item i; if(todo){ if(ln.size()<4)continue; i.done=ln[1]=='x'; ln=ln.substr(4); } if(ln.empty())continue; i.text=dec(ln); i.id=next++; v.push_back(i); } }
static void write(const vector<Item>& v,bool todo){ string o; for(auto&i:v)o+=(todo?(i.done?"[x] ":"[ ] "):"")+enc(i.text)+"\r\n"; wstring f=file(todo),t=f+L".tmp"; HANDLE h=CreateFileW(t.c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); if(h==INVALID_HANDLE_VALUE)return; DWORD n=0; bool ok=WriteFile(h,o.data(),o.size(),&n,0)&&n==o.size(); FlushFileBuffers(h); CloseHandle(h); if(ok)MoveFileExW(t.c_str(),f.c_str(),MOVEFILE_REPLACE_EXISTING); }
void start(){ load(notes,false); load(todos,true); } void save(){ write(notes,false); write(todos,true); barInvalidate(); }
int open(){ int n=0; for(auto&i:todos)n+=!i.done; return n; }
unsigned add(vector<Item>& v,const wstring& s){ size_t a=s.find_first_not_of(L" \n\t"),b=s.find_last_not_of(L" \n\t"); if(a==wstring::npos)return 0; Item i; i.id=next++; i.text=s.substr(a,b-a+1); v.insert(v.begin(),i); save(); return i.id; }
void drop(vector<Item>& v,unsigned id){ v.erase(std::remove_if(v.begin(),v.end(),[&](const Item&i){return i.id==id;}),v.end()); save(); }
}
