#pragma once
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include "packs_manager.h"
#include "smooth.h"

namespace quiet::ui {

// Modern rounded Windows-11-style tray flyout card matching the Settings Light/Dark theme.
// Inline drill-down for "Pack for <App>" and "Temporary override" (no Win95 cascading menus).
struct TrayFlyoutHost {
    HWND mainWindow{};
    CRITICAL_SECTION* lock{};
    PackManager* packs{};
    bool paused{};
    wchar_t idle[160]{}; // why nothing is corrected, empty when all is well
    LONG corrected{};
    LONG reverted{};
    const wchar_t* shortcutName{};
    bool hasLastApp{};
    wchar_t lastAppExe[64]{};
    wchar_t lastAppTitle[64]{};
    bool lastAppOn{};
    // Command IDs posted back to mainWindow via WM_COMMAND
    unsigned cmdPause{};
    unsigned cmdSettings{};
    unsigned cmdApp{};
    unsigned cmdExit{};
    unsigned cmdModeAuto{};
    unsigned cmdModeBase{};
    unsigned cmdModePackBase{};
    unsigned cmdAppPackAuto{};
    unsigned cmdAppPackBaseOnly{};
    unsigned cmdAppPackBase{};
};

namespace tray_detail {

inline UINT flyoutDpi(HWND h) {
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

inline int S(int px,UINT dpi) { return MulDiv(px,static_cast<int>(dpi),96); }

inline bool flyoutDark() {
    HIGHCONTRASTW hc{}; hc.cbSize=sizeof hc;
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof hc,&hc,0) && (hc.dwFlags&HCF_HIGHCONTRASTON)) return false;
    DWORD light=1,size=sizeof light;
    if (RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&size)) return false;
    return light==0;
}

inline void applyRoundedCorners(HWND h,bool dark) {
    const HMODULE dwm=LoadLibraryExW(L"dwmapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dwm) return;
    using Fn=HRESULT(WINAPI*)(HWND,DWORD,const void*,DWORD);
    if (auto fn=reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(dwm,"DwmSetWindowAttribute")))) {
        const DWORD pref=2; // DWMWCP_ROUND (Win11 native rounded shadow)
        fn(h,33,&pref,sizeof pref);
        const BOOL d=dark ? TRUE : FALSE;
        if (FAILED(fn(h,20,&d,sizeof d))) fn(h,19,&d,sizeof d);
    }
    FreeLibrary(dwm);
}

enum class RowKind { Header, Divider, Action, Toggle, Submenu, Back, Choice };

struct FlyoutRow {
    RowKind kind{};
    wchar_t label[80]{};
    wchar_t right[64]{};
    wchar_t glyph{}; // Segoe MDL2 Assets / Fluent glyph (0 = none)
    bool checked{};
    unsigned cmd{};
    int subView{}; // 1 = Pack for App, 2 = Temporary override
    RECT rc{};
};

struct Flyout {
    static constexpr int logicalW=304;
    static constexpr int maxRows=44;

    TrayFlyoutHost host{};
    HWND hwnd{};
    UINT dpi=96;
    POINT anchor{};
    bool dark{};
    int view=0; // 0 = main, 1 = pack for app, 2 = temporary override
    int hover=-1;
    FlyoutRow rows[maxRows]{};
    int rowCount{};

    COLORREF bg{},hoverBg{},borderCol{},divCol{},textMain{},textMuted{},accent{},green{},toggleOff{};
    HBRUSH brBg{},brHover{},brAccent{},brGreen{},brToggleOff{},brWhite{};
    HPEN penBorder{},penDiv{};
    HFONT fBold{},fBody{},fSmall{},fGlyph{};

