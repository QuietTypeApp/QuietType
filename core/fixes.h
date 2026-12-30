#pragma once
#include "habits.h"
#include <stdint.h>

namespace quiet {
// Corrections the user wrote down: 1 to 3 typed words, and what they should become.
struct Fixes {
    static constexpr unsigned capacity=200;
    static constexpr size_t fromMost=51;          // characters
    static constexpr size_t fromBytes=fromMost*3+1;
    struct Pair {
        char from[fromBytes]{}; // 1..3 lowercase words separated by single ASCII space, UTF-8
        char16_t to[65]{};   // 1..64 UTF-16 code units
        uint8_t words{};     // 1, 2, or 3
        uint8_t toLen{};
        bool hasUpper{};
        uint8_t pad{};
    };
    Pair pairs[capacity]{};
    unsigned count{};
    unsigned phraseCount{};

    static size_t length(const char16_t* s) { size_t n=0; while (s[n]) ++n; return n; }
    static bool isWordChar(char16_t c) { return anyLetter(c) || c==u'\'' || c==0x2019; }
    static bool isCapital(char16_t c) { return anyLetter(c) && anySmall(c)!=c; }

    // Normalizes 1..3 typed words into lowercase single-space form.
    static bool normalizeFrom(const char16_t* s,size_t n,char (&out)[fromBytes],uint8_t& wordCount) {
        char16_t text[fromMost+1]{};
        wordCount=0;
        size_t pos=0,i=0;
        while (i<n) {
            while (i<n && s[i]==u' ') ++i;
            if (i>=n) break;
            if (wordCount>=3) return false;
            if (wordCount>0) {
                if (pos>=fromMost) return false;
                text[pos++]=u' ';
            }
            size_t wlen=0;
            bool hasLetter=false;
            while (i<n && s[i]!=u' ') {
                const char16_t c=s[i++];
                if (!isWordChar(c)) return false;
                if (anyLetter(c)) hasLetter=true;
                if (wlen>=32 || pos>=fromMost) return false;
                text[pos++]=c;
                ++wlen;
            }
            if (!hasLetter) return false;
            ++wordCount;
        }
        if (!wordCount) return false;
        if (wordCount==1 && pos<2) return false; // single-word rules require >=2 chars
        return toKey(text,pos,out,sizeof out)!=0;
    }

    int find(const char* from) const {
        for (unsigned i=0;i<count;++i) if (!strcmp(pairs[i].from,from)) return static_cast<int>(i);
        return -1;
    }

    // The typed side is 1 to 3 words (letters/apostrophes) in any case. Adding it again replaces it.
    bool add(const char16_t* from,size_t n,const char16_t* to,size_t m) {
        Pair p{};
        if (!normalizeFrom(from,n,p.from,p.words) || !m || m>64 || to[0]==u' ' || to[m-1]==u' ') return false;
        for (size_t i=0;i<m;++i) {
            if (to[i]<u' ' || to[i]==0x7f) return false;
            p.to[i]=to[i];
            if (isCapital(to[i])) p.hasUpper=true;
        }
        p.toLen=static_cast<uint8_t>(m);
        int at=find(p.from);
        if (at<0) {
            if (count==capacity) return false;
            at=static_cast<int>(count++);
        } else if (pairs[at].words>1 && phraseCount) {
            --phraseCount;
        }
        pairs[at]=p;
        if (p.words>1) ++phraseCount;
        return true;
    }

    void remove(unsigned i) {
        if (i>=count) return;
        if (pairs[i].words>1 && phraseCount) --phraseCount;
        memmove(pairs+i,pairs+i+1,(count-i-1)*sizeof *pairs);
        memset(pairs+--count,0,sizeof *pairs);
    }

    // Writes the fix in the case of what was typed, unless it has capitals of its own. Shared with .qtpack rules.
    static void follow(const char16_t* typed,size_t typedLen,const char16_t* to,size_t toLen,bool hasUpper,char16_t (&out)[65]) {
        bool all=true;
        unsigned count=0; // a single capital starts a sentence, it does not shout
        for (size_t i=0;i<typedLen;++i) if (anyLetter(typed[i])) {
            ++count;
            if (!isCapital(typed[i])) all=false;
        }
        all=all && count>1;
        const bool title=typedLen && isCapital(typed[0]);
        for (size_t i=0;i<toLen;++i) out[i]=!hasUpper && (all || (!i && title)) ? anyBig(to[i]) : to[i];
        out[toLen]=0;
    }
    static size_t applyCase(const char16_t* typed,size_t typedLen,const Pair& p,char16_t (&out)[65]) {
        follow(typed,typedLen,p.to,p.toLen,p.hasUpper,out);
        return p.toLen;
    }

    // Single-word personal correction. Capitals follow the typed word unless user chose capitals.
    size_t apply(const char16_t* s,size_t n,char16_t (&out)[65]) const {
        if (!count || n<2 || n>32) return 0;
        char w[keyBytes]{};
        for (size_t i=0;i<n;++i) if (!isWordChar(s[i])) return 0;
        if (!toKey(s,n,w,sizeof w)) return 0;
        const int at=find(w);
        if (at<0 || pairs[at].words!=1) return 0;
        return applyCase(s,n,pairs[at],out);
    }

    // 2- or 3-word personal phrase correction (longest match: 3 words before 2 words).
    unsigned applyPhrase(const char* w2,const char* w1,const char* w0,
        const char16_t* w2Typed,size_t w2Len,const char16_t* w1Typed,size_t w1Len,
        char16_t (&out)[65],size_t& outLen) const {
        outLen=0;
        if (!phraseCount || !w0 || !w0[0]) return 0;
        char key[fromBytes]{};
        if (w2 && w2[0] && w1 && w1[0]) {
            const size_t l2=strlen(w2),l1=strlen(w1),l0=strlen(w0);
            if (l2+1+l1+1+l0<sizeof key) {
                memcpy(key,w2,l2); key[l2]=' ';
                memcpy(key+l2+1,w1,l1); key[l2+1+l1]=' ';
                memcpy(key+l2+1+l1+1,w0,l0+1);
                const int at=find(key);
                if (at>=0 && pairs[at].words==3) {
                    outLen=applyCase(w2Typed,w2Len,pairs[at],out);
                    return 3;
                }
            }
        }
        if (w1 && w1[0]) {
            const size_t l1=strlen(w1),l0=strlen(w0);
            if (l1+1+l0<sizeof key) {
                memcpy(key,w1,l1); key[l1]=' ';
                memcpy(key+l1+1,w0,l0+1);
                const int at=find(key);
                if (at>=0 && pairs[at].words==2) {
                    outLen=applyCase(w1Typed,w1Len,pairs[at],out);
                    return 2;
                }
            }
        }
        return 0;
    }
};
}
