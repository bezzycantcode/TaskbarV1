#include "app.h"
#include <fstream>
#include <sstream>
Config cfg;
vector<WidgetInfo> kWidgets={
 {"start",L"Start button",L"Your apps, files and power options"},
 {"apps",L"Apps",L"Pinned and running apps"},
 {"search",L"Search",L"Finds any app or file as you type"},
 {"nowplaying",L"Spotify and music",L"Cover, title and controls for what is playing"},
 {"weather",L"Weather",L"Now, the next hours and the days ahead"},
 {"notifications",L"Notifications",L"Recent alerts from your apps"},
 {"todo",L"To-do list",L"Quick jobs to tick off, with a count on the bar"},
 {"notes",L"Quick notes",L"Jot something down without opening anything"},
 {"screentime",L"Screen time",L"Where your time goes, by app and website"},
 {"shelf",L"Shelf",L"Recent copies and screenshots, kept for a while"},
 {"brightness",L"Brightness",L"Scroll to change your screen brightness"},
 {"claude",L"Claude limit",L"Session countdown and a link to your usage"},
 {"network",L"Wi-Fi",L"Signal strength and nearby networks"},
 {"volume",L"Volume",L"Scroll to change, middle-click to mute"},
 {"battery",L"Batteries",L"Your laptop and connected devices"},
 {"clock",L"Clock and date",L"Click the time for a clock, the date for the day and date"},
 {"tray",L"Hidden icons",L"Discord, Steam and other background apps"},
 {"sysmon",L"System monitor",L"Processor and memory use"},
 {"media",L"Simple media buttons",L"Previous, play/pause, next"},
 {"taskview",L"Task view",L"All open windows and desktops"},
 {"laptop",L"Laptop settings",L"Opens the Windows settings (grey gear)"},
 {"settings",L"Barsmith settings",L"A shortcut to this window (blue gear)"},
 {"desktop",L"Show desktop",L"Minimises everything"}};
const wchar_t* widgetName(const string& id){ for(auto&w:kWidgets) if(id==w.id) return w.name; return L""; }

wstring widen(const string& s){ int n=MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,0,0); wstring w(n?n-1:0,0); if(n>1)MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,&w[0],n); return w; }
string narrow(const wstring& w){ int n=WideCharToMultiByte(CP_UTF8,0,w.c_str(),-1,0,0,0,0); string s(n?n-1:0,0); if(n>1)WideCharToMultiByte(CP_UTF8,0,w.c_str(),-1,&s[0],n,0,0); return s; }
wstring dataDir(){ static wstring d; if(d.empty()){ wchar_t b[MAX_PATH]=L""; SHGetFolderPathW(0,CSIDL_APPDATA,0,0,b); d=wstring(b)+L"\\Barsmith"; CreateDirectoryW(d.c_str(),0);} return d; }
wstring cfgPath(){ return dataDir()+L"\\settings.txt"; }
int winBuild(){ static int b=0; if(!b){ typedef LONG(WINAPI*F)(OSVERSIONINFOW*); OSVERSIONINFOW v={sizeof v}; auto f=(F)(void*)GetProcAddress(GetModuleHandleW(L"ntdll"),"RtlGetVersion"); if(f)f(&v); b=v.dwBuildNumber?v.dwBuildNumber:1;} return b; }

static DWORD regDword(const wchar_t* k,const wchar_t* n,DWORD def){ DWORD v=def,s=4; if(RegGetValueW(HKEY_CURRENT_USER,k,n,RRF_RT_REG_DWORD,0,&v,&s))return def; return v; }
static Col sysAccent(){ DWORD v=regDword(L"Software\\Microsoft\\Windows\\DWM",L"AccentColor",0xFFFFC24C); return 0xFF000000|((v&0xFF)<<16)|(v&0xFF00)|((v>>16)&0xFF); }

