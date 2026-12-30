#pragma once
#include "settings_window.h"

// The Apps page: what QuietType does in each app.
namespace quiet::ui::detail {

inline void SettingsWin::createApps() {
    const int cx=sideW+24; // 216
    const int cw=logicalW-sideW-48; // 540

    addCtrl(L"STATIC",L"Pick a pack or turn QuietType off for specific apps. Everything else uses the default pack.",SS_NOPREFIX,0,cx,58,cw,18,idAppSub,theme.fSmall);
    addCtrl(L"STATIC",L"",SS_NOPREFIX,0,cx+16,94,cw-32,20,idAppLive,theme.fSection);
    addCtrl(L"STATIC",L"App",SS_NOPREFIX,0,cx+16,124,72,20,idAppPickLbl,theme.fBody);
    addCtrl(L"COMBOBOX",L"",WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST,0,cx+92,120,cw-206,240,idAppPickCb,theme.fBody);
    addCtrl(L"BUTTON",L"Browse...",WS_TABSTOP|BS_PUSHBUTTON,0,cx+cw-104,119,88,26,idAppBrowse,theme.fBody);
    addCtrl(L"STATIC",L"Rule",SS_NOPREFIX,0,cx+16,158,72,20,idAppRuleLbl,theme.fBody);
    addCtrl(L"COMBOBOX",L"",WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST,0,cx+92,154,cw-206,220,idAppRuleCb,theme.fBody);
    addCtrl(L"BUTTON",L"Apply rule",WS_TABSTOP|BS_PUSHBUTTON,0,cx+cw-104,153,88,26,idAppSave,theme.fBody);

    addCtrl(L"STATIC",L"Your app rules",SS_NOPREFIX,0,cx,216,cw,20,idAppListHdr,theme.fSection);
    addCtrl(L"LISTBOX",L"",WS_TABSTOP|WS_VSCROLL|WS_BORDER|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,0,cx,240,cw,220,idAppList,theme.fBody);
    addCtrl(L"BUTTON",L"Remove rule",WS_TABSTOP|BS_PUSHBUTTON,0,cx,472,112,30,idAppRemove,theme.fBody);
    addCtrl(L"BUTTON",L"Refresh open apps",WS_TABSTOP|BS_PUSHBUTTON,0,cx+cw-138,472,138,30,idAppRefresh,theme.fBody);
    addCtrl(L"STATIC",L"Terminals, code editors and password managers stay off by default unless you add a rule above.",SS_NOPREFIX,0,cx,514,cw,20,idAppHint,theme.fSmall);
}

inline void SettingsWin::addOpenAppIfMissing(const wchar_t* exe,const wchar_t* title) {
    if (!exe || !exe[0] || (host.neverApp && host.neverApp(exe))) return;
    for (unsigned i=0;i<openAppCount;++i) if (!_wcsicmp(openApps[i].exe,exe)) return;
    if (openAppCount>=64) return;
    wcsncpy(openApps[openAppCount].exe,exe,63);
    wcsncpy(openApps[openAppCount].title,(title && title[0]) ? title : exe,63);
    ++openAppCount;
}

inline BOOL CALLBACK SettingsWin::enumWinCb(HWND h,LPARAM l) {
    auto* self=reinterpret_cast<SettingsWin*>(l);
    if (!IsWindowVisible(h) || GetWindowTextLengthW(h)==0) return TRUE;
    DWORD pid{};
    if (!GetWindowThreadProcessId(h,&pid) || !pid) return TRUE;
    const HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!proc) return TRUE;
    wchar_t path[MAX_PATH]{};
    DWORD sz=MAX_PATH;
    const bool ok=QueryFullProcessImageNameW(proc,0,path,&sz)!=FALSE;
    CloseHandle(proc);
    if (!ok) return TRUE;
    const wchar_t* slash=wcsrchr(path,L'\\');
    const wchar_t* exe=slash ? slash+1 : path;
    if (!exe[0] || (self->host.neverApp && self->host.neverApp(exe))) return TRUE;
    if (!_wcsicmp(exe,L"explorer.exe") || !_wcsicmp(exe,L"ApplicationFrameHost.exe") || !_wcsicmp(exe,L"TextInputHost.exe")) return TRUE;
    for (unsigned i=0;i<self->openAppCount;++i) if (!_wcsicmp(self->openApps[i].exe,exe)) return TRUE;
    if (self->openAppCount>=64) return TRUE;
    auto& dst=self->openApps[self->openAppCount++];
    wcsncpy(dst.exe,exe,63);
    if (self->host.appTitle) self->host.appTitle(path,dst.title);
    else wcsncpy(dst.title,exe,63);
    return TRUE;
}