    void initTheme() {
        dark=flyoutDark();
        if (dark) {
            bg=RGB(40,40,40);
            hoverBg=RGB(55,55,55);
            borderCol=RGB(68,68,68);
            divCol=RGB(58,58,58);
            textMain=RGB(244,244,244);
            textMuted=RGB(168,168,168);
            accent=RGB(96,205,255);
            green=RGB(34,197,94);
            toggleOff=RGB(92,92,92);
        } else {
            bg=RGB(255,255,255);
            hoverBg=RGB(242,243,245);
            borderCol=RGB(222,224,228);
            divCol=RGB(234,236,239);
            textMain=RGB(24,24,24);
            textMuted=RGB(102,106,112);
            accent=RGB(0,103,192);
            green=RGB(22,163,74);
            toggleOff=RGB(190,194,200);
        }
        brBg=CreateSolidBrush(bg);
        brHover=CreateSolidBrush(hoverBg);
        brAccent=CreateSolidBrush(accent);
        brGreen=CreateSolidBrush(green);
        brToggleOff=CreateSolidBrush(toggleOff);
        brWhite=CreateSolidBrush(RGB(255,255,255));
        penBorder=CreatePen(PS_SOLID,1,borderCol);
        penDiv=CreatePen(PS_SOLID,1,divCol);

        const auto mk=[&](int pt,int w,const wchar_t* face) {
            return CreateFontW(-MulDiv(pt,static_cast<int>(dpi),72),0,0,0,w,FALSE,FALSE,FALSE,
                DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_SWISS,face);
        };
        fBold=mk(9,FW_SEMIBOLD,L"Segoe UI");
        fBody=mk(9,FW_NORMAL,L"Segoe UI");
        fSmall=mk(8,FW_NORMAL,L"Segoe UI");
        fGlyph=mk(10,FW_NORMAL,L"Segoe MDL2 Assets");
    }

    void destroyTheme() {
        HGDIOBJ objs[]={brBg,brHover,brAccent,brGreen,brToggleOff,brWhite,penBorder,penDiv,fBold,fBody,fSmall,fGlyph};
        for (HGDIOBJ o : objs) if (o) DeleteObject(o);
        memset(&brBg,0,sizeof(HBRUSH)*6);
        penBorder=penDiv=nullptr;
        fBold=fBody=fSmall=fGlyph=nullptr;
    }

    void addRow(RowKind kind,const wchar_t* label,const wchar_t* right=nullptr,wchar_t glyph=0,bool checked=false,unsigned cmd=0,int sub=0) {
        if (rowCount>=maxRows) return;
        auto& r=rows[rowCount++];
        r=FlyoutRow{};
        r.kind=kind;
        if (label) wcsncpy(r.label,label,79);
        if (right) wcsncpy(r.right,right,63);
        r.glyph=glyph;
        r.checked=checked;
        r.cmd=cmd;
        r.subView=sub;
    }

