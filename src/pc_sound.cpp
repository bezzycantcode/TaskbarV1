// Laptop settings: speakers, microphone and app volumes. All talking to Windows' sound system is done in jobs; the page only shows the last reading.
#include "pc_net_kit.h"
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <audiopolicy.h>
#include <audioclient.h>
#include <mmsystem.h>
#include <ksmedia.h>
#include <mutex>
namespace pc {
struct End{ wstring id,name,maker; int form=-1; bool on=false; }; struct AppVol{ wstring name,path; float vol=1; bool mute=false,busy=false,sys=false; }; // form = what Windows says it is: 1 speakers, 3 headphones, 5 headset, 9 screen
struct Sound{ vector<End> out,in; vector<AppVol> apps; float mic=-1; bool ready=false,schemeOff=false; int duck=1; };
static std::mutex mx; static Sound cur; static Sound sound(){ std::lock_guard<std::mutex> l(mx); return cur; } static std::atomic<bool> switched{false};
template<class F> static void change(F f){ std::lock_guard<std::mutex> l(mx); f(cur); }
static const wchar_t *kDuck=L"Software\\Microsoft\\Multimedia\\Audio",*kSch=L"AppEvents\\Schemes",*kMine=L"Software\\Barsmith\\Sounds";
static IMMDeviceEnumerator* finder_(){ IMMDeviceEnumerator* e=0; CoCreateInstance(__uuidof(MMDeviceEnumerator),0,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),(void**)&e); return e; }
static wstring idOf(IMMDevice* d){ LPWSTR s=0; wstring r; if(SUCCEEDED(d->GetId(&s))&&s){ r=s; CoTaskMemFree(s); } return r; }
// "Speakers (Realtek Audio)" is easier to read in two parts
static void split(End& e){ size_t a=e.name.find(L" ("); if(a!=wstring::npos&&a&&e.name.back()==L')'){ e.maker=e.name.substr(a+2,e.name.size()-a-3); e.name.resize(a); } }
static vector<End> ends(IMMDeviceEnumerator* e,EDataFlow f){
  static const PROPERTYKEY kN={{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14},kF={{0x1da5d803,0xd492,0x4edd,{0x8c,0x23,0xe0,0xc0,0xff,0xee,0x7f,0x0e}},0}; vector<End> v; IMMDevice* d=0; wstring def; if(SUCCEEDED(e->GetDefaultAudioEndpoint(f,eMultimedia,&d))&&d){ def=idOf(d); d->Release(); }
  IMMDeviceCollection* c=0; UINT n=0; if(SUCCEEDED(e->EnumAudioEndpoints(f,DEVICE_STATE_ACTIVE,&c))&&c)c->GetCount(&n); for(UINT i=0;i<n;i++){ d=0; c->Item(i,&d); if(!d)continue; End x; x.id=idOf(d); x.on=x.id==def; IPropertyStore* p=0; d->OpenPropertyStore(STGM_READ,&p); if(p){ PROPVARIANT q; PropVariantInit(&q); if(SUCCEEDED(p->GetValue(kN,&q))&&q.vt==VT_LPWSTR&&q.pwszVal)x.name=q.pwszVal; PropVariantClear(&q); if(SUCCEEDED(p->GetValue(kF,&q))&&q.vt==VT_UI4)x.form=(int)q.ulVal; PropVariantClear(&q); p->Release(); } d->Release(); if(x.name.empty())x.name=L"Unnamed"; split(x); v.push_back(x); } if(c)c->Release(); return v; }
static wstring nameOf(const wstring& path){ static std::map<wstring,wstring> known; static std::mutex m; std::lock_guard<std::mutex> l(m); auto i=known.find(path); if(i!=known.end())return i->second; wstring out; DWORD z,n=GetFileVersionInfoSizeW(path.c_str(),&z); vector<BYTE> b(n); struct LP{ WORD l,c; }*t; UINT tl=0,sl=0; wchar_t* s=0; if(n&&GetFileVersionInfoW(path.c_str(),0,n,b.data())&&VerQueryValueW(b.data(),L"\\VarFileInfo\\Translation",(void**)&t,&tl)&&tl>=4){ wchar_t q[80]; swprintf(q,80,L"\\StringFileInfo\\%04x%04x\\FileDescription",t->l,t->c); if(VerQueryValueW(b.data(),q,(void**)&s,&sl)&&s&&sl>1)out=s; } while(!out.empty()&&iswspace(out.back()))out.pop_back(); if(out.empty()){ out=path.substr(path.rfind(L'\\')+1); size_t d=out.rfind(L'.'); if(d!=wstring::npos)out.resize(d); } return known[path]=out; }
// Calls f for every app that uses any of the speakers
template<class F> static void sessions(F f){ IMMDeviceEnumerator* e=finder_(); if(!e)return; IMMDeviceCollection* c=0; UINT n=0; if(SUCCEEDED(e->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,&c))&&c)c->GetCount(&n); for(UINT i=0;i<n;i++){ IMMDevice* d=0; c->Item(i,&d); if(!d)continue; IAudioSessionManager2* m=0; IAudioSessionEnumerator* en=0; int k=0; d->Activate(__uuidof(IAudioSessionManager2),CLSCTX_ALL,0,(void**)&m); if(m)m->GetSessionEnumerator(&en); if(en)en->GetCount(&k);
    for(int j=0;j<k;j++){ IAudioSessionControl* s=0; en->GetSession(j,&s); if(!s)continue; IAudioSessionControl2* s2=0; ISimpleAudioVolume* v=0; s->QueryInterface(__uuidof(IAudioSessionControl2),(void**)&s2); s->QueryInterface(__uuidof(ISimpleAudioVolume),(void**)&v); AudioSessionState st=AudioSessionStateExpired; s->GetState(&st); if(s2&&v&&st!=AudioSessionStateExpired){ AppVol a; if(s2->IsSystemSoundsSession()==S_OK){ a.name=L"System sounds"; a.sys=true; } else { DWORD pid=0; s2->GetProcessId(&pid); HANDLE h=pid?OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,0,pid):0; if(h){ wchar_t b[1024]; DWORD z=1024; if(QueryFullProcessImageNameW(h,0,b,&z)){ a.path=b; a.name=nameOf(a.path); } CloseHandle(h); } } if(!a.name.empty()){ BOOL mu=0; v->GetMasterVolume(&a.vol); v->GetMute(&mu); a.mute=mu; a.busy=st==AudioSessionStateActive; f(a,v); } } if(v)v->Release(); if(s2)s2->Release(); s->Release(); }
    if(en)en->Release(); if(m)m->Release(); d->Release(); } if(c)c->Release(); e->Release(); }
