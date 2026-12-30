#include "engine.h"
#include "phonetic.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace quiet {
namespace {
constexpr KeyLayout defaultLayout{};

// Membership filter so nearly all generated strings skip the binary search.
constexpr unsigned filterBits=1u<<23;
float frequency[128];
bool freqReady=false;
const BasePack* active=nullptr;
BasePack defaultPack{};

struct Hash { uint32_t a,b; };
Hash hash(const char* s,size_t n) {
    uint64_t h=0xcbf29ce484222325ull;
    for (size_t i=0;i<n;++i) h=(h^static_cast<unsigned char>(s[i]))*0x100000001b3ull;
    h^=h>>32;
    h*=0x9e3779b97f4a7c15ull;
    return {static_cast<uint32_t>(h>>41),static_cast<uint32_t>(h>>9)&(filterBits-1)};
}
bool maybe(Hash h) {
    const uint64_t* f=active->filter;
    return (f[h.a>>6]>>(h.a&63)&1) && (f[h.b>>6]>>(h.b&63)&1);
}
int cmpSlice(const uint8_t* a,size_t aLen,const char* b,size_t bLen) {
    const size_t m=aLen<bLen ? aLen : bLen;
    const int c=memcmp(a,b,m);
    return c ? c : (aLen<bLen ? -1 : aLen>bLen ? 1 : 0);
}
// Leading byte of the word in the language file, zero if unknown. Front-coded block binary search + LCP-accelerated L1 scan.
unsigned char findBase(const char* word,size_t n,Hash h) {
    if (!maybe(h)) return 0;
    const auto& v=active->view;
    unsigned lo=0,hi=v.dictBlockCount;
    while (lo<hi) {
        const unsigned mid=lo+(hi-lo)/2;
        const uint8_t* p=v.dictData+v.dictBlocks[mid];
        const int c=cmpSlice(p+2,p[1],word,n);
        if (c==0) return p[0];
        if (c<0) lo=mid+1;
        else hi=mid;
    }
    if (!lo) return 0;
    const unsigned b=lo-1;
    const uint8_t* p=v.dictData+v.dictBlocks[b];
    const uint8_t* end=v.dictData+v.dictBlocks[b+1];
    char cur[36];
    size_t curLen=p[1];
    memcpy(cur,p+2,curLen);
    p+=2+curLen;
    size_t lcp=0;
    while (lcp<curLen && lcp<n && cur[lcp]==word[lcp]) ++lcp;
    while (p<end) {
        const uint8_t code=*p++;
        const uint8_t packed=*p++;
        size_t pref=packed>>4,suf=packed&15;
        if (pref==15) pref=*p++;
        if (suf==15) suf=*p++;
        if (pref<lcp) return 0; // sorted: diverged earlier, so cur > word
        memcpy(cur+pref,p,suf);
        curLen=pref+suf;
        p+=suf;
        if (pref>lcp) continue; // still < word at position lcp
        while (lcp<curLen && lcp<n && cur[lcp]==word[lcp]) ++lcp;
        if (lcp==n && lcp==curLen) return code;
        if (lcp==n || (lcp<curLen && static_cast<unsigned char>(cur[lcp])>static_cast<unsigned char>(word[lcp]))) return 0;
    }
    return 0;
}
// Words of the active overlay packs, as the bytes of the active language. Checked before the language file.
// Every thread has its own: Settings tries corrections with other packs while the hook thread types.
struct Extras {
    const BasePack* language{};
    struct Entry { char word[33]; unsigned char code; };
    static constexpr unsigned most=16384,places=1u<<16;
    Entry* list{};
    uint16_t* at{};          // open addressing, entry number + 1
    uint64_t seen[places/64]{};
    unsigned count{};
    uint32_t id{};
    unsigned char find(const char* w,size_t n,Hash h) const {
        const unsigned bit=h.a&(places-1);
        if (!(seen[bit>>6]>>(bit&63)&1)) return 0;
        for (unsigned i=h.b&(places-1);at[i];i=(i+1)&(places-1)) {
            const auto& e=list[at[i]-1];
            if (!memcmp(e.word,w,n) && !e.word[n]) return e.code;
        }
        return 0;
    }
    void clear() {
        free(list); free(at);
        list=nullptr; at=nullptr;
        memset(seen,0,sizeof seen);
        count=0; id=0;
    }
};
thread_local Extras extras;
unsigned char find(const char* word,size_t n) {
    if (!active || !active->ready()) return 0;
    const Hash h=hash(word,n);
    if (extras.count) if (const auto code=extras.find(word,n,h)) return code;
    return findBase(word,n,h);
}
void decodeDictWord(uint32_t idx,char (&out)[36],size_t& outLen,unsigned char& outCode) {
    const auto& v=active->view;
    const unsigned b=idx/v.dictBlockSize;
    const unsigned want=idx%v.dictBlockSize;
    const uint8_t* p=v.dictData+v.dictBlocks[b];
    outCode=p[0];
    outLen=p[1];
    memcpy(out,p+2,outLen);
    p+=2+outLen;
    for (unsigned k=0;k<want;++k) {
        outCode=*p++;
        const uint8_t packed=*p++;
        size_t pref=packed>>4,suf=packed&15;
        if (pref==15) pref=*p++;
        if (suf==15) suf=*p++;
        memcpy(out+pref,p,suf);
        outLen=pref+suf;
        p+=suf;
    }
    out[outLen]=0;
}
bool findReviewed(const char* word,size_t n,char (&fixedOut)[36],unsigned char& kindOut) {
    if (!active || !active->view.revBlockCount) return false;
    const auto& v=active->view;
    unsigned lo=0,hi=v.revBlockCount;
    while (lo<hi) {
        const unsigned mid=lo+(hi-lo)/2;
        const uint8_t* p=v.revData+v.revBlocks[mid];
        const size_t tLen=p[0]&127;
        const int c=cmpSlice(p+1,tLen,word,n);
        if (c==0) {
            kindOut=p[0]>>7;
            const size_t fLen=p[1+tLen];
            memcpy(fixedOut,p+2+tLen,fLen);
            fixedOut[fLen]=0;
            return true;
        }
        if (c<0) lo=mid+1;
        else hi=mid;
    }
    if (!lo) return false;
    const unsigned b=lo-1;
    const uint8_t* p=v.revData+v.revBlocks[b];
    const uint8_t* end=v.revData+v.revBlocks[b+1];
    char cur[36];
    size_t curLen=p[0]&127;
    memcpy(cur,p+1,curLen);
    p+=1+curLen;
    p+=1+*p; // skip word 0 replacement
    size_t lcp=0;
    while (lcp<curLen && lcp<n && cur[lcp]==word[lcp]) ++lcp;
    while (p<end) {
        const uint8_t tag=*p++;
        const size_t pref=tag&127;
        const size_t suf=*p++;
        if (pref<lcp) return false;
        memcpy(cur+pref,p,suf);
        curLen=pref+suf;
        p+=suf;
        const size_t fLen=*p++;
        if (pref==lcp) {
            while (lcp<curLen && lcp<n && cur[lcp]==word[lcp]) ++lcp;
            if (lcp==n && lcp==curLen) {
                kindOut=tag>>7;
                memcpy(fixedOut,p,fLen);
                fixedOut[fLen]=0;
                return true;
            }
            if (lcp==n || (lcp<curLen && static_cast<unsigned char>(cur[lcp])>static_cast<unsigned char>(word[lcp]))) return false;
        }
        p+=fLen;
    }
    return false;
}

// How much likelier word is right after previous (and/or before next) than anywhere else. 1 when unknown.
class Context {
    uint32_t base{};
    float other=1;
    bool known=false;
    const char* after{};
    uint32_t wide{}; // the two words before
    bool threes=false,two=false;
    static uint32_t mix(uint32_t h,const char* s) { for (;*s;++s) h=(h^static_cast<unsigned char>(*s))*0x01000193u; return h; }
    static unsigned char ratio(uint32_t h) {
        if (!active || !active->view.followCount) return 0;
        const auto& v=active->view;
        h^=h>>15; h*=0x85ebca6bu; h^=h>>13;
        const uint16_t low=static_cast<uint16_t>(h);
        unsigned lo=v.followHead[h>>16],hi=v.followHead[(h>>16)+1];
        while (lo<hi) {
            const unsigned mid=lo+(hi-lo)/2;
            const uint16_t x=v.followLow[mid];
            if (x==low) return v.followRatio[mid];
            if (x<low) lo=mid+1; else hi=mid;
        }
        return 0;
    }
    static float value(unsigned char code) {
        float v=1;
        for (int i=code-128;i>0;--i) v*=1.0905077f; // eighth root of two
        for (int i=code-128;i<0;++i) v/=1.0905077f;
        return v;
    }
    // The table also holds groups of three, as how many times likelier than the pair alone says. They only ever
    // strengthen a match: a group nobody counted says nothing.
    static float more(uint32_t h) { const auto c=ratio(h); return c>128 ? value(c) : 1; }
public:
    explicit Context(const char* previous,const char* next=nullptr,const char* before=nullptr,bool groups=false) {
        if (previous && *previous) {
            base=mix(mix(0x811c9dc5u,previous)," ");
            if (const auto c=ratio(base)) { other=value(c); known=true; }
        }
        if (next && *next) after=next;
        threes=groups && known;
        if (threes && before && *before) { wide=mix(mix(mix(mix(0x811c9dc5u,before)," "),previous)," "); two=true; }
    }
    bool any() const { return known || after!=nullptr; }
    bool hasLeft() const { return known; }
    bool hasRight() const { return after!=nullptr; }
    float leftOf(const char* word) const { return two ? pairLeft(word)*more(mix(wide,word)) : pairLeft(word); }
    float rightOf(const char* word) const { return threes && after ? pairRight(word)*more(mix(mix(mix(base,word)," "),after)) : pairRight(word); }
    // Two words in the place of one ("was agreat"): each group of three they make with a neighbour.
    float groupsOf(const char* a,const char* b) const {
        if (after && !strcmp(b,after)) return 1; // "ina a car" is "in", not "in a a"
        float f=threes ? more(mix(mix(mix(base,a)," "),b)) : 1;
        if (after) f*=more(mix(mix(mix(mix(mix(0x811c9dc5u,a)," "),b)," "),after));
        return f;
    }
    float pairLeft(const char* word) const {
        if (!known) return 1;
        const auto c=ratio(mix(base,word));
        if (c) return value(c);
#ifndef QT_PACK_PLAIN
        // The table never counted this added word, so it cannot say that the word is unusual here.
        const size_t n=extras.count ? strlen(word) : 0;
        if (n && extras.find(word,n,hash(word,n)) && !ratio(mix(mix(0x811c9dc5u,word)," "))) return 1;
#endif
        return other;
    }
    // By Bayes' rule P(next|word)/P(next) == P(word|next)/P(word), so the same table works backward.
    float pairRight(const char* word) const {
        if (!after) return 1;
        const uint32_t row=mix(mix(0x811c9dc5u,word)," ");
        const auto back=ratio(row);
        if (!back) return 1;
        const auto c=ratio(mix(row,after));
        return value(c ? c : back);
    }
    // The same, but 0 unless this very pair is in the table.
    float pairOf(const char* word) const {
        const auto c=known ? ratio(mix(base,word)) : 0;
        return c ? value(static_cast<unsigned char>(c)) : 0;
    }
    float of(const char* word) const { return leftOf(word)*rightOf(word); }
};

bool vowel(char c) { c=letters.bare(c); return c=='a' || c=='e' || c=='i' || c=='o' || c=='u' || c=='y'; }
bool soundsLike(char a,char b) {
    if ((vowel(a) && vowel(b)) || letters.bare(a)==letters.bare(b)) return true;
    const auto pair=[&](char p,char q){ return (a==p && b==q) || (a==q && b==p); };
    return pair('c','s') || pair('c','k') || pair('s','z') || pair('g','j') || pair('d','t') || pair('m','n');
}

// Relative likelihood of each slip at or after position from.
// Calls visit(word,length,position,kind).
constexpr float baseCost[slipKinds]={1.f,1.f,.5f,.4f,.25f,.3f,.04f};
template<class Visit>
void slips(const char* w,size_t n,bool likelyOnly,size_t from,const KeyLayout& keys,Visit visit) {
    char b[36];
    memcpy(b,w,n);
    b[n]=0;
    for (size_t i=from;i<n;++i) {
        if (i+1<n && w[i]!=w[i+1]) {
            b[i]=w[i+1]; b[i+1]=w[i];
            visit(b,n,i,Slip::swap);
            b[i+1]=w[i+1];
        }
        for (unsigned k=0;k<letters.size();++k) if (const char c=letters.at(k);c!=w[i]) {
            const Slip kind=keys.adjacent(c,w[i]) ? Slip::neighbor : soundsLike(c,w[i]) ? Slip::sound : Slip::stray;
            if (likelyOnly && kind==Slip::stray) continue;
            b[i]=c;
            visit(b,n,i,kind);
        }
        b[i]=w[i];
    }
    for (size_t i=from;i<n;++i) {
        if (i && w[i]==w[i-1]) continue; // same result as the previous removal
        const bool twice=i+1<n && w[i]==w[i+1];
        const bool fat=(i && keys.adjacent(w[i],w[i-1])) || (i+1<n && keys.adjacent(w[i],w[i+1]));
        if (likelyOnly && !twice && !fat) continue;
        memcpy(b,w,i);
        memcpy(b+i,w+i+1,n-i);
        b[n-1]=0;
        visit(b,n-1,i,twice ? Slip::twice : fat ? Slip::extra : Slip::stray);
    }
    if (n>=32) return;
    memcpy(b,w,from);
    memcpy(b+from+1,w+from,n-from);
    b[n+1]=0;
    for (size_t i=from;i<=n;++i) {
        for (unsigned k=0;k<letters.size();++k) {
            const char c=letters.at(k);
            if (i && c==w[i-1]) continue; // covered by the previous position
            b[i]=c;
            visit(b,n+1,i,i<n && c==w[i] ? Slip::twice : Slip::miss);
        }
        if (i<n) b[i]=w[i];
    }
}

struct Best {
    char word[36]{};
    float score{},total{},fit=1,fitLeft=1,fitRight=1;
    const Context& context;
    explicit Best(const Context& c) : context(c) {}
    struct Seen { uint32_t key; float score; } seen[64]{};
    unsigned count{},real{}; // real: how many of them are dictionary words
    void add(const char* w,size_t n,unsigned char code,float cost) {
        const float fl=context.leftOf(w),fr=context.rightOf(w),f=fl*fr,s=cost*frequency[code&127]*f;
        const uint32_t key=hash(w,n).a*31u+hash(w,n).b;
        for (unsigned i=0;i<count;++i) if (seen[i].key==key) {
            if (s<=seen[i].score) return;
            total+=s-seen[i].score;
            seen[i].score=s;
            take(w,n,s,code,f,fl,fr);
            return;
        }
        if (count<64) seen[count++]={key,s};
        if (code&128) ++real;
        total+=s;
        take(w,n,s,code,f,fl,fr);
    }
    // "arrent" is "arent" with a slip, so "aren't". The code is that of "arent", which people type far more often than
    // the edited text behind the word list shows. The pairs never count what comes before such a word.
    void addShort(const char* w,size_t n,unsigned char code,float cost) {
        const float fr=context.rightOf(w),s=cost*20*frequency[code&127]*fr;
        const uint32_t key=hash(w,n).a*31u+hash(w,n).b;
        float before=0;
        for (unsigned i=0;i<count;++i) if (seen[i].key==key) { before=seen[i].score; if (s<=before) return; seen[i].score=s; }
        if (!before && count<64) seen[count++]={key,s};
        total+=s-before;
        take(w,n,s,128|2,fr,1,fr);
    }
    void take(const char* w,size_t n,float s,unsigned char code,float f,float fl,float fr) {
        if (s<=score) return;
        score=s;
        fit=f;
        fitLeft=fl;
        fitRight=fr;
        // Only real dictionary words with a known frequency may be typed for you.
        if ((code&128) && (code&127)>1) { memcpy(word,w,n); word[n]=0; }
        else word[0]=0;
    }
};

// Where the rows of a word begin, or the number of rows.
size_t firstConfusable(const char* w) {
    const auto* conf=active->view.confusables;
    size_t lo=0,hi=active->view.confCount;
    while (lo<hi) {
        const size_t mid=(lo+hi)/2;
        if (strcmp(conf[mid].typed,w)<0) lo=mid+1; else hi=mid;
    }
    return lo;
}

// Curated real-word confusion check ("come form" -> "come from", "their going" -> "they're going").
// Requires overwhelming context evidence and never swaps mid-sentence without seeing the next word.
const char* confusableMatch(const char* w,unsigned char self,bool title,Care care,const Context& context,const Policy& pol) {
    if (!pol.confusables || !context.any() || pol.prevNumber || (title && !pol.sentenceStart)) return nullptr;
    // Wait for the next word unless this word already ends the clause/line (Enter or punctuation).
    if (!context.hasRight() && !pol.clauseEnd) return nullptr;
    if (!active || !active->view.confCount) return nullptr;
    const auto* conf=active->view.confusables;
    const size_t total=active->view.confCount;
    const size_t lo=firstConfusable(w);
    if (lo==total || strcmp(conf[lo].typed,w)!=0) return nullptr;

    const float selfLeft=context.leftOf(w),selfRight=context.rightOf(w);
    const float selfFit=selfLeft*selfRight;
    const float selfScore=frequency[self&127]*selfFit;
    const bool both=context.hasLeft() && context.hasRight();
    if (selfFit>(both ? 0.6f : 0.55f)) return nullptr;

    const char* bestAlt=nullptr;
    float bestScore=0,secondScore=0,bestFit=0;
    for (size_t i=lo;i<total && strcmp(conf[i].typed,w)==0;++i) {
        const char* alt=conf[i].alt;
        if (conf[i].freq<2) continue; // besideMatch
        const float aL=context.leftOf(alt),aR=context.rightOf(alt);
        if ((context.hasLeft() && aL<0.7f) || (context.hasRight() && aR<0.7f)) continue;
        const float aFit=aL*aR;
        const float aScore=frequency[conf[i].freq]*aFit;
        if (aScore>bestScore) { secondScore=bestScore; bestScore=aScore; bestFit=aFit; bestAlt=alt; }
        else if (aScore>secondScore) secondScore=aScore;
    }
    if (!bestAlt || (secondScore>0 && bestScore<10.f*secondScore)) return nullptr;
    if (bestFit<(both ? 8.f : 10.f)) return nullptr;
    const float minScore=both
        ? (care==Care::strict ? 150.f : care==Care::balanced ? 60.f : 35.f)
        : (care==Care::strict ? 400.f : care==Care::balanced ? 150.f : 80.f);
    const float minFit=both
        ? (care==Care::strict ? 35.f : care==Care::balanced ? 20.f : 12.f)
        : (care==Care::strict ? 80.f : care==Care::balanced ? 50.f : 30.f);
    if (bestScore<minScore*selfScore || bestFit<minFit*selfFit) return nullptr;
    return bestAlt;
}

// The language's own rules for one word beside another: "will yo" is "will you", "wat is" is "what is" (neighbours.tsv).
// They sit among the confusables as "neighbour correction", with 0 or 1 where the others have their frequency.
const char* besideMatch(const char* w,const char* previous,const char* next,const Context& context,const Policy& pol) {
    if (!pol.confusables || !active) return nullptr;
    const auto* conf=active->view.confusables;
    for (size_t i=firstConfusable(w);i<active->view.confCount && !strcmp(conf[i].typed,w);++i) {
        if (conf[i].freq>1) continue;
        const char* beside=conf[i].freq ? next : previous;
        const char* fixed=strchr(conf[i].alt,' ');
        if (!beside || !fixed || strlen(beside)!=static_cast<size_t>(fixed-conf[i].alt) || strncmp(beside,conf[i].alt,strlen(beside))) continue;
        // Judged by the word after it: the one before must not rule it out ("the wat is", "angkor wat is").
        if (conf[i].freq && previous && *previous && (!context.hasLeft() || context.leftOf(fixed+1)<.055f)) continue;
        return fixed+1;
    }
    return nullptr;
}

// "a u turn", "the u shape": a letter, not "you".
bool afterArticle(const char* previous) {
    static const char* const before[]={"a","an","the","my","your","his","our","their"};
    for (const char* x : before) if (previous && !strcmp(x,previous)) return true;
    return false;
}

// A word that hardly fits its neighbours, one slip away from one that does: a real word ("some od the", "we wold like")
// or two or three letters that say too little on their own ("wait fo me", "he wa here").
// People write unusual but correct things all the time, so the evidence has to be overwhelming.
bool neighbourMatch(const char* w,size_t n,unsigned char self,bool title,Care care,const Context& context,const Policy& pol,char (&out)[36]) {
    if (!engineRules(qtpkRealWords) || !pol.confusables || !context.any() || pol.prevNumber || n<2 || (title && !pol.sentenceStart)) return false;
    // Wait for the next word unless this word already ends the clause/line (Enter or punctuation).
    if (!context.hasRight() && !pol.clauseEnd) return false;
    // How much likelier the other word must be, and how much of all explanations it must hold ("tha" is "the" or "that").
    const bool real=self&128;
    const float margin=real ? 250000.f : 3000.f,share=real ? .8f : .97f,least=1e-6f;
    // The end of "we'll" or "you've", or left out of the dictionary on purpose.
    if (!real && (!strcmp(w,"ll") || !strcmp(w,"ve") || !strcmp(w,"ass"))) return false;
    const KeyLayout& keys=pol.layout ? *pol.layout : defaultLayout;
    Best best(context);
    slips(w,n,false,0,keys,[&](const char* s,size_t m,size_t at,Slip kind) {
        if (!m || (m==1 && *s!='a' && *s!='i')) return;
        // "practising" and "practicing", "realise" and "realize" are the same word in another country.
        if (kind==Slip::sound && (w[at]=='s' || s[at]=='s') && (w[at]=='c' || w[at]=='z' || s[at]=='c' || s[at]=='z')) return;
        const auto code=find(s,m);
        if ((code&128) && frequency[code&127]>=least) best.add(s,m,code,baseCost[static_cast<unsigned>(kind)]);
    });
    const float own=self ? frequency[self&127] : 1e-8f,need=margin*(care==Care::strict ? 2.f : care==Care::balanced ? 1.f : .5f);
    if (!best.word[0] || best.score<share*best.total || best.score<need*own*context.of(w)) return false;
    memcpy(out,best.word,sizeof out);
    return true;
}

// The small words that glue themselves to a neighbour when Space is missed.
// Of the margins tried, 10 is the lowest that split none of the 20,000 ordinary slips in tests/engine.js. 30 leaves room.
constexpr float splitMargin=30;
bool everyday(const char* w) {
    static const char* const list[]={"i","you","he","she","it","we","they","me","him","her","us","them","my","your","his","its","our","their",
        "this","that","these","those","the","a","an","of","in","to","for","on","at","by","with","from","as","is","are","was","were","be","been","am",
        "do","does","did","have","has","had","will","would","can","could","should","must","may","not","and","or","but","if","so","than","then",
        "when","what","where","who","how","why","which","there","here","all","any","some","no","one","more","out","up","about","into","over",
        "just","like","get","got","go","going","want","need","know","think","make","let","see","too","very","because","after","before"};
    for (const char* x : list) if (!strcmp(x,w)) return true;
    return false;
}

// Code words made of two everyday words.
bool codeWord(const char* w) {
    static const char* const code[]={"todo","init","typeof","sizeof","instanceof","thead","tbody","foreach","forall","whois","onload","onchange",
        "onclick","onerror","oninput","onopen","onclose","onmessage","onstart","onstop","isset","isin","notin","goto","async","dotall"};
    for (const char* x : code) if (!strcmp(x,w)) return true;
    return false;
}

// Missing space ("ifyou" -> "if you"). Both halves must be real words and the exact pair well known, one of them
// an everyday word, and the pair far more common than the glued word is as a name or term of its own ("macos").
// rival is the weight of every one-word explanation: "canno" is "cannot", not "can no".
bool splitMatch(const char* w,size_t n,unsigned char self,Care care,float rival,char (&out)[36]) {
    if (!engineRules(qtpkSplit) || n<4 || n>30) return false;
    if (codeWord(w)) return false;
    float best=0,second=0;
    size_t at=0;
    for (size_t i=1;i<n;++i) {
        if ((i==1 && w[0]!='i' && w[0]!='a') || (i==n-1 && w[i]!='a')) continue;
        char a[33]{};
        memcpy(a,w,i);
        const char* b=w+i;
        const auto ca=find(a,i),cb=find(b,n-i);
        if ((i>1 && !(ca&128)) || (i<n-1 && !(cb&128))) continue;
        const float s=frequency[ca&127]*frequency[cb&127]*Context(a).pairOf(b);
        if (s>best) { second=best; best=s; at=i; }
        else if (s>second) second=s;
    }
    const float least=care==Care::strict ? 1e-5f : 1e-6f,own=care==Care::strict ? 1000.f : care==Care::balanced ? 300.f : 100.f;
    if (best<least || best<10*second || best<own*(self ? frequency[self&127] : 0) || best<splitMargin*rival) return false;
    memcpy(out,w,at);
    out[at]=0;
    // "startin" is "starting", not "start in".
    if (!everyday(out) && (!everyday(w+at) || !strcmp(w+at,"in"))) return false;
    if (at==1 && out[0]=='i') out[0]='I';
    out[at]=' ';
    memcpy(out+at+1,w+at,n-at+1);
    return true;
}

// The same slip, weighed against every one-word explanation with the words around it. That is the only way to tell
// "froma friend" (from a) from "froma a friend" (from), so a word that ends in "a" waits for the next one.
// rest is what every one-word explanation weighs, with words people are known to write ("avery") counted five times.
// Fitted on the missed spaces and letter slips of 80,000 typists and checked on 80,000 others.
enum class Glue : unsigned char { no, wait, yes };
constexpr float missedSpace=30;  // against the letter slips in baseCost
constexpr float glueMargin=100;  // for two words without a lone "a": "shesaid"
Glue glueMatch(const char* w,size_t n,Care care,float rest,const Context& context,const char* next,const Policy& pol,char (&out)[36]) {
    if (!engineRules(qtpkSplit) || n<3 || n>30 || codeWord(w)) return Glue::no;
    const float sharp=care==Care::strict ? 3.f : 1.f; // no lower on Eager: "ina" would always be "in a"
    const Context right(nullptr,next);
    float best=0,total=0;
    size_t at=0;
    for (size_t i=1;i<n;++i) {
        if ((i==1 && w[0]!='a' && w[0]!='i') || (i==n-1 && w[i]!='a')) continue;
        char a[33]{};
        memcpy(a,w,i);
        const char* b=w+i;
        const auto ca=find(a,i),cb=find(b,n-i);
        if ((i>1 && !(ca&128)) || (i<n-1 && !(cb&128)) || (!everyday(a) && !everyday(b))) continue;
        if (!strcmp(b,"in")) { // "wantin" is "wanting"
            char g[36]{};
            memcpy(g,w,n);
            g[n]='g';
            if (!everyday(a) || (find(g,n+1)&128)) continue;
        }
        const float s=missedSpace*frequency[ca&127]*context.leftOf(a)*frequency[cb&127]*Context(a).leftOf(b)*right.rightOf(b)*context.groupsOf(a,b);
        total+=s;
        if (s>best) { best=s; at=i; }
    }
    if (!at) return Glue::no;
    const bool last=at==n-1,lone=last || (at==1 && w[0]=='a');
    if (last && !context.hasRight()) return !pol.clauseEnd && best>.1f*rest ? Glue::wait : Glue::no;
    // "aused" on its own is "a used" or "caused". The next word may still tell.
    if (best<=(!lone ? glueMargin : context.any() ? 1.f : 10.f)*sharp*rest || best<=.8f*total) return Glue::no;
    memcpy(out,w,at);
    if (at==1 && out[0]=='i') out[0]='I';
    out[at]=' ';
    memcpy(out+at+1,w+at,n-at+1);
    return Glue::yes;
}

// How well a string stands on its own: as the word it is, as something people write, or as one slip of another word.
// On the scale of the weights in engine(), where a word typed right counts twenty times its frequency.
// beside: how well a word goes with the other half, so "thatt he" stays "that he" and is not "that the".
template<class Beside>
float standing(const char* w,size_t n,const KeyLayout& keys,Beside beside) {
    const unsigned char self=find(w,n);
    float sum=(self ? 20*frequency[self&127] : 0)+6e-9f;
    if (n>2 && !(self&128)) slips(w,n,false,0,keys,[&](const char* s,size_t m,size_t,Slip kind) {
        if (m>1) if (const auto code=find(s,m)) sum+=baseCost[static_cast<unsigned>(kind)]*frequency[code&127]*beside(s);
    });
    return sum;
}

uint32_t phoneticHash(const char* s,size_t n) {
    uint32_t h=0x811c9dc5u;
    for (size_t i=0;i<n;++i) h=(h^static_cast<unsigned char>(s[i]))*0x01000193u;
    h^=h>>15; h*=0x85ebca6bu; h^=h>>13;
    return h;
}

// Letters added, dropped, changed or swapped with a neighbour to get from one word to the other.
unsigned letterEdits(const char* a,size_t n,const char* b,size_t m) {
    unsigned row[3][37]{};
    for (size_t j=0;j<=m;++j) row[0][j]=static_cast<unsigned>(j);
    for (size_t i=1;i<=n;++i) {
        unsigned* now=row[i%3];
        const unsigned* last=row[(i+2)%3];
        const unsigned* older=row[(i+1)%3];
        now[0]=static_cast<unsigned>(i);
        for (size_t j=1;j<=m;++j) {
            unsigned best=last[j-1]+(a[i-1]!=b[j-1]);
            if (last[j]+1<best) best=last[j]+1;
            if (now[j-1]+1<best) best=now[j-1]+1;
            if (i>1 && j>1 && a[i-1]==b[j-2] && a[i-2]==b[j-1] && older[j-2]+1<best) best=older[j-2]+1;
            now[j]=best;
        }
    }
    return row[n%3][m];
}

// Sound-alike fallback ("fizishun" -> "physician") when normal 1-2 edit slips found nothing.
// Requires >=6 letters, >=4 phonetic symbols, unseen in the wild, and dominant frequency.
bool phoneticMatch(const char* w,size_t n,Care care,const Context& context,const Policy& pol,char (&bestWord)[36]) {
    bestWord[0]=0;
    if (!engineRules(qtpkSound) || !active->view.phoneticCount || !pol.phonetic || n<6) return false;
    char pk[16]{};
    const size_t pkLen=phoneticKey(w,n,pk);
    if (pkLen<4) return false;
    const uint32_t h=phoneticHash(pk,pkLen);
    const auto* phon=active->view.phoneticIndex;
    const size_t total=active->view.phoneticCount;
    size_t lo=0,hi=total;
    while (lo<hi) {
        const size_t mid=(lo+hi)/2;
        if (phon[mid].key<h) lo=mid+1; else hi=mid;
    }
    if (lo==total || phon[lo].key!=h) return false;

    char shape[32]{};
    const size_t shapeLen=phoneticKey<true>(w,n,shape);
    float bestScore=0,bestFreq=0,sumScore=0;
    for (size_t i=lo;i<total && phon[i].key==h;++i) {
        char cand[36];
        size_t cLen=0;
        unsigned char code=0;
        decodeDictWord(phon[i].word,cand,cLen,code);
        const size_t diff=cLen>n ? cLen-n : n-cLen;
        if (diff>3) continue;
        char cpk[16]{};
        if (phoneticKey(cand,cLen,cpk)!=pkLen || memcmp(pk,cpk,pkLen)!=0) continue;
        char cshape[32]{};
        const bool sameVowels=phoneticKey<true>(cand,cLen,cshape)==shapeLen && !memcmp(shape,cshape,shapeLen);
        // A vowel too many or too few is fine when the spelling is close ("sumtimes", "helecopeter").
        if (!sameVowels && letterEdits(w,n,cand,cLen)*10>3*(n>cLen ? n : cLen)) continue;
        // Never just cut a piece off: "uninterpreted" and "objectsize" are words of their own.
        if (n>=cLen+2 && (!memcmp(w,cand,cLen) || !memcmp(w+n-cLen,cand,cLen))) continue;
        const float freq=frequency[code&127];
        const float s=freq*context.of(cand);
        sumScore+=s;
        if (s>bestScore) { bestScore=s; bestFreq=freq; memcpy(bestWord,cand,cLen+1); }
    }
    // Check unigram commonness against bestFreq so an unseen preceding word ("or fizishun")
    // doesn't drag a common word below the threshold via bigram backoff.
    if (!bestWord[0] || bestFreq<2e-6f) return false;
    const float need=care==Care::strict ? .95f : care==Care::balanced ? .90f : .80f;
    return bestScore>=need*sumScore;
}
}

