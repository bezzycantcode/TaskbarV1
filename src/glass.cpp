// The glass look. The bar is a lens over the desktop picture: the piece of the picture behind it is read once, bent and lit on the processor, and kept until something changes.
#include "tiles.h"
#include <thread>
#include <mutex>
#include <condition_variable>
static std::mutex mx; static std::condition_variable cv; static bool poke=false; static std::atomic<bool> live{false};
static float clamp01(float v){ return v<0?0:v>1?1:v; }

// ---- making glass out of a picture ----
struct Look{ int kind; float blur,bend,shine,s; bool gradient,dark; Col a,b; }; // sizes in pixels; dark = the text on it is dark
struct Src{ const Pix* p; float x,y,k; }; // where the picture sits: its pixel = (screen pixel - x,y) * k
static bool darkText(Col c){ return ((c>>16&255)*3+(c>>8&255)*6+(c&255))<1280; }
static Look lookOf(const Config& c,Col a,Col b,bool grad,Col fg,float s){ float bl=c.glassBlur/100.f; return {c.glass,c.glass==1?(3+27*bl)*s:c.glass==3?20*bl*bl*s:0,c.glass==3?c.glassBend/100.f:0,c.glassShine/100.f,s,grad,darkText(fg),a,b}; }
template<class F> static void rows(int n,int work,F f){ int t=work<60000?1:std::max(1,std::min(4,(int)std::thread::hardware_concurrency())); if(t<2){ f(0,n); return; } vector<std::thread> v; for(int i=1;i<t;i++)v.emplace_back([=]{ f(n*i/t,n*(i+1)/t); }); f(0,n/t); for(auto&x:v)x.join(); }
static int fold(int i,int n){ if(n<2)return 0; int p=2*n-2; i%=p; if(i<0)i+=p; return i<n?i:p-i; } // past the edge the picture is mirrored
static void blur(vector<unsigned>& a,int w,int h,float sigma){ int R=(int)roundf(sigma); if(R<1)return; const unsigned long long M=(1u<<24)/(2*R+1),half=1<<23; // three running averages each way come close to a real lens blur
  auto way=[&](int n,int lines,int st,int ls){ rows(lines,n*lines*2,[&,n,st,ls](int l0,int l1){ vector<unsigned> b(n+2*R+1); for(int l=l0;l<l1;l++){ unsigned* p=&a[l*ls]; for(int k=0;k<3;k++){ for(int i=0;i<(int)b.size();i++)b[i]=p[std::max(0,std::min(n-1,i-R))*st]; unsigned s0=0,s1=0,s2=0; for(int i=0;i<=2*R;i++){ unsigned c=b[i]; s0+=c&255; s1+=c>>8&255; s2+=c>>16&255; }
    for(int i=0;i<n;i++){ p[i*st]=0xFF000000|(unsigned)((s2*M+half)>>24)<<16|(unsigned)((s1*M+half)>>24)<<8|(unsigned)((s0*M+half)>>24); unsigned x=b[i+2*R+1],y=b[i]; s0+=(x&255)-(y&255); s1+=(x>>8&255)-(y>>8&255); s2+=(x>>16&255)-(y>>16&255); } } } }); };
  way(w,h,1,w); way(h,w,w,1); }
