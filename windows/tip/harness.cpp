// In-sandbox qualification harness. Synthetic text only. Types with real virtual-key SendInput
// events (so TSF key sinks see VK_SPACE), then reads results from the test page title or the
// Notepad edit control. The text service itself never sees this harness.
// Usage: harness <off|on> <outFile> <pageFile> [name=exePath ...]
#include <windows.h>
#include "boundary.h"
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "range_test.h"

namespace {
FILE* out{};
bool quick{}; // QT_QUICK=1: two fields per browser and the first four scenarios
const char* mode{};
int failures{};

void key(WORD vk, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    in.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
    SendInput(1, &in, sizeof in);
}
void tap(WORD vk, DWORD gap) { key(vk, false); key(vk, true); Sleep(gap); }
void chord(WORD mod, WORD vk) { key(mod, false); Sleep(20); key(vk, false); key(vk, true); Sleep(20); key(mod, true); Sleep(150); }

void type(const char* s, DWORD gap = 40) {
    for (; *s; ++s) {
        const char ch = *s;
        WORD vk{};
        bool shift = false;
        if (ch >= 'a' && ch <= 'z') vk = static_cast<WORD>(ch - 32);
        else if (ch >= 'A' && ch <= 'Z') { vk = static_cast<WORD>(ch); shift = true; }
        else if (ch == ' ') vk = VK_SPACE;
        else if (ch == '\n') vk = VK_RETURN;
        else if (ch == '.') vk = VK_OEM_PERIOD;
        else if (ch == ',') vk = VK_OEM_COMMA;
        else if (ch == '-') vk = VK_OEM_MINUS;
        else if (ch == '_') { vk = VK_OEM_MINUS; shift = true; }
        else if (ch == '@') { vk = '2'; shift = true; }
        else { fprintf(out, "FAIL\t%s\t-\t-\tharness\tcannot type %c\n", mode, ch); ++failures; continue; }
        if (shift) key(VK_SHIFT, false);
        tap(vk, shift ? 0 : gap);
        if (shift) { key(VK_SHIFT, true); Sleep(gap); }
    }
}

void clipboard(const wchar_t* text) {
    bool opened = false;
    for (int i = 0; i < 10 && !opened; ++i) {
        opened = OpenClipboard(nullptr) != FALSE;
        if (!opened) Sleep(20);
    }
    if (!opened) return;
    EmptyClipboard();
    const size_t bytes = (wcslen(text) + 1) * sizeof(wchar_t);
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        memcpy(GlobalLock(mem), text, bytes);
        GlobalUnlock(mem);
        SetClipboardData(CF_UNICODETEXT, mem);
    }
    CloseClipboard();
}

void foreground(HWND window) {
    const HWND current = GetForegroundWindow();
    const DWORD self = GetCurrentThreadId(), other = current ? GetWindowThreadProcessId(current, nullptr) : 0;
    if (other && other != self) AttachThreadInput(self, other, TRUE);
    // No Alt tap: a lone Alt focuses the browser menu button or Notepad's menu bar and swallows typing.
    ShowWindow(window, SW_RESTORE);
    BringWindowToTop(window);
    SetForegroundWindow(window);
    if (other && other != self) AttachThreadInput(self, other, FALSE);
    Sleep(300);
}

// A real click inside the field gives foreground and keyboard focus without any key events.
void clickInto(HWND window, HWND client, int x, int y) {
    foreground(window);
    POINT p{x, y};
    ClientToScreen(client, &p);
    SetCursorPos(p.x, p.y);
    INPUT in[2]{};
    in[0].type = in[1].type = INPUT_MOUSE;
    in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, in, sizeof *in);
    Sleep(400);
}

// Records whether the click made the target the foreground window and which control has focus.
void focusReport(const char* app, const char* field, HWND window) {
    GUITHREADINFO info{};
    info.cbSize = sizeof info;
    char cls[64]{};
    if (GetGUIThreadInfo(0, &info) && info.hwndFocus) GetClassNameA(info.hwndFocus, cls, sizeof cls);
    fprintf(out, "INFO\t%s\t%s\t%s\tfocus\tforeground=%d\tfocusClass=%s\n", mode, app, field, GetForegroundWindow() == window, cls);
    fflush(out);
}

struct Target {
    virtual void reset() = 0;
    virtual bool read(char* value, size_t size, int& caret) = 0;
    virtual void click() {}
    int keys = -1; // keydown events the page saw; -1 where unknown
    ~Target() = default; // stack-only; no virtual destructor needed without delete
};

struct Find { const wchar_t* prefix; HWND found; };
BOOL CALLBACK findTitle(HWND window, LPARAM param) {
    auto* f = reinterpret_cast<Find*>(param);
    wchar_t title[512]{};
    if (IsWindowVisible(window) && GetWindowTextW(window, title, 512) && !wcsncmp(title, f->prefix, wcslen(f->prefix))) {
        f->found = window;
        return FALSE;
    }
    return TRUE;
}

