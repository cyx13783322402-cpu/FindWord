#include "capture.h"
#include <iostream>

int wmain(int argc,wchar_t** argv){
 if(argc==6&&std::wstring(argv[1])==L"--uia"){
  struct Wire{int status;RECT bounds{};BOOL hasBounds=FALSE;wchar_t text[513]{};};
  Wire wire{_wtoi(argv[4])};DWORD sent=0;
  HANDLE pipe=reinterpret_cast<HANDLE>(_wcstoui64(argv[2],nullptr,10));
  WriteFile(pipe,&wire,sizeof(wire),&sent,nullptr);CloseHandle(pipe);return 0;
 }
 wchar_t exe[32768]{};GetModuleFileNameW(nullptr,exe,32768);int failures=0,checks=0;
 auto check=[&](bool ok,const char* msg){++checks;if(!ok){++failures;std::cerr<<"FAIL "<<msg<<'\n';}};
 DWORD sequence=GetClipboardSequenceNumber();
 for(int repeat=0;repeat<3;++repeat){
  // Invalid target prevents SendInput and clipboard changes while exercising dispatch.
  auto result=fw::CaptureSelection(nullptr,{3,0},nullptr,exe,true);
  check(result.usedCopy,"empty UIA selection must attempt fallback on every request");
 }
 for(int status:{0,2,3,4}){
  auto off=fw::CaptureSelection(nullptr,{status,0},nullptr,exe,false);
  check(!off.usedCopy,"disabled fallback must not copy");
  auto on=fw::CaptureSelection(nullptr,{status,0},nullptr,exe,true);
  check(on.usedCopy==(status==0||status==3),"fallback only for unavailable or empty UIA");
 }
 check(sequence==GetClipboardSequenceNumber(),"policy tests preserve clipboard");
 std::cout<<checks-failures<<'/'<<checks<<" PASS\n";return failures?1:0;
}
