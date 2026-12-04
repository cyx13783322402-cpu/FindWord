#include <windows.h>
#include <iostream>
#include <string>
#include <functional>

// Intercept OS input so regressions cannot type into a real shell. The launch
// wrapper also provides a deterministic clipboard-race boundary.
HWND foreground=nullptr;
int injected=0;
HWND WINAPI TestForeground(){return foreground;}
UINT WINAPI TestSendInput(UINT count,LPINPUT,int){injected+=count;return count;}
std::function<void()> onLaunch;
BOOL WINAPI TestCreateProcess(LPCWSTR app,LPWSTR cmd,LPSECURITY_ATTRIBUTES process,LPSECURITY_ATTRIBUTES thread,BOOL inherit,DWORD flags,LPVOID env,LPCWSTR cwd,LPSTARTUPINFOW startup,LPPROCESS_INFORMATION info){
 if(onLaunch)onLaunch();
 return CreateProcessW(app,cmd,process,thread,inherit,flags,env,cwd,startup,info);
}
#define GetForegroundWindow TestForeground
#define SendInput TestSendInput
#define CreateProcessW TestCreateProcess
#include "../src/capture.cpp"
#undef CreateProcessW
#undef SendInput
#undef GetForegroundWindow

int wmain(int argc,wchar_t** argv){
 if(argc==6&&std::wstring(argv[1])==L"--uia"){
  struct Wire{int status;RECT bounds{};BOOL hasBounds=FALSE;wchar_t text[513]{};};
  Wire wire{_wtoi(argv[4])};if(wire.status==1)wcscpy_s(wire.text,L"selected");
  if(wire.status==5)Sleep(1000); // Provider hangs: parent must time out safely.
  HANDLE pipe=reinterpret_cast<HANDLE>(_wcstoui64(argv[2],nullptr,10));DWORD sent=0;
  WriteFile(pipe,&wire,sizeof(wire),&sent,nullptr);CloseHandle(pipe);return 0;
 }
 int checks=0,failures=0;
 auto check=[&](bool ok,const char* label){++checks;if(!ok){++failures;std::cerr<<"FAIL "<<label<<'\n';}};
 HWND owner=CreateWindowW(L"STATIC",L"terminal fixture",WS_OVERLAPPED,0,0,10,10,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 foreground=owner;
 auto original=fw::SnapshotClipboard(owner);
 if(!original){std::cerr<<"Existing clipboard cannot be backed up; no changes made\n";return 2;}
 auto put=[&](HWND source,const std::wstring& text){
  if(!OpenClipboard(source))return false;
  size_t bytes=(text.size()+1)*sizeof(wchar_t);auto h=GlobalAlloc(GMEM_MOVEABLE,bytes);
  if(!h){CloseClipboard();return false;}
  auto p=GlobalLock(h);if(!p){GlobalFree(h);CloseClipboard();return false;}
  memcpy(p,text.c_str(),bytes);GlobalUnlock(h);
  bool ok=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,h);if(!ok)GlobalFree(h);CloseClipboard();return ok;
 };
 wchar_t exe[32768]{};GetModuleFileNameW(nullptr,exe,32768);
 check(put(owner,L"hello"),"prepare auto-copy selection");
 for(bool allow:{false,true})for(int status:{0,3}){
  DWORD sequence=GetClipboardSequenceNumber();injected=0;
  auto result=fw::CaptureSelection(owner,{status,0},owner,exe,allow);
  check(result.status==fw::CaptureStatus::Text&&result.text==L"hello","terminal reads its auto-copied word even with keyboard fallback disabled");
  check(!result.usedCopy&&injected==0,"terminal never injects keyboard input");
  check(GetClipboardSequenceNumber()==sequence&&GetClipboardOwner()==owner,"terminal preserves clipboard contents and owner");
 }
 injected=0;
 auto direct=fw::CaptureByCopy(owner,owner);
 check(!direct.usedCopy&&injected==0,"direct copy entry point also protects terminals");
 check(direct.status==fw::CaptureStatus::Text&&direct.text==L"hello","direct entry point uses passive terminal text");
 for(int status:{1,2,4}){
  auto result=fw::CaptureSelection(owner,{status,0},owner,exe,true);
  check(static_cast<int>(result.status)==status,"UIA success, multiple, and protected results take priority");
  check(!result.usedCopy,"UIA result does not trigger keyboard fallback");
 }
 auto unavailable=fw::CaptureSelection(owner,{0,0},owner,L"Z:\\missing-findword-helper.exe",true);
 check(unavailable.text==L"hello"&&!unavailable.usedCopy,"helper launch failure remains passive");
 auto timeout=fw::CaptureSelection(owner,{5,0},owner,exe,true);
 check(timeout.text==L"hello"&&!timeout.usedCopy,"helper timeout remains passive");
 onLaunch=[&]{check(put(owner,L"newer clipboard text"),"concurrent clipboard write");};
 auto race=fw::CaptureSelection(owner,{0,0},owner,exe,true);onLaunch={};
 check(race.status!=fw::CaptureStatus::Text&&!race.usedCopy,"clipboard change during UIA is rejected");
 check(put(GetDesktopWindow(),L"unrelated"),"prepare foreign clipboard owner");
 auto foreign=fw::CaptureSelection(owner,{0,0},owner,exe,true);
 check(foreign.status!=fw::CaptureStatus::Text&&!foreign.usedCopy,"do not translate another application's clipboard");
 check(!foreign.message.empty(),"missing terminal text has actionable feedback");
 check(put(owner,L""),"prepare empty text");
 auto empty=fw::CaptureSelection(owner,{0,0},owner,exe,true);
 check(empty.status==fw::CaptureStatus::NoSelection&&!empty.message.empty(),"empty clipboard is not a successful capture");
 check(put(owner,std::wstring(513,L'x')),"prepare oversized text");
 auto large=fw::CaptureSelection(owner,{0,0},owner,exe,true);
 check(large.status==fw::CaptureStatus::Multiple,"oversized clipboard is rejected");
 foreground=nullptr;
 auto switched=fw::CaptureSelection(owner,{0,0},owner,exe,true);
 check(switched.status!=fw::CaptureStatus::Text&&!switched.usedCopy,"changed foreground prevents terminal read");
 check(injected==0,"all terminal failure paths inject zero keys");
 check(fw::RestoreClipboard(owner,*original,GetClipboardSequenceNumber(),GetClipboardOwner()),"restore original clipboard");
 DestroyWindow(owner);std::cout<<checks-failures<<'/'<<checks<<" PASS\n";return failures?1:0;
}
