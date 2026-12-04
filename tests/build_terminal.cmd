@echo off
setlocal
cd /d "%~dp0.."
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
where cl >nul 2>nul
if %errorlevel% neq 0 (
 echo Error: cl.exe not found. Please run from Visual Studio Developer Command Prompt or install Visual Studio.
 exit /b 1
)
if not exist build\terminal-tests mkdir build\terminal-tests
cl /nologo /std:c++17 /EHsc /O2 /MT /utf-8 /W4 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /Isrc tests\terminal_capture_tests.cpp /Febuild\terminal-tests\MobaXterm.exe /Fobuild\terminal-tests\ /link user32.lib gdi32.lib ole32.lib oleaut32.lib uiautomationcore.lib advapi32.lib
exit /b %errorlevel%
