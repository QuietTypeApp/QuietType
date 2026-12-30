// Types any language through the same path as the live program, on top of the editor in session.cpp.
#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#define main session_main
#include "session.cpp"
#undef main

static bool mount(const char* name) {
    static uint64_t bytes[(16u<<20)/8];
    FILE* f=fopen(name,"rb");
    const size_t size=f ? fread(bytes,1,sizeof bytes,f) : 0;
    if (f) fclose(f);
    return quiet::engineMount(bytes,size);
}
struct Typist : Editor {
    Typist& write(const char16_t* p) {
        for (;*p;++p) {
            const auto yes=[]{ return true; };
            const auto a=*p==u' ' ? s.space(true,yes,yes) : s.type(*p,true);
            if (a.swallow) apply(a); else text[n++]=*p;
        }
        return *this;
    }
    bool is(const char16_t* want) const {
        size_t i=0;
        while (i<n && want[i]==text[i]) ++i;
        if (i==n && !want[i]) return true;
        char got[1500]{};
        quiet::toKey(text,n,got,sizeof got);
        printf("got (lower case): %s\n",got);
        return false;
    }
};
#define WRITES(typed,wanted) do { Typist t; t.s.care=quiet::Care::eager; CHECK(t.write(typed).is(wanted)); } while (0)
#define STARTS(typed,wanted) do { Typist t; t.s.care=quiet::Care::eager; t.s.policy.capitals=true; CHECK(t.write(typed).is(wanted)); } while (0)