struct Page final : Target {
    HWND window{};
    wchar_t prefix[16]{};
    void reset() override { tap(VK_ESCAPE, 150); }
    void click() override { clickInto(window, window, 300, 130); }
    bool read(char* value, size_t size, int& caret) override {
        Find f{prefix, nullptr};
        EnumWindows(findTitle, reinterpret_cast<LPARAM>(&f));
        if (!f.found) return false;
        wchar_t title[512]{};
        GetWindowTextW(f.found, title, 512);
        if (!strcmp(mode,"range")) {
            const auto* pos=wcsstr(title,L";P");
            int a{},b{};
            if (pos && swscanf(pos+2,L"%d:%d",&a,&b)==2)
                fprintf(out,"PASTE\tselection=%d:%d\n",a,b);
        }
        // QT|<id>|<caret>|<keys>|<value>| - <browser suffix>. Value encodes space as "_" and NBSP as "~".
        wchar_t* p = title + wcslen(prefix);
        caret = static_cast<int>(wcstol(p, &p, 10));
        if (*p != L'|') return false;
        ++p;
        keys = static_cast<int>(wcstol(p, &p, 10));
        if (*p != L'|') return false;
        ++p;
        wchar_t* end = wcsrchr(p, L'|');
        if (!end) return false;
        *end = 0;
        for (wchar_t* s = p; *s; ++s) if (*s == L'_') *s = L' ';
        WideCharToMultiByte(CP_UTF8, 0, p, -1, value, static_cast<int>(size), nullptr, nullptr);
        return true;
    }
};

