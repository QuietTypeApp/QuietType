#pragma once
#include <windows.h>
#include <wincrypt.h>
#include <stdio.h>
#include <wchar.h>
#include "overlay.h"
#include "habits_store.h"
#include "setup.h"
#include "language_name.h"

namespace quiet {

// Loads data-only .qtpack overlays from %LOCALAPPDATA%\QuietType\packs\,
// pre-compiles each pack stacked over the user's Default pack on load, and
// caches per-app bindings in memory so Alt-Tab is a single pointer swap.
struct PackManager {
    static constexpr unsigned maxPacks=32;
    static constexpr unsigned maxAppBindings=64;
    static constexpr const wchar_t* appPacksKey=L"Software\\QuietType\\AppPacks";

    struct Entry {
        wchar_t file[64]{};
        wchar_t displayName[64]{};
        char id[48]{};
        OverlayPack pack{};
        OverlayAudit audit{};
        CompiledOverlay compiled{}; // [this pack, default fallback], empty while another language is typed
        bool valid{};
    };

    struct AppBinding {
        wchar_t exe[64]{};
        char packId[48]{}; // empty = base language only (explicitly no default pack)
        int packIndex{-1}; // -1 = base language only, >=0 = index into entries
    };

    wchar_t dir[MAX_PATH]{};
    Entry* entries{};
    unsigned count{};
    unsigned failedCount{};
    wchar_t failedSummary[512]{};

    // The default pack of each language. English is stored as "DefaultPack", others as "DefaultPack-es".
    struct Default { char lang[8]{}; char id[48]{}; }; // empty id = the base language only
    static constexpr unsigned maxDefaults=32;
    Default defaults[maxDefaults]{};
    unsigned defaultCount{};
    int defaultIndex{-1}; // the one of the language being typed
    CompiledOverlay defaultCompiled{};

    // Manual session Mode override:
    //   modeAuto = follow per-app binding (or default fallback)
    //   modeBaseOnly = temporarily use base language only (no overlay)
    //   >= 0 = temporarily pin entries[manualMode] across all apps (no URL scraping)
    static constexpr int modeAuto=-2;
    static constexpr int modeBaseOnly=-1;
    int manualMode{modeAuto};

    // The language being typed. Packs made for another one stay out of it.
    char language[8]="en";
    void setLanguage(const char* lang) {
        if (!strcmp(language,lang)) return;
        strncpy(language,lang,7);
        recompileAll();
    }

    AppBinding* bindings{};
    unsigned bindingCount{};

    PackManager()=default;
    ~PackManager() {
        if (entries) {
            for (unsigned i=0;i<maxPacks;++i) { entries[i].pack.clear(); entries[i].compiled.clear(); }
            free(entries);
            entries=nullptr;
        }
        free(bindings);
        bindings=nullptr;
    }
    bool ensureStorage() {
        if (!entries) {
            entries=static_cast<Entry*>(calloc(maxPacks,sizeof(Entry)));
            if (!entries) return false;
            for (unsigned i=0;i<maxPacks;++i) {
                entries[i].pack.flags=OverlayFlags{};
                entries[i].compiled.flags=OverlayFlags{};
            }
        }
        if (!bindings) {
            bindings=static_cast<AppBinding*>(calloc(maxAppBindings,sizeof(AppBinding)));
            if (!bindings) return false;
        }
        return true;
    }

    bool initDir() {
        wchar_t probe[MAX_PATH]{};
        if (!localFile(probe,L"packs")) return false;
        wcscpy(dir,probe);
        return true;
    }

    // Fast Typing came later than the packs folder, so it is added once. Deleting it afterwards is final.
    void ensureFastTyping() const {
        if (!saves || !dir[0] || setup::number(L"StarterPacks",0)>=2) return;
        if (seedResource(12,L"fast-typing.qtpack")) setup::number(setup::appKey,L"StarterPacks",2);
    }

    bool seedResource(WORD id,const wchar_t* name) const {
        const HRSRC r=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
        const HGLOBAL g=r ? LoadResource(nullptr,r) : nullptr;
        const void* text=g ? LockResource(g) : nullptr;
        if (!text) return false;
        writeFile(name,text,SizeofResource(nullptr,r));
        return true;
    }

