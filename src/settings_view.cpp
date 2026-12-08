#include "settings_view.h"
#include "editorial.h"
#include <commctrl.h>
#include <filesystem>
#include <algorithm>
#include <vector>

using std::min;
using std::max;

namespace fw {
using namespace settings;
using namespace editorial;

namespace {

std::wstring countText(size_t value){
    auto text=std::to_wstring(value);
    for(int i=static_cast<int>(text.size())-3;i>0;i-=3)
        text.insert(static_cast<size_t>(i),L",");
    return text;
}

// Hotkey control subclass - draws keycap-style input while keeping native HKM_* functionality
LRESULT CALLBACK HotkeySubclass(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam,UINT_PTR,DWORD_PTR){
    if(msg==WM_PAINT){
        PAINTSTRUCT ps;
        HDC dc=BeginPaint(hwnd,&ps);

        RECT client;
        GetClientRect(hwnd,&client);

        // Get DPI and create scaling lambda
        int dpi=static_cast<int>(GetDpiForWindow(hwnd));
        if(!dpi)dpi=96;
        auto s=[&](float v){return v*dpi/96.0f;};

        // Create memory DC
        HDC memDC=CreateCompatibleDC(dc);
        HBITMAP memBitmap=CreateCompatibleBitmap(dc,client.right,client.bottom);
        auto oldBitmap=SelectObject(memDC,memBitmap);

        Gdiplus::Graphics graphics(memDC);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

        bool hasFocus=(GetFocus()==hwnd);
        bool enabled=IsWindowEnabled(hwnd);

        // Background
        COLORREF bgColor=hasFocus?IvoryPaper:RGB(245,242,235);
        if(!enabled)bgColor=RGB(240,237,230);

        Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255,GetRValue(bgColor),GetGValue(bgColor),GetBValue(bgColor)));
        Gdiplus::GraphicsPath bgPath;
        AddRoundedRect(bgPath,Gdiplus::RectF(0,0,static_cast<float>(client.right),static_cast<float>(client.bottom)),s(6.0f));
        graphics.FillPath(&bgBrush,&bgPath);

        // Border with focus glow
        if(hasFocus){
            Gdiplus::Pen focusPen(Gdiplus::Color(255,31,110,88),1.5f);
            graphics.DrawPath(&focusPen,&bgPath);

            // Subtle glow
            Gdiplus::Pen glowPen(Gdiplus::Color(40,31,110,88),3.0f);
            graphics.DrawPath(&glowPen,&bgPath);
        }else{
            COLORREF borderColor=enabled?SandGray:RGB(225,220,210);
            Gdiplus::Pen borderPen(Gdiplus::Color(255,GetRValue(borderColor),GetGValue(borderColor),GetBValue(borderColor)),1.0f);
            graphics.DrawPath(&borderPen,&bgPath);
        }

        // Get hotkey value
        WORD value=static_cast<WORD>(SendMessageW(hwnd,HKM_GETHOTKEY,0,0));
        BYTE key=LOBYTE(value);
        BYTE mods=HIBYTE(value);

        if(key){
            // Draw keycaps
            std::vector<std::wstring> keys;
            if(mods&HOTKEYF_CONTROL)keys.push_back(L"Ctrl");
            if(mods&HOTKEYF_ALT)keys.push_back(L"Alt");
            if(mods&HOTKEYF_SHIFT)keys.push_back(L"Shift");

            // Main key name
            wchar_t keyName[64]=L"";
            if(key>=VK_F1&&key<=VK_F24){
                swprintf_s(keyName,L"F%d",key-VK_F1+1);
            }else if(key>='A'&&key<='Z'){
                keyName[0]=static_cast<wchar_t>(key);
                keyName[1]=0;
            }else if(key>='0'&&key<='9'){
                keyName[0]=static_cast<wchar_t>(key);
                keyName[1]=0;
            }else{
                UINT scanCode=MapVirtualKeyW(key,MAPVK_VK_TO_VSC);
                GetKeyNameTextW(scanCode<<16,keyName,64);
            }
            if(keyName[0])keys.push_back(keyName);

            // Draw keycaps
            Gdiplus::Font keycapFont(L"Segoe UI",s(11.0f),Gdiplus::FontStyleRegular,Gdiplus::UnitPixel);
            Gdiplus::StringFormat keycapFormat;
            keycapFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
            keycapFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);

