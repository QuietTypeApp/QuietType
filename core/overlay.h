#pragma once
#include "engine.h"
#include "fixes.h"
#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace quiet {

// Data-only overlay packs (.qtpack). No scripts, no DLLs, no regexes, no STL.
// Compiled once on load into an immutable CompiledOverlay with small Bloom filters
// so Alt-Tab is a single pointer swap and hot-path misses cost ~2 ns.

struct OverlayFlags {
    int8_t slang=-1;       // -1 inherit, 0 off, 1 on
    int8_t confusables=-1; // -1 inherit, 0 off, 1 on
    int8_t phonetic=-1;    // -1 inherit, 0 off, 1 on
    int8_t capitals=-1;    // -1 inherit, 0 off, 1 on (first word of a sentence, message or line)
    int8_t delayed=-1;     // -1 inherit, 0 off, 1 on (1-word-late edits)
    int8_t care=-1;        // -1 inherit, 0 strict, 1 balanced, 2 eager
};

struct OverlayReplace {
    char from[Fixes::fromBytes]{}; // 1..3 lowercase words separated by single ASCII space, UTF-8
    char16_t to[65]{};     // single-line replacement, 1..64 UTF-16 code units
    uint8_t words{};       // 1, 2, or 3
    uint8_t toLen{};
    uint16_t tailOffset{}; // byte offset in `from` where the last word starts
    bool hasUpper{};       // true if `to` has explicit uppercase letters
    unsigned order{};      // place in the stack while compiling: the first of several equal ones wins
};

struct OverlayAudit {
    bool ok=true;
    unsigned errorLine{};
    char error[96]{};
    unsigned protectCount{};
    unsigned wordCount{};
    unsigned replaceCount{};
    unsigned phraseCount{};
    unsigned flagsChanged{};
    unsigned realWordRewrites{};
    unsigned urlOrPathRewrites{};
    unsigned cycleCount{};
    char sampleRealWords[5][keyBytes]{};
    unsigned sampleRealCount{};
};

// Whether something written for one language belongs in another: "uz" also fits "uz-Latn", "es" never fits "en".
inline bool speaks(const char* written,const char* active) {
    if (!written || !*written || !strcmp(written,"*")) return true;
    const size_t a=strlen(written),b=strlen(active),n=a<b ? a : b;
    return !_strnicmp(written,active,n) && (a==b || (a<b ? active : written)[n]=='-');
}

struct OverlayPack {
    static constexpr size_t maxFileBytes=256*1024;
    static constexpr unsigned maxProtect=4096;
    static constexpr unsigned maxReplace=2048;
    static constexpr unsigned maxWords=16384;

    char id[48]{};
    char name[64]{};
    char version[24]{};
    char language[16]{};
    OverlayFlags flags{};

    char (*protects)[keyBytes]{};
    unsigned protectCount{};
    unsigned protectCap{};

    OverlayReplace* replaces{};
    unsigned replaceCount{};
    unsigned replaceCap{};

    PackWord* words{};
    unsigned wordCount{};
    unsigned wordCap{};

    OverlayPack()=default;
    ~OverlayPack() { clear(); }
    OverlayPack(const OverlayPack&)=delete;
    OverlayPack& operator=(const OverlayPack&)=delete;
    OverlayPack(OverlayPack&& o) noexcept { *this=static_cast<OverlayPack&&>(o); }
    OverlayPack& operator=(OverlayPack&& o) noexcept {
        if (this==&o) return *this;
        clear();
        memcpy(id,o.id,sizeof id);
        memcpy(name,o.name,sizeof name);
        memcpy(version,o.version,sizeof version);
        memcpy(language,o.language,sizeof language);
        flags=o.flags;
        protects=o.protects; protectCount=o.protectCount; protectCap=o.protectCap;
        replaces=o.replaces; replaceCount=o.replaceCount; replaceCap=o.replaceCap;
        words=o.words; wordCount=o.wordCount; wordCap=o.wordCap;
        o.words=nullptr; o.wordCount=o.wordCap=0;
        o.protects=nullptr; o.protectCount=o.protectCap=0;
        o.replaces=nullptr; o.replaceCount=o.replaceCap=0;
        return *this;
    }

    void clear() {
        free(protects); protects=nullptr; protectCount=protectCap=0;
        free(replaces); replaces=nullptr; replaceCount=replaceCap=0;
        free(words); words=nullptr; wordCount=wordCap=0;
        memset(id,0,sizeof id);
        memset(name,0,sizeof name);
        memset(version,0,sizeof version);
        memset(language,0,sizeof language);
        flags=OverlayFlags{};
    }

