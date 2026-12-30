#pragma once
#include "settings_window.h"

// The General page: on and off, how much to correct, options, shortcuts and a box to try it in.
namespace quiet::ui::detail {

inline void SettingsWin::createGeneral() {
    const int cx=sideW+24; // 216
    const int cw=logicalW-sideW-48; // 540

    addCtrl(L"STATIC",L"",SS_NOPREFIX,0,cx+16,72,cw-130,20,idGenStatus,theme.fSection);
    addCtrl(L"STATIC",L"",SS_NOPREFIX,0,cx+16,94,cw-130,18,idGenActiveApp,theme.fSmall);
    addCtrl(L"BUTTON",L"Turn off",WS_TABSTOP|BS_PUSHBUTTON,0,cx+cw-104,77,88,30,idGenToggle,theme.fBody);

    addCtrl(L"STATIC",L"Correction level",SS_NOPREFIX,0,cx+16,135,cw-32,20,idGenCareHdr,theme.fSection);
    addCtrl(L"BUTTON",L"Strict  (only sure fixes)",WS_TABSTOP|WS_GROUP|BS_AUTORADIOBUTTON,0,cx+20,160,cw-40,22,idGenStrict,theme.fBody);
    addCtrl(L"BUTTON",L"Balanced  (recommended)",WS_TABSTOP|BS_AUTORADIOBUTTON,0,cx+20,185,cw-40,22,idGenBalanced,theme.fBody);
    addCtrl(L"BUTTON",L"Eager  (fixes the most)",WS_TABSTOP|BS_AUTORADIOBUTTON,0,cx+20,210,cw-40,22,idGenEager,theme.fBody);

    addCtrl(L"STATIC",L"Options",SS_NOPREFIX,0,cx+16,255,cw-32,20,idGenOptHdr,theme.fSection);
    addCtrl(L"BUTTON",L"Expand chat slang (u \x2192 you, pls \x2192 please)",WS_TABSTOP|BS_AUTOCHECKBOX,0,cx+20,280,cw-40,22,idGenSlang,theme.fBody);
    addCtrl(L"BUTTON",L"Fix real-word slips in context (come form \x2192 come from)",WS_TABSTOP|BS_AUTOCHECKBOX,0,cx+20,305,cw-40,22,idGenConf,theme.fBody);
    addCtrl(L"BUTTON",L"Fix spelling by sound (fizishun \x2192 physician)",WS_TABSTOP|BS_AUTOCHECKBOX,0,cx+20,330,cw-40,22,idGenPhon,theme.fBody);
    addCtrl(L"BUTTON",L"Capitalize sentence starts and \"I\" (Done. i \x2192 Done. I)",WS_TABSTOP|BS_AUTOCHECKBOX,0,cx+20,355,cw-40,22,idGenCaps,theme.fBody);
    addCtrl(L"BUTTON",L"Start QuietType when I sign in to Windows",WS_TABSTOP|BS_AUTOCHECKBOX,0,cx+20,380,cw-40,22,idGenStartup,theme.fBody);

    addCtrl(L"STATIC",L"Shortcuts",SS_NOPREFIX,0,cx+16,425,cw-32,20,idGenKeyHdr,theme.fSection);
    addCtrl(L"STATIC",L"Turn on/off",SS_NOPREFIX,0,cx+20,454,116,20,idGenKeyLbl,theme.fBody);
    addCtrl(L"STATIC",L"Fix last word",SS_NOPREFIX,0,cx+20,485,116,20,idGenFixLbl,theme.fBody);
    addCtrl(L"STATIC",L"",SS_NOPREFIX,0,cx+140,485,260,20,idGenFixVal,theme.fBody);
    addCtrl(L"STATIC",L"",SS_NOPREFIX,0,cx+140,454,260,20,idGenKeyVal,theme.fBody);
    addCtrl(L"BUTTON",L"Change...",WS_TABSTOP|BS_PUSHBUTTON,0,cx+cw-104,450,88,26,idGenKeyBtn,theme.fBody);
    addCtrl(L"BUTTON",L"Change...",WS_TABSTOP|BS_PUSHBUTTON,0,cx+cw-104,481,88,26,idGenFixBtn,theme.fBody);

    addCtrl(L"STATIC",L"Try typing here",SS_NOPREFIX,0,cx+16,530,120,20,idGenTryHdr,theme.fSection);
    addCtrl(L"STATIC",L"Try \"May teh froce be wiht u\" or \"filosofy\" + Space",SS_NOPREFIX,0,cx+140,532,cw-156,18,idGenTryHint,theme.fSmall);
    HWND tryEdit=addCtrl(L"EDIT",L"",WS_TABSTOP|WS_BORDER|ES_AUTOHSCROLL,0,cx+16,554,cw-32,28,idGenTryBox,theme.fBody);
    if (tryEdit) {
        trySession.fresh();
        SetWindowSubclass(tryEdit,tryBoxProc,1,reinterpret_cast<DWORD_PTR>(this));
    }
}

// Live in-window sandbox subclass: lets users test QuietType right inside Settings without the global hook.
inline LRESULT CALLBACK SettingsWin::tryBoxProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR ref) {
    auto* self=reinterpret_cast<SettingsWin*>(ref);
    if (!self) return DefSubclassProc(h,msg,w,l);
    if (msg==WM_LBUTTONDOWN || msg==WM_RBUTTONDOWN || msg==WM_PASTE || msg==WM_CUT || msg==WM_SETFOCUS) {
        self->trySession.fresh();
        return DefSubclassProc(h,msg,w,l);
    }
    if (msg==WM_KEYDOWN) {
        if (w==VK_LEFT || w==VK_RIGHT || w==VK_UP || w==VK_DOWN || w==VK_HOME || w==VK_END || w==VK_DELETE)
            self->trySession.reset();
        return DefSubclassProc(h,msg,w,l);
    }
    if (msg==WM_CHAR) {
        const wchar_t ch=static_cast<wchar_t>(w);
        if (ch==VK_BACK) { self->trySession.backspace(); return DefSubclassProc(h,msg,w,l); }
        if (ch==L'\r' || ch==L'\n') { self->trySession.fresh(); return 0; }
        if (ch<L' ') { self->trySession.reset(); return DefSubclassProc(h,msg,w,l); }
        // Sync live settings + active overlay before scoring.
        EnterCriticalSection(self->host.lock);
        self->trySession.care=static_cast<Care>(*self->host.care);
        self->trySession.policy=self->host.session->policy;
        self->trySession.fixes=self->host.session->fixes;
        self->trySession.habits=self->host.session->habits;
        self->trySession.learn=self->host.session->learn;
        const wchar_t* exe=(self->host.lastAppExe && self->host.lastAppExe[0]) ? self->host.lastAppExe : self->host.activeExe;
        self->trySession.overlay=self->host.packs->resolveForApp(exe);
        const Action a=self->trySession.type(static_cast<char16_t>(ch),true,true);
        LeaveCriticalSection(self->host.lock);
        if (a.swallow) {
            DWORD s0{},s1{};
            SendMessageW(h,EM_GETSEL,reinterpret_cast<WPARAM>(&s0),reinterpret_cast<LPARAM>(&s1));
            const DWORD from=s0>=a.back ? s0-a.back : 0;
            wchar_t out[84]{};
            for (size_t i=0;i<a.length && i<82;++i) out[i]=static_cast<wchar_t>(a.text[i]);
            SendMessageW(h,EM_SETSEL,from,s1);
            SendMessageW(h,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(out));
            return 0;
        }
        return DefSubclassProc(h,msg,w,l);
    }
    return DefSubclassProc(h,msg,w,l);
}