template<class F> static bool micVol(F f){ IMMDeviceEnumerator* e=finder_(); IMMDevice* d=0; IAudioEndpointVolume* v=0; if(e&&SUCCEEDED(e->GetDefaultAudioEndpoint(eCapture,eMultimedia,&d))&&d){ d->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_ALL,0,(void**)&v); d->Release(); } bool ok=v!=0; if(v){ f(v); v->Release(); } if(e)e->Release(); return ok; }
static void readSound(){
  Sound s; s.ready=true; DWORD dk=1; if(regNum(HKEY_CURRENT_USER,kDuck,L"UserDuckingPreference",dk)&&dk<4)s.duck=(int)dk; wstring sch; s.schemeOff=regStr(HKEY_CURRENT_USER,kSch,0,sch)&&sch==L".None";
#ifdef BARSMITH_DEMO
  { std::lock_guard<std::mutex> l(mx); if(cur.ready)return; } End a; a.id=L"a"; a.name=L"Speakers"; a.maker=L"Realtek Audio"; a.form=1; a.on=true; End b; b.id=L"b"; b.name=L"Headphones"; b.maker=L"Sony WH-1000XM5"; b.form=3; End c; c.id=L"c"; c.name=L"DELL U2723QE"; c.maker=L"Intel Display Audio"; c.form=9; s.out={a,b,c}; End m; m.id=L"m"; m.name=L"Microphone Array"; m.maker=L"Realtek Audio"; m.on=true; End h; h.id=L"h"; h.name=L"Headset"; h.maker=L"Sony WH-1000XM5"; h.form=5; s.in={m,h}; s.mic=.78f; s.duck=1; s.schemeOff=false; auto app=[&](const wchar_t* n,const wchar_t* p,float v,bool mu,bool busy,bool sy){ AppVol q; q.name=n; q.path=p; q.vol=v; q.mute=mu; q.busy=busy; q.sys=sy; s.apps.push_back(q); }; app(L"Spotify",L"C:\\windows\\explorer.exe",.8f,false,true,false); app(L"Google Chrome",L"C:\\windows\\notepad.exe",1,false,true,false); app(L"Discord",L"C:\\windows\\winhlp32.exe",.55f,true,false,false); app(L"System sounds",L"",.35f,false,false,true);
#else
  if(IMMDeviceEnumerator* e=finder_()){ s.out=ends(e,eRender); s.in=ends(e,eCapture); e->Release(); } micVol([&](IAudioEndpointVolume* v){ v->GetMasterVolumeLevelScalar(&s.mic); });
  sessions([&](const AppVol& a,ISimpleAudioVolume*){ for(auto&x:s.apps)if(x.name==a.name){ if(a.busy&&!x.busy){ x.vol=a.vol; x.mute=a.mute; x.busy=true; } return; } s.apps.push_back(a); }); std::stable_sort(s.apps.begin(),s.apps.end(),[](const AppVol&a,const AppVol&b){ return a.sys!=b.sys?b.sys:lowT(a.name)<lowT(b.name); });
#endif
  change([&](Sound& c){ c=s; }); }
