#pragma once
#include "settings_window.h"

// The Packs page: the default pack of each language and the installed pack files.
namespace quiet::ui::detail {

inline void SettingsWin::createPacks() {
    const int cx=sideW+24; // 216
    const int cw=logicalW-sideW-48; // 540

    addCtrl(L"STATIC",L"",SS_NOPREFIX,0,cx+16,74,cw-32,20,idPackLive,theme.fSection);
    addCtrl(L"COMBOBOX",L"",WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST,0,cx+16,98,cw-32,220,idPackDefCb,theme.fBody);
    addCtrl(L"STATIC",L"",SS_NOPREFIX,0,cx+16,133,cw-132,18,idPackDefHint,theme.fSmall);
    addCtrl(L"BUTTON",L"Turn off",WS_TABSTOP|BS_PUSHBUTTON,0,cx+cw-104,128,88,26,idPackModeOff,theme.fBody);

    addCtrl(L"STATIC",L"Installed packs",SS_NOPREFIX,0,cx,174,cw,20,idPackListHdr,theme.fSection);
    addCtrl(L"LISTBOX",L"",WS_TABSTOP|WS_VSCROLL|WS_BORDER|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,0,cx,198,cw,172,idPackList,theme.fBody);
    addCtrl(L"STATIC",L"",SS_OWNERDRAW,0,cx,436,cw,166,idPackPreview,theme.fBody); // drawPackDetails
    addCtrl(L"BUTTON",L"Add pack...",WS_TABSTOP|BS_PUSHBUTTON,0,cx,380,112,30,idPackAdd,theme.fBody);
    addCtrl(L"BUTTON",L"Edit file",WS_TABSTOP|BS_PUSHBUTTON,0,cx+122,380,96,30,idPackEdit,theme.fBody);
    addCtrl(L"BUTTON",L"Open folder",WS_TABSTOP|BS_PUSHBUTTON,0,cx+228,380,112,30,idPackFolder,theme.fBody);
    HWND reloadButton=addCtrl(L"BUTTON",L"Reload",WS_TABSTOP|BS_PUSHBUTTON,0,cx+cw-96,380,96,30,idPackReload,theme.fBody);
    HWND tip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,
        0,0,0,0,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (tip && reloadButton) {
        TOOLINFOW info{};
        info.cbSize=sizeof info;
        info.uFlags=TTF_IDISHWND|TTF_SUBCLASS;
        info.hwnd=hwnd;
        info.uId=reinterpret_cast<UINT_PTR>(reloadButton);
        info.lpszText=const_cast<wchar_t*>(L"Reload all packs and check for errors and conflicting rules.");
        SendMessageW(tip,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&info));
    }
}

inline void SettingsWin::updatePackPreview() const {
    const LRESULT sel=SendDlgItemMessageW(hwnd,idPackList,LB_GETCURSEL,0,0);
    wchar_t details[1024]{};
    bool hasSel=false;
    EnterCriticalSection(host.lock);
    if (sel!=LB_ERR && static_cast<unsigned>(sel)<host.packs->count) {
        PackManager::formatPackDetails(host.packs->entries[sel],details);
        hasSel=true;
    } else {
        wcscpy(details,L"Select a pack above to see what words it leaves alone, what corrections it adds, and which settings it changes.");
    }
    LeaveCriticalSection(host.lock);
    SetDlgItemTextW(hwnd,idPackPreview,details);
    InvalidateRect(GetDlgItem(hwnd,idPackPreview),nullptr,FALSE);
    EnableWindow(GetDlgItem(hwnd,idPackEdit),hasSel);
}

// The rows of formatPackDetails as two columns. Text without a tab takes the full width.
inline void SettingsWin::drawPackDetails(const DRAWITEMSTRUCT& item) const {
    const HDC dc=item.hDC;
    const RECT& box=item.rcItem;
    FillRect(dc,&box,theme.brPage);
    SelectObject(dc,theme.fBody);
    SetBkMode(dc,TRANSPARENT);
    wchar_t text[1024]{};
    GetWindowTextW(item.hwndItem,text,1024);
    LONG y=box.top;
    for (wchar_t* row=text;*row;) {
        wchar_t* end=wcschr(row,L'\n');
        if (end) *end=0;
        wchar_t* value=wcschr(row,L'\t');
        RECT r{box.left,y,box.right,box.bottom};
        if (value) {
            *value++=0;
            SetTextColor(dc,theme.textMuted);
            DrawTextW(dc,row,-1,&r,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX);
            r.left+=S(100);
        } else value=row;
        SetTextColor(dc,value==row ? theme.textMuted : theme.textMain);
        constexpr UINT how=DT_LEFT|DT_NOPREFIX|DT_WORDBREAK;
        RECT size=r;
        DrawTextW(dc,value,-1,&size,how|DT_CALCRECT);
        DrawTextW(dc,value,-1,&r,how);
        y+=size.bottom-size.top+S(8);
        if (!end) break;
        row=end+1;
    }
}

// The temporary pack is chosen from the icon by the clock. While one is on, this page says so and can end it.
inline void SettingsWin::updatePackHint() const {
    wchar_t hint[180]=L"Used in apps that have no rule of their own on the Apps page.";
    const char* typed=host.languageCode(host.typedLanguage());
    EnterCriticalSection(host.lock);
    const int mode=host.packs->manualMode;
    if (mode==PackManager::modeBaseOnly) wcscpy(hint,L"For now, no pack is used in any app.");
    else if (mode>=0 && static_cast<unsigned>(mode)<host.packs->count) {
        const wchar_t* name=host.packs->entries[mode].displayName;
        wchar_t lang[64]{};
        languageName(typed,lang);
        if (host.packs->fits(mode,typed)) swprintf(hint,180,L"For now, %ls is used in all apps instead.",name);
        else swprintf(hint,180,L"Temporary pack %ls is paused while you type %ls.",name,lang);
    }
    LeaveCriticalSection(host.lock);
    SetDlgItemTextW(hwnd,idPackDefHint,hint);
    ShowWindow(GetDlgItem(hwnd,idPackModeOff),page==1 && mode!=PackManager::modeAuto ? SW_SHOW : SW_HIDE);
}

