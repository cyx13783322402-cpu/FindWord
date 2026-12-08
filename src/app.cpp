#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <filesystem>
#include <thread>
#include <memory>
#include <vector>
#include <algorithm>
#include "core.h"
#include "capture.h"
#include "popup.h"
#include "settings_view.h"
#include "startup.h"
#include "editorial.h"

using std::min;
using std::max;

namespace {
constexpr UINT TrayMessage=WM_APP+1,DoneMessage=WM_APP+2,ProgressMessage=WM_APP+3,MouseLookupMessage=WM_APP+4;
using namespace fw::settings;
struct Result {bool imported=false;std::wstring title,meta,body,source,lemma,phonetic,pos;fw::ImportStats stats;POINT mouse{};RECT bounds{};bool hasBounds=false,prompt=true;HWND target=nullptr;};
struct Application {
 HINSTANCE instance;HWND control=nullptr,settings=nullptr;HANDLE mutex=nullptr;NOTIFYICONDATAW tray{};UINT taskbarCreated=0;
 std::filesystem::path directory,database,config;std::wstring exe,source,status;WORD hotkey=VK_F2;bool copy=true,busy=false,closing=false;int registeredId=0;std::thread worker;std::unique_ptr<fw::Popup> popup;
 std::unique_ptr<fw::SettingsView> view;size_t entryCount=0;bool importing=false;int importProgress=0;fw::StatusTone statusTone=fw::StatusTone::Neutral;
 UINT mouseButton=0;
 HHOOK mouseHook=nullptr;
 inline static Application* mouseHookOwner=nullptr;
 UINT heldMouseButtons=0;
 HWND pendingMouseTarget=nullptr;
 POINT pendingMousePoint{};
 Application(HINSTANCE i):instance(i){}
 ~Application(){removeMouseHook();if(worker.joinable())worker.join();popup.reset();view.reset();if(mutex)CloseHandle(mutex);}
 int px(int v)const{return MulDiv(v,settings?static_cast<int>(GetDpiForWindow(settings)):96,96);}
 void balloon(const std::wstring& message){tray.uFlags=NIF_INFO;wcscpy_s(tray.szInfoTitle,L"FindWord");wcsncpy_s(tray.szInfo,message.c_str(),_TRUNCATE);tray.dwInfoFlags=NIIF_INFO;Shell_NotifyIconW(NIM_MODIFY,&tray);tray.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;}
 void addTray(){tray.cbSize=sizeof(tray);tray.hWnd=control;tray.uID=1;tray.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;tray.uCallbackMessage=TrayMessage;tray.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));if(!tray.hIcon)tray.hIcon=LoadIconW(nullptr,IDI_APPLICATION);wcscpy_s(tray.szTip,L"FindWord · 离线英汉查词");Shell_NotifyIconW(NIM_ADD,&tray);tray.uVersion=NOTIFYICON_VERSION_4;Shell_NotifyIconW(NIM_SETVERSION,&tray);}
 bool registerKey(WORD value){UINT mods=MOD_NOREPEAT;BYTE f=HIBYTE(value);if(f&HOTKEYF_CONTROL)mods|=MOD_CONTROL;if(f&HOTKEYF_ALT)mods|=MOD_ALT;if(f&HOTKEYF_SHIFT)mods|=MOD_SHIFT;int next=registeredId==1?2:1;
  if(!RegisterHotKey(control,next,mods,LOBYTE(value)))return false;if(registeredId)UnregisterHotKey(control,registeredId);registeredId=next;hotkey=value;return true;}
 // The low-level hook runs on the message-loop thread. Only queue the lookup here.
 static LRESULT CALLBACK MouseProc(int code,WPARAM message,LPARAM data){
  if(code==HC_ACTION&&mouseHookOwner&&(message==WM_XBUTTONDOWN||message==WM_XBUTTONUP)){
   const auto& event=*reinterpret_cast<const MSLLHOOKSTRUCT*>(data);
   if(mouseHookOwner->handleMouseButton(message,HIWORD(event.mouseData),event.pt))return 1;
  }
  return CallNextHookEx(nullptr,code,message,data);
 }
 bool handleMouseButton(WPARAM message,UINT button,POINT point){
  if(button!=XBUTTON1&&button!=XBUTTON2)return false;
  if(message==WM_XBUTTONUP){
   if(!(heldMouseButtons&button))return false;
   heldMouseButtons&=~button;
   releaseUnusedMouseHook();
   return true;
  }
  if(heldMouseButtons&button)return true;
  if(button!=mouseButton||closing)return false;
  HWND target=GetForegroundWindow();
  DWORD pid=0;
  if(!GetWindowThreadProcessId(target,&pid)||pid==GetCurrentProcessId())return false;
  // Keep a second click during lookup from navigating away from the selected word.
  if(!busy&&!pendingMouseTarget){
   if(!PostMessageW(control,MouseLookupMessage,0,0))return false;
   pendingMouseTarget=target;
   pendingMousePoint=point;
  }
  heldMouseButtons|=button;
  return true;
 }
 bool prepareMouseHook(UINT button){
  if(!button||mouseHook)return true;
  mouseHook=SetWindowsHookExW(WH_MOUSE_LL,MouseProc,instance,0);
  if(!mouseHook)return false;
  mouseHookOwner=this;
  return true;
 }
 void removeMouseHook(){
  if(mouseHook){UnhookWindowsHookEx(mouseHook);mouseHook=nullptr;mouseHookOwner=nullptr;}
 }
 void releaseUnusedMouseHook(){
  // If the binding changed mid-click, consume the matching release before unhooking.
  if(!mouseButton&&!heldMouseButtons)removeMouseHook();
 }
 bool persist(){bool keySaved=WritePrivateProfileStringW(L"settings",L"hotkey",std::to_wstring(hotkey).c_str(),config.c_str())!=FALSE;bool copySaved=WritePrivateProfileStringW(L"settings",L"copyFallback",copy?L"1":L"0",config.c_str())!=FALSE;bool sourceSaved=WritePrivateProfileStringW(L"dictionary",L"source",source.c_str(),config.c_str())!=FALSE;
  bool mouseSaved=WritePrivateProfileStringW(L"settings",L"mouseButton",std::to_wstring(mouseButton).c_str(),config.c_str())!=FALSE;
  return keySaved&&copySaved&&sourceSaved&&mouseSaved;}
 void refresh(){if(view)view->Update({source,status,entryCount,std::filesystem::exists(database),busy,importing,importProgress,statusTone,database.wstring()});}
 void layout(){
  if(view)view->Layout();
 }
 void showSettings(){popup->Hide();if(!settings){settings=CreateWindowExW(WS_EX_APPWINDOW,L"FindWord.Settings",L"FindWord · 词库与快捷键",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_CLIPCHILDREN,180,100,650,620,control,nullptr,instance,this);
  fw::editorial::ApplyEditorialWindowFrame(settings,true);
  view=std::make_unique<fw::SettingsView>(settings,instance);
  RECT r{0,0,px(fw::SettingsView::Width),px(fw::SettingsView::Height)};AdjustWindowRectExForDpi(&r,GetWindowLongW(settings,GWL_STYLE),FALSE,GetWindowLongW(settings,GWL_EXSTYLE),GetDpiForWindow(settings));SetWindowPos(settings,nullptr,0,0,r.right-r.left,r.bottom-r.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);layout();}
  bool startupKnown=true;
  try{SendDlgItemMessageW(settings,StartupId,BM_SETCHECK,fw::StartupRegistration().Read().empty()?BST_UNCHECKED:BST_CHECKED,0);}
  catch(const std::exception& e){startupKnown=false;status=fw::Wide(e.what());statusTone=fw::StatusTone::Error;}
  SendDlgItemMessageW(settings,MouseButtonId,CB_SETCURSEL,mouseButton,0);
  SendMessageW(GetDlgItem(settings,HotkeyId),HKM_SETHOTKEY,hotkey,0);SendMessageW(GetDlgItem(settings,CopyId),BM_SETCHECK,copy?BST_CHECKED:BST_UNCHECKED,0);refresh();EnableWindow(GetDlgItem(settings,StartupId),startupKnown&&!busy);ShowWindow(settings,SW_SHOWNORMAL);SetForegroundWindow(settings);
 }
 void import(){if(busy)return;wchar_t path[32768]{};OPENFILENAMEW file{sizeof(file)};file.hwndOwner=settings;file.lpstrFilter=L"UTF-8 CSV 词库\0*.csv\0所有文件\0*.*\0\0";file.lpstrFile=path;file.nMaxFile=32768;file.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;busy=true;refresh();BOOL selectedFile=GetOpenFileNameW(&file);busy=false;if(closing){quit();return;}if(!selectedFile){refresh();return;}
  busy=true;importing=true;importProgress=0;statusTone=fw::StatusTone::Neutral;status=L"正在导入词库并建立索引… 0%";refresh();popup->Hide();std::filesystem::path selected(path);worker=std::thread([this,selected]{auto result=std::make_unique<Result>();result->imported=true;result->source=selected.wstring();try{result->stats=fw::Dictionary::Import(selected,database,[this](int percent){PostMessageW(control,ProgressMessage,static_cast<WPARAM>(percent),0);});result->title=L"导入成功";result->body=L"已保存 "+std::to_wstring(result->stats.entries)+L" 个词条，下次启动自动加载。";}catch(const std::exception& e){result->title=L"导入失败";result->body=fw::Wide(e.what());result->source.clear();}PostMessageW(control,DoneMessage,0,reinterpret_cast<LPARAM>(result.release()));});
 }
 void keyboardQuery(){POINT mouse{};GetCursorPos(&mouse);query(GetForegroundWindow(),mouse);}
 void mouseQuery(){
  HWND target=pendingMouseTarget;
  pendingMouseTarget=nullptr;
  if(target&&target==GetForegroundWindow())query(target,pendingMousePoint);
 }
 void query(HWND target,POINT mouse){if(busy||closing)return;popup->Hide();if(!target||target==settings||target==control)return;busy=true;refresh();bool allowCopy=copy;
  worker=std::thread([this,target,mouse,allowCopy]{auto result=std::make_unique<Result>();result->target=target;result->mouse=mouse;
   try{
    if(!std::filesystem::exists(database)){result->title=L"尚未导入词库";result->body=L"右键托盘图标 → 词库管理 → 导入 CSV";}
    else{
     auto captured=fw::CaptureSelection(target,mouse,control,exe,allowCopy);result->bounds=captured.bounds;result->hasBounds=captured.hasBounds;
     if(captured.status!=fw::CaptureStatus::Text){result->title=L"无法查词";result->body=captured.message.empty()?L"未获取到选中文本":captured.message;}
     else if(auto word=fw::Normalize(captured.text)){
      result->title=fw::Wide(*word);
      auto entry=fw::Dictionary::Lookup(database,*word);
      if(entry){
       // 若通过词形还原命中（entry->word != *word），保存 lemma
       if(entry->word!=*word){
        result->lemma=fw::Wide(entry->word);
        result->meta=L"原型 "+result->lemma;
        if(!entry->phonetic.empty())result->meta+=L"  ·  "+fw::Wide(entry->phonetic);
        if(!entry->pos.empty())result->meta+=L"  ·  "+fw::Wide(entry->pos);
       }else{
        result->meta=fw::Wide(entry->phonetic);
        if(!entry->pos.empty()){if(!result->meta.empty())result->meta+=L"  ·  ";result->meta+=fw::Wide(entry->pos);}
       }
       result->phonetic=fw::Wide(entry->phonetic);
       result->pos=fw::Wide(entry->pos);
       result->body=fw::Wide(entry->translation);result->prompt=false;
      }else result->body=L"词库未收录";
      if(!captured.message.empty())result->body+=L"\n\n"+captured.message;
     }else{result->title=L"无法查词";result->body=L"请只选择一个英文单词";}
    }
   }catch(const std::exception& e){result->title=L"查询失败";result->body=fw::Wide(e.what());}
   PostMessageW(control,DoneMessage,0,reinterpret_cast<LPARAM>(result.release()));
  });
 }
 void completed(Result* raw){std::unique_ptr<Result> result(raw);if(worker.joinable())worker.join();busy=false;
  if(result->imported){importing=false;status=result->title+L"："+result->body;statusTone=result->source.empty()?fw::StatusTone::Error:fw::StatusTone::Success;if(!result->source.empty()){source=result->source;entryCount=result->stats.entries;if(!persist()){status+=L" 词库已保存，但配置文件保存失败，请检查数据目录权限。";statusTone=fw::StatusTone::Error;}}balloon(status);}
  else if(!closing){
   HWND fg=GetForegroundWindow();
   if(fg&&fg!=settings&&fg!=control){
    // 允许同进程窗口：WPS/Word 划词后浮出格式栏等
    DWORD fgPid=0;GetWindowThreadProcessId(fg,&fgPid);
    DWORD targetPid=0;if(result->target)GetWindowThreadProcessId(result->target,&targetPid);
    if(fg==result->target||(fgPid&&targetPid&&fgPid==targetPid)){
     fw::PopupContent content{result->title,result->lemma,result->phonetic,result->pos,result->body,result->prompt};
     popup->ShowStructured(content,result->mouse,result->hasBounds?&result->bounds:nullptr,result->target);
    }
   }
  }
  refresh();if(closing)DestroyWindow(control);
 }
 void quit(){popup->Hide();if(busy){closing=true;status=L"正在完成当前操作并恢复剪贴板，随后退出…";refresh();return;}DestroyWindow(control);}
 void menu(){popup->Hide();HMENU menu=CreatePopupMenu();AppendMenuW(menu,MF_STRING,1,L"词库管理");AppendMenuW(menu,MF_STRING,2,L"快捷键设置");AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,3,L"退出");POINT p;GetCursorPos(&p);SetForegroundWindow(control);int selected=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,p.x,p.y,0,control,nullptr);DestroyMenu(menu);PostMessageW(control,WM_NULL,0,0);if(selected==1||selected==2)showSettings();if(selected==3)quit();}
 void save(){WORD value=static_cast<WORD>(SendMessageW(GetDlgItem(settings,HotkeyId),HKM_GETHOTKEY,0,0));BYTE key=LOBYTE(value);if(!key||key==VK_F12||key==VK_ESCAPE||key==VK_TAB||key==VK_RETURN||key==VK_SPACE){MessageBoxW(settings,L"请选择 F1–F11，或带 Ctrl / Alt / Shift 的字母快捷键。",L"无效快捷键",MB_OK|MB_ICONINFORMATION);return;}if(key<VK_F1||key>VK_F11){if(!(HIBYTE(value)&(HOTKEYF_CONTROL|HOTKEYF_ALT))){MessageBoxW(settings,L"字母快捷键请至少包含 Ctrl 或 Alt。",L"无效快捷键",MB_OK);return;}}
  WORD previousHotkey=hotkey;bool hadHotkey=registeredId!=0;
  LRESULT choice=SendDlgItemMessageW(settings,MouseButtonId,CB_GETCURSEL,0,0);
  if(choice<0||choice>XBUTTON2)return;
  UINT selectedButton=static_cast<UINT>(choice);
  if(!prepareMouseHook(selectedButton)){MessageBoxW(settings,L"无法启用鼠标侧键查词，请重新保存，或将鼠标侧键设为关闭。",L"设置未保存",MB_OK|MB_ICONWARNING);return;}
  if((value!=hotkey||!registeredId)&&!registerKey(value)){releaseUnusedMouseHook();MessageBoxW(settings,L"该快捷键已被占用，或系统不允许注册。请选择其他组合。原设置已保留。",L"快捷键冲突",MB_OK|MB_ICONWARNING);return;}
  try{fw::StartupRegistration startup;bool enabled=SendDlgItemMessageW(settings,StartupId,BM_GETCHECK,0,0)==BST_CHECKED;auto current=startup.Read();auto desired=fw::StartupCommand(exe,directory.wstring());if((enabled&&current!=desired)||(!enabled&&!current.empty()))startup.Set(enabled,desired);}
  catch(const std::exception& e){releaseUnusedMouseHook();if(hadHotkey&&hotkey!=previousHotkey)registerKey(previousHotkey);else if(!hadHotkey&&registeredId){UnregisterHotKey(control,registeredId);registeredId=0;hotkey=previousHotkey;}status=fw::Wide(e.what());statusTone=fw::StatusTone::Error;refresh();MessageBoxW(settings,status.c_str(),L"设置未保存",MB_OK|MB_ICONWARNING);return;}
  mouseButton=selectedButton;
  releaseUnusedMouseHook();
  copy=SendMessageW(GetDlgItem(settings,CopyId),BM_GETCHECK,0,0)==BST_CHECKED;bool saved=persist();status=saved?L"设置已保存。":L"启动选项和查词设置已应用，但配置文件保存失败。请检查数据目录权限后重新保存。";statusTone=saved?fw::StatusTone::Success:fw::StatusTone::Error;refresh();}
};
LRESULT CALLBACK ControlProc(HWND w,UINT m,WPARAM a,LPARAM b){auto app=reinterpret_cast<Application*>(GetWindowLongPtrW(w,GWLP_USERDATA));if(m==WM_NCCREATE){app=static_cast<Application*>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams);SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));}if(app){if(m==app->taskbarCreated&&app->taskbarCreated){app->addTray();return 0;}switch(m){
 case WM_HOTKEY:app->keyboardQuery();return 0;
 case MouseLookupMessage:app->mouseQuery();return 0;
 case TrayMessage:if(LOWORD(b)==WM_CONTEXTMENU)app->menu();else if(LOWORD(b)==NIN_SELECT||LOWORD(b)==NIN_KEYSELECT)app->showSettings();return 0;case ProgressMessage:if(app->importing){app->importProgress=static_cast<int>(a);app->status=L"正在导入词库并建立索引… "+std::to_wstring(a)+L"%";app->refresh();}return 0;case DoneMessage:app->completed(reinterpret_cast<Result*>(b));return 0;case WM_CLOSE:app->quit();return 0;case WM_DESTROY:app->removeMouseHook();if(app->registeredId)UnregisterHotKey(w,app->registeredId);Shell_NotifyIconW(NIM_DELETE,&app->tray);PostQuitMessage(0);return 0;}}return DefWindowProcW(w,m,a,b);}