            Gdiplus::SolidBrush keycapBg(Gdiplus::Color(255,252,251,248));
            Gdiplus::Pen keycapTopPen(Gdiplus::Color(255,222,215,202),1.0f);
            Gdiplus::Pen keycapBottomPen(Gdiplus::Color(255,207,198,184),2.0f);
            Gdiplus::SolidBrush keycapText(Gdiplus::Color(255,36,32,29));
            Gdiplus::SolidBrush plusText(Gdiplus::Color(255,120,113,108));

            float x=s(10.0f);
            for(size_t i=0;i<keys.size();++i){
                Gdiplus::RectF measureRect;
                graphics.MeasureString(keys[i].c_str(),static_cast<INT>(keys[i].length()),&keycapFont,Gdiplus::PointF(0,0),&measureRect);
                float keycapWidth=max(s(28.0f),measureRect.Width+s(16.0f));

                Gdiplus::GraphicsPath keycapPath;
                AddRoundedRect(keycapPath,Gdiplus::RectF(x,static_cast<float>(client.bottom)/2.0f-s(9.0f),keycapWidth,s(18.0f)),s(4.0f));
                graphics.FillPath(&keycapBg,&keycapPath);
                graphics.DrawPath(&keycapTopPen,&keycapPath);

                // Bottom shadow
                Gdiplus::RectF shadowRect(x,static_cast<float>(client.bottom)/2.0f+s(7.0f),keycapWidth,2.0f);
                graphics.DrawRectangle(&keycapBottomPen,shadowRect);

                graphics.DrawString(keys[i].c_str(),static_cast<INT>(keys[i].length()),&keycapFont,
                    Gdiplus::RectF(x,static_cast<float>(client.bottom)/2.0f-s(9.0f),keycapWidth,s(18.0f)),&keycapFormat,&keycapText);

                x+=keycapWidth+s(4.0f);

                if(i<keys.size()-1){
                    graphics.DrawString(L"+",1,&keycapFont,Gdiplus::PointF(x,static_cast<float>(client.bottom)/2.0f-s(6.0f)),&plusText);
                    x+=s(14.0f);
                }
            }

            // Hide caret
            HideCaret(hwnd);
        }else{
            // Placeholder
            Gdiplus::Font placeholderFont(L"Microsoft YaHei UI",s(12.0f),Gdiplus::FontStyleRegular,Gdiplus::UnitPixel);
            Gdiplus::SolidBrush placeholderBrush(Gdiplus::Color(180,120,113,108));
            Gdiplus::StringFormat placeholderFormat;
            placeholderFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);

            graphics.DrawString(L"点击此处按下快捷键…",-1,&placeholderFont,
                Gdiplus::RectF(s(10.0f),0,static_cast<float>(client.right)-s(20.0f),static_cast<float>(client.bottom)),
                &placeholderFormat,&placeholderBrush);

            HideCaret(hwnd);
        }

        BitBlt(dc,0,0,client.right,client.bottom,memDC,0,0,SRCCOPY);
        SelectObject(memDC,oldBitmap);
        DeleteObject(memBitmap);
        DeleteDC(memDC);

        EndPaint(hwnd,&ps);
        return 0;
    }

    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_KEYDOWN||msg==WM_KEYUP||msg==WM_SYSKEYDOWN){
        LRESULT result=DefSubclassProc(hwnd,msg,wParam,lParam);
        InvalidateRect(hwnd,nullptr,FALSE);
        return result;
    }
    if(msg==HKM_SETHOTKEY){
        LRESULT result=DefSubclassProc(hwnd,msg,wParam,lParam);
        InvalidateRect(hwnd,nullptr,FALSE);
        return result;
    }
    if(msg==WM_NCDESTROY){
        RemoveWindowSubclass(hwnd,HotkeySubclass,1);
    }

    return DefSubclassProc(hwnd,msg,wParam,lParam);
}

