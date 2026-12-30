#pragma once
#include <windows.h>
#include <stdio.h>
// How many words were ever fixed and undone, and since when. Three numbers, never words, apps or times.
namespace quiet {
struct Totals {
    const wchar_t* key{};
    DWORD fixedBefore{},undoneBefore{},since{}; // since is a day such as 20261223
    LONG savedFixed{},savedUndone{};

    void load(const wchar_t* where) {
        key=where;
        fixedBefore=read(L"TotalFixed");
        undoneBefore=read(L"TotalUndone");
        since=read(L"TotalSince");
        if (!since) {
            SYSTEMTIME t{};
            GetLocalTime(&t);
            since=t.wYear*10000u+t.wMonth*100u+t.wDay;
            write(L"TotalSince",since);
        }
    }
    void save(LONG fixed,LONG undone) {
        if (!key) return;
        if (fixed!=savedFixed && write(L"TotalFixed",fixedBefore+static_cast<DWORD>(fixed))) savedFixed=fixed;
        if (undone!=savedUndone && write(L"TotalUndone",undoneBefore+static_cast<DWORD>(undone))) savedUndone=undone;
    }
    void line(LONG fixed,LONG undone,wchar_t (&out)[128]) const {
        static constexpr const wchar_t* months[12]={L"January",L"February",L"March",L"April",L"May",L"June",
            L"July",L"August",L"September",L"October",L"November",L"December"};
        const DWORD f=fixedBefore+static_cast<DWORD>(fixed);
        wchar_t a[16]{},b[16]{};
        grouped(f,a);
        grouped(undoneBefore+static_cast<DWORD>(undone),b);
        const DWORD month=since/100%100;
        swprintf(out,128,L"%ls %ls fixed since %lu %ls %lu  \x00b7  %ls undone",a,f==1 ? L"word" : L"words",since%100,
            months[month>=1 && month<=12 ? month-1 : 0],since/10000,b);
    }
private:
    static void grouped(DWORD n,wchar_t (&out)[16]) {
        if (n>=1000000) swprintf(out,16,L"%lu,%03lu,%03lu",n/1000000,n/1000%1000,n%1000);
        else if (n>=1000) swprintf(out,16,L"%lu,%03lu",n/1000,n%1000);
        else swprintf(out,16,L"%lu",n);
    }
    DWORD read(const wchar_t* name) const {
        DWORD v{},size=sizeof v;
        return RegGetValueW(HKEY_CURRENT_USER,key,name,RRF_RT_REG_DWORD,nullptr,&v,&size) ? 0 : v;
    }
    bool write(const wchar_t* name,DWORD v) const { return !RegSetKeyValueW(HKEY_CURRENT_USER,key,name,REG_DWORD,&v,sizeof v); }
};
}
