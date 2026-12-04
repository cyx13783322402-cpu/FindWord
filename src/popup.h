#pragma once
#include <windows.h>
#include <string>
namespace fw {
struct PopupContent {
    std::wstring title;
    std::wstring lemma;
    std::wstring phonetic;
    std::wstring pos;
    std::wstring body;
    bool prompt = false;
};

class Popup {
 HWND window=nullptr;
 HFONT headingFont=nullptr,bodyFont=nullptr,badgeFont=nullptr,footerFont=nullptr,posBoldFont=nullptr;
 std::wstring word,metadata,body,lemma,phonetic,pos;
 int dpi=96,scroll=0,bodyHeight=0,viewport=0,headerHeight=0;
 bool isPrompt=false;
 HHOOK keyboard=nullptr,mouse=nullptr;HWINEVENTHOOK foreground=nullptr;HWND source=nullptr;
 static Popup* active;
 static LRESULT CALLBACK Proc(HWND,UINT,WPARAM,LPARAM);
 static LRESULT CALLBACK KeyHook(int,WPARAM,LPARAM);
 static LRESULT CALLBACK MouseHook(int,WPARAM,LPARAM);
 static void CALLBACK ForegroundHook(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD);
 int px(int x)const{return MulDiv(x,dpi,96);}
 float pxf(float x)const{return x*dpi/96.0f;}
 void fonts();void paint(HDC);void releaseFonts();
public:
 explicit Popup(HINSTANCE instance);~Popup();
 void Show(const std::wstring& title,const std::wstring& meta,const std::wstring& text,POINT mouse,const RECT* bounds,HWND original,bool prompt);
 void ShowStructured(const PopupContent& content,POINT mouse,const RECT* bounds,HWND original);
 void Hide();
};
}