// r = the piece of glass on the screen; ext = sides that run on past the screen (1 left, 2 top, 4 right, 8 bottom), which get no rim
static PixP render(const Src& in,RECT r,float rad,const Look& o,int ext){
  int W=r.right-r.left,H=r.bottom-r.top; if(W<2||H<2||!in.p||in.p->px.empty())return 0; const float s=o.s; float B=std::min(std::min(W,H)*.48f,30*s),K=o.bend*1.6f*B,pad=K+4;
  // the part behind it, softened; a strong blur works on a smaller copy
  float sg=o.blur*in.k; int D=sg>10?4:sg>3?2:1; int x0=(int)floorf((r.left-pad-in.x)*in.k),y0=(int)floorf((r.top-pad-in.y)*in.k),bw=((int)ceilf((W+2*pad)*in.k)+D)/D+1,bh=((int)ceilf((H+2*pad)*in.k)+D)/D+1; vector<unsigned> bg(bw*bh); const Pix& P=*in.p;
  rows(bh,bw*bh*D,[&](int a,int b){ vector<int> fx(bw*D); for(int i=0;i<bw*D;i++)fx[i]=fold(x0+i,P.w); for(int y=a;y<b;y++)for(int x=0;x<bw;x++){ if(D==1){ bg[y*bw+x]=P.px[fold(y0+y,P.h)*P.w+fx[x]]; continue; } unsigned c0=0,c1=0,c2=0; for(int j=0;j<D;j++){ const unsigned* q=&P.px[fold(y0+y*D+j,P.h)*P.w]; for(int i=0;i<D;i++){ unsigned c=q[fx[x*D+i]]; c0+=c&255; c1+=c>>8&255; c2+=c>>16&255; } } int n=D*D; bg[y*bw+x]=0xFF000000|c2/n<<16|c1/n<<8|c0/n; } });
  blur(bg,bw,bh,sg/D);
  const float k=in.k/D,ox=(r.left-in.x)*k-x0/(float)D-.5f,oy=(r.top-in.y)*k-y0/(float)D-.5f;
  auto out=std::make_shared<Pix>(); out->w=W; out->h=H; out->px.resize(W*H);
  const float far_=80*s,L=ext&1?-far_:0,T=ext&2?-far_:0,R_=W+(ext&4?far_:0),Bt=H+(ext&8?far_:0),cx=(L+R_)/2,cy=(T+Bt)/2,hw=(R_-L)/2,hh=(Bt-T)/2; rad=std::max(0.f,std::min(rad,std::min(hw,hh))); const float lr=std::min(std::max(rad,B),std::min(hw,hh)); // the lens is rounder than the outline, so its corners have no crease
  const bool direct=k==1&&ox+.5f==floorf(ox+.5f)&&oy+.5f==floorf(oy+.5f); const float sat=o.kind==1?1.3f:1.12f,sh=o.shine,is=1/s; const float ta=(o.a>>24)/255.f,tb=(o.b>>24)/255.f;
  // how bright each part of the rim is at a given depth: line, glow, second line, shade
  struct Rim{ float line,glow,second,shade; }; static const vector<Rim> rim=[]{ vector<Rim> v(400); for(int i=0;i<400;i++){ float e=i/10.f,a=e-.55f,b=e-3.4f,c=e-1.9f; v[i]={expf(-a*a*2.6f),expf(-e/6.5f),expf(-b*b*1.4f),.20f*expf(-c*c*1.1f)}; } return v; }();
  rows(H,W*H*3,[&,B,K](int ya,int yb){ for(int y=ya;y<yb;y++){ float py=y+.5f,vy=py-cy,ay=fabsf(vy),sy=vy<0?-1:1,down=(float)y/H; Col tc=o.gradient?mix(o.a,o.b,down):o.a; float A=o.gradient?ta+(tb-ta)*down:ta,t2=(tc>>16&255)/255.f,t1=(tc>>8&255)/255.f,t0=(tc&255)/255.f; unsigned seed=y*7919u+17; const float mid=hw-hh-lr; float rm=0; bool known=false; // between the round ends a whole row bends alike
    for(int x=0;x<W;x++){ float px=x+.5f,vx=px-cx,ax=fabsf(vx),sx=vx<0?-1:1;
      auto field=[&](float q,float& nx,float& ny){ float a=ax-hw+q,b=ay-hh+q; if(a>0&&b>0){ float l=sqrtf(a*a+b*b); nx=a/l*sx; ny=b/l*sy; return l-q; } if(a>b){ nx=sx; ny=0; return a-q; } nx=0; ny=sy; return b-q; };
      const bool same=ax<mid; float nx=0,ny=sy,d=same?ay-hh:field(rad,nx,ny),cover=clamp01(.5f-d); if(cover<=0){ out->px[y*W+x]=0; continue; } float in_=std::max(0.f,-d),c[3];
      float mx_=0,my_=0,m=0; auto push=[&](float ld){ float t=1-ld/B; return ld<B?K*(1-sqrtf(std::max(0.f,1-t*t))):0.f; }; if(K>0){ if(same){ if(!known){ known=true; rm=push(in_); } m=rm; my_=-sy*m; } else { float lx,ly; m=push(std::max(0.f,-field(lr,lx,ly))); mx_=-lx*m; my_=-ly*m; } }
      auto one=[&](float gx,float gy,int z){ gx=std::max(0.f,std::min(bw-1.001f,gx)); gy=std::max(0.f,std::min(bh-1.001f,gy)); int ix=(int)gx,iy=(int)gy; float fx=gx-ix,fy=gy-iy; const unsigned *p=&bg[iy*bw+ix],*q=p+bw; float a=p[0]>>z&255,b=q[0]>>z&255; if(fx>.004f){ a+=((float)(p[1]>>z&255)-a)*fx; b+=((float)(q[1]>>z&255)-b)*fx; } return (a+(b-a)*fy)*(1/255.f); };
      float gx=px*k+ox,gy=py*k+oy; if(m<.05f){ if(direct){ unsigned q=bg[(int)(gy+.5f)*bw+(int)(gx+.5f)]; for(int i=0;i<3;i++)c[i]=(q>>(i*8)&255)/255.f; } else for(int i=0;i<3;i++)c[i]=one(gx,gy,i*8); }
      else { float e=.10f*m*k,ux=mx_*k,uy=my_*k; c[0]=one(gx+ux-nx*e,gy+uy-ny*e,0); c[1]=one(gx+ux,gy+uy,8); c[2]=one(gx+ux+nx*e,gy+uy+ny*e,16); } // blue bends a little more than red
      float g=c[2]*.3f+c[1]*.59f+c[0]*.11f; for(int i=0;i<3;i++)c[i]=clamp01(g+(c[i]-g)*sat);
      c[0]+=(t0-c[0])*A; c[1]+=(t1-c[1])*A; c[2]+=(t2-c[2])*A;
      // whatever the picture, the text stays readable: very bright (or, under dark text, very dark) parts are held back
      g=c[2]*.3f+c[1]*.59f+c[0]*.11f; if(!o.dark){ const float a=.30f,z=.25f-.10f*down; if(g>a){ float n=(a+(g-a)*z/(g-a+z))/g; for(float&v:c)v*=n; } } else { const float a=.76f,z=.15f+.05f*down; if(g<a){ float n=(1-(a-(a-g)*z/(a-g+z)))/(1-g); for(float&v:c)v=1-(1-v)*n; } }
      // light: a bright line along the rim, strongest towards the top left and bottom right, a soft glow inside it and a thin shade that gives it depth
      if(sh>0){ float e=in_*is,lit=nx*-.55f+ny*-.835f,al=fabsf(lit),along=(float)x/W,run=lit>0?1-.55f*along:.45f+.55f*along; float w=al*sqrtf(al)*run*(lit>0?1:.75f); const Rim& z=rim[std::min(399,(int)(e*10+.5f))]; float line=z.line*(.10f+.95f*w); float glow=o.kind==2?0:(lit>0?.13f:.07f)*al*z.glow*run,second=o.kind==3?.16f*w*z.second:0,sheen=.045f*std::max(0.f,1-down*2.4f);
        float shade=z.shade*(o.dark?.45f:1); float hi=clamp01(sh*1.5f*(line*.85f+glow+second+sheen)); for(float&v:c){ v*=1-shade*sh; v+=(1-v)*hi; } if(o.dark&&g>.75f){ float n=1-.62f*(g-.75f)*z.line; for(float&v:c)v*=n; } } // white glass on a white picture gets a fine grey edge instead
      seed=seed*1664525u+1013904223u; float nz=((seed>>16&255)/255.f-.5f)*(o.kind==1?2.6f:1.1f); // a trace of grain, so soft gradients do not show steps
      unsigned a=(unsigned)(cover*255+.5f),v=a<<24; for(int i=0;i<3;i++){ float q=c[i]*255+nz+.5f; q=q<0?0:q>255?255:q; v|=(unsigned)(q*cover)<<(i*8); } out->px[y*W+x]=v; } } });
  return out; }

