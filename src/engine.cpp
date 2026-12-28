// Plays Spotify inside Barsmith: a WebView2 that is never shown runs Spotify's Web Playback SDK, which decrypts and plays
// the audio itself; Barsmith never sees it. Approach from Aux, MIT, (c) 2026 ahizechi (https://github.com/ahizechi/Aux).
// Finding the installed runtime without WebView2Loader.dll follows webview/webview (MIT).
//
// Everything about the web view happens on one thread. Other threads leave their wishes in a Run, under the lock, and wake
// it. WebView2's callbacks only put things in `inbox`; they are handled from the message loop, never inside a callback.
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "engine.h"
#include "webview2_min.h"
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
using std::string; using std::wstring;

namespace {
using engine::Status;
const wchar_t ORIGIN[]=L"https://barsmith.localhost/";
const wchar_t WINDOW_CLASS[]=L"BarsmithEngine";

// Sound must start without a click in the page, the hidden page must keep playing (no occlusion tracking, no throttling),
// and Windows must not list a second media session or give this page the media keys: Barsmith does both itself.
const wchar_t BROWSER_ARGS[]=L"--autoplay-policy=no-user-gesture-required --disk-cache-size=16777216 "
  L"--disable-features=HardwareMediaKeyHandling,MediaSessionService,msSmartScreenProtection,msEdgeShoppingAssistant,msWebOOUI,msPdfOOUI,"
  L"msImplicitSignin,CalculateNativeWinOcclusion "
  L"--disable-background-media-suspend --disable-renderer-backgrounding --disable-background-timer-throttling --no-pings";

const wchar_t NO_RUNTIME[]=L"Microsoft Edge WebView2 is not installed, so songs play through the Spotify app instead.";
const wchar_t KEEPS_STOPPING[]=L"The player keeps stopping. Try again in a moment.";
const wchar_t CANT_START[]=L"Microsoft Edge WebView2 couldn\u2019t start, so songs play through the Spotify app instead.";

// The page, served from memory. It holds the access token only in memory, and only asks the host for it.
const char PAGE[]=R"page(<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>Barsmith player</title></head><body><script>
'use strict';
const send = m => window.chrome.webview.postMessage(JSON.stringify(m));
const sleep = ms => new Promise(r => setTimeout(r, ms));
const RETRY = 2000, AUTH_TRIES = 4, RELOAD = 15000;
let player = null, device = null, volume = 0.5, last = null, over = false, refusals = 0, timer = 0, choice = 0;

// The slider is a position (0 to 1); the player takes a linear gain, which hearing doesn't follow. Each step is the same
// change in loudness instead, over 60 dB: 1% is -59 dB, 50% is -30 dB, 100% is full volume.
const gain = v => v <= 0 ? 0 : Math.pow(10, 3 * (Math.min(1, v) - 1));
// Nothing more can work until the engine is started again.
const fail = msg => { if (over) return; over = true; send({ t: 'failed', msg }); };

// ---- Tokens: asked of the host, one request at a time ----
let asking = null, answer = null, refused = false;
function askToken() {
  if (asking) return asking;
  const renew = refused;
  send({ t: 'token', renew });
  asking = new Promise(r => answer = r).then(v => { asking = null; if (v && renew) refused = false; return v; });
  return asking;
}
// The player waits for as long as this takes: being offline or not signed in may pass.
async function playerToken(cb) {
  for (let wait = RETRY; !over; wait = Math.min(wait * 2, 30000)) {
    const v = await askToken();
    if (v && !refused) { cb(v); return; }
    if (!v) await sleep(wait);
  }
}

// ---- Player ----
function load() {
  const sc = document.createElement('script');
  sc.src = 'https://sdk.scdn.co/spotify-player.js';
  sc.onerror = () => { sc.remove(); setTimeout(load, RELOAD); };
  document.body.appendChild(sc);
}
async function connect() {
  let ok = false;
  try { ok = await player.connect(); } catch (_) {}
  if (!ok && !timer) again(RELOAD); // it didn't connect and gave no reason
}
function again(ms) {
  clearTimeout(timer);
  timer = setTimeout(() => { timer = 0; if (!device && !over) connect(); }, ms);
}
window.onSpotifyWebPlaybackSDKReady = () => {
  if (player) return;
  player = new Spotify.Player({ name: 'Barsmith', volume: gain(volume), getOAuthToken: playerToken });
  const on = (e, f) => player.addListener(e, f);
  on('ready', ({ device_id }) => { device = device_id; refusals = 0; send({ t: 'ready', id: device_id }); });
  on('not_ready', () => { device = null; send({ t: 'away' }); });
  on('initialization_error', e => fail('This PC can\u2019t run Spotify\u2019s player: ' + e.message));
  // Its token was turned down: it connects again with a new one, unless it still works.
  on('authentication_error', () => {
    refused = true;
    if (device) return;
    if (++refusals >= AUTH_TRIES) { fail('Spotify won\u2019t let the player sign in.'); return; }
    again(RETRY * refusals);
  });
  on('account_error', () => fail('Spotify Premium is needed to play inside Barsmith.'));
  on('playback_error', e => playFailed(e.message));
  on('autoplay_failed', () => send({ t: 'trouble', msg: 'Windows blocked playback. Press play again.' }));
  on('player_state_changed', s => { last = s; sendState(s); });
  connect();
};
const song = () => last && last.track_window && last.track_window.current_track || null;
// Spotify's player couldn't play a song. It gives no reason, and then goes on to the next song by itself, unless there is
// none or it has failed several times in a row.
async function playFailed(message) {
  const uri = () => song() ? song().uri : '';
  const was = uri(), mine = choice;
  for (const end = Date.now() + 2000; Date.now() < end && uri() === was;) await sleep(50);
  const skipped = uri() && uri() !== was && mine === choice;
  send({ t: 'trouble', msg: message && message !== 'Playback error' ? 'Couldn\u2019t play that: ' + message
    : skipped ? 'Spotify couldn\u2019t play a song, so it skipped it.' : 'Spotify couldn\u2019t play that song.' });
}
// The smallest cover that is at least 128 px, or else the largest.
function cover(images) {
  if (!images || !images.length) return '';
  const sized = images.filter(i => i.width).sort((a, b) => a.width - b.width);
  return (sized.find(i => i.width >= 128) || sized[sized.length - 1] || images[0]).url || '';
}
function sendState(s) {
  const tr = song();
  if (!tr) { send({ t: 'state', active: false }); return; }
  send({ t: 'state', active: true, paused: !!s.paused, shuffle: !!s.shuffle, repeat: s.repeat_mode || 0,
    pos: Math.round(s.position || 0), dur: Math.round(s.duration || tr.duration_ms || 0),
    uri: tr.uri || '', from: (tr.linked_from && tr.linked_from.uri) || '', ctx: (s.context && s.context.uri) || '',
    img: cover(tr.album && tr.album.images), title: tr.name || '', artist: (tr.artists || []).map(a => a.name).join(', '),
    album: (tr.album && tr.album.name) || '' });
}

// ---- Commands from the host ----
async function command(m) {
  if (m.t === 'token') { if (answer) { const f = answer; answer = null; f(m.v); } return; }
  if (m.t === 'init') { volume = m.v / 10000; load(); return; }
  if (m.t === 'volume') { volume = m.v / 10000; if (player) await player.setVolume(gain(volume)); return; }
  if (!player || !song()) return; // nothing is loaded here to act on
  if (m.t !== 'seek') choice++;
  switch (m.t) {
    case 'toggle': player.activateElement(); await player.togglePlay(); break;
    case 'resume': player.activateElement(); await player.resume(); break;
    case 'pause': await player.pause(); break;
    case 'next': await player.nextTrack(); break;
    case 'prev': await player.previousTrack(); break;
    case 'seek': await player.seek(m.ms); break;
  }
}
window.chrome.webview.addEventListener('message', e => { command(e.data).catch(() => {}); });
send({ t: 'hello' });
</script></body></html>)page";

