#include "app.h"
static ID2D1Factory* fac; static IDWriteFactory* dw;
static ID2D1DCRenderTarget* rt; static ID2D1StrokeStyle* roundCap;
static std::map<Pix*,std::pair<std::weak_ptr<Pix>,ID2D1Bitmap*>> bmps;
static std::map<wstring,IDWriteTextFormat*> fmts;
static float curS=1, offX=0, offY=0;
static D2D1_COLOR_F cf(Col c){ return D2D1_COLOR_F{((c>>16)&255)/255.f,((c>>8)&255)/255.f,(c&255)/255.f,(c>>24)/255.f}; }
Col mix(Col a,Col b,float t){ Col r=0; for(int s=0;s<32;s+=8){ float x=(a>>s)&255,y=(b>>s)&255; r|=(Col)(x+(y-x)*t+.5f)<<s; } return r; }
static bool makeRT(){
  D2D1_RENDER_TARGET_PROPERTIES p={}; p.type=D2D1_RENDER_TARGET_TYPE_SOFTWARE; p.pixelFormat.format=DXGI_FORMAT_B8G8R8A8_UNORM; p.pixelFormat.alphaMode=D2D1_ALPHA_MODE_PREMULTIPLIED; p.dpiX=p.dpiY=96;
  if(FAILED(fac->CreateDCRenderTarget(&p,&rt))){ p.type=D2D1_RENDER_TARGET_TYPE_DEFAULT; if(FAILED(fac->CreateDCRenderTarget(&p,&rt))) return false; }
  rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); return true;
}
bool gfx::init(){
  if(FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,__uuidof(ID2D1Factory),0,(void**)&fac)))return false;
  if(FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),(IUnknown**)&dw)))return false;
  D2D1_STROKE_STYLE_PROPERTIES sp={D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_LINE_JOIN_ROUND,10,D2D1_DASH_STYLE_SOLID,0};
  fac->CreateStrokeStyle(&sp,0,0,&roundCap);
  return makeRT();
}
Canvas::~Canvas(){ if(dc){ SelectObject(dc,old); DeleteObject(bmp); DeleteDC(dc);} }
bool Canvas::begin(int W,int H,float sc){
  if(!dc||W!=w||H!=h){ if(dc){ SelectObject(dc,old); DeleteObject(bmp); DeleteDC(dc);} 
    dc=CreateCompatibleDC(0); BITMAPINFO bi={}; bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth=W; bi.bmiHeader.biHeight=-H; bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32; void* bits;
    bmp=CreateDIBSection(0,&bi,DIB_RGB_COLORS,&bits,0,0); old=SelectObject(dc,bmp); w=W;h=H; }
  s=sc; curS=sc; offX=offY=0; RECT r={0,0,W,H}; if(!rt&&!makeRT())return false; if(FAILED(rt->BindDC(dc,&r)))return false;
  rt->BeginDraw(); gfx::offset(0,0); return true;
}
void Canvas::end(){
  HRESULT hr=rt->EndDraw();
  for(auto i=bmps.begin();i!=bmps.end();) if(i->second.first.expired()||FAILED(hr)){ i->second.second->Release(); i=bmps.erase(i);} else ++i;
  if(FAILED(hr)){ rt->Release(); rt=0; }
}
void gfx::offset(float dx,float dy){ offX=dx;offY=dy; D2D1_MATRIX_3X2_F m={}; m._11=m._22=curS; m._31=dx*curS; m._32=dy*curS; rt->SetTransform(&m); }
void gfx::zoom(float cx,float cy,float k){ D2D1_MATRIX_3X2_F m={}; m._11=m._22=curS*k; m._31=(offX+cx*(1-k))*curS; m._32=(offY+cy*(1-k))*curS; rt->SetTransform(&m); }
struct Brush{ ID2D1SolidColorBrush* b=0; Brush(Col c){ D2D1_COLOR_F f=cf(c); rt->CreateSolidColorBrush(&f,0,&b);} ~Brush(){ if(b)b->Release(); } operator ID2D1Brush*(){return b;} };
void gfx::clear(Col c){ D2D1_COLOR_F f=cf(c); rt->Clear(&f); }
static float radFit(RectF r,float a){ return std::max(0.f,std::min(a,std::min(r.right-r.left,r.bottom-r.top)/2)); }
void gfx::fill(RectF r,float a,Col c){ if(!(c>>24))return; Brush b(c); a=radFit(r,a); if(a<=0) rt->FillRectangle(&r,b); else { D2D1_ROUNDED_RECT q={r,a,a}; rt->FillRoundedRectangle(&q,b);} }
void gfx::stroke(RectF r,float a,Col c,float w){ if(!(c>>24)||w<=0)return; Brush b(c); r.left+=w/2;r.top+=w/2;r.right-=w/2;r.bottom-=w/2; a=radFit(r,a-w/2); if(a<=0) rt->DrawRectangle(&r,b,w,0); else { D2D1_ROUNDED_RECT q={r,a,a}; rt->DrawRoundedRectangle(&q,b,w,0);} }
static void gradFill(RectF r,float a,vector<D2D1_GRADIENT_STOP> st,bool hz){
  ID2D1GradientStopCollection* g=0; rt->CreateGradientStopCollection(st.data(),st.size(),D2D1_GAMMA_2_2,D2D1_EXTEND_MODE_CLAMP,&g); if(!g)return;
  D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES lp={{r.left,r.top},{hz?r.right:r.left,hz?r.top:r.bottom}}; ID2D1LinearGradientBrush* b=0; rt->CreateLinearGradientBrush(&lp,0,g,&b);
  if(b){ a=radFit(r,a); if(a<=0)rt->FillRectangle(&r,b); else { D2D1_ROUNDED_RECT q={r,a,a}; rt->FillRoundedRectangle(&q,b);} b->Release(); } g->Release();
}
void gfx::gradient(RectF r,float a,Col x,Col y,bool hz){ gradFill(r,a,{{0,cf(x)},{1,cf(y)}},hz); }
void gfx::hue(RectF r){ gradFill(r,6,{{0,cf(0xFFFF0000)},{1/6.f,cf(0xFFFFFF00)},{2/6.f,cf(0xFF00FF00)},{3/6.f,cf(0xFF00FFFF)},{4/6.f,cf(0xFF0000FF)},{5/6.f,cf(0xFFFF00FF)},{1,cf(0xFFFF0000)}},true); }
void gfx::line(float a,float b,float c,float d,Col k,float w){ Brush br(k); rt->DrawLine(D2D1_POINT_2F{a,b},D2D1_POINT_2F{c,d},br,w,roundCap); }
void gfx::poly(const vector<D2D1_POINT_2F>& p,Col c,bool filled,float w){
  ID2D1PathGeometry* g=0; fac->CreatePathGeometry(&g); ID2D1GeometrySink* s=0; g->Open(&s); s->BeginFigure(p[0],filled?D2D1_FIGURE_BEGIN_FILLED:D2D1_FIGURE_BEGIN_HOLLOW);
  for(size_t i=1;i<p.size();i++) s->AddLine(p[i]); s->EndFigure(filled?D2D1_FIGURE_END_CLOSED:D2D1_FIGURE_END_OPEN); s->Close(); s->Release();
  Brush b(c); if(filled) rt->FillGeometry(g,b,0); else rt->DrawGeometry(g,b,w,roundCap); g->Release();
}
void gfx::arc(float cx,float cy,float r,float a0,float a1,Col c,float w){ vector<D2D1_POINT_2F> p; int n=std::max(4,(int)(fabsf(a1-a0)/6)); for(int i=0;i<=n;i++){ float a=(a0+(a1-a0)*i/n)*3.14159265f/180; p.push_back({cx+r*cosf(a),cy+r*sinf(a)});} poly(p,c,false,w); }
void gfx::circle(float x,float y,float r,Col c,bool f,float w){ Brush b(c); D2D1_ELLIPSE e={{x,y},r,r}; if(f)rt->FillEllipse(&e,b); else rt->DrawEllipse(&e,b,w,0); }
void gfx::image(const PixP& p,RectF r,float op){
  if(!p||!p->w)return; auto it=bmps.find(p.get()); if(it!=bmps.end()&&it->second.first.lock()!=p){ it->second.second->Release(); bmps.erase(it); it=bmps.end(); }
  if(it==bmps.end()){ D2D1_BITMAP_PROPERTIES bp={{DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED},96,96}; ID2D1Bitmap* b=0; D2D1_SIZE_U sz={(UINT32)p->w,(UINT32)p->h}; if(FAILED(rt->CreateBitmap(sz,p->px.data(),p->w*4,&bp,&b)))return; it=bmps.insert({p.get(),{p,b}}).first; }
  // land on whole pixels so icons stay sharp
  auto sn=[&](float v,float o){ return roundf((v+o)*curS)/curS-o; }; float W=roundf((r.right-r.left)*curS)/curS,H=roundf((r.bottom-r.top)*curS)/curS; r.left=sn(r.left,offX); r.top=sn(r.top,offY); r.right=r.left+W; r.bottom=r.top+H;
  rt->DrawBitmap(it->second.second,&r,op,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,0);
}
void gfx::imageRound(const PixP& p,RectF r,float rad){ if(!p||!p->w)return; image(p,RC(r.left,r.top,0,0),0); auto it=bmps.find(p.get()); if(it==bmps.end())return; D2D1_BITMAP_BRUSH_PROPERTIES bp={D2D1_EXTEND_MODE_CLAMP,D2D1_EXTEND_MODE_CLAMP,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR}; D2D1_BRUSH_PROPERTIES q={}; q.opacity=1; float k=std::max((r.right-r.left)/p->w,(r.bottom-r.top)/p->h); q.transform._11=q.transform._22=k; q.transform._31=r.left+((r.right-r.left)-p->w*k)/2; q.transform._32=r.top+((r.bottom-r.top)-p->h*k)/2; ID2D1BitmapBrush* b=0; rt->CreateBitmapBrush(it->second.second,&bp,&q,&b); if(!b)return; rad=radFit(r,rad); D2D1_ROUNDED_RECT o={r,rad,rad}; rt->FillRoundedRectangle(&o,b); b->Release(); }
static IDWriteTextFormat* fmt(const wstring& f,float size,int weight){
  wstring k=f+L"|"+std::to_wstring((int)(size*10))+L"|"+std::to_wstring(weight); auto i=fmts.find(k); if(i!=fmts.end())return i->second;
  IDWriteTextFormat* t=0; dw->CreateTextFormat(f.empty()?L"Segoe UI":f.c_str(),0,(DWRITE_FONT_WEIGHT)weight,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"",&t);
  if(!t) dw->CreateTextFormat(L"Segoe UI",0,DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"",&t);
  if(t){ DWRITE_TRIMMING tr={DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0}; IDWriteInlineObject* e=0; dw->CreateEllipsisTrimmingSign(t,&e); t->SetTrimming(&tr,e); if(e)e->Release(); }
  return fmts[k]=t;
}
void gfx::text(const wstring& s,RectF r,float size,Col c,int al,int weight,const wstring& f,bool wrap){
  IDWriteTextFormat* t=fmt(f,size,weight); if(!t||s.empty())return;
  t->SetTextAlignment(al==C?DWRITE_TEXT_ALIGNMENT_CENTER:al==R?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING);
  t->SetParagraphAlignment(wrap?DWRITE_PARAGRAPH_ALIGNMENT_NEAR:DWRITE_PARAGRAPH_ALIGNMENT_CENTER); t->SetWordWrapping(wrap?DWRITE_WORD_WRAPPING_WRAP:DWRITE_WORD_WRAPPING_NO_WRAP);
  Brush b(c); rt->DrawText(s.c_str(),s.size(),t,&r,b,D2D1_DRAW_TEXT_OPTIONS_CLIP,DWRITE_MEASURING_MODE_NATURAL);
}
float gfx::height(const wstring& s,float size,float width,int weight){ IDWriteTextFormat* t=fmt(L"",size,weight); if(!t||s.empty())return size*1.4f; t->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP); IDWriteTextLayout* l=0; dw->CreateTextLayout(s.c_str(),s.size(),t,width,20000,&l); if(!l)return size*1.4f; DWRITE_TEXT_METRICS m={}; l->GetMetrics(&m); l->Release(); return ceilf(m.height)+1; }
float gfx::measure(const wstring& s,float size,int weight,const wstring& f){ IDWriteTextFormat* t=fmt(f,size,weight); if(!t)return 0; t->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); IDWriteTextLayout* l=0; dw->CreateTextLayout(s.c_str(),s.size(),t,4000,200,&l); if(!l)return 0; DWRITE_TEXT_METRICS m={}; l->GetMetrics(&m); l->Release(); return ceilf(m.widthIncludingTrailingWhitespace)+1; }
void gfx::clip(RectF r){ rt->PushAxisAlignedClip(&r,D2D1_ANTIALIAS_MODE_ALIASED); } void gfx::unclip(){ rt->PopAxisAlignedClip(); }
static void fixAlpha(Pix& p){ bool any=false,straight=false; for(unsigned c:p.px){ unsigned a=c>>24; if(a)any=true; if(((c>>16)&255)>a||((c>>8)&255)>a||(c&255)>a)straight=true; }
  for(unsigned& c:p.px){ if(!any){ c|=0xFF000000; continue; } if(straight){ unsigned a=c>>24; c=(a<<24)|((((c>>16)&255)*a/255)<<16)|((((c>>8)&255)*a/255)<<8)|((c&255)*a/255); } } }
