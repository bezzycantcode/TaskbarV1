// Barsmith - a fully editable Windows taskbar.
#pragma once
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <propkey.h>
#include <propvarutil.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <dwmapi.h>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <functional>
#include <algorithm>
#include <cmath>
#include <atomic>
using std::wstring; using std::string; using std::vector;
typedef unsigned int Col;              // 0xAARRGGBB
typedef D2D1_RECT_F RectF;

#define APP_NAME L"Barsmith"
#define APP_VER  L"0.9.4"

// ---------- settings ----------
enum { Z_LEFT, Z_CENTER, Z_RIGHT };
struct Group { int pos=0; vector<string> ids; };          // first three are left / centre / right, the rest sit at pos (0-1000 across the bar)
struct ItemStyle { Col fg=0,bg=0; int size=100,extra=0; wstring icon,label; int box=0; bool plain() const{ return !fg&&!bg&&size==100&&!extra&&!box&&icon.empty()&&label.empty(); } }; // box: 0 automatic, 1 shares the one on its left, 2 starts its own, 3 none
struct Custom { string id; int type=0; wstring label,target; };   // 0 button, 1 text, 2 divider, 3 gap
struct Pin { wstring launch, aumid, exe, name, fold; bool folder=false; };
struct Config {
  int edge, height, marginX, marginY, radius, fit;
  Col bg, bg2; int gradient; Col border; int borderW;
  Col fg, accent, idle, hover, active;
  int btnRadius, iconSize, btnWidth, gap, pad;
  wstring font; int fontSize, bold;
  int labels, labelWidth, combine, indicator, previews;
  int clock24, seconds, showDate, showDay; wstring dateFormat;
  int startIcon; wstring startImage;
  int batteryText, volumeText, volumeStep;
  int reserve, autohide, hideFullscreen, animate;
  wstring repo; int autoUpdate,allScreens,level;
  int panelMatch; Col panelBg,panelFg; int panelOpacity,panelRadius,panelBorder;
  int glyph,hoverZoom,hideDelay,animSpeed,markerW,markerH,tooltips,stack; wstring timeFormat;
  int ownStart,winKey,clockStyle,shelf,screentime,fahrenheit; wstring town,lat,lon,claudeStart,spotifyId;
  int spCover,spGlass,spText,spKeys,spInside,spVolume,spKeyPlay,spKeyNext,spKeyPrev,spKeyUp,spKeyDown;
  // the look: glass (0 off, 1 frosted, 2 clear, 3 liquid), cards behind widgets (0 none, 1 filled, 2 outlined), app icons (0 as they are, 1 on cards, 2 one colour)
  int glass,glassBlur,glassBend,glassShine,glassPanels; int tiles; Col tileBg,tileLine; int tileRadius,tileGap,appLook;
  int focusLen,focusBreak,focusRounds; wstring cities,profile; // cities = "Name=Windows zone key;..." for the world clocks
  vector<Group> groups; std::map<string,ItemStyle> items; vector<Custom> customs; std::map<string,wstring> names; // names the user gave to things on the bar; like pins, they belong to the person and not to a layout
  vector<Pin> pins;
};
extern Config cfg;
struct WidgetInfo { const char* id; const wchar_t* name; const wchar_t* desc; };
extern vector<WidgetInfo> kWidgets;
const wchar_t* widgetName(const string& id);
extern const vector<const wchar_t*> kThemes;
void applyTheme(int i);
void cfgDefaults(Config& c); void cfgKeepMine(const Config& was); // what belongs to the person and not to a design
bool cfgLoad(const wstring& path);
string cfgText(bool pins); bool cfgParse(const string& text);
void cfgPlace(const string& id,int group,int at=-1); void cfgRemove(const string& id); int cfgWhere(const string& id);
const Custom* customOf(const string& id); wstring itemName(const string& id,bool own=true); wstring givenName(const string& id); void giveName(const string& id,wstring name); bool canName(const string& id); wstring appName(const struct App& a); void popRename(const string& id,POINT at); ItemStyle styleOf(const string& id);
string appId(const struct App& a); wstring exeName(const wstring& exe);
void cfgSave(const wstring& path);
void cfgSaveSoon();
wstring cfgPath(); wstring dataDir();
wstring widen(const string&); string narrow(const wstring&);
bool startupGet(); void startupSet(bool);
int winBuild();

