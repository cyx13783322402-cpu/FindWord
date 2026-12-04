#include "startup.h"
#include <stdexcept>
#include <vector>
#include <utility>

namespace fw {
namespace {
struct Key {HKEY handle=nullptr;~Key(){if(handle)RegCloseKey(handle);}};
void require(LSTATUS code){
    if(code!=ERROR_SUCCESS)throw std::runtime_error("无法读写开机自启动设置，Windows 错误码："+std::to_string(code));
}
std::wstring quote(const std::wstring& value){
    std::wstring result=L"\"";size_t slashes=0;
    for(wchar_t c:value){
        if(c==L'\\'){++slashes;continue;}
        result.append(c==L'"'?slashes*2+1:slashes,L'\\');slashes=0;result+=c;
    }
    result.append(slashes*2,L'\\');result+=L'"';return result;
}
}
std::wstring StartupCommand(const std::wstring& exe,const std::wstring& directory){
    return quote(exe)+L" --data-dir "+quote(directory);
}
StartupRegistration::StartupRegistration(std::wstring subkey):key(std::move(subkey)){}
std::wstring StartupRegistration::Read() const{
    Key opened;auto status=RegOpenKeyExW(HKEY_CURRENT_USER,key.c_str(),0,KEY_QUERY_VALUE,&opened.handle);
    if(status==ERROR_FILE_NOT_FOUND)return {};require(status);
    DWORD bytes=0,type=0;status=RegQueryValueExW(opened.handle,L"FindWord",nullptr,&type,nullptr,&bytes);
    if(status==ERROR_FILE_NOT_FOUND)return {};require(status);
    if(type!=REG_SZ||bytes%sizeof(wchar_t)||bytes>65536)throw std::runtime_error("开机自启动项格式无效");
    std::vector<wchar_t> data(bytes/sizeof(wchar_t)+1,L'\0');
    require(RegQueryValueExW(opened.handle,L"FindWord",nullptr,&type,reinterpret_cast<BYTE*>(data.data()),&bytes));
    return data.data();
}
void StartupRegistration::Set(bool enabled,const std::wstring& command) const{
    Key opened;
    if(enabled){
        if(command.empty()||command.size()>260)throw std::runtime_error("自启动命令为空或超过 Windows Run 项的 260 字符限制，请缩短程序或数据目录路径");
        require(RegCreateKeyExW(HKEY_CURRENT_USER,key.c_str(),0,nullptr,0,KEY_SET_VALUE,nullptr,&opened.handle,nullptr));
        require(RegSetValueExW(opened.handle,L"FindWord",0,REG_SZ,reinterpret_cast<const BYTE*>(command.c_str()),static_cast<DWORD>((command.size()+1)*sizeof(wchar_t))));
    }else{
        auto status=RegOpenKeyExW(HKEY_CURRENT_USER,key.c_str(),0,KEY_SET_VALUE,&opened.handle);
        if(status==ERROR_FILE_NOT_FOUND)return;require(status);
        status=RegDeleteValueW(opened.handle,L"FindWord");if(status!=ERROR_FILE_NOT_FOUND)require(status);
    }
}
}

