#include "profile.h"
#include "rank.h"
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { printf("Profile failed at %d\n",__LINE__); return 1; } } while(0)
int main() {
    quiet::Profile profile;
    CHECK(!profile.applied(0) && !profile.applied(quiet::ruleLimit));
    uint64_t previous=0;
    for (unsigned i=1;i<=100;++i) {
        const auto tx=profile.applied(6);
        CHECK(tx && !profile.verifiedUndo(6,previous) && !profile.verifiedUndo(1,tx));
        if (i%30==0) {
            CHECK(profile.verifiedUndo(6,tx) && !profile.verifiedUndo(6,tx));
            CHECK(!profile.permits(6) && !profile.applied(6) && profile.permits(1));
            profile.prefer(6);
            profile.prefer(6);
        }
        previous=tx;
    }
    const auto s=profile.stats(6);
    CHECK(s.applied==100 && s.reversed==3 && s.unknown()==97 && s.preferred==3);
    profile.reset();
    CHECK(!profile.stats(6).applied && profile.applied(6) && !profile.verifiedUndo(6,previous));
    profile.protect(6);
    CHECK(!profile.permits(6) && !profile.stats(6).reversed);
    profile.reset();
    constexpr quiet::Scope us{0x409,0x409};
    auto approve=[&](unsigned id){
        const auto tx=profile.applied(id,us);
        return profile.confirm(id,tx) && !profile.confirm(id,tx) && !profile.verifiedUndo(id,tx);
    };
    CHECK(approve(1) && approve(1) && approve(2) && approve(6));
    CHECK(!profile.favorsSwaps(us)); // two distinct swaps plus one omission
    CHECK(approve(4) && profile.favorsSwaps(us));
    CHECK(!profile.favorsSwaps({0x409,0x10409}) && !profile.favorsSwaps({0x809,0x409}));
    CHECK(profile.stats(1).confirmed==2 && !profile.stats(1).unknown());
    // Controlled margins, never a production accuracy estimate.
    auto choose=[&](const char* input,const char* swap,const char* other,bool adaptive,bool valid){
        if (valid) return 0u;
        quiet::Ranking rank;
        rank.favorSwaps=adaptive && profile.favorsSwaps(us);
        quiet::enumerate(input,strlen(input),[&](const char* w,quiet::Edit edit){
            if (!strcmp(w,swap)) rank.add(1,4,edit);
            if (!strcmp(w,other)) rank.add(2,7,edit);
        });
        return rank.winner();
    };
    CHECK(!choose("caots","coats","cats",false,false));
    CHECK(choose("caots","coats","cats",true,false)==1);
    CHECK(choose("baots","boats","bats",true,false)==1);
    CHECK(!choose("form","from","farm",true,true));
    CHECK(profile.verifiedUndo(2,profile.applied(2,us)));
    CHECK(!profile.favorsSwaps(us) && !choose("caots","coats","cats",true,false));
    profile.reset();
    CHECK(!profile.favorsSwaps(us));
    puts("Profile passed: 3 verified reversals, 97 unknown, stale and duplicate votes rejected");
}
