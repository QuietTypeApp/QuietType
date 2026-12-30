#pragma once
#include "settings_window.h"

// The Learned page: slips, words left alone and suggestions.
namespace quiet::ui::detail {

inline void SettingsWin::createLearned() {
    const int cx=sideW+24; // 216
    const int cw=logicalW-sideW-48; // 540

    addCtrl(L"STATIC",L"Learning saves exceptions and counts of typing slips, encrypted on this PC.\nNo typing history is kept. Nothing is sent online.",SS_NOPREFIX,0,cx,54,cw,30,idPrivNote,theme.fSmall);
    addCtrl(L"BUTTON",L"Learn from my corrections",WS_TABSTOP|BS_AUTOCHECKBOX,0,cx+16,100,205,22,idLearnOn,theme.fBody);
    addCtrl(L"STATIC",L"",SS_RIGHT|SS_NOPREFIX,0,cx+222,103,cw-238,16,idLearnState,theme.fSmall);
    addCtrl(L"STATIC",L"",SS_NOPREFIX,0,cx+16,148,cw-32,16,idLearnTotal,theme.fSmall);
    addCtrl(L"STATIC",L"Slips you fixed yourself (recent ones count more)",SS_NOPREFIX,0,cx+16,168,cw-32,20,idSlipHdr,theme.fSection);
    addCtrl(L"STATIC",L"",SS_NOPREFIX,0,cx+20,190,260,110,idSlipNames,theme.fBody);
    addCtrl(L"STATIC",L"",SS_RIGHT|SS_NOPREFIX,0,cx+290,190,80,110,idSlipCounts,theme.fBody);
    addCtrl(L"STATIC",L"",SS_NOPREFIX,0,cx,318,cw,20,idUndoHdr,theme.fSection);
    addCtrl(L"LISTBOX",L"",WS_TABSTOP|WS_VSCROLL|WS_BORDER|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,0,cx,340,cw,74,idUndoList,theme.fBody);
    addCtrl(L"BUTTON",L"Allow fixing it again",WS_TABSTOP|BS_PUSHBUTTON,0,cx,420,144,28,idUndoAllow,theme.fBody);
    addCtrl(L"BUTTON",L"Forget everything...",WS_TABSTOP|BS_PUSHBUTTON,0,cx+cw-144,420,144,28,idUndoForget,theme.fBody);
    addCtrl(L"BUTTON",L"Suggest recurring typos for My Words (in memory only, never saved)",WS_TABSTOP|BS_AUTOCHECKBOX,0,cx,460,cw,22,idSugOn,theme.fBody);
    addCtrl(L"LISTBOX",L"",WS_TABSTOP|WS_VSCROLL|WS_BORDER|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,0,cx,486,cw,84,idSugList,theme.fBody);
    addCtrl(L"BUTTON",L"Add to My Words",WS_TABSTOP|BS_PUSHBUTTON,0,cx,578,132,28,idSugAdd,theme.fBody);
    addCtrl(L"BUTTON",L"Dismiss",WS_TABSTOP|BS_PUSHBUTTON,0,cx+140,578,88,28,idSugDismiss,theme.fBody);
}

inline void SettingsWin::refreshLearned() {
    static const wchar_t* const kinds[slipKinds]={L"Swapped letters",L"Letter doubled or not",L"Missed letter",
        L"Key next to it",L"Similar sound",L"Extra letter",L"Other wrong letter"};
    wchar_t names[260]{},counts[100]{};
    SendDlgItemMessageW(hwnd,idUndoList,LB_RESETCONTENT,0,0);
    SendDlgItemMessageW(hwnd,idSugList,LB_RESETCONTENT,0,0);
    sugRowCount=0;
    EnterCriticalSection(host.lock);
    const bool on=!host.learnOpt || *host.learnOpt!=0;
    const bool sugOn=host.suggestOpt && *host.suggestOpt!=0;
    CheckDlgButton(hwnd,idLearnOn,on ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd,idSugOn,sugOn ? BST_CHECKED : BST_UNCHECKED);
    EnableWindow(GetDlgItem(hwnd,idSugOn),on);
    EnableWindow(GetDlgItem(hwnd,idSugList),on && sugOn);
    unsigned n=0;
    const unsigned nLang=langCount();
    for (unsigned l=0;l<nLang;++l) n+=host.learnt[l]->wordCount;
    for (unsigned i=0;i<slipKinds;++i) {
        uint32_t sum=0;
        for (unsigned l=0;l<nLang;++l) sum+=host.learnt[l]->counts[i];
        wcscat(names,kinds[i]); wcscat(names,L"\n");
        wchar_t one[14]{};
        swprintf(one,14,L"%u\n",sum);
        wcscat(counts,one);
    }
    for (unsigned l=0;l<nLang;++l) for (unsigned i=host.learnt[l]->wordCount;i--;) {
        wchar_t w[33]{};
        MultiByteToWideChar(CP_UTF8,0,host.learnt[l]->words[i],-1,w,33);
        SendDlgItemMessageW(hwnd,idUndoList,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(w));
    }
    for (unsigned i=0;i<host.session->suggestions.count;++i) {
        const auto& e=host.session->suggestions.items[i];
        if (e.dismissed || e.count<Suggestions::threshold) continue;
        memcpy(sugFrom[sugRowCount],e.from,keyBytes);
        memcpy(sugTo[sugRowCount],e.to,keyBytes);
        sugLang[sugRowCount]=e.language<nLang ? e.language : 0;
        ++sugRowCount;
        wchar_t row[110]{},wf[36]{},wt[36]{};
        MultiByteToWideChar(CP_UTF8,0,e.from,-1,wf,35);
        MultiByteToWideChar(CP_UTF8,0,e.to,-1,wt,35);
        swprintf(row,110,L"%ls  \x2192  %ls  (fixed %u\x00d7)",wf,wt,static_cast<unsigned>(e.count));
        SendDlgItemMessageW(hwnd,idSugList,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(row));
    }
    LeaveCriticalSection(host.lock);
    if (host.totalLine) {
        wchar_t tot[128]{};
        host.totalLine(tot);
        SetDlgItemTextW(hwnd,idLearnTotal,tot);
    }
    SetDlgItemTextW(hwnd,idLearnState,!on ? L"Paused  \x00b7  nothing new is counted or saved" : sugOn ? L"Active  \x00b7  slips, undone words & suggestions" : L"Active  \x00b7  counts slips & undone words");
    SetDlgItemTextW(hwnd,idSlipNames,names);
    SetDlgItemTextW(hwnd,idSlipCounts,counts);
    SetDlgItemTextW(hwnd,idUndoHdr,n ? L"Words left alone (undone with Ctrl+Z):" : on ? L"No undone words yet. Press Ctrl+Z right after a fix to keep a word." : L"No undone words saved.");
    EnableWindow(GetDlgItem(hwnd,idUndoAllow),FALSE);
    EnableWindow(GetDlgItem(hwnd,idSugAdd),FALSE);
    EnableWindow(GetDlgItem(hwnd,idSugDismiss),FALSE);
}

inline void SettingsWin::learnedCommand(WORD id,[[maybe_unused]] WORD note) {
    if (id==idUndoList && note==LBN_SELCHANGE) {
        EnableWindow(GetDlgItem(hwnd,idUndoAllow),SendDlgItemMessageW(hwnd,idUndoList,LB_GETCURSEL,0,0)!=LB_ERR);
    } else if (id==idUndoAllow) {
        const LRESULT sel=SendDlgItemMessageW(hwnd,idUndoList,LB_GETCURSEL,0,0);
        if (sel!=LB_ERR && SendDlgItemMessageW(hwnd,idUndoList,LB_GETTEXTLEN,static_cast<WPARAM>(sel),0)<=32) {
            wchar_t wide[33]{}; char word[keyBytes]{};
            SendDlgItemMessageW(hwnd,idUndoList,LB_GETTEXT,static_cast<WPARAM>(sel),reinterpret_cast<LPARAM>(wide));
            toKey(reinterpret_cast<const char16_t*>(wide),wcslen(wide),word,sizeof word);
            const unsigned nLang=langCount();
            EnterCriticalSection(host.lock);
            for (unsigned l=0;l<nLang;++l) {
                const int at=host.learnt[l]->find(word);
                if (at>=0) host.learnt[l]->forget(static_cast<unsigned>(at));
            }
            LeaveCriticalSection(host.lock);
            if (host.scheduleSaveLearned) host.scheduleSaveLearned();
            refreshLearned();
        }
    } else if (id==idLearnOn && note==BN_CLICKED) {
        const LONG on=IsDlgButtonChecked(hwnd,idLearnOn)==BST_CHECKED ? 1 : 0;
        InterlockedExchange(host.learnOpt,on);
        setup::number(setup::appKey,L"Learn",static_cast<DWORD>(on));
        EnterCriticalSection(host.lock);
        host.session->learn=on!=0;
        if (!on) host.session->forgetSuggestions();
        LeaveCriticalSection(host.lock);
        refreshLearned();
    } else if (id==idSugOn && note==BN_CLICKED) {
        const LONG on=IsDlgButtonChecked(hwnd,idSugOn)==BST_CHECKED ? 1 : 0;
        if (host.suggestOpt) InterlockedExchange(host.suggestOpt,on);
        setup::number(setup::appKey,L"Suggest",static_cast<DWORD>(on));
        EnterCriticalSection(host.lock);
        host.session->suggest=on!=0;
        if (!on) host.session->forgetSuggestions();
        LeaveCriticalSection(host.lock);
        refreshLearned();
    } else if (id==idUndoForget) {
        if (host.forgetAll) host.forgetAll(hwnd);
        refreshLearned();
    } else if (id==idSugList && note==LBN_SELCHANGE) {
        const bool has=SendDlgItemMessageW(hwnd,idSugList,LB_GETCURSEL,0,0)!=LB_ERR;
        EnableWindow(GetDlgItem(hwnd,idSugAdd),has);
        EnableWindow(GetDlgItem(hwnd,idSugDismiss),has);
    } else if (id==idSugAdd) {
        const LRESULT sel=SendDlgItemMessageW(hwnd,idSugList,LB_GETCURSEL,0,0);
        if (sel!=LB_ERR && static_cast<unsigned>(sel)<sugRowCount) {
            char16_t from16[33]{},to16[33]{};
            size_t flen=0,tlen=0;
            fromKey(sugFrom[sel],strlen(sugFrom[sel]),from16,32,flen);
            fromKey(sugTo[sel],strlen(sugTo[sel]),to16,32,tlen);
            EnterCriticalSection(host.lock);
            const unsigned language=sugLang[sel];
            const bool ok=host.fixes[language]->add(from16,flen,to16,tlen);
            if (ok) host.session->suggestions.remove(sugFrom[sel],language);
            LeaveCriticalSection(host.lock);
            if (ok && host.saveFixes) host.saveFixes(hwnd,language);
            else if (!ok) MessageBoxW(hwnd,L"My Words is full (200). Remove one first.",L"QuietType",MB_OK|MB_ICONINFORMATION);
            refreshLearned();
        }
    } else if (id==idSugDismiss) {
        const LRESULT sel=SendDlgItemMessageW(hwnd,idSugList,LB_GETCURSEL,0,0);
        if (sel!=LB_ERR && static_cast<unsigned>(sel)<sugRowCount) {
            EnterCriticalSection(host.lock);
            host.session->suggestions.dismiss(sugFrom[sel],sugLang[sel]);
            LeaveCriticalSection(host.lock);
            refreshLearned();
        }
    }
}

} // namespace quiet::ui::detail