// Toggle switch subclass - draws capsule switch while keeping BS_AUTOCHECKBOX functionality
LRESULT CALLBACK ToggleSubclass(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam,UINT_PTR,DWORD_PTR){
    if(msg==WM_PAINT){
        PAINTSTRUCT ps;
        HDC dc=BeginPaint(hwnd,&ps);

        RECT client;
        GetClientRect(hwnd,&client);

        // Get DPI and create scaling lambda
        int dpi=static_cast<int>(GetDpiForWindow(hwnd));
        if(!dpi)dpi=96;
        auto s=[&](float v){return v*dpi/96.0f;};

        // Create memory DC
        HDC memDC=CreateCompatibleDC(dc);
        HBITMAP memBitmap=CreateCompatibleBitmap(dc,client.right,client.bottom);
        auto oldBitmap=SelectObject(memDC,memBitmap);

        Gdiplus::Graphics graphics(memDC);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

        // Fill card background
        Gdiplus::SolidBrush cardBrush(Gdiplus::Color(255,252,251,248));
        graphics.FillRectangle(&cardBrush,0,0,client.right,client.bottom);

        bool checked=(SendMessageW(hwnd,BM_GETCHECK,0,0)==BST_CHECKED);
        bool enabled=IsWindowEnabled(hwnd);
        bool hover=(GetPropW(hwnd,L"FindWord.Hover")!=nullptr);

        // Get text
        wchar_t text[256]={};
        GetWindowTextW(hwnd,text,256);

        // Draw label
        HFONT font=reinterpret_cast<HFONT>(SendMessageW(hwnd,WM_GETFONT,0,0));
        Gdiplus::Font labelFont(memDC,font);
        COLORREF textColor=enabled?MainInk:RGB(168,162,158);
        Gdiplus::SolidBrush labelBrush(Gdiplus::Color(255,GetRValue(textColor),GetGValue(textColor),GetBValue(textColor)));
        Gdiplus::StringFormat labelFormat;
        labelFormat.SetAlignment(Gdiplus::StringAlignmentNear);
        labelFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        graphics.DrawString(text,static_cast<INT>(wcslen(text)),&labelFont,
            Gdiplus::RectF(0,0,static_cast<float>(client.right)-s(46.0f),static_cast<float>(client.bottom)),
            &labelFormat,&labelBrush);

        // Draw toggle switch on right
        float switchX=static_cast<float>(client.right)-s(45.0f);
        float switchY=static_cast<float>(client.bottom)/2.0f-s(11.0f);

        COLORREF trackColor=checked?OxfordGreen:SandGray;
        if(hover&&enabled){
            if(checked)trackColor=RGB(28,118,95);
            else trackColor=RGB(205,196,185);
        }

        Gdiplus::SolidBrush trackBrush(Gdiplus::Color(255,GetRValue(trackColor),GetGValue(trackColor),GetBValue(trackColor)));
        Gdiplus::GraphicsPath trackPath;
        AddRoundedRect(trackPath,Gdiplus::RectF(switchX,switchY,s(40.0f),s(22.0f)),s(11.0f));
        graphics.FillPath(&trackBrush,&trackPath);

        // Draw slider knob
        float knobX=checked?(switchX+s(22.0f)):(switchX+s(2.0f));
        Gdiplus::SolidBrush knobBrush(Gdiplus::Color(255,255,255,255));

        // Shadow
        Gdiplus::SolidBrush shadowBrush(Gdiplus::Color(30,0,0,0));
        graphics.FillEllipse(&shadowBrush,knobX+0.5f,switchY+s(3.5f),s(16.0f),s(16.0f));

        graphics.FillEllipse(&knobBrush,knobX,switchY+s(3.0f),s(16.0f),s(16.0f));

        BitBlt(dc,0,0,client.right,client.bottom,memDC,0,0,SRCCOPY);
        SelectObject(memDC,oldBitmap);
        DeleteObject(memBitmap);
        DeleteDC(memDC);

        EndPaint(hwnd,&ps);
        return 0;
    }

    if(msg==WM_ERASEBKGND)return 1;
    if(msg==BM_SETCHECK||msg==WM_LBUTTONUP){
        LRESULT result=DefSubclassProc(hwnd,msg,wParam,lParam);
        InvalidateRect(hwnd,nullptr,FALSE);
        return result;
    }
    if(msg==WM_MOUSEMOVE){
        if(!GetPropW(hwnd,L"FindWord.Hover")){
            SetPropW(hwnd,L"FindWord.Hover",reinterpret_cast<HANDLE>(1));
            TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};
            TrackMouseEvent(&track);
            InvalidateRect(hwnd,nullptr,FALSE);
        }
    }
    if(msg==WM_MOUSELEAVE){
        RemovePropW(hwnd,L"FindWord.Hover");
        InvalidateRect(hwnd,nullptr,FALSE);
    }
    if(msg==WM_NCDESTROY){
        RemovePropW(hwnd,L"FindWord.Hover");
        RemoveWindowSubclass(hwnd,ToggleSubclass,2);
    }

    return DefSubclassProc(hwnd,msg,wParam,lParam);
}

