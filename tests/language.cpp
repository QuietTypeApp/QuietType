// Types in the made-up language of tests/language through the same path as the live program.
#include "typist.h"
#include "../windows/accent.h"
#include "../windows/lang_packs.h"
#include "../windows/packs_manager.h"

static quiet::PackManager manager,added;

int main() {
    if (!mount("build/test/zz.qtpk")) { puts("build/test/zz.qtpk is missing or damaged"); return 1; }
    using quiet::letters;
    CHECK(!strcmp(quiet::engineLang(),"zz") && letters.count==12 && letters.bigI==0x130);
    CHECK(quiet::toSmall(u'I')==0x131 && quiet::toBig(u'i')==0x130 && quiet::toBig(0x131)==u'I' && quiet::toBig(u'š')==u'Š' && quiet::toSmall(u'Ж')==u'ж');
    // Swapped, missing and unaccented letters, in three alphabets.
    WRITES(u"čavtia šomra belẹtta жукраа ",u"čavita šomera belẹta жукара ");
    WRITES(u"cavita somera lurika ",u"čavita šomera łurika ");
    WRITES(u"čavita жукара i dont ",u"čavita жукара i dont ");
    WRITES(u"nevim lzurika ",u"ne šlo Łurika ");
    WRITES(u"ČAvita ",u"Čavita ");
    STARTS(u"šomera čavita. žilepa čavita. жукара čavita. iloma čavita. ẹlo ",u"Šomera čavita. Žilepa čavita. Жукара čavita. İloma čavita. Ẹlo ");
    STARTS(u"čavita šr. žilepa ",u"Čavita šr. žilepa ");
    // Undone words, own fixes and packs hold letters of any alphabet, also while English is active.
    static quiet::Habits kept;
    { Typist t; t.s.care=quiet::Care::eager; t.write(u"cavita ").undo(); CHECK(t.is(u"cavita ") && t.h.wordCount==1); }
    { Typist t; t.s.care=quiet::Care::eager; t.write(u"žliepa ").undo(); CHECK(t.is(u"žliepa ") && t.h.knows(u"ŽLIEPA",6)); kept=t.h; }
    static quiet::Fixes own;
    CHECK(own.add(u"Šlo ma",6,u"šlo ima",7) && own.add(u"łł",2,u"łurika",6) && own.add(u"čč",2,u"Čapek",5));
    const auto fixes=[&] {
        { Typist t; t.s.fixes=&own; CHECK(t.write(u"łł Łł ŁŁ čč ").is(u"łurika Łurika ŁURIKA Čapek ")); }
        { Typist t; t.s.fixes=&own; CHECK(t.write(u"Šlo ma ").is(u"Šlo ima ")); }
    };
    fixes();
    const char packText[]="[pack]\nid = \"x\"\n[protect]\n\xc4\x8d" "avtia\n[replace]\n\xc5\xa1" "k -> \xc5\xa1" "kola\n";
    quiet::OverlayPack pack; quiet::OverlayAudit audit; quiet::CompiledOverlay overlay;
    CHECK(quiet::parseOverlay(packText,sizeof packText-1,pack,audit));
    const quiet::OverlayPack* stack[]={&pack};
    CHECK(overlay.compile(stack,1));
    { Typist t; t.s.care=quiet::Care::eager; t.s.overlay=&overlay; CHECK(t.write(u"čavtia Šk ").is(u"čavtia Škola ")); }
    // "Fix last word" offers words with these letters.
    { Typist t; t.write(u"Cavita"); const auto a=t.s.fixLast([]{ return true; }); CHECK(a.swallow); t.apply(a); CHECK(t.is(u"Čavita")); }
    // The key next to it, for a language's own letters too.
    { quiet::KeyLayout k{}; k.own[0]=1+19+32; k.own[1]=1+21; CHECK(k.adjacent(letters.code(u'č'),letters.code(u'š')) && k.adjacent(letters.code(u'č'),'l') && !k.adjacent(letters.code(u'č'),'a')); }
    // Notepad++ counts bytes, so the same word is longer there.
    {
        const char document[]="\xc5\xa1omera. \xc4\x8d" "avita\nx";
        const size_t caret=sizeof document-3;
        for (size_t page=65001;;page=0) {
            const auto ask=[&](unsigned message,size_t position,size_t& answer) {
                answer=message==quiet::sciCharAt ? static_cast<unsigned char>(document[position]) : message==quiet::sciCaret ? caret : message==quiet::sciCodePage ? page : 1;
                return true;
            };
            bool definitive{},first{},stop{};
            CHECK(quiet::scintillaProof(ask,u"čavita",6,true,definitive,first,stop)==(page!=0) && definitive && !first && stop==(page!=0));
            CHECK(!quiet::scintillaProof(ask,u"čavitx",6,true,definitive,first,stop));
            if (!page) break;
        }
    }
    // Accent keys.
    CHECK(quiet::accented(0xb4,L'a')==L'á' && quiet::accented(0x2c7,L'C')==L'Č' && quiet::accented(L'~',L'n')==L'ñ' && quiet::accented(0xa8,L'u')==L'ü' && quiet::accented(0x2db,L'e')==0x119);
    CHECK(!quiet::accented(0xb4,L'b') && !quiet::accented(0xb4,L' ') && !quiet::accented(L'x',L'a'));
    // Which file serves which keyboard: the one for its alphabet first, then the one for the language.
    {
        auto* slots=static_cast<quiet::MappedBasePack*>(calloc(3,sizeof(quiet::MappedBasePack)));
        strcpy(slots[0].pack.view.lang,"uz-Latn"); strcpy(slots[1].pack.view.lang,"uz"); strcpy(slots[2].pack.view.lang,"is");
        quiet::BasePackManager m; m.slots=slots; m.count=3;
        CHECK(m.forKeyboard(0x0443)==0 && m.forKeyboard(0x0843)==1); // Uzbek in Latin, in Cyrillic
        CHECK(m.forKeyboard(0x040f)==2 && m.forKeyboard(0x0415)==-1 && m.forKeyboard(0x0409)==-1); // Icelandic, Polish, English
    }
    // The user's own choice, and why nothing is corrected.
    {
        auto* slots=static_cast<quiet::MappedBasePack*>(calloc(1,sizeof(quiet::MappedBasePack)));
        strcpy(slots[0].pack.view.lang,"en");
        quiet::BasePackManager m; m.slots=slots; m.count=1;
        wchar_t why[160]{};
        CHECK(m.which(0x0409)==0 && !m.idle(0x0409,why) && !why[0]);
        CHECK(m.which(0x0c0a)==-1 && m.idle(0x0c0a,why) && !wcscmp(why,L"Not correcting: your keyboard is set to Spanish, which is not installed."));
        m.choose("en");
        CHECK(m.which(0x0c0a)==0 && m.which(0x0419)==0 && !m.idle(0x0c0a,why));
        CHECK(m.which(0x0411)==-1 && m.idle(0x0411,why) && !wcscmp(why,L"Not correcting: QuietType does not work with Japanese keyboards."));
        m.choose("xx"); CHECK(m.always==-1 && m.which(0x0c0a)==-1); // no longer installed
        m.choose(""); CHECK(m.always==-1 && m.which(0x0409)==0);
    }
    // A pack file added from Settings.
    {
        auto& p=added;
        wchar_t file[64]{},temp[MAX_PATH]{},full[MAX_PATH]{};
        quiet::PackManager::packFile(L"C:\\a.b\\My words.txt",file); CHECK(!wcscmp(file,L"My words.qtpack"));
        quiet::PackManager::packFile(L"C:\\x\\a-name-that-is-much-longer-than-what-the-list-of-packs-has-room-for.qtpack",file); CHECK(wcslen(file)==62);
        GetTempPathW(MAX_PATH-60,temp);
        swprintf(p.dir,MAX_PATH,L"%lsquiettype-packs-test-%lu",temp,GetCurrentProcessId());
        CreateDirectoryW(p.dir,nullptr);
        const char one[]="[pack]\nid=one\n[words]\nkubectl\n",two[]="[pack]\nid=two\n[words]\nstent\n";
        CHECK(p.add(L"C:\\m.qtpack",one,sizeof one-1,file)==0 && p.has(L"M.qtpack") && p.count==1);
        CHECK(p.add(L"C:\\m.qtpack",two,sizeof two-1,file,false)==-1);
        p.reload();
        CHECK(p.count==1 && p.findById("one")==0);
        const char* hash="6b155364788e8c12465294c346a2ff0751b43d73b7291306da9eb1212e157891";
        CHECK(!p.upgrade(L"missing.qtpack",two,sizeof two-1,hash));
        CHECK(p.upgrade(L"m.qtpack",two,sizeof two-1,hash));
        CHECK(!p.upgrade(L"m.qtpack",one,sizeof one-1,hash));
        p.reload(); CHECK(p.findById("two")==0);
        CHECK(p.add(L"C:\\m.qtpack",one,sizeof one-1,file)==0);
        p.manualMode=0;
        CHECK(p.add(L"C:\\a.txt",two,sizeof two-1,file)==0 && p.count==2 && p.manualMode==1); // "one" stays pinned
        CHECK(p.add(L"C:\\a.txt",two,sizeof two-1,file)==0 && p.count==2);
        swprintf(full,MAX_PATH,L"%ls\\a.qtpack",p.dir); CHECK(DeleteFileW(full));
        p.reload(); CHECK(p.count==1 && p.manualMode==0 && !strcmp(p.entries[0].id,"one")); // still, after a file was removed by hand
        for (unsigned i=0;i<p.count;++i) { swprintf(full,MAX_PATH,L"%ls\\%ls",p.dir,p.entries[i].file); DeleteFileW(full); }
        CHECK(RemoveDirectoryW(p.dir));
    }
    // Packs stay in their own language, also when the default pack is for another one.
    {
        auto& p=manager;
        CHECK(p.ensureStorage());
        static const char* const packs[]={"[pack]\nid=en\nlanguage=en\n[replace]\nomw -> on my way\n","[pack]\nid=es\nlanguage=es\n[replace]\nqtal -> que tal\n",
            "[pack]\nid=all\nlanguage=*\n[replace]\nbrb -> be right back\n","[pack]\nid=old\n[replace]\nabc -> alphabet\n"};
        for (const auto* text : packs) {
            auto& e=p.entries[p.count++];
            CHECK(quiet::parseOverlay(text,strlen(text),e.pack,e.audit));
            strcpy(e.id,e.pack.id);
        }
        p.saves=false; // the user's own choices stay as they are
        p.keepDefault("en","en");
        p.recompileAll();
        wcscpy(p.bindings[0].exe,L"chat.exe"); strcpy(p.bindings[0].packId,"es"); wcscpy(p.bindings[1].exe,L"off.exe"); p.bindingCount=2;
        p.recompileAll();
        const auto writes=[&](const wchar_t* exe,const char16_t* typed,const char16_t* wanted) { Typist t; t.s.overlay=p.resolveForApp(exe); return t.write(typed).is(wanted); };
        p.setLanguage("en");
        CHECK(p.choose(L"any.exe").pack==0 && p.choose(L"chat.exe").pack==0 && p.choose(L"off.exe").pack==-1);
        CHECK(writes(L"chat.exe",u"omw qtal ",u"on my way qtal "));
        p.setLanguage("es");
        CHECK(p.choose(L"any.exe").pack==-1 && p.choose(L"chat.exe").pack==1 && !p.resolveForApp(L"any.exe"));
        CHECK(writes(L"chat.exe",u"omw qtal ",u"omw que tal "));
        for (int i=2;i<4;++i) {
            p.manualMode=i; p.setLanguage("es"); CHECK(p.choose(L"any.exe").pack==i && writes(L"any.exe",u"omw ",u"omw "));
            p.setLanguage("en"); CHECK(p.choose(L"any.exe").pack==i && writes(L"any.exe",u"omw ",u"on my way "));
        }
        // Pinned, but for another language: rests, and what Automatic would do holds, app rules included.
        p.manualMode=1; CHECK(p.choose(L"any.exe").pack==0 && p.choose(L"off.exe").pack==-1 && p.modeIn("en")==quiet::PackManager::modeAuto);
        p.manualMode=0; p.setLanguage("es"); CHECK(p.choose(L"chat.exe").pack==1 && p.choose(L"any.exe").pack==-1);
        p.setLanguage("en"); CHECK(p.choose(L"chat.exe").pack==0 && p.modeIn("en")==0 && p.manualMode==0); // back again
        p.manualMode=quiet::PackManager::modeBaseOnly; CHECK(p.choose(L"any.exe").pack==-1);
        wchar_t name[80]{};
        p.manualMode=quiet::PackManager::modeAuto; p.setLanguage("es"); p.activePackName(L"any.exe",name); CHECK(!wcscmp(name,L"No pack"));
        // Each language has its own default pack.
        CHECK(p.setDefaultPack(1,"es") && p.defaultFor("es")==1 && p.defaultFor("en")==0 && p.choose(L"any.exe").pack==1);
        p.setLanguage("en"); CHECK(p.choose(L"any.exe").pack==0 && p.setDefaultPack(3) && p.defaultFor("en")==3 && p.defaultFor("es")==1);
        CHECK(p.setDefaultPack(-1,"es") && p.defaultFor("es")==-1 && p.defaultFor("en")==3); // "none" does not follow English
        CHECK(p.setDefaultPack(1,"en") && p.defaultFor("en")==-1); // does not fit
        // One default for all, as it was before: a pack for every language serves them all, a Spanish one stays Spanish.
        p.defaultCount=0; p.keepDefault("en","all"); CHECK(p.defaultFor("en")==2 && p.defaultFor("es")==2);
        p.defaultCount=0; p.keepDefault("en","es"); CHECK(p.defaultFor("en")==-1 && p.defaultFor("es")==1);
        CHECK(p.setDefaultPack(0,"en") && p.defaultFor("en")==0 && p.defaultFor("es")==1);
        p.keepDefault("uz","all"); CHECK(p.defaultFor("uz-Latn")==2);
        wchar_t label[140]{}; wcscpy(p.entries[0].displayName,L"Chat (Slang)");
        p.packLabel(0,true,label); CHECK(!wcscmp(label,L"Chat (Slang) \x00b7 English only"));
        p.packLabel(0,false,label); CHECK(!wcscmp(label,L"Chat (Slang)"));
    }
    CHECK(quiet::speaks("uz","uz-Latn") && quiet::speaks("UZ-latn","uz") && !quiet::speaks("uz-Cyrl","uz-Latn") && !quiet::speaks("en","es") && quiet::speaks("","es") && quiet::speaks("*","es"));
    static const char* const wrong[]={"[pack]\nlanguage=English\n","[pack]\nlanguage=e\n","[pack]\nlanguage=en-\n"};
    for (const char* bad : wrong) { quiet::OverlayPack p; quiet::OverlayAudit a; CHECK(!quiet::parseOverlay(bad,strlen(bad),p,a)); }
    { quiet::Suggestions s{}; for (int i=0;i<2;++i) { s.record("teh","the",0); s.record("teh","tej",1); } CHECK(s.count==2 && s.readyCount()==2); s.remove("teh",1); CHECK(s.count==1 && !strcmp(s.items[0].to,"the")); }
    // Back to English: no trace of the other language, and what was saved still reads the same.
    if (!mount("build/en.qtpk")) { puts("build/en.qtpk is missing or damaged"); return 1; }
    CHECK(!letters.count && letters.bigI==u'I' && quiet::toSmall(u'I')==u'i' && !quiet::isSmall(u'š'));
    CHECK(kept.knows(u"žliepa",6));
    WRITES(u"teh čavtia mesage ",u"the čavtia message ");
    fixes();
    printf("Language: %u checks, %u failures\n",checks,failures);
    return failures ? 1 : 0;
}