    bool pushProtect(const char* w) {
        if (protectCount>=maxProtect) return false;
        if (protectCount==protectCap) {
            const unsigned next=protectCap ? protectCap*2 : 32;
            const unsigned cap=next>maxProtect ? maxProtect : next;
            auto* mem=static_cast<char(*)[keyBytes]>(realloc(protects,cap*sizeof(*protects)));
            if (!mem) return false;
            protects=mem;
            protectCap=cap;
        }
        memset(protects[protectCount],0,keyBytes);
        strncpy(protects[protectCount],w,keyBytes-1);
        ++protectCount;
        return true;
    }

    bool pushWord(const PackWord& w) {
        if (wordCount>=maxWords) return false;
        if (wordCount==wordCap) {
            const unsigned cap=wordCap ? wordCap*2 : 64;
            auto* mem=static_cast<PackWord*>(realloc(words,cap*sizeof(*words)));
            if (!mem) return false;
            words=mem;
            wordCap=cap;
        }
        words[wordCount++]=w;
        return true;
    }

    bool pushReplace(const OverlayReplace& r) {
        if (replaceCount>=maxReplace) return false;
        if (replaceCount==replaceCap) {
            const unsigned next=replaceCap ? replaceCap*2 : 32;
            const unsigned cap=next>maxReplace ? maxReplace : next;
            auto* mem=static_cast<OverlayReplace*>(realloc(replaces,cap*sizeof(*replaces)));
            if (!mem) return false;
            replaces=mem;
            replaceCap=cap;
        }
        replaces[replaceCount++]=r;
        return true;
    }
};

namespace detail {
inline uint32_t fnv1a(const char* s) {
    uint32_t h=2166136261u;
    for (const unsigned char* p=reinterpret_cast<const unsigned char*>(s);*p;++p) {
        h^=*p;
        h*=16777619u;
    }
    return h;
}
inline bool isAsciiLetter(char c) { return (c>='a' && c<='z') || (c>='A' && c<='Z'); }
inline char toLowerAscii(char c) { return (c>='A' && c<='Z') ? static_cast<char>(c+32) : c; }
inline bool isProtectChar(char16_t c) { return anyLetter(c) || (c>=u'0' && c<=u'9') || c==u'\'' || c==u'_'; }
inline bool isTriggerWordChar(char16_t c) { return anyLetter(c) || c==u'\''; }

// Decodes UTF-8 into UTF-16LE (rejects invalid sequences, surrogates, overlongs, and control chars).
inline bool utf8ToUtf16(const char* s,size_t n,char16_t* out,size_t cap,size_t& outLen) {
    if (!fromKey(s,n,out,cap,outLen)) return false;
    for (size_t i=0;i<outLen;++i) if (out[i]<0x20 || out[i]==0x7f) return false;
    return true;
}

inline bool looksLikeUrlOrPath(const char* s,size_t n) {
    for (size_t i=0;i<n;++i) {
        if (i+2<n && s[i]==':' && s[i+1]=='/' && s[i+2]=='/') return true;
        if (i+3<n && toLowerAscii(s[i])=='w' && toLowerAscii(s[i+1])=='w' && toLowerAscii(s[i+2])=='w' && s[i+3]=='.') return true;
        if (i+1<n && s[i]=='\\' && s[i+1]=='\\') return true;
        if (i+2<n && isAsciiLetter(s[i]) && s[i+1]==':' && (s[i+2]=='\\' || s[i+2]=='/')) return true;
    }
    return false;
}

inline void trimSlice(const char*& p,size_t& n) {
    while (n && (*p==' ' || *p=='\t' || *p=='\r')) { ++p; --n; }
    while (n && (p[n-1]==' ' || p[n-1]=='\t' || p[n-1]=='\r')) --n;
}

inline void unquoteSlice(const char*& p,size_t& n) {
    if (n>=2 && ((p[0]=='"' && p[n-1]=='"') || (p[0]=='\'' && p[n-1]=='\''))) { ++p; n-=2; }
}

inline bool parseBoolFlag(const char* p,size_t n,int8_t& out) {
    if ((n==2 && !_strnicmp(p,"on",2)) || (n==4 && !_strnicmp(p,"true",4)) || (n==1 && p[0]=='1')) { out=1; return true; }
    if ((n==3 && !_strnicmp(p,"off",3)) || (n==5 && !_strnicmp(p,"false",5)) || (n==1 && p[0]=='0')) { out=0; return true; }
    return false;
}

// Normalizes a 1..3 word trigger into lowercase single-space form.
inline bool normalizeTrigger(const char* p,size_t n,char (&out)[Fixes::fromBytes],uint8_t& wordCount,uint16_t& tailOffset) {
    char16_t text[256]{};
    size_t length=0;
    if (!fromKey(p,n,text,256,length)) return false;
    for (size_t i=0;i<length;++i) {
        if (text[i]==u'\t') text[i]=u' ';
        if (text[i]==0x2019) return false; // packs are written with straight apostrophes
    }
    if (!Fixes::normalizeFrom(text,length,out,wordCount)) return false;
    const char* tail=strrchr(out,' ');
    tailOffset=static_cast<uint16_t>(tail ? tail+1-out : 0);
    return true;
}

// The replacement as a trigger would be stored, when it is one word.
inline void copyLowerTarget(const OverlayReplace& r,char (&out)[Fixes::fromBytes],bool& singleWord) {
    out[0]=0;
    singleWord=false;
    if (!r.toLen || r.toLen>Fixes::fromMost) return;
    for (unsigned i=0;i<r.toLen;++i) if (!isTriggerWordChar(r.to[i])) return;
    singleWord=toKey(r.to,r.toLen,out,sizeof out)!=0;
}

inline int cmpProtect(const void* a,const void* b) {
    return strcmp(static_cast<const char*>(a),static_cast<const char*>(b));
}

// "en", or "uz-Latn" for one alphabet of a language. "*" or nothing means every language.
inline bool languageCode(const char* s) {
    if (!strcmp(s,"*")) return true;
    size_t n=0;
    while (s[n] && isalpha(static_cast<unsigned char>(s[n]))) ++n;
    if (n<2 || n>3) return false;
    if (!s[n]) return true;
    if (s[n]!='-') return false;
    size_t rest=0;
    for (const char* p=s+n+1;*p;++p,++rest) if (!isalnum(static_cast<unsigned char>(*p))) return false;
    return rest>=2 && rest<=8;
}

inline int cmpWord(const void* a,const void* b) {
    return strcmp(static_cast<const PackWord*>(a)->word,static_cast<const PackWord*>(b)->word);
}

inline int cmpReplace(const void* a,const void* b) {
    const auto* x=static_cast<const OverlayReplace*>(a);
    const auto* y=static_cast<const OverlayReplace*>(b);
    const int c=strcmp(x->from,y->from);
    return c ? c : x->order<y->order ? -1 : 1;
}

// Sorts the rules and keeps the first of each.
inline void sortReplaces(OverlayReplace* list,unsigned& count) {
    for (unsigned i=0;i<count;++i) list[i].order=i;
    if (count>1) qsort(list,count,sizeof *list,cmpReplace);
    unsigned kept=0;
    for (unsigned i=0;i<count;++i) if (!kept || strcmp(list[kept-1].from,list[i].from)) { if (kept!=i) list[kept]=list[i]; ++kept; }
    count=kept;
}

inline void applyCase(const char16_t* typed,size_t typedLen,const OverlayReplace& r,char16_t (&out)[65]) {
    Fixes::follow(typed,typedLen,r.to,r.toLen,r.hasUpper,out);
}
} // namespace detail

