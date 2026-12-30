#pragma once
#include "english.h"
#include "candidates.h"
#include <stdint.h>

namespace quiet {
// Only one correction can be the immediate undo target. Superseded edits
// remain unknown. Store counters and IDs only, never a document or token.
struct Scope {
    uint32_t locale{}, layout{};
    bool operator==(const Scope&) const = default;
};
class Profile {
public:
    struct Stats {
        uint32_t applied{}, reversed{}, preferred{}, confirmed{};
        bool protectedRule{}, explicitBlock{};
        uint32_t unknown() const { return applied-reversed-confirmed; }
    };
private:
    Stats rules[ruleLimit]{};
    uint64_t sequence{};
    unsigned pending{};
    Scope pendingScope{};
    struct Evidence {
        Scope scope{};
        unsigned swaps[3]{};
    } evidence[8]{};
    void withdraw(unsigned id) {
        for (auto& e:evidence)
            for (auto& rule:e.swaps) if (rule==id) rule=0;
    }
    void learnSwap(unsigned id) {
        if (!pendingScope.locale || !pendingScope.layout) return;
        size_t n{};
        const auto* rules=englishRules(n);
        bool swap=false;
        for (size_t i=0;i<n;++i) if (rules[i].id==id) {
            const auto& r=rules[i];
            size_t j=0;
            while (r.typo[j] && r.typo[j]==r.corrected[j]) ++j;
            swap=r.typo[j] && r.corrected[j] && r.typo[j]==r.corrected[j+1] &&
                 r.typo[j+1]==r.corrected[j] && !strcmp(r.typo+j+2,r.corrected+j+2);
            break;
        }
        if (!swap) return;
        for (auto& e:evidence) {
            if (!e.scope.locale) e.scope=pendingScope;
            if (!(e.scope==pendingScope)) continue;
            for (auto rule:e.swaps) if (rule==id) return;
            for (auto& rule:e.swaps) if (!rule) { rule=id; return; }
            return;
        }
    }
public:
    bool permits(unsigned id) const {
        return id && id<ruleLimit && !rules[id].protectedRule;
    }
    Stats stats(unsigned id) const { return id<ruleLimit ? rules[id] : Stats{}; }
    bool favorsSwaps(Scope scope) const {
        for (const auto& e:evidence) if (e.scope==scope)
            return e.swaps[0] && e.swaps[1] && e.swaps[2];
        return false;
    }
    bool confirm(unsigned id,uint64_t tx) {
        if (!id || pending!=id || tx!=sequence) return false;
        pending=0;
        ++rules[id].confirmed;
        learnSwap(id);
        return true;
    }
    uint64_t applied(unsigned id,Scope scope={}) {
        pendingScope=scope;
        pending=0;
        if (!permits(id) || rules[id].applied==UINT32_MAX || sequence==UINT64_MAX) return 0;
        ++rules[id].applied;
        pending=id;
        return ++sequence;
    }
    bool verifiedUndo(unsigned id,uint64_t transaction) {
        if (!id || id!=pending || sequence!=transaction) return false;
        pending=0;
        withdraw(id);
        ++rules[id].reversed;
        rules[id].protectedRule=true;
        return true;
    }
    void protect(unsigned id) {
        if (!permits(id)) return;
        withdraw(id);
        pending=0;
        rules[id].explicitBlock=true;
        rules[id].protectedRule=true;
    }
    void prefer(unsigned id) {
        if (!id || id>=ruleLimit || permits(id)) return;
        pending=0;
        rules[id].explicitBlock=false;
        rules[id].protectedRule=false;
        if (rules[id].preferred!=UINT32_MAX) ++rules[id].preferred;
    }
    void reset() {
        pending=0;
        for (auto& rule:rules) rule={};
        for (auto& e:evidence) e={};
        // Preserve sequence to prevent stale events matching after reset.
    }
};
}