// ---- text ----
string u8(const wstring& s){ if(s.empty())return ""; int n=WideCharToMultiByte(CP_UTF8,0,s.c_str(),(int)s.size(),0,0,0,0); string o(n,0); WideCharToMultiByte(CP_UTF8,0,s.c_str(),(int)s.size(),&o[0],n,0,0); return o; }
wstring wide(const string& s){ if(s.empty())return L""; int n=MultiByteToWideChar(CP_UTF8,0,s.c_str(),(int)s.size(),0,0); wstring o(n,0); MultiByteToWideChar(CP_UTF8,0,s.c_str(),(int)s.size(),&o[0],n); return o; }
// A JSON string, quotes included.
wstring quoted(const wstring& s){
  wstring o=L"\""; static const wchar_t* hex=L"0123456789abcdef";
  for(wchar_t c:s){ if(c==L'"'||c==L'\\'){ o+=L'\\'; o+=c; } else if(c<32){ o+=L"\\u00"; o+=hex[c>>4]; o+=hex[c&15]; } else o+=c; }
  return o+L"\"";
}
// Reads the flat object the page sends: strings, numbers, true, false and null. False when it is anything else.
struct Value{ wstring s; double n=0; bool b=false; };
struct Message{
  std::map<wstring,Value> v;
  const Value& operator[](const wchar_t* k)const{ static const Value& none=*new Value; auto i=v.find(k); return i==v.end()?none:i->second; }
};
bool parse(const wstring& j,Message& out){
  size_t p=0; auto sp=[&]{ while(p<j.size()&&(j[p]==L' '||(j[p]>=9&&j[p]<=13)))p++; };
  auto eat=[&](wchar_t c){ sp(); if(p<j.size()&&j[p]==c){ p++; return true; } return false; };
  auto word=[&](const wchar_t* w){ size_t n=wcslen(w); if(j.compare(p,n,w))return false; p+=n; return true; };
  auto str=[&](wstring& o){
    if(!eat(L'"'))return false;
    while(p<j.size()){
      wchar_t c=j[p++]; if(c==L'"')return true; if(c!=L'\\'){ o+=c; continue; }
      if(p>=j.size())return false;
      switch(c=j[p++]){
        case L'n': o+=L'\n'; break; case L't': o+=L'\t'; break; case L'r': o+=L'\r'; break; case L'b': o+=L'\b'; break; case L'f': o+=L'\f'; break;
        case L'u': { unsigned v=0; if(p+4>j.size())return false;     // a surrogate pair is two of these, which is what UTF-16 wants
          for(int i=0;i<4;i++){ wchar_t h=j[p++]; int d=h>=L'0'&&h<=L'9'?h-L'0':(h|32)>=L'a'&&(h|32)<=L'f'?(h|32)-L'a'+10:-1; if(d<0)return false; v=v*16+d; }
          o+=(wchar_t)v; break; }
        default: o+=c;
      }
    }
    return false;
  };
  if(!eat(L'{'))return false;
  if(!eat(L'}'))for(;;){
    wstring k; Value v; if(!str(k)||!eat(L':'))return false;
    sp(); if(p>=j.size())return false;
    if(j[p]==L'"'){ if(!str(v.s))return false; }
    else if(word(L"true"))v.b=true;
    else if(word(L"false")||word(L"null")){}
    else { wchar_t* e; v.n=wcstod(j.c_str()+p,&e); size_t q=e-j.c_str(); if(q==p||!std::isfinite(v.n))return false; p=q; }
    out.v[k]=std::move(v);
    if(eat(L'}'))break;
    if(!eat(L','))return false;
  }
  sp(); return p==j.size();
}