// Parses and audits one .qtpack UTF-8 text buffer into `pack`.
inline bool parseOverlay(const char* data,size_t len,OverlayPack& pack,OverlayAudit& audit) {
    pack.clear();
    audit=OverlayAudit{};
    const auto fail=[&](unsigned line,const char* msg) {
        audit.ok=false;
        audit.errorLine=line;
        strncpy(audit.error,msg,sizeof(audit.error)-1);
        pack.clear();
        return false;
    };
    if (!data || len>OverlayPack::maxFileBytes) return fail(0,"Pack exceeds 256 KB limit.");
    // Strip optional UTF-8 BOM.
    if (len>=3 && static_cast<unsigned char>(data[0])==0xef &&
        static_cast<unsigned char>(data[1])==0xbb && static_cast<unsigned char>(data[2])==0xbf) {
        data+=3; len-=3;
    }
    // Reject NUL or disallowed control bytes across entire file first.
    for (size_t i=0;i<len;++i) {
        const unsigned char b=static_cast<unsigned char>(data[i]);
        if ((b<0x20 && b!='\t' && b!='\r' && b!='\n') || b==0x7f) return fail(0,"Pack contains invalid control bytes.");
    }

    enum Section { secNone, secPack, secFlags, secProtect, secWords, secReplace };
    Section sec=secNone;
    unsigned lineNo=0;
    size_t i=0;
    while (i<len) {
        ++lineNo;
        const size_t start=i;
        while (i<len && data[i]!='\n') ++i;
        const char* p=data+start;
        size_t n=i-start;
        if (i<len && data[i]=='\n') ++i;
        detail::trimSlice(p,n);
        if (!n || p[0]=='#' || p[0]==';') continue;

        if (p[0]=='[' && p[n-1]==']') {
            const char* s=p+1;
            size_t sn=n-2;
            detail::trimSlice(s,sn);
            if (sn==4 && !_strnicmp(s,"pack",4)) sec=secPack;
            else if (sn==5 && !_strnicmp(s,"flags",5)) sec=secFlags;
            else if (sn==7 && !_strnicmp(s,"protect",7)) sec=secProtect;
            else if (sn==5 && !_strnicmp(s,"words",5)) sec=secWords;
            else if (sn==7 && !_strnicmp(s,"replace",7)) sec=secReplace;
            else return fail(lineNo,"Unknown section header.");
            continue;
        }

        if (sec==secPack) {
            const char* eq=static_cast<const char*>(memchr(p,'=',n));
            if (!eq) return fail(lineNo,"Expected key = value in [pack].");
            const char* k=p; size_t kn=static_cast<size_t>(eq-p);
            const char* v=eq+1; size_t vn=n-kn-1;
            detail::trimSlice(k,kn);
            detail::trimSlice(v,vn);
            detail::unquoteSlice(v,vn);
            if (!vn) return fail(lineNo,"Empty metadata value in [pack].");
            char16_t check[65]{}; size_t clen=0;
            if (!detail::utf8ToUtf16(v,vn,check,64,clen)) return fail(lineNo,"Invalid UTF-8 in [pack].");
            if (kn==2 && !_strnicmp(k,"id",2)) {
                if (vn>=sizeof pack.id) return fail(lineNo,"Pack id too long.");
                memcpy(pack.id,v,vn); pack.id[vn]=0;
            } else if (kn==4 && !_strnicmp(k,"name",4)) {
                if (vn>=sizeof pack.name) return fail(lineNo,"Pack name too long.");
                memcpy(pack.name,v,vn); pack.name[vn]=0;
            } else if (kn==7 && !_strnicmp(k,"version",7)) {
                if (vn>=sizeof pack.version) return fail(lineNo,"Pack version too long.");
                memcpy(pack.version,v,vn); pack.version[vn]=0;
            } else if (kn==8 && !_strnicmp(k,"language",8)) {
                if (vn>=sizeof pack.language) return fail(lineNo,"Pack language too long.");
                memcpy(pack.language,v,vn); pack.language[vn]=0;
                if (!detail::languageCode(pack.language)) return fail(lineNo,"Language must be a code such as en or es, or * for all.");
            } else return fail(lineNo,"Unknown key in [pack].");
        } else if (sec==secFlags) {
            const char* eq=static_cast<const char*>(memchr(p,'=',n));
            if (!eq) return fail(lineNo,"Expected key = value in [flags].");
            const char* k=p; size_t kn=static_cast<size_t>(eq-p);
            const char* v=eq+1; size_t vn=n-kn-1;
            detail::trimSlice(k,kn);
            detail::trimSlice(v,vn);
            detail::unquoteSlice(v,vn);
            if (kn==5 && !_strnicmp(k,"slang",5)) {
                if (!detail::parseBoolFlag(v,vn,pack.flags.slang)) return fail(lineNo,"Invalid slang flag (use on/off).");
                ++audit.flagsChanged;
            } else if (kn==11 && !_strnicmp(k,"confusables",11)) {
                if (!detail::parseBoolFlag(v,vn,pack.flags.confusables)) return fail(lineNo,"Invalid confusables flag.");
                ++audit.flagsChanged;
            } else if (kn==8 && !_strnicmp(k,"capitals",8)) {
                if (!detail::parseBoolFlag(v,vn,pack.flags.capitals)) return fail(lineNo,"Invalid capitals flag.");
                ++audit.flagsChanged;
            } else if (kn==8 && !_strnicmp(k,"phonetic",8)) {
                if (!detail::parseBoolFlag(v,vn,pack.flags.phonetic)) return fail(lineNo,"Invalid phonetic flag.");
                ++audit.flagsChanged;
            } else if (kn==7 && !_strnicmp(k,"delayed",7)) {
                if (!detail::parseBoolFlag(v,vn,pack.flags.delayed)) return fail(lineNo,"Invalid delayed flag.");
                ++audit.flagsChanged;
            } else if (kn==4 && !_strnicmp(k,"care",4)) {
                if (vn==6 && !_strnicmp(v,"strict",6)) pack.flags.care=0;
                else if (vn==8 && !_strnicmp(v,"balanced",8)) pack.flags.care=1;
                else if (vn==5 && !_strnicmp(v,"eager",5)) pack.flags.care=2;
                else return fail(lineNo,"Invalid care level (strict/balanced/eager).");
                ++audit.flagsChanged;
            } else return fail(lineNo,"Unknown key in [flags].");
        } else if (sec==secProtect) {
            char16_t t[256]{};
            size_t tn=0;
            if (n>=256 || !fromKey(p,n,t,256,tn)) return fail(lineNo,n>=256 ? "Protected word exceeds 32 characters." : "Invalid character in [protect] word.");
            if (tn>32) return fail(lineNo,"Protected word exceeds 32 characters.");
            for (size_t j=0;j<tn;++j) if (!detail::isProtectChar(t[j])) return fail(lineNo,"Invalid character in [protect] word.");
            char w[keyBytes]{};
            toKey(t,tn,w,sizeof w);
            if (!pack.pushProtect(w)) return fail(lineNo,"Too many [protect] entries.");
            ++audit.protectCount;
        } else if (sec==secWords) {
            const char* eq=static_cast<const char*>(memchr(p,'=',n));
            const char* v=eq ? eq+1 : p+n;
            size_t kn=eq ? static_cast<size_t>(eq-p) : n,vn=eq ? n-kn-1 : 0;
            detail::trimSlice(p,kn);
            detail::trimSlice(v,vn);
            PackWord w{};
            if (eq) {
                if (vn==4 && !_strnicmp(v,"rare",4)) w.level=Common::rare;
                else if (vn==6 && !_strnicmp(v,"common",6)) w.level=Common::common;
                else if (vn==11 && !_strnicmp(v,"very common",11)) w.level=Common::very;
                else return fail(lineNo,"Say how common the word is: rare, common or very common.");
            }
            char16_t t[256]{};
            size_t tn=0;
            if (kn>=256 || !fromKey(p,kn,t,256,tn) || tn<2 || tn>32) return fail(lineNo,"A word in [words] needs 2 to 32 letters.");
            for (size_t j=0;j<tn;++j) if (!anyLetter(t[j])) return fail(lineNo,"Letters only in [words]. Put names with digits or signs in [protect].");
            toKey(t,tn,w.word,sizeof w.word);
            if (!pack.pushWord(w)) return fail(lineNo,"Too many [words] entries.");
            ++audit.wordCount;
        } else if (sec==secReplace) {
            // Find "->" separator.
            const char* arrow=nullptr;
            for (size_t j=0;j+1<n;++j) if (p[j]=='-' && p[j+1]=='>') { arrow=p+j; break; }
            if (!arrow) return fail(lineNo,"Expected 'from -> to' in [replace].");
            const char* lhs=p; size_t lhn=static_cast<size_t>(arrow-p);
            const char* rhs=arrow+2; size_t rhn=n-lhn-2;
            detail::trimSlice(lhs,lhn);
            detail::trimSlice(rhs,rhn);
            if (!lhn || !rhn) return fail(lineNo,"Empty side in [replace] rule.");

            OverlayReplace r{};
            if (!detail::normalizeTrigger(lhs,lhn,r.from,r.words,r.tailOffset))
                return fail(lineNo,"Invalid trigger in [replace] (use 1-3 words of letters).");
            size_t u16Len=0;
            if (!detail::utf8ToUtf16(rhs,rhn,r.to,64,u16Len) || !u16Len)
                return fail(lineNo,"Invalid or >64-char replacement in [replace].");
            r.to[u16Len]=0;
            r.toLen=static_cast<uint8_t>(u16Len);
            for (size_t j=0;j<u16Len;++j) if (Fixes::isCapital(r.to[j])) r.hasUpper=true;

            // Self-rewrite no-op check.
            if (r.words==1) {
                char toLower[Fixes::fromBytes]{}; bool single=false;
                detail::copyLowerTarget(r,toLower,single);
                if (single && !strcmp(r.from,toLower)) continue;
            }
            if (!pack.pushReplace(r)) return fail(lineNo,"Too many [replace] entries.");
            ++audit.replaceCount;
            if (r.words>1) ++audit.phraseCount;

            // Transparent audit warnings (warn-and-allow).
            if (r.words==1) {
                char16_t w16[Fixes::fromMost+1]{};
                size_t flen=0;
                fromKey(r.from,strlen(r.from),w16,Fixes::fromMost,flen);
                if (dictionaryWord(w16,flen)) {
                    ++audit.realWordRewrites;
                    if (audit.sampleRealCount<5) {
                        strncpy(audit.sampleRealWords[audit.sampleRealCount++],r.from,keyBytes-1);
                    }
                }
            }
            if (detail::looksLikeUrlOrPath(rhs,rhn)) ++audit.urlOrPathRewrites;
        } else {
            return fail(lineNo,"Content outside a [section].");
        }
    }

    // Detect rewrite cycles within the pack (A -> B and B -> A on single words).
    for (unsigned a=0;a<pack.replaceCount;++a) {
        if (pack.replaces[a].words!=1) continue;
        char target[Fixes::fromBytes]{}; bool single=false;
        detail::copyLowerTarget(pack.replaces[a],target,single);
        if (!single) continue;
        for (unsigned b=a+1;b<pack.replaceCount;++b) {
            if (pack.replaces[b].words!=1 || strcmp(pack.replaces[b].from,target)) continue;
            char back[Fixes::fromBytes]{}; bool backSingle=false;
            detail::copyLowerTarget(pack.replaces[b],back,backSingle);
            if (backSingle && !strcmp(back,pack.replaces[a].from)) {
                ++audit.cycleCount;
                return fail(0,"Rewrite cycle detected (A -> B and B -> A).");
            }
        }
    }

    if (!pack.name[0] && pack.id[0]) strncpy(pack.name,pack.id,sizeof(pack.name)-1);
    return true;
}

