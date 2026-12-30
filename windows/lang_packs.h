#pragma once
#include "engine.h"
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <string.h>

namespace quiet {

// A read-only .qtpk that Windows pages in as needed (no extra RAM copy of the 4 MB tables):
// English from inside the program, any other language from its own memory-mapped file.
struct MappedBasePack {
    HANDLE file=INVALID_HANDLE_VALUE;
    HANDLE map{};
    const void* view{};
    size_t size{};
    BasePack pack{};

    bool openBuiltIn() {
        close();
        const HRSRC r=FindResourceW(nullptr,MAKEINTRESOURCEW(11),RT_RCDATA);
        const HGLOBAL g=r ? LoadResource(nullptr,r) : nullptr;
        return g && pack.load(LockResource(g),SizeofResource(nullptr,r));
    }
    bool open(const wchar_t* path) {
        close();
        file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if (file==INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER sz{};
        if (!GetFileSizeEx(file,&sz) || sz.QuadPart<static_cast<LONGLONG>(sizeof(QtpkHeader)) || sz.QuadPart>(64ll<<20)) {
            close();
            return false;
        }
        size=static_cast<size_t>(sz.QuadPart);
        map=CreateFileMappingW(file,nullptr,PAGE_READONLY,0,0,nullptr);
        if (!map) { close(); return false; }
        view=MapViewOfFile(map,FILE_MAP_READ,0,0,0);
        if (!view || !pack.load(view,size)) { close(); return false; }
        return true;
    }

    void close() {
        pack.unload();
        if (view) { UnmapViewOfFile(view); view=nullptr; }
        if (map) { CloseHandle(map); map=nullptr; }
        if (file!=INVALID_HANDLE_VALUE) { CloseHandle(file); file=INVALID_HANDLE_VALUE; }
        size=0;
    }
};

// Discovers and memory-maps installed .qtpk base language packs and switches active language in O(1).
struct BasePackManager {
    static constexpr unsigned maxLangs=16;
    MappedBasePack* slots{};
    unsigned count{};
    WORD activeLangId=0xffff;
    int activeIndex=-1;
    int always=-1; // the language the user chose, or -1 to follow the keyboard

    // Any language: Windows names it, and a file with that name in its header serves it. A file for one alphabet
    // ("uz-Latn") goes before one for the language as a whole ("uz").
    int forKeyboard(WORD langId) const {
        const LCID id=MAKELCID(langId,SORT_DEFAULT);
        wchar_t name[9]{},scripts[40]{};
        if (!GetLocaleInfoW(id,LOCALE_SISO639LANGNAME,name,9) || !name[0] || wcslen(name)>7) return -1;
        char code[8]{};
        for (unsigned i=0;name[i];++i) code[i]=static_cast<char>(name[i]);
        if (strlen(code)==2 && GetLocaleInfoW(id,LOCALE_SSCRIPTS,scripts,40) && wcslen(scripts)>=4) {
            char full[8]{code[0],code[1],'-',0,0,0,0,0};
            for (unsigned i=0;i<4;++i) full[3+i]=static_cast<char>(scripts[i]);
            const int exact=findLang(full);
            if (exact>=0) return exact;
        }
        return findLang(code);
    }

    // Keyboards whose letters Windows turns into other writing. Correcting those letters would break it.
    static bool composes(WORD langId) {
        const WORD l=PRIMARYLANGID(langId);
        return l==LANG_CHINESE || l==LANG_JAPANESE || l==LANG_KOREAN || l==LANG_VIETNAMESE;
    }
    // The language to correct in with this keyboard, -1 when there is none.
    int which(WORD langId) const { return always>=0 && !composes(langId) ? always : forKeyboard(langId); }

    // Takes effect at the next key. An unknown code, such as one no longer installed, follows the keyboard.
    void choose(const char* code) { always=findLang(code); activeLangId=0xffff; }

    // Why nothing is corrected with this keyboard. False when something is.
    bool idle(WORD langId,wchar_t (&why)[160]) const {
        why[0]=0;
        if (which(langId)>=0) return false;
        wchar_t name[64]{};
        if (!GetLocaleInfoW(MAKELCID(langId,SORT_DEFAULT),LOCALE_SENGLISHLANGUAGENAME,name,64)) wcscpy(name,L"another language");
        swprintf(why,160,composes(langId) ? L"Not correcting: QuietType does not work with %ls keyboards." :
            L"Not correcting: your keyboard is set to %ls, which is not installed.",name);
        return true;
    }

    int findLang(const char* code) const {
        if (!code || !*code) return -1;
        for (unsigned i=0;i<count;++i)
            if (!_stricmp(slots[i].pack.view.lang,code)) return static_cast<int>(i);
        return -1;
    }