// ---------- drawing ----------
struct Pix { int w=0,h=0; vector<unsigned> px; };
typedef std::shared_ptr<Pix> PixP;
struct Canvas {
  HDC dc=0; HBITMAP bmp=0; HGDIOBJ old=0; int w=0,h=0; float s=1;
  bool begin(int w,int h,float scale); void end(); ~Canvas();
};
namespace gfx {
  bool init();
  void clear(Col c);
  void fill(RectF r,float rad,Col c);
  void stroke(RectF r,float rad,Col c,float w);
  void gradient(RectF r,float rad,Col a,Col b,bool horizontal);
  void hue(RectF r);
  void line(float x1,float y1,float x2,float y2,Col c,float w);
  void poly(const vector<D2D1_POINT_2F>& p,Col c,bool filled,float w=1.4f);
  void arc(float cx,float cy,float r,float a0,float a1,Col c,float w);
  void circle(float cx,float cy,float r,Col c,bool filled,float w=1.4f);
  void image(const PixP& p,RectF r,float op=1); void imageRound(const PixP& p,RectF r,float rad);
  enum { L=0,C=1,R=2 };
  void text(const wstring& t,RectF r,float size,Col c,int align=L,int weight=400,const wstring& font=L"",bool wrap=false);
  float height(const wstring& t,float size,float width,int weight=400);
  float measure(const wstring& t,float size,int weight=400,const wstring& font=L"");
  void clip(RectF r); void unclip();
  void offset(float dx,float dy); void zoom(float cx,float cy,float k);
  PixP loadImage(const wstring& path,int maxSize=256); PixP loadImage(const void* data,size_t n,int maxSize);
  enum Icon{ PREV,NEXT,PLAY,PAUSE,SHUFFLE,REPEAT,REPEAT1,VOLUME,MUTE,NOTE,SLIDERS,BACK,FORWARD,PLUS,SEARCH,CLEAR,HEART,CLOCK,BARS };
  void icon(Icon i,float cx,float cy,float size,Col c,float w=1.5f);
  struct Tint{ bool ok=false; Col top=0,bottom=0,accent=0; }; Tint tint(const PixP& cover,bool dark); // a background and accent taken from a cover; accent 0 = a grey cover
  PixP frost(RECT screen); float scale(); // pixels per unit of the canvas being drawn
  PixP fromHBITMAP(HBITMAP b); PixP fromHICON(HICON i,int size);
}
namespace glass { // glass.cpp; the rest of it is in tiles.h
  bool on(); void behind(HWND w,RECT where); bool panel(RECT screen,RectF r,float rad); // behind = take the picture of the screen a window will float over
  PixP sample(const Config& look,int w,int h,RECT bar,float rad,float scale);          // a small landscape with that look's glass over it
}
inline RectF RC(float x,float y,float w,float h){ return RectF{x,y,x+w,y+h}; }
inline bool inR(const RectF&r,float x,float y){ return x>=r.left&&x<r.right&&y>=r.top&&y<r.bottom; }
inline Col alpha(Col c,float a){ return ((Col)(((c>>24)*a)+.5f)<<24)|(c&0xFFFFFF); }
Col mix(Col a,Col b,float t);

// ---------- running apps ----------
struct App { wstring aumid,exe,name,launch; bool pinned=false; vector<HWND> wins; PixP icon; int iconPx=0; bool flash=false; wstring fold; /* the folder it is in, or empty */ bool folder=false; /* this is a folder: its aumid is "folder:..." and its apps carry that in fold */ PixP mini; const Pix* miniOf=0; };
typedef std::shared_ptr<App> AppP;
extern vector<AppP> apps;
bool refreshApps();          // true when something changed
void requestIcon(const AppP&,int px);
bool drainIcons(); PixP pathIcon(const wstring& path,const wstring& name,int px); // loads in the background, 0 until ready
void importWindowsPins();
void savePinsFromApps();
void pinFile(const wstring& path);
void launchApp(const AppP&,bool admin=false);
// ---- folders on the bar ----
vector<AppP> folderApps(const App& f); AppP folderOf(const App& a);
AppP folderMake(const AppP& target,const AppP& add); void folderPut(const AppP& a,const AppP& folder); void folderDissolve(const AppP& f);
void folderIcon(const App& f,RectF r,Col fg,float op=1); int folderIconPx(); string folderPanel(const App& f); void folderRename(const string& panel); // the window opens ready to type a name
void barDragOut(const AppP& a); // carries an app from an open folder on to the bar, mouse button still down
void barTell(const AppP& a,POINT at); // opens the previews of an app with several windows
void activateWin(HWND);
wstring winTitle(HWND);
#define WM_ICONS (WM_APP+3)

