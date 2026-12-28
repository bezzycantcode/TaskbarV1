// Laptop settings: what apps may use, what Windows shows and shares, and whether the protection is on.
#include "pc.h"
#include <mutex>
#include <propsys.h>
#include <appmodel.h>
namespace pc {
#define CAM L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\"
struct Use{ int cap=0; wstring key,name,icon; bool store=false,allow=true; ULONGLONG at=0; bool now=false; }; // store = from the Microsoft Store: those have a switch of their own
struct Cap{ bool has=false,on=false,desk=false,deskOn=false,locked=false; };
static const wchar_t* const CK[]={L"webcam",L"microphone",L"location",L"userNotificationListener",L"contacts",L"appointments",L"phoneCallHistory",L"userAccountInformation",L"documentsLibrary",L"picturesLibrary",L"videosLibrary",L"broadFileSystemAccess",L"radios",L"appDiagnostics"}; static const int NC=14;
static const wchar_t* const CN[][2]={{L"Camera",L""},{L"Microphone",L""},{L"Location",L""},{L"Read my notifications",L""},{L"Contacts",L""},{L"Calendar",L""},{L"Call history",L""},{L"My name and picture",L""},{L"Documents folder",L""},{L"Pictures folder",L""},{L"Videos folder",L""},{L"All my files",L""},{L"Switch Bluetooth and Wi-Fi",L""},{L"See which other apps are open",L""}};
struct Snap{ Cap c[NC]; vector<Use> uses; int av=-1,fw=-1,uac=-1,disk=0; }; // 0 good, 1 not watched, 2 bad, 3 snoozed, -1 not known
static std::mutex mu; static std::shared_ptr<const Snap> snap; static bool more=false,allUses=false;
static ULONGLONG clock8(){ FILETIME f; GetSystemTimeAsFileTime(&f); return (ULONGLONG)f.dwHighDateTime<<32|f.dwLowDateTime; }
static ULONGLONG big(HKEY k,const wchar_t* n){ ULONGLONG v=0; DWORD z=8,t=0; return RegQueryValueExW(k,n,0,&t,(BYTE*)&v,&z)||t!=REG_QWORD?0:v; }
static wstring text(HKEY k,const wchar_t* n){ wchar_t b[64]=L""; DWORD z=sizeof b-2,t=0; return RegQueryValueExW(k,n,0,&t,(BYTE*)b,&z)||t!=REG_SZ?L"":b; }
static wstring exeTitle(const wstring& e){ static std::map<wstring,wstring> m; auto i=m.find(e); if(i!=m.end())return i->second; wstring o; DWORD z,n=GetFileVersionInfoSizeW(e.c_str(),&z); if(n){ vector<BYTE> b(n); struct LP{ WORD l,c; }*t; UINT l; wchar_t* s; if(GetFileVersionInfoW(e.c_str(),0,n,b.data())&&VerQueryValueW(b.data(),L"\\VarFileInfo\\Translation",(void**)&t,&l)&&l>=4){ wchar_t q[80]; swprintf(q,80,L"\\StringFileInfo\\%04x%04x\\FileDescription",t->l,t->c); if(VerQueryValueW(b.data(),q,(void**)&s,&l)&&l>1)o=s; } } while(!o.empty()&&iswspace(o.back()))o.pop_back(); if(o.empty()){ o=e.substr(e.rfind(L'\\')+1); size_t d=o.rfind(L'.'); if(d!=wstring::npos)o.resize(d); } return m[e]=o; } // only used by the one job
static bool package(const wstring& fam,wstring& name,wstring& app){ // false = that app is no longer there
  typedef LONG(WINAPI*F)(PCWSTR,UINT32,UINT32*,PWSTR*,UINT32*,WCHAR*,UINT32*); static F f=(F)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"FindPackagesByPackageFamily"); if(!f)return false; UINT32 n=0,z=0; LONG r=f(fam.c_str(),0x10,&n,0,&z,0,0); if(r!=ERROR_INSUFFICIENT_BUFFER||!n)return false; vector<PWSTR> v(n); wstring b(z+1,0); if(f(fam.c_str(),0x10,&n,v.data(),&z,&b[0],0)||!n)return false; wstring full=v[0];
  const wstring R=L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages\\"+full; wstring d; if(regStr(HKEY_CURRENT_USER,R.c_str(),L"DisplayName",d)){ wchar_t o[256]=L""; if(d[0]!=L'@')name=d; else if(SUCCEEDED(SHLoadIndirectString(d.c_str(),o,256,0)))name=o; } HKEY k; if(!RegOpenKeyExW(HKEY_CURRENT_USER,R.c_str(),0,KEY_READ,&k)){ wchar_t s[200]; DWORD q=200; if(!RegEnumKeyExW(k,0,s,&q,0,0,0,0))app=L"shell:AppsFolder\\"+fam+L"!"+s; RegCloseKey(k); }
  if(name.empty()||name.compare(0,3,L"ms-")==0){ wstring s=fam.substr(0,fam.find(L'_')); s=s.substr(s.rfind(L'.')+1); name=L""; for(size_t i=0;i<s.size();i++){ if(i&&iswupper(s[i])&&!iswupper(s[i-1]))name+=L' '; name+=s[i]; } } return true; }
