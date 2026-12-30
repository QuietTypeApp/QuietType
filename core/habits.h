#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "letters.h"

namespace quiet {
enum class Slip : unsigned char { swap, twice, miss, neighbor, sound, extra, stray, none };
inline constexpr unsigned slipKinds=7;

// Everything QuietType learns about one person: how often each kind of slip
// happens, and the words they told it to leave alone. No sentences, no history.
struct Habits {
    static constexpr unsigned capacity=500;
    uint32_t counts[slipKinds]{};
    char words[capacity][keyBytes]{}; // lower case, oldest first
    unsigned wordCount{};

    // Letters of any alphabet, so a saved word stays readable whichever language is active.
    static bool lower(const char16_t* s,size_t n,char (&out)[keyBytes]) {
        if (!n || n>32) return false;
        for (size_t i=0;i<n;++i) if (!anyLetter(s[i])) return false;
        return toKey(s,n,out,sizeof out)!=0;
    }
    int find(const char* w) const {
        for (unsigned i=0;i<wordCount;++i) if (!strcmp(words[i],w)) return static_cast<int>(i);
        return -1;
    }
    bool knows(const char16_t* s,size_t n) const {
        char w[keyBytes]{};
        return lower(s,n,w) && find(w)>=0;
    }
    void keep(const char16_t* s,size_t n) {
        char w[keyBytes]{};
        if (!lower(s,n,w) || find(w)>=0) return;
        if (wordCount==capacity) forget(0);
        memcpy(words[wordCount++],w,sizeof w);
    }
    void forget(unsigned i) {
        if (i>=wordCount) return;
        memmove(words[i],words[i+1],(wordCount-i-1)*sizeof *words);
        memset(words[--wordCount],0,sizeof *words);
    }
    void learn(Slip s) {
        if (s>=Slip::none) return;
        // Halve now and then so recent habits count more than old ones.
        if (++counts[static_cast<unsigned>(s)]>=400) for (auto& c : counts) c/=2;
    }
    // How much more or less likely each slip is for this person. Starts at 1 and
    // moves slowly: 300 imaginary average slips stand behind it. Faster
    // learning helped strong habits but cost average typists fixes (tests/habits.js).
    void weights(float (&out)[slipKinds]) const {
        static constexpr float usual[slipKinds]={.20f,.18f,.22f,.18f,.12f,.08f,.02f};
        float total=300;
        for (const auto c : counts) total+=static_cast<float>(c);
        for (unsigned i=0;i<slipKinds;++i) {
            const float w=(usual[i]*300+static_cast<float>(counts[i]))/total/usual[i];
            out[i]=w<.4f ? .4f : w>3 ? 3 : w;
        }
    }
};
}
