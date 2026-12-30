#pragma once
#include <windows.h>
#include <wincrypt.h>
#include <shlobj.h>
#include "profile.h"

namespace quiet {
// Explicit menu commands only. The correction path never touches disk.
// Exclusive across processes and sessions. Windows releases the handle
// on process death. Never truncate an existing staging file in place.
struct Writer {
    HANDLE lock=INVALID_HANDLE_VALUE;
    wchar_t temp[MAX_PATH]{};
    explicit Writer(const wchar_t* file) {
        if (!*file || wcslen(file)>=MAX_PATH-5) return;
        wcscpy(temp,file);
        wcscat(temp,L".lck");
        lock=CreateFileW(temp,DELETE,0,nullptr,OPEN_ALWAYS,
                         FILE_FLAG_DELETE_ON_CLOSE|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if (lock==INVALID_HANDLE_VALUE) return;
        wcscpy(temp,file);
        wcscat(temp,L".new");
    }
    bool prepare() const {
        return lock!=INVALID_HANDLE_VALUE &&
               (DeleteFileW(temp) || GetLastError()==ERROR_FILE_NOT_FOUND);
    }
    Writer(const Writer&)=delete;
    Writer& operator=(const Writer&)=delete;
    ~Writer() { if (lock!=INVALID_HANDLE_VALUE) CloseHandle(lock); }
};
inline void ensureParentDir(const wchar_t* file) {
    wchar_t parent[MAX_PATH]{};
    if (!file || wcslen(file)>=MAX_PATH) return;
    wcscpy(parent,file);
    if (wchar_t* slash=wcsrchr(parent,L'\\')) { *slash=0; CreateDirectoryW(parent,nullptr); }
}
inline bool localDataDir(wchar_t (&out)[MAX_PATH]) {
    wchar_t dir[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,dir))
        || dir[1]!=L':' || wcslen(dir)>MAX_PATH-56) return false;
    wchar_t root[]{dir[0],L':',L'\\',0};
    if (GetDriveTypeW(root)!=DRIVE_FIXED) return false;
    wcscpy(out,dir);
    wcscat(out,L"\\QuietType");
    return true;
}
struct ProfileStore {
    wchar_t file[MAX_PATH]{};
    bool local() {
        wchar_t dir[MAX_PATH]{};
        if (!localDataDir(dir)) return false;
        wcscpy(file,dir);
        wcscat(file,L"\\QuietType-preferences-v1.dat");
        return true;
    }
    bool erase() const {
        if (GetFileAttributesW(file)==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_PATH_NOT_FOUND) return true;
        Writer writer(file);
        if (!writer.prepare()) return false;
        return DeleteFileW(file) || GetLastError()==ERROR_FILE_NOT_FOUND;
    }
    bool save(const Profile& profile) const {
        ensureParentDir(file);
        Writer writer(file);
        if (!writer.prepare()) return false;
        BYTE plain[4+ruleLimit/8]{'Q','T','E',1};
        size_t count{};
        const auto* rules=englishRules(count);
        for (size_t i=0;i<count;++i) {
            const auto id=rules[i].id;
            if (profile.stats(id).explicitBlock) plain[4+id/8]|=BYTE(1u<<(id%8));
        }
        DATA_BLOB input{sizeof plain,plain},blob{};
        const BOOL sealed=CryptProtectData(&input,nullptr,nullptr,nullptr,nullptr,
                                           CRYPTPROTECT_UI_FORBIDDEN,&blob);
        SecureZeroMemory(plain,sizeof plain);
        if (!sealed) return false;
        const auto* temp=writer.temp;
        HANDLE h=CreateFileW(temp,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        bool ok=false;
        if (h!=INVALID_HANDLE_VALUE) {
            DWORD n{};
            ok=blob.cbData<=4096 && WriteFile(h,blob.pbData,blob.cbData,&n,nullptr) &&
                n==blob.cbData && FlushFileBuffers(h);
            CloseHandle(h);
            ok=ok && MoveFileExW(temp,file,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
            if (!ok) DeleteFileW(temp);
        }
        LocalFree(blob.pbData);
        return ok;
    }
    bool load(Profile& profile) const {
        HANDLE h=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                             FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if (h==INVALID_HANDLE_VALUE) return false;
        BYTE bytes[4097];
        DWORD n{};
        const bool ok=ReadFile(h,bytes,sizeof bytes,&n,nullptr) && n && n<sizeof bytes;
        CloseHandle(h);
        if (!ok) return false;
        DATA_BLOB blob{n,bytes},out{};
        if (!CryptUnprotectData(&blob,nullptr,nullptr,nullptr,nullptr,
                                CRYPTPROTECT_UI_FORBIDDEN,&out)) return false;
        const auto* p=out.pbData;
        const bool valid=out.cbData==4+ruleLimit/8 && !memcmp(p,"QTE\1",4) && !(p[4]&1);
        if (valid) {
            size_t count{};
            const auto* rules=englishRules(count);
            for (size_t i=0;i<count;++i) {
                const auto id=rules[i].id;
                if (p[4+id/8]&(1u<<(id%8))) profile.protect(id);
            }
        }
        SecureZeroMemory(out.pbData,out.cbData);
        LocalFree(out.pbData);
        return valid;
    }
};
}
