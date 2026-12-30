#pragma once
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdio.h>
#include <wchar.h>
#include "session.h"
#include "habits_store.h"
#include "packs_manager.h"
#include "setup.h"
#include "smooth.h"
#include "ui_theme.h"

namespace quiet::ui {

// Clean modern Windows-11-style Settings window.
// Pure native Win32, DPI-scaled (PerMonitorV2), Light & Dark mode aware, zero STL / external dependencies.
struct SettingsHost {
    HWND mainWindow{};
    CRITICAL_SECTION* lock{};
    Session* session{};
    Habits* const* learnt{}; // one per language. The lists show them together
    unsigned (*languageCount)(){};
    Fixes* const* fixes{}; // one per language too
    const char* (*languageCode)(unsigned language){};
    int (*keyboardLanguage)(WORD langId){}; // -1 when it has no language file
    unsigned (*typedLanguage)(){};
    bool (*idle)(wchar_t (&why)[160]){}; // why nothing is corrected right now
    void (*keyboardIs)(WORD langId){};
    int (*chosenLanguage)(){};            // -1 follows the keyboard
    void (*chooseLanguage)(int language){};
    int (*addLanguage)(HWND owner){};     // file picker -> validate & load .qtpk live, returns new index or -1
    void (*openLanguages)(){};
    PackManager* packs{};
    volatile LONG* paused{};
    volatile LONG* care{};
    volatile LONG* slangOpt{};
    volatile LONG* confusablesOpt{};
    volatile LONG* phoneticOpt{};
    volatile LONG* capitalsOpt{};
    volatile LONG* learnOpt{};
    volatile LONG* suggestOpt{};
    volatile LONG* corrected{};
    volatile LONG* reverted{};
    volatile LONG* field{};
    void (*totalLine)(wchar_t (&out)[128]){};
    wchar_t* activeExe{};
    const wchar_t* shortcutName{};
    const wchar_t* fixName{};
    const wchar_t* lastAppExe{};
    const wchar_t* lastAppTitle{};
    bool (*appOn)(const wchar_t* exe){};
    bool (*neverApp)(const wchar_t* exe){};
    void (*appTitle)(const wchar_t* path,wchar_t (&title)[64]){};
    bool (*saveFixes)(HWND owner,unsigned language){};
    void (*scheduleSaveLearned)(){};
    void (*updateTrayIcon)(const wchar_t* say){};
    void (*changeShortcut)(){};
    void (*changeFixKeys)(){};
    void (*forgetAll)(HWND owner){};
};

namespace detail {

constexpr const wchar_t* appsRegKey=L"Software\\QuietType\\Apps";

struct OpenAppEntry {
    wchar_t exe[64]{};
    wchar_t title[64]{};
};

struct AppRuleRow {
    wchar_t exe[64]{};
};

// Control IDs grouped cleanly by page.
enum : int {
    // Page 0: General (200..229)
    idGenStatus=200, idGenActiveApp=201, idGenToggle=202,
    idGenCareHdr=203, idGenStrict=204, idGenBalanced=205, idGenEager=206,
    idGenOptHdr=207, idGenSlang=208, idGenConf=209, idGenPhon=210, idGenStartup=211,
    idGenKeyLbl=212, idGenKeyVal=213, idGenKeyBtn=214,
    idGenTryHdr=215, idGenTryHint=216, idGenTryBox=217, idGenCaps=218,
    idGenKeyHdr=219, idGenFixLbl=220, idGenFixVal=221, idGenFixBtn=222,
    // Page 1: Packs (300..315)
    idPackLive=300, idPackModeOff=301,
    idPackDefCb=305, idPackDefHint=306,
    idPackListHdr=307, idPackList=308, idPackPreview=309,
    idPackEdit=310, idPackFolder=311, idPackReload=312, idPackLangLbl=313, idPackLangCb=314, idPackAdd=315,
    // Page 2: Apps (400..415)
    idAppSub=400, idAppLive=401, idAppPickLbl=402, idAppPickCb=403, idAppBrowse=404,
    idAppRuleLbl=405, idAppRuleCb=406, idAppSave=407,
    idAppListHdr=408, idAppList=409, idAppRemove=410, idAppRefresh=411, idAppHint=412,
    // Page 3: My Words (500..515)
    idWordSub=500, idWordFromLbl=501, idWordToLbl=502, idWordFrom=503, idWordTo=504, idWordAdd=505,
    idWordList=506, idWordRemove=507, idWordImport=508, idWordExport=509, idWordHint=510, idWordLangLbl=511, idWordLangCb=512,
    // Page 4: Learned (600..615)
    idPrivNote=600, idLearnTotal=601, idSlipHdr=602, idSlipNames=603, idSlipCounts=604,
    idUndoHdr=605, idUndoList=606, idUndoAllow=607, idUndoForget=608,
    idSugList=610, idSugAdd=611, idSugDismiss=612, idLearnOn=613, idLearnState=614, idSugOn=615,
    // Page 5: Languages (700..715)
    idLangSub=700, idLangLbl=701, idLangCb=702, idLangNow=703, idLangHdr=704, idLangList=705, idLangFolder=706, idLangAdd=708,
    idAbout=800
};

struct SettingsWin {
    static constexpr int pageCount=6;
    static constexpr int navOrder[pageCount]={0,5,1,2,3,4};
    static constexpr int sideW=192;
    static constexpr int logicalW=780;
    static constexpr int logicalH=632;

