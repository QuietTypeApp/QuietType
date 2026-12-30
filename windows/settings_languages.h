#pragma once
#include "settings_window.h"

// The Languages page, and the language selector shown on other pages.
namespace quiet::ui::detail {

inline void SettingsWin::createLanguages() {
    const int cx=sideW+24; // 216
    const int cw=logicalW-sideW-48; // 540

    addCtrl(L"STATIC",L"Automatic uses the language your Windows keyboard is set to.",SS_NOPREFIX,0,cx,58,cw,18,idLangSub,theme.fSmall);
    addCtrl(L"STATIC",L"Correct in",SS_NOPREFIX,0,cx+16,102,100,20,idLangLbl,theme.fBody);
    addCtrl(L"COMBOBOX",L"",WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST,0,cx+128,98,cw-144,240,idLangCb,theme.fBody);
    addCtrl(L"STATIC",L"",SS_NOPREFIX,0,cx,146,cw,20,idLangNow,theme.fSmall);
    addCtrl(L"STATIC",L"Installed languages",SS_NOPREFIX,0,cx,154,cw,20,idLangHdr,theme.fSection);
    addCtrl(L"LISTBOX",L"",WS_VSCROLL|WS_BORDER|LBS_NOSEL|LBS_NOINTEGRALHEIGHT,0,cx,178,cw,174,idLangList,theme.fBody);
    addCtrl(L"BUTTON",L"Add language...",WS_TABSTOP|BS_PUSHBUTTON,0,cx,366,132,30,idLangAdd,theme.fBody);
    addCtrl(L"BUTTON",L"Open folder",WS_TABSTOP|BS_PUSHBUTTON,0,cx+142,366,106,30,idLangFolder,theme.fBody);
    syncLanguageCombos();
}

inline void SettingsWin::syncLanguageCombos() const {
    const unsigned nLang=langCount();
    SendDlgItemMessageW(hwnd,idLangCb,CB_RESETCONTENT,0,0);
    SendDlgItemMessageW(hwnd,idLangCb,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Automatic (follow my keyboard)"));
    for (unsigned i=0;i<nLang;++i) {
        wchar_t name[64]{},line[80]{};
        languageName(host.languageCode(i),name);
        swprintf(line,80,L"Always %ls",name);
        SendDlgItemMessageW(hwnd,idLangCb,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(line));
    }
    languagePicker(idWordLangLbl,idWordLangCb,3,wordsLang);
    languagePicker(idPackLangLbl,idPackLangCb,1,packsLang);
}

// "Language" in the top right corner of a page. Not there while only one is installed.
inline void SettingsWin::languagePicker(int lblId,int cbId,int owner,unsigned selected) const {
    const unsigned nLang=langCount();
    const int cx=sideW+24,cw=logicalW-cx-24;
    if (nLang>1 && !GetDlgItem(hwnd,cbId)) {
        HWND lbl=addCtrl(L"STATIC",L"Language",SS_RIGHT|SS_NOPREFIX,0,cx+cw-256,29,68,18,lblId,theme.fSmall);
        HWND cb=addCtrl(L"COMBOBOX",L"",WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST,0,cx+cw-180,24,180,240,cbId,theme.fBody);
        const int vis=page==owner ? SW_SHOW : SW_HIDE;
        if (lbl) ShowWindow(lbl,vis);
        if (cb) ShowWindow(cb,vis);
    }
    if (HWND cb=GetDlgItem(hwnd,cbId)) {
        SendMessageW(cb,CB_RESETCONTENT,0,0);
        for (unsigned i=0;i<nLang;++i) {
            wchar_t name[64]{};
            languageName(host.languageCode(i),name);
            SendMessageW(cb,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
        }
        SendMessageW(cb,CB_SETCURSEL,selected<nLang ? selected : 0,0);
    }
}

inline void SettingsWin::refreshLanguages() const {
    syncLanguageCombos();
    wchar_t why[160]{},name[64]{},line[160]{};
    const bool idle=host.idle(why);
    const unsigned now=host.typedLanguage();
    const int chosen=host.chosenLanguage();
    const unsigned nLang=langCount();
    SendDlgItemMessageW(hwnd,idLangCb,CB_SETCURSEL,static_cast<WPARAM>(chosen+1),0);
    SetDlgItemTextW(hwnd,idLangNow,idle ? why : L"");
    if (page==5) {
        const int cx=sideW+24,cw=logicalW-cx-24;
        const int shift=idle ? 22 : 0;
        if (HWND wNow=GetDlgItem(hwnd,idLangNow)) ShowWindow(wNow,idle ? SW_SHOW : SW_HIDE);
        if (HWND wHdr=GetDlgItem(hwnd,idLangHdr)) MoveWindow(wHdr,S(cx),S(154+shift),S(cw),S(20),TRUE);
        if (HWND wLst=GetDlgItem(hwnd,idLangList)) MoveWindow(wLst,S(cx),S(178+shift),S(cw),S(174-shift),TRUE);
    }
    SendDlgItemMessageW(hwnd,idLangList,LB_RESETCONTENT,0,0);
    for (unsigned i=0;i<nLang;++i) {
        languageName(host.languageCode(i),name);
        swprintf(line,160,L"%ls%ls%ls",name,i ? L"" : L"  \x00b7  built in",!idle && i==now ? L"  \x00b7  in use now" : L"");
        SendDlgItemMessageW(hwnd,idLangList,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(line));
    }
}

inline void SettingsWin::languagesCommand(WORD id,[[maybe_unused]] WORD note) {
    if (id==idLangCb && note==CBN_SELCHANGE) {
        host.chooseLanguage(static_cast<int>(SendDlgItemMessageW(hwnd,idLangCb,CB_GETCURSEL,0,0))-1);
        refreshLanguages();
        InvalidateRect(hwnd,nullptr,FALSE);
    } else if (id==idLangAdd) {
        if (host.addLanguage && host.addLanguage(hwnd)>=0) {
            refreshLanguages();
            InvalidateRect(hwnd,nullptr,FALSE);
        }
    } else if (id==idLangFolder) {
        host.openLanguages();
    }
}

} // namespace quiet::ui::detail
