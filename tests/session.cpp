// Drives the tracker against a plain text buffer, the way an editor would.
#include <stdio.h>
#include <stdlib.h>
#include "session.h"
#include "../windows/scintilla.h"
#include "../windows/accessible_text.h"

static unsigned checks,failures;
struct Editor {
    quiet::Habits h;
    quiet::Session s;
    char16_t text[512]{};
    size_t n{};
    bool permitted=true;
    Editor() { s.habits=&h; s.fresh(); }
    Editor(const Editor&)=delete;
    unsigned count(quiet::Slip k) const { return h.counts[static_cast<unsigned>(k)]; }
    unsigned total() const { unsigned n=0; for (auto c : h.counts) n+=c; return n; }
    void apply(const quiet::Action& a) {
        n=a.back<=n ? n-a.back : 0;
        for (size_t i=0;i<a.length;++i) text[n++]=a.text[i];
    }
    bool matchTail(const char16_t* span,size_t len) const {
        if (!len || len>n) return false;
        if (n>len && text[n-len-1]!=u' ' && text[n-len-1]!=u'\n') return false;
        for (size_t i=0;i<len;++i) if (text[n-len+i]!=span[i]) return false;
        return true;
    }
    Editor& type(const char* p) {
        for (;*p;++p) {
            if (*p=='\b') { s.backspace(); if (n) --n; continue; }
            // The same path as the live program. Confirm delayed spans against the real buffer,
            // while keeping post-reset unproven tests false unless explicitly proven.
            const auto confirm=[&] {
                if (s.needsProof()) return false;
                char16_t span[80]{};
                const size_t len=s.proofSpan(span,static_cast<char16_t>(*p));
                return matchTail(span,len);
            };
            const auto a=*p==' ' ? s.space(permitted,[&]{ return permitted; },confirm)
                : *p=='\n' ? s.enter(permitted,[&]{ return permitted; },confirm)
                : s.type(static_cast<unsigned char>(*p),permitted);
            if (a.swallow) apply(a);
            else text[n++]=static_cast<unsigned char>(*p);
        }
        return *this;
    }
    Editor& fix(unsigned times=1) { while (times--) { const auto a=s.fixLast([]{ return false; }); if (a.swallow) apply(a); } return *this; }
    Editor& undo() { const auto a=s.undo(); if (a.swallow) apply(a); return *this; }
    void expect(const char* want,int line) {
        ++checks;
        bool ok=true;
        size_t i=0;
        for (;want[i];++i) ok=ok && i<n && text[i]==static_cast<unsigned char>(want[i]);
        if (!ok || i!=n) {
            ++failures;
            printf("Line %d: wanted \"%s\" got \"",line,want);
            for (size_t j=0;j<n;++j) putchar(static_cast<char>(text[j]));
            puts("\"");
        }
    }
};
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("Line %d failed\n",__LINE__); } } while (0)
#define EXPECT(e,want) (e).expect(want,__LINE__)

// English on a Spanish keyboard: words with foreign letters stay as they are, before, inside and after them.
static void foreignLetters() {
    { Editor e; e.type("ma\xf1" "ana teh ni\xf1o "); EXPECT(e,"ma\xf1" "ana the ni\xf1o "); }
    { Editor e; e.type("we \xe1teh recieve\xe9 teh\xf1 recieve "); EXPECT(e,"we \xe1teh recieve\xe9 teh\xf1 receive "); }
}