inline void SettingsWin::populateOpenApps(const wchar_t* selectExe) {
    openAppCount=0;
    if (host.lastAppExe && host.lastAppExe[0]) addOpenAppIfMissing(host.lastAppExe,host.lastAppTitle);
    EnumWindows(enumWinCb,reinterpret_cast<LPARAM>(this));
    if (selectExe && selectExe[0]) addOpenAppIfMissing(selectExe,selectExe);

    SendDlgItemMessageW(hwnd,idAppPickCb,CB_RESETCONTENT,0,0);
    int want=0;
    for (unsigned i=0;i<openAppCount;++i) {
        wchar_t label[140]{};
        if (_wcsicmp(openApps[i].title,openApps[i].exe)) swprintf(label,140,L"%ls  (%ls)",openApps[i].title,openApps[i].exe);
        else wcsncpy(label,openApps[i].exe,139);
        SendDlgItemMessageW(hwnd,idAppPickCb,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
        if (selectExe && !_wcsicmp(openApps[i].exe,selectExe)) want=static_cast<int>(i);
    }
    if (openAppCount) SendDlgItemMessageW(hwnd,idAppPickCb,CB_SETCURSEL,static_cast<WPARAM>(want),0);
}

inline void SettingsWin::refreshApps(const wchar_t* selectExe) {
    wchar_t active[180]{};
    formatActiveBanner(active);
    SetDlgItemTextW(hwnd,idAppLive,active);
    populateOpenApps(selectExe);

    syncSelectedAppRuleDropdown();

    // Gather union of all apps in HKCU\Software\QuietType\AppPacks and HKCU\Software\QuietType\Apps.
    ruleRowCount=0;
    const auto addRuleExe=[&](const wchar_t* exe) {
        if (!exe || !exe[0] || (host.neverApp && host.neverApp(exe))) return;
        for (unsigned i=0;i<ruleRowCount;++i) if (!_wcsicmp(ruleRows[i].exe,exe)) return;
        if (ruleRowCount<96) wcsncpy(ruleRows[ruleRowCount++].exe,exe,63);
    };
    EnterCriticalSection(host.lock);
    for (unsigned i=0;i<host.packs->bindingCount;++i) addRuleExe(host.packs->bindings[i].exe);
    LeaveCriticalSection(host.lock);
    HKEY key{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER,appsRegKey,0,KEY_READ,&key)==ERROR_SUCCESS) {
        for (DWORD i=0;;++i) {
            wchar_t name[64]{};
            DWORD nLen=64;
            if (RegEnumValueW(key,i,name,&nLen,nullptr,nullptr,nullptr,nullptr)!=ERROR_SUCCESS) break;
            addRuleExe(name);
        }
        RegCloseKey(key);
    }

    SendDlgItemMessageW(hwnd,idAppList,LB_RESETCONTENT,0,0);
    EnterCriticalSection(host.lock);
    for (unsigned i=0;i<ruleRowCount;++i) {
        const wchar_t* exe=ruleRows[i].exe;
        wchar_t row[180]{};
        const bool on=!host.appOn || host.appOn(exe);
        if (!on) {
            swprintf(row,180,L"%ls  \x2192  Off (paused)",exe);
        } else {
            const int choice=host.packs->appPackChoice(exe);
            if (choice==PackManager::modeBaseOnly) swprintf(row,180,L"%ls  \x2192  No pack",exe);
            else if (choice>=0 && static_cast<unsigned>(choice)<host.packs->count) {
                wchar_t label[140]{};
                host.packs->packLabel(choice,!host.packs->fits(choice),label);
                swprintf(row,180,L"%ls  \x2192  %ls",exe,label);
            }
            else swprintf(row,180,L"%ls  \x2192  On (uses default pack)",exe);
        }
        SendDlgItemMessageW(hwnd,idAppList,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(row));
    }
    LeaveCriticalSection(host.lock);
    EnableWindow(GetDlgItem(hwnd,idAppRemove),FALSE);
}

