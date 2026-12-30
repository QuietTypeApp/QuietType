#pragma once
#include <stddef.h>
#include <string.h>

namespace quiet {
enum class Edit { swap, repeat, insert, erase, replace };

// All edits are one operation on a lowercase ASCII token. The callback must
// consume the temporary string immediately. Repeated letters can yield duplicates.
template<class Visit>
void enumerate(const char* word, size_t n, Visit visit) {
    if (n < 5 || n > 32) return;
    char buf[34]{};
    memcpy(buf,word,n);
    for (size_t i=0;i<n;++i) {
        if (i+1<n && word[i]!=word[i+1]) {
            buf[i]=word[i+1]; buf[i+1]=word[i];
            visit(buf,Edit::swap);
            buf[i+1]=word[i+1];
        }
        for (char c='a';c<='z';++c) if (c!=word[i]) {
            buf[i]=c;
            visit(buf,Edit::replace);
        }
        buf[i]=word[i];
        memcpy(buf+i,word+i+1,n-i);
        const bool repeated=(i && word[i]==word[i-1]) || word[i]==word[i+1];
        visit(buf,repeated ? Edit::repeat : Edit::erase);
        memcpy(buf+i,word+i,n-i+1);
    }
    if (n==32) return;
    for (size_t i=0;i<=n;++i) {
        memcpy(buf+i+1,word+i,n-i+1);
        for (char c='a';c<='z';++c) {
            buf[i]=c;
            visit(buf,Edit::insert);
        }
        buf[i]=word[i];
    }
}
}