// ---- the desktop picture ----
struct Paper{ wstring path; int pos=4; COLORREF back=0; RECT on={}; }; // on = the area it is laid out over
static IDesktopWallpaper* dwp=0;
static Paper paperOf(RECT mon){ Paper p; p.on=mon; bool got=false; if(!dwp)CoCreateInstance(__uuidof(DesktopWallpaper),0,CLSCTX_ALL,__uuidof(IDesktopWallpaper),(void**)&dwp);
  if(dwp){ UINT n=0; HRESULT h=dwp->GetMonitorDevicePathCount(&n); if(FAILED(h)){ dwp->Release(); dwp=0; } else for(UINT i=0;i<n&&!got;i++){ LPWSTR id=0,f=0; RECT r; if(SUCCEEDED(dwp->GetMonitorDevicePathAt(i,&id))&&id&&SUCCEEDED(dwp->GetMonitorRECT(id,&r))&&EqualRect(&r,&mon)&&SUCCEEDED(dwp->GetWallpaper(id,&f))){ DESKTOP_WALLPAPER_POSITION q; if(SUCCEEDED(dwp->GetPosition(&q))&&SUCCEEDED(dwp->GetBackgroundColor(&p.back))){ got=true; p.pos=q; if(f)p.path=f; } } CoTaskMemFree(id); CoTaskMemFree(f); } }
  if(!got){ wchar_t b[1024]=L"",s[16]=L"10",t[16]=L"0"; SystemParametersInfoW(SPI_GETDESKWALLPAPER,1024,b,0); p.path=b; DWORD z=sizeof s; RegGetValueW(HKEY_CURRENT_USER,L"Control Panel\\Desktop",L"WallpaperStyle",RRF_RT_REG_SZ,0,s,&z); z=sizeof t; RegGetValueW(HKEY_CURRENT_USER,L"Control Panel\\Desktop",L"TileWallpaper",RRF_RT_REG_SZ,0,t,&z); int q=_wtoi(s); p.pos=_wtoi(t)?1:q==2?2:q==6?3:q==10?4:q==22?5:0; p.back=GetSysColor(COLOR_BACKGROUND); }
  if(p.pos==5){ int x=GetSystemMetrics(SM_XVIRTUALSCREEN),y=GetSystemMetrics(SM_YVIRTUALSCREEN); p.on=RECT{x,y,x+GetSystemMetrics(SM_CXVIRTUALSCREEN),y+GetSystemMetrics(SM_CYVIRTUALSCREEN)}; } return p; }