// Progress bar subclass - draws rounded progress bar
LRESULT CALLBACK ProgressSubclass(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam,UINT_PTR,DWORD_PTR){
    if(msg==WM_PAINT){
        PAINTSTRUCT ps;
        HDC dc=BeginPaint(hwnd,&ps);

        RECT client;
        GetClientRect(hwnd,&client);

        // Get DPI and create scaling lambda
        int dpi=static_cast<int>(GetDpiForWindow(hwnd));
        if(!dpi)dpi=96;
        auto s=[&](float v){return v*dpi/96.0f;};

        // Create memory DC
        HDC memDC=CreateCompatibleDC(dc);
        HBITMAP memBitmap=CreateCompatibleBitmap(dc,client.right,client.bottom);
        auto oldBitmap=SelectObject(memDC,memBitmap);

        Gdiplus::Graphics graphics(memDC);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

        // Fill card background
        Gdiplus::SolidBrush cardBrush(Gdiplus::Color(255,252,251,248));
        graphics.FillRectangle(&cardBrush,0,0,client.right,client.bottom);

        // Get progress value (0-100)
        int progress=static_cast<int>(SendMessageW(hwnd,PBM_GETPOS,0,0));

        // Draw warm sand track
        Gdiplus::SolidBrush trackBrush(Gdiplus::Color(255,237,232,223));
        Gdiplus::GraphicsPath trackPath;
        float trackHeight=s(6.0f);
        AddRoundedRect(trackPath,Gdiplus::RectF(0,static_cast<float>(client.bottom)/2.0f-trackHeight/2.0f,
            static_cast<float>(client.right),trackHeight),trackHeight/2.0f);
        graphics.FillPath(&trackBrush,&trackPath);

        // Draw Oxford green fill
        if(progress>0){
            float fillWidth=static_cast<float>(client.right)*progress/100.0f;
            if(fillWidth>0){
                Gdiplus::SolidBrush fillBrush(Gdiplus::Color(255,31,110,88));
                Gdiplus::GraphicsPath fillPath;
                AddRoundedRect(fillPath,Gdiplus::RectF(0,static_cast<float>(client.bottom)/2.0f-trackHeight/2.0f,
                    fillWidth,trackHeight),trackHeight/2.0f);
                graphics.FillPath(&fillBrush,&fillPath);
            }
        }

        BitBlt(dc,0,0,client.right,client.bottom,memDC,0,0,SRCCOPY);
        SelectObject(memDC,oldBitmap);
        DeleteObject(memBitmap);
        DeleteDC(memDC);

        EndPaint(hwnd,&ps);
        return 0;
    }

    if(msg==WM_ERASEBKGND)return 1;
    if(msg==PBM_SETPOS||msg==PBM_DELTAPOS||msg==PBM_SETRANGE||msg==PBM_SETRANGE32){
        LRESULT result=DefSubclassProc(hwnd,msg,wParam,lParam);
        InvalidateRect(hwnd,nullptr,FALSE);
        return result;
    }
    if(msg==WM_NCDESTROY){
        RemoveWindowSubclass(hwnd,ProgressSubclass,4);
    }

    return DefSubclassProc(hwnd,msg,wParam,lParam);
}

// Button hover tracking
LRESULT CALLBACK ButtonHover(HWND button,UINT msg,WPARAM a,LPARAM b,UINT_PTR,DWORD_PTR){
    if(msg==WM_MOUSEMOVE&&!GetPropW(button,L"FindWord.Hover")){
        SetPropW(button,L"FindWord.Hover",reinterpret_cast<HANDLE>(1));
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,button,0};
        TrackMouseEvent(&track);
        InvalidateRect(button,nullptr,FALSE);
    }else if(msg==WM_MOUSELEAVE){
        RemovePropW(button,L"FindWord.Hover");
        InvalidateRect(button,nullptr,FALSE);
    }else if(msg==WM_NCDESTROY){
        RemovePropW(button,L"FindWord.Hover");
        RemoveWindowSubclass(button,ButtonHover,3);
    }
    return DefSubclassProc(button,msg,a,b);
}

} // anonymous namespace

int SettingsView::px(int value)const{return MulDiv(value,dpi,96);}

SettingsView::SettingsView(HWND w,HINSTANCE i):window(w),instance(i){
    backgroundBrush=CreateSolidBrush(WarmParchment);
    cardBrush=CreateSolidBrush(IvoryPaper);
    createControls();
    Layout();
}

