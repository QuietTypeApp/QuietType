#include "edit.h"
#include <stdio.h>
#include <string.h>

using namespace quiet;
enum Phase { Before, Reading, Queued, Checking, Applying, Normal };
enum Change { Focus, Return, Pause, Resume, Layout, Rewrite, Click, Protected,
              Input, Paste, Selection, Composition, Expired, Count };

struct Host {
    State s{1,1,1,7,true,true,true,true,true,true,true,true,true};
    char16_t fields[2][16]{u"mesage ",u"mesage "};
    char16_t previous[16]{};
    int active{}, reads{}, attempts{}, writes{}, denied{};
    Phase when = Normal;
    Change change = Focus;
    State state() const { return s; }
    void fire(Phase phase) {
        if (phase != when) return;
        switch (change) {
        case Focus: active=1; ++s.context; break;
        case Return: s.context+=2; break; // focus epoch changes even on return
        case Pause: s.enabled=false; break;
        case Resume: s.policy+=2; break;
        case Layout: ++s.policy; break;
        case Rewrite: fields[0][0]=u'x'; ++s.revision; break;
        case Click: s.caret=2; break;
        case Protected: s.prose=false; break;
        case Input: fields[0][7]=u'a'; ++s.revision; ++s.caret; break;
        case Paste: s.typedSpace=false; break;
        case Selection: s.singleCaret=false; break;
        case Composition: s.compositionFree=false; break;
        case Expired: s.fresh=false; break;
        case Count: break;
        }
    }
    Token beforeSpace() {
        if (!s.eligible()) ++denied;
        ++reads;
        fire(reads==1 ? Reading : Checking);
        return {fields[active],6,false};
    }
    bool replaceWord(const Pending& expected, const Decision& result) {
        ++attempts;
        fire(Applying);
        if (!s.stillValid(expected.state)) return false;
        auto& field=fields[active];
        if (field[6]!=u' ' || field[7] || !expected.matches({field,6,false})) return false;
        memcpy(previous,field,sizeof field);
        memcpy(field,result.replacement,result.length*sizeof(char16_t));
        field[result.length]=u' ';
        field[result.length+1]=0;
        ++writes; ++s.revision; s.caret=result.length+1; s.userEdit=false;
        return true;
    }
    void undo() {
        memcpy(fields[active],previous,sizeof previous);
        ++s.revision; s.caret=7; s.userEdit=false;
    }
};

int main() {
    int failures=0;
    for (int p=Before;p<Normal;++p) for (int c=0;c<Count;++c) {
        Host host;
        host.when=Phase(p); host.change=Change(c);
        Host reference=host;
        reference.fire(Phase(p));
        const auto event=host.state();
        host.fire(Before);
        auto pending=prepare(host,event);
        host.fire(Queued);
        const bool changed=commit(host,pending);
        const int expectedReads = p==Before ? 0 : p<=Queued ? 1 : 2;
        if (changed || pending.rule || host.writes || host.denied ||
            host.attempts!=(p==Applying) || host.reads!=expectedReads ||
            memcmp(host.fields,reference.fields,sizeof host.fields)) {
            printf("FAIL phase=%d change=%d\n",p,c);
            ++failures;
        }
    }
    Host ok;
    auto pending=prepare(ok,ok.state());
    auto duplicate=pending;
    if (!commit(ok,pending) || ok.s.caret!=8 || memcmp(ok.fields[0],u"message ",18) ||
        commit(ok,pending) || commit(ok,duplicate) || ok.writes!=1) ++failures;
    ok.undo();
    if (memcmp(ok.fields[0],u"mesage ",16) || prepare(ok,ok.state()).rule || ok.s.caret!=7) ++failures;
    Host silent;
    auto stale=prepare(silent,silent.state());
    silent.fields[0][0]=u'M'; // No revision bump, same rule, different case.
    if (silent.replaceWord(stale,english(u"mesage",6,false)) || silent.writes) ++failures;
    printf("%d interruptions plus correction, duplicate and undo: %d failures\n",int(Normal)*Count,failures);
    return failures ? 1 : 0;
}
