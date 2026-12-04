#pragma once
#include <windows.h>
#include <objidl.h>
#include <dwmapi.h>
#include <algorithm>
using std::min;
using std::max;
#include <gdiplus.h>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "gdiplus.lib")

namespace fw {
namespace editorial {

// Editorial Oxford color palette
constexpr COLORREF WarmParchment = RGB(246, 243, 236);
constexpr COLORREF IvoryPaper = RGB(252, 251, 248);
constexpr COLORREF SandPillBg = RGB(243, 239, 232);
constexpr COLORREF WarmStoneBorder = RGB(228, 221, 209);
constexpr COLORREF SubtleDivider = RGB(237, 232, 223);

constexpr COLORREF OxfordGreen = RGB(31, 110, 88);
constexpr COLORREF OxfordGreenHover = RGB(23, 86, 69);
constexpr COLORREF OxfordGreenPressed = RGB(17, 66, 53);
constexpr COLORREF LightGreenBadgeBg = RGB(234, 244, 240);
constexpr COLORREF LightGreenBadgeBorder = RGB(195, 223, 213);

constexpr COLORREF MainInk = RGB(36, 32, 29);
constexpr COLORREF BodyText = RGB(58, 53, 48);
constexpr COLORREF AuxiliaryText = RGB(120, 113, 108);
constexpr COLORREF FooterText = RGB(160, 152, 143);
constexpr COLORREF SuccessGreen = RGB(22, 101, 52);
constexpr COLORREF ErrorRed = RGB(180, 60, 58);

constexpr COLORREF WarmAmber = RGB(217, 119, 6);
constexpr COLORREF SandGray = RGB(214, 207, 196);
constexpr COLORREF KeyCapBottom = RGB(207, 198, 184);

// GDI+ RAII wrapper
class GdiplusSession {
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartupInput input;
public:
    GdiplusSession() {
        Gdiplus::GdiplusStartup(&token, &input, nullptr);
    }
    ~GdiplusSession() {
        if (token) Gdiplus::GdiplusShutdown(token);
    }
    GdiplusSession(const GdiplusSession&) = delete;
    GdiplusSession& operator=(const GdiplusSession&) = delete;
};

// Apply DWM rounded corners and caption color
inline void ApplyEditorialWindowFrame(HWND hwnd, bool captionTint) {
    // DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWCP_ROUND = 2
    constexpr int DWMWA_WINDOW_CORNER_PREFERENCE = 33;
    constexpr int DWMWCP_ROUND = 2;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &DWMWCP_ROUND, sizeof(DWMWCP_ROUND));

    if (captionTint) {
        // DWMWA_CAPTION_COLOR = 35, DWMWA_TEXT_COLOR = 36
        constexpr int DWMWA_CAPTION_COLOR = 35;
        constexpr int DWMWA_TEXT_COLOR = 36;
        COLORREF captionColor = WarmParchment;
        COLORREF textColor = MainInk;
        DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &captionColor, sizeof(captionColor));
        DwmSetWindowAttribute(hwnd, DWMWA_TEXT_COLOR, &textColor, sizeof(textColor));
    }
}

// Helper: Create rounded rectangle path
inline void AddRoundedRect(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& rect, float radius) {
    using namespace Gdiplus;
    float diameter = radius * 2.0f;
    RectF arc(rect.X, rect.Y, diameter, diameter);

    path.AddArc(arc, 180.0f, 90.0f);
    arc.X = rect.GetRight() - diameter;
    path.AddArc(arc, 270.0f, 90.0f);
    arc.Y = rect.GetBottom() - diameter;
    path.AddArc(arc, 0.0f, 90.0f);
    arc.X = rect.X;
    path.AddArc(arc, 90.0f, 90.0f);
    path.CloseFigure();
}

// Helper: Draw text with GDI+ antialiasing
inline void DrawTextAntialiased(Gdiplus::Graphics& g, const std::wstring& text,
    Gdiplus::Font& font, const Gdiplus::RectF& rect,
    Gdiplus::Brush& brush, Gdiplus::StringFormat& format) {
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
    g.DrawString(text.c_str(), static_cast<INT>(text.length()), &font, rect, &format, &brush);
}

// Helper: Check if word starts with ASCII letter (use Georgia)
inline bool IsEnglishWord(const std::wstring& word) {
    return !word.empty() && ((word[0] >= L'A' && word[0] <= L'Z') ||
                             (word[0] >= L'a' && word[0] <= L'z'));
}

// Helper: Normalize phonetic notation to /.../ format
inline std::wstring NormalizePhonetic(const std::wstring& phonetic) {
    if (phonetic.empty()) return L"";
    std::wstring result = phonetic;
    if (result[0] != L'/' && result[0] != L'[') result = L"/" + result;
    if (result.back() != L'/' && result.back() != L']') result += L"/";
    return result;
}

// Parse part-of-speech prefix from definition line
struct PosPrefix {
    std::wstring pos;
    std::wstring rest;
    bool found = false;
};

inline PosPrefix ParsePosPrefix(const std::wstring& line) {
    PosPrefix result;
    if (line.empty()) return result;

    const wchar_t* posList[] = {
        L"n.", L"v.", L"vt.", L"vi.", L"adj.", L"adv.",
        L"prep.", L"conj.", L"pron.", L"num.", L"art.", L"int."
    };

    for (const wchar_t* pos : posList) {
        size_t len = wcslen(pos);
        if (line.length() >= len && line.substr(0, len) == pos) {
            if (line.length() == len || line[len] == L' ' || line[len] >= 0x4E00) {
                result.found = true;
                result.pos = pos;
                result.rest = (line.length() > len) ? line.substr(len) : L"";
                return result;
            }
        }
    }
    return result;
}

} // namespace editorial
} // namespace fw