static wstring fileMark(const wstring& f){ WIN32_FILE_ATTRIBUTE_DATA d={}; if(f.empty()||!GetFileAttributesExW(f.c_str(),GetFileExInfoStandard,&d))return L"-"; return std::to_wstring(d.ftLastWriteTime.dwHighDateTime)+L"."+std::to_wstring(d.ftLastWriteTime.dwLowDateTime)+L"."+std::to_wstring(d.nFileSizeLow); }
template<class T> struct Ptr{ T* p=0; ~Ptr(){ if(p)p->Release(); } T** operator&(){ return &p; } T* operator->(){ return p; } operator T*(){ return p; } };
// Reads only the rows of the picture that end up behind the bar, already in screen size.
static PixP cut(const Paper& w,const wstring& file,RECT a){
  int W=a.right-a.left,H=a.bottom-a.top; auto out=std::make_shared<Pix>(); out->w=W; out->h=H; Col bk=0xFF000000|GetRValue(w.back)<<16|GetGValue(w.back)<<8|GetBValue(w.back); out->px.assign(W*H,bk); if(file.empty())return out;
  Ptr<IWICImagingFactory> f; Ptr<IWICBitmapDecoder> d; Ptr<IWICBitmapFrameDecode> fr; Ptr<IWICFormatConverter> c; Ptr<IWICBitmapFlipRotator> rot; Ptr<IWICBitmap> whole; CoCreateInstance(CLSID_WICImagingFactory,0,CLSCTX_INPROC_SERVER,__uuidof(IWICImagingFactory),(void**)&f); if(!f)return 0;
  if(FAILED(f->CreateDecoderFromFilename(file.c_str(),0,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&d))||FAILED(d->GetFrame(0,&fr))||FAILED(f->CreateFormatConverter(&c))||FAILED(c->Initialize(fr,GUID_WICPixelFormat32bppBGR,WICBitmapDitherTypeNone,0,0,WICBitmapPaletteTypeCustom)))return 0; IWICBitmapSource* src=c;
  { Ptr<IWICMetadataQueryReader> q; PROPVARIANT v; PropVariantInit(&v); static const BYTE turn[9]={0,0,8,2,10,9,1,11,3}; /* how photos say which way up they are */ if(SUCCEEDED(fr->GetMetadataQueryReader(&q))&&q&&SUCCEEDED(q->GetMetadataByName(L"System.Photo.Orientation",&v))&&v.vt==VT_UI2&&v.uiVal>1&&v.uiVal<9&&SUCCEEDED(f->CreateBitmapFromSource(src,WICBitmapCacheOnLoad,&whole))&&SUCCEEDED(f->CreateBitmapFlipRotator(&rot))&&SUCCEEDED(rot->Initialize(whole,(WICBitmapTransformOptions)turn[v.uiVal])))src=rot; PropVariantClear(&v); }
  UINT iw=0,ih=0; src->GetSize(&iw,&ih); if(!iw||!ih)return 0; float MW=w.on.right-w.on.left,MH=w.on.bottom-w.on.top,kx=1,ky=1; int pos=w.pos; if(pos==1&&(double)iw*ih>2e7)pos=0; if(pos==2){ kx=MW/iw; ky=MH/ih; } else if(pos==3)kx=ky=std::min(MW/iw,MH/ih); else if(pos>=4)kx=ky=std::max(MW/iw,MH/ih); bool tile=pos==1; float ox=tile?w.on.left:w.on.left+(MW-iw*kx)/2,oy=tile?w.on.top:w.on.top+(MH-ih*ky)/2;
  int sx0=0,sy0=0,sx1=iw,sy1=ih; if(!tile){ sx0=std::max(0,(int)floorf((a.left-ox)/kx)-2); sx1=std::min((int)iw,(int)ceilf((a.right-ox)/kx)+2); sy0=std::max(0,(int)floorf((a.top-oy)/ky)-2); sy1=std::min((int)ih,(int)ceilf((a.bottom-oy)/ky)+2); if(sx1<=sx0||sy1<=sy0)return out; }
  int sw=sx1-sx0,sh=sy1-sy0; vector<unsigned> raw((size_t)sw*sh); WICRect rc={sx0,sy0,sw,sh}; if(FAILED(src->CopyPixels(&rc,sw*4,(UINT)(raw.size()*4),(BYTE*)raw.data())))return 0;
  // resize with a filter as wide as the shrink, so fine detail does not flicker into noise
  struct Tap{ int at; vector<float> w; float in; }; auto taps=[&](int n,float first,float o,float k,int s0,int full){ vector<Tap> v(n); float sup=std::max(1.f,1/k); for(int i=0;i<n;i++){ float m=(first+i+.5f-o)/k; if(tile){ m=fmodf(m,(float)full); if(m<0)m+=full; } Tap& t=v[i]; t.in=clamp01(std::min(m,full-m)*k+.5f); m-=.5f; int l=(int)ceilf(m-sup),h=(int)floorf(m+sup); t.at=l-s0; float sum=0; for(int j=l;j<=h;j++){ float q=std::max(0.f,1-fabsf(j-m)/sup); t.w.push_back(q); sum+=q; } if(sum<=0){ t.w.assign(1,1); sum=1; } for(auto&q:t.w)q/=sum; } return v; };
  auto X=taps(W,a.left,ox,kx,sx0,iw),Y=taps(H,a.top,oy,ky,sy0,ih); vector<float> mid((size_t)W*sh*3); for(int y=0;y<sh;y++){ const unsigned* p=&raw[(size_t)y*sw]; float* q=&mid[(size_t)y*W*3]; for(int x=0;x<W;x++,q+=3){ auto&t=X[x]; float r=0,g=0,b=0; for(size_t j=0;j<t.w.size();j++){ unsigned c=p[std::max(0,std::min(sw-1,t.at+(int)j))]; b+=(c&255)*t.w[j]; g+=(c>>8&255)*t.w[j]; r+=(c>>16&255)*t.w[j]; } q[0]=b; q[1]=g; q[2]=r; } }
  vector<float> row(W*3); for(int y=0;y<H;y++){ auto&t=Y[y]; if(t.in<=0)continue; std::fill(row.begin(),row.end(),0.f); for(size_t j=0;j<t.w.size();j++){ const float* q=&mid[(size_t)std::max(0,std::min(sh-1,t.at+(int)j))*W*3]; float k=t.w[j]; for(int i=0;i<W*3;i++)row[i]+=q[i]*k; } for(int x=0;x<W;x++){ float in=tile?1:X[x].in*t.in; if(in<=0)continue; Col c=0xFF000000|(Col)std::min(255.f,row[x*3+2]+.5f)<<16|(Col)std::min(255.f,row[x*3+1]+.5f)<<8|(Col)std::min(255.f,row[x*3]+.5f); out->px[y*W+x]=in>=1?c:mix(bk,c,in); } }
  return out; }

