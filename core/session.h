#pragma once
#include "engine.h"
#include "fixes.h"
#include "overlay.h"
#include "suggestions.h"
#include <stdint.h>
#include <string.h>

namespace quiet {
// What to send: delete some characters, then write some. The last key pressed is
// replaced by this action when swallow is set.
struct Action {
    unsigned back{};
    char16_t text[80]{};
    size_t length{};
    bool swallow{};
};

// Follows one word as it is typed and nothing more. Knows no windows and no keys,
// so every rule here is tested without touching a keyboard.
class Session {
    static constexpr size_t capacity=40;
    static constexpr size_t actionCap=80;
    char16_t word[capacity]{};
    size_t n{};
    bool lost=true;   // caret moved into unknown text: the word needs proof before editing
    bool overflow{};
    // One reversal, valid only while nothing else has been typed.
    char16_t before[120]{};
    size_t beforeLength{};
    size_t keepLength{}; // prefix of before (the corrected word only) remembered on Ctrl+Z
    unsigned afterLength{};
    // The word as it stood before the first Backspace, to learn from your own fix.
    char16_t attempt[capacity]{};
    size_t attemptLength{};
    // Transient RAM-only trackers for manual typo repairs (never saved; cleared on reset/forgetAside).
    char16_t missedWord[33]{};
    size_t missedLen{};
    char splitFrom[33]{};
    char splitFirst[33]{};
    unsigned splitDist{};
    // Rolling tail of the current line (RAM-only, cleared on Enter/click/arrow/password),
    // used to tell whether a sentence just ended after backspacing across words, and for the word before the
    // previous one. Never decides what is replaced.
    static constexpr size_t lineCap=64;
    char16_t lineTail[lineCap]{};
    size_t lineLen{};
    void clearLine() { memset(lineTail,0,sizeof lineTail); lineLen=0; }
    void linePush(char16_t c) {
        if (lineLen==lineCap) {
            constexpr size_t drop=16;
            memmove(lineTail,lineTail+drop,(lineCap-drop)*sizeof *lineTail);
            lineLen=lineCap-drop;
        }
        lineTail[lineLen++]=c;
    }
    void lineApply(const Action& a) {
        if (a.back>lineLen) { clearLine(); return; }
        lineLen-=a.back;
        for (size_t i=0;i<a.length;++i) linePush(a.text[i]);
    }
    // The word before "last", lower case, read from the line. After: how many characters came behind last and its
    // space. Only a hint, so anything unclear is simply empty.
    void wordBefore(const char* last,size_t after,char (&out)[33]) const {
        out[0]=0;
        const auto byte=[&](size_t i) { return lineTail[i]==0x2019 ? '\'' : toByte(lineTail[i]); };
        const size_t size=strlen(last);
        if (!size || lineLen<after+size+2) return;
        const size_t space=lineLen-after-1,start=space-size;
        if (lineTail[space]!=u' ' || lineTail[start-1]!=u' ') return;
        for (size_t i=0;i<size;++i) if (byte(start+i)!=last[i]) return;
        const size_t end=start-1;
        size_t from=end;
        while (from && (letter(lineTail[from-1]) || lineTail[from-1]==u'\'' || lineTail[from-1]==0x2019)) --from;
        if ((from && lineTail[from-1]!=u' ') || from==end || end-from>=sizeof out) return;
        for (size_t i=from;i<end;++i) out[i-from]=byte(i);
        out[end-from]=0;
    }
    bool learned{};
    bool spaceFix{}; // the last change moved a space
    bool ownFix{}; // the last change came from the user's own list or a multi-word phrase

    // Only the word before this one, lower case, to choose between corrections.
    // Forgotten with every click, shortcut, new line and full stop.
    char previous[33]{};
    bool prevNumber{};
    bool sentenceStart=true;
    bool capitalLine=false; // the coming word is the first of a line or message, and that alone asks for a capital
    bool capitalOnly=false; // the last decision changed nothing but the first letter
    bool tryStart=true;     // after a click or walking back, ask the host once whether the word opens a line
    bool maybeStop=false;   // typed "." / "!" / "?" after walking back into unknown text: ask host once on next word
    bool capitalNext=false; // a sentence just ended with a full stop, ! or ? and a space
    unsigned codeScore{}; // 0..4: raises caution inside code snippets pasted/typed in prose apps

    // Previous uncorrected word, held for at most one following word ("about m house", "Wy is").
    // Never crosses punctuation, newlines, clicks, arrows or >20-char spans.
    struct Held {
        char16_t word[33]{};
        size_t len{};
        char prev[33]{};
        bool prevNumber{};
        bool sentenceStart{};
    } held{};

    // Up to 2 preceding plain words for overlay 2-3 word phrase rules ("what ar u -> what are you").
    // Forgotten on every click, arrow, newline, punctuation, backspace past word, or overflow.
    struct TrailWord {
        char16_t raw[33]{};
        size_t len{};
        char lower[keyBytes]{};
        char16_t typed[33]{}; // as it was typed, before any fix
        size_t typedLen{};
        bool start{},afterNumber{},titled{}; // first of its sentence, after a number, given a capital
    };
    TrailWord trail[2]{}; // trail[0] = immediately preceding word, trail[1] = word before that

    // The word the "fix last word" shortcut works on: the one being typed, or the one just finished
    // with a space. Forgotten with the next letter, second space, click, arrow or new line.
    struct Last {
        char16_t typed[64]{},shown[80]{}; // as you typed it and as it stands now, without the space
        size_t typedLength{},shownLength{};
        char prev[33]{};
        bool prevNumber{},capital{},spaced{};
        char guess[guessMost][36]{};
        unsigned count{},next{};
        bool asked{};
    } last{};

