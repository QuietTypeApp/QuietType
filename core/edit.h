#pragma once
#include "english.h"
#include <stdint.h>

namespace quiet {
// The host must provide positive evidence. Unknown values fail closed.
struct State {
    uint64_t context{}, revision{}, policy{}, caret{};
    bool enabled{}, prose{}, typedSpace{}, singleCaret{}, compositionFree{};
    bool safeRange{}, independentUndo{}, fresh{}, userEdit{};
    bool eligible() const noexcept {
        return context && enabled && prose && typedSpace && singleCaret &&
            compositionFree && safeRange && independentUndo && fresh && userEdit;
    }
    bool stillValid(const State& expected) const noexcept {
        return eligible() && expected.eligible() && context == expected.context && revision == expected.revision &&
            policy == expected.policy && caret == expected.caret;
    }
};

struct Token {
    const char16_t* data{};
    size_t length{};
    bool protectedWord{};
};

struct Pending {
    State state{};
    unsigned rule{};
    bool title{};
    // Each current rule identifies one spelling, with two allowed case forms.
    bool matches(Token token) const noexcept {
        return rule && english(token.data, token.length, token.protectedWord).rule == rule &&
            title == (token.data[0] >= u'A' && token.data[0] <= u'Z');
    }
};

// The adapter owns and clears scratch. No typed text in the queued proposal.
template<class Host>
Pending prepare(Host& host, State event) {
    const State state = host.state();
    if (!state.stillValid(event)) return {};
    const Token token = host.beforeSpace();
    auto decision = english(token.data, token.length, token.protectedWord);
    if (!decision.rule || !host.state().stillValid(state)) return {};
    return {state, decision.rule, token.data[0] >= u'A' && token.data[0] <= u'Z'};
}

// Caller holds the host edit lock. Consume once, including on rejection.
template<class Host>
bool commit(Host& host, Pending& pending) {
    const Pending saved = pending;
    pending = {};
    const State now = host.state();
    if (!saved.rule || !now.stillValid(saved.state)) return false;
    const Token token = host.beforeSpace();
    const auto result = english(token.data, token.length, token.protectedWord);
    if (result.rule != saved.rule ||
        saved.title != (token.data[0] >= u'A' && token.data[0] <= u'Z')) return false;
    // Host calls can re-enter. The host must still bind the write to its edit lock.
    return host.state().stillValid(now) && host.replaceWord(saved, result);
}
}
