#include "edit.h"
#include "rank.h"
#include "protection.h"
#include "boundary.h"
#include <stdio.h>
#include <string.h>

using namespace quiet;
int checks = 0, failures = 0;
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failures; printf("FAIL line %d\n", __LINE__); } } while (0)

template<size_t N, size_t M>
void example(const char16_t (&input)[N], const char16_t (&expected)[M]) {
    const auto d = english(input, N-1, false);
    CHECK(d.rule && d.length == M-1 && !memcmp(d.replacement, expected, sizeof(expected)));
    CHECK(!english(expected, M-1, false).rule);
    CHECK(!english(input, N-1, true).rule);
}

// Synthetic fixture only. Supplies a single complete ASCII token and space.
struct Fixture {
    State metadata{1, 2, 3, 4, true, true, true, true, true, true, true, true, true};
    char16_t text[40] = u"teh ";
    int reads{}, writes{};
    bool protect{};
    void (*duringRead)(State&) = nullptr;
    State state() const { return metadata; }
    Token beforeSpace() {
        ++reads;
        if (duringRead) duringRead(metadata);
        if (text[3] != u' ' || text[4]) return {};
        return {text, 3, protect};
    }
    bool replaceWord(const Pending& expected, const Decision& result) {
        if (!metadata.stillValid(expected.state) || text[3]!=u' ' || text[4] ||
            !expected.matches({text,3,protect})) return false;
        ++writes;
        memcpy(text, result.replacement, result.length * sizeof(char16_t));
        text[result.length] = u' ';
        text[result.length+1] = 0;
        metadata.userEdit = false;
        return true;
    }
};