// ---------- Windows shell ----------
namespace shell {
  void takeOver(); void restore(); void keepHidden();
  HWND realTaskbar();
  bool isTaskbar(HWND);
  void combo(std::initializer_list<int> keys);
  struct Status { float vol=0; bool muted=false, audio=false; int wifi=-1; bool net=false; wstring ssid; int bat=-1; bool charging=false; int cpu=0, ram=0; };
  extern Status st;
  bool pollFast(); bool pollSlow();
  void setVolume(float); void toggleMute(); void audioReset();
}

// ---------- controls behind the Wi-Fi, volume and battery windows ----------
namespace net {
  struct Net{ wstring ssid,profile; int q=0; bool secure=false,on=false; int auth=0; };
  struct State{ vector<Net> list; bool has=false,radio=true,denied=false,busy=false; wstring msg; };
  State get(); void refresh(bool scan); void connect(const Net&,const wstring& pw); void disconnect(); void setRadio(bool);
}
namespace audio {
  struct Dev{ wstring id,name; bool on; }; struct Ses{ wstring name; float vol; bool mute; void* v; };
  extern vector<Dev> devs; extern vector<Ses> sess; void load(); void use(const wstring& id); void setSes(size_t i,float v); void muteSes(size_t i);
}
namespace power { int level(); void want(int percent); void refreshLevel(); int wmiBrightness(); bool wmiSetBrightness(int); int mode(); void setMode(int); int brightness(); void setBrightness(int); int minutesLeft(); }
// ---------- hidden icons ----------
namespace tray {
  struct Icon{ HWND hwnd=0; UINT id=0,msg=0,version=0; GUID guid={}; bool hasGuid=false,hidden=false; wstring tip; PixP pix; RECT rect={}; };
  extern vector<Icon> icons; void start(); void stop(); void keepFirst(); void prune(); bool ownBroadcast(); void explorerRestarted(); void mouse(Icon,UINT ev,POINT);
}
namespace startmenu { void check(); bool blocked(); void start(); }
// ---------- UI ----------
extern HWND gBar,gUi; extern HINSTANCE gInst;
bool barCreate(); void barApply();   // apply = settings changed
void barInvalidate(); void barKick();
void openSettings(int page=0,const string& item=""); void settingsInvalidate();
struct MenuItem { wstring text; std::function<void()> fn; bool sep=false; };
void popMenu(vector<MenuItem> items,POINT anchor);
void popTip(const wstring& t,POINT anchor);
void popPreview(AppP app,POINT anchor);
void popPanel(const string& id,POINT anchor); bool popJustClosed(const string& id); bool popFrame(); void popRedraw(); void popEscSeen(); void popGlass();
struct In{ float mx=-1,my=-1; bool down=false,clicked=false; int wheel=0; float maxH=900; vector<int> keys; wstring chars; bool enter=false,rclicked=false; int combo=0; POINT anchor={}; std::function<void()> after; bool wantKeys=false; };
float panelRun(const string& id,float W,In& in); float panelWidth(const string& id); void panelOpened(const string& id); void panelTick(); bool panelLively(const string& id);
bool panelLook(const string& id,RectF r,float rad); // draws the panel's own background; false = use the normal one
float panelGlass(const string& id); // how tall a picture of the screen behind it the panel wants, 0 = none
void panelBehind(const PixP&); bool panelBack(const string& id); // Esc: false = close the window
bool barMusicAt(POINT); void musicTick(); // the music widget's own buttons; its progress line
void hotkeys(bool on); bool hotkeyRefused(int i); wstring comboName(int c); extern const wchar_t* const kHotkeys[5]; int& hotkeyOf(int i);
extern std::atomic<int> gKeysAll; // 1 = the open window also wants Tab, arrows and the like; 2 = it is recording a shortcut
extern std::atomic<bool> gMediaKeys; // the keyboard's play, next and previous keys come to us
extern std::atomic<HWND> gKeysTo; // the window that should receive typing, whatever Windows considers active
bool panelKeys(const string& id); void popFocus();
Col popFg(); Col popBg();
void popTray(POINT anchor); void popTrayChanged();
void popClose(); bool popOpen(); bool popIsMenu(); bool popContains(POINT); App* popApp();
void quitApp();
bool barIdle(); bool settingsOpen();
#define UPDATE_REPO L"https://github.com/bezzycantcode/TaskbarV1"
namespace update { struct Old{ wstring ver,date; }; struct Pending{ enum{ NONE,LOOKING,READY,DONE,FAILED } st=NONE; wstring ver,code; string sha; }; Pending pending(); void lookPending(); // the newest version on GitHub, for approving
  void run(bool automatic=false); void loadOld(); vector<Old> old(); void goBack(const wstring& ver); void install(const wstring& ver); void arrived();  bool busy(); wstring status(); void setStatus(const wstring&); }
