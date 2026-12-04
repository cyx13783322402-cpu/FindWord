@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"
where cl >nul 2>nul
if %errorlevel% neq 0 (
 if exist "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" (
  call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
 ) else (
  set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
  if exist "!VSWHERE!" (
   for /f "usebackq tokens=*" %%i in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    if exist "%%i\Common7\Tools\VsDevCmd.bat" (
     call "%%i\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
    )
   )
  )
 )
)
where cl >nul 2>nul
if %errorlevel% neq 0 (
 echo Error: cl.exe not found. Please run from Visual Studio Developer Command Prompt or install Visual Studio.
 exit /b 1
)
if not exist build mkdir build
set CPPFLAGS=/nologo /std:c++17 /EHsc /O2 /MT /utf-8 /W4 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /Isrc /Ivendor
if not exist build\sqlite3.obj (
cl /nologo /O2 /MT /TC /DSQLITE_OMIT_LOAD_EXTENSION /DSQLITE_DEFAULT_CACHE_SIZE=-2048 /c vendor\sqlite3.c /Fobuild\sqlite3.obj
if errorlevel 1 exit /b 1
)
cl %CPPFLAGS% tests\core_tests.cpp src\core.cpp build\sqlite3.obj /Febuild\core_tests.exe /Fobuild\ /link user32.lib
if errorlevel 1 exit /b 1
if "%1"=="tests" exit /b 0
set FW_OUTPUT=dist\FindWord.exe
if "%1"=="stage" (
if not exist build\release mkdir build\release
set FW_OUTPUT=build\release\FindWord.exe
)
if "%1"=="integration" (
if not exist build\release mkdir build\release
set FW_OUTPUT=build\release\FindWord-integration.exe
set CPPFLAGS=%CPPFLAGS% /DFINDWORD_TESTING
)
rc /nologo /fo build\app.res src\app.rc
if errorlevel 1 exit /b 1
cl %CPPFLAGS% src\app.cpp src\startup.cpp src\settings_view.cpp src\popup.cpp src\core.cpp src\capture.cpp build\sqlite3.obj build\app.res /Fe%FW_OUTPUT% /Fobuild\ /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib ole32.lib oleaut32.lib comctl32.lib comdlg32.lib uiautomationcore.lib psapi.lib advapi32.lib
exit /b %errorlevel%