// Immutable flattened overlay stack compiled once at load time.
// Hot-path lookups hit 4 KB Bloom filters first (~2 ns on miss), then binary search.
struct CompiledOverlay {
    static constexpr unsigned bloomBits=8192; // 1 KB per filter (3 KB total fits in L1 cache)
    static constexpr unsigned bloomMask=bloomBits-1;

    OverlayFlags flags{};
    uint64_t protectBloom[bloomBits/64]{};
    uint64_t replace1Bloom[bloomBits/64]{};
    uint64_t phraseTailBloom[bloomBits/64]{};

    char (*protects)[keyBytes]{};
    unsigned protectCount{};

    OverlayReplace* replace1{};
    unsigned replace1Count{};

    OverlayReplace* phrases{};
    unsigned phraseCount{};

    PackWord* wordList{};
    PackWords words{};

    CompiledOverlay()=default;
    ~CompiledOverlay() { clear(); }
    CompiledOverlay(const CompiledOverlay&)=delete;
    CompiledOverlay& operator=(const CompiledOverlay&)=delete;
    CompiledOverlay(CompiledOverlay&& o) noexcept { *this=static_cast<CompiledOverlay&&>(o); }
    CompiledOverlay& operator=(CompiledOverlay&& o) noexcept {
        if (this==&o) return *this;
        clear();
        flags=o.flags;
        memcpy(protectBloom,o.protectBloom,sizeof protectBloom);
        memcpy(replace1Bloom,o.replace1Bloom,sizeof replace1Bloom);
        memcpy(phraseTailBloom,o.phraseTailBloom,sizeof phraseTailBloom);
        protects=o.protects; protectCount=o.protectCount;
        replace1=o.replace1; replace1Count=o.replace1Count;
        phrases=o.phrases; phraseCount=o.phraseCount;
        wordList=o.wordList; words=o.words;
        o.wordList=nullptr; o.words=PackWords{};
        o.protects=nullptr; o.protectCount=0;
        o.replace1=nullptr; o.replace1Count=0;
        o.phrases=nullptr; o.phraseCount=0;
        return *this;
    }

