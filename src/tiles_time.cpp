// The tiles about time, weather and the day.
#include "timekit.h"
float focusPanel(); float citiesPanel(); void citiesOpened();
static const float PI2=.0174533f;
static float inner(float h){ return h-2*std::min(5.f,h*.1f)-6; } // how high the inside of a tile is on a bar of this height
static float lerp(float h,float a,float b){ return a+(b-a)*std::max(0.f,std::min(1.f,(h-26)/38)); } // a on the lowest bars, b on the tall ones
static float tw(const wstring& t,float s,int w=700){ return gfx::measure(t,s,w,cfg.font); }
static wstring n2(int v){ wchar_t b[8]; swprintf(b,8,L"%02d",v); return b; }
static wstring deg(float t){ int v=(int)roundf(t); return (v<0?L"\u2212"+std::to_wstring(-v):std::to_wstring(v))+L"\u00b0"; }
static SYSTEMTIME local(){ SYSTEMTIME t; GetLocalTime(&t);
#ifdef BARSMITH_DEMO
  if(auto s=getenv("CLOCK")){ int h=0,m=0; sscanf(s,"%d:%d",&h,&m); int k=h*60+m+(int)(GetTickCount64()/60000%2); t.wHour=k/60; t.wMinute=k%60; }
#endif
  return t; }
static wstring hourName(int h){ return cfg.clock24?n2(h)+L":00":std::to_wstring(h%12?h%12:12)+(h<12?L" AM":L" PM"); }
// Clicks come with the place on the bar; this gives the place inside the tile, 0 to its width, whatever size the tile was given.
static float inside(const char* id,float x,RectF r,float w){ auto st=styleOf(id); float k=cfg.glyph/100.f*st.size/100.f,lw=st.label.empty()?0:gfx::measure(st.label,cfg.fontSize,cfg.bold?600:400,cfg.font)+8; return (x-((r.left+r.right)/2-lw/2))/std::max(.1f,k)+w/2; }
static RectF wide(RectF r,float by){ return RectF{r.left-by,r.top,r.right+by,r.bottom}; }
static bool minuteTick(int& was){ SYSTEMTIME t=local(); int v=t.wHour*60+t.wMinute+t.wDay*1440; if(v==was)return false; was=v; return true; }
// ---- focus ----
static float fNum(float hi){ return lerp(hi,16,27); }
static wstring fWide(){ return std::max(cfg.focusLen,cfg.focusBreak)>=60?L"0:00:00":L"00:00"; }
static float fText(float hi){ return std::max(tw(fWide(),fNum(hi)),tw(L"Break 12/12",lerp(hi,9,12))); }
static float fBig(float hi){ return hi*.84f; } static float fSmall(float hi){ return hi*.68f; }
static float focusW(float h){ float hi=inner(h); return ceilf(fText(hi)+12+fSmall(hi)+6+fBig(hi)); }
static void focusDraw(const TileIn& in){ auto s=focus::get(); RectF r=in.r; float hi=r.bottom-r.top,cy=(r.top+r.bottom)/2,sm=lerp(hi,9,12),nz=fNum(hi); Col c=focus::colour(s.brk); bool lit=s.flash&&(GetTickCount()/500)%2==0; RectF o=RectF{r.left-(cfg.tiles?8:4),r.top-3,r.right+(cfg.tiles?8:4),r.bottom+3};
  if(lit)gfx::fill(o,cfg.tileRadius,alpha(c,.34f)); if(s.on||s.flash)gfx::stroke(o,cfg.tileRadius,c,2);
  float l1=sm*1.25f,l2=nz*1.04f,y=cy-(l1+l2)/2; wstring a=s.done?L"All done":s.brk?L"Break":L"Focus"; gfx::text(a,RC(r.left,y,120,l1),sm,c,gfx::L,700,cfg.font); if(!s.done)gfx::text(std::to_wstring(s.round)+L"/"+std::to_wstring(cfg.focusRounds),RC(r.left+tw(a,sm)+4,y,60,l1),sm,alpha(in.fg,.6f),gfx::L,600,cfg.font); tl::num(focus::clock(s.left),RC(r.left,y+l1-nz*.04f,fText(hi)+8,l2),nz,in.fg);
  float R=fBig(hi)/2,q=fSmall(hi)/2,x=r.right-R,x2=r.right-2*R-6-q; bool h1=in.mx>=x-R-3,h2=!h1&&in.mx>=x2-q-3; tl::round(x2,cy,q,alpha(in.fg,h2?.24f:.12f)); gfx::icon(gfx::NEXT,x2,cy,q*1.15f,in.fg); tl::round(x,cy,R,c); if(h1)tl::round(x,cy,R,in.down?0x22000000:0x26FFFFFF); gfx::icon(s.on?gfx::PAUSE:gfx::PLAY,x+(s.on?0:R*.05f),cy,R*1.15f,0xFFFFFFFF); }