inline void SettingsWin::refreshGeneral() const {
    const bool off=*host.paused!=0;
    wchar_t st[128]{};
    swprintf(st,128,L"QuietType is %ls  \x00b7  %ld fixed, %ld undone this session",off ? L"OFF" : L"ON",*host.corrected,*host.reverted);
    SetDlgItemTextW(hwnd,idGenStatus,st);
    wchar_t active[180]{};
    formatActiveBanner(active);
    SetDlgItemTextW(hwnd,idGenActiveApp,active);
    SetDlgItemTextW(hwnd,idGenToggle,off ? L"Turn on" : L"Turn off");

    // Check whether a global pack (Default pack or Temporary override) forces any General options.
    OverlayFlags gFlags{};
    wchar_t gName[64]{};
    EnterCriticalSection(host.lock);
    if (const auto global=host.packs->choose(nullptr);global.overlay) {
        gFlags=global.overlay->flags;
        wcsncpy(gName,host.packs->entries[global.pack].displayName,63);
    }
    LeaveCriticalSection(host.lock);

    wchar_t lbl[160]{};
    const bool careForced=gName[0] && gFlags.care>=0;
    if (careForced) swprintf(lbl,160,L"Correction level  (set by %ls)",gName);
    else wcscpy(lbl,L"Correction level");
    SetDlgItemTextW(hwnd,idGenCareHdr,lbl);
    CheckRadioButton(hwnd,idGenStrict,idGenEager,idGenStrict+(careForced ? gFlags.care : static_cast<int>(*host.care)));
    EnableWindow(GetDlgItem(hwnd,idGenStrict),!careForced);
    EnableWindow(GetDlgItem(hwnd,idGenBalanced),!careForced);
    EnableWindow(GetDlgItem(hwnd,idGenEager),!careForced);

    const auto syncOpt=[&](int id,const wchar_t* baseLabel,bool baseVal,int8_t forced) {
        const bool isForced=gName[0] && forced>=0;
        if (isForced) swprintf(lbl,160,L"%ls  (set by %ls)",baseLabel,gName);
        else wcsncpy(lbl,baseLabel,159);
        SetDlgItemTextW(hwnd,id,lbl);
        CheckDlgButton(hwnd,id,(isForced ? forced!=0 : baseVal) ? BST_CHECKED : BST_UNCHECKED);
        EnableWindow(GetDlgItem(hwnd,id),!isForced);
    };
    syncOpt(idGenSlang,L"Expand chat slang (u \x2192 you, pls \x2192 please)",*host.slangOpt!=0,gFlags.slang);
    syncOpt(idGenConf,L"Fix real-word slips in context (come form \x2192 come from)",*host.confusablesOpt!=0,gFlags.confusables);
    syncOpt(idGenPhon,L"Fix spelling by sound (fizishun \x2192 physician)",*host.phoneticOpt!=0,gFlags.phonetic);

    syncOpt(idGenCaps,L"Capitalize sentence starts and \"I\" (Done. i \x2192 Done. I)",*host.capitalsOpt!=0,gFlags.capitals);
    CheckDlgButton(hwnd,idGenStartup,setup::startsWithWindows() ? BST_CHECKED : BST_UNCHECKED);
    SetDlgItemTextW(hwnd,idGenKeyVal,*host.shortcutName ? host.shortcutName : L"(not set)");
    SetDlgItemTextW(hwnd,idGenFixVal,host.fixName && *host.fixName ? host.fixName : L"Not set");
}

