#include "app.h"
#include <fstream>
#include <sstream>
Config cfg;
const vector<WidgetInfo> kWidgets={
 {"start",L"Start button",L"Opens the Windows Start menu"},
 {"search",L"Search",L"Opens Windows Search"},
 {"taskview",L"Task view",L"All open windows and desktops"},
 {"apps",L"Apps",L"Pinned and running apps"},
 {"media",L"Media controls",L"Previous, play/pause, next"},
 {"sysmon",L"System monitor",L"Processor and memory use"},
 {"tray",L"Hidden icons",L"Shows the Windows tray for Discord, Steam and so on"},
 {"network",L"Network",L"Wi-Fi strength; opens quick settings"},
 {"volume",L"Volume",L"Scroll to change, middle-click to mute"},
 {"battery",L"Battery",L"Charge level"},
 {"clock",L"Clock",L"Time and date; opens notifications"},
 {"settings",L"Settings button",L"Opens this window"},
 {"desktop",L"Show desktop",L"Thin strip that minimises everything"}};
const wchar_t* widgetName(const string& id){ for(auto&w:kWidgets) if(id==w.id) return w.name; return L""; }

wstring widen(const string& s){ int n=MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,0,0); wstring w(n?n-1:0,0); if(n>1)MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,&w[0],n); return w; }
string narrow(const wstring& w){ int n=WideCharToMultiByte(CP_UTF8,0,w.c_str(),-1,0,0,0,0); string s(n?n-1:0,0); if(n>1)WideCharToMultiByte(CP_UTF8,0,w.c_str(),-1,&s[0],n,0,0); return s; }
wstring dataDir(){ static wstring d; if(d.empty()){ wchar_t b[MAX_PATH]=L""; SHGetFolderPathW(0,CSIDL_APPDATA,0,0,b); d=wstring(b)+L"\\Barsmith"; CreateDirectoryW(d.c_str(),0);} return d; }
wstring cfgPath(){ return dataDir()+L"\\settings.txt"; }
int winBuild(){ static int b=0; if(!b){ typedef LONG(WINAPI*F)(OSVERSIONINFOW*); OSVERSIONINFOW v={sizeof v}; auto f=(F)(void*)GetProcAddress(GetModuleHandleW(L"ntdll"),"RtlGetVersion"); if(f)f(&v); b=v.dwBuildNumber?v.dwBuildNumber:1;} return b; }

static DWORD regDword(const wchar_t* k,const wchar_t* n,DWORD def){ DWORD v=def,s=4; if(RegGetValueW(HKEY_CURRENT_USER,k,n,RRF_RT_REG_DWORD,0,&v,&s))return def; return v; }
static Col sysAccent(){ DWORD v=regDword(L"Software\\Microsoft\\Windows\\DWM",L"AccentColor",0xFFFFC24C); return 0xFF000000|((v&0xFF)<<16)|(v&0xFF00)|((v>>16)&0xFF); }

