#pragma once
#include <stddef.h>

namespace quiet {
// Deterministic English phonetic skeleton (grapheme-to-phoneme normalizer).
// Maps sound-alike spellings ("fizishun" and "physician" -> "FSXN") to the same compact key.
// Lowercase ASCII letters only. Returns key length (0 on invalid input).
// With `vowels`, every spoken vowel group is kept as 'v' in its place. The plain key finds
// candidates, and this shape rejects words that only share consonants ("diffstat", "deficit").
template<bool vowels=false,size_t room=16>
inline size_t phoneticKey(const char* w,size_t n,char (&out)[room]) noexcept {
    if (!w || n<2) return 0;
    const auto isVowel=[](char c) { return c=='a' || c=='e' || c=='i' || c=='o' || c=='u' || c=='y'; };
    const auto front=[](char c) { return c=='e' || c=='i' || c=='y'; };
    size_t k=0;
    const auto emit=[&](char c) {
        if (k+1<room && (!k || out[k-1]!=c)) out[k++]=c;
    };

    size_t i=0;
    // Word-initial silent clusters.
    if (n>=2) {
        if ((w[0]=='k' && w[1]=='n') || (w[0]=='g' && w[1]=='n') || (w[0]=='p' && w[1]=='n')) { emit('N'); i=2; }
        else if ((w[0]=='w' && w[1]=='r') || (w[0]=='r' && w[1]=='h')) { emit('R'); i=2; }
        else if (w[0]=='p' && w[1]=='s') { emit('S'); i=2; }
        else if (w[0]=='p' && w[1]=='t') { emit('T'); i=2; }
        else if (w[0]=='w' && w[1]=='h') { emit('W'); i=2; }
        else if (w[0]=='x') { emit('S'); i=1; }
    }

    while (i<n && k+1<room) {
        const char c=w[i];
        const char next=i+1<n ? w[i+1] : 0;
        const char prev=i>0 ? w[i-1] : 0;

        // Multi-letter endings and clusters (longest match first).
        if (i+5<=n && c=='s' && next=='s' && w[i+2]=='i' && w[i+3]=='o' && w[i+4]=='n') {
            emit('X'); emit('N'); i+=5; continue;
        }
        if (i+4<=n && ((c=='t' || c=='s' || c=='c') && next=='i' && (w[i+2]=='o' || w[i+2]=='a') && w[i+3]=='n')) {
            emit('X'); emit('N'); i+=4; continue;
        }
        if (i+4<=n && c=='s' && next=='h' && (w[i+2]=='u' || w[i+2]=='o') && w[i+3]=='n') {
            emit('X'); emit('N'); i+=4; continue;
        }
        if (i+4<=n && c=='c' && next=='e' && w[i+2]=='a' && w[i+3]=='n') {
            emit('X'); emit('N'); i+=4; continue;
        }
        if (i+5<=n && (c=='t' || c=='c') && next=='i' && w[i+2]=='o' && w[i+3]=='u' && w[i+4]=='s') {
            emit('X'); emit('S'); i+=5; continue;
        }
        if (i+4<=n && c=='s' && next=='h' && w[i+2]=='u' && w[i+3]=='s') {
            emit('X'); emit('S'); i+=4; continue;
        }
        if (i+4<=n && (c=='o' || c=='a') && next=='u' && w[i+2]=='g' && w[i+3]=='h') {
            if constexpr (vowels) emit('v');
            // "enough", "tough", "rough", "cough", "laugh" -> F; "though", "through" -> silent.
            if (prev=='n' || prev=='t' || prev=='r' || prev=='c' || prev=='l') emit('F');
            i+=4; continue;
        }
        if (i+3<=n && c=='t' && next=='c' && w[i+2]=='h') { emit('X'); i+=3; continue; }
        if (i+3<=n && c=='s' && next=='c' && front(w[i+2])) { emit('S'); i+=2; continue; }
        if (i+3<=n && c=='d' && next=='g' && front(w[i+2])) { emit('J'); i+=2; continue; }
        if (i+2<=n && c=='p' && next=='h') { emit('F'); i+=2; continue; }
        if (i+2<=n && c=='s' && next=='h') { emit('X'); i+=2; continue; }
        if (i+2<=n && c=='t' && next=='h') { emit('0'); i+=2; continue; }
        if (i+2<=n && c=='c' && next=='h') { emit('X'); i+=2; continue; }
        if (i+2<=n && c=='c' && next=='k') { emit('K'); i+=2; continue; }
        if (i+2<=n && c=='q' && next=='u') { emit('K'); emit('W'); i+=2; continue; }
        if (i+2<=n && c=='g' && next=='h') {
            if (i==0) emit('G');
            // Otherwise silent (night, high, weight, though).
            i+=2; continue;
        }
        if (i+2<=n && c=='m' && next=='b' && i+2==n) { emit('M'); i+=2; continue; } // thumb, climb

        if constexpr (vowels) {
            const bool closing=n>2 && !isVowel(prev) && k>1; // after a consonant, later than the first sound
            if (c=='e' && i+1==n && closing) { ++i; continue; }                         // silent: "came"
            if (c=='l' && next=='e' && i+2==n && closing) { emit('v'); emit('L'); break; } // "-ble" is said "-bel"
        }
        if (isVowel(c)) {
            if constexpr (vowels) emit('v');
            else if (i==0) emit(c=='y' ? 'Y' : 'A');
            ++i; continue;
        }
        switch (c) {
            case 'b': emit('B'); break;
            case 'c': emit(front(next) ? 'S' : 'K'); break;
            case 'd': emit('D'); break;
            case 'f': emit('F'); break;
            case 'g': emit(front(next) ? 'J' : 'G'); break;
            case 'h': if (i==0 || (isVowel(next) && !isVowel(prev))) emit('H'); break;
            case 'j': emit('J'); break;
            case 'k': emit('K'); break;
            case 'l': emit('L'); break;
            case 'm': emit('M'); break;
            case 'n': emit('N'); break;
            case 'p': emit('P'); break;
            case 'q': emit('K'); break;
            case 'r': emit('R'); break;
            case 's': emit('S'); break;
            case 't': emit('T'); break;
            case 'v': emit('V'); break;
            case 'w': if (isVowel(next)) emit('W'); break;
            case 'x': emit('K'); emit('S'); break;
            case 'z': emit('S'); break;
            default: break;
        }
        ++i;
    }
    out[k]=0;
    return k;
}
}
