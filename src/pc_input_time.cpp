// Laptop settings: the clock, the time zone, how dates look, and keyboard languages.
#include "pc.h"
#include "timekit.h"
#include <mutex>
namespace pc {
struct Zone{ wstring key,name; int bias=0; }; struct Keys{ HKL h; wstring name; };
struct Now{ wstring zone,zoneName,next,lang,country; int autoTime=-1,autoZone=-1; vector<Keys> keys; };
static std::mutex mu; static std::shared_ptr<const Now> snap; static std::shared_ptr<const vector<Zone>> zones; static bool zoneOpen=false; static wstring typed;
static wstring loc(LCTYPE t){ wchar_t b[128]=L""; GetLocaleInfoW(LOCALE_USER_DEFAULT,t,b,128); return b; }
static wstring date(const SYSTEMTIME& t,const wchar_t* f){ wchar_t b[128]=L""; GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,f,b,128,0); return b; }
static wstring keyName(HKL h){ unsigned hi=HIWORD((DWORD_PTR)h),lo=LOWORD((DWORD_PTR)h); wchar_t b[128]=L"",id[16]; wstring lang,lay; if(LCIDToLocaleName(lo,b,128,0)){ wchar_t n[128]=L""; GetLocaleInfoEx(b,LOCALE_SLOCALIZEDDISPLAYNAME,n,128); lang=n; } const wstring K=L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts\\";
  if((hi&0xF000)==0xF000){ HKEY k; if(!RegOpenKeyExW(HKEY_LOCAL_MACHINE,K.c_str(),0,KEY_READ,&k)){ for(DWORD i=0;;i++){ DWORD z=16; if(RegEnumKeyExW(k,i,id,&z,0,0,0,0))break; wstring v; if(regStr(HKEY_LOCAL_MACHINE,(K+id).c_str(),L"Layout Id",v)&&wcstoul(v.c_str(),0,16)==(hi&0xFFF)){ regStr(HKEY_LOCAL_MACHINE,(K+id).c_str(),L"Layout Text",lay); break; } } RegCloseKey(k); } }
  else { swprintf(id,16,L"%08X",hi); regStr(HKEY_LOCAL_MACHINE,(K+id).c_str(),L"Layout Text",lay); } return lang.empty()?lay:lay.empty()||lay==lang?lang:lang+L"  \u00b7  "+lay+L" keys"; }
