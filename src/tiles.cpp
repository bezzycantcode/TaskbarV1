#include "tiles.h"
const Tile* tileOf(const string& id){ for(auto v:{&sysTiles(),&timeTiles()})for(auto&t:*v)if(id==t.id)return &t; return 0; }
const Tile* tilePanel(const string& p){ if(!p.empty())for(auto v:{&sysTiles(),&timeTiles()})for(auto&t:*v)if(t.panelRun&&p==t.panel)return &t; return 0; }
void tilesRegister(){ static bool done; if(done)return; done=true; for(auto v:{&timeTiles(),&sysTiles()})for(auto&t:*v)kWidgets.push_back({t.id,t.name,t.desc}); }
namespace tl {
  Col acc(){ return cfg.accent|0xFF000000; } Col good(){ return 0xFF34C759; } Col warn(){ return 0xFFFF9F0A; } Col bad(){ return 0xFFFF453A; } Col level(int p){ return p>=90?bad():p>=75?warn():acc(); }
  Col onC(Col c){ return (((c>>16)&255)*3+((c>>8)&255)*6+(c&255))>1500?0xFF111111:0xFFFFFFFF; }
  void round(float cx,float cy,float r,Col c){ gfx::circle(cx,cy,r,c,true); }
  void ring(float cx,float cy,float r,float w,float p,Col c,Col fg){ gfx::circle(cx,cy,r,alpha(fg,.16f),false,w); p=std::max(0.f,std::min(1.f,p)); if(p<=.004f)return; if(p>.997f){ gfx::circle(cx,cy,r,c,false,w); return; } float a=(-90+360*p)*.0174533f; gfx::arc(cx,cy,r,-90,-90+360*p,c,w); round(cx,cy-r,w/2,c); round(cx+r*cosf(a),cy+r*sinf(a),w/2,c); }
  void bar(RectF r,float p,Col c,Col fg){ float h=r.bottom-r.top; gfx::fill(r,h/2,alpha(fg,.16f)); r.right=r.left+std::max(h,(r.right-r.left)*std::max(0.f,std::min(1.f,p))); gfx::fill(r,h/2,c); }
  void spark(RectF r,const vector<float>& v,float top,Col c,bool area){ size_t n=v.size(); if(n<2)return; if(top<=0){ for(float f:v)top=std::max(top,f); if(top<=0)top=1; } vector<D2D1_POINT_2F> p; for(size_t i=0;i<n;i++)p.push_back({r.left+(r.right-r.left)*i/(n-1),r.bottom-(r.bottom-r.top)*std::max(0.f,std::min(1.f,v[i]/top))}); if(area){ auto q=p; q.push_back({r.right,r.bottom}); q.push_back({r.left,r.bottom}); gfx::poly(q,alpha(c,.20f),true); } gfx::poly(p,c,false,1.6f); }
  void num(const wstring& t,RectF r,float s,Col c,int a){ gfx::text(t,r,s,c,a,700,cfg.font); }
  void txt(const wstring& t,RectF r,float s,Col c,int a,int w){ gfx::text(t,r,s,c,a,w,cfg.font); }
}