// ---- one entry per bar ----
struct Bar{ RECT area={},mon={}; bool want=false; PixP strip; RECT has={}; wstring mark; int tries=0; vector<long> key; PixP out; };
static std::map<HWND,Bar> bars;
// Loads pictures and looks for a new one every few seconds (a slideshow says nothing when it moves on). It sleeps for good while the glass is off.
static void worker(){ CoInitializeEx(0,COINIT_MULTITHREADED); std::unique_lock<std::mutex> l(mx); for(;;){ if(live)cv.wait_for(l,std::chrono::seconds(4),[]{ return poke; }); else { for(auto&b:bars)b.second=Bar(); cv.wait(l,[]{ return poke; }); } poke=false; if(!live)continue;
  struct Job{ HWND h; RECT area,mon; wstring mark; int tries; }; vector<Job> js; for(auto&b:bars)if(b.second.area.right)js.push_back({b.first,b.second.area,b.second.mon,b.second.mark,b.second.tries}); l.unlock(); bool news=false;
  for(auto&j:js){ if(!IsWindow(j.h)){ l.lock(); bars.erase(j.h); l.unlock(); continue; } Paper p=paperOf(j.mon); wchar_t b[128]; swprintf(b,128,L"|%d|%X|%d,%d,%d,%d|%d,%d,%d,%d",p.pos,(unsigned)p.back,(int)j.area.left,(int)j.area.top,(int)j.area.right,(int)j.area.bottom,(int)p.on.left,(int)p.on.top,(int)p.on.right,(int)p.on.bottom); wstring m=p.path+L"|"+fileMark(p.path)+b; if(m==j.mark)continue;
    PixP x=cut(p,p.path,j.area); if(!x)x=cut(p,[]{ wchar_t a[MAX_PATH]=L""; SHGetFolderPathW(0,CSIDL_APPDATA,0,0,a); return wstring(a)+L"\\Microsoft\\Windows\\Themes\\TranscodedWallpaper"; }(),j.area); // the copy Windows keeps, for formats we cannot read
    bool bad=!x; if(bad&&j.tries>=2){ x=cut(p,L"",j.area); bad=false; } l.lock(); auto i=bars.find(j.h); if(i!=bars.end()){ if(bad)i->second.tries++; else { i->second.strip=x; i->second.has=j.area; i->second.mark=m; i->second.tries=0; i->second.key.clear(); news=true; } } l.unlock(); }
  if(news)barInvalidate(); l.lock(); } }
