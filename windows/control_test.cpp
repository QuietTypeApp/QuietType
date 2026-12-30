// Test-owned hidden controls only. Never use this select/replace sequence in other apps.
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include "english.h"
#include "../windows/claim.h"

namespace {
bool runCase(HWND parent, bool password) {
    HWND edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | (password ? ES_PASSWORD : 0),
                                0, 0, 300, 30, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!edit) return false;
    // The fixture alone establishes control ownership and input provenance.
    if ((GetWindowLongPtrW(edit, GWL_STYLE) & ES_PASSWORD) ||
        SendMessageW(edit, EM_GETPASSWORDCHAR, 0, 0)) {
        puts("Sensitive control skipped before text access");
        return password;
    }
    if (password) return false;
    for (wchar_t c : L"mesage ") {
        if (c) SendMessageW(edit, WM_CHAR, c, 1);
    }
    wchar_t text[32]{};
    if (GetWindowTextW(edit, text, 32) != 7 || wcscmp(text, L"mesage ")) return false;
    char16_t token[6]{};
    for (int i = 0; i < 6; ++i) token[i] = text[i];
    const auto result = quiet::english(token, 6, false);
    if (!result.rule || result.length != 7) return false;
    wchar_t corrected[8]{};
    for (size_t i = 0; i < result.length; ++i) corrected[i] = result.replacement[i];
    SendMessageW(edit, EM_SETSEL, 0, 6);
    SendMessageW(edit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(corrected));
    if (GetWindowTextW(edit, text, 32) != 8 || wcscmp(text, L"message ")) return false;
    DWORD start{}, end{};
    SendMessageW(edit, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
    printf("EDIT selection after replacement [%lu,%lu], desired [8,8]\n", start, end);
    if (!SendMessageW(edit, EM_UNDO, 0, 0)) return false;
    bool restored = GetWindowTextW(edit, text, 32) == 7 && !wcscmp(text, L"mesage ");
    printf("EDIT single undo restored original text: %s\n", restored ? "yes" : "no");
    return restored;
}

// The word awaiting proof: late answers are dropped, and neither side ever sees half a word.
struct Traffic { quiet::ClaimBox box; HANDLE done{},asked{}; volatile LONG stop{},torn{},taken{}; };

DWORD WINAPI reader(void* p) {
    auto& t=*static_cast<Traffic*>(p);
    while (!t.stop) {
        WaitForSingleObject(t.asked,20);
        quiet::Claim c;
        t.box.take(c);
        for (size_t i=1;i<c.length;++i) if (c.text[i]!=c.text[0]) InterlockedIncrement(&t.torn);
        if (c.length) {
            if (c.length!=static_cast<size_t>(c.text[0]-u'a'+2)) InterlockedIncrement(&t.torn);
            InterlockedIncrement(&t.taken);
            t.box.answer(c.id,{true,(c.text[0]&1)!=0,false,true},t.done);
        }
    }
    return 0;
}

bool claimCase() {
    // A "no" beats an earlier "yes" for the same field, and an answer for another field counts for neither.
    if (!quiet::fieldOpen(7,7,0) || !quiet::fieldOpen(7,7,6) || quiet::fieldOpen(7,7,7) ||
        quiet::fieldOpen(7,6,0) || quiet::fieldOpen(7,0,7)) return false;
    static Traffic t;
    t.done=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    t.asked=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if (!t.done || !t.asked) return false;
    const auto rang=[] { return WaitForSingleObject(t.done,0)==WAIT_OBJECT_0; };
    quiet::Claim old,now;
    t.box.ask(u"teh",3,true,t.done);
    t.box.take(old);
    bool ok=old.length==3 && old.capital && !memcmp(old.text,u"teh",6) && t.box.current(old.id);
    ok=ok && !t.box.finish().yes && !t.box.current(old.id); // time ran out
    t.box.answer(old.id,{true,true,true,true},t.done);
    ok=ok && !rang();
    t.box.take(now);
    ok=ok && !now.length && !now.text[0]; // wiped
    t.box.ask(u"wrod",4,false,t.done);
    t.box.answer(old.id,{true,true,true,true},t.done); // about the word before
    ok=ok && !rang();
    t.box.take(now);
    t.box.answer(now.id,{true,false,true,true},t.done);
    ok=ok && rang();
    const auto a=t.box.finish();
    ok=ok && a.yes && !a.first && a.stop && a.answered;
    const HANDLE other=CreateThread(nullptr,0,reader,&t,0,nullptr);
    if (!other) return false;
    LONG answered=0,wrong=0;
    const ULONGLONG end=GetTickCount64()+400;
    for (unsigned i=0;GetTickCount64()<end;++i) {
        char16_t text[80];
        const size_t length=2+i%26;
        for (auto& c : text) c=static_cast<char16_t>(u'a'+i%26);
        t.box.ask(text,length,false,t.done);
        SetEvent(t.asked);
        if (WaitForSingleObject(t.done,i%3 ? 20 : 0)!=WAIT_OBJECT_0) { t.box.finish(); continue; }
        const auto got=t.box.finish();
        if (!got.yes || got.first!=((text[0]&1)!=0)) ++wrong;
        ++answered;
    }
    t.stop=1;
    WaitForSingleObject(other,1000);
    CloseHandle(other);
    CloseHandle(t.asked);
    CloseHandle(t.done);
    ok=ok && answered>100 && !wrong && !t.torn;
    printf("Word awaiting proof: %s, %ld answered, %ld wrong, %ld torn\n",ok ? "passed" : "FAILED",answered,wrong,t.torn);
    return ok;
}
}

int main() {
    if (!claimCase()) return 1;
    HWND owner = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 300, 60,
                                 nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!owner) return 1;
    bool ok = runCase(owner, true) && runCase(owner, false);
    DestroyWindow(owner);
    return ok ? 0 : 1;
}