// What the chosen app can be set to: packs for the language being typed, and the one it has already.
inline void SettingsWin::syncSelectedAppRuleDropdown() const {
    const int idx=static_cast<int>(SendDlgItemMessageW(hwnd,idAppPickCb,CB_GETCURSEL,0,0));
    const wchar_t* exe=idx>=0 && static_cast<unsigned>(idx)<openAppCount ? openApps[idx].exe : nullptr;
    SendDlgItemMessageW(hwnd,idAppRuleCb,CB_RESETCONTENT,0,0);
    addPick(idAppRuleCb,L"Use default pack",PackManager::modeAuto);
    addPick(idAppRuleCb,L"Off (pause QuietType in this app)",ruleOff);
    addPick(idAppRuleCb,L"No pack",PackManager::modeBaseOnly);
    EnterCriticalSection(host.lock);
    const int has=exe ? host.packs->appPackChoice(exe) : PackManager::modeAuto;
    for (int i=0;i<static_cast<int>(host.packs->count);++i) {
        const bool fits=host.packs->fits(i);
        if (!fits && i!=has) continue;
        wchar_t label[140]{};
        host.packs->packLabel(i,!fits,label);
        addPick(idAppRuleCb,label,i);
    }
    LeaveCriticalSection(host.lock);
    pick(idAppRuleCb,exe && host.appOn && !host.appOn(exe) ? ruleOff : has);
}

inline void SettingsWin::appsCommand(WORD id,[[maybe_unused]] WORD note) {
    if (id==idAppPickCb && note==CBN_SELCHANGE) {
        syncSelectedAppRuleDropdown();
    } else if (id==idAppBrowse) {
        wchar_t path[MAX_PATH]{};
        OPENFILENAMEW ofn{};
        ofn.lStructSize=sizeof ofn;
        ofn.hwndOwner=hwnd;
        ofn.lpstrFilter=L"Programs (*.exe)\0*.exe\0";
        ofn.lpstrFile=path;
        ofn.nMaxFile=MAX_PATH;
        ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST;
        if (GetOpenFileNameW(&ofn)) {
            const wchar_t* slash=wcsrchr(path,L'\\');
            const wchar_t* exe=slash ? slash+1 : path;
            if (host.neverApp && host.neverApp(exe)) {
                MessageBoxW(hwnd,L"Password managers and QuietType itself are always excluded for safety.",L"QuietType",MB_OK|MB_ICONINFORMATION);
            } else {
                refreshApps(exe);
            }
        }
    } else if (id==idAppSave) {
        const int appIdx=static_cast<int>(SendDlgItemMessageW(hwnd,idAppPickCb,CB_GETCURSEL,0,0));
        const int rule=picked(idAppRuleCb);
        if (appIdx<0 || static_cast<unsigned>(appIdx)>=openAppCount) return;
        const wchar_t* exe=openApps[appIdx].exe;
        EnterCriticalSection(host.lock);
        if (rule==PackManager::modeAuto) {
            // Use default pack: enable app if it was explicitly off, clear custom pack override.
            setup::number(appsRegKey,exe,1);
            host.packs->setAppPack(exe,PackManager::modeAuto);
        } else if (rule==ruleOff) {
            // Off (paused in this app).
            setup::number(appsRegKey,exe,0);
            host.packs->setAppPack(exe,PackManager::modeAuto);
        } else {
            setup::number(appsRegKey,exe,1);
            host.packs->setAppPack(exe,rule);
        }
        host.session->overlay=host.packs->resolveForApp(host.activeExe);
        if (host.field) InterlockedIncrement(host.field);
        LeaveCriticalSection(host.lock);
        if (host.updateTrayIcon) host.updateTrayIcon(nullptr);
        refreshApps(exe);
    } else if (id==idAppList && note==LBN_SELCHANGE) {
        const LRESULT sel=SendDlgItemMessageW(hwnd,idAppList,LB_GETCURSEL,0,0);
        EnableWindow(GetDlgItem(hwnd,idAppRemove),sel!=LB_ERR);
    } else if (id==idAppRemove) {
        const LRESULT sel=SendDlgItemMessageW(hwnd,idAppList,LB_GETCURSEL,0,0);
        if (sel!=LB_ERR && static_cast<unsigned>(sel)<ruleRowCount) {
            wchar_t exe[64]{};
            wcsncpy(exe,ruleRows[sel].exe,63);
            RegDeleteKeyValueW(HKEY_CURRENT_USER,appsRegKey,exe);
            EnterCriticalSection(host.lock);
            host.packs->setAppPack(exe,PackManager::modeAuto);
            host.session->overlay=host.packs->resolveForApp(host.activeExe);
            if (host.field) InterlockedIncrement(host.field);
            LeaveCriticalSection(host.lock);
            if (host.updateTrayIcon) host.updateTrayIcon(nullptr);
            refreshApps();
        }
    } else if (id==idAppRefresh) {
        refreshApps();
    }
}

} // namespace quiet::ui::detail
