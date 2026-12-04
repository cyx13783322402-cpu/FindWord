#include "startup.h"
#include <shellapi.h>
#include <iostream>

int main(){
 int fails=0,checks=0;auto check=[&](bool ok,const char* label){++checks;if(!ok){++fails;std::cerr<<"FAIL "<<label<<'\n';}};
 const std::wstring key=L"Software\\FindWord.Tests\\Startup-"+std::to_wstring(GetCurrentProcessId());
 try{
  fw::StartupRegistration registration(key);
  check(registration.Read().empty(),"startup is off when absent");
  for(const auto& directory:{std::wstring(L"D:\\词库 空格"),std::wstring(L"D:\\")}){
   auto command=fw::StartupCommand(L"C:\\应用 程序\\FindWord.exe",directory);
   int count=0;auto args=CommandLineToArgvW(command.c_str(),&count);
   check(args&&count==3&&std::wstring(args[0])==L"C:\\应用 程序\\FindWord.exe"&&std::wstring(args[1])==L"--data-dir"&&std::wstring(args[2])==directory,"startup command round trips spaces Unicode and trailing slash");
   if(args)LocalFree(args);
   registration.Set(true,command);
   check(fw::StartupRegistration(key).Read()==command,"startup persists across new reader");
  }
  registration.Set(false,L"");check(registration.Read().empty(),"disable removes startup value");
  registration.Set(false,L"");check(registration.Read().empty(),"disable is idempotent");
  bool tooLong=false;try{registration.Set(true,std::wstring(261,L'x'));}catch(const std::exception&){tooLong=true;}
  check(tooLong&&registration.Read().empty(),"overlong Run command is rejected without enabling startup");
  // An overlong registry path must surface the underlying error.
  bool rejected=false;try{fw::StartupRegistration(std::wstring(32768,L'x')).Set(true,L"command");}catch(const std::exception&){rejected=true;}
  check(rejected,"registry write errors are surfaced");
 }catch(const std::exception& e){check(false,e.what());}
 RegDeleteKeyW(HKEY_CURRENT_USER,key.c_str());
 std::cout<<checks-fails<<'/'<<checks<<" PASS\n";return fails?1:0;
}

