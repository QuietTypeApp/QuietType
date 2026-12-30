#pragma once
#include "settings_general.h"
#include "settings_packs.h"
#include "settings_apps.h"
#include "settings_words.h"
#include "settings_learned.h"
#include "settings_languages.h"
#include "settings_about.h"

// The Settings window around its pages: sidebar, drawing, messages and opening it.
namespace quiet::ui {
namespace detail {

inline void SettingsWin::showPage(int p) {
    page=p;
    static constexpr int ranges[pageCount][2]={
        {200,229},{300,315},{400,415},{500,515},{600,615},{700,715}
    };
    for (int i=0;i<pageCount;++i) {
        const int vis=i==page ? SW_SHOW : SW_HIDE;
        for (int id=ranges[i][0];id<=ranges[i][1];++id) {
            if (HWND c=GetDlgItem(hwnd,id)) ShowWindow(c,vis);
        }
    }
    if (page==0) refreshGeneral();
    else if (page==1) showPacks(host.typedLanguage());
    else if (page==2) refreshApps();
    else if (page==3) showWords(host.typedLanguage());
    else if (page==4) refreshLearned();
    else if (page==5) refreshLanguages();
    InvalidateRect(hwnd,nullptr,TRUE);
}

inline void SettingsWin::createControls() { // the order is that of the Tab key
    createGeneral();
    createPacks();
    createApps();
    createWords();
    createLanguages();
    createLearned();
    createAbout();
}

inline void SettingsWin::paint(HDC dc) const {
    RECT rc{}; GetClientRect(hwnd,&rc);
    FillRect(dc,&rc,theme.brPage);

    // Sidebar surface
    RECT side{0,0,S(sideW),rc.bottom};
    FillRect(dc,&side,theme.brSide);
    const HGDIOBJ oldPen=SelectObject(dc,theme.penDivider);
    MoveToEx(dc,S(sideW),0,nullptr);
    LineTo(dc,S(sideW),rc.bottom);
    SelectObject(dc,oldPen);

    // Sidebar brand & live ON/OFF dot
    SetBkMode(dc,TRANSPARENT);
    SelectObject(dc,theme.fTitle);
    SetTextColor(dc,theme.textMain);
    RECT brand{S(20),S(22),S(sideW-12),S(50)};
    DrawTextW(dc,L"QuietType",-1,&brand,DT_LEFT|DT_VCENTER|DT_SINGLELINE);

    wchar_t why[160]{};
    const bool paused=*host.paused!=0,off=paused || host.idle(why);
    smoothShape(dc,S(22),S(56),S(9),S(9),S(9),off ? RGB(130,130,130) : RGB(22,163,74));

    SelectObject(dc,theme.fSmall);
    SetTextColor(dc,theme.textMuted);
    RECT pill{S(37),S(52),S(sideW-12),S(68)};
    DrawTextW(dc,paused ? L"Paused" : off ? L"Waiting" : L"Active",-1,&pill,DT_LEFT|DT_VCENTER|DT_SINGLELINE);

    // Sidebar navigation items (display order: General, Languages, Packs, Apps, My Words, Learned)
    static const wchar_t* const navLabels[pageCount]={L"General",L"Packs",L"Apps",L"My Words",L"Learned",L"Languages"};
    for (int i=0;i<pageCount;++i) {
        const int p=navOrder[i];
        RECT r=navRect(i);
        if (p==page) {
            smoothShape(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,S(6),theme.sideActive,theme.borderCol);
            RECT bar{r.left+S(2),r.top+S(8),r.left+S(5),r.bottom-S(8)};
            FillRect(dc,&bar,theme.brAccent);
        } else if (i==hoverNav) {
            smoothShape(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,S(6),theme.sideHover);
        }
        SelectObject(dc,p==page ? theme.fSection : theme.fBody);
        SetTextColor(dc,p==page ? theme.textMain : theme.textMuted);
        RECT tr{r.left+S(16),r.top,r.right-S(8),r.bottom};
        DrawTextW(dc,navLabels[p],-1,&tr,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    }

    // Sidebar footer: subtle divider + compact lifetime counts + About button
    const HGDIOBJ fp=SelectObject(dc,theme.penDivider);
    MoveToEx(dc,S(18),rc.bottom-S(78),nullptr);
    LineTo(dc,S(sideW-18),rc.bottom-S(78));
    SelectObject(dc,fp);

    SelectObject(dc,theme.fSmall);
    if (host.totalLine) {
        wchar_t full[128]{};
        host.totalLine(full);
        // The numbers are copied as text: "1,284" read as a number would be 1.
        wchar_t fixed[16]{},undone[16]{};
        const wchar_t* dot=wcschr(full,L'\x00b7');
        if (swscanf(full,L"%15ls",fixed)==1 && dot && swscanf(dot+1,L" %15ls",undone)==1) {
            wchar_t compact[64]{};
            swprintf(compact,64,L"%ls fixed  \x00b7  %ls undone",fixed,undone);
            SetTextColor(dc,theme.textMain);
            RECT stats{S(18),rc.bottom-S(69),S(sideW-10),rc.bottom-S(50)};
            DrawTextW(dc,compact,-1,&stats,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
        }
    }
    // Content page title & cards
    const int cx=sideW+24;
    const int cw=logicalW-cx-24;
    SelectObject(dc,theme.fPageTitle);
    SetTextColor(dc,theme.textMain);
    RECT hdr{S(cx),S(20),S(cx+cw),S(54)};
    DrawTextW(dc,navLabels[page],-1,&hdr,DT_LEFT|DT_VCENTER|DT_SINGLELINE);

    if (page==0) {
        drawCard(dc,cx,64,cw,56);
        drawCard(dc,cx,128,cw,112);
        drawCard(dc,cx,248,cw,162);
        drawCard(dc,cx,418,cw,96);
        drawCard(dc,cx,522,cw,70);
    } else if (page==1) {
        drawCard(dc,cx,64,cw,98);
        const HGDIOBJ line=SelectObject(dc,theme.penDivider);
        MoveToEx(dc,S(cx),S(423),nullptr);
        LineTo(dc,S(cx+cw),S(423));
        SelectObject(dc,line);
    } else if (page==2) {
        drawCard(dc,cx,84,cw,116);
    } else if (page==3) {
        drawCard(dc,cx,84,cw,82);
    } else if (page==4) {
        drawCard(dc,cx,92,cw,38);
        drawCard(dc,cx,138,cw,168);
    } else if (page==5) {
        drawCard(dc,cx,84,cw,54);

    }
}

// The number of a control says which page it is on.
inline void SettingsWin::handleCommand(WORD id,WORD note) {
    switch (id/100) {
        case 2: generalCommand(id,note); break;
        case 3: packsCommand(id,note); break;
        case 4: appsCommand(id,note); break;
        case 5: wordsCommand(id,note); break;
        case 6: learnedCommand(id,note); break;
        case 7: languagesCommand(id,note); break;
        case 8:
            if (id==idAbout && note==BN_CLICKED) {
                DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(6),hwnd,aboutProc,0);
            }
            break;
    }
}

inline LRESULT CALLBACK SettingsWin::wndProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    auto* self=reinterpret_cast<SettingsWin*>(GetWindowLongPtrW(h,GWLP_USERDATA));
    if (msg==WM_NCCREATE) {
        const auto* cs=reinterpret_cast<const CREATESTRUCTW*>(l);
        self=static_cast<SettingsWin*>(cs->lpCreateParams);
        self->hwnd=h;
        SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        return DefWindowProcW(h,msg,w,l);
    }
    if (!self) return DefWindowProcW(h,msg,w,l);

    switch (msg) {
        case WM_INPUTLANGCHANGE:
            self->host.keyboardIs(LOWORD(l)); // also redraws what this window says about it
            if (const int typed=self->host.keyboardLanguage(LOWORD(l));typed>=0) {
                if (self->page==3) self->showWords(static_cast<unsigned>(typed));
                else if (self->page==1) self->showPacks(static_cast<unsigned>(typed));
            }
            return DefWindowProcW(h,msg,w,l);
        case WM_CREATE:
            self->dpi=windowDpi(h);
            self->theme.init(h,self->dpi);
            self->createControls();
            { static constexpr int listIds[5]={idPackList,idAppList,idWordList,idUndoList,idSugList};
              for (int i=0;i<5;++i) if (HWND lb=GetDlgItem(h,listIds[i]))
                  SetWindowSubclass(lb,wheelListProc,1,reinterpret_cast<DWORD_PTR>(&self->wheelAcc[i])); }
            self->showPage(self->page);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc=BeginPaint(h,&ps);
            // Drawn off screen first, so no half-drawn step is ever visible.
            RECT rc{}; GetClientRect(h,&rc);
            const HDC mem=CreateCompatibleDC(dc);
            const HBITMAP bmp=mem ? CreateCompatibleBitmap(dc,rc.right,rc.bottom) : nullptr;
            if (bmp) {
                const HGDIOBJ old=SelectObject(mem,bmp);
                self->paint(mem);
                const RECT& p=ps.rcPaint;
                BitBlt(dc,p.left,p.top,p.right-p.left,p.bottom-p.top,mem,p.left,p.top,SRCCOPY);
                SelectObject(mem,old);
                DeleteObject(bmp);
            } else self->paint(dc);
            if (mem) DeleteDC(mem);
            EndPaint(h,&ps);
            return 0;
        }
        case WM_DRAWITEM:
            if (w==idPackPreview) { self->drawPackDetails(*reinterpret_cast<const DRAWITEMSTRUCT*>(l)); return TRUE; }
            return DefWindowProcW(h,msg,w,l);
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC dc=reinterpret_cast<HDC>(w);
            const int id=GetDlgCtrlID(reinterpret_cast<HWND>(l));
            const bool inCard=isCardControl(id);
            SetTextColor(dc,isMutedControl(id) ? self->theme.textMuted : self->theme.textMain);
            SetBkColor(dc,inCard ? self->theme.cardBg : self->theme.pageBg);
            return reinterpret_cast<LRESULT>(inCard ? self->theme.brCard : self->theme.brPage);
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC dc=reinterpret_cast<HDC>(w);
            SetTextColor(dc,self->theme.textMain);
            SetBkColor(dc,self->theme.fieldBg);
            return reinterpret_cast<LRESULT>(self->theme.brField);
        }
        case WM_MOUSEMOVE: {
            POINT pt{static_cast<short>(LOWORD(l)),static_cast<short>(HIWORD(l))};
            int hit=-1;
            for (int i=0;i<pageCount;++i) {
                const RECT r=self->navRect(i);
                if (PtInRect(&r,pt)) { hit=i; break; }
            }
            self->setHover(hit);
            TRACKMOUSEEVENT tme{sizeof tme,TME_LEAVE,h,0};
            TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            self->setHover(-1);
            return 0;
        case WM_LBUTTONDOWN: {
            POINT pt{static_cast<short>(LOWORD(l)),static_cast<short>(HIWORD(l))};
            for (int i=0;i<pageCount;++i) {
                const RECT r=self->navRect(i);
                if (PtInRect(&r,pt)) {
                    if (navOrder[i]!=self->page) {
                        self->showPage(navOrder[i]);
                        SetFocus(h);
                    }
                    return 0;
                }
            }
            return 0;
        }
        case WM_KEYDOWN:
            if (w==VK_ESCAPE) { DestroyWindow(h); return 0; }
            return 0;
        case WM_COMMAND:
            self->handleCommand(LOWORD(w),HIWORD(w));
            return 0;
        case WM_NOTIFY: {
            const auto* hdr=reinterpret_cast<const NMHDR*>(l);
            if (self->theme.dark && hdr && hdr->code==NM_CUSTOMDRAW) {
                const auto* cd=reinterpret_cast<const NMCUSTOMDRAW*>(l);
                const DWORD st=static_cast<DWORD>(GetWindowLongPtrW(hdr->hwndFrom,GWL_STYLE))&BS_TYPEMASK;
                if (cd->dwDrawStage==CDDS_PREPAINT && (st==BS_AUTOCHECKBOX || st==BS_AUTORADIOBUTTON)) {
                    const int id=static_cast<int>(hdr->idFrom);
                    const bool inCard=isCardControl(id);
                    const bool checked=SendMessageW(hdr->hwndFrom,BM_GETCHECK,0,0)==BST_CHECKED;
                    const bool disabled=(cd->uItemState&CDIS_DISABLED)!=0;
                    HDC dc=cd->hdc;
                    RECT rc=cd->rc;
                    FillRect(dc,&rc,inCard ? self->theme.brCard : self->theme.brPage);
                    const int box=self->S(15);
                    const int bx=rc.left+self->S(1);
                    const int by=rc.top+(rc.bottom-rc.top-box)/2;
                    const COLORREF border=disabled ? RGB(90,90,90) : (checked ? self->theme.accent : RGB(150,150,150));
                    const COLORREF fill=checked ? (disabled ? RGB(90,90,90) : self->theme.accent) : (inCard ? self->theme.cardBg : self->theme.pageBg);
                    HPEN pen=CreatePen(PS_SOLID,1,border);
                    HBRUSH br=CreateSolidBrush(fill);
                    const HGDIOBJ oldP=SelectObject(dc,pen),oldB=SelectObject(dc,br);
                    if (st==BS_AUTORADIOBUTTON) {
                        Ellipse(dc,bx,by,bx+box,by+box);
                        if (checked) {
                            const int pad=self->S(4);
                            HBRUSH dot=CreateSolidBrush(RGB(25,25,25));
                            HPEN np=CreatePen(PS_NULL,0,0);
                            SelectObject(dc,dot); SelectObject(dc,np);
                            Ellipse(dc,bx+pad,by+pad,bx+box-pad,by+box-pad);
                            DeleteObject(dot); DeleteObject(np);
                        }
                    } else {
                        RoundRect(dc,bx,by,bx+box,by+box,self->S(3),self->S(3));
                        if (checked) {
                            HPEN chk=CreatePen(PS_SOLID,self->S(2),RGB(25,25,25));
                            SelectObject(dc,chk);
                            MoveToEx(dc,bx+self->S(3),by+self->S(8),nullptr);
                            LineTo(dc,bx+self->S(6),by+self->S(11));
                            LineTo(dc,bx+self->S(12),by+self->S(4));
                            DeleteObject(chk);
                        }
                    }
                    SelectObject(dc,oldP); SelectObject(dc,oldB);
                    DeleteObject(pen); DeleteObject(br);
                    wchar_t text[180]{};
                    GetWindowTextW(hdr->hwndFrom,text,180);
                    RECT tr{bx+box+self->S(8),rc.top,rc.right,rc.bottom};
                    SetBkMode(dc,TRANSPARENT);
                    SetTextColor(dc,disabled ? self->theme.textMuted : self->theme.textMain);
                    const HGDIOBJ oldF=SelectObject(dc,self->theme.fBody);
                    DrawTextW(dc,text,-1,&tr,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
                    SelectObject(dc,oldF);
                    return CDRF_SKIPDEFAULT;
                }
            }
            return 0;
        }
        case WM_APP+10:
            self->refreshGeneral();
            if (self->page==1) self->refreshPacks();
            else if (self->page==2) self->refreshApps();
            else if (self->page==4) self->refreshLearned();
            else if (self->page==5) self->refreshLanguages();
            InvalidateRect(h,nullptr,FALSE);
            return 0;
        case WM_CLOSE:
            DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            if (HWND te=GetDlgItem(h,idGenTryBox)) RemoveWindowSubclass(te,tryBoxProc,1);
            { static constexpr int listIds[5]={idPackList,idAppList,idWordList,idUndoList,idSugList};
              for (int id : listIds) if (HWND lb=GetDlgItem(h,id)) RemoveWindowSubclass(lb,wheelListProc,1); }
            self->theme.destroy();
            self->running=false;
            return 0;
        default:
            return DefWindowProcW(h,msg,w,l);
    }
}

} // namespace detail

inline HWND& settingsWindowHandle() {
    static HWND existing{};
    return existing;
}

inline void notifySettingsChanged() {
    HWND h=settingsWindowHandle();
    if (h && IsWindow(h)) PostMessageW(h,WM_APP+10,0,0);
}

inline void openSettings(const SettingsHost& host,int initialPage=0) {
    HWND& existing=settingsWindowHandle();
    if (existing && IsWindow(existing)) {
        ShowWindow(existing,SW_RESTORE);
        SetForegroundWindow(existing);
        return;
    }
    INITCOMMONCONTROLSEX icc{sizeof icc,ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    static bool registered=false;
    constexpr const wchar_t* cls=L"QuietTypeSettingsWindow";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize=sizeof wc;
        wc.lpfnWndProc=detail::SettingsWin::wndProc;
        wc.hInstance=GetModuleHandleW(nullptr);
        wc.hIcon=LoadIconW(wc.hInstance,MAKEINTRESOURCEW(1));
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        wc.lpszClassName=cls;
        if (!RegisterClassExW(&wc)) return;
        registered=true;
    }

    detail::SettingsWin win{};
    win.host=host;
    win.page=(initialPage>=0 && initialPage<detail::SettingsWin::pageCount) ? initialPage : 0;

    // Determine monitor DPI before sizing so the window opens at exact crisp size.
    POINT cursor{}; GetCursorPos(&cursor);
    const HMONITOR mon=MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{}; mi.cbSize=sizeof mi;
    GetMonitorInfoW(mon,&mi);
    const HDC sdc=GetDC(nullptr);
    const UINT dpi=sdc ? static_cast<UINT>(GetDeviceCaps(sdc,LOGPIXELSX)) : 96;
    if (sdc) ReleaseDC(nullptr,sdc);

    const DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    RECT rc{0,0,detail::sc(detail::SettingsWin::logicalW,dpi),detail::sc(detail::SettingsWin::logicalH,dpi)};
    AdjustWindowRectEx(&rc,style,FALSE,0);
    const int w=rc.right-rc.left,h=rc.bottom-rc.top;
    const int x=mi.rcWork.left+(mi.rcWork.right-mi.rcWork.left-w)/2;
    const int y=mi.rcWork.top+(mi.rcWork.bottom-mi.rcWork.top-h)/2;

    HWND hwnd=CreateWindowExW(0,cls,L"QuietType",style,x,y,w,h,nullptr,nullptr,GetModuleHandleW(nullptr),&win);
    if (!hwnd) return;
    existing=hwnd;
    ShowWindow(hwnd,SW_SHOWNORMAL);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);

