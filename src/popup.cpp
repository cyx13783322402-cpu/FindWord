#include "popup.h"
#include "editorial.h"
#include <windowsx.h>
#include <algorithm>
#include <vector>
#include <sstream>

using std::min;
using std::max;

namespace fw {
Popup* Popup::active=nullptr;
static constexpr UINT CloseMessage=WM_APP+41;

Popup::Popup(HINSTANCE instance){
    WNDCLASSEXW cls{sizeof(cls)};
    cls.hInstance=instance;
    cls.lpfnWndProc=Proc;
    cls.lpszClassName=L"FindWord.Popup";
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    // Remove CS_DROPSHADOW - use DWM shadow instead
    RegisterClassExW(&cls);
    window=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
        cls.lpszClassName,L"",WS_POPUP,0,0,1,1,nullptr,nullptr,instance,this);

    // Apply DWM rounded corners
    editorial::ApplyEditorialWindowFrame(window, false);
}

void Popup::releaseFonts(){
    for(auto f:{headingFont,bodyFont,badgeFont,footerFont,posBoldFont})
        if(f)DeleteObject(f);
    headingFont=bodyFont=badgeFont=footerFont=posBoldFont=nullptr;
}

void Popup::fonts(){
    releaseFonts();
    auto make=[&](int size,int weight,const wchar_t* face){
        return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,face);
    };

    // English heading uses Georgia Bold, body uses Microsoft YaHei UI
    headingFont=make(24,FW_BOLD,editorial::IsEnglishWord(word)?L"Georgia":L"Microsoft YaHei UI");
    bodyFont=make(15,FW_NORMAL,L"Microsoft YaHei UI");
    badgeFont=make(12,FW_NORMAL,L"Segoe UI");
    footerFont=make(11,FW_NORMAL,L"Microsoft YaHei UI");
    posBoldFont=make(15,FW_BOLD,L"Microsoft YaHei UI");
}

Popup::~Popup(){
    Hide();
    if(window)DestroyWindow(window);
    releaseFonts();
}

void Popup::Hide(){
    if(keyboard){UnhookWindowsHookEx(keyboard);keyboard=nullptr;}
    if(mouse){UnhookWindowsHookEx(mouse);mouse=nullptr;}
    if(foreground){UnhookWinEvent(foreground);foreground=nullptr;}
    KillTimer(window,1);
    ShowWindow(window,SW_HIDE);
    if(active==this)active=nullptr;
}

void Popup::Show(const std::wstring& title,const std::wstring& meta,const std::wstring& text,POINT position,const RECT* bounds,HWND original,bool prompt){
    // Legacy interface - construct PopupContent and delegate to ShowStructured
    PopupContent content{title,L"",meta,L"",text,prompt};
    ShowStructured(content,position,bounds,original);
}

