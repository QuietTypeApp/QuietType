#define UNICODE
#define _UNICODE
#include "settings_about.h"
using namespace quiet::ui::detail;
#define CHECK(x) do { if (!(x)) { printf("Support check failed at %d\n",__LINE__); return 1; } } while (0)
int main() {
    // Hidden parent, no hooks and no clipboard access.
    const UINT scales[]={96,144,192}; for (UINT dpi : scales) {
        SettingsWin w{};
        w.dpi=dpi;
        w.hwnd=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,w.S(780),w.S(632),nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        CHECK(w.hwnd);
        w.theme.init(w.hwnd,dpi);
        w.createAbout();
        CHECK(GetDlgItem(w.hwnd,idAbout));
        wchar_t text[640]{};
        aboutText(text);
        CHECK(wcsstr(text,quiet::support::version));
        CHECK(wcsstr(text,*quiet::support::revision ? quiet::support::revision : L"Development build"));
        CHECK(wcsstr(text,L"Press Ctrl+C"));
        aboutText(text,true);
        CHECK(wcsstr(text,L"\r\nVersion: ") && wcsstr(text,L"\r\nBuild: "));
        CHECK(!wcsstr(text,L"Press Ctrl+C"));
        CHECK(wcsstr(text,*quiet::support::revision ? quiet::support::revision : L"Build: Development"));
        DestroyWindow(w.hwnd);
        w.theme.destroy();
    }
    printf("About controls passed at 100/150/200%%\n");
}