// ---- COM helpers ----
template<class T> struct Ptr{
  T* p=nullptr;
  Ptr(){} Ptr(T* x):p(x){ if(p)p->AddRef(); } Ptr(const Ptr& o):Ptr(o.p){} ~Ptr(){ if(p)p->Release(); }
  Ptr& operator=(const Ptr& o){ Ptr t(o); std::swap(p,t.p); return *this; }
  void reset(){ Ptr t; std::swap(p,t.p); }
  T** put(){ reset(); return &p; } T* operator->()const{ return p; } operator T*()const{ return p; }
};
// What every object made here has in common. They start with no references; WebView2 (or a Ptr) takes the first one.
template<class I> struct Object : I {
  std::atomic<ULONG> refs{0}; virtual ~Object(){}
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** o)override{ if(!o)return E_POINTER; if(id==IID_IUnknown||id==I::ID){ *o=static_cast<I*>(this); AddRef(); return S_OK; } *o=nullptr; return E_NOINTERFACE; }
  ULONG STDMETHODCALLTYPE AddRef()override{ return ++refs; }
  ULONG STDMETHODCALLTYPE Release()override{ ULONG n=--refs; if(!n)delete this; return n; }
};
template<class I> struct Handler;   // I is one of the ...Handler interfaces; its Invoke calls f
template<class I,class A,class B> struct HandlerOf : Object<I> { std::function<void(A,B*)> f; HRESULT STDMETHODCALLTYPE Invoke(A a,B* b)override{ f(a,b); return S_OK; } };
template<class A,class B> A firstOf(wv::Callback<A,B>*); template<class A,class B> B secondOf(wv::Callback<A,B>*);
template<class I,class F> Ptr<I> handler(F f){ auto* h=new HandlerOf<I,decltype(firstOf((I*)0)),decltype(secondOf((I*)0))>; h->f=f; return Ptr<I>(h); }

