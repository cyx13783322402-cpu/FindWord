#include "capture.h"
#include <objbase.h>
#include <oleauto.h>
#include <UIAutomation.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <thread>
#include <cstring>
#include <cwctype>
#pragma comment(lib, "advapi32.lib")
namespace fw {
namespace {
void releaseClipItem(ClipItem& item){
 if(!item.data)return;
 if(item.format==CF_BITMAP||item.format==CF_DSPBITMAP)DeleteObject(item.data);
 else if(item.format==CF_ENHMETAFILE)DeleteEnhMetaFile(static_cast<HENHMETAFILE>(item.data));
 else if(item.format==CF_PALETTE)DeleteObject(item.data);
 else if(item.format==CF_METAFILEPICT){
  auto mfp=static_cast<METAFILEPICT*>(GlobalLock(item.data));
  if(mfp){DeleteMetaFile(mfp->hMF);GlobalUnlock(item.data);}
  GlobalFree(item.data);
 }
 else GlobalFree(item.data);
 item.data=nullptr;
}
}
ClipboardBackup::ClipboardBackup(ClipboardBackup&& o) noexcept:items(std::move(o.items)),sequence(o.sequence){o.items.clear();}
ClipboardBackup& ClipboardBackup::operator=(ClipboardBackup&& o) noexcept {if(this!=&o){for(auto& i:items)releaseClipItem(i);items=std::move(o.items);sequence=o.sequence;o.items.clear();}return *this;}
ClipboardBackup::~ClipboardBackup(){for(auto& i:items)releaseClipItem(i);}
namespace {
bool open(HWND owner){for(int i=0;i<40;++i){if(OpenClipboard(owner))return true;Sleep(5);}return false;}
struct ClipLock {bool locked;explicit ClipLock(HWND w):locked(open(w)){}~ClipLock(){if(locked)CloseClipboard();}};
// Returns: 5 = CF_PALETTE, 4 = CF_METAFILEPICT, 3 = CF_ENHMETAFILE, 2 = bitmap handle, 1 = global memory, 6 = unknown registered format, 0 = disposable, -1 = unsupported.
int classify(UINT f){
 switch(f){case CF_TEXT:case CF_OEMTEXT:case CF_UNICODETEXT:case CF_LOCALE:case CF_DIB:case CF_DIBV5:case CF_HDROP:return 1;
  case CF_BITMAP:return 2;
  case CF_ENHMETAFILE:return 3;
  case CF_METAFILEPICT:return 4;
  case CF_PALETTE:return 5;
  case CF_DSPBITMAP:case CF_DSPENHMETAFILE:case CF_DSPMETAFILEPICT:case CF_OWNERDISPLAY:return -1;}
 if(f<0xc000)return 0; // Unknown standard format -- skip safely.
 wchar_t name[256]{};if(!GetClipboardFormatNameW(f,name,256))return 0;
 // Known copyable registered formats.
 for(auto known:{L"HTML Format",L"Rich Text Format",L"Rich Text Format Without Objects",L"PNG",L"image/png",L"Preferred DropEffect",L"ExcludeClipboardContentFromMonitorProcessing",L"CanIncludeInClipboardHistory",L"CanUploadToCloudClipboard",L"text/html",L"text/plain",L"Chromium internal source RFH token",L"Chromium internal source URL"})if(wcscmp(name,known)==0)return 1;
 // Known disposable OLE / shell metadata -- safe to lose.
 for(auto skip:{L"DataObject",L"Object Descriptor",L"Ole Private Data",L"DataObjectAttributes",L"ObjectLink",L"Link Source",L"Link Source Descriptor",L"Embed Source",L"Ole10Native",L"Ole10ItemName",L"InShellDragLoop",L"DragContext",L"DragImageBits",L"DragSourceHelperFlags",L"IsShowingLayered",L"IsShowingText",L"UsingDefaultDragImage",L"DisableDragText",L"Chromium Web Custom MIME Data Format",L"application/x-moz-nativehtml"})if(wcscmp(name,skip)==0)return 0;
 // Unknown registered format -- try to copy it best-effort.
 return 6;
}
DWORD pid(HWND w){DWORD p=0;GetWindowThreadProcessId(w,&p);return p;}
std::vector<DWORD> selectionProcesses(HWND target){
 std::vector<DWORD> processes{pid(target)};
 // A hosted PDF surface can belong to another process (for example wpspdf.exe).
 // Trust only processes actually embedded in this window, captured before Ctrl+C.
 EnumChildWindows(target,[](HWND child,LPARAM context)->BOOL{
  auto& ids=*reinterpret_cast<std::vector<DWORD>*>(context);
  DWORD childPid=pid(child);
  if(childPid&&IsWindowVisible(child)&&std::find(ids.begin(),ids.end(),childPid)==ids.end())ids.push_back(childPid);
  return TRUE;
 },reinterpret_cast<LPARAM>(&processes));
 return processes;
}
bool modifiers(){for(auto key:{VK_CONTROL,VK_SHIFT,VK_MENU,VK_LWIN,VK_RWIN})if(GetAsyncKeyState(key)&0x8000)return true;return false;}
bool terminalWindow(HWND target){
 if(!IsWindow(target))return false;
 // Check the process, not its caption: an SSH session changes the window title.
 auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid(target));
 if(!process)return false;  // 无法打开进程，由 isTargetElevatedOverSelf 处理
 wchar_t path[32768]{};DWORD size=32768;
 bool known=QueryFullProcessImageNameW(process,0,path,&size)!=FALSE;CloseHandle(process);
 if(!known)return false;
 std::wstring name=path;auto slash=name.find_last_of(L"\\/");if(slash!=std::wstring::npos)name.erase(0,slash+1);
 std::transform(name.begin(),name.end(),name.begin(),[](wchar_t c){return static_cast<wchar_t>(towlower(c));});
 if(name==L"mobaxterm.exe"||name.rfind(L"mobaxterm_",0)==0)return true;
 if(name==L"mintty.exe"||name==L"putty.exe"||name==L"kitty.exe")return true;
 if(name==L"xshell.exe"||name==L"securecrt.exe"||name==L"windterm.exe")return true;
 if(name==L"wezterm-gui.exe"||name==L"alacritty.exe"||name==L"tabby.exe"||name==L"ttermpro.exe")return true;
 // Also protect native consoles and PuTTY-style terminal surfaces.
 wchar_t cls[256]{};GetClassNameW(target,cls,256);
 return wcscmp(cls,L"ConsoleWindowClass")==0||wcscmp(cls,L"CASCADIA_HOSTING_WINDOW_CLASS")==0||wcscmp(cls,L"PuTTY")==0||wcscmp(cls,L"mintty")==0||wcscmp(cls,L"VirtualConsoleClass")==0;
}
bool isTargetElevatedOverSelf(HWND target){
 if(!IsWindow(target))return false;
 HANDLE selfToken=nullptr,targetProcess=nullptr,targetToken=nullptr;
 bool elevated=false;
 if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&selfToken))return false;
 DWORD selfIntegrityLevel=0;
 {
  DWORD needed=0;
  GetTokenInformation(selfToken,TokenIntegrityLevel,nullptr,0,&needed);
  if(needed){
   auto buffer=std::make_unique<BYTE[]>(needed);
   if(GetTokenInformation(selfToken,TokenIntegrityLevel,buffer.get(),needed,&needed)){
    auto integrity=reinterpret_cast<TOKEN_MANDATORY_LABEL*>(buffer.get());
    selfIntegrityLevel=*GetSidSubAuthority(integrity->Label.Sid,*GetSidSubAuthorityCount(integrity->Label.Sid)-1);
   }
  }
 }
 targetProcess=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid(target));
 if(!targetProcess){elevated=true;goto cleanup;}  // 无法打开目标进程，假定 UIPI 阻断
 if(!OpenProcessToken(targetProcess,TOKEN_QUERY,&targetToken)){elevated=true;goto cleanup;}
 {
  DWORD needed=0;
  GetTokenInformation(targetToken,TokenIntegrityLevel,nullptr,0,&needed);
  if(needed){
   auto buffer=std::make_unique<BYTE[]>(needed);
   if(GetTokenInformation(targetToken,TokenIntegrityLevel,buffer.get(),needed,&needed)){
    auto integrity=reinterpret_cast<TOKEN_MANDATORY_LABEL*>(buffer.get());
    DWORD targetIntegrityLevel=*GetSidSubAuthority(integrity->Label.Sid,*GetSidSubAuthorityCount(integrity->Label.Sid)-1);
    if(targetIntegrityLevel>selfIntegrityLevel)elevated=true;
   }
  }
 }