static bool focusClick(float x,RectF r){ float hi=inner((float)cfg.height),w=focusW((float)cfg.height),u=inside("focus",x,r,w); if(u>=w-fBig(hi)-3){ focus::toggle(); return true; } if(u>=w-fBig(hi)-6-fSmall(hi)-3){ focus::skip(); return true; } return false; }
static bool focusTick(){ static wstring was; bool e=focus::step(); auto s=focus::get(); wstring n=focus::clock(s.left)+(s.on?L"1":L"0")+(s.brk?L"b":L"f")+std::to_wstring(s.round)+(s.flash?(GetTickCount()/500)%2?L"x":L"y":L"")+std::to_wstring(cfg.focusRounds); if(n==was&&!e)return false; was=n; return true; }
static wstring focusTip(){ auto s=focus::get(); int m=(int)ceil(s.left/60); wstring t=std::to_wstring(m)+(m==1?L" minute":L" minutes"); return s.done?L"All rounds done. Well done!":s.on?(s.brk?L"Break, back at ":L"Focus until ")+focus::endsAt():s.fresh?(s.brk?L"Start a break of ":L"Start focusing for ")+t:L"Paused with "+t+L" left"; }
static void focusMenu(vector<MenuItem>& m){ auto s=focus::get(); m.push_back({s.on?L"Pause":L"Start",[]{ focus::toggle(); barInvalidate(); }}); m.push_back({s.brk?L"Skip this break":L"Skip this round",[]{ focus::skip(); barInvalidate(); }}); m.push_back({L"Start over",[]{ focus::reset(); barInvalidate(); }}); }
// ---- flip clock ---- a card turns over by drawing the old upper half shrinking down to the fold, then the new lower half growing out of it
static float flipH(float hi){ return std::min(hi,54.f); } static float flipCard(float hi){ return ceilf(tw(L"00",flipH(hi)*.68f)+flipH(hi)*.26f); }
static int flipCards(){ return cfg.seconds?3:2; }
static float flipW(float h){ float hi=inner(h); return flipCards()*(flipCard(hi)+4)-4+(cfg.clock24?0:5+ceilf(tw(L"PM",lerp(hi,8.5f,11)))); }
struct Flap{ wstring now,old; double at=0; };
static double secs(){ static LARGE_INTEGER f; LARGE_INTEGER c; if(!f.QuadPart)QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart/f.QuadPart; }
static void flipDraw(const TileIn& in){ static Flap fl[3]; SYSTEMTIME t=local(); int h12=t.wHour%12?t.wHour%12:12; wstring v[3]={cfg.clock24?n2(t.wHour):std::to_wstring(h12),n2(t.wMinute),n2(t.wSecond)}; float hi=in.r.bottom-in.r.top,h=flipH(hi),w=flipCard(hi),x=in.r.left,cy=(in.r.top+in.r.bottom)/2,y=cy-h/2,z=h*.68f,rad=h*.17f; bool moving=false;
  Col up=in.lite?0xFFFFFFFF:0xFF4A4E59,lo=in.lite?0xFFEEF0F4:0xFF3A3E48,ink=in.lite?0xFF1A1C20:0xFFF6F7FA;
  for(int i=0;i<flipCards();i++,x+=w+4){ auto& f=fl[i]; if(f.now!=v[i]){ f.old=f.now; f.now=v[i]; f.at=f.old.empty()||!cfg.animate?0:secs(); } float p=f.at?(float)((secs()-f.at)/.42):1; if(p>=1||p<0){ p=1; f.at=0; } else moving=true; RectF c=RC(x,y,w,h);
    auto half=[&](const wstring& s,float a,float b,bool top,float shade){ if(b-a<.4f)return; gfx::clip(RectF{x-1,a,x+w+1,b}); gfx::fill(c,rad,top?up:lo); tl::num(s,RectF{x-6,y-h*.2f-h*.035f,x+w+6,y+h*1.2f-h*.035f},z,ink,gfx::C); if(shade>0)gfx::fill(c,rad,alpha(0xFF000000,shade)); gfx::unclip(); };
    half(f.now,y-1,cy,true,0); half(p<1?f.old:f.now,cy,y+h+1,false,0); if(p<.5f){ float k=cosf(p*180*PI2); half(f.old,cy-h/2*k,cy,true,.30f*(1-k)); } else if(p<1){ float k=-cosf(p*180*PI2); half(f.now,cy,cy+h/2*k,false,.30f*(1-k)); }
    gfx::fill(RC(x,cy-.6f,w,1.2f),0,in.lite?0x2A000000:0x8C000000); if(in.lite)gfx::stroke(c,rad,0x1E000000,1); }
  if(!cfg.clock24){ float s=lerp(hi,8.5f,11); gfx::text(t.wHour<12?L"AM":L"PM",RC(x+1,y+h-s*1.5f,30,s*1.5f),s,alpha(in.fg,.65f),gfx::L,700,cfg.font); } if(moving)barInvalidate(); }
