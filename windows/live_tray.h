#pragma once
// Window thread: the icon by the clock, its menu, shortcuts, languages, saving and opening Settings.
#include "live_keys.h"

namespace {
HICON onIcon{},offIcon{};

// The on/off shortcut, stored the way the Windows hotkey box reports it:
// key in the low byte, HOTKEYF_ modifiers in the high byte.
constexpr WORD defaultShortcut=MAKEWORD(VK_SPACE,HOTKEYF_CONTROL|HOTKEYF_SHIFT);
constexpr WORD defaultFixShortcut=MAKEWORD(VK_SPACE,HOTKEYF_CONTROL);
WORD shortcut=defaultShortcut;
wchar_t shortcutName[48]{},fixName[48]{};

// Ctrl or Alt plus one more modifier or key group, so plain typing and Ctrl+C stay safe.
bool usable(WORD s) {
    const BYTE m=HIBYTE(s)&(HOTKEYF_SHIFT|HOTKEYF_CONTROL|HOTKEYF_ALT);
    return LOBYTE(s) && (m&(m-1)); // at least two modifiers
}

// "Fix last word" allows Ctrl+Space, Ctrl+Shift+<key>, Alt+Shift+<key>, or a single F2..F12 key.
bool usableFix(WORD s) {
    const BYTE vk=LOBYTE(s);
    const BYTE m=HIBYTE(s)&(HOTKEYF_SHIFT|HOTKEYF_CONTROL|HOTKEYF_ALT);
    if (!vk) return false;
    if (m==0 && vk>=VK_F2 && vk<=VK_F12) return true;
    if (m==HOTKEYF_CONTROL && vk==VK_SPACE) return true;
    return m==(HOTKEYF_CONTROL|HOTKEYF_SHIFT) || m==(HOTKEYF_ALT|HOTKEYF_SHIFT);
}

void nameKeys(WORD s,wchar_t (&name)[48]) {
    const BYTE m=HIBYTE(s);
    wchar_t key[24]{};
    GetKeyNameTextW(static_cast<LONG>(MapVirtualKeyW(LOBYTE(s),MAPVK_VK_TO_VSC)<<16 | (m&HOTKEYF_EXT ? 1u<<24 : 0u)),key,24);
    swprintf(name,48,L"%ls%ls%ls%ls",m&HOTKEYF_CONTROL ? L"Ctrl+" : L"",m&HOTKEYF_ALT ? L"Alt+" : L"",m&HOTKEYF_SHIFT ? L"Shift+" : L"",key);
}

void setFixKeys(WORD s) {
    InterlockedExchange(&fixKeys,s);
    if (s) nameKeys(s,fixName);
    else fixName[0]=0;
}

bool sameKeys(WORD a,WORD b) { return LOBYTE(a)==LOBYTE(b) && !((HIBYTE(a)^HIBYTE(b))&(HOTKEYF_SHIFT|HOTKEYF_CONTROL|HOTKEYF_ALT)); }

bool bindShortcut(WORD s) {
    UnregisterHotKey(window,1);
    if (!s) { shortcut=0; shortcutName[0]=0; return true; }
    const BYTE m=HIBYTE(s);
    UINT mods=MOD_NOREPEAT;
    if (m&HOTKEYF_CONTROL) mods|=MOD_CONTROL;
    if (m&HOTKEYF_SHIFT) mods|=MOD_SHIFT;
    if (m&HOTKEYF_ALT) mods|=MOD_ALT;
    if (!usable(s) || !RegisterHotKey(window,1,mods,LOBYTE(s))) return false;
    shortcut=s;
    nameKeys(s,shortcutName);
    return true;
}

// say: a short note above the icon, or null.
bool idle(wchar_t (&why)[160]) {
    EnterCriticalSection(&learning);
    const bool is=basePacks.idle(keyboard,why);
    LeaveCriticalSection(&learning);
    return is;
}

void icon(DWORD command,const wchar_t* say=nullptr) {
    wchar_t why[160]{};
    const bool waiting=idle(why) && !paused;
    NOTIFYICONDATAW n{};
    n.cbSize=sizeof n;
    n.hWnd=window;
    n.uID=1;
    n.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
    n.uCallbackMessage=trayMessage;
    n.hIcon=paused || waiting ? offIcon : onIcon;
    wchar_t packLabel[80]{};
    EnterCriticalSection(&learning);
    packs.activePackName(activeExe,packLabel);
    LeaveCriticalSection(&learning);
    swprintf(n.szTip,128,L"QuietType is %ls \x00b7 %ls%ls%ls%ls",paused ? L"OFF" : L"ON",packLabel,
        *shortcutName ? L" (" : L"",shortcutName,*shortcutName ? L")" : L"");
    if (waiting) wcsncpy(n.szTip,why,127);
    if (say) {
        n.uFlags|=NIF_INFO;
        n.dwInfoFlags=NIIF_USER|NIIF_NOSOUND|NIIF_RESPECT_QUIET_TIME;
        wcscpy(n.szInfoTitle,paused ? L"QuietType is off" : waiting ? L"QuietType is waiting" : L"QuietType is on");
        wcsncpy(n.szInfo,say,255);
    }
    SetWindowTextW(window,paused ? L"QuietType (off)" : L"QuietType"); // hidden window: lets tests read the state
    Shell_NotifyIconW(command,&n);
    quiet::ui::notifySettingsChanged();
}

// The keyboard now writes another language. Explained once for each language that is not installed.
void keyboardChanged() {
    wchar_t why[160]{},name[24]{},say[250]{};
    if (!idle(why) || paused) { icon(NIM_MODIFY); return; }
    EnterCriticalSection(&learning);
    const WORD id=keyboard;
    LeaveCriticalSection(&learning);
    swprintf(name,24,L"Told-%04x",static_cast<unsigned>(PRIMARYLANGID(id)));
    if (quiet::setup::number(name,0)) { icon(NIM_MODIFY); return; }
    quiet::setup::number(quiet::setup::appKey,name,1);
    swprintf(say,250,L"%ls%ls",why,quiet::BasePackManager::composes(id) ? L"" : L" To write English on it, click here and choose Always English.");
    icon(NIM_MODIFY,say);
}

void chooseLanguage(int i) {
    wchar_t code[16]{};
    EnterCriticalSection(&learning);
    const char* lang=i>=0 && static_cast<unsigned>(i)<basePacks.count ? basePacks.slots[i].pack.view.lang : "";
    basePacks.choose(lang);
    if (basePacks.activate(keyboard)) useLanguage(basePacks.activeIndex);
    else { session.reset(); packs.setLanguage("en"); session.overlay=packs.resolveForApp(activeExe); }
    for (unsigned n=0;lang[n] && n<15;++n) code[n]=static_cast<wchar_t>(lang[n]);
    LeaveCriticalSection(&learning);
    quiet::setup::text(quiet::setup::appKey,L"Language",code);
    icon(NIM_MODIFY);
}

int addLanguage(HWND owner) {
    wchar_t path[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize=sizeof ofn;
    ofn.hwndOwner=owner;
    ofn.lpstrFilter=L"QuietType language (*.qtpk)\0*.qtpk\0";
    ofn.lpstrFile=path;
    ofn.nMaxFile=MAX_PATH;
    ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn)) return -1;

