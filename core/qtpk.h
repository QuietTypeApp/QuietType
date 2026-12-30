#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "letters.h"

namespace quiet {

// Fixed-size, pointer-free binary base language pack (.qtpk) format.
// Pure read-only data: zero pointers, zero executable code, bounds-checked + hashed on mount.
inline constexpr char qtpkMagic[4]={'Q','T','P','K'};
inline constexpr uint32_t qtpkVersion=3; // 3: letters of any alphabet, short forms, one switch per rule
// Behaviour a language can switch on. The program holds the rule, the file only says whether it applies.
inline constexpr uint32_t
    qtpkEnglishWords=1u<<0, // English contractions, common typos and long-word confidence
    qtpkSplit=1u<<1,        // a missing space ("ifyou")
    qtpkSound=1u<<2,        // English spelling by sound ("fizishun"), needs the phonetic table
    qtpkLoneI=1u<<3,        // "i" alone becomes "I"
    qtpkDroppedG=1u<<4,     // "lookin" is a choice, not a typo
    qtpkRealWords=1u<<5;    // a real word that hardly fits its neighbours ("some od the"), needs the word pairs

struct QtpkHeader {
    char magic[4];            // "QTPK"
    uint32_t version;         // qtpkVersion
    char lang[8];             // NUL-padded language code as Windows names it, e.g. "en", "uz" or "uz-Latn"
    uint32_t flags;           // qtpkFlag*
    uint32_t totalSize;       // exact byte size of file
    uint32_t wordCount;       // total dictionary words
    uint32_t dictBlockSize;   // words per front-coded block (16)
    uint32_t dictBlockCount;  // number of dictionary blocks
    uint32_t dictDataOff;
    uint32_t dictDataSize;
    uint32_t dictBlocksOff;   // (dictBlockCount + 1) * uint32_t, 4-byte aligned
    uint32_t revBlockSize;    // typos per front-coded block (16)
    uint32_t revBlockCount;   // number of reviewed/slang blocks
    uint32_t revDataOff;
    uint32_t revDataSize;
    uint32_t revBlocksOff;    // (revBlockCount + 1) * uint32_t, 4-byte aligned
    uint32_t followCount;     // number of bigram entries (0 if none)
    uint32_t followHeadOff;   // 65537 * uint32_t, 4-byte aligned (0 if followCount==0)
    uint32_t followLowOff;    // followCount * uint16_t, 2-byte aligned
    uint32_t followRatioOff;  // followCount * uint8_t
    uint32_t confCount;       // number of QtpkConfusable rows
    uint32_t confOff;         // confCount * sizeof(QtpkConfusable), 4-byte aligned
    uint32_t phoneticCount;   // number of QtpkPhonetic rows
    uint32_t phoneticOff;     // phoneticCount * sizeof(QtpkPhonetic), 4-byte aligned
    uint32_t shortFormsOff;   // zero-terminated words, ended by an empty one (0 if none)
    uint64_t payloadHash;     // FNV-1a 64-bit hash over [sizeof(QtpkHeader), totalSize)
    uint32_t letterCount;     // letters besides a-z (none for English)
    uint32_t letterOff;       // letterCount * sizeof(Letter), 4-byte aligned
    uint32_t reserved[2];     // zero
};
static_assert(sizeof(QtpkHeader)==128,"QtpkHeader must be 128 bytes");
static_assert(offsetof(QtpkHeader,payloadHash)==104,"payloadHash offset mismatch");

struct QtpkConfusable {
    char typed[32];
    char alt[31];
    uint8_t freq;
};
static_assert(sizeof(QtpkConfusable)==64,"QtpkConfusable must be 64 bytes");

struct QtpkPhonetic {
    uint32_t key;
    uint32_t word;
};
static_assert(sizeof(QtpkPhonetic)==8,"QtpkPhonetic must be 8 bytes");

inline uint64_t qtpkHashPayload(const uint8_t* bytes,size_t len) {
    uint64_t h=0xcbf29ce484222325ull;
    for (size_t i=0;i<len;++i) h=(h^bytes[i])*0x100000001b3ull;
    return h;
}

struct QtpkView {
    char lang[8]{};
    const Letter* letterList{};
    uint32_t letterCount{};
    unsigned codes{}; // bytes 0x80 up to 0x80+codes are letters
    uint32_t flags{};
    uint32_t wordCount{};
    uint32_t dictBlockSize{};
    uint32_t dictBlockCount{};
    const uint8_t* dictData{};
    uint32_t dictDataSize{};
    const uint32_t* dictBlocks{};
    uint32_t revBlockSize{};
    uint32_t revBlockCount{};
    const uint8_t* revData{};
    uint32_t revDataSize{};
    const uint32_t* revBlocks{};
    uint32_t followCount{};
    const uint32_t* followHead{};
    const uint16_t* followLow{};
    const uint8_t* followRatio{};
    uint32_t confCount{};
    const QtpkConfusable* confusables{};
    uint32_t phoneticCount{};
    const QtpkPhonetic* phoneticIndex{};
    const char* shortForms{};