static int stamp(){ SYSTEMTIME t=local(); return t.wDay*86400+t.wHour*3600+t.wMinute*60+(cfg.seconds?t.wSecond:0); }
static bool flipTick(){ static int was=-1; int n=stamp(); if(n==was)return false; was=n; return true; } static bool analogTick(){ static int was=-1; int n=stamp(); if(n==was)return false; was=n; return true; }
static wstring timeTip(){ wchar_t b[160]=L""; SYSTEMTIME t=local(); GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,DATE_LONGDATE,&t,0,b,160,0); return b; }
// ---- analogue clock ----
static float analogW(float h){ return inner(h)+2; }
static void analogDraw(const TileIn& in){ float R=(in.r.bottom-in.r.top)/2+1; cities::dial((in.r.left+in.r.right)/2,(in.r.top+in.r.bottom)/2,R,local(),in.lite?0xFFFFFFFF:alpha(in.fg,.10f),in.fg,alpha(in.fg,.14f),cfg.seconds!=0); }
// ---- world clocks ---- a dial over a name; on low bars the name and time stand beside it
static vector<cities::City> four(){ auto v=cities::list(); if(v.size()>4)v.resize(4); return v; }
static float cityCol(float hi,const cities::City& c){ return hi<34?hi*.92f+5+std::max(tw(cities::code(c),9.5f),tw(L"00:00",9.5f,600)):std::max(hi*.72f,tw(cities::code(c),lerp(hi,9,11.5f)))+2; }
static float citiesW(float h){ float hi=inner(h),w=-10; for(auto&c:four())w+=cityCol(hi,c)+10; return ceilf(w); }
static void citiesDraw(const TileIn& in){ RectF r=in.r; float hi=r.bottom-r.top,x=r.left; for(auto&c:four()){ float w=cityCol(hi,c); SYSTEMTIME t={}; bool ok=cities::now(c.key,t); if(hi<34){ float R=hi*.46f,cy=(r.top+r.bottom)/2; if(ok)cities::dial(x+R,cy,R,t); wchar_t b[16]; swprintf(b,16,L"%d:%02d",cfg.clock24?t.wHour:t.wHour%12?t.wHour%12:12,t.wMinute); tl::txt(cities::code(c),RC(x+2*R+5,cy-13,60,13),9.5f,in.fg,0,700); tl::txt(ok?b:L"\u2013",RC(x+2*R+5,cy,60,13),9.5f,alpha(in.fg,.7f),0,600); }
    else { float s=lerp(hi,9,11.5f),R=(hi-s*1.3f)/2; if(ok)cities::dial(x+w/2,r.top+R,R,t); tl::txt(cities::code(c),RC(x-6,r.bottom-s*1.25f,w+12,s*1.35f),s,alpha(in.fg,.75f),gfx::C,700); } x+=w+10; } }
static bool citiesTick(){ static int was=-1; return minuteTick(was); }
static wstring citiesTip(){ wstring s; for(auto&c:four()){ SYSTEMTIME t={}; if(cities::now(c.key,t))s+=(s.empty()?L"":L"   ")+c.name+L" "+shortTime(t); } return s.empty()?L"World clocks":s; }
// ---- weather ----
static weather::State wx(){ auto s=weather::get();
#ifdef BARSMITH_DEMO
  if(auto e=getenv("SKY")){ s=weather::State(); int c=2,d=1; float t=24; sscanf(e,"%d,%d,%f",&c,&d,&t); s.ok=true; s.code=c; s.day=d; s.temp=t; s.feels=t+1; s.sunrise=L"06:12"; s.sunset=L"18:47"; const int k[]={2,3,61,80,95,71}; for(int i=0;i<6;i++){ s.hours.push_back({(15+i*2)%24,t-i,k[i],i*10,i<2}); s.days.push_back({2026,12,28+i,t+3-i,t-6-i,k[(i+5)%6],10}); } }
#endif
  return s; }
