#pragma once
// "Laptop settings": Barsmith's own version of the Windows settings app. pc.cpp is the window and its controls; the pages live in pc_*.cpp.
// A page is a function that draws itself from top to bottom, every frame, with the controls below. The same functions also run for the search, which only shows the rows that match.
#include "sysinfo.h"
namespace pc {
enum Ico{ I_HOME,I_NET,I_BT,I_SCREEN,I_SOUND,I_PAINT,I_APPS,I_BATTERY,I_DISK,I_KEYS,I_CLOCK,I_PERSON,I_SHIELD,I_ACCESS,I_INFO,I_GEAR,I_NONE=-1 };
void ico(Ico i,float cx,float cy,float size,Col c);              // line drawings on a 24 grid
void pcChip(RectF r,Col c,Ico i);                                 // the same on a coloured rounded square
struct Page{ const char* id; const wchar_t *name,*desc; Ico ico; Col col; void(*run)(); void(*open)(); }; // open: called when the page is opened, and once before a search
extern const vector<Page> pages;
// ---- colours, light or dark like Windows itself ----
struct Look{ Col bg,side,card,hov,line,tx,dim,well; bool lite; }; extern Look k; // well = the inside of text boxes and tracks
Col ac(); Col onAc(); Col good(); Col warn(); Col bad();
// ---- layout ----
extern float X,Y,CW;                                              // where the next thing goes, and how wide the page is (about 560-820)
void heading(const wstring& t,const wstring& d=L"");              // starts a new group: the rows after it share one rounded card
void endGroup();                                                  // the next thing stands outside the card
RectF block(float h);                                             // a free space inside the group to draw in yourself; not shown while searching: then it is far off the screen
RectF row(const wstring& t,const wstring& d=L"",float right=130); // a plain line; the right part is left free for you. Off the screen when it does not match the search
bool searching();                                                 // skip big custom drawings and long lists then
// ---- controls; true = the user just did something ----
bool toggle(const wstring& t,bool on,const wstring& d=L"",bool enabled=true);   // true = clicked, you change the setting
enum Style{ PLAIN,MAIN,DANGER }; bool button(RectF r,const wstring& t,Style s=PLAIN,bool enabled=true);
bool rowBtn(const wstring& t,const wstring& d,const wstring& label,Style s=PLAIN,bool enabled=true);
bool rowSure(const char* id,const wstring& t,const wstring& d,const wstring& label,const wstring& ask); // a button that needs a second click; ask replaces d after the first
int slider(const string& id,const wstring& t,int& v,int lo,int hi,const wstring& unit=L"%",const wstring& d=L""); // 1 = being moved, 2 = let go; v always follows the mouse, so a slow setting can wait for 2
bool choice(const wstring& t,int& v,const vector<wstring>& o,const wstring& d=L"");  // 2-4 short words side by side
bool pick(const string& id,const wstring& t,int& v,const vector<wstring>& o,const wstring& d=L""); // a longer list that folds open under its row; v -1 = not known
bool field(const string& id,RectF r,wstring& v,const wchar_t* hint,bool secret=false); // text box; true = Enter was pressed in it
void focus(const string& id);                                     // that text box is ready to type in from its next frame
void info(const wstring& t,const wstring& value,const wstring& d=L"");         // name on the left, value on the right; click copies the value
bool link(const wstring& t,const wstring& d,const wchar_t* uri);  // a row with an arrow that opens a page of the Windows settings app (or any other address), for what only Windows itself can change
void note(const wstring& t,Col c=0);                              // a paragraph, wrapped; c = a coloured bar beside it
bool press(RectF r); bool over(RectF r);                          // for your own drawings: clicked in / mouse is over
float ani(const string& id,float to);                             // moves smoothly to 0-1
// ---- behind the scenes ----
void job(const string& key,std::function<void()> f);              // off the UI thread (COM ready, MTA). Jobs with the same key run one after another, and of those waiting only the newest is kept. Redraws when done
bool every(const string& id,int ms);                              // true when that much time has passed since it last said true (the window redraws about once a second)
void redraw();                                                    // from any thread
void say(const wstring& t);                                       // a short message at the bottom, from any thread
void go(const string& page);                                      // another page of this window
void openUri(const wstring& uri); bool runAdmin(const wstring& exe,const wstring& args,bool wait=false); // runAdmin asks for permission; call it in a job
bool regNum(HKEY root,const wchar_t* path,const wchar_t* name,DWORD& v); bool regStr(HKEY root,const wchar_t* path,const wchar_t* name,wstring& v); // read; work from the UI thread for a few values
bool regSet(HKEY root,const wchar_t* path,const wchar_t* name,DWORD v); bool regSet(HKEY root,const wchar_t* path,const wchar_t* name,const wstring& v);
void tellWindows(const wchar_t* what);                            // broadcast "a setting changed"; call it in a job
HWND window();
}
bool pcOpen(); void pcShow(const string& page="");