HRESULT give(const wchar_t* s,LPWSTR* out){ if(!out)return E_POINTER; *out=nullptr; if(!s)return S_OK; size_t n=(wcslen(s)+1)*sizeof *s; *out=(LPWSTR)CoTaskMemAlloc(n); if(!*out)return E_OUTOFMEMORY; memcpy(*out,s,n); return S_OK; }
wstring take(LPWSTR s){ wstring o=s?s:L""; CoTaskMemFree(s); return o; }
struct Options final : Object<wv::ICoreWebView2EnvironmentOptions> {
  HRESULT STDMETHODCALLTYPE get_AdditionalBrowserArguments(LPWSTR* o)override{ return give(BROWSER_ARGS,o); }
  HRESULT STDMETHODCALLTYPE put_AdditionalBrowserArguments(LPCWSTR)override{ return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE get_Language(LPWSTR* o)override{ return give(nullptr,o); }
  HRESULT STDMETHODCALLTYPE put_Language(LPCWSTR)override{ return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE get_TargetCompatibleBrowserVersion(LPWSTR* o)override{ return give(L"100.0.1185.39",o); }
  HRESULT STDMETHODCALLTYPE put_TargetCompatibleBrowserVersion(LPCWSTR)override{ return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE get_AllowSingleSignOnUsingOSPrimaryAccount(BOOL* o)override{ if(!o)return E_POINTER; *o=FALSE; return S_OK; }
  HRESULT STDMETHODCALLTYPE put_AllowSingleSignOnUsingOSPrimaryAccount(BOOL)override{ return E_NOTIMPL; }
};

// ---- finding the runtime ----
// Edge's updater notes where each user's or the machine's WebView2 is; the DLL inside it makes the environment.
wstring runtimeDll(){
  const wchar_t* key=L"SOFTWARE\\Microsoft\\EdgeUpdate\\ClientState\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";
  struct{ HKEY root; DWORD view; } places[]={ {HKEY_LOCAL_MACHINE,RRF_SUBKEY_WOW6432KEY},{HKEY_LOCAL_MACHINE,RRF_SUBKEY_WOW6464KEY},{HKEY_CURRENT_USER,0} };
  for(auto& w:places){
    wchar_t dir[1024]; DWORD n=sizeof dir; if(RegGetValueW(w.root,key,L"EBWebView",RRF_RT_REG_SZ|w.view,0,dir,&n))continue;
    wstring d=dir; while(!d.empty()&&(d.back()==L'\\'||d.back()==L'/'))d.pop_back();
    int a=0,b=0,build=0; size_t cut=d.find_last_of(L'\\');         // the folder's name is the version; the third number is the interface's age
    if(cut==wstring::npos||swscanf(d.c_str()+cut+1,L"%d.%d.%d",&a,&b,&build)<3||build<1150)continue;
    d+=L"\\EBWebView\\x64\\EmbeddedBrowserWebView.dll"; if(GetFileAttributesW(d.c_str())!=INVALID_FILE_ATTRIBUTES)return d;
  }
  return L"";
}
typedef HRESULT (STDMETHODCALLTYPE *CreateEnvironment)(bool checkRunning,int runtimeType /* 0 installed, 1 bundled */,PCWSTR userData,IUnknown* options,wv::ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);

wstring dataFolder(){
  PWSTR p=nullptr; wstring d; if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,0,&p))&&p)d=wstring(p)+L"\\Barsmith\\WebView";
  CoTaskMemFree(p); if(!d.empty())SHCreateDirectoryExW(0,d.c_str(),0); return d;
}

// ---- one run of the engine, from start() to stop() or failure ----
enum { WM_WAKE=WM_APP+1 };
enum { T_LOAD=1,T_RESTART,T_STABLE };
struct Run; typedef std::shared_ptr<Run> RunPtr;
struct Shared {                         // never freed, so threads still ending at process exit can use it
  std::mutex m; Status st=engine::OFF; wstring msg; string device; double vol=0.5; RunPtr run; HANDLE last=0; /* the latest run's thread */
};
Shared& G=*new Shared;
typedef std::unique_lock<std::mutex> Lock;