struct DECLSPEC_UUID("f8679f50-850a-41cf-9c72-430f290290c8") Policy:public IUnknown{ virtual HRESULT WINAPI a1()=0; virtual HRESULT WINAPI a2()=0; virtual HRESULT WINAPI a3()=0; virtual HRESULT WINAPI a4()=0; virtual HRESULT WINAPI a5()=0; virtual HRESULT WINAPI a6()=0; virtual HRESULT WINAPI a7()=0; virtual HRESULT WINAPI a8()=0; virtual HRESULT WINAPI a9()=0; virtual HRESULT WINAPI a10()=0; virtual HRESULT WINAPI SetDefaultEndpoint(PCWSTR,ERole)=0; };
static void useEnd(const End& d,bool in){
  change([&](Sound& s){ for(auto&x:in?s.in:s.out)x.on=x.id==d.id; });
#ifndef BARSMITH_DEMO
  job(in?"snd-in":"snd-out",[d]{ static const CLSID c={0x870af99c,0x171d,0x4f9e,{0xaf,0x0d,0xe6,0x3d,0xf4,0x0c,0x2b,0xc9}}; static const IID ii={0xf8679f50,0x850a,0x41cf,{0x9c,0x72,0x43,0x0f,0x29,0x02,0x90,0xc8}}; Policy* p=0; bool ok=false; if(SUCCEEDED(CoCreateInstance(c,0,CLSCTX_ALL,ii,(void**)&p))&&p){ ok=SUCCEEDED(p->SetDefaultEndpoint(d.id.c_str(),eConsole)); p->SetDefaultEndpoint(d.id.c_str(),eMultimedia); p->SetDefaultEndpoint(d.id.c_str(),eCommunications); p->Release(); } if(!ok)say(L"Windows would not switch to "+d.name); switched=true; readSound(); });
#endif
}
static void setApp(const wstring& name,float vol,int mute){ // mute -1 = leave it
  change([&](Sound& s){ for(auto&x:s.apps)if(x.name==name){ if(vol>=0)x.vol=vol; if(mute>=0)x.mute=mute; } });
#ifndef BARSMITH_DEMO
  job((mute>=0?"snd-mute-":"snd-vol-")+narrow(name),[name,vol,mute]{ sessions([&](const AppVol& a,ISimpleAudioVolume* v){ if(a.name!=name)return; if(vol>=0)v->SetMasterVolume(vol,0); if(mute>=0)v->SetMute(mute,0); }); });
#endif
}
static void setMicVol(float f){
  change([&](Sound& s){ s.mic=f; });
#ifndef BARSMITH_DEMO
  job("snd-mic",[f]{ micVol([f](IAudioEndpointVolume* v){ v->SetMasterVolumeLevelScalar(f,0); }); });
#endif
}
// ---- hearing the microphone: only between the two clicks, and only while the page is looked at ----
static std::atomic<bool> testing{false}; static std::atomic<ULONGLONG> looked{0}; static std::atomic<float> heard{0},loudest{0};
static void micTest(){ if(testing.exchange(true))return; heard=loudest=0; looked=GetTickCount64(); job("snd-test",[]{ ULONGLONG t0=GetTickCount64(); auto go_=[&]{ ULONGLONG t=GetTickCount64(); return testing&&t<looked+1800&&t-t0<120000; }; auto level=[&](float p){ p=p<=0?0:std::max(0.f,std::min(1.f,1+20*log10f(p)/54)); float h=heard; heard=p>h?p:h+(p-h)*.22f; if(p>loudest)loudest=p; redraw(); };
#ifdef BARSMITH_DEMO
    while(go_()){ float t=(GetTickCount64()-t0)/1000.f; level(.02f+.35f*fabsf(sinf(t*5.1f)*sinf(t*1.3f)*sinf(t*2.7f+1))); Sleep(40); } testing=false; return;
#endif
    IMMDeviceEnumerator* e=finder_(); IMMDevice* d=0; IAudioClient* c=0; IAudioCaptureClient* q=0; WAVEFORMATEX* w=0; bool ok=false; if(e&&SUCCEEDED(e->GetDefaultAudioEndpoint(eCapture,eMultimedia,&d))&&d)d->Activate(__uuidof(IAudioClient),CLSCTX_ALL,0,(void**)&c); if(c&&SUCCEEDED(c->GetMixFormat(&w))&&w&&SUCCEEDED(c->Initialize(AUDCLNT_SHAREMODE_SHARED,0,2000000,0,w,0))&&SUCCEEDED(c->GetService(__uuidof(IAudioCaptureClient),(void**)&q))&&q&&SUCCEEDED(c->Start()))ok=true;
    if(ok){ static const GUID fl={3,0,0x10,{0x80,0,0,0xaa,0,0x38,0x9b,0x71}}; bool flt=w->wFormatTag==WAVE_FORMAT_IEEE_FLOAT||(w->wFormatTag==WAVE_FORMAT_EXTENSIBLE&&((WAVEFORMATEXTENSIBLE*)w)->SubFormat==fl); while(go_()){ Sleep(35); float p=0; UINT32 n=0; HRESULT hr; while(SUCCEEDED(hr=q->GetNextPacketSize(&n))&&n){ BYTE* b=0; DWORD f=0; if(FAILED(hr=q->GetBuffer(&b,&n,&f,0,0)))break; size_t k=(size_t)n*w->nChannels; if(!(f&AUDCLNT_BUFFERFLAGS_SILENT)){ if(flt&&w->wBitsPerSample==32)for(size_t i=0;i<k;i++)p=std::max(p,fabsf(((float*)b)[i])); else if(w->wBitsPerSample==16)for(size_t i=0;i<k;i++)p=std::max(p,fabsf(((short*)b)[i]/32768.f)); else if(w->wBitsPerSample==32)for(size_t i=0;i<k;i++)p=std::max(p,fabsf(((int*)b)[i]/2147483648.f)); } q->ReleaseBuffer(n); } if(FAILED(hr)){ say(L"The microphone was taken away"); break; } level(p); } c->Stop(); }
    else say(L"Windows would not open the microphone. See Privacy and safety"); if(q)q->Release(); if(w)CoTaskMemFree(w); if(c)c->Release(); if(d)d->Release(); if(e)e->Release(); testing=false; }); }
