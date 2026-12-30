#pragma once
#include "english.h"
#include "habits.h"
#include "layout.h"
#include "qtpk.h"

namespace quiet {
// Noisy-channel spelling correction. Each candidate is weighed by how common the
// word is and how likely this exact slip is, against "you meant what you typed".
// Offline, no allocation on lookup, no text kept. Mount a .qtpk BasePack first.
inline constexpr unsigned engineRule = ruleLimit+1;
enum class Care { strict, balanced, eager };

// Mounted binary base language pack (.qtpk) + its 1 MB bloom filter.
struct BasePack {
    QtpkView view{};
    uint64_t* filter{};
    bool load(const void* data, size_t size);
    void unload();
    bool ready() const { return view.valid() && filter!=nullptr; }
};

// Words an overlay pack adds, and how common each one is while that pack is on.
enum class Common : uint8_t { usual, rare, common, very }; // usual: at least "common", never less than the language says
struct PackWord { char word[keyBytes]; Common level; };    // lower-case UTF-8
struct PackWords { const PackWord* list{}; unsigned count{}; uint32_t id{}; }; // id: a new one for every compiled pack stack
void engineWords(const PackWords& words); // for the calling thread. Cheap when nothing changed
bool packWord(const char16_t* word, size_t length); // one of those, so it is never changed

// Optional per-app / pack policy seam so future overlay packs plug in without changing call sites.
struct Policy {
    bool slang=true;
    bool confusables=true;     // real-word context swaps ("come form" -> "come from")
    bool phonetic=true;        // sound-alike fallback ("fizishun" -> "physician")
    bool capitals=false;       // capital after a full stop ("Done. what" -> "Done. What"), used by Session
    bool prevNumber=false;     // previous token was a number ("5 m")
    bool sentenceStart=false;  // token starts a sentence or line ("Wy is")
    bool clauseEnd=false;      // token ends a clause/line (punctuation or Enter: no next word coming)
    const KeyLayout* layout{}; // null = default US QWERTY
};

void engineStart(); // initializes frequency table once (idempotent)
void engineUse(const BasePack* pack); // O(1) active language switch; nullptr = no base pack (safe abstain)
bool engineMount(const void* data, size_t size); // convenience single-pack mount for tests/tools
bool engineReady();
const char* engineLang();
bool engineRules(uint32_t rule); // the active language switched this rule on (qtpk.h)
bool shortForm(const char* word); // lower case: "mr", "etc", whose full stop ends no sentence
// Letters only, lower case or Title case. Zero rule means leave the word alone.
Decision engine(const char16_t* token, size_t length, Care care = Care::strict, const Habits* habits = nullptr,
    const char* previous = nullptr, const char* next = nullptr, const Policy* policy = nullptr,
    const char* before = nullptr); // neighbours, lower case, if known. before: the word before previous
// The space landed one key early or late ("o fthe", "int he"), or inside a word ("th e"). Both halves as they were typed.
// sure: how many times likelier the answer is than the two halves as they stand.
struct Respaced { char text[72]; float sure; bool joined,real; }; // real: both halves are words of their own
Respaced respace(const char16_t* a,size_t n,const char16_t* b,size_t m,const char* previous=nullptr,const KeyLayout* layout=nullptr);
// The likeliest meanings of one word, best first, for when the user asks. Real words are allowed,
// nothing has to be certain. Lower case letters only; the answers may hold an apostrophe or a space.
constexpr unsigned guessMost=5;
unsigned guesses(const char* word,size_t length,const Habits* habits,const char* previous,const Policy* policy,char (&out)[guessMost][36]);
bool dictionaryWord(const char16_t* word, size_t length);
bool everydayWord(const char16_t* word, size_t length);
bool likelyRepair(const char16_t* typed, size_t typedLength, const char16_t* meant, size_t meantLength);
Slip classify(const char16_t* typed, size_t typedLength, const char16_t* meant, size_t meantLength);
}