    void scanDir(const wchar_t* dir) {
        if (!dir || !*dir || count>=maxLangs) return;
        wchar_t pattern[MAX_PATH]{};
        if (wcslen(dir)+10>=MAX_PATH) return;
        swprintf(pattern,MAX_PATH,L"%ls\\*.qtpk",dir);
        WIN32_FIND_DATAW fd{};
        HANDLE h=FindFirstFileW(pattern,&fd);
        if (h==INVALID_HANDLE_VALUE) return;
        do {
            if ((fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) || count>=maxLangs) continue;
            wchar_t full[MAX_PATH]{};
            if (wcslen(dir)+1+wcslen(fd.cFileName)>=MAX_PATH) continue;
            swprintf(full,MAX_PATH,L"%ls\\%ls",dir,fd.cFileName);
            MappedBasePack candidate{};
            if (candidate.open(full)) {
                if (findLang(candidate.pack.view.lang)<0) {
                    slots[count++]=candidate;
                } else {
                    candidate.close();
                }
            }
        } while (FindNextFileW(h,&fd));
        FindClose(h);
    }

    static bool userDir(wchar_t (&out)[MAX_PATH]) {
        wchar_t appData[MAX_PATH]{};
        if (FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,appData)) || wcslen(appData)>=220) return false;
        swprintf(out,MAX_PATH,L"%ls\\QuietType\\languages",appData);
        return true;
    }

    // False only when the program itself is damaged: English is always inside it.
    bool init() {
        shutdown();
        engineStart();
        slots=static_cast<MappedBasePack*>(calloc(maxLangs,sizeof(MappedBasePack)));
        if (!slots) return false;
        for (unsigned i=0;i<maxLangs;++i) slots[i].file=INVALID_HANDLE_VALUE;

        // English first, so an "en.qtpk" lying around never replaces the one this program was built with.
        if (!slots[0].openBuiltIn() || strcmp(slots[0].pack.view.lang,"en")) return false;
        count=1;
        // Other languages, in this order: %LOCALAPPDATA%\QuietType\languages, <exeDir>\languages, <exeDir>
        wchar_t userLangs[MAX_PATH]{};
        if (userDir(userLangs)) scanDir(userLangs);
        wchar_t exe[MAX_PATH]{};
        if (GetModuleFileNameW(nullptr,exe,MAX_PATH) && wcslen(exe)<MAX_PATH) {
            if (wchar_t* slash=wcsrchr(exe,L'\\')) {
                *slash=0;
                wchar_t sub[MAX_PATH]{};
                if (wcslen(exe)+12<MAX_PATH) {
                    swprintf(sub,MAX_PATH,L"%ls\\languages",exe);
                    scanDir(sub);
                }
                scanDir(exe);
            }
        }
        activeIndex=0;
        activeLangId=LANG_ENGLISH;
        engineUse(&slots[0].pack);
        return true;
    }

    // Validates a .qtpk file, copies it into %LOCALAPPDATA%\QuietType\languages\<code>.qtpk, and maps it.
    // Runs outside any lock; call attach() under the lock to make it live without restarting.
    bool prepareInstall(const wchar_t* srcPath,MappedBasePack& outPack,wchar_t (&err)[160]) const {
        outPack.close();
        err[0]=0;
        if (count>=maxLangs) { wcscpy(err,L"Too many languages installed (maximum 16)."); return false; }
        MappedBasePack probe{};
        if (!probe.open(srcPath)) {
            wcscpy(err,L"That file is not a valid QuietType language file (.qtpk).");
            return false;
        }
        char code[8]{};
        memcpy(code,probe.pack.view.lang,sizeof code);
        probe.close();
        if (!_stricmp(code,"en")) {
            wcscpy(err,L"English is already built into QuietType.");
            return false;
        }
        if (findLang(code)>=0) {
            wcscpy(err,L"That language is already installed.");
            return false;
        }
        wchar_t dir[MAX_PATH]{},dst[MAX_PATH]{};
        if (!userDir(dir)) { wcscpy(err,L"Could not locate the languages folder."); return false; }
        SHCreateDirectoryExW(nullptr,dir,nullptr);
        if (wcslen(dir)+1+strlen(code)+6>=MAX_PATH) { wcscpy(err,L"Languages folder path is too long."); return false; }
        swprintf(dst,MAX_PATH,L"%ls\\%hs.qtpk",dir,code);
        if (_wcsicmp(srcPath,dst)!=0 && !CopyFileW(srcPath,dst,FALSE)) {
            wcscpy(err,L"Could not copy the language file into the languages folder.");
            return false;
        }
        if (!outPack.open(dst)) {
            wcscpy(err,L"The language file could not be loaded after copying.");
            return false;
        }
        return true;
    }

    // Attaches a prepared MappedBasePack under the caller's lock. Returns new slot index or -1.
    int attach(const MappedBasePack& livePack) {
        if (!slots || count>=maxLangs || findLang(livePack.pack.view.lang)>=0) return -1;
        const int idx=static_cast<int>(count);
        slots[count++]=livePack;
        activeLangId=0xffff;
        return idx;
    }

    // Follows the keyboard language. Returns false when no .qtpk is installed for it.
    bool activate(WORD langId) {
        if (langId==activeLangId) return activeIndex>=0;
        activeLangId=langId;
        activeIndex=which(langId);
        engineUse(activeIndex>=0 ? &slots[activeIndex].pack : nullptr);
        return activeIndex>=0;
    }

    void shutdown() {
        engineUse(nullptr);
        if (slots) {
            for (unsigned i=0;i<count;++i) slots[i].close();
            free(slots);
            slots=nullptr;
        }
        count=0;
        activeIndex=-1;
        activeLangId=0xffff;
    }
};

} // namespace quiet
