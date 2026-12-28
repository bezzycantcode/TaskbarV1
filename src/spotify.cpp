// The user's own Spotify: signing in, playlists, songs, search, and playing. Sign-in happens on Spotify's page in the browser (PKCE);
// Barsmith only ever holds a revocable key, kept encrypted for this Windows user.
// How songs are skipped, shuffled and shown ahead of Spotify's answer follows Aux (MIT, (c) 2026 ahizechi, see THIRD-PARTY.md).
#include "extras.h"
#include "engine.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <deque>
#include <set>
#include <random>
namespace spotify {
typedef std::unique_lock<std::mutex> Lock; typedef std::function<void()> Job;
static const int PORT=8917; static const char* SCOPES="streaming user-read-email user-read-private user-read-playback-state user-modify-playback-state playlist-read-private playlist-read-collaborative playlist-modify-public playlist-modify-private user-library-read user-read-recently-played";
// Everything below that is shared between threads is behind mx. It is never held while calling the web, the engine or media::.
static std::mutex& mx=*new std::mutex; static std::condition_variable& stateCv=*new std::condition_variable; static State st; static std::atomic<bool> signing{false}; static std::atomic<unsigned> session{0}; // session goes up when the sign-in changes, so late answers are dropped
static std::map<string,SongsP>& songs_=*new std::map<string,SongsP>; static std::set<string> loading_; static std::atomic<unsigned> songsVer{1};
static ULONGLONG tick(){ return GetTickCount64(); }
State get(){ Lock l(mx); return st; }
template<class F> static void upd(F f){ { Lock l(mx); f(st); } popRedraw(); }
static void say(const wstring& m){ upd([&](State&s){ s.msg=m; s.msgAt=tick(); }); }
// A few background threads per kind of work, so that loading a long playlist never holds up the pause button.
struct Queue{ std::mutex m; std::condition_variable cv; std::deque<Job> q; int max,up=0,idle=0; Queue(int n):max(n){}
  void post(Job f,bool first=false){ Lock l(m); if(first)q.push_front(std::move(f)); else q.push_back(std::move(f)); if(idle<(int)q.size()&&up<max){ up++; std::thread([this]{ run(); }).detach(); } cv.notify_one(); }
  void run(){ CoInitializeEx(0,COINIT_MULTITHREADED); Lock l(m); for(;;){ idle++; cv.wait(l,[&]{ return !q.empty(); }); idle--; Job f=std::move(q.front()); q.pop_front(); l.unlock(); try{ f(); }catch(...){} l.lock(); } } };
static Queue &ctl=*new Queue(1),&lib=*new Queue(1),&find=*new Queue(1),&pics=*new Queue(4);
// ---- small JSON reader ----
struct J{ enum{NUL,NUM,STR,ARR,OBJ,BOOL} t=NUL; double n=0; string s; vector<J> a; std::map<string,J> o; const J& operator[](const char* k)const{ static const J z; auto i=o.find(k); return i==o.end()?z:i->second; } };
static void ws_(const string& s,size_t& p){ while(p<s.size()&&(unsigned char)s[p]<=32)p++; }
static void u8(string& o,unsigned c){ if(c<0x80)o+=(char)c; else if(c<0x800){ o+=(char)(0xC0|c>>6); o+=(char)(0x80|(c&63)); } else if(c<0x10000){ o+=(char)(0xE0|c>>12); o+=(char)(0x80|(c>>6&63)); o+=(char)(0x80|(c&63)); } else { o+=(char)(0xF0|c>>18); o+=(char)(0x80|(c>>12&63)); o+=(char)(0x80|(c>>6&63)); o+=(char)(0x80|(c&63)); } }
static string jstr(const string& s,size_t& p){ string o; for(p++;p<s.size()&&s[p]!='"';p++){ if(s[p]!='\\'){ o+=s[p]; continue; } if(++p>=s.size())break; char c=s[p]; if(c=='n')o+='\n'; else if(c=='t')o+='\t'; else if(c=='u'&&p+4<s.size()){ unsigned v=strtoul(s.substr(p+1,4).c_str(),0,16); p+=4; if(v>=0xD800&&v<0xDC00&&p+6<s.size()&&s[p+1]=='\\'&&s[p+2]=='u'){ unsigned q=strtoul(s.substr(p+3,4).c_str(),0,16); v=0x10000+((v-0xD800)<<10)+(q-0xDC00); p+=6; } u8(o,v); } else if(c!='b'&&c!='f'&&c!='r')o+=c; } if(p<s.size())p++; return o; }
static J parse(const string& s,size_t& p,int depth=0){ J j; ws_(s,p); if(p>=s.size()||depth>60)return j; char c=s[p]; if(c=='"'){ j.t=J::STR; j.s=jstr(s,p); } else if(c=='{'){ j.t=J::OBJ; p++; for(;;){ ws_(s,p); if(p>=s.size()||s[p]!='"')break; string k=jstr(s,p); ws_(s,p); if(p<s.size()&&s[p]==':')p++; j.o[k]=parse(s,p,depth+1); ws_(s,p); if(p<s.size()&&s[p]==',')p++; else break; } if(p<s.size())p++; } else if(c=='['){ j.t=J::ARR; p++; ws_(s,p); while(p<s.size()&&s[p]!=']'){ size_t q=p; j.a.push_back(parse(s,p,depth+1)); ws_(s,p); if(p<s.size()&&s[p]==',')p++; if(p==q)break; ws_(s,p); } if(p<s.size())p++; } else if(!s.compare(p,4,"true")){ j.t=J::BOOL;j.n=1;p+=4; } else if(!s.compare(p,5,"false")){ j.t=J::BOOL;p+=5; } else if(!s.compare(p,4,"null"))p+=4; else { char* e; j.t=J::NUM; j.n=strtod(s.c_str()+p,&e); size_t q=e-s.c_str(); p=q>p?q:p+1; } return j; }
static J json(const string& s){ size_t p=0; return parse(s,p); }
static string esc(const string& s){ string o; char b[8]; for(unsigned char c:s){ if(isalnum(c)||c=='-'||c=='_'||c=='.'||c=='~')o+=(char)c; else { snprintf(b,8,"%%%02X",c); o+=b; } } return o; }
// ---- web requests ----
static int call(const wchar_t* verb,const wstring& host,const string& path,const string& head,const string& body,string& out,int* retry=0){
#ifdef BARSMITH_DEMO
  const wchar_t* H=L"127.0.0.1"; INTERNET_PORT port=8100; DWORD fl=0;
#else
  const wchar_t* H=host.c_str(); INTERNET_PORT port=443; DWORD fl=WINHTTP_FLAG_SECURE;
#endif
  // One connection pool for the whole run: reusing a connection saves the slow secure handshake on every press of a button.
  static HINTERNET s=[]{ HINTERNET h=WinHttpOpen(L"Barsmith",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,0,0,0); if(h)WinHttpSetTimeouts(h,8000,8000,10000,15000); return h; }();
  out.clear(); int code=0; if(!s)return 0; HINTERNET c=WinHttpConnect(s,H,port,0),q=c?WinHttpOpenRequest(c,verb,widen(path).c_str(),0,0,0,fl):0; wstring h=widen(head);
  if(q&&WinHttpSendRequest(q,h.empty()?0:h.c_str(),(DWORD)-1,body.empty()?0:(void*)body.data(),body.size(),body.size(),0)&&WinHttpReceiveResponse(q,0)){ DWORD v=0,n=4; WinHttpQueryHeaders(q,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,0,&v,&n,0); code=v; if(retry){ v=0; n=4; *retry=WinHttpQueryHeaders(q,WINHTTP_QUERY_RETRY_AFTER|WINHTTP_QUERY_FLAG_NUMBER,0,&v,&n,0)?(int)std::min<DWORD>(v,86400):0; } char b[16384]; DWORD g; bool good=true; for(;;){ if(!WinHttpReadData(q,b,sizeof b,&g)){ good=false; break; } if(!g)break; out.append(b,g); if(out.size()>12u<<20)break; } if(!good)code=0; }
  if(q)WinHttpCloseHandle(q); if(c)WinHttpCloseHandle(c); return code; }
// ---- the saved key ---- only touched while holding tokMx
static std::mutex& tokMx=*new std::mutex; static string access_,refresh_; static ULONGLONG until=0; static std::atomic<bool> have{false};
static wstring keyFile(){ return dataDir()+L"\\spotify.bin"; }
static void keep(const string& r){ refresh_=r; if(r.empty()){ DeleteFileW(keyFile().c_str()); return; } DATA_BLOB i={(DWORD)r.size(),(BYTE*)r.data()},o={}; if(!CryptProtectData(&i,L"Barsmith",0,0,0,CRYPTPROTECT_UI_FORBIDDEN,&o))return; HANDLE h=CreateFileW(keyFile().c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); if(h!=INVALID_HANDLE_VALUE){ DWORD n; WriteFile(h,o.pbData,o.cbData,&n,0); CloseHandle(h);} LocalFree(o.pbData); }
static string load(){ HANDLE h=CreateFileW(keyFile().c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE)return ""; char b[8192]; DWORD n=0; ReadFile(h,b,sizeof b,&n,0); CloseHandle(h); DATA_BLOB i={n,(BYTE*)b},o={}; string r; if(n&&CryptUnprotectData(&i,0,0,0,0,CRYPTPROTECT_UI_FORBIDDEN,&o)){ r.assign((char*)o.pbData,o.cbData); LocalFree(o.pbData);} return r; }
static bool may(const string& sc){ Lock l(mx); return (" "+st.scopes+" ").find(" "+sc+" ")!=string::npos; }
static void forget();
// Trades a sign-in or the saved key for a fresh pass. Only a refused saved key signs the user out.
static bool token(const string& form,bool saved){ string o; int c=call(L"POST",L"accounts.spotify.com","/api/token","Content-Type: application/x-www-form-urlencoded",form,o); J j=json(o);
  if(c==200&&!j["access_token"].s.empty()){ access_=j["access_token"].s; until=tick()+(ULONGLONG)std::max(60.0,j["expires_in"].n-90)*1000; if(!j["refresh_token"].s.empty())keep(j["refresh_token"].s); have=true; string sc=j["scope"].s; upd([&](State&s){ s.on=true; if(!sc.empty())s.scopes=sc; }); return true; }
  if(saved&&(c==400||c==401)&&(j["error"].s=="invalid_grant"||j["error"].s=="invalid_client")){ keep(""); access_=""; have=false; forget(); say(L"Spotify signed you out. Connect again."); } return false; }
static string pass(bool renew=false){ Lock l(tokMx); if(renew)until=0; if(!access_.empty()&&tick()<until)return access_; if(refresh_.empty())return ""; return token("grant_type=refresh_token&refresh_token="+esc(refresh_)+"&client_id="+esc(narrow(cfg.spotifyId)),true)?access_:""; }
static std::atomic<ULONGLONG> quietUntil{0}; // Spotify asked for a pause: background work waits until then
static int api(const wchar_t* verb,const string& path,const string& body,string& out,bool patient=true){
  for(int k=0;;k++){ string t=pass(k==1); if(t.empty()){ out.clear(); return 0; } int retry=0,c=call(verb,L"api.spotify.com","/v1"+path,"Authorization: Bearer "+t+(body.empty()?"":"\r\nContent-Type: application/json"),body,out,&retry);
    if(c==401&&!k)continue; if(c==429){ retry=std::max(retry,1); quietUntil=tick()+retry*1000ull; if(patient&&k<2&&retry<=5&&out.find("QUOTA_EXCEEDED")==string::npos){ Sleep(retry*1000); k=1; patient=false; continue; } } return c; } }
static wstring why(int c,const wchar_t* what){ return c==0?wstring(have?L"Could not reach Spotify. Check your internet.":L"Sign in to Spotify again."):c==429?L"Spotify asked for a short break. Try again in a minute.":what; }
// ---- songs and playlists ----
static string pick(const J& im,double want){ string best,big; double w=1e9,bw=-1; for(auto&i:im.a){ double q=i["width"].n; if(q<=0)q=300; if(q>=want&&q<w){ w=q; best=i["url"].s; } if(q>bw){ bw=q; big=i["url"].s; } } return best.empty()?big:best; }
// Lower case without accents, so "beyonce" finds "Beyoncé".
wstring fold(const wstring& s){ wstring o; if(s.empty())return o; int n=FoldStringW(MAP_COMPOSITE,s.c_str(),(int)s.size(),0,0); wstring d(std::max(n,0),0); if(n>0)FoldStringW(MAP_COMPOSITE,s.c_str(),(int)s.size(),&d[0],n); else d=s; for(wchar_t c:d)if(!(c>=0x300&&c<0x370))o+=c==0x2019?L'\'':c; CharLowerBuffW(&o[0],(DWORD)o.size()); return o; }
static Track track(const J& t){ Track r; r.uri=t["is_playable"].t==J::BOOL&&!t["is_playable"].n?"":t["uri"].s; r.title=t["name"].s.empty()?L"Unavailable":widen(t["name"].s); for(auto&a:t["artists"].a)r.artist+=(r.artist.empty()?L"":L", ")+widen(a["name"].s); if(r.artist.empty())r.artist=widen(t["show"]["name"].s); r.album=t["album"]["uri"].s; r.art=pick(t["album"]["images"],60); r.img=pick(t["album"]["images"],128); r.ms=(int)t["duration_ms"].n; r.key=fold(r.title+L" "+r.artist); return r; }
SongsP songs(const string& id){ Lock l(mx); auto i=songs_.find(id); return i==songs_.end()?0:i->second; }
unsigned songsVersion(){ return songsVer; }
static void put(const string& id,SongsP p){ { Lock l(mx); songs_[id]=p; } songsVer++; popRedraw(); }
static void readSongs(const string& id,unsigned ses){
  auto done=[&]{ Lock l(mx); loading_.erase(id); }; auto s=std::make_shared<Songs>(); auto fail=[&](int c){ s->loading=s->more=false; s->ok=false; if(c==403)s->hidden=true; else s->msg=why(c,L"The songs did not load."); if(ses==session)put(id,s); done(); };
  bool liked=id=="liked",recent=id=="recent"; string path=liked?"/me/tracks?limit=50":recent?"/me/player/recently-played?limit=50":"/playlists/"+id+"/items?limit=100"; ULONGLONG shown=0; std::set<string> seen;
  for(int page=0;page<220;page++){ string o; int c=api(L"GET",path,"",o); if(ses!=session)return done(); if(c==404&&!page&&!liked&&!recent&&path.find("/items")!=string::npos){ path="/playlists/"+id+"/tracks?limit=100"; page--; continue; } // older name for the same list
    if(c!=200){ if(s->items.empty())return fail(c); s->ok=false; s->msg=why(c,L"Some songs did not load."); break; } J j=json(o);
    for(auto&i:j["items"].a){ Track t=track(i["track"].t==J::OBJ?i["track"]:i["item"]); if(recent&&(t.uri.empty()||!seen.insert(t.uri).second))continue; s->items.push_back(std::move(t)); }
    string next=recent?"":j["next"].s; size_t v=next.find("/v1/"); if(v==string::npos)break; path=next.substr(v+3); if(tick()-shown>700){ shown=tick(); auto part=std::make_shared<Songs>(*s); part->loading=false; part->more=true; put(id,part); } }
  s->loading=s->more=false; put(id,s); done(); }
void open(const string& id,bool again){ if(!have)return; { Lock l(mx); auto i=songs_.find(id); if((i!=songs_.end()&&i->second->ok&&!i->second->loading&&!again)||!loading_.insert(id).second)return; if(i==songs_.end()||!i->second->ok)songs_[id]=std::make_shared<Songs>(); } unsigned ses=session; lib.post([id,ses]{ readSongs(id,ses); },true); }
static ULONGLONG listsAt=0; static std::atomic<bool> listsBusy{false};
static const List* listBy(const string& uri){ if(st.lists)for(auto&p:*st.lists)if(p.uri==uri)return &p; return 0; } // with mx held
static void readLists(unsigned ses){
  auto v=std::make_shared<vector<List>>(); string o,me; { Lock l(mx); me=st.me; } int c; if(me.empty()){ c=api(L"GET","/me","",o); if(c==200){ J j=json(o); me=j["id"].s; wstring n=widen(j["display_name"].s); string plan=j["product"].s; if(ses!=session)return; upd([&](State&s){ s.me=me; s.name=n; s.plan=plan; }); } }
  List lk; lk.id="liked"; lk.liked=true; lk.name=L"Liked songs"; lk.uri="spotify:user:"+esc(me)+":collection"; lk.count=-1; if(api(L"GET","/me/tracks?limit=1","",o)==200){ J j=json(o); lk.count=(int)j["total"].n; if(!j["items"].a.empty())lk.snap=std::to_string(lk.count)+" "+j["items"].a[0]["added_at"].s; } v->push_back(lk); { List r; r.id="recent"; r.name=L"Recently played"; r.count=-1; r.recent=true; v->push_back(r); }
  string path="/me/playlists?limit=50"; bool ok=true; for(int page=0;page<40;page++){ c=api(L"GET",path,"",o); if(ses!=session)return; if(c!=200){ ok=false; break; } J j=json(o); for(auto&i:j["items"].a){ if(i["uri"].s.empty())continue; List p; p.id=i["id"].s; p.uri=i["uri"].s; p.name=widen(i["name"].s); if(p.name.empty())p.name=L"Untitled"; p.own=!me.empty()&&i["owner"]["id"].s==me; auto&n=i["items"]["total"].t==J::NUM?i["items"]["total"]:i["tracks"]["total"]; p.count=n.t==J::NUM?(int)n.n:-1; p.art=pick(i["images"],60); p.snap=i["snapshot_id"].s; v->push_back(p); } string next=j["next"].s; size_t q=next.find("/v1/"); if(q==string::npos)break; path=next.substr(q+3); }
  { Lock l(mx); if(ses!=session)return; if(!ok&&(st.lists||v->size()<3)){ st.listsMsg=why(c,L"Your playlists did not load."); listsAt=0; if(!st.lists)st.lists=v; } else { // songs that changed elsewhere, on a phone for example, are read again when next needed
      if(st.lists)for(auto&p:*v)for(auto&q:*st.lists)if(p.id==q.id&&p.snap!=q.snap)songs_.erase(p.id); songs_.erase("recent"); st.lists=v; st.listsMsg=ok?L"":L"Some playlists did not load."; listsAt=tick(); } } songsVer++; popRedraw(); barInvalidate(); }
void refresh(bool now){ if(!have)return; { Lock l(mx); if(!now&&listsAt&&tick()-listsAt<45000)return; } if(listsBusy.exchange(true))return; unsigned ses=session; lib.post([ses]{ readLists(ses); listsBusy=false; },true); }
// While a search is open, the user's own playlists are read one by one so their songs can be found.
void readAll(){ string id; { Lock l(mx); if(!st.lists||!loading_.empty()||tick()<quietUntil)return; for(auto&p:*st.lists)if((p.own||p.liked)&&p.count&&!songs_.count(p.id)){ id=p.id; break; } } if(!id.empty())open(id); }
// ---- search ----
static std::atomic<unsigned> want{0};
void search(const wstring& q){ unsigned id=++want,ses=session; wstring t=q; while(!t.empty()&&iswspace(t.back()))t.pop_back(); if(t.size()<2){ upd([](State&s){ s.found=0; s.searching=false; }); return; } upd([](State&s){ s.searching=true; });
  find.post([id,ses,t]{ for(int i=0;i<7;i++){ if(id!=want)return; Sleep(40); } string o; int c=api(L"GET","/search?type=track,playlist&limit=10&q="+esc(narrow(t)),"",o,false); if(id!=want||ses!=session)return; auto f=std::make_shared<Found>(); f->q=t; if(c!=200)f->msg=why(c,L"The search did not work. Press Enter to try again."); else { J j=json(o); for(auto&x:j["tracks"]["items"].a)if(!x["uri"].s.empty())f->songs.push_back(track(x)); for(auto&p:j["playlists"]["items"].a)if(!p["uri"].s.empty()&&f->lists.size()<4){ List r; r.uri=p["uri"].s; r.id=p["id"].s; r.name=widen(p["name"].s); r.art=pick(p["images"],60); r.count=-1; f->lists.push_back(r); } } upd([&](State&s){ s.found=f; s.searching=false; }); }); }
// ---- what is playing ---- E = inside Barsmith, R = on another Spotify device, seen through the Web API
static const wchar_t* const E=L"own#engine"; static const wchar_t* const R=L"own#remote";
struct Shown{ media::Now n; ULONGLONG at=0; }; static Shown eng,real,rem; // eng is what we show; real is the last thing the player itself reported
struct Ahead{ string uri; ULONGLONG until=0; }; static Ahead ahead; // a song shown before Spotify confirms it; reports about other songs are ignored for that long
static int pendShuffle=-1,pendRepeat=-1; static unsigned modeSeq[2]={0,0}; static std::atomic<unsigned> choice{0}; // choice goes up with everything that decides what plays, so an older request that had to wait knows it no longer counts
struct Jump{ bool on=false; string ctx; int at=0; bool twice=false; Track t; ULONGLONG due=0; bool here=true; }; static Jump jump; static ULONGLONG skipAt=0;
static std::mutex& tMx=*new std::mutex; static std::condition_variable& tCv=*new std::condition_variable; static ULONGLONG pollAt=0; static std::atomic<ULONGLONG> seenAt{0},usedAt{0}; static Last last_;
static void pollIn(int ms){ { Lock l(tMx); ULONGLONG t=tick()+ms; if(!pollAt||t<pollAt)pollAt=t; } tCv.notify_one(); }
static void publish(bool here){ media::Now n; bool on; { Lock l(mx); Shown& s=here?eng:rem; n=s.n; on=n.on; if(on&&n.playing)n.pos+=(tick()-s.at)/1000.0; if(n.len>0)n.pos=std::min(n.pos,n.len); if(here){ if(pendShuffle>=0)n.shuffle=pendShuffle; if(pendRepeat>=0)n.repeat=pendRepeat; } } media::setOwn(here?E:R,on?&n:0); }
// media's repeat is 0 off, 1 the song, 2 the list; Spotify's player counts 0 off, 1 the list, 2 the song
static int flip(int r){ return r==1?2:r==2?1:0; }
static void remember();
static bool arrived(const string& uri,const string& from){ if(ahead.uri.empty())return true; if(uri==ahead.uri||from==ahead.uri||tick()>ahead.until){ ahead=Ahead(); return true; } return false; }
static void know(const string& ctx){ string id; { Lock l(mx); auto p=listBy(ctx); if(p&&(p->own||p->liked)&&!songs_.count(p->id))id=p->id; } if(!id.empty())open(id); }
static bool wantInside(){ return cfg.spInside&&may("streaming"); }
static bool inside(){ if(!wantInside())return false; auto s=engine::status(); return s!=engine::FAILED; }
static void wake(){ usedAt=tick(); if(wantInside()&&engine::status()==engine::OFF)engine::start(cfg.spVolume/100.0); }
// ---- choosing what plays ----
struct Ask{ string ctx,uri; int at=-1; bool shuffle=false,last=false,here=true; vector<string> uris; };
static string device(){ for(int k=0;k<16;k++){ string o; if(api(L"GET","/me/player/devices","",o)==200){ J j=json(o); string any,pc; for(auto&d:j["devices"].a){ if(d["is_restricted"].n)continue; if(d["is_active"].n)return d["id"].s; if(any.empty())any=d["id"].s; if(d["type"].s=="Computer")pc=d["id"].s; } if(!pc.empty())return pc; if(!any.empty()&&k>5)return any; } else return ""; if(k==0){ say(L"Starting Spotify...");
#ifndef BARSMITH_DEMO
      ShellExecuteW(0,0,L"spotify:",0,0,SW_SHOWMINNOACTIVE);
#endif
    } Sleep(900); } return ""; }
static string quoted(const string& s){ string o="\""; for(char c:s){ if(c=='"'||c=='\\')o+='\\'; if((unsigned char)c>=32)o+=c; } return o+"\""; }
static bool waitState(int ms,std::function<bool()> ok){ Lock l(mx); return stateCv.wait_for(l,std::chrono::milliseconds(ms),ok); }
// Shuffle and repeat go out one at a time, each once the player shows the one before: Spotify answers before the player has changed, and one sent too soon can be undone by the other.
static bool setMode(bool shuffle,int v,const string& dev,bool here){ string o; const char* names[]={"off","context","track"}; int c=api(L"PUT",shuffle?string("/me/player/shuffle?state=")+(v?"true":"false")+(dev.empty()?"":"&device_id="+esc(dev)):string("/me/player/repeat?state=")+names[v]+(dev.empty()?"":"&device_id="+esc(dev)),"",o); bool ok=c>=200&&c<300; if(ok&&here)waitState(2000,[&]{ return !real.n.on||(shuffle?real.n.shuffle==(v!=0):flip(real.n.repeat)==v); }); return ok; }
static void failed(){ { Lock l(mx); ahead=Ahead(); eng=real; } publish(true); pollIn(300); }
static void send(Ask a){ unsigned mine=++choice; { Lock l(mx); jump=Jump(); } bool in=a.here&&inside(); if(in)wake(); usedAt=tick(); 
  ctl.post([a,mine,in]{ if(mine!=choice)return; string dev; bool here=in;
    if(here){ if(engine::status()!=engine::READY)say(L"Starting the player..."); for(int i=0;i<150&&mine==choice;i++){ auto s=engine::status(); if(s==engine::READY||s==engine::FAILED||s==engine::OFF)break; Sleep(100); } if(mine!=choice)return; dev=engine::status()==engine::READY?engine::device():""; if(dev.empty()){ here=false; if(!engine::message().empty())say(engine::message()); { Lock l(mx); ahead=Ahead(); eng=real=Shown(); } publish(true); } }
    if(a.shuffle&&here)setMode(true,1,dev,false);
    string body="{"; if(!a.uris.empty()){ body+="\"uris\":["; for(size_t i=0;i<a.uris.size();i++)body+=(i?",":"")+quoted(a.uris[i]); body+="],\"offset\":{\"position\":"+std::to_string(std::max(0,a.at))+"}"; } else { body+="\"context_uri\":"+quoted(a.ctx); if(!a.uri.empty())body+=",\"offset\":{\"uri\":"+quoted(a.uri)+"}"; else if(a.at>=0)body+=",\"offset\":{\"position\":"+std::to_string(a.at)+"}"; } body+="}";
    if(mine!=choice)return; string o,q=dev.empty()?"":"?device_id="+esc(dev); int c=api(L"PUT","/me/player/play"+q,body,o); if(here&&c==404){ Sleep(800); if(mine!=choice)return; c=api(L"PUT","/me/player/play"+q,body,o); }
    if(a.last&&c>=400&&c<500&&c!=404&&c!=429)c=api(L"PUT","/me/player/play"+q,"{\"context_uri\":"+quoted(a.ctx)+"}",o); // the song may have left the playlist since
    if(!here&&(c==404||c==403)&&mine==choice){ string d=device(); if(d.empty()){ say(L"Open Spotify on this laptop first"); return; } dev=d; q="?device_id="+esc(d); c=api(L"PUT","/me/player/play"+q,body,o); }
    if(mine!=choice)return; if(c<200||c>=300){ say(why(c,L"Spotify could not play that")); failed(); return; } upd([](State&s){ if(s.msg==L"Starting the player..."||s.msg==L"Starting Spotify...")s.msg=L""; });
    if(a.shuffle){ if(here)waitState(3000,[&]{ return real.n.on&&real.n.ctx==a.ctx; }); else Sleep(400); bool has=false; { Lock l(mx); has=here&&real.n.shuffle; } if(mine==choice&&!has&&!setMode(true,1,dev,here))say(L"Shuffle did not turn on"); }
    if(!here){ pollIn(350); media::selectSpotify(); } }); }
static void showAhead(bool here,const Track& t,const string& ctx){ { Lock l(mx); Shown& s=here?eng:rem; auto&n=s.n; n.on=n.playing=n.hold=true; n.own=n.spotify=n.canNext=n.canPrev=n.canSeek=true; n.source=L"Spotify"; n.app=L"barsmith"; if(here)n.vol=cfg.spVolume/100.f; n.title=t.title; n.artist=t.artist; n.uri=t.uri; n.from=""; n.ctx=ctx; n.img=t.img.empty()?t.art:t.img; n.pos=0; n.len=t.ms/1000.0; s.at=tick(); ahead.uri=t.uri; ahead.until=tick()+(engine::status()==engine::READY||!here?5000:16000); } publish(here); }
static void start(Ask a,const Track* t){ bool here=a.here&&inside(); a.here=here; bool seen; { Lock l(mx); seen=rem.n.on; } if((here||seen)&&t&&!t->uri.empty())showAhead(here,*t,a.ctx); if(here)media::select(E); send(a); }
void play(const List& p,int at,bool shuffle){ Ask a; a.ctx=p.uri; auto s=songs(p.id); if(shuffle){ // Spotify itself always starts a shuffle on the first song, so a random one is picked here
    a.shuffle=true; vector<int> can; if(s&&s->ok&&!s->more)for(size_t i=0;i<s->items.size();i++)if(!s->items[i].uri.empty())can.push_back((int)i); static std::mt19937 rng{std::random_device{}()}; if(!can.empty())at=can[rng()%can.size()]; else at=p.count>0?(int)(rng()%p.count):-1; }
  const Track* t=s&&at>=0&&at<(int)s->items.size()?&s->items[at]:0; if(p.recent){ if(!s)return; for(size_t i=0;i<s->items.size();i++)a.uris.push_back(s->items[i].uri); a.at=at; a.ctx=""; } else if(t&&p.liked)a.uri=t->uri; else a.at=std::max(at,0); if(at<0&&shuffle)a.at=-1; start(a,t); }
void play(const Track& t){ Ask a; a.ctx=t.album; if(t.album.empty())a.uris={t.uri}; else a.uri=t.uri; start(a,&t); }
Last last(){ Lock l(mx); return last_; }
void resumeLast(){ Last l=last(); if(l.uri.empty())return; Ask a; a.ctx=l.uri; if(l.song.uri.empty())a.at=0; else { a.uri=l.song.uri; a.last=true; } start(a,l.song.uri.empty()?0:&l.song); }
// ---- buttons ----
// The song one place on, when that is certain: the list is loaded, nothing is shuffled, and the current song is in it once (or is one a burst of presses has come to).
static bool neighbour(bool here,int step,Jump& j){ const auto&n=(here?eng:rem).n; if(!n.on||n.shuffle||(here&&pendShuffle==1)||n.repeat==1)return false; auto p=listBy(n.ctx); if(!p)return false; auto f=songs_.find(p->id); if(f==songs_.end()||f->second->more||f->second->loading)return false; auto&v=f->second->items; int N=(int)v.size(),at=-1; if(jump.on&&jump.ctx==n.ctx)at=jump.at; else for(int i=0;i<N;i++)if(!v[i].uri.empty()&&(v[i].uri==n.uri||v[i].uri==n.from)){ if(at>=0)return false; at=i; } if(at<0)return false;
  for(int k=0;k<N;k++){ at+=step; if(n.repeat==2)at=(at%N+N)%N; if(at<0||at>=N)return false; if(!v[at].uri.empty()){ j.on=true; j.ctx=n.ctx; j.at=at; j.t=v[at]; j.here=here; int c=0; for(auto&t:v)c+=t.uri==j.t.uri; j.twice=c>1; return true; } } return false; }
static void simple(const wchar_t* verb,const string& path){ ctl.post([=]{ string o; int c=api(verb,path,"",o); if(c<200||c>=300)say(why(c,c==404?L"Nothing is playing on Spotify":L"Spotify did not allow that")); pollIn(350); }); }
// The first press goes straight to Spotify. Presses that follow quickly show each song at once, and one jump goes to the last of them when they stop.
static void skip(bool here,int step){ Jump j; bool nb,burst,open; { Lock l(mx); ULONGLONG t=tick(); burst=jump.on||t-skipAt<400; skipAt=t; nb=neighbour(here,step,j); open=jump.on; if(nb&&burst){ j.due=t+300; jump=j; } else if(open)jump.due=t+300; }
  if(nb&&burst){ ++choice; showAhead(here,j.t,j.ctx); tCv.notify_one(); return; } if(open){ tCv.notify_one(); return; } ++choice; if(here){ if(step>0)engine::next(); else engine::prev(); } else simple(L"POST",step>0?"/me/player/next":"/me/player/previous"); if(nb)showAhead(here,j.t,j.ctx); }
static void mode(bool here,bool shuffle,int v){ unsigned id; { Lock l(mx); id=++modeSeq[shuffle?0:1]; if(here)(shuffle?pendShuffle:pendRepeat)=v; }
  ctl.post([=]{ { Lock l(mx); if(id!=modeSeq[shuffle?0:1])return; } int raw=shuffle?v:flip(v); bool ok=setMode(shuffle,raw,here?engine::device():"",here); bool mine; { Lock l(mx); mine=id==modeSeq[shuffle?0:1]; if(mine)(shuffle?pendShuffle:pendRepeat)=-1; } if(!ok&&mine)say(shuffle?L"Shuffle did not change":L"Repeat did not change"); if(here&&mine)publish(true); if(!here)pollIn(300); }); }
static std::atomic<int> volWant{-1};
void volume(float v,bool here){ v=std::max(0.f,std::min(1.f,v)); if(here){ cfg.spVolume=(int)roundf(v*100); { Lock l(mx); eng.n.vol=v; } engine::volume(v); media::showVolume(E,v); cfgSaveSoon(); return; }
  { Lock l(mx); rem.n.vol=v; } media::showVolume(R,v); if(volWant.exchange((int)roundf(v*100))>=0)return; ctl.post([]{ Sleep(60); int w=volWant.exchange(-1); if(w<0)return; string o; int c=api(L"PUT","/me/player/volume?volume_percent="+std::to_string(w),"",o); if(c==403)say(L"That device sets its own volume"); }); } // a drag sends only the newest value
void control(const wstring& key,Op op,double v){ bool here=key==E; usedAt=tick(); if(op==TOGGLE||op==SEEK){ Lock l(mx); if(op==TOGGLE&&jump.on){ jump=Jump(); ahead=Ahead(); } } // media:: has shown the change already
  { Lock l(mx); Shown& s=here?eng:rem; if(op==TOGGLE){ if(s.n.playing)s.n.pos+=(tick()-s.at)/1000.0; s.at=tick(); s.n.playing=v!=0; } if(op==SEEK){ s.n.pos=v; s.at=tick(); } if(op==SHUFFLE&&!here)s.n.shuffle=v!=0; if(op==REPEAT&&!here)s.n.repeat=(int)v; }
  if(op==TOGGLE){ ++choice; if(here){ if(v!=0)engine::resume(); else engine::pause(); } else simple(L"PUT",v!=0?"/me/player/play":"/me/player/pause"); }
  else if(op==NEXT)skip(here,1); else if(op==PREV){ double p; { Lock l(mx); Shown& s=here?eng:rem; p=s.n.pos+(s.n.playing?(tick()-s.at)/1000.0:0); if(jump.on)p=0; } if(p>=3){ ++choice; if(here)engine::prev(); else simple(L"POST","/me/player/previous"); } else skip(here,-1); }
  else if(op==SEEK){ if(here)engine::seek(v); else simple(L"PUT","/me/player/seek?position_ms="+std::to_string((long long)(v*1000))); }
  else mode(here,op==SHUFFLE,(int)v); }
void queue(const Track& t){ string u=t.uri; ctl.post([u]{ string o,d; { Lock l(mx); if(eng.n.on)d=engine::device(); } int c=api(L"POST","/me/player/queue?uri="+esc(u)+(d.empty()?"":"&device_id="+esc(d)),"",o); say(c>=200&&c<300?wstring(L"Added to your queue"):c==404?wstring(L"Play something first, then add to the queue"):why(c,L"That song could not be queued")); }); }
// ---- adding the song that is playing to a playlist ---- offered when one of the user's playlists has ended and Spotify carried on with songs of its own choice
bool addTo(const media::Now& n,List& out){ if(n.uri.empty()||n.ctx.empty())return false; Lock l(mx); auto p=listBy(n.ctx); if(!p||!p->own)return false; auto f=songs_.find(p->id); if(f==songs_.end()||!f->second->ok||f->second->more||f->second->loading)return false; for(auto&t:f->second->items)if(t.uri==n.uri||(!n.from.empty()&&t.uri==n.from))return false; out=*p; return true; }
void add(const List& p,const media::Now& n){ if(!may(p.own?"playlist-modify-private":"")){ say(L"Allow adding songs in your browser"); connect(); return; } Track t; t.uri=n.uri; t.title=n.title; t.artist=n.artist; t.ms=(int)(n.len*1000); t.img=t.art=n.img; t.key=fold(t.title+L" "+t.artist); unsigned ses=session;
  ctl.post([=]{ string o,b="{\"uris\":["+quoted(t.uri)+"]}"; int c=api(L"POST","/playlists/"+p.id+"/items",b,o); if(c==404)c=api(L"POST","/playlists/"+p.id+"/tracks",b,o); if(ses!=session)return; if(c<200||c>=300){ say(why(c,L"That song could not be added")); return; } string snap=json(o)["snapshot_id"].s;
    { Lock l(mx); auto f=songs_.find(p.id); if(f!=songs_.end()){ auto s=std::make_shared<Songs>(*f->second); s->items.push_back(t); f->second=s; } if(st.lists){ auto v=std::make_shared<vector<List>>(*st.lists); for(auto&q:*v)if(q.id==p.id){ if(q.count>=0)q.count++; if(!snap.empty())q.snap=snap; } st.lists=v; } } songsVer++; say(L"Added to "+p.name); }); }
// ---- another device ----
static void poll(){ string o; int c=api(L"GET","/me/player","",o,false); if(c!=200&&c!=204)return; J j=c==200?json(o):J(); bool ours=!engine::device().empty()&&j["device"]["id"].s==engine::device(); const J& i=j["item"]; string ctx;
  { Lock l(mx); auto&n=rem.n; if(i.t!=J::OBJ||ours){ rem=Shown(); } else { Track t=track(i); string from=i["linked_from"]["uri"].s; if(!arrived(i["uri"].s,from))return; n=media::Now(); n.on=n.own=n.spotify=n.canNext=n.canPrev=n.canSeek=true; n.app=L"barsmith"; n.playing=j["is_playing"].n!=0; n.uri=i["uri"].s; n.from=from; ctx=n.ctx=j["context"]["uri"].s; n.title=t.title; n.artist=t.artist; n.album=widen(i["album"]["name"].s); n.img=t.img; n.pos=j["progress_ms"].n/1000; n.len=t.ms/1000.0; n.shuffle=j["shuffle_state"].n!=0; string r=j["repeat_state"].s; n.repeat=r=="track"?1:r=="context"?2:0; n.device=widen(j["device"]["name"].s); n.source=n.device.empty()?L"Spotify":n.device; if(j["device"]["supports_volume"].t!=J::BOOL||j["device"]["supports_volume"].n)n.vol=j["device"]["volume_percent"].t==J::NUM?(float)j["device"]["volume_percent"].n/100:-1; rem.at=tick(); } }
  publish(false); if(!ctx.empty())know(ctx); remember(); }
// Windows says what the Spotify app is playing, but not from which playlist, nor how loud. The Web API does.
void enrich(media::Now& n){ static wstring asked; if(!have)return; bool ask=false; { Lock l(mx); auto&r=rem.n; if(r.on&&r.title==n.title){ n.uri=r.uri; n.from=r.from; n.ctx=r.ctx; n.vol=r.vol; n.device=r.device; } else if(asked!=n.title){ asked=n.title; ask=true; } } if(ask)pollIn(250); }
void watch(){ ULONGLONG t=tick(),was=seenAt.exchange(t); if(t-was>1500){ wake(); refresh(false); pollIn(0); } }
static void ticker(){ for(;;){ bool due=false; Jump j; { Lock l(tMx); ULONGLONG t=tick(),w=t+30000; if(pollAt)w=std::min(w,pollAt); { Lock k(mx); if(jump.on)w=std::min(w,jump.due); if(!ahead.uri.empty())w=std::min(w,ahead.until+1); } if(w>t)tCv.wait_for(l,std::chrono::milliseconds(w-t)); if(pollAt&&tick()>=pollAt){ pollAt=0; due=true; } }
    { Lock l(mx); if(jump.on&&tick()>=jump.due){ j=jump; jump=Jump(); } } if(j.on){ Ask a; a.here=j.here; a.ctx=j.ctx; if(j.twice)a.at=j.at; else a.uri=j.t.uri; send(a); }
    { bool late; { Lock l(mx); late=!jump.on&&!ahead.uri.empty()&&tick()>ahead.until; if(late){ ahead=Ahead(); eng=real; } } if(late){ publish(true); pollIn(0); } } // Spotify never confirmed it, so show what is really playing
    if(!have)continue; bool e,playing; double left=1e9; { Lock l(mx); e=eng.n.on; playing=rem.n.on&&rem.n.playing; if(playing&&rem.n.len>0)left=rem.n.len-rem.n.pos-(tick()-rem.at)/1000.0; } bool look=tick()-seenAt<2500;
    if(due){ if(!e&&tick()>=quietUntil)poll(); if(look&&!e)pollIn(4000); else if(playing&&!e)pollIn((int)(std::max(1.0,std::min(20.0,left+.6))*1000)); }
    // nothing has played here for a while: give the memory back
    if(engine::status()!=engine::OFF&&!look){ bool busy; { Lock l(mx); busy=eng.n.on&&eng.n.playing; } if(busy)usedAt=tick(); else if(tick()-usedAt>20*60000){ engine::stop(); { Lock l(mx); eng=real=Shown(); } publish(true); } } } }
// ---- the playlist that played last ---- so the play button can carry on after a restart
static wstring lastFile(){ return dataDir()+L"\\spotify-last.txt"; }
static void remember(){ string out; { Lock l(mx); const auto&n=eng.n.on?eng.n:rem.n; if(!n.on||n.ctx.empty())return; auto p=listBy(n.ctx); if(!p)return; Last q; q.uri=p->uri; q.name=p->name; q.art=p->liked?"":p->art; auto f=songs_.find(p->id); bool in=true; if(f!=songs_.end()&&f->second->ok&&!f->second->more&&!f->second->loading){ in=false; for(auto&t:f->second->items)if(!t.uri.empty()&&(t.uri==n.uri||t.uri==n.from)){ in=true; q.song=t; q.song.img=n.img; break; } } else { q.song.uri=n.uri; q.song.title=n.title; q.song.artist=n.artist; q.song.ms=(int)(n.len*1000); q.song.img=q.song.art=n.img; } if(!in)q.song=last_.uri==q.uri?last_.song:Track(); if(q.uri==last_.uri&&q.song.uri==last_.song.uri&&q.name==last_.name)return; last_=q; out=q.uri+"\n"+narrow(q.name)+"\n"+q.art+"\n"+q.song.uri+"\n"+narrow(q.song.title)+"\n"+narrow(q.song.artist)+"\n"+q.song.img+"\n"+std::to_string(q.song.ms)+"\n"; }
  HANDLE h=CreateFileW(lastFile().c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); if(h!=INVALID_HANDLE_VALUE){ DWORD w; WriteFile(h,out.data(),(DWORD)out.size(),&w,0); CloseHandle(h); } }
static void loadLast(){ HANDLE h=CreateFileW(lastFile().c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE)return; char b[8192]; DWORD n=0; ReadFile(h,b,sizeof b,&n,0); CloseHandle(h); vector<string> v; string t; for(DWORD i=0;i<n;i++){ if(b[i]=='\n'){ v.push_back(t); t=""; } else t+=b[i]; } if(v.size()<8||v[0].compare(0,8,"spotify:"))return; Lock l(mx); last_.uri=v[0]; last_.name=widen(v[1]); last_.art=v[2]; last_.song.uri=v[3]; last_.song.title=widen(v[4]); last_.song.artist=widen(v[5]); last_.song.img=last_.song.art=v[6]; last_.song.ms=atoi(v[7].c_str()); }
// ---- covers ----
struct Pic{ PixP p; ULONGLONG used=0,retry=0; bool busy=false; }; static std::map<string,Pic>& art=*new std::map<string,Pic>; static std::mutex& artMx=*new std::mutex;
PixP cover(const string& url){ if(url.empty())return 0; { Lock l(artMx); ULONGLONG t=tick(); auto&a=art[url]; a.used=t; if(a.p||a.busy||t<a.retry)return a.p; a.busy=true; if(art.size()>700){ vector<ULONGLONG> u; for(auto&i:art)u.push_back(i.second.used); std::nth_element(u.begin(),u.begin()+200,u.end()); ULONGLONG old=u[200]; for(auto i=art.begin();i!=art.end();)if(i->second.used<old&&!i->second.busy)i=art.erase(i); else ++i; } }
  pics.post([url]{ PixP p; size_t a=url.find("://"); a=a==string::npos?0:a+3; size_t b=url.find('/',a); if(b!=string::npos){ wstring host=widen(url.substr(a,b-a)); auto ends=[&](const wchar_t* d){ wstring e=d; return host.size()>=e.size()&&host.compare(host.size()-e.size(),e.size(),e)==0; }; bool ok=url.compare(0,8,"https://")==0&&(ends(L".scdn.co")||ends(L".spotifycdn.com"));
#ifdef BARSMITH_DEMO
      ok=true;
#endif
      string o; if(ok&&call(L"GET",host,url.substr(b),"","",o)==200&&o.size()>60)p=gfx::loadImage(o.data(),o.size(),128); }
    { Lock l(artMx); auto&x=art[url]; x.p=p; x.busy=false; x.retry=tick()+30000; } if(p){ popRedraw(); barInvalidate(); } },true); return 0; }
// ---- sign-in ----
static string b64(const BYTE* d,size_t n){ static const char* T="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"; string o; for(size_t i=0;i<n;i+=3){ unsigned v=d[i]<<16|(i+1<n?d[i+1]<<8:0)|(i+2<n?d[i+2]:0); o+=T[v>>18&63]; o+=T[v>>12&63]; if(i+1<n)o+=T[v>>6&63]; if(i+2<n)o+=T[v&63]; } return o; }
static string rnd(int n){ vector<BYTE> b(n); if(BCryptGenRandom(0,b.data(),n,BCRYPT_USE_SYSTEM_PREFERRED_RNG))return ""; return b64(b.data(),n); }
static string sha(const string& s){ BYTE h[32]={}; BCRYPT_ALG_HANDLE a=0; BCRYPT_HASH_HANDLE x=0; if(!BCryptOpenAlgorithmProvider(&a,BCRYPT_SHA256_ALGORITHM,0,0)){ if(!BCryptCreateHash(a,&x,0,0,0,0,0)){ BCryptHashData(x,(PUCHAR)s.data(),s.size(),0); BCryptFinishHash(x,h,32,0); BCryptDestroyHash(x);} BCryptCloseAlgorithmProvider(a,0);} return b64(h,32); }
static string arg(const string& q,const char* k){ string n=string(k)+"="; size_t p=0; while(p<q.size()){ size_t e=q.find('&',p); if(e==string::npos)e=q.size(); if(!q.compare(p,n.size(),n)){ string v=q.substr(p+n.size(),e-p-n.size()),o; for(size_t i=0;i<v.size();i++){ if(v[i]=='%'&&i+2<v.size()){ o+=(char)strtoul(v.substr(i+1,2).c_str(),0,16); i+=2; } else o+=v[i]=='+'?' ':v[i]; } return o; } p=e+1; } return ""; }
static void forget(){ session++; ++want; ++choice; { Lock l(mx); wstring m=st.msg; ULONGLONG at=st.msgAt; bool sg=st.signing; st=State(); st.msg=m; st.msgAt=at; st.signing=sg; songs_.clear(); loading_.clear(); listsAt=0; eng=real=rem=Shown(); ahead=Ahead(); jump=Jump(); pendShuffle=pendRepeat=-1; } songsVer++; media::setOwn(E,0); media::setOwn(R,0); }
void connect(){ string id=narrow(cfg.spotifyId); if(id.size()!=32||id.find_first_not_of("0123456789abcdefABCDEF")!=string::npos){ say(L"A Client ID is 32 letters and numbers. Copy it again from Spotify."); return; } if(signing.exchange(true))return; upd([](State&s){ s.msg=L""; s.signing=true; });
  std::thread([id]{ string ver=rnd(64),state=rnd(16),code,err; const string redir="http://127.0.0.1:"+std::to_string(PORT)+"/callback"; WSADATA wd; WSAStartup(MAKEWORD(2,2),&wd); SOCKET ls=socket(AF_INET,SOCK_STREAM,0); sockaddr_in a={}; a.sin_family=AF_INET; a.sin_port=htons(PORT); a.sin_addr.s_addr=htonl(INADDR_LOOPBACK); BOOL ex=TRUE; setsockopt(ls,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char*)&ex,sizeof ex);
    if(ls==INVALID_SOCKET||ver.empty()||state.empty()||bind(ls,(sockaddr*)&a,sizeof a)||listen(ls,4))err="Another program is in the way. Restart your laptop and try again.";
    else { string url="https://accounts.spotify.com/authorize?response_type=code&client_id="+id+"&scope="+esc(SCOPES)+"&code_challenge_method=S256&code_challenge="+sha(ver)+"&state="+state+"&redirect_uri="+esc(redir);
#ifdef BARSMITH_DEMO
      { FILE* f=fopen("C:\\auth.txt","w"); if(f){ fputs(url.c_str(),f); fclose(f);} }
#else
      CoInitializeEx(0,COINIT_APARTMENTTHREADED); ShellExecuteW(0,0,widen(url).c_str(),0,0,SW_SHOWNORMAL);
#endif
      ULONGLONG end=tick()+300000; while(code.empty()&&err.empty()){ if(tick()>end){ err="Sign-in timed out"; break; } if(!signing){ err="Sign-in was cancelled"; break; } fd_set r; FD_ZERO(&r); FD_SET(ls,&r); timeval tv={0,300000}; if(select(0,&r,0,0,&tv)<=0)continue; SOCKET c=accept(ls,0,0); if(c==INVALID_SOCKET)continue; DWORD to=3000; setsockopt(c,SOL_SOCKET,SO_RCVTIMEO,(char*)&to,sizeof to); string rq; char b[2048]; int n; while(rq.find("\r\n\r\n")==string::npos&&rq.size()<16384&&(n=recv(c,b,sizeof b,0))>0)rq.append(b,n);
        bool good=false; if(!rq.compare(0,14,"GET /callback?")){ string q=rq.substr(14,rq.find(' ',14)-14); if(arg(q,"state")==state){ code=arg(q,"code"); if(code.empty())err="Sign-in was cancelled"; else good=true; } } string page=string("<!doctype html><meta charset=utf-8><title>Barsmith</title><body style=\"font:18px Segoe UI,sans-serif;background:#15171c;color:#f4f6fa;display:grid;place-items:center;height:90vh\"><p>")+(good?"Spotify is connected. You can close this tab.":"Nothing to see here. Go back to Barsmith.")+"</p>"; string rs="HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\nContent-Length: "+std::to_string(page.size())+"\r\n\r\n"+page; ::send(c,rs.data(),rs.size(),0); shutdown(c,SD_SEND); closesocket(c); } }
    if(ls!=INVALID_SOCKET)closesocket(ls); WSACleanup(); bool good=!code.empty(); if(good){ Lock l(tokMx); good=token("grant_type=authorization_code&code="+esc(code)+"&redirect_uri="+esc(redir)+"&client_id="+id+"&code_verifier="+ver,false); if(!good)err="Spotify did not accept the sign-in. Check the Client ID and the redirect address."; }
    signing=false; if(good){ string sc=get().scopes; bool was=engine::status()!=engine::OFF; if(was)engine::stop(); forget(); upd([&](State&s){ s.on=true; s.scopes=sc; s.signing=false; }); refresh(true); wake(); pollIn(0); } else { upd([](State&s){ s.signing=false; }); say(widen(err)); } barInvalidate(); }).detach(); }
