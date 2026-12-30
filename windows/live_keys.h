#pragma once
// Hook thread: follows the keys and types the corrections. Must stay fast.
#include "live_field.h"

namespace {
void moved() { // the caret or the field may be somewhere else now
    session.reset();
    InterlockedIncrement(&field);
}

volatile LONG fixKeys{};         // the "fix last word" shortcut, 0 when not set
DWORD fixHeld{};                // that key while it stays down, so holding it does not race through guesses

bool down(int vk) { return (GetAsyncKeyState(vk)&0x8000)!=0; }

void press(INPUT* in,UINT& n,WORD vk,wchar_t unicode,bool up) {
    INPUT& i=in[n++];
    i.type=INPUT_KEYBOARD;
    i.ki.dwExtraInfo=ours;
    if (unicode) {
        i.ki.wScan=unicode;
        i.ki.dwFlags=KEYEVENTF_UNICODE;
    } else {
        i.ki.wVk=vk;
        i.ki.wScan=static_cast<WORD>(MapVirtualKeyW(vk,MAPVK_VK_TO_VSC));
        if (vk==VK_RCONTROL) i.ki.dwFlags=KEYEVENTF_EXTENDEDKEY;
    }
    if (up) i.ki.dwFlags|=KEYEVENTF_KEYUP;
}

// One call, so no other keystroke can land in the middle.
bool perform(const quiet::Action& a,bool byShortcut=false) {
    // Two events per character, plus letting go of Ctrl/Alt/Shift, pressing them again, and Enter.
    // Undoing a long phrase deletes and rewrites up to 80 characters each.
    constexpr size_t most=2*(80+80)+20;
    if (2*(a.back+a.length)+20>most) return false;
    INPUT in[most]{};
    UINT n=0;
    const bool left=down(VK_LCONTROL),right=down(VK_RCONTROL);
    const bool lalt=down(VK_LMENU),ralt=down(VK_RMENU);
    const bool lshift=down(VK_LSHIFT),rshift=down(VK_RSHIFT),shift=lshift || rshift;
    const bool hasEnter=a.length && a.text[a.length-1]==u'\n';
    // An unassigned key, so letting go of Ctrl+Shift or Alt does not switch language or open a menu bar.
    if (byShortcut) { press(in,n,0xe8,0,false); press(in,n,0xe8,0,true); }
    if (left) press(in,n,VK_LCONTROL,0,true);
    if (right) press(in,n,VK_RCONTROL,0,true);
    if (byShortcut && lalt) press(in,n,VK_LMENU,0,true);
    if (byShortcut && ralt) press(in,n,VK_RMENU,0,true);
    // For Shift+Enter, release Shift during backspace/text and restore it before Enter so chat apps still get Shift+Enter.
    const bool lift=hasEnter || byShortcut;
    if (lift && lshift) press(in,n,VK_LSHIFT,0,true);
    if (lift && rshift) press(in,n,VK_RSHIFT,0,true);
    for (unsigned i=0;i<a.back;++i) { press(in,n,VK_BACK,0,false); press(in,n,VK_BACK,0,true); }
    for (size_t i=0;i<a.length;++i) {
        if (a.text[i]==u'\n') {
            if (lshift) press(in,n,VK_LSHIFT,0,false);
            if (rshift) press(in,n,VK_RSHIFT,0,false);
            press(in,n,VK_RETURN,0,false);
            press(in,n,VK_RETURN,0,true);
            continue;
        }
        const bool key=a.text[i]==u' ' && (!shift || byShortcut);
        press(in,n,key ? VK_SPACE : 0,key ? 0 : static_cast<wchar_t>(a.text[i]),false);
        press(in,n,key ? VK_SPACE : 0,key ? 0 : static_cast<wchar_t>(a.text[i]),true);
    }
    if (byShortcut && lshift) press(in,n,VK_LSHIFT,0,false);
    if (byShortcut && rshift) press(in,n,VK_RSHIFT,0,false);
    if (byShortcut && lalt) press(in,n,VK_LMENU,0,false);
    if (byShortcut && ralt) press(in,n,VK_RMENU,0,false);
    if (left) press(in,n,VK_LCONTROL,0,false);
    if (right) press(in,n,VK_RCONTROL,0,false);
    const bool sent=SendInput(n,in,sizeof *in)==n;
    SecureZeroMemory(in,sizeof in);
    return sent;
}

bool fieldOpen() { return quiet::fieldOpen(field,approved,refused); }

bool allowed() {
    if (refused==field) return false;
    if (approved==field) return true;
    // First word in this field, typed faster than Windows answered.
    // The event may still be set from an earlier field, so judge by the field number.
    const ULONGLONG end=GetTickCount64()+80;
    while (approved!=field && refused!=field) {
        const ULONGLONG now=GetTickCount64();
        if (now>=end || WaitForSingleObject(checked,static_cast<DWORD>(end-now))==WAIT_TIMEOUT) break;
    }
    return fieldOpen();
}

bool confirmWord(char16_t delimiter=u' ') {
    char16_t text[80]{};
    const size_t length=session.proofSpan(text,delimiter);
    if (!length) return false;
    claims.ask(text,length,session.wantsCapitalProof(),proved);
    SecureZeroMemory(text,sizeof text);
    SetEvent(prove);
    WaitForSingleObject(proved,160);
    const quiet::Answer a=claims.finish(); // all "no" when the time ran out
    session.answered=a.answered;
    if (a.yes) { session.confirmedStart=a.first; session.confirmedStop=a.stop; }
    else InterlockedIncrement(&unproven);
    return a.yes;
}

// Updates session.overlay on Alt-Tab or pack change (one pointer swap, 0 allocations/I/O).
void syncAppOverlay(HWND top) {
    wchar_t path[MAX_PATH]{};
    if (top && appPath(top,path)) wcsncpy(activeExe,fileName(path),63);
    else activeExe[0]=0;
    activeExe[63]=0;
    session.overlay=packs.resolveForApp(activeExe);
}

// What belongs to one language: learned words, own corrections and packs. The caller holds the lock.
void useLanguage(int i) {
    session.habits=learnt[i];
    session.fixes=fixes[i];
    session.language=static_cast<uint8_t>(i);
    packs.setLanguage(basePacks.slots[i].pack.view.lang);
    session.overlay=packs.resolveForApp(activeExe);
}

// Reads physical 2D letter coordinates from Windows for the active keyboard layout (0 ns when unchanged).
void syncLayout(HKL layout) {
    if (layout==lastLayout) return;
    lastLayout=layout;
    quiet::KeyLayout k{};
    for (int i=0;i<26;++i) { k.x[i]=-1; k.y[i]=-1; }
    struct Row { UINT first,count,latin; int8_t x0,y; }; // a language's own letters also sit right of P and L
    static constexpr Row rows[]={{0x10,12,10,0,0},{0x1e,11,10,1,1},{0x2c,10,7,2,2}};
    for (const auto& r : rows) {
        for (UINT i=0;i<r.count;++i) {
            const UINT vk=MapVirtualKeyExW(r.first+i,MAPVK_VSC_TO_VK,layout);
            if (!vk) continue;
            const UINT ch=MapVirtualKeyExW(vk,MAPVK_VK_TO_CHAR,layout)&0xffff;
            wchar_t lower=static_cast<wchar_t>(ch);
            if (lower>=L'A' && lower<=L'Z') lower=static_cast<wchar_t>(lower+32);
            const unsigned char own=static_cast<unsigned char>(quiet::letters.code(static_cast<char16_t>(ch)));
            if (own>=0x80) k.own[own-0x80]=static_cast<uint8_t>(1+r.x0+2*i+32*static_cast<unsigned>(r.y));
            if (i<r.latin && lower>=L'a' && lower<=L'z') {
                k.x[lower-L'a']=static_cast<int8_t>(r.x0+2*static_cast<int>(i));
                k.y[lower-L'a']=r.y;
            }
        }
    }
    activeLayout=k;
    session.policy.layout=&activeLayout;
}

// Returns true when the key was replaced by our own keystrokes.
bool keyDown(const KBDLLHOOKSTRUCT& k) {
    const HWND top=GetForegroundWindow();
    if (top!=lastForeground) { lastForeground=top; moved(); session.startMisses=0; syncAppOverlay(top); SetEvent(wake); }
    const DWORD vk=k.vkCode;
    switch (vk) {
        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: case VK_CAPITAL: case VK_NUMLOCK:
        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
        case VK_MENU: case VK_LMENU: case VK_RMENU: case VK_LWIN: case VK_RWIN: return false;
        default: break;
    }
    const bool ctrl=down(VK_CONTROL),alt=down(VK_MENU),shift=down(VK_SHIFT),win=down(VK_LWIN) || down(VK_RWIN);
    const WORD want=static_cast<WORD>(fixKeys);
    if (want && !win && vk==LOBYTE(want) &&
        ctrl==((HIBYTE(want)&HOTKEYF_CONTROL)!=0) &&
        alt==((HIBYTE(want)&HOTKEYF_ALT)!=0) &&
        shift==((HIBYTE(want)&HOTKEYF_SHIFT)!=0)) {
        if (fixHeld==vk) return true;
        // Without a word to work on, the keys keep their usual meaning in the app.
        if (session.fixable() && allowed()) {
            fixHeld=vk;
            auto action=session.fixLast([]{ return confirmWord(); });
            if (action.swallow) {
                if (!perform(action,true)) session.reset();
                else if (session.canUndo()) InterlockedIncrement(&corrected);
            }
            SecureZeroMemory(&action,sizeof action);
            return true;
        }
    }
    // AltGr writes letters on many keyboards (Polish, Romanian), and Windows reports it as Ctrl+Alt.
    const bool altGr=ctrl && alt && !win && quiet::letters.count && vk!=VK_BACK && vk!=VK_RETURN && vk!=VK_SPACE;
    static wchar_t accent{}; // an accent key was pressed and its letter is still to come
    const wchar_t pending=accent;
    accent=0;
    if ((ctrl || alt || win) && !altGr) {
        if (ctrl && !alt && !win && !shift && vk=='Z' && session.canUndo() && fieldOpen()) {
            const auto undo=session.undo();
            if (undo.swallow && perform(undo)) { InterlockedIncrement(&reverted); return true; }
        }
        session.reset(); // paste, select all, shortcut
        return false;
    }
    if (vk==VK_BACK) {
        if (pending) moved(); // apps differ in what this removes
        else session.backspace();
        return false;
    }

    const HKL layout=GetKeyboardLayout(GetWindowThreadProcessId(top,nullptr));
    const WORD langId=LOWORD(reinterpret_cast<ULONG_PTR>(layout));
    if (langId!=keyboard) { keyboard=langId; PostMessageW(window,keyboardMessage,0,0); }
    const int language=basePacks.activeIndex;
    if (!basePacks.activate(langId)) { session.reset(); return false; }
    if (basePacks.activeIndex!=language) {
        session.reset(); // the word before was in another language
        useLanguage(basePacks.activeIndex);
    }
    syncLayout(layout);
    if (vk==VK_RETURN) {
        session.care=static_cast<quiet::Care>(care);
        auto action=session.enter(fieldOpen(),allowed,[]{ return confirmWord(u'\n'); });
        const bool done=action.swallow && perform(action);
        if (done) InterlockedIncrement(&corrected);
        else if (action.swallow) session.reset();
        SecureZeroMemory(&action,sizeof action);
        InterlockedIncrement(&field); // Enter may submit or move to another field
        return done;
    }
    BYTE state[256]{};
    if (down(VK_SHIFT)) state[VK_SHIFT]=0x80;
    if (altGr) state[VK_CONTROL]=state[VK_MENU]=0x80;
    if (GetKeyState(VK_CAPITAL)&1) state[VK_CAPITAL]=1;
    if (GetKeyState(VK_NUMLOCK)&1) state[VK_NUMLOCK]=1;
    wchar_t c[4]{};
    // Flag 4 leaves dead-key state in the target app untouched.
    const bool plainKey=vk!=VK_PACKET && vk!=VK_TAB && vk!=VK_ESCAPE;
    int made=plainKey ? ToUnicodeEx(vk,k.scanCode,state,c,4,4,layout) : 0;
    if (made<0 && quiet::letters.count && !pending) { accent=c[0]; return false; }
    if (pending) {
        c[0]=made==1 ? quiet::accented(pending,c[0]) : L'\0';
        made=c[0] ? 1 : 0;
    }
    // Any other Ctrl+Alt combination is a shortcut.
    if (altGr && (made!=1 || !(quiet::letters.code(static_cast<char16_t>(c[0]))&0x80))) { session.reset(); return false; }
    if (made!=1 || c[0]<L' ') {
        moved(); // arrows, Home, Tab, Delete, function keys
        return false;
    }
    // A password box, or an app that is off: keep none of what is typed. Clicks, Tab and Enter have the field judged again.
    if (refused==field) { c[0]=0; session.reset(); return false; }
    if (c[0]!=L' ') {
        const char16_t* text{};
        if (!session.current(text)) {
            wordTime=k.time;
            if (approved!=field && refused!=field) SetEvent(ask);
        }
        session.type(static_cast<char16_t>(c[0]),true);
        c[0]=0;
        return false;
    }
    session.care=static_cast<quiet::Care>(care);
    auto action=session.space(fieldOpen(),allowed,[]{ return confirmWord(u' '); });
    const bool done=action.swallow && perform(action);
    if (done) InterlockedIncrement(&corrected);
    else if (action.swallow) session.reset();
    SecureZeroMemory(&action,sizeof action);
    return done;
}

LRESULT CALLBACK onKey(int code,WPARAM w,LPARAM l) {
    if (code==HC_ACTION) {
        const auto& k=*reinterpret_cast<const KBDLLHOOKSTRUCT*>(l);
        if (k.dwExtraInfo!=ours) {
            if ((w==WM_KEYUP || w==WM_SYSKEYUP) && k.vkCode==fixHeld) fixHeld=0;
            if ((k.flags&LLKHF_INJECTED) && !guest) session.reset(); // another program is typing
            else if (paused) session.reset();
            else if (w==WM_KEYDOWN || w==WM_SYSKEYDOWN) {
                LARGE_INTEGER hz{},a{},b{};
                QueryPerformanceCounter(&a);
                EnterCriticalSection(&learning);
                const unsigned sugBefore=session.suggestions.readyCount();
                const bool swallow=keyDown(k);
                const bool learned=session.changed();
                const bool sugChanged=session.suggestions.readyCount()!=sugBefore;
                LeaveCriticalSection(&learning);
                if (learned) PostMessageW(window,learnedMessage,0,0);
                if (learned || sugChanged) quiet::ui::notifySettingsChanged();
                QueryPerformanceCounter(&b);
                QueryPerformanceFrequency(&hz);
                const LONG us=static_cast<LONG>((b.QuadPart-a.QuadPart)*1000000/hz.QuadPart);
                if (us>slowest) slowest=us;
                if (swallow) return 1;
            }
        }
    }
    return CallNextHookEx(nullptr,code,w,l);
}

LRESULT CALLBACK onMouse(int code,WPARAM w,LPARAM l) {
    if (code==HC_ACTION && (w==WM_LBUTTONDOWN || w==WM_RBUTTONDOWN || w==WM_MBUTTONDOWN)) moved();
    if (code==HC_ACTION && w==WM_LBUTTONUP) SetEvent(wake);
    return CallNextHookEx(nullptr,code,w,l);
}

void CALLBACK onFocus(HWINEVENTHOOK,DWORD,HWND h,LONG object,LONG child,DWORD,DWORD when) {
    const HWND top=GetForegroundWindow();
    if (top && (!h || GetAncestor(h,GA_ROOT)!=top)) { InterlockedIncrement(&bgFocus); return; }
    if (h==focusWindow && object==focusObject && child==focusChild) return;
    focusWindow=h;
    focusObject=object;
    focusChild=child;
    const char16_t* text{};
    const bool typing=session.current(text)!=0;
    if (typing && static_cast<LONG>(wordTime-when)>0) {
        // Delivered late: focus moved before this word began, so the word is intact.
        // The field still has to be judged again before anything is changed.
        InterlockedIncrement(&lateFocus);
        InterlockedIncrement(&field);
        SetEvent(ask);
        return;
    }
    if (typing) InterlockedIncrement(&midWordFocus);
#ifdef QT_GUEST
    if (typing && strlen(interruptions)<450) {
        char cls[64]{};
        GetClassNameA(h,cls,64);
        const HWND top=GetForegroundWindow();
        snprintf(interruptions+strlen(interruptions),140," [%s object=%ld child=%ld sameTop=%d after=%ldms]",cls,object,child,
            GetAncestor(h,GA_ROOT)==top,static_cast<long>(when-wordTime));
    }
#endif
    if (typing && top && top==lastForeground) {
        session.unsure();
        InterlockedIncrement(&field);
        SetEvent(ask);
    } else moved();
}

DWORD WINAPI hooks(void*) {
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_TIME_CRITICAL);
    const HMODULE self=GetModuleHandleW(nullptr);
    const HHOOK keys=SetWindowsHookExW(WH_KEYBOARD_LL,onKey,self,0);
    const HHOOK mouse=SetWindowsHookExW(WH_MOUSE_LL,onMouse,self,0);
    const HWINEVENTHOOK focus=SetWinEventHook(EVENT_OBJECT_FOCUS,EVENT_OBJECT_FOCUS,nullptr,onFocus,0,0,
        WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    if (!keys || !mouse || !focus) { PostMessageW(window,WM_CLOSE,0,0); return 1; }
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        if (msg.message==refusedMessage && !msg.hwnd) {
            EnterCriticalSection(&learning);
            if (refused==field) session.reset(); // the user may have moved on since
            LeaveCriticalSection(&learning);
        } else DispatchMessageW(&msg);
    }
    UnhookWinEvent(focus);
    UnhookWindowsHookEx(mouse);
    UnhookWindowsHookEx(keys);
    return 0;
}
}