const vector<const wchar_t*> kThemes={L"Midnight",L"Daylight",L"Smoke glass",L"Dock",L"Invisible",L"Slate",L"Espresso",L"Neon",L"Raindrop",L"Crystal",L"Morning frost",L"Ink",L"Porcelain",L"Deep sea",L"Golden hour",L"Fern"};
void applyTheme(int i){
  Config& c=cfg;
  c.height=52;c.marginX=12;c.marginY=8;c.radius=16;c.fit=0;c.gradient=0;c.borderW=1;c.btnRadius=11;c.iconSize=26;c.btnWidth=46;c.gap=3;c.pad=8;c.indicator=1;c.labels=0;c.combine=1;c.font=L"Segoe UI";c.fontSize=12;c.bold=0;c.panelMatch=1;c.panelRadius=16;c.panelOpacity=96;c.panelBorder=1;c.markerW=16;c.markerH=3;c.hoverZoom=8;c.panelBg=0xFF15171C;c.panelFg=0xFFF4F6FA;
  c.glass=0;c.glassBlur=30;c.glassBend=50;c.glassShine=50;c.glassPanels=1;c.tiles=1;c.tileBg=0x17FFFFFF;c.tileLine=0x1FFFFFFF;c.tileRadius=13;c.tileGap=3;c.appLook=0;
  c.accent=sysAccent();
  auto dock=[&](int h){ c.fit=1;c.height=h;c.radius=h*2/5;c.iconSize=h*3/5;c.btnWidth=h*4/5;c.btnRadius=15;c.gap=4;c.pad=8;c.indicator=3;c.hoverZoom=12;c.tileRadius=h/4+2;c.tileGap=4;c.borderW=0;c.panelRadius=22; };
  auto see=[&](int kind,int blur,int bend,int shine){ c.glass=kind;c.glassBlur=blur;c.glassBend=bend;c.glassShine=shine;c.panelOpacity=62;c.panelBorder=0; };
  auto light=[&]{ c.bg=0xF0F6F7FA;c.bg2=0xF0E3E7EE;c.border=0x1C000000;c.fg=0xFF1A1C20;c.idle=0xFF8A8F98;c.hover=0x12000000;c.active=0x1E000000;c.tileBg=0x0D000000;c.tileLine=0x14000000; };
  auto dark=[&]{ c.bg=0xEB15171C;c.bg2=0xEB0C0D10;c.border=0x24FFFFFF;c.fg=0xFFF4F6FA;c.idle=0xFF8B919C;c.hover=0x1CFFFFFF;c.active=0x26FFFFFF; };
  switch(i){
  default: dark(); break;
  case 1: light(); break;
  case 2: dark(); c.bg=0xA6181B22;c.border=0x38FFFFFF;c.radius=22;c.btnRadius=14;c.panelOpacity=88;c.panelRadius=20; break;
  case 3: dark(); c.fit=1;c.height=64;c.radius=22;c.iconSize=38;c.btnWidth=54;c.gap=4;c.pad=10;c.indicator=3;c.btnRadius=15;c.hoverZoom=15; break;
  case 4: dark(); c.bg=0x00101216;c.border=0;c.borderW=0;c.hover=0x33FFFFFF;c.active=0x40FFFFFF; break;
  case 5: c.bg=0xF52E343D;c.bg2=0xF5222730;c.gradient=1;c.border=0x30FFFFFF;c.fg=0xFFE8ECF2;c.accent=0xFF7FB0FF;c.idle=0xFF7C8593;c.hover=0x1FFFFFFF;c.active=0x2EFFFFFF;c.labels=1;c.combine=0; break;
  case 6: c.bg=0xF52B1D16;c.bg2=0xF51C120D;c.gradient=1;c.border=0x33E8C9A0;c.fg=0xFFF6E9DA;c.accent=0xFFE0A15A;c.idle=0xFF8C7462;c.hover=0x1FF6E9DA;c.active=0x30E0A15A;c.indicator=3; break;
  case 7: c.bg=0xEB0B0B1A;c.bg2=0xEB1D0B2E;c.gradient=1;c.border=0xB3B14CFF;c.fg=0xFFE9F7FF;c.accent=0xFF26F0D9;c.idle=0xFFB14CFF;c.hover=0x3326F0D9;c.active=0x44B14CFF; break;
  case 8: dark(); dock(64); see(3,12,65,65); c.bg=0x47101218;c.bg2=0x470C0D10;c.idle=0xB3FFFFFF;c.tiles=2;c.tileBg=0x33080A10;c.tileLine=0x24FFFFFF; break;
  case 9: dark(); dock(60); see(2,0,0,60); c.bg=0x1A101218;c.bg2=0x1A0C0D10;c.idle=0xB3FFFFFF;c.radius=30;c.btnRadius=22;c.tiles=0;c.panelOpacity=50; break;
  case 10: light(); c.accent=0xFF1F74E8; see(1,60,0,60); c.height=56;c.radius=20;c.btnRadius=13;c.borderW=0;c.bg=0x8CFFFFFF;c.bg2=0x8CF1F4FA;c.idle=0xFF7C828C;c.tileBg=0x73FFFFFF;c.panelOpacity=80;c.panelRadius=20; break;
  case 11: dark(); dock(60); c.bg=0xFF000000;c.bg2=0xFF000000;c.border=0x1FFFFFFF;c.borderW=1;c.tileBg=0xFF1A1B1E;c.tileLine=0xFF26282C;c.tiles=2;c.panelOpacity=100; break;
  case 12: light(); c.accent=0xFF1F74E8; c.height=56;c.marginX=c.marginY=c.radius=c.borderW=0;c.bg=0xFFFFFFFF;c.bg2=0xFFF4F5F7;c.tiles=2;c.tileBg=0xFFF6F7F9;c.tileLine=0xFFE4E7EC;c.panelOpacity=100;c.btnRadius=12; break;
  case 13: dark(); dock(62); see(3,30,55,70); c.gradient=1;c.bg=0x99050B2A;c.bg2=0x8C1140A8;c.fg=0xFFEAF2FF;c.accent=0xFF4FA8FF;c.idle=0xFF7FA6E8;c.hover=0x264FA8FF;c.active=0x3D4FA8FF;c.tileBg=0x26061238;c.tileLine=0x2E7DB4FF;c.tiles=2; break;
  case 14: dark(); see(3,35,50,60); c.height=58;c.radius=24;c.btnRadius=14;c.borderW=0;c.gradient=1;c.bg=0xB35E1840;c.bg2=0xA8C24E1C;c.fg=0xFFFFF3E8;c.accent=0xFFFFB65C;c.idle=0xFFE0A48C;c.hover=0x24FFE2C4;c.active=0x38FFB65C;c.tileBg=0x1FFFE2C4;c.panelRadius=20;c.indicator=2; break;
  case 15: dark(); see(1,55,0,50); c.height=56;c.radius=18;c.btnRadius=12;c.borderW=0;c.bg=0xA30B3322;c.bg2=0xA8072418;c.fg=0xFFEAF7EF;c.accent=0xFF6BE39B;c.idle=0xFF7DAA91;c.hover=0x246BE39B;c.active=0x386BE39B;c.tileBg=0x1FBFF5D3;c.panelRadius=18; break;
  }
}
void cfgDefaults(Config& c){
  c=Config();
  c.focusLen=25;c.focusBreak=5;c.focusRounds=4;c.glass=0;c.glassBlur=30;c.glassBend=50;c.glassShine=50;c.glassPanels=1;c.tiles=1;c.tileBg=0x17FFFFFF;c.tileLine=0x1FFFFFFF;c.tileRadius=13;c.tileGap=3;c.appLook=0;
  c.spCover=c.spGlass=0;c.spText=c.spKeys=c.spInside=1;c.spVolume=60;c.spKeyPlay=c.spKeyNext=c.spKeyPrev=c.spKeyUp=c.spKeyDown=0; c.edge=0;c.labelWidth=150;c.previews=1;c.clock24=1;c.seconds=0;c.showDate=1;c.showDay=0;c.dateFormat=L"";
  c.startIcon=0;c.batteryText=0;c.volumeText=0;c.volumeStep=2;c.reserve=1;c.autohide=1;c.hideFullscreen=1;c.animate=1;c.autoUpdate=1;c.allScreens=1;c.level=7;
  c.panelMatch=1;c.panelBg=0xFF15171C;c.panelFg=0xFFF4F6FA;c.panelOpacity=96;c.panelRadius=16;c.panelBorder=1;c.glyph=100;c.hoverZoom=8;c.hideDelay=350;c.animSpeed=100;c.markerW=16;c.markerH=3;c.tooltips=1;c.stack=1;c.ownStart=1;c.winKey=1;c.clockStyle=0;c.shelf=1;c.screentime=1;c.fahrenheit=0;
  c.groups.resize(3); c.groups[Z_LEFT].ids={"weather","nowplaying"}; c.groups[Z_CENTER].ids={"start","apps"}; c.groups[Z_RIGHT].ids={"todo","notes","tray","notifications","network","volume","battery","clock"};
  applyTheme(regDword(L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"SystemUsesLightTheme",0)?1:0);
}
// ---- where things sit ----
int cfgWhere(const string& id){ for(size_t g=0;g<cfg.groups.size();g++) for(auto&i:cfg.groups[g].ids) if(i==id)return g; return -1; }
void cfgRemove(const string& id){ for(auto&g:cfg.groups) g.ids.erase(std::remove(g.ids.begin(),g.ids.end(),id),g.ids.end()); for(size_t i=3;i<cfg.groups.size();) if(cfg.groups[i].ids.empty())cfg.groups.erase(cfg.groups.begin()+i); else i++; }
void cfgPlace(const string& id,int g,int at){ cfgRemove(id); if(g>=(int)cfg.groups.size())g=Z_RIGHT; auto&v=cfg.groups[g].ids; v.insert(at<0||at>(int)v.size()?v.end():v.begin()+at,id); }
const Custom* customOf(const string& id){ for(auto&c:cfg.customs) if(c.id==id)return &c; return 0; }
ItemStyle styleOf(const string& id){ auto i=cfg.items.find(id); return i==cfg.items.end()?ItemStyle():i->second; }
wstring givenName(const string& id){ auto i=cfg.names.find(id); return i==cfg.names.end()?L"":i->second; }
void giveName(const string& id,wstring n){ while(!n.empty()&&iswspace(n.back()))n.pop_back(); while(!n.empty()&&iswspace(n[0]))n.erase(0,1); if(n.empty()||n==itemName(id,false))cfg.names.erase(id); else cfg.names[id]=n; cfgSaveSoon(); barInvalidate(); settingsInvalidate(); }
bool canName(const string& id){ if(id=="apps"||id=="media")return false; auto c=customOf(id); return !c||!c->type; }
wstring appName(const App& a){ if(a.folder||cfg.names.empty())return a.name; wstring n=givenName(appId(a)); return n.empty()?a.name:n; }
wstring itemName(const string& id,bool own){ if(own){ wstring n=givenName(id); if(!n.empty())return n; }  if(auto c=customOf(id)){ static const wchar_t* t[]={L"Button",L"Text",L"Divider",L"Empty space"}; return c->label.empty()?t[c->type&3]:c->label; } if(id.compare(0,4,"app:")==0){ for(auto&a:apps) if(appId(*a)==id)return a->name; return L"App (not open)"; } return widgetName(id); }
struct Field{ const char* k; int Config::*i; Col Config::*c; wstring Config::*s; int lo,hi; };
#define I(n,lo,hi) {#n,&Config::n,0,0,lo,hi}
#define CC(n) {#n,0,&Config::n,0,0,0}
#define SS(n) {#n,0,0,&Config::n,0,0}
static const Field F[]={ I(glass,0,3),I(glassBlur,0,100),I(glassBend,0,100),I(glassShine,0,100),I(glassPanels,0,1),I(tiles,0,2),CC(tileBg),CC(tileLine),I(tileRadius,0,40),I(tileGap,0,20),I(appLook,0,2),I(focusLen,1,180),I(focusBreak,1,60),I(focusRounds,1,12),SS(cities),SS(profile),
 I(edge,0,1),I(height,24,120),I(marginX,0,600),I(marginY,0,60),I(radius,0,60),I(fit,0,1),CC(bg),CC(bg2),I(gradient,0,1),CC(border),I(borderW,0,6),CC(fg),CC(accent),CC(idle),CC(hover),CC(active),
 I(btnRadius,0,40),I(iconSize,12,96),I(btnWidth,20,140),I(gap,0,30),I(pad,0,40),SS(font),I(fontSize,8,28),I(bold,0,1),I(labels,0,1),I(labelWidth,60,400),I(combine,0,1),I(indicator,0,3),I(previews,0,1),
 I(clock24,0,1),I(seconds,0,1),I(showDate,0,1),I(showDay,0,1),SS(dateFormat),I(startIcon,0,3),SS(startImage),SS(repo),I(autoUpdate,0,1),I(allScreens,0,1),I(level,0,1000),I(panelMatch,0,1),CC(panelBg),CC(panelFg),I(panelOpacity,15,100),I(panelRadius,0,40),I(panelBorder,0,1),I(glyph,50,250),I(hoverZoom,0,60),I(hideDelay,0,5000),I(animSpeed,25,400),I(markerW,2,60),I(markerH,1,12),I(tooltips,0,1),I(stack,0,1),SS(timeFormat),I(ownStart,0,1),I(winKey,0,1),I(clockStyle,0,4),I(shelf,0,1),I(screentime,0,1),I(fahrenheit,0,1),SS(town),SS(lat),SS(lon),SS(claudeStart),SS(spotifyId),I(spCover,0,1),I(spGlass,0,1),I(spText,0,1),I(spKeys,0,1),I(spInside,0,1),I(spVolume,0,100),I(spKeyPlay,0,65535),I(spKeyNext,0,65535),I(spKeyPrev,0,65535),I(spKeyUp,0,65535),I(spKeyDown,0,65535),I(batteryText,0,1),I(volumeText,0,1),I(volumeStep,1,20),I(reserve,0,1),I(autohide,0,1),I(hideFullscreen,0,1),I(animate,0,1)};