SettingsView::~SettingsView(){
    releaseFonts();
    DeleteObject(backgroundBrush);
    DeleteObject(cardBrush);
}

void SettingsView::releaseFonts(){
    for(auto font:{bodyFont,titleFont,sectionFont,smallFont})
        if(font)DeleteObject(font);
    bodyFont=titleFont=sectionFont=smallFont=nullptr;
}

void SettingsView::createControls(){
    auto add=[&](const wchar_t* cls,const wchar_t* text,DWORD style,int id){
        return CreateWindowW(cls,text,WS_CHILD|WS_VISIBLE|style,0,0,1,1,window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),instance,nullptr);
    };

    add(L"STATIC",L"FindWord",SS_NOPREFIX,BrandId);
    add(L"STATIC",L"离线英汉词典 · 静享牛津书卷阅读体验",SS_NOPREFIX,SubtitleId);
    add(L"STATIC",L"本地词库",SS_NOPREFIX,DictionaryTitleId);
    add(L"STATIC",L"尚未导入",SS_RIGHT|SS_NOPREFIX,CountId);
    add(L"STATIC",L"选择你的英汉词库",SS_ENDELLIPSIS|SS_NOPREFIX,FileId);
    add(L"STATIC",L"支持 UTF-8 CSV，也可使用 ECDICT 格式",SS_PATHELLIPSIS|SS_NOPREFIX,SourceId);
    add(L"BUTTON",L"导入词库…",BS_OWNERDRAW|WS_TABSTOP,ImportId);
    add(L"BUTTON",L"移除词库",BS_OWNERDRAW|WS_TABSTOP,RemoveId);
    add(L"STATIC",L"",SS_NOPREFIX,StatusId);
    HWND progress=add(PROGRESS_CLASSW,L"导入进度",PBS_SMOOTH,ProgressId);
    SendDlgItemMessageW(window,ProgressId,PBM_SETRANGE32,0,100);
    SetWindowSubclass(progress,ProgressSubclass,4,0);
    ShowWindow(GetDlgItem(window,ProgressId),SW_HIDE);

    add(L"STATIC",L"快捷键与启动",SS_NOPREFIX,HotkeyTitleId);
    add(L"STATIC",L"查词快捷键",SS_NOPREFIX,HotkeyLabelId);

    // Create hotkey control and remove system borders
    HWND hk=add(HOTKEY_CLASSW,L"",WS_TABSTOP,HotkeyId);
    LONG exStyle=GetWindowLongW(hk,GWL_EXSTYLE);
    SetWindowLongPtrW(hk,GWL_EXSTYLE,exStyle&~WS_EX_CLIENTEDGE);
    LONG style=GetWindowLongW(hk,GWL_STYLE);
    SetWindowLongPtrW(hk,GWL_STYLE,style&~WS_BORDER);
    SetWindowPos(hk,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_FRAMECHANGED);
    SetWindowSubclass(hk,HotkeySubclass,1,0);

    add(L"STATIC",L"鼠标侧键(&M)",SS_LEFT,MouseButtonLabelId);
    HWND mouseButton=add(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP,MouseButtonId);
    for(const auto* choice:{L"关闭（默认）",L"后退侧键（XButton1）",L"前进侧键（XButton2）"})
        SendMessageW(mouseButton,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(choice));
    SendMessageW(mouseButton,CB_SETCURSEL,0,0);

    add(L"BUTTON",L"保存设置",BS_OWNERDRAW|WS_TABSTOP,SaveId);

    // Create checkboxes with autocheckbox style - subclass for custom paint only
    HWND copyCheck=add(L"BUTTON",L"取词失败时，自动复制选中的文本",BS_AUTOCHECKBOX|WS_TABSTOP,CopyId);
    SetWindowSubclass(copyCheck,ToggleSubclass,2,0);

    add(L"STATIC",L"会尽量保留并恢复原有剪贴板内容。",SS_NOPREFIX,FallbackHintId);

    HWND startupCheck=add(L"BUTTON",L"开机自启动（登录 Windows 后驻留托盘）",BS_AUTOCHECKBOX|WS_TABSTOP,StartupId);
    SetWindowSubclass(startupCheck,ToggleSubclass,2,0);

    add(L"STATIC",L"选中英文单词，按快捷键或已设置的侧键查词。关闭此窗口后继续在托盘运行。",SS_NOPREFIX,FooterId);

    // Setup button hover tracking
    for(auto id:{ImportId,RemoveId,SaveId})
        SetWindowSubclass(GetDlgItem(window,id),ButtonHover,3,0);
}