    void clear() {
        free(protects); protects=nullptr; protectCount=0;
        free(replace1); replace1=nullptr; replace1Count=0;
        free(phrases); phrases=nullptr; phraseCount=0;
        free(wordList); wordList=nullptr; words=PackWords{};
        memset(protectBloom,0,sizeof protectBloom);
        memset(replace1Bloom,0,sizeof replace1Bloom);
        memset(phraseTailBloom,0,sizeof phraseTailBloom);
        flags=OverlayFlags{};
    }

    static void bloomSet(uint64_t (&b)[bloomBits/64],const char* s) {
        const uint32_t h1=detail::fnv1a(s);
        const uint32_t h2=(h1>>15)^(h1*2654435761u);
        const unsigned p1=h1&bloomMask,p2=h2&bloomMask;
        b[p1>>6]|=1ull<<(p1&63);
        b[p2>>6]|=1ull<<(p2&63);
    }
    static bool bloomHas(const uint64_t (&b)[bloomBits/64],const char* s) {
        const uint32_t h1=detail::fnv1a(s);
        const uint32_t h2=(h1>>15)^(h1*2654435761u);
        const unsigned p1=h1&bloomMask,p2=h2&bloomMask;
        return ((b[p1>>6]>>(p1&63))&1u)!=0 && ((b[p2>>6]>>(p2&63))&1u)!=0;
    }

