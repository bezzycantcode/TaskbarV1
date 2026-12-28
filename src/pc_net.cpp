// Laptop settings: Wi-Fi and internet.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include "pc_net_kit.h"
#include <iphlpapi.h>
#include <icmpapi.h>
#include <windns.h>
#include <wlanapi.h>
#include <winhttp.h>
#include <netlistmgr.h>
#include <mutex>
namespace pc {
// ---- what is known about the connection, measured off the UI thread ----
struct Link{ enum K{ NONE,WIFI,CABLE,MOBILE,OTHER } kind=NONE; DWORD idx=0; wstring name,device,ip,ip6,router,dns,mac,netName; ULONG64 speed=0; int cat=-1,inet=-1; bool ready=false; // cat: 0 public, 1 private, 2 work domain; inet: -1 not known
  wstring wifiGen,band,profile,saved0; GUID guid={}; bool wlan=false; int metered=-1; bool cable=false; ULONG64 cableSpeed=0; vector<wstring> saved; bool proxy=false; wstring proxyAt; bool vpn=false; };
static std::mutex mx; static Link cur; static Link link_(){ std::lock_guard<std::mutex> l(mx); return cur; }
static wstring ipText(const SOCKET_ADDRESS& a){ wchar_t b[64]=L""; DWORD n=64; auto s=a.lpSockaddr; if(!s)return b; if(s->sa_family==AF_INET){ BYTE* q=(BYTE*)&((sockaddr_in*)s)->sin_addr; swprintf(b,64,L"%d.%d.%d.%d",q[0],q[1],q[2],q[3]); return b; } typedef LONG(WINAPI*F)(const void*,ULONG,USHORT,wchar_t*,ULONG*); static F f=[]{ F f; dll(L"ntdll.dll","RtlIpv6AddressToStringExW",f); return f; }(); ULONG z=n; return s->sa_family==AF_INET6&&f&&!f(&((sockaddr_in6*)s)->sin6_addr,0,0,b,&z)?b:L""; }
static wstring speedOf(ULONG64 b){ if(!b||b==~0ULL)return L""; wchar_t t[40]; if(b>=1000000000ULL)swprintf(t,40,b%1000000000ULL?L"%.1f Gbps":L"%.0f Gbps",b/1e9); else swprintf(t,40,L"%.0f Mbps",b/1e6); return t; }
struct Wlan{ HANDLE h=0; GUID g={}; bool ok=false; Wlan(){ DWORD v; if(WlanOpenHandle(2,0,&v,&h)){ h=0; return; } WLAN_INTERFACE_INFO_LIST* l=0; if(!WlanEnumInterfaces(h,0,&l)&&l){ if(l->dwNumberOfItems){ g=l->InterfaceInfo[0].InterfaceGuid; ok=true; } WlanFreeMemory(l); } } ~Wlan(){ if(h)WlanCloseHandle(h,0); } };
static void wlanRead(Link& k){
  Wlan w; k.wlan=w.ok; if(!w.ok)return; k.guid=w.g; WLAN_CONNECTION_ATTRIBUTES* a=0; DWORD z=0;
  if(!WlanQueryInterface(w.h,&w.g,wlan_intf_opcode_current_connection,0,&z,(void**)&a,0)&&a){ k.profile=a->strProfileName; auto& q=a->wlanAssociationAttributes; int p=(int)q.dot11PhyType; k.wifiGen=p==11?L"Wi-Fi 7":p==10?L"Wi-Fi 6":p==8?L"Wi-Fi 5":p==7?L"Wi-Fi 4":L""; DOT11_SSID id=q.dot11Ssid; WLAN_BSS_LIST* b=0; if(!WlanGetNetworkBssList(w.h,&w.g,&id,dot11_BSS_type_any,FALSE,0,&b)&&b){ for(DWORD i=0;i<b->dwNumberOfItems;i++)if(!memcmp(b->wlanBssEntries[i].dot11Bssid,q.dot11Bssid,6)){ ULONG f=b->wlanBssEntries[i].ulChCenterFrequency/1000; k.band=f>5925?L"6 GHz":f>4900?L"5 GHz":f>2000?L"2.4 GHz":L""; } WlanFreeMemory(b); } WlanFreeMemory(a); }
  WLAN_PROFILE_INFO_LIST* l=0; if(!WlanGetProfileList(w.h,&w.g,0,&l)&&l){ for(DWORD i=0;i<l->dwNumberOfItems;i++)if(!(l->ProfileInfo[i].dwFlags&1))k.saved.push_back(l->ProfileInfo[i].strProfileName); WlanFreeMemory(l); } }
// Whether Windows holds back on this network ("metered"). Property 4 of the connection manager; 1 = no limit, 2 and 4 = limited
struct Cost{ DWORD cost,source; }; typedef DWORD(WINAPI*WcmQ)(const GUID*,LPCWSTR,int,void*,DWORD*,BYTE**); typedef DWORD(WINAPI*WcmS)(const GUID*,LPCWSTR,int,void*,DWORD,const BYTE*); typedef void(WINAPI*WcmF)(void*);
static int costOf(const GUID& g,const wstring& p){ WcmQ q; WcmF f; if(p.empty()||!dll(L"wcmapi.dll","WcmQueryProperty",q)||!dll(L"wcmapi.dll","WcmFreeMemory",f))return -1; DWORD z=0; BYTE* b=0; int r=-1; if(!q(&g,p.c_str(),4,0,&z,&b)&&b){ if(z>=sizeof(Cost))r=(((Cost*)b)->cost&6)?1:0; f(b); } return r; }
template<class F> static void networks(F f){ INetworkListManager* m=0; CoCreateInstance(__uuidof(NetworkListManager),0,CLSCTX_ALL,__uuidof(INetworkListManager),(void**)&m); if(!m)return; IEnumNetworkConnections* e=0; if(SUCCEEDED(m->GetNetworkConnections(&e))&&e){ INetworkConnection* c=0; ULONG n=0; while(e->Next(1,&c,&n)==S_OK&&n){ GUID g={}; INetwork* w=0; c->GetAdapterId(&g); if(SUCCEEDED(c->GetNetwork(&w))&&w){ f(g,w,c); w->Release(); } c->Release(); c=0; } e->Release(); } m->Release(); }
static const wchar_t* kNetKey=L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings";
static void readLink(){
  Link k; k.ready=true; DWORD best=0; if(GetBestInterface(0x08080808,&best))best=0; ULONG z=32768; vector<BYTE> b; ULONG e=1; for(ULONG fam:{AF_UNSPEC,AF_INET})if(e)do{ b.resize(z); e=GetAdaptersAddresses(fam,GAA_FLAG_INCLUDE_GATEWAYS|GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST,0,(IP_ADAPTER_ADDRESSES*)b.data(),&z); }while(e==ERROR_BUFFER_OVERFLOW&&z<1u<<20); string guid;
  if(!e)for(auto a=(IP_ADAPTER_ADDRESSES*)b.data();a;a=a->Next){ if(a->OperStatus!=IfOperStatusUp||a->IfType==IF_TYPE_SOFTWARE_LOOPBACK)continue; MIB_IF_ROW2 r={}; r.InterfaceIndex=a->IfIndex; bool real=!GetIfEntry2(&r)&&r.InterfaceAndOperStatusFlags.HardwareInterface; if(a->IfType==IF_TYPE_ETHERNET_CSMACD&&real){ k.cable=true; k.cableSpeed=a->TransmitLinkSpeed; } if(a->IfType==IF_TYPE_PPP)k.vpn=true;
    if(!best||a->IfIndex!=best)continue; guid=a->AdapterName; k.idx=best; k.kind=a->IfType==IF_TYPE_IEEE80211?Link::WIFI:a->IfType==243||a->IfType==244?Link::MOBILE:a->IfType==IF_TYPE_ETHERNET_CSMACD&&real?Link::CABLE:Link::OTHER; k.name=a->FriendlyName?a->FriendlyName:L""; k.device=a->Description?a->Description:L""; k.speed=a->TransmitLinkSpeed;
    for(auto u=a->FirstUnicastAddress;u;u=u->Next){ wstring t=ipText(u->Address); int fam=u->Address.lpSockaddr->sa_family; if(fam==AF_INET&&k.ip.empty())k.ip=t; if(fam==AF_INET6&&k.ip6.empty()&&t.compare(0,4,L"fe80"))k.ip6=t; } for(auto g=a->FirstGatewayAddress;g;g=g->Next)if(g->Address.lpSockaddr->sa_family==AF_INET&&k.router.empty())k.router=ipText(g->Address); int n=0; for(auto d=a->FirstDnsServerAddress;d&&n<2;d=d->Next){ wstring t=ipText(d->Address); if(t.empty()||t.compare(0,4,L"fec0")==0)continue; k.dns+=(n++?L", ":L"")+t; }
    for(ULONG i=0;i<a->PhysicalAddressLength;i++){ wchar_t h[8]; swprintf(h,8,L"%ls%02X",i?L"-":L"",a->PhysicalAddress[i]); k.mac+=h; } }
  networks([&](const GUID& g,INetwork* n,INetworkConnection* c){ wchar_t t[64]=L""; StringFromGUID2(g,t,64); if(k.idx&&lowT(t)==lowT(widen(guid))){ NLM_NETWORK_CATEGORY q; if(SUCCEEDED(n->GetCategory(&q)))k.cat=q; NLM_CONNECTIVITY y; if(SUCCEEDED(c->GetConnectivity(&y)))k.inet=(y&(NLM_CONNECTIVITY_IPV4_INTERNET|NLM_CONNECTIVITY_IPV6_INTERNET))!=0; BSTR s=0; if(SUCCEEDED(n->GetName(&s))&&s){ k.netName=s; SysFreeString(s); } } });
  wlanRead(k); k.metered=k.kind==Link::WIFI?costOf(k.guid,k.profile):-1; DWORD on=0; regNum(HKEY_CURRENT_USER,kNetKey,L"ProxyEnable",on); k.proxy=on; regStr(HKEY_CURRENT_USER,kNetKey,L"ProxyServer",k.proxyAt);
#ifdef BARSMITH_DEMO
  { std::lock_guard<std::mutex> l(mx); if(cur.ready)return; } k.kind=Link::WIFI; k.idx=5; k.name=L"Wi-Fi"; k.device=L"Intel(R) Wi-Fi 6 AX201 160MHz"; k.ip=L"192.168.1.42"; k.ip6=L"2a02:c7c:58a1:4d00:91b2:7d0e:33a4:9f10"; k.router=L"192.168.1.1"; k.dns=L"192.168.1.1, 1.1.1.1"; k.mac=L"3C-9C-0F-12-A4-7E"; k.speed=866700000; k.cat=1; k.inet=1; k.wlan=true; k.wifiGen=L"Wi-Fi 6"; k.band=L"5 GHz"; k.profile=L"Home"; k.metered=0; k.saved={L"Home",L"Guest",L"Mum and Dad",L"Coffee Corner",L"Office"}; k.proxyAt=L"proxy.office.lan:8080"; k.proxy=false;
#endif
  std::lock_guard<std::mutex> l(mx); cur=k; }
static void readSoon(){ job("net-read",readLink); }
template<class F> static void sample(F f){ std::lock_guard<std::mutex> l(mx); f(cur); } // change what is shown before Windows confirms it
// ---- networks; the demo has made-up ones ----
#ifdef BARSMITH_DEMO
static net::State demo=[]{ net::State s; s.has=s.radio=true; s.list={{L"Home",L"Home",92,true,true,7},{L"Guest",L"Guest",61,false,false,1},{L"Neighbour 5G",L"",48,true,false,9},{L"BT-Hub-7731",L"",36,true,false,7},{L"Free WiFi",L"",22,false,false,1}}; return s; }();
static net::State nets(){ demo.radio=sys::get()->wifiOn; if(demo.radio)return demo; auto s=demo; s.list.clear(); return s; }
static void look(bool){} static void leave(){ for(auto&n:demo.list)n.on=false; sample([](Link& k){ k.kind=Link::NONE; k.profile=L""; }); }
static void join(const net::Net& n,const wstring& pw){ if(pw==L"wrongpass"){ demo.msg=L"Could not connect. Check the password"; return; } leave(); demo.msg=L""; for(auto&x:demo.list)if(x.ssid==n.ssid){ x.on=true; x.profile=x.ssid; } sample([&](Link& k){ k.kind=Link::WIFI; k.profile=n.ssid; if(std::find(k.saved.begin(),k.saved.end(),n.ssid)==k.saved.end())k.saved.push_back(n.ssid); }); }
#else
static net::State nets(){ return net::get(); } static void look(bool scan){ net::refresh(scan); } static void leave(){ net::disconnect(); } static void join(const net::Net& n,const wstring& pw){ net::connect(n,pw); }
#endif
static std::atomic<bool> again{false};
static void forget(const wstring& name){
#ifdef BARSMITH_DEMO
  for(auto&n:demo.list)if(n.profile==name){ n.profile=L""; if(n.on)leave(); } sample([&](Link& k){ auto& v=k.saved; v.erase(std::remove(v.begin(),v.end(),name),v.end()); }); say(L"Forgot "+name); return;
#endif
  job("net-forget-"+narrow(name),[name]{ Wlan w; DWORD e=w.ok?WlanDeleteProfile(w.h,&w.g,name.c_str(),0):ERROR_NOT_FOUND; say(!e||e==ERROR_NOT_FOUND?L"Forgot "+name:e==ERROR_ACCESS_DENIED?L"This network was set up for everyone here, so only an administrator can forget it":L"Windows could not forget "+name); again=true; readLink(); }); }
static void setCategory(bool priv){
#ifdef BARSMITH_DEMO
  sample([&](Link& k){ k.cat=priv; }); return;
#endif
  Link k=link_(); if(!k.idx)return; sample([&](Link& c){ c.cat=priv; }); job("net-cat",[k,priv]{ bool ok=false; networks([&](const GUID&,INetwork* n,INetworkConnection*){ BSTR s=0; if(SUCCEEDED(n->GetName(&s))&&s){ if(k.netName==s&&SUCCEEDED(n->SetCategory(priv?NLM_NETWORK_CATEGORY_PRIVATE:NLM_NETWORK_CATEGORY_PUBLIC)))ok=true; SysFreeString(s); } });
    if(!ok)ok=runAdmin(L"powershell.exe",L"-NoProfile -WindowStyle Hidden -Command \"Set-NetConnectionProfile -InterfaceIndex "+std::to_wstring(k.idx)+L" -NetworkCategory "+(priv?L"Private":L"Public")+L" -ErrorAction Stop\"",true); say(ok?priv?L"This network is now private":L"This network is now public":L"Nothing was changed"); readLink(); }); }
static void setMetered(bool on){
#ifdef BARSMITH_DEMO
  sample([&](Link& k){ k.metered=on; }); return;
#endif
  Link k=link_(); sample([&](Link& c){ c.metered=on; }); job("net-cost",[k,on]{ WcmS s; Cost c={on?2u:1u,2}; DWORD e=dll(L"wcmapi.dll","WcmSetProperty",s)?s(&k.guid,k.profile.c_str(),4,0,sizeof c,(const BYTE*)&c):1; if(e)say(L"Windows would not change that here. Use its own page"); readLink(); }); }
// The proxy switch is kept by Windows in a bundle of its own, so it is asked and told through WinINet
struct POpt{ DWORD id; union{ DWORD num; wchar_t* str; FILETIME ft; } v; }; struct PList{ DWORD size; wchar_t* conn; DWORD count,error; POpt* o; };
static void setProxy(bool on){
#ifdef BARSMITH_DEMO
  sample([&](Link& k){ k.proxy=on; }); return;
#endif
  sample([&](Link& k){ k.proxy=on; }); job("net-proxy",[on]{ typedef BOOL(WINAPI*Q)(void*,DWORD,void*,DWORD*); typedef BOOL(WINAPI*S)(void*,DWORD,void*,DWORD); Q q; S s; bool ok=false; if(dll(L"wininet.dll","InternetQueryOptionW",q)&&dll(L"wininet.dll","InternetSetOptionW",s)){ POpt o={}; o.id=1; PList l={sizeof l,0,1,0,&o}; DWORD z=sizeof l; if(q(0,75,&l,&z)){ o.v.num=on?o.v.num|2|1:(o.v.num&~2u)|1; ok=s(0,75,&l,sizeof l); s(0,39,0,0); s(0,37,0,0); } } if(!ok)say(L"Windows would not change the proxy"); readLink(); }); }
// ---- "Check my connection" ----
struct Test{ bool run=false,done=false,portal=false; struct Step{ int st=0; wstring t; } s[5]; wstring verdict,help; int ok=0; }; // st: 0 waiting, 1 busy, 2 good, 3 bad, 4 no answer but that is fine
static Test test; static Test testNow(){ std::lock_guard<std::mutex> l(mx); return test; }
static const wchar_t* const kSteps[5]={L"This laptop is on a network",L"The router answers",L"The internet answers",L"Website names can be looked up",L"A website opens"};
static void step(int i,int st,const wstring& t=L""){ { std::lock_guard<std::mutex> l(mx); test.s[i].st=st; test.s[i].t=t; } redraw(); }
static ULONG v4(const wstring& s){ unsigned a[4]={}; if(swscanf(s.c_str(),L"%u.%u.%u.%u",a,a+1,a+2,a+3)!=4)return 0; return a[0]|a[1]<<8|a[2]<<16|a[3]<<24; }
static int ping(ULONG ip,int tries){ if(!ip)return -1; HANDLE h=IcmpCreateFile(); if(h==INVALID_HANDLE_VALUE)return -1; int best=-1; char d[16]="connection test"; BYTE r[sizeof(ICMP_ECHO_REPLY)+64]; for(int i=0;i<tries;i++){ if(IcmpSendEcho(h,ip,d,sizeof d,0,r,sizeof r,1200)){ auto e=(ICMP_ECHO_REPLY*)r; if(!e->Status&&(best<0||(int)e->RoundTripTime<best))best=(int)e->RoundTripTime; } else if(i==1&&best<0)break; } IcmpCloseHandle(h); return best; }
static int webTest(){ // 0 nothing came back, 1 the right page, 2 some other page: a sign-in page
  int res=0; HINTERNET s=WinHttpOpen(L"Barsmith",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,0,0,0); if(!s)return 0; WinHttpSetTimeouts(s,5000,5000,6000,6000); HINTERNET c=WinHttpConnect(s,L"www.msftconnecttest.com",80,0),q=c?WinHttpOpenRequest(c,L"GET",L"/connecttest.txt",0,0,0,WINHTTP_FLAG_REFRESH):0; if(q&&WinHttpSendRequest(q,0,0,0,0,0,0)&&WinHttpReceiveResponse(q,0)){ char b[64]=""; DWORD g=0; WinHttpReadData(q,b,63,&g); res=!strncmp(b,"Microsoft Connect Test",22)?1:2; } if(q)WinHttpCloseHandle(q); if(c)WinHttpCloseHandle(c); WinHttpCloseHandle(s); return res; }
static bool nameTest(){ typedef DNS_STATUS(WINAPI*Q)(PCWSTR,WORD,DWORD,void*,DNS_RECORDW**,void**); typedef void(WINAPI*F)(void*,int); Q q; F f; if(!dll(L"dnsapi.dll","DnsQuery_W",q))return false; DNS_RECORDW* r=0; bool ok=!q(L"www.msftconnecttest.com",1,8,0,&r,0)&&r; if(r&&dll(L"dnsapi.dll","DnsRecordListFree",f))f(r,1); return ok; }
static void runTest(){ { std::lock_guard<std::mutex> l(mx); if(test.run)return; test=Test(); test.run=true; test.s[0].st=1; } job("net-test",[]{
#ifdef BARSMITH_DEMO
    const wchar_t* t[5]={L"Home",L"3 ms",L"14 ms",L"",L""}; for(int i=0;i<5;i++){ step(i,1); Sleep(500); step(i,2,t[i]); } if(true){ std::lock_guard<std::mutex> l(mx); test.run=false; test.done=true; test.ok=1; test.verdict=L"Everything works"; test.help=L"A reply from the internet takes 14 thousandths of a second, which is quick."; return; }
#endif
    readLink(); Link k=link_(); bool self=k.ip.compare(0,8,L"169.254.")==0,on=k.idx&&!k.ip.empty()&&!self; step(0,on?2:3,on?k.profile.empty()||k.kind!=Link::WIFI?k.name:k.profile:L""); auto ms=[](int p){ return p<1?wstring(L"under 1 ms"):std::to_wstring(p)+L" ms"; };
    int r=-1,w=-1,web=0; bool names=false; if(on){ step(1,1); r=ping(v4(k.router),3); step(1,r>=0?2:4,r>=0?ms(r):L"no answer"); step(2,1); w=ping(v4(L"1.1.1.1"),3); if(w<0)w=ping(v4(L"8.8.8.8"),3); step(2,w>=0?2:4,w>=0?ms(w):L"no answer"); step(3,1); names=nameTest(); step(3,names?2:3); step(4,1); web=webTest(); step(4,web==1?2:3); if(web!=1){ if(r<0)step(1,3,L"no answer"); if(w<0)step(2,3,L"no answer"); } }
    wstring v,h; bool gpart=k.kind==Link::OTHER;
    if(self){ v=L"The router did not give this laptop an address"; h=L"Disconnect and connect again. If that does not help, switch the router off for ten seconds."; }
    else if(!on){ v=L"This laptop is not on any network"; h=L"Pick a Wi-Fi network at the top of this page, or plug in a cable."; }
    else if(web==1){ v=L"Everything works"; h=w<0?L"Some networks do not answer every test. That is nothing to worry about.":w<60?L"A reply from the internet takes "+ms(w)+L", which is quick.":w<150?L"A reply from the internet takes "+ms(w)+L". Fine for most things, a little slow for calls and games.":L"But replies are slow: "+ms(w)+L". Somebody may be using a lot of the connection, or the Wi-Fi signal is weak."; }
    else if(web==2){ v=L"This network wants you to sign in first"; h=L"That is normal in hotels, cafes and trains. Open the sign-in page and follow the steps."; }
    else if(w<0&&r<0&&!gpart){ v=L"The router does not answer"; h=L"The trouble is between this laptop and the router. Move closer to it, or switch it off for ten seconds and on again."; }
    else if(w<0){ v=L"The network is fine, but the internet does not answer"; h=gpart?L"You are connected through a VPN or something like it. Switch that off and try again.":L"Your router answers, so the trouble is after it. Restart the router; if that does not help, ask your internet provider."; }
    else if(!names){ v=L"The internet is there, but website names cannot be looked up"; h=L"Press Clear website addresses below, and restart the router if that does not help."; }
    else { v=L"The connection is there, but websites do not open"; h=k.proxy?L"A proxy is switched on. Try switching it off below.":L"A VPN, a proxy or a protection program may be in the way."; }
    std::lock_guard<std::mutex> l(mx); test.run=false; test.done=true; test.portal=web==2; test.ok=web==1?1:web==2?2:0; test.verdict=v; test.help=h; }); }
static void flushDns(){ job("net-flush",[]{ typedef BOOL(WINAPI*F)(); F f; bool ok=dll(L"dnsapi.dll","DnsFlushResolverCache",f)&&f();
#ifdef BARSMITH_DEMO
    ok=true;
#endif
    say(ok?L"Done. Try the website again":L"Windows would not clear them"); }); }
// ---- the page ----
static wstring sel,pw,tried; static bool savedOpen=false,detailsOpen=false,showPw=false;
void netPOpen(){ sel=pw=L""; look(true); readSoon(); }
static bool pill(RectF r,const wstring& t){ bool o=over(r); gfx::fill(r,(r.bottom-r.top)/2,o?0x4CFFFFFF:0x2EFFFFFF); gfx::text(t,r,12.5f,0xFFFFFFFF,gfx::C,600); return press(r); }
static const wchar_t* strength(int q){ return q>=72?L"strong signal":q>=50?L"good signal":q>=28?L"fair signal":L"weak signal"; }
// The coloured block at the top: what you are connected to, right now
static void hero(const Link& k,const net::State& s){
  const net::Net* on=0; for(auto&n:s.list)if(n.on)on=&n; auto& st=shell::st; bool wifi=on||k.kind==Link::WIFI,any=wifi||k.kind!=Link::NONE,wait=s.msg.compare(0,13,L"Connecting to")==0; RectF h=RC(X,Y,CW,154); const Col W=0xFFFFFFFF,S=0xCCFFFFFF; Col a=any?mix(ac(),0xFF000000,.30f):0xFF5B616C,b=any?mix(ac(),0xFF1B1040,.62f):0xFF3A3E47; gfx::gradient(h,22,a,b,false);
  int q=on?on->q:st.wifi>=0?st.wifi:0; wstring name=on?on->ssid:k.kind==Link::WIFI&&!st.ssid.empty()?st.ssid:k.kind==Link::WIFI?k.profile:k.kind==Link::CABLE?L"Connected by cable":k.kind==Link::MOBILE?L"Mobile internet":k.kind==Link::OTHER?k.name:wait?s.msg:!k.ready?L"Looking...":L"Not connected";
  gfx::circle(X+50,Y+50,27,0x24FFFFFF,true); if(wifi)waves(X+50,Y+49,30,q,W); else if(k.kind==Link::CABLE){ float x=X+50,y=Y+50; gfx::stroke(RC(x-11,y-10,22,16),3,W,2); gfx::line(x,y+6,x,y+12,W,2); for(int i=-1;i<2;i++)gfx::line(x+i*5,y-10,x+i*5,y-5,W,1.8f); } else sys::sym(sys::WIFI,X+50,Y+49,27,k.kind==Link::NONE?S:W,k.kind==Link::NONE);
  wstring sub; auto add=[&](const wstring& t){ if(!t.empty())sub+=(sub.empty()?L"":L"  \u00b7  ")+t; }; if(any){ add(k.inet==0?L"Connected, but no internet":L"Connected"); if(wifi){ add(strength(q)); add(k.wifiGen); add(k.band); } else if(k.kind==Link::CABLE)add(speedOf(k.speed)); } else if(!wait)add(s.has&&!s.radio?L"Wi-Fi is switched off":s.has?L"Pick a network below":L"Plug in a cable to go online"); if(k.vpn&&k.kind!=Link::OTHER)add(L"VPN is on");
  gfx::text(name,RC(X+92,Y+25,CW-92-(wifi?146:24),28),20,W,gfx::L,700); gfx::text(sub,RC(X+92,Y+54,CW-92-(wifi?136:24),20),12.5f,S); if(on&&pill(RC(h.right-24-108,Y+34,108,32),L"Disconnect"))leave();
  if(any){ sys::need(sys::NET); auto n=sys::get(); float y=Y+96,w=(CW-48)/3; auto cell=[&](int i,const wstring& t,const wstring& v,int arrow){ float x=X+24+i*w; gfx::text(t,RC(x,y,w-10,16),11.5f,S); gfx::text(v,RC(x+(arrow?19:0),y+16,w-26,24),16,W,gfx::L,650); if(arrow)sys::sym(arrow==1?sys::DOWN:sys::UP,x+6,y+28,13,W); }; gfx::line(X+24,Y+86,h.right-24,Y+86,0x26FFFFFF,1); cell(0,L"Coming in now",sys::speed(n->down),1); cell(1,L"Going out now",sys::speed(n->up),2); if(!speedOf(k.speed).empty())cell(2,wifi?L"Speed to the router":L"Speed of the cable",speedOf(k.speed),0); }
  Y+=164; }
static void padlock(float x,float y,Col c){ gfx::fill(RC(x-5,y-1,10,8),2.2f,c); gfx::arc(x,y-1,3.2f,180,360,c,1.5f); }
static void list(const net::State& s){
  for(auto&n:s.list){ bool op=sel==n.ssid,saved=!n.profile.empty(),ask=!n.on&&n.secure&&!saved,own=ask&&!(n.auth==4||n.auth==7||n.auth==9); RectF r=block(54); if(over(r)&&!op)gfx::fill(RC(r.left+8,r.top+4,CW-16,46),12,alpha(k.hov,.5f)); waves(X+34,r.top+27,21,n.q,n.on?ac():k.tx); gfx::text(n.ssid,RC(X+60,r.top+9,CW-150,20),13.5f,k.tx,gfx::L,n.on?700:500); gfx::text(n.on?L"Connected":saved?L"Saved, no password needed":n.secure?L"Needs a password":L"Open to anyone, no password",RC(X+60,r.top+28,CW-150,18),12,n.on?(k.lite?mix(ac(),0xFF000000,.35f):ac()):k.dim);
    if(n.on)tick(r.right-52,r.top+27,k.lite?mix(ac(),0xFF000000,.2f):ac(),2.2f); else if(n.secure)padlock(r.right-52,r.top+25,k.dim); chevron(r.right-26,r.top+27,op,k.dim); if(press(r)){ sel=op?L"":n.ssid; pw=L""; showPw=false; if(!op&&ask&&!own)focus("wifipw"); redraw(); return; } if(!op)continue;
    float x=X+60,w=CW-60-18; if(own){ gfx::text(L"This is a work or school network with a sign-in of its own. Windows has to set it up the first time.",RC(x,Y,w,36),12,k.dim,gfx::L,400,L"",true); if(button(RC(x,Y+40,150,32),L"Set up in Windows",MAIN))openUri(L"ms-settings:network-wifi"); Y+=86; continue; }
    if(ask){ bool ent=field("wifipw",RC(x,Y,w-190,34),pw,L"Type the password",!showPw); if(button(RC(x+w-182,Y+1,76,32),showPw?L"Hide":L"Show"))showPw=!showPw; bool ok=pw.size()>=8; if((button(RC(x+w-98,Y+1,98,32),L"Connect",MAIN,ok)||ent)&&ok){ join(n,pw); tried=n.ssid; pw=sel=L""; redraw(); return; } gfx::text(!pw.empty()&&!ok?L"A Wi-Fi password has at least 8 characters":L"It is often on a sticker on the router",RC(x+2,Y+38,w,18),12,k.dim); Y+=64; continue; }
    if(button(RC(x,Y,110,32),n.on?L"Disconnect":L"Connect",n.on?PLAIN:MAIN)){ if(n.on)leave(); else join(n,L""); sel=L""; redraw(); return; } static wstring sure; static ULONGLONG at; if(saved){ bool a=sure==n.ssid&&GetTickCount64()-at<6000; if(button(RC(x+118,Y,a?126:96,32),a?L"Really forget?":L"Forget",a?DANGER:PLAIN)){ if(a){ sure=L""; forget(n.profile); sel=L""; redraw(); return; } sure=n.ssid; at=GetTickCount64(); } } else if(!n.secure)gfx::text(L"Others here could see what you do on sites without a lock.",RC(x+124,Y,w-124,32),12,k.dim); Y+=46; } }
void netP(){
  sys::need(sys::QUICK); auto q=sys::get(); auto s=nets(); if(every("net-read",4000))readSoon(); if(every("net-scan",25000))look(true); if(again&&!s.busy){ again=false; look(false); } Link c=link_(); if(!q->wifiOn&&c.kind==Link::WIFI){ c.kind=Link::NONE; c.idx=0; } const net::Net* on=0; for(auto&n:s.list)if(n.on)on=&n; static wstring told; if(s.msg!=told){ told=s.msg; if(!told.empty()&&told.compare(0,13,L"Connecting to")){ say(told); if(!tried.empty()&&told.find(L"password")!=wstring::npos)sel=tried; tried=L""; } if(told.empty())readSoon(); }
  if(!searching())hero(c,s); else { if(on&&rowBtn(L"Disconnect from "+on->ssid,L"Leave this Wi-Fi network",L"Disconnect"))leave(); if(rowBtn(L"Choose a Wi-Fi network",L"Every WiFi network nearby",L"Show"))go("net"); }
  bool has=s.has||q->wifi; heading(L""); if(has){ if(toggle(L"Wi-Fi",q->wifiOn,searching()?L"Wireless internet (WiFi)":q->wifiOn?L"":L"Networks nearby show up here when it is on"))sys::setWifi(!q->wifiOn); }
  if(has&&q->wifiOn&&!searching()){ if(s.denied){ note(L"Windows only shows nearby networks to apps when Location is on. Barsmith does not look at where you are.",warn()); if(rowBtn(L"Location for desktop apps",L"",L"Open"))openUri(L"ms-settings:privacy-location"); } else if(s.list.empty())note(s.busy?L"Looking for networks...":L"No networks found nearby."); list(s); }
  if(!has&&c.ready&&!searching())note(L"No Wi-Fi was found in this laptop. A cable works without it.");
  if(c.cable&&c.kind!=Link::CABLE)info(L"Cable",L"Plugged in"+(speedOf(c.cableSpeed).empty()?L"":L", "+speedOf(c.cableSpeed)));
  if(c.idx){ heading(L"This connection"); if(c.cat==2)info(L"Kind of network",L"Work or school",L"Your organisation looks after this one"); else if(c.cat>=0){ int v=c.cat==1?0:1; if(choice(L"Can other devices here see this laptop?",v,{L"Yes, at home",L"No, hide it"},c.cat==1?L"Shared files and printers work. Only right for a network you trust (a private network).":L"Safest in cafes, hotels and trains (a public network)."))setCategory(v==0); }
    if(c.metered>=0){ if(toggle(L"Go easy on data",c.metered==1,L"For phone hotspots and limited plans: Windows puts off big downloads (a metered connection)"))setMetered(!c.metered); }
    if(fold(L"Details",L"Addresses and hardware. Click one to copy it",detailsOpen)){ info(L"IP address",c.ip.empty()?L"None":c.ip,L"This laptop's number on the network"); if(!c.ip6.empty())info(L"IPv6 address",c.ip6); if(!c.router.empty())info(L"Router",c.router,L"Type this in a browser to open the router's own settings"); if(!c.dns.empty())info(L"DNS servers",c.dns,L"They look up the names of websites"); if(!speedOf(c.speed).empty())info(L"Link speed",speedOf(c.speed)); if(!c.mac.empty())info(L"Hardware address (MAC)",c.mac); info(L"Adapter",c.device); } }
  heading(L"Something not working?"); auto t=testNow(); if(rowBtn(L"Check my connection",L"Tests each step to the internet and says where it stops",t.run?L"Checking...":t.done?L"Check again":L"Check",MAIN,!t.run))runTest();
  if((t.run||t.done)&&!searching()){ float hh=t.done?gfx::height(t.help,12.5f,CW-74)+(t.portal?88:52):0; RectF r=block(5*28+20+hh); float y=r.top+10; for(int i=0;i<5;i++,y+=28){ auto& z=t.s[i]; float cx=X+31,cy=y+14; if(z.st==2){ gfx::circle(cx,cy,9,good(),true); tick(cx,cy,0xFFFFFFFF,1.8f); } else if(z.st==3){ gfx::circle(cx,cy,9,bad(),true); cross(cx,cy,0xFFFFFFFF,1.8f); } else if(z.st==1)dots(cx,cy,ac()); else gfx::circle(cx,cy,z.st==4?9:4,alpha(k.dim,.4f),true); gfx::text(kSteps[i],RC(X+54,y,CW-190,28),13,z.st?k.tx:k.dim,gfx::L,z.st==1?600:400); gfx::text(z.t,RC(r.right-148,y,130,28),12.5f,k.dim,gfx::R); }
    if(t.done){ Col co=t.ok==1?good():t.ok==2?warn():bad(); RectF b=RC(X+12,y+8,CW-24,hh-10); gfx::fill(b,12,alpha(co,.13f)); gfx::text(t.verdict,RC(b.left+16,b.top+9,CW-60,20),13.5f,k.tx,gfx::L,700); gfx::text(t.help,RC(b.left+16,b.top+30,CW-74,hh),12.5f,k.dim,gfx::L,400,L"",true); if(t.portal&&button(RC(b.left+16,b.bottom-40,170,30),L"Open the sign-in page",MAIN))openUri(L"http://www.msftconnecttest.com/redirect"); } else ani("net-dots",GetTickCount()/250%2?1.f:0.f); }
  if(rowBtn(L"Clear website addresses",L"Helps when one website will not open though others do (flush DNS)",L"Clear"))flushDns(); link(L"Reset all network settings",L"The last resort: forgets every network and restarts the laptop",L"ms-settings:network-status");
  if(!c.saved.empty()&&!searching()){ heading(L""); if(fold(L"Saved networks",std::to_wstring(c.saved.size())+(c.saved.size()==1?L" network":L" networks")+L" this laptop joins by itself",savedOpen))for(auto&n:c.saved)if(rowSure(("fg"+narrow(n)).c_str(),n,n==c.profile?L"Connected now":L"",L"Forget",L"You will need the password to connect again")){ forget(n); break; } } else if(searching()&&rowBtn(L"Forget a saved network",L"Wi-Fi networks this laptop joins by itself",L"Show")){ savedOpen=true; go("net"); }
  heading(L"More"); if(!c.proxyAt.empty()||c.proxy){ if(toggle(L"Use a proxy",c.proxy,L"Sends websites through "+(c.proxyAt.empty()?wstring(L"another computer"):c.proxyAt)+L". Some offices need it; otherwise keep it off"))setProxy(!c.proxy); }
  link(L"Aeroplane mode",L"Switches off everything wireless",L"ms-settings:network-airplanemode"); link(L"Mobile hotspot",L"Share this laptop's internet with your phone and others",L"ms-settings:network-mobilehotspot"); link(L"VPN",L"A private way into work, or around the web",L"ms-settings:network-vpn"); link(L"Proxy",L"Send websites through another computer",L"ms-settings:network-proxy"); }
}