    // Seeds editable starter .qtpack files on first run only (when packs\ does not exist yet).
    void ensureStarterPacks() const {
        if (!dir[0]) return;
        const DWORD attrs=GetFileAttributesW(dir);
        if (attrs!=INVALID_FILE_ATTRIBUTES) return;
        // Create parent %LOCALAPPDATA%\QuietType if needed.
        wchar_t parent[MAX_PATH]{};
        wcscpy(parent,dir);
        if (wchar_t* slash=wcsrchr(parent,L'\\')) { *slash=0; CreateDirectoryW(parent,nullptr); }
        if (!CreateDirectoryW(dir,nullptr)) return;

        seedResource(13,L"casual-chat.qtpack");
        seedResource(14,L"coding.qtpack");
        seedResource(15,L"work-polish.qtpack");
    }

    int findById(const char* id) const {
        if (!id || !id[0]) return -1;
        for (unsigned i=0;i<count;++i) if (!_stricmp(entries[i].id,id)) return static_cast<int>(i);
        return -1;
    }

    int findBinding(const wchar_t* exe) const {
        if (!exe || !exe[0]) return -1;
        for (unsigned i=0;i<bindingCount;++i) if (!_wcsicmp(bindings[i].exe,exe)) return static_cast<int>(i);
        return -1;
    }

    const Default* ownDefault(const char* lang) const {
        for (unsigned i=0;i<defaultCount;++i) if (!_stricmp(defaults[i].lang,lang)) return defaults+i;
        for (unsigned i=0;i<defaultCount;++i) if (speaks(defaults[i].lang,lang)) return defaults+i; // "uz" for "uz-Latn"
        return nullptr;
    }
    // A language without a choice of its own uses the English one if that pack fits, as when there was one for all.
    int defaultFor(const char* lang) const {
        const Default* d=ownDefault(lang);
        if (!d) d=ownDefault("en");
        const int at=d ? findById(d->id) : -1;
        return fits(at,lang) ? at : -1;
    }
    void keepDefault(const char* lang,const char* id) {
        Default* d=nullptr;
        for (unsigned i=0;i<defaultCount;++i) if (!_stricmp(defaults[i].lang,lang)) d=defaults+i;
        if (!d) { if (defaultCount==maxDefaults) return; d=defaults+defaultCount++; }
        *d=Default{};
        strncpy(d->lang,lang,sizeof d->lang-1);
        strncpy(d->id,id,sizeof d->id-1);
    }

    void loadSettings() {
        if (!ensureStorage()) return;
        defaultCount=0;
        HKEY own{};
        if (RegOpenKeyExW(HKEY_CURRENT_USER,setup::appKey,0,KEY_READ,&own)==ERROR_SUCCESS) {
            for (DWORD i=0;;++i) {
                wchar_t name[64]{},val[48]{};
                DWORD nLen=64,type{},vBytes=sizeof val-sizeof *val;
                const LSTATUS st=RegEnumValueW(own,i,name,&nLen,nullptr,&type,reinterpret_cast<BYTE*>(val),&vBytes);
                if (st==ERROR_MORE_DATA) continue; // something longer, so not one of these
                if (st!=ERROR_SUCCESS) break;
                if (type!=REG_SZ || _wcsnicmp(name,L"DefaultPack",11) || (name[11] && name[11]!=L'-') || wcslen(name)>19) continue;
                char lang[16]{},id[48]{};
                WideCharToMultiByte(CP_UTF8,0,name[11] ? name+12 : L"en",-1,lang,sizeof lang,nullptr,nullptr);
                WideCharToMultiByte(CP_UTF8,0,val,-1,id,sizeof id,nullptr,nullptr);
                if (lang[0]) keepDefault(lang,id);
            }
            RegCloseKey(own);
        }
        bindingCount=0;
        HKEY key{};
        if (RegOpenKeyExW(HKEY_CURRENT_USER,appPacksKey,0,KEY_READ,&key)==ERROR_SUCCESS) {
            for (DWORD i=0;bindingCount<maxAppBindings;++i) {
                wchar_t name[64]{},val[48]{};
                DWORD nLen=64,type{},vBytes=sizeof val;
                if (RegEnumValueW(key,i,name,&nLen,nullptr,&type,reinterpret_cast<BYTE*>(val),&vBytes)!=ERROR_SUCCESS) break;
                if (type!=REG_SZ || !name[0]) continue;
                auto& b=bindings[bindingCount++];
                wcsncpy(b.exe,name,63);
                WideCharToMultiByte(CP_UTF8,0,val,-1,b.packId,sizeof b.packId,nullptr,nullptr);
                b.packIndex=-1;
            }
            RegCloseKey(key);
        }
    }

