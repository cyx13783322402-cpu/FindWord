#pragma once
#include <windows.h>
#include <string>

namespace fw {
namespace settings {
enum ControlId {
    ImportId=101,RemoveId=102,HotkeyId=103,SaveId=104,StatusId=105,
    SourceId=106,CopyId=107,ProgressId=108,FileId=109,CountId=110,StartupId=111,MouseButtonId=112,
    BrandId=201,SubtitleId=202,DictionaryTitleId=203,HotkeyTitleId=204,
    HotkeyLabelId=205,FallbackHintId=206,FooterId=207,MouseButtonLabelId=208
};
}
enum class StatusTone {Neutral,Success,Error};
struct SettingsState {
    std::wstring source,status;
    size_t entries=0;
    bool hasDictionary=false,busy=false,importing=false;
    int progress=0;
    StatusTone tone=StatusTone::Neutral;
    std::wstring storagePath;
};
class SettingsView {
    HWND window;
    HINSTANCE instance;
    HFONT bodyFont=nullptr,titleFont=nullptr,sectionFont=nullptr,smallFont=nullptr;
    HBRUSH backgroundBrush=nullptr,cardBrush=nullptr;
    SettingsState state;
    int dpi=96;
    int px(int value)const;
    float pxf(float value)const;
    void createControls();
    void releaseFonts();
    void paint(HDC dc);
    void drawButton(const DRAWITEMSTRUCT& item);
public:
    SettingsView(HWND window,HINSTANCE instance);
    ~SettingsView();
    SettingsView(const SettingsView&)=delete;
    SettingsView& operator=(const SettingsView&)=delete;
    void Layout();
    void Update(const SettingsState& state);
    bool HandleMessage(UINT message,WPARAM wParam,LPARAM lParam,LRESULT& result);
    static constexpr int Width=640,Height=640;
};
}
