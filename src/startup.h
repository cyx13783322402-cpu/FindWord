#pragma once
#include <windows.h>
#include <string>

namespace fw {
std::wstring StartupCommand(const std::wstring& exe,const std::wstring& directory);
class StartupRegistration {
    std::wstring key;
public:
#ifdef FINDWORD_TESTING
    explicit StartupRegistration(std::wstring subkey=L"Software\\FindWord.Tests\\Application\\Run");
#else
    explicit StartupRegistration(std::wstring subkey=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run");
#endif
    std::wstring Read() const;
    void Set(bool enabled,const std::wstring& command) const;
};
}
