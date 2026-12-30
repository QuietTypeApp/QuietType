#include "dictionary.h"
#include "rank.h"
namespace quiet {
namespace {
#include "dictionary.inc"

const char* entry(unsigned id) {
    const unsigned offset=offsets[id-1];
    return blocks[offset/2048]+offset%2048;
}
unsigned findWord(const char* key) {
    unsigned lo=1,hi=1+sizeof(offsets)/sizeof(*offsets);
    while (lo<hi) {
        unsigned mid=lo+(hi-lo)/2;
        const int cmp=strcmp(entry(mid)+1,key);
        if (!cmp) return mid;
        if (cmp<0) lo=mid+1;
        else hi=mid;
    }
    return 0;
}
}
Decision dictionary(const char16_t* token,size_t n) {
    if (!token || n<5 || n>32) return {};
    char word[33]{};
    for (size_t i=0;i<n;++i) {
        if (token[i]<u'a' || token[i]>u'z') return {};
        word[i]=static_cast<char>(token[i]);
    }
    if (findWord(word)) return {};
    Ranking rank;
    unsigned seen=0;
    bool conflict=false;
    enumerate(word,n,[&](const char* candidate,Edit edit){
        if (conflict) return;
        const unsigned id=findWord(candidate);
        if (!id) return;
        if (seen && seen!=id) { conflict=true; return; }
        seen=id;
        const int weight=entry(id)[0]-1;
        if (weight) rank.add(id,weight,edit);
    });
    const auto winner=rank.winner();
    if (!winner || conflict) return {};
    Decision result{};
    result.rule=dictionaryRule;
    const char* target=entry(winner)+1;
    while (*target) result.replacement[result.length++]=*target++;
    return result;
}
}