static const char* const yoKept[]={"yo what is up ","hey yo ","ok yo ","what up yo ","mr yu is here "};
static const char* const realWordsKept[]={"he is practising judo ","a thin line ","my foe is ","the nor gate ","run git status ","a wee bit ","he had to ","we ve been ","lazy ass and "};
int main() {
    quiet::engineStart();
    FILE* qf=fopen("build/en.qtpk","rb");
    if (!qf) { printf("Missing build/en.qtpk\n"); return 1; }
    fseek(qf,0,SEEK_END);
    const long qsz=ftell(qf);
    fseek(qf,0,SEEK_SET);
    uint8_t* qbuf=qsz>0 ? static_cast<uint8_t*>(malloc(static_cast<size_t>(qsz))) : nullptr;
    if (!qbuf || fread(qbuf,1,static_cast<size_t>(qsz),qf)!=static_cast<size_t>(qsz)) { fclose(qf); free(qbuf); return 1; }
    fclose(qf);
    // Verify integrity rejection on a single flipped byte, and safe abstain when no base pack is active.
    { qbuf[qsz-1]^=1;
      quiet::QtpkView bad{};
      CHECK(!bad.mount(qbuf,static_cast<size_t>(qsz)));
      qbuf[qsz-1]^=1;
      // The same for a file whose hash is right but whose tables are not.
      const auto refused=[&](size_t at,uint32_t value) {
          uint32_t kept{};
          uint64_t hash{};
          memcpy(&kept,qbuf+at,4); memcpy(&hash,qbuf+104,8);
          memcpy(qbuf+at,&value,4);
          const uint64_t fresh=quiet::qtpkHashPayload(qbuf+sizeof(quiet::QtpkHeader),static_cast<size_t>(qsz)-sizeof(quiet::QtpkHeader));
          memcpy(qbuf+104,&fresh,8);
          quiet::QtpkView v{};
          const bool no=!v.mount(qbuf,static_cast<size_t>(qsz)) && !v.valid();
          memcpy(qbuf+at,&kept,4); memcpy(qbuf+104,&hash,8);
          return no;
      };
      quiet::QtpkHeader head{};
      memcpy(&head,qbuf,sizeof head);
      CHECK(refused(offsetof(quiet::QtpkHeader,dictBlockCount),0xffffffffu));
      CHECK(refused(offsetof(quiet::QtpkHeader,revBlockCount),0xffffffffu));
      CHECK(refused(offsetof(quiet::QtpkHeader,wordCount),head.wordCount-1));
      CHECK(refused(head.dictBlocksOff+4,0xf0000000u));
      CHECK(refused(head.revBlocksOff+4,0xf0000000u));
      CHECK(refused(head.followHeadOff+4,0xf0000000u));
      CHECK(refused(head.phoneticOff+4,head.wordCount));
      CHECK(refused(head.confOff+60,0xff000000u)); // a frequency outside the table
      CHECK(refused(head.dictDataOff,0x0a0a0a0au)); // not letters
      CHECK(refused(offsetof(quiet::QtpkHeader,shortFormsOff),0xffffffffu));
      CHECK(refused(offsetof(quiet::QtpkHeader,version),1)); // an older format
      quiet::engineUse(nullptr);
      Editor e; EXPECT(e.type("teh mesage "),"teh mesage "); }
    // Same vocabulary, but without the English confidence adjustment.
    {
        const size_t offset=offsetof(quiet::QtpkHeader,flags);
        const unsigned char saved=qbuf[offset];
        qbuf[offset]&=static_cast<unsigned char>(~quiet::qtpkEnglishWords);
        CHECK(quiet::engineMount(qbuf,static_cast<size_t>(qsz)));
        Editor e; EXPECT(e.type("the spreadhseet "),"the spreadhseet ");
        quiet::engineUse(nullptr);
        qbuf[offset]=saved;
    }
    if (!quiet::engineMount(qbuf,static_cast<size_t>(qsz))) { printf("Failed to mount build/en.qtpk\n"); free(qbuf); return 1; }
    CHECK(quiet::engineReady() && !strcmp(quiet::engineLang(),"en"));
    // English adds no letters. Another language does, and an accent key plus a letter writes one of them.
    CHECK(!quiet::letters.count && !quiet::isSmall(0xe1) && !quiet::isBig(0xc1));
    static const quiet::Letter two[]={{0xe1,0xc1,'a',{}},{0xf1,0xd1,'n',{}}};
    quiet::letters.use(two,2);
    CHECK(quiet::isSmall(0xe1) && quiet::isBig(0xd1) && quiet::toSmall(0xd1)==0xf1 && !quiet::isSmall(0xe9));
    quiet::letters.use(nullptr,0);
    CHECK(quiet::shortForm("mr") && quiet::shortForm("eg") && !quiet::shortForm("cat") && !quiet::shortForm(""));
    { Editor e; EXPECT(e.type("teh quick mesage "),"the quick message "); }
    { Editor e; EXPECT(e.type("Thsi is teh mesage. "),"This is the message. "); }
    { Editor e; EXPECT(e.type("(keyobard) \"paitent,\" becuase! "),"(keyboard) \"patient,\" because! "); }
    { Editor e; EXPECT(e.type("i dont knwo what happend "),"i don't know what happened "); }
    { Editor e; EXPECT(e.type("alot of freinds "),"a lot of friends "); }
    { Editor e; EXPECT(e.type("mesage?"),"mesage?"); EXPECT(e.type(" "),"message? "); }
    { Editor e; EXPECT(e.type("mesage!\n"),"message!\n"); }
    { Editor e; EXPECT(e.type("mesage.com "),"mesage.com "); }
    // Undo: exact text back, once, and the word is left alone afterwards.
    { Editor e; EXPECT(e.type("a wierd, ").undo(),"a wierd, "); EXPECT(e.undo().undo(),"a wierd, "); EXPECT(e.type("wierd Wierd "),"a wierd, wierd Wierd "); }
    { Editor e; EXPECT(e.type("teh x").undo(),"the x"); }
    { Editor e; e.type("teh "); e.s.reset(); EXPECT(e.undo(),"the "); }
    // Backspacing inside the word is followed exactly.
    { Editor e; EXPECT(e.type("mesagee\b "),"message "); }
    { Editor e; EXPECT(e.type("thx\b\behn\b "),"the "); }
    { Editor e; EXPECT(e.type("ab teh\b\b\b\bteh "),"abteh "); }
    // Unknown caret position: nothing until a new word starts.
    { Editor e; e.type("te"); e.s.reset(); EXPECT(e.type("h teh "),"teh the "); }
    // A late focus notice in the middle of a word: the letters stay, but only a confirmed word is changed.
    { Editor e; e.type("te"); e.s.unsure(); EXPECT(e.type("h teh "),"teh the "); }
    { Editor e; e.s.reset(); e.type("te"); e.s.unsure(); e.type("h");
      char16_t span[80]{}; CHECK(e.s.needsProof() && e.s.proofSpan(span)==3 && span[0]==u't' && span[2]==u'h');
      const auto a=e.s.space(true,[]{ return true; },[]{ return true; }); CHECK(a.swallow); e.apply(a); EXPECT(e,"the "); }
    { Editor e; e.type("about m "); e.s.unsure(); EXPECT(e.type("house "),"about m house "); }
    { Editor e; e.permitted=false; EXPECT(e.type("teh mesage "),"teh mesage "); }
    { Editor e; EXPECT(e.type("teh\nteh "),"the\nthe "); }
    // Enter fixes the last word (with punctuation and previous-word context), clears context, and never arms Ctrl+Z replay.
    { Editor e; EXPECT(e.type("ok mesage.\nthsi "),"ok message.\nthis "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("better thn\nthn "),"better than\nthn "); }
    { Editor e; EXPECT(e.type("ok mesage\n"),"ok message\n"); CHECK(!e.s.canUndo()); EXPECT(e.undo(),"ok message\n"); }
    { Editor e; e.permitted=false; EXPECT(e.type("ok mesage\n"),"ok mesage\n"); }
    { Editor e; EXPECT(e.type("keyobard\b\b\b\b\bboard\n"),"keyboard\n"); CHECK(e.count(quiet::Slip::swap)==1); }
    { quiet::Session s; for (const char* p="teh";*p;++p) s.type(static_cast<unsigned char>(*p),true);
      CHECK(!s.type(u'\n',true,false).swallow); }
    { quiet::Session s; for (const char* p="teh";*p;++p) s.type(static_cast<unsigned char>(*p),true);
      const auto a=s.type(u'\n',true,true); CHECK(a.swallow && a.length && a.text[a.length-1]==u'\n' && !s.canUndo()); }
    // Things that are not prose.
    { Editor e; EXPECT(e.type("@teh foo-teh a.teh teh_x teh1 https://teh TEH "),"@teh foo-teh a.teh teh_x teh1 https://teh TEH "); }
    { Editor e; EXPECT(e.type("redis nginx kubectl webpack Siobhan Niamh their form lookout "),"redis nginx kubectl webpack Siobhan Niamh their form lookout "); }
    { Editor e; EXPECT(e.type("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa teh "),"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa the "); }
    { Editor e; EXPECT(e.type("  teh  teh "),"  the  the "); }
    // After a click the word is touched only with proof of what is at the caret.
    { quiet::Session s; for (const char* p="teh";*p;++p) s.type(static_cast<unsigned char>(*p),true);
      ++checks; if (!s.needsProof() || !s.wouldCorrect() || s.type(u' ',true).swallow) { ++failures; puts("Unproven word was edited"); } }
    { quiet::Session s; for (const char* p="teh";*p;++p) s.type(static_cast<unsigned char>(*p),true);
      ++checks; if (!s.type(u' ',true,true).swallow || s.needsProof()) { ++failures; puts("Proven word was not edited"); } }
    // Undone words are remembered in the habits, so they outlive a session.
    { Editor e; e.type("teh ").undo(); CHECK(e.h.wordCount==1 && !strcmp(e.h.words[0],"teh") && e.s.changed() && !e.s.changed());
      Editor f; f.h=e.h; EXPECT(f.type("teh Teh mesage "),"teh Teh message "); f.h.forget(0); EXPECT(f.type("teh "),"teh Teh message the "); }
    { quiet::Habits h; char16_t w[6]=u"aaaaa"; for (int i=0;i<650;++i) { w[0]=u'a'+i%26; w[1]=u'a'+i/26; h.keep(w,5); }
      CHECK(h.wordCount==500 && h.knows(w,5)); w[0]=w[1]=u'a'; CHECK(!h.knows(w,5)); }
    // Your own repairs teach the kind of slip.
    { Editor e; EXPECT(e.type("keyobard\b\b\b\b\bboard "),"keyboard "); CHECK(e.count(quiet::Slip::swap)==1 && e.total()==1 && e.s.changed()); }
    { Editor e; e.type("messs\bage "); CHECK(e.count(quiet::Slip::twice)==1 && e.total()==1); }
    { Editor e; e.type("gsrden\b\b\b\b\barden "); CHECK(e.count(quiet::Slip::neighbor)==1 && e.total()==1); }
    { Editor e; e.type("mrket\b\b\b\barket. "); CHECK(e.count(quiet::Slip::miss)==1 && e.total()==1); }
    // A change of mind, a real word or an unknown result teaches nothing.
    { Editor e; e.type("good\b\b\breat cat\br hello\b\blo xqzt\bv the\b\b\b "); CHECK(e.total()==0 && !e.s.changed()); }
    { Editor e; e.permitted=false; e.type("keyobard\b\b\b\b\bboard "); CHECK(e.total()==0); }
    { Editor e; e.type("ab"); e.s.reset(); e.type("keyobard\b\b\b\b\bboard "); CHECK(e.total()==0); }
    { quiet::Habits h; float w[quiet::slipKinds]; h.weights(w); bool one=true; for (float x : w) one=one && x>.99f && x<1.01f; CHECK(one);
      for (int i=0;i<5000;++i) h.learn(quiet::Slip::swap); h.weights(w); CHECK(w[0]<=3 && w[0]>2 && w[1]>=.4f && h.counts[0]<400); }
    // Your own corrections come first, follow capitals and survive an undo.
    { Editor e; quiet::Fixes f; e.s.fixes=&f;
      CHECK(f.add(u"zqx",3,u"on my way",9) && f.add(u"Adress",6,u"address",7) && f.add(u"iphone",6,u"iPhone",6) && f.add(u"form",4,u"from",4) && f.add(u"teh",3,u"tea",3));
      EXPECT(e.type("zqx, Zqx adress. ADRESS Iphone iPhone form (teh) mesage "),"on my way, On my way address. ADDRESS iPhone iPhone from (tea) message "); }
    { Editor e; quiet::Fixes f; e.s.fixes=&f; f.add(u"zqx",3,u"on my way",9);
      EXPECT(e.type("zqx ").undo().type("zqx "),"zqx on my way "); CHECK(!e.h.wordCount);
      e.permitted=false; EXPECT(e.type("zqx "),"zqx on my way zqx "); f.remove(0); e.permitted=true; EXPECT(e.type("zqx "),"zqx on my way zqx zqx "); }
    { quiet::Fixes f; CHECK(!f.add(u"a",1,u"b",1) && !f.add(u"a b c d",7,u"c",1) && !f.add(u"ab1",3,u"c",1) && !f.add(u"ab",2,u"",0) && !f.add(u"ab",2,u" c",2) && !f.add(u"ab",2,u"c\n",2) && !f.count);
      CHECK(f.add(u"ab",2,u"one",3) && f.add(u"AB",2,u"two",3) && f.count==1 && f.pairs[0].to[1]==u'w'); }
    { Editor e; EXPECT(e.type("im Im IM ive thats Whats (im) is as wensday Waht abt pls "),"I'm I'm IM I've that's What's (I'm) is as Wednesday What about please "); }
    { Editor e; EXPECT(e.type("u Thx btw, idk U Bc a i goin. msg "),"you Thanks by the way, I don't know U Bc a i going. message "); }
    { Editor e; EXPECT(e.type("u ").undo().type("u "),"u u "); }
    // The word before chooses between corrections, and only until the thought ends.
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("better thn more thn and thn "),"better than more than and thn "); } // "and the" is likely too
    { Editor e; EXPECT(e.type("better. thn better\nthn "),"better. thn better\nthn "); }
    { Editor e; e.type("better "); e.s.reset(); e.s.fresh(); EXPECT(e.type("thn "),"better thn "); }
    { Editor e; EXPECT(e.type("bettr thn "),"better than "); }
    { Editor e; EXPECT(e.type("better thn ").undo().type("x better thn "),"better thn x better thn "); }
    { Editor e; e.permitted=false; e.type("better "); e.permitted=true; EXPECT(e.type("thn "),"better thn "); }
    { Editor e; e.s.reset(); EXPECT(e.type("better thn "),"better than "); }
    { Editor e; e.s.reset(); EXPECT(e.type("etter thn "),"etter thn "); }
    // Both neighbours (1-word-late fixes), symbols, short slips and all 5 safety rules.
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("and thn he "),"and then he "); }
    { Editor e; EXPECT(e.type("about m house "),"about my house "); }
    { Editor e; EXPECT(e.type("about m and "),"about me and "); }
    { Editor e; EXPECT(e.type("going t the "),"going to the "); }
    { Editor e; EXPECT(e.type("one o the "),"one of the "); }
    { Editor e; EXPECT(e.type("Wy is "),"Why is "); }
    { Editor e; EXPECT(e.type("WY is "),"WY is "); }
    { Editor e; EXPECT(e.type("Cheyenne, Wy "),"Cheyenne, Wy "); }
    { Editor e; EXPECT(e.type("John M Smith "),"John M Smith "); }
    { Editor e; EXPECT(e.type("5 m tall "),"5 m tall "); }
    { Editor e; EXPECT(e.type("plan b and vitamin c is "),"plan b and vitamin c is "); }
    // Hard negatives: short names at sentence start, sections/types/units must stay untouched.
    { Editor e; EXPECT(e.type("Al is here. Jo is here. Ed is here. Bo is here. "),"Al is here. Jo is here. Ed is here. Bo is here. "); }
    { Editor e; EXPECT(e.type("section a of type b is part c of 10 g of 20 s to "),"section a of type b is part c of 10 g of 20 s to "); }
    // More general bidirectional cases (not hardcoded): different verbs/nouns/pronouns.
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("want t go "),"want to go "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("part o the "),"part of the "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("tell m what "),"tell me what "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("take m car "),"take my car "); }
    // Rule 3: one Ctrl+Z puts both words back verbatim and remembers the undone word.
    { Editor e; EXPECT(e.type("about m house ").undo(),"about m house "); EXPECT(e.type("about m house "),"about m house about m house "); }
    // Rule 4: never reach back across punctuation or newline.
    { Editor e; EXPECT(e.type("about m, house "),"about m, house "); }
    { Editor e; EXPECT(e.type("about m\nhouse "),"about m\nhouse "); }
    { Editor e; EXPECT(e.type("about m (house) "),"about m (house) "); }
    // Rule 1: click/jump in between cancels delayed fix.
    { Editor e; e.type("about m "); e.s.reset(); EXPECT(e.type("house "),"about m house "); }
    // Rule 2: >20 char span is skipped.
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("and thn supercalifragilistic "),"and thn supercalifragilistic "); }
    // Rule 5: skip if the app changed the text itself before Space.
    { Editor e; e.type("about m house"); e.text[6]=u'X'; EXPECT(e.type(" "),"about X house "); }
    // Code-snippet caution: suppresses delayed fixes inside code tokens, recovers in prose.
    { Editor e; EXPECT(e.type("const foo_bar = getElementById(x) about m house "),"const foo_bar = getElementById(x) about m house "); }
    // Step 5: curated real-word confusion pairs (positive cases).
    { Editor e; EXPECT(e.type("come form home "),"come from home "); }
    { Editor e; EXPECT(e.type("come form. "),"come from. "); }
    { Editor e; EXPECT(e.type("come form\n"),"come from\n"); }
    { Editor e; EXPECT(e.type("far form over "),"far from over "); }
    { Editor e; EXPECT(e.type("better then me "),"better than me "); }
    { Editor e; EXPECT(e.type("more then that "),"more than that "); }
    { Editor e; EXPECT(e.type("want too go "),"want to go "); }
    { Editor e; EXPECT(e.type("going too the "),"going to the "); }
    { Editor e; EXPECT(e.type("will loose the "),"will lose the "); }
    { Editor e; EXPECT(e.type("quiet good "),"quite good "); }
    { Editor e; EXPECT(e.type("know weather he "),"know whether he "); }
    { Editor e; EXPECT(e.type("they where here "),"they were here "); }
    { Editor e; EXPECT(e.type("can here me "),"can hear me "); }
    { Editor e; EXPECT(e.type("come hear now "),"come here now "); }
    { Editor e; EXPECT(e.type("write now "),"right now "); }
    { Editor e; EXPECT(e.type("not aloud to "),"not allowed to "); }
    { Editor e; EXPECT(e.type("lose wait and "),"lose weight and "); }
    { Editor e; EXPECT(e.type("world piece is "),"world peace is "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("went their yesterday "),"went there yesterday "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("in there house "),"in their house "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("Your welcome "),"You're welcome "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("Their going "),"They're going "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("Lets try "),"Let's try "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("lets see "),"let's see "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("it lets you "),"it lets you "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("he lets me "),"he lets me "); }
    { Editor e; EXPECT(e.type("What ar you "),"What are you "); }
    { Editor e; EXPECT(e.type("AR headset "),"AR headset "); }
    { Editor e; EXPECT(e.type("for al the "),"for all the "); }
    // Combined 2-word atomic fixes (when current word ALSO fixes immediately, e.g. slang/typo).
    { Editor e; EXPECT(e.type("What ar u "),"What are you "); }
    { Editor e; EXPECT(e.type("What re u "),"What are you "); }
    { Editor e; EXPECT(e.type("What ar yuo "),"What are you "); }
    { Editor e; EXPECT(e.type("about m hosue "),"about my house "); }
    { Editor e; EXPECT(e.type("come form hmoe "),"come from home "); }
    { Editor e; EXPECT(e.type("What ar u ").undo(),"What ar u "); }
    // If app changed the held word so delayed proof fails, still keep the immediate fix ("u" -> "you").
    { Editor e; e.type("What ar u"); e.text[5]=u'X'; EXPECT(e.type(" "),"What Xr you "); }
    // Rare 2-letter Scrabble confusables + hard negatives.
    { Editor e; EXPECT(e.type("in te house "),"in the house "); }
    { Editor e; EXPECT(e.type("why di you "),"why did you "); }
    { Editor e; EXPECT(e.type("are ou going "),"are you going "); }
    { Editor e; EXPECT(e.type("go ut of "),"go out of "); }
    { Editor e; EXPECT(e.type("told er to "),"told her to "); }
    { Editor e; EXPECT(e.type("Re: meeting ER room "),"Re: meeting ER room "); }
    // Undo on a real-word swap puts both words back and stops swapping that word.
    { Editor e; EXPECT(e.type("come form home ").undo(),"come form home "); EXPECT(e.type("come form home "),"come form home come form home "); }
    // Policy toggle disables real-word swaps cleanly.
    // Any real word that hardly fits its neighbours, one slip away from one that does.
    { Editor e; EXPECT(e.type("some od the "),"some of the "); EXPECT(e.undo(),"some od the "); EXPECT(e.type("it. some od the "),"some od the it. some od the "); }
    { Editor e; EXPECT(e.type("i want ti go "),"i want to go "); }
    // A missing space. A word that ends in "a" waits for the next one, since "froma a friend" needs only "from".
    { Editor e; EXPECT(e.type("it came froma "),"it came froma "); EXPECT(e.type("friend "),"it came from a friend ");
      EXPECT(e.undo(),"it came froma friend "); EXPECT(e.type("and "),"it came froma friend and "); }
    { Editor e; EXPECT(e.type("it came froma a "),"it came from a "); EXPECT(e.undo(),"it came froma a "); }
    { Editor e; EXPECT(e.type("i havea dog. "),"i have a dog. "); }
    { Editor e; EXPECT(e.type("it was agreat "),"it was a great "); EXPECT(e.undo(),"it was agreat "); }
    { Editor e; EXPECT(e.type("she got itin time "),"she got it in time "); }
    { Editor e; EXPECT(e.type("our friend anna said "),"our friend anna said "); }
    { Editor e; EXPECT(e.type("i was wantin more "),"i was wantin more "); }
    { Editor e; EXPECT(e.type("i have yo "),"i have yo "); }
    // "u" is a letter after "a" or "the".
    { Editor e; EXPECT(e.type("a u turn "),"a u turn "); }
    { Editor e; EXPECT(e.type("the u shape "),"the u shape "); }
    { Editor e; EXPECT(e.type("love u all "),"love you all "); }
    // The space moves before a letter changes.
    { Editor e; EXPECT(e.type("got he rnose "),"got her nose "); EXPECT(e.undo(),"got he rnose "); }
    { Editor e; EXPECT(e.type("wanted tok now "),"wanted to know "); }
    // "yo" is a word, but not after "will".
    { Editor e; EXPECT(e.type("will yo? "),"will you? "); EXPECT(e.undo(),"will yo? "); }
    { Editor e; EXPECT(e.type("Can yu "),"Can you "); EXPECT(e.type("help, how are yo "),"Can you help, how are you "); }
    { Editor e; e.s.policy.confusables=false; EXPECT(e.type("will yo "),"will yo "); }
    for (const char* s : yoKept) { Editor e; EXPECT(e.type(s),s); }
    // "wat" is "what" before a few words only.
    { Editor e; EXPECT(e.type("wat is "),"what is "); EXPECT(e.undo(),"wat is "); }
    { Editor e; EXPECT(e.type("but wat do you mean "),"but what do you mean "); }
    { Editor e; EXPECT(e.type("the wat is old "),"the wat is old "); }
    { Editor e; EXPECT(e.type("angkor wat is old "),"angkor wat is old "); }
    { Editor e; EXPECT(e.type("but wat for "),"but wat for "); }
    { Editor e; e.s.policy.confusables=false; EXPECT(e.type("wat is "),"wat is "); }
    // Two or three letters, judged by both neighbours.
    { Editor e; EXPECT(e.type("wait fo me "),"wait for me "); EXPECT(e.undo(),"wait fo me "); }
    { Editor e; EXPECT(e.type("he wa here "),"he was here "); EXPECT(e.type("in th house "),"he was here in the house "); }
    { Editor e; e.s.policy.confusables=false; EXPECT(e.type("he wa here "),"he wa here "); }
    { Editor e; e.s.policy.confusables=false; EXPECT(e.type("some od the "),"some od the "); }
    for (const char* s : realWordsKept) { Editor e; EXPECT(e.type(s),s); }
    { Editor e; e.s.policy.confusables=false; EXPECT(e.type("come form home better then me "),"come form home better then me "); }
    // Groups of three: the words on both sides together, or the two before.
    { Editor e; EXPECT(e.type("let em know "),"let me know "); EXPECT(e.undo(),"let em know "); }
    { Editor e; EXPECT(e.type("ask yu about it "),"ask you about it "); }
    { Editor e; EXPECT(e.type("nothing but goo news "),"nothing but good news "); }
    { Editor e; e.s.policy.confusables=false; EXPECT(e.type("let em know "),"let em know "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("let me lnow "),"let me know "); EXPECT(e.undo(),"let me lnow "); }
    // Only while the word before the last one is known and in the same sentence. One letter is left out.
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("me lnow "),"me lnow "); }
    { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("let. me lnow "),"let. me lnow "); }
    { Editor e; e.s.care=quiet::Care::balanced; e.type("let "); e.s.reset(); EXPECT(e.type("me lnow "),"let me lnow "); }
    { Editor e; e.s.care=quiet::Care::eager; EXPECT(e.type("that s all "),"that s all "); }
    // Step 5: hard valid-English negatives (must stay 100% untouched even on balanced).
    { Editor e; e.s.care=quiet::Care::balanced;
      EXPECT(e.type("good form and a form of fill out the form "),"good form and a form of fill out the form "); }
    { Editor e; e.s.care=quiet::Care::balanced;
      EXPECT(e.type("back then we met since then "),"back then we met since then "); }
    { Editor e; e.s.care=quiet::Care::balanced;
      EXPECT(e.type("over there and in their house "),"over there and in their house "); }
    { Editor e; e.s.care=quiet::Care::balanced;
      EXPECT(e.type("your house is your right to keep "),"your house is your right to keep "); }
    { Editor e; e.s.care=quiet::Care::balanced;
      EXPECT(e.type("spoke to many people me too and too loose for "),"spoke to many people me too and too loose for "); }
    { Editor e; e.s.care=quiet::Care::balanced;
      EXPECT(e.type("very quiet here and quite a lot the weather is nice "),"very quiet here and quite a lot the weather is nice "); }
    { Editor e; e.s.care=quiet::Care::balanced;
      EXPECT(e.type("one of the best we were there where are you "),"one of the best we were there where are you "); }
    { Editor e; e.s.care=quiet::Care::balanced;
      EXPECT(e.type("come here please I can hear you right now write a book "),"come here please I can hear you right now write a book "); }
    { Editor e; e.s.care=quiet::Care::balanced;
      EXPECT(e.type("no problem at all peace and quiet a piece of pie "),"no problem at all peace and quiet a piece of pie "); }
    { Editor e; e.s.care=quiet::Care::balanced;
      EXPECT(e.type("not allowed to read aloud to wait for me the weight of "),"not allowed to read aloud to wait for me the weight of "); }
    // Step 6: spelling by sound ("fizishun" -> "physician") and hard negatives.
    { Editor e; EXPECT(e.type("fizishun "),"physician "); }
    { Editor e; EXPECT(e.type("or fizishun "),"or physician "); } // unseen bigram backoff must not block phonetic fix
    { Editor e; EXPECT(e.type("muzishun "),"musician "); }
    { Editor e; EXPECT(e.type("take medisin "),"take medicine "); }
    { Editor e; EXPECT(e.type("konvenient "),"convenient "); }
    { Editor e; EXPECT(e.type("unnesesary "),"unnecessary "); }
    { Editor e; EXPECT(e.type("invisibel "),"invisible "); }
    { Editor e; EXPECT(e.type("fotografy "),"photography "); }
    { Editor e; EXPECT(e.type("sientific "),"scientific "); }
    { Editor e; EXPECT(e.type("fizishun ").undo().type("fizishun "),"fizishun fizishun "); }
    { Editor e; e.s.policy.phonetic=false; EXPECT(e.type("fizishun muzishun "),"fizishun muzishun "); }
    // Phonetic hard negatives: capitalized names, jargon, short words must stay untouched.
    { Editor e; EXPECT(e.type("Fizishun Siobhan Niamh Krzysztof nginx kubectl redis "),"Fizishun Siobhan Niamh Krzysztof nginx kubectl redis "); }
    // Sharing only consonants is not sounding alike: the vowels must be in the same places.
    { Editor e; EXPECT(e.type("the dirstat diffstat compinit filemode "),"the dirstat diffstat compinit filemode "); }
    { Editor e; EXPECT(e.type("magnifesant misalanise aneversarry "),"magnificent miscellaneous anniversary "); }
    // One vowel too many or too few is fine when the spelling is close.
    { Editor e; EXPECT(e.type("sumtimes helecopeter indifinetly espcialy "),"sometimes helicopter indefinitely especially "); }
    { Editor e; EXPECT(e.type("satisfuckshon informashon "),"satisfaction information "); } // "-shon" is "-tion" too
    { Editor e; EXPECT(e.type("the uninterpreted objectsize "),"the uninterpreted objectsize "); }
    // Step 7: Policy::slang toggle (keeps chat slang, still fixes real typos) and QWERTZ keyboard layout.
    { Editor e; e.s.policy.slang=false; EXPECT(e.type("u pls btw idk goin teh becuase "),"u pls btw idk goin the because "); }
    { const auto qwerty=quiet::KeyLayout{}; const auto qwertz=quiet::KeyLayout::qwertz();
      CHECK(qwerty.adjacent('y','t') && !qwerty.adjacent('z','t') && qwerty.adjacent('z','x') && !qwerty.adjacent('y','x'));
      CHECK(qwertz.adjacent('z','t') && !qwertz.adjacent('y','t') && qwertz.adjacent('y','x') && !qwertz.adjacent('z','x'));
      Editor e; e.s.policy.layout=&qwertz; EXPECT(e.type("zogether hozse eyample "),"together house example "); }
    // Scrabble/archaic zero-frequency 2-5 letter ghosts no longer block everyday typos.
    { CHECK(!quiet::dictionaryWord(u"whae",4) && !quiet::dictionaryWord(u"alays",5) && !quiet::dictionaryWord(u"botel",5));
      CHECK(quiet::dictionaryWord(u"what",4) && quiet::dictionaryWord(u"always",6) && quiet::dictionaryWord(u"hotel",5));
      Editor e; EXPECT(e.type("I alays want to appay and cleep at the botel as an ahent who doeks it "),"I always want to apply and sleep at the hotel as an agent who does it ");
      Editor b; b.s.care=quiet::Care::balanced; EXPECT(b.type("jeed somy typy in the roum "),"need some type in the room "); }
    // Overlay packs (.qtpack): parser, static auditor, CompiledOverlay stacking, protect, 1-3 word phrases.
    { quiet::OverlayPack casual{},coding{},phrases{},bad{};
      quiet::OverlayAudit audit{};
      const char* casualTxt=
          "[pack]\n"
          "id = \"casual-chat\"\n"
          "name = \"Casual Chat\"\n"
          "[flags]\n"
          "slang = off\n"
          "care = balanced\n"
          "[protect]\n"
          "bruh\n"
          "ngl\n"
          "teh\n"
          "[replace]\n"
          "omw -> on my way\n"
          "teh -> nope\n"           // same-layer protect must beat replace!
          "hello -> ahoy\n"         // real-word rewrite -> warn-and-allow
          "mygh -> https://github.com/me\n"; // URL shorthand -> warn-and-allow
      CHECK(quiet::parseOverlay(casualTxt,strlen(casualTxt),casual,audit));
      CHECK(audit.ok && audit.protectCount==3 && audit.replaceCount==4 && audit.phraseCount==0);
      CHECK(audit.flagsChanged==2 && audit.realWordRewrites==1 && audit.urlOrPathRewrites==1);
      CHECK(audit.sampleRealCount==1 && !strcmp(audit.sampleRealWords[0],"hello"));

      const char* codingTxt=
          "[pack]\n"
          "id = \"coding\"\n"
          "[flags]\n"
          "care = strict\n"
          "delayed = off\n"
          "phonetic = off\n"
          "confusables = off\n"
          "[protect]\n"
          "ArrayList\n"
          "println\n"
          "omw\n"; // higher-layer protect blocks lower-layer replace
      CHECK(quiet::parseOverlay(codingTxt,strlen(codingTxt),coding,audit));
      CHECK(audit.ok && audit.realWordRewrites==0 && audit.urlOrPathRewrites==0);

      // Single overlay: casual-chat keeps slang & protected words, respects same-layer protect>replace,
      // expands 1-word overlay rules with case preservation, and Layer 1 Ctrl+Z beats overlay!
      quiet::CompiledOverlay ovCasual{};
      const quiet::OverlayPack* s1[]={&casual};
      CHECK(ovCasual.compile(s1,1));
      { Editor e; e.s.overlay=&ovCasual;
        EXPECT(e.type("u pls btw bruh ngl teh becuase omw Omw OMW hello mygh "),
               "u pls btw bruh ngl teh because on my way On my way ON MY WAY ahoy https://github.com/me "); }
      { Editor e; e.s.overlay=&ovCasual;
        EXPECT(e.type("omw ").undo().type("omw "),"omw omw "); } // Layer 1 undo wins over shared pack!
      // Layer 2 (My corrections) wins over overlay protect and overlay replace.
      { quiet::Fixes f{}; f.add(u"bruh",4,u"brother",7); f.add(u"omw",3,u"on the road",11);
        Editor e; e.s.fixes=&f; e.s.overlay=&ovCasual;
        EXPECT(e.type("bruh omw "),"brother on the road "); }

      // Stacked overlays: [coding (top), casual (fallback)]:
      // coding protects `omw` (blocks casual's `omw -> on my way`), forces care=strict & delayed/phonetic/confusables=off,
      // while inheriting `slang = off` from casual!
      quiet::CompiledOverlay ovStack{};
      const quiet::OverlayPack* s2[]={&coding,&casual};
      CHECK(ovStack.compile(s2,2));
      { Editor e; e.s.overlay=&ovStack;
        EXPECT(e.type("omw u ArrayList println about m house fizishun come form home becuase "),
               "omw u ArrayList println about m house fizishun come form home because "); }

      // 2-word and 3-word overlay phrases (longest match, punctuation, Enter, single Ctrl+Z, boundaries).
      const char* phraseTxt=
          "[pack]\n"
          "id = \"phrases\"\n"
          "[replace]\n"
          "i dont -> I don't\n"
          "what ar u -> what are you\n"
          "the way -> the path\n"
          "by the way -> BTW\n";
      CHECK(quiet::parseOverlay(phraseTxt,strlen(phraseTxt),phrases,audit));
      CHECK(audit.ok && audit.phraseCount==4);
      quiet::CompiledOverlay ovPhrases{};
      const quiet::OverlayPack* s3[]={&phrases};
      CHECK(ovPhrases.compile(s3,1));
      { Editor e; e.s.overlay=&ovPhrases;
        EXPECT(e.type("i dont know what ar u doing "),"I don't know what are you doing "); }
      { Editor e; e.s.overlay=&ovPhrases;
        EXPECT(e.type("What ar u? "),"What are you? "); }
      { Editor e; e.s.overlay=&ovPhrases;
        EXPECT(e.type("what ar u\n"),"what are you\n"); }
      { Editor e; e.s.overlay=&ovPhrases;
        EXPECT(e.type("by the way "),"BTW "); } // 3-word phrase beats 2-word phrase
      { Editor e; e.s.overlay=&ovPhrases;
        EXPECT(e.type("what ar u ").undo().type("what ar u "),"what ar u what are you "); } // undo reverts once without blacklisting "what"
      { Editor e; e.s.overlay=&ovPhrases;
        EXPECT(e.type("what. ar u "),"what. ar you "); } // phrase never crosses punctuation; base still fixes standalone "u"
      { Editor e; e.s.overlay=&ovPhrases;
        EXPECT(e.type("what\nar u "),"what\nar you "); } // phrase never crosses newline
      // Unproven phrase (app changed text): phrase safely skipped, graceful fallback to immediate single-word fix!
      { Editor e; e.s.overlay=&ovPhrases;
        e.type("what ar "); e.text[0]=u'X'; // simulate external modification before last word
        EXPECT(e.type("u "),"Xhat ar you "); }
      { Editor e; e.s.overlay=&ovPhrases;
        e.type("by the "); e.text[0]=u'X'; // unproven 3-word phrase stays completely untouched
        EXPECT(e.type("way "),"Xy the way "); }
      // Layer 2 (My Words) 2- and 3-word phrases override shared packs and support punctuation, Enter, and Ctrl+Z.
      { quiet::Fixes pf{};
        CHECK(pf.add(u"i dont",6,u"I don't",7) && pf.add(u"what ar u",9,u"what are you",12) && pf.add(u"by the way",10,u"by the way!",11));
        CHECK(!pf.add(u"a b c d",7,u"too many",8));
        Editor e; e.s.fixes=&pf; e.s.overlay=&ovPhrases;
        EXPECT(e.type("i dont know What ar u? by the way "),"I don't know What are you? by the way! "); // Layer 2 beats ovPhrases "BTW"
        EXPECT(e.type("what ar u\n"),"I don't know What are you? by the way! what are you\n"); }
      { quiet::Fixes pf{}; pf.add(u"what ar u",9,u"what are you",12);
        Editor e; e.s.fixes=&pf;
        EXPECT(e.type("what ar u ").undo(),"what ar u "); }
      // Clicking into a box (lost=true) and immediately typing a 2-word personal phrase starting with a non-word ("whts up").
      { quiet::Fixes pf{}; pf.add(u"whts up",7,u"what's up",9);
        Editor e; e.s.fixes=&pf; e.s.reset();
        EXPECT(e.type("whts up "),"what's up ");
        Editor e2; e2.s.fixes=&pf; e2.s.reset();
        EXPECT(e2.type("Whts up "),"What's up ");
        // Clicking mid-word ("abc" + "whts up ") must still be rejected by proofSpan boundary check!
        Editor e3; e3.s.fixes=&pf; e3.type("abc"); e3.s.reset();
        EXPECT(e3.type("whts up "),"abcwhts up "); }
      // Capital after a full stop: off unless asked for, follows any fix, and undoes cleanly.
      { Editor e; EXPECT(e.type("sjdjsd. what's up "),"sjdjsd. what's up "); }
      { Editor e; e.s.policy.capitals=true;
        EXPECT(e.type("sjdjsd. what's up? teh end! a  dog. (yes) "),"Sjdjsd. What's up? The end! A  dog. (Yes) "); }
      { Editor e; e.s.policy.capitals=true;
        EXPECT(e.type("we use e.g. this vs. that approx. ten, etc. more... and J. smith 1. item p.m. now \"why?\" he "),
               "We use e.g. this vs. that approx. ten, etc. more... and J. smith 1. item p.m. now \"why?\" he "); }
      { Editor e; e.s.policy.capitals=true;
        EXPECT(e.type("ok. iPhone ok. iphone ok. www.x.com ok. file2 ok. b "),"Ok. iPhone ok. iphone ok. www.x.com ok. file2 ok. b "); }
      { Editor e; e.s.policy.capitals=true;
        EXPECT(e.type("done. what ").undo(),"Done. what "); CHECK(!e.h.wordCount); EXPECT(e.type("is it. what\n"),"Done. what is it. What\n"); }
      { Editor e; e.s.policy.capitals=true; e.type("done. "); e.s.reset(); e.type("what "); EXPECT(e,"Done. what "); }
      { Editor e; e.s.policy.capitals=true; quiet::Fixes f; e.s.fixes=&f; f.add(u"omw",3,u"on my way",9); f.add(u"whts up",7,u"what's up",9); f.add(u"iph",3,u"iPhone",6);
        EXPECT(e.type("ok. omw now. whts up. iph "),"Ok. On my way now. What's up. iPhone "); }
      // The "fix last word" shortcut: best guess, next guess, back to what was typed, and undo.
      { Editor e; e.type("come form "); EXPECT(e,"come form "); EXPECT(e.fix(),"come from "); EXPECT(e.undo(),"come form "); CHECK(!e.h.wordCount); EXPECT(e.fix(),"come from "); EXPECT(e.type("here "),"come from here "); }
      { Editor e; EXPECT(e.type("a form").fix(),"a from"); EXPECT(e.undo(),"a form"); EXPECT(e.fix().type(" it "),"a from it "); }
      { Editor e; e.type("the wrld "); const size_t n=e.n; char16_t was[512]; memcpy(was,e.text,sizeof was); (void)n;
        unsigned k=0; do { e.fix(); ++k; } while (k<9 && (e.n!=9 || memcmp(e.text,u"the wrld ",18))); CHECK(k<=6); }
      { Editor e; e.type("(Form), "); EXPECT(e.fix(),"(From), "); }
      { Editor e; e.s.policy.capitals=true; e.type("done. form "); EXPECT(e,"Done. Form "); EXPECT(e.fix(),"Done. From "); EXPECT(e.undo(),"Done. form "); }
      { Editor e; e.type("FORM "); EXPECT(e.fix(),"FROM "); }
      { Editor e; EXPECT(e.type("x7f ").fix(),"x7f "); EXPECT(e.type("don't ").fix(),"x7f don't "); }
      { Editor e; e.type("form "); e.s.reset(); CHECK(!e.s.fixable()); EXPECT(e.fix(),"form "); }
      { Editor e; e.type("form\n"); CHECK(!e.s.fixable()); }
      { Editor e; e.type("form  "); CHECK(!e.s.fixable()); }
      { Editor e; e.type("form \b"); CHECK(!e.s.fixable()); }
      { Editor e; e.permitted=false; e.type("form "); CHECK(!e.s.fixable()); }
      { Editor e; e.s.reset(); e.type("form"); CHECK(e.s.fixable()); EXPECT(e.fix(),"form"); } // moved caret, not confirmed
      { Editor e; e.s.reset(); e.type("form"); const auto a=e.s.fixLast([]{ return true; }); e.apply(a); EXPECT(e,"from"); }
      { Editor e; e.type("teh "); EXPECT(e,"the "); e.fix(); CHECK(e.n!=4 || memcmp(e.text,u"the ",8)); EXPECT(e.undo(),"teh "); CHECK(!e.h.wordCount); }
      // The field may be approved only after the sentence ended. A lone "i" ends a sentence too.
      { Editor e; e.s.policy.capitals=true; e.permitted=false; e.type("done. "); e.permitted=true; EXPECT(e.type("what "),"done. What "); }
      { Editor e; e.s.policy.capitals=true; e.permitted=false; EXPECT(e.type("done. what "),"done. what "); }
      { Editor e; e.s.policy.capitals=true; EXPECT(e.type("so am i. what now "),"So am I. What now "); }
      // The first word of a message or line gets a capital too, but one word and Enter is left alone.
      { Editor e; e.s.policy.capitals=true; EXPECT(e.type("hello there\nwhat now\nok\nyes sir\n"),"Hello there\nWhat now\nok\nYes sir\n"); }
      { Editor e; e.s.policy.capitals=true; EXPECT(e.type("hello ").undo(),"hello "); EXPECT(e.type("there "),"hello there "); }
      { Editor e; e.s.policy.capitals=true; EXPECT(e.type("/help me\niPhone x\n"),"/help me\niPhone x\n"); }
      { Editor e; e.s.policy.capitals=true; EXPECT(e.type("x=1; y\nteh end "),"x=1; y\nThe end "); }
      { Editor e; EXPECT(e.type("wy is "),"why is "); }
      { Editor e; e.s.policy.capitals=true; EXPECT(e.type("wy is "),"Why is "); }
      { Editor e; EXPECT(e.type("hello there\nwhat now "),"hello there\nwhat now "); } // off
      { // After a click the host says whether the word opens the line. It is asked once.
        const auto after=[&](bool start,bool sure,const char* want) {
            Editor e; e.s.policy.capitals=true; e.s.reset(); e.type("hello");
            unsigned asked=0;
            const auto a=e.s.space(true,[]{ return true; },[&]{ ++asked; e.s.confirmedStart=start; return sure; });
            if (a.swallow) e.apply(a); else e.text[e.n++]=u' ';
            CHECK(asked==1); e.expect(want,__LINE__); };
        after(true,true,"Hello "); after(false,true,"hello "); after(true,false,"hello "); }
      // Typing, deleting and typing again: a correct word is asked about every time, not only a corrected one.
      { Editor e; e.s.policy.capitals=true; e.s.reset();
        unsigned asked=0;
        const auto space=[&](bool sure,bool heard) { const auto a=e.s.space(true,[]{ return true; },[&]{ ++asked; e.s.confirmedStart=sure; e.s.answered=heard; return sure; }); if (a.swallow) e.apply(a); else e.text[e.n++]=u' '; };
        for (unsigned round=1;round<=4;++round) { e.type("hello"); space(true,true); EXPECT(e,"Hello "); CHECK(asked==round); e.type("\b\b\b\b\b\b\b"); CHECK(!e.n); }
        for (unsigned i=0;i<5;++i) { e.type("hello"); space(false,true); EXPECT(e,"hello "); e.type("\b\b\b\b\b\b\b"); }
        CHECK(asked==9);  // the app answers, so it is still asked
        for (unsigned i=0;i<5;++i) { e.type("hello"); space(false,false); e.type("\b\b\b\b\b\b\b"); }
        CHECK(asked==12); } // an app that cannot answer is left in peace
      { Editor e; EXPECT(e.type("wierd ").undo(),"wierd "); e.s.policy.capitals=true; EXPECT(e.type("so. wierd sjdjsd. sjdjsd "),"wierd so. Wierd sjdjsd. Sjdjsd "); }
      // A pack may turn sentence capitals on or off for its apps. Without the key the user's setting stands.
      { const auto with=[&](const char* flag,bool base,const char* want) {
            char src[160]; snprintf(src,sizeof src,"[pack]\nid = caps-test\nname = Caps test\n\n[flags]\n%s\n",flag);
            quiet::OverlayPack p{}; quiet::CompiledOverlay c{};
            quiet::OverlayAudit made{}; CHECK(quiet::parseOverlay(src,strlen(src),p,made) && made.ok && made.flagsChanged==1);
            const quiet::OverlayPack* one[]={&p}; CHECK(c.compile(one,1));
            Editor e; e.s.overlay=&c; e.s.policy.capitals=base; e.type("hello there. what now "); e.expect(want,__LINE__); };
        with("capitals = off",true,"hello there. what now "); with("capitals = on",false,"Hello there. What now ");
        with("slang = on",true,"Hello there. What now "); with("slang = on",false,"hello there. what now "); }
      // A missing space between two words people really write next to each other.
      // A space one key early or late, or inside a word. No pack needed.
      { const auto writes=[&](const char* typed,const char* want) { Editor e; e.s.care=quiet::Care::balanced; e.type(typed).expect(want,__LINE__); };
        writes("He was ont he bus ","He was on the bus ");
        writes("one o fthe best ","one of the best ");
        writes("Go tot he shop ","Go to the shop ");
        writes("I'm goingt o do it ","I'm going to do it "); // the first half was already changed
        writes("Th e best a nd more ","The best and more ");
        writes("A nd then ","And then ");
        writes("what kin dof thing ","what kind of thing ");
        writes("on my com puter. ","on my computer. ");
        writes("we ate i nthe park ","we ate in the park ");
        const char* const fine[]={"off he goes ","she said hey to me ","the y value and plan b ","a t shirt ","a bout of flu ","a swell idea ","I sin ",
            "AWS and IIS on Tue ","vitamin a and c ","we ll see ","the system s ","get a long rope ","a tall man sat here ","the doctor sat down ","5 m ore "};
        for (const char* t : fine) writes(t,t);
        writes("he feltt he was ","he felt he was "); // "felt he" is as good as "felt the"
        { Editor e; EXPECT(e.type("was a nd is "),"was a nd is "); } // Careful asks for more
        { Editor e; e.s.care=quiet::Care::balanced; EXPECT(e.type("look int he "),"look in the "); e.undo(); EXPECT(e,"look int he "); EXPECT(e.type("look int he "),"look int he look int he "); }
        { Editor e; quiet::Fixes f; CHECK(f.add(u"ont",3,u"on time",7)); e.s.fixes=&f; EXPECT(e.type("was ont he "),"was on time he "); } }
      { Editor e; EXPECT(e.type("ifyou haveto. willbe itis canyou tobe thankyou "),"if you have to. will be it is can you to be thank you "); }
      { Editor e; EXPECT(e.type("Ifyou see. Thankyou "),"If you see. Thank you "); }
      { Editor e; EXPECT(e.type("so Ifyou "),"so Ifyou "); } // a capital in the middle is a name
      { Editor e; EXPECT(e.type("ithink itis iknow iwant ineed "),"I think it is I know I want I need "); }
      { Editor e; EXPECT(e.type("righ missd somehig whts up "),"right missed something what's up "); }
      // Standalone "i" -> "I" at sentence start and mid-sentence when capitals are on; skips list markers, numbers, and code.
      { Editor e; e.s.policy.capitals=true;
        EXPECT(e.type("i think so. and i went, am i? "),"I think so. And I went, am I? "); }
      { Editor e; e.s.policy.capitals=true;
        EXPECT(e.type("i) first item and 5 i "),"i) first item and 5 i "); }
      { Editor e; e.s.policy.capitals=true;
        EXPECT(e.type("if (x==1) { i = 0; } "),"If (x==1) { i = 0; } "); }
      { Editor e; e.s.policy.capitals=true;
        EXPECT(e.type("use int i and var i "),"Use int i and var i "); }
      // Deleting back over the space and changing the end of the last word: does it end a sentence now?
      { static const char* const back[][2]={
            {"This was sentence, \b\b. but ","This was sentence. But "},{"This was sentence \b. but\n","This was sentence. But\n"},
            {"This was sentence. a\b\b\b. but ","This was sentence. But "},{"This was sentence. b\b\b but ","This was sentence. But "},
            {"This was sentence. \b\b, but ","This was sentence, but "},{"This was sentence. \b\b but ","This was sentence but "},
            {"We need 5 \b. but ","We need 5. but "},{"Ask mr \b. but ","Ask mr. but "},{"See e.g \b. but ","See e.g. but "},
            {"This was sent \bence. but ","This was sentence. But "},{"One two \b\b\b\b\b. but ","One. But "}};
        for (const auto& x : back) { Editor e; e.s.policy.capitals=true; EXPECT(e.type(x[0]),x[1]); }
        { Editor e; EXPECT(e.type("This was sentence, \b\b. but "),"This was sentence. but "); } // option off
        // After a click the host says whether a sentence ends before the word.
        for (int stop=0;stop<2;++stop) { Editor e; e.s.policy.capitals=true; e.s.reset(); e.type("but");
            const auto a=e.s.space(true,[]{ return true; },[&]{ e.s.confirmedStop=stop!=0; e.s.answered=true; return true; });
            CHECK(a.swallow==(stop!=0)); }
        CHECK(quiet::Session::endsWithSentence(u"It was ok. ",11) && !quiet::Session::endsWithSentence(u"It was ok, ",11));
        CHECK(!quiet::Session::endsWithSentence(u"ask Mr. ",8) && !quiet::Session::endsWithSentence(u"",0) && !quiet::Session::endsWithSentence(u"e.g. ",5)); }
      // RAM-only recurring typo suggestions (opt-in: off by default; 2x manual backspace-fix when enabled).
      { Editor e;
        e.type("hlp\b\belp hlp\b\belp ");
        CHECK(e.s.suggestions.count==0); // off by default
        e.s.suggest=true;
        e.type("hlp\b\belp ");
        CHECK(e.s.suggestions.readyCount()==0); // 1x is not enough yet
        e.type("hlp\b\belp ");
        CHECK(e.s.suggestions.readyCount()==1 && !strcmp(e.s.suggestions.items[0].from,"hlp") && !strcmp(e.s.suggestions.items[0].to,"help"));
        e.type("Hlp\b\belp Hlp\b\belp "); // TitleCase merges into existing lowercase entry
        CHECK(e.s.suggestions.readyCount()==1);
        e.type("teh\b\bhe teh\b\bhe "); // already auto-fixed typos are never suggested
        CHECK(e.s.suggestions.readyCount()==1);
        e.s.suggestions.dismiss("hlp");
        e.type("hlp\b\belp "); // dismissed stays hidden
        CHECK(e.s.suggestions.readyCount()==0);
        e.s.suggestions.clear();
        CHECK(e.s.suggestions.count==0); }
      { Editor e; EXPECT(e.type("ifyou ").undo().type("ifyou "),"ifyou ifyou "); }
      { Editor e; EXPECT(e.type("iam here. Iam sure, so iam. IAM "),"I am here. I am sure, so I am. IAM "); }
      // Learning off: nothing counted, suggested or saved, but an undone word is still left alone.
      { Editor e; e.s.learn=false;
        EXPECT(e.type("ifyou ").undo().type("ifyou "),"ifyou ifyou ");
        CHECK(!e.s.changed() && !e.s.habits->wordCount);
        e.type("hlp\b\belp hlp\b\belp ");
        unsigned slips=0; for (const auto c : e.s.habits->counts) slips+=c;
        CHECK(!slips && !e.s.suggestions.count && !e.s.changed());
        e.s.forgetAside(); EXPECT(e.type("ifyou "),"ifyou ifyou help help if you "); }
      // What was learned before still counts, and learning resumes when it is back on.
      { Editor e; e.type("ifyou ").undo(); e.s.learn=false; EXPECT(e.type("ifyou "),"ifyou ifyou ");
        e.s.learn=true; CHECK(e.s.changed()); e.type("ofthe ").undo(); CHECK(e.s.changed() && e.s.habits->wordCount==2); }
      { Editor e; const char* t="github youtube hashmap notepad cannot kubectl dataset setup login onboard macos oneplus icecream startin jonesin todo init thead typeof "; EXPECT(e.type(t),t); }
      // One slip in one word explains these better than two words do.
      { Editor e; e.s.care=quiet::Care::eager; e.type("canno cupon aused "); size_t spaces=0; for (size_t i=0;i<e.n;++i) spaces+=e.text[i]==u' '; CHECK(spaces==3); }
      // Verify all shipped starter .qtpack files parse cleanly with 0 errors and 0 audit warnings.
      const char* starters[]={"packs/overlays/casual-chat.qtpack","packs/overlays/coding.qtpack","packs/overlays/work-polish.qtpack","packs/overlays/fast-typing.qtpack","packs/overlays/legal.qtpack","packs/overlays/design.qtpack","packs/overlays/electronics.qtpack","packs/overlays/medical.qtpack"};
      for (const char* path : starters) {
          FILE* f=fopen(path,"rb");
          CHECK(f!=nullptr);
          if (f) {
              static char buf[65536];
              memset(buf,0,sizeof buf);
              const size_t got=fread(buf,1,sizeof buf-1,f);
              fclose(f);
              quiet::OverlayPack sp{};
              quiet::OverlayAudit sa{};
              CHECK(quiet::parseOverlay(buf,got,sp,sa) && sa.ok && sa.realWordRewrites==0 && sa.urlOrPathRewrites==0);
              if (strstr(path,"coding")) {
                  quiet::CompiledOverlay dev{};
                  const quiet::OverlayPack* one[]={&sp};
                  CHECK(dev.compile(one,1));
                  Editor e; e.s.overlay=&dev; EXPECT(e.type("the iam role "),"the iam role ");
                  Editor c; c.s.overlay=&dev; EXPECT(c.type("wget and chown for systemd on the backedn "),"wget and chown for systemd on the backend ");
              }
              if (strstr(path,"fast-typing")) {
                  quiet::CompiledOverlay fast{};
                  const quiet::OverlayPack* one[]={&sp};
                  CHECK(fast.compile(one,1));
                  const auto writes=[&](const char* typed,const char* want) { Editor e; e.s.overlay=&fast; e.type(typed).expect(want,__LINE__); };
                  writes("for oyu ","for you ");
                  writes("goot to see thi ","good to see this ");
                  writes("He was ont he bus ","He was on the bus ");
                  const char* const fine[]={"off he goes ","AWS and IIS on Tue "};
                  for (const char* x : fine) writes(x,x);
              }
          }
      }

      // Hard security rejects: direct cycle, cross-pack cycle, control bytes, >3 words, unknown section, >64 char rhs.
      const char* cycleTxt="[replace]\nfoo -> bar\nbar -> foo\n";
      CHECK(!quiet::parseOverlay(cycleTxt,strlen(cycleTxt),bad,audit) && audit.cycleCount==1);
      const char* ctrlTxt="[protect]\nab\x01c\n";
      CHECK(!quiet::parseOverlay(ctrlTxt,strlen(ctrlTxt),bad,audit));
      const char* tooManyWords="[replace]\na b c d -> x\n";
      CHECK(!quiet::parseOverlay(tooManyWords,strlen(tooManyWords),bad,audit));
      const char* badSec="[script]\nalert(1)\n";
      CHECK(!quiet::parseOverlay(badSec,strlen(badSec),bad,audit));
      quiet::OverlayPack c1{},c2{};
      CHECK(quiet::parseOverlay("[replace]\nfoo -> bar\n",21,c1,audit));
      CHECK(quiet::parseOverlay("[replace]\nbar -> foo\n",21,c2,audit));
      quiet::CompiledOverlay badStack{};
      const quiet::OverlayPack* cyc[]={&c1,&c2};
      CHECK(!badStack.compile(cyc,2)); }

    // Suggestions: multi-edit repairs, Backspace-after-Space repairs, and 1->2 word splits.
    { quiet::Habits h{}; quiet::Session s; s.habits=&h; s.care=quiet::Care::strict; s.suggest=true; s.fresh();
      const auto typeStr=[&](const char* str) {
          for (const char* p=str;*p;++p) s.type(static_cast<char16_t>(*p),true);
      };
      // 1) Multi-edit repair before Space ("comutr" -> "computer", 2 missing letters, not auto-fixed)
      for (int k=0;k<2;++k) {
          typeStr("comutr");
          for (int b=0;b<3;++b) s.backspace();
          typeStr("puter ");
      }
      const int idx1=s.suggestions.find("comutr");
      CHECK(idx1>=0 && !strcmp(s.suggestions.items[idx1].to,"computer") && s.suggestions.items[idx1].count==2);

      // 2) Backspace-after-Space repair ("generales" + Space + BS + fix -> "general is", 1->2 split)
      for (int k=0;k<2;++k) {
          typeStr("generales ");
          s.backspace(); // delete Space -> back into "generales"
          s.backspace(); s.backspace(); // delete "es" -> "general"
          typeStr(" is ");
      }
      const int idx2=s.suggestions.find("generales");
      CHECK(idx2>=0 && !strcmp(s.suggestions.items[idx2].to,"general is") && s.suggestions.items[idx2].count==2);

      // 3) Deferred single-word flush ("generales" -> "general" followed by unrelated "idea")
      s.suggestions.clear();
      for (int k=0;k<2;++k) {
          typeStr("generales");
          s.backspace(); s.backspace();
          typeStr(" idea ");
      }
      const int idx3=s.suggestions.find("generales");
      CHECK(idx3>=0 && !strcmp(s.suggestions.items[idx3].to,"general") && s.suggestions.items[idx3].count==2);

      // 4) Unrelated word change ("xyzq" -> "apple") is never suggested
      for (int k=0;k<2;++k) {
          typeStr("xyzq");
          for (int b=0;b<4;++b) s.backspace();
          typeStr("apple ");
      }
      CHECK(s.suggestions.find("xyzq")<0);

      // 5) First word of sentence with Capitals ON + Eager mode ("generales " -> "Generales " -> BS -> "General is ")
      s.suggestions.clear();
      s.care=quiet::Care::eager;
      s.policy.capitals=true;
      for (int k=0;k<2;++k) {
          s.fresh();
          typeStr("generales ");
          s.backspace(); // delete Space -> back into "Generales"
          s.backspace(); s.backspace(); // delete "es" -> "General"
          typeStr(" is ");
      }
      const int idx4=s.suggestions.find("generales");
      CHECK(idx4>=0 && !strcmp(s.suggestions.items[idx4].to,"general is") && s.suggestions.items[idx4].count==2);

      // 6) Learning OFF records nothing
      s.suggestions.clear();
      s.learn=false;
      for (int k=0;k<2;++k) {
          typeStr("generales ");
          s.backspace(); s.backspace(); s.backspace();
          typeStr(" is ");
      }
      // 7) Regression: Fix last word clears missedWord (BS after fixLast must not corrupt text)
      s.learn=true;
      s.care=quiet::Care::strict;
      s.policy.capitals=false;
      s.fresh();
      typeStr("comutrs ");
      const auto fx=s.fixLast([]{ return true; });
      CHECK(fx.swallow);
      s.backspace(); s.backspace();
      const auto afterFx=s.type(u' ',true);
      CHECK(!afterFx.swallow);

      // 8) Regression: Click mid-word ("some|") + "hte " + BS + Space must keep lost=true (no "somethe")
      s.reset(); // simulates click after "some"
      typeStr("hte");
      const auto sp1=s.space(false,[]{ return true; },[]{ return false; }); // confirm=false: "somehte" has no left boundary
      CHECK(!sp1.swallow);
      s.backspace();
      const auto sp2=s.space(false,[]{ return true; },[]{ return false; });
      CHECK(!sp2.swallow);

      // 9) "grat" auto-fixes to "great"; obscure Scrabble words don't block Suggestions, everyday words still do.
      { Editor e; EXPECT(e.type("grat "),"great "); }
      s.suggestions.clear();
      s.learn=true; s.suggest=true; s.care=quiet::Care::strict; s.policy.capitals=false;
      for (int k=0;k<2;++k) {
          s.fresh();
          typeStr("cat");
          s.backspace(); s.backspace(); s.backspace();
          typeStr("hat ");
      }
      CHECK(s.suggestions.find("cat")<0);
      // 10) A rare word repaired into a far more common one is suggested. Two everyday words never are.
      static const struct { const char* from; const char* to; bool want; } pairs[]={
          {"hist","this",true},{"ane","and",true},{"hae","have",true},{"yow","you",true},{"wis","was",true},{"hlp","help",true},
          {"form","from",false},{"thy","they",false},{"owe","we",false},{"bee","be",false},{"stationery","stationary",false},{"podcast","broadcast",false}};
      for (const auto& x : pairs) for (int after=0;after<2;++after) {
          Editor e; e.s.suggest=true; e.s.care=quiet::Care::strict;
          for (int k=0;k<2;++k) {
              e.type("the ").type(x.from).type(after ? " \b" : "");
              for (size_t i=0;x.from[i];++i) e.type("\b");
              e.type(x.to).type(" ");
          }
          CHECK((e.s.suggestions.find(x.from)>=0 && e.s.suggestions.readyCount()==1)==x.want);
      }

      // 11) Regression: delete far back past multiple words to "worried", retype ". will " -> works EVEN WITHOUT UIA confirm()!
      { Editor e; e.s.policy.capitals=true;
        e.type("you not worried. will you");
        for (int b=0;b<10;++b) e.type("\b"); // leaves "You not worried"
        EXPECT(e.type(". will you "),"You not worried. Will you "); }

      // 12) Regression: click after "Sentence" (empty lineTail), type ". will " -> confirms stop via host & capitalizes "Will ".
      { Editor e; e.s.policy.capitals=true;
        e.type("Sentence");
        e.s.reset(); // simulates click right after "Sentence"
        e.type(". ");
        CHECK(e.s.wantsCapitalProof()==false);
        e.type("will");
        CHECK(e.s.wantsCapitalProof()==true);
        const auto a=e.s.space(true,[]{ return true; },[&]{
            char16_t span[80]{};
            const size_t len=e.s.proofSpan(span,u' ');
            if (!e.matchTail(span,len)) return false;
            e.s.confirmedStop=quiet::Session::endsWithSentence(e.text,e.n-len);
            return true;
        });
        CHECK(a.swallow);
        e.apply(a);
        e.expect("Sentence. Will ",__LINE__); } }

    // Shift held too long.
    { Editor e; EXPECT(e.type("THey said THat THe (HOuse) DOn't THat's DIdn't "),"They said That The (House) Don't That's Didn't "); }
    { Editor e; EXPECT(e.type("IDs PCs TVs OAuth GMail CMake IPhone EBay THEY PhD MHz IT's PDFs WAs "),"IDs PCs TVs OAuth GMail CMake IPhone EBay THEY PhD MHz IT's PDFs WAs "); }
    { Editor e; EXPECT(e.type("THey ").undo().type("THey "),"THey THey "); }
    { Editor e; e.s.policy.capitals=true; EXPECT(e.type("Done. THey "),"Done. They "); }
    { Editor e; e.permitted=false; EXPECT(e.type("THey "),"THey "); }

    // The editor inside Notepad++, asked character by character. "|" is the caret.
    {
        struct Case { const char* text; const char16_t* word; bool ok,first,stop; };
        const Case cases[]={{"you not worried. will|",u"will",true,false,true},{"you not worried will|",u"will",true,false,false},
            {"Ask Mr. will|",u"will",true,false,false},{"see e.g. will|",u"will",true,false,false},{"will|",u"will",true,true,false},
            {"Done.\r\nwill|\r\nmore",u"will",true,true,false},{"Done. will| more",u"will",true,false,true},
            {"Done. will|more",u"will",false,false,false},{"Done. goodwill|",u"will",false,false,false},{"caf\xc3\xa9. will|",u"will",true,false,true},
            {"a very long line of words that goes on and on. will|",u"will",true,false,true},{"Done. wil|",u"will",false,false,false},{"|will",u"will",false,false,false}};
        for (const auto& x : cases) {
            const size_t caret=static_cast<size_t>(strchr(x.text,'|')-x.text),size=strlen(x.text)-1;
            for (int silent=0;silent<2;++silent) {
                const auto ask=[&](unsigned message,size_t position,size_t& answer) {
                    if (silent && message==quiet::sciCharAt) return false;
                    const size_t from=position<caret ? position : position+1;
                    answer=message==quiet::sciCharAt ? (position<size ? static_cast<unsigned char>(x.text[from]) : 0) : message==quiet::sciCaret ? caret : 1;
                    return true;
                };
                bool definitive=false,first=false,stop=false;
                const bool ok=quiet::scintillaProof(ask,x.word,4,true,definitive,first,stop);
                CHECK(silent ? !ok && !definitive && !first && !stop : ok==x.ok && first==x.first && stop==x.stop);
            }
        }
    }

    // The same for a paragraph read through IAccessible2. A piece of a line, such as a link, has no edges of its own.
    {
        struct Case { const char16_t* before; char16_t after; bool ok,first,stop,wholeOnly; };
        const Case cases[]={{u"will",0,true,true,false,true},{u"will",u' ',true,true,false,true},{u"will",u'x',false,false,false,false},
            {u"some will",0,true,false,false,true},{u"some will",u' ',true,false,false,false},{u"some will",u'd',false,false,false,false},
            {u"goodwill",0,false,false,false,false},{u"Done. will",u' ',true,false,true,false},{u"Ask Mr. will",u' ',true,false,false,false},
            {u"one\nwill",u'\n',true,true,false,false},{u"a\u00a0will",u' ',true,false,false,false},{u"\ufffcwill",u' ',false,false,false,false},
            {u"some will",u'\ufffc',false,false,false,false},{u"Done. wil",0,false,false,false,false},{u"wil",0,false,false,false,false},{u"",0,false,false,false,false}};
        for (const auto& x : cases) for (int whole=0;whole<2;++whole) {
            bool definitive=false,first=false,stop=false;
            size_t size=0;
            while (x.before[size]) ++size;
            const bool ok=quiet::textProof(x.before,size,true,whole!=0,x.after,u"will",4,true,definitive,first,stop);
            const bool want=x.ok && (whole || !x.wholeOnly);
            CHECK(ok==want && (!ok || (first==x.first && stop==x.stop && definitive)));
        }
        bool definitive=true,first=false,stop=false; // the last letter may still arrive, so asking again can help
        CHECK(!quiet::textProof(u"Done. wil",9,true,true,0,u"will",4,true,definitive,first,stop) && !definitive);
        // Only the end of a long paragraph was read: its end still counts, its beginning does not.
        CHECK(quiet::textProof(u"on. will",8,false,true,0,u"will",4,true,definitive,first,stop) && !first && stop);
        CHECK(!quiet::textProof(u"on will",7,false,false,0,u"will",4,true,definitive,first,stop));
        CHECK(!quiet::textProof(u"will",4,false,true,0,u"will",4,true,definitive,first,stop));
    }

    // Words added by a pack: known, corrected to, and only while the pack is on.
    {
        const auto use=[](const char* text,quiet::OverlayPack& p) { quiet::OverlayAudit a; return quiet::parseOverlay(text,strlen(text),p,a); };
        quiet::OverlayPack p,q,bad; quiet::CompiledOverlay one,both;
        CHECK(use("[words]\nkubectl\nstent = very common\nKubernetes = common\nteh\n",p) && use("[words]\nstent = rare\nzorblax\n",q) && p.wordCount==4);
        CHECK(!use("[words]\nk8s\n",bad) && !use("[words]\nstent = often\n",bad) && !use("[words]\na\n",bad));
        const quiet::OverlayPack* a[]={&p}; const quiet::OverlayPack* b[]={&q,&p};
        CHECK(one.compile(a,1) && both.compile(b,2) && one.words.count==4 && both.words.count==5 && one.words.id!=both.words.id);
        { Editor e; e.s.overlay=&one; EXPECT(e.type("the kubeclt kubernets Kubernetse teh mesage "),"the kubectl kubernetes Kubernetes teh message "); }
        { Editor e; e.s.overlay=&one; e.s.policy.capitals=true; EXPECT(e.type("kubectl is. stent "),"Kubectl is. Stent "); }
        { Editor e; e.s.overlay=&both; EXPECT(e.type("the zorblxa "),"the zorblax "); }
        { Editor e; EXPECT(e.type("the kubeclt teh "),"the kubeclt the "); }
    }

    // The field turns out to be off limits while the word is being proven: nothing at all is changed or kept.
    // When only the text could not be shown, the plain fix of the last word still stands.
    for (int round=0; round<2; ++round) {
        const bool refusedNow=round==1;
        Editor e;
        bool refused=false;
        unsigned asked=0;
        for (const char* p="about m hosue teh "; *p; ++p) {
            if (*p!=' ') { e.s.type(static_cast<char16_t>(*p),true); e.text[e.n++]=static_cast<char16_t>(*p); continue; }
            const auto a=e.s.space(!refused,[&]{ return !refused; },[&]{ ++asked; refused=refusedNow; return false; });
            if (a.swallow) e.apply(a); else e.text[e.n++]=u' ';
            if (refused) CHECK(!a.swallow && !e.s.canUndo() && !e.s.fixable());
        }
        CHECK(asked);
        EXPECT(e,refusedNow ? "about m hosue teh " : "about m house the ");
    }

    // A long unknown string with exactly one dictionary candidate. With a second candidate, or a capital, it stays.
    { Editor e; EXPECT(e.type("the spreadhseet memorabillia unfirendly "),"the spreadsheet memorabilia unfriendly "); }
    { Editor e; EXPECT(e.type("the alarmits "),"the alarmits "); }
    { Editor e; EXPECT(e.type("met Memorabillia "),"met Memorabillia "); }

    // A contraction without its apostrophe and with one more slip. A name or a missing space stays what it is.
    { Editor e; EXPECT(e.type("we arrent sure it wassnt there and he couldntt go "),"we aren't sure it wasn't there and he couldn't go "); }
    { Editor e; EXPECT(e.type("I met Mr Arrent and we donot go "),"I met Mr Arrent and we do not go "); }

    foreignLetters();
    printf("Session: %u checks, %u failures\n",checks,failures);
    return failures ? 1 : 0;
}