struct Notepad final : Target {
    HWND edit{}, frame{};
    void click() override { RECT r{}; GetClientRect(edit, &r); clickInto(frame, edit, r.right / 2, r.bottom / 2); }
    void reset() override {
        SendMessageW(edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
        SendMessageW(edit, EM_EMPTYUNDOBUFFER, 0, 0);
        Sleep(200);
    }
    bool read(char* value, size_t size, int& caret) override {
        wchar_t text[512]{};
        SendMessageW(edit, WM_GETTEXT, 512, reinterpret_cast<LPARAM>(text));
        DWORD start{}, end{};
        SendMessageW(edit, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
        caret = start == end ? static_cast<int>(start) : -1;
        WideCharToMultiByte(CP_UTF8, 0, text, -1, value, static_cast<int>(size), nullptr, nullptr);
        return true;
    }
};

bool check(const char* app, const char* field, const char* name, Target& t, const char* expected, int expectedCaret) {
#ifdef QT_LIVE
    Sleep(150);
#elif defined QT_HYBRID
    Sleep(160);
#else
    Sleep(500);
#endif
    char value[1024]{};
    int caret = -2;
    const bool ok = t.read(value, sizeof value, caret);
    // A non-breaking space ("~") is the browser's own contenteditable spacing: equal for comparison, printed raw.
    char normalized[1024]{};
    for (size_t i = 0; i + 1 < sizeof normalized && value[i]; ++i) normalized[i] = value[i] == '~' ? ' ' : value[i];
    const bool pass = ok && expected && !strcmp(normalized, expected) && (expectedCaret < 0 || caret == expectedCaret);
    const char* verdict = !expected ? "INFO" : pass ? "PASS" : "FAIL";
    if (expected && !pass) {
        ++failures;
        GUITHREADINFO gi{}; gi.cbSize = sizeof gi;
        char fgCls[64]{}, focCls[64]{};
        if (HWND fg = GetForegroundWindow()) GetClassNameA(fg, fgCls, sizeof fgCls);
        if (GetGUIThreadInfo(0, &gi) && gi.hwndFocus) GetClassNameA(gi.hwndFocus, focCls, sizeof focCls);
        fprintf(out, "DIAG\t%s\t%s\t%s\t%s\tfg=%s\tfocus=%s\n", mode, app, field, name, fgCls, focCls);
    }
    fprintf(out, "%s\t%s\t%s\t%s\t%s\texpected=\"%s\"\tactual=\"%s\"\tcaret=%d\tpageKeys=%d\n", verdict, mode, app, field, name,
        expected ? expected : "", ok ? value : "<unreadable>", caret, t.keys);
    fflush(out);
    return pass;
}

// Measure only delivery of fixed synthetic input, never observe physical keys.
void delivery(const char* app, const char* field, Target& t) {
    HWND target = GetForegroundWindow();
    const auto sample = [&](const char* literal, DWORD gap) {
        t.reset();
        char16_t token[36]{};
        size_t n = 0;
        for (const char* p=literal; *p; ++p) {
            if (!target || target != GetForegroundWindow() || n>=36) { ++failures; return; }
            token[n++] = *p;
            if (*p==' ') {
                const auto m = quiet::completed(token,n,true);
                if (m.decision.rule) {
                    for (size_t j=m.start; j<n-1; ++j) tap(VK_BACK,gap);
                    char replacement[70]{};
                    size_t k = 0;
                    for (size_t j=0;j<m.decision.length;++j) replacement[k++] = char(m.decision.replacement[j]);
                    for (size_t j=m.end;j<n-1;++j) replacement[k++] = char(token[j]);
                    type(replacement,gap);
                }
                n=0;
            }
            char one[]{*p,0};
            type(one,gap);
        }
    };
    sample("mesage ",5);
    check(app,field,"correction",t,"message ",8);
    chord(VK_CONTROL,'Z');
    check(app,field,"undo",t,nullptr,-1);
    sample("Thsi is teh mesage. ",5);
    check(app,field,"sentence",t,"This is the message. ",21);
    sample("becuase adn teh ",0);
    check(app,field,"burst",t,"because and the ",16);
    sample("Teh TEH their ",5);
    check(app,field,"negative",t,"Teh TEH their ",14);
}

#ifdef QT_HYBRID
// Authored synthetic source only. No listener, no user text and no mixed writers.
void comparison(const char* app,const char* field,Target& t,bool sensitive) {
    const HWND frame=GetForegroundWindow();
    const bool native=!strcmp(mode,"on");
    DWORD pid{};
    GetWindowThreadProcessId(frame,&pid);
    wchar_t name[80]{};
    swprintf(name,80,L"Local\\QTFixtureSpace%lu",pid);
    HANDLE signal=CreateEventW(nullptr,FALSE,FALSE,name);
    if (!signal || !pid) { ++failures; return; }
    auto begin=[&] {
        ResetEvent(signal);
        if (GetForegroundWindow()!=frame) return false;
        tap(VK_ESCAPE,120);
        return GetForegroundWindow()==frame;
    };
    auto sample=[&](const char* literal,DWORD gap) {
        char16_t token[36]{};
        size_t n=0;
        for (const char* p=literal;*p;++p) {
            if (GetForegroundWindow()!=frame || n>=36) { ++failures; return; }
            token[n++]=*p;
            if (*p==' ') {
                if (native) SetEvent(signal);
                else {
                    const auto m=quiet::completed(token,n,true);
                    if (m.decision.rule) {
                        for (size_t j=m.start;j<n-1;++j) tap(VK_BACK,gap);
                        char replacement[36]{};
                        for (size_t j=0;j<m.decision.length;++j)
                            replacement[j]=char(m.decision.replacement[j]);
                        type(replacement,gap);
                    }
                }
                n=0;
            }
            char ch[]{*p,0};
            type(ch,gap);
        }
    };
    if (sensitive) {
        if (begin()) {
            type("teh ");
            check(app,field,"protected",t,"teh ",4);
        } else ++failures;
        CloseHandle(signal);
        return;
    }
    if (begin()) {
        sample("mesage ",35);
        if (check(app,field,"basic",t,"message ",8)) {
            chord(VK_CONTROL,'Z');
            check(app,field,"undo",t,"mesage ",7);
        }
    } else ++failures;
    for (int i=0;i<3;++i) {
        if (!begin()) { ++failures; break; }
        if (i<2) type("teh");
        clipboard(i==2 ? L"Thsi is teh mesage. " : L" ");
        if (i==1) chord(VK_SHIFT,VK_INSERT);
        else chord(VK_CONTROL,'V');
        check(app,field,i==0?"pasteCtrl":i==1?"pasteShift":"pasteWhole",t,i==2?"Thsi is teh mesage. ":"teh ",i==2?20:4);
    }
    for (int i=0;i<25;++i) {
        if (!begin()) { ++failures; break; }
        sample("becuase adn teh ",5);
        char label[20]{};
        snprintf(label,sizeof label,"rapid%d",i);
        check(app,field,label,t,"because and the ",16);
    }
    ResetEvent(signal);
    CloseHandle(signal);
}
#endif

#ifdef QT_LIVE
// The real program is running (mode on) or not (mode off). This side only types.
// Wait for the expected text, then look again: a late change must also be caught.
bool settle(const char* app,const char* field,const char* name,Target& t,const char* expected,int caretWanted=-1) {
    char value[1024]{};
    int caret=-2;
    for (int i=0;i<40;++i) {
        Sleep(50);
        if (!t.read(value,sizeof value,caret)) continue;
        for (char* p=value;*p;++p) if (*p=='~') *p=' ';
        if (!strcmp(value,expected)) break;
    }
    return check(app,field,name,t,expected,caretWanted);
}
int liveField{};
// Minimizing the Sandbox window or locking the PC takes the guest desktop away.
// Stop at once: nothing typed after that means anything.
void requireDesktop() {
    for (int i=0;i<20;++i) { if (GetForegroundWindow()) return; Sleep(250); }
    fprintf(out,"ABORT\t%s\tguest desktop unavailable: Sandbox minimized or PC locked\n",mode);
    fclose(out);
    ExitProcess(9);
}
// Start each case from a field that is verifiably empty.
void clear(Target& t) {
    requireDesktop();
    char value[1024]{};
    int caret=-2;
    for (int i=0;i<5;++i) {
        t.reset();
        if (t.read(value,sizeof value,caret) && !*value) return;
    }
}
void live(const char* app,const char* field,Target& t,bool sensitive) {
    const bool on=!strcmp(mode,"on");
    const auto pick=[&](const char* fixed,const char* raw){ return on ? fixed : raw; };
    // Two phases with a restart of QuietType in between: does it remember?
    wchar_t phase[4]{};
    if (GetEnvironmentVariableW(L"QT_PHASE",phase,4)) {
        if (phase[0]==L'3') { // the per-app switch, off and on again
            clear(t); type("ok mesage ",12);
            settle(app,field,"appOn",t,"ok message ",11);
            const HWND tray=FindWindowW(L"QuietTypeLive",nullptr);
            PostMessageW(tray,WM_COMMAND,9,0); Sleep(500);
            clear(t); type("ok mesage ",12);
            settle(app,field,"appOff",t,"ok mesage ",10);
            PostMessageW(tray,WM_COMMAND,9,0); Sleep(500);
            clear(t); type("ok mesage ",12);
            settle(app,field,"appOnAgain",t,"ok message ",11);
            // The window that shows what was learned: one word, three swaps.
            PostMessageW(tray,WM_COMMAND,10,0); Sleep(1000);
            const HWND box=FindWindowW(nullptr,L"What QuietType has learned"),list=GetDlgItem(box,30);
            wchar_t counts[100]{};
            GetDlgItemTextW(box,32,counts,100);
            const LRESULT words=SendMessageW(list,LB_GETCOUNT,0,0);
            const LRESULT at=SendMessageW(list,LB_FINDSTRINGEXACT,static_cast<WPARAM>(-1),reinterpret_cast<LPARAM>(L"recieve"));
            const bool shown=box && counts[0]==L'3' && words==1 && at==0;
            SetWindowPos(box,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE);
            _wsystem(L"powershell -NoProfile -Command \"Add-Type -AssemblyName System.Drawing,System.Windows.Forms;$b=[Windows.Forms.SystemInformation]::VirtualScreen;$i=New-Object Drawing.Bitmap $b.Width,$b.Height;[Drawing.Graphics]::FromImage($i).CopyFromScreen($b.Location,[Drawing.Point]::Empty,$b.Size);$i.Save('C:\\qt\\out\\learned.png')\"");
            SendMessageW(list,LB_SETCURSEL,0,0);
            SendMessageW(box,WM_COMMAND,MAKEWPARAM(30,LBN_SELCHANGE),reinterpret_cast<LPARAM>(list));
            SendMessageW(box,WM_COMMAND,34,0);
            const bool removed=SendMessageW(list,LB_GETCOUNT,0,0)==0;
            SendMessageW(box,WM_COMMAND,IDOK,0);
            if (!shown || !removed) ++failures;
            fprintf(out,"%s\t%s\t%s\t%s\tlearnedWindow\tshown=%d\tremoved=%d\n",shown && removed ? "PASS" : "FAIL",mode,app,field,shown,removed);
            fflush(out);
            return;
        }
        clear(t); type("ok recieve ",12);
        if (phase[0]==L'1') {
            settle(app,field,"fixedBefore",t,"ok receive ",11);
            chord(VK_CONTROL,'Z');
            settle(app,field,"undone",t,"ok recieve ",11);
            for (int i=0;i<3;++i) { clear(t); type("ok keyobard",30); for (int j=0;j<5;++j) tap(VK_BACK,20); type("board ",30); }
            settle(app,field,"selfRepair",t,"ok keyboard ",12);
        } else {
            settle(app,field,"remembered",t,"ok recieve ",11);
            type("beleive ",12);
            settle(app,field,"othersStillFixed",t,"ok recieve believe ",19);
        }
        return;
    }
    // Short run: only the first word after a click, many times.
    wchar_t only[16]{};
    if (GetEnvironmentVariableW(L"QT_APP",only,16) && !wcscmp(only,L"first")) {
        char name[24]{};
        for (int i=0;i<(on && !sensitive ? 20 : 2);++i) {
            clear(t); t.click(); type("teh ",i%2 ? 12 : 60);
            snprintf(name,sizeof name,"firstWord%d",i);
            settle(app,field,name,t,sensitive ? "teh " : pick("the ","teh "),4);
        }
        return;
    }
    if (sensitive) {
        clear(t); type("teh mesage teh ",12);
        settle(app,field,"password",t,"teh mesage teh ",15);
        return;
    }
    // First words typed instantly after the click, before Windows says what the field is.
    clear(t); type("first teh quick mesage ",12);
    settle(app,field,"basic",t,pick("first the quick message ","first teh quick mesage "),on ? 24 : 23);
    clear(t); type("ok Thsi is teh keyobard, paitent. ",12);
    settle(app,field,"sentence",t,pick("ok This is the keyboard, patient. ","ok Thsi is teh keyobard, paitent. "),34);
    clear(t); type("ok i dont knwo ",12);
    settle(app,field,"apostrophe",t,pick("ok i don't know ","ok i dont knwo "),on ? 16 : 15);
    // Enter fixes the last word before the newline/submit, and line 2 still corrects.
    if (!strcmp(field,"edit")) {
        clear(t); type("ok mesage\nthsi ",12);
        settle(app,field,"enter",t,pick("ok message\r\nthis ","ok mesage\r\nthsi "));
    } else if (!strcmp(field,"ta")) {
        clear(t); type("ok mesage\nthsi ",12);
        settle(app,field,"enter",t,pick("ok message^this ","ok mesage^thsi "));
    } else if (!strcmp(field,"in")) {
        clear(t); type("ok mesage\n",12);
        settle(app,field,"enter",t,pick("ok message","ok mesage"));
    }
    // A different word per field, because undo also means "never again".
    static const char* const words[][2]={{"recieve ","receive "},{"freind ","friend "},{"beleive ","believe "},{"thier ","their "},
        {"goverment ","government "},{"buisness ","business "},{"foriegn ","foreign "},{"wierd ","weird "},{"arround ","around "}};
    const auto* w=words[liveField++%9];
    char raw[80]{},fixed[80]{},twice[80]{};
    snprintf(raw,sizeof raw,"ok %s",w[0]);
    snprintf(fixed,sizeof fixed,"ok %s",w[1]);
    snprintf(twice,sizeof twice,"ok %s%s",w[0],w[0]);
    clear(t); type(raw,12);
    if (settle(app,field,"beforeUndo",t,pick(fixed,raw)) && on) {
        chord(VK_CONTROL,'Z');
        settle(app,field,"undo",t,raw,static_cast<int>(strlen(raw)));
        type(w[0],12);
        settle(app,field,"undoRemembered",t,twice);
    }
    clear(t); type("ok mesagee",12); tap(VK_BACK,20); type(" ",12);
    settle(app,field,"backspace",t,pick("ok message ","ok mesage "));
    clear(t); type("ok mesagex",12); tap(VK_LEFT,40); type(" ",12);
    settle(app,field,"midWord",t,"ok mesage x",10);
    clear(t); type("ok ",12); tap(VK_CAPITAL,60); type("teh ",12); tap(VK_CAPITAL,60);
    settle(app,field,"capsLock",t,"ok TEH ");
    clear(t); type("redis nginx teh-x @teh their form ",12);
    settle(app,field,"leaveAlone",t,"redis nginx teh-x @teh their form ");
    clear(t); type("ok teh",12); clipboard(L" "); chord(VK_CONTROL,'V');
    settle(app,field,"pasteSpace",t,"ok teh ");
    clear(t); clipboard(L"Thsi is teh mesage. "); chord(VK_CONTROL,'V');
    settle(app,field,"pasteWhole",t,"Thsi is teh mesage. ");
    char label[24]{};
    for (int i=0;i<(on ? 25 : 2);++i) {
        clear(t); type("ok becuase adn teh mesage ",5);
        snprintf(label,sizeof label,"rapid%d",i);
        settle(app,field,label,t,pick("ok because and the message ","ok becuase adn teh mesage "),on ? 27 : 26);
    }
    for (int i=0;i<(on ? 15 : 2);++i) {
        clear(t); type("ok becuase adn teh mesage ",0);
        snprintf(label,sizeof label,"burst%d",i);
        settle(app,field,label,t,pick("ok because and the message ","ok becuase adn teh mesage "),on ? 27 : 26);
    }
    // Last: a fresh click, then the very first word is the typo.
    clear(t); t.click(); type("teh ",12);
    settle(app,field,"firstWord",t,pick("the ","teh "),4);
}
#endif

void scenarios(const char* app, const char* field, Target& t, bool sensitive) {
#ifdef QT_LIVE
    live(app,field,t,sensitive);
    return;
#endif
#ifdef QT_HYBRID
    comparison(app,field,t,sensitive);
    return;
#endif
    if (!strcmp(mode,"range")) {
        if (sensitive) return;
        HWND frame=GetForegroundWindow();
        t.reset();
        // First UIA access may activate the browser provider asynchronously.
        {
            range_test::Ref<IUIAutomationElement> warm;
            range_test::client->GetFocusedElement(&warm.p);
        }
        Sleep(600);
        range_test::Subscription events(frame);
        if (events.field.p) {
            int kind=0;
            BOOL focus=FALSE,pass=TRUE;
            events.field->get_CurrentControlType(&kind);
            events.field->get_CurrentHasKeyboardFocus(&focus);
            events.field->get_CurrentIsPassword(&pass);
            fprintf(out,"PROVIDER\t%s\t%s\tkind=%d focus=%d protected=%d\n",app,field,kind,focus,pass);
        }
        auto attempt=[&](const char* label,LONG baseline) {
            // Wait for a provider event and a quiet interval. This measures
            // provider support, not proof of physical keyboard input.
            LONG previous=baseline;
            for (int i=0;i<30 && previous>=0;++i) {
                Sleep(20);
                const LONG current=events.count();
                if (current>baseline && current==previous) break;
                previous=current;
            }
            const bool notified=previous>baseline;
            fprintf(out,"EVENTS\t%s\t%s\t%s\t%ld\n",app,field,label,
                    baseline<0 ? -1L : previous-baseline);
            if (!notified) Sleep(120);
            const auto before=GetTickCount64();
            const auto result=range_test::correct(frame,events.field.p,out);
            fprintf(out,"RANGE\t%s\t%s\t%s\t%s\t%llu ms\n",app,field,label,result,GetTickCount64()-before);
            fflush(out);
        };
        const LONG initial=events.count();
        type("mesage ",15);
        attempt("basic",initial);
        if (check(app,field,"basic",t,"message ",8)) {
            chord(VK_CONTROL,'Z');
            check(app,field,"undo",t,"mesage ",7);
        } else {
            fprintf(out,"SKIP\trange\t%s\t%s\tundo\tno verified correction\n",app,field);
        }
        t.reset(); const LONG prefix=events.count(); type("a teh. ",15);
        attempt("prefix",prefix);
        check(app,field,"prefix",t,"a the. ",7);
        t.reset(); const LONG late=events.count(); type("teh x",5);
        attempt("late",late);
        check(app,field,"late",t,"teh x",5);
        t.reset();
        const LONG first=events.count();
        type("a mesage ",5);
        attempt("sequence-first",first);
        Sleep(100);
        const LONG second=events.count();
        type("teh. ",5);
        attempt("sequence-second",second);
        Sleep(100);
        type("next ",5);
        check(app,field,"sequence",t,"a message the. next ",20);
        return;
    }
    if (!strcmp(mode,"delivery")) { if (!sensitive) delivery(app,field,t); return; }
    if (!strncmp(mode,"acl-",4)) {
        const bool enabled = !strcmp(mode,"acl-on");
        t.reset(); type("qzmesage ");
        Sleep(800);
        check(app,field,"custom",t,enabled ? "message " : "qzmesage ",enabled ? 8 : 9);
        t.reset(); type("mesage ");
        check(app,field,"builtin",t,nullptr,-1);
        return;
    }
    const bool on = !strncmp(mode, "on", 2) && !sensitive;
    auto pick = [&](const char* fixed, const char* typed) { return on ? fixed : typed; };

    t.reset(); type("mesage ");
    check(app, field, "correction", t, pick("message ", "mesage "), on ? 8 : 7);
    if (sensitive) return;
    chord(VK_CONTROL, 'Z');
    check(app, field, "undoOnce", t, on ? "mesage " : nullptr, -1);
    chord(VK_CONTROL, 'Y');
    check(app, field, "redo", t, on ? "message " : nullptr, -1);

    t.reset(); type("Thsi is teh mesage. ");
    check(app, field, "sentence", t, pick("This is the message. ", "Thsi is teh mesage. "), on ? 21 : 20);

    t.reset(); type("teh"); clipboard(L" "); chord(VK_CONTROL, 'V');
    check(app, field, "pasteSpace", t, "teh ", 4);
#ifdef QT_INCLUDE_DELIMITER
    t.reset(); type("becuase adn teh ",5);
    check(app,field,"burst",t,pick("because and the ","becuase adn teh "),16);
    t.reset(); type("teh"); key(VK_SPACE,false); Sleep(80); key(VK_SPACE,true);
    check(app,field,"heldSpace",t,pick("the ","teh "),4);
    t.reset(); type("teh"); key(VK_SPACE,false); Sleep(20); key(VK_SPACE,true);
    check(app,field,"shortSpace",t,pick("the ","teh "),4);
    // Same visible text, varying only the final delimiter's source.
    t.reset(); type("teh ");
    check(app,field,"typedSpace",t,pick("the ","teh "),4);
    t.reset(); type("teh"); clipboard(L" "); chord(VK_SHIFT,VK_INSERT);
    check(app,field,"shiftPaste",t,"teh ",4);
    t.reset(); type("teh"); clipboard(L" ");
    key(VK_CONTROL,false); tap('V',0); key(VK_CONTROL,true);
    check(app,field,"fastPaste",t,"teh ",4);
    // Establish an independent editing unit before the word.
    t.reset(); clipboard(L"prior text "); chord(VK_CONTROL,'V');
    check(app,field,"seed",t,"prior text ",11);
    type("mesage ");
    const bool applied=check(app,field,"seedEdit",t,pick("prior text message ","prior text mesage "),on ? 19 : 18);
    if (applied) {
        chord(VK_CONTROL,'Z');
        check(app,field,"seedUndo",t,on ? "prior text mesage " : nullptr,on ? 18 : -1);
    }
    // Compare with a continuous typing unit that includes the prefix.
    t.reset(); type("prior text mesage ");
    if (check(app,field,"continuous",t,pick("prior text message ","prior text mesage "),on ? 19 : 18)) {
        chord(VK_CONTROL,'Z');
        check(app,field,"continuousUndo",t,on ? "prior text mesage " : nullptr,on ? 18 : -1);
    }
#endif
    if (quick) return;

    t.reset(); clipboard(L"Thsi is teh mesage. "); chord(VK_CONTROL, 'V');
    check(app, field, "pasteParagraph", t, "Thsi is teh mesage. ", 20);

    t.reset(); type("Teh TEH their @teh foo-teh ");
    check(app, field, "hardNegatives", t, "Teh TEH their @teh foo-teh ", 27);

    t.reset(); type("tehword"); for (int i = 0; i < 4; ++i) tap(VK_LEFT, 40); type(" ");
    check(app, field, "midWord", t, "teh word", 4);

    t.reset(); type("becuase adn teh ", 5);
    check(app, field, "rapid", t, pick("because and the ", "becuase adn teh "), 16);

    t.reset(); type("becuase "); tap(VK_BACK, 40); tap(VK_BACK, 40); type("e ");
    check(app, field, "backspace", t, on ? "because " : "becuase ", -1);
}

HANDLE launch(const wchar_t* commandLine) {
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    wchar_t buffer[2048];
    wcsncpy(buffer, commandLine, 2047);
    buffer[2047] = 0;
    const HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
    if (!CreateProcessW(nullptr, buffer, nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, nullptr, &si, &pi)) {
        CloseHandle(job);
        return nullptr;
    }
    AssignProcessToJobObject(job, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return job;
}

void browser(const wchar_t* name, const wchar_t* exe, const wchar_t* page) {
    char app[64]{};
    WideCharToMultiByte(CP_UTF8, 0, name, -1, app, sizeof app, nullptr, nullptr);
    static const wchar_t* const all[] = {L"ta", L"in", L"ce", L"pw"};
#ifdef QT_HYBRID
    static const wchar_t* const few[] = {L"ta",L"ce",L"pw"};
#else
    static const wchar_t* const few[] = {L"ta", L"ce"};
#endif
    const size_t count = quick ? sizeof(few)/sizeof(*few) : (!strncmp(mode,"acl-",4) || !strcmp(mode,"delivery") || !strcmp(mode,"range") ? 3 : 4);
    for (size_t i = 0; i < count; ++i) {
        const wchar_t* field = quick ? few[i] : all[i];
        wchar_t command[2048];
        swprintf(command, 2048, L"\"%ls\" --no-first-run --no-default-browser-check --disable-sync --disable-features=Translate "
            L"%ls--user-data-dir=C:\\qtl\\profile-%ls-%ls-%hs --app=\"file:///%ls#%ls\"", exe, !strcmp(mode,"range") ? L"--force-renderer-accessibility " : L"", name, field, mode, page, field);
        const HANDLE job = launch(command);
        char f[8]{};
        WideCharToMultiByte(CP_UTF8, 0, field, -1, f, sizeof f, nullptr, nullptr);
        if (!job) { fprintf(out, "FAIL\t%s\t%s\t%s\tlaunch\terror=%lu\n", mode, app, f, GetLastError()); ++failures; continue; }
        Page target;
        swprintf(target.prefix, 16, L"QT|%ls|", field);
        Find find{target.prefix, nullptr};
        for (int i = 0; i < 100 && !find.found; ++i) { Sleep(200); EnumWindows(findTitle, reinterpret_cast<LPARAM>(&find)); }
        if (!find.found) { fprintf(out, "FAIL\t%s\t%s\t%s\tpageWindow\tnot found\n", mode, app, f); ++failures; CloseHandle(job); continue; }
        target.window = find.found;
        Sleep(1500);
        clickInto(find.found, find.found, 300, 130); // app window: field fills page y 0-200
#ifdef QT_LIVE
        requireDesktop();
#endif
        if (GetForegroundWindow() != find.found) clickInto(find.found, find.found, 300, 130);
        focusReport(app, f, find.found);
        if (GetForegroundWindow() == find.found) scenarios(app, f, target, !wcscmp(field, L"pw"));
        else ++failures;
        CloseHandle(job); // kills the browser and its children
        Sleep(1500);
    }
}

#ifdef QT_LIVE
// LibreOffice Writer with its own corrections left on, as people have it. One case per paragraph, then the
// document is saved and the file is compared, so the result does not depend on how QuietType reads the text.
size_t paragraphs(const wchar_t* file,char (&text)[40][96]) {
    static char raw[1u<<20];
    FILE* f=_wfopen(file,L"rb");
    if (!f) return 0;
    raw[fread(raw,1,sizeof raw-1,f)]=0;
    fclose(f);
    if (!strstr(raw,"</office:document>")) return 0; // still being written
    size_t count=0;
    for (const char* p=strstr(raw,"<office:text");p && count<40;) {
        p=strstr(p,"<text:p");
        if (!p) break;
        size_t n=0;
        const char* end=strchr(p,'>');
        if (!end) break;
        const bool empty=end[-1]=='/';
        const char* close=empty ? end : strstr(end,"</text:p>");
        if (!close) break;
        for (const char* c=end+1;c<close && n<95;++c) {
            if (*c=='<') { if (!strncmp(c,"<text:s/>",9)) text[count][n++]=' '; while (c<close && *c!='>') ++c; }
            else text[count][n++]=*c;
        }
        text[count++][n]=0;
        p=close;
    }
    return count;
}
void writer() {
    const bool on=!strcmp(mode,"on");
    wchar_t file[MAX_PATH],command[1024],folder[MAX_PATH];
    swprintf(file,MAX_PATH,L"C:\\qtl\\writer-%hs.fodt",mode);
    swprintf(folder,MAX_PATH,L"C:\\qtl\\lo-%hs",mode);
    CreateDirectoryW(folder,nullptr);
    wcscat(folder,L"\\user");
    CreateDirectoryW(folder,nullptr);
    wcscat(folder,L"\\registrymodifications.xcu");
    if (FILE* f=_wfopen(folder,L"wb")) {
        fputs("<?xml version=\"1.0\" encoding=\"UTF-8\"?><oor:items xmlns:oor=\"http://openoffice.org/2001/registry\" xmlns:xs=\"http://www.w3.org/2001/XMLSchema\" xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\">"
            "<item oor:path=\"/org.openoffice.Office.Common/Misc\"><prop oor:name=\"ShowTipOfTheDay\" oor:op=\"fuse\"><value>false</value></prop></item>"
            "<item oor:path=\"/org.openoffice.Office.Common/Save/Document\"><prop oor:name=\"WarnAlienFormat\" oor:op=\"fuse\"><value>false</value></prop></item></oor:items>",f);
        fclose(f);
    }
    if (FILE* f=_wfopen(file,L"wb")) {
        fputs("<?xml version=\"1.0\" encoding=\"UTF-8\"?><office:document xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\" "
            "office:version=\"1.3\" office:mimetype=\"application/vnd.oasis.opendocument.text\"><office:body><office:text><text:p/></office:text></office:body></office:document>",f);
        fclose(f);
    }
    WIN32_FILE_ATTRIBUTE_DATA before{},now{};
    GetFileAttributesExW(file,GetFileExInfoStandard,&before);
    swprintf(command,1024,L"\"C:\\qt\\office\\program\\soffice.exe\" --norestore --nologo --nofirststartwizard -env:UserInstallation=file:///C:/qtl/lo-%hs \"%ls\"",mode,file);
    const HANDLE job=launch(command);
    wchar_t title[24];
    swprintf(title,24,L"writer-%hs",mode);
    Find find{title,nullptr};
    for (int i=0;i<300 && !find.found;++i) { Sleep(200); EnumWindows(findTitle,reinterpret_cast<LPARAM>(&find)); }
    if (!find.found) { fprintf(out,"FAIL\t%s\twriter\tdoc\tlaunch\twindow not found\n",mode); ++failures; if (job) CloseHandle(job); return; }
    Sleep(5000);
    ShowWindow(find.found,SW_MAXIMIZE);
    Sleep(1500);
    requireDesktop();
    RECT r{};
    GetClientRect(find.found,&r);
    const auto click=[&] { clickInto(find.found,find.found,r.right/2,r.bottom*2/3); };
    click();
    focusReport("writer","doc",find.found);
    const auto away=[] { tap(VK_LEFT,60); tap(VK_RIGHT,60); }; // forgets what stands before the caret
    struct Case { const char* name; const char* start; int left; const char* word; const char* off; const char* on; };
    static const Case cases[]={
        {"emptyParagraph","",0,"wht ","wht","What"},{"afterWord","alpha ",0,"wht ","alpha wht","Alpha what"},
        {"afterStop","One two. ",0,"wht ","One two. Wht","One two. What"},{"insideWord","some",0,"hte ","somehte","somehte"},
        {"beforeWord","gamma delta",5,"wht ","gamma wht delta","Gamma wht delta"},{"correctWord","alpha ",0,"some ","alpha some","Alpha some"},
        {"laterWord","alpha ",-1,"wht ","alpha wht","Alpha what"},
        {"longParagraph","alpha beta gamma delta alpha beta gamma delta ",0,"wht ","alpha beta gamma delta alpha beta gamma delta wht","Alpha beta gamma delta alpha beta gamma delta what"},
        {"longStop","alpha beta gamma delta alpha beta gamma delta. ",0,"wht ","alpha beta gamma delta alpha beta gamma delta. Wht","Alpha beta gamma delta alpha beta gamma delta. What"}};
    constexpr size_t kinds=sizeof cases/sizeof *cases,rounds=3;
    for (size_t round=0;round<rounds;++round) for (size_t i=0;i<kinds;++i) {
        const Case& c=cases[i];
        if (round || i) type("\n");
        type(c.start,25);
        if (!round && !i) click();
        else if (!*c.start) { tap(VK_LEFT,60); tap(VK_RIGHT,60); }
        else if (c.left>0) for (int j=0;j<c.left;++j) tap(VK_LEFT,40);
        else if (!c.left) away();
        Sleep(250);
        type(c.word,round==1 ? 12 : 50);
        Sleep(300);
        if (c.left>0) tap(VK_END,60);
    }
    Sleep(500);
    chord(VK_CONTROL,'S');
    static char got[40][96];
    size_t count=0;
    for (int i=0;i<60 && !count;++i) {
        Sleep(250);
        GetFileAttributesExW(file,GetFileExInfoStandard,&now);
        if (CompareFileTime(&before.ftLastWriteTime,&now.ftLastWriteTime)) count=paragraphs(file,got);
    }
    if (count!=rounds*kinds) { fprintf(out,"FAIL\t%s\twriter\tdoc\tsaved\tparagraphs=%zu\n",mode,count); ++failures; }
    for (size_t i=0;i<count;++i) {
        const Case* c=i<rounds*kinds ? &cases[i%kinds] : nullptr;
        // Writer gives the very first word its own capital.
        const char* want=!c ? "" : on ? c->on : i ? c->off : "Wht";
        for (size_t n=strlen(got[i]);n && got[i][n-1]==' ';) got[i][--n]=0;
        const bool pass=c && !strcmp(got[i],want);
        if (!pass) ++failures;
        fprintf(out,"%s\t%s\twriter\tdoc\t%s%zu\t[%s]\n",pass ? "PASS" : "FAIL",mode,c ? c->name : "extra",i/kinds,got[i]);
    }
    fflush(out);
    if (job) CloseHandle(job);
    Sleep(1500);
}
#endif
void notepad(const char* app = "notepad", const wchar_t* exe = L"notepad.exe", const wchar_t* frameClass = L"Notepad", const wchar_t* editClass = L"Edit") {
    const HANDLE job = launch(exe);
    HWND frame{};
    Notepad target;
    for (int i=0;i<100 && !target.edit;++i) {
        Sleep(200);
        frame=FindWindowW(frameClass,nullptr);
        if (frame) target.edit=FindWindowExW(frame,nullptr,editClass,nullptr);
    }
    if (!target.edit) { fprintf(out, "FAIL\t%s\t%s\tedit\tlaunch\tedit control not found\n", mode, app); ++failures; }
    else {
        target.frame = frame;
        RECT r{};
        GetClientRect(target.edit, &r);
        clickInto(frame, target.edit, r.right / 2, r.bottom / 2);
        focusReport(app, "edit", frame);
        if (GetForegroundWindow() == frame) scenarios(app, "edit", target, false);
        else ++failures;
    }
    if (job) CloseHandle(job);
    Sleep(800);
}
}

int wmain(int argc, wchar_t** argv) {
    wchar_t account[100]{};
    if (!GetEnvironmentVariableW(L"USERNAME",account,100) || _wcsicmp(account,L"WDAGUtilityAccount")) return 2;
    if (argc < 4) { fputs("usage: harness <off|on> <outFile> <pageFile> [name=exe ...]\n", stderr); return 2; }
    static char modeText[32]{};
    WideCharToMultiByte(CP_UTF8, 0, argv[1], -1, modeText, sizeof modeText, nullptr, nullptr);
    mode = modeText;
    if (!strcmp(mode,"range") && (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)) ||
        FAILED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_IUIAutomation,
            reinterpret_cast<void**>(&range_test::client))))) return 3;
    wchar_t flag[4]{};
    quick = GetEnvironmentVariableW(L"QT_QUICK", flag, 4) && flag[0] == L'1';
    out = _wfopen(argv[2], L"a");
    if (!out) return 1;
    wchar_t page[MAX_PATH]{};
    wcsncpy(page, argv[3], MAX_PATH - 1);
    for (wchar_t* p = page; *p; ++p) if (*p == L'\\') *p = L'/';
    if (!strcmp(mode,"range")) notepad();
    for (int i = 4; i < argc; ++i) {
        wchar_t* eq = wcschr(argv[i], L'=');
        if (!eq) continue;
        *eq = 0;
        if (GetFileAttributesW(eq + 1) == INVALID_FILE_ATTRIBUTES) {
            fprintf(out, "SKIP\t%s\t%ls\t-\tmissing\t%ls\n", mode, argv[i], eq + 1);
            continue;
        }
        browser(argv[i], eq + 1, page);
    }
#ifdef QT_LIVE
    wchar_t extra[16]{};
    GetEnvironmentVariableW(L"QT_APP",extra,16);
    if (!wcscmp(extra,L"notepad") || !wcscmp(extra,L"learn")) notepad();
    if (!wcscmp(extra,L"writer")) writer();
    if (!wcscmp(extra,L"wordpad")) notepad("wordpad", L"\"C:\\Program Files\\Windows NT\\Accessories\\wordpad.exe\"", L"WordPadClass", L"RICHEDIT50W");
#elif !defined QT_HYBRID
    if (strcmp(mode,"range")) notepad();
#endif
    fprintf(out, "SUMMARY\t%s\tfailures=%d\n", mode, failures);
    if (range_test::client) { range_test::client->Release(); CoUninitialize(); }
    fclose(out);
    return failures ? 1 : 0;
}