inline void SettingsWin::refreshPacks() const {
    SetDlgItemTextW(hwnd,idPackLive,L"Default pack");
    const LRESULT row=SendDlgItemMessageW(hwnd,idPackList,LB_GETCURSEL,0,0);
    SendDlgItemMessageW(hwnd,idPackDefCb,CB_RESETCONTENT,0,0);
    SendDlgItemMessageW(hwnd,idPackList,LB_RESETCONTENT,0,0);
    const char* lang=host.languageCode(packsLang<langCount() ? packsLang : 0);
    EnterCriticalSection(host.lock);
    addPick(idPackDefCb,L"No pack",-1);
    for (unsigned i=0;i<host.packs->count;++i) {
        const auto& e=host.packs->entries[i];
        if (host.packs->fits(static_cast<int>(i),lang)) addPick(idPackDefCb,e.displayName,static_cast<int>(i));
        wchar_t line[180]{};
        host.packs->formatPackRow(e,line,lang);
        SendDlgItemMessageW(hwnd,idPackList,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(line));
    }
    const int usual=host.packs->defaultFor(lang);
    const unsigned pCount=host.packs->count;
    LeaveCriticalSection(host.lock);
    pick(idPackDefCb,usual);
    if (pCount) SendDlgItemMessageW(hwnd,idPackList,LB_SETCURSEL,row>=0 && static_cast<unsigned>(row)<pCount ? static_cast<WPARAM>(row) : 0,0);
    updatePackHint();
    updatePackPreview();
}

inline void SettingsWin::showPacks(unsigned language) {
    packsLang=language<langCount() ? language : 0;
    if (GetDlgItem(hwnd,idPackLangCb)) SendDlgItemMessageW(hwnd,idPackLangCb,CB_SETCURSEL,packsLang,0);
    refreshPacks();
}

inline void SettingsWin::packsCommand(WORD id,[[maybe_unused]] WORD note) {
    if (id==idPackModeOff) {
        EnterCriticalSection(host.lock);
        host.packs->manualMode=PackManager::modeAuto;
        host.session->overlay=host.packs->resolveForApp(host.activeExe);
        LeaveCriticalSection(host.lock);
        updatePackHint();
        if (host.updateTrayIcon) host.updateTrayIcon(nullptr);
    } else if (id==idPackDefCb && note==CBN_SELCHANGE) {
        const int sel=picked(idPackDefCb);
        EnterCriticalSection(host.lock);
        host.packs->setDefaultPack(sel,host.languageCode(packsLang));
        host.session->overlay=host.packs->resolveForApp(host.activeExe);
        LeaveCriticalSection(host.lock);
        updatePackHint();
        if (host.updateTrayIcon) host.updateTrayIcon(nullptr);
    } else if (id==idPackLangCb && note==CBN_SELCHANGE) {
        showPacks(static_cast<unsigned>(SendDlgItemMessageW(hwnd,idPackLangCb,CB_GETCURSEL,0,0)));
    } else if (id==idPackList && note==LBN_SELCHANGE) {
        updatePackPreview();
    } else if (id==idPackEdit || (id==idPackList && note==LBN_DBLCLK)) {
        const LRESULT sel=SendDlgItemMessageW(hwnd,idPackList,LB_GETCURSEL,0,0);
        wchar_t full[MAX_PATH]{};
        EnterCriticalSection(host.lock);
        if (sel!=LB_ERR && static_cast<unsigned>(sel)<host.packs->count && host.packs->dir[0])
            swprintf(full,MAX_PATH,L"%ls\\%ls",host.packs->dir,host.packs->entries[sel].file);
        LeaveCriticalSection(host.lock);
        wchar_t notepad[MAX_PATH]{},quoted[MAX_PATH+3]{};
        const UINT at=GetSystemDirectoryW(notepad,MAX_PATH-13);
        if (full[0] && at && at<MAX_PATH-13) {
            wcscat(notepad,L"\\notepad.exe");
            swprintf(quoted,MAX_PATH+3,L"\"%ls\"",full);
            ShellExecuteW(nullptr,L"open",notepad,quoted,nullptr,SW_SHOWNORMAL);
        }
    } else if (id==idPackAdd) {
        importWordsFile(true);
    } else if (id==idPackFolder) {
        if (host.packs->dir[0]) ShellExecuteW(nullptr,L"explore",host.packs->dir,nullptr,nullptr,SW_SHOWNORMAL);
    } else if (id==idPackReload) {
        wchar_t report[1600]{};
        EnterCriticalSection(host.lock);
        host.packs->reload();
        host.session->overlay=host.packs->resolveForApp(host.activeExe);
        host.packs->formatAuditReport(report);
        const bool warn=host.packs->hasWarningsOrErrors();
        LeaveCriticalSection(host.lock);
        refreshPacks();
        MessageBoxW(hwnd,report,L"QuietType Packs",MB_OK|(warn ? MB_ICONWARNING : MB_ICONINFORMATION));
    }
}

} // namespace quiet::ui::detail
