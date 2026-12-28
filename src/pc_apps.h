#pragma once
// What the Apps and Storage pages share: the list of installed apps, icons out of files, and adding up folders.
#include "pc.h"
namespace pc {
typedef unsigned long long ull;
struct Inst{ wstring key,name,pub,ver,dir,site,icon; int iconAt=0; wstring undo,change,code; bool store=false,fixed=false; wstring family,full; ull size=0,date=0; wstring sizeT,dateT,fold; }; // key = where Windows keeps it; undo = its own uninstall command; code = Windows Installer's number for it; fixed = cannot be removed; fold = lower case, for the search box
typedef std::shared_ptr<const vector<Inst>> InstP;
InstP instList(); bool instReady(); void instNeed(int ms); // never waits; need = look again when the last look is older than that
void instShow(const wstring& key); void instBySize();     // the Apps page with this app open, or with the biggest first
void fileIcon(RectF r,const wstring& path,int at,const wstring& name); // the icon, or a coloured letter until there is one
struct Adder{ std::function<bool()> stop; std::function<void(ull,const wchar_t*)> seen; }; // stop is asked for every folder; seen gets every file with its full path
ull addUp(const wstring& dir,const Adder& a,const vector<wstring>& skip={}); // never follows links; files that only live online count as nothing
bool screenSees(RectF r); wstring lowerOf(wstring s); wstring dayText(ull fileTime); void showInFolder(const wstring& path); void plainChev(float x,float y,int way,Col c); // way 0 right, 1 down, -1 up
}