#ifdef BARSMITH_DEMO
static Snap demo(){ Snap s; for(int i=0;i<NC;i++)s.c[i]={true,i!=4&&i!=6&&i!=13,i<3,i!=2,false}; ULONGLONG n=clock8(),m=600000000; s.uses={{1,L"a",L"Zoom",L"",false,true,n,true},{0,L"a",L"Zoom",L"",false,true,n,true},{0,L"b",L"Camera",L"",true,true,n-m*95,false},{1,L"c",L"WhatsApp",L"",true,true,n-m*60*5,false},{2,L"d",L"Weather",L"",true,true,n-m*60*7,false},{1,L"e",L"Google Chrome",L"",false,true,n-m*60*30,false},{0,L"f",L"Microsoft Teams",L"",true,false,n-m*60*24*3,false},{2,L"g",L"Maps",L"",true,false,n-m*60*24*9,false}}; s.av=s.fw=s.uac=0; s.disk=1; return s; }
static Snap& demoS(){ static Snap s=demo(); return s; }
#endif
static void look(){ job("privacy",[]{
#ifdef BARSMITH_DEMO
  auto n=std::make_shared<Snap>(demoS());
#else
  auto n=std::make_shared<Snap>(); ULONGLONG now=clock8(),boot=now-GetTickCount64()*10000; for(int c=0;c<NC;c++){ wstring p=wstring(CAM)+CK[c],v; Cap& z=n->c[c]; if(regStr(HKEY_CURRENT_USER,p.c_str(),L"Value",v)){ z.has=true; z.on=lstrcmpiW(v.c_str(),L"Deny")!=0; } if(regStr(HKEY_LOCAL_MACHINE,p.c_str(),L"Value",v)&&!lstrcmpiW(v.c_str(),L"Deny"))z.locked=true; if(regStr(HKEY_CURRENT_USER,(p+L"\\NonPackaged").c_str(),L"Value",v)){ z.desk=true; z.deskOn=lstrcmpiW(v.c_str(),L"Deny")!=0; } if(c>2)continue;
    for(int desk=0;desk<2;desk++){ HKEY k; if(RegOpenKeyExW(HKEY_CURRENT_USER,(p+(desk?L"\\NonPackaged":L"")).c_str(),0,KEY_READ,&k))continue; wchar_t s[512]; for(DWORD i=0;;i++){ DWORD q=512; if(RegEnumKeyExW(k,i,s,&q,0,0,0,0))break; HKEY a; if((!desk&&!lstrcmpiW(s,L"NonPackaged"))||RegOpenKeyExW(k,s,0,KEY_READ,&a))continue; Use u; u.cap=c; u.key=s; u.store=!desk; ULONGLONG b=big(a,L"LastUsedTimeStart"),e=big(a,L"LastUsedTimeStop"); wstring w=text(a,L"Value"); RegCloseKey(a); u.allow=lstrcmpiW(w.c_str(),L"Deny")!=0; u.now=b&&!e&&b>boot; /* a crash can leave the end open, but not from before the last start */ u.at=e?e:b; if(!u.at||(desk&&now-u.at>864000000000ULL*60&&!u.now))continue;
        if(desk){ u.icon=u.key; for(auto&x:u.icon)if(x==L'#')x=L'\\'; if(GetFileAttributesW(u.icon.c_str())==INVALID_FILE_ATTRIBUTES)continue; u.name=exeTitle(u.icon); } else if(!package(u.key,u.name,u.icon))continue; n->uses.push_back(u); } RegCloseKey(k); } }
  typedef HRESULT(WINAPI*W)(DWORD,int*); HMODULE m=LoadLibraryExW(L"wscapi.dll",0,LOAD_LIBRARY_SEARCH_SYSTEM32); if(W f=m?(W)(void*)GetProcAddress(m,"WscGetSecurityProviderHealth"):0){ int h; if(f(4,&h)==S_OK)n->av=h; if(f(1,&h)==S_OK)n->fw=h; if(f(0x20,&h)==S_OK)n->uac=h; } // S_FALSE = the service that knows is not running
  wchar_t d[MAX_PATH]=L""; GetWindowsDirectoryW(d,MAX_PATH); d[3]=0; IShellItem2* it=0; PROPERTYKEY pk; if(SUCCEEDED(PSGetPropertyKeyFromName(L"System.Volume.BitLockerProtection",&pk))&&SUCCEEDED(SHCreateItemFromParsingName(d,0,__uuidof(IShellItem2),(void**)&it))&&it){ int v=0; if(SUCCEEDED(it->GetInt32(pk,&v)))n->disk=v; it->Release(); }
#endif
  std::sort(n->uses.begin(),n->uses.end(),[](const Use& a,const Use& b){ return a.now!=b.now?a.now:a.at>b.at; }); std::lock_guard<std::mutex> l(mu); snap=n; }); }
