// Works on its own temporary file only, never on the real one.
#include <stdio.h>
#include "habits_store.h"
#define REQUIRE(x) do { if (!(x)) { printf("Learned store failure line %d\n",__LINE__); return false; } } while (0)
static bool exercise(quiet::HabitsStore& s) {
    static quiet::Habits a,b;
    REQUIRE(!s.load(b));
    for (int i=0;i<620;++i) { const char16_t w[]={u'q',static_cast<char16_t>(u'a'+i%26),static_cast<char16_t>(u'a'+i/26),0}; a.keep(w,3); }
    const char16_t longest[]=u"abcdefghijklmnopqrstuvwxyzabcdef";
    a.keep(longest,32);
    for (int i=0;i<90;++i) a.learn(static_cast<quiet::Slip>(i%7));
    REQUIRE(s.save(a) && s.load(b) && !memcmp(&a,&b,sizeof a) && b.knows(longest,32));
    a.forget(0);
    // Letters of any alphabet, and a file per language.
    { static quiet::Habits c;
      c.keep(u"\u017eivot",5); c.keep(u"\u0416\u0443\u043a",3);
      REQUIRE(s.save(c) && s.load(b) && b.wordCount==2 && b.knows(u"\u017divot",5) && b.knows(u"\u0436\u0443\u043a",3));
      quiet::HabitsStore en,uz;
      REQUIRE(en.local() && uz.local("uz-Latn") && wcsstr(en.file,L"\\QuietType\\QuietType-learned-v1.dat") && wcsstr(uz.file,L"\\QuietType\\QuietType-learned-v1-uz-Latn.dat")); }
    { quiet::FixesStore en,es; // English keeps the file it always had
      REQUIRE(en.local() && es.local("es") && wcsstr(en.file,L"\\QuietType\\QuietType-corrections-v1.dat") && wcsstr(es.file,L"\\QuietType\\QuietType-corrections-v1-es.dat")); }
    REQUIRE(s.save(a) && s.load(b) && b.wordCount==499);
    { quiet::Writer busy(s.file); REQUIRE(busy.prepare() && !s.save(a)); }
    // The words must not be readable in the file, and damage must be refused.
    HANDLE f=CreateFileW(s.file,GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
    REQUIRE(f!=INVALID_HANDLE_VALUE);
    static char raw[40000];
    DWORD n{},wrote{};
    REQUIRE(ReadFile(f,raw,sizeof raw,&n,nullptr) && n>1000);
    for (DWORD i=0;i+10<n;++i) REQUIRE(memcmp(raw+i,"abcdefghij",10));
    raw[n/2]^=1;
    SetFilePointer(f,0,nullptr,FILE_BEGIN);
    const bool ok=WriteFile(f,raw,n,&wrote,nullptr);
    CloseHandle(f);
    b=quiet::Habits{};
    REQUIRE(ok && !s.load(b) && !b.wordCount);
    REQUIRE(s.erase() && GetFileAttributesW(s.file)==INVALID_FILE_ATTRIBUTES && s.erase());
    return true;
}
static bool corrections(quiet::FixesStore& s) {
    static quiet::Fixes a,b;
    REQUIRE(!s.load(b) && a.add(u"omw",3,u"on my way",9) && a.add(u"cafe",4,u"caf\u00e9",4) && a.add(u"what ar u",9,u"what are you",12));
    REQUIRE(a.phraseCount==1 && s.save(a) && s.load(b) && !memcmp(&a,&b,sizeof a) && b.phraseCount==1);
    // The longest entry that can be added must also load again.
    { char16_t to[64]; for (auto& c : to) c=0x436;
      { static quiet::Fixes x; char16_t from[51]; for (int i=0;i<51;++i) from[i]=i==25 ? u' ' : 0x1ebd;
        REQUIRE(x.add(from,51,to,64) && x.add(u"\u0161ta",3,u"what",4) && s.save(x) && s.load(b) && !memcmp(&x,&b,sizeof x)); }
      REQUIRE(a.add(u"congratulations unfortunately administrationsxxxxxx",51,to,64) && !a.add(u"congratulations unfortunately administrationsxxxxxxx",52,to,64));
      REQUIRE(s.save(a) && s.load(b) && b.count==4 && !memcmp(&a,&b,sizeof a)); }
    for (int i=0;i<300;++i) { const char16_t w[]={u'q',static_cast<char16_t>(u'a'+i%26),static_cast<char16_t>(u'a'+i/26)}; a.add(w,3,u"abcdefghijklmnopqrstuvwxyzabcdef",32); }
    REQUIRE(a.count==200 && s.save(a) && s.load(b) && !memcmp(&a,&b,sizeof a));
    a=quiet::Fixes{};
    REQUIRE(s.save(a) && s.load(b) && !b.count && s.erase() && !s.load(b));
    return true;
}
int main() {
    quiet::HabitsStore s;
    wchar_t dir[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH-60,dir)) return 1;
    swprintf(s.file,MAX_PATH,L"%lsquiettype-learned-test-%lu.dat",dir,GetCurrentProcessId());
    quiet::FixesStore c;
    swprintf(c.file,MAX_PATH,L"%lsquiettype-corrections-test-%lu.dat",dir,GetCurrentProcessId());
    const bool ok=exercise(s) && corrections(c);
    s.erase();
    c.erase();
    if (ok) puts("Learned store passed: round trip, busy, unreadable on disk, damaged and erased, own corrections");
    return ok ? 0 : 1;
}
