#pragma once
#include "english.h"
namespace quiet {
inline constexpr unsigned dictionaryRule=ruleLimit;
Decision dictionary(const char16_t* token,size_t n);
}