struct Run : std::enable_shared_from_this<Run> {
  // under G.m
  HWND wnd=0; bool stopping=false,volume=false; struct Out{ int gen; wstring json; }; std::deque<Out> out;   // gen 0: a command, for whichever page there is
  // set before the thread starts
  HANDLE previous=0,stopped=CreateEventW(0,TRUE,FALSE,0),closed=CreateEventW(0,TRUE,FALSE,0);
  std::atomic<DWORD> tid{0};
  // the engine's thread only
  Ptr<wv::ICoreWebView2Environment> env; Ptr<wv::ICoreWebView2Controller> controller; Ptr<wv::ICoreWebView2> web;
  std::deque<wstring> inbox; bool crashed=false; wstring why;
  int gen=0,pending=0,restarts=0; bool page=false,wasReady=false,active=false,done=false;
  ~Run(){ CloseHandle(stopped); CloseHandle(closed); }

  // ---- telling the app; each checks first that this run is still the one, so nothing is called after stop() ----
  bool current(){ Lock l(G.m); return G.run.get()==this; }
  void status(Status s,const string& device="",const wstring& msg=L""){
    { Lock l(G.m); if(G.run.get()!=this||(G.st==s&&G.device==device&&G.msg==msg))return; G.st=s; G.device=device; G.msg=msg; }
    engine::onStatus();
  }
  void playing(const engine::Playing& p){ if(!p.active&&!active)return; active=p.active; if(current())engine::onPlaying(p); }

