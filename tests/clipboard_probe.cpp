#include <windows.h>
#include <iostream>
#include <string>

void describe(const char* label,HWND w){
 DWORD pid=0;GetWindowThreadProcessId(w,&pid);wchar_t path[32768]{};DWORD size=32768;
 HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
 if(process){QueryFullProcessImageNameW(process,0,path,&size);CloseHandle(process);}
 wchar_t cls[128]{};GetClassNameW(w,cls,128);
 std::cout<<label<<" hwnd="<<reinterpret_cast<UINT_PTR>(w)<<" pid="<<pid;
 std::wcout<<L" class="<<cls<<L" exe="<<path<<L"\n";
}
int main(int argc,char** argv){
 if(argc>1&&std::string(argv[1])=="--formats"){
  if(!OpenClipboard(nullptr)){std::cout<<"open-error="<<GetLastError()<<'\n';return 1;}
  UINT format=0;
  while((format=EnumClipboardFormats(format))!=0){
   wchar_t name[256]{};GetClipboardFormatNameW(format,name,256);auto data=GetClipboardData(format);
   std::cout<<"format="<<format;std::wcout<<L" name="<<name;
   if(format==CF_BITMAP||format==CF_DSPBITMAP){BITMAP bitmap{};GetObjectW(data,sizeof(bitmap),&bitmap);std::cout<<" bitmap="<<bitmap.bmWidth<<'x'<<bitmap.bmHeight<<" bytes="<<static_cast<long long>(bitmap.bmWidthBytes)*bitmap.bmHeight;}
   else std::cout<<" bytes="<<(data?GlobalSize(data):0);
   std::cout<<'\n';
  }
  CloseClipboard();return 0;
 }
 DWORD wanted=argc>1?strtoul(argv[1],nullptr,10):0;
 DWORD previous=0;
 for(int i=0;i<1200;++i){
  DWORD seq=GetClipboardSequenceNumber();
  if(seq!=previous){previous=seq;std::cout<<"clipboard-sequence="<<seq<<"\n";describe("foreground",GetForegroundWindow());describe("clipboard-owner",GetClipboardOwner());std::cout.flush();}
  if(wanted){
   struct Search{DWORD pid;HWND found;};Search search{wanted,nullptr};
   EnumWindows([](HWND w,LPARAM arg)->BOOL{auto s=reinterpret_cast<Search*>(arg);DWORD p=0;GetWindowThreadProcessId(w,&p);wchar_t name[64]{};GetClassNameW(w,name,64);if(p==s->pid&&IsWindowVisible(w)&&wcscmp(name,L"FindWord.Popup")==0){s->found=w;return FALSE;}return TRUE;},reinterpret_cast<LPARAM>(&search));
   if(search.found){wchar_t caption[2048]{};GetWindowTextW(search.found,caption,2048);char utf8[8192]{};WideCharToMultiByte(CP_UTF8,0,caption,-1,utf8,sizeof(utf8),nullptr,nullptr);std::cout<<"popup="<<utf8<<"\n";return 0;}
  }
  Sleep(50);
 }
}
