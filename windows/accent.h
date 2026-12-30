#pragma once
#include <windows.h>

namespace quiet {
// What an accent key followed by a letter writes, or 0 when the two do not combine. Windows knows every pair.
inline wchar_t accented(wchar_t accent,wchar_t letter) {
    static constexpr struct { wchar_t key,mark; } marks[]={{0xb4,0x301},{L'\'',0x301},{L'`',0x300},{L'^',0x302},{L'~',0x303},{0xa8,0x308},{L'"',0x308},
        {0x2c7,0x30c},{0xb8,0x327},{0x2db,0x328},{0x2d8,0x306},{0x2d9,0x307},{0xb0,0x30a},{0x2da,0x30a},{0x2dd,0x30b},{0xaf,0x304},
        {0x384,0x301},{0x385,0x344}};
    if (accent==L'\'' && (letter==L'c' || letter==L'C')) return letter==L'c' ? 0xe7 : 0xc7; // as US-International does
    for (const auto& m : marks) if (m.key==accent) {
        const wchar_t two[2]={letter,m.mark};
        wchar_t one[3]{};
        return FoldStringW(MAP_PRECOMPOSED,two,2,one,3)==1 ? one[0] : 0;
    }
    return 0;
}
}
