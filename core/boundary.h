#pragma once
#include "english.h"

namespace quiet {
struct Match {
    Decision decision{};
    size_t start{}, end{};
};

// Up to 32 letters, two punctuation marks, one preceding guard and a space.
// The caller separately checks the right edge and authorizes the field.
template<class Lookup>
inline Match completedWith(const char16_t* text,size_t n,bool atStart,Lookup lookup) noexcept {
    if (!text || n < 4 || n > 36 || text[n-1] != u' ') return {};
    size_t end = n-1;
    if (text[end-1] == u'"' || text[end-1] == u')' || text[end-1] == u'\u201d') --end;
    switch (text[end-1]) {
        case u'.': case u',': case u'!': case u'?': --end; break;
        default: break;
    }
    size_t start = end;
    while (start) {
        const auto c = text[start-1];
        if ((c < u'a' || c > u'z') && (c < u'A' || c > u'Z')) break;
        --start;
    }
    size_t guard = start;
    if (guard && (text[guard-1] == u'(' || text[guard-1] == u'"' || text[guard-1] == u'\u201c'))
        --guard;
    if (!guard && !atStart) return {};
    if (guard && text[guard-1] != u' ' && text[guard-1] != u'\r' &&
        text[guard-1] != u'\n' && text[guard-1] != u'\t') return {};
    const auto decision = lookup(text+start,end-start);
    return decision.rule ? Match{decision,start,end} : Match{};
}
inline Match completed(const char16_t* text,size_t n,bool atStart) noexcept {
    return completedWith(text,n,atStart,[](const char16_t* t,size_t len){ return english(t,len,false); });
}
}