void engineStart() {
    if (freqReady) return;
    float f=1e-8f; // bucket 799..793
    const float step=1.1748976f; // 7 centibels
    frequency[1]=3e-9f;
    for (unsigned i=2;i<128;++i) { frequency[i]=f; f*=step; }
    freqReady=true;
}

bool BasePack::load(const void* data,size_t size) {
    unload();
    engineStart();
    if (!view.mount(data,size)) return false;
    filter=static_cast<uint64_t*>(calloc(filterBits/64,sizeof(uint64_t)));
    if (!filter) { view={}; return false; }
    auto mark=[&](const char* s,size_t len) {
        const Hash h=hash(s,len);
        filter[h.a>>6]|=1ull<<(h.a&63);
        filter[h.b>>6]|=1ull<<(h.b&63);
    };
    for (unsigned b=0;b<view.dictBlockCount;++b) {
        const uint8_t* p=view.dictData+view.dictBlocks[b];
        const uint8_t* end=view.dictData+view.dictBlocks[b+1];
        char cur[36];
        size_t curLen=p[1];
        memcpy(cur,p+2,curLen);
        p+=2+curLen;
        mark(cur,curLen);
        while (p<end) {
            ++p; // skip code
            const uint8_t packed=*p++;
            size_t pref=packed>>4,suf=packed&15;
            if (pref==15) pref=*p++;
            if (suf==15) suf=*p++;
            memcpy(cur+pref,p,suf);
            curLen=pref+suf;
            p+=suf;
            mark(cur,curLen);
        }
    }
    return true;
}