LRESULT CALLBACK SettingsProc(HWND w,UINT m,WPARAM a,LPARAM b){auto app=reinterpret_cast<Application*>(GetWindowLongPtrW(w,GWLP_USERDATA));if(m==WM_NCCREATE){app=static_cast<Application*>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams);SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));}if(app&&app->view){LRESULT result=0;if(app->view->HandleMessage(m,a,b,result))return result;}if(app)switch(m){case WM_CLOSE:ShowWindow(w,SW_HIDE);return 0;case WM_COMMAND:if(HIWORD(a)==BN_CLICKED)switch(LOWORD(a)){case ImportId:app->import();return 0;case SaveId:app->save();return 0;case RemoveId:if(!app->busy&&MessageBoxW(w,L"移除当前词库索引？原 CSV 文件不会删除。",L"移除词库",MB_YESNO|MB_ICONQUESTION)==IDYES){std::error_code ec;std::filesystem::remove(app->database,ec);if(ec){app->status=L"移除失败：文件可能被占用";app->statusTone=fw::StatusTone::Error;}else{app->entryCount=0;app->statusTone=fw::StatusTone::Neutral;app->source.clear();app->status=L"当前词库已移除";if(!app->persist()){app->status+=L"，但配置文件保存失败。";app->statusTone=fw::StatusTone::Error;}}app->refresh();}return 0;}break;case WM_DPICHANGED:{auto r=reinterpret_cast<RECT*>(b);SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);app->layout();return 0;}case WM_CTLCOLORSTATIC:SetBkMode(reinterpret_cast<HDC>(a),TRANSPARENT);return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));case WM_ERASEBKGND:{RECT r;GetClientRect(w,&r);FillRect(reinterpret_cast<HDC>(a),&r,GetSysColorBrush(COLOR_WINDOW));return 1;}}return DefWindowProcW(w,m,a,b);}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int){
 int argc=0;LPWSTR* args=CommandLineToArgvW(GetCommandLineW(),&argc);if(!args)return 1;
 if(argc==6&&std::wstring(args[1])==L"--uia"){int result=fw::UiaHelper(reinterpret_cast<HANDLE>(_wcstoui64(args[2],nullptr,10)),reinterpret_cast<HWND>(_wcstoui64(args[3],nullptr,10)),{_wtoi(args[4]),_wtoi(args[5])});LocalFree(args);return result;}

 // Initialize GDI+ for Editorial Oxford rendering
 fw::editorial::GdiplusSession gdiplus;

 try{
  Application app(instance);bool show=false;for(int i=1;i<argc;++i){if(std::wstring(args[i])==L"--data-dir"&&i+1<argc)app.directory=std::filesystem::absolute(args[++i]);else if(std::wstring(args[i])==L"--show-settings")show=true;}
  LocalFree(args);args=nullptr;
  if(app.directory.empty()){PWSTR local=nullptr;if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local)))throw std::runtime_error("无法找到本地数据目录");app.directory=std::filesystem::path(local)/L"FindWord";CoTaskMemFree(local);}
  std::filesystem::create_directories(app.directory);app.database=app.directory/L"dictionary.db";app.config=app.directory/L"settings.ini";
  std::wstring name=L"Local\\FindWord."+std::to_wstring(std::hash<std::wstring>{}(app.directory.wstring()));app.mutex=CreateMutexW(nullptr,FALSE,name.c_str());if(!app.mutex)throw std::runtime_error("无法建立程序实例");if(GetLastError()==ERROR_ALREADY_EXISTS){MessageBoxW(nullptr,L"FindWord 已在系统托盘运行。",L"FindWord",MB_OK|MB_ICONINFORMATION);return 0;}
  wchar_t path[32768]{};GetModuleFileNameW(nullptr,path,32768);app.exe=path;app.hotkey=static_cast<WORD>(GetPrivateProfileIntW(L"settings",L"hotkey",VK_F2,app.config.c_str()));app.copy=GetPrivateProfileIntW(L"settings",L"copyFallback",1,app.config.c_str())!=0;GetPrivateProfileStringW(L"dictionary",L"source",L"",path,32768,app.config.c_str());app.source=path;
  UINT configuredButton=GetPrivateProfileIntW(L"settings",L"mouseButton",0,app.config.c_str());
  if(configuredButton==XBUTTON1||configuredButton==XBUTTON2)app.mouseButton=configuredButton;
  INITCOMMONCONTROLSEX common{sizeof(common),ICC_WIN95_CLASSES};InitCommonControlsEx(&common);WNDCLASSW cls{};cls.hInstance=instance;cls.lpfnWndProc=ControlProc;cls.lpszClassName=L"FindWord.Control";RegisterClassW(&cls);cls.lpfnWndProc=SettingsProc;cls.lpszClassName=L"FindWord.Settings";cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));RegisterClassW(&cls);
  app.control=CreateWindowW(L"FindWord.Control",L"FindWord",WS_OVERLAPPED,0,0,1,1,nullptr,nullptr,instance,&app);if(!app.control)throw std::runtime_error("创建窗口失败");app.taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");app.popup=std::make_unique<fw::Popup>(instance);app.addTray();
  try{size_t count=fw::Dictionary::Count(app.database);app.entryCount=count;app.status=count?L"已自动加载 "+std::to_wstring(count)+L" 个词条；词库已保存，无需重复导入。":L"尚未导入词库。请选择 UTF-8 CSV 文件。";}catch(...){app.status=L"词库索引无法读取，请重新导入。";}
  if(!app.registerKey(app.hotkey)){app.status=L"快捷键注册失败，请修改后保存。";app.statusTone=fw::StatusTone::Error;show=true;app.balloon(L"快捷键冲突，请修改后保存。");}
  else if(!std::filesystem::exists(app.database))app.balloon(L"已驻留托盘。右键图标 → 词库管理 → 导入 CSV。");
  if(!app.prepareMouseHook(app.mouseButton)){
   const std::wstring message=L"鼠标侧键启用失败，请重新保存设置。";
   if(app.statusTone==fw::StatusTone::Error)app.status+=L" "+message;else app.status=message;
   app.statusTone=fw::StatusTone::Error;show=true;app.balloon(message);
  }
  if(show)app.showSettings();
  MSG message;while(GetMessageW(&message,nullptr,0,0)>0){if(app.settings&&IsWindowVisible(app.settings)&&IsDialogMessageW(app.settings,&message))continue;TranslateMessage(&message);DispatchMessageW(&message);}return 0;
 }catch(const std::exception& e){if(args)LocalFree(args);MessageBoxW(nullptr,fw::Wide(e.what()).c_str(),L"FindWord 启动失败",MB_OK|MB_ICONERROR);return 1;}
}


