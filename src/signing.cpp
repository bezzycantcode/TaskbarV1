// Signing and checking updates: ECDSA on the P-256 curve, done by Windows itself. The secret key is a file only this Windows account can open.
#include "signing.h"
#include <bcrypt.h>
#include <wincrypt.h>
namespace signing {
static string b64(const string& d){ DWORD n=0; CryptBinaryToStringA((const BYTE*)d.data(),d.size(),CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,0,&n); string s(n,0); if(!CryptBinaryToStringA((const BYTE*)d.data(),d.size(),CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,&s[0],&n))return ""; s.resize(n); return s; }
static string un64(const string& t){ string c; for(char q:t)if((unsigned char)q>32)c+=q; DWORD n=0; if(c.empty()||!CryptStringToBinaryA(c.c_str(),c.size(),CRYPT_STRING_BASE64,0,&n,0,0))return ""; string s(n,0); if(!CryptStringToBinaryA(c.c_str(),c.size(),CRYPT_STRING_BASE64,(BYTE*)&s[0],&n,0,0))return ""; s.resize(n); return s; }
static string readFile(const wstring& f){ string s; HANDLE h=CreateFileW(f.c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0); if(h!=INVALID_HANDLE_VALUE){ char b[4096]; DWORD n=0; if(ReadFile(h,b,sizeof b,&n,0))s.assign(b,n); CloseHandle(h); } return s; }
static string pinned(){
#ifdef BARSMITH_DEMO
  return readFile(L"C:\\pubkey.txt");
#else
  return UPDATE_KEY;
#endif
}
bool wanted(){ static int w=-1; if(w<0)w=!pinned().empty(); return w!=0; }
static string hash(const string& d){ BCRYPT_ALG_HANDLE a=0; string h(32,0); BCRYPT_HASH_HANDLE k=0; bool ok=!BCryptOpenAlgorithmProvider(&a,BCRYPT_SHA256_ALGORITHM,0,0)&&!BCryptCreateHash(a,&k,0,0,0,0,0)&&!BCryptHashData(k,(PUCHAR)d.data(),d.size(),0)&&!BCryptFinishHash(k,(PUCHAR)&h[0],32,0); if(k)BCryptDestroyHash(k); if(a)BCryptCloseAlgorithmProvider(a,0); return ok?h:""; }
string sha256(const string& d){ string h=hash(d),s; const char* x="0123456789abcdef"; for(unsigned char c:h){ s+=x[c>>4]; s+=x[c&15]; } return s; }
wstring code(const string& s){ wstring w; for(int i=0;i<20&&i<(int)s.size();i++){ if(i&&i%4==0)w+=L' '; w+=(wchar_t)toupper(s[i]); } return w; }
// The version is part of what is signed, so an old approved file cannot be passed off as a new version.
static string message(const wstring& ver,const string& sha){ return hash("Barsmith update\n"+narrow(ver)+"\n"+sha+"\n"); }
static bool check(const string& key,const wstring& ver,const string& sha,const string& sig){ string k=un64(key),g=un64(sig),m=message(ver,sha); if(k.size()!=64||g.size()!=64||m.size()!=32||sha.size()!=64)return false; BCRYPT_ECCKEY_BLOB h={BCRYPT_ECDSA_PUBLIC_P256_MAGIC,32}; string b((char*)&h,sizeof h); b+=k; BCRYPT_ALG_HANDLE a=0; BCRYPT_KEY_HANDLE q=0;
  bool ok=!BCryptOpenAlgorithmProvider(&a,BCRYPT_ECDSA_P256_ALGORITHM,0,0)&&!BCryptImportKeyPair(a,0,BCRYPT_ECCPUBLIC_BLOB,&q,(PUCHAR)&b[0],b.size(),0)&&BCryptVerifySignature(q,0,(PUCHAR)&m[0],32,(PUCHAR)&g[0],64,0)==0; if(q)BCryptDestroyKey(q); if(a)BCryptCloseAlgorithmProvider(a,0); return ok; }
bool good(const wstring& ver,const string& sha,const string& sig){ return check(pinned(),ver,sha,sig); }
bool oldGood(const wstring& ver,const string& sha){ if(sha.size()!=64)return false; for(auto&o:kOldHashes)if(ver==o.ver)return sha==o.sha; return false; }
// ---- the secret half ----
static wstring keyFile(){ return dataDir()+L"\\approval-key.bin"; }
static string secret(){ string e=readFile(keyFile()); if(e.empty())return ""; DATA_BLOB i={(DWORD)e.size(),(BYTE*)&e[0]},o={}; if(!CryptUnprotectData(&i,0,0,0,0,CRYPTPROTECT_UI_FORBIDDEN,&o))return ""; string s((char*)o.pbData,o.cbData); SecureZeroMemory(o.pbData,o.cbData); LocalFree(o.pbData); return s.size()==sizeof(BCRYPT_ECCKEY_BLOB)+96?s:""; }
bool haveKey(){ static ULONGLONG at=0; static bool h=false; ULONGLONG t=GetTickCount64(); if(!at||t-at>2000){ at=t; h=GetFileAttributesW(keyFile().c_str())!=INVALID_FILE_ATTRIBUTES; } return h||GetFileAttributesW(keyFile().c_str())!=INVALID_FILE_ATTRIBUTES; }
bool makeKey(){ BCRYPT_ALG_HANDLE a=0; BCRYPT_KEY_HANDLE q=0; string b(sizeof(BCRYPT_ECCKEY_BLOB)+96,0); ULONG n=0; bool ok=!BCryptOpenAlgorithmProvider(&a,BCRYPT_ECDSA_P256_ALGORITHM,0,0)&&!BCryptGenerateKeyPair(a,&q,256,0)&&!BCryptFinalizeKeyPair(q,0)&&!BCryptExportKey(q,0,BCRYPT_ECCPRIVATE_BLOB,(PUCHAR)&b[0],b.size(),&n,0)&&n==b.size(); if(q)BCryptDestroyKey(q); if(a)BCryptCloseAlgorithmProvider(a,0);
  DATA_BLOB i={(DWORD)b.size(),(BYTE*)&b[0]},o={}; ok=ok&&CryptProtectData(&i,L"Barsmith approval key",0,0,0,CRYPTPROTECT_UI_FORBIDDEN,&o); SecureZeroMemory(&b[0],b.size()); if(!ok)return false;
  HANDLE h=CreateFileW(keyFile().c_str(),GENERIC_WRITE,0,0,CREATE_NEW,0,0); DWORD w=0; ok=h!=INVALID_HANDLE_VALUE&&WriteFile(h,o.pbData,o.cbData,&w,0)&&w==o.cbData&&FlushFileBuffers(h); if(h!=INVALID_HANDLE_VALUE){ CloseHandle(h); if(!ok)DeleteFileW(keyFile().c_str()); } LocalFree(o.pbData); return ok&&!publicKey().empty(); } // an existing key is never overwritten
wstring publicKey(){ string s=secret(); if(s.empty())return L""; wstring p=widen(b64(s.substr(sizeof(BCRYPT_ECCKEY_BLOB),64))); SecureZeroMemory(&s[0],s.size()); return p; }
string sign(const wstring& ver,const string& sha){ string s=secret(),m=message(ver,sha),g(64,0); if(s.empty()||m.size()!=32||sha.size()!=64)return ""; BCRYPT_ALG_HANDLE a=0; BCRYPT_KEY_HANDLE q=0; ULONG n=0; bool ok=!BCryptOpenAlgorithmProvider(&a,BCRYPT_ECDSA_P256_ALGORITHM,0,0)&&!BCryptImportKeyPair(a,0,BCRYPT_ECCPRIVATE_BLOB,&q,(PUCHAR)&s[0],s.size(),0)&&!BCryptSignHash(q,0,(PUCHAR)&m[0],32,(PUCHAR)&g[0],64,&n,0)&&n==64; if(q)BCryptDestroyKey(q); if(a)BCryptCloseAlgorithmProvider(a,0); SecureZeroMemory(&s[0],s.size()); if(!ok)return ""; string t=b64(g); return check(narrow(publicKey()),ver,sha,t)?t:""; }
}
