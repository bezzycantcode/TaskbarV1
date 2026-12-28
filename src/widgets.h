// What each widget's engine offers to the windows that draw it. All calls below are safe from the UI thread and return at once.
#pragma once
#include "app.h"
// ---- what is playing (Spotify first, else any player) ---- src/winrt.cpp + bridge/ (Rust DLL)
namespace media {
  struct Now{ bool on=false,playing=false,canNext=false,canPrev=false,canSeek=false,shuffle=false; int repeat=0; wstring title,artist,album,app,key,source; PixP cover; double pos=0,len=0; bool spotify=false; // repeat 0 off, 1 track, 2 list; pos is already advanced to "now"
    bool own=false,hold=false; string uri,from,ctx,img; float vol=-1; wstring device; }; // own = played or seen through spotify.cpp and not through Windows; hold = shown before it has really started; vol -1 = not known
  void start(); Now get(); /* the chosen player */ vector<Now> list(); void select(const wstring& key); void cycle(int dir); void selectSpotify(); void toggle(const wstring& key=L""); void next(); void prev(); void seek(double seconds); void setShuffle(bool); void setRepeat(int); void setVolume(float);
  void setOwn(const wstring& key,const Now*); /* 0 = gone */ void showVolume(const wstring& key,float); }
// ---- Windows notifications ----
namespace notif {
  struct Note{ unsigned id=0; wstring app,aumid,title,body; long long time=0; }; // time = unix seconds
  enum Access{ UNKNOWN,ALLOWED,DENIED,UNSUPPORTED };
  void start(); Access access(); vector<Note> list(); int unread(); void markRead(); void dismiss(unsigned id); void clearAll(); }
// ---- instant file and app search ---- src/finder.cpp
namespace finder {
  enum Kind{ APP,FOLDER,DOC,IMAGE,VIDEO,AUDIO,CODE,ARCHIVE,FILE_ };
  struct Hit{ wstring name,path; Kind kind=FILE_; long long size=0,modified=0; float score=0; }; // path: file path, or shell:AppsFolder\AUMID for apps
  void start(); void query(const wstring& text,int max); // asynchronous; popRedraw() is called when results are ready; newest query wins
  vector<Hit> results(wstring* forText=0); vector<Hit> apps(); /* every installed app, A to Z */ int fileCount(); bool indexing(); wstring understood(); /* e.g. L"PDFs from last week" or empty */
  void opened(const Hit&); /* learn from use */ }
// ---- screen time ---- src/screentime.cpp
namespace screentime {
  struct Row{ wstring name,exe; int seconds=0; }; struct Day{ int date=0; /* yyyymmdd */ int seconds=0; };
  void start(); void tick(); /* called once a second on the UI thread */ int today(); vector<Row> apps(int days); vector<Row> sites(int days); vector<Day> lastDays(int n); /* oldest first, includes empty days */ void clear(); void flush(); }
// ---- batteries of connected devices ---- src/devices.cpp
namespace devices { struct Dev{ wstring name; int percent=-1; enum T{ OTHER,HEADPHONES,MOUSE,KEYBOARD,GAMEPAD,PHONE,PEN } type=OTHER; }; void start(); vector<Dev> list(); void refresh(); }
