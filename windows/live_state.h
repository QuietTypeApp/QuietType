#pragma once
// What the parts of the live program share. Included only by live.cpp and its parts.
#include <windows.h>
#include <shellapi.h>
#include <wincrypt.h>
#include <shlobj.h>
#include <initguid.h>
#include <uiautomation.h>
#include <stdio.h>
#include "session.h"
#include "scintilla.h"
#include "accessible_text.h"
#include "claim.h"
#include "lang_packs.h"
#include "habits_store.h"
#include "accent.h"
#include "packs_manager.h"
#include "settings_dialog.h"
#include "tray_flyout.h"
#include "setup.h"
#include "totals.h"

namespace {
constexpr ULONG_PTR ours=0x51544c56; // marks our own keystrokes
constexpr UINT trayMessage=WM_APP+1,learnedMessage=WM_APP+2,shownMessage=WM_APP+3,keyboardMessage=WM_APP+4;
constexpr UINT refusedMessage=WM_APP+5; // to the hook thread
constexpr UINT_PTR saveTimer=1,totalTimer=2;
enum : unsigned {
    cmdPause=1,cmdSettings,cmdStrict,cmdBalanced,cmdEager,cmdExit,cmdForgetAll,cmdStartup,cmdShortcut,cmdApp,cmdLearned,cmdFixes,
    cmdOpenPacks,cmdReloadPacks,cmdModeAuto,cmdModeBase,cmdDefBase,cmdAppPackAuto,cmdAppPackBaseOnly,
    cmdModePackBase=100,cmdDefPackBase=200,cmdAppPackBase=300
};
static_assert(cmdExit==6 && cmdStartup==8 && cmdShortcut==9,"Update tip/install.ps1 tray commands");

quiet::Session session;         // hook thread only
quiet::KeyLayout activeLayout;  // filled dynamically from active Windows HKL
HKL lastLayout{};
quiet::Habits* learnt[quiet::BasePackManager::maxLangs]{}; // one per installed language, guarded by learning
CRITICAL_SECTION learning;
quiet::Fixes* fixes[quiet::BasePackManager::maxLangs]{}; // the same for the user's own corrections
quiet::PackManager packs;       // guarded by learning
quiet::BasePackManager basePacks; // memory-mapped .qtpk base language packs
WORD keyboard=LANG_ENGLISH;       // language of the keyboard typed on last, guarded by learning
wchar_t activeExe[64]{};        // hook thread cache for foreground process name
volatile LONG paused{},care=1,slangOpt=1,confusablesOpt=1,phoneticOpt=1,capitalsOpt=1,learnOpt=1,suggestOpt=0;
volatile LONG field=1;          // changes whenever focus may have moved
volatile LONG approved{},refused{}; // field numbers the worker has judged
volatile LONG corrected{},reverted{},unproven{},slowest{};
constinit quiet::Totals totals; // window thread only
HANDLE ask{},checked{},prove{},proved{},wake{};
constinit quiet::ClaimBox claims; // the word or phrase awaiting proof
DWORD hookThread{};             // set before the first key can arrive
HWND window{},lastForeground{};
HWND volatile focusWindow{};    // the last focus notice, also read by the worker
volatile LONG focusObject{},focusChild{};
DWORD wordTime{};              // when the current word began, in the system tick clock
volatile LONG lateFocus{},midWordFocus{},bgFocus{};
#ifdef QT_GUEST
char interruptions[600]{};    // test build only: which window interrupted a word
#endif
UINT taskbarCreated{};
bool guest{};
}
