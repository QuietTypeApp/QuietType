#pragma once
#include "session.h"

// Some apps show their text only through IAccessible2, the standard screen readers use. The app hands over
// the paragraph the caret is in; whether the word may be touched is decided here.
namespace quiet {
// True only if the caret follows exactly this word with a boundary on both sides.
// Before: the text up to the caret. Start: it begins where the object's text begins. Block: the object is a whole
// paragraph, not a piece of a longer line, such as a link. After: the character behind the caret, 0 at the end.
inline bool textProof(const char16_t* before,size_t n,bool start,bool block,char16_t after,const char16_t* claim,size_t length,bool capital,bool& definitive,bool& first,bool& stop) {
    definitive=first=stop=false;
    if (!length || n<length) return false; // the last keystroke may still be in the app's queue
    const size_t at=n-length;
    if (memcmp(before+at,claim,length*sizeof *claim)) return false;
    definitive=true;
    const auto line=[](char16_t c) { return c==u'\r' || c==u'\n' || c==0x2028; };
    // Not 0xfffc: a link or a picture stands behind it, and a link may end in a letter.
    const auto gap=[&](char16_t c) { return line(c) || c==u' ' || c==u'\t' || c==0xa0; };
    if (at ? !gap(before[at-1]) : !(start && block)) return false;
    if (after ? !gap(after) : !block) return false;
    first=!at || line(before[at-1]);
    stop=capital && !first && Session::endsWithSentence(before,at);
    return true;
}
}