  // ---- the web view ----
  void toPage(const wstring& json){ if(web)web->PostWebMessageAsJson(json.c_str()); }
  void closeWeb(){
    gen++; page=false; for(int t:{T_LOAD,T_RESTART,T_STABLE})KillTimer(wnd,t);
    auto c=controller; controller.reset(); if(c)c->Close();
    web.reset(); env.reset(); inbox.clear(); crashed=false;
    Lock l(G.m); out.clear();
  }
  void crash(const wchar_t* say){ crashed=true; why=say; PostMessageW(wnd,WM_WAKE,0,0); }
  void launch(){
    wstring dll=runtimeDll(); if(dll.empty()){ fail(NO_RUNTIME); return; }
    HMODULE lib=LoadLibraryW(dll.c_str());                        // stays loaded: the DLL's own threads may outlive a run
    auto create=lib?(CreateEnvironment)(void*)GetProcAddress(lib,"CreateWebViewEnvironmentWithOptionsInternal"):nullptr;
    if(!create){ fail(CANT_START); return; }
    SetTimer(wnd,T_LOAD,45000,0);
    int g=++gen; auto me=shared_from_this(); Ptr<Options> options(new Options); pending++;
    HRESULT hr=create(true,0,dataFolder().c_str(),options,handler<wv::ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>([me,g](HRESULT hr,wv::ICoreWebView2Environment* e){
      me->pending--; if(g!=me->gen)return;
      if(FAILED(hr)||!e){ me->crash(CANT_START); return; }
      me->env=e; me->pending++;
      hr=e->CreateCoreWebView2Controller(me->wnd,handler<wv::ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>([me,g](HRESULT hr,wv::ICoreWebView2Controller* c){
        me->pending--; if(g!=me->gen){ if(c)c->Close(); return; }  // stopped meanwhile
        if(FAILED(hr)||!c||!me->setup(c))me->crash(CANT_START);
      }));
      if(FAILED(hr)){ me->pending--; me->crash(CANT_START); }
    }));
    if(FAILED(hr)){ pending--; crash(CANT_START); }
  }
  bool setup(wv::ICoreWebView2Controller* c){
    controller=c;
    // Chromium holds back media on a page that was never shown, so the web view counts as visible, 1x1 in a window that isn't.
    if(FAILED(c->put_Bounds(RECT{0,0,1,1}))||FAILED(c->put_IsVisible(TRUE))||FAILED(c->get_CoreWebView2(web.put()))||!web)return false;
    Ptr<wv::ICoreWebView2Settings> s; if(FAILED(web->get_Settings(s.put()))||!s)return false;
    s->put_AreDevToolsEnabled(FALSE); s->put_AreDefaultContextMenusEnabled(FALSE); s->put_AreDefaultScriptDialogsEnabled(FALSE);
    s->put_IsStatusBarEnabled(FALSE); s->put_IsZoomControlEnabled(FALSE); s->put_IsBuiltInErrorPageEnabled(FALSE); s->put_AreHostObjectsAllowed(FALSE);
    Ptr<wv::ICoreWebView2Settings3> s3; if(SUCCEEDED(s->QueryInterface(wv::ICoreWebView2Settings3::ID,(void**)s3.put())))s3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
    Ptr<wv::ICoreWebView2Settings4> s4; if(SUCCEEDED(s->QueryInterface(wv::ICoreWebView2Settings4::ID,(void**)s4.put()))){ s4->put_IsGeneralAutofillEnabled(FALSE); s4->put_IsPasswordAutosaveEnabled(FALSE); }
    Ptr<wv::ICoreWebView2Settings8> s8; if(SUCCEEDED(s->QueryInterface(wv::ICoreWebView2Settings8::ID,(void**)s8.put())))s8->put_IsReputationCheckingRequired(FALSE); // it would send addresses to Microsoft
    Ptr<IUnknown> w19; if(SUCCEEDED(web->QueryInterface(wv::ID_ICoreWebView2_19,(void**)w19.put()))){
      typedef HRESULT (STDMETHODCALLTYPE *PutLevel)(IUnknown*,int); (*(PutLevel**)(IUnknown*)w19)[wv::SLOT_put_MemoryUsageTargetLevel](w19,wv::LOW_MEMORY);
    }

    wv::Token t; auto me=shared_from_this(); int g=gen; auto e=env;
    // The page itself, from memory.
    HRESULT hr=web->AddWebResourceRequestedFilter((wstring(ORIGIN)+L"*").c_str(),wv::EVERY_CONTEXT);
    if(SUCCEEDED(hr))hr=web->add_WebResourceRequested(handler<wv::ICoreWebView2WebResourceRequestedEventHandler>([e](wv::ICoreWebView2*,wv::ICoreWebView2WebResourceRequestedEventArgs* a){
      Ptr<wv::ICoreWebView2WebResourceRequest> q; LPWSTR u=nullptr; if(!a||FAILED(a->get_Request(q.put()))||!q)return;
      q->get_Uri(&u); bool home=take(u)==ORIGIN;
      Ptr<IStream> body; body.p=SHCreateMemStream((const BYTE*)PAGE,home?sizeof PAGE-1:0);
      Ptr<wv::ICoreWebView2WebResourceResponse> r;
      if(SUCCEEDED(e->CreateWebResourceResponse(body,home?200:404,home?L"OK":L"Not Found",home?L"Content-Type: text/html; charset=utf-8\r\nCache-Control: no-store":L"Content-Type: text/plain",r.put())))a->put_Response(r);
    }),&t);
    if(SUCCEEDED(hr))hr=web->add_WebMessageReceived(handler<wv::ICoreWebView2WebMessageReceivedEventHandler>([me,g](wv::ICoreWebView2*,wv::ICoreWebView2WebMessageReceivedEventArgs* a){
      LPWSTR from=nullptr,text=nullptr; if(!a||g!=me->gen)return;
      a->get_Source(&from); if(take(from)!=ORIGIN)return;
      if(SUCCEEDED(a->TryGetWebMessageAsString(&text))){ me->inbox.push_back(take(text)); PostMessageW(me->wnd,WM_WAKE,0,0); }
    }),&t);
    // The page stays where it is: no navigation away, no new windows.
    if(SUCCEEDED(hr))hr=web->add_NavigationStarting(handler<wv::ICoreWebView2NavigationStartingEventHandler>([](wv::ICoreWebView2*,wv::ICoreWebView2NavigationStartingEventArgs* a){
      LPWSTR u=nullptr; if(!a)return; a->get_Uri(&u); if(take(u)!=ORIGIN)a->put_Cancel(TRUE);
    }),&t);
    if(SUCCEEDED(hr))hr=web->add_NewWindowRequested(handler<wv::ICoreWebView2NewWindowRequestedEventHandler>([](wv::ICoreWebView2*,wv::ICoreWebView2NewWindowRequestedEventArgs* a){ if(a)a->put_Handled(TRUE); }),&t);
    // Processes for sound, graphics and content protection come back by themselves; without these four there is no player.
    if(SUCCEEDED(hr))hr=web->add_ProcessFailed(handler<wv::ICoreWebView2ProcessFailedEventHandler>([me,g](wv::ICoreWebView2*,wv::ICoreWebView2ProcessFailedEventArgs* a){
      int kind=-1; if(!a||g!=me->gen||FAILED(a->get_ProcessFailedKind(&kind)))return;
      if(kind==wv::FAILED_BROWSER||kind==wv::FAILED_RENDERER||kind==wv::FAILED_UNRESPONSIVE||kind==wv::FAILED_FRAME)me->crash(KEEPS_STOPPING);
    }),&t);
    return SUCCEEDED(hr)&&SUCCEEDED(web->Navigate(ORIGIN));
  }

