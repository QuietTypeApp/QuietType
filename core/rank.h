#pragma once
#include "candidates.h"

namespace quiet {
struct Ranking {
    struct Hit { unsigned id; int score; };
    Hit hits[32]{};
    unsigned count{};
    bool overflow{};
    bool favorSwaps{};

    void add(unsigned id, int frequency, Edit edit) {
        // No keyboard assumptions. Integer priors for the first experiment.
        int score=frequency + (edit==Edit::swap || edit==Edit::repeat ? 4 :
                              edit==Edit::insert ? 2 : 0);
        if (favorSwaps && edit==Edit::swap) ++score;
        for (unsigned i=0;i<count;++i) if (hits[i].id==id) {
            if (score>hits[i].score) hits[i].score=score;
            return;
        }
        if (count==32) { overflow=true; return; }
        hits[count++]={id,score};
    }
    unsigned winner() const {
        if (overflow) return 0;
        Hit best{};
        int second=3; // keep the unchanged word in contention
        for (unsigned i=0;i<count;++i) {
            const auto h=hits[i];
            if (h.score>best.score) {
                if (best.score>second) second=best.score;
                best=h;
            } else if (h.score>second) second=h.score;
        }
        return best.score>=second+2 ? best.id : 0;
    }
};
}