static bool noTown(){ return cfg.lat.empty(); }
static float askW(float h){ return h*.62f+6+tw(L"Set your town",12); }
// The clouds are nearly white, so on a light bar they get a soft edge first.
static void wicon(int c,bool day,float x,float y,float r,bool lite){ if(lite&&c){ Col k=0x66536A8A; auto cloud=[&](float dx,float dy,float q){ float e=.9f; dx=x+dx*r; dy=y+dy*r; q*=r; vector<D2D1_POINT_2F> p; for(int i=0;i<=48;i++){ float a=i*7.5f*PI2,cs=cosf(a),sn=sinf(a),out=0; const float b[3][3]={{-.55f,.12f,.42f},{.02f,-.2f,.58f},{.6f,.1f,.44f}}; for(auto&o:b){ float ox=o[0]*q,oy=o[1]*q,R=o[2]*q+e,m=ox*cs+oy*sn,d=ox*ox+oy*oy-m*m; if(d<R*R)out=std::max(out,m+sqrtf(R*R-d)); } p.push_back({dx+cs*out,dy+sn*out}); } gfx::poly(p,k,true); };
    if(c==1)cloud(.3f,.45f,.42f); else if(c==2)cloud(.1f,.25f,.72f); else if(c==3)cloud(-.08f,.2f,.78f); else if(c==45||c==48)cloud(0,-.25f,.75f); else cloud(0,-.22f,.8f); if((c>=71&&c<=77)||c==85||c==86){ int n=3; for(int i=0;i<n;i++)tl::round(x+(i-1)*r*.45f,y+r*.62f+(i&1)*r*.12f,std::max(1.3f,r*.11f)+.8f,0x99536A8A); } } weather::icon(c,day,x,y,r); }
// What a weather tile shows while it has nothing to show. True = that was all.
static bool ask(const TileIn& in,const weather::State& s){ if(s.ok&&!noTown())return false; float hi=in.r.bottom-in.r.top,cy=(in.r.top+in.r.bottom)/2,z=hi*.4f; wicon(2,true,in.r.left+z,cy,z,in.lite); RectF t=RC(in.r.left+2*z+7,cy-15,in.r.right-in.r.left-2*z-5,15),u=t; u.top+=15; u.bottom+=15; tl::txt(noTown()?L"Set your town":cfg.town,t,12,in.fg,0,700); tl::txt(noTown()?L"to see the weather":s.failed?L"No answer yet":L"Looking outside...",u,10,alpha(in.fg,.65f)); return true; }
static float orAsk(float h,float w){ return ceilf(noTown()||!wx().ok?std::max(askW(h),inner(h)*.8f+7+tw(L"to see the weather",10,500)):w); }
static bool wxTick(string& was){ if(!noTown()&&!weather::get().ok)weather::tick(); auto s=wx(); char b[400]; int n=snprintf(b,400,"%d%d%d%d %d %d %zu %d",s.ok,s.failed,s.day,s.code,(int)roundf(s.temp),noTown(),s.days.size(),cfg.fahrenheit); for(size_t i=0;i<s.hours.size()&&i<6;i++)n+=snprintf(b+n,400-n," %d,%d,%d",s.hours[i].h,s.hours[i].code,(int)roundf(s.hours[i].t)); for(size_t i=0;i<s.days.size()&&i<4;i++)n+=snprintf(b+n,400-n," %d,%d,%d,%d",s.days[i].d,s.days[i].code,(int)roundf(s.days[i].hi),(int)roundf(s.days[i].lo)); if(was==b)return false; was=b; return true; }
static wstring wxTip(){ auto s=wx(); return noTown()?L"Click to set your town":!s.ok?L"Weather for "+cfg.town:cfg.town+L": "+weather::words(s.code)+L", "+deg(s.temp)+L", feels like "+deg(s.feels); }
// One column: a line above, the icon, a line below; on low bars the icon stands beside the two lines. The second word of the lower line is quieter.
static void column(RectF r,int code,bool day,const wstring& a,const wstring& b,const wstring& c,Col fg,bool strong,bool lite){ float hi=r.bottom-r.top,w=r.right-r.left,cx=(r.left+r.right)/2,cy=(r.top+r.bottom)/2; auto low=[&](RectF q,float s,int al){ float bw=tw(b,s),cw=c.empty()?0:tw(c,s,500)+3,x=al==gfx::C?(q.left+q.right-bw-cw)/2:q.left; tl::num(b,RC(x,q.top,bw+4,q.bottom-q.top),s,fg); if(cw)tl::txt(c,RC(x+bw+2,q.top,cw+4,q.bottom-q.top),s,alpha(fg,.55f)); };
  if(hi<34){ float z=hi*.34f; wicon(code,day,r.left+z,cy,z,lite); float x=r.left+2*z+5; tl::txt(a,RC(x,cy-13,w,13),9.5f,alpha(fg,strong?1.f:.65f),0,strong?700:600); low(RC(x,cy,w,13),10,gfx::L); return; }
  float s=lerp(hi,8.6f,12),l=s*1.3f; tl::txt(a,RC(r.left-3,r.top-1,w+6,l),s,alpha(fg,strong?1.f:.65f),gfx::C,strong?700:600); low(RC(r.left,r.bottom-l+1,w,l),s*1.06f,gfx::C); float m=(r.top+r.bottom)/2; wicon(code,day,cx,m,(hi-2*l)*.5f+2.2f,lite); }