cleanup:
 if(targetToken)CloseHandle(targetToken);
 if(targetProcess)CloseHandle(targetProcess);
 if(selfToken)CloseHandle(selfToken);
 return elevated;
}
CaptureResult terminalClipboard(HWND target,HWND owner,DWORD expectedSequence){
 CaptureResult out;out.status=CaptureStatus::NoSelection;
 out.message=L"终端安全取词：请先用鼠标选中一个英文单词，再按查词快捷键。\n若未自动复制，请在终端菜单中复制所选文本后重试。";
 if(!IsWindow(target)||GetForegroundWindow()!=target){out.message=L"当前窗口已切换，请重新选词";return out;}
 auto allowed=selectionProcesses(target);
 ClipLock lock(owner);if(!lock.locked){out.message=L"剪贴板正被其他程序占用，请稍后重试";return out;}
 if(GetForegroundWindow()!=target||GetClipboardSequenceNumber()!=expectedSequence){out.message=L"窗口或剪贴板已变化，请重新选词";return out;}
 HWND source=GetClipboardOwner();
 // MobaXterm uses a hidden clipboard window; validate its process rather than
 // requiring the owner HWND to be the visible terminal. Never use foreign text.
 if(!source||std::find(allowed.begin(),allowed.end(),pid(source))==allowed.end())return out;
 auto data=GetClipboardData(CF_UNICODETEXT);if(!data)return out;
 size_t bytes=GlobalSize(data);auto text=static_cast<const wchar_t*>(GlobalLock(data));if(!text)return out;
 size_t limit=std::min<size_t>(bytes/sizeof(wchar_t),513),len=0;while(len<limit&&text[len])++len;
 if(len&&len<limit&&len<=512){out.status=CaptureStatus::Text;out.text.assign(text,len);out.message.clear();}
 else if(len){out.status=CaptureStatus::Multiple;out.message=L"请只选择一个英文单词";}
 GlobalUnlock(data);return out;
}
CaptureResult elevatedClipboard(HWND target,HWND owner,DWORD expectedSequence){
 CaptureResult out;out.status=CaptureStatus::NoSelection;
 if(!IsWindow(target)||GetForegroundWindow()!=target){out.message=L"当前窗口已切换，请重新选词";return out;}
 auto allowed=selectionProcesses(target);
 ClipLock lock(owner);if(!lock.locked){out.message=L"剪贴板正被其他程序占用，请稍后重试";return out;}
 if(GetForegroundWindow()!=target||GetClipboardSequenceNumber()!=expectedSequence){out.message=L"窗口或剪贴板已变化，请重新选词";return out;}
 HWND source=GetClipboardOwner();
 if(!source||std::find(allowed.begin(),allowed.end(),pid(source))==allowed.end()){
  out.message=L"目标窗口以管理员权限运行，系统拦截了自动取词。\n请先手动 Ctrl+C 复制单词后再按快捷键，或以管理员身份运行 FindWord。";
  return out;
 }
 auto data=GetClipboardData(CF_UNICODETEXT);if(!data){
  out.message=L"目标窗口以管理员权限运行，系统拦截了自动取词。\n请先手动 Ctrl+C 复制单词后再按快捷键，或以管理员身份运行 FindWord。";
  return out;
 }
 size_t bytes=GlobalSize(data);auto text=static_cast<const wchar_t*>(GlobalLock(data));if(!text){
  out.message=L"目标窗口以管理员权限运行，系统拦截了自动取词。\n请先手动 Ctrl+C 复制单词后再按快捷键，或以管理员身份运行 FindWord。";
  return out;
 }
 size_t limit=std::min<size_t>(bytes/sizeof(wchar_t),513),len=0;while(len<limit&&text[len])++len;
 if(len>512){
  out.status=CaptureStatus::Multiple;out.message=L"请只选择一个英文单词";GlobalUnlock(data);return out;
 }
 if(len&&len<limit&&len<=512){out.status=CaptureStatus::Text;out.text.assign(text,len);out.message.clear();}
 else{out.message=L"目标窗口以管理员权限运行，系统拦截了自动取词。\n请先手动 Ctrl+C 复制单词后再按快捷键，或以管理员身份运行 FindWord。";}
 GlobalUnlock(data);return out;
}
struct Wire {int status=0;RECT bounds{};BOOL hasBounds=FALSE;wchar_t text[513]{};};
using Microsoft::WRL::ComPtr;
bool hasNonWhitespace(const wchar_t* text,size_t len){
 for(size_t i=0;i<len;++i){
  wchar_t c=text[i];
  if(!iswspace(c)&&c!=0x200B&&c!=0x200C&&c!=0x200D&&c!=0x2060&&c!=0xFEFF&&c!=0x00AD)return true;
 }
 return false;
}
Wire queryUia(HWND target,POINT mouse){
 Wire out;
 // 优先尝试 IUIAutomation8（Windows 10+ 新接口），失败回退 IUIAutomation
 ComPtr<IUIAutomation> automation;
 HRESULT hr=CoCreateInstance(__uuidof(CUIAutomation8),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&automation));
 if(FAILED(hr))hr=CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&automation));
 if(FAILED(hr))return out;
 ComPtr<IUIAutomationTreeWalker> walker;automation->get_ControlViewWalker(&walker);
 ComPtr<IUIAutomationElement> focused,point;automation->GetFocusedElement(&focused);automation->ElementFromPoint(mouse,&point);
 auto allowedProcesses=selectionProcesses(target);
 bool foundEmpty=false;
 for(auto candidate:{focused,point}){
  for(int depth=0;candidate&&depth<32;++depth){
   int process=0;candidate->get_CurrentProcessId(&process);
   if(std::find(allowedProcesses.begin(),allowedProcesses.end(),static_cast<DWORD>(process))==allowedProcesses.end())break;
   BOOL secret=FALSE;candidate->get_CurrentIsPassword(&secret);if(secret){out.status=static_cast<int>(CaptureStatus::Protected);return out;}
   ComPtr<IUIAutomationTextPattern> pattern;
   if(SUCCEEDED(candidate->GetCurrentPatternAs(UIA_TextPatternId,IID_PPV_ARGS(&pattern)))&&pattern){
    ComPtr<IUIAutomationTextRangeArray> ranges;if(SUCCEEDED(pattern->GetSelection(&ranges))&&ranges){
     int count=0;ranges->get_Length(&count);if(count>1){out.status=static_cast<int>(CaptureStatus::Multiple);return out;}
     if(count==0)foundEmpty=true;
     if(count==1){ComPtr<IUIAutomationTextRange> range;ranges->GetElement(0,&range);BSTR text=nullptr;
      if(range&&SUCCEEDED(range->GetText(512,&text))){
       UINT len=SysStringLen(text);
       if(len&&hasNonWhitespace(text,len)){
        out.status=static_cast<int>(CaptureStatus::Text);memcpy(out.text,text,std::min<size_t>(len,512)*sizeof(wchar_t));
        SAFEARRAY* rects=nullptr;if(SUCCEEDED(range->GetBoundingRectangles(&rects))&&rects){LONG lo=0,hi=-1;SafeArrayGetLBound(rects,1,&lo);SafeArrayGetUBound(rects,1,&hi);double* data=nullptr;
         if(hi-lo>=3&&SUCCEEDED(SafeArrayAccessData(rects,reinterpret_cast<void**>(&data)))){if(data[2]>0&&data[3]>0){out.bounds={static_cast<LONG>(data[0]),static_cast<LONG>(data[1]),static_cast<LONG>(data[0]+data[2]),static_cast<LONG>(data[1]+data[3])};out.hasBounds=TRUE;}SafeArrayUnaccessData(rects);}SafeArrayDestroy(rects);
        }SysFreeString(text);return out;
       }
       foundEmpty=true;SysFreeString(text);
      }
     }
    }
   }
   ComPtr<IUIAutomationElement> parent;if(!walker||FAILED(walker->GetParentElement(candidate.Get(),&parent)))break;candidate=parent;
  }
 }
 if(foundEmpty)out.status=static_cast<int>(CaptureStatus::NoSelection);return out;
}
}
std::optional<ClipboardBackup> SnapshotClipboard(HWND owner,std::wstring* failure){
 if(failure)failure->clear();
 auto fail=[&](const wchar_t* message,UINT format=0)->std::optional<ClipboardBackup>{
  if(failure){
   *failure=message;
   if(format){wchar_t name[256]{};if(format>=0xc000)GetClipboardFormatNameW(format,name,256);*failure+=L" ["+(name[0]?std::wstring(name):L"格式 "+std::to_wstring(format))+L"]";}
  }return {};
 };
 ClipLock lock(owner);if(!lock.locked)return fail(L"剪贴板正被其他程序占用，请稍后重试");ClipboardBackup backup;size_t total=0;
 UINT f=0;
 for(;;){
  SetLastError(ERROR_SUCCESS);f=EnumClipboardFormats(f);
  if(!f){if(GetLastError()!=ERROR_SUCCESS)return fail(L"枚举剪贴板格式失败");break;}
  int cls=classify(f);
  if(cls<0)return fail(L"暂不支持这种剪贴板格式",f);
  if(cls==0)continue;   // Disposable metadata -- skip without aborting.
  auto source=GetClipboardData(f);if(!source){if(cls==6)continue;return fail(L"无法读取剪贴板数据",f);}
  // Windows exposes bitmap, DIB and DIBV5 copies of the same screenshot.
  // A 4K screenshot can therefore require about 95 MiB to preserve all formats.
  constexpr size_t Limit=128*1024*1024;
  if(cls==2){
   BITMAP bitmap{};if(!GetObjectW(source,sizeof(bitmap),&bitmap)||bitmap.bmWidthBytes<=0)return fail(L"无法读取剪贴板位图信息",f);
   auto height=static_cast<long long>(bitmap.bmHeight);if(height<0)height=-height;
   auto bytes=static_cast<unsigned long long>(bitmap.bmWidthBytes)*height;
   if(!bytes)return fail(L"剪贴板位图为空",f);
   if(bytes>Limit-total)return fail(L"剪贴板数据超过 128 MiB 备份上限",f);
   auto copy=CopyImage(source,IMAGE_BITMAP,0,0,LR_CREATEDIBSECTION);if(!copy)return fail(L"无法分配位图备份内存",f);
   backup.items.push_back({f,copy});total+=static_cast<size_t>(bytes);SetLastError(ERROR_SUCCESS);continue;
  }
  if(cls==3){  // CF_ENHMETAFILE
   auto hemf=static_cast<HENHMETAFILE>(source);
   UINT bytes=GetEnhMetaFileBits(hemf,0,nullptr);
   if(!bytes)return fail(L"无法读取增强型图元文件大小",f);
   if(bytes>Limit-total)return fail(L"剪贴板数据超过 128 MiB 备份上限",f);
   auto copy=CopyEnhMetaFileW(hemf,nullptr);if(!copy)return fail(L"无法复制增强型图元文件",f);
   backup.items.push_back({f,copy});total+=bytes;SetLastError(ERROR_SUCCESS);continue;
  }
  if(cls==4){  // CF_METAFILEPICT
   // Windows auto-synthesizes CF_METAFILEPICT when CF_ENHMETAFILE is present.
   // Skip backing up the synthesized format to avoid duplication/conflicts.
   if(IsClipboardFormatAvailable(CF_ENHMETAFILE))continue;
   auto srcMfp=static_cast<METAFILEPICT*>(GlobalLock(source));if(!srcMfp){return fail(L"无法锁定图元文件结构",f);}
   UINT bytes=GetMetaFileBitsEx(srcMfp->hMF,0,nullptr);GlobalUnlock(source);
   if(!bytes)return fail(L"无法读取图元文件大小",f);
   if(bytes>Limit-total)return fail(L"剪贴板数据超过 128 MiB 备份上限",f);
   srcMfp=static_cast<METAFILEPICT*>(GlobalLock(source));if(!srcMfp)return fail(L"无法再次锁定图元文件结构",f);
   auto copyMF=CopyMetaFileW(srcMfp->hMF,nullptr);
   int mm=srcMfp->mm;int xExt=srcMfp->xExt;int yExt=srcMfp->yExt;GlobalUnlock(source);
   if(!copyMF)return fail(L"无法复制图元文件",f);
   auto copyGlobal=GlobalAlloc(GMEM_MOVEABLE,sizeof(METAFILEPICT));
   if(!copyGlobal){DeleteMetaFile(copyMF);return fail(L"无法分配图元文件结构内存",f);}
   auto dstMfp=static_cast<METAFILEPICT*>(GlobalLock(copyGlobal));
   if(!dstMfp){GlobalFree(copyGlobal);DeleteMetaFile(copyMF);return fail(L"无法写入图元文件结构",f);}
   dstMfp->mm=mm;dstMfp->xExt=xExt;dstMfp->yExt=yExt;dstMfp->hMF=copyMF;GlobalUnlock(copyGlobal);
   backup.items.push_back({f,copyGlobal});total+=bytes+sizeof(METAFILEPICT);SetLastError(ERROR_SUCCESS);continue;
  }
  if(cls==5){  // CF_PALETTE
   WORD count=0;if(!GetObjectW(source,sizeof(WORD),&count)||!count)return fail(L"无法读取调色板信息",f);
   auto entries=std::make_unique<PALETTEENTRY[]>(count);
   if(GetPaletteEntries(static_cast<HPALETTE>(source),0,count,entries.get())!=count)return fail(L"无法读取调色板项",f);
   auto logPal=std::make_unique<BYTE[]>(sizeof(LOGPALETTE)+count*sizeof(PALETTEENTRY));
   auto lp=reinterpret_cast<LOGPALETTE*>(logPal.get());
   lp->palVersion=0x0300;lp->palNumEntries=count;memcpy(lp->palPalEntry,entries.get(),count*sizeof(PALETTEENTRY));
   auto copy=CreatePalette(lp);if(!copy)return fail(L"无法复制调色板",f);
   size_t bytes=count*sizeof(PALETTEENTRY);
   if(bytes>Limit-total){DeleteObject(copy);return fail(L"剪贴板数据超过 128 MiB 备份上限",f);}
   backup.items.push_back({f,copy});total+=bytes;SetLastError(ERROR_SUCCESS);continue;
  }
  SIZE_T size=GlobalSize(source);
  if(!size){
   // Unknown registered format (cls==6): if no memory payload (empty marker), skip safely.
   if(cls==6)continue;
   return fail(L"剪贴板格式数据为空或无法读取",f);
  }
  if(size>Limit-total)return fail(L"剪贴板数据超过 128 MiB 备份上限",f);
  void* p=GlobalLock(source);
  if(!p){
   // Unknown registered format (cls==6): if cannot lock, skip safely.
   if(cls==6)continue;
   return fail(L"无法锁定剪贴板数据",f);
  }
  total+=size;
  auto copy=GlobalAlloc(GMEM_MOVEABLE,size);if(!copy){GlobalUnlock(source);return fail(L"无法分配剪贴板备份内存",f);}
  void* dst=GlobalLock(copy);if(!dst){GlobalUnlock(source);GlobalFree(copy);return fail(L"无法写入剪贴板备份内存",f);}memcpy(dst,p,size);GlobalUnlock(copy);GlobalUnlock(source);backup.items.push_back({f,copy});
  SetLastError(ERROR_SUCCESS);
 }
 backup.sequence=GetClipboardSequenceNumber();return std::optional<ClipboardBackup>(std::move(backup));
}
bool RestoreClipboard(HWND owner,ClipboardBackup& backup,DWORD expectedSequence,HWND expectedOwner){
 ClipLock lock(owner);if(!lock.locked||GetClipboardSequenceNumber()!=expectedSequence||GetClipboardOwner()!=expectedOwner)return false;
 if(!EmptyClipboard())return false;bool ok=true;
 for(auto& item:backup.items){
  if(SetClipboardData(item.format,item.data)){
   // 对于 GDI 句柄格式，SetClipboardData 成功后所有权转移给系统，必须清空防止 releaseClipItem 重复释放
   if(item.format==CF_ENHMETAFILE||item.format==CF_PALETTE||item.format==CF_METAFILEPICT||item.format==CF_BITMAP||item.format==CF_DSPBITMAP)item.data=nullptr;
   else item.data=nullptr;  // HGLOBAL 格式同样转移所有权
  }else ok=false;
 }
 return ok;
}
CaptureResult CaptureByCopy(HWND target,HWND owner){
 // Guard the low-level entry point too, including UIA helper failure paths.
 if(terminalWindow(target))return terminalClipboard(target,owner,GetClipboardSequenceNumber());
 if(isTargetElevatedOverSelf(target))return elevatedClipboard(target,owner,GetClipboardSequenceNumber());
 CaptureResult result;result.usedCopy=true;
 if(!IsWindow(target)||GetForegroundWindow()!=target){result.message=L"当前窗口已切换，请重新选词";return result;}
 for(int i=0;i<120&&modifiers();++i)Sleep(5);if(modifiers()){result.message=L"请松开修饰键后重试";return result;}
 std::wstring backupFailure;auto backup=SnapshotClipboard(owner,&backupFailure);if(!backup){result.message=L"无法安全保留剪贴板，已跳过复制取词\n"+backupFailure;return result;}
 if(GetForegroundWindow()!=target||GetClipboardSequenceNumber()!=backup->sequence){result.message=L"窗口或剪贴板已变化，请重试";return result;}
 auto allowedProcesses=selectionProcesses(target);
 // 填入硬件扫描码，分两次发送确保异步输入队列可靠观测到 Ctrl 状态
 INPUT keys[4]{};
 for(auto& k:keys)k.type=INPUT_KEYBOARD;
 keys[0].ki.wVk=VK_CONTROL;keys[0].ki.wScan=static_cast<WORD>(MapVirtualKeyW(VK_CONTROL,MAPVK_VK_TO_VSC));
 keys[1].ki.wVk='C';keys[1].ki.wScan=static_cast<WORD>(MapVirtualKeyW('C',MAPVK_VK_TO_VSC));
 keys[2].ki.wVk='C';keys[2].ki.wScan=static_cast<WORD>(MapVirtualKeyW('C',MAPVK_VK_TO_VSC));keys[2].ki.dwFlags=KEYEVENTF_KEYUP;
 keys[3].ki.wVk=VK_CONTROL;keys[3].ki.wScan=static_cast<WORD>(MapVirtualKeyW(VK_CONTROL,MAPVK_VK_TO_VSC));keys[3].ki.dwFlags=KEYEVENTF_KEYUP;
 UINT sent=SendInput(2,keys,sizeof(INPUT));
 if(sent!=2){INPUT release[2]={keys[2],keys[3]};SendInput(2,release,sizeof(INPUT));result.message=L"无法复制选区，请检查应用权限";return result;}
 Sleep(12);  // 让跨进程异步输入队列可靠观测到修饰键状态
 SendInput(2,&keys[2],sizeof(INPUT));  // 确保无论如何都会发送抬起事件
 DWORD seq=backup->sequence;HWND copiedOwner=nullptr;bool changed=false;
 for(int i=0;i<100;++i){if(GetClipboardSequenceNumber()!=seq){changed=true;break;}if(GetForegroundWindow()!=target)break;Sleep(5);}
 if(!changed){result.status=CaptureStatus::NoSelection;result.message=L"未获取到选中文本";return result;}
 Sleep(15);
 {
  ClipLock lock(owner);if(!lock.locked){result.message=L"剪贴板忙，无法读取或恢复";return result;}
  copiedOwner=GetClipboardOwner();seq=GetClipboardSequenceNumber();
  // Qt / JetBrains / 跨平台应用调用 OpenClipboard(nullptr)，copiedOwner 为 nullptr 是合法的
  if(copiedOwner!=nullptr){
   if(std::find(allowedProcesses.begin(),allowedProcesses.end(),pid(copiedOwner))==allowedProcesses.end()){
    result.message=L"检测到其他剪贴板写入，已停止取词";return result;
   }
  }else{
   // copiedOwner == nullptr：只要前台窗口未变化，允许接受
   if(GetForegroundWindow()!=target){result.message=L"检测到其他剪贴板写入，已停止取词";return result;}
  }
  auto h=GetClipboardData(CF_UNICODETEXT);if(h){SIZE_T bytes=GlobalSize(h);auto p=static_cast<const wchar_t*>(GlobalLock(h));
   if(p){size_t max=std::min<size_t>(bytes/sizeof(wchar_t),513),len=0;while(len<max&&p[len])++len;if(len<max&&len<=512){result.text.assign(p,len);result.status=len?CaptureStatus::Text:CaptureStatus::NoSelection;}else result.status=CaptureStatus::Multiple;GlobalUnlock(h);}
  }
  seq=GetClipboardSequenceNumber();
 }
 if(!RestoreClipboard(owner,*backup,seq,copiedOwner))result.message=L"剪贴板已变化或恢复失败，未覆盖新内容";
 if(result.status==CaptureStatus::Unavailable)result.message=L"未获取到选中文本";return result;
}
CaptureResult CaptureSelection(HWND target,POINT mouse,HWND owner,const std::wstring& exe,bool allowCopy){
 const bool terminal=terminalWindow(target);const DWORD sequence=GetClipboardSequenceNumber();
 const bool elevated=!terminal&&isTargetElevatedOverSelf(target);
 CaptureResult out;HANDLE read=nullptr,write=nullptr;SECURITY_ATTRIBUTES security{sizeof(security),nullptr,TRUE};
 if(!CreatePipe(&read,&write,&security,0)){
  if(terminal)return terminalClipboard(target,owner,sequence);
  if(elevated)return elevatedClipboard(target,owner,sequence);
  if(allowCopy)return CaptureByCopy(target,owner);
  out.message=L"取词接口不可用，复制回退已关闭";return out;
 }
 SetHandleInformation(read,HANDLE_FLAG_INHERIT,0);
 std::wstring command=L"\""+exe+L"\" --uia "+std::to_wstring(reinterpret_cast<UINT_PTR>(write))+L" "+std::to_wstring(reinterpret_cast<UINT_PTR>(target))+L" "+std::to_wstring(mouse.x)+L" "+std::to_wstring(mouse.y);
 STARTUPINFOW startup{sizeof(startup)};PROCESS_INFORMATION process{};
 BOOL launched=CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process);CloseHandle(write);
 if(launched){
  if(WaitForSingleObject(process.hProcess,500)==WAIT_OBJECT_0){DWORD available=0;if(PeekNamedPipe(read,nullptr,0,nullptr,&available,nullptr)&&available>=sizeof(Wire)){Wire wire;DWORD got=0;if(ReadFile(read,&wire,sizeof(wire),&got,nullptr)&&got==sizeof(wire)){out.status=static_cast<CaptureStatus>(wire.status);wire.text[512]=0;out.text=wire.text;out.bounds=wire.bounds;out.hasBounds=wire.hasBounds!=FALSE;}}}
  else{TerminateProcess(process.hProcess,1);WaitForSingleObject(process.hProcess,100);}
  CloseHandle(process.hThread);CloseHandle(process.hProcess);
 }CloseHandle(read);
 // Some providers expose a TextPattern but return an empty range for a visible
 // selection. Treat that as a failed UIA capture and honour the copy setting.
 if(terminal&&(out.status==CaptureStatus::Unavailable||out.status==CaptureStatus::NoSelection))return terminalClipboard(target,owner,sequence);
 if(elevated&&(out.status==CaptureStatus::Unavailable||out.status==CaptureStatus::NoSelection))return elevatedClipboard(target,owner,sequence);
 if(allowCopy&&(out.status==CaptureStatus::Unavailable||out.status==CaptureStatus::NoSelection))return CaptureByCopy(target,owner);
 if(out.status==CaptureStatus::Unavailable)out.message=L"该应用未提供选区，复制回退已关闭";
 if(out.status==CaptureStatus::Protected)out.message=L"不读取密码或受保护控件";
 if(out.status==CaptureStatus::NoSelection)out.message=L"未获取到选中文本";
 if(out.status==CaptureStatus::Multiple)out.message=L"请只选择一个英文单词";return out;
}
int UiaHelper(HANDLE pipe,HWND target,POINT mouse){
 HRESULT initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);Wire result;
 if(SUCCEEDED(initialized)){result=queryUia(target,mouse);CoUninitialize();}
 DWORD sent=0;bool ok=WriteFile(pipe,&result,sizeof(result),&sent,nullptr)!=FALSE;CloseHandle(pipe);return ok?0:1;
}
}