static void wake(){ static bool made=false; if(!made){ made=true; std::thread(worker).detach(); } poke=true; cv.notify_all(); }
bool glass::on(){ bool v=cfg.glass>0; if(live.exchange(v)&&!v){ std::lock_guard<std::mutex> l(mx); wake(); } return v; }
void glass::changed(){ std::lock_guard<std::mutex> l(mx); if(live)wake(); }
static void plain(RectF r,float rad){ Col a=cfg.bg,b=cfg.bg2; if((a>>24)<0x99)a=(a&0xFFFFFF)|0x99000000; if((b>>24)<0x99)b=(b&0xFFFFFF)|0x99000000; if(cfg.gradient)gfx::gradient(r,rad,a,b,false); else gfx::fill(r,rad,a); }
static RECT pixels(RECT screen,RectF r,float s){ RECT q={(LONG)roundf(r.left*s),(LONG)roundf(r.top*s),(LONG)roundf(r.right*s),(LONG)roundf(r.bottom*s)}; OffsetRect(&q,screen.left,screen.top); return q; }
static void put(const PixP& p,RECT screen,RECT q,float s){ gfx::image(p,RC((q.left-screen.left)/s,(q.top-screen.top)/s,p->w/s,p->h/s)); }
void glass::bar(HWND h,RECT screen,RectF r,float rad){
  float s=gfx::scale(); RECT q=pixels(screen,r,s); MONITORINFO mi={sizeof mi}; GetMonitorInfoW(MonitorFromRect(&screen,MONITOR_DEFAULTTONEAREST),&mi); RECT m=mi.rcMonitor; int up=(int)(110*s); RECT a={std::max(m.left,screen.left),std::max(m.top,screen.top-up),std::min(m.right,screen.right),std::min(m.bottom,screen.bottom+up)};
  vector<long> k={q.left-a.left,q.top-a.top,q.right-a.left,q.bottom-a.top,(long)(rad*100),(long)(s*1000),(long)cfg.bg,cfg.gradient?(long)cfg.bg2:0,cfg.gradient,(long)cfg.fg,cfg.glass,cfg.glassBlur,cfg.glassBend,cfg.glassShine}; PixP strip,out; RECT has;
  { std::lock_guard<std::mutex> l(mx); Bar& b=bars[h]; if(!EqualRect(&b.area,&a)||!EqualRect(&b.mon,&m)){ b.area=a; b.mon=m; b.mark=L""; wake(); } if(b.out&&b.key==k)out=b.out; strip=b.strip; has=b.has; }
  if(!out){ if(!strip){ plain(r,rad); return; }
    int ext=0; if(rad<=0)ext=(q.left<=m.left)|(q.top<=m.top)<<1|(q.right>=m.right)<<2|(q.bottom>=m.bottom)<<3;
    out=render({strip.get(),(float)has.left,(float)has.top,1},q,rad*s,lookOf(cfg,cfg.bg,cfg.bg2,cfg.gradient,cfg.fg,s),ext); if(!out)return; std::lock_guard<std::mutex> l(mx); Bar& b=bars[h]; if(b.strip==strip){ b.out=out; b.key=k; } }
  put(out,screen,q,s); }

