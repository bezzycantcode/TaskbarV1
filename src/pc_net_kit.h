// Small helpers shared by the network, Bluetooth and sound pages.
#pragma once
#include "pc.h"
namespace pc {
// Makes the next rows start further in, so an icon fits before them and a button after them. Not while searching: rows are cards of their own then.
struct Inset{ float x,w; Inset(float l,float r=0):x(X),w(CW){ if(!searching()){ X+=l; CW-=l+r; } } ~Inset(){ X=x; CW=w; } };
inline void rule(){ if(!searching())gfx::fill(RC(X+18,Y,CW-36,1),0,k.line); }
inline void chevron(float x,float y,bool up,Col c){ float s=up?-1:1; gfx::line(x-5,y-2.5f*s,x,y+2.5f*s,c,1.7f); gfx::line(x,y+2.5f*s,x+5,y-2.5f*s,c,1.7f); }
inline void tick(float x,float y,Col c,float w=2){ gfx::line(x-5,y,x-1.5f,y+4,c,w); gfx::line(x-1.5f,y+4,x+5.5f,y-4.5f,c,w); }
inline void cross(float x,float y,Col c,float w=2){ gfx::line(x-4,y-4,x+4,y+4,c,w); gfx::line(x-4,y+4,x+4,y-4,c,w); }
// Three small dots that take turns, for "busy"
inline void dots(float x,float y,Col c){ int n=(int)(GetTickCount()/250%3); for(int i=0;i<3;i++)gfx::circle(x+(i-1)*7,y,2.2f,alpha(c,i==n?1:.35f),true); }
// A row that folds the rows under it open and shut. While searching everything counts as open.
inline bool fold(const wstring& t,const wstring& d,bool& open){ if(searching())return true; RectF r=row(t,d,50); if(over(r))gfx::fill(RC(r.left+8,r.top+5,r.right-r.left-16,r.bottom-r.top-10),10,k.lite?0x08000000:0x0CFFFFFF); chevron(r.right-26,(r.top+r.bottom)/2,open,k.dim); if(press(r)){ open=!open; redraw(); } return open; }
// Wi-Fi waves, as many lit as the signal is strong
inline void waves(float x,float y,float z,int q,Col c){ float u=z/24,w=std::max(1.4f,u*2.2f); auto lit=[&](int m){ return alpha(c,q>=m?1:.22f); }; gfx::circle(x,y+6.4f*u,1.9f*u,lit(1),true); gfx::arc(x,y+6.4f*u,5.6f*u,-135,-45,lit(28),w); gfx::arc(x,y+6.4f*u,10*u,-135,-45,lit(50),w); gfx::arc(x,y+6.4f*u,14.4f*u,-135,-45,lit(72),w); }
inline wstring lowT(wstring s){ if(!s.empty())CharLowerBuffW(&s[0],(DWORD)s.size()); return s; }
template<class F> bool dll(const wchar_t* m,const char* n,F& f){ HMODULE h=LoadLibraryExW(m,0,LOAD_LIBRARY_SEARCH_SYSTEM32); f=h?(F)(void*)GetProcAddress(h,n):0; return f!=0; }
}
