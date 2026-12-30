#pragma once
// The word awaiting proof, handed from the hook thread to the worker. Both sides work on copies under a lock, and
// every question has a number: an answer that comes late is dropped, so it can neither meet nor wake a newer question.
#include <windows.h>
#include <string.h>

namespace quiet {
// The same field can be judged more than once. Once refused it stays closed, whatever was said before.
inline bool fieldOpen(LONG field,LONG approved,LONG refused) { return approved==field && refused!=field; }

struct Claim {
    char16_t text[80]{};
    size_t length{};
    bool capital{}; // whether a sentence ends right before it is of interest
    LONG id{};
};

struct Answer {
    bool yes{};      // exactly this word sits before the caret
    bool first{};    // it is the first on its line
    bool stop{};     // a sentence ends right before it
    bool answered{}; // the app showed us the text, whether or not it matched
};

class ClaimBox {
    SRWLOCK lock=SRWLOCK_INIT;
    Claim claim{};
    Answer result{};
public:
    // The event is set when the present question has its answer.
    void ask(const char16_t* text,size_t length,bool capital,HANDLE done) {
        if (length>sizeof claim.text/sizeof *text) length=0;
        AcquireSRWLockExclusive(&lock);
        SecureZeroMemory(claim.text,sizeof claim.text);
        memcpy(claim.text,text,length*sizeof *text);
        claim.length=length;
        claim.capital=capital;
        ++claim.id;
        result={};
        ResetEvent(done);
        ReleaseSRWLockExclusive(&lock);
    }
    void take(Claim& copy) {
        AcquireSRWLockShared(&lock);
        copy=claim;
        ReleaseSRWLockShared(&lock);
    }
    bool current(LONG id) {
        AcquireSRWLockShared(&lock);
        const bool same=claim.length && claim.id==id;
        ReleaseSRWLockShared(&lock);
        return same;
    }
    void answer(LONG id,const Answer& a,HANDLE done) {
        AcquireSRWLockExclusive(&lock);
        if (claim.length && claim.id==id) { result=a; SetEvent(done); }
        ReleaseSRWLockExclusive(&lock);
    }
    // Ends the question, answered or not, and wipes the word.
    Answer finish() {
        AcquireSRWLockExclusive(&lock);
        const Answer a=result;
        SecureZeroMemory(claim.text,sizeof claim.text);
        claim.length=0;
        result={};
        ReleaseSRWLockExclusive(&lock);
        return a;
    }
};
}