static vector<string> split(const string& s,char d){ vector<string> v; string t; std::stringstream ss(s); while(std::getline(ss,t,d)) v.push_back(t); return v; }
static bool readAll(const wstring& p,string& out){ HANDLE h=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE)return false; char b[4096]; DWORD n; while(ReadFile(h,b,sizeof b,&n,0)&&n) out.append(b,n); CloseHandle(h); return true; }
bool cfgLoad(const wstring& path){ string all; return readAll(path,all)&&cfgParse(all); }
static wstring clean(wstring s){ for(auto&c:s) if(c==L'|'||c==L'\r'||c==L'\n')c=L' '; return s; }
bool cfgParse(const string& all){
  if(all.find("barsmith")==string::npos) return false; bool v4=all.compare(0,22,"# barsmith settings v4")==0,v3=v4||all.compare(0,22,"# barsmith settings v3")==0,v2=all.compare(0,22,"# barsmith settings v2")==0;
  Config keep=cfg; keep.level=0; bool gotZone=false; vector<Pin> pins; std::map<string,wstring> names; vector<Group> G(3); vector<string> seen; keep.items.clear(); keep.customs.clear();
  auto ids=[&](const string& v){ vector<string> o; for(auto&w:split(v,',')) if(!w.empty()&&std::find(seen.begin(),seen.end(),w)==seen.end()){ o.push_back(w); seen.push_back(w);} return o; };
  for(string ln:split(all,'\n')){
    if(!ln.empty()&&ln.back()=='\r')ln.pop_back();
    size_t e=ln.find('='); if(e==string::npos||ln[0]=='#')continue;
    string k=ln.substr(0,e),v=ln.substr(e+1);
    if(k=="pin"){ auto p=split(v,'|'); p.resize(5); if(!p[0].empty()) pins.push_back({widen(p[0]),widen(p[1]),widen(p[2]),widen(p[3]),widen(p[4])}); continue; }
    if(k=="name"){ size_t c=v.find('|'); if(c!=string::npos&&c&&c+1<v.size())names[v.substr(0,c)]=widen(v.substr(c+1)); continue; }
    if(k=="folder"){ auto p=split(v,'|'); p.resize(2); if(p[0].compare(0,7,"folder:")==0){ Pin f; f.aumid=widen(p[0]); f.name=widen(p[1]); f.folder=true; pins.push_back(f); } continue; } // versions before 0.6 skip this line and show the apps on the bar
    if(k=="item"){ auto p=split(v,'|'); p.resize(8); ItemStyle s; s.box=std::max(0,std::min(3,atoi(p[7].c_str()))); s.fg=strtoul(p[1].c_str(),0,16); s.bg=strtoul(p[2].c_str(),0,16); s.size=std::max(40,std::min(300,atoi(p[3].c_str()))); s.extra=std::max(-20,std::min(300,atoi(p[4].c_str()))); s.icon=widen(p[5]); s.label=widen(p[6]); if(!p[0].empty())keep.items[p[0]]=s; continue; }
    if(k=="custom"){ auto p=split(v,'|'); p.resize(4); Custom c; c.id=p[0]; c.type=std::max(0,std::min(3,atoi(p[1].c_str()))); c.label=widen(p[2]); c.target=widen(p[3]); if(!c.id.empty())keep.customs.push_back(c); continue; }
    int zi=k=="left"?0:k=="centre"?1:k=="right"?2:-1; if(zi>=0){ gotZone=true; G[zi].ids=ids(v); continue; }
    if(k=="free"){ size_t c=v.find(':'); if(c!=string::npos){ Group g; g.pos=std::max(0,std::min(1000,atoi(v.c_str()))); g.ids=ids(v.substr(c+1)); if(!g.ids.empty())G.push_back(g); } continue; }
    for(auto&f:F) if(k==f.k){ if(f.i) keep.*f.i=std::max(f.lo,std::min(f.hi,atoi(v.c_str()))); else if(f.c) keep.*f.c=(Col)strtoul(v.c_str()+(v[0]=='#'),0,16); else keep.*f.s=widen(v); }
  }
  for(auto&g:G) g.ids.erase(std::remove_if(g.ids.begin(),g.ids.end(),[&](const string& i){ if(*widgetName(i)||i.compare(0,4,"app:")==0)return false; for(auto&c:keep.customs)if(c.id==i)return false; return true; }),g.ids.end());
  if(gotZone) keep.groups=G; keep.pins=pins; keep.names=names;
  if(!v3){ // designs from before 0.2: keep the colours and layout, bring the shape up to date
    if(!v2)keep.autohide=1; Config fresh; { Config t=cfg; cfgDefaults(cfg); fresh=cfg; cfg=t; }
    if(!keep.radius)keep.radius=fresh.radius; if(!keep.marginX)keep.marginX=fresh.marginX; if(!keep.marginY)keep.marginY=fresh.marginY; if(keep.height==48)keep.height=fresh.height; if(keep.iconSize==24)keep.iconSize=fresh.iconSize; if(keep.btnWidth==44)keep.btnWidth=fresh.btnWidth; keep.btnRadius=std::max(keep.btnRadius,10); if(keep.gap==2)keep.gap=3;
    if(keep.bg==0xF51C1C1C||keep.bg==0xF5EEF1F5){ keep.bg=fresh.bg; keep.border=fresh.border; keep.fg=fresh.fg; keep.hover=fresh.hover; keep.active=fresh.active; keep.idle=fresh.idle; }
    for(auto&g:keep.groups){ bool st=std::find(g.ids.begin(),g.ids.end(),"start")!=g.ids.end(); if(st)g.ids.erase(std::remove(g.ids.begin(),g.ids.end(),"search"),g.ids.end()); g.ids.erase(std::remove(g.ids.begin(),g.ids.end(),"desktop"),g.ids.end()); } }
  if(!v4&&gotZone){ auto has=[&](const char* i){ for(auto&g:keep.groups)for(auto&x:g.ids)if(x==i)return true; return false; }; for(auto i:{"nowplaying","weather"}) if(!has(i))keep.groups[0].ids.push_back(i); }   // show off two of the new widgets once
  if(keep.level<5&&gotZone){ auto has=[&](const char* i){ for(auto&g:keep.groups)for(auto&x:g.ids)if(x==i)return true; return false; }; for(auto i:{"notes","todo"}) if(!has(i)){ auto&v=keep.groups[2].ids; v.insert(v.begin(),i); } } keep.level=std::max(5,keep.level);
  cfg=keep; return true;
}
void cfgKeepMine(const Config& was){ cfg.level=7; cfg.profile=was.profile; cfg.cities=was.cities; cfg.focusLen=was.focusLen; cfg.focusBreak=was.focusBreak; cfg.focusRounds=was.focusRounds; cfg.pins=was.pins; cfg.names=was.names; cfg.repo=was.repo; cfg.spotifyId=was.spotifyId; cfg.town=was.town; cfg.lat=was.lat; cfg.lon=was.lon; cfg.spKeys=was.spKeys; cfg.spInside=was.spInside; cfg.spVolume=was.spVolume; cfg.spKeyPlay=was.spKeyPlay; cfg.spKeyNext=was.spKeyNext; cfg.spKeyPrev=was.spKeyPrev; cfg.spKeyUp=was.spKeyUp; cfg.spKeyDown=was.spKeyDown; }
string cfgText(bool pins){
  string o="# barsmith settings v4 - you can edit this by hand; colours are #AARRGGBB (AA = opacity)\r\n"; char b[96];
  for(auto&f:F){ o+=f.k; o+="="; if(f.i)o+=std::to_string(cfg.*f.i); else if(f.c){ snprintf(b,96,"#%08X",cfg.*f.c); o+=b; } else o+=narrow(clean(cfg.*f.s)); o+="\r\n"; }
  for(auto&c:cfg.customs) o+="custom="+c.id+"|"+std::to_string(c.type)+"|"+narrow(clean(c.label))+"|"+narrow(clean(c.target))+"\r\n";
  for(auto&i:cfg.items){ auto&s=i.second; snprintf(b,96,"|%08X|%08X|%d|%d|",s.fg,s.bg,s.size,s.extra); o+="item="+i.first+b+narrow(clean(s.icon))+"|"+narrow(clean(s.label))+(s.box?"|"+std::to_string(s.box):"")+"\r\n"; }
  const char* zn[]={"left=","centre=","right="}; for(size_t i=0;i<cfg.groups.size();i++){ auto&g=cfg.groups[i]; o+=i<3?string(zn[i]):"free="+std::to_string(g.pos)+":"; for(size_t j=0;j<g.ids.size();j++){ if(j)o+=","; o+=g.ids[j]; } o+="\r\n"; }
  if(pins)for(auto&n:cfg.names)o+="name="+n.first+"|"+narrow(clean(n.second))+"\r\n";
  if(pins)for(auto&p:cfg.pins) if(p.folder)o+="folder="+narrow(p.aumid)+"|"+narrow(clean(p.name))+"\r\n"; else o+="pin="+narrow(clean(p.launch))+"|"+narrow(p.aumid)+"|"+narrow(p.exe)+"|"+narrow(clean(p.name))+(p.fold.empty()?"":"|"+narrow(p.fold))+"\r\n";
  return o;
}
void cfgSave(const wstring& path){
  string o=cfgText(true); wstring tmp=path+L".tmp"; HANDLE h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); if(h==INVALID_HANDLE_VALUE)return;
  DWORD n=0; bool ok=WriteFile(h,o.data(),o.size(),&n,0)&&n==o.size(); CloseHandle(h);
  if(ok) MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING);
}
void cfgSaveSoon(){ if(gBar) SetTimer(gBar,9,400,0); }
static const wchar_t* RUNK=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
bool startupGet(){ return RegGetValueW(HKEY_CURRENT_USER,RUNK,APP_NAME,RRF_RT_REG_SZ,0,0,0)==0; }
void startupSet(bool on){ if(!on){ RegDeleteKeyValueW(HKEY_CURRENT_USER,RUNK,APP_NAME); return; } wchar_t p[MAX_PATH]; GetModuleFileNameW(0,p,MAX_PATH); wstring v=L"\""+wstring(p)+L"\""; RegSetKeyValueW(HKEY_CURRENT_USER,RUNK,APP_NAME,REG_SZ,v.c_str(),(v.size()+1)*2); }