    // Compiles an ordered stack of packs (index 0 = highest priority).
    // Enforces: same-layer protect beats replace; higher-layer protect/replace beats lower layers;
    // rejects cross-pack rewrite cycles.
    bool compile(const OverlayPack* const* stack,unsigned stackCount) {
        clear();
        if (!stack || !stackCount) return true;

        // 1. Merge flags (top-most non-inherit wins).
        for (unsigned i=0;i<stackCount;++i) {
            const OverlayPack* p=stack[i];
            if (!p) continue;
            if (flags.slang<0 && p->flags.slang>=0) flags.slang=p->flags.slang;
            if (flags.confusables<0 && p->flags.confusables>=0) flags.confusables=p->flags.confusables;
            if (flags.capitals<0 && p->flags.capitals>=0) flags.capitals=p->flags.capitals;
            if (flags.phonetic<0 && p->flags.phonetic>=0) flags.phonetic=p->flags.phonetic;
            if (flags.delayed<0 && p->flags.delayed>=0) flags.delayed=p->flags.delayed;
            if (flags.care<0 && p->flags.care>=0) flags.care=p->flags.care;
        }

        // 2. Count upper bounds.
        unsigned maxP=0,maxR1=0,maxPh=0;
        for (unsigned i=0;i<stackCount;++i) {
            if (!stack[i]) continue;
            maxP+=stack[i]->protectCount;
            for (unsigned j=0;j<stack[i]->replaceCount;++j) {
                if (stack[i]->replaces[j].words==1) ++maxR1;
                else ++maxPh;
            }
        }
        if (maxP) {
            protects=static_cast<char(*)[keyBytes]>(malloc(maxP*sizeof(*protects)));
            if (!protects) { clear(); return false; }
        }
        if (maxR1) {
            replace1=static_cast<OverlayReplace*>(malloc(maxR1*sizeof(*replace1)));
            if (!replace1) { clear(); return false; }
        }
        if (maxPh) {
            phrases=static_cast<OverlayReplace*>(malloc(maxPh*sizeof(*phrases)));
            if (!phrases) { clear(); return false; }
        }

        // 3. Process top-to-bottom: within each layer, register protects BEFORE replaces
        // so same-layer protect beats same-layer replace, and higher layers always win.
        for (unsigned i=0;i<stackCount;++i) {
            const OverlayPack* p=stack[i];
            if (!p) continue;
            for (unsigned j=0;j<p->protectCount;++j) {
                bool dup=false;
                for (unsigned k=0;k<protectCount;++k) if (!strcmp(protects[k],p->protects[j])) { dup=true; break; }
                if (!dup) {
                    memcpy(protects[protectCount],p->protects[j],keyBytes);
                    ++protectCount;
                }
            }
            for (unsigned j=0;j<p->replaceCount;++j) {
                const auto& r=p->replaces[j];
                if (r.words==1) {
                    // Blocked if protected in this or any higher layer.
                    bool blocked=false;
                    for (unsigned k=0;k<protectCount;++k) if (!strcmp(protects[k],r.from)) { blocked=true; break; }
                    if (blocked) continue;
                    replace1[replace1Count++]=r;
                } else phrases[phraseCount++]=r;
            }
        }

        // Added words: the highest layer that lists one decides how common it is.
        unsigned maxW=0;
        for (unsigned i=0;i<stackCount;++i) if (stack[i]) maxW+=stack[i]->wordCount;
        if (maxW) {
            wordList=static_cast<PackWord*>(calloc(maxW,sizeof(*wordList)));
            if (!wordList) { clear(); return false; }
            for (unsigned i=0;i<stackCount;++i) {
                const OverlayPack* p=stack[i];
                if (!p || !p->wordCount) continue;
                const unsigned above=words.count; // sorted, from the layers before
                for (unsigned j=0;j<p->wordCount;++j)
                    if (!above || !bsearch(&p->words[j],wordList,above,sizeof *wordList,detail::cmpWord)) wordList[words.count++]=p->words[j];
                qsort(wordList,words.count,sizeof *wordList,detail::cmpWord);
                unsigned kept=0;
                for (unsigned j=0;j<words.count;++j) if (!kept || strcmp(wordList[kept-1].word,wordList[j].word)) wordList[kept++]=wordList[j];
                words.count=kept;
            }
            static uint32_t last=0;
            words.list=wordList;
            words.id=++last;
        }

        // 4. Sort tables for O(log N) lookup and populate Bloom filters.
        if (protectCount>1) qsort(protects,protectCount,sizeof(*protects),detail::cmpProtect);
        // A rule of a higher layer, or earlier in the same one, overrides a later one for the same text.
        detail::sortReplaces(replace1,replace1Count);
        detail::sortReplaces(phrases,phraseCount);

        // 5. Reject cross-pack rewrite cycles (A -> B in pack 1, B -> A in pack 2).
        for (unsigned a=0;a<replace1Count;++a) {
            char target[Fixes::fromBytes]{}; bool single=false;
            detail::copyLowerTarget(replace1[a],target,single);
            if (!single) continue;
            const OverlayReplace* other=findReplace1Raw(target);
            if (other) {
                char back[Fixes::fromBytes]{}; bool backSingle=false;
                detail::copyLowerTarget(*other,back,backSingle);
                if (backSingle && !strcmp(back,replace1[a].from)) {
                    clear();
                    return false;
                }
            }
        }

        for (unsigned i=0;i<protectCount;++i) bloomSet(protectBloom,protects[i]);
        for (unsigned i=0;i<replace1Count;++i) bloomSet(replace1Bloom,replace1[i].from);
        for (unsigned i=0;i<phraseCount;++i) bloomSet(phraseTailBloom,phrases[i].from+phrases[i].tailOffset);
        return true;
    }