void cancel(){ signing=false; }
void disconnect(){ have=false; forget(); upd([](State&s){ s.msg=L""; }); { Lock l(mx); last_=Last(); } DeleteFileW(lastFile().c_str()); std::thread([]{ engine::stop(); Lock l(tokMx); keep(""); access_=""; until=0; have=false; }).detach(); barInvalidate(); }
void useInside(bool on){ if(!on){ bool e; { Lock l(mx); e=eng.n.on; eng=real=Shown(); ahead=Ahead(); } if(e)publish(true); std::thread([]{ engine::stop(); }).detach(); } else std::thread([]{ engine::stop(); if(cfg.spInside)wake(); }).detach(); }
Player player(){ Player p; auto s=engine::status(); p.allowed=may("streaming"); p.wanted=cfg.spInside!=0; p.failed=s==engine::FAILED; p.starting=s==engine::STARTING||s==engine::RECONNECTING; p.ready=s==engine::READY; if(p.failed)p.why=engine::message(); return p; }
void quit(){ engine::stop(); }
void start(){ { Lock l(tokMx); refresh_=load(); have=!refresh_.empty()&&!cfg.spotifyId.empty(); } loadLast(); bool on=have; upd([&](State&s){ s.on=on; }); std::thread(ticker).detach(); if(on)lib.post([]{ if(!pass().empty())barInvalidate(); }); } // the first pass also says what this sign-in is allowed to do
const wchar_t* redirect(){ return L"http://127.0.0.1:8917/callback"; }
}
// ---- what the player inside Barsmith asks and tells ----
namespace engine {
std::string token(bool renew){ return spotify::pass(renew); }
void onStatus(){ using namespace spotify; auto s=status(); if(s==OFF||s==FAILED){ bool was; { Lock l(mx); was=eng.n.on; eng=real=Shown(); } if(was)publish(true); } stateCv.notify_all(); popRedraw(); }
void onTrouble(const std::wstring& t){ spotify::say(t); }
void onPlaying(const Playing& p){ using namespace spotify; bool gone; { Lock l(mx); gone=p.active&&rem.n.on; if(gone)rem=Shown(); } if(gone)publish(false); /* an account plays in one place at a time */ { Lock l(mx); Shown x; if(p.active){ auto&n=x.n; n.on=n.own=n.spotify=n.canNext=n.canPrev=n.canSeek=true; n.app=L"barsmith"; n.source=L"Spotify"; n.playing=!p.paused; n.shuffle=p.shuffle; n.repeat=flip(p.repeat); n.title=p.title; n.artist=p.artist; n.album=p.album; n.uri=p.uri; n.from=p.from; n.ctx=p.ctx; n.img=p.img; n.pos=p.pos; n.len=p.dur; n.vol=cfg.spVolume/100.f; x.at=tick(); }
    real=x; stateCv.notify_all(); if(!ahead.uri.empty()&&!(p.active&&arrived(p.uri,p.from)))return; eng=x; }
  publish(true); if(p.active){ know(p.ctx); remember(); } else pollIn(300); }
}