    static bool letter(char16_t c) { return isSmall(c) || isBig(c); }
    static bool digit(char16_t c) { return c>=u'0' && c<=u'9'; }
    static bool numberToken(const char16_t* s,size_t size) {
        bool hasDigit=false;
        for (size_t i=0;i<size;++i) {
            const char16_t c=s[i];
            if (digit(c)) hasDigit=true;
            else if (c!=u'.' && c!=u',' && c!=u'%' && c!=u'$' && c!=u'+' && c!=u'-' && c!=0x20ac && c!=0xa3) return false;
        }
        return hasDigit;
    }
    // What may stand right before a word. The Spanish opening marks only count where the language uses them.
    static bool opens(char16_t c) { return c==u'(' || c==u'"' || (letters.count && (c==0xbf || c==0xa1)); }
    static bool codeLike(const char16_t* s,size_t size) {
        bool lower=false;
        for (size_t i=0;i<size;++i) {
            const char16_t c=s[i];
            if (c==u'{' || c==u'}' || c==u'[' || c==u']' || c==u'_' || c==u'/' || c==u'\\' ||
                c==u'=' || c==u'<' || c==u'>' || c==u'|' || c==u'&' || c==u'^' || c==u'`' || c==u'~') return true;
            if (isSmall(c)) lower=true;
            else if (lower && isBig(c)) return true; // camelCase
            if (i+1<size && ((c==u':' && s[i+1]==u':') || (c==u'-' && s[i+1]==u'>'))) return true;
            if (i>0 && i+1<size && (c==u'(' || c==u')' || c==u';')) return true;
        }
        return false;
    }
    static bool endsSentence(const char16_t* s,size_t size) {
        while (size && (s[size-1]==u'"' || s[size-1]==u')' || s[size-1]==0x201d)) --size;
        return size && (s[size-1]==u'.' || s[size-1]==u'!' || s[size-1]==u'?');
    }
    // Stricter than endsSentence: quotes, dots inside, initials, list numbers and short forms do not count.
    static bool closesSentence(const char16_t* s,size_t size) {
        if (engineRules(qtpkLoneI) && size==2 && *s==u'i' && (s[1]==u'.' || s[1]==u'!' || s[1]==u'?')) return true; // "so am i."
        if (size<3 || (s[size-1]!=u'.' && s[size-1]!=u'!' && s[size-1]!=u'?')) return false;
        const bool stop=s[size-1]==u'.';
        while (size && (s[size-1]==u'!' || s[size-1]==u'?')) --size;
        if (stop) --size;
        while (size && opens(*s)) { ++s; --size; }
        char w[8]{};
        unsigned letters=0;
        for (size_t i=0;i<size;++i) {
            if (s[i]==u'.') return false; // "e.g.", "p.m.", "wait..."
            if (letter(s[i])) ++letters;
            if (i<7) w[i]=toByte(s[i]);
        }
        if (letters<2) return false;
        if (!stop || size>7) return true;
        return !shortForm(w); // "mr.", "etc."
    }
    // Does this text, such as what stands before a word, end with a closed sentence?
public:
    static bool endsWithSentence(const char16_t* s,size_t size) {
        while (size && s[size-1]==u' ') --size;
        size_t from=size;
        while (from && s[from-1]>u' ' && s[from-1]!=0xa0) --from;
        return closesSentence(s+from,size-from);
    }
private:
    void clearWord() { memset(word,0,sizeof word); n=0; overflow=false; memset(attempt,0,sizeof attempt); attemptLength=0; }
    void clearPrevious() { memset(previous,0,sizeof previous); prevNumber=false; }
    void clearHeld() { memset(&held,0,sizeof held); }
    void clearTrail() { memset(trail,0,sizeof trail); }
    void clearLast() { memset(&last,0,sizeof last); }
    void pushTrail(const char16_t* s,size_t size) {
        if (!size || size>32) { clearTrail(); return; }
        TrailWord tw{};
        bool hasLetter=false;
        for (size_t i=0;i<size;++i) {
            if (anyLetter(s[i])) hasLetter=true;
            else if (s[i]!=u'\'' && s[i]!=0x2019) { clearTrail(); return; }
            tw.raw[i]=s[i];
        }
        if (!hasLetter || !toKey(s,size,tw.lower,sizeof tw.lower)) { clearTrail(); return; }
        tw.len=size;
        trail[1]=trail[0];
        trail[0]=tw;
    }
    // The last word of what now stands before the caret. Punctuation ends the thought.
    void remember(const char16_t* s,size_t size) {
        clearPrevious();
        if (numberToken(s,size)) { prevNumber=true; return; }
        size_t from=size;
        const auto part=[&](char16_t c) { return letter(c) || c==u'\'' || c==0x2019; };
        while (from && part(s[from-1])) --from;
        if (from && s[from-1]!=u' ' && s[from-1]!=u'"' && s[from-1]!=u'(') return;
        if (from==size || size-from>=sizeof previous) return;
        for (size_t i=from;i<size;++i) previous[i-from]=s[i]==0x2019 ? '\'' : toByte(s[i]);
    }
    // The letters of the two halves without the space, to leave them alone once it was undone.
    static size_t glued(const char16_t* s,size_t size,char16_t (&out)[33]) {
        size_t k=0;
        for (size_t i=0;i<size;++i) if (letter(s[i])) { if (k==32) return 0; out[k++]=s[i]; }
        return k;
    }
    void clearUndo() { spaceFix=false; memset(before,0,sizeof before); beforeLength=0; keepLength=0; afterLength=0; }
    void syncWords() const { engineWords(overlay ? overlay->words : PackWords{}); }
    bool capitalsOn() const { return overlay ? overlay->resolveCapitals(policy.capitals) : policy.capitals; }
    Care effectiveCare() const {
        const Care base=overlay ? overlay->resolveCare(care) : care;
        return codeScore>=2 ? Care::strict : base;
    }
    bool extractWord(const char16_t* s,size_t size,char (&out)[33]) const {
        if (!size) return false;
        // Never reach across leading punctuation on the next word.
        if (!letter(s[0])) return false;
        size_t end=size;
        while (end && (s[end-1]==u'.' || s[end-1]==u',' || s[end-1]==u'!' || s[end-1]==u'?' ||
            s[end-1]==u';' || s[end-1]==u':' || s[end-1]==u')' || s[end-1]==u'"')) --end;
        if (!end || end>=sizeof out) return false;
        return toCodes(s,end,out);
    }
    bool extractPhraseTail(const char16_t* s,size_t size,size_t& wordEnd,char (&out)[keyBytes]) const {
        wordEnd=size;
        if (!size || !anyLetter(s[0])) return false;
        while (wordEnd && (s[wordEnd-1]==u'.' || s[wordEnd-1]==u',' || s[wordEnd-1]==u'!' || s[wordEnd-1]==u'?' ||
            s[wordEnd-1]==u';' || s[wordEnd-1]==u':' || s[wordEnd-1]==u')' || s[wordEnd-1]==u'"')) --wordEnd;
        if (!wordEnd || wordEnd>32) return false;
        bool hasLetter=false;
        for (size_t i=0;i<wordEnd;++i) {
            if (anyLetter(s[i])) hasLetter=true;
            else if (s[i]!=u'\'' && s[i]!=0x2019) return false;
        }
        return hasLetter && toKey(s,wordEnd,out,sizeof out);
    }
    // Computes the resolved form of the current word after an optional immediate Action.
    size_t resolvedCurrent(const Action& imm,char16_t (&out)[actionCap]) const {
        if (!imm.swallow) {
            memcpy(out,word,n*sizeof *word);
            return n;
        }
        size_t size=n>=imm.back ? n-imm.back : 0;
        if (size+imm.length>actionCap) return 0;
        memcpy(out,word,size*sizeof *word);
        for (size_t i=0;i+1<imm.length;++i) out[size++]=imm.text[i]; // without delimiter
        return size;
    }
    bool hasAnyPhrases() const {
        return (fixes && fixes->phraseCount) || (overlay && overlay->phraseCount);
    }
    // Checks 2- or 3-word phrases: Layer 2 (personal My Words) first, then Layer 3/4 (active overlay).
    // Returns matched word count (2 or 3) if an edit is produced, 0 otherwise.
    unsigned matchPhraseSpan(char16_t delimiter,Action& outAction,char16_t* spanOut,size_t* spanLenOut) {
        outAction={};
        if (spanLenOut) *spanLenOut=0;
        if (!hasAnyPhrases() || lost || overflow || !n || !trail[0].len) return 0;
        size_t wordEnd=0;
        char w0[keyBytes]{};
        if (!extractPhraseTail(word,n,wordEnd,w0)) return 0;
        char16_t repl[65]{};
        size_t replLen=0;
        unsigned matched=0;
        if (fixes && fixes->phraseCount) {
            matched=fixes->applyPhrase(
                trail[1].len ? trail[1].lower : nullptr,
                trail[0].lower,
                w0,
                trail[1].raw,trail[1].len,
                trail[0].raw,trail[0].len,
                repl,replLen);
        }
        if (!matched && overlay && overlay->phraseCount) {
            matched=overlay->applyPhrase(
                trail[1].len ? trail[1].lower : nullptr,
                trail[0].lower,
                w0,
                trail[1].raw,trail[1].len,
                trail[0].raw,trail[0].len,
                repl,replLen);
        }
        if (!matched || !replLen) return 0;

        // Build exact typed span sitting before caret: "[w2 ]w1 word" (without trailing punct on replacement target).
        char16_t span[104]{};
        size_t spanLen=0;
        if (matched==3) {
            memcpy(span+spanLen,trail[1].raw,trail[1].len*sizeof *span);
            spanLen+=trail[1].len;
            span[spanLen++]=u' ';
        }
        memcpy(span+spanLen,trail[0].raw,trail[0].len*sizeof *span);
        spanLen+=trail[0].len;
        span[spanLen++]=u' ';
        const size_t phraseChars=spanLen+wordEnd;
        memcpy(span+spanLen,word,n*sizeof *span);
        spanLen+=n;
        if (spanLen>actionCap) return 0;

        // Full target text including any trailing punctuation on the last word.
        const size_t punctLen=n-wordEnd;
        char16_t target[104]{};
        if (replLen+punctLen+1>actionCap) return 0;
        memcpy(target,repl,replLen*sizeof *target);
        if (punctLen) memcpy(target+replLen,word+wordEnd,punctLen*sizeof *target);
        const size_t targetLen=replLen+punctLen;

        size_t same=0;
        while (same<phraseChars && same<replLen && span[same]==target[same]) ++same;
        if (same==phraseChars && same==replLen) return 0; // already identical
        const unsigned back=static_cast<unsigned>(spanLen-same);
        const size_t writeLen=(targetLen-same)+1;
        if (back>40 || writeLen>actionCap || spanLen+1>sizeof before/sizeof *before) return 0;

        if (spanOut && spanLenOut) {
            memcpy(spanOut,span,spanLen*sizeof *span);
            *spanLenOut=spanLen;
        }
        outAction.swallow=true;
        outAction.back=back;
        for (size_t i=same;i<targetLen;++i) outAction.text[outAction.length++]=target[i];
        outAction.text[outAction.length++]=delimiter;
        if (delimiter!=u'\n') {
            beforeLength=spanLen;
            memcpy(before,span,spanLen*sizeof *before);
            before[beforeLength++]=delimiter;
            keepLength=0;
            afterLength=static_cast<unsigned>(targetLen+1);
            ownFix=true; // multi-word undo reverts cleanly without blacklisting the first word
        }
        return matched;
    }
    bool hasSpanRules() const { return hasAnyPhrases() || engineRules(qtpkSplit); }
    // The space landed one key early or late, or inside a word: "ont he", "o fthe", "th e". Judged by what was typed,
    // since "goingt" already reads "going". Same contract as matchPhraseSpan.
    bool matchSpace(char16_t delimiter,Action& outAction,char16_t* spanOut,size_t* spanLenOut) {
        const TrailWord& t=trail[0];
        if (!engineRules(qtpkSplit) || lost || overflow || !n || !t.len || !t.typedLen || codeScore>=2) return false;
        if (overlay && !overlay->resolveDelayed(true)) return false;
        size_t end=0;
        char w0[keyBytes]{};
        if (!extractPhraseTail(word,n,end,w0) || (t.afterNumber && t.typedLen==1)) return false;
        for (size_t i=0;i<end;++i) if (!isSmall(word[i])) return false;
        for (size_t i=1;i<t.typedLen;++i) if (!isSmall(t.typed[i])) return false;
        const auto r=respace(t.typed,t.typedLen,word,end,trail[1].len ? trail[1].lower : nullptr,policy.layout);
        if (!r.sure) return false;
        const Care c=effectiveCare();
        float need=r.joined ? (r.real ? 1000.f : 30.f) : 300.f;
        // Two halves that are not both words get changed anyway, so rather the space than a letter ("he rnose": "her nose", not "he rose").
        if (!r.joined && !r.real) need=1.5f;
        else if (c==Care::strict) need*=10;
        else if (c==Care::eager && !r.real) need*=.3f;
        const bool big=isBig(t.typed[0]);
        if (big && !t.start) need*=10; // could be a name
        if (r.sure<need) return false;
        // What the user or a pack said about either half wins.
        char16_t mine[65]{};
        const auto spoken=[&](const char16_t* s,size_t size) {
            return leftAlone(s,size) || packWord(s,size) || (fixes && fixes->apply(s,size,mine)) ||
                (overlay && (overlay->isProtected(s,size) || overlay->applySingle(s,size,mine)));
        };
        if (spoken(t.typed,t.typedLen) || spoken(word,end)) return false;
        char16_t both[65]{},one[33]{};
        memcpy(both,t.typed,t.typedLen*sizeof *both);
        memcpy(both+t.typedLen,word,end*sizeof *both);
        if (const size_t k=glued(both,t.typedLen+end,one);k && isAside(one,k)) return false;

        char16_t target[actionCap]{},span[actionCap]{};
        size_t size=0,spanLen=0;
        const size_t textLen=strlen(r.text);
        if (textLen+(n-end)+1>actionCap || t.len+1+n+1>actionCap || t.typedLen+1+n+1>sizeof before/sizeof *before) return false;
        for (size_t i=0;i<textLen;++i) target[size++]=r.text[i]==' ' ? u' ' : letters.small(r.text[i]);
        if (engineRules(qtpkLoneI)) for (size_t i=0;i<size;++i)
            if (target[i]==u'i' && (!i || target[i-1]==u' ') && (i+1==size || target[i+1]==u' ')) target[i]=u'I';
        if (big ? t.start || t.typedLen>1 : t.start && isBig(t.raw[0]) && t.typed[0]!=u'i') target[0]=toBig(target[0]);
        else if (t.start && t.typed[0]==u'i' && t.titled) target[0]=toBig(target[0]);
        for (size_t i=end;i<n;++i) target[size++]=word[i];
        memcpy(span,t.raw,t.len*sizeof *span);
        spanLen=t.len;
        span[spanLen++]=u' ';
        memcpy(span+spanLen,word,n*sizeof *span);
        spanLen+=n;
        size_t same=0;
        while (same<spanLen && same<size && span[same]==target[same]) ++same;
        if (spanLen-same>40) return false;
        if (spanOut && spanLenOut) {
            memcpy(spanOut,span,spanLen*sizeof *span);
            *spanLenOut=spanLen;
        }
        outAction={};
        outAction.swallow=true;
        outAction.back=static_cast<unsigned>(spanLen-same);
        for (size_t i=same;i<size;++i) outAction.text[outAction.length++]=target[i];
        outAction.text[outAction.length++]=delimiter;
        if (delimiter!=u'\n') {
            memcpy(before,t.typed,t.typedLen*sizeof *before);
            beforeLength=t.typedLen;
            before[beforeLength++]=u' ';
            for (size_t i=0;i<n;++i) before[beforeLength++]=word[i];
            before[beforeLength++]=delimiter;
            keepLength=0;
            afterLength=static_cast<unsigned>(size+1);
            ownFix=true; // undoing it says nothing about either half
            spaceFix=true;
        }
        return true;
    }
    bool matchSpan(char16_t delimiter,Action& a,char16_t* spanOut,size_t* spanLenOut) {
        return matchPhraseSpan(delimiter,a,spanOut,spanLenOut)!=0 || matchSpace(delimiter,a,spanOut,spanLenOut);
    }
    Action decideDelayed(const char16_t* nextBuf,size_t nextLen) {
        if (lost || overflow || !held.len || !nextLen || codeScore>=2) return {};
        if (overlay && !overlay->resolveDelayed(true)) return {};
        if (overlay && overlay->isProtected(held.word,held.len)) return {};
        char nextWord[33]{};
        if (!extractWord(nextBuf,nextLen,nextWord)) return {};
        if (leftAlone(held.word,held.len)) return {};
        Policy pol{};
        pol.slang=overlay ? overlay->resolveSlang(policy.slang) : policy.slang;
        pol.confusables=(overlay ? overlay->resolveConfusables(policy.confusables) : policy.confusables) && codeScore<2;
        pol.phonetic=(overlay ? overlay->resolvePhonetic(policy.phonetic) : policy.phonetic) && codeScore<2;
        pol.prevNumber=held.prevNumber;
        pol.sentenceStart=held.sentenceStart;
        pol.layout=policy.layout;
        char earlier[33];
        wordBefore(held.prev,held.len+1+n,earlier);
        const auto d=engine(held.word,held.len,effectiveCare(),habits,held.prev,nextWord,&pol,earlier);
        if (!d.rule) return {};
        size_t same=0;
        while (same<held.len && same<d.length && held.word[same]==d.replacement[same]) ++same;
        if (same==held.len && same==d.length) return {};
        const unsigned back=static_cast<unsigned>((held.len-same)+1+n);
        const size_t writeLen=(d.length-same)+1+nextLen+1;
        // Safety rule: keep delayed rewrites short (<= 20 backspaces) and inside Action buffer.
        if (back>20 || writeLen>actionCap || held.len+1+n+1>sizeof before/sizeof *before) return {};
        Action a{};
        a.swallow=true;
        a.back=back;
        for (size_t i=same;i<d.length;++i) a.text[a.length++]=d.replacement[i];
        a.text[a.length++]=u' ';
        for (size_t i=0;i<nextLen;++i) a.text[a.length++]=nextBuf[i];
        a.text[a.length++]=u' ';
        // One Ctrl+Z puts everything back verbatim as typed, including the word after.
        beforeLength=0;
        for (size_t i=0;i<held.len;++i) before[beforeLength++]=held.word[i];
        before[beforeLength++]=u' ';
        for (size_t i=0;i<n;++i) before[beforeLength++]=word[i];
        before[beforeLength++]=u' ';
        keepLength=held.len;
        afterLength=static_cast<unsigned>(d.length+1+nextLen+1);
        ownFix=false;
        return a;
    }
public:
    Care care=Care::strict;
    Policy policy{};
    Habits* habits{}; // owned by the caller, optional
    const Fixes* fixes{};
    uint8_t language{}; // which of the installed ones, so a suggestion ends up in its own list
    const CompiledOverlay* overlay{}; // optional immutable active overlay stack (swapped on Alt-Tab)
    // Off: nothing is counted, suggested or handed on for saving. What was saved before still counts.
    bool learn=true;
    // Opt-in (off by default): RAM-only suggestions for recurring manual typo repairs.
    bool suggest=false;
    void forgetSuggestions() {
        suggestions.clear();
        memset(missedWord,0,sizeof missedWord); missedLen=0;
        memset(splitFrom,0,sizeof splitFrom); memset(splitFirst,0,sizeof splitFirst); splitDist=0;
    }
    // Forgets what lives in memory only.
    void forgetAside() {
        forgetSuggestions();
        clearLine();
        memset(aside,0,sizeof aside); asideNext=0;
    }
    Suggestions suggestions{}; // RAM-only recurring manual typo repairs for this session