    bool valid() const { return dictData!=nullptr && dictBlocks!=nullptr && dictBlockCount>0; }

    // Everything the readers in engine.cpp rely on, so a damaged or hand-made file is refused instead of read out
    // of bounds. The hash only catches accidents: anyone can compute it, so it proves nothing about the maker.
    static constexpr size_t wordMost=32;
    bool more(uint8_t c) const { return c>=0x80 && c-0x80u<codes; }
    bool word(const uint8_t* s,size_t size) const {
        if (!size || size>wordMost) return false;
        for (size_t i=0;i<size;++i) if ((s[i]<'a' || s[i]>'z') && !more(s[i])) return false;
        return true;
    }
    // The code also names a file, so nothing but letters, digits and hyphens.
    static bool soundName(const char (&s)[8]) {
        if (!s[0] || s[7]) return false;
        for (unsigned i=0;i<7;++i) if (!((s[i]>='a' && s[i]<='z') || (s[i]>='A' && s[i]<='Z') || (s[i]>='0' && s[i]<='9') || s[i]=='-' || (!s[i] && !s[i+1]))) return false;
        return true;
    }
    // Real letters only, each once. The one entry for a plain letter is Turkish i with its own capital, last.
    static bool soundLetters(const Letter* list,uint32_t count) {
        for (uint32_t i=0;i<count;++i) {
            const auto& x=list[i];
            if (x.small<0x80 ? x.small!=u'i' || i+1<count || x.big<0x80 : !anyLetter(static_cast<char16_t>(x.small))) return false;
            if (x.big && (x.big==x.small || (x.big<0x80 ? x.big!=u'I' : !anyLetter(static_cast<char16_t>(x.big))))) return false;
            if (x.like && (x.like<'a' || x.like>'z')) return false;
            for (uint32_t j=0;j<i;++j) if (list[j].small==x.small || list[j].big==x.small || list[j].small==x.big || (x.big && list[j].big==x.big)) return false;
        }
        return true;
    }
    // What gets typed for the user: letters, spaces and apostrophes. Never Enter, Tab or anything else.
    bool plain(const uint8_t* s,size_t size) const {
        if (!size || size>wordMost) return false;
        for (size_t i=0;i<size;++i) if (!((s[i]>='a' && s[i]<='z') || (s[i]>='A' && s[i]<='Z') || s[i]==' ' || s[i]=='\'' || more(s[i]) || (s[i]==bigNext && i+1<size && more(s[i+1])))) return false;
        return true;
    }
    static bool rising(const uint32_t* offsets,uint32_t count,bool strict) {
        for (uint32_t i=0;i<count;++i) if (offsets[i]>offsets[i+1] || (strict && offsets[i]==offsets[i+1])) return false;
        return true;
    }
    static bool closed(const char* s,size_t room) { return s[0] && memchr(s,0,room); }
    bool soundWords() const {
        if (!rising(dictBlocks,dictBlockCount,true)) return false;
        uint64_t total=0;
        for (uint32_t b=0;b<dictBlockCount;++b) {
            const uint8_t* p=dictData+dictBlocks[b];
            const uint8_t* const end=dictData+dictBlocks[b+1];
            if (end-p<2 || end-p-2<p[1] || !word(p+2,p[1])) return false;
            size_t length=p[1];
            p+=2+length;
            uint32_t words=1;
            for (;p<end;++words) {
                if (end-p<2) return false;
                size_t keep=p[1]>>4,more=p[1]&15;
                p+=2;
                if (keep==15) { if (p==end) return false; keep=*p++; }
                if (more==15) { if (p==end) return false; more=*p++; }
                if (keep>length || keep+more>wordMost || static_cast<size_t>(end-p)<more || !word(p,more)) return false;
                p+=more;
                length=keep+more;
            }
            // The sound-alike index counts on full blocks.
            if (words>dictBlockSize || (b+1<dictBlockCount && words!=dictBlockSize)) return false;
            total+=words;
        }
        return total==wordCount;
    }
    bool soundReviewed() const {
        if (!revBlockCount) return true;
        if (!rising(revBlocks,revBlockCount,true)) return false;
        for (uint32_t b=0;b<revBlockCount;++b) {
            const uint8_t* p=revData+revBlocks[b];
            const uint8_t* const end=revData+revBlocks[b+1];
            size_t length=0;
            for (bool first=true;p<end;first=false) {
                const size_t head=*p++&127;
                size_t keep=0,more=head;
                if (!first) {
                    if (p==end) return false;
                    keep=head;
                    more=*p++;
                }
                if (keep>length || keep+more>wordMost || static_cast<size_t>(end-p)<more+1 || !word(p,more)) return false;
                p+=more;
                length=keep+more;
                const size_t fixed=*p++;
                if (static_cast<size_t>(end-p)<fixed || !plain(p,fixed)) return false;
                p+=fixed;
            }
        }
        return true;
    }
    // Zero-terminated words, ended by an empty one, all inside the file.
    bool soundShortForms(const uint8_t* p,const uint8_t* end) const {
        while (p<end && *p) {
            const auto* stop=static_cast<const uint8_t*>(memchr(p,0,static_cast<size_t>(end-p)));
            if (!stop || !word(p,static_cast<size_t>(stop-p))) return false;
            p=stop+1;
        }
        return p<end;
    }
    bool soundRest() const {
        if (followCount && !rising(followHead,65536,false)) return false;
        for (uint32_t i=0;i<confCount;++i) {
            const auto& c=confusables[i];
            if (!closed(c.typed,sizeof c.typed) || !word(reinterpret_cast<const uint8_t*>(c.typed),strlen(c.typed)) || !closed(c.alt,sizeof c.alt) || c.freq>127 ||
                !plain(reinterpret_cast<const uint8_t*>(c.alt),strlen(c.alt))) return false;
        }
        for (uint32_t i=0;i<phoneticCount;++i) if (phoneticIndex[i].word>=wordCount) return false;
        return true;
    }