PixP gfx::fromHBITMAP(HBITMAP b){ BITMAP bm; if(!b||!GetObject(b,sizeof bm,&bm))return 0; auto p=std::make_shared<Pix>(); p->w=bm.bmWidth;p->h=abs(bm.bmHeight);p->px.resize(p->w*p->h);
  BITMAPINFO bi={}; bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth=p->w; bi.bmiHeader.biHeight=-p->h; bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32; HDC dc=GetDC(0); int ok=GetDIBits(dc,b,0,p->h,p->px.data(),&bi,DIB_RGB_COLORS); ReleaseDC(0,dc); if(!ok)return 0; bool blank=true; for(unsigned c:p->px) if(c!=p->px[0]){blank=false;break;} if(blank)return 0; fixAlpha(*p); return p; }
PixP gfx::fromHICON(HICON ic,int n){ if(!ic)return 0; auto p=std::make_shared<Pix>(); p->w=p->h=n; p->px.resize(n*n);
  HDC dc=CreateCompatibleDC(0); BITMAPINFO bi={}; bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth=n; bi.bmiHeader.biHeight=-n; bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32; void* bits=0; HBITMAP b=CreateDIBSection(0,&bi,DIB_RGB_COLORS,&bits,0,0); HGDIOBJ o=SelectObject(dc,b);
  DrawIconEx(dc,0,0,ic,n,n,0,0,DI_NORMAL); GdiFlush(); memcpy(p->px.data(),bits,n*n*4); SelectObject(dc,o); DeleteObject(b); DeleteDC(dc);
  bool any=false,ink=false; for(unsigned c:p->px){ if(c>>24)any=true; if(c)ink=true; } for(unsigned c:p->px) if(c!=p->px[0]){ goto good; } return 0; good: if(!ink)return 0; if(!any) for(unsigned& c:p->px) if(c) c|=0xFF000000; fixAlpha(*p); return p; }
