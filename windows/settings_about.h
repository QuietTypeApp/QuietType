#pragma once
#include "settings_window.h"
#include "support_generated.h"

namespace quiet::ui::detail {
inline void SettingsWin::createAbout() {
    wchar_t label[64]{};
    swprintf(label,64,L"About   \x00b7   v%ls",support::version);
    addCtrl(L"BUTTON",label,WS_VISIBLE|WS_TABSTOP,0,16,logicalH-43,sideW-32,28,idAbout,theme.fBody);
}

inline constexpr wchar_t aboutCheck[]=L"Before opening a download, compare its SHA-256 hash with the checksum from the official release for that file and version. A version number alone cannot prove authenticity.";
inline constexpr wchar_t aboutReleases[]=L"https://github.com/QuietTypeApp/QuietType/releases";

inline void aboutText(wchar_t (&text)[640],bool clipboard=false) {
    const bool release=*support::revision!=0;
    if (clipboard) {
        swprintf(text,640,L"QuietType for Windows\r\n---------------------\r\n"
            L"Version: %ls\r\nBuild: %ls%ls%ls%ls%ls\r\n\r\nDownload verification\r\n%ls",
            support::version,release ? L"Release" : L"Development",
            release ? L"\r\nSource revision: " : L"",support::revision,
            release ? L"\r\nReleases: " : L"",release ? aboutReleases : L"",aboutCheck);
        return;
    }
    swprintf(text,640,L"QuietType for Windows   v%ls\r\nOffline typing correction\r\n\r\n%ls%ls\r\n\r\n"
        L"%ls%ls%ls\r\n\r\nPress Ctrl+C to copy these details.",
        support::version,release ? L"Source revision\r\n" : L"Development build",support::revision,
        aboutCheck,release ? L"\r\n\r\n" : L"",release ? aboutReleases : L"");
}

inline bool copyAbout(HWND dialog) {
    wchar_t text[640]{};
    aboutText(text,true);
    const size_t bytes=(wcslen(text)+1)*sizeof(wchar_t);
    HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE,bytes);
    if (!mem) return false;
    void* p=GlobalLock(mem);
    if (!p) { GlobalFree(mem); return false; }
    memcpy(p,text,bytes);
    GlobalUnlock(mem);
    bool ok=false;
    if (OpenClipboard(dialog)) {
        ok=EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,mem);
        CloseClipboard();
    }
    if (!ok) GlobalFree(mem);
    return ok;
}

// OK is the only focusable control. Handle Ctrl+C locally, without a global shortcut.
inline LRESULT CALLBACK aboutKey(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
    if (msg==WM_GETDLGCODE && l && w=='C' && (GetKeyState(VK_CONTROL)&0x8000))
        return DefSubclassProc(h,msg,w,l)|DLGC_WANTMESSAGE;
    if (msg==WM_KEYDOWN && w=='C' && (GetKeyState(VK_CONTROL)&0x8000)) {
        if (!(l&(1L<<30))) {
            HWND dialog=GetParent(h);
            SetWindowTextW(dialog,copyAbout(dialog) ? L"About QuietType" : L"About QuietType - Copy failed");
        }
        return 0;
    }
    if (msg==WM_CHAR && w==3) return 0;
    return DefSubclassProc(h,msg,w,l);
}

// Match the familiar information dialog without invoking the Windows alert sound.
inline INT_PTR CALLBACK aboutProc(HWND dialog,UINT msg,WPARAM w,LPARAM l) {
    if (msg==WM_INITDIALOG) {
        wchar_t text[640]{};
        aboutText(text);
        HWND body=GetDlgItem(dialog,61),ok=GetDlgItem(dialog,IDOK);
        SetWindowTextW(body,text);
        SendDlgItemMessageW(dialog,60,STM_SETICON,reinterpret_cast<WPARAM>(LoadIconW(nullptr,IDI_INFORMATION)),0);
        RECT area{},button{},window{};
        GetWindowRect(body,&area);
        GetWindowRect(ok,&button);
        GetWindowRect(dialog,&window);
        MapWindowPoints(nullptr,dialog,reinterpret_cast<POINT*>(&button),2);
        RECT measured{0,0,area.right-area.left,0};
        HDC dc=GetDC(body);
        HGDIOBJ old=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(body,WM_GETFONT,0,0)));
        DrawTextW(dc,text,-1,&measured,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
        SelectObject(dc,old);
        ReleaseDC(body,dc);
        const int height=measured.bottom+2,delta=height-(area.bottom-area.top);
        SetWindowPos(body,nullptr,0,0,area.right-area.left,height,SWP_NOMOVE|SWP_NOZORDER);
        SetWindowPos(ok,nullptr,button.left,button.top+delta,0,0,SWP_NOSIZE|SWP_NOZORDER);
        SetWindowPos(dialog,nullptr,0,0,window.right-window.left,window.bottom-window.top+delta,SWP_NOMOVE|SWP_NOZORDER);
        SetWindowSubclass(ok,aboutKey,1,0);
        SetFocus(ok);
        return FALSE;
    }
    if (msg==WM_CTLCOLORSTATIC) {
        SetBkColor(reinterpret_cast<HDC>(w),GetSysColor(COLOR_WINDOW));
        SetTextColor(reinterpret_cast<HDC>(w),GetSysColor(COLOR_WINDOWTEXT));
        return reinterpret_cast<INT_PTR>(GetSysColorBrush(COLOR_WINDOW));
    }
    if (msg==WM_ERASEBKGND) {
        RECT rc{},btn{};
        GetClientRect(dialog,&rc);
        GetWindowRect(GetDlgItem(dialog,IDOK),&btn);
        MapWindowPoints(nullptr,dialog,reinterpret_cast<POINT*>(&btn),2);
        FillRect(reinterpret_cast<HDC>(w),&rc,GetSysColorBrush(COLOR_BTNFACE));
        rc.bottom=btn.top-(btn.bottom-btn.top)/2;
        FillRect(reinterpret_cast<HDC>(w),&rc,GetSysColorBrush(COLOR_WINDOW));
        return TRUE;
    }
    if (msg==WM_CLOSE || (msg==WM_COMMAND && (LOWORD(w)==IDOK || LOWORD(w)==IDCANCEL))) {
        EndDialog(dialog,0);
        return TRUE;
    }
    (void)l;
    return FALSE;
}
} // namespace quiet::ui::detail