    void rebuildRows() {
        rowCount=0;
        hover=-1;
        if (view==0) {
            wchar_t sub[80]{},packLabel[80]{};
            EnterCriticalSection(host.lock);
            host.packs->activePackName(host.hasLastApp ? host.lastAppExe : L"",packLabel);
            const int manMode=host.packs->modeIn(host.packs->language);
            const int appChoice=host.hasLastApp ? host.packs->appPackChoice(host.lastAppExe) : PackManager::modeAuto;
            wchar_t appPackShort[64]{};
            if (appChoice==PackManager::modeAuto) wcscpy(appPackShort,L"Default");
            else if (appChoice==PackManager::modeBaseOnly) wcscpy(appPackShort,L"No pack");
            else if (appChoice>=0 && static_cast<unsigned>(appChoice)<host.packs->count)
                wcsncpy(appPackShort,host.packs->entries[appChoice].displayName,63);
            wchar_t ovShort[64]{};
            if (manMode==PackManager::modeAuto) wcscpy(ovShort,L"Automatic");
            else if (manMode==PackManager::modeBaseOnly) wcscpy(ovShort,L"No pack");
            else if (manMode>=0 && static_cast<unsigned>(manMode)<host.packs->count)
                wcsncpy(ovShort,host.packs->entries[manMode].displayName,63);
            LeaveCriticalSection(host.lock);

            if (host.hasLastApp) {
                if (!host.lastAppOn) swprintf(sub,80,L"%ld fixed \x00b7 Off in %ls",host.corrected,host.lastAppTitle);
                else swprintf(sub,80,L"%ld fixed \x00b7 %ls: %ls",host.corrected,host.lastAppTitle,packLabel);
            } else {
                swprintf(sub,80,L"%ld fixed, %ld undone \x00b7 %ls",host.corrected,host.reverted,packLabel);
            }
            if (host.idle[0] && !host.paused) addRow(RowKind::Header,L"QuietType is waiting",L"See Settings, Languages");
            else addRow(RowKind::Header,host.paused ? L"QuietType is paused" : L"QuietType is active",sub);
            addRow(RowKind::Divider,nullptr);
            addRow(RowKind::Action,host.paused ? L"Resume" : L"Pause",host.shortcutName,host.paused ? 0xE768 : 0xE769,false,host.cmdPause);
            addRow(RowKind::Action,L"Settings",nullptr,0xE713,false,host.cmdSettings);
            addRow(RowKind::Divider,nullptr);
            if (host.hasLastApp) {
                wchar_t lbl[80]{};
                swprintf(lbl,80,L"Fix typos in %ls",host.lastAppTitle);
                addRow(RowKind::Toggle,lbl,nullptr,0,host.lastAppOn,host.cmdApp);
                swprintf(lbl,80,L"Pack for %ls",host.lastAppTitle);
                addRow(RowKind::Submenu,lbl,appPackShort,0xE7B8,false,0,1);
            }
            addRow(RowKind::Submenu,L"Temporary override",ovShort,0xE8AB,false,0,2);
            addRow(RowKind::Divider,nullptr);
            addRow(RowKind::Action,L"Quit QuietType",nullptr,0xE7E8,false,host.cmdExit);
        } else if (view==1) {
            wchar_t hdr[80]{};
            swprintf(hdr,80,L"Pack for %ls",host.lastAppTitle);
            addRow(RowKind::Back,hdr,nullptr,0xE76B);
            addRow(RowKind::Divider,nullptr);
            EnterCriticalSection(host.lock);
            const int cur=host.packs->appPackChoice(host.lastAppExe);
            addRow(RowKind::Choice,L"Use default pack",nullptr,0,cur==PackManager::modeAuto,host.cmdAppPackAuto);
            addRow(RowKind::Choice,L"No pack",nullptr,0,cur==PackManager::modeBaseOnly,host.cmdAppPackBaseOnly);
            for (unsigned i=0;i<host.packs->count;++i) {
                const bool fits=host.packs->fits(static_cast<int>(i));
                if (!fits && cur!=static_cast<int>(i)) continue; // only the one it has already
                wchar_t lbl[140]{};
                host.packs->packLabel(static_cast<int>(i),!fits,lbl);
                addRow(RowKind::Choice,lbl,nullptr,0,cur==static_cast<int>(i),host.cmdAppPackBase+i);
            }
            LeaveCriticalSection(host.lock);
        } else if (view==2) {
            addRow(RowKind::Back,L"Temporary override",nullptr,0xE76B);
            addRow(RowKind::Divider,nullptr);
            EnterCriticalSection(host.lock);
            const int cur=host.packs->modeIn(host.packs->language);
            addRow(RowKind::Choice,L"Automatic (follow app rules)",nullptr,0,cur==PackManager::modeAuto,host.cmdModeAuto);
            addRow(RowKind::Choice,L"No pack in all apps",nullptr,0,cur==PackManager::modeBaseOnly,host.cmdModeBase);
            for (unsigned i=0;i<host.packs->count;++i) {
                if (!host.packs->fits(static_cast<int>(i))) continue;
                wchar_t lbl[80]{};
                swprintf(lbl,80,L"%ls in all apps",host.packs->entries[i].displayName);
                addRow(RowKind::Choice,lbl,nullptr,0,cur==static_cast<int>(i),host.cmdModePackBase+i);
            }
            LeaveCriticalSection(host.lock);
        }
    }

