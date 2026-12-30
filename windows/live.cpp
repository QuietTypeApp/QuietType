// QuietType live. Follows the word being typed in any ordinary app, and rewrites it
// when a word boundary is reached. See README for storage and retention.
//   worker thread  ->  asks Windows whether the focused field may be edited
//
// live_state.h  what the parts share      live_keys.h  keyboard hook
// live_field.h  worker thread            live_tray.h  icon, menu, saving
#ifndef UNICODE
#define UNICODE
#endif
#include "live_tray.h"

namespace {
// Asked once per Windows account, here or in Setup. Nothing starts without a yes.
[[maybe_unused]] bool consent() {
    if (quiet::setup::number(L"KeyboardConsent",0)==1) return true;
    if (MessageBoxW(nullptr,quiet::setup::consentText,
        L"QuietType",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES) return false;
    quiet::setup::number(quiet::setup::appKey,L"KeyboardConsent",1);
    return true;
}

bool eraseLearned() {
    quiet::migrateLegacyData();
    const bool a=quiet::HabitsStore::eraseAll(),b=quiet::FixesStore::eraseAll();
    return quiet::eraseUserFolders() && a && b;
}
}

// Windows reads this before the program starts: its libraries come from System32 only, never from the folder
// the program sits in. A planted version.dll beside a downloaded copy would otherwise run.
extern "C" __attribute__((used)) const IMAGE_LOAD_CONFIG_DIRECTORY64 _load_config_used=[]{
    IMAGE_LOAD_CONFIG_DIRECTORY64 c{};
    c.Size=sizeof c;
    c.DependentLoadFlags=LOAD_LIBRARY_SEARCH_SYSTEM32;
    return c;
}();

int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR args,int) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32); // the same for what is loaded later
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    const bool silent=strstr(args,"--silent")!=nullptr;
    if (strstr(args,"--uninstall")) return quiet::setup::uninstall(silent,eraseLearned);
    wchar_t file[MAX_PATH]{};
    GetModuleFileNameW(nullptr,file,MAX_PATH-1);
    const wchar_t* name=wcsrchr(file,L'\\');
    if (strstr(args,"--install") || (name && wcsstr(name,L"Setup"))) return quiet::setup::install(silent);
#ifdef QT_GUEST
    // Test build: also follows scripted keys, so it runs in Windows Sandbox only.
    wchar_t account[64]{};
    if (!GetEnvironmentVariableW(L"USERNAME",account,64) || _wcsicmp(account,L"WDAGUtilityAccount")) return 2;
    guest=true;
#else
    if (!consent()) return 0;