static wstring hourShort(int h){ return cfg.clock24?n2(h):std::to_wstring(h%12?h%12:12)+(h<12?L"AM":L"PM"); }
static float hourlyW(float h){ float hi=inner(h); return orAsk(h,6*(hi<34?hi*.68f+5+tw(L"12PM",9.5f)+7:lerp(hi,31,44))); }
static void hourlyDraw(const TileIn& in){ auto s=wx(); if(ask(in,s))return; int n=(int)std::min((size_t)6,s.hours.size()); if(!n)return; float w=(in.r.right-in.r.left)/n; for(int i=0;i<n;i++){ auto&h=s.hours[i]; column(RC(in.r.left+i*w,in.r.top,w,in.r.bottom-in.r.top),h.code,h.day,hourShort(h.h),deg(h.t),L"",in.fg,false,in.lite); } }
static float foreW(float h){ float hi=inner(h); return orAsk(h,4*(hi<34?hi*.68f+5+tw(L"\u221288\u00b0",10)*2+6:lerp(hi,50,70))); }
static void foreDraw(const TileIn& in){ auto s=wx(); if(ask(in,s))return; int n=(int)std::min((size_t)4,s.days.size()); if(!n)return; float w=(in.r.right-in.r.left)/n; for(int i=0;i<n;i++){ auto&d=s.days[i]; SYSTEMTIME t={}; t.wYear=d.y; t.wMonth=d.m; t.wDay=d.d; wchar_t b[32]=L"Today"; if(i)GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&t,L"ddd",b,32,0); column(RC(in.r.left+i*w,in.r.top,w,in.r.bottom-in.r.top),d.code,true,b,deg(d.hi),deg(d.lo),in.fg,!i,in.lite); } }
static bool hourlyTick(){ static string w; return wxTick(w); } static bool foreTick(){ static string w; return wxTick(w); } static bool skyTick(){ static string w; return wxTick(w); }
static wstring hourlyTip(){ auto s=wx(); if(noTown()||!s.ok)return wxTip(); for(size_t i=0;i<s.hours.size()&&i<6;i++)if(s.hours[i].rain>=50)return wstring(weather::words(s.hours[i].code))+L" likely around "+hourName(s.hours[i].h); return L"The next hours in "+cfg.town; }
static wstring foreTip(){ auto s=wx(); if(noTown()||s.days.size()<2)return wxTip(); auto&d=s.days[1]; return L"Tomorrow in "+cfg.town+L": "+weather::words(d.code)+L", "+deg(d.lo)+L" to "+deg(d.hi); }
// ---- sky ----
static float skyWord(float hi){ return lerp(hi,11,15); } static float skyNum(float hi){ return lerp(hi,20,36); }
static float skyW(float h){ auto s=wx(); float hi=inner(h); return orAsk(h,std::min(150.f,std::max(tw(weather::words(s.code),skyWord(hi)),tw(cfg.town,lerp(hi,9.5f,12),500)))+10+tw(deg(s.temp),skyNum(hi),600)+4+hi*1.1f); }
static void skyDraw(const TileIn& in){ auto s=wx(); if(ask(in,s))return; float ex=cfg.tiles?5:1; RectF r=wide(in.r,ex); float hi=r.bottom-r.top,w=r.right-r.left,cy=(r.top+r.bottom)/2; int c=s.code; bool fog=c==45||c==48,snow=(c>=71&&c<=77)||c==85||c==86,storm=c>=95,wet=c>=51&&!snow&&!storm;
  Col a,b; if(s.day){ a=storm?0xFF3A3468:wet?0xFF2F5481:snow?0xFF4E78B0:fog?0xFF66727F:c==3?0xFF4F6D91:0xFF1F6FEB; b=storm?0xFF675B9C:wet?0xFF5A85B3:snow?0xFF93B7E0:fog?0xFF98A4B0:c==3?0xFF839DBB:0xFF62B8FF; } else { a=storm?0xFF1D1838:wet?0xFF16233F:snow?0xFF2B3E66:fog||c==3?0xFF20283D:0xFF121A42; b=storm?0xFF43367A:wet?0xFF2F4A75:snow?0xFF5B77A8:fog||c==3?0xFF465272:0xFF4B3C94; }
  float rad=std::max(4.f,cfg.tileRadius-3.f); gfx::gradient(r,rad,a,b,true); gfx::clip(r); if(!s.day&&c<=2){ const float st[][2]={{.42f,.22f},{.52f,.7f},{.6f,.16f},{.9f,.14f},{.97f,.6f},{.35f,.82f},{.72f,.88f}}; for(auto&q:st)tl::round(r.left+w*q[0],r.top+hi*q[1],.9f,0x99FFFFFF); } float ix=r.right-ex-hi*.5f; for(int i=0;i<3;i++)tl::round(ix,cy,hi*(.95f-.2f*i),0x10FFFFFF); gfx::unclip();
  float z=hi*.44f; weather::icon(c,s.day,ix,cy,z); wstring d=deg(s.temp); float nz=skyNum(hi),nw=tw(d,nz,600),nx=ix-hi*.6f-nw; gfx::text(d,RC(nx,r.top-6,nw+6,hi+12),nz,0xFFFFFFFF,gfx::L,600,cfg.font); float s1=skyWord(hi),s2=lerp(hi,9.5f,12),l1=s1*1.35f,l2=s2*1.35f,y=cy-(l1+l2)/2,x=r.left+ex+3; tl::txt(weather::words(c),RC(x,y,nx-x-4,l1),s1,0xFFFFFFFF,0,700); tl::txt(cfg.town,RC(x,y+l1,nx-x-4,l2),s2,0xD9FFFFFF); }