// ---- a small tune: left, right, both ----
static std::atomic<bool> playing{false};
static void playTest(){ if(playing.exchange(true))return; job("snd-play",[]{ const int R=44100,N=R*17/10; vector<BYTE> b(44+N*4); auto p4=[&](int o,DWORD v){ memcpy(&b[o],&v,4); }; memcpy(&b[0],"RIFF",4); p4(4,36+N*4); memcpy(&b[8],"WAVEfmt ",8); p4(16,16); p4(20,1|2<<16); p4(24,R); p4(28,R*4); p4(32,4|16<<16); memcpy(&b[36],"data",4); p4(40,N*4); short* s=(short*)&b[44]; struct Nt{ float at,hz,l,r; }; static const Nt nt[]={{0,523.25f,1,0},{.38f,659.26f,0,1},{.76f,783.99f,.7f,.7f},{.76f,1046.5f,.45f,.45f}}; for(int i=0;i<N;i++){ float t=(float)i/R,l=0,r=0; for(auto&n:nt){ float u=t-n.at; if(u<0)continue; float a=std::min(1.f,u/.008f)*expf(-u*5)*(sinf(6.2831853f*n.hz*u)+.25f*sinf(12.566371f*n.hz*u))*.22f; l+=a*n.l; r+=a*n.r; } s[i*2]=(short)(l*32000); s[i*2+1]=(short)(r*32000); }
    typedef BOOL(WINAPI*F)(LPCWSTR,HMODULE,DWORD); F f; bool ok=dll(L"winmm.dll","PlaySoundW",f)&&f((LPCWSTR)b.data(),0,SND_MEMORY|SND_SYNC|SND_NODEFAULT);
#ifdef BARSMITH_DEMO
    ok=true; Sleep(1200);
#endif
    if(!ok)say(L"Windows could not play it"); playing=false; }); }