    bool isProtected(const char16_t* s,size_t n) const {
        if (!protectCount || !n || n>32) return false;
        char w[keyBytes]{};
        for (size_t i=0;i<n;++i) if (!detail::isProtectChar(s[i])) return false;
        if (!toKey(s,n,w,sizeof w)) return false;
        if (!bloomHas(protectBloom,w)) return false;
        unsigned lo=0,hi=protectCount;
        while (lo<hi) {
            const unsigned mid=(lo+hi)/2;
            const int c=strcmp(protects[mid],w);
            if (!c) return true;
            if (c<0) lo=mid+1; else hi=mid;
        }
        return false;
    }

    size_t applySingle(const char16_t* s,size_t n,char16_t (&out)[65]) const {
        if (!replace1Count || n<2 || n>32) return 0;
        char w[keyBytes]{};
        for (size_t i=0;i<n;++i) if (!detail::isTriggerWordChar(s[i])) return 0;
        if (!toKey(s,n,w,sizeof w)) return 0;
        if (!bloomHas(replace1Bloom,w)) return 0;
        const OverlayReplace* r=findReplace1Raw(w);
        if (!r) return 0;
        detail::applyCase(s,n,*r,out);
        return r->toLen;
    }

    // Fast O(1) pre-filter: returns true only if `tail` ends some 2- or 3-word phrase.
    bool hasPhraseEnding(const char* tail) const {
        return phraseCount!=0 && tail && tail[0] && bloomHas(phraseTailBloom,tail);
    }

