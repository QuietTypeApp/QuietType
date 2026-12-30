#pragma once
#include <stddef.h>

namespace quiet {
inline constexpr unsigned ruleLimit = 256;
struct Decision {
    unsigned rule = 0;
    char16_t replacement[33]{};
    size_t length = 0;
};

struct Rule { unsigned id; const char* typo; const char* corrected; };
const Rule* englishRules(size_t& count) noexcept;

// Only a complete, bounded token from an eligible host. Zero rule means abstain.
Decision english(const char16_t* token, size_t length, bool protectedWord) noexcept;
}