const vector<const wchar_t*> kThemes={L"Windows dark",L"Windows light",L"Floating island",L"Compact dock",L"Clear",L"Classic grey",L"Espresso",L"Neon"};
void applyTheme(int i){
  Config& c=cfg;
  c.height=48;c.marginX=0;c.marginY=0;c.radius=0;c.fit=0;c.gradient=0;c.borderW=1;c.btnRadius=6;c.iconSize=24;c.btnWidth=44;c.gap=2;c.pad=8;c.indicator=1;c.labels=0;c.combine=1;c.font=L"Segoe UI";c.fontSize=12;c.bold=0;
  c.accent=sysAccent();
  auto dark=[&]{ c.bg=0xF51C1C1C;c.bg2=0xF5101010;c.border=0x22FFFFFF;c.fg=0xFFFFFFFF;c.idle=0xFF9A9A9A;c.hover=0x1CFFFFFF;c.active=0x26FFFFFF; };
  switch(i){
  default: dark(); break;
  case 1: c.bg=0xF5EEF1F5;c.bg2=0xF5DDE3EA;c.border=0x1F000000;c.fg=0xFF1B1B1B;c.idle=0xFF868686;c.hover=0x14000000;c.active=0xC8FFFFFF; break;
  case 2: dark(); c.marginX=12;c.marginY=8;c.radius=14;c.bg=0xF0181B22;c.border=0x30FFFFFF;c.btnRadius=9; break;
  case 3: dark(); c.fit=1;c.marginY=8;c.radius=18;c.height=60;c.iconSize=36;c.btnWidth=52;c.gap=4;c.pad=10;c.indicator=3;c.bg=0xE620242C;c.btnRadius=12; break;
  case 4: dark(); c.bg=0x00000000;c.border=0;c.borderW=0;c.hover=0x33FFFFFF;c.active=0x40FFFFFF; break;
  case 5: c.height=34;c.bg=0xFFD4D0C8;c.bg2=0xFFBDB8AE;c.gradient=1;c.border=0xFFFFFFFF;c.fg=0xFF111111;c.accent=0xFF0A246A;c.idle=0xFF7A766C;c.hover=0x40FFFFFF;c.active=0x90FFFFFF;c.btnRadius=0;c.iconSize=18;c.btnWidth=32;c.labels=1;c.combine=0;c.labelWidth=150;c.indicator=2;c.font=L"Tahoma";c.fontSize=11; break;
  case 6: c.bg=0xFF2B1D16;c.bg2=0xFF1C120D;c.gradient=1;c.border=0x33E8C9A0;c.fg=0xFFF6E9DA;c.accent=0xFFE0A15A;c.idle=0xFF8C7462;c.hover=0x1FF6E9DA;c.active=0x30E0A15A;c.btnRadius=8;c.indicator=3; break;
  case 7: c.bg=0xF20B0B1A;c.bg2=0xF21D0B2E;c.gradient=1;c.border=0xFFB14CFF;c.borderW=2;c.fg=0xFFE9F7FF;c.accent=0xFF26F0D9;c.idle=0xFFB14CFF;c.hover=0x3326F0D9;c.active=0x44B14CFF;c.btnRadius=4;c.indicator=2; break;
  }
}
void cfgDefaults(Config& c){
  c=Config(); 
  c.edge=0;c.labelWidth=150;c.previews=1;c.clock24=1;c.seconds=0;c.showDate=1;c.showDay=0;c.dateFormat=L"";
  c.startIcon=0;c.batteryText=0;c.volumeText=0;c.volumeStep=2;c.reserve=1;c.autohide=1;c.hideFullscreen=1;c.animate=1;c.autoUpdate=1;
  bool w11=winBuild()>=22000||winBuild()<100;
  vector<string> main={"start","search","taskview","apps"};
  if(w11) c.zone[Z_CENTER]=main; else c.zone[Z_LEFT]=main;
  c.zone[Z_RIGHT]={"tray","network","volume","battery","clock","desktop"};
  if(&c==&cfg) applyTheme(regDword(L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"SystemUsesLightTheme",0)?1:0);
}
struct Field{ const char* k; int Config::*i; Col Config::*c; wstring Config::*s; int lo,hi; };
#define I(n,lo,hi) {#n,&Config::n,0,0,lo,hi}
#define CC(n) {#n,0,&Config::n,0,0,0}
#define SS(n) {#n,0,0,&Config::n,0,0}
static const Field F[]={ I(edge,0,1),I(height,24,120),I(marginX,0,600),I(marginY,0,60),I(radius,0,60),I(fit,0,1),CC(bg),CC(bg2),I(gradient,0,1),CC(border),I(borderW,0,6),CC(fg),CC(accent),CC(idle),CC(hover),CC(active),
 I(btnRadius,0,40),I(iconSize,12,96),I(btnWidth,20,140),I(gap,0,30),I(pad,0,40),SS(font),I(fontSize,8,28),I(bold,0,1),I(labels,0,1),I(labelWidth,60,400),I(combine,0,1),I(indicator,0,3),I(previews,0,1),
 I(clock24,0,1),I(seconds,0,1),I(showDate,0,1),I(showDay,0,1),SS(dateFormat),I(startIcon,0,3),SS(startImage),SS(repo),I(autoUpdate,0,1),I(batteryText,0,1),I(volumeText,0,1),I(volumeStep,1,20),I(reserve,0,1),I(autohide,0,1),I(hideFullscreen,0,1),I(animate,0,1)};