void BasePack::unload() {
    free(filter);
    filter=nullptr;
    view={};
}

void engineUse(const BasePack* pack) {
    engineStart();
    active=(pack && pack->ready()) ? pack : nullptr;
    extras.clear();
    letters.use(active ? active->view.letterList : nullptr,active ? active->view.letterCount : 0);
}

void engineWords(const PackWords& words) {
    if (words.id==extras.id && extras.language==active) return; // stored in the letters of that language
    extras.clear();
    extras.id=words.id;
    extras.language=active;
    if (!words.count || !engineReady()) return;
    extras.list=static_cast<Extras::Entry*>(calloc(words.count<Extras::most ? words.count : Extras::most,sizeof(Extras::Entry)));
    extras.at=static_cast<uint16_t*>(calloc(Extras::places,sizeof(uint16_t)));
    if (!extras.list || !extras.at) { extras.clear(); extras.id=words.id; return; }
    // About once in 3 million, 200,000 and 20,000 words.
    static constexpr unsigned char codes[]={41,23,41,55};
    for (unsigned i=0;i<words.count && extras.count<Extras::most;++i) {
        char16_t text[33]{};
        size_t n=0;
        auto& e=extras.list[extras.count];
        // A word with letters this language does not have cannot be typed in it.
        if (!fromKey(words.list[i].word,strlen(words.list[i].word),text,32,n) || !toCodes(text,n,e.word)) { e=Extras::Entry{}; continue; }
        const Hash h=hash(e.word,n);
        unsigned char code=codes[static_cast<unsigned>(words.list[i].level)&3];
        const unsigned char base=findBase(e.word,n,h)&127;
        if (words.list[i].level==Common::usual && base>code) code=base;
        e.code=static_cast<unsigned char>(128|code);
        const unsigned bit=h.a&(Extras::places-1);
        extras.seen[bit>>6]|=1ull<<(bit&63);
        unsigned at=h.b&(Extras::places-1);
        while (extras.at[at]) at=(at+1)&(Extras::places-1);
        extras.at[at]=static_cast<uint16_t>(++extras.count);
    }
}

