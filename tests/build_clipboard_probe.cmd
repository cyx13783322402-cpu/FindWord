@echo off
setlocal
cd /d "%~dp0.."
if not exist build mkdir build
where cl >nul 2>nul
if %errorlevel% neq 0 (
 if exist "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" (
  call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
 ) else (
  for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
   if exist "%%i\Common7\Tools\VsDevCmd.bat" (
    call "%%i\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
   )
  )
 )
)
cl /nologo /std:c++17 /EHsc /O2 /MT /utf-8 /W4 tests\clipboard_probe.cpp /Febuild\clipboard_probe.exe /Fobuild\ /link user32.lib gdi32.lib
exit /b %errorlevel%
