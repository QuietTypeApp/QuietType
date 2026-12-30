#pragma once
#include <stdint.h>

namespace quiet {
// Physical 2D key coordinates for a..z (half-key stagger: x in 0..20, y in 0..2).
// Defaults to US QWERTY; Windows live layer fills it dynamically from the active HKL
// so QWERTZ (German), AZERTY, Dvorak and Colemak get true physical neighbors.
struct KeyLayout {
    int8_t x[26]{1,10,6,5,4,7,9,11,14,13,15,17,14,12,16,18,0,6,3,8,12,8,2,4,10,2};
    int8_t y[26]{1, 2,2,1,0,1,1, 1, 0, 1, 1, 1, 2, 2, 0, 0,0,0,1,0, 0,2,0,2, 0,2};

    // Keys of the language's own letters, by their byte minus 0x80: 1 + column + 32 * row, 0 when unknown.
    uint8_t own[96]{};

    static KeyLayout qwertz() noexcept {
        KeyLayout k{};
        // Swap Y and Z physical positions.
        const int8_t yx=k.x['y'-'a'],yy=k.y['y'-'a'];
        k.x['y'-'a']=k.x['z'-'a']; k.y['y'-'a']=k.y['z'-'a'];
        k.x['z'-'a']=yx; k.y['z'-'a']=yy;
        return k;
    }
    bool key(char c,int& column,int& row) const noexcept {
        if (c>='a' && c<='z') { column=x[c-'a']; row=y[c-'a']; return column>=0; }
        const unsigned i=static_cast<unsigned char>(c)-0x80u;
        if (i>=sizeof own || !own[i]) return false;
        column=(own[i]-1)&31;
        row=(own[i]-1)>>5;
        return true;
    }
    bool adjacent(char a,char b) const noexcept {
        int ax,ay,bx,by;
        if (a==b || !key(a,ax,ay) || !key(b,bx,by)) return false;
        const int dx=ax-bx,dy=ay-by;
        return dy>=-1 && dy<=1 && dx>=-2 && dx<=2;
    }
};
}
