#pragma once
#include <windows.h>
#include <string.h>

namespace quiet {
// "es" -> "Spanish", "uz-Latn" -> "Uzbek (Latin)". The code itself when Windows has no name for it.
inline void languageName(const char* code,wchar_t (&out)[64]) {
    wchar_t wide[16]{};
    for (unsigned i=0;i<15 && code[i];++i) wide[i]=static_cast<wchar_t>(static_cast<unsigned char>(code[i]));
    if (!GetLocaleInfoEx(wide,LOCALE_SENGLISHDISPLAYNAME,out,64) || !out[0] || !_wcsnicmp(out,L"Unknown",7)) wcscpy(out,wide);
}
}