// ---- the windows ---- they float over other programs, so they use one small picture of the screen, taken just before they open. It stays in memory only.
static PixP scene; static RECT sceneAt; static const int DN=4; static vector<long> panelKey; static PixP panelOut;
static bool panels(){ return cfg.glass&&cfg.glassPanels; }
void glass::behind(HWND w,RECT r){ scene=0; panelOut=0; panelKey.clear(); if(!panels())return; if(IsWindowVisible(w)){ ShowWindow(w,SW_HIDE); DwmFlush(); Sleep(16); }
  RECT v={GetSystemMetrics(SM_XVIRTUALSCREEN),GetSystemMetrics(SM_YVIRTUALSCREEN),0,0}; v.right=v.left+GetSystemMetrics(SM_CXVIRTUALSCREEN); v.bottom=v.top+GetSystemMetrics(SM_CYVIRTUALSCREEN); InflateRect(&r,64,64); RECT a; if(!IntersectRect(&a,&r,&v))return; int W=(a.right-a.left)/DN,H=(a.bottom-a.top)/DN; if(W<4||H<4)return; a.right=a.left+W*DN; a.bottom=a.top+H*DN;
  HDC sc=GetDC(0),dc=CreateCompatibleDC(sc); BITMAPINFO bi={}; bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth=W; bi.bmiHeader.biHeight=-H; bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32; void* bits=0; HBITMAP bm=CreateDIBSection(0,&bi,DIB_RGB_COLORS,&bits,0,0);
  if(bm&&dc){ HGDIOBJ o=SelectObject(dc,bm); SetStretchBltMode(dc,HALFTONE); SetBrushOrgEx(dc,0,0,0); if(StretchBlt(dc,0,0,W,H,sc,a.left,a.top,W*DN,H*DN,SRCCOPY)){ GdiFlush(); scene=std::make_shared<Pix>(); scene->w=W; scene->h=H; scene->px.assign((unsigned*)bits,(unsigned*)bits+W*H); sceneAt=a; } SelectObject(dc,o); } if(bm)DeleteObject(bm); if(dc)DeleteDC(dc); ReleaseDC(0,sc); }
