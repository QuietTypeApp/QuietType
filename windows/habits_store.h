#pragma once
#include "profile_store.h"
#include "fixes.h"
#include <stdio.h>

namespace quiet {
inline bool localFile(wchar_t (&file)[MAX_PATH],const wchar_t* name) {
    ProfileStore place;
    if (!place.local()) return false;
    wcscpy(file,place.file);
    wcscpy(wcsrchr(file,L'\\')+1,name);
    return true;
}
inline bool eraseFile(const wchar_t* file) {
    if (GetFileAttributesW(file)==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_PATH_NOT_FOUND) return true;
    Writer writer(file);
    if (!writer.prepare()) return false;
    return DeleteFileW(file) || GetLastError()==ERROR_FILE_NOT_FOUND;
}
// Moves files from older separate locations (%LOCALAPPDATA%\packs, loose %LOCALAPPDATA%\QuietType-*.dat,
// and %APPDATA%\QuietType\languages) into one %LOCALAPPDATA%\QuietType\ folder without overwriting.
inline void migrateLegacyData() {
    wchar_t dataDir[MAX_PATH]{};
    if (!localDataDir(dataDir)) return;
    wchar_t localBase[MAX_PATH]{};
    wcscpy(localBase,dataDir);
    if (wchar_t* slash=wcsrchr(localBase,L'\\')) *slash=0;
    else return;
    CreateDirectoryW(dataDir,nullptr);

    // 1. %LOCALAPPDATA%\packs\*.qtpack -> %LOCALAPPDATA%\QuietType\packs\*.qtpack
    wchar_t oldPacks[MAX_PATH]{},newPacks[MAX_PATH]{},pat[MAX_PATH]{};
    if (wcslen(localBase)+18<MAX_PATH && wcslen(dataDir)+18<MAX_PATH) {
        swprintf(oldPacks,MAX_PATH,L"%ls\\packs",localBase);
        swprintf(newPacks,MAX_PATH,L"%ls\\packs",dataDir);
        const DWORD oldAttr=GetFileAttributesW(oldPacks);
        if (oldAttr!=INVALID_FILE_ATTRIBUTES && (oldAttr&FILE_ATTRIBUTE_DIRECTORY)) {
            swprintf(pat,MAX_PATH,L"%ls\\*.qtpack",oldPacks);
            WIN32_FIND_DATAW fd{};
            const HANDLE h=FindFirstFileW(pat,&fd);
            if (h!=INVALID_HANDLE_VALUE) {
                CreateDirectoryW(newPacks,nullptr);
                do {
                    if (fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) continue;
                    wchar_t from[MAX_PATH]{},to[MAX_PATH]{};
                    if (wcslen(oldPacks)+1+wcslen(fd.cFileName)>=MAX_PATH || wcslen(newPacks)+1+wcslen(fd.cFileName)>=MAX_PATH) continue;
                    swprintf(from,MAX_PATH,L"%ls\\%ls",oldPacks,fd.cFileName);
                    swprintf(to,MAX_PATH,L"%ls\\%ls",newPacks,fd.cFileName);
                    if (GetFileAttributesW(to)==INVALID_FILE_ATTRIBUTES) MoveFileW(from,to);
                } while (FindNextFileW(h,&fd));
                FindClose(h);
                RemoveDirectoryW(oldPacks);
            }
        }
    }

    // 2. Loose %LOCALAPPDATA%\QuietType-*.dat -> %LOCALAPPDATA%\QuietType\QuietType-*.dat
    if (wcslen(localBase)+18<MAX_PATH) {
        swprintf(pat,MAX_PATH,L"%ls\\QuietType-*.dat",localBase);
        WIN32_FIND_DATAW fd{};
        const HANDLE h=FindFirstFileW(pat,&fd);
        if (h!=INVALID_HANDLE_VALUE) {
            do {
                if (fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) continue;
                wchar_t from[MAX_PATH]{},to[MAX_PATH]{};
                if (wcslen(localBase)+1+wcslen(fd.cFileName)>=MAX_PATH || wcslen(dataDir)+1+wcslen(fd.cFileName)>=MAX_PATH) continue;
                swprintf(from,MAX_PATH,L"%ls\\%ls",localBase,fd.cFileName);
                swprintf(to,MAX_PATH,L"%ls\\%ls",dataDir,fd.cFileName);
                if (GetFileAttributesW(to)==INVALID_FILE_ATTRIBUTES) MoveFileW(from,to);
            } while (FindNextFileW(h,&fd));
            FindClose(h);
        }
    }

    // 3. %APPDATA%\QuietType\languages\*.qtpk -> %LOCALAPPDATA%\QuietType\languages\*.qtpk
    wchar_t roaming[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,roaming)) && wcslen(roaming)<220) {
        wchar_t oldRoot[MAX_PATH]{},oldLangs[MAX_PATH]{},newLangs[MAX_PATH]{};
        swprintf(oldRoot,MAX_PATH,L"%ls\\QuietType",roaming);
        swprintf(oldLangs,MAX_PATH,L"%ls\\languages",oldRoot);
        const DWORD oldAttr=GetFileAttributesW(oldLangs);
        if (oldAttr!=INVALID_FILE_ATTRIBUTES && (oldAttr&FILE_ATTRIBUTE_DIRECTORY) && wcslen(dataDir)+12<MAX_PATH) {
            swprintf(newLangs,MAX_PATH,L"%ls\\languages",dataDir);
            CreateDirectoryW(newLangs,nullptr);
            swprintf(pat,MAX_PATH,L"%ls\\*.qtpk",oldLangs);
            WIN32_FIND_DATAW fd{};
            const HANDLE h=FindFirstFileW(pat,&fd);
            if (h!=INVALID_HANDLE_VALUE) {
                do {
                    if (fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) continue;
                    wchar_t from[MAX_PATH]{},to[MAX_PATH]{};
                    if (wcslen(oldLangs)+1+wcslen(fd.cFileName)>=MAX_PATH || wcslen(newLangs)+1+wcslen(fd.cFileName)>=MAX_PATH) continue;
                    swprintf(from,MAX_PATH,L"%ls\\%ls",oldLangs,fd.cFileName);
                    swprintf(to,MAX_PATH,L"%ls\\%ls",newLangs,fd.cFileName);
                    if (GetFileAttributesW(to)==INVALID_FILE_ATTRIBUTES) MoveFileExW(from,to,MOVEFILE_COPY_ALLOWED);
                } while (FindNextFileW(h,&fd));
                FindClose(h);
            }
            RemoveDirectoryW(oldLangs);
            RemoveDirectoryW(oldRoot);
        }
    }
}
inline bool eraseUserFolders() {
    wchar_t dataDir[MAX_PATH]{};
    if (!localDataDir(dataDir) || wcslen(dataDir)+24>=MAX_PATH) return false;
    bool ok=true;
    const auto cleanExt=[&](const wchar_t* sub,const wchar_t* ext) {
        wchar_t dir[MAX_PATH]{},pat[MAX_PATH]{};
        swprintf(dir,MAX_PATH,L"%ls\\%ls",dataDir,sub);
        swprintf(pat,MAX_PATH,L"%ls\\*%ls",dir,ext);
        WIN32_FIND_DATAW fd{};
        const HANDLE h=FindFirstFileW(pat,&fd);
        if (h!=INVALID_HANDLE_VALUE) {
            do {
                if (fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) continue;
                wchar_t file[MAX_PATH]{};
                if (wcslen(dir)+1+wcslen(fd.cFileName)>=MAX_PATH) { ok=false; continue; }
                swprintf(file,MAX_PATH,L"%ls\\%ls",dir,fd.cFileName);
                if (!DeleteFileW(file)) ok=false;
            } while (FindNextFileW(h,&fd));
            if (GetLastError()!=ERROR_NO_MORE_FILES) ok=false;
            FindClose(h);
        } else if (GetLastError()!=ERROR_FILE_NOT_FOUND && GetLastError()!=ERROR_PATH_NOT_FOUND) ok=false;
        RemoveDirectoryW(dir);
    };
    cleanExt(L"packs",L".qtpack");
    cleanExt(L"languages",L".qtpk");
    RemoveDirectoryW(dataDir);
    return ok;
}
// Seals the bytes for this Windows account and swaps them in. Wipes the input.
inline bool seal(const wchar_t* file,BYTE* plain,DWORD n) {
    ensureParentDir(file);
    DATA_BLOB input{n,plain},blob{};
    Writer writer(file);
    const bool sealed=writer.prepare() && CryptProtectData(&input,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&blob);
    SecureZeroMemory(plain,n);
    if (!sealed) return false;
    bool ok=false;
    const HANDLE f=CreateFileW(writer.temp,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (f!=INVALID_HANDLE_VALUE) {
        DWORD wrote{};
        ok=WriteFile(f,blob.pbData,blob.cbData,&wrote,nullptr) && wrote==blob.cbData && FlushFileBuffers(f);
        CloseHandle(f);
        ok=ok && MoveFileExW(writer.temp,file,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
        if (!ok) DeleteFileW(writer.temp);
    }
    LocalFree(blob.pbData);
    return ok;
}
// The caller wipes and frees out.pbData.
inline bool unseal(const wchar_t* file,DATA_BLOB& out) {
    const HANDLE f=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if (f==INVALID_HANDLE_VALUE) return false;
    static BYTE bytes[64000];
    DWORD n{};
    const bool read=ReadFile(f,bytes,sizeof bytes,&n,nullptr) && n && n<sizeof bytes;
    CloseHandle(f);
    DATA_BLOB blob{n,bytes};
    return read && CryptUnprotectData(&blob,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out);
}

// A file per language. English keeps the name it always had.
inline bool languageFile(wchar_t (&file)[MAX_PATH],const wchar_t* base,const char* lang) {
    wchar_t name[64]{};
    if (strcmp(lang,"en")) swprintf(name,64,L"%ls-%hs.dat",base,lang);
    else swprintf(name,64,L"%ls.dat",base);
    return localFile(file,name);
}
// Every language, also those whose file is no longer installed.
inline bool eraseLanguageFiles(const wchar_t* base) {
    wchar_t file[MAX_PATH]{},pattern[MAX_PATH]{};
    if (!languageFile(file,base,"en")) return false;
    bool ok=eraseFile(file);
    if (!languageFile(pattern,base,"*")) return false;
    WIN32_FIND_DATAW found{};
    const HANDLE h=FindFirstFileW(pattern,&found);
    if (h==INVALID_HANDLE_VALUE) return ok && (GetLastError()==ERROR_FILE_NOT_FOUND || GetLastError()==ERROR_PATH_NOT_FOUND);
    do {
        if (found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) continue;
        ok=wcslen(found.cFileName)<48 && localFile(file,found.cFileName) && eraseFile(file) && ok;
    } while (FindNextFileW(h,&found));
    if (GetLastError()!=ERROR_NO_MORE_FILES) ok=false;
    FindClose(h);
    return ok;
}

// The user's own corrections, in a file of their own: forgetting habits keeps them.
struct FixesStore {
    wchar_t file[MAX_PATH]{};
    static constexpr const wchar_t* base=L"QuietType-corrections-v1";
    bool local(const char* lang="en") { return languageFile(file,base,lang); }
    static bool eraseAll() { return eraseLanguageFiles(base); }
    bool erase() const { return eraseFile(file); }
    bool save(const Fixes& x) const {
        static BYTE plain[6+Fixes::capacity*(Fixes::fromBytes+130)];
        DWORD n=6;
        memcpy(plain,"QTC\2",4);
        plain[4]=static_cast<BYTE>(x.count);
        plain[5]=0;
        for (unsigned i=0;i<x.count;++i) {
            const size_t a=strlen(x.pairs[i].from),b=Fixes::length(x.pairs[i].to);
            plain[n++]=static_cast<BYTE>(a);
            memcpy(plain+n,x.pairs[i].from,a);
            n+=static_cast<DWORD>(a);
            plain[n++]=static_cast<BYTE>(b);
            memcpy(plain+n,x.pairs[i].to,b*2);
            n+=static_cast<DWORD>(b*2);
        }
        return seal(file,plain,n);
    }
    // Leaves x untouched unless the whole file is valid. Reads both v1 and v2 seamlessly.
    bool load(Fixes& x) const {
        DATA_BLOB out{};
        if (!unseal(file,out)) return false;
        static Fixes fresh;
        fresh=Fixes{};
        const BYTE* p=out.pbData;
        const DWORD n=out.cbData;
        DWORD at=6;
        const bool v1=n>=6 && !memcmp(p,"QTC\1",4);
        const bool v2=n>=6 && !memcmp(p,"QTC\2",4);
        // Exactly what Fixes::add accepts. One entry it could save but not load would lose the whole list.
        const DWORD maxFrom=v2 ? sizeof(Fixes::Pair::from)-1 : 32;
        const DWORD maxTo=v2 ? sizeof(Fixes::Pair::to)/sizeof(char16_t)-1 : 32;
        bool ok=(v1 || v2) && !p[5] && p[4]<=Fixes::capacity;
        for (unsigned i=0;ok && i<p[4];++i) {
            char16_t from[Fixes::fromMost+1]{},to[65]{};
            size_t length=0;
            const DWORD a=at<n ? p[at] : 0;
            ok=a && a<=maxFrom && at+1+a<n;
            if (!ok) break;
            ok=fromKey(reinterpret_cast<const char*>(p+at+1),a,from,Fixes::fromMost,length);
            if (!ok) break;
            at+=1+a;
            const DWORD b=p[at];
            ok=b && b<=maxTo && at+1+b*2<=n;
            if (!ok) break;
            memcpy(to,p+at+1,b*2);
            at+=1+b*2;
            ok=fresh.add(from,length,to,b) && fresh.count==i+1;
        }
        ok=ok && at==n;
        if (ok) x=fresh;
        SecureZeroMemory(out.pbData,out.cbData);
        LocalFree(out.pbData);
        SecureZeroMemory(&fresh,sizeof fresh);
        return ok;
    }
};

// What was learned, sealed for this Windows account. Same staged replace as the
// older preference file, so an interrupted save keeps the previous copy.
struct HabitsStore {
    static constexpr DWORD largest=6+slipKinds*4+Habits::capacity*keyBytes;
    wchar_t file[MAX_PATH]{};
    static constexpr const wchar_t* base=L"QuietType-learned-v1";
    bool local(const char* lang="en") { return languageFile(file,base,lang); }
    bool erase() const { return eraseFile(file); }
    static bool eraseAll() { return eraseLanguageFiles(base); }
    bool save(const Habits& h) const {
        static BYTE plain[largest];
        DWORD n=0;
        const auto put=[&](const void* p,size_t size) { memcpy(plain+n,p,size); n+=static_cast<DWORD>(size); };
        const uint16_t words=static_cast<uint16_t>(h.wordCount);
        put("QTH\1",4);
        put(h.counts,sizeof h.counts);
        put(&words,2);
        for (unsigned i=0;i<h.wordCount;++i) {
            const BYTE size=static_cast<BYTE>(strlen(h.words[i]));
            put(&size,1);
            put(h.words[i],size);
        }
        return seal(file,plain,n);
    }
    // Leaves h untouched unless the whole file is valid.
    bool load(Habits& h) const {
        DATA_BLOB out{};
        if (!unseal(file,out)) return false;
        static Habits fresh;
        fresh=Habits{};
        const BYTE* p=out.pbData;
        DWORD at=6+slipKinds*4;
        bool ok=out.cbData>=at && !memcmp(p,"QTH\1",4);
        uint16_t words{};
        if (ok) {
            memcpy(fresh.counts,p+4,sizeof fresh.counts);
            for (const auto c : fresh.counts) ok=ok && c<400;
            memcpy(&words,p+4+sizeof fresh.counts,2);
            ok=ok && words<=Habits::capacity;
        }
        for (unsigned i=0;ok && i<words;++i) {
            ok=at<out.cbData && p[at]>0 && p[at]<keyBytes && at+1+p[at]<=out.cbData;
            if (!ok) break;
            char16_t w[32]{};
            const size_t size=p[at++];
            size_t length=0;
            ok=fromKey(reinterpret_cast<const char*>(p+at),size,w,32,length);
            at+=static_cast<DWORD>(size);
            if (ok) fresh.keep(w,length);
            ok=ok && fresh.wordCount==i+1; // letters only, no repeats
        }
        ok=ok && at==out.cbData;
        if (ok) h=fresh;
        SecureZeroMemory(out.pbData,out.cbData);
        LocalFree(out.pbData);
        SecureZeroMemory(&fresh,sizeof fresh);
        return ok;
    }
};
}
