// Enable, select and remove the experimental input profile. Run inside the disposable sandbox only.
// Usage: tipctl activate | deactivate | status
#define INITGUID
#include "guids.h"
#include <msctf.h>
#include <stdio.h>
#include <string.h>

// Missing from MinGW msctf.h; values from the Windows SDK.
constexpr DWORD kForSession = 0x20000000, kDontCareLanguage = 0x4;

using LayoutOrTip = BOOL (WINAPI*)(LPCWSTR, DWORD);

static void profileString(wchar_t* out) {
    wchar_t clsid[40]{}, profile[40]{};
    StringFromGUID2(kTipClsid, clsid, 40);
    StringFromGUID2(kTipProfile, profile, 40);
    wsprintfW(out, L"%04x:%s%s", kTipLang, clsid, profile);
}

static BOOL callInput(const char* name, DWORD flags) {
    const HMODULE input = LoadLibraryW(L"input.dll");
    if (!input) return FALSE;
    const auto fn = reinterpret_cast<LayoutOrTip>(reinterpret_cast<void*>(GetProcAddress(input, name)));
    wchar_t id[96]{};
    profileString(id);
    const BOOL ok = fn ? fn(id, flags) : FALSE;
    FreeLibrary(input);
    return ok;
}

static bool active(ITfInputProcessorProfileMgr* profiles) {
    TF_INPUTPROCESSORPROFILE current{};
    return SUCCEEDED(profiles->GetActiveProfile(kCatTipKeyboard, &current)) &&
        current.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR && current.clsid == kTipClsid;
}

int main(int argc, char** argv) {
    if (argc != 2) { puts("usage: tipctl activate|deactivate|status"); return 2; }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    ITfInputProcessorProfileMgr* profiles{};
    HRESULT hr = CoCreateInstance(kClsidProfiles, nullptr, CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfileMgr,
        reinterpret_cast<void**>(&profiles));
    printf("ProfileMgr 0x%08lX\n", static_cast<unsigned long>(hr));
    int code = FAILED(hr) ? 1 : 0;
    if (SUCCEEDED(hr)) {
        if (!strcmp(argv[1], "activate")) {
            printf("InstallLayoutOrTip %d\n", callInput("InstallLayoutOrTip", 0));
            printf("SetDefaultLayoutOrTip %d\n", callInput("SetDefaultLayoutOrTip", 0));
            hr = profiles->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, kTipLang, kTipClsid, kTipProfile, nullptr,
                kForSession | kDontCareLanguage);
            printf("ActivateProfile 0x%08lX\n", static_cast<unsigned long>(hr));
            if (FAILED(hr)) code = 1;
        } else if (!strcmp(argv[1], "deactivate")) {
            printf("UninstallLayoutOrTip %d\n", callInput("InstallLayoutOrTip", 1 /* ILOT_UNINSTALL */));
        } else if (strcmp(argv[1], "status")) {
            code = 2;
        }
        const bool on = active(profiles);
        printf("ActiveForThisThread %d\n", on);
        if (!strcmp(argv[1], "activate") && !on) code = 1;
        profiles->Release();
    }
    CoUninitialize();
    return code;
}
