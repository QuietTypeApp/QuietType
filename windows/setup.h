#pragma once
// Installs for the current user only: no administrator rights, no service, no driver.
// The same program is the installer when its file name contains "Setup".
#include <windows.h>
#include "support_generated.h"
#include <commctrl.h>
#include <shlobj.h>
#include <shobjidl.h>

namespace quiet::setup {
inline constexpr wchar_t consentText[]=
    L"QuietType sees keystrokes across apps. It uses nearby text in memory for corrections and undo. "
    L"It keeps no typing history and sends nothing online.\n\n"
    L"My Words and saved learning data are encrypted on this PC. Settings, app rules, correction totals "
    L"and their start date are stored without encryption.\n\n"
    L"QuietType skips recognized password fields. Listed terminals and code editors are off by default. "
    L"Detection can miss unusual fields. Pause before typing sensitive information.\n\n"
    L"On a work computer, check with IT first. Security software may flag this app.\n\nEnable QuietType?";
inline constexpr const wchar_t* appKey=L"Software\\QuietType";
inline constexpr const wchar_t* runKey=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr const wchar_t* removeKey=L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\QuietType";
inline constexpr const wchar_t* windowClass=L"QuietTypeLive";

struct Paths { wchar_t dir[MAX_PATH]{},exe[MAX_PATH]{},notices[MAX_PATH]{},link[MAX_PATH]{}; };
inline bool paths(Paths& p) {
    wchar_t local[MAX_PATH]{},programs[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,local)) ||
        FAILED(SHGetFolderPathW(nullptr,CSIDL_PROGRAMS,nullptr,SHGFP_TYPE_CURRENT,programs)) ||
        wcslen(local)>180 || wcslen(programs)>200) return false;
    swprintf(p.dir,MAX_PATH,L"%ls\\Programs\\QuietType",local);
    swprintf(p.exe,MAX_PATH,L"%ls\\QuietType.exe",p.dir);
    swprintf(p.notices,MAX_PATH,L"%ls\\Notices.txt",p.dir);
    swprintf(p.link,MAX_PATH,L"%ls\\QuietType.lnk",programs);
    return true;
}
inline bool text(const wchar_t* key,const wchar_t* name,const wchar_t* value) {
    return !RegSetKeyValueW(HKEY_CURRENT_USER,key,name,REG_SZ,value,static_cast<DWORD>((wcslen(value)+1)*sizeof(wchar_t)));
}
inline bool number(const wchar_t* key,const wchar_t* name,DWORD value) {
    return !RegSetKeyValueW(HKEY_CURRENT_USER,key,name,REG_DWORD,&value,sizeof value);
}
inline DWORD number(const wchar_t* name,DWORD otherwise) {
    DWORD v{},size=sizeof v;
    return RegGetValueW(HKEY_CURRENT_USER,appKey,name,RRF_RT_REG_DWORD,nullptr,&v,&size) ? otherwise : v;
}
inline bool startsWithWindows() { return !RegGetValueW(HKEY_CURRENT_USER,runKey,L"QuietType",RRF_RT_REG_SZ,nullptr,nullptr,nullptr); }
inline void startWithWindows(bool on,const wchar_t* exe) {
    wchar_t command[MAX_PATH+4]{};
    swprintf(command,MAX_PATH+4,L"\"%ls\"",exe);
    if (on) text(runKey,L"QuietType",command);
    else RegDeleteKeyValueW(HKEY_CURRENT_USER,runKey,L"QuietType");
}
// Ask the running copy to save and leave, then wait for it.
inline bool closeRunning() {
    const HWND w=FindWindowW(windowClass,nullptr);
    if (!w) return true;
    DWORD pid{};
    GetWindowThreadProcessId(w,&pid);
    const HANDLE p=OpenProcess(SYNCHRONIZE,FALSE,pid);
    PostMessageW(w,WM_CLOSE,0,0);
    const bool gone=p && WaitForSingleObject(p,5000)==WAIT_OBJECT_0;
    if (p) CloseHandle(p);
    return gone;
}
inline bool shortcut(const Paths& p) {
    IShellLinkW* link{};
    IPersistFile* file{};
    bool ok=false;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_IShellLinkW,reinterpret_cast<void**>(&link)))) {
        link->SetPath(p.exe);
        link->SetWorkingDirectory(p.dir);
        link->SetDescription(L"Fixes typos as you type");
        ok=SUCCEEDED(link->QueryInterface(IID_IPersistFile,reinterpret_cast<void**>(&file))) && SUCCEEDED(file->Save(p.link,TRUE));
        if (file) file->Release();
        link->Release();
    }
    return ok;
}
// Removes the installed language files, and the folder if nothing else is in it.
inline void removeBasePacks(const Paths& p) {
    if (wcslen(p.dir)+20>=MAX_PATH) return;
    wchar_t dir[MAX_PATH]{},pattern[MAX_PATH]{};
    swprintf(dir,MAX_PATH,L"%ls\\languages",p.dir);
    swprintf(pattern,MAX_PATH,L"%ls\\*.qtpk",dir);
    WIN32_FIND_DATAW found{};
    const HANDLE h=FindFirstFileW(pattern,&found);
    if (h!=INVALID_HANDLE_VALUE) {
        do {
            wchar_t file[MAX_PATH]{};
            if (wcslen(dir)+1+wcslen(found.cFileName)>=MAX_PATH) continue;
            swprintf(file,MAX_PATH,L"%ls\\%ls",dir,found.cFileName);
            DeleteFileW(file);
        } while (FindNextFileW(h,&found));
        FindClose(h);
    }
    RemoveDirectoryW(dir);
}
// Languages other than English come as files next to the program. False when one could not be copied.
inline bool copyBasePacks(const wchar_t* selfExe,const Paths& p) {
    bool copied=true;
    wchar_t srcDir[MAX_PATH]{},dstDir[MAX_PATH]{};
    wcsncpy(srcDir,selfExe,MAX_PATH-1);
    if (wchar_t* slash=wcsrchr(srcDir,L'\\')) *slash=0;
    else return false;
    if (wcslen(p.dir)+12>=MAX_PATH) return false;
    swprintf(dstDir,MAX_PATH,L"%ls\\languages",p.dir);
    SHCreateDirectoryExW(nullptr,dstDir,nullptr);
    const auto copyFrom=[&](const wchar_t* dir) {
        if (wcslen(dir)+10>=MAX_PATH) return;
        wchar_t pat[MAX_PATH]{};
        swprintf(pat,MAX_PATH,L"%ls\\*.qtpk",dir);
        WIN32_FIND_DATAW fd{};
        HANDLE h=FindFirstFileW(pat,&fd);
        if (h==INVALID_HANDLE_VALUE) return;
        do {
            if ((fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) || !_wcsicmp(fd.cFileName,L"en.qtpk")) continue; // English is built in
            wchar_t from[MAX_PATH]{},to[MAX_PATH]{};
            if (wcslen(dir)+1+wcslen(fd.cFileName)>=MAX_PATH || wcslen(dstDir)+1+wcslen(fd.cFileName)>=MAX_PATH) continue;
            swprintf(from,MAX_PATH,L"%ls\\%ls",dir,fd.cFileName);
            swprintf(to,MAX_PATH,L"%ls\\%ls",dstDir,fd.cFileName);
            if (!CopyFileW(from,to,FALSE)) copied=false;
        } while (FindNextFileW(h,&fd));
        FindClose(h);
    };
    copyFrom(srcDir);
    if (wcslen(srcDir)+12<MAX_PATH) {
        wchar_t sub[MAX_PATH]{};
        swprintf(sub,MAX_PATH,L"%ls\\languages",srcDir);
        copyFrom(sub);
    }
    return copied;
}
inline bool writeNotices(const Paths& p) {
    const HRSRC r=FindResourceW(nullptr,MAKEINTRESOURCEW(10),RT_RCDATA);
    const HGLOBAL g=r ? LoadResource(nullptr,r) : nullptr;
    const HANDLE f=g ? CreateFileW(p.notices,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr) : INVALID_HANDLE_VALUE;
    if (f==INVALID_HANDLE_VALUE) return false;
    DWORD n{};
    const DWORD size=SizeofResource(nullptr,r);
    const bool ok=WriteFile(f,LockResource(g),size,&n,nullptr) && n==size;
    CloseHandle(f);
    return ok;
}
inline bool registerApp(const Paths& p) {
    wchar_t remove[MAX_PATH+16]{},quietly[MAX_PATH+24]{};
    swprintf(remove,MAX_PATH+16,L"\"%ls\" --uninstall",p.exe);
    swprintf(quietly,MAX_PATH+24,L"\"%ls\" --uninstall --silent",p.exe);
    return text(removeKey,L"DisplayName",L"QuietType") && text(removeKey,L"DisplayIcon",p.exe) &&
        text(removeKey,L"DisplayVersion",support::version) && text(removeKey,L"InstallLocation",p.dir) &&
        text(removeKey,L"UninstallString",remove) && text(removeKey,L"QuietUninstallString",quietly) &&
        number(removeKey,L"EstimatedSize",4900) && number(removeKey,L"NoModify",1) && number(removeKey,L"NoRepair",1);
}
inline int message(const wchar_t* s,UINT kind) { return MessageBoxW(nullptr,s,L"QuietType",kind|MB_SETFOREGROUND); }

