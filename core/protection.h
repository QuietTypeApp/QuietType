#pragma once
#include <stdint.h>
#include <string.h>

namespace quiet {
// Borrowed storage must remain unchanged for the lifetime of the index.
// Missing or malformed dictionaries disable approximate edits.
class Protection {
    const char* pool{};
    const uint32_t* offsets{};
    unsigned count{};
public:
    bool load(char* text, size_t bytes, uint32_t* index, unsigned capacity) {
        *this = {};
        if (!text || !index || !bytes || bytes>UINT32_MAX || text[bytes-1]!='\n') return false;
        size_t start=0;
        unsigned n=0;
        for (size_t i=0;i<bytes;++i) {
            if (text[i]!='\n') {
                if (text[i]<'a' || text[i]>'z' || i-start>=32) return false;
                continue;
            }
            text[i]=0;
            if (start==i || n>=capacity || (n && strcmp(text+index[n-1],text+start)>=0))
                return false;
            index[n++]=static_cast<uint32_t>(start);
            start=i+1;
        }
        pool=text;
        offsets=index;
        count=n;
        return true;
    }
    bool blocks(const char* token) const {
        if (!count || !token) return true;
        unsigned lo=0,hi=count;
        while (lo<hi) {
            const auto mid=lo+(hi-lo)/2;
            const auto cmp=strcmp(pool+offsets[mid],token);
            if (!cmp) return true;
            if (cmp<0) lo=mid+1;
            else hi=mid;
        }
        return false;
    }
};
}