    int layoutAndResize() {
        const int w=S(logicalW,dpi);
        int y=S(6,dpi);
        for (int i=0;i<rowCount;++i) {
            int h=S(36,dpi);
            if (rows[i].kind==RowKind::Header) h=S(54,dpi);
            else if (rows[i].kind==RowKind::Divider) h=S(9,dpi);
            else if (rows[i].kind==RowKind::Back) h=S(38,dpi);
            rows[i].rc={0,y,w,y+h};
            y+=h;
        }
        const int totalH=y+S(6,dpi);

        // Position neatly above taskbar / near tray click without clipping off-screen.
        const HMONITOR mon=MonitorFromPoint(anchor,MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{}; mi.cbSize=sizeof mi;
        GetMonitorInfoW(mon,&mi);
        const RECT& work=mi.rcWork;
        int x=anchor.x-w+S(24,dpi);
        int top=anchor.y-totalH-S(8,dpi);
        if (x+w>work.right-S(8,dpi)) x=work.right-w-S(8,dpi);
        if (x<work.left+S(8,dpi)) x=work.left+S(8,dpi);
        if (top<work.top+S(8,dpi)) top=anchor.y+S(8,dpi);
        if (top+totalH>work.bottom-S(8,dpi)) top=work.bottom-totalH-S(8,dpi);

        SetWindowPos(hwnd,HWND_TOPMOST,x,top,w,totalH,SWP_NOACTIVATE);
        return totalH;
    }

    static bool clickable(RowKind k) { return k!=RowKind::Header && k!=RowKind::Divider; }

    void paint(HDC dc) const {
        RECT rc{}; GetClientRect(hwnd,&rc);
        FillRect(dc,&rc,brBg);

        // Subtle outer border (visible on Win10 and crisp on Win11)
        const HGDIOBJ op=SelectObject(dc,penBorder);
        const HGDIOBJ ob=SelectObject(dc,GetStockObject(NULL_BRUSH));
        Rectangle(dc,0,0,rc.right,rc.bottom);
        SelectObject(dc,ob); SelectObject(dc,op);

        SetBkMode(dc,TRANSPARENT);
        const int padX=S(14,dpi);
        const int iconCol=S(28,dpi);

        for (int i=0;i<rowCount;++i) {
            const auto& r=rows[i];
            if (r.kind==RowKind::Divider) {
                const int mid=(r.rc.top+r.rc.bottom)/2;
                const HGDIOBJ p0=SelectObject(dc,penDiv);
                MoveToEx(dc,S(12,dpi),mid,nullptr);
                LineTo(dc,rc.right-S(12,dpi),mid);
                SelectObject(dc,p0);
                continue;
            }
            if (r.kind==RowKind::Header) {
                // Status dot
                const int dotSz=S(10,dpi);
                const int dotX=padX+S(2,dpi);
                const int dotY=r.rc.top+S(14,dpi);
                smoothShape(dc,dotX,dotY,dotSz,dotSz,dotSz,host.paused ? toggleOff : green);

                SelectObject(dc,fBold);
                SetTextColor(dc,textMain);
                RECT t1{padX+S(20,dpi),r.rc.top+S(8,dpi),rc.right-padX,r.rc.top+S(28,dpi)};
                DrawTextW(dc,r.label,-1,&t1,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);

                SelectObject(dc,fSmall);
                SetTextColor(dc,textMuted);
                RECT t2{padX+S(20,dpi),r.rc.top+S(28,dpi),rc.right-padX,r.rc.bottom-S(4,dpi)};
                DrawTextW(dc,r.right,-1,&t2,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
                continue;
            }

            // Rounded hover pill for clickable rows
            if (i==hover && clickable(r.kind)) {
                smoothShape(dc,S(6,dpi),r.rc.top+S(2,dpi),rc.right-S(12,dpi),r.rc.bottom-r.rc.top-S(4,dpi),S(7,dpi),hoverBg);
            }

            const int textLeft=(r.kind==RowKind::Toggle) ? padX : (padX+iconCol);
            if (r.glyph) {
                SelectObject(dc,fGlyph);
                SetTextColor(dc,r.kind==RowKind::Back ? textMuted : textMain);
                RECT gr{padX,r.rc.top,padX+S(22,dpi),r.rc.bottom};
                wchar_t gs[2]{r.glyph,0};
                DrawTextW(dc,gs,1,&gr,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            } else if (r.kind==RowKind::Choice && r.checked) {
                SelectObject(dc,fGlyph);
                SetTextColor(dc,accent);
                RECT gr{padX,r.rc.top,padX+S(22,dpi),r.rc.bottom};
                wchar_t gs[2]{0xE73E,0}; // CheckMark
                DrawTextW(dc,gs,1,&gr,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            }

            int textRight=rc.right-padX;
            if (r.kind==RowKind::Toggle) {
                // Modern pill switch on the right
                const int sw=S(34,dpi),sh=S(18,dpi);
                const int sx=rc.right-padX-sw;
                const int sy=(r.rc.top+r.rc.bottom-sh)/2;
                smoothShape(dc,sx,sy,sw,sh,sh,r.checked ? green : toggleOff);
                const int knob=sh-S(4,dpi);
                const int kx=r.checked ? (sx+sw-knob-S(2,dpi)) : (sx+S(2,dpi));
                smoothShape(dc,kx,sy+S(2,dpi),knob,knob,knob,RGB(255,255,255));
                textRight=sx-S(10,dpi);
            } else if (r.kind==RowKind::Submenu) {
                // Chevron on far right + subtle current value
                SelectObject(dc,fGlyph);
                SetTextColor(dc,textMuted);
                RECT cr{rc.right-padX-S(14,dpi),r.rc.top,rc.right-padX,r.rc.bottom};
                wchar_t chev[2]{0xE76C,0}; // ChevronRight
                DrawTextW(dc,chev,1,&cr,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
                if (r.right[0]) {
                    SelectObject(dc,fSmall);
                    SetTextColor(dc,textMuted);
                    RECT vr{rc.right-padX-S(115,dpi),r.rc.top,rc.right-padX-S(18,dpi),r.rc.bottom};
                    DrawTextW(dc,r.right,-1,&vr,DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
                    textRight=vr.left-S(6,dpi);
                } else {
                    textRight=cr.left-S(6,dpi);
                }
            } else if (r.right[0]) {
                SelectObject(dc,fSmall);
                SetTextColor(dc,textMuted);
                RECT vr{rc.right-padX-S(115,dpi),r.rc.top,rc.right-padX,r.rc.bottom};
                DrawTextW(dc,r.right,-1,&vr,DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
                textRight=vr.left-S(6,dpi);
            }

            SelectObject(dc,r.kind==RowKind::Back ? fBold : fBody);
            SetTextColor(dc,textMain);
            RECT tr{textLeft,r.rc.top,textRight,r.rc.bottom};
            DrawTextW(dc,r.label,-1,&tr,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        }
    }

    void activateRow(int idx) {
        if (idx<0 || idx>=rowCount || !clickable(rows[idx].kind)) return;
        const auto r=rows[idx];
        if (r.kind==RowKind::Back) {
            view=0;
            rebuildRows();
            layoutAndResize();
            InvalidateRect(hwnd,nullptr,TRUE);
            return;
        }
        if (r.kind==RowKind::Submenu) {
            view=r.subView;
            rebuildRows();
            layoutAndResize();
            InvalidateRect(hwnd,nullptr,TRUE);
            return;
        }
        const unsigned cmd=r.cmd;
        const HWND target=host.mainWindow;
        if (r.kind==RowKind::Toggle && cmd && target) {
            SendMessageW(target,WM_COMMAND,cmd,0);
            host.lastAppOn=!host.lastAppOn;
            const int prevHover=hover;
            rebuildRows();
            layoutAndResize();
            hover=prevHover;
            InvalidateRect(hwnd,nullptr,FALSE);
            return;
        }
        if (cmd==host.cmdPause && target) {
            SendMessageW(target,WM_COMMAND,cmd,0);
            host.paused=!host.paused;
            const int prevHover=hover;
            rebuildRows();
            layoutAndResize();
            hover=prevHover;
            InvalidateRect(hwnd,nullptr,FALSE);
            return;
        }
        DestroyWindow(hwnd);
        if (cmd && target) PostMessageW(target,WM_COMMAND,cmd,0);
    }

    static LRESULT CALLBACK wndProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
        auto* self=reinterpret_cast<Flyout*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if (msg==WM_NCCREATE) {
            const auto* cs=reinterpret_cast<const CREATESTRUCTW*>(l);
            self=static_cast<Flyout*>(cs->lpCreateParams);
            self->hwnd=h;
            SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
            return TRUE;
        }
        if (!self) return DefWindowProcW(h,msg,w,l);

        switch (msg) {
            case WM_CREATE:
                self->dpi=flyoutDpi(h);
                self->initTheme();
                applyRoundedCorners(h,self->dark);
                self->rebuildRows();
                self->layoutAndResize();
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC dc=BeginPaint(h,&ps);
                RECT rc{}; GetClientRect(h,&rc);
                HDC mem=CreateCompatibleDC(dc);
                HBITMAP bmp=CreateCompatibleBitmap(dc,rc.right,rc.bottom);
                const HGDIOBJ old=SelectObject(mem,bmp);
                self->paint(mem);
                BitBlt(dc,0,0,rc.right,rc.bottom,mem,0,0,SRCCOPY);
                SelectObject(mem,old);
                DeleteObject(bmp);
                DeleteDC(mem);
                EndPaint(h,&ps);
                return 0;
            }
            case WM_MOUSEMOVE: {
                POINT pt{static_cast<short>(LOWORD(l)),static_cast<short>(HIWORD(l))};
                int hit=-1;
                for (int i=0;i<self->rowCount;++i) {
                    if (clickable(self->rows[i].kind) && PtInRect(&self->rows[i].rc,pt)) { hit=i; break; }
                }
                if (hit!=self->hover) {
                    self->hover=hit;
                    InvalidateRect(h,nullptr,FALSE);
                }
                TRACKMOUSEEVENT tme{sizeof tme,TME_LEAVE,h,0};
                TrackMouseEvent(&tme);
                return 0;
            }
            case WM_MOUSELEAVE:
                if (self->hover!=-1) { self->hover=-1; InvalidateRect(h,nullptr,FALSE); }
                return 0;
            case WM_LBUTTONUP: {
                POINT pt{static_cast<short>(LOWORD(l)),static_cast<short>(HIWORD(l))};
                for (int i=0;i<self->rowCount;++i) {
                    if (clickable(self->rows[i].kind) && PtInRect(&self->rows[i].rc,pt)) {
                        self->activateRow(i);
                        return 0;
                    }
                }
                return 0;
            }
            case WM_KEYDOWN:
                if (w==VK_ESCAPE) { DestroyWindow(h); return 0; }
                if (w==VK_BACK && self->view!=0) { self->activateRow(0); return 0; }
                if (w==VK_RETURN && self->hover>=0) { self->activateRow(self->hover); return 0; }
                if (w==VK_DOWN || w==VK_UP) {
                    const int step=w==VK_DOWN ? 1 : -1;
                    int cur=self->hover;
                    for (int n=0;n<self->rowCount;++n) {
                        cur=(cur+step+self->rowCount)%self->rowCount;
                        if (clickable(self->rows[cur].kind)) { self->hover=cur; InvalidateRect(h,nullptr,FALSE); break; }
                    }
                    return 0;
                }
                return 0;
            case WM_ACTIVATE:
                if (LOWORD(w)==WA_INACTIVE) DestroyWindow(h);
                return 0;
            case WM_DESTROY:
                self->destroyTheme();
                free(self);
                SetWindowLongPtrW(h,GWLP_USERDATA,0);
                return 0;
            default:
                return DefWindowProcW(h,msg,w,l);
        }
    }
};

inline HWND& activeFlyout() {
    static HWND h{};
    return h;
}

} // namespace tray_detail

inline void showTrayFlyout(const TrayFlyoutHost& host) {
    HWND& existing=tray_detail::activeFlyout();
    if (existing && IsWindow(existing)) {
        DestroyWindow(existing);
        existing=nullptr;
        return;
    }

    static bool registered=false;
    constexpr const wchar_t* cls=L"QuietTypeTrayFlyout";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize=sizeof wc;
        wc.style=CS_DROPSHADOW;
        wc.lpfnWndProc=tray_detail::Flyout::wndProc;
        wc.hInstance=GetModuleHandleW(nullptr);
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        wc.lpszClassName=cls;
        if (!RegisterClassExW(&wc)) return;
        registered=true;
    }

    auto* f=static_cast<tray_detail::Flyout*>(calloc(1,sizeof(tray_detail::Flyout)));
    if (!f) return;
    f->dpi=96;
    f->hover=-1;
    f->host=host;
    GetCursorPos(&f->anchor);
    HWND h=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,cls,L"QuietType",WS_POPUP,
        0,0,10,10,host.mainWindow,nullptr,GetModuleHandleW(nullptr),f);
    if (!h) { free(f); return; }
    existing=h;
    ShowWindow(h,SW_SHOW);
    SetForegroundWindow(h);
}

} // namespace quiet::ui