bool packWord(const char16_t* s,size_t n) {
    char w[33]{};
    return extras.count && toCodes(s,n,w) && extras.find(w,n,hash(w,n));
}

bool engineMount(const void* data,size_t size) {
    if (!defaultPack.load(data,size)) return false;
    engineUse(&defaultPack);
    return true;
}

bool engineReady() { return active && active->ready(); }
bool engineRules(uint32_t rule) { return engineReady() && (active->view.flags&rule); }
bool shortForm(const char* word) {
    if (!engineReady()) return false;
    for (const char* s=active->view.shortForms;s && *s;s+=strlen(s)+1) if (!strcmp(s,word)) return true;
    return false;
}
const char* engineLang() { return engineReady() ? active->view.lang : ""; }

unsigned guesses(const char* w,size_t n,const Habits* habits,const char* previous,const Policy* policy,char (&out)[guessMost][36]) {
    if (!engineReady() || !w || n<2 || n>30) return 0;
    unsigned count=0;
    const auto offer=[&](const char* s) {
        if (count==guessMost || !*s || strlen(s)>35 || !strcmp(s,w)) return;
        for (unsigned i=0;i<count;++i) if (!strcmp(out[i],s)) return;
        strcpy(out[count++],s);
    };
    // First whatever normal typing would have done at its boldest.
    Policy pol=policy ? *policy : Policy{};
    pol.slang=pol.confusables=pol.phonetic=pol.sentenceStart=pol.clauseEnd=true;
    char16_t wide[33]{};
    for (size_t i=0;i<n;++i) wide[i]=letters.small(w[i]);
    const auto sure=engine(wide,n,Care::eager,habits,previous,nullptr,&pol);
    if (sure.rule && sure.length<36) {
        char s[36]{};
        toBytes(sure.replacement,sure.length,s,sizeof s);
        offer(s);
    }
    // Then every word one or two slips away, by how likely the slip and how common the word is.
    const Context context(previous);
    struct { char word[36]; float score; } top[guessMost]{};
    float cost[slipKinds],mine[slipKinds];
    memcpy(cost,baseCost,sizeof cost);
    if (habits) { habits->weights(mine); for (unsigned i=0;i<slipKinds;++i) cost[i]*=mine[i]; }
    const auto consider=[&](const char* s,size_t m,float c) {
        const auto code=find(s,m);
        if (!(code&128) || (code&127)<2 || (m==n && !memcmp(s,w,n))) return;
        const float score=c*frequency[code&127]*context.leftOf(s);
        unsigned at=guessMost;
        for (unsigned i=0;i<guessMost;++i) if (top[i].word[0] && !strcmp(top[i].word,s)) { if (score<=top[i].score) return; at=i; }
        if (at==guessMost) { if (score<=top[guessMost-1].score) return; at=guessMost-1; }
        for (;at && top[at-1].score<score;--at) top[at]=top[at-1];
        memcpy(top[at].word,s,m); top[at].word[m]=0; top[at].score=score;
    };
    const KeyLayout& keys=pol.layout ? *pol.layout : defaultLayout;
    slips(w,n,false,0,keys,[&](const char* s,size_t m,size_t,Slip kind) { if (m>1) consider(s,m,cost[static_cast<unsigned>(kind)]); });
    if (n>=5) slips(w,n,true,0,keys,[&](const char* s,size_t m,size_t at,Slip first) {
        char inner[36];
        memcpy(inner,s,m+1);
        slips(inner,m,true,at<m ? at : m,keys,[&](const char* t,size_t k,size_t,Slip kind) {
            if (k>2) consider(t,k,cost[static_cast<unsigned>(first)]*cost[static_cast<unsigned>(kind)]*.02f);
        });
    });
    char sound[36]{};
    const bool heard=phoneticMatch(w,n,Care::eager,context,pol,sound);
    if (top[0].word[0]) offer(top[0].word);
    if (heard) offer(sound);
    // A guess thousands of times less likely than the best one only wastes a press.
    for (const auto& t : top) if (t.word[0] && t.score>top[0].score*.0002f) offer(t.word);
    return count;
}

