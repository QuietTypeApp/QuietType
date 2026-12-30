#include "profile_store.h"
#include <stdio.h>
#define REQUIRE(x) do { if (!(x)) { printf("Store failure %d\n",__LINE__); return false; } } while(0)
bool exercise(quiet::ProfileStore& store) {
    quiet::Profile p;
    p.protect(1);
    REQUIRE(p.verifiedUndo(2,p.applied(2)));
    REQUIRE(store.save(p));
    p.reset();
    REQUIRE(store.load(p) && !p.permits(1) && p.permits(2));
    wchar_t temp[MAX_PATH]{};
    wcscpy(temp,store.file);
    wcscat(temp,L".new");
    HANDLE busy=CreateFileW(temp,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    REQUIRE(busy!=INVALID_HANDLE_VALUE);
    p.reset();
    const bool interrupted=!store.save(p);
    CloseHandle(busy);
    REQUIRE(interrupted && store.load(p) && !p.permits(1));
    {
        quiet::Writer writer(store.file);
        REQUIRE(writer.prepare() && !store.erase() && !store.save(p));
    }
    // Child exits between staging and rename, skipping C++ destructors.
    wchar_t exe[MAX_PATH]{},cmd[MAX_PATH*2+32]{};
    REQUIRE(GetModuleFileNameW(nullptr,exe,MAX_PATH)<MAX_PATH);
    swprintf(cmd,sizeof cmd/sizeof *cmd,L"\"%ls\" --interrupt \"%ls\"",exe,store.file);
    STARTUPINFOW start{};
    start.cb=sizeof start;
    PROCESS_INFORMATION child{};
    REQUIRE(CreateProcessW(exe,cmd,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&start,&child));
    const auto wait=WaitForSingleObject(child.hProcess,10000);
    DWORD status{};
    GetExitCodeProcess(child.hProcess,&status);
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    REQUIRE(wait==WAIT_OBJECT_0 && status==42 && GetFileAttributesW(temp)!=INVALID_FILE_ATTRIBUTES);
    p.reset();
    REQUIRE(store.load(p) && !p.permits(1));
    p.reset();
    p.protect(3);
    REQUIRE(store.save(p) && GetFileAttributesW(temp)==INVALID_FILE_ATTRIBUTES);
    p.reset();
    REQUIRE(store.load(p) && p.permits(1) && !p.permits(3));
    HANDLE h=CreateFileW(store.file,GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,0,nullptr);
    REQUIRE(h!=INVALID_HANDLE_VALUE);
    DWORD n{};
    WriteFile(h,"bad",3,&n,nullptr);
    CloseHandle(h);
    p.reset();
    REQUIRE(!store.load(p) && p.permits(1));
    REQUIRE(store.erase() && store.erase());
    puts("Encrypted preferences: explicit-only, interrupted save, corruption and erase passed");
    return true;
}
int main() {
    int argc{};
    auto args=CommandLineToArgvW(GetCommandLineW(),&argc);
    if (!args) return 1;
    if (argc==3 && !wcscmp(args[1],L"--interrupt")) {
        quiet::Writer writer(args[2]);
        if (writer.lock==INVALID_HANDLE_VALUE) return 2;
        HANDLE stage=CreateFileW(writer.temp,GENERIC_WRITE,0,nullptr,CREATE_NEW,0,nullptr);
        if (stage==INVALID_HANDLE_VALUE) return 3;
        ExitProcess(42);
    }
    LocalFree(args);
    wchar_t dir[MAX_PATH]{};
    quiet::ProfileStore store;
    const DWORD n=GetTempPathW(MAX_PATH,dir);
    if (!n || n>MAX_PATH-24 || !GetTempFileNameW(dir,L"QTP",0,store.file)) return 1;
    const bool ok=exercise(store);
    store.erase();
    return ok ? 0 : 1;
}