    SettingsHost host{};
    Theme theme{};
    HWND hwnd{};
    UINT dpi=96;
    int page=0;
    int hoverNav=-1;
    bool running=true;
    Session trySession{};

    OpenAppEntry openApps[64]{};
    unsigned openAppCount{};
    AppRuleRow ruleRows[96]{};
    unsigned ruleRowCount{};
    char sugFrom[Suggestions::capacity][keyBytes]{};
    char sugTo[Suggestions::capacity][keyBytes]{};
    uint8_t sugLang[Suggestions::capacity]{};
    unsigned sugRowCount{};
    unsigned packsLang{}; // whose packs are chosen on the Packs page. Follows the keyboard
    unsigned wordsLang{}; // whose own words are shown. Follows the keyboard
    int wheelAcc[5]{};

    static LRESULT CALLBACK wheelListProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR ref) {
        if (msg==WM_MOUSEWHEEL && ref) {
            auto* acc=reinterpret_cast<int*>(ref);
            *acc+=GET_WHEEL_DELTA_WPARAM(w);
            constexpr int step=40; // 1 row per 1/3 notch: crisp on touchpads and notched wheels alike
            int lines=0;
            while (*acc>=step) { *acc-=step; --lines; }
            while (*acc<=-step) { *acc+=step; ++lines; }
            if (lines) {
                const int cur=static_cast<int>(SendMessageW(h,LB_GETTOPINDEX,0,0));
                const int total=static_cast<int>(SendMessageW(h,LB_GETCOUNT,0,0));
                int next=cur+lines;
                if (next<0) next=0;
                if (next>=total) next=total>0 ? total-1 : 0;
                if (next!=cur) SendMessageW(h,LB_SETTOPINDEX,static_cast<WPARAM>(next),0);
            }
            return 0;
        }
        return DefSubclassProc(h,msg,w,l);
    }

    int S(int px) const { return sc(px,dpi); }
    unsigned langCount() const { return host.languageCount ? host.languageCount() : 1; }

    RECT navRect(int idx) const {
        return {S(10),S(86+idx*42),S(sideW-10),S(86+idx*42+34)};
    }

    // Redraws only the item left and the item entered.
    void setHover(int hit) {
        if (hit==hoverNav) return;
        const int both[2]={hoverNav,hit};
        hoverNav=hit;
        for (const int i : both) if (i>=0) { const RECT r=navRect(i); InvalidateRect(hwnd,&r,FALSE); }
    }