Respaced respace(const char16_t* s,size_t n,const char16_t* t,size_t m,const char* previous,const KeyLayout* layout) {
    Respaced out{};
    char a[33]{},b[33]{};
    if (!engineRules(qtpkSplit) || !n || !m || n+m>30 || !toCodes(s,n,a) || !toCodes(t,m,b)) return out;
    char all[36]{};
    memcpy(all,a,n);
    memcpy(all+n,b,m);
    const size_t len=n+m;
    const Context left(previous);
    constexpr float moved=.003f,inside=.001f; // how often a space lands there, against not at all
    float best=0,second=0;
    size_t at=0;
    const auto weigh=[&](float score,size_t place) {
        if (score>best) { second=best; best=score; at=place; }
        else if (score>second) second=score;
    };
    for (size_t i=n-1;i<=n+1;i+=2) {
        if (!i || i==len) continue;
        char x[36]{};
        memcpy(x,all,i);
        const char* y=all+i;
        const auto cx=find(x,i),cy=find(y,len-i);
        if (!(cx&128) || !(cy&128) || (i==1 && *x!='a' && *x!='i') || (i==len-1 && *y!='a' && *y!='i')) continue;
        weigh(moved*400*frequency[cx&127]*frequency[cy&127]*Context(x).pairOf(y)*left.leftOf(x),i);
    }
    const auto ca=find(a,n),cb=find(b,m);
    // "we ll", "system s" and "i m" lack an apostrophe, not a stray space.
    bool tail=false;
    if (engineRules(qtpkEnglishWords) && (ca&128)) {
        static const char* const ends[]={"ll","re","ve","s","m","d"};
        for (unsigned i=0;i<6;++i) tail=tail || (!strcmp(ends[i],b) && (n>1 ? i<4 : *a=='i' && i!=3));
    }
    if (const auto c=find(all,len);(c&128) && !tail) weigh(inside*400*frequency[c&127]*left.leftOf(all),len);
    if (best<=0 || best<10*second) return out;
    const KeyLayout& keys=layout ? *layout : defaultLayout;
    out.real=(ca&128) && (cb&128);
    const Context after(a);
    const float stay=standing(a,n,keys,[&](const char* s) { return (cb&128) ? Context(s).leftOf(b)*left.leftOf(s) : 1.f; })*
        standing(b,m,keys,[&](const char* s) { return (ca&128) ? after.leftOf(s) : 1.f; })*
        (out.real ? after.leftOf(b)*left.leftOf(a) : 1);
    out.sure=best/stay;
    out.joined=at==len;
    memcpy(out.text,all,at);
    if (!out.joined) { out.text[at]=' '; memcpy(out.text+at+1,all+at,len-at); }
    return out;
}

