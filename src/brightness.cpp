// Screen brightness through WMI, for laptops where the older \\.\LCD way does not answer. Slow: call from a worker thread.
#include "app.h"
#include <wbemidl.h>
namespace power {
int wmiBrightness(); bool wmiSetBrightness(int percent);
namespace {
struct Bs{ BSTR b; Bs(const wchar_t* s):b(SysAllocString(s)){} ~Bs(){ SysFreeString(b); } operator BSTR()const{ return b; } };
struct Wmi{ IWbemServices* s=0; bool com=false; // one connection per thread; it holds COM open for as long as it lives
  bool open(){ if(s)return true; if(!com){ HRESULT r=CoInitializeEx(0,COINIT_MULTITHREADED); com=SUCCEEDED(r); if(!com&&r!=RPC_E_CHANGED_MODE)return false; } IWbemLocator* l=0; if(FAILED(CoCreateInstance(__uuidof(WbemLocator),0,CLSCTX_INPROC_SERVER,__uuidof(IWbemLocator),(void**)&l))||!l)return false;
    HRESULT r=l->ConnectServer(Bs(L"ROOT\\WMI"),0,0,0,WBEM_FLAG_CONNECT_USE_MAX_WAIT,0,0,&s); l->Release(); if(FAILED(r)||!s){ s=0; return false; }
    if(FAILED(CoSetProxyBlanket(s,RPC_C_AUTHN_WINNT,RPC_C_AUTHZ_NONE,0,RPC_C_AUTHN_LEVEL_CALL,RPC_C_IMP_LEVEL_IMPERSONATE,0,EOAC_NONE))){ close(); return false; } return true; }
  void close(){ if(s)s->Release(); s=0; } ~Wmi(){ close(); if(com)CoUninitialize(); } };
thread_local Wmi wmi;
// Runs f on every active screen; false when WMI could not answer at all
template<class F> bool each(const wchar_t* q,F f){ if(!wmi.open())return false; IEnumWbemClassObject* e=0; HRESULT r=wmi.s->ExecQuery(Bs(L"WQL"),Bs(q),WBEM_FLAG_FORWARD_ONLY|WBEM_FLAG_RETURN_IMMEDIATELY,0,&e); if(FAILED(r)||!e)return false;
  CoSetProxyBlanket(e,RPC_C_AUTHN_WINNT,RPC_C_AUTHZ_NONE,0,RPC_C_AUTHN_LEVEL_CALL,RPC_C_IMP_LEVEL_IMPERSONATE,0,EOAC_NONE); bool more=true; for(int i=0;i<16&&more;i++){ IWbemClassObject* o=0; ULONG n=0; r=e->Next(4000,1,&o,&n); if(r!=WBEM_S_NO_ERROR||!n||!o)break; more=f(o); o->Release(); } e->Release(); return SUCCEEDED(r)&&r!=WBEM_S_TIMEDOUT; }
}
int wmiBrightness(){ int v=-1; for(int go=0;go<2;go++){ if(each(L"SELECT CurrentBrightness FROM WmiMonitorBrightness WHERE Active=TRUE",[&](IWbemClassObject* o){ VARIANT x; VariantInit(&x); if(SUCCEEDED(o->Get(L"CurrentBrightness",0,&x,0,0))&&x.vt==VT_UI1&&x.bVal<=100)v=x.bVal; VariantClear(&x); return v<0; })||v>=0||!wmi.s)break; wmi.close(); } return v; } // second go: the WMI service may have restarted
bool wmiSetBrightness(int p){ p=std::max(0,std::min(100,p)); bool done=false;
  for(int go=0;go<2;go++){ if(each(L"SELECT * FROM WmiMonitorBrightnessMethods WHERE Active=TRUE",[&](IWbemClassObject* o){
      VARIANT path; VariantInit(&path); IWbemClassObject *cls=0,*sig=0,*in=0; if(SUCCEEDED(o->Get(L"__PATH",0,&path,0,0))&&path.vt==VT_BSTR&&SUCCEEDED(wmi.s->GetObject(Bs(L"WmiMonitorBrightnessMethods"),0,0,&cls,0))&&cls&&SUCCEEDED(cls->GetMethod(L"WmiSetBrightness",0,&sig,0))&&sig&&SUCCEEDED(sig->SpawnInstance(0,&in))&&in){
        VARIANT t,b; VariantInit(&t); VariantInit(&b); t.vt=VT_I4; t.lVal=0; b.vt=VT_UI1; b.bVal=(BYTE)p; if(SUCCEEDED(in->Put(L"Timeout",0,&t,0))&&SUCCEEDED(in->Put(L"Brightness",0,&b,0))&&SUCCEEDED(wmi.s->ExecMethod(path.bstrVal,Bs(L"WmiSetBrightness"),0,0,in,0,0)))done=true; }
      if(in)in->Release(); if(sig)sig->Release(); if(cls)cls->Release(); VariantClear(&path); return true; })||done||!wmi.s)break; wmi.close(); } return done; }
}
