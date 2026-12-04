#include <windows.h>
#include <psapi.h>
#include <iostream>
#include <fstream>
#include <algorithm>
#include <chrono>
#include "core.h"
using Clock=std::chrono::steady_clock;
double elapsed(Clock::time_point start){return std::chrono::duration<double,std::milli>(Clock::now()-start).count();}
double cpu(HANDLE p){FILETIME c,e,k,u;if(!GetProcessTimes(p,&c,&e,&k,&u))return 0;ULARGE_INTEGER a,b;a.LowPart=k.dwLowDateTime;a.HighPart=k.dwHighDateTime;b.LowPart=u.dwLowDateTime;b.HighPart=u.dwHighDateTime;return static_cast<double>(a.QuadPart+b.QuadPart)/10000000.;}
BOOL CALLBACK closeWindow(HWND w,LPARAM data){DWORD id=0;GetWindowThreadProcessId(w,&id);if(id==static_cast<DWORD>(data)){wchar_t cls[128]{};GetClassNameW(w,cls,128);if(wcscmp(cls,L"FindWord.Control")==0)PostMessageW(w,WM_CLOSE,0,0);}return TRUE;}
int wmain(int argc,wchar_t** argv){
 try{
 if(argc>=3&&std::wstring(argv[1])==L"import"){
  auto dir=std::filesystem::absolute(L"build/benchmark-data");std::filesystem::create_directories(dir);auto db=dir/L"dictionary.db";auto start=Clock::now();auto stats=fw::Dictionary::Import(argv[2],db);double ms=elapsed(start);
  PROCESS_MEMORY_COUNTERS_EX memory{};memory.cb=sizeof(memory);GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory));
  std::cout<<"{\n  \"csvBytes\": "<<std::filesystem::file_size(argv[2])<<",\n  \"entries\": "<<stats.entries<<",\n  \"accepted\": "<<stats.accepted<<",\n  \"skipped\": "<<stats.skipped<<",\n  \"duplicates\": "<<stats.duplicates<<",\n  \"importMs\": "<<ms<<",\n  \"importPeakWorkingSetBytes\": "<<memory.PeakWorkingSetSize<<",\n  \"importPrivateBytes\": "<<memory.PrivateUsage<<",\n  \"dbBytes\": "<<std::filesystem::file_size(db)<<",\n";
  auto first=Clock::now();auto found=fw::Dictionary::Lookup(db,"hello");double cold=elapsed(first);if(!found)throw std::runtime_error("benchmark hello missing");std::vector<double> times;int hits=0;
  const char* words[]={"hello","function","manual","dictionary","word","query","window","return","filesystem","unlistedxyznotindictionary"};
  for(int i=0;i<3000;++i){auto t=Clock::now();if(fw::Dictionary::Lookup(db,words[i%10]))++hits;times.push_back(elapsed(t));}
  std::sort(times.begin(),times.end());std::cout<<"  \"firstQueryAfterImportMs\": "<<cold<<",\n  \"queryCount\": 3000,\n  \"queryHits\": "<<hits<<",\n  \"queryMedianMs\": "<<times[1500]<<",\n  \"queryP95Ms\": "<<times[2850]<<",\n  \"queryMaxMs\": "<<times.back()<<"\n}\n";return 0;
 }
 if(argc>=3&&std::wstring(argv[1])==L"idle"){
  int seconds=argc>=4?_wtoi(argv[3]):300;auto dir=std::filesystem::absolute(L"build/benchmark-data");auto ini=dir/L"settings.ini";WritePrivateProfileStringW(L"settings",L"hotkey",L"1914",ini.c_str()); // Ctrl+Alt+Shift+F11 avoids the compatibility instance's F2.
  auto exe=std::filesystem::absolute(argv[2]).wstring();std::wstring command=L"\""+exe+L"\" --data-dir \""+dir.wstring()+L"\"";STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION p{};
  if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&p))throw std::runtime_error("idle launch failed");WaitForInputIdle(p.hProcess,3000);Sleep(5000);
  auto start=Clock::now();double before=cpu(p.hProcess);SIZE_T maxPrivate=0,maxWs=0,finalPrivate=0,finalWs=0;bool alive=true;
  for(int i=0;i<seconds;++i){PROCESS_MEMORY_COUNTERS_EX m{};m.cb=sizeof(m);if(WaitForSingleObject(p.hProcess,0)==WAIT_OBJECT_0){alive=false;break;}if(GetProcessMemoryInfo(p.hProcess,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),sizeof(m))){maxPrivate=std::max(maxPrivate,m.PrivateUsage);maxWs=std::max(maxWs,m.WorkingSetSize);finalPrivate=m.PrivateUsage;finalWs=m.WorkingSetSize;}Sleep(1000);}
  double wall=elapsed(start)/1000.,delta=cpu(p.hProcess)-before;SYSTEM_INFO system;GetSystemInfo(&system);EnumWindows(closeWindow,static_cast<LPARAM>(p.dwProcessId));bool graceful=WaitForSingleObject(p.hProcess,3000)==WAIT_OBJECT_0;if(!graceful)TerminateProcess(p.hProcess,1);CloseHandle(p.hThread);CloseHandle(p.hProcess);
  std::cout<<"{\n  \"aliveThroughout\": "<<(alive?"true":"false")<<",\n  \"gracefulExit\": "<<(graceful?"true":"false")<<",\n  \"seconds\": "<<wall<<",\n  \"cpuSeconds\": "<<delta<<",\n  \"cpuSingleCorePercent\": "<<delta/wall*100<<",\n  \"cpuMachinePercent\": "<<delta/wall*100/system.dwNumberOfProcessors<<",\n  \"logicalProcessors\": "<<system.dwNumberOfProcessors<<",\n  \"maxPrivateBytes\": "<<maxPrivate<<",\n  \"maxWorkingSetBytes\": "<<maxWs<<",\n  \"finalPrivateBytes\": "<<finalPrivate<<",\n  \"finalWorkingSetBytes\": "<<finalWs<<"\n}\n";return alive&&graceful?0:1;
 }
 std::cerr<<"usage: benchmark import csv | idle exe [seconds]\n";return 2;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