    // Matches a 3-word or 2-word phrase (preferring longest match: 3 words before 2 words).
    // Returns matched word count (2 or 3) and writes replacement to `out`, or 0 on miss.
    unsigned applyPhrase(const char* w2,const char* w1,const char* w0,
        const char16_t* w2Typed,size_t w2Len,const char16_t* w1Typed,size_t w1Len,
        char16_t (&out)[65],size_t& outLen) const {
        outLen=0;
        if (!hasPhraseEnding(w0)) return 0;
        char key[Fixes::fromBytes]{};
        if (w2 && w2[0] && w1 && w1[0]) {
            const size_t l2=strlen(w2),l1=strlen(w1),l0=strlen(w0);
            if (l2+1+l1+1+l0<sizeof key) {
                memcpy(key,w2,l2); key[l2]=' ';
                memcpy(key+l2+1,w1,l1); key[l2+1+l1]=' ';
                memcpy(key+l2+1+l1+1,w0,l0+1);
                if (const OverlayReplace* r=findPhraseRaw(key)) {
                    detail::applyCase(w2Typed,w2Len,*r,out);
                    outLen=r->toLen;
                    return 3;
                }
            }
        }
        if (w1 && w1[0]) {
            const size_t l1=strlen(w1),l0=strlen(w0);
            if (l1+1+l0<sizeof key) {
                memcpy(key,w1,l1); key[l1]=' ';
                memcpy(key+l1+1,w0,l0+1);
                if (const OverlayReplace* r=findPhraseRaw(key)) {
                    detail::applyCase(w1Typed,w1Len,*r,out);
                    outLen=r->toLen;
                    return 2;
                }
            }
        }
        return 0;
    }

    Care resolveCare(Care base) const { return flags.care>=0 ? static_cast<Care>(flags.care) : base; }
    bool resolveSlang(bool base) const { return flags.slang>=0 ? flags.slang!=0 : base; }
    bool resolveConfusables(bool base) const { return flags.confusables>=0 ? flags.confusables!=0 : base; }
    bool resolveCapitals(bool base) const { return flags.capitals>=0 ? flags.capitals!=0 : base; }
    bool resolvePhonetic(bool base) const { return flags.phonetic>=0 ? flags.phonetic!=0 : base; }
    bool resolveDelayed(bool base) const { return flags.delayed>=0 ? flags.delayed!=0 : base; }

private:
    const OverlayReplace* findReplace1Raw(const char* w) const {
        unsigned lo=0,hi=replace1Count;
        while (lo<hi) {
            const unsigned mid=(lo+hi)/2;
            const int c=strcmp(replace1[mid].from,w);
            if (!c) return &replace1[mid];
            if (c<0) lo=mid+1; else hi=mid;
        }
        return nullptr;
    }
    const OverlayReplace* findPhraseRaw(const char* key) const {
        unsigned lo=0,hi=phraseCount;
        while (lo<hi) {
            const unsigned mid=(lo+hi)/2;
            const int c=strcmp(phrases[mid].from,key);
            if (!c) return &phrases[mid];
            if (c<0) lo=mid+1; else hi=mid;
        }
        return nullptr;
    }
};

} // namespace quiet