  // ---- what happens in the loop ----
  void fail(const wstring& say){
    closeWeb(); playing({}); done=true;
    { Lock l(G.m); if(G.run.get()!=this)return; G.run.reset(); G.st=engine::FAILED; G.msg=say; G.device.clear(); }
    engine::onStatus();                                            // start() may be called again from here on
  }
  void restart(){
    wstring say=why; closeWeb(); playing({});
    if(++restarts>3){ fail(say); return; }
    status(wasReady?engine::RECONNECTING:engine::STARTING); SetTimer(wnd,T_RESTART,2000*restarts,0);
  }
  void fetchToken(bool renew){
    auto me=shared_from_this(); int g=gen;
    auto work=[me,g,renew]{
      string t; if(me->current()){ try{ t=engine::token(renew); }catch(...){ t.clear(); } }
      Lock l(G.m); if(me->stopping)return;
      me->out.push_back({g,L"{\"t\":\"token\",\"v\":"+quoted(wide(t))+L"}"}); PostMessageW(me->wnd,WM_WAKE,0,0);
    };
    try{ std::thread(work).detach(); }catch(...){ toPage(L"{\"t\":\"token\",\"v\":\"\"}"); }
  }
  static wstring volumeJson(const wchar_t* t,double v){ return wstring(L"{\"t\":\"")+t+L"\",\"v\":"+std::to_wstring((int)std::lround(v*10000))+L"}"; }
  void fromPage(const wstring& text){
    Message m; if(!parse(text,m))return;
    const wstring& t=m[L"t"].s;
    if(t==L"hello"){ double v; { Lock l(G.m); v=G.vol; volume=false; } KillTimer(wnd,T_LOAD); page=true; toPage(volumeJson(L"init",v)); }
    else if(t==L"token")fetchToken(m[L"renew"].b);
    else if(t==L"ready"){ wasReady=true; SetTimer(wnd,T_STABLE,60000,0); status(engine::READY,u8(m[L"id"].s)); }
    else if(t==L"away"){ KillTimer(wnd,T_STABLE); status(engine::RECONNECTING); }
    else if(t==L"failed")fail(m[L"msg"].s);
    else if(t==L"trouble"){ if(current())engine::onTrouble(m[L"msg"].s); }
    else if(t==L"state"){
      engine::Playing p; p.active=m[L"active"].b;
      if(p.active){
        p.paused=m[L"paused"].b; p.shuffle=m[L"shuffle"].b; p.repeat=(int)m[L"repeat"].n; p.pos=m[L"pos"].n/1000; p.dur=m[L"dur"].n/1000;
        p.uri=u8(m[L"uri"].s); p.from=u8(m[L"from"].s); p.ctx=u8(m[L"ctx"].s); p.img=u8(m[L"img"].s);
        p.title=m[L"title"].s; p.artist=m[L"artist"].s; p.album=m[L"album"].s;
      }
      playing(p);
    }
  }
  void timer(WPARAM id){
    KillTimer(wnd,id);
    if(id==T_LOAD)crash(CANT_START);                               // the page never showed up
    else if(id==T_RESTART)launch();
    else if(id==T_STABLE)restarts=0;
  }
  bool stopNow(){ Lock l(G.m); return stopping; }
  void work(){
    while(!done&&!stopNow()){
      if(crashed){ crashed=false; restart(); continue; }
      if(!inbox.empty()){ wstring s=std::move(inbox.front()); inbox.pop_front(); fromPage(s); continue; }
      if(!page)return;
      Out o{0,L""}; { Lock l(G.m); if(volume){ volume=false; o.json=volumeJson(L"volume",G.vol); } else if(!out.empty()){ o=std::move(out.front()); out.pop_front(); } else return; }
      if(!o.gen||o.gen==gen)toPage(o.json);
    }
  }
  void loop(){
    if(current())engine::onStatus();                               // start() has set STARTING
    launch(); work(); MSG m;
    while(!done&&!stopNow()&&GetMessageW(&m,0,0,0)>0){
      if(m.hwnd==wnd&&m.message==WM_TIMER)timer(m.wParam); else { TranslateMessage(&m); DispatchMessageW(&m); }
      work();
    }
  }
  // Lets WebView2 finish: a web view still being made must arrive so that it can be closed, and closing has loose ends.
  void drain(){
    for(ULONGLONG begin=GetTickCount64();;){
      ULONGLONG gone=GetTickCount64()-begin; if(gone>=(pending?15000u:300u))return;
      MsgWaitForMultipleObjects(0,0,FALSE,50,QS_ALLINPUT); MSG m; while(PeekMessageW(&m,0,0,0,PM_REMOVE)){ TranslateMessage(&m); DispatchMessageW(&m); }
    }
  }
  void main(){
    tid=GetCurrentThreadId();
    if(previous){                                                  // the last run may still be closing the same folder, so runs never overlap
      HANDLE w[]={previous,stopped}; bool stop=WaitForMultipleObjects(2,w,FALSE,20000)==WAIT_OBJECT_0+1;
      if(stop){ SetEvent(closed); WaitForSingleObject(previous,20000); }
      CloseHandle(previous); if(stop)return;
    }
    HRESULT com=CoInitializeEx(0,COINIT_APARTMENTTHREADED);
    WNDCLASSW c={}; c.lpfnWndProc=DefWindowProcW; c.hInstance=GetModuleHandleW(0); c.lpszClassName=WINDOW_CLASS; RegisterClassW(&c);
    HWND h=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,WINDOW_CLASS,L"",WS_POPUP,0,0,1,1,0,0,c.hInstance,0);   // never shown
    bool go; { Lock l(G.m); wnd=h; go=!stopping; }
    if(go){ if(h)loop(); else fail(CANT_START); }
    closeWeb(); SetEvent(closed); drain();
    { Lock l(G.m); wnd=0; } if(h)DestroyWindow(h);
    if(SUCCEEDED(com))CoUninitialize();
  }
};
DWORD WINAPI threadMain(void* p){ RunPtr r=*(RunPtr*)p; delete (RunPtr*)p; r->main(); return 0; }