void SettingsView::Layout(){
    dpi=static_cast<int>(GetDpiForWindow(window));
    if(!dpi)dpi=96;

    auto make=[&](int size,int weight,const wchar_t* face){
        return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,face);
    };

    auto oldFonts={bodyFont,titleFont,sectionFont,smallFont};
    bodyFont=make(14,FW_NORMAL,L"Microsoft YaHei UI");
    titleFont=make(26,FW_BOLD,L"Georgia");
    sectionFont=make(16,FW_SEMIBOLD,L"Microsoft YaHei UI");
    smallFont=make(12,FW_NORMAL,L"Microsoft YaHei UI");

    struct Position {int id,x,y,w,h;};
    for(auto p:{
        Position{BrandId,76,20,240,38},
        {SubtitleId,28,66,580,22},
        {DictionaryTitleId,44,121,250,24},
        {CountId,320,124,274,20},
        {FileId,44,161,550,26},
        {SourceId,44,194,550,22},
        {ImportId,44,233,154,38},
        {RemoveId,210,233,116,38},
        {StatusId,44,287,550,40},
        {ProgressId,44,334,550,6},
        {HotkeyTitleId,44,383,550,24},
        {HotkeyLabelId,44,420,114,24},
        {HotkeyId,163,413,260,36},
        {MouseButtonLabelId,44,461,114,24},
        {MouseButtonId,163,458,260,104},
        {SaveId,441,453,153,36},
        {CopyId,44,493,550,28},
        {FallbackHintId,66,522,526,20},
        {StartupId,44,544,550,28},
        {FooterId,28,601,582,20}
    }){
        HWND child=GetDlgItem(window,p.id);
        SetWindowPos(child,nullptr,px(p.x),px(p.y),px(p.w),px(p.h),SWP_NOZORDER|SWP_NOACTIVATE);

        HFONT font=bodyFont;
        if(p.id==BrandId)font=titleFont;
        if(p.id==DictionaryTitleId||p.id==HotkeyTitleId||p.id==FileId)font=sectionFont;
        if(p.id==SourceId||p.id==CountId||p.id==FallbackHintId||p.id==FooterId||p.id==StatusId)font=smallFont;

        SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
    }

    for(auto f:oldFonts)if(f)DeleteObject(f);
    InvalidateRect(window,nullptr,TRUE);
}

void SettingsView::Update(const SettingsState& value){
    state=value;

    std::wstring filename=state.hasDictionary?
        (state.source.empty()?L"本地英汉词库":std::filesystem::path(state.source).filename().wstring()):
        L"选择你的英汉词库";
    SetDlgItemTextW(window,FileId,filename.c_str());

    auto storage=state.hasDictionary?
        L"已保存到："+state.storagePath:
        L"支持 UTF-8 CSV，也可使用 ECDICT 格式";
    SetDlgItemTextW(window,SourceId,storage.c_str());

    auto count=state.hasDictionary?
        countText(state.entries)+L" 词条 · 已就绪":
        L"尚未导入词库";
    SetDlgItemTextW(window,CountId,count.c_str());

    SetDlgItemTextW(window,ImportId,state.importing?L"正在导入…":
        state.hasDictionary?L"更换词库…":L"导入词库…");
    SetDlgItemTextW(window,StatusId,state.status.c_str());

    EnableWindow(GetDlgItem(window,ImportId),!state.busy);
    EnableWindow(GetDlgItem(window,RemoveId),!state.busy&&state.hasDictionary);
    EnableWindow(GetDlgItem(window,SaveId),!state.busy);
    EnableWindow(GetDlgItem(window,HotkeyId),!state.busy);
    EnableWindow(GetDlgItem(window,MouseButtonId),!state.busy);
    EnableWindow(GetDlgItem(window,CopyId),!state.busy);
    EnableWindow(GetDlgItem(window,StartupId),!state.busy);

    SendDlgItemMessageW(window,ProgressId,PBM_SETPOS,state.progress,0);
    ShowWindow(GetDlgItem(window,ProgressId),state.importing?SW_SHOWNA:SW_HIDE);

    InvalidateRect(GetDlgItem(window,StatusId),nullptr,TRUE);
    InvalidateRect(GetDlgItem(window,CountId),nullptr,TRUE);
}