bool dictionaryWord(const char16_t* s,size_t n) {
    char w[33]{};
    return engineReady() && toCodes(s,n,w) && (find(w,n)&128);
}

bool everydayWord(const char16_t* s,size_t n) {
    char w[33]{};
    if (!engineReady() || !toCodes(s,n,w)) return false;
    const unsigned char code=find(w,n);
    return (code&128) && frequency[code&127]>3e-6f; // seen more than about once in 300,000 words
}

bool likelyRepair(const char16_t* from,size_t n,const char16_t* to,size_t m) {
    char a[33]{},b[33]{};
    if (!engineReady() || !toCodes(from,n,a) || !toCodes(to,m,b)) return false;
    const unsigned char typed=find(a,n),meant=find(b,m);
    if (!(meant&128)) return false;
    // "hist" is a word, but "this" is thousands of times more common. "cat" to "hat" is a change of mind.
    return !(typed&128) || (!everydayWord(from,n) && frequency[meant&127]>=100*frequency[typed&127]);
}

// Which single slip turned the start of the meant word into what was first typed.
// The typo may stop early, because people often notice before finishing the word.
Slip classify(const char16_t* typed,size_t n,const char16_t* meant,size_t m) {
    char a[33]{},b[33]{};
    if (n<2 || !toCodes(typed,n,a) || !toCodes(meant,m,b)) return Slip::none;
    if (n<=m && !memcmp(a,b,n)) return Slip::none; // only stopped early, nothing wrong
    Slip best=Slip::none;
    float cost=0;
    slips(a,n,false,0,defaultLayout,[&](const char* s,size_t k,size_t,Slip kind) {
        if (k>m || memcmp(s,b,k)) return;
        const float c=baseCost[static_cast<unsigned>(kind)];
        if (c>cost) { cost=c; best=kind; }
    });
    return best;
}