static long long stamp(const SYSTEMTIME& t){ FILETIME f={}; SystemTimeToFileTime(&t,&f); return (long long)((ULONGLONG)f.dwHighDateTime<<32|f.dwLowDateTime); }
static bool changeDay(const SYSTEMTIME& r,int year,SYSTEMTIME& o){ if(!r.wMonth)return false; o=r; if(r.wYear)return true; o.wYear=(WORD)year; SYSTEMTIME a={(WORD)year,r.wMonth,0,1}; FILETIME f; if(!SystemTimeToFileTime(&a,&f)||!FileTimeToSystemTime(&f,&a))return false; int d=1+(r.wDayOfWeek-a.wDayOfWeek+7)%7+(r.wDay-1)*7; static const int len[]={31,28,31,30,31,30,31,31,30,31,30,31}; int m=len[r.wMonth-1]+(r.wMonth==2&&(year%4==0&&(year%100||year%400==0))); while(d>m)d-=7; o.wDay=(WORD)d; o.wDayOfWeek=r.wDayOfWeek; return true; } // "the last Sunday of March" as a date
static wstring nextChange(){ DYNAMIC_TIME_ZONE_INFORMATION z={}; GetDynamicTimeZoneInformation(&z); SYSTEMTIME l; GetLocalTime(&l); long long now=stamp(l),best=0; wstring s; if(z.DynamicDaylightTimeDisabled)return L"Off for this clock"; for(int y=l.wYear;y<=l.wYear+1&&!best;y++){ TIME_ZONE_INFORMATION t={}; if(!GetTimeZoneInformationForYear((USHORT)y,&z,&t))return L""; SYSTEMTIME a,b; bool A=changeDay(t.DaylightDate,y,a),B=changeDay(t.StandardDate,y,b); if(!A||!B||a.wMonth==b.wMonth)continue; for(int i=0;i<2;i++){ SYSTEMTIME& d=i?b:a; long long q=stamp(d); if(q>now&&(!best||q<best)){ best=q; int m=abs(t.DaylightBias-t.StandardBias); wstring by=m==60?L"1 hour":std::to_wstring(m)+L" minutes"; s=date(d,L"dddd d MMMM")+L", "+by+(i?L" back":L" forward"); } } } return best?s:L"The clock does not change here"; }
static wstring zoneText(const wstring& key){ HKEY k; wchar_t b[256]=L""; if(!RegOpenKeyExW(HKEY_LOCAL_MACHINE,(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Time Zones\\"+key).c_str(),0,KEY_READ,&k)){ if(RegLoadMUIStringW(k,L"MUI_Display",b,sizeof b,0,0,0)||!*b){ DWORD z=sizeof b-2; RegQueryValueExW(k,L"Display",0,0,(BYTE*)b,&z); } RegCloseKey(k); } wstring s=b; size_t p=s.find(L") "); if(s.size()>4&&s[0]==L'('&&p!=wstring::npos)s=s.substr(p+2); return s.empty()?key:s; }
#ifdef BARSMITH_DEMO
static wstring demoZone;
#endif
static void look(){ job("time",[]{ auto n=std::make_shared<Now>(); DYNAMIC_TIME_ZONE_INFORMATION z={}; GetDynamicTimeZoneInformation(&z); n->zone=z.TimeZoneKeyName;
#ifdef BARSMITH_DEMO
  if(!demoZone.empty())n->zone=demoZone;
#endif
  n->zoneName=zoneText(n->zone); n->next=nextChange(); wstring ty; if(regStr(HKEY_LOCAL_MACHINE,L"SYSTEM\\CurrentControlSet\\Services\\W32Time\\Parameters",L"Type",ty))n->autoTime=ty!=L"NoSync"; DWORD v=0; if(regNum(HKEY_LOCAL_MACHINE,L"SYSTEM\\CurrentControlSet\\Services\\tzautoupdate",L"Start",v))n->autoZone=v!=4; // 4 = switched off
  wchar_t b[128]=L""; if(LCIDToLocaleName(GetUserDefaultUILanguage(),b,128,0)){ wchar_t t[128]=L""; GetLocaleInfoEx(b,LOCALE_SLOCALIZEDDISPLAYNAME,t,128); n->lang=t; } GEOID g=GetUserGeoID(GEOCLASS_NATION); b[0]=0; if(g!=GEOID_NOT_AVAILABLE)GetGeoInfoW(g,GEO_FRIENDLYNAME,b,128,0); n->country=b;
  HKL h[24]; int c=GetKeyboardLayoutList(24,h); for(int i=0;i<c;i++)n->keys.push_back({h[i],keyName(h[i])});
#ifdef BARSMITH_DEMO
  n->autoTime=1; n->autoZone=0; if(n->keys.size()<2){ n->keys={{GetKeyboardLayout(0),L"English (United Kingdom)"},{(HKL)(INT_PTR)0x04130409,L"Dutch (Netherlands)  \u00b7  US keys"}}; } if(n->next.empty()||n->next[0]==L'T')n->next=L"Sunday 28 March, 1 hour forward"; if(n->country.empty())n->country=L"United Kingdom";
#endif
  std::lock_guard<std::mutex> l(mu); snap=n; }); }
static void loadZones(){ job("zones",[]{ typedef DWORD(WINAPI*F)(DWORD,PDYNAMIC_TIME_ZONE_INFORMATION); HMODULE m=LoadLibraryExW(L"advapi32.dll",0,LOAD_LIBRARY_SEARCH_SYSTEM32); F f=m?(F)(void*)GetProcAddress(m,"EnumDynamicTimeZoneInformation"):0; auto v=std::make_shared<vector<Zone>>(); if(f)for(DWORD i=0;i<1000;i++){ DYNAMIC_TIME_ZONE_INFORMATION z={}; DWORD r=f(i,&z); if(r==ERROR_NO_MORE_ITEMS)break; if(r)continue; v->push_back({z.TimeZoneKeyName,zoneText(z.TimeZoneKeyName),(int)z.Bias}); } std::stable_sort(v->begin(),v->end(),[](const Zone& a,const Zone& b){ return a.bias!=b.bias?a.bias>b.bias:lstrcmpiW(a.name.c_str(),b.name.c_str())<0; }); std::lock_guard<std::mutex> l(mu); zones=v; }); }
static void setZone(const wstring& key,const wstring& name){ job("setzone",[key,name]{ bool ok=false;
#ifdef BARSMITH_DEMO
  demoZone=key; ok=true;
#else
  typedef DWORD(WINAPI*F)(DWORD,PDYNAMIC_TIME_ZONE_INFORMATION); HMODULE m=LoadLibraryExW(L"advapi32.dll",0,LOAD_LIBRARY_SEARCH_SYSTEM32); F f=m?(F)(void*)GetProcAddress(m,"EnumDynamicTimeZoneInformation"):0; DYNAMIC_TIME_ZONE_INFORMATION z={}; bool found=false; if(f)for(DWORD i=0;i<1000&&!found;i++){ z={}; DWORD r=f(i,&z); if(r==ERROR_NO_MORE_ITEMS)break; found=!r&&key==z.TimeZoneKeyName; }
  HANDLE t; if(found&&OpenProcessToken(GetCurrentProcess(),TOKEN_ADJUST_PRIVILEGES|TOKEN_QUERY,&t)){ TOKEN_PRIVILEGES p={1}; p.Privileges[0].Attributes=SE_PRIVILEGE_ENABLED; if(LookupPrivilegeValueW(0,L"SeTimeZonePrivilege",&p.Privileges[0].Luid))AdjustTokenPrivileges(t,FALSE,&p,0,0,0); ok=SetDynamicTimeZoneInformation(&z); p.Privileges[0].Attributes=0; AdjustTokenPrivileges(t,FALSE,&p,0,0,0); CloseHandle(t); }
  if(ok){ DWORD_PTR r; SendMessageTimeoutW(HWND_BROADCAST,WM_TIMECHANGE,0,0,SMTO_ABORTIFHUNG,500,&r); }
#endif
  say(ok?L"The clock now follows "+name:L"Windows did not allow that. Your organisation may manage the clock"); look(); }); }
static void setLoc(std::initializer_list<std::pair<LCTYPE,wstring>> v){ bool ok=true; for(auto&p:v)ok=SetLocaleInfoW(LOCALE_USER_DEFAULT,p.first,p.second.c_str())&&ok; if(!ok)say(L"Windows did not accept that change"); job("intl",[]{ tellWindows(L"intl"); }); barInvalidate(); }
static wstring clockOf(const SYSTEMTIME& t){ wchar_t b[64]=L""; GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT,TIME_NOSECONDS,&t,0,b,64); return b; }
static wstring lower(wstring s){ if(!s.empty())CharLowerBuffW(&s[0],(DWORD)s.size()); return s; }
void timePOpen(){ look(); zoneOpen=false; typed=L""; }

// The list of places: type a city, or walk through all zones. Every line shows what time it is there.
static void zoneList(const wstring& cur){ RectF f=block(56); field("tzfind",RC(f.left+18,f.top+11,f.right-f.left-36,34),typed,L"Type a city or country"); struct Hit{ wstring name,more,key; }; vector<Hit> v; std::shared_ptr<const vector<Zone>> z; { std::lock_guard<std::mutex> l(mu); z=zones; }
  if(!typed.empty()){ for(auto c:cities::find(typed,7))v.push_back({c->name,c->country,c->key}); wstring q=lower(typed); if(z)for(auto&a:*z){ if(v.size()>11)break; if(lower(a.name).find(q)==wstring::npos&&lower(a.key).find(q)==wstring::npos)continue; bool have=false; for(auto&h:v)have|=h.key==a.key; if(!have)v.push_back({a.name,L"",a.key}); } } else if(z)for(auto&a:*z)v.push_back({a.name,L"",a.key});
  if(v.empty()){ note(z?L"No place found with that name. Try a bigger city nearby.":L"One moment\u2026"); return; } RECT c; GetClientRect(window(),&c); float H=c.bottom/(GetDpiForWindow(window())/96.f); RectF b=block(v.size()*40+12.f); for(size_t i=0;i<v.size();i++){ RectF r=RC(b.left+8,b.top+6+i*40,b.right-b.left-16,40); if(r.bottom<0||r.top>H)continue; bool on=v[i].key==cur; if(over(r))gfx::fill(r,11,k.hov); SYSTEMTIME t; bool ok=cities::now(v[i].key,t); if(ok)cities::dial(r.left+24,r.top+20,11,t); float nw=std::min(r.right-r.left-240,gfx::measure(v[i].name,13,on?650:500)+4); gfx::text(v[i].name,RC(r.left+46,r.top,nw,40),13,on?ac():k.tx,gfx::L,on?650:500); if(!v[i].more.empty())gfx::text(v[i].more,RC(r.left+52+nw,r.top,170,40),12,k.dim);
    if(ok){ gfx::text(clockOf(t),RC(r.right-86,r.top,74,40),13,k.tx,gfx::R,600); if(!v[i].more.empty()||!typed.empty())gfx::text(cities::apart(t),RC(r.right-236,r.top,146,40),11.5f,k.dim,gfx::R); } if(press(r)){ setZone(v[i].key,v[i].name); zoneOpen=false; typed=L""; } } }
void timeP(){
  if(every("time",20000))look(); std::shared_ptr<const Now> s; { std::lock_guard<std::mutex> l(mu); s=snap; } if(!s){ static auto e=std::make_shared<const Now>(); s=e; } SYSTEMTIME t; GetLocalTime(&t);
#ifdef BARSMITH_DEMO
  if(!demoZone.empty())cities::now(demoZone,t);
#endif
  if(!searching()){ const Col W=0xFFFFFFFF; Y+=6; RectF h=RC(X,Y,CW,148); bool day=t.wHour>=7&&t.wHour<19; gfx::gradient(h,22,day?0xFF1C7ED6:0xFF1B2A5C,day?0xFF0B9BB8:0xFF3B2A6E,true); gfx::circle(h.right-76,h.top+74,64,0x1CFFFFFF,true); cities::dial(h.right-76,h.top+74,50,t,0xFFFFFFFF,0xFF1B1D23,0x22000000,true);
    wstring big=clockOf(t); gfx::text(big,RC(X+24,Y+18,CW-190,62),50,W,gfx::L,700); gfx::text(date(t,L"dddd d MMMM yyyy"),RC(X+26,Y+82,CW-190,24),15,W,gfx::L,600); if(!s->zoneName.empty())gfx::text(s->zoneName,RC(X+26,Y+106,CW-190,20),12.5f,0xD0FFFFFF); Y+=156; }
  heading(L"Clock"); if(rowBtn(L"Time zone",s->zoneName.empty()?L"Not known":s->zoneName,zoneOpen?L"Close":L"Change",zoneOpen||searching()?PLAIN:MAIN)){ if(searching()){ go("time"); return; } zoneOpen=!zoneOpen; typed=L""; if(zoneOpen)loadZones(); } if(zoneOpen&&!searching())zoneList(s->zone);
  if(s->autoZone>0&&!searching())note(L"Windows also picks the zone by itself from where you are, so it may change your choice back.",warn());
  if(!s->next.empty())info(L"Next clock change",s->next); if(s->autoTime>=0)link(L"Set the time automatically",s->autoTime?L"On. Windows checks the time on the internet":L"Off. The clock may slowly drift",L"ms-settings:dateandtime"); else link(L"Set the time automatically",L"",L"ms-settings:dateandtime");
  if(rowBtn(L"Clock running early or late?",L"Checks the time on the internet now. Windows asks for permission first",L"Correct it"))job("sync",[]{
#ifdef BARSMITH_DEMO
    say(L"The clock is correct again");
#else
    wchar_t d[MAX_PATH]=L""; GetSystemDirectoryW(d,MAX_PATH); bool ok=runAdmin(wstring(d)+L"\\cmd.exe",L"/d /c \"net start w32time & w32tm /resync /force\"",true); say(ok?L"The clock is correct again":L"The time could not be checked");
#endif
  });
  heading(L"How it looks",L"In Windows and most apps."); int h24=loc(LOCALE_SSHORTTIME).find(L'H')!=wstring::npos?1:0; if(choice(L"Hours",h24,{L"2:30 PM",L"14:30"},L"Also for the clock on this bar")){ if(h24)setLoc({{LOCALE_SSHORTTIME,L"HH:mm"},{LOCALE_STIMEFORMAT,L"HH:mm:ss"}}); else { if(loc(LOCALE_S1159).empty())setLoc({{LOCALE_S1159,L"AM"},{LOCALE_S2359,L"PM"}}); setLoc({{LOCALE_SSHORTTIME,L"h:mm tt"},{LOCALE_STIMEFORMAT,L"h:mm:ss tt"}}); } cfg.clock24=h24; cfgSaveSoon(); }
  static const wchar_t* F[]={L"dd/MM/yyyy",L"dd-MM-yyyy",L"dd.MM.yyyy",L"d MMM yyyy",L"MM/dd/yyyy",L"yyyy-MM-dd"}; wstring now=loc(LOCALE_SSHORTDATE); vector<wstring> f(F,F+6),shown; int at=-1; for(int i=0;i<6;i++)if(now==F[i])at=i; if(at<0&&!now.empty()){ at=0; f.insert(f.begin(),now); } static const wchar_t* W[]={L"day first",L"day first",L"day first",L"month in words",L"month first",L"year first"}; for(size_t i=0;i<f.size();i++){ int w=(int)i-(f.size()>6); shown.push_back(date(t,f[i].c_str())+(w>=0?wstring(L"   ")+W[w]:L"")); } if(pick("datef",L"Date",at,shown))setLoc({{LOCALE_SSHORTDATE,f[at]}});
  static const int days[]={0,5,6}; wstring fd=loc(LOCALE_IFIRSTDAYOFWEEK); int d0=fd.empty()?0:_wtoi(fd.c_str()),di=d0==0?0:d0==5?1:d0==6?2:-1; if(choice(L"The week starts on",di,{L"Monday",L"Saturday",L"Sunday"}))setLoc({{LOCALE_IFIRSTDAYOFWEEK,std::to_wstring(days[di])}});
  int me=loc(LOCALE_IMEASURE)==L"1"?1:0; if(choice(L"Measures",me,{L"Metric",L"American"},L"Centimetres and kilos, or inches and pounds"))setLoc({{LOCALE_IMEASURE,me?L"1":L"0"}});
  if(!s->country.empty())link(L"Country or region",s->country,L"ms-settings:regionlanguage"); else link(L"Country or region",L"",L"ms-settings:regionlanguage");
  heading(L"Languages"); if(!s->lang.empty())link(L"Windows is shown in",s->lang,L"ms-settings:regionlanguage"); static HKL use=0; HKL cur=use?use:GetKeyboardLayout(GetWindowThreadProcessId(window(),0)); int n=0; for(auto&q:s->keys){ bool on=q.h==cur||(!use&&s->keys.size()==1); RectF r=row(q.name,s->keys.size()>1?(on?L"Keyboard in use now":L"Click to type with this one"):L"Your keyboard",60); if(r.left<-5000){ n++; continue; } if(on){ float x=r.right-30,y=(r.top+r.bottom)/2; gfx::circle(x,y,10,ac(),true); gfx::line(x-4,y,x-1,y+3.5f,onAc(),1.8f); gfx::line(x-1,y+3.5f,x+4.5f,y-3.5f,onAc(),1.8f); } else gfx::circle(r.right-30,(r.top+r.bottom)/2,9.5f,alpha(k.dim,over(r)?1:.55f),false,1.6f);
    if(!on&&press(r)){ use=q.h; HKL h=q.h; ActivateKeyboardLayout(h,KLF_SETFORPROCESS); PostMessageW(HWND_BROADCAST,WM_INPUTLANGCHANGEREQUEST,0,(LPARAM)h); say(L"Your keyboard is now "+q.name.substr(0,q.name.find(L"  "))); } n++; }
  { static HKL seen=0; HKL real=GetKeyboardLayout(GetWindowThreadProcessId(window(),0)); if(real!=seen){ seen=real; use=0; } } if(s->keys.size()>1&&!searching())note(L"Tip: hold the Windows key and press the space bar to switch keyboards from anywhere.");
  link(L"Add a language or keyboard",L"",L"ms-settings:regionlanguage"); link(L"Speech",L"The language Windows listens to",L"ms-settings:speech");
}
}