    quiet::MappedBasePack prepared{};
    wchar_t err[160]{};
    if (!basePacks.prepareInstall(path,prepared,err)) {
        MessageBoxW(owner,err,L"QuietType",MB_OK|MB_ICONWARNING);
        return -1;
    }
    auto* newHabits=static_cast<quiet::Habits*>(calloc(1,sizeof(quiet::Habits)));
    auto* newFixes=static_cast<quiet::Fixes*>(calloc(1,sizeof(quiet::Fixes)));
    if (!newHabits || !newFixes) {
        free(newHabits); free(newFixes); prepared.close();
        MessageBoxW(owner,L"Not enough memory to load that language.",L"QuietType",MB_OK|MB_ICONERROR);
        return -1;
    }
    quiet::HabitsStore hs;
    if (hs.local(prepared.pack.view.lang)) hs.load(*newHabits);
    quiet::FixesStore fs;
    if (fs.local(prepared.pack.view.lang)) fs.load(*newFixes);

    EnterCriticalSection(&learning);
    const int idx=basePacks.attach(prepared);
    if (idx>=0) {
        learnt[idx]=newHabits;
        fixes[idx]=newFixes;
        if (basePacks.activate(keyboard)) useLanguage(basePacks.activeIndex);
    }
    LeaveCriticalSection(&learning);
    if (idx<0) {
        free(newHabits); free(newFixes); prepared.close();
        MessageBoxW(owner,L"That language could not be added.",L"QuietType",MB_OK|MB_ICONWARNING);
        return -1;
    }
    icon(NIM_MODIFY);
    return idx;
}