// What was asked for is shown at once; look() then brings what Windows really has.
static void allow(int c,const wstring& sub,bool on){ { std::lock_guard<std::mutex> l(mu); if(snap){ auto n=std::make_shared<Snap>(*snap); if(sub.empty())n->c[c].on=on; else if(sub==L"NonPackaged")n->c[c].deskOn=on; else for(auto&u:n->uses)if(u.cap==c&&u.key==sub)u.allow=on; snap=n;
#ifdef BARSMITH_DEMO
  demoS()=*n;
#endif
  } }
#ifndef BARSMITH_DEMO
  wstring p=wstring(CAM)+CK[c]+(sub.empty()?L"":L"\\"+sub); if(!regSet(HKEY_CURRENT_USER,p.c_str(),L"Value",wstring(on?L"Allow":L"Deny")))say(L"Windows did not allow that change"); look();
#endif
}
static wstring ago(ULONGLONG at){ ULONGLONG n=clock8(),m=n>at?(n-at)/600000000:0; if(m<1)return L"just now"; if(m<60)return std::to_wstring(m)+(m==1?L" minute ago":L" minutes ago"); if(m<1440){ int h=(int)(m/60); return std::to_wstring(h)+(h==1?L" hour ago":L" hours ago"); } int d=(int)(m/1440); return d==1?L"yesterday":std::to_wstring(d)+L" days ago"; }

// ---- small switches in the user's own part of the registry ----
struct Reg{ const wchar_t *path,*name; DWORD on,off; }; struct Sw{ const wchar_t *t,*d; vector<Reg> r; bool def; };
#define CDM L"Software\\Microsoft\\Windows\\CurrentVersion\\ContentDeliveryManager"
#define ADV L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced"
static const vector<Sw>& quiet(){ static const vector<Sw> v={ // the first value of each says whether it is on
  {L"Adverts chosen for me",L"Apps use a personal number to follow what you like",{{L"Software\\Microsoft\\Windows\\CurrentVersion\\AdvertisingInfo",L"Enabled",1,0}},true},
  {L"Tips and offers as notifications",L"",{{CDM,L"SubscribedContent-338389Enabled",1,0}},true},
  {L"\u201cFinish setting up your PC\u201d reminders",L"The full-screen page after some updates",{{L"Software\\Microsoft\\Windows\\CurrentVersion\\UserProfileEngagement",L"ScoobeSystemSettingEnabled",1,0},{CDM,L"SubscribedContent-310093Enabled",1,0}},true},
  {L"Suggestions in the Start menu",L"Apps and websites you did not ask for",{{winBuild()>=22000?ADV:CDM,winBuild()>=22000?L"Start_IrisRecommendations":L"SubscribedContent-338388Enabled",1,0}},true},
  {L"Suggestions in the Windows settings app",L"",{{CDM,L"SubscribedContent-338393Enabled",1,0},{CDM,L"SubscribedContent-353694Enabled",1,0},{CDM,L"SubscribedContent-353696Enabled",1,0}},true},
  {L"Facts and tips on the lock screen",L"",{{CDM,L"SubscribedContent-338387Enabled",1,0},{CDM,L"RotatingLockScreenOverlayEnabled",1,0}},true},
  {L"Daily pictures in the search box",L"",{{L"Software\\Microsoft\\Windows\\CurrentVersion\\SearchSettings",L"IsDynamicSearchBoxEnabled",1,0}},true},
  {L"Tips based on how I use this laptop",L"",{{L"Software\\Microsoft\\Windows\\CurrentVersion\\Privacy",L"TailoredExperiencesWithDiagnosticDataEnabled",1,0}},true},
  {L"Tell websites which languages I speak",L"",{{L"Control Panel\\International\\User Profile",L"HttpAcceptLanguageOptOut",0,1}},true},
  {L"Remember which apps I open most",L"For the list in the Start menu",{{ADV,L"Start_TrackProgs",1,0}},true}}; return v; }
