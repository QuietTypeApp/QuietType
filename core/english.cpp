#include "english.h"

namespace quiet {
namespace {
#include "english_generated.inc"

constexpr bool word(const char* s) {
    size_t n = 0;
    for (; s[n]; ++n) {
        if (n >= 32 || s[n] < 'a' || s[n] > 'z') return false;
    }
    return n >= 3;
}

constexpr bool same(const char* a, const char* b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

// IDs index the current session veto table. Reject collisions, loops and
// multi-step corrections in both native and WebAssembly builds.
constexpr bool validPack() {
    for (const auto& a : rules) {
        if (!a.id || a.id >= ruleLimit || !word(a.typo) || !word(a.corrected)) return false;
        for (const auto& b : rules) {
            if (same(a.corrected,b.typo)) return false;
            if (&a != &b && (a.id == b.id || same(a.typo,b.typo))) return false;
        }
    }
    return true;
}
static_assert(validPack());
}

const Rule* englishRules(size_t& count) noexcept {
    count = sizeof(rules)/sizeof(*rules);
    return rules;
}

Decision english(const char16_t* token, size_t length, bool protectedWord) noexcept {
    if (protectedWord || !token || length < 3 || length > 32) return {};
    const bool title = token[0] >= u'A' && token[0] <= u'Z';
    const char16_t first = title ? token[0] + 32 : token[0];
    for (const auto& pair : rules) {
        if (pair.typo[0] != first || (title && pair.id == 1)) continue; // Teh can be a name.
        size_t i = 1;
        while (i < length && pair.typo[i] && token[i] == pair.typo[i]) ++i;
        if (i != length || pair.typo[i]) continue;
        Decision result{};
        result.rule = pair.id;
        while (pair.corrected[result.length]) {
            if (result.length == 32) return {};
            result.replacement[result.length] = pair.corrected[result.length];
            ++result.length;
        }
        if (title) result.replacement[0] -= 32;
        return result;
    }
    return {};
}
}