inline void SettingsWin::generalCommand(WORD id,[[maybe_unused]] WORD note) {
    if (id==idGenToggle) {
        InterlockedXor(host.paused,1);
        if (host.updateTrayIcon) host.updateTrayIcon(nullptr);
        refreshGeneral();
        InvalidateRect(hwnd,nullptr,FALSE);
    } else if (id>=idGenStrict && id<=idGenEager) {
        const LONG val=id-idGenStrict;
        InterlockedExchange(host.care,val);
        setup::number(setup::appKey,L"Care",static_cast<DWORD>(val));
    } else if (id==idGenSlang) {
        const LONG on=IsDlgButtonChecked(hwnd,idGenSlang)==BST_CHECKED ? 1 : 0;
        InterlockedExchange(host.slangOpt,on);
        setup::number(setup::appKey,L"Slang",static_cast<DWORD>(on));
        EnterCriticalSection(host.lock); host.session->policy.slang=on!=0; LeaveCriticalSection(host.lock);
    } else if (id==idGenConf) {
        const LONG on=IsDlgButtonChecked(hwnd,idGenConf)==BST_CHECKED ? 1 : 0;
        InterlockedExchange(host.confusablesOpt,on);
        setup::number(setup::appKey,L"Confusables",static_cast<DWORD>(on));
        EnterCriticalSection(host.lock); host.session->policy.confusables=on!=0; LeaveCriticalSection(host.lock);
    } else if (id==idGenPhon) {
        const LONG on=IsDlgButtonChecked(hwnd,idGenPhon)==BST_CHECKED ? 1 : 0;
        InterlockedExchange(host.phoneticOpt,on);
        setup::number(setup::appKey,L"Phonetic",static_cast<DWORD>(on));
        EnterCriticalSection(host.lock); host.session->policy.phonetic=on!=0; LeaveCriticalSection(host.lock);
    } else if (id==idGenCaps) {
        const LONG on=IsDlgButtonChecked(hwnd,idGenCaps)==BST_CHECKED ? 1 : 0;
        InterlockedExchange(host.capitalsOpt,on);
        setup::number(setup::appKey,L"Capitals",static_cast<DWORD>(on));
        EnterCriticalSection(host.lock); host.session->policy.capitals=on!=0; LeaveCriticalSection(host.lock);
    } else if (id==idGenStartup) {
        wchar_t self[MAX_PATH]{};
        if (GetModuleFileNameW(nullptr,self,MAX_PATH)<MAX_PATH)
            setup::startWithWindows(IsDlgButtonChecked(hwnd,idGenStartup)==BST_CHECKED,self);
    } else if (id==idGenKeyBtn) {
        if (host.changeShortcut) host.changeShortcut();
        refreshGeneral();
    } else if (id==idGenFixBtn) {
        if (host.changeFixKeys) host.changeFixKeys();
        refreshGeneral();
    }
}

} // namespace quiet::ui::detail