    // The caret may be anywhere: click, arrows, focus change, shortcut, paste.
    void reset() {
        clearLast(); clearWord(); clearUndo(); clearPrevious(); clearHeld(); clearTrail(); clearLine();
        memset(missedWord,0,sizeof missedWord); missedLen=0;
        memset(splitFrom,0,sizeof splitFrom); memset(splitFirst,0,sizeof splitFirst); splitDist=0;
        sentenceStart=false; capitalNext=capitalLine=maybeStop=false; tryStart=true; codeScore=0; lost=true;
    }
    // The focus may have moved while a word was typed, but some apps only announce late where it already was.
    // The letters are kept and, as after a click, nothing is changed unless the host confirms the whole word.
    void unsure() {
        char16_t kept[sizeof word/sizeof *word]{};
        const size_t size=overflow ? 0 : n;
        memcpy(kept,word,size*sizeof *word);
        reset();
        memcpy(word,kept,size*sizeof *word);
        n=size;
        memset(kept,0,sizeof kept);
    }
    // The caret is now at the start of a fresh word: Enter, Tab.
    void fresh() { reset(); sentenceStart=true; capitalNext=capitalLine=true; lost=false; }
    bool canUndo() const { return beforeLength!=0; }

    void backspace() {
        clearUndo();
        clearLast();
        if (lineLen) --lineLen;
        if (n && !overflow) {
            if (n>attemptLength) { memcpy(attempt,word,sizeof word); attemptLength=n; }
            word[--n]=0;
        } else if (!n && !overflow && missedLen) {
            // Immediate Backspace right after an unfixed non-word + Space: step back into that word.
            memcpy(word,missedWord,missedLen*sizeof *word);
            n=missedLen;
            memcpy(attempt,missedWord,missedLen*sizeof *attempt);
            attemptLength=missedLen;
            missedLen=0;
            lost=false;
        } else {
            if (overflow) clearLine();
            clearWord(); clearPrevious(); clearHeld(); clearTrail();
            missedLen=0; splitFrom[0]=0; splitFirst[0]=0; splitDist=0;
            sentenceStart=false; capitalNext=capitalLine=maybeStop=false; tryStart=true; lost=true;
        } // walked back into text we did not follow
    }