    HWND addCtrl(const wchar_t* cls,const wchar_t* text,DWORD style,DWORD exStyle,int x,int y,int w,int h,int id,HFONT font) const {
        HWND c=CreateWindowExW(exStyle,cls,text,WS_CHILD|style,S(x),S(y),S(w),S(h),hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        if (c && font) SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
        if (c) applyControlTheme(c,theme.dark);
        return c;
    }

    static bool isCardControl(int id) {
        if (id==idGenStatus || id==idGenActiveApp || (id>=idGenCareHdr && id<=idGenKeyVal) || id==idGenTryHdr || id==idGenTryHint || id==idGenCaps || (id>=idGenKeyHdr && id<=idGenFixVal) || id==idWordHint) return true;
        if (id>=idPackLive && id<=idPackDefHint) return true;
        if (id>=idAppLive && id<=idAppRuleLbl) return true;
        if (id>=idWordFromLbl && id<=idWordToLbl) return true;
        if (id==idLangLbl) return true;
        if ((id>=idLearnTotal && id<=idSlipCounts) || id==idLearnOn || id==idLearnState) return true;
        return false;
    }

    static bool isMutedControl(int id) {
        return id==idLangSub || id==idGenActiveApp || id==idGenTryHint || id==idPackDefHint || id==idAppSub || id==idAppHint || id==idWordSub || id==idWordHint || id==idWordLangLbl || id==idPackLangLbl || id==idPrivNote || id==idLearnTotal || id==idLearnState;
    }

    void formatActiveBanner(wchar_t (&out)[180]) const {
        wchar_t packName[80]{};
        bool isOverride=false;
        const wchar_t* exe=(host.lastAppExe && host.lastAppExe[0]) ? host.lastAppExe : host.activeExe;
        const wchar_t* title=(host.lastAppTitle && host.lastAppTitle[0]) ? host.lastAppTitle : exe;
        EnterCriticalSection(host.lock);
        host.packs->activePackName(exe,packName,&isOverride);
        LeaveCriticalSection(host.lock);
        wchar_t why[160]{};
        if (host.idle(why)) {
            wcscpy(out,why);
        } else if (isOverride) {
            swprintf(out,180,L"Temporary override (all apps): %ls",packName);
        } else if (exe && exe[0] && host.appOn && !host.appOn(exe)) {
            swprintf(out,180,L"Last app (%ls): QuietType is turned off for this app",title);
        } else if (title && title[0]) {
            swprintf(out,180,L"Active in %ls: %ls",title,packName);
        } else {
            swprintf(out,180,L"Active pack: %ls",packName);
        }
    }

    // The lists leave out packs that do not fit, so a row's place says nothing. Each carries its pack, or a mode.
    void addPick(int cb,const wchar_t* text,int pack) const {
        const LRESULT at=SendDlgItemMessageW(hwnd,cb,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(text));
        SendDlgItemMessageW(hwnd,cb,CB_SETITEMDATA,static_cast<WPARAM>(at),pack);
    }

    int picked(int cb,LRESULT at=-1) const {
        if (at<0) at=SendDlgItemMessageW(hwnd,cb,CB_GETCURSEL,0,0);
        return static_cast<int>(SendDlgItemMessageW(hwnd,cb,CB_GETITEMDATA,static_cast<WPARAM>(at<0 ? 0 : at),0));
    }

    void pick(int cb,int pack) const {
        const LRESULT n=SendDlgItemMessageW(hwnd,cb,CB_GETCOUNT,0,0);
        for (LRESULT i=0;i<n;++i) if (picked(cb,i)==pack) { SendDlgItemMessageW(hwnd,cb,CB_SETCURSEL,static_cast<WPARAM>(i),0); return; }
        SendDlgItemMessageW(hwnd,cb,CB_SETCURSEL,0,0);
    }

    static constexpr int ruleOff=-3; // beside the modes of PackManager

    void drawCard(HDC dc,int x,int y,int w,int h) const {
        smoothShape(dc,S(x),S(y),S(x+w)-S(x),S(y+h)-S(y),S(8),theme.cardBg,theme.borderCol);
    }

    // The window itself (settings_dialog.h)
    void showPage(int p);
    void paint(HDC dc) const;
    static LRESULT CALLBACK wndProc(HWND h,UINT msg,WPARAM w,LPARAM l);
    void createControls();
    void handleCommand(WORD id,WORD note);

    // General (settings_general.h)
    void createGeneral();
    static LRESULT CALLBACK tryBoxProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR ref);
    void refreshGeneral() const;
    void generalCommand(WORD id,WORD note);

    // Packs (settings_packs.h)
    void createPacks();
    void updatePackPreview() const;
    void drawPackDetails(const DRAWITEMSTRUCT& item) const;
    void updatePackHint() const;
    void refreshPacks() const;
    void showPacks(unsigned language);
    void packsCommand(WORD id,WORD note);

    // Apps (settings_apps.h)
    void createApps();
    void addOpenAppIfMissing(const wchar_t* exe,const wchar_t* title);
    static BOOL CALLBACK enumWinCb(HWND h,LPARAM l);
    void populateOpenApps(const wchar_t* selectExe=nullptr);
    void refreshApps(const wchar_t* selectExe=nullptr);
    void syncSelectedAppRuleDropdown() const;
    void appsCommand(WORD id,WORD note);

    void createAbout();

    // Words (settings_words.h)
    void createWords();
    void showWords(unsigned language);
    void refreshWords() const;
    static size_t readBox(HWND d,int id,char16_t (&out)[72]);
    void exportPersonalWords() const;
    void importPack(const wchar_t* path,const char* text,size_t bytes,unsigned to,const char* packId);
    void importWordsFile(bool asPack);
    void wordsCommand(WORD id,WORD note);

    // Learned (settings_learned.h)
    void createLearned();
    void refreshLearned();
    void learnedCommand(WORD id,WORD note);

    // Languages (settings_languages.h)
    void createLanguages();
    void syncLanguageCombos() const;
    void languagePicker(int lblId,int cbId,int owner,unsigned selected) const;
    void refreshLanguages() const;
    void languagesCommand(WORD id,WORD note);
};

} // namespace detail
} // namespace quiet::ui