// Where people put language files. Made here, so there is something to open.
void openLanguages() {
    wchar_t dir[MAX_PATH]{};
    if (!quiet::BasePackManager::userDir(dir)) return;
    SHCreateDirectoryExW(nullptr,dir,nullptr);
    ShellExecuteW(nullptr,L"explore",dir,nullptr,nullptr,SW_SHOWNORMAL);
}

// "Visual Studio Code" rather than "Code.exe", when the program says so.
void appTitle(const wchar_t* path,wchar_t (&title)[64]) {
    wcsncpy(title,fileName(path),63);
    if (wchar_t* dot=wcsrchr(title,L'.')) *dot=0;
    static BYTE info[8192];
    struct { WORD language,page; }* language{};
    wchar_t* text{};
    UINT n{};
    if (!GetFileVersionInfoW(path,0,sizeof info,info) ||
        !VerQueryValueW(info,L"\\VarFileInfo\\Translation",reinterpret_cast<void**>(&language),&n) || n<4) return;
    wchar_t key[64]{};
    swprintf(key,64,L"\\StringFileInfo\\%04x%04x\\FileDescription",language->language,language->page);
    if (VerQueryValueW(info,key,reinterpret_cast<void**>(&text),&n) && n>1 && *text) wcsncpy(title,text,63);
}

// The app typed in last, since clicking the tray moves focus away from it.
bool lastApp(wchar_t (&path)[MAX_PATH]) { return appPath(lastForeground,path) && !neverApp(fileName(path)); }

void toggleApp() {
    wchar_t path[MAX_PATH]{};
    if (!lastApp(path)) return;
    const bool on=!appOn(fileName(path));
    if (!quiet::setup::number(appsKey,fileName(path),on)) return;
    InterlockedIncrement(&field); // judge the app again before the next fix
    icon(NIM_MODIFY);
}

void menu() {
    quiet::ui::TrayFlyoutHost h{};
    h.mainWindow=window;
    h.lock=&learning;
    h.packs=&packs;
    h.paused=paused!=0;
    idle(h.idle);
    h.corrected=corrected;
    h.reverted=reverted;
    h.shortcutName=shortcutName;
    wchar_t path[MAX_PATH]{};
    h.hasLastApp=lastApp(path);
    if (h.hasLastApp) {
        wcsncpy(h.lastAppExe,fileName(path),63);
        appTitle(path,h.lastAppTitle);
        h.lastAppOn=appOn(h.lastAppExe);
    }
    h.cmdPause=cmdPause;
    h.cmdSettings=cmdSettings;
    h.cmdApp=cmdApp;
    h.cmdExit=cmdExit;
    h.cmdModeAuto=cmdModeAuto;
    h.cmdModeBase=cmdModeBase;
    h.cmdModePackBase=cmdModePackBase;
    h.cmdAppPackAuto=cmdAppPackAuto;
    h.cmdAppPackBaseOnly=cmdAppPackBaseOnly;
    h.cmdAppPackBase=cmdAppPackBase;
    quiet::ui::showTrayFlyout(h);
}