    // After the caret moved, the host must confirm that exactly this word, with a
    // boundary on both sides, sits at the caret. Otherwise it is left alone.
    bool needsProof() const { return lost && n && !overflow; }
    size_t current(const char16_t*& text) const { text=word; return n; }
    // Text the host must confirm before the caret: the current word after a move,
    // a 2-3 word overlay phrase span, or "held word" before a 1-word-late edit.
    size_t proofSpan(char16_t (&out)[80],char16_t delimiter=u' ') const {
        if (needsProof() || (maybeStop && n && !overflow)) {
            const size_t len=n<80 ? n : 80;
            memcpy(out,word,len*sizeof *out);
            return len;
        }
        if (hasSpanRules() && !lost && !overflow && n && trail[0].len) {
            Session copy=*this;
            Action a{};
            size_t spanLen=0;
            if (copy.matchSpan(delimiter,a,out,&spanLen) && spanLen) return spanLen;
        }
        if (delimiter==u' ' && wouldDelayCorrect() && held.len+1+n<=80) {
            memcpy(out,held.word,held.len*sizeof *out);
            out[held.len]=u' ';
            memcpy(out+held.len+1,word,n*sizeof *out);
            return held.len+1+n;
        }
        return 0;
    }
    // Cheap test so the host is only asked when there is something to change.
    bool wouldCorrect(char16_t delimiter=u' ') const {
        if (overflow || !n) return false;
        Session copy=*this;
        return copy.decide(delimiter).swallow;
    }
    bool wouldPhraseCorrect(char16_t delimiter=u' ') const {
        if (!hasSpanRules() || lost || overflow || !n || !trail[0].len) return false;
        Session copy=*this;
        Action a{};
        return copy.matchSpan(delimiter,a,nullptr,nullptr);
    }
    bool wouldDelayCorrect() const {
        if (lost || overflow || !held.len || !n || codeScore>=2) return false;
        if (overlay && !overlay->resolveDelayed(true)) return false;
        Session copy=*this;
        const Action imm=copy.decide();
        char16_t resolved[actionCap]{};
        const size_t rLen=copy.resolvedCurrent(imm,resolved);
        return copy.decideDelayed(resolved,rLen).swallow;
    }

    // A word you repaired yourself is waiting to be learned from.
    bool hasLesson() const { return learn && habits && attemptLength && !lost && !overflow; }
    // True once after habits changed, so the caller can save them.
    bool changed() { const bool c=learned; learned=false; return c; }

