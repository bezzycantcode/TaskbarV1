#include "extras.h"
HINSTANCE gInst;
int WINAPI wWinMain(HINSTANCE i,HINSTANCE,PWSTR cmd,int){
  gInst=i; wstring c=cmd?cmd:L""; CoInitializeEx(0,COINIT_APARTMENTTHREADED);
  auto running=[]{ return FindWindowW(L"BarsmithBar",0); };
  if(c.find(L"--quit")!=wstring::npos||c.find(L"--restore")!=wstring::npos){ HWND b=running(); if(b){ DWORD pid; GetWindowThreadProcessId(b,&pid); HANDLE p=OpenProcess(SYNCHRONIZE|PROCESS_TERMINATE,0,pid); PostMessageW(b,WM_CLOSE,0,0); if(p){ if(WaitForSingleObject(p,5000)==WAIT_TIMEOUT)TerminateProcess(p,1); CloseHandle(p);} } if(c.find(L"--restore")!=wstring::npos||GetFileAttributesW((dataDir()+L"\\taskbar-hidden").c_str())!=INVALID_FILE_ATTRIBUTES)shell::restore(); return 0; }
  // The guard: a second tiny copy that only waits. If the bar ever crashes, it puts the Windows taskbar back.
  size_t g=c.find(L"--guard "); if(g!=wstring::npos){ HANDLE p=OpenProcess(SYNCHRONIZE,0,_wtoi(c.c_str()+g+8)); if(p){ WaitForSingleObject(p,INFINITE); CloseHandle(p);} Sleep(300); if(!running()&&GetFileAttributesW((dataDir()+L"\\taskbar-hidden").c_str())!=INVALID_FILE_ATTRIBUTES)shell::restore(); return 0; }
  CreateMutexW(0,FALSE,L"BarsmithRunning"); if(GetLastError()==ERROR_ALREADY_EXISTS){ HWND b=running(); if(b){ DWORD pid; GetWindowThreadProcessId(b,&pid); AllowSetForegroundWindow(pid); PostMessageW(b,WM_APP+9,0,0);} return 0; }
  if(!gfx::init()){ MessageBoxW(0,L"Barsmith could not start its graphics. Your Windows taskbar has not been touched.",APP_NAME,MB_ICONERROR); return 1; }
  cfgDefaults(cfg); bool first=!cfgLoad(cfgPath()); if(first){ importWindowsPins(); cfgSave(cfgPath()); } update::arrived();
  wchar_t exe[MAX_PATH]; GetModuleFileNameW(0,exe,MAX_PATH); wstring cl=L"\""+wstring(exe)+L"\" --guard "+std::to_wstring(GetCurrentProcessId()); STARTUPINFOW si={sizeof si}; PROCESS_INFORMATION pi={};
  if(CreateProcessW(exe,&cl[0],0,0,FALSE,CREATE_BREAKAWAY_FROM_JOB,0,0,&si,&pi)||CreateProcessW(exe,&cl[0],0,0,FALSE,0,0,0,&si,&pi)){ CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
  if(!barCreate())return 1; if(c.find(L"--updated")!=wstring::npos){ update::setStatus(wstring(L"Updated to version ")+APP_VER); openSettings(8); } else if(first||c.find(L"--settings")!=wstring::npos)openSettings();
  MSG m; while(GetMessageW(&m,0,0,0)>0){ TranslateMessage(&m); DispatchMessageW(&m); }
  void winrtQuit(); winrtQuit(); spotify::quit(); TerminateProcess(GetCurrentProcess(),0); return 0; // everything is saved and restored by now; do not wait for the icon thread
}