    void recompileAll() {
        defaultIndex=defaultFor(language);
        defaultCompiled.clear();
        if (defaultIndex>=0) {
            const OverlayPack* stack[]={&entries[defaultIndex].pack};
            defaultCompiled.compile(stack,1);
        }
        for (unsigned i=0;i<count;++i) {
            entries[i].compiled.clear();
            if (!fits(static_cast<int>(i))) continue;
            if (defaultIndex>=0 && static_cast<int>(i)!=defaultIndex) {
                const OverlayPack* stack[]={&entries[i].pack,&entries[defaultIndex].pack};
                if (!entries[i].compiled.compile(stack,2)) {
                    // Cross-pack cycle with default: compile standalone so user still gets this pack safely.
                    const OverlayPack* solo[]={&entries[i].pack};
                    entries[i].compiled.compile(solo,1);
                }
            } else {
                const OverlayPack* solo[]={&entries[i].pack};
                entries[i].compiled.compile(solo,1);
            }
        }
        for (unsigned i=0;i<bindingCount;++i) {
            bindings[i].packIndex=findById(bindings[i].packId);
        }
        if (manualMode>=static_cast<int>(count)) manualMode=modeAuto;
    }

    bool stageFile(const wchar_t* full,const void* text,size_t bytes,bool replace) const {
        // Stage beside the destination so a short write cannot destroy a working pack.
        wchar_t tmp[MAX_PATH]{};
        if (!GetTempFileNameW(dir,L"qtp",0,tmp)) return false;
        const HANDLE f=CreateFileW(tmp,GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if (f==INVALID_HANDLE_VALUE) { DeleteFileW(tmp); return false; }
        DWORD wrote{};
        const bool ok=WriteFile(f,text,static_cast<DWORD>(bytes),&wrote,nullptr) && wrote==bytes;
        CloseHandle(f);
        if (!ok || !MoveFileExW(tmp,full,replace ? MOVEFILE_REPLACE_EXISTING : 0)) {
            DeleteFileW(tmp);
            return false;
        }
        return true;
    }

    // Only replace a named, unmodified historical starter. Never recreate a missing file.
    bool upgrade(const wchar_t* name,const void* data,DWORD size,const char* first,const char* second=nullptr,const char* third=nullptr,const char* fourth=nullptr) const {
        wchar_t path[MAX_PATH]{};
        if (!dir[0] || wcslen(dir)+1+wcslen(name)>=MAX_PATH || !data || !size) return false;
        swprintf(path,MAX_PATH,L"%ls\\%ls",dir,name);
        HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if (file==INVALID_HANDLE_VALUE) return false;
        BYTE buf[8192],digest[32];
        DWORD got=0,len=sizeof digest;
        BY_HANDLE_FILE_INFORMATION info{};
        bool ok=false;
        if (GetFileInformationByHandle(file,&info) && !(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)
            && !info.nFileSizeHigh && info.nFileSizeLow<=sizeof buf && ReadFile(file,buf,sizeof buf,&got,nullptr)
            && got==info.nFileSizeLow && !(got==size && !memcmp(buf,data,size))
            && CryptHashCertificate2(L"SHA256",0,nullptr,buf,got,digest,&len) && len==32) {
            char hex[65]{};
            for (unsigned i=0;i<32;++i) sprintf(hex+2*i,"%02x",digest[i]);
            ok=!strcmp(hex,first) || (second && !strcmp(hex,second)) || (third && !strcmp(hex,third)) || (fourth && !strcmp(hex,fourth));
        }
        CloseHandle(file);
        return ok && stageFile(path,data,size,true);
    }

    bool checkedStarters=false;
    void upgradeStarters() {
        if (!saves || checkedStarters) return;
        checkedStarters=true;
        const auto update=[&](WORD id,const wchar_t* name,const char* first,const char* second=nullptr,const char* third=nullptr,const char* fourth=nullptr){
            const HRSRC r=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
            if (r) upgrade(name,LockResource(LoadResource(nullptr,r)),SizeofResource(nullptr,r),first,second,third,fourth);
        };
        update(12,L"fast-typing.qtpack","cd14f4aaf79dbba64af266c6810f2decd376d4fad46d5766ec440377fef3846d","236a16c4b6789331f9ee370cf4b8bc6993e015252507eed4ece0b225e7974e0d","92658e97aa33ba67b617831cc4369a63529aadb3e01b1502f7b268f3787e69c2");
        update(13,L"casual-chat.qtpack","c9d2588ddb7a8a0bee275e2c67d0989022cb6230645a2b5f07806c4a2b43a9d2","9726c8522643a556cb59cb26e572b9bf85d5e7cd17221a2fef8dd6ce470a69bb","dc2bfee32b8d36c8cb178607429941a35179b737752f099d725310744ba6e2bb","3c7c37bb3f4e93eb90b86a6b15c1ca83323a658091864176566f959e4d7b167c");
        update(14,L"coding.qtpack","b6d26087e3c76daadad3d46dbaa52229a625317a035445ee45d0bb4a341702d9","ec6424324487c05b5b3f3b03706e171970b410e802a79a97a91dc1f3269ed77b","6e515570c62f4efb15e055c7718fb90f4b56895b68fd332c9b4e96c317e78a67","aeb4f53c96ead4060a488b230295d1d494b89b93441b81916b694fb44cad791e");
        update(15,L"work-polish.qtpack","e05a0d6d21fd6558ca842e355dbdbfbb109efcf714fc52a674c04c9f1eff4ee6","514c666d73d16bf40015f5ddcaffb479c8698d52c293304ec06449a2c12be669","b9b599f60e1de6d53e81fea768dc5ab386ff7f24a134d1adff2737f3b9b9df26");
    }

    // A pinned pack stays pinned, although the places move.
    void reload() {
        if (!ensureStorage()) return;
        char pinned[48]{};
        if (manualMode>=0 && static_cast<unsigned>(manualMode)<count) strcpy(pinned,entries[manualMode].id);
        for (unsigned i=0;i<maxPacks;++i) {
            entries[i].pack.clear();
            entries[i].compiled.clear();
            entries[i].valid=false;
        }
        count=0;
        failedCount=0;
        failedSummary[0]=0;
        if (!dir[0] && !initDir()) return;
        ensureStarterPacks();
        ensureFastTyping();
        upgradeStarters();
        loadSettings();

        wchar_t pattern[MAX_PATH]{};
        swprintf(pattern,MAX_PATH,L"%ls\\*.qtpack",dir);
        WIN32_FIND_DATAW fd{};
        const HANDLE h=FindFirstFileW(pattern,&fd);
        if (h!=INVALID_HANDLE_VALUE) {
            do {
                if (fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) continue;
                if (count>=maxPacks) break;
                loadOne(fd.cFileName);
            } while (FindNextFileW(h,&fd));
            FindClose(h);
        }
        if (pinned[0]) { const int at=findById(pinned); manualMode=at>=0 ? at : modeAuto; }
        recompileAll();
    }

    // Saves a checked pack file among the packs and loads it. Returns its place in the list, -1 when that failed.
    int add(const wchar_t* path,const char* text,size_t bytes,wchar_t (&saved)[64],bool replace=true) {
        packFile(path,saved);
        if (!has(saved) && count>=maxPacks) return -1;
        wchar_t full[MAX_PATH]{};
        if (!dir[0] || wcslen(dir)+1+wcslen(saved)>=MAX_PATH) return -1;
        swprintf(full,MAX_PATH,L"%ls\\%ls",dir,saved);
        if (!stageFile(full,text,bytes,replace)) return -1;
        reload();
        for (unsigned i=0;i<count;++i) if (!_wcsicmp(entries[i].file,saved)) return static_cast<int>(i);
        return -1;
    }
    // "C:\\x\\My pack.txt" -> "My pack.qtpack"
    static void packFile(const wchar_t* path,wchar_t (&out)[64]) {
        const wchar_t* name=wcsrchr(path,L'\\');
        wcsncpy(out,name ? name+1 : path,55);
        out[55]=0;
        if (wchar_t* dot=wcsrchr(out,L'.')) *dot=0;
        wcscat(out,L".qtpack");
    }
    bool has(const wchar_t* file) const {
        for (unsigned i=0;i<count;++i) if (!_wcsicmp(entries[i].file,file)) return true;
        return false;
    }

    bool fits(int i,const char* lang) const { return i>=0 && static_cast<unsigned>(i)<count && speaks(entries[i].pack.language,lang); }
    bool fits(int i) const { return fits(i,language); }
    // What the temporary override does in a language: one made for another language rests there.
    int modeIn(const char* lang) const { return manualMode<0 || fits(manualMode,lang) ? manualMode : modeAuto; }

    struct Choice { int pack; const CompiledOverlay* overlay; };
    // The pack for a foreground process name and the current language (O(1) memory lookup, 0 I/O).
    Choice choose(const wchar_t* exe) const {
        if (manualMode==modeBaseOnly) return {-1,nullptr};
        int want=modeIn(language);
        if (want<0) if (const int b=findBinding(exe);b>=0) {
            if (!bindings[b].packId[0]) return {-1,nullptr}; // explicitly pinned to the base language only
            want=bindings[b].packIndex;
        }
        if (fits(want)) return {want,&entries[want].compiled};
        return {defaultIndex,defaultIndex>=0 ? &defaultCompiled : nullptr};
    }
    const CompiledOverlay* resolveForApp(const wchar_t* exe) const { return choose(exe).overlay; }

    // Friendly name of the pack currently active for `exe` (e.g. "Casual Chat" or "No pack").
    void activePackName(const wchar_t* exe,wchar_t (&out)[80],bool* isOverride=nullptr) const {
        const int pack=choose(exe).pack;
        const bool pinned=manualMode==modeBaseOnly || (manualMode>=0 && pack==manualMode);
        if (isOverride) *isOverride=pinned;
        if (pack>=0) { wcsncpy(out,entries[pack].displayName,79); out[79]=0; return; }
        wcscpy(out,L"No pack");
    }

    // "Casual Chat", or "Casual Chat \x00b7 English only" where it could be chosen in vain.
    void packLabel(int i,bool tag,wchar_t (&out)[140]) const {
        const auto& e=entries[i];
        wchar_t name[64]{};
        if (tag && e.pack.language[0] && strcmp(e.pack.language,"*")) languageName(e.pack.language,name);
        swprintf(out,140,L"%ls%ls%ls%ls",e.displayName,name[0] ? L" \x00b7 " : L"",name,name[0] ? L" only" : L"");
    }

    // Plain-English one-line summary for a pack row (hides zero counts).
    void formatPackRow(const Entry& e,wchar_t (&out)[180],const char* lang=nullptr) const {
        wchar_t parts[120]{};
        const auto addPart=[&](unsigned n,const wchar_t* singular,const wchar_t* plural) {
            if (!n) return;
            if (parts[0]) wcsncat(parts,L" \x00b7 ",115-wcslen(parts));
            wchar_t tmp[48]{};
            swprintf(tmp,48,L"%u %ls",n,n==1 ? singular : plural);
            wcsncat(parts,tmp,115-wcslen(parts));
        };
        addPart(e.audit.protectCount,L"kept word",L"kept words");
        addPart(e.audit.wordCount,L"added word",L"added words");
        const unsigned singleRep=e.audit.replaceCount>=e.audit.phraseCount ? e.audit.replaceCount-e.audit.phraseCount : 0;
        addPart(singleRep,L"correction",L"corrections");
        addPart(e.audit.phraseCount,L"phrase",L"phrases");
        if (!parts[0]) wcscpy(parts,L"settings only");
        if (!speaks(e.pack.language,lang ? lang : language)) { // say why it does nothing there
            wchar_t name[64]{};
            languageName(e.pack.language,name);
            wcsncat(parts,L" \x00b7 only in ",115-wcslen(parts));
            wcsncat(parts,name,115-wcslen(parts));
        }
        const bool warn=e.audit.realWordRewrites || e.audit.urlOrPathRewrites;
        swprintf(out,180,L"%ls%ls  \x2014  %ls",warn ? L"[!] " : L"",e.displayName,parts);
    }

    // What a pack does, one row for each point: the label, a tab and the text. Shown by drawPackDetails.
    static void formatPackDetails(const Entry& e,wchar_t (&out)[1024]) {
        out[0]=0;
        const auto append=[&](const wchar_t* s) {
            const size_t cur=wcslen(out);
            if (cur<1015) wcsncat(out,s,1015-cur);
        };
        const auto& f=e.pack.flags;
        const bool any=f.slang>=0 || f.confusables>=0 || f.phonetic>=0 || f.capitals>=0 || f.delayed>=0;
        wchar_t name[64]=L"All languages";
        if (e.pack.language[0] && strcmp(e.pack.language,"*")) languageName(e.pack.language,name);
        append(L"Mode\t"); append(name); append(L"  \x00b7  ");
        append(f.care==0 ? L"Strict" : f.care==1 ? L"Balanced" : f.care==2 ? L"Eager" : any ? L"Your correction level" : L"Same as in General");
        append(L"\n");
        const struct { int8_t value; const wchar_t* name; } options[]={{f.slang,L"chat slang"},{f.confusables,L"real-word slips"},
            {f.phonetic,L"spelling by sound"},{f.capitals,L"capitals"},{f.delayed,L"fixes after the next word"}};
        for (int on=1;on>=0;--on) {
            bool first=true;
            for (const auto& o : options) if (o.value==on) {
                append(first ? on ? L"Enables\t" : L"Disables\t" : L", ");
                const size_t at=wcslen(out);
                append(o.name);
                if (first) out[at]=towupper(out[at]);
                first=false;
            }
            if (!first) append(L"\n");
        }
        if (e.audit.realWordRewrites || e.audit.urlOrPathRewrites) {
            wchar_t line[128]{};
            swprintf(line,128,L"Warning\tReplaces real words (%u) or web addresses and paths (%u)\n",e.audit.realWordRewrites,e.audit.urlOrPathRewrites);
            append(line);
        }
        // About one line of examples. The list above has the counts, the file has the rest.
        const auto examples=[&](const wchar_t* label,unsigned count,auto&& add) {
            if (!count) return;
            append(label);
            const size_t start=wcslen(out);
            unsigned i=0;
            for (;i<count && wcslen(out)-start<60;++i) { if (i) append(L", "); add(i); }
            append(i<count ? L", \x2026\n" : L"\n");
        };
        const auto utf8=[&](const char* s) {
            wchar_t w[56]{};
            MultiByteToWideChar(CP_UTF8,0,s,-1,w,55);
            append(w);
        };
        examples(L"Corrections\t",e.pack.replaceCount,[&](unsigned i) {
            utf8(e.pack.replaces[i].from);
            append(L" \x2192 ");
            append(reinterpret_cast<const wchar_t*>(e.pack.replaces[i].to));
        });
        examples(L"Vocabulary\t",e.pack.wordCount,[&](unsigned i) { utf8(e.pack.words[i].word); });
        examples(L"Protected\t",e.pack.protectCount,[&](unsigned i) { utf8(e.pack.protects[i]); });
    }

    // Returns the active pack index bound to `exe` (-2 = inherit default, -1 = Base only, >=0 = pack index).
    int appPackChoice(const wchar_t* exe) const {
        const int b=findBinding(exe);
        if (b<0) return modeAuto;
        if (!bindings[b].packId[0]) return modeBaseOnly;
        return bindings[b].packIndex>=0 ? bindings[b].packIndex : modeAuto;
    }

    // For the language being typed, unless another is named.
    bool setDefaultPack(int packIdx,const char* lang=nullptr) {
        char code[8]{};
        strncpy(code,lang ? lang : language,7);
        const bool english=!_stricmp(code,"en");
        const char* id=packIdx>=0 && static_cast<unsigned>(packIdx)<count ? entries[packIdx].id : "";
        // Before there was one for each language, a Spanish pack could be stored as the only default. It stays the Spanish one.
        if (english) if (const Default* old=ownDefault("en")) {
            const int at=findById(old->id);
            if (at>=0 && !fits(at,"en") && !ownDefault(entries[at].pack.language)) storeDefault(entries[at].pack.language,entries[at].id);
        }
        const bool ok=storeDefault(code,id);
        recompileAll();
        return ok;
    }
    bool storeDefault(const char* lang,const char* id) {
        keepDefault(lang,id);
        if (!saves) return true;
        wchar_t name[24]=L"DefaultPack",wide[48]{};
        const bool english=!_stricmp(lang,"en");
        if (!english) { wcscat(name,L"-"); MultiByteToWideChar(CP_UTF8,0,lang,-1,name+12,8); }
        MultiByteToWideChar(CP_UTF8,0,id,-1,wide,48);
        if (english && !id[0]) {
            const LSTATUS st=RegDeleteKeyValueW(HKEY_CURRENT_USER,setup::appKey,name);
            return st==ERROR_SUCCESS || st==ERROR_FILE_NOT_FOUND;
        }
        return setup::text(setup::appKey,name,wide); // empty for "none", so it does not follow the English one
    }
    bool saves=true; // off in tests, which must not touch the user's own choices

    // choice: modeAuto = remove per-app override (inherit default), modeBaseOnly = base language only, >=0 = pack index.
    bool setAppPack(const wchar_t* exe,int choice) {
        if (!exe || !exe[0]) return false;
        HKEY key{};
        if (RegCreateKeyExW(HKEY_CURRENT_USER,appPacksKey,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS) return false;
        bool ok=false;
        if (choice==modeAuto) {
            const LSTATUS st=RegDeleteValueW(key,exe);
            ok=(st==ERROR_SUCCESS || st==ERROR_FILE_NOT_FOUND);
        } else {
            const char* id=(choice>=0 && static_cast<unsigned>(choice)<count) ? entries[choice].id : "";
            wchar_t wide[48]{};
            MultiByteToWideChar(CP_UTF8,0,id,-1,wide,48);
            ok=RegSetValueExW(key,exe,0,REG_SZ,reinterpret_cast<const BYTE*>(wide),
                static_cast<DWORD>((wcslen(wide)+1)*sizeof(wchar_t)))==ERROR_SUCCESS;
        }
        RegCloseKey(key);
        loadSettings();
        recompileAll();
        return ok;
    }

    bool hasWarningsOrErrors() const {
        if (failedCount) return true;
        for (unsigned i=0;i<count;++i)
            if (entries[i].audit.realWordRewrites || entries[i].audit.urlOrPathRewrites) return true;
        return false;
    }

    void formatAuditReport(wchar_t (&out)[1600]) const {
        out[0]=0;
        wchar_t line[256]{};
        swprintf(line,256,L"Loaded %u overlay pack%ls from:\n%ls\n",count,count==1 ? L"" : L"s",dir);
        wcsncat(out,line,1590-wcslen(out));
        for (unsigned i=0;i<count;++i) {
            const auto& e=entries[i];
            wchar_t row[180]{};
            formatPackRow(e,row);
            swprintf(line,256,L"\n\x2022 %ls",row);
            wcsncat(out,line,1590-wcslen(out));
            if (e.audit.realWordRewrites || e.audit.urlOrPathRewrites) {
                wcsncat(out,L"\n   Warning:",1590-wcslen(out));
                if (e.audit.realWordRewrites) {
                    wchar_t sample[128]{};
                    for (unsigned s=0;s<e.audit.sampleRealCount;++s) {
                        if (s) wcsncat(sample,L", ",120-wcslen(sample));
                        wchar_t w[36]{};
                        MultiByteToWideChar(CP_UTF8,0,e.audit.sampleRealWords[s],-1,w,36);
                        wcsncat(sample,w,120-wcslen(sample));
                    }
                    swprintf(line,256,L" rewrites %u real word%ls (%ls)",e.audit.realWordRewrites,
                        e.audit.realWordRewrites==1 ? L"" : L"s",sample);
                    wcsncat(out,line,1590-wcslen(out));
                }
                if (e.audit.urlOrPathRewrites) {
                    swprintf(line,256,L"%ls expands %u URL/path%ls",e.audit.realWordRewrites ? L";" : L"",
                        e.audit.urlOrPathRewrites,e.audit.urlOrPathRewrites==1 ? L"" : L"s");
                    wcsncat(out,line,1590-wcslen(out));
                }
            }
        }
        if (failedCount) {
            swprintf(line,256,L"\n\nRejected %u invalid pack%ls:\n%ls",failedCount,failedCount==1 ? L"" : L"s",failedSummary);
            wcsncat(out,line,1590-wcslen(out));
        }
    }

private:
    void writeFile(const wchar_t* name,const void* data,DWORD size) const { // never over an existing one
        wchar_t path[MAX_PATH]{};
        swprintf(path,MAX_PATH,L"%ls\\%ls",dir,name);
        const HANDLE f=CreateFileW(path,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if (f==INVALID_HANDLE_VALUE) return;
        DWORD wrote{};
        WriteFile(f,data,size,&wrote,nullptr);
        CloseHandle(f);
    }

    void loadOne(const wchar_t* fileName) {
        wchar_t path[MAX_PATH]{};
        swprintf(path,MAX_PATH,L"%ls\\%ls",dir,fileName);
        const HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if (f==INVALID_HANDLE_VALUE) return;
        LARGE_INTEGER sz{};
        if (!GetFileSizeEx(f,&sz) || sz.QuadPart<=0 || static_cast<size_t>(sz.QuadPart)>OverlayPack::maxFileBytes) {
            CloseHandle(f);
            recordFailure(fileName,0,"File empty or exceeds 256 KB limit.");
            return;
        }
        const size_t bytes=static_cast<size_t>(sz.QuadPart);
        char* buf=static_cast<char*>(malloc(bytes+1));
        if (!buf) { CloseHandle(f); return; }
        DWORD got{};
        const bool ok=ReadFile(f,buf,static_cast<DWORD>(bytes),&got,nullptr) && got==bytes;
        CloseHandle(f);
        if (!ok) { free(buf); return; }
        buf[bytes]=0;

        auto& e=entries[count];
        e.pack.clear();
        e.audit=OverlayAudit{};
        if (!parseOverlay(buf,bytes,e.pack,e.audit)) {
            free(buf);
            recordFailure(fileName,e.audit.errorLine,e.audit.error);
            return;
        }
        free(buf);

        wcsncpy(e.file,fileName,63);
        if (e.pack.id[0]) strncpy(e.id,e.pack.id,sizeof e.id-1);
        else {
            // Fall back to filename stem as id.
            WideCharToMultiByte(CP_UTF8,0,fileName,-1,e.id,sizeof e.id,nullptr,nullptr);
            if (char* dot=strrchr(e.id,'.')) *dot=0;
        }
        if (e.pack.name[0]) MultiByteToWideChar(CP_UTF8,0,e.pack.name,-1,e.displayName,63);
        else {
            wcsncpy(e.displayName,fileName,63);
            if (wchar_t* dot=wcsrchr(e.displayName,L'.')) *dot=0;
        }
        e.valid=true;
        ++count;
    }

    void recordFailure(const wchar_t* fileName,unsigned line,const char* msg) {
        ++failedCount;
        wchar_t wmsg[96]{},entry[160]{};
        MultiByteToWideChar(CP_UTF8,0,msg,-1,wmsg,95);
        if (line) swprintf(entry,160,L"\x2022 %ls (line %u): %ls\n",fileName,line,wmsg);
        else swprintf(entry,160,L"\x2022 %ls: %ls\n",fileName,wmsg);
        if (wcslen(failedSummary)+wcslen(entry)<500) wcscat(failedSummary,entry);
    }
};

} // namespace quiet