void Popup::ShowStructured(const PopupContent& content,POINT position,const RECT* bounds,HWND original){
    Hide();

    // Store content
    word=content.title;
    lemma=content.lemma;
    phonetic=content.phonetic;
    pos=content.pos;
    body=content.body;
    isPrompt=content.prompt;
    source=original;
    scroll=0;

    // Build metadata for legacy compatibility
    metadata.clear();
    if(!lemma.empty()){
        metadata=L"原型 "+lemma;
        if(!phonetic.empty())metadata+=L"  ·  "+phonetic;
        if(!pos.empty())metadata+=L"  ·  "+pos;
    }else{
        metadata=phonetic;
        if(!pos.empty()){
            if(!metadata.empty())metadata+=L"  ·  ";
            metadata+=pos;
        }
    }

    POINT monitorPoint=bounds?POINT{(bounds->left+bounds->right)/2,(bounds->top+bounds->bottom)/2}:position;
    HMONITOR monitor=MonitorFromPoint(monitorPoint,MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor,&info);

    SetWindowPos(window,HWND_TOPMOST,position.x,position.y,1,1,SWP_NOACTIVATE);
    dpi=static_cast<int>(GetDpiForWindow(window));
    fonts();

    int width=min(px(400),static_cast<int>(info.rcWork.right-info.rcWork.left));

    // Calculate header height based on badge presence
    bool hasBadges=(!lemma.empty() || !phonetic.empty() || !pos.empty());
    headerHeight=hasBadges?px(88):px(54);

    // Measure body text height with proper line spacing
    HDC dc=GetDC(window);
    auto old=SelectObject(dc,bodyFont);

    bodyHeight=0;
    std::wistringstream stream(body);
    std::wstring line;
    while(std::getline(stream,line)){
        if(line.empty()){
            bodyHeight+=px(6);
            continue;
        }

        RECT r{0,0,width-px(40),0};
        DrawTextW(dc,line.c_str(),static_cast<int>(line.size()),&r,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
        bodyHeight+=r.bottom+px(6);
    }

    SelectObject(dc,old);
    ReleaseDC(window,dc);

    int maxHeight=min(px(440),static_cast<int>(info.rcWork.bottom-info.rcWork.top)-px(16));
    int height=min(maxHeight,headerHeight+max(px(30),bodyHeight)+px(50));
    viewport=max(px(20),height-headerHeight-px(50));

    int x=bounds?bounds->left:position.x+px(12);
    int y=bounds?bounds->bottom+px(8):position.y+px(18);

    if(y+height>info.rcWork.bottom)
        y=(bounds?bounds->top:position.y)-height-px(8);

    x=std::clamp(x,static_cast<int>(info.rcWork.left),static_cast<int>(info.rcWork.right)-width);
    y=std::clamp(y,static_cast<int>(info.rcWork.top),max(static_cast<int>(info.rcWork.top),static_cast<int>(info.rcWork.bottom)-height));

    active=this;
    keyboard=SetWindowsHookExW(WH_KEYBOARD_LL,KeyHook,GetModuleHandleW(nullptr),0);
    mouse=SetWindowsHookExW(WH_MOUSE_LL,MouseHook,GetModuleHandleW(nullptr),0);
    foreground=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,ForegroundHook,0,0,WINEVENT_OUTOFCONTEXT);

    // For test compatibility: SetWindowText with full content
    SetWindowTextW(window,(word+L"\n"+metadata+L"\n"+body).c_str());
    SetWindowPos(window,HWND_TOPMOST,x,y,width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    InvalidateRect(window,nullptr,FALSE);
    UpdateWindow(window);

    if(content.prompt)SetTimer(window,1,2400,nullptr);
}

void Popup::paint(HDC dc){
    RECT client;
    GetClientRect(window,&client);

    // Create memory DC for double buffering
    HDC memDC=CreateCompatibleDC(dc);
    HBITMAP memBitmap=CreateCompatibleBitmap(dc,client.right,client.bottom);
    auto oldBitmap=SelectObject(memDC,memBitmap);

    // Initialize GDI+
    Gdiplus::Graphics graphics(memDC);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    using namespace editorial;

    // Fill ivory paper background
    Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255,252,251,248));
    graphics.FillRectangle(&bgBrush,0,0,client.right,client.bottom);

    // Draw warm stone border
    Gdiplus::Pen borderPen(Gdiplus::Color(255,228,221,209),1.0f);
    graphics.DrawRectangle(&borderPen,0,0,client.right-1,client.bottom-1);

    // Draw Oxford green bookmark on left
    COLORREF bookmarkColor=isPrompt?WarmAmber:OxfordGreen;
    Gdiplus::SolidBrush bookmarkBrush(Gdiplus::Color(255,GetRValue(bookmarkColor),GetGValue(bookmarkColor),GetBValue(bookmarkColor)));
    Gdiplus::GraphicsPath bookmarkPath;
    AddRoundedRect(bookmarkPath,Gdiplus::RectF(pxf(16),pxf(18),pxf(4),pxf(24)),pxf(2));
    graphics.FillPath(&bookmarkBrush,&bookmarkPath);

    // Draw heading - currentY is in physical pixels
    int currentY=px(18);
    Gdiplus::SolidBrush inkBrush(Gdiplus::Color(255,36,32,29));
    Gdiplus::Font headFont(memDC,headingFont);
    Gdiplus::StringFormat headFormat;
    headFormat.SetAlignment(Gdiplus::StringAlignmentNear);
    Gdiplus::RectF headRect(pxf(28),static_cast<float>(currentY),static_cast<float>(client.right)-pxf(48),pxf(32));
    graphics.DrawString(word.c_str(),static_cast<INT>(word.length()),&headFont,headRect,&headFormat,&inkBrush);

    currentY+=px(32);

    // Draw badges if present
    bool hasBadges=(!lemma.empty() || !phonetic.empty() || !pos.empty());
    if(hasBadges){
        float badgeX=pxf(28);
        Gdiplus::Font badgeTextFont(L"Segoe UI",pxf(11),Gdiplus::FontStyleRegular,Gdiplus::UnitPixel);

        if(!phonetic.empty()){
            std::wstring phoneticText=NormalizePhonetic(phonetic);
            Gdiplus::SolidBrush sandBrush(Gdiplus::Color(255,243,239,232));
            Gdiplus::SolidBrush auxBrush(Gdiplus::Color(255,87,83,78));

            Gdiplus::RectF measureRect;
            graphics.MeasureString(phoneticText.c_str(),static_cast<INT>(phoneticText.length()),&badgeTextFont,Gdiplus::PointF(0,0),&measureRect);

            Gdiplus::GraphicsPath badgePath;
            float badgeWidth=measureRect.Width+pxf(16);
            AddRoundedRect(badgePath,Gdiplus::RectF(badgeX,static_cast<float>(currentY),badgeWidth,pxf(22)),pxf(11));
            graphics.FillPath(&sandBrush,&badgePath);

            Gdiplus::StringFormat centered;
            centered.SetAlignment(Gdiplus::StringAlignmentCenter);
            centered.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            graphics.DrawString(phoneticText.c_str(),static_cast<INT>(phoneticText.length()),&badgeTextFont,
                Gdiplus::RectF(badgeX,static_cast<float>(currentY),badgeWidth,pxf(22)),&centered,&auxBrush);

            badgeX+=badgeWidth+pxf(8);
        }

        if(!lemma.empty()){
            std::wstring lemmaText=L"原型 "+lemma;
            Gdiplus::SolidBrush lightGreenBrush(Gdiplus::Color(255,234,244,240));
            Gdiplus::SolidBrush greenTextBrush(Gdiplus::Color(255,31,110,88));
            Gdiplus::Pen greenPen(Gdiplus::Color(255,195,223,213),1.0f);

            Gdiplus::RectF measureRect;
            graphics.MeasureString(lemmaText.c_str(),static_cast<INT>(lemmaText.length()),&badgeTextFont,Gdiplus::PointF(0,0),&measureRect);

            Gdiplus::GraphicsPath badgePath;
            float badgeWidth=measureRect.Width+pxf(16);
            AddRoundedRect(badgePath,Gdiplus::RectF(badgeX,static_cast<float>(currentY),badgeWidth,pxf(22)),pxf(11));
            graphics.FillPath(&lightGreenBrush,&badgePath);
            graphics.DrawPath(&greenPen,&badgePath);

            Gdiplus::StringFormat centered;
            centered.SetAlignment(Gdiplus::StringAlignmentCenter);
            centered.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            graphics.DrawString(lemmaText.c_str(),static_cast<INT>(lemmaText.length()),&badgeTextFont,
                Gdiplus::RectF(badgeX,static_cast<float>(currentY),badgeWidth,pxf(22)),&centered,&greenTextBrush);

            badgeX+=badgeWidth+pxf(8);
        }

        if(!pos.empty()){
            Gdiplus::SolidBrush warmWhiteBrush(Gdiplus::Color(255,245,241,234));
            Gdiplus::SolidBrush grayBrownBrush(Gdiplus::Color(255,120,113,108));
            Gdiplus::Pen warmBorderPen(Gdiplus::Color(255,229,222,201),1.0f);

            Gdiplus::RectF measureRect;
            graphics.MeasureString(pos.c_str(),static_cast<INT>(pos.length()),&badgeTextFont,Gdiplus::PointF(0,0),&measureRect);

            Gdiplus::GraphicsPath badgePath;
            float badgeWidth=measureRect.Width+pxf(16);
            AddRoundedRect(badgePath,Gdiplus::RectF(badgeX,static_cast<float>(currentY),badgeWidth,pxf(22)),pxf(11));
            graphics.FillPath(&warmWhiteBrush,&badgePath);
            graphics.DrawPath(&warmBorderPen,&badgePath);

            Gdiplus::StringFormat centered;
            centered.SetAlignment(Gdiplus::StringAlignmentCenter);
            centered.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            graphics.DrawString(pos.c_str(),static_cast<INT>(pos.length()),&badgeTextFont,
                Gdiplus::RectF(badgeX,static_cast<float>(currentY),badgeWidth,pxf(22)),&centered,&grayBrownBrush);
        }

        currentY+=px(28);
    }

    // Draw subtle divider at headerHeight - px(8)
    Gdiplus::Pen dividerPen(Gdiplus::Color(255,237,232,223),1.0f);
    graphics.DrawLine(&dividerPen,px(20),headerHeight-px(8),client.right-px(20),headerHeight-px(8));

    // Draw body text with POS highlighting
    SetBkMode(memDC,TRANSPARENT);
    SelectObject(memDC,bodyFont);

    RECT clipRect{px(20),headerHeight,client.right-px(20),headerHeight+viewport};
    SaveDC(memDC);
    IntersectClipRect(memDC,clipRect.left,clipRect.top,clipRect.right,clipRect.bottom);

    int textY=headerHeight-scroll;
    std::wistringstream stream(body);
    std::wstring line;

    while(std::getline(stream,line)){
        if(line.empty()){
            textY+=px(6);
            continue;
        }

        RECT lineRect{px(20),textY,client.right-px(20),textY+px(200)};
        auto parsed=ParsePosPrefix(line);

        if(parsed.found){
            // Draw POS in Oxford green bold using pre-created font
            SetTextColor(memDC,OxfordGreen);
            auto oldFont=SelectObject(memDC,posBoldFont);
            RECT posRect=lineRect;
            DrawTextW(memDC,parsed.pos.c_str(),static_cast<int>(parsed.pos.length()),&posRect,DT_SINGLELINE|DT_NOPREFIX|DT_CALCRECT);
            DrawTextW(memDC,parsed.pos.c_str(),static_cast<int>(parsed.pos.length()),&lineRect,DT_SINGLELINE|DT_NOPREFIX);
            SelectObject(memDC,oldFont);

            // Draw rest in body text color
            SetTextColor(memDC,BodyText);
            SelectObject(memDC,bodyFont);
            lineRect.left+=posRect.right-posRect.left+px(4);
            DrawTextW(memDC,parsed.rest.c_str(),static_cast<int>(parsed.rest.length()),&lineRect,DT_WORDBREAK|DT_NOPREFIX);

            RECT heightCalc=lineRect;
            heightCalc.left=px(20);
            DrawTextW(memDC,line.c_str(),static_cast<int>(line.length()),&heightCalc,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
            textY+=heightCalc.bottom-heightCalc.top+px(6);
        }else{
            SetTextColor(memDC,BodyText);
            DrawTextW(memDC,line.c_str(),static_cast<int>(line.length()),&lineRect,DT_WORDBREAK|DT_NOPREFIX);
            RECT heightCalc=lineRect;
            DrawTextW(memDC,line.c_str(),static_cast<int>(line.length()),&heightCalc,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
            textY+=heightCalc.bottom-heightCalc.top+px(6);
        }
    }

    RestoreDC(memDC,-1);

    // Draw scrollbar if needed - viewport is already physical pixels
    if(bodyHeight>viewport){
        float scrollRatio=static_cast<float>(viewport)/static_cast<float>(bodyHeight);
        float thumbHeight=max(pxf(30),static_cast<float>(viewport)*scrollRatio);
        float scrollRange=static_cast<float>(viewport)-thumbHeight;
        float scrollPos=scrollRange*(static_cast<float>(scroll)/static_cast<float>(max(1,bodyHeight-viewport)));

        Gdiplus::SolidBrush scrollBrush(Gdiplus::Color(200,214,207,196));
        Gdiplus::GraphicsPath scrollPath;
        AddRoundedRect(scrollPath,Gdiplus::RectF(static_cast<float>(client.right)-pxf(10),static_cast<float>(headerHeight)+scrollPos,pxf(4),thumbHeight),pxf(2));
        graphics.FillPath(&scrollBrush,&scrollPath);
    }

    // Draw footer - footerY is physical pixels
    int footerY=client.bottom-px(32);
    Gdiplus::Pen footerDividerPen(Gdiplus::Color(255,237,232,223),1.0f);
    graphics.DrawLine(&footerDividerPen,px(20),footerY,client.right-px(20),footerY);

    footerY+=px(10);
    SelectObject(memDC,footerFont);
    SetTextColor(memDC,FooterText);

    if(bodyHeight>viewport){
        RECT leftFooter{px(20),footerY,client.right-px(140),client.bottom};
        DrawTextW(memDC,L"滚轮翻阅释义",-1,&leftFooter,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    }

    // Draw keycap [Esc] - keycapX is physical pixels
    int keycapX=client.right-px(124);
    Gdiplus::SolidBrush keycapBg(Gdiplus::Color(255,243,239,232));
    Gdiplus::Pen keycapTopPen(Gdiplus::Color(255,221,213,199),1.0f);

    Gdiplus::GraphicsPath keycapPath;
    AddRoundedRect(keycapPath,Gdiplus::RectF(static_cast<float>(keycapX),static_cast<float>(footerY+px(1)),pxf(32),pxf(18)),pxf(4));
    graphics.FillPath(&keycapBg,&keycapPath);
    graphics.DrawPath(&keycapTopPen,&keycapPath);

    Gdiplus::Font keycapFont(L"Consolas",pxf(10),Gdiplus::FontStyleBold,Gdiplus::UnitPixel);
    Gdiplus::SolidBrush keycapTextBrush(Gdiplus::Color(255,120,113,108));
    Gdiplus::StringFormat keycapFormat;
    keycapFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
    keycapFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    graphics.DrawString(L"Esc",3,&keycapFont,Gdiplus::RectF(static_cast<float>(keycapX),static_cast<float>(footerY+px(1)),pxf(32),pxf(18)),&keycapFormat,&keycapTextBrush);

    RECT rightFooter{keycapX+px(36),footerY,client.right-px(20),client.bottom};
    DrawTextW(memDC,L"或点击外部关闭",-1,&rightFooter,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);

    // Blit to screen
    BitBlt(dc,0,0,client.right,client.bottom,memDC,0,0,SRCCOPY);

    SelectObject(memDC,oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

LRESULT CALLBACK Popup::Proc(HWND w,UINT msg,WPARAM a,LPARAM b){
    auto p=reinterpret_cast<Popup*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(msg==WM_NCCREATE){
        p=static_cast<Popup*>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams);
        SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(p));
    }
    if(p)switch(msg){
        case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps;
            HDC dc=BeginPaint(w,&ps);
            p->paint(dc);
            EndPaint(w,&ps);
            return 0;
        }
        case WM_MOUSEWHEEL:
            p->scroll=std::clamp(p->scroll-GET_WHEEL_DELTA_WPARAM(a)/WHEEL_DELTA*p->px(48),
                0,max(0,p->bodyHeight-p->viewport));
            InvalidateRect(w,nullptr,FALSE);
            return 0;
        case WM_TIMER:
        case CloseMessage:
        case WM_CLOSE:
            p->Hide();
            return 0;
        case WM_DPICHANGED:
            return 0;
    }
    return DefWindowProcW(w,msg,a,b);
}

LRESULT CALLBACK Popup::KeyHook(int n,WPARAM a,LPARAM b){
    if(n==HC_ACTION&&active&&(a==WM_KEYDOWN||a==WM_SYSKEYDOWN)&&
       reinterpret_cast<KBDLLHOOKSTRUCT*>(b)->vkCode==VK_ESCAPE){
        PostMessageW(active->window,CloseMessage,0,0);
        return 1;
    }
    return CallNextHookEx(nullptr,n,a,b);
}

LRESULT CALLBACK Popup::MouseHook(int n,WPARAM a,LPARAM b){
    if(n==HC_ACTION&&active&&(a==WM_LBUTTONDOWN||a==WM_RBUTTONDOWN||a==WM_MBUTTONDOWN||a==WM_XBUTTONDOWN)){
        RECT rect;
        GetWindowRect(active->window,&rect);
        if(!PtInRect(&rect,reinterpret_cast<MSLLHOOKSTRUCT*>(b)->pt))
            PostMessageW(active->window,CloseMessage,0,0);
    }
    return CallNextHookEx(nullptr,n,a,b);
}

void CALLBACK Popup::ForegroundHook(HWINEVENTHOOK,DWORD,HWND w,LONG,LONG,DWORD,DWORD){
    if(active&&w!=active->window&&w!=active->source)
        PostMessageW(active->window,CloseMessage,0,0);
}
}