    // Space or Enter, as the host sees it. Approved: this field is already known to be fine.
    // Allowed and confirm may be slow, so they are asked only when there is something
    // to change. An approved field also lets the word be remembered for the next one.
    // Set by the host while it confirms a word after a click: nothing stands before it on its line.
    bool confirmedStart=false;
    // The same, when a sentence ends right before it.
    bool confirmedStop=false;
    bool wantsStart() const { return capitalsOn(); }
    bool wantsCapitalProof() const { return capitalsOn() && (needsProof() || (maybeStop && n && !overflow)); }
    // The host could read the text at all, whatever it found. An app that never can is not asked again and
    // again just for a capital, since every question holds up a Space. The host clears this for a new window.
    bool answered=false;
    unsigned startMisses{};
    bool wouldCapitalAtStart(char16_t delimiter) const {
        if (!tryStart || startMisses>=3 || !capitalsOn() || (!needsProof() && !maybeStop)) return false;
        Session copy=*this;
        copy.capitalNext=copy.capitalLine=true;
        copy.decide(delimiter);
        return copy.capitalOnly;
    }
    template<class Allowed,class Confirm>
    Action end(char16_t delimiter,bool approved,Allowed allowed,Confirm confirm) {
        syncWords();
        bool permitted=approved,proven=false;
        const bool phr=wouldPhraseCorrect(delimiter);
        const bool imm=!phr && wouldCorrect(delimiter);
        const bool del=!phr && delimiter==u' ' && wouldDelayCorrect();
        const bool open=wouldCapitalAtStart(delimiter);
        if (phr || imm || del || open) {
            tryStart=false;
            confirmedStart=confirmedStop=answered=false;
            const bool moved=needsProof();
            const bool askStop=!moved && maybeStop && open;
            permitted=allowed();
            // Confirm after caret move (needsProof), or before any multi-word / 1-word-late edit.
            proven=permitted && (moved || askStop || phr || del) && confirm();
            // The host judges the field again while it confirms. A "no" to the field stops the plain fix as well.
            if (permitted && !proven) permitted=allowed();
            if (proven && moved && confirmedStart) capitalNext=capitalLine=true;
            else if (proven && (moved || askStop) && confirmedStop) { capitalNext=true; capitalLine=false; }
            if (proven || answered) startMisses=0;
            else if (open && permitted) ++startMisses;
        }
        return type(delimiter,permitted,proven);
    }
    template<class Allowed,class Confirm>
    Action space(bool approved,Allowed allowed,Confirm confirm) { return end(u' ',approved,allowed,confirm); }
    template<class Allowed,class Confirm>
    Action enter(bool approved,Allowed allowed,Confirm confirm) { return end(u'\n',approved,allowed,confirm); }

    // Space or Enter also ends a word. Permitted is false in password fields and the like.
    Action type(char16_t c,bool permitted,bool proven=false) {
        syncWords();
        clearUndo();
        clearLast();
        if (c!=u' ' && c!=u'\n') {
            missedLen=0;
            if (!permitted) clearLine();
            else linePush(c);
            if (n==capacity) overflow=true;
            else word[n++]=c;
            return {};
        }
        const bool isCode=!overflow && n && codeLike(word,n);
        if (isCode) codeScore=codeScore+2>4 ? 4 : codeScore+2;
        else if (!overflow && n && codeScore) --codeScore;

        Action a{};
        bool phraseApplied=false,wider=false;
        char16_t resolved[actionCap]{};
        size_t resolvedLen=0;
        if ((!lost || proven) && !overflow && permitted) {
            study();
            // Check 2-3 word personal or overlay phrase first when span is proven.
            if (!lost && proven && hasSpanRules() && trail[0].len) {
                Action phr{};
                if (matchSpan(c,phr,nullptr,nullptr)) {
                    a=phr;
                    phraseApplied=true;
                }
            }
            if (!phraseApplied) {
                a=decide(c);
                resolvedLen=resolvedCurrent(a,resolved);
                // Try a 1-word-late edit (standalone OR combined with the just-corrected current word,
                // e.g. "What ar u " -> "What are you ", "about m hosue " -> "about my house ") when confirmed.
                // If proof failed on a combined edit, we keep the immediate current-word fix intact.
                if (c==u' ' && !lost && proven) {
                    const Action saved=a;
                    const size_t savedBefore=beforeLength,savedKeep=keepLength;
                    const unsigned savedAfter=afterLength;
                    const bool savedOwn=ownFix;
                    char16_t savedBuf[sizeof before/sizeof *before]{};
                    if (savedBefore) memcpy(savedBuf,before,savedBefore*sizeof *before);
                    const Action combined=decideDelayed(resolved,resolvedLen);
                    if (combined.swallow) { a=combined; wider=true; }
                    else if (saved.swallow) {
                        beforeLength=savedBefore; keepLength=savedKeep; afterLength=savedAfter; ownFix=savedOwn;
                        if (savedBefore) memcpy(before,savedBuf,savedBefore*sizeof *before);
                    }
                }
            }
        }
        const bool wasStart=sentenceStart || capitalNext,wasNumber=prevNumber,wasTitled=capitalNext && capitalsOn();
        // Prepare next held word ONLY when this word was plain letters, uncorrected, on Space, and prose.
        Held nextHeld{};
        missedLen=0;
        if (c==u' ' && !a.swallow && !lost && !overflow && permitted && !isCode && n>=1 && n<=32) {
            bool plain=true;
            for (size_t i=0;i<n;++i) if (!letter(word[i])) { plain=false; break; }
            if (plain) {
                memcpy(nextHeld.word,word,n*sizeof *word);
                nextHeld.len=n;
                memcpy(nextHeld.prev,previous,sizeof previous);
                nextHeld.prevNumber=prevNumber;
                nextHeld.sentenceStart=sentenceStart;
            }
        }
        // Track an unfixed non-word (only when opt-in suggestions are on and the left boundary is known/proven)
        // so an immediate Backspace right after Space can learn from the manual repair.
        if (c==u' ' && (!lost || proven) && !overflow && permitted && !isCode && n>=2 && n<=32 && learn && suggest) {
            const bool unfixed=!a.swallow || (capitalOnly && !wider && !phraseApplied && resolvedLen==n);
            if (unfixed) {
                const char16_t* src=a.swallow ? resolved : word;
                bool plain=true;
                for (size_t i=0;i<n;++i) if (!letter(src[i])) { plain=false; break; }
                if (plain && !everydayWord(src,n)) {
                    memcpy(missedWord,src,n*sizeof *src);
                    missedLen=n;
                }
            }
        }
        if (c==u' ' && n && n<=64 && !overflow && permitted && (!lost || proven) && !phraseApplied && !wider) {
            memcpy(last.typed,word,n*sizeof *word);
            last.typedLength=n;
            last.shownLength=resolvedLen;
            memcpy(last.shown,resolved,resolvedLen*sizeof *resolved);
            memcpy(last.prev,previous,sizeof previous);
            last.prevNumber=prevNumber;
            last.capital=capitalNext && capitalsOn();
            last.spaced=true;
        }
        // With only its capital changed, the word may still be fixed once the next one is known ("wy is").
        if (c==u' ' && a.swallow && capitalOnly && !wider && !phraseApplied && !isCode && n<=32 && resolvedLen==n) {
            bool plain=true;
            for (size_t i=0;i<n;++i) if (!letter(resolved[i])) { plain=false; break; }
            if (plain) {
                memcpy(nextHeld.word,resolved,n*sizeof *resolved);
                nextHeld.len=n;
                memcpy(nextHeld.prev,previous,sizeof previous);
                nextHeld.prevNumber=prevNumber;
                nextHeld.sentenceStart=true;
            }
        }
        // After a click this may be the tail of a longer word. A real word is still a fair
        // hint, since the word before only helps to choose between corrections.
        const bool half=lost && !proven && (n<3 || !dictionaryWord(word,n));
        if (c==u'\n' || overflow || !permitted || !n || isCode) {
            clearPrevious();
            clearHeld();
            clearTrail();
        } else if (half) {
            // Keep trail for 2-3 word phrases (e.g. clicking into a box and immediately typing "whts up ");
            // phrase edits always verify exact left/right word boundaries via proofSpan before changing text.
            clearPrevious();
            clearHeld();
            pushTrail(word,n);
        } else if (phraseApplied) {
            remember(a.text,a.length ? a.length-1 : 0);
            clearHeld();
            clearTrail();
        } else if (a.swallow) {
            char16_t now[actionCap]{};
            size_t size=n>=a.back ? n-a.back : 0;
            if (size+a.length<=actionCap) {
                memcpy(now,word,size*sizeof *word);
                for (size_t i=0;i+1<a.length;++i) now[size++]=a.text[i]; // without the space
                remember(now,size);
                pushTrail(now,size);
            } else {
                clearPrevious();
                clearTrail();
            }
            held=nextHeld;
        } else {
            remember(word,n);
            pushTrail(word,n);
            held=nextHeld;
        }
        if (trail[0].len && !half && !phraseApplied && !wider && n && n<=32) {
            memcpy(trail[0].typed,word,n*sizeof *word);
            trail[0].typedLen=n;
            trail[0].start=wasStart;
            trail[0].afterNumber=wasNumber;
            trail[0].titled=wasTitled;
        }
        sentenceStart=c==u'\n' || (!overflow && n && endsSentence(word,n));
        // Update rolling line tail (RAM-only, cleared on Enter/password) before judging sentence end.
        if (c==u'\n' || !permitted) clearLine();
        else if (a.swallow) lineApply(a);
        else linePush(c);
        // Kept while the field is still being judged: no capital is written before it is approved.
        if (c==u'\n') capitalNext=capitalLine=true;
        else if (overflow || isCode) capitalNext=capitalLine=false;
        else if (n || (lineLen && lineTail[lineLen-1]==u' ')) {
            capitalNext=(n && closesSentence(word,n)) || (lineLen && lineTail[lineLen-1]==u' ' && endsWithSentence(lineTail,lineLen));
            capitalLine=false;
        } // a second space changes nothing
        // If we walked back into unknown text (beyond lineTail) and typed "." / "!" / "?" + Space onto the end of an
        // existing word, ask the host once on the next word whether a closed sentence sits before it.
        const bool endedUnknownStop=c==u' ' && lost && !overflow && !isCode && !capitalNext && n>=1 && n<=2 &&
            (word[n-1]==u'.' || word[n-1]==u'!' || word[n-1]==u'?');
        maybeStop=endedUnknownStop;
        if (endedUnknownStop) tryStart=true;
        clearWord();
        lost=false;
        return a;
    }

