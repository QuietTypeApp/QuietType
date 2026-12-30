#pragma once
#include <windows.h>

// Colours, fonts and screen scaling of the Settings window, light and dark.
namespace quiet::ui::detail {

inline UINT windowDpi(HWND h) {
    const HMODULE u=GetModuleHandleW(L"user32.dll");
    if (u) {
        using Fn=UINT(WINAPI*)(HWND);
        if (auto fn=reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(u,"GetDpiForWindow")))) {
            const UINT d=fn(h);
            if (d) return d;
        }
    }
    return 96;
}

inline int sc(int px,UINT dpi) { return MulDiv(px,static_cast<int>(dpi),96); }

inline bool isDarkMode() {
    HIGHCONTRASTW hc{};
    hc.cbSize=sizeof hc;
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof hc,&hc,0) && (hc.dwFlags&HCF_HIGHCONTRASTON)) return false;
    DWORD light=1,size=sizeof light;
    if (RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&size)) return false;
    return light==0;
}

inline void applyDarkTitleBar(HWND h) {
    const HMODULE dwm=LoadLibraryExW(L"dwmapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dwm) return;
    using Fn=HRESULT(WINAPI*)(HWND,DWORD,const void*,DWORD);
    if (auto fn=reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(dwm,"DwmSetWindowAttribute")))) {
        const BOOL on=TRUE;
        if (FAILED(fn(h,20,&on,sizeof on))) fn(h,19,&on,sizeof on);
    }
    FreeLibrary(dwm);
}

inline void applyControlTheme(HWND h,bool dark) {
    if (!dark) return;
    const HMODULE ux=LoadLibraryExW(L"uxtheme.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!ux) return;
    using Fn=HRESULT(WINAPI*)(HWND,LPCWSTR,LPCWSTR);
    if (auto fn=reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(ux,"SetWindowTheme")))) {
        wchar_t cls[32]{};
        GetClassNameW(h,cls,32);
        fn(h,!_wcsicmp(cls,L"ComboBox") ? L"DarkMode_CFD" : L"DarkMode_Explorer",nullptr);
    }
    FreeLibrary(ux);
}

struct Theme {
    bool dark{};
    COLORREF pageBg{},sideBg{},cardBg{},fieldBg{},borderCol{},sideHover{},sideActive{},accent{},textMain{},textMuted{};
    HBRUSH brPage{},brSide{},brCard{},brField{},brHover{},brActive{},brAccent{};
    HPEN penBorder{},penDivider{};
    HFONT fTitle{},fPageTitle{},fSection{},fBody{},fSmall{};

    void init(HWND h,UINT dpi) {
        dark=isDarkMode();
        if (dark) {
            applyDarkTitleBar(h);
            pageBg=RGB(32,32,32);
            sideBg=RGB(25,25,25);
            cardBg=RGB(43,43,43);
            fieldBg=RGB(52,52,52);
            borderCol=RGB(62,62,62);
            sideHover=RGB(38,38,38);
            sideActive=RGB(46,46,46);
            accent=RGB(96,205,255);
            textMain=RGB(242,242,242);
            textMuted=RGB(168,168,168);
        } else {
            pageBg=RGB(243,243,243);
            sideBg=RGB(235,235,235);
            cardBg=RGB(255,255,255);
            fieldBg=RGB(255,255,255);
            borderCol=RGB(224,224,224);
            sideHover=RGB(226,226,226);
            sideActive=RGB(255,255,255);
            accent=RGB(3,105,161);
            textMain=RGB(24,24,24);
            textMuted=RGB(96,96,96);
        }
        brPage=CreateSolidBrush(pageBg);
        brSide=CreateSolidBrush(sideBg);
        brCard=CreateSolidBrush(cardBg);
        brField=CreateSolidBrush(fieldBg);
        brHover=CreateSolidBrush(sideHover);
        brActive=CreateSolidBrush(sideActive);
        brAccent=CreateSolidBrush(accent);
        penBorder=CreatePen(PS_SOLID,1,borderCol);
        penDivider=CreatePen(PS_SOLID,1,borderCol);

        const auto mkFont=[dpi](int pt,int weight) {
            return CreateFontW(-MulDiv(pt,static_cast<int>(dpi),72),0,0,0,weight,FALSE,FALSE,FALSE,
                DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_SWISS,L"Segoe UI");
        };
        fTitle=mkFont(15,FW_SEMIBOLD);
        fPageTitle=mkFont(17,FW_SEMIBOLD);
        fSection=mkFont(10,FW_SEMIBOLD);
        fBody=mkFont(9,FW_NORMAL);
        fSmall=mkFont(8,FW_NORMAL);
    }

    void destroy() {
        HGDIOBJ objs[]={brPage,brSide,brCard,brField,brHover,brActive,brAccent,penBorder,penDivider,fTitle,fPageTitle,fSection,fBody,fSmall};
        for (HGDIOBJ o : objs) if (o) DeleteObject(o);
        memset(this,0,sizeof *this);
    }
};

} // namespace quiet::ui::detail
