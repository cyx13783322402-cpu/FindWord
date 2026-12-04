#include <windows.h>
#include <thread>
#include <iostream>
#include <algorithm>
#include "capture.h"
#include "bitmap_clipboard_guard.h"

int fails=0,checks=0;
void check(bool ok,const char* msg){++checks;if(!ok){++fails;std::cerr<<"FAIL "<<msg<<"\n";}}
bool openFixtureClipboard(HWND owner){for(int i=0;i<40;++i){if(OpenClipboard(owner))return true;Sleep(5);}return false;}
bool putText(HWND owner,const wchar_t* text,UINT rich=0){
 if(!openFixtureClipboard(owner)){std::cerr<<"fixture OpenClipboard(write) error "<<GetLastError()<<"\n";return false;}EmptyClipboard();size_t size=(wcslen(text)+1)*sizeof(wchar_t);auto h=GlobalAlloc(GMEM_MOVEABLE,size);memcpy(GlobalLock(h),text,size);GlobalUnlock(h);SetClipboardData(CF_UNICODETEXT,h);
 if(rich){auto r=GlobalAlloc(GMEM_MOVEABLE,12);memcpy(GlobalLock(r),"{\\rtf1 hi}",11);GlobalUnlock(r);SetClipboardData(rich,r);}CloseClipboard();return true;
}
std::wstring readText(){if(!openFixtureClipboard(nullptr)){std::cerr<<"fixture OpenClipboard(read) error "<<GetLastError()<<"\n";return {};}auto h=GetClipboardData(CF_UNICODETEXT);std::wstring s;if(h){auto p=static_cast<wchar_t*>(GlobalLock(h));if(p){s=p;GlobalUnlock(h);}}CloseClipboard();return s;}
int main(int argc,char**){
 if(argc>1){if(OpenClipboard(nullptr)){UINT f=0;while((f=EnumClipboardFormats(f))){wchar_t name[256]{};GetClipboardFormatNameW(f,name,256);std::wcout<<f<<L" "<<name<<L"\n";}CloseClipboard();}return 0;}
 using namespace fw;HWND owner=CreateWindowW(L"STATIC",L"clipboard test",WS_OVERLAPPED,0,0,10,10,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 BitmapClipboardGuard imageClipboard(owner);
 // Refuse to alter an existing unsupported clipboard. Empty clipboard is safe too.
 auto original=SnapshotClipboard(owner);
 if(!original){std::cerr<<"FAIL existing clipboard cannot be safely backed up; tests stopped without changing clipboard\n";return 1;}
 UINT rich=RegisterClipboardFormatW(L"Rich Text Format");check(putText(owner,L"original",rich),"write original fixture");
 auto snapshot=SnapshotClipboard(owner);check(snapshot.has_value(),"snapshot text + RTF");
 check(putText(owner,L"word"),"write selection fixture");auto seq=GetClipboardSequenceNumber();auto clipOwner=GetClipboardOwner();
 check(snapshot&&RestoreClipboard(owner,*snapshot,seq,clipOwner),"restore all formats");check(readText()==L"original","restore original text");check(IsClipboardFormatAvailable(rich)!=FALSE,"restore RTF");
 auto concurrency=SnapshotClipboard(owner);check(putText(owner,L"selected"),"write concurrent fixture");auto oldSeq=GetClipboardSequenceNumber();check(putText(owner,L"new user copy"),"write newer clipboard fixture");
 check(concurrency&&!RestoreClipboard(owner,*concurrency,oldSeq,owner),"do not overwrite concurrent copy");check(readText()==L"new user copy","concurrent copy preserved");
 // Unknown registered formats are now attempted (best-effort copy), not refused.
 UINT custom=RegisterClipboardFormatW(L"FindWord.Test.Unsupported");if(openFixtureClipboard(owner)){auto h=GlobalAlloc(GMEM_MOVEABLE,8);memset(GlobalLock(h),0,8);GlobalUnlock(h);SetClipboardData(custom,h);CloseClipboard();}
 check(SnapshotClipboard(owner).has_value(),"unknown registered format is copied best-effort");

 // A screenshot must not block copy fallback, and its pixels must survive.
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=2;
 info.bmiHeader.biHeight=-2;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
 void* pixels=nullptr;auto bitmap=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
 const DWORD expectedPixels[4]={0x00112233,0x00445566,0x00778899,0x00aabbcc};
 if(bitmap&&pixels)memcpy(pixels,expectedPixels,sizeof(expectedPixels));
 bool imagePlaced=false;
 if(bitmap&&openFixtureClipboard(owner)){EmptyClipboard();imagePlaced=SetClipboardData(CF_BITMAP,bitmap)!=nullptr;CloseClipboard();}
 if(bitmap&&!imagePlaced)DeleteObject(bitmap);
 check(imagePlaced,"prepare screenshot clipboard fixture");
 auto image=SnapshotClipboard(owner);check(image.has_value(),"snapshot screenshot bitmap");
 DWORD gdiBefore=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
 for(int i=0;i<20;++i){auto unused=SnapshotClipboard(owner);}
 check(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)==gdiBefore,"discarding screenshot snapshots does not leak GDI objects");
 check(putText(owner,L"hello"),"copy while original clipboard is a screenshot");
 check(image&&RestoreClipboard(owner,*image,GetClipboardSequenceNumber(),GetClipboardOwner()),"restore screenshot after copying word");
 bool samePixels=false;
 if(openFixtureClipboard(owner)){
  auto restored=static_cast<HBITMAP>(GetClipboardData(CF_BITMAP));DWORD actualPixels[4]{};auto dc=GetDC(nullptr);
  if(restored&&GetDIBits(dc,restored,0,2,actualPixels,&info,DIB_RGB_COLORS)==2)samePixels=memcmp(actualPixels,expectedPixels,sizeof(actualPixels))==0;
  ReleaseDC(nullptr,dc);CloseClipboard();
 }
 check(samePixels,"restored screenshot pixels unchanged");
 // A 4K screenshot is ~32 MiB, but Windows exposes multiple representations.
 BITMAPINFO largeInfo=info;largeInfo.bmiHeader.biWidth=3840;largeInfo.bmiHeader.biHeight=-2160;
 void* largePixels=nullptr;auto largeBitmap=CreateDIBSection(nullptr,&largeInfo,DIB_RGB_COLORS,&largePixels,nullptr,0);
 if(largePixels)std::fill_n(static_cast<DWORD*>(largePixels),3840*2160,0x00335577);
 bool largePlaced=false;
 if(largeBitmap&&openFixtureClipboard(owner)){EmptyClipboard();largePlaced=SetClipboardData(CF_BITMAP,largeBitmap)!=nullptr;CloseClipboard();}
 if(largeBitmap&&!largePlaced)DeleteObject(largeBitmap);
 check(largePlaced,"prepare 4K screenshot fixture");
 auto largeSnapshot=SnapshotClipboard(owner);check(largeSnapshot.has_value(),"snapshot 4K screenshot including synthesized formats");
 check(putText(owner,L"temporary word"),"copy text over 4K screenshot fixture");
 check(largeSnapshot&&RestoreClipboard(owner,*largeSnapshot,GetClipboardSequenceNumber(),GetClipboardOwner()),"restore 4K screenshot after copying word");
 bool largePixelsMatch=false;
 if(openFixtureClipboard(owner)){
  auto restored=static_cast<HBITMAP>(GetClipboardData(CF_BITMAP));std::vector<DWORD> output(3840*2160);auto dc=GetDC(nullptr);
  if(restored&&GetDIBits(dc,restored,0,2160,output.data(),&largeInfo,DIB_RGB_COLORS)==2160)largePixelsMatch=std::all_of(output.begin(),output.end(),[](DWORD p){return p==0x00335577;});
  ReleaseDC(nullptr,dc);CloseClipboard();
 }
 check(largePixelsMatch,"restored 4K screenshot pixels unchanged");
 // CF_ENHMETAFILE and CF_PALETTE must now be supported.
 HDC metafileDc=CreateEnhMetaFileW(nullptr,nullptr,nullptr,nullptr);
 if(metafileDc)Rectangle(metafileDc,0,0,8,8);
 auto metafile=metafileDc?CloseEnhMetaFile(metafileDc):nullptr;bool metafilePlaced=false;
 if(metafile&&openFixtureClipboard(owner)){EmptyClipboard();metafilePlaced=SetClipboardData(CF_ENHMETAFILE,metafile)!=nullptr;CloseClipboard();}
 if(metafile&&!metafilePlaced)DeleteEnhMetaFile(metafile);
 check(metafilePlaced,"prepare CF_ENHMETAFILE fixture");
 auto enhSnapshot=SnapshotClipboard(owner);
 check(enhSnapshot.has_value(),"CF_ENHMETAFILE can be backed up");
 check(putText(owner,L"word over metafile"),"copy text over CF_ENHMETAFILE");
 check(enhSnapshot&&RestoreClipboard(owner,*enhSnapshot,GetClipboardSequenceNumber(),GetClipboardOwner()),"restore CF_ENHMETAFILE");
 check(IsClipboardFormatAvailable(CF_ENHMETAFILE)!=FALSE,"CF_ENHMETAFILE restored");
 {auto warmup=SnapshotClipboard(owner);}
 gdiBefore=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
 for(int i=0;i<20;++i){auto unused=SnapshotClipboard(owner);}
 check(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)==gdiBefore,"discarding CF_ENHMETAFILE snapshots does not leak GDI objects");
 // CF_PALETTE
 alignas(LOGPALETTE) BYTE palBuffer[sizeof(LOGPALETTE)+sizeof(PALETTEENTRY)]{};
 auto* logPal=reinterpret_cast<LOGPALETTE*>(palBuffer);
 logPal->palVersion=0x0300;logPal->palNumEntries=2;
 logPal->palPalEntry[0]={255,0,0,0};logPal->palPalEntry[1]={0,255,0,0};
 auto palette=CreatePalette(logPal);bool palettePlaced=false;
 if(palette&&openFixtureClipboard(owner)){EmptyClipboard();palettePlaced=SetClipboardData(CF_PALETTE,palette)!=nullptr;CloseClipboard();}
 if(palette&&!palettePlaced)DeleteObject(palette);
 check(palettePlaced,"prepare CF_PALETTE fixture");
 auto paletteSnapshot=SnapshotClipboard(owner);
 check(paletteSnapshot.has_value(),"CF_PALETTE can be backed up");
 check(putText(owner,L"word over palette"),"copy text over CF_PALETTE");
 check(paletteSnapshot&&RestoreClipboard(owner,*paletteSnapshot,GetClipboardSequenceNumber(),GetClipboardOwner()),"restore CF_PALETTE");
 check(IsClipboardFormatAvailable(CF_PALETTE)!=FALSE,"CF_PALETTE restored");
 gdiBefore=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
 for(int i=0;i<20;++i){auto unused=SnapshotClipboard(owner);}
 check(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)==gdiBefore,"discarding CF_PALETTE snapshots does not leak GDI objects");
 // CF_DSPENHMETAFILE remains unsupported (display-only format).
 HDC dspMetaDc=CreateEnhMetaFileW(nullptr,nullptr,nullptr,nullptr);
 if(dspMetaDc)Ellipse(dspMetaDc,0,0,4,4);
 auto dspMeta=dspMetaDc?CloseEnhMetaFile(dspMetaDc):nullptr;bool dspPlaced=false;
 if(dspMeta&&openFixtureClipboard(owner)){EmptyClipboard();dspPlaced=SetClipboardData(CF_DSPENHMETAFILE,dspMeta)!=nullptr;CloseClipboard();}
 if(dspMeta&&!dspPlaced)DeleteEnhMetaFile(dspMeta);
 check(dspPlaced,"prepare CF_DSPENHMETAFILE fixture");
 std::wstring failure;auto unsupported=SnapshotClipboard(owner,&failure);
 check(!unsupported&&!failure.empty(),"unsupported CF_DSPENHMETAFILE reports a specific backup failure");
 check(IsClipboardFormatAvailable(CF_DSPENHMETAFILE)!=FALSE,"failed backup does not discard unsupported original data");
 check(putText(owner,L"diagnostic reset"),"prepare valid clipboard for diagnostic reset");
 auto validSnapshot=SnapshotClipboard(owner,&failure);check(validSnapshot&&failure.empty(),"successful backup clears previous failure reason");
 putText(owner,L"temporary");auto finalSequence=GetClipboardSequenceNumber();check(RestoreClipboard(owner,*original,finalSequence,owner),"restore pre-test clipboard");
 check(imageClipboard.Restore(),"restore original image clipboard");
 DestroyWindow(owner);std::cout<<checks-fails<<"/"<<checks<<" PASS\n";return fails?1:0;
}
