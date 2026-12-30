#pragma once
#include "settings_window.h"

// The My Words page: custom corrections, with import and export.
namespace quiet::ui::detail {

inline void SettingsWin::createWords() {
    const int cx=sideW+24; // 216
    const int cw=logicalW-sideW-48; // 540

    addCtrl(L"STATIC",L"Your custom corrections take priority over packs. Example: omw \x2192 on my way.",SS_NOPREFIX,0,cx,58,cw,18,idWordSub,theme.fSmall);
    addCtrl(L"STATIC",L"When I type (1\x2013""3 words)",SS_NOPREFIX,0,cx+16,96,200,18,idWordFromLbl,theme.fSmall);
    addCtrl(L"STATIC",L"Change it to",SS_NOPREFIX,0,cx+228,96,200,18,idWordToLbl,theme.fSmall);
    HWND eFrom=addCtrl(L"EDIT",L"",WS_TABSTOP|WS_BORDER|ES_AUTOHSCROLL,0,cx+16,116,200,26,idWordFrom,theme.fBody);
    HWND eTo=addCtrl(L"EDIT",L"",WS_TABSTOP|WS_BORDER|ES_AUTOHSCROLL,0,cx+228,116,200,26,idWordTo,theme.fBody);
    addCtrl(L"STATIC",L"",SS_NOPREFIX,0,cx+16,146,cw-32,18,idWordHint,theme.fSmall);
    SendMessageW(eFrom,EM_SETLIMITTEXT,48,0);
    SendMessageW(eTo,EM_SETLIMITTEXT,64,0);
    addCtrl(L"BUTTON",L"Add",WS_TABSTOP|BS_PUSHBUTTON,0,cx+cw-96,115,80,28,idWordAdd,theme.fBody);
    addCtrl(L"LISTBOX",L"",WS_TABSTOP|WS_VSCROLL|WS_BORDER|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,0,cx,172,cw,300,idWordList,theme.fBody);
    addCtrl(L"BUTTON",L"Remove",WS_TABSTOP|BS_PUSHBUTTON,0,cx,486,96,30,idWordRemove,theme.fBody);
    addCtrl(L"BUTTON",L"Import...",WS_TABSTOP|BS_PUSHBUTTON,0,cx+cw-202,486,96,30,idWordImport,theme.fBody);
    addCtrl(L"BUTTON",L"Export...",WS_TABSTOP|BS_PUSHBUTTON,0,cx+cw-96,486,96,30,idWordExport,theme.fBody);
}

inline void SettingsWin::showWords(unsigned language) {
    const unsigned nLang=langCount();
    wordsLang=language<nLang ? language : 0;
    if (GetDlgItem(hwnd,idWordLangCb)) SendDlgItemMessageW(hwnd,idWordLangCb,CB_SETCURSEL,wordsLang,0);
    refreshWords();
}

inline void SettingsWin::refreshWords() const {
    const Fixes* own=host.fixes[wordsLang];
    SendDlgItemMessageW(hwnd,idWordList,LB_RESETCONTENT,0,0);
    EnterCriticalSection(host.lock);
    for (unsigned i=0;i<own->count;++i) {
        wchar_t line[140]{};
        MultiByteToWideChar(CP_UTF8,0,own->pairs[i].from,-1,line,60);
        wcscat(line,L"  \x2192  ");
        unsigned n=static_cast<unsigned>(wcslen(line));
        for (const char16_t* p=own->pairs[i].to;*p;++p) line[n++]=static_cast<wchar_t>(*p);
        SendDlgItemMessageW(hwnd,idWordList,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(line));
    }
    LeaveCriticalSection(host.lock);
    EnableWindow(GetDlgItem(hwnd,idWordRemove),FALSE);
}

inline size_t SettingsWin::readBox(HWND d,int id,char16_t (&out)[72]) {
    wchar_t t[72]{};
    size_t n=GetDlgItemTextW(d,id,t,72),start=0;
    while (n && t[n-1]==L' ') --n;
    while (start<n && t[start]==L' ') ++start;
    memset(out,0,sizeof out);
    for (size_t i=start;i<n;++i) out[i-start]=static_cast<char16_t>(t[i]);
    return n-start;
}

inline void SettingsWin::exportPersonalWords() const {
    if (MessageBoxW(hwnd,L"This plain-text backup includes your custom corrections and kept words, including learned exceptions from undo. Review it before sharing. Continue?",L"Export My Words",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONINFORMATION)!=IDOK) return;
    wchar_t path[MAX_PATH]=L"my-quiettype-words.qtpack";
    OPENFILENAMEW ofn{};
    ofn.lStructSize=sizeof ofn;
    ofn.hwndOwner=hwnd;
    ofn.lpstrFilter=L"QuietType Pack (*.qtpack)\0*.qtpack\0Text Files (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile=path;
    ofn.nMaxFile=MAX_PATH;
    ofn.lpstrDefExt=L"qtpack";
    ofn.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return;

    const HANDLE f=CreateFileW(path,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (f==INVALID_HANDLE_VALUE) {
        MessageBoxW(hwnd,L"Could not write to that file.",L"QuietType",MB_OK|MB_ICONWARNING);
        return;
    }
    const auto writeUtf8=[&](const char* s) {
        DWORD w{}; WriteFile(f,s,static_cast<DWORD>(strlen(s)),&w,nullptr);
    };
    writeUtf8("# QuietType personal words backup (.qtpack format)\r\n[pack]\r\nid = \"my-words\"\r\nname = \"My QuietType Words\"\r\nversion = \"1.0\"\r\nlanguage = \"");
    writeUtf8(host.languageCode(wordsLang));
    writeUtf8("\"\r\n\r\n[protect]\r\n");
    const Fixes* own=host.fixes[wordsLang];
    const Habits* kept=host.learnt[wordsLang];
    EnterCriticalSection(host.lock);
    unsigned pCount=0;
    for (unsigned i=0;i<kept->wordCount;++i,++pCount) { writeUtf8(kept->words[i]); writeUtf8("\r\n"); }
    writeUtf8("\r\n[replace]\r\n");
    const unsigned rCount=own->count;
    for (unsigned i=0;i<rCount;++i) {
        char toUtf8[64*3+1]{},line[sizeof(Fixes::Pair::from)+sizeof toUtf8+8]{}; // up to 3 bytes a character
        WideCharToMultiByte(CP_UTF8,0,reinterpret_cast<const wchar_t*>(own->pairs[i].to),-1,toUtf8,sizeof toUtf8,nullptr,nullptr);
        snprintf(line,sizeof line,"%s -> %s\r\n",own->pairs[i].from,toUtf8);
        writeUtf8(line);
    }
    LeaveCriticalSection(host.lock);
    CloseHandle(f);
    wchar_t msg[160]{};
    swprintf(msg,160,L"Exported %u custom correction%ls and %u kept word%ls.",rCount,rCount==1 ? L"" : L"s",pCount,pCount==1 ? L"" : L"s");
    MessageBoxW(hwnd,msg,L"QuietType",MB_OK|MB_ICONINFORMATION);
}

inline void SettingsWin::importPack(const wchar_t* path,const char* text,size_t bytes,unsigned to,const char* packId) {
    wchar_t file[64]{},say[300]{};
    PackManager::packFile(path,file);
    EnterCriticalSection(host.lock);
    const int existing=host.packs->findById(packId);
    if (existing>=0) wcscpy(file,host.packs->entries[existing].file);
    const bool there=host.packs->has(file);
    const bool full=!there && host.packs->count>=PackManager::maxPacks;
    LeaveCriticalSection(host.lock);
    if (full) { MessageBoxW(hwnd,L"Up to 32 packs can be installed. Remove a pack first.",L"QuietType",MB_OK); return; }
    if (there) {
        swprintf(say,300,L"You already have the pack %ls. Replace it?",file);
        if (MessageBoxW(hwnd,say,L"QuietType",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES) return;
    }
    EnterCriticalSection(host.lock);
    wchar_t saved[64]{};
    const int at=host.packs->add(file,text,bytes,saved,there);
    host.session->overlay=host.packs->resolveForApp(host.activeExe);
    wchar_t name[64]{},old[64]{};
    bool ask=false;
    if (at>=0) {
        wcscpy(name,host.packs->entries[at].displayName);
        const int was=host.packs->defaultFor(host.languageCode(to));
        ask=was!=at;
        if (was>=0) wcscpy(old,host.packs->entries[was].displayName);
    }
    LeaveCriticalSection(host.lock);
    if (at<0) { MessageBoxW(hwnd,L"The pack could not be added.",L"QuietType",MB_OK|MB_ICONWARNING); return; }
    if (ask) {
        if (old[0]) swprintf(say,300,L"%ls was added to your packs.\n\nUse it in all apps now, instead of %ls?",name,old);
        else swprintf(say,300,L"%ls was added to your packs.\n\nUse it in all apps now?",name);
        if (MessageBoxW(hwnd,say,L"QuietType",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES) {
            EnterCriticalSection(host.lock);
            host.packs->setDefaultPack(at,host.languageCode(to));
            host.session->overlay=host.packs->resolveForApp(host.activeExe);
            LeaveCriticalSection(host.lock);
            if (host.updateTrayIcon) host.updateTrayIcon(nullptr);
        }
    }
    showPage(1);
    showPacks(to);
    SendDlgItemMessageW(hwnd,idPackList,LB_SETCURSEL,static_cast<WPARAM>(at),0);
    updatePackPreview();
}

inline void SettingsWin::importWordsFile(bool asPack) {
    wchar_t path[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize=sizeof ofn;
    ofn.hwndOwner=hwnd;
    ofn.lpstrFilter=L"QuietType Pack (*.qtpack)\0*.qtpack\0Text Files (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile=path;
    ofn.nMaxFile=MAX_PATH;
    if (asPack) {
        ofn.lpstrTitle=L"Add a QuietType pack";
        ofn.lpstrFilter=L"QuietType Pack (*.qtpack)\0*.qtpack\0\0";
    }
    ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return;

    const HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if (f==INVALID_HANDLE_VALUE) { MessageBoxW(hwnd,L"Could not open this file.",L"QuietType",MB_OK|MB_ICONWARNING); return; }
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(f,&sz) || sz.QuadPart<=0 || static_cast<size_t>(sz.QuadPart)>OverlayPack::maxFileBytes) {
        CloseHandle(f);
        MessageBoxW(hwnd,L"File is empty or exceeds the 256 KB pack limit.",L"QuietType",MB_OK|MB_ICONWARNING);
        return;
    }
    const size_t bytes=static_cast<size_t>(sz.QuadPart);
    char* buf=static_cast<char*>(malloc(bytes+1));
    DWORD got{};
    const bool readOk=buf && ReadFile(f,buf,static_cast<DWORD>(bytes),&got,nullptr) && got==bytes;
    CloseHandle(f);
    if (!readOk) { free(buf); return; }
    buf[bytes]=0;

    OverlayPack pack{};
    OverlayAudit audit{};
    const bool ok=parseOverlay(buf,bytes,pack,audit);
    struct Text { char* p; ~Text() { free(p); } } text{buf};
    if (!ok) {
        wchar_t err[160]{},wmsg[96]{};
        MultiByteToWideChar(CP_UTF8,0,audit.error,-1,wmsg,95);
        swprintf(err,160,L"Could not import file (line %u):\n%ls",audit.errorLine,wmsg);
        MessageBoxW(hwnd,err,L"QuietType",MB_OK|MB_ICONWARNING);
        return;
    }
    // A file made for another installed language goes to that one.
    const unsigned nLang=langCount();
    unsigned to=asPack ? packsLang : wordsLang;
    if (!speaks(pack.language,host.languageCode(to))) {
        for (to=0;to<nLang && !speaks(pack.language,host.languageCode(to));) ++to;
        if (to==nLang) {
            wchar_t name[64]{},say[160]{};
            languageName(pack.language,name);
            swprintf(say,160,L"These words are for %ls, which is not installed.",name);
            MessageBoxW(hwnd,say,L"QuietType",MB_OK|MB_ICONINFORMATION);
            return;
        }
    }
    if (asPack || pack.wordCount) {
        if (!pack.wordCount && !pack.replaceCount && !pack.protectCount && !audit.flagsChanged) {
            MessageBoxW(hwnd,L"This pack has no words or rules.",L"QuietType",MB_OK|MB_ICONWARNING);
            return;
        }
        wchar_t summary[512]{},name[65]{};
        MultiByteToWideChar(CP_UTF8,0,pack.name,-1,name,65);
        const bool warn=audit.realWordRewrites || audit.urlOrPathRewrites;
        swprintf(summary,512,L"Add %ls?\n\nVocabulary: %u\nCorrections: %u\nProtected words: %u\nSettings: %u\n\n"
            L"Detected dictionary word rewrites: %u\nLinks or paths: %u\n\nOnly add packs from sources you trust.",
            name[0]?name:L"this pack",pack.wordCount,pack.replaceCount,pack.protectCount,audit.flagsChanged,
            audit.realWordRewrites,audit.urlOrPathRewrites);
        if (MessageBoxW(hwnd,summary,L"QuietType",MB_YESNO|MB_DEFBUTTON2|(warn?MB_ICONWARNING:0))==IDYES)
            importPack(path,buf,bytes,to,pack.id);
        return;
    }
    if (audit.realWordRewrites || audit.urlOrPathRewrites) {
        wchar_t warn[256]{};
        swprintf(warn,256,L"Heads up: this file rewrites %u real dictionary word%ls and %u URL/path%ls.\n\nImport anyway?",
            audit.realWordRewrites,audit.realWordRewrites==1 ? L"" : L"s",
            audit.urlOrPathRewrites,audit.urlOrPathRewrites==1 ? L"" : L"s");
        if (MessageBoxW(hwnd,warn,L"QuietType",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES) return;
    }
    unsigned addedFixes=0,addedProtects=0;
    EnterCriticalSection(host.lock);
    for (unsigned i=0;i<pack.replaceCount;++i) {
        const auto& r=pack.replaces[i];
        if (r.words<1 || r.words>3 || r.toLen>64) continue;
        char16_t from16[Fixes::fromMost+1]{};
        size_t flen=0;
        if (!fromKey(r.from,strlen(r.from),from16,Fixes::fromMost,flen)) continue;
        if (host.fixes[to]->add(from16,flen,r.to,r.toLen)) ++addedFixes;
    }
    for (unsigned i=0;i<pack.protectCount;++i) {
        char16_t w16[33]{};
        size_t wlen=0;
        if (!fromKey(pack.protects[i],strlen(pack.protects[i]),w16,32,wlen)) continue;
        const unsigned beforeCount=host.learnt[to]->wordCount;
        host.learnt[to]->keep(w16,wlen);
        if (host.learnt[to]->wordCount>beforeCount) ++addedProtects;
    }
    LeaveCriticalSection(host.lock);
    if (addedFixes && host.saveFixes) host.saveFixes(hwnd,to);
    if (addedProtects && host.scheduleSaveLearned) host.scheduleSaveLearned();
    showWords(to);
    wchar_t msg[160]{};
    swprintf(msg,160,L"Imported %u custom correction%ls and %u kept word%ls.",addedFixes,addedFixes==1 ? L"" : L"s",addedProtects,addedProtects==1 ? L"" : L"s");
    MessageBoxW(hwnd,msg,L"QuietType",MB_OK|MB_ICONINFORMATION);
}

inline void SettingsWin::wordsCommand(WORD id,[[maybe_unused]] WORD note) {
    if (id==idWordTo && note==EN_CHANGE) {
        // Shown only while it matters: a capital here is written every time.
        wchar_t t[72]{},shown[72]{};
        GetDlgItemTextW(hwnd,idWordTo,t,72);
        bool upper=false;
        for (const wchar_t* c=t;*c;++c) upper=upper || Fixes::isCapital(static_cast<char16_t>(*c));
        const wchar_t* say=upper ? L"Capitals will always be written like this, even mid-sentence." : L"";
        GetDlgItemTextW(hwnd,idWordHint,shown,72);
        if (wcscmp(say,shown)) SetDlgItemTextW(hwnd,idWordHint,say);
    } else if (id==idWordAdd) {
        char16_t from[72]{},to[72]{};
        const size_t n=readBox(hwnd,idWordFrom,from),m=readBox(hwnd,idWordTo,to);
        if (wordsLang==host.typedLanguage() && dictionaryWord(from,n) && m &&
            MessageBoxW(hwnd,L"That is a real word. It will be changed every time you type it.\n\nAdd it anyway?",
                L"QuietType",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES) return;
        EnterCriticalSection(host.lock);
        const bool full=host.fixes[wordsLang]->count==Fixes::capacity,ok=host.fixes[wordsLang]->add(from,n,to,m);
        LeaveCriticalSection(host.lock);
        if (!ok) {
            MessageBoxW(hwnd,full ? L"The list is full (200). Remove one first." :
                L"The first box needs 1 to 3 words (letters/apostrophes only; single words need at least 2 letters). The second box cannot be empty (max 64 characters).",
                L"QuietType",MB_OK|MB_ICONINFORMATION);
            return;
        }
        if (host.saveFixes) host.saveFixes(hwnd,wordsLang);
        refreshWords();
        SetDlgItemTextW(hwnd,idWordFrom,L"");
        SetDlgItemTextW(hwnd,idWordTo,L"");
        SetFocus(GetDlgItem(hwnd,idWordFrom));
    } else if (id==idWordList && note==LBN_SELCHANGE) {
        EnableWindow(GetDlgItem(hwnd,idWordRemove),SendDlgItemMessageW(hwnd,idWordList,LB_GETCURSEL,0,0)!=LB_ERR);
    } else if (id==idWordRemove) {
        const LRESULT sel=SendDlgItemMessageW(hwnd,idWordList,LB_GETCURSEL,0,0);
        if (sel!=LB_ERR) {
            EnterCriticalSection(host.lock); host.fixes[wordsLang]->remove(static_cast<unsigned>(sel)); LeaveCriticalSection(host.lock);
            if (host.saveFixes) host.saveFixes(hwnd,wordsLang);
            refreshWords();
        }
    } else if (id==idWordLangCb && note==CBN_SELCHANGE) {
        showWords(static_cast<unsigned>(SendDlgItemMessageW(hwnd,idWordLangCb,CB_GETCURSEL,0,0)));
    } else if (id==idWordImport) {
        importWordsFile(false);
    } else if (id==idWordExport) {
        exportPersonalWords();
    }
}

} // namespace quiet::ui::detail
