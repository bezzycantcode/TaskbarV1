#pragma once
#include "widgets.h"
namespace http { bool get(const wstring& host,const wstring& path,string& out); }
namespace weather {
  struct Hour{ int h; float t; int code,rain; bool day; }; struct Day{ int y,m,d; float hi,lo; int code,rain; }; struct Place{ wstring name,where,lat,lon; };
  struct State{ bool ok=false,failed=false,day=true; float temp=0,feels=0,wind=0; int code=0,humidity=0; wstring sunrise,sunset; vector<Hour> hours; vector<Day> days; };
  State get(); void refresh(); void tick(); bool loading(); void search(const wstring&); vector<Place> places(); void choose(const Place&); const wchar_t* words(int code); void icon(int code,bool day,float cx,float cy,float r); }
namespace shelf { struct Item{ unsigned id=0; bool image=false; wstring text; string dib; int w=0,h=0; PixP thumb; SYSTEMTIME at={}; }; extern vector<Item> items; void onClipboard(); void use(unsigned id); void drop(unsigned id); void clear(); }
namespace spotify {
  struct Row{ string uri,id,art,context; wstring title,sub; int ms=0; bool list=false; };
  struct State{ bool on=false,signing=false,loading=false; wstring msg,head; string context; vector<Row> rows; };
  void start(); State get(); void connect(); void disconnect(); void search(const wstring&); void open(int tab); void openList(const Row&); void play(const Row&,const vector<Row>& all); void queue(const Row&); PixP cover(const string& url); const wchar_t* redirect(); }
namespace jot { struct Item{ unsigned id=0; wstring text; bool done=false; }; extern vector<Item> notes,todos; void start(); void save(); int open(); unsigned add(vector<Item>&,const wstring&); void drop(vector<Item>&,unsigned id); }