// One window for both shortcuts. lParam 1 is "Fix last word", which may also be left empty.
INT_PTR CALLBACK shortcutBox(HWND d,UINT msg,WPARAM w,LPARAM l) {
    static bool fix=false;
    if (msg==WM_INITDIALOG) {
        fix=l==1;
        if (fix) {
            SetWindowTextW(d,L"Fix last word");
            SetDlgItemTextW(d,21,L"Press F2\x2013""F12, Ctrl+Shift+key, Alt+Shift+key, or Use default.");
        }
        UnregisterHotKey(window,1); // so pressing the current keys fills the box
        SendDlgItemMessageW(d,20,HKM_SETRULES,fix ? (HKCOMB_S|HKCOMB_C|HKCOMB_A) : (HKCOMB_NONE|HKCOMB_S|HKCOMB_C|HKCOMB_A),
            MAKELPARAM(HOTKEYF_CONTROL|HOTKEYF_SHIFT,0));
        SendDlgItemMessageW(d,20,HKM_SETHOTKEY,fix ? static_cast<WORD>(fixKeys) : shortcut,0);
        SetForegroundWindow(d);
        SetFocus(GetDlgItem(d,20));
        return FALSE;
    }
    if (msg!=WM_COMMAND) return FALSE;
    if (LOWORD(w)==23) { SendDlgItemMessageW(d,20,HKM_SETHOTKEY,0,0); return TRUE; }
    if (LOWORD(w)==IDOK) {
        const WORD chosen=static_cast<WORD>(SendDlgItemMessageW(d,20,HKM_GETHOTKEY,0,0));
        if (fix) {
            const wchar_t* wrong=!chosen || usableFix(chosen) ? nullptr : L"Use F2\x2013""F12, Ctrl+Shift+key, Alt+Shift+key, or Ctrl+Space.";
            if (chosen && shortcut && sameKeys(chosen,shortcut)) wrong=L"Those keys already turn QuietType on and off.";
            if (wrong) { MessageBoxW(d,wrong,L"QuietType",MB_OK|MB_ICONINFORMATION); return TRUE; }
            setFixKeys(chosen);
            quiet::setup::number(quiet::setup::appKey,L"FixShortcut",chosen);
            bindShortcut(shortcut);
            EndDialog(d,IDOK);
        } else if (chosen && fixKeys && sameKeys(chosen,static_cast<WORD>(fixKeys))) {
            MessageBoxW(d,L"Those keys are already used for Fix last word.",L"QuietType",MB_OK|MB_ICONINFORMATION);
        } else if (bindShortcut(chosen)) {
            quiet::setup::number(quiet::setup::appKey,L"Shortcut",chosen);
            EndDialog(d,IDOK);
        } else MessageBoxW(d,usable(chosen) ? L"Another program already uses that shortcut. Try a different one." :
            L"Use at least two of Ctrl, Alt and Shift, plus one more key.",L"QuietType",MB_OK|MB_ICONINFORMATION);
        return TRUE;
    }
    // The Windows box cannot capture Space itself, so offer the default as a button.
    if (LOWORD(w)==22) { SendDlgItemMessageW(d,20,HKM_SETHOTKEY,fix ? defaultFixShortcut : defaultShortcut,0); return TRUE; }
    if (LOWORD(w)==IDCANCEL) { bindShortcut(shortcut); EndDialog(d,IDCANCEL); return TRUE; }
    return FALSE;
}

void openShortcutBox(LPARAM which) {
    static bool open=false;
    if (open) return;
    open=true;
    if (DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(3),nullptr,shortcutBox,which)==IDOK) {
        icon(NIM_MODIFY);
    }
    open=false;
}

void changeShortcut() { openShortcutBox(0); }
void changeFixKeys() { openShortcutBox(1); }

void saveLearned() {
    static quiet::Habits copy;
    for (unsigned i=0;i<basePacks.count;++i) {
        if (!learnt[i]) continue;
        EnterCriticalSection(&learning);
        copy=*learnt[i];
        LeaveCriticalSection(&learning);
        quiet::HabitsStore store;
        if (!store.local(basePacks.slots[i].pack.view.lang)) continue;
        bool any=!i || copy.wordCount; // no file for a language nobody has typed in
        for (const auto c : copy.counts) any=any || c;
        // A failed save is retried after the next thing learned.
        if (any || GetFileAttributesW(store.file)!=INVALID_FILE_ATTRIBUTES) store.save(copy);
    }
    SecureZeroMemory(&copy,sizeof copy);
}

void forgetLearned(HWND owner) {
    EnterCriticalSection(&learning);
    for (auto* h : learnt) if (h) SecureZeroMemory(h,sizeof *h);
    session.forgetAside();
    LeaveCriticalSection(&learning);
    KillTimer(window,saveTimer);
    if (!quiet::HabitsStore::eraseAll()) MessageBoxW(owner,L"The saved file could not be deleted.",L"QuietType",MB_OK|MB_ICONWARNING);
}

bool saveFixesReturn(HWND d,unsigned language) {
    // Only this thread changes the list, so it can be read here without the lock.
    quiet::FixesStore store;
    if (!store.local(basePacks.slots[language].pack.view.lang) || !store.save(*fixes[language])) {
        MessageBoxW(d,L"This works now, but could not be saved for next time.",L"QuietType",MB_OK|MB_ICONWARNING);
        return false;
    }
    return true;
}

void scheduleSaveLearnedCb() { SetTimer(window,saveTimer,500,nullptr); }
void totalLine(wchar_t (&out)[128]) { totals.line(corrected,reverted,out); }
void updateTrayIconCb(const wchar_t* say) { icon(NIM_MODIFY,say); }
void forgetAllCb(HWND owner) { SendMessageW(window,WM_COMMAND,cmdForgetAll,reinterpret_cast<LPARAM>(owner)); }