static bool isOn(const Sw& s){ DWORD v; return regNum(HKEY_CURRENT_USER,s.r[0].path,s.r[0].name,v)?v==s.r[0].on:s.def; }
static bool put(const Sw& s,bool on){ bool ok=true; for(auto&r:s.r)ok=regSet(HKEY_CURRENT_USER,r.path,r.name,on?r.on:r.off)&&ok; return ok; }
static wstring mySid(){ HANDLE t; wstring s; if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&t))return s; BYTE b[256]; DWORD z; typedef BOOL(WINAPI*F)(PSID,LPWSTR*); F f=(F)(void*)GetProcAddress(GetModuleHandleW(L"advapi32.dll"),"ConvertSidToStringSidW"); LPWSTR q=0; if(f&&GetTokenInformation(t,TokenUser,b,sizeof b,&z)&&f(((TOKEN_USER*)b)->User.Sid,&q)){ s=q; LocalFree(q); } CloseHandle(t); return s; }
static const wchar_t* POL=L"Software\\Policies\\Microsoft\\Windows\\Explorer";
static void webSearch(bool on){ job("web",[on]{ bool ok=regSet(HKEY_CURRENT_USER,POL,L"DisableSearchBoxSuggestions",(DWORD)!on);
#ifndef BARSMITH_DEMO
  if(!ok){ wchar_t d[MAX_PATH]=L""; GetSystemDirectoryW(d,MAX_PATH); wstring sid=mySid(); ok=!sid.empty()&&runAdmin(wstring(d)+L"\\reg.exe",L"add \"HKU\\"+sid+L"\\"+POL+L"\" /v DisableSearchBoxSuggestions /t REG_DWORD /d "+(on?L"0":L"1")+L" /f",true); } // this place needs permission, even for your own account
#endif
  say(ok?L"Done. It works after you sign in again":L"Nothing was changed"); }); }

