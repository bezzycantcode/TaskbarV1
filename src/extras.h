#pragma once
#include "widgets.h"
namespace http { bool get(const wstring& host,const wstring& path,string& out); }
namespace weather {
  struct Hour{ int h; float t; int code,rain; bool day; }; struct Day{ int y,m,d; float hi,lo; int code,rain; }; struct Place{ wstring name,where,lat,lon; };
  struct State{ bool ok=false,failed=false,day=true; float temp=0,feels=0,wind=0; int code=0,humidity=0; wstring sunrise,sunset; vector<Hour> hours; vector<Day> days; };
  State get(); void refresh(); void tick(); bool loading(); void search(const wstring&); vector<Place> places(); void choose(const Place&); const wchar_t* words(int code); void icon(int code,bool day,float cx,float cy,float r); }
namespace shelf { struct Item{ unsigned id=0; bool image=false; wstring text; string dib; int w=0,h=0; PixP thumb; SYSTEMTIME at={}; }; extern vector<Item> items; void onClipboard(); void use(unsigned id); void drop(unsigned id); void clear(); }
namespace spotify {
  struct Track{ string uri,album,art,img; wstring title,artist,key; int ms=0; }; // key = folded text for searching; no uri = cannot be played
  struct List{ string id,uri,art,snap; wstring name; bool own=false,liked=false,recent=false; int count=-1; };
  struct Songs{ vector<Track> items; bool ok=true,loading=true,more=false,hidden=false; wstring msg; }; typedef std::shared_ptr<const Songs> SongsP; // more = still arriving; hidden = Spotify only lists songs of the user's own playlists
  struct Found{ wstring q,msg; vector<Track> songs; vector<List> lists; };
  struct Last{ string uri,art; wstring name; Track song; };
  struct Player{ bool allowed=false,wanted=false,failed=false,starting=false,ready=false; wstring why; };
  struct State{ bool on=false,signing=false,searching=false; wstring msg,listsMsg,name; ULONGLONG msgAt=0; string scopes,me,plan; std::shared_ptr<const vector<List>> lists; std::shared_ptr<const Found> found; };
  enum Op{ TOGGLE,NEXT,PREV,SEEK,SHUFFLE,REPEAT };
  void start(); void quit(); State get(); void connect(); void cancel(); void disconnect(); const wchar_t* redirect(); Player player(); void useInside(bool);
  void watch(); /* call while the music window is open */ void refresh(bool now); void open(const string& id,bool again=false); SongsP songs(const string& id); unsigned songsVersion(); void readAll(); void search(const wstring&); wstring fold(const wstring&);
  void play(const List&,int at,bool shuffle=false); void play(const Track&); void queue(const Track&); Last last(); void resumeLast(); bool addTo(const media::Now&,List&); void add(const List&,const media::Now&);
  void control(const wstring& key,Op,double v=0); void volume(float v,bool here); void enrich(media::Now&); PixP cover(const string& url); }
namespace jot { struct Item{ unsigned id=0; wstring text; bool done=false; }; extern vector<Item> notes,todos; void start(); void save(); int open(); unsigned add(vector<Item>&,const wstring&); void drop(vector<Item>&,unsigned id); }