static vector<string> split(const string& s,char d){ vector<string> v; string t; std::stringstream ss(s); while(std::getline(ss,t,d)) v.push_back(t); return v; }
static bool readAll(const wstring& p,string& out){ HANDLE h=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE)return false; char b[4096]; DWORD n; while(ReadFile(h,b,sizeof b,&n,0)&&n) out.append(b,n); CloseHandle(h); return true; }
bool cfgLoad(const wstring& path){
  string all; if(!readAll(path,all)||all.find("barsmith")==string::npos) return false;
  Config keep=cfg; bool gotZone=false; vector<Pin> pins; vector<string> z[3]; vector<string> seen;
  for(string ln:split(all,'\n')){
    if(!ln.empty()&&ln.back()=='\r')ln.pop_back();
    size_t e=ln.find('='); if(e==string::npos||ln[0]=='#')continue;
    string k=ln.substr(0,e),v=ln.substr(e+1);
    if(k=="pin"){ auto p=split(v,'|'); p.resize(4); if(!p[0].empty()) pins.push_back({widen(p[0]),widen(p[1]),widen(p[2]),widen(p[3])}); continue; }
    int zi=k=="left"?0:k=="centre"?1:k=="right"?2:-1;
    if(zi>=0){ gotZone=true; for(auto&w:split(v,',')) if(*widgetName(w)&&std::find(seen.begin(),seen.end(),w)==seen.end()){ z[zi].push_back(w); seen.push_back(w);} continue; }
    for(auto&f:F) if(k==f.k){ if(f.i) keep.*f.i=std::max(f.lo,std::min(f.hi,atoi(v.c_str()))); else if(f.c) keep.*f.c=(Col)strtoul(v.c_str()+(v[0]=='#'),0,16); else keep.*f.s=widen(v); }
  }
  if(gotZone) for(int i=0;i<3;i++) keep.zone[i]=z[i];
  keep.pins=pins; if(all.compare(0,22,"# barsmith settings v2"))keep.autohide=1; cfg=keep; return true;
}
void cfgSave(const wstring& path){
  string o="# barsmith settings v2 - you can edit this by hand; colours are #AARRGGBB (AA = opacity)\r\n"; char b[64];
  for(auto&f:F){ o+=f.k; o+="="; if(f.i)o+=std::to_string(cfg.*f.i); else if(f.c){ snprintf(b,64,"#%08X",cfg.*f.c); o+=b; } else o+=narrow(cfg.*f.s); o+="\r\n"; }
  const char* zn[]={"left","centre","right"};
  for(int i=0;i<3;i++){ o+=zn[i]; o+="="; for(size_t j=0;j<cfg.zone[i].size();j++){ if(j)o+=","; o+=cfg.zone[i][j]; } o+="\r\n"; }
  for(auto&p:cfg.pins) o+="pin="+narrow(p.launch)+"|"+narrow(p.aumid)+"|"+narrow(p.exe)+"|"+narrow(p.name)+"\r\n";
  wstring tmp=path+L".tmp"; HANDLE h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); if(h==INVALID_HANDLE_VALUE)return;
  DWORD n=0; bool ok=WriteFile(h,o.data(),o.size(),&n,0)&&n==o.size(); CloseHandle(h);
  if(ok) MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING);
}
void cfgSaveSoon(){ if(gBar) SetTimer(gBar,9,400,0); }
static const wchar_t* RUNK=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
bool startupGet(){ return RegGetValueW(HKEY_CURRENT_USER,RUNK,APP_NAME,RRF_RT_REG_SZ,0,0,0)==0; }
void startupSet(bool on){ if(!on){ RegDeleteKeyValueW(HKEY_CURRENT_USER,RUNK,APP_NAME); return; } wchar_t p[MAX_PATH]; GetModuleFileNameW(0,p,MAX_PATH); wstring v=L"\""+wstring(p)+L"\""; RegSetKeyValueW(HKEY_CURRENT_USER,RUNK,APP_NAME,REG_SZ,v.c_str(),(v.size()+1)*2); }