// ---- the sounds of Windows itself: switching them off keeps what was chosen, so switching them on brings that back ----
static void eachEvent(std::function<void(const wstring&,const wstring&)> f){ HKEY a; wstring root=wstring(kSch)+L"\\Apps"; if(RegOpenKeyExW(HKEY_CURRENT_USER,root.c_str(),0,KEY_READ,&a))return; wchar_t n[256],m[256]; for(DWORD i=0,z=256;!RegEnumKeyExW(a,i,n,&z,0,0,0,0);i++,z=256){ HKEY b; if(RegOpenKeyExW(a,n,0,KEY_READ,&b))continue; for(DWORD j=0,y=256;!RegEnumKeyExW(b,j,m,&y,0,0,0,0);j++,y=256)f(wstring(n)+L"|"+m,root+L"\\"+n+L"\\"+m); RegCloseKey(b); } RegCloseKey(a); }
static void setSounds(bool on){
  change([&](Sound& s){ s.schemeOff=!on; });
#ifndef BARSMITH_DEMO
  job("snd-scheme",[on]{ bool ok=true; if(!on){ wstring was; if(!regStr(HKEY_CURRENT_USER,kSch,0,was))was=L".Default"; if(was!=L".None"){ RegDeleteTreeW(HKEY_CURRENT_USER,kMine); ok=regSet(HKEY_CURRENT_USER,kMine,L"scheme",was); } } if(ok)eachEvent([&](const wstring& key,const wstring& path){ wstring v; wstring c=path+L"\\.Current"; if(!on){ if(regStr(HKEY_CURRENT_USER,c.c_str(),0,v)&&!v.empty()){ if(regSet(HKEY_CURRENT_USER,kMine,key.c_str(),v))ok&=!RegSetKeyValueW(HKEY_CURRENT_USER,c.c_str(),0,REG_SZ,L"",2); else ok=false; } } else { bool kept=regStr(HKEY_CURRENT_USER,kMine,L"scheme",v); v=L""; if(kept)regStr(HKEY_CURRENT_USER,kMine,key.c_str(),v); else regStr(HKEY_CURRENT_USER,(path+L"\\.Default").c_str(),0,v); if(!v.empty())ok&=!RegSetKeyValueW(HKEY_CURRENT_USER,c.c_str(),0,REG_EXPAND_SZ,v.c_str(),(DWORD)(v.size()+1)*2); } });
    if(ok){ wstring s=L".None"; if(on&&(!regStr(HKEY_CURRENT_USER,kMine,L"scheme",s)||s.empty()))s=L".Default"; regSet(HKEY_CURRENT_USER,kSch,0,s); if(on)RegDeleteTreeW(HKEY_CURRENT_USER,kMine); } else say(L"Some of the sounds could not be changed"); readSound(); });
#endif
}
// ---- drawings ----
static void speaker(float x,float y,float z,Col c,bool off){ gfx::icon(off?gfx::MUTE:gfx::VOLUME,x,y,z,c,1.6f); }
static void endIco(int form,bool in,float x,float y,float z,Col c){ float q=z/24,w=std::max(1.4f,q*1.9f); if(in&&form!=5&&form!=3){ sys::sym(sys::MICRO,x,y,z,c); return; } if(form==3||form==5){ gfx::arc(x,y+q,8*q,180,360,c,w); for(int s=-1;s<2;s+=2)gfx::fill(RC(x+s*7.1f*q-2.1f*q,y+.6f*q,4.2f*q,6.8f*q),1.8f*q,c); if(form==5)gfx::line(x+7*q,y+7*q,x+1.5f*q,y+9.6f*q,c,w); return; } ico(form==9||form==8?I_SCREEN:I_SOUND,x,y,z,c); }
static void devices_(const vector<End>& v,bool in){ bool hunt=searching(); for(auto&d:v){ float y=Y; RectF r; { Inset i(50); r=row(d.name,d.maker.empty()?in?L"Microphone":L"Sound output":d.maker+(hunt?in?L" (microphone)":L" (speakers, sound output)":L""),110); } if(r.left<-5000)continue; if(!hunt)r=RC(X,y,CW,Y-y); float cy=(r.top+r.bottom)/2; if(over(r)&&!d.on)gfx::fill(RC(r.left+8,r.top+4,CW-16,r.bottom-r.top-8),12,k.lite?0x08000000:0x0CFFFFFF); if(!hunt){ float p=ani("snd"+narrow(d.id),d.on?1:0); gfx::circle(X+36,cy,18,mix(k.well,ac(),p),true); endIco(d.form,in,X+36,cy,20,mix(k.dim,onAc(),p)); }
    if(d.on){ gfx::text(L"In use",RC(r.right-120,cy-10,74,20),12.5f,k.dim,gfx::R,500); tick(r.right-28,cy,k.lite?mix(ac(),0xFF000000,.2f):ac(),2.2f); } else if(over(r))gfx::text(L"Use this",RC(r.right-120,cy-10,102,20),12.5f,k.tx,gfx::R,600); if(press(r)&&!d.on){ useEnd(d,in); break; } } }