void privacyPOpen(){ allUses=false; look(); }
static void knob(RectF r,float p){ gfx::fill(r,12,mix(k.lite?0xFFC9CCD3:0xFF4A4D55,ac(),p)); gfx::circle(r.left+12+p*20,r.top+12,9.4f,0xFFFFFFFF,true); }
static void shield(float x,float y,float z,Col c,int mark){ float q=z/24; auto P=[&](float a,float b){ return D2D1_POINT_2F{x+(a-12)*q,y+(b-12)*q}; }; gfx::poly({P(12,1.8f),P(20.5f,5),P(20.5f,11.5f),P(18.2f,17.4f),P(12,22.4f),P(5.8f,17.4f),P(3.5f,11.5f),P(3.5f,5)},c,true); const Col W=0xFFFFFFFF; auto L=[&](float a,float b,float d,float e){ auto m=P(a,b),n=P(d,e); gfx::line(m.x,m.y,n.x,n.y,W,2.3f*q); }; if(mark==0){ L(8,12,11,15); L(11,15,16.2f,9); } else if(mark==1){ L(12,7,12,13); auto d=P(12,16.4f); gfx::circle(d.x,d.y,1.4f*q,W,true); } else { L(9,9,15,15); L(15,9,9,15); } }
static void protection(const Snap& s){ // one clear answer, then the parts it is made of
  int av=s.av,fw=s.fw; if(av<0&&fw<0){ if(rowBtn(L"Protection",L"Windows did not say whether the virus protection and firewall are on",L"Open Windows Security"))openUri(L"windowsdefender:"); return; } bool red=av==2||fw==2,amber=!red&&(av!=0||fw!=0||s.uac>0); Col c=red?bad():amber?warn():good(); int mk=red?2:amber?1:0; wstring t=av==2&&fw==2?L"Your laptop is not protected":av==2?L"Virus protection needs attention":fw==2?L"The firewall is off":amber?L"Protection could be better":L"Your laptop is protected";
  wstring d=red?L"Open Windows Security to see what to do":amber?(av<0||fw<0?L"Windows could not check everything":s.uac>0&&av==0&&fw==0?L"Apps can make big changes without asking you":L"Part of it is snoozed or not being watched"):L"Virus protection and firewall are on"; if(searching()){ if(rowBtn(L"Virus protection and firewall",t,L"Open"))openUri(L"windowsdefender:"); return; }
  Y+=6; RectF r=RC(X,Y,CW,142); Col soft=mix(k.card,c,k.lite?.13f:.20f); gfx::fill(r,20,soft); gfx::stroke(r,20,alpha(c,.35f),1); shield(r.left+52,r.top+50,54,c,mk); gfx::text(t,RC(r.left+98,r.top+23,CW-280,28),19,k.tx,gfx::L,700); gfx::text(d,RC(r.left+98,r.top+51,CW-280,20),13,k.dim); float bw=172; if(button(RC(r.right-bw-18,r.top+34,bw,32),L"Open Windows Security",red||amber?MAIN:PLAIN))openUri(L"windowsdefender:");
  struct{ const wchar_t* n; int v; } q[]={{L"Virus protection",av},{L"Firewall",fw},{L"Asks before big changes",s.uac}}; float x=r.left+20,y=r.top+96; for(auto&a:q){ if(a.v<0)continue; Col z=a.v==0?good():a.v==2?bad():warn(); wstring n=wstring(a.n)+(a.v==0?L"":a.v==2?L": off or out of date":a.v==3?L": snoozed":L": not watched"); float w=gfx::measure(n,12.5f,550)+38; if(x+w>r.right-12)break; gfx::fill(RC(x,y,w,28),14,alpha(k.card,k.lite?.85f:.6f)); gfx::circle(x+15,y+14,4.5f,z,true); gfx::text(n,RC(x+26,y,w-28,28),12.5f,k.tx,gfx::L,550); x+=w+8; } Y+=150; }