int main() {
    Protection guard;
    uint32_t index[3]{};
    char good[]="apple\npear\nplum\n", bad[]="pear\napple\n", duplicate[]="a\na\n";
    char missing[]="word", excess[]="a\nb\n", invalid[]="A\n";
    CHECK(guard.blocks("anything"));
    CHECK(guard.load(good,sizeof good-1,index,3));
    CHECK(guard.blocks("apple") && guard.blocks("pear") && guard.blocks("plum"));
    CHECK(!guard.blocks("pears") && !guard.blocks("plu") && !guard.blocks("zoo"));
    CHECK(!guard.load(bad,sizeof bad-1,index,3) && guard.blocks("anything"));
    CHECK(!guard.load(duplicate,sizeof duplicate-1,index,3));
    CHECK(!guard.load(missing,sizeof missing-1,index,3));
    CHECK(!guard.load(excess,sizeof excess-1,index,1));
    CHECK(!guard.load(invalid,sizeof invalid-1,index,3));
    Ranking rank;
    CHECK(!rank.winner());
    rank.add(1,4,Edit::replace);
    CHECK(!rank.winner()); // too close to unchanged
    rank.add(1,4,Edit::swap);
    CHECK(rank.count==1 && rank.winner()==1);
    rank.add(2,4,Edit::swap);
    CHECK(!rank.winner());
    rank.add(2,5,Edit::swap);
    CHECK(!rank.winner());
    rank.add(2,6,Edit::swap);
    CHECK(rank.winner()==2);
    for (unsigned i=3;i<=33;++i) rank.add(i,1,Edit::erase);
    CHECK(rank.overflow && !rank.winner());
    int visits=0;
    enumerate("abcd",4,[&](const char*,Edit){ ++visits; });
    CHECK(!visits);
    enumerate("abcde",5,[&](const char* w,Edit){
        if (!strcmp(w,"bacde") || !strcmp(w,"abde") || !strcmp(w,"abcdez") ||
            !strcmp(w,"abcdf")) ++visits;
    });
    CHECK(visits==4);
    size_t ruleCount{};
    const auto* pack = englishRules(ruleCount);
    for (size_t i=0; i<ruleCount; ++i) {
        char16_t input[33]{}, expected[33]{};
        const auto& pair = pack[i];
        size_t n=strlen(pair.typo), m=strlen(pair.corrected);
        for (size_t j=0;j<n;++j) input[j]=pair.typo[j];
        for (size_t j=0;j<m;++j) expected[j]=pair.corrected[j];
        const auto decision=english(input,n,false);
        CHECK(decision.rule==pair.id && decision.length==m &&
              !memcmp(expected,decision.replacement,(m+1)*sizeof(char16_t)));
        CHECK(!english(input,n,true).rule);
        CHECK(!english(expected,m,false).rule);
    }
    struct Case { const char16_t* input; unsigned rule; size_t start, end; };
    const Case corpus[] = {
        {u"Thsi ",5,0,4}, {u"is teh ",1,3,6}, {u"my mesage. ",6,3,9},
        {u"(adn) ",4,1,4}, {u"\u201crecieve!\u201d ",3,1,8}, {u"\tbecuase ",2,1,8},
        {u"x@teh ",0,0,0}, {u"https://teh ",0,0,0}, {u"foo_teh ",0,0,0},
        {u"teh\u0301 ",0,0,0}, {u"\U0001f642teh ",0,0,0}, {u"can't ",0,0,0},
        {u"form ",0,0,0}, {u"their ",0,0,0}, {u"Teh ",0,0,0}, {u"TEH ",0,0,0}
    };
    for (const auto& c : corpus) {
        size_t length = 0;
        while (c.input[length]) ++length;
        const auto m = completed(c.input,length,true);
        CHECK(m.decision.rule == c.rule && m.start == c.start && m.end == c.end);
    }
    CHECK(!completed(u"teh ",4,false).decision.rule);
    CHECK(!completed(u"teh ",37,true).decision.rule);
    example(u"teh", u"the");
    example(u"Thsi", u"This");
    example(u"adn", u"and");
    example(u"recieve", u"receive");
    example(u"mesage", u"message");
    example(u"becuase", u"because");
    CHECK(!english(nullptr, 3, false).rule);
    CHECK(!english(u"teh", 33, false).rule);
    const char16_t negatives[][16] = {u"Teh", u"TEH", u"tEh", u"teh.", u"their", u"thier",
        u"@teh", u"teh1", u"teh-name", u"teh's", u"teh\u0301", u"\ud7ff", u"Kubernetes", u""};
    for (auto& word : negatives) {
        size_t n = 0;
        while (word[n]) ++n;
        CHECK(!english(word, n, false).rule);
    }
    bool State::* gates[] = {&State::enabled, &State::prose, &State::typedSpace,
        &State::singleCaret, &State::compositionFree, &State::safeRange,
        &State::independentUndo, &State::fresh, &State::userEdit};
    for (auto gate : gates) {
        Fixture f;
        auto pending = prepare(f, f.state());
        f.metadata.*gate = false;
        CHECK(!prepare(f, f.state()).rule);
        CHECK(!commit(f, pending));
        CHECK(f.reads == 1 && f.writes == 0);
    }
    void (*interruptions[])(State&) = {
        [](State& s){ ++s.context; }, [](State& s){ ++s.revision; },
        [](State& s){ ++s.policy; }, [](State& s){ ++s.caret; },
        [](State& s){ s.enabled = false; }, [](State& s){ s.prose = false; }
    };
    for (auto interrupt : interruptions) {
        Fixture f;
        auto pending = prepare(f, f.state());
        f.duringRead = interrupt;
        CHECK(!commit(f,pending) && !f.writes && !pending.rule);
        Fixture initial;
        initial.duringRead = interrupt;
        CHECK(!prepare(initial, initial.state()).rule);
    }
    uint64_t State::* epochs[] = {&State::context, &State::revision, &State::policy, &State::caret};
    for (auto epoch : epochs) {
        Fixture f;
        auto pending = prepare(f, f.state());
        ++(f.metadata.*epoch);
        CHECK(!commit(f, pending) && f.reads == 1 && !f.writes);
    }
    for (int i = 0; i < 3; ++i) {
        Fixture f;
        auto pending = prepare(f, f.state());
        if (i == 0) f.text[0] = u'x';
        if (i == 1) f.text[3] = u'.';
        if (i == 2) f.protect = true;
        CHECK(!commit(f, pending) && !f.writes);
    }
    Fixture f;
    auto pending = prepare(f, f.state());
    CHECK(commit(f, pending));
    CHECK(!memcmp(f.text, u"the ", sizeof(u"the ")));
    CHECK(!commit(f, pending) && !prepare(f, f.state()).rule && f.writes == 1);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
