// Approved updates. Whoever makes Barsmith holds a secret key on their own laptop; this is its public half. Barsmith only installs what that key has signed.
#pragma once
#include "app.h"
#define UPDATE_KEY "Ypfp/ZzhQjhmJPQs95/WBK1QEkYOEMvxtnIM9G6cOh068ypAecOAhzVc3NwSpd9taYXc3IurZo4c7iFNcpkbdQ=="  // base64; empty = updates are not checked
struct OldHash{ const wchar_t* ver; const char* sha; };
// Versions from before signing, as they were published. Going back to one of them is allowed only if it is still exactly this file.
static const OldHash kOldHashes[]={
 {L"0.1.3","ab1d36bbd314f9a2c89d173951702055eb10d21c6b7bccceef91b597add2f1dc"},
 {L"0.1.4","13636414de281c9a3c219f2240148520602a21a2fe001fc8fa48fa06626f34bf"},
 {L"0.2.0","497c9546a447788b0d9e547686c9309a2d070f1dd043ba0529eab13159804c66"},
 {L"0.2.1","88a3196d4b9bb53a839ea72bcb23f0ff3bb731bd5861589314cf945349ea947e"},
 {L"0.3.0","321640cf4cabe205efc46ea09beaa7275d5080115c87536143430d7149f1bf72"},
 {L"0.3.1","52a75381ea4066e7290d60d9479f35c7947c46d8232f99627dfdca6b649243c1"},
 {L"0.3.2","464696bf8c0a6bdd44f91e6bee55e3eba1b248b5a07555e7b5156045535a8d10"},
 {L"0.3.3","ff64f8f911fd0215e7ba150d608e5182987f032189d0217ebd1a854d9cbe4c84"},
 {L"0.3.4","92135ae0edec89da12c78aa8d8c07659dc8cd059b55daa9d1298fa652932b2a1"},
 {L"0.4.0","91dd92a11271fd143f654d486d34c6840573da6f0f73a0a3082b9ada1a64bd62"},
 {L"0.5.0","6c02fe0bc081647d1964d23ba3ff054d085347932a65919747bb517ee2f1e3fb"},
 {L"0.6.0","01291716c748f5a2d266b0d675ae7c343ad9a115e5fa5645a875e28cb4884cc3"},
 {L"0.6.1","6ccadfa18e0f930fcc3006408e5520cd1d0c03dfa5c9f681f36993d60f773b60"},
 {L"0.6.2","c02ca647d42bcc6dc021f27b8a875ff5f20810b0a238b7724f8213d7cdfe9cfe"},
 {L"0.7.0","d0dd3c2593a5b89a9b6f1c4b893fe41165ecdc920dad36976a8c9a1caff73a17"},
 {L"0.8.0","4ed0c3c90495da0c159e42bf11f5117e87a482fbf54dcef331a204af726c7f8a"},
 {L"0.9.0","467baf38b266c857fbeea1142f455b41f667e8a10313d0fa3725078e2f7bf5b3"},
 {L"0.9.1","7928c7c6d5f925363fc353edf426c5ee93ffec99b00bcb29b218d5b56df2d7ec"},
};
namespace signing {
  bool wanted();                                                            // this build checks signatures
  string sha256(const string& d); wstring code(const string& sha);          // code = its first 20 characters, for people to compare
  bool good(const wstring& ver,const string& sha,const string& signature);  // signed by the key above
  bool oldGood(const wstring& ver,const string& sha);
  // ---- on the laptop of whoever makes Barsmith ----
  bool haveKey(); bool makeKey(); wstring publicKey(); string sign(const wstring& ver,const string& sha); // sign checks its own work; empty = failed
}