bool glass::panel(RECT screen,RectF r,float rad){ if(!panels()||!scene)return false; float s=gfx::scale(); RECT q=pixels(screen,r,s); Col t=popBg(); t=alpha(t,.78f); Col fg=popFg();
  vector<long> k={q.left,q.top,q.right,q.bottom,(long)(rad*100),(long)(s*1000),(long)t,(long)fg,cfg.glass,cfg.glassBlur,cfg.glassBend,cfg.glassShine}; if(!panelOut||panelKey!=k){ Look o=lookOf(cfg,t,t,false,fg,s); o.blur=std::max(o.blur,0.f)*.6f+11*s; panelOut=render({scene.get(),(float)sceneAt.left,(float)sceneAt.top,1.f/DN},q,rad*s,o,0); panelKey=k; } if(!panelOut)return false; put(panelOut,screen,q,s); return true; }

// ---- small pictures for the list of themes ---- a made-up evening landscape with that theme's bar over it
static Col land(float u,float v){ auto ridge=[&](float base,float amp,float f,float p){ return base+amp*sinf(u*f+p)+amp*.45f*sinf(u*f*2.3f+p*1.7f); }; Col c=mix(0xFF24307A,0xFFF08A6B,clamp01(v*1.45f)); float dx=(u-.68f)*1.9f,dy=v-.40f,d=sqrtf(dx*dx+dy*dy); c=mix(c,0xFFFFE3B0,clamp01(1-(d-.13f)*70)); c=mix(c,0xFFFFC48A,.45f*clamp01(1-d*2)); struct Hill{ float base,amp,f,p; Col top,low; }; static const Hill h[]={{.55f,.055f,7,.4f,0xFFB0588F,0xFF7A4BA8},{.68f,.06f,6,2.1f,0xFF6A4FC4,0xFF2F6FD0},{.82f,.05f,8,4.2f,0xFF2B8FD6,0xFF27C2B4}}; for(auto&q:h){ float e=v-ridge(q.base,q.amp,q.f,q.p); if(e>-.01f)c=mix(c,mix(q.top,q.low,clamp01(e*4)),clamp01(e*60+.5f)); } return c; }
PixP glass::sample(const Config& t,int W,int H,RECT bar,float rad,float s){ static PixP pic; if(!pic||pic->w!=W||pic->h!=H){ pic=std::make_shared<Pix>(); pic->w=W; pic->h=H; pic->px.resize(W*H); for(int y=0;y<H;y++)for(int x=0;x<W;x++)pic->px[y*W+x]=land((x+.5f)/W,(y+.5f)/H); }
  auto p=std::make_shared<Pix>(*pic); if(t.glass){ Look o=lookOf(t,t.bg,t.bg2,t.gradient,t.fg,s); o.blur*=.6f; PixP g=render({pic.get(),0,0,1},bar,rad,o,0); if(g)for(int y=0;y<g->h;y++)for(int x=0;x<g->w;x++){ int X=bar.left+x,Y=bar.top+y; if(X<0||Y<0||X>=W||Y>=H)continue; unsigned c=g->px[y*g->w+x]; Col full=c|0xFF000000; float a=(c>>24)/255.f; if(a<=0)continue; if(a<1){ full=0xFF000000; for(int z=0;z<24;z+=8)full|=(unsigned)std::min(255.f,(c>>z&255)/a)<<z; } p->px[Y*W+X]=mix(p->px[Y*W+X],full,a); } }
  return p; }