    // Validates header, alignment, bounds and hash, then every table.
    bool mount(const void* data,size_t size) {
        *this={};
        if (!data || size<sizeof(QtpkHeader)) return false;
        const auto* base=static_cast<const uint8_t*>(data);
        QtpkHeader h{};
        memcpy(&h,base,sizeof h);
        if (memcmp(h.magic,qtpkMagic,4)!=0 || h.version!=qtpkVersion) return false;
        if (h.totalSize<sizeof(QtpkHeader) || h.totalSize>size) return false;
        if (!soundName(h.lang)) return false;
        if (qtpkHashPayload(base+sizeof(QtpkHeader),h.totalSize-sizeof(QtpkHeader))!=h.payloadHash) return false;

        const auto inRange=[&](uint32_t off,uint64_t bytes,uint32_t align) -> bool {
            if (bytes==0) return true;
            if (off<sizeof(QtpkHeader) || (align>1 && (off%align)!=0)) return false;
            return static_cast<uint64_t>(off)+bytes<=h.totalSize;
        };
        if (!h.dictBlockCount || !h.dictBlockSize || !h.dictDataSize) return false;
        if (!inRange(h.dictDataOff,h.dictDataSize,1)) return false;
        if (!inRange(h.dictBlocksOff,(static_cast<uint64_t>(h.dictBlockCount)+1)*4u,4)) return false;
        const auto* dBlocks=reinterpret_cast<const uint32_t*>(base+h.dictBlocksOff);
        if (dBlocks[0]!=0 || dBlocks[h.dictBlockCount]!=h.dictDataSize) return false;

        if (h.revBlockCount) {
            if (!h.revBlockSize || !h.revDataSize) return false;
            if (!inRange(h.revDataOff,h.revDataSize,1)) return false;
            if (!inRange(h.revBlocksOff,(static_cast<uint64_t>(h.revBlockCount)+1)*4u,4)) return false;
            const auto* rBlocks=reinterpret_cast<const uint32_t*>(base+h.revBlocksOff);
            if (rBlocks[0]!=0 || rBlocks[h.revBlockCount]!=h.revDataSize) return false;
        }
        if (h.followCount) {
            if (!inRange(h.followHeadOff,65537ull*4u,4)) return false;
            if (!inRange(h.followLowOff,static_cast<uint64_t>(h.followCount)*2u,2)) return false;
            if (!inRange(h.followRatioOff,h.followCount,1)) return false;
            const auto* fHead=reinterpret_cast<const uint32_t*>(base+h.followHeadOff);
            if (fHead[0]!=0 || fHead[65536]!=h.followCount) return false;
        }
        if (h.confCount && !inRange(h.confOff,static_cast<uint64_t>(h.confCount)*sizeof(QtpkConfusable),4)) return false;
        if (h.phoneticCount && !inRange(h.phoneticOff,static_cast<uint64_t>(h.phoneticCount)*sizeof(QtpkPhonetic),4)) return false;

        if (h.letterCount) {
            if (h.letterCount>Letters::most || !inRange(h.letterOff,static_cast<uint64_t>(h.letterCount)*sizeof(Letter),4)) return false;
            const auto* list=reinterpret_cast<const Letter*>(base+h.letterOff);
            if (!soundLetters(list,h.letterCount)) return false;
            letterList=list;
            letterCount=h.letterCount;
            codes=list[h.letterCount-1].small==u'i' ? h.letterCount-1 : h.letterCount;
        }
        memcpy(lang,h.lang,sizeof lang);
        flags=h.flags;
        wordCount=h.wordCount;
        dictBlockSize=h.dictBlockSize;
        dictBlockCount=h.dictBlockCount;
        dictData=base+h.dictDataOff;
        dictDataSize=h.dictDataSize;
        dictBlocks=dBlocks;
        if (h.revBlockCount) {
            revBlockSize=h.revBlockSize;
            revBlockCount=h.revBlockCount;
            revData=base+h.revDataOff;
            revDataSize=h.revDataSize;
            revBlocks=reinterpret_cast<const uint32_t*>(base+h.revBlocksOff);
        }
        if (h.followCount) {
            followCount=h.followCount;
            followHead=reinterpret_cast<const uint32_t*>(base+h.followHeadOff);
            followLow=reinterpret_cast<const uint16_t*>(base+h.followLowOff);
            followRatio=base+h.followRatioOff;
        }
        if (h.confCount) {
            confCount=h.confCount;
            confusables=reinterpret_cast<const QtpkConfusable*>(base+h.confOff);
        }
        if (h.phoneticCount) {
            phoneticCount=h.phoneticCount;
            phoneticIndex=reinterpret_cast<const QtpkPhonetic*>(base+h.phoneticOff);
        }
        if (h.shortFormsOff) {
            if (h.shortFormsOff<sizeof(QtpkHeader) || h.shortFormsOff>=h.totalSize || !soundShortForms(base+h.shortFormsOff,base+h.totalSize)) { *this={}; return false; }
            shortForms=reinterpret_cast<const char*>(base+h.shortFormsOff);
        }
        if (soundWords() && soundReviewed() && soundRest()) return true;
        *this={};
        return false;
    }
};

} // namespace quiet