    MSG msg{};
    while (win.running) {
        const BOOL result=GetMessageW(&msg,nullptr,0,0);
        if (result<=0) {
            // A tray exit or an upgrade can shut down the main window while Settings
            // owns the message loop. Release its stack-backed state and pass quit on.
            if (IsWindow(hwnd)) DestroyWindow(hwnd);
            if (result==0) PostQuitMessage(static_cast<int>(msg.wParam));
            break;
        }
        if (msg.message==WM_KEYDOWN && msg.wParam==VK_TAB && (GetKeyState(VK_CONTROL)&0x8000)) {
            for (int i=0;i<win.pageCount;++i) if (win.navOrder[i]==win.page) {
                const int delta=(GetKeyState(VK_SHIFT)&0x8000) ? win.pageCount-1 : 1;
                win.showPage(win.navOrder[(i+delta)%win.pageCount]);
                HWND next=GetNextDlgTabItem(hwnd,nullptr,FALSE);
                SetFocus(next ? next : hwnd);
                break;
            }
            continue;
        }
        if (msg.message==WM_KEYDOWN && msg.wParam==VK_ESCAPE) { DestroyWindow(hwnd); continue; }
        if (!IsDialogMessageW(hwnd,&msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    existing=nullptr;
}

} // namespace quiet::ui
