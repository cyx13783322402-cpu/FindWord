#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <optional>

namespace fw {
enum class CaptureStatus : int {Unavailable=0, Text=1, Multiple=2, NoSelection=3, Protected=4};
struct CaptureResult {CaptureStatus status=CaptureStatus::Unavailable;std::wstring text,message;RECT bounds{};bool hasBounds=false;bool usedCopy=false;};
struct ClipItem {UINT format;HGLOBAL data;};
struct ClipboardBackup {
 std::vector<ClipItem> items;DWORD sequence=0;
 ClipboardBackup()=default;ClipboardBackup(const ClipboardBackup&)=delete;ClipboardBackup& operator=(const ClipboardBackup&)=delete;
 ClipboardBackup(ClipboardBackup&& other) noexcept;ClipboardBackup& operator=(ClipboardBackup&& other) noexcept;
 ~ClipboardBackup();
};
std::optional<ClipboardBackup> SnapshotClipboard(HWND owner,std::wstring* failure=nullptr);
bool RestoreClipboard(HWND owner,ClipboardBackup& backup,DWORD expectedSequence,HWND expectedOwner);
CaptureResult CaptureByCopy(HWND target,HWND owner);
CaptureResult CaptureSelection(HWND target,POINT mouse,HWND owner,const std::wstring& exe,bool allowCopy=true);
int UiaHelper(HANDLE pipe,HWND target,POINT mouse);
}
