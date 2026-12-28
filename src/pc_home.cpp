// Laptop settings: the first page.
#include "pc.h"
namespace pc {
void homePOpen(){}
static void stat(RectF r,const wstring& big,const wstring& small,float part,Col c,Col fg){ float R=23,cx=r.left+R+2,cy=(r.top+r.bottom)/2; tl::ring(cx,cy,R,5.5f,part,c,fg); gfx::text(big,RC(cx-R,cy-R,2*R,2*R),12.5f,fg,gfx::C,700); gfx::text(small,RC(cx+R+12,cy-19,r.right-cx-R-12,38),12.5f,alpha(fg,.82f),gfx::L,500,L"",true); }
void homeP(){
  sys::need(sys::QUICK|sys::MIC|sys::DRIVES|sys::CPU); auto s=sys::get(); auto& st=shell::st;
  if(!searching()){
    static wstring name=[]{ wchar_t b[128]=L""; DWORD n=128; GetComputerNameExW(ComputerNamePhysicalDnsHostname,b,&n); return wstring(b); }(); SYSTEMTIME t; GetLocalTime(&t); wchar_t u[128]=L""; DWORD un=128; GetUserNameW(u,&un); const wchar_t* hi=t.wHour<5?L"Good night":t.wHour<12?L"Good morning":t.wHour<18?L"Good afternoon":L"Good evening";
    RectF h=RC(X,Y,CW,166); Col a=mix(ac(),0xFF000000,.30f),b=mix(ac(),0xFF1B1040,.62f); gfx::gradient(h,22,a,b,false); gfx::circle(h.right-84,h.top+72,60,0x10FFFFFF,true); gfx::circle(h.right-140,h.top+58,40,0x0EFFFFFF,true); const Col W=0xFFFFFFFF;
    gfx::text(hi,RC(X+24,Y+18,CW-48,32),23,W,gfx::L,700); gfx::text(name+(winBuild()>=22000?L"  \u00b7  Windows 11":L"  \u00b7  Windows 10")+L"  \u00b7  "+sys::upFor(),RC(X+24,Y+50,CW-48,20),12.5f,0xD0FFFFFF);
    float x=X+24,y=Y+88,cw=(CW-48)/3; if(st.bat>=0){ int m=power::minutesLeft(); wstring d=st.charging?L"Battery\ncharging":m>0?L"Battery\n"+std::to_wstring(m/60)+L" h "+std::to_wstring(m%60)+L" min left":L"Battery"; stat(RC(x,y,cw,58),std::to_wstring(st.bat)+L"%",d,st.bat/100.f,st.bat<20&&!st.charging?0xFFFF6B5E:0xFF7CF29C,W); x+=cw; }
    for(auto&d:s->drives)if(d.sys&&d.total){ float p=1-(float)((double)d.free/d.total); stat(RC(x,y,cw,58),std::to_wstring((int)roundf(p*100))+L"%",L"Storage\n"+sys::size(d.free)+L" free",p,p>.9f?0xFFFF6B5E:0xFFFFFFFF,W); x+=cw; break; }
    stat(RC(x,y,cw,58),std::to_wstring(s->ram)+L"%",L"Memory\n"+sys::size(s->memUsed)+L" in use",s->ram/100.f,s->ram>89?0xFFFF6B5E:0xFFFFFFFF,W); Y+=180;
    // the switches used most
    struct T{ const wchar_t* n; bool has,on; sys::Sym i; Col c; const char* page; }; T q[]={{L"Wi-Fi",s->wifi,s->wifiOn,sys::WIFI,0,"net"},{L"Bluetooth",s->bt,s->btOn,sys::BT,0,"bt"},{L"Dark mode",true,s->dark,sys::MOON,0,"look"},{L"Microphone",s->mic,!s->muted,sys::MICRO,0,"sound"},{L"Stay awake",true,sys::awake(),sys::CUP,0,"battery"}};
    float g=10,w=(CW-g*4)/5; for(int i=0;i<5;i++){ T& z=q[i]; RectF r=RC(X+i*(w+g),Y,w,86); bool on=z.has&&z.on,mute=i==3&&z.has&&!z.on; float p=ani("tile"+std::to_string(i),on?1:0); gfx::fill(r,18,mix(k.card,ac(),p)); gfx::stroke(r,18,alpha(k.line,1-p),1); if(over(r))gfx::fill(r,18,k.lite&&p<.5f?0x0A000000:0x14FFFFFF); Col c=mix(z.has?k.tx:k.dim,onAc(),p); sys::sym(z.i,r.left+27,r.top+28,22,mute?bad():c,mute); gfx::text(z.n,RC(r.left+16,r.top+44,w-22,18),12.5f,c,gfx::L,600); gfx::text(!z.has?L"Not found":i==0&&on&&!st.ssid.empty()?st.ssid:mute?L"Muted":on?L"On":L"Off",RC(r.left+16,r.top+61,w-22,16),11,alpha(c,.75f));
      if(press(r)){ if(!z.has)go(z.page); else if(i==0)sys::setWifi(!z.on); else if(i==1)sys::setBt(!z.on); else if(i==2)sys::setDark(!z.on); else if(i==3)sys::setMic(z.on); else sys::setAwake(!z.on); } } Y+=96; }
  heading(L""); int b=power::level(); if(b>=0){ if(slider("hbri",L"Brightness",b,1,100))power::want(b); } if(st.audio){ int v=(int)roundf(st.vol*100); if(slider("hvol",L"Volume",v,0,100)){ if(st.muted)shell::toggleMute(); shell::setVolume(v/100.f); } }
  if(!searching()){ endGroup(); Y+=8; float g=10,w=(CW-g*2)/3; int n=0; for(size_t i=1;i<pages.size();i++,n++){ RectF r=RC(X+(n%3)*(w+g),Y+(n/3)*(76+g),w,76); bool o=over(r); gfx::fill(r,18,o?k.hov:k.card); gfx::stroke(r,18,k.line,1); pcChip(RC(r.left+14,r.top+20,36,36),pages[i].col,pages[i].ico); gfx::text(pages[i].name,RC(r.left+62,r.top+17,w-70,20),13.5f,k.tx,gfx::L,600); gfx::text(pages[i].desc,RC(r.left+62,r.top+37,w-68,18),11.5f,k.dim); if(press(r)){ go(pages[i].id); return; } } Y+=((n+2)/3)*(76+g); }
  heading(L"Opening this window"); if(toggle(L"Windows key + I opens this window",cfg.pcWin,L"Instead of the Windows settings app")){ cfg.pcWin=!cfg.pcWin; cfgSaveSoon(); }
  bool on=cfgWhere("laptop")>=0; if(toggle(L"Show its icon on the bar",on)){ if(on)cfgRemove("laptop"); else cfgPlace("laptop",Z_RIGHT,0); barApply(); cfgSaveSoon(); settingsInvalidate(); }
  if(rowBtn(L"Barsmith settings",L"The bar itself: themes, widgets and layouts",L"Open"))openSettings();
}
}
