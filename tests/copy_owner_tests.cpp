#include <windows.h>
#include <iostream>
#include <thread>
#include <string>
#include "capture.h"

HWND host=nullptr,edit=nullptr,broker=nullptr;
WNDPROC originalEdit=nullptr;int failures=0,checks=0;
void check(bool ok,const char* name){++checks;if(!ok){++failures;std::cerr<<"FAIL "<<name<<'\n';}}
bool openClipboard(HWND owner){for(int i=0;i<40;++i){if(OpenClipboard(owner))return true;Sleep(5);}return false;}
bool writeText(HWND owner,const wchar_t* text,DWORD expected=0,HWND expectedOwner=nullptr){
 if(!openClipboard(owner))return false;
 if(expected&&(GetClipboardSequenceNumber()!=expected||GetClipboardOwner()!=expectedOwner)){CloseClipboard();return false;}
 size_t bytes=(wcslen(text)+1)*sizeof(wchar_t);auto data=GlobalAlloc(GMEM_MOVEABLE,bytes);
 auto p=data?GlobalLock(data):nullptr;if(!p){if(data)GlobalFree(data);CloseClipboard();return false;}
 memcpy(p,text,bytes);GlobalUnlock(data);bool ok=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,data);
 if(!ok)GlobalFree(data);CloseClipboard();return ok;
}
std::wstring readText(){
 if(!openClipboard(nullptr))return {};
 auto data=GetClipboardData(CF_UNICODETEXT);auto p=data?static_cast<const wchar_t*>(GlobalLock(data)):nullptr;
 std::wstring text=p?p:L"";if(p)GlobalUnlock(data);CloseClipboard();return text;
}
LRESULT CALLBACK EditProc(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_COPY&&broker){SendMessageW(broker,WM_COPY,0,0);return 0;}
 return CallWindowProcW(originalEdit,w,m,a,b);
}
LRESULT CALLBACK BrokerProc(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_COPY){writeText(w,L"hello");return 0;}
 if(m==WM_CLOSE){DestroyWindow(w);return 0;}
 if(m==WM_DESTROY){PostQuitMessage(0);return 0;}
 return DefWindowProcW(w,m,a,b);
}
LRESULT CALLBACK HostProc(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_SETFOCUS){SetFocus(edit);return 0;}
 if(m==WM_DESTROY){PostQuitMessage(0);return 0;}
 return DefWindowProcW(w,m,a,b);
}
HWND findBroker(HWND parent,DWORD pid){
 struct Search{DWORD pid;HWND found;};Search search{pid,nullptr};
 auto callback=[](HWND w,LPARAM arg)->BOOL{auto s=reinterpret_cast<Search*>(arg);DWORD p=0;GetWindowThreadProcessId(w,&p);wchar_t name[64]{};GetClassNameW(w,name,64);if(p==s->pid&&wcscmp(name,L"FindWord.CopyBroker")==0){s->found=w;return FALSE;}return TRUE;};
 if(parent)EnumChildWindows(parent,callback,reinterpret_cast<LPARAM>(&search));else EnumWindows(callback,reinterpret_cast<LPARAM>(&search));
 return search.found;
}
void tests(){
 auto original=fw::SnapshotClipboard(host);
 if(!original){check(false,"safely snapshot existing clipboard");PostMessageW(host,WM_CLOSE,0,0);return;}
 HWND expectedOwner=GetClipboardOwner();
 wchar_t exe[32768]{};GetModuleFileNameW(nullptr,exe,32768);
 for(bool embedded:{true,false}){
  bool prepared=writeText(host,L"original clipboard",original->sequence,expectedOwner);check(prepared,"set pre-query clipboard");if(!prepared)break;
  DWORD fixtureSequence=GetClipboardSequenceNumber();
  std::wstring command=L"\""+std::wstring(exe)+L"\" --broker "+std::to_wstring(embedded?reinterpret_cast<UINT_PTR>(host):0);
  STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION child{};
  bool launched=CreateProcessW(exe,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&child)!=FALSE;
  check(launched,"launch isolated clipboard broker");if(!launched){fw::RestoreClipboard(host,*original,fixtureSequence,host);break;}
  for(int i=0;i<200&&!broker;++i){broker=findBroker(embedded?host:nullptr,child.dwProcessId);Sleep(10);}
  check(broker!=nullptr,"broker ready");
  SetWindowPos(host,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW);
  SetForegroundWindow(host);RECT r;GetWindowRect(edit,&r);SetCursorPos(r.left+20,r.top+10);
  INPUT mouse[2]{};mouse[0].type=mouse[1].type=INPUT_MOUSE;mouse[0].mi.dwFlags=MOUSEEVENTF_LEFTDOWN;mouse[1].mi.dwFlags=MOUSEEVENTF_LEFTUP;SendInput(2,mouse,sizeof(INPUT));Sleep(100);
  SendMessageW(edit,EM_SETSEL,0,5);check(GetForegroundWindow()==host,"host is foreground");
  auto result=fw::CaptureByCopy(host,host);
  if(embedded){
   check(result.status==fw::CaptureStatus::Text&&result.text==L"hello","embedded PDF process may supply copied selection");
   check(readText()==L"original clipboard","embedded PDF copy restores original clipboard");
  }else{
   check(result.status!=fw::CaptureStatus::Text,"unrelated process using same executable is rejected");
   check(result.message.find(L"其他剪贴板写入")!=std::wstring::npos,"unrelated clipboard owner warning remains");
   check(readText()==L"hello","unrelated new copy is not overwritten");
  }
  DWORD ownerPid=0;HWND current=GetClipboardOwner();GetWindowThreadProcessId(current,&ownerPid);
  bool safe=ownerPid==GetCurrentProcessId()||ownerPid==child.dwProcessId;
  bool restored=safe&&fw::RestoreClipboard(host,*original,GetClipboardSequenceNumber(),current);
  if(restored){original=fw::SnapshotClipboard(host);expectedOwner=GetClipboardOwner();}
  if(broker)PostMessageW(broker,WM_CLOSE,0,0);
  if(WaitForSingleObject(child.hProcess,3000)!=WAIT_OBJECT_0)TerminateProcess(child.hProcess,1);
  CloseHandle(child.hThread);CloseHandle(child.hProcess);broker=nullptr;if(!restored||!original)break;
 }
 std::cout<<checks-failures<<'/'<<checks<<" PASS\n";PostMessageW(host,WM_CLOSE,0,0);
}
int wmain(int argc,wchar_t** argv){
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
 if(argc==3&&std::wstring(argv[1])==L"--broker"){
  auto parent=reinterpret_cast<HWND>(_wcstoui64(argv[2],nullptr,10));cls.lpszClassName=L"FindWord.CopyBroker";cls.lpfnWndProc=BrokerProc;RegisterClassW(&cls);
  CreateWindowW(cls.lpszClassName,L"copy broker",parent?WS_CHILD|WS_VISIBLE:WS_OVERLAPPED,500,150,1,1,parent,nullptr,cls.hInstance,nullptr);
  MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0)DispatchMessageW(&msg);return 0;
 }
 cls.lpszClassName=L"FindWord.CopyOwnerTest";cls.lpfnWndProc=HostProc;RegisterClassW(&cls);
 host=CreateWindowW(cls.lpszClassName,L"FindWord PDF copy owner fixture",WS_OVERLAPPEDWINDOW,40,40,600,250,nullptr,nullptr,cls.hInstance,nullptr);
 edit=CreateWindowW(L"EDIT",L"hello",WS_CHILD|WS_VISIBLE|ES_MULTILINE,20,20,400,100,host,nullptr,cls.hInstance,nullptr);
 originalEdit=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(edit,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(EditProc)));
 ShowWindow(host,SW_SHOW);std::thread worker(tests);MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}worker.join();return failures?1:0;
}
