#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Letters of any alphabet, whatever language is active. What the user saves (own fixes, undone words, packs)
// is kept as lower-case UTF-8, so it never depends on which language file happens to be loaded.
namespace quiet {
inline constexpr size_t keyBytes=97; // a word of 32 letters, up to 3 bytes each

inline bool anyLetter(char16_t c) {
    if (c<0x80) return (c>=u'a' && c<=u'z') || (c>=u'A' && c<=u'Z');
    if (c<0xc0) return c==0xaa || c==0xb5 || c==0xba;
    if (c<0x250) return c!=0xd7 && c!=0xf7;
    if (c<0x370) return false;
    if (c<0x530) return c!=0x375 && c!=0x378 && c!=0x379 && c!=0x37e && (c<0x380 || c>0x385) && c!=0x387 && (c<0x482 || c>0x489);
    if (c<0x600) return (c>=0x531 && c<=0x556) || (c>=0x561 && c<=0x587) || (c>=0x5d0 && c<=0x5ea);
    if (c<0x700) return (c>=0x620 && c<=0x64a) || (c>=0x671 && c<=0x6d3);
    return (c>=0x900 && c<0x1680) || (c>=0x1780 && c<0x1800) || (c>=0x1e00 && c<0x2000);
}
inline char16_t anySmall(char16_t c) {
    const auto in=[&](unsigned a,unsigned b) { return c>=a && c<=b; };
    const auto plus=[&](unsigned by) { return static_cast<char16_t>(c+by); };
    if (c<0x80) return in('A','Z') ? plus(32) : c;
    if (c<0x100) return in(0xc0,0xde) && c!=0xd7 ? plus(32) : c;
    if (c==0x130) return u'i';
    if (c==0x178) return 0xff;
    // Capital and small side by side: capitals even, or capitals odd.
    if (in(0x100,0x137) || in(0x14a,0x177) || in(0x1a0,0x1a5) || in(0x1de,0x1ef) || in(0x1f8,0x21f) || in(0x222,0x233) ||
        in(0x460,0x481) || in(0x48a,0x4bf) || in(0x4d0,0x52f) || in(0x1e00,0x1e95) || in(0x1ea0,0x1eff)) return static_cast<char16_t>(c|1);
    if (in(0x139,0x148) || in(0x179,0x17e) || in(0x1af,0x1b0) || in(0x1cd,0x1dc) || in(0x4c1,0x4ce)) return c&1 ? plus(1) : c;
    if (c==0x386) return 0x3ac;
    if (in(0x388,0x38a)) return plus(37);
    if (c==0x38c) return 0x3cc;
    if (in(0x38e,0x38f)) return plus(63);
    if (in(0x391,0x3ab) || in(0x410,0x42f)) return plus(32);
    if (in(0x400,0x40f)) return plus(80);
    if (in(0x531,0x556)) return plus(48);
    return c;
}
// The capital of a small letter, or the letter itself when it has none.
inline char16_t anyBig(char16_t c) {
    if (c==0xff) return 0x178;
    static constexpr unsigned gaps[]={32,1,80,48,37,38,64,63};
    for (const unsigned by : gaps) {
        const char16_t big=static_cast<char16_t>(c-by);
        if (c>by && big!=0x130 && big!=c && anySmall(big)==c) return big;
    }
    return c;
}

// Lower-case UTF-8, straight apostrophes. 0 when it does not fit.
inline size_t toKey(const char16_t* s,size_t n,char* out,size_t room) {
    size_t at=0;
    for (size_t i=0;i<n;++i) {
        const char16_t c=s[i]==0x2019 ? u'\'' : anySmall(s[i]);
        const size_t size=c<0x80 ? 1 : c<0x800 ? 2 : 3;
        if (at+size>=room) { out[0]=0; return 0; }
        if (size==1) out[at]=static_cast<char>(c);
        else {
            if (size==3) out[at]=static_cast<char>(0xe0|(c>>12));
            out[at+size-2]=static_cast<char>(size==3 ? 0x80|((c>>6)&63) : 0xc0|(c>>6));
            out[at+size-1]=static_cast<char>(0x80|(c&63));
        }
        at+=size;
    }
    out[at]=0;
    return at;
}
// UTF-8 back to text. False for anything malformed or too long. Characters beyond 16 bits become a pair.
inline bool fromKey(const char* s,size_t n,char16_t* out,size_t room,size_t& length) {
    length=0;
    for (size_t i=0;i<n;) {
        const unsigned b=static_cast<unsigned char>(s[i]);
        const size_t size=b<0x80 ? 1 : (b&0xe0)==0xc0 ? 2 : (b&0xf0)==0xe0 ? 3 : (b&0xf8)==0xf0 ? 4 : 0;
        if (!size || i+size>n) return false;
        uint32_t c=size==1 ? b : b&(0x7fu>>size);
        for (size_t k=1;k<size;++k) {
            const unsigned x=static_cast<unsigned char>(s[i+k]);
            if ((x&0xc0)!=0x80) return false;
            c=c<<6|(x&63);
        }
        if ((size==2 && c<0x80) || (size==3 && (c<0x800 || (c>=0xd800 && c<0xe000))) || (size==4 && (c<0x10000 || c>0x10ffff))) return false;
        if (length+(c<0x10000 ? 1 : 2)>room) return false;
        if (c<0x10000) out[length++]=static_cast<char16_t>(c);
        else {
            out[length++]=static_cast<char16_t>(0xd7c0+(c>>10));
            out[length++]=static_cast<char16_t>(0xdc00+(c&0x3ff));
        }
        i+=size;
    }
    return true;
}
}
