#pragma once
#include "text.h"
#include <stdint.h>
#include <string.h>

namespace quiet {
// RAM-only recurring typo suggestions for the current session. Never saved to disk;
// only lowercase non-dictionary typos manually repaired into real dictionary words are tracked.
struct Suggestions {
    static constexpr unsigned capacity=32;
    static constexpr uint8_t threshold=2;
    struct Entry {
        char from[keyBytes]{}; // UTF-8, like the user's own fixes
        char to[keyBytes]{};
        uint8_t count{};
        bool dismissed{};
        uint8_t language{};
    };
    Entry items[capacity]{};
    unsigned count{};

    void clear() { memset(this,0,sizeof *this); }

    int find(const char* from,int language=-1) const {
        for (unsigned i=0;i<count;++i) if ((language<0 || items[i].language==language) && !strcmp(items[i].from,from)) return static_cast<int>(i);
        return -1;
    }

    void record(const char* from,const char* to,uint8_t language=0) {
        if (!from || !to || !from[0] || !to[0] || !strcmp(from,to)) return;
        const int at=find(from,language);
        if (at>=0) {
            if (items[at].dismissed) return;
            if (!strcmp(items[at].to,to)) {
                if (items[at].count<99) ++items[at].count;
            } else {
                strncpy(items[at].to,to,keyBytes-1);
                items[at].to[keyBytes-1]=0;
                items[at].count=1;
            }
            return;
        }
        unsigned slot=count;
        if (slot==capacity) {
            // Evict oldest sub-threshold entry if possible; otherwise keep existing ready suggestions.
            slot=capacity;
            for (unsigned i=0;i<count;++i) if (items[i].count<threshold && !items[i].dismissed) { slot=i; break; }
            if (slot==capacity) return;
        } else ++count;
        items[slot]=Entry{};
        strncpy(items[slot].from,from,keyBytes-1);
        strncpy(items[slot].to,to,keyBytes-1);
        items[slot].count=1;
        items[slot].language=language;
    }

    void dismiss(const char* from,int language=-1) {
        const int at=find(from,language);
        if (at>=0) items[at].dismissed=true;
    }

    void remove(const char* from,int language=-1) {
        const int at=find(from,language);
        if (at<0) return;
        memmove(items+at,items+at+1,(count-static_cast<unsigned>(at)-1)*sizeof *items);
        memset(items+--count,0,sizeof *items);
    }

    unsigned readyCount() const {
        unsigned n=0;
        for (unsigned i=0;i<count;++i) if (!items[i].dismissed && items[i].count>=threshold) ++n;
        return n;
    }
};
}
