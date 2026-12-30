#pragma once
#include "session.h"

// Notepad++, Notepad3, SciTE and other programs built on the Scintilla editor do not show their text to
// Windows, but the editor answers simple numbered questions: where is the caret, which character is at a position.
namespace quiet {
constexpr unsigned sciCharAt=2007,sciCaret=2008,sciCodePage=2137,sciSelections=2570,sciNothingSelected=2650;

// True only if the caret follows exactly this word with a boundary on both sides.
// Ask is bool(unsigned message,size_t position,size_t& answer), false when the editor did not answer.
// Reads the word, one character on each side and, only when a capital may be due, the few letters before it.
template<class Ask>
bool scintillaProof(Ask ask,const char16_t* claim,size_t length,bool capital,bool& definitive,bool& first,bool& stop) {
    definitive=first=stop=false;
    size_t carets{},nothing{},caret{};
    if (!length || !ask(sciSelections,0,carets) || !ask(sciNothingSelected,0,nothing) || !ask(sciCaret,0,caret)) return false;
    if (carets!=1 || !nothing) { definitive=true; return false; }
    // The editor counts bytes. Letters outside ASCII are only followed in UTF-8 files, the default everywhere.
    const auto unicode=[&] { size_t page{}; return ask(sciCodePage,0,page) && page==65001; };
    char bytes[80*3+1]{};
    size_t size=0,last=1; // last: bytes of the last letter
    for (size_t i=0;i<length;++i) {
        const char16_t c=claim[i];
        last=c<0x80 ? 1 : c<0x800 ? 2 : 3;
        if (size+last>=sizeof bytes) return false;
        if (last==1) bytes[size]=static_cast<char>(c);
        else {
            if (last==3) bytes[size]=static_cast<char>(0xe0|(c>>12));
            bytes[size+last-2]=static_cast<char>(last==3 ? 0x80|((c>>6)&63) : 0xc0|(c>>6));
            bytes[size+last-1]=static_cast<char>(0x80|(c&63));
        }
        size+=last;
    }
    if (size!=length && !unicode()) { definitive=true; return false; }
    if (caret<size) return false; // the last keystroke may still be in the app's queue
    bool answered=true;
    const auto at=[&](size_t position) {
        size_t c{};
        if (answered) answered=ask(sciCharAt,position,c);
        return static_cast<char16_t>(c&0xff);
    };
    const auto gap=[](char16_t c) { return !c || c==u' ' || c==u'\t' || c==u'\r' || c==u'\n'; };
    const size_t start=caret-size;
    size_t same=0;
    while (same<size && answered && at(start+same)==static_cast<unsigned char>(bytes[same])) ++same;
    if (!answered) return false;
    if (same<size) {
        definitive=!(length>=2 && at(caret-1)==static_cast<unsigned char>(bytes[size-last-1])); // otherwise the last letter may still be arriving
        if (!answered) definitive=false;
        return false;
    }
    const char16_t left=start ? at(start-1) : u'\n',right=at(caret); // 0 at the end of the text
    if (!answered) return false;
    definitive=true;
    for (auto& c : bytes) *const_cast<volatile char*>(&c)=0;
    if (!gap(left) || !gap(right)) return false;
    first=left==u'\r' || left==u'\n';
    if (capital && !first) {
        constexpr size_t look=24;
        char raw[look]{};
        char16_t text[look]{};
        size_t from=look;
        bool plain=true;
        while (from && start>look-from) {
            const char16_t c=at(start-1-(look-from));
            if (c==u'\r' || c==u'\n') break;
            raw[--from]=static_cast<char>(c);
            plain=plain && c<128;
        }
        size_t count=0;
        if (plain || !unicode()) for (size_t i=from;i<look;++i) text[count++]=static_cast<unsigned char>(raw[i])<128 ? static_cast<char16_t>(raw[i]) : u'\xfffd';
        else {
            while (from<look && (raw[from]&0xc0)==0x80) ++from; // the view starts inside a letter
            if (!fromKey(raw+from,look-from,text,look,count)) count=0;
        }
        stop=answered && Session::endsWithSentence(text,count);
        for (auto& c : text) *const_cast<volatile char16_t*>(&c)=0;
        for (auto& c : raw) *const_cast<volatile char*>(&c)=0;
    }
    return true;
}
}
