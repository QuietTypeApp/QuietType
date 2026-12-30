#pragma once
#include "text.h"

// The letters of the active language: a-z plus whatever its .qtpk lists. This is the only place that knows them.
// Inside the engine every letter is one byte: a-z as they are, the listed ones 0x80, 0x81 and so on.
namespace quiet {
struct Letter {
    uint16_t small,big; // UTF-16, big 0 when there is no capital
    char like;          // the plain letter it is easily typed as ("c" for a c with a hook), or 0
    char pad[3];
};
static_assert(sizeof(Letter)==8,"Letter is part of the .qtpk format");

inline constexpr char bigNext=1; // before a listed letter in a correction: write it as a capital

struct Letters {
    static constexpr unsigned most=96;
    Letter list[most]{};
    unsigned count{};
    char16_t bigI=u'I'; // Turkish writes i with a dotted capital, and its plain I belongs to another letter
    void use(const Letter* from,unsigned n) {
        count=0;
        bigI=u'I';
        for (unsigned i=0;i<n && i<most;++i) {
            if (from[i].small==u'i') bigI=from[i].big;
            else list[count++]=from[i];
        }
    }
    unsigned size() const { return 26+count; }
    char at(unsigned i) const { return static_cast<char>(i<26 ? 'a'+i : 0x80+i-26); }
    // The byte for a letter in either case, 0 for anything else.
    char code(char16_t c) const {
        for (unsigned i=0;i<count;++i) if (c==list[i].small || (list[i].big && c==list[i].big)) return static_cast<char>(0x80+i);
        if (c>=u'a' && c<=u'z') return static_cast<char>(c);
        if (c==bigI) return 'i';
        return c>=u'A' && c<=u'Z' ? static_cast<char>(c+32) : '\0';
    }
    char16_t small(char code) const {
        const unsigned b=static_cast<unsigned char>(code);
        return b<0x80 ? static_cast<char16_t>(b) : b-0x80<count ? static_cast<char16_t>(list[b-0x80].small) : u'?';
    }
    char16_t big(char code) const {
        const unsigned b=static_cast<unsigned char>(code);
        if (b>=0x80) return b-0x80<count && list[b-0x80].big ? static_cast<char16_t>(list[b-0x80].big) : small(code);
        return code=='i' ? bigI : code>='a' && code<='z' ? static_cast<char16_t>(b-32) : static_cast<char16_t>(b);
    }
    // The letter without its accent, or itself.
    char bare(char code) const {
        const unsigned b=static_cast<unsigned char>(code);
        return b>=0x80 && b-0x80<count && list[b-0x80].like ? list[b-0x80].like : code;
    }
};
inline Letters letters;

inline bool isSmall(char16_t c) { const char k=letters.code(c); return k && letters.small(k)==c; }
inline bool isBig(char16_t c) { const char k=letters.code(c); return k && letters.small(k)!=c; }
inline char16_t toSmall(char16_t c) { const char k=letters.code(c); return k ? letters.small(k) : c; }
inline char16_t toBig(char16_t c) { const char k=letters.code(c); return k ? letters.big(k) : c; }
// For lists of plain words: the letter's byte, other ASCII as it is, anything else "?".
inline char toByte(char16_t c) { const char k=letters.code(c); return k ? k : c<0x80 ? static_cast<char>(c) : '?'; }

// A whole word of letters in either case, as bytes.
inline bool toCodes(const char16_t* s,size_t n,char (&out)[33]) {
    if (!n || n>32) return false;
    for (size_t i=0;i<n;++i) if (!(out[i]=letters.code(s[i]))) return false;
    out[n]=0;
    return true;
}
// Text as the engine writes it: small letters as their byte, a listed capital with bigNext before it. Empty when it does not fit.
inline void toBytes(const char16_t* s,size_t n,char* out,size_t room) {
    size_t at=0;
    for (size_t i=0;i<n;++i) {
        const char k=letters.code(s[i]);
        const bool listed=static_cast<unsigned char>(k)>=0x80;
        if (at+3>room || (!k && s[i]>=0x80)) { out[0]=0; return; }
        if (listed && letters.small(k)!=s[i]) out[at++]=bigNext;
        out[at++]=listed ? k : static_cast<char>(s[i]);
    }
    out[at]=0;
}
// What the engine answers with, as text to write. The buffer needs as many places as s has bytes.
inline size_t toText(const char* s,char16_t* out) {
    size_t n=0;
    for (;*s;++s) {
        if (*s==bigNext && s[1]) { ++s; out[n++]=letters.big(*s); }
        else out[n++]=letters.small(*s);
    }
    return n;
}
}