// ---- the sun's day ----
static int minutesOf(const wstring& t){ int h=0,m=0; return swscanf(t.c_str(),L"%d:%d",&h,&m)==2?h*60+m:-1; }
static wstring clockOf(int m){ SYSTEMTIME t={}; t.wHour=m/60; t.wMinute=m%60; return shortTime(t); }
static float sunW(float h){ float hi=inner(h),s=lerp(hi,9.5f,12); return orAsk(h,std::max(hi*2.9f,2*tw(cfg.clock24?L"00:00":L"00:00 PM",s)+44)); }
static void sunDraw(const TileIn& in){ auto s=wx(); if(ask(in,s))return; RectF r=in.r; float hi=r.bottom-r.top,z=lerp(hi,9.5f,12),l=z*1.35f; int a=minutesOf(s.sunrise),b=minutesOf(s.sunset); if(a<0||b<=a){ tl::txt(s.day?L"The sun stays up today":L"The sun stays down today",r,11,in.fg,gfx::C,600); return; } SYSTEMTIME t=local(); float p=(t.wHour*60+t.wMinute-a)/(float)(b-a); bool up=p>=0&&p<=1; Col gold=in.lite?0xFFF09A00:0xFFFFC53D;
  float x0=r.left+5,x1=r.right-5,by=r.bottom-l-1,top=r.top+4.5f,H=by-top; auto at=[&](float q){ return D2D1_POINT_2F{x0+(x1-x0)*q,by-H*sinf(q*180*PI2)}; }; vector<D2D1_POINT_2F> all,gone; for(int i=0;i<=40;i++){ all.push_back(at(i/40.f)); if(up&&i/40.f<=p)gone.push_back(at(i/40.f)); } gfx::line(r.left,by,r.right,by,alpha(in.fg,.16f),1); gfx::poly(all,alpha(in.fg,.24f),false,2);
  if(up){ auto q=at(p); gone.push_back(q); auto f=gone; f.push_back({q.x,by}); f.push_back({x0,by}); gfx::poly(f,alpha(gold,.16f),true); gfx::poly(gone,gold,false,2.2f); tl::round(q.x,q.y,7.5f,alpha(gold,.25f)); tl::round(q.x,q.y,4.3f,gold); } else { float x=p<0?x0:x1; tl::round(x,by,4,alpha(in.fg,.5f)); }
  // a small arrow says which of the two is which
  auto mark=[&](float x,bool rise){ float y=r.bottom-l/2+.5f,d=rise?1:-1; gfx::line(x,y-3.2f,x,y+3.2f,gold,1.5f); gfx::poly({{x-2.6f,y-.6f*d},{x,y-3.2f*d},{x+2.6f,y-.6f*d}},gold,false,1.5f); }; mark(r.left+4,true); mark(r.right-4,false); RectF q=RC(r.left+11,r.bottom-l,r.right-r.left-22,l+1); tl::txt(clockOf(a),q,z,in.fg,gfx::L,700); tl::txt(clockOf(b),q,z,in.fg,gfx::R,700); }
