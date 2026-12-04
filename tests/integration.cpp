#include <windows.h>
#include <shellapi.h>
#include <commctrl.h>
#include <iostream>
#include <fstream>
#include <thread>
#include <chrono>
#include "core.h"
#include "capture.h"
#include "startup.h"
#include "bitmap_clipboard_guard.h"

int fails=0,checks=0;
HWND fixture=nullptr,edit=nullptr;DWORD uiThread=0,appPid=0;std::filesystem::path testedExe=L"build/release/FindWord-integration.exe";
HWND appWindow(const wchar_t* name){struct Search{DWORD pid;const wchar_t* name;HWND found;};Search search{appPid,name,nullptr};EnumWindows([](HWND w,LPARAM p)->BOOL{auto s=reinterpret_cast<Search*>(p);DWORD pid;GetWindowThreadProcessId(w,&pid);wchar_t cls[128]{};GetClassNameW(w,cls,128);if(pid==s->pid&&wcscmp(cls,s->name)==0){s->found=w;return FALSE;}return TRUE;},reinterpret_cast<LPARAM>(&search));return search.found;}
void check(bool ok,const char* label){++checks;if(!ok){++fails;std::cerr<<"FAIL "<<label<<"\n";}}
LRESULT CALLBACK HostProc(HWND w,UINT m,WPARAM a,LPARAM b){if(m==WM_CREATE){edit=CreateWindowW(L"EDIT",L"hello two words",WS_CHILD|WS_VISIBLE|ES_MULTILINE,15,15,450,130,w,nullptr,GetModuleHandleW(nullptr),nullptr);return 0;}if(m==WM_SETFOCUS){SetFocus(edit);return 0;}if(m==WM_DESTROY){PostQuitMessage(0);return 0;}return DefWindowProcW(w,m,a,b);}
HWND popup(){auto w=appWindow(L"FindWord.Popup");return w&&IsWindowVisible(w)?w:nullptr;}
bool waitPopup(bool visible,int ms=1500){for(int i=0;i<ms/10;++i){if((popup()!=nullptr)==visible)return true;Sleep(10);}return false;}
void press(WORD key){INPUT in[2]{};in[0].type=in[1].type=INPUT_KEYBOARD;in[0].ki.wVk=in[1].ki.wVk=key;in[1].ki.dwFlags=KEYEVENTF_KEYUP;if(SendInput(2,in,sizeof(INPUT))!=2)std::cerr<<"SendInput failed "<<GetLastError()<<"\n";}
void queryKey(){INPUT in[8]{};WORD keys[8]={VK_CONTROL,VK_MENU,VK_SHIFT,VK_F9,VK_F9,VK_SHIFT,VK_MENU,VK_CONTROL};for(int i=0;i<8;++i){in[i].type=INPUT_KEYBOARD;in[i].ki.wVk=keys[i];if(i>=4)in[i].ki.dwFlags=KEYEVENTF_KEYUP;}SendInput(8,in,sizeof(INPUT));}
void focus(){ShowWindow(fixture,SW_SHOWNORMAL);SetWindowPos(fixture,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE);RECT r;GetWindowRect(fixture,&r);SetCursorPos(r.left+35,r.top+85);INPUT click[2]{};click[0].type=click[1].type=INPUT_MOUSE;click[0].mi.dwFlags=MOUSEEVENTF_LEFTDOWN;click[1].mi.dwFlags=MOUSEEVENTF_LEFTUP;SendInput(2,click,sizeof(INPUT));Sleep(100);AttachThreadInput(GetCurrentThreadId(),uiThread,TRUE);SetFocus(edit);AttachThreadInput(GetCurrentThreadId(),uiThread,FALSE);}
void tests(){
 using namespace fw;
 StartupRegistration testStartup;testStartup.Set(false,L"");
 auto root=std::filesystem::absolute(L"build/integration-data");std::filesystem::create_directories(root);auto csv=root/L"fixture.csv";
 {std::ofstream f(csv);f<<"word,translation,phonetic,pos\nhello,你好,həˈləʊ,int.\n";}Dictionary::Import(csv,root/L"dictionary.db");
 WritePrivateProfileStringW(L"settings",L"hotkey",L"1912",(root/L"settings.ini").c_str());
 BitmapClipboardGuard imageClipboard(fixture);
 auto original=SnapshotClipboard(fixture);if(!original)std::cout<<"NOTE unsupported clipboard preserved; copy success checks skipped\n";
 auto restoreOriginal=[&]{
  if(!original)return;
  DWORD sequence=GetClipboardSequenceNumber(),pid=0;HWND current=GetClipboardOwner();GetWindowThreadProcessId(current,&pid);
  if((pid==GetCurrentProcessId()||pid==appPid)&&RestoreClipboard(fixture,*original,sequence,current))original=SnapshotClipboard(fixture);
 };
 auto exe=std::filesystem::absolute(testedExe).wstring();std::wstring cmd=L"\""+exe+L"\" --data-dir \""+root.wstring()+L"\"";STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION pi{};
 check(CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi)!=FALSE,"launch desktop EXE");
 if(!pi.hProcess){PostMessageW(fixture,WM_CLOSE,0,0);return;}appPid=pi.dwProcessId;WaitForInputIdle(pi.hProcess,2000);Sleep(200);
 focus();SendMessageW(edit,EM_SETSEL,0,5);HWND before=GetForegroundWindow();check(before==fixture,"fixture foreground");
 {
  SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};HANDLE read=nullptr,write=nullptr;CreatePipe(&read,&write,&sa,0);SetHandleInformation(read,HANDLE_FLAG_INHERIT,0);
  std::wstring probe=L"\""+exe+L"\" --uia "+std::to_wstring(reinterpret_cast<UINT_PTR>(write))+L" "+std::to_wstring(reinterpret_cast<UINT_PTR>(fixture))+L" 80 100";
  PROCESS_INFORMATION child{};auto begin=std::chrono::steady_clock::now();
  if(CreateProcessW(exe.c_str(),probe.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&child)){
   CloseHandle(write);write=nullptr;DWORD wait=WaitForSingleObject(child.hProcess,5000);int status=-1;DWORD got=0;
   if(wait==WAIT_OBJECT_0)ReadFile(read,&status,sizeof(status),&got,nullptr);else TerminateProcess(child.hProcess,1);
   std::cout<<"UIA diagnostic status "<<status<<" ms "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count()<<"\n";
   CloseHandle(child.hThread);CloseHandle(child.hProcess);
  }
  if(write)CloseHandle(write);CloseHandle(read);
 }
 if(auto settings=appWindow(L"FindWord.Settings")){wchar_t s[1024]{};GetWindowTextW(GetDlgItem(settings,105),s,1024);std::wcout<<L"settings status "<<s<<L"\n";}
 auto direct=CaptureSelection(fixture,{80,100},fixture,exe);std::cout<<"direct capture status "<<static_cast<int>(direct.status)<<" text-length "<<direct.text.size()<<" copy "<<direct.usedCopy<<"\n";
 auto start=std::chrono::steady_clock::now();queryKey();
 check(waitPopup(true),"configured global shortcut shows definition");auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();std::cout<<"Hotkey-to-visible-ms "<<elapsed<<"\n";
 auto pop=popup();wchar_t caption[1024]{};if(pop)GetWindowTextW(pop,caption,1024);check(std::wstring(caption).find(L"你好")!=std::wstring::npos,"Chinese definition displayed");check(GetForegroundWindow()==before,"popup does not steal foreground");
 press(VK_ESCAPE);check(waitPopup(false),"Esc closes popup");
 for(int repeat=0;repeat<3;++repeat){
  press(VK_ESCAPE);check(waitPopup(false),"close previous popup before repeated capture");
  DWORD selectionStart=0,selectionEnd=0;SendMessageW(edit,EM_GETSEL,reinterpret_cast<WPARAM>(&selectionStart),reinterpret_cast<LPARAM>(&selectionEnd));
  std::cout<<"repeat "<<repeat<<" selection "<<selectionStart<<".."<<selectionEnd<<" foreground "<<(GetForegroundWindow()==fixture)<<"\n";
  queryKey();check(waitPopup(true,3000),"repeated query shows popup");
  caption[0]=0;if(auto p=popup())GetWindowTextW(p,caption,1024);
  if(std::wstring(caption).find(L"你好")==std::wstring::npos)std::cerr<<"repeat "<<repeat<<" popup: "<<Utf8(caption)<<"\n";
  check(std::wstring(caption).find(L"你好")!=std::wstring::npos,"repeated query keeps definition");
 }
 press(VK_ESCAPE);waitPopup(false);
 // A provider may report an empty UIA selection despite copyable text.
 wchar_t helper[32768]{};GetModuleFileNameW(nullptr,helper,32768);
 // Real screenshot clipboard + real Ctrl+C fallback, including restoration.
 if(original){
  const DWORD pixel=0x00112233;auto image=CreateBitmap(1,1,1,32,&pixel);
  bool opened=false;for(int i=0;i<40&&!opened;++i){opened=OpenClipboard(fixture)!=FALSE;if(!opened)Sleep(5);}
  bool placed=false;if(opened){EmptyClipboard();placed=SetClipboardData(CF_BITMAP,image)!=nullptr;CloseClipboard();}if(!placed&&image)DeleteObject(image);
  check(placed,"prepare screenshot clipboard for real copy fallback");
  auto captured=CaptureSelection(fixture,{3,0},fixture,helper,true);
  check(captured.usedCopy&&captured.status==CaptureStatus::Text&&captured.text==L"hello","copy fallback works with original screenshot clipboard");
  check(IsClipboardFormatAvailable(CF_BITMAP)!=FALSE,"real copy fallback restores screenshot format");
  restoreOriginal();
 }
 for(int repeat=0;repeat<3;++repeat){
  auto captured=CaptureSelection(fixture,{3,0},fixture,helper,true);
  check(captured.usedCopy,"empty UIA selection attempts fallback on every request");if(original)check(captured.status==CaptureStatus::Text&&captured.text==L"hello","copy fallback reads current selection");
 }
 auto disabled=CaptureSelection(fixture,{3,0},fixture,helper,false);
 check(!disabled.usedCopy&&disabled.status==CaptureStatus::NoSelection,"disabled fallback never copies");
 for(int status:{2,4}){
  auto captured=CaptureSelection(fixture,{status,0},fixture,helper,true);
  check(!captured.usedCopy&&static_cast<int>(captured.status)==status,"protected and multiple selections never copy");
 }
 SendMessageW(edit,EM_SETSEL,0,15);queryKey();check(waitPopup(true),"multiple word prompt appears");if(auto p=popup()){GetWindowTextW(p,caption,1024);check(std::wstring(caption).find(L"请只选择")!=std::wstring::npos,"multiple words rejected");}else check(false,"multiple words rejected");press(VK_ESCAPE);waitPopup(false);
 SendMessageW(edit,EM_SETSEL,0,0);queryKey();check(waitPopup(true),"empty selection prompt appears");if(auto p=popup()){GetWindowTextW(p,caption,1024);check((std::wstring(caption).find(L"未获取")!=std::wstring::npos||std::wstring(caption).find(L"无法安全")!=std::wstring::npos),"empty selection rejected");}else check(false,"empty selection rejected");press(VK_ESCAPE);waitPopup(false);
 SendMessageW(edit,WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"unlisted"));SendMessageW(edit,EM_SETSEL,0,8);queryKey();check(waitPopup(true),"missing word prompt appears");if(auto p=popup()){GetWindowTextW(p,caption,1024);check(std::wstring(caption).find(L"词库未收录")!=std::wstring::npos,"missing word rejected");}else check(false,"missing word rejected");
 // Real mouse input outside the popup; allow original app to receive it.
 RECT host;GetWindowRect(fixture,&host);SetCursorPos(host.left+30,host.top+80);INPUT click[2]{};click[0].type=click[1].type=INPUT_MOUSE;click[0].mi.dwFlags=MOUSEEVENTF_LEFTDOWN;click[1].mi.dwFlags=MOUSEEVENTF_LEFTUP;SendInput(2,click,sizeof(INPUT));check(waitPopup(false),"outside click closes popup");
 auto control=appWindow(L"FindWord.Control");
 PostMessageW(control,WM_APP+1,0,NIN_SELECT);Sleep(200);
 auto settings=appWindow(L"FindWord.Settings");check(settings!=nullptr,"open settings from tray message");
 if(settings){
  check(GetDlgItem(settings,111)!=nullptr,"startup checkbox exists");
  PostMessageW(settings,WM_COMMAND,101,0);Sleep(400);
  auto picker=appWindow(L"#32770");check(picker!=nullptr,"import picker opens");
  if(picker){focus();SendMessageW(edit,EM_SETSEL,0,8);PostMessageW(control,WM_HOTKEY,1,0);Sleep(600);
   check(!popup(),"query blocked while import picker active");
   check(!IsWindowEnabled(GetDlgItem(settings,101)),"import controls guarded during picker");
   PostMessageW(picker,WM_COMMAND,IDCANCEL,0);
   for(int wait=0;wait<300&&!IsWindowEnabled(GetDlgItem(settings,101));++wait)Sleep(10);
   check(IsWindowEnabled(GetDlgItem(settings,101)),"cancel picker restores controls");
  }
  check(RegisterHotKey(nullptr,77,MOD_CONTROL|MOD_ALT|MOD_SHIFT,VK_F7)!=FALSE,"reserve conflict shortcut");
  SendDlgItemMessageW(settings,103,HKM_SETHOTKEY,1910,0);PostMessageW(settings,WM_COMMAND,104,0);Sleep(200);
  auto conflict=appWindow(L"#32770");check(conflict!=nullptr,"hotkey conflict dialog appears");
  check(GetPrivateProfileIntW(L"settings",L"hotkey",0,(root/L"settings.ini").c_str())==1912,"conflict preserves saved hotkey");
  if(conflict){PostMessageW(conflict,WM_COMMAND,IDOK,0);Sleep(150);}UnregisterHotKey(nullptr,77);
  SendDlgItemMessageW(settings,103,HKM_SETHOTKEY,1909,0);PostMessageW(settings,WM_COMMAND,104,0);Sleep(200);
  check(GetPrivateProfileIntW(L"settings",L"hotkey",0,(root/L"settings.ini").c_str())==1909,"new hotkey persisted");
  wchar_t saved[256]{};GetDlgItemTextW(settings,105,saved,256);check(std::wstring(saved).find(L"设置已保存")!=std::wstring::npos,"settings save feedback");
  SendDlgItemMessageW(settings,111,BM_SETCHECK,BST_CHECKED,0);SendMessageW(settings,WM_COMMAND,104,0);
  check(testStartup.Read()==StartupCommand(exe,root.wstring()),"startup checkbox saves exact executable and data directory");
  SendMessageW(settings,WM_CLOSE,0,0);SendMessageW(control,WM_APP+1,0,NIN_SELECT);
  check(SendDlgItemMessageW(settings,111,BM_GETCHECK,0,0)==BST_CHECKED,"settings reopens with actual startup state");
  SendDlgItemMessageW(settings,111,BM_SETCHECK,BST_UNCHECKED,0);SendMessageW(settings,WM_COMMAND,104,0);
  check(testStartup.Read().empty(),"startup checkbox removes isolated startup value");
  auto ini=root/L"settings.ini";DWORD attributes=GetFileAttributesW(ini.c_str());
  check(SetFileAttributesW(ini.c_str(),attributes|FILE_ATTRIBUTE_READONLY)!=FALSE,"make test config read-only");
  SendDlgItemMessageW(settings,107,BM_SETCHECK,BST_UNCHECKED,0);SendMessageW(settings,WM_COMMAND,104,0);
  GetDlgItemTextW(settings,105,saved,256);check(std::wstring(saved).find(L"保存失败")!=std::wstring::npos,"config write failure is visible");
  SetFileAttributesW(ini.c_str(),attributes);
  SendDlgItemMessageW(settings,107,BM_SETCHECK,BST_CHECKED,0);SendMessageW(settings,WM_COMMAND,104,0);
 }
 restoreOriginal();
 if(control)PostMessageW(control,WM_CLOSE,0,0);
 if(WaitForSingleObject(pi.hProcess,2000)!=WAIT_OBJECT_0){check(false,"graceful process exit");TerminateProcess(pi.hProcess,1);}else check(true,"graceful process exit");CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
 std::filesystem::remove(csv);
 pi={};cmd=L"\""+exe+L"\" --data-dir \""+root.wstring()+L"\"";
 check(CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi)!=FALSE,"restart without original CSV");
 if(pi.hProcess){
  appPid=pi.dwProcessId;WaitForInputIdle(pi.hProcess,2000);Sleep(200);
  focus();SendMessageW(edit,WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"hello"));SendMessageW(edit,EM_SETSEL,0,5);
  PostMessageW(appWindow(L"FindWord.Control"),WM_HOTKEY,1,0);
  check(waitPopup(true),"query after restart");caption[0]=0;if(auto p=popup())GetWindowTextW(p,caption,1024);
  check(std::wstring(caption).find(L"你好")!=std::wstring::npos,"persisted dictionary survives restart and deleted CSV");
  restoreOriginal();
  PostMessageW(appWindow(L"FindWord.Control"),WM_CLOSE,0,0);
  if(WaitForSingleObject(pi.hProcess,2000)!=WAIT_OBJECT_0){check(false,"restart exits cleanly");TerminateProcess(pi.hProcess,1);}
  CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
 }
 check(imageClipboard.Restore(),"restore original image clipboard");
 std::cout<<checks-fails<<"/"<<checks<<" PASS\n";PostMessageW(fixture,WM_CLOSE,0,0);
}
int wmain(int argc,wchar_t** argv){if(argc==6&&std::wstring(argv[1])==L"--uia"){struct Wire{int status;RECT bounds{};BOOL hasBounds=FALSE;wchar_t text[513]{};};Wire wire{_wtoi(argv[4])};DWORD sent=0;HANDLE pipe=reinterpret_cast<HANDLE>(_wcstoui64(argv[2],nullptr,10));WriteFile(pipe,&wire,sizeof(wire),&sent,nullptr);CloseHandle(pipe);return 0;}if(argc>1){std::cerr<<"Use the isolated integration build; EXE overrides are disabled.\n";return 2;}SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);uiThread=GetCurrentThreadId();WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=L"FindWord.TestHost";cls.lpfnWndProc=HostProc;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&cls);fixture=CreateWindowW(cls.lpszClassName,L"FindWord integration fixture",WS_OVERLAPPEDWINDOW,40,40,520,240,nullptr,nullptr,cls.hInstance,nullptr);ShowWindow(fixture,SW_SHOW);std::thread worker(tests);MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}worker.join();return fails?1:0;}