static bool muteBtn(float cy,bool off){ RectF b=RC(X+CW-48,cy-17,34,34); if(searching())return false; gfx::fill(b,17,over(b)?k.hov:off?alpha(bad(),.15f):k.well); speaker(X+CW-31,cy,18,off?bad():k.tx,off); return press(b); }
// ---- the page ----
void soundPOpen(){ job("snd-read",readSound); }
void soundP(){
  sys::need(sys::MIC); if(every("snd-read",1500))job("snd-read",readSound); if(switched.exchange(false))shell::audioReset(); Sound s=sound(); auto& st=shell::st; bool hunt=searching(); static std::map<wstring,std::pair<int,ULONGLONG>> held; ULONGLONG now=GetTickCount64(); // held: what was just set by hand counts for a moment, until Windows says the same
  auto val=[&](const wstring& id,float f){ auto i=held.find(id); return i!=held.end()&&now-i->second.second<1800?i->second.first:(int)roundf(f*100); };
  heading(L""); if(st.audio){ int v=(int)roundf(st.vol*100); float y=Y; int r; { Inset i(0,44); r=slider("sndmain",L"Volume",v,0,100); } if(r){ if(st.muted)shell::toggleMute(); shell::setVolume(v/100.f); } if(muteBtn((y+Y)/2,st.muted))shell::toggleMute(); if(hunt&&toggle(L"Mute all sound",st.muted))shell::toggleMute(); } else if(s.ready&&!hunt)note(L"No speakers or headphones were found.");
  if(st.audio&&rowBtn(L"Play a test sound",L"First left, then right, then both",playing?L"Playing...":L"Play",PLAIN,!playing))playTest();
  if(!s.out.empty()){ heading(L"Play sound through"); devices_(s.out,false); }
  if(!s.apps.empty()){ heading(L"App volumes",hunt?L"":L"Only apps that have made a sound lately are here."); bool first=true; for(auto&a:s.apps){ int v=val(a.name,a.vol); float y=Y; int r; if(!first&&!hunt)gfx::fill(RC(X+CW-63,Y,45,1),0,k.line); { Inset i(40,44); r=slider("sa"+narrow(a.name),a.name,v,0,100,L"%",hunt?L"Volume of this app":L""); } float cy=(y+Y)/2; if(!hunt){ if(a.sys)ico(I_GEAR,X+34,cy,22,k.dim); else { PixP ic=a.path.empty()?0:pathIcon(a.path,a.name,(int)ceilf(26*gfx::scale())); if(ic)gfx::image(ic,RC(X+21,cy-13,26,26)); else ico(I_APPS,X+34,cy,22,k.dim); } if(a.busy&&!a.mute)gfx::circle(X+45,cy+10,4.5f,k.card,true),gfx::circle(X+45,cy+10,3,good(),true); }
      if(r){ held[a.name]={v,now}; setApp(a.name,v/100.f,a.mute&&v>0?0:-1); } if(muteBtn(cy,a.mute))setApp(a.name,-1,!a.mute); first=false; } }
  heading(L"Microphone"); auto q=sys::get(); if(!s.in.empty()){ devices_(s.in,true); if(s.mic>=0){ int v=val(L"*mic",s.mic); if(slider("sndmic",L"Microphone level",v,0,100,L"%",L"Turn it up if people cannot hear you")){ held[L"*mic"]={v,now}; setMicVol(v/100.f); } } if(q->mic&&toggle(L"Microphone on",!q->muted,q->muted?L"Muted: no app can hear you":L""))sys::setMic(!q->muted);
    bool t=testing; if(t&&!hunt)looked=GetTickCount64(); if(rowBtn(L"Test microphone",t?L"Say something. The bar should move to the middle or further":L"See whether it hears you. Nothing is recorded or kept",t?L"Stop":L"Test",t?PLAIN:MAIN)){ if(t)testing=false; else if(q->muted)say(L"The microphone is muted. Switch it on first"); else micTest(); }
    if(t&&!hunt){ RectF r=block(56); float h=heard,m=loudest,w=CW-36; int n=(int)(w/9); float g=w/n; for(int i=0;i<n;i++){ float p=(i+.5f)/n; Col c=p>.92f?bad():p>.78f?warn():good(); gfx::fill(RC(X+18+i*g,r.top+12,g-3.5f,18),2.5f,p<=h?c:alpha(k.dim,.2f)); } gfx::text(m<.12f?L"Nothing heard yet":m<.42f?L"Very quiet. Turn the level up or move closer":m>.97f?L"Too loud. Turn the level down a little":L"That works well",RC(X+18,r.top+33,w,18),12,k.dim); } }
  else if(s.ready&&!hunt)note(L"No microphone was found.");
  heading(L"Sounds of Windows"); if(s.ready){ if(toggle(L"Windows makes sounds",!s.schemeOff,L"For new mail, errors, low battery and so on. Apps still make theirs"))setSounds(s.schemeOff); int v=s.duck; if(pick("duck",L"When you are in a call",v,{L"Silence other sounds",L"Make other sounds much quieter",L"Make other sounds a bit quieter",L"Change nothing"})){ change([&](Sound& c){ c.duck=v; }); job("snd-duck",[v]{ if(!regSet(HKEY_CURRENT_USER,kDuck,L"UserDuckingPreference",(DWORD)v))say(L"Windows would not change that"); }); } }
  heading(L"More"); if(rowSure("snd-fix",L"No sound at all?",L"Restarting the sound part of Windows often helps. It asks for permission",L"Restart sound",L"Sound stops for a few seconds. Go ahead?"))job("snd-fix",[]{
#ifdef BARSMITH_DEMO
      say(L"Sound was restarted"); return;
#endif
      bool ok=runAdmin(L"powershell.exe",L"-NoProfile -WindowStyle Hidden -Command \"Restart-Service -Name Audiosrv -Force -ErrorAction Stop\"",true); say(ok?L"Sound was restarted":L"Sound was not restarted"); switched=true; });
  link(L"Mono sound",L"Both ears get everything. Good with one earbud",L"ms-settings:easeofaccess-audio"); link(L"Other speakers for one app",L"Send music to one place and calls to another",L"ms-settings:apps-volume"); link(L"Bass, surround and effects",L"Every option of each device, in the old Sound window",L"mmsys.cpl"); if(rowBtn(L"Which apps may use the microphone",L"",L"Open"))go("privacy");
}
}