    // Is there a word the shortcut could work on?
    bool fixable() const { return last.typedLength || (n>1 && n<=64 && !overflow); }
    // Asked for by the user: the next best guess for that word, and after the last one the typed word again.
    // Confirm is needed only when the caret was moved before this word.
    template<class Confirm>
    Action fixLast(Confirm confirm) {
        syncWords();
        Action a{};
        missedLen=0;
        if (!last.typedLength) {
            if (!fixable() || (needsProof() && !confirm())) return a;
            memcpy(last.typed,word,n*sizeof *word);
            memcpy(last.shown,word,n*sizeof *word);
            last.typedLength=last.shownLength=n;
            memcpy(last.prev,previous,sizeof previous);
            last.prevNumber=prevNumber;
            last.capital=capitalNext && capitalsOn();
            lost=false;
        }
        size_t start=0,end=last.typedLength;
        while (start<end && !letter(last.typed[start])) ++start;
        while (end>start && !letter(last.typed[end-1])) --end;
        const size_t len=end-start;
        if (len<2 || len>30) return a;
        bool upper=true;
        if (!last.asked) {
            char w[33]{};
            for (size_t i=0;i<len;++i) {
                const char16_t c=last.typed[start+i];
                if (!letter(c)) return a; // codes, links, words with an apostrophe
                w[i]=letters.code(c);
            }
            Policy pol=policy;
            pol.prevNumber=last.prevNumber;
            last.count=guesses(w,len,habits,start ? nullptr : last.prev,&pol,last.guess);
            last.asked=true;
        }
        for (size_t i=start;i<end;++i) upper=upper && isBig(last.typed[i]);
        const bool title=isBig(last.typed[start]) || last.capital;
        char16_t now[80]{};
        size_t size=0;
        // Skip a guess that is already there, as when Space has just made that fix.
        for (unsigned tries=0;tries<=last.count;++tries) {
            const unsigned at=last.next;
            last.next=(last.next+1)%(last.count+1);
            memset(now,0,sizeof now);
            size=0;
            if (at==last.count) { memcpy(now,last.typed,last.typedLength*sizeof *now); size=last.typedLength; }
            else {
                char16_t g[36]{};
                const size_t length=toText(last.guess[at],g);
                if (last.typedLength-len+length+1>actionCap) continue;
                for (size_t i=0;i<start;++i) now[size++]=last.typed[i];
                for (size_t i=0;i<length;++i) {
                    now[size++]=upper || (title && !i) ? toBig(g[i]) : g[i];
                }
                for (size_t i=end;i<last.typedLength;++i) now[size++]=last.typed[i];
            }
            if (size!=last.shownLength || memcmp(now,last.shown,size*sizeof *now)) break;
            size=0;
        }
        if (!size) return a;
        const size_t tail=last.spaced ? 1 : 0;
        size_t same=0;
        while (same<size && same<last.shownLength && now[same]==last.shown[same]) ++same;
        if (size-same+tail>actionCap || last.typedLength+tail>sizeof before/sizeof *before) return a;
        a.swallow=true;
        a.back=static_cast<unsigned>(last.shownLength-same+tail);
        for (size_t i=same;i<size;++i) a.text[a.length++]=now[i];
        if (tail) a.text[a.length++]=u' ';
        memcpy(last.shown,now,sizeof now);
        last.shownLength=size;
        clearUndo();
        const bool back=size==last.typedLength && !memcmp(now,last.typed,size*sizeof *now);
        if (!back) {
            memcpy(before,last.typed,last.typedLength*sizeof *before);
            beforeLength=last.typedLength;
            if (tail) before[beforeLength++]=u' ';
            afterLength=static_cast<unsigned>(size+tail);
            ownFix=true; // asked for, so undoing it says nothing about the word
        }
        settle(now,size);
        lineApply(a);
        return a;
    }