void SettingsView::paint(HDC dc){
    RECT client;
    GetClientRect(window,&client);

    // Create memory DC
    HDC memDC=CreateCompatibleDC(dc);
    HBITMAP memBitmap=CreateCompatibleBitmap(dc,client.right,client.bottom);
    auto oldBitmap=SelectObject(memDC,memBitmap);

    Gdiplus::Graphics graphics(memDC);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    // Fill warm parchment background
    Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255,246,243,236));
    graphics.FillRectangle(&bgBrush,0,0,client.right,client.bottom);

    // Draw two ivory cards with shadows
    auto drawCard=[&](int x,int y,int w,int h){
        Gdiplus::GraphicsPath cardPath;
        AddRoundedRect(cardPath,Gdiplus::RectF(static_cast<float>(px(x)),static_cast<float>(px(y)),
            static_cast<float>(px(w)),static_cast<float>(px(h))),static_cast<float>(px(14)));

        // Soft shadow
        Gdiplus::SolidBrush shadowBrush(Gdiplus::Color(12,60,45,30));
        Gdiplus::GraphicsPath shadowPath;
        AddRoundedRect(shadowPath,Gdiplus::RectF(static_cast<float>(px(x)+1),static_cast<float>(px(y)+2),
            static_cast<float>(px(w)),static_cast<float>(px(h))),static_cast<float>(px(14)));
        graphics.FillPath(&shadowBrush,&shadowPath);

        // Card
        Gdiplus::SolidBrush cardBrushGdi(Gdiplus::Color(255,252,251,248));
        graphics.FillPath(&cardBrushGdi,&cardPath);

        // Border
        Gdiplus::Pen borderPen(Gdiplus::Color(255,228,221,209),1.0f);
        graphics.DrawPath(&borderPen,&cardPath);
    };

    drawCard(24,104,592,248);
    drawCard(24,367,592,218);

    // Draw brand icon (36x36 rounded square with "F")
    Gdiplus::LinearGradientBrush iconGradient(
        Gdiplus::Point(px(28),px(24)),
        Gdiplus::Point(px(60),px(56)),
        Gdiplus::Color(255,31,110,88),
        Gdiplus::Color(255,23,86,69)
    );
    Gdiplus::GraphicsPath iconPath;
    AddRoundedRect(iconPath,Gdiplus::RectF(pxf(28),pxf(24),pxf(36),pxf(36)),pxf(10));
    graphics.FillPath(&iconGradient,&iconPath);

    // Draw "F" in icon
    Gdiplus::Font iconFont(L"Georgia",pxf(20),Gdiplus::FontStyleBold,Gdiplus::UnitPixel);
    Gdiplus::SolidBrush iconTextBrush(Gdiplus::Color(255,252,251,248));
    Gdiplus::StringFormat iconFormat;
    iconFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
    iconFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    graphics.DrawString(L"F",1,&iconFont,Gdiplus::RectF(pxf(28),pxf(24),pxf(36),pxf(32)),&iconFormat,&iconTextBrush);

    // Decorative line under F
    Gdiplus::Pen decorPen(Gdiplus::Color(255,252,251,248),pxf(2));
    graphics.DrawLine(&decorPen,px(38),px(50),px(54),px(50));

    BitBlt(dc,0,0,client.right,client.bottom,memDC,0,0,SRCCOPY);
    SelectObject(memDC,oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

void SettingsView::drawButton(const DRAWITEMSTRUCT& item){
    bool disabled=(item.itemState&ODS_DISABLED)!=0;
    bool pressed=(item.itemState&ODS_SELECTED)!=0;
    bool hover=GetPropW(item.hwndItem,L"FindWord.Hover")!=nullptr;
    bool primary=item.CtlID==ImportId;

    // Create memory DC
    HDC memDC=CreateCompatibleDC(item.hDC);
    HBITMAP memBitmap=CreateCompatibleBitmap(item.hDC,item.rcItem.right-item.rcItem.left,item.rcItem.bottom-item.rcItem.top);
    auto oldBitmap=SelectObject(memDC,memBitmap);

    Gdiplus::Graphics graphics(memDC);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    // Fill card background
    Gdiplus::SolidBrush cardBrushGdi(Gdiplus::Color(255,252,251,248));
    graphics.FillRectangle(&cardBrushGdi,0,0,item.rcItem.right-item.rcItem.left,item.rcItem.bottom-item.rcItem.top);

    COLORREF fill,outline,ink;
    if(primary){
        fill=disabled?RGB(200,195,185):pressed?OxfordGreenPressed:hover?OxfordGreenHover:OxfordGreen;
        outline=fill;
        ink=disabled?RGB(230,225,215):RGB(255,255,255);
    }else{
        fill=disabled?RGB(240,237,230):pressed?RGB(234,227,216):hover?SandPillBg:IvoryPaper;
        outline=disabled?RGB(220,215,205):pressed?RGB(205,195,180):RGB(212,204,192);
        ink=disabled?RGB(155,150,145):MainInk;
    }

    Gdiplus::SolidBrush fillBrush(Gdiplus::Color(255,GetRValue(fill),GetGValue(fill),GetBValue(fill)));
    Gdiplus::Pen outlinePen(Gdiplus::Color(255,GetRValue(outline),GetGValue(outline),GetBValue(outline)),1.0f);
    Gdiplus::GraphicsPath btnPath;
    AddRoundedRect(btnPath,Gdiplus::RectF(0.5f,0.5f,
        static_cast<float>(item.rcItem.right-item.rcItem.left-1),
        static_cast<float>(item.rcItem.bottom-item.rcItem.top-1)),9.0f);
    graphics.FillPath(&fillBrush,&btnPath);
    graphics.DrawPath(&outlinePen,&btnPath);

    // Draw text
    wchar_t text[128]={};
    GetWindowTextW(item.hwndItem,text,128);

    HFONT font=reinterpret_cast<HFONT>(SendMessageW(item.hwndItem,WM_GETFONT,0,0));
    Gdiplus::Font btnFont(memDC,font);
    Gdiplus::SolidBrush textBrush(Gdiplus::Color(255,GetRValue(ink),GetGValue(ink),GetBValue(ink)));
    Gdiplus::StringFormat textFormat;
    textFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
    textFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);

    graphics.DrawString(text,static_cast<INT>(wcslen(text)),&btnFont,
        Gdiplus::RectF(0,0,static_cast<float>(item.rcItem.right-item.rcItem.left),
        static_cast<float>(item.rcItem.bottom-item.rcItem.top)),&textFormat,&textBrush);

    // Focus rect
    if((item.itemState&ODS_FOCUS)&&!(item.itemState&ODS_NOFOCUSRECT)){
        Gdiplus::Pen focusPen(Gdiplus::Color(120,31,110,88),1.0f);
        focusPen.SetDashStyle(Gdiplus::DashStyleDot);
        graphics.DrawRectangle(&focusPen,4.0f,4.0f,
            static_cast<float>(item.rcItem.right-item.rcItem.left-9),
            static_cast<float>(item.rcItem.bottom-item.rcItem.top-9));
    }

    BitBlt(item.hDC,item.rcItem.left,item.rcItem.top,
        item.rcItem.right-item.rcItem.left,item.rcItem.bottom-item.rcItem.top,
        memDC,0,0,SRCCOPY);

    SelectObject(memDC,oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

bool SettingsView::HandleMessage(UINT message,WPARAM a,LPARAM b,LRESULT& result){
    switch(message){
    case WM_ERASEBKGND:
        result=1;
        return true;
    case WM_PAINT:{
        PAINTSTRUCT ps;
        auto dc=BeginPaint(window,&ps);
        paint(dc);
        EndPaint(window,&ps);
        result=0;
        return true;
    }
    case WM_DRAWITEM:{
        auto item=reinterpret_cast<DRAWITEMSTRUCT*>(b);
        if(item&&item->CtlType==ODT_BUTTON){
            drawButton(*item);
            result=TRUE;
            return true;
        }
        break;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:{
        int id=GetDlgCtrlID(reinterpret_cast<HWND>(b));
        auto dc=reinterpret_cast<HDC>(a);
        SetBkMode(dc,TRANSPARENT);

        bool outside=id==BrandId||id==SubtitleId||id==FooterId;
        COLORREF color=MainInk;

        if(id==SubtitleId||id==SourceId||id==FallbackHintId||id==FooterId)
            color=AuxiliaryText;
        if(id==CountId)
            color=state.hasDictionary?SuccessGreen:AuxiliaryText;
        if(id==StatusId)
            color=state.tone==StatusTone::Error?ErrorRed:
                  state.tone==StatusTone::Success?SuccessGreen:AuxiliaryText;

        SetTextColor(dc,color);
        SetBkColor(dc,outside?WarmParchment:IvoryPaper);
        result=reinterpret_cast<LRESULT>(outside?backgroundBrush:cardBrush);
        return true;
    }
    }
    return false;
}

float SettingsView::pxf(float value)const{return value*dpi/96.0f;}
}