static bool sunTick(){ static string w; static int m=-1; bool a=wxTick(w),b=minuteTick(m); return a|b; }
static wstring sunTip(){ auto s=wx(); int a=minutesOf(s.sunrise),b=minutesOf(s.sunset); if(noTown()||!s.ok||b<=a)return wxTip(); SYSTEMTIME t=local(); int n=t.wHour*60+t.wMinute; auto len=[](int m){ return (m>=60?std::to_wstring(m/60)+L" h ":L"")+std::to_wstring(m%60)+L" min"; }; return n<a?L"Sunrise in "+len(a-n):n<b?len(b-n)+L" of daylight left":L"The sun is down. Today had "+len(b-a)+L" of daylight"; }
// ---- the day so far ----
static float dayS(float hi){ return lerp(hi,10,12.5f); }
static wstring dayLeft(int n){ int l=1440-n; return l>=60?std::to_wstring(l/60)+L" h "+std::to_wstring(l%60)+L" min left":std::to_wstring(l)+L" min left"; }
static float dayW(float h){ float hi=inner(h),s=dayS(hi); return ceilf(std::max(lerp(hi,150,190),tw(L"100% gone",s)+14+tw(L"23 h 59 min left",s,500))); }
static void dayDraw(const TileIn& in){ RectF r=in.r; float hi=r.bottom-r.top,s=dayS(hi),l=s*1.35f,w=r.right-r.left; SYSTEMTIME t=local(); int n=t.wHour*60+t.wMinute; float p=n/1440.f; bool marks=hi>=33; float ls=lerp(hi,7.6f,9.5f),lh=marks?ls*1.35f:0,bh=lerp(hi,6,9),gap=std::max(2.f,(hi-l-bh-lh)/3),y=r.top+gap*.5f; if(!marks)y=r.top+(hi-l-bh-5)/2;
  wstring a=std::to_wstring((int)(p*100))+L"%"; float aw=tw(a,s); tl::num(a,RC(r.left,y,aw+4,l),s,in.fg); tl::txt(L"gone",RC(r.left+aw+3,y,60,l),s,alpha(in.fg,.62f)); tl::txt(dayLeft(n),RC(r.left,y,w,l),s,alpha(in.fg,.62f),gfx::R); y+=l+(marks?gap:5); RectF b=RC(r.left,y,w,bh); Col c=tl::acc(); gfx::fill(b,bh/2,alpha(in.fg,.15f)); float x=r.left+w*p; gfx::gradient(RC(r.left,y,std::max(bh,w*p),bh),bh/2,mix(c,in.lite?0xFF000000:0xFFFFFFFF,.18f),c,true);
  for(int i=1;i<24;i++)if(i%6==0)gfx::fill(RC(r.left+w*i/24-.5f,y,1,bh),0,i/24.f<p?0x55000000:alpha(in.fg,.3f)); float mx=std::max(r.left+2,std::min(r.right-2,x)); gfx::fill(RC(mx-2.8f,y-3,5.6f,bh+6),2.8f,in.lite?0xFFFFFFFF:0xFF1A1C21); gfx::fill(RC(mx-1.5f,y-2,3,bh+4),1.5f,in.fg);
  if(marks)for(int i=0;i<=24;i+=6){ wstring q=cfg.clock24?std::to_wstring(i):i==0||i==24?L"12a":i==12?L"12p":i==6?L"6a":L"6p"; tl::txt(q,RC(r.left+w*i/24-(i==0?0:i==24?30:15),r.bottom-lh+1,30,lh),ls,alpha(in.fg,.5f),i==0?gfx::L:i==24?gfx::R:gfx::C,600); } }
static bool dayTick(){ static int was=-1; return minuteTick(was); }
static wstring dayTip(){ SYSTEMTIME t=local(); return timeTip()+L", "+dayLeft(t.wHour*60+t.wMinute); }
// ---- to-dos ---- something ticked stays for a moment, crossed out, so a wrong click can be taken back
static unsigned justId=0; static ULONGLONG justAt=0;
static vector<jot::Item*> nextTwo(){ bool keep=justId&&GetTickCount64()-justAt<1600; vector<jot::Item*> v; for(auto&i:jot::todos)if(v.size()<2&&(!i.done||(keep&&i.id==justId)))v.push_back(&i); return v; }
static float agendaW(float h){ return lerp(inner(h),176,220); }
static void agendaDraw(const TileIn& in){ RectF r=in.r; float hi=r.bottom-r.top,cy=(r.top+r.bottom)/2,s=lerp(hi,10.5f,13.5f),R=lerp(hi,4.7f,7); Col c=tl::acc(); auto v=nextTwo(); int n=jot::open(); auto tick=[&](float x,float y,float q){ tl::round(x,y,q,c); gfx::poly({{x-q*.45f,y},{x-q*.1f,y+q*.36f},{x+q*.5f,y-q*.36f}},tl::onC(c),false,std::max(1.3f,q*.22f)); };
  if(v.empty()){ float q=hi*.32f; tick(r.left+q,cy,q); RectF t=RC(r.left+2*q+9,cy-s*1.35f,r.right-r.left-2*q-9,s*1.35f),u=t; u.top=t.bottom; u.bottom=u.top+s*1.35f; tl::txt(L"All clear",t,s,in.fg,0,700); tl::txt(L"Click to add something",u,s*.88f,alpha(in.fg,.62f)); return; }
  wstring m=n>99?L"99+":std::to_wstring(n); float bs=lerp(hi,15,22),bw=std::max(bs,tw(m,bs*.68f)+bs*.5f); gfx::fill(RC(r.right-bw,cy-bs/2,bw,bs),bs/2,alpha(in.fg,.13f)); tl::num(m,RC(r.right-bw,cy-bs/2,bw,bs),bs*.66f,in.fg,gfx::C); float lh=std::min(hi/2,s*1.75f); for(size_t i=0;i<v.size();i++){ float y=v.size()==1?cy:cy+(i?lh/2:-lh/2); float tx=r.left+2*R+8,w=r.right-bw-8-tx; if(v[i]->done)tick(r.left+R,y,R); else gfx::circle(r.left+R,y,R-.6f,alpha(in.fg,in.mx>=0&&in.mx<r.left+2*R+5?.95f:.5f),false,1.4f);
    wstring q=v[i]->text; for(auto&ch:q)if(ch==L'\n')ch=L' '; tl::txt(q,RC(tx,y-s*.75f,w,s*1.5f),s,alpha(in.fg,v[i]->done?.45f:i?.8f:1.f),0,i?500:600); if(v[i]->done)gfx::line(tx,y+.5f,tx+std::min(w,tw(q,s,i?500:600)),y+.5f,alpha(in.fg,.5f),1.2f); } }