void command(const wchar_t* name,const wstring& more=L""){
  Lock l(G.m); if(!G.run||(G.st!=engine::READY&&G.st!=engine::RECONNECTING))return;
  G.run->out.push_back({0,wstring(L"{\"t\":\"")+name+L"\""+more+L"}"}); PostMessageW(G.run->wnd,WM_WAKE,0,0);
}
double clamp01(double v){ return v>0?std::min(v,1.0):0; }
}

namespace engine {
void start(double volume){
  Lock l(G.m); if(G.run)return;
  RunPtr r=std::make_shared<Run>(); r->previous=G.last; G.last=0; G.vol=clamp01(volume); G.msg.clear(); G.device.clear();
  auto* arg=new RunPtr(r); G.last=CreateThread(0,0,threadMain,arg,0,0);
  if(!G.last){ delete arg; if(r->previous)CloseHandle(r->previous); G.st=FAILED; G.msg=CANT_START; return; }
  G.run=r; G.st=STARTING;
}
void stop(){
  RunPtr r; {
    Lock l(G.m); r=G.run; G.run.reset(); G.st=OFF; G.msg.clear(); G.device.clear(); if(!r)return;
    r->stopping=true; r->out.clear(); if(r->wnd)PostMessageW(r->wnd,WM_WAKE,0,0); SetEvent(r->stopped);
  }
  if(r->tid!=GetCurrentThreadId())WaitForSingleObject(r->closed,900);   // the rest finishes in the background
}
Status status(){ Lock l(G.m); return G.st; }
wstring message(){ Lock l(G.m); return G.msg; }
string device(){ Lock l(G.m); return G.device; }
void toggle(){ command(L"toggle"); }
void resume(){ command(L"resume"); }
void pause(){ command(L"pause"); }
void next(){ command(L"next"); }
void prev(){ command(L"prev"); }
void seek(double seconds){ if(std::isfinite(seconds))command(L"seek",L",\"ms\":"+std::to_wstring((long long)std::llround(std::max(0.0,std::min(seconds,1e6))*1000))); }
void volume(double v){ Lock l(G.m); G.vol=clamp01(v); if(G.run){ G.run->volume=true; if(G.run->wnd)PostMessageW(G.run->wnd,WM_WAKE,0,0); } }
}