#endif
    const HANDLE single=CreateMutexW(nullptr,TRUE,L"Local\\QuietTypeLive");
    if (!single || GetLastError()==ERROR_ALREADY_EXISTS) {
        PostMessageW(FindWindowW(quiet::setup::windowClass,nullptr),shownMessage,0,0);
        return 0;
    }
    care=static_cast<LONG>(quiet::setup::number(L"Care",1)%3);
    slangOpt=quiet::setup::number(L"Slang",1)!=0 ? 1 : 0;
    confusablesOpt=quiet::setup::number(L"Confusables",1)!=0 ? 1 : 0;
    phoneticOpt=quiet::setup::number(L"Phonetic",1)!=0 ? 1 : 0;
    capitalsOpt=quiet::setup::number(L"Capitals",1)!=0 ? 1 : 0;
    session.policy.capitals=capitalsOpt!=0;
    learnOpt=quiet::setup::number(L"Learn",1)!=0 ? 1 : 0;
    session.learn=learnOpt!=0;
    suggestOpt=quiet::setup::number(L"Suggest",0)!=0 ? 1 : 0;
    session.suggest=suggestOpt!=0;
    session.policy.slang=slangOpt!=0;
    session.policy.confusables=confusablesOpt!=0;
    session.policy.phonetic=phoneticOpt!=0;
    quiet::migrateLegacyData();
    if (!basePacks.init()) {
        quiet::setup::message(L"This copy of QuietType is damaged. Install it again.",MB_ICONERROR);
        return 1;
    }
    InitializeCriticalSection(&learning);
    {
        wchar_t wide[16]{};
        char code[16]{};
        DWORD size=sizeof wide;
        if (!RegGetValueW(HKEY_CURRENT_USER,quiet::setup::appKey,L"Language",RRF_RT_REG_SZ,nullptr,wide,&size))
            WideCharToMultiByte(CP_UTF8,0,wide,-1,code,16,nullptr,nullptr);
        basePacks.choose(code);
    }
    for (unsigned i=0;i<basePacks.count;++i) {
        learnt[i]=static_cast<quiet::Habits*>(calloc(1,sizeof(quiet::Habits)));
        fixes[i]=static_cast<quiet::Fixes*>(calloc(1,sizeof(quiet::Fixes)));
        if (!learnt[i] || !fixes[i]) return 1;
        quiet::HabitsStore store;
        if (store.local(basePacks.slots[i].pack.view.lang)) store.load(*learnt[i]);
        quiet::FixesStore own;
        if (own.local(basePacks.slots[i].pack.view.lang)) own.load(*fixes[i]);
    }
    packs.reload();
    useLanguage(0);
    syncAppOverlay(GetForegroundWindow());
    ask=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    checked=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    prove=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    proved=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if (!ask || !checked || !prove || !proved || !wake) return 1;
    WNDCLASSW wc{};
    wc.lpfnWndProc=proc;
    wc.hInstance=instance;
    wc.lpszClassName=quiet::setup::windowClass;
    if (!RegisterClassW(&wc)) return 1;
    window=CreateWindowW(wc.lpszClassName,L"QuietType",WS_OVERLAPPED,0,0,0,0,nullptr,nullptr,instance,nullptr);
    if (!window) return 1;
    totals.load(quiet::setup::appKey);
    SetTimer(window,totalTimer,30000,nullptr); // an update may end the app without warning
    taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    const DWORD saved=quiet::setup::number(L"Shortcut",defaultShortcut);
    const bool bound=bindShortcut(saved==0 ? 0 : (saved<=0xffff && usable(static_cast<WORD>(saved)) ? static_cast<WORD>(saved) : defaultShortcut));
    const DWORD fixSaved=quiet::setup::number(L"FixShortcut",defaultFixShortcut);
    if (fixSaved<=0xffff && usableFix(static_cast<WORD>(fixSaved)) && (!shortcut || !sameKeys(static_cast<WORD>(fixSaved),shortcut))) setFixKeys(static_cast<WORD>(fixSaved));
    onIcon=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),0));
    offIcon=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(2),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),0));
    const bool welcome=strstr(args,"--welcome")!=nullptr;
    wchar_t say[200]{};
    swprintf(say,200,L"Type as usual. Ctrl+Z right after a fix undoes it. Click the icon or press %ls to turn it off.",shortcutName);
    icon(NIM_ADD,welcome ? say : nullptr);
    const WORD startId=LOWORD(reinterpret_cast<ULONG_PTR>(GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(),nullptr))));
    if (startId) keyboard=startId; // the hook has not started yet
    PostMessageW(window,keyboardMessage,0,0);
    if (!bound) icon(NIM_MODIFY,L"Another program already uses the on/off shortcut. Click this icon instead, or right-click it to change the shortcut.");
    const HANDLE a=CreateThread(nullptr,0,worker,nullptr,0,nullptr);
    const HANDLE b=CreateThread(nullptr,0,hooks,nullptr,0,&hookThread);
    if (!a || !b) return 1;
    if (welcome) PostMessageW(window,WM_COMMAND,cmdSettings,0);
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    PostThreadMessageW(hookThread,WM_QUIT,0,0);
    WaitForSingleObject(b,1000);
    basePacks.shutdown();
#ifdef QT_GUEST
    if (FILE* f=_wfopen(L"C:\\qt\\out\\live.txt",L"a")) {
        const auto& habits=*learnt[0];
        fprintf(f,"corrected=%ld reverted=%ld unproven=%ld slowestHookUs=%ld lateFocus=%ld midWordFocus=%ld bgFocus=%ld words=%u slips=%u,%u,%u,%u,%u,%u,%u interruptions:%s\n",corrected,reverted,unproven,slowest,lateFocus,midWordFocus,bgFocus,habits.wordCount,
            habits.counts[0],habits.counts[1],habits.counts[2],habits.counts[3],habits.counts[4],habits.counts[5],habits.counts[6],interruptions);
        fclose(f);
    }
#endif
    return 0;
}
