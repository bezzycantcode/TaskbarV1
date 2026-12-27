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
using std::wstring; using std::string; using std::vector;
typedef unsigned int Col;              // 0xAARRGGBB
typedef D2D1_RECT_F RectF;

#define APP_NAME L"Barsmith"
#define APP_VER  L"0.1.4"

// ---------- settings ----------
enum { Z_LEFT, Z_CENTER, Z_RIGHT };
struct Pin { wstring launch, aumid, exe, name; };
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
  wstring repo; int autoUpdate;
  vector<string> zone[3];
  vector<Pin> pins;
};
extern Config cfg;
struct WidgetInfo { const char* id; const wchar_t* name; const wchar_t* desc; };
extern const vector<WidgetInfo> kWidgets;
const wchar_t* widgetName(const string& id);
extern const vector<const wchar_t*> kThemes;
void applyTheme(int i);
void cfgDefaults(Config& c);
bool cfgLoad(const wstring& path);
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
  void image(const PixP& p,RectF r,float op=1);
  enum { L=0,C=1,R=2 };
  void text(const wstring& t,RectF r,float size,Col c,int align=L,int weight=400,const wstring& font=L"",bool wrap=false);
  float measure(const wstring& t,float size,int weight=400,const wstring& font=L"");
  void clip(RectF r); void unclip();
  void offset(float dx,float dy);
  PixP loadImage(const wstring& path,int maxSize=256);
  PixP fromHBITMAP(HBITMAP b); PixP fromHICON(HICON i,int size);
}
inline RectF RC(float x,float y,float w,float h){ return RectF{x,y,x+w,y+h}; }
inline bool inR(const RectF&r,float x,float y){ return x>=r.left&&x<r.right&&y>=r.top&&y<r.bottom; }
inline Col alpha(Col c,float a){ return ((Col)(((c>>24)*a)+.5f)<<24)|(c&0xFFFFFF); }
Col mix(Col a,Col b,float t);

// ---------- running apps ----------
struct App { wstring aumid,exe,name,launch; bool pinned=false; vector<HWND> wins; PixP icon; int iconPx=0; bool flash=false; };
typedef std::shared_ptr<App> AppP;
extern vector<AppP> apps;
bool refreshApps();          // true when something changed
void requestIcon(const AppP&,int px);
bool drainIcons();
void importWindowsPins();
void savePinsFromApps();
void pinFile(const wstring& path);
void launchApp(const AppP&,bool admin=false);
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
  void setVolume(float); void toggleMute();
}

// ---------- hidden icons ----------
namespace tray {
  struct Icon{ HWND hwnd=0; UINT id=0,msg=0,version=0; GUID guid={}; bool hasGuid=false,hidden=false; wstring tip; PixP pix; RECT rect={}; };
  extern vector<Icon> icons; void start(); void stop(); void keepFirst(); void prune(); bool ownBroadcast(); void explorerRestarted(); void mouse(Icon,UINT ev,POINT);
}
// ---------- UI ----------
extern HWND gBar; extern HINSTANCE gInst;
bool barCreate(); void barApply();   // apply = settings changed
void barInvalidate();
void openSettings(int page=0); void settingsInvalidate();
struct MenuItem { wstring text; std::function<void()> fn; bool sep=false; };
void popMenu(vector<MenuItem> items,POINT anchor);
void popTip(const wstring& t,POINT anchor);
void popPreview(AppP app,POINT anchor);
void popTray(POINT anchor); void popTrayChanged();
void popClose(); bool popOpen(); bool popIsMenu(); bool popContains(POINT); App* popApp();
void quitApp();
bool barIdle(); bool settingsOpen();
#define UPDATE_REPO L"https://github.com/bezzycantcode/TaskbarV1"
namespace update { void run(bool automatic=false); bool busy(); wstring status(); void setStatus(const wstring&); }