    // Puts back exactly what was typed and leaves that word alone from now on.
    // The user's own corrections stay in force: undoing one counts only once.
    Action undo() {
        Action a{};
        missedLen=0;
        if (!beforeLength || beforeLength>actionCap) return a;
        a.back=afterLength;
        for (size_t i=0;i<beforeLength;++i) a.text[a.length++]=before[i];
        a.swallow=true;
        size_t start=0,end=keepLength ? keepLength : beforeLength;
        while (start<end && !letter(before[start])) ++start;
        while (end>start && !letter(before[end-1])) --end;
        if (last.typedLength) { // the shortcut may still be used on what was typed
            memcpy(last.shown,last.typed,sizeof last.typed);
            last.shownLength=last.typedLength;
            last.next=0;
        }
        if (last.typedLength && !last.spaced) settle(last.typed,last.typedLength);
        else {
            remember(before,beforeLength-1);
            clearHeld();
            clearTrail();
        }
        if (spaceFix) {
            char16_t one[33]{};
            if (const size_t k=glued(before,beforeLength,one)) setAside(one,k); // until QuietType closes, never saved
        }
        if (!ownFix && end>start) {
            if (!learn) setAside(before+start,end-start);
            else if (habits) { habits->keep(before+start,end-start); learned=true; }
        }
        clearUndo();
        lineApply(a);
        return a;
    }

private:
    // The word of the shortcut now reads like this, so what follows is judged by it.
    void settle(const char16_t* s,size_t size) {
        if (last.spaced) {
            remember(s,size);
            clearHeld();
            clearTrail();
            pushTrail(s,size);
        } else if (size<=capacity) {
            clearWord();
            memcpy(word,s,size*sizeof *word);
            n=size;
        } else reset();
    }
    // Counts the kind of slip, never the word. Needs a clear case: what you typed
    // first was not a word, what you ended with is, and one slip explains it.
    // Words undone while learning is off are left alone until the app closes.
    static constexpr unsigned asideMost=32;
    char aside[asideMost][keyBytes]{};
    unsigned asideNext{};
    void setAside(const char16_t* s,size_t size) {
        char w[keyBytes]{};
        if (!Habits::lower(s,size,w) || leftAlone(s,size)) return;
        memcpy(aside[asideNext],w,sizeof w);
        asideNext=(asideNext+1)%asideMost;
    }
    bool leftAlone(const char16_t* s,size_t size) const {
        return (habits && habits->knows(s,size)) || isAside(s,size);
    }
    bool isAside(const char16_t* s,size_t size) const {
        char w[keyBytes]{};
        if (!aside[0][0] || !Habits::lower(s,size,w)) return false;
        for (const auto& a : aside) if (!strcmp(a,w)) return true;
        return false;
    }
    static unsigned editDist(const char* a,size_t la,const char* b,size_t lb,unsigned maxDist) {
        if (la>32 || lb>32) return maxDist+1;
        if (la>lb ? la-lb>maxDist : lb-la>maxDist) return maxDist+1;
        uint8_t prev2[34]{},prev[34]{},cur[34]{};
        for (size_t j=0;j<=lb;++j) prev[j]=static_cast<uint8_t>(j);
        for (size_t i=1;i<=la;++i) {
            cur[0]=static_cast<uint8_t>(i);
            unsigned rowMin=cur[0];
            for (size_t j=1;j<=lb;++j) {
                const uint8_t cost=a[i-1]==b[j-1] ? 0 : 1;
                uint8_t v=static_cast<uint8_t>(prev[j]+1);
                if (cur[j-1]+1<v) v=static_cast<uint8_t>(cur[j-1]+1);
                if (prev[j-1]+cost<v) v=static_cast<uint8_t>(prev[j-1]+cost);
                if (i>1 && j>1 && a[i-1]==b[j-2] && a[i-2]==b[j-1] && prev2[j-2]+1<v)
                    v=static_cast<uint8_t>(prev2[j-2]+1);
                cur[j]=v;
                if (v<rowMin) rowMin=v;
            }
            if (rowMin>maxDist) return maxDist+1;
            memcpy(prev2,prev,lb+1);
            memcpy(prev,cur,lb+1);
        }
        return prev[lb];
    }
    static unsigned maxRepairDist(size_t la,size_t lb) {
        const size_t mn=la<lb ? la : lb;
        return mn<4 ? 1 : mn<6 ? 2 : 3;
    }
    // Lowercase or Titlecase word (rejects ALLCAPS/camelCase).
    static bool plainRepairWord(const char16_t* s,size_t len,char (&out)[33]) {
        if (len<1 || len>32) return false;
        for (size_t i=1;i<len;++i) if (isBig(s[i])) return false;
        return toCodes(s,len,out);
    }
    static bool sameDecision(const Decision& d,const char* to) {
        if (!d.rule) return false;
        char16_t text[36]{};
        const size_t size=toText(to,text);
        return d.length==size && !memcmp(d.replacement,text,size*sizeof *text);
    }
    void recordSuggestion(const char* from,const char* to) {
        if (!learn || !suggest || !from[0] || !to[0] || !strcmp(from,to)) return;
        char16_t from16[36]{},to16[36]{};
        char fromKeyText[keyBytes]{},toKeyText[keyBytes]{};
        const size_t flen=toText(from,from16),tlen=toText(to,to16);
        if (!toKey(from16,flen,fromKeyText,sizeof fromKeyText) || !toKey(to16,tlen,toKeyText,sizeof toKeyText)) return;
        if (fixes && fixes->find(fromKeyText)>=0) return;
        const auto autoEng=(flen>=3 && engineRules(qtpkEnglishWords)) ? english(from16,flen,false) : Decision{};
        if (sameDecision(autoEng,to)) return;
        Policy pol=policy;
        pol.slang=overlay ? overlay->resolveSlang(policy.slang) : policy.slang;
        const auto d=engine(from16,flen,effectiveCare(),habits,nullptr,nullptr,&pol);
        if (!sameDecision(d,to)) suggestions.record(fromKeyText,toKeyText,language);
    }
    void study() {
        size_t end=n;
        while (end && !letter(word[end-1])) --end;
        // Resolve any deferred 1->2 word split repair (e.g. "generales" -> "general is").
        if (splitFrom[0]) {
            char pFrom[33]{},pFirst[33]{};
            const unsigned pDist=splitDist;
            memcpy(pFrom,splitFrom,sizeof pFrom);
            memcpy(pFirst,splitFirst,sizeof pFirst);
            splitFrom[0]=0; splitFirst[0]=0; splitDist=0;
            bool splitMatched=false;
            if (learn && !lost && !overflow && end>=1 && end<=20 && dictionaryWord(word,end)) {
                char second[33]{};
                if (plainRepairWord(word,end,second)) {
                    const size_t l1=strlen(pFirst),l2=strlen(second);
                    if (l1+l2<=32 && l1+1+l2<=32) {
                        char joined[33]{},spaced[33]{};
                        memcpy(joined,pFirst,l1); memcpy(joined+l1,second,l2+1);
                        memcpy(spaced,pFirst,l1); spaced[l1]=' '; memcpy(spaced+l1+1,second,l2+1);
                        const unsigned dj=editDist(pFrom,strlen(pFrom),joined,l1+l2,2);
                        if (dj<=2 && dj<pDist) {
                            recordSuggestion(pFrom,spaced);
                            splitMatched=true;
                        }
                    }
                }
            }
            if (!splitMatched && learn) {
                const size_t fl=strlen(pFrom),tl=strlen(pFirst);
                const unsigned lim=maxRepairDist(fl,tl);
                if (pDist<=lim && (pDist==1 || pFrom[0]==pFirst[0] || pDist*2<=(fl<tl ? fl : tl)))
                    recordSuggestion(pFrom,pFirst);
            }
        }
        if (!hasLesson()) return;
        if (!dictionaryWord(word,end)) return;
        if (!dictionaryWord(attempt,attemptLength)) {
            const auto slip=classify(attempt,attemptLength,word,end);
            if (slip!=Slip::none) {
                habits->learn(slip);
                learned=true;
            }
        }
        // Track recurring repairs of a non-word, or of a rare word into a far more common one, in RAM only (opt-in).
        if (suggest && likelyRepair(attempt,attemptLength,word,end) && attemptLength>=2 && attemptLength<=32 && end>=2 && end<=32) {
            char from[33]{},to[33]{};
            if (plainRepairWord(attempt,attemptLength,from) && plainRepairWord(word,end,to) && strcmp(from,to)) {
                const size_t fl=attemptLength,tl=end;
                if (fl>=tl+2 && editDist(from,tl,to,tl,1)<=1) {
                    memcpy(splitFrom,from,sizeof splitFrom);
                    memcpy(splitFirst,to,sizeof splitFirst);
                    splitDist=editDist(from,fl,to,tl,4);
                } else {
                    const unsigned lim=maxRepairDist(fl,tl);
                    const unsigned d=editDist(from,fl,to,tl,lim);
                    if (d<=lim && (d==1 || from[0]==to[0] || d*2<=(fl<tl ? fl : tl)))
                        recordSuggestion(from,to);
                }
            }
        }
    }
    bool isStandaloneI() const {
        if (!engineRules(qtpkLoneI)) return false;
        size_t start=0,end=n;
        while (start<end && opens(word[start])) ++start;
        while (end>start && !letter(word[end-1]) && (word[end-1]<u'0' || word[end-1]>u'9')) --end;
        if (end-start!=1 || word[start]!=u'i') return false;
        // Skip list markers ("i)", "i." at line start), numbers ("5 i"), and code declarations ("int i", "var i").
        if (prevNumber) return false;
        if (end<n && (word[end]==u')' || (word[end]==u'.' && !previous[0]))) return false;
        if (previous[0]) {
            static const char* const decl[]={"int","var","let","const","auto","unsigned","long","short","char","float","double","for","idx"};
            for (const char* d : decl) if (!strcmp(previous,d)) return false;
        }
        return true;
    }
    Action decide(char16_t delimiter=u' ') {
        const Action a=decideWord(delimiter);
        capitalOnly=false;
        if (!capitalsOn() || codeScore>=2) return a;
        const bool loneI=!a.swallow && isStandaloneI();
        // One word and Enter may be a user name, a search or a file name, so a line start needs a Space.
        if (capitalLine && delimiter==u'\n') return a;
        if (!capitalNext && !loneI) return a;
        const Action c=capital(a,delimiter);
        capitalOnly=c.swallow && !a.swallow;
        return c;
    }
    // Gives the first word of a sentence (or standalone "i") its capital, on top of any fix the word already got.
    // Words with digits, signs or capitals of their own are left as they are.
    Action capital(const Action& a,char16_t delimiter) {
        size_t start=0,end=n;
        while (start<end && opens(word[start])) ++start;
        while (end>start && !letter(word[end-1]) && (word[end-1]<u'0' || word[end-1]>u'9')) --end;
        const size_t len=end-start;
        if (!len || len>32) return a;
        if (len==1) {
            if (!dictionaryWord(word+start,1)) return a; // "a" is a word, "b" is a letter
            if (engineRules(qtpkLoneI) && word[start]==u'i' && !isStandaloneI()) return a;
        }
        char w[33]{};
        for (size_t i=start;i<end;++i) {
            const char16_t c=word[i];
            const bool small=isSmall(c);
            if (!small && (i==start || (c!=u'\'' && c!=0x2019 && c!=u'-'))) return a;
            w[i-start]=small ? toByte(c) : '-';
        }
        static const char* const brands[]={"iphone","iphones","ipad","ipads","ipod","imac","ios","ebay","macos"};
        for (const char* b : brands) if (!strcmp(b,w)) return a;
        if (overlay && overlay->isProtected(word+start,len)) return a; // a word left alone by Ctrl+Z still gets its capital
        char16_t now[actionCap]{};
        const size_t size=resolvedCurrent(a,now);
        if (size<=start || size-start+1>actionCap || !isSmall(now[start])) return a;
        for (size_t i=start;i<size && now[i]!=u' ';++i) if (isBig(now[i])) return a; // "iPhone" from the user's list
        const char16_t big=toBig(now[start]);
        if (big==now[start]) return a; // no capital in this alphabet
        now[start]=big;
        Action out{};
        out.swallow=true;
        out.back=static_cast<unsigned>(n-start);
        for (size_t i=start;i<size;++i) out.text[out.length++]=now[i];
        out.text[out.length++]=delimiter;
        if (delimiter!=u'\n') {
            beforeLength=0;
            for (size_t i=start;i<n;++i) before[beforeLength++]=word[i];
            before[beforeLength++]=delimiter;
            keepLength=beforeLength;
            afterLength=static_cast<unsigned>(out.length);
            if (!a.swallow) ownFix=true; // undoing just the capital says nothing about the word
        }
        return out;
    }
    // Shift held a moment too long: "THey", "DOn't". Only everyday words, so "IDs", "PCs" and "OAuth" stay.
    static bool heldShift(const char16_t* s,size_t len) {
        if (len<3 || len>32 || !isBig(s[0]) || !isBig(s[1])) return false;
        size_t base=0;
        while (base<len && letter(s[base])) ++base;
        for (size_t i=2;i<base;++i) if (isBig(s[i])) return false;
        if (base<3) return false;
        if (base==len) {
            if (len==3 && s[2]==u's') return false;
            static const char16_t* const brands[]={u"IPhone",u"IPhones",u"IPad",u"IPads",u"IPod",u"IPods",u"IMac",u"EBay"};
            for (const auto* b : brands) {
                size_t i=0;
                while (i<len && b[i]==s[i]) ++i;
                if (i==len && !b[i]) return false;
            }
            return everydayWord(s,len);
        }
        char end[3]{};
        const size_t rest=len-base-1;
        if (!rest || rest>2) return false;
        for (size_t i=0;i<rest;++i) end[i]=s[base+1+i]<128 ? static_cast<char>(s[base+1+i]) : '?';
        if (!strcmp(end,"t")) return s[base-1]==u'n' && (everydayWord(s,base) || everydayWord(s,base-1));
        static const char* const ends[]={"s","re","ve","ll","d"};
        for (const char* x : ends) if (!strcmp(x,end)) return everydayWord(s,base);
        return false;
    }
    Action decideWord(char16_t delimiter) {
        size_t start=0,end=n;
        while (start<end && opens(word[start])) ++start;
        while (end>start && (word[end-1]==u'.' || word[end-1]==u',' || word[end-1]==u'!' || word[end-1]==u'?' ||
            word[end-1]==u';' || word[end-1]==u':' || word[end-1]==u')' || word[end-1]==u'"')) --end;
        const size_t len=end-start;
        if (!len) return {};

        // Layer 2: User's personal "My corrections" (letters only).
        bool allLetters=true;
        bool lettersOrApos=true;
        bool wordy=true; // the same for letters of any alphabet: own fixes and packs may use letters the language lacks
        for (size_t i=start;i<end;++i) {
            if (!Fixes::isWordChar(word[i])) wordy=false;
            if (!letter(word[i])) {
                allLetters=false;
                if (word[i]!=u'\'' && word[i]!=0x2019) lettersOrApos=false;
            }
        }
        if (wordy) {
            char16_t mine[65]{};
            const size_t mineLength=fixes ? fixes->apply(word+start,len,mine) : 0;
            if (mineLength) return replace(start,end,mine,mineLength,true,delimiter);
        }
        // Layer 1: User personal undone words ALWAYS win over shared overlays and base pack.
        if (allLetters && leftAlone(word+start,len)) return {};

        // Layer 3/4: Active CompiledOverlay (protect beats replace within & above layers).
        if (overlay) {
            if (wordy) {
                char16_t ov[65]{};
                const size_t ovLen=overlay->applySingle(word+start,len,ov);
                if (ovLen) return replace(start,end,ov,ovLen,false,delimiter);
            }
            if (overlay->isProtected(word+start,len)) return {};
        }

        if (lettersOrApos && codeScore<2 && heldShift(word+start,len)) {
            char16_t now[33]{};
            memcpy(now,word+start,len*sizeof *now);
            now[1]=toSmall(now[1]);
            return replace(start,end,now,len,false,delimiter);
        }
        if (!allLetters) return {}; // URLs, code, numbers
        if (packWord(word+start,len)) return {};
        auto d=(len>=3 && engineRules(qtpkEnglishWords)) ? english(word+start,len,false) : Decision{};
        if (!d.rule) {
            Policy pol{};
            pol.slang=overlay ? overlay->resolveSlang(policy.slang) : policy.slang;
            pol.confusables=(overlay ? overlay->resolveConfusables(policy.confusables) : policy.confusables) && codeScore<2;
            pol.phonetic=(overlay ? overlay->resolvePhonetic(policy.phonetic) : policy.phonetic) && codeScore<2;
            pol.prevNumber=prevNumber;
            pol.sentenceStart=sentenceStart && start==0;
            pol.clauseEnd=delimiter==u'\n' || end<n;
            pol.layout=policy.layout;
            char earlier[33];
            wordBefore(previous,n,earlier);
            d=engine(word+start,len,effectiveCare(),habits,start ? nullptr : previous,nullptr,&pol,start ? nullptr : earlier);
        }
        if (!d.rule) return {};
        return replace(start,end,d.replacement,d.length,false,delimiter);
    }
    Action replace(size_t start,size_t end,const char16_t* with,size_t size,bool own,char16_t delimiter) {
        const size_t len=end-start;
        if (n>=capacity || size+(n-end)+1>actionCap) return {};
        // Rewrite only from the first letter that differs.
        size_t same=0;
        while (same<len && same<size && word[start+same]==with[same]) ++same;
        if (same==len && same==size) return {}; // already as wanted
        Action a{};
        a.swallow=true;
        a.back=static_cast<unsigned>(n-start-same);
        for (size_t i=same;i<size;++i) a.text[a.length++]=with[i];
        for (size_t i=end;i<n;++i) a.text[a.length++]=word[i];
        a.text[a.length++]=delimiter;
        // Enter may send a message or change lines, so never arm Ctrl+Z replay across it.
        if (delimiter!=u'\n') {
            beforeLength=0;
            for (size_t i=start;i<n;++i) before[beforeLength++]=word[i];
            before[beforeLength++]=delimiter;
            keepLength=beforeLength;
            afterLength=static_cast<unsigned>(size+(n-end)+1);
            ownFix=own;
        }
        return a;
    }
};
}