PixP gfx::loadImage(const wstring& path,int mx){
  IWICImagingFactory* wic=0; CoCreateInstance(CLSID_WICImagingFactory,0,CLSCTX_INPROC_SERVER,__uuidof(IWICImagingFactory),(void**)&wic);
  if(!wic)return 0; IWICBitmapDecoder* d=0; if(FAILED(wic->CreateDecoderFromFilename(path.c_str(),0,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&d))){ wic->Release(); return 0; }
  PixP out; IWICBitmapFrameDecode* f=0; d->GetFrame(0,&f); IWICFormatConverter* c=0; wic->CreateFormatConverter(&c);
  if(f&&c&&SUCCEEDED(c->Initialize(f,GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,0,0,WICBitmapPaletteTypeCustom))){ UINT w,h; c->GetSize(&w,&h); IWICBitmapScaler* sc=0; IWICBitmapSource* src=c; UINT m=std::max(w,h);
    if(m>(UINT)mx){ wic->CreateBitmapScaler(&sc); w=std::max(1u,w*mx/m);h=std::max(1u,h*mx/m); if(sc&&SUCCEEDED(sc->Initialize(c,w,h,WICBitmapInterpolationModeFant)))src=sc; else c->GetSize(&w,&h); }
    auto p=std::make_shared<Pix>(); p->w=w;p->h=h;p->px.resize(w*h); if(SUCCEEDED(src->CopyPixels(0,w*4,w*h*4,(BYTE*)p->px.data())))out=p; if(sc)sc->Release(); }
  if(c)c->Release(); if(f)f->Release(); d->Release(); wic->Release(); return out;
}