static bool agendaClick(float x,RectF r){ float w=agendaW((float)cfg.height),hi=inner((float)cfg.height),u=inside("agenda",x,r,w); auto v=nextTwo(); if(v.empty()||u>2*lerp(hi,4.7f,7)+5)return false; size_t k=0; if(v.size()>1){ POINT p; GetCursorPos(&p); HWND b=WindowFromPoint(p); RECT q; if(!b||!GetWindowRect(b,&q))return false; UINT d=GetDpiForWindow(b); k=(p.y-q.top)/((d?d:96)/96.f)>(r.top+r.bottom)/2; } v[k]->done=!v[k]->done; justId=v[k]->done?v[k]->id:0; justAt=GetTickCount64(); jot::save(); return true; }
static bool agendaTick(){ if(justId&&GetTickCount64()-justAt>=1600){ justId=0; return true; } return false; }
static wstring agendaTip(){ int n=jot::open(); return !n?L"Nothing to do":std::to_wstring(n)+(n==1?L" thing to do":L" things to do")+(n?L". Click a circle to tick it off":L""); }

const vector<Tile>& timeTiles(){ static vector<Tile> v; if(!v.empty())return v; auto add=[&](const char* id,const wchar_t* name,const wchar_t* desc,float (*w)(float),void (*d)(const TileIn&),const char* panel,wstring (*tip)(),bool (*tick)())->Tile&{ Tile t{}; t.id=id; t.name=name; t.desc=desc; t.width=w; t.draw=d; t.panel=panel; t.tip=tip; t.tick=tick; v.push_back(t); return v.back(); };
  { auto&t=add("focus",L"Focus timer",L"Work in rounds with short breaks",focusW,focusDraw,"focus",focusTip,focusTick); t.click=focusClick; t.menu=focusMenu; t.panelRun=focusPanel; t.panelW=320; t.panelLively=true; }
  add("flip",L"Flip clock",L"The time on cards that turn over",flipW,flipDraw,"time",timeTip,flipTick); add("analog",L"Analogue clock",L"A small clock with hands",analogW,analogDraw,"time",timeTip,analogTick);
  { auto&t=add("cities",L"World clocks",L"The time in up to four cities",citiesW,citiesDraw,"cities",citiesTip,citiesTick); t.panelRun=citiesPanel; t.panelW=340; t.panelKeys=true; t.panelOpen=citiesOpened; }
  add("sun",L"Sunrise and sunset",L"Where the sun is on its way today",sunW,sunDraw,"weather",sunTip,sunTick); add("hourly",L"Hourly weather",L"The next six hours",hourlyW,hourlyDraw,"weather",hourlyTip,hourlyTick); add("forecast",L"Forecast",L"Today and the next three days",foreW,foreDraw,"weather",foreTip,foreTick); add("sky",L"Weather card",L"A colourful card with the weather now",skyW,skyDraw,"weather",wxTip,skyTick);
  add("daybar",L"Day so far",L"How much of today is gone",dayW,dayDraw,"time",dayTip,dayTick); add("agenda",L"Next to-dos",L"Your next two things to do, ready to tick off",agendaW,agendaDraw,"todo",agendaTip,agendaTick).click=agendaClick;
  return v; }