inline int install(bool silent) {
    Paths existing{};
    const bool installed=paths(existing) && GetFileAttributesW(existing.exe)!=INVALID_FILE_ATTRIBUTES;
    BOOL withWindows=installed ? startsWithWindows() : TRUE; // on for a new install, unchanged by an update
    if (!silent) {
        const TASKDIALOG_BUTTON buttons[]={{IDOK,L"Install and turn on"}};
        TASKDIALOGCONFIG c{};
        c.cbSize=sizeof c;
        c.dwFlags=TDF_ALLOW_DIALOG_CANCELLATION|TDF_SIZE_TO_CONTENT;
        if (withWindows) c.dwFlags|=TDF_VERIFICATION_FLAG_CHECKED;
        c.dwCommonButtons=TDCBF_CANCEL_BUTTON;
        c.pszWindowTitle=L"QuietType Setup";
        c.hMainIcon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1));
        c.dwFlags|=TDF_USE_HICON_MAIN;
        c.pszMainInstruction=L"Fix typos as you type";
        c.pszContent=consentText;
        c.pszVerificationText=L"Start QuietType when I sign in to Windows";
        c.pszFooter=L"Installs for you only. Turn it off any time with Ctrl+Shift+Space (you can change this) or a click on its icon by the clock.";
        c.pszFooterIcon=TD_INFORMATION_ICON;
        c.pButtons=buttons;
        c.cButtons=1;
        c.nDefaultButton=IDCANCEL;
        int button{};
        if (FAILED(TaskDialogIndirect(&c,&button,nullptr,&withWindows)) || button!=IDOK) return 1;
    }
    Paths p{};
    wchar_t self[MAX_PATH]{};
    const DWORD n=GetModuleFileNameW(nullptr,self,MAX_PATH);
    const bool ok=n && n<MAX_PATH && paths(p) && closeRunning() &&
        (SHCreateDirectoryExW(nullptr,p.dir,nullptr)==ERROR_SUCCESS || GetFileAttributesW(p.dir)!=INVALID_FILE_ATTRIBUTES) &&
        copyBasePacks(self,p) && CopyFileW(self,p.exe,FALSE) && writeNotices(p) && registerApp(p) && shortcut(p);
    if (!ok) {
        if (!silent) message(L"QuietType could not be installed. If it is running, exit it from the tray and try again.",MB_ICONERROR);
        return 1;
    }
    if (silent) return 0; // turned on and agreed to later, by a person
    startWithWindows(withWindows!=FALSE,p.exe);
    number(appKey,L"KeyboardConsent",1);
    ShellExecuteW(nullptr,L"open",p.exe,L"--welcome",p.dir,SW_SHOWNORMAL);
    return 0;
}