static void capRow(const Snap& s,int c){ const Cap& z=s.c[c]; if(!z.has)return; static const wchar_t* none[]={L"No app used it lately",L"No app used it lately",L"No app used it lately"}; wstring d; if(z.locked)d=L"Switched off for everyone on this laptop"; else if(!z.on&&c<3)d=L"Off for every app"; else if(c<3){ d=none[c]; for(auto&u:s.uses)if(u.cap==c){ d=u.now?u.name+L" is using it now":L"Last used by "+u.name+L", "+ago(u.at); break; } } if(toggle(CN[c][0],z.on&&!z.locked,d,!z.locked))allow(c,L"",!z.on); }
void privacyP(){ if(!searching()&&every("privacy",4000))look(); std::shared_ptr<const Snap> s; { std::lock_guard<std::mutex> l(mu); s=snap; } if(!s){ if(!searching())note(L"One moment\u2026"); return; }
  protection(*s);
  heading(L"What apps may use",L"Off means off for every app that asks Windows. The switches work at once."); for(int i=0;i<3;i++)capRow(*s,i); for(int i=0;i<3;i++)if(s->c[i].desk&&s->c[i].on&&!s->c[i].locked){ static const wchar_t* n[]={L"Camera for ordinary programs",L"Microphone for ordinary programs",L"Location for ordinary programs"}; if((i==0||more||searching())&&i<3&&(more||searching()))if(toggle(n[i],s->c[i].deskOn,L"Everything that does not come from the Microsoft Store"))allow(i,L"NonPackaged",!s->c[i].deskOn); }
  if(more||searching())for(int i=3;i<NC;i++)capRow(*s,i); if(!searching()&&rowBtn(more?L"Fewer permissions":L"More permissions",more?L"":L"Contacts, calendar, files, ordinary programs and more",more?L"Show less":L"Show all"))more=!more;
  if(!s->uses.empty()&&!searching()){ heading(L"Who used them",L"Camera, microphone and location, newest first. Programs without a switch follow the main one above."); int n=0,mx=allUses?60:6; for(auto&u:s->uses){ if(n++>=mx)break; RectF r=block(56); float cy=(r.top+r.bottom)/2; PixP ic=u.icon.empty()?0:pathIcon(u.icon,u.name,(int)ceilf(28*gfx::scale())); if(ic)gfx::image(ic,RC(r.left+18,cy-14,28,28)); else { static const Col cs[]={0xFF0A84FF,0xFF30B14A,0xFFFF9500,0xFFBF5AF2,0xFFFF375F,0xFF00A5B8}; gfx::fill(RC(r.left+18,cy-14,28,28),8,cs[(u.name.empty()?0:u.name[0])%6]); gfx::text(u.name.substr(0,1),RC(r.left+18,cy-14,28,28),14,0xFFFFFFFF,gfx::C,700); }
      gfx::text(u.name,RC(r.left+60,r.top+9,CW*.5f,20),13.5f,k.tx,gfx::L,500); wstring w=wstring(CN[u.cap][0])+L"  \u00b7  "; float x=r.left+60; gfx::text(w,RC(x,r.top+29,200,18),12,k.dim); x+=gfx::measure(w,12)+2; if(u.now){ gfx::circle(x+6,r.top+38,3.6f,good(),true); gfx::text(L"In use now",RC(x+15,r.top+29,120,18),12,good(),gfx::L,650); } else gfx::text(ago(u.at),RC(x,r.top+29,160,18),12,k.dim);
      if(u.store){ RectF q=RC(r.right-62,cy-12,44,24); float p=ani("use"+std::to_string(u.cap)+narrow(u.key),u.allow?1:0); knob(q,p); if(press(RC(r.right-80,r.top,80,56)))allow(u.cap,u.key,!u.allow); } } if((int)s->uses.size()>6&&rowBtn(allUses?L"Only the newest":L"Everything that used them",L"",allUses?L"Show less":L"Show all"))allUses=!allUses; }
  heading(L"A quieter Windows",L"Adverts, tips and things Windows keeps track of."); auto& q=quiet(); int on=0; for(auto&x:q)on+=isOn(x); if(rowBtn(on?std::to_wstring(on)+L" of these "+(on==1?L"is":L"are")+L" on":L"All quiet",on?L"Switch them all off in one go":L"Everything below is off",L"Turn all off",on?MAIN:PLAIN,on>0)){ bool ok=true; for(auto&x:q)if(isOn(x))ok=put(x,false)&&ok; say(ok?L"All quiet now":L"Some of them could not be changed"); }
  for(auto&x:q){ bool o=isOn(x); if(toggle(x.t,o,x.d)){ if(!put(x,!o))say(L"Windows did not allow that change"); } }
  DWORD w=0; regNum(HKEY_CURRENT_USER,POL,L"DisableSearchBoxSuggestions",w); static ULONGLONG at=0; static bool want=false; bool web=at&&GetTickCount64()-at<900?want:!w; if(toggle(L"Web results when I search in Windows",web,L"Off keeps the search to your own apps and files. Windows may ask for permission")){ want=!web; at=GetTickCount64(); webSearch(want); }
  heading(L"More"); int e=s->disk; link(L"Encryption",e==1?L"On. Nobody can read your files without signing in":e==2?L"Off. Someone who takes the disk out could read your files":e==3?L"Being switched on now":e==5?L"Paused for the moment":L"Keeps your files unreadable if the laptop is stolen",L"ms-settings:deviceencryption"); link(L"What Windows sends to Microsoft",L"Reports about errors and use",L"ms-settings:privacy-feedback"); link(L"Search history",L"What the Windows search remembers",L"ms-settings:search-permissions"); link(L"Every other permission",L"",L"ms-settings:privacy"); }
}
