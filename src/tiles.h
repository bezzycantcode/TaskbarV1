#pragma once
// Widgets that live in a file of their own. The bar lays them out, draws the card behind them and passes the mouse on; a tile only draws what is inside.
#include "extras.h"
struct TileIn{ RectF r; Col fg; float mx=-1; bool down=false; bool lite=false; }; // r = the space it may use (already inside its card), mx = the mouse, -1 when it is elsewhere, lite = the bar is light
struct Tile{
  const char* id; const wchar_t *name,*desc;
  float (*width)(float h);                 // of the inside, for a bar this high (24-120, usually 44-64)
  void (*draw)(const TileIn&);
  const char* panel="";                    // the window a click opens
  bool (*click)(float x,RectF r)=0;        // true = dealt with, no window
  void (*wheel)(int dir)=0;                // +1 up, -1 down
  wstring (*tip)()=0;
  bool (*tick)()=0;                        // about once a second while it is on the bar; true = draw again. Never slow: work that waits goes on a thread
  void (*menu)(vector<MenuItem>&)=0;       // extra lines for its right-click menu
  float (*panelRun)()=0; float panelW=320; bool panelLively=false; void (*panelOpen)()=0; bool panelKeys=false; // set only by the tile that owns the window
};
const vector<Tile>& sysTiles(); const vector<Tile>& timeTiles();   // tiles_sys.cpp, tiles_time.cpp
const Tile* tileOf(const string& id); const Tile* tilePanel(const string& panel); void tilesRegister(); // adds them to kWidgets
// ---- small shared drawing helpers, so all tiles look like one family (tiles.cpp) ----
namespace tl {
  void ring(float cx,float cy,float r,float w,float part,Col c,Col fg);          // a thick rounded ring filled for part (0-1)
  void bar(RectF r,float part,Col c,Col fg);
  void spark(RectF r,const vector<float>& v,float top,Col c,bool area=true);     // a small line chart
  void num(const wstring& t,RectF r,float size,Col c,int align=0);               // bold figures in the bar's font
  void txt(const wstring& t,RectF r,float size,Col c,int align=0,int weight=500);
  void round(float cx,float cy,float r,Col c);
  Col good(); Col warn(); Col bad(); Col level(int percent); Col acc();          // acc = accent, always solid
  Col onC(Col c);                                                                  // black or white, readable on c
}
// ---- the other new parts ----
namespace glass { // glass.cpp
  bool on(); void bar(HWND bar,RECT screen,RectF r,float rad); // draws the bar's glass into the current canvas; r is in canvas units, screen is where the canvas sits
  bool panel(RECT screen,RectF r,float rad);                    // the same for the windows; false = not wanted
  void changed();                                                // the wallpaper or a setting changed
}
namespace profiles { vector<wstring> list(); wstring current(); void save(const wstring& name); void use(const wstring& name); void drop(const wstring& name); }