// eraseLearned is supplied by the program, which knows its own files.
inline int uninstall(bool silent,bool (*eraseLearned)()) {
    int forget=IDNO;
    if (!silent) {
        const TASKDIALOG_BUTTON buttons[]={{IDNO,L"Keep my data"},{IDYES,L"Remove everything"}};
        TASKDIALOGCONFIG c{};
        c.cbSize=sizeof c;
        c.dwFlags=TDF_ALLOW_DIALOG_CANCELLATION|TDF_SIZE_TO_CONTENT|TDF_USE_HICON_MAIN;
        c.hMainIcon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1));
        c.pszWindowTitle=L"QuietType";
        c.pszMainInstruction=L"Uninstall QuietType?";
        c.pszContent=L"Uninstalling removes the app and resets your settings.\n\n"
            L"You can keep My Words, learned spellings, packs and languages for next time, "
            L"or permanently delete them.";
        c.pButtons=buttons;
        c.cButtons=2;
        c.dwCommonButtons=TDCBF_CANCEL_BUTTON;
        c.nDefaultButton=IDCANCEL;
        if (FAILED(TaskDialogIndirect(&c,&forget,nullptr,nullptr)) ||
            (forget!=IDYES && forget!=IDNO)) return 1;
    }
    Paths p{};
    if (!paths(p)) return 1;
    if (!closeRunning()) {
        if (!silent) message(L"QuietType is still running. Exit it from the tray and try again.",MB_ICONERROR);
        return 1;
    }
    if (forget==IDYES && !eraseLearned()) {
        message(L"Some saved data could not be deleted. Close any open pack or language files and retry uninstalling. QuietType is still installed.",MB_ICONWARNING);
        return 1;
    }
    startWithWindows(false,p.exe);
    const LSTATUS cleared=RegDeleteTreeW(HKEY_CURRENT_USER,appKey);
    if (cleared!=ERROR_SUCCESS && cleared!=ERROR_FILE_NOT_FOUND) {
        if (!silent) message(L"Could not remove your settings. QuietType is still installed.",MB_ICONWARNING);
        return 1;
    }
    RegDeleteTreeW(HKEY_CURRENT_USER,removeKey);
    DeleteFileW(p.link);
    DeleteFileW(p.notices);
    removeBasePacks(p);
    // A running program cannot delete itself. Remove only this one file, then the
    // folder if it is empty, a moment after we exit.
    wchar_t cmd[MAX_PATH]{},line[1200]{};
    if (!GetSystemDirectoryW(cmd,MAX_PATH-10)) return 1;
    wcscat(cmd,L"\\cmd.exe");
    swprintf(line,1200,L"\"%ls\" /d /c ping -n 3 127.0.0.1 >nul & del /q \"%ls\" & rd \"%ls\"",cmd,p.exe,p.dir);
    STARTUPINFOW si{};
    si.cb=sizeof si;
    PROCESS_INFORMATION pi{};
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH,temp);
    if (CreateProcessW(cmd,line,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,temp,&si,&pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    else {
        if (!silent) message(L"Could not schedule removal of the application file.",MB_ICONWARNING);
        return 1;
    }
    if (!silent) message(L"QuietType has been removed.",MB_ICONINFORMATION);
    return 0;
}
}