void openSettingsWindow(int initialTab=0) {
    wchar_t path[MAX_PATH]{},title[64]{},exeBuf[64]{};
    if (lastApp(path)) {
        wcsncpy(exeBuf,fileName(path),63);
        appTitle(path,title);
    }
    quiet::ui::SettingsHost host{};
    host.mainWindow=window;
    host.lock=&learning;
    host.session=&session;
    host.learnt=learnt;
    host.languageCount=[]() { return basePacks.count; };
    host.fixes=fixes;
    host.languageCode=[](unsigned i) -> const char* { return basePacks.slots[i].pack.view.lang; };
    host.keyboardLanguage=[](WORD id) { return basePacks.which(id); };
    host.typedLanguage=[]() -> unsigned {
        const int i=basePacks.which(keyboard);
        return i>=0 ? static_cast<unsigned>(i) : session.language;
    };
    host.idle=idle;
    host.keyboardIs=[](WORD id) {
        EnterCriticalSection(&learning);
        keyboard=id;
        if (basePacks.activate(keyboard)) useLanguage(basePacks.activeIndex);
        LeaveCriticalSection(&learning);
        icon(NIM_MODIFY);
    };
    host.chosenLanguage=[]() { return basePacks.always; };
    host.chooseLanguage=chooseLanguage;
    host.addLanguage=addLanguage;
    host.openLanguages=openLanguages;
    host.packs=&packs;
    host.paused=&paused;
    host.care=&care;
    host.slangOpt=&slangOpt;
    host.confusablesOpt=&confusablesOpt;
    host.phoneticOpt=&phoneticOpt;
    host.capitalsOpt=&capitalsOpt;
    host.learnOpt=&learnOpt;
    host.suggestOpt=&suggestOpt;
    host.corrected=&corrected;
    host.reverted=&reverted;
    host.totalLine=totalLine;
    host.field=&field;
    host.activeExe=activeExe;
    host.shortcutName=shortcutName;
    host.lastAppExe=exeBuf;
    host.lastAppTitle=title;
    host.appOn=appOn;
    host.neverApp=neverApp;
    host.appTitle=appTitle;
    host.saveFixes=saveFixesReturn;
    host.scheduleSaveLearned=scheduleSaveLearnedCb;
    host.updateTrayIcon=updateTrayIconCb;
    host.changeShortcut=changeShortcut;
    host.fixName=fixName;
    host.changeFixKeys=changeFixKeys;
    host.forgetAll=forgetAllCb;
    quiet::ui::openSettings(host,initialTab);
}

LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    if (taskbarCreated && msg==taskbarCreated) { icon(NIM_ADD); return 0; }
    switch (msg) {
        case trayMessage:
            if (l==WM_LBUTTONUP) SendMessageW(h,WM_COMMAND,cmdPause,0);
            else if (l==WM_RBUTTONUP) menu();
            else if (wchar_t why[160]{};l==NIN_BALLOONUSERCLICK && idle(why)) openSettingsWindow(5);
            return 0;
        case shownMessage: // started a second time
            icon(NIM_MODIFY,L"It is already running. Look for its icon by the clock.");
            return 0;
        case WM_HOTKEY: w=cmdPause; [[fallthrough]];
        case WM_COMMAND:
            if (LOWORD(w)==cmdPause) { InterlockedXor(&paused,1); icon(NIM_MODIFY); }
            else if (LOWORD(w)>=cmdStrict && LOWORD(w)<=cmdEager) {
                InterlockedExchange(&care,LOWORD(w)-cmdStrict);
                quiet::setup::number(quiet::setup::appKey,L"Care",static_cast<DWORD>(care));
            }
            else if (LOWORD(w)==cmdSettings) openSettingsWindow(0);
            else if (LOWORD(w)==cmdShortcut) changeShortcut();
            else if (LOWORD(w)==cmdApp) toggleApp();
            else if (LOWORD(w)==cmdLearned) openSettingsWindow(4);
            else if (LOWORD(w)==cmdFixes) openSettingsWindow(3);
            else if (LOWORD(w)==cmdOpenPacks) {
                if (packs.dir[0]) ShellExecuteW(nullptr,L"explore",packs.dir,nullptr,nullptr,SW_SHOWNORMAL);
            }
            else if (LOWORD(w)==cmdReloadPacks) {
                wchar_t report[1600]{};
                EnterCriticalSection(&learning);
                packs.reload();
                session.overlay=packs.resolveForApp(activeExe);
                packs.formatAuditReport(report);
                const bool warn=packs.hasWarningsOrErrors();
                LeaveCriticalSection(&learning);
                MessageBoxW(h,report,L"QuietType Packs",MB_OK|(warn ? MB_ICONWARNING : MB_ICONINFORMATION));
            }
            else if (LOWORD(w)==cmdModeAuto || LOWORD(w)==cmdModeBase ||
                (LOWORD(w)>=cmdModePackBase && LOWORD(w)<cmdModePackBase+quiet::PackManager::maxPacks)) {
                EnterCriticalSection(&learning);
                if (LOWORD(w)==cmdModeAuto) packs.manualMode=quiet::PackManager::modeAuto;
                else if (LOWORD(w)==cmdModeBase) packs.manualMode=quiet::PackManager::modeBaseOnly;
                else {
                    const unsigned idx=LOWORD(w)-cmdModePackBase;
                    if (idx<packs.count) packs.manualMode=static_cast<int>(idx);
                }
                session.overlay=packs.resolveForApp(activeExe);
                LeaveCriticalSection(&learning);
                icon(NIM_MODIFY);
            }
            else if (LOWORD(w)==cmdDefBase ||
                (LOWORD(w)>=cmdDefPackBase && LOWORD(w)<cmdDefPackBase+quiet::PackManager::maxPacks)) {
                EnterCriticalSection(&learning);
                if (LOWORD(w)==cmdDefBase) packs.setDefaultPack(-1);
                else {
                    const unsigned idx=LOWORD(w)-cmdDefPackBase;
                    if (idx<packs.count) packs.setDefaultPack(static_cast<int>(idx));
                }
                session.overlay=packs.resolveForApp(activeExe);
                LeaveCriticalSection(&learning);
                icon(NIM_MODIFY);
            }
            else if (LOWORD(w)==cmdAppPackAuto || LOWORD(w)==cmdAppPackBaseOnly ||
                (LOWORD(w)>=cmdAppPackBase && LOWORD(w)<cmdAppPackBase+quiet::PackManager::maxPacks)) {
                wchar_t path[MAX_PATH]{};
                if (lastApp(path)) {
                    EnterCriticalSection(&learning);
                    if (LOWORD(w)==cmdAppPackAuto) packs.setAppPack(fileName(path),quiet::PackManager::modeAuto);
                    else if (LOWORD(w)==cmdAppPackBaseOnly) packs.setAppPack(fileName(path),quiet::PackManager::modeBaseOnly);
                    else {
                        const unsigned idx=LOWORD(w)-cmdAppPackBase;
                        if (idx<packs.count) packs.setAppPack(fileName(path),static_cast<int>(idx));
                    }
                    session.overlay=packs.resolveForApp(activeExe);
                    LeaveCriticalSection(&learning);
                    icon(NIM_MODIFY);
                }
            }
            else if (LOWORD(w)==cmdStartup) {
                wchar_t self[MAX_PATH]{};
                if (GetModuleFileNameW(nullptr,self,MAX_PATH)<MAX_PATH) quiet::setup::startWithWindows(!quiet::setup::startsWithWindows(),self);
            }
            else if (LOWORD(w)==cmdExit) DestroyWindow(h);
            else if (LOWORD(w)==cmdForgetAll) {
                if (MessageBoxW(l ? reinterpret_cast<HWND>(l) : h,L"Forget the words you undid and your typing habits? This also deletes the saved file.",
                    L"QuietType",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES) forgetLearned(h);
            }
            return 0;
        case keyboardMessage: keyboardChanged(); return 0;
        case learnedMessage: SetTimer(h,saveTimer,3000,nullptr); return 0; // gather, then write once
        case WM_TIMER:
            if (w==totalTimer) { totals.save(corrected,reverted); return 0; }
            KillTimer(h,saveTimer); saveLearned(); return 0;
        case WM_ENDSESSION: if (w) { totals.save(corrected,reverted); saveLearned(); } return 0;
        case WM_DESTROY: totals.save(corrected,reverted); if (KillTimer(h,saveTimer)) saveLearned(); icon(NIM_DELETE); PostQuitMessage(0); return 0;
        default: return DefWindowProcW(h,msg,w,l);
    }
}
}