namespace {
// "arent" and "theyre": a contraction that only lacks its apostrophe.
bool contraction(const char* s,size_t n,char (&full)[36]) {
    if (n<4 || !engineRules(qtpkEnglishWords)) return false;
    const char a=s[n-2],b=s[n-1];
    if (!((a=='n' && b=='t') || (b=='e' && (a=='v' || a=='r')) || (a=='l' && b=='l'))) return false;
    unsigned char kind=0;
    const char* cut=findReviewed(s,n,full,kind) && !kind ? strchr(full,'\'') : nullptr;
    const size_t at=cut ? static_cast<size_t>(cut-full) : 0;
    return cut && strlen(full)==n+1 && !memcmp(full,s,at) && !strcmp(cut+1,s+at);
}
Decision decideWord(const char16_t* token,size_t n,Care care,const Habits* habits,const char* previous,const char* next,const Policy* policy,const char* before,bool mayWait) {
    if (!engineReady() || !token || !n || n>30) return {};
    const Policy pol=policy ? *policy : Policy{};
    char w[33]{};
    const bool title=isBig(token[0]);
    for (size_t i=0;i<n;++i) {
        if (!isSmall(token[i]) && (i || !title)) return {};
        w[i]=letters.code(token[i]);
    }
    Decision out{};
    const auto answer=[&](const char* s) {
        out.rule=engineRule;
        out.length=toText(s,out.replacement);
        if (title) out.replacement[0]=toBig(out.replacement[0]);
        return out;
    };
    if (extras.count && extras.find(w,n,hash(w,n))) return out;
    // A lone or two-letter abbreviation with a capital is more likely an initial or state code,
    // except at the start of a sentence ("Wy is" -> "Why is", while "WY" stays ALL-CAPS and mid-sentence "Wy" stays alone)
    // or when only an apostrophe is missing ("Im").
    {
        char revFixed[36]{};
        unsigned char revKind=0;
        if (findReviewed(w,n,revFixed,revKind) && (n>2 || !title || (n==2 && (pol.sentenceStart || (!revKind && strchr(revFixed,'\''))))) && (revKind!=1 || (pol.slang && (n>1 || !afterArticle(previous))))) return answer(revFixed);
    }
    const unsigned char self=find(w,n);
    const Context context(previous,next,before,n>1); // one letter is too often an initial
    if (const char* fixed=title ? nullptr : besideMatch(w,previous,next,context,pol)) return answer(fixed);
    if (self&128) {
        if (const char* alt=confusableMatch(w,self,title,care,context,pol)) return answer(alt);
        char fitting[36]{};
        if (neighbourMatch(w,n,self,title,care,context,pol,fitting)) return answer(fitting);
        return {};
    }
    // Single-letter slips ("about m house" -> "my", "about m and" -> "me", "going t the" -> "to", "one o the" -> "of"):
    // never touch real 1-letter words ("a", "i"), numbers ("5 m"), or capitalized initials; both sides must not reject.
    if (n==1) {
        if (title || w[0]=='a' || w[0]=='i' || pol.prevNumber || !context.hasLeft() || !context.hasRight()) return {};
        Best best(context);
        // Only one inserted letter (a missing second letter in a 2-letter function word).
        char b[4]{w[0],0,0,0};
        for (unsigned k=0;k<letters.size();++k) {
            const char c=letters.at(k);
            b[0]=w[0]; b[1]=c;
            if (const auto code=find(b,2); code&128) best.add(b,2,code,baseCost[static_cast<unsigned>(Slip::miss)]);
            if (c!=w[0]) {
                b[0]=c; b[1]=w[0];
                if (const auto code=find(b,2); code&128) best.add(b,2,code,baseCost[static_cast<unsigned>(Slip::miss)]);
            }
        }
        // Neither side may look unnatural (backoff is ~0.05), combined lift must be clearly positive, and winner must dominate (~9:1).
        if (!best.word[0] || best.fitLeft<0.6f || best.fitRight<0.6f || best.fit<1.8f) return {};
        if (best.score<0.90f*best.total) return {};
        return answer(best.word);
    }
    // Short words get one more chance, judged by both neighbours.
    const auto leave=[&]() -> Decision {
        char fitting[36]{};
        if (n<4 && neighbourMatch(w,n,self,title,care,context,pol,fitting)) return answer(fitting);
        return {};
    };
    // Two-letter nonwords ("wy is" / "Wy is" -> "why"): require context and a clear missing-letter/swap match.
    if (n==2) {
        if (pol.prevNumber || !context.any()) return {};
        if (title && !pol.sentenceStart) return {}; // mid-sentence capital is likely an initial or state code
    }
    // Three letters say too little on their own.
    if (n==3 && (title || !context.any())) return leave();

    // "You meant exactly this." Common misspellings are themselves common in the wild,
    // so sightings outside the dictionary count as evidence, not as proof.
#ifndef QT_FIT
#define QT_FIT 3.f
#endif
#ifndef QT_SLIP
#define QT_SLIP .05f
#endif
    // A capital usually marks a name, so there the bar is far higher (eased at sentence start when right context confirms a nonword).
    const float slipRate=title ? (pol.sentenceStart && context.hasRight() ? .05f : .002f) : QT_SLIP;
    float meant=(self ? frequency[self&127]/slipRate : 0)+6e-9f;
    // Personal habits may tip a string nobody writes. A word seen in the wild is
    // always judged neutrally, so learning never makes us bolder about real words.
    float cost[slipKinds];
    memcpy(cost,baseCost,sizeof cost);
    if (habits && !self) {
        float w[slipKinds];
        habits->weights(w);
        for (unsigned i=0;i<slipKinds;++i) cost[i]*=w[i];
    }
    const KeyLayout& keys=pol.layout ? *pol.layout : defaultLayout;
    Best best(context);
    slips(w,n,false,0,keys,[&](const char* s,size_t m,size_t,Slip kind) {
        if (m<2) return;
        const auto code=find(s,m);
        if (code) best.add(s,m,code,cost[static_cast<unsigned>(kind)]);
        char full[36]{};
        // "donot" lacks a space.
        if (n>3 && (!title || pol.sentenceStart) && strcmp(w+n-3,"not") && contraction(s,m,full)) best.addShort(full,strlen(full),code,cost[static_cast<unsigned>(kind)]);
    });
    // Two slips in one longer word, only when a single slip explains nothing.
    if (n>=7 && best.score<1e-8f && !self) {
        constexpr float second=.02f;
        slips(w,n,true,0,keys,[&](const char* s,size_t m,size_t at,Slip first) {
            char inner[36];
            memcpy(inner,s,m+1);
            slips(inner,m,true,at<m ? at : m,keys,[&](const char* t,size_t k,size_t,Slip kind) {
                const auto code=find(t,k);
                if ((code&127)>1) best.add(t,k,code,cost[static_cast<unsigned>(first)]*cost[static_cast<unsigned>(kind)]*second);
            });
        });
    }
    // Calibrated for English only. Count distinct dictionary candidates across both searches.
    if (!self && !title && n>=8 && best.real==1 && engineRules(qtpkEnglishWords)) meant=2e-10f;
    float need=care==Care::strict ? .98f : care==Care::balanced ? .95f : .88f;
    if (title) need=1-(1-need)*.4f; // could be a name
    if (n<=4) need=1-(1-need)*.5f;
    // Context picks between corrections. It never makes a string that people really
    // write, such as a name, look more like a typo (except strong right context at sentence start for 2-letter slips like "Wy is").
    const bool allowSentenceStartBoost=n==2 && title && pol.sentenceStart && context.hasRight() && best.fitRight>=2.5f;
    const float kept=self && best.fit>1 && !allowSentenceStartBoost ? meant*best.fit : meant;
#ifndef QT_SURE
#define QT_SURE .7f
#endif
    if (context.any()) need=1-(1-need)*QT_SURE; // context decides more, so ask for more
    if (!title || pol.sentenceStart) {
        char apart[36]{};
        const Glue glue=glueMatch(w,n,care,best.total+5*kept,context,next,pol,apart);
        if (glue==Glue::yes) return answer(apart);
        if (glue==Glue::wait && mayWait) return {};
        // It waited for nothing ("froma a friend"): what it would have been without waiting.
        if (context.hasRight() && w[n-1]=='a')
            if (const auto d=decideWord(token,n,care,habits,previous,nullptr,policy,before,false);d.rule) return d;
    }
    if (!best.word[0] || best.score<need*(best.total+kept)) {
        char apart[36]{};
        if ((!title || pol.sentenceStart) && splitMatch(w,n,self,care,best.total,apart)) return answer(apart);
        if (!title && !self && !best.word[0]) {
            char sound[36]{};
            if (phoneticMatch(w,n,care,context,pol,sound)) return answer(sound);
        }
        return leave();
    }
    if (n==3 && best.fit<QT_FIT) return leave();
    if (n==2 && best.fit<2.5f) return leave();
    // Dropping the g is a choice: "lookin", "nothin".
    if (engineRules(qtpkDroppedG) && self && w[n-1]=='n' && w[n-2]=='i' && !strncmp(best.word,w,n) && !strcmp(best.word+n,"g")) return {};
    return answer(best.word);
}
}

Decision engine(const char16_t* token,size_t n,Care care,const Habits* habits,const char* previous,const char* next,const Policy* policy,const char* before) {
    return decideWord(token,n,care,habits,previous,next,policy,before,true);
}
}
