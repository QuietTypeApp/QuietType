// Experimental keyboard-category TSF text service. Disposable VM / Windows Sandbox only.
// Never eats keys, never replays input, never touches the clipboard. Logs counters only:
// no characters, window titles, URLs or field values leave the edit session.
#define INITGUID
#include "guids.h"
#include <msctf.h>
#include <inputscope.h>
#include <olectl.h>
#include "boundary.h"

// No C++ runtime is linked; COM objects use the process heap.
void* operator new(size_t size) { return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, size ? size : 1); }
void operator delete(void* p) noexcept { if (p) HeapFree(GetProcessHeap(), 0, p); }
void operator delete(void* p, size_t) noexcept { if (p) HeapFree(GetProcessHeap(), 0, p); }

namespace {
HINSTANCE module{};
LONG objects{}, locks{};

constexpr LONG kMaxRead = 36;
constexpr DWORD kArmMs = 500;
// Keyboard TIPs without a substitute layout may leave hosts with no character translation.
const HKL kUsLayout = reinterpret_cast<HKL>(static_cast<ULONG_PTR>(0x04090409));

struct Counters {
    LONG activations, inert, focusChanges, contexts, noFocusDoc, focusNoContext, keySpace, keyOther, endEdits;
    LONG updateNone, updateOne, updateMany, updateLen1, updateLenOther;
    LONG requested, requestFailed, ran, staleContext, noSelection, notCollapsed;
    LONG composing, scopeMissing, scopeDefault, scopeVeto, reads, readUnits;
    LONG atStart, trailingNbsp, noTrailingSpace, rightEdgeBlocked, noMatch;
    LONG rangeMismatch, writes, writeFailures, lastWriteHr;
    LONG scopes[8]; LONG scopeKinds;
};

bool gateEnabled(const wchar_t* name) {
    DWORD value{}, size = sizeof value;
    return RegGetValueW(HKEY_CURRENT_USER, kGateKey, name, RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS && value == 1;
}

class Tip;

class Session final : public ITfEditSession {
    LONG refs = 1;
    Tip* owner;
    ITfContext* context;
public:
    Session(Tip* tip, ITfContext* ctx);
    ~Session();
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out = (id == IID_IUnknown || id == IID_ITfEditSession) ? static_cast<ITfEditSession*>(this) : nullptr;
        if (!*out) return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override {
        const LONG left = InterlockedDecrement(&refs);
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE DoEditSession(TfEditCookie ec) override;
};

class Tip final : public ITfTextInputProcessor, public ITfThreadMgrEventSink,
                  public ITfKeyEventSink, public ITfTextEditSink {
    LONG refs = 1;
    ITfThreadMgr* manager{};
    TfClientId client = 0;
    DWORD managerCookie = TF_INVALID_COOKIE, editCookie = TF_INVALID_COOKIE;
    ITfContext* context{};
    ITfContext* armed{};
    DWORD armedAt{};
    bool keySink{}, pending{}, allowMissingScope{}, allowUnarmedEdit{}, inFlight{};
    Counters c{};

    void disarm() {
        if (armed) armed->Release();
        armed = nullptr;
    }
    void detachContext() {
        if (context && editCookie != TF_INVALID_COOKIE) {
            ITfSource* source{};
            if (SUCCEEDED(context->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&source)))) {
                source->UnadviseSink(editCookie);
                source->Release();
            }
        }
        editCookie = TF_INVALID_COOKIE;
        if (context) context->Release();
        context = nullptr;
    }
    void attachFocused() {
        detachContext();
        disarm();
        ++c.focusChanges;
        ITfDocumentMgr* document{};
        if (!manager || FAILED(manager->GetFocus(&document)) || !document) { ++c.noFocusDoc; log(); return; }
        if (FAILED(document->GetTop(&context)) || !context) ++c.focusNoContext;
        else {
            ITfSource* source{};
            if (SUCCEEDED(context->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&source)))) {
                if (SUCCEEDED(source->AdviseSink(IID_ITfTextEditSink, static_cast<ITfTextEditSink*>(this), &editCookie)))
                    ++c.contexts;
                source->Release();
            }
        }
        document->Release();
        log(); // processes are killed at test end, so never rely on Deactivate to flush counters
    }
    void observeKey(ITfContext* ctx, WPARAM key) {
        if (key == VK_SHIFT || key == VK_LSHIFT || key == VK_RSHIFT) return;
        const bool chord = (GetKeyState(VK_CONTROL) & 0x8000) || (GetKeyState(VK_MENU) & 0x8000) ||
            (GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000);
        disarm();
        if (key == VK_SPACE && !chord && ctx) {
            ++c.keySpace;
            armed = ctx;
            armed->AddRef();
            armedAt = GetTickCount();
        } else {
            ++c.keyOther;
        }
        log();
    }
    void noteScope(LONG scope) {
        for (LONG i = 0; i < c.scopeKinds; ++i) if (c.scopes[i] == scope) return;
        if (c.scopeKinds < 8) c.scopes[c.scopeKinds++] = scope;
    }
    // 1 allowed, 0 vetoed, -1 missing.
    int checkScope(ITfContext* ctx, TfEditCookie ec, ITfRange* caret) {
        int verdict = -1;
        ITfReadOnlyProperty* property{};
        if (SUCCEEDED(ctx->GetAppProperty(GUID_PROP_INPUTSCOPE, &property)) && property) {
            ITfRange* probe{};
            LONG moved{};
            if (SUCCEEDED(caret->Clone(&probe))) {
                probe->ShiftStart(ec, -1, &moved, nullptr); // range position only, no text
                VARIANT value; VariantInit(&value);
                if (SUCCEEDED(property->GetValue(ec, probe, &value)) && value.vt == VT_UNKNOWN && value.punkVal) {
                    ITfInputScope* scope{};
                    if (SUCCEEDED(value.punkVal->QueryInterface(IID_ITfInputScope, reinterpret_cast<void**>(&scope)))) {
                        InputScope* list{};
                        UINT count{};
                        if (SUCCEEDED(scope->GetInputScopes(&list, &count))) {
                            verdict = count ? 1 : -1;
                            for (UINT i = 0; i < count; ++i) {
                                noteScope(list[i]);
                                if (list[i] != IS_DEFAULT && list[i] != IS_TEXT) verdict = 0;
                            }
                            CoTaskMemFree(list);
                        }
                        scope->Release();
                    }
                }
                VariantClear(&value);
                probe->Release();
            }
            property->Release();
        }
        return verdict;
    }
    bool isComposing(ITfContext* ctx, TfEditCookie ec, ITfRange* caret) {
        bool composing = false;
        ITfProperty* property{};
        if (SUCCEEDED(ctx->GetProperty(kPropComposing, &property)) && property) {
            VARIANT value; VariantInit(&value);
            if (SUCCEEDED(property->GetValue(ec, caret, &value)) && value.vt == VT_I4 && value.lVal) composing = true;
            VariantClear(&value);
            property->Release();
        }
        ITfContextComposition* compositions{};
        if (SUCCEEDED(ctx->QueryInterface(IID_ITfContextComposition, reinterpret_cast<void**>(&compositions)))) {
            IEnumITfCompositionView* views{};
            if (SUCCEEDED(compositions->EnumCompositions(&views)) && views) {
                ITfCompositionView* view{};
                ULONG got{};
                if (views->Next(1, &view, &got) == S_OK && got) { composing = true; view->Release(); }
                views->Release();
            }
            compositions->Release();
        }
        return composing;
    }

public:
    Tip() { InterlockedIncrement(&objects); }
    ~Tip() { InterlockedDecrement(&objects); }

    void log() {
        wchar_t dir[MAX_PATH]{}, path[MAX_PATH]{}, exe[MAX_PATH]{};
        if (!GetTempPathW(MAX_PATH, dir)) return;
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        const wchar_t* base = exe;
        for (const wchar_t* p = exe; *p; ++p) if (*p == L'\\') base = p + 1;
        wsprintfW(path, L"%sqt-tip-%s-%lu-%lu.txt", dir, base, GetCurrentProcessId(), GetCurrentThreadId());
        char text[1024];
        int n = wsprintfA(text,
            "activations=%ld inert=%ld focusChanges=%ld contexts=%ld noFocusDoc=%ld focusNoContext=%ld keySpace=%ld keyOther=%ld endEdits=%ld\r\n"
            "updateNone=%ld updateOne=%ld updateMany=%ld updateLen1=%ld updateLenOther=%ld\r\n"
            "requested=%ld requestFailed=%ld ran=%ld staleContext=%ld noSelection=%ld notCollapsed=%ld\r\n"
            "composing=%ld scopeMissing=%ld scopeDefault=%ld scopeVeto=%ld reads=%ld readUnits=%ld atStart=%ld\r\n"
            "trailingNbsp=%ld noTrailingSpace=%ld rightEdgeBlocked=%ld noMatch=%ld rangeMismatch=%ld\r\n"
            "writes=%ld writeFailures=%ld lastWriteHr=0x%08lX scopes=",
            c.activations, c.inert, c.focusChanges, c.contexts, c.noFocusDoc, c.focusNoContext, c.keySpace, c.keyOther, c.endEdits,
            c.updateNone, c.updateOne, c.updateMany, c.updateLen1, c.updateLenOther,
            c.requested, c.requestFailed, c.ran, c.staleContext, c.noSelection, c.notCollapsed,
            c.composing, c.scopeMissing, c.scopeDefault, c.scopeVeto, c.reads, c.readUnits, c.atStart,
            c.trailingNbsp, c.noTrailingSpace, c.rightEdgeBlocked, c.noMatch, c.rangeMismatch,
            c.writes, c.writeFailures, static_cast<ULONG>(c.lastWriteHr));
        for (LONG i = 0; i < c.scopeKinds; ++i) n += wsprintfA(text + n, "%ld,", c.scopes[i]);
        n += wsprintfA(text + n, "\r\n");
        const HANDLE file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return;
        DWORD written{};
        WriteFile(file, text, static_cast<DWORD>(n), &written, nullptr);
        CloseHandle(file);
    }

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id == IID_IUnknown || id == IID_ITfTextInputProcessor)
            *out = static_cast<ITfTextInputProcessor*>(this);
        else if (id == IID_ITfThreadMgrEventSink) *out = static_cast<ITfThreadMgrEventSink*>(this);
        else if (id == IID_ITfKeyEventSink) *out = static_cast<ITfKeyEventSink*>(this);
        else if (id == IID_ITfTextEditSink) *out = static_cast<ITfTextEditSink*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override {
        const LONG left = InterlockedDecrement(&refs);
        if (!left) delete this;
        return left;
    }

    // ITfTextInputProcessor
    HRESULT STDMETHODCALLTYPE Activate(ITfThreadMgr* tm, TfClientId id) override {
        ++c.activations;
        if (!gateEnabled(L"Enabled")) { ++c.inert; log(); return S_OK; }
        allowMissingScope = gateEnabled(L"AllowMissingScope");
        allowUnarmedEdit = gateEnabled(L"AllowUnarmedEdit");
        manager = tm;
        manager->AddRef();
        client = id;
        ITfSource* source{};
        if (SUCCEEDED(manager->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&source)))) {
            source->AdviseSink(IID_ITfThreadMgrEventSink, static_cast<ITfThreadMgrEventSink*>(this), &managerCookie);
            source->Release();
        }
        ITfKeystrokeMgr* keys{};
        if (SUCCEEDED(manager->QueryInterface(IID_ITfKeystrokeMgr, reinterpret_cast<void**>(&keys)))) {
            keySink = SUCCEEDED(keys->AdviseKeyEventSink(client, static_cast<ITfKeyEventSink*>(this), TRUE));
            keys->Release();
        }
        attachFocused();
        log();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Deactivate() override {
        disarm();
        detachContext();
        if (manager) {
            if (keySink) {
                ITfKeystrokeMgr* keys{};
                if (SUCCEEDED(manager->QueryInterface(IID_ITfKeystrokeMgr, reinterpret_cast<void**>(&keys)))) {
                    keys->UnadviseKeyEventSink(client);
                    keys->Release();
                }
            }
            if (managerCookie != TF_INVALID_COOKIE) {
                ITfSource* source{};
                if (SUCCEEDED(manager->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&source)))) {
                    source->UnadviseSink(managerCookie);
                    source->Release();
                }
            }
            manager->Release();
        }
        manager = nullptr;
        keySink = false;
        managerCookie = TF_INVALID_COOKIE;
        log();
        return S_OK;
    }

    // ITfThreadMgrEventSink
    HRESULT STDMETHODCALLTYPE OnInitDocumentMgr(ITfDocumentMgr*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnUninitDocumentMgr(ITfDocumentMgr*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnSetFocus(ITfDocumentMgr*, ITfDocumentMgr*) override { attachFocused(); return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPushContext(ITfContext*) override { attachFocused(); return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPopContext(ITfContext*) override { attachFocused(); return S_OK; }

    // ITfKeyEventSink: observe only, never eat.
    HRESULT STDMETHODCALLTYPE OnSetFocus(BOOL) override { disarm(); return S_OK; }
    HRESULT STDMETHODCALLTYPE OnTestKeyDown(ITfContext* ctx, WPARAM key, LPARAM, BOOL* eaten) override {
        if (eaten) *eaten = FALSE;
        observeKey(ctx, key);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnKeyDown(ITfContext*, WPARAM, LPARAM, BOOL* eaten) override { if (eaten) *eaten = FALSE; return S_OK; }
    HRESULT STDMETHODCALLTYPE OnTestKeyUp(ITfContext*, WPARAM, LPARAM, BOOL* eaten) override { if (eaten) *eaten = FALSE; return S_OK; }
    HRESULT STDMETHODCALLTYPE OnKeyUp(ITfContext*, WPARAM, LPARAM, BOOL* eaten) override { if (eaten) *eaten = FALSE; return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPreservedKey(ITfContext*, REFGUID, BOOL* eaten) override { if (eaten) *eaten = FALSE; return S_OK; }

    // ITfTextEditSink: metadata only (range extents, no text).
    HRESULT STDMETHODCALLTYPE OnEndEdit(ITfContext* ctx, TfEditCookie, ITfEditRecord* record) override {
        ++c.endEdits;
        log();
        if (inFlight || !record) return S_OK;
#ifdef QT_INCLUDE_DELIMITER
        // Negative evidence only. A delayed or menu paste can have no modifier.
        // Query only the current UI thread's modifier state at this callback.
        if ((GetKeyState(VK_CONTROL) | GetKeyState(VK_SHIFT) | GetKeyState(VK_MENU)) & 0x8000) {
            disarm();
            return S_OK;
        }
#endif
#ifdef QT_SPACE_STATE
        // Guest experiment only. Key state is not proof of edit provenance.
        if (!(GetKeyState(VK_SPACE) & 0x8000)) { disarm(); return S_OK; }
#endif
        const bool isArmed = armed && ctx == armed && (GetTickCount() - armedAt <= kArmMs);
        if (!isArmed && !allowUnarmedEdit) return S_OK;
        IEnumTfRanges* ranges{};
        if (FAILED(record->GetTextAndPropertyUpdates(TF_GTP_INCL_TEXT, nullptr, 0, &ranges)) || !ranges) return S_OK;
        LONG count{}, length1{};
        ITfRange* range{};
        ULONG got{};
        while (ranges->Next(1, &range, &got) == S_OK && got) {
            ++count;
            ITfRangeACP* acp{};
            LONG start{}, len{};
            if (SUCCEEDED(range->QueryInterface(IID_ITfRangeACP, reinterpret_cast<void**>(&acp)))) {
                if (SUCCEEDED(acp->GetExtent(&start, &len))) { if (len == 1) ++length1; }
                acp->Release();
            }
            range->Release();
        }
        ranges->Release();
        if (!count) { ++c.updateNone; return S_OK; } // keep armed until the text update arrives
        if (count == 1) ++c.updateOne; else ++c.updateMany;
        if (length1 == count) ++c.updateLen1; else ++c.updateLenOther;
        disarm();
        // In measurement-only unarmed mode, only inspect single-character updates.
        if (!isArmed && !(count == 1 && length1 == 1)) { log(); return S_OK; }
#ifdef QT_HYBRID
        // One auto-reset event scoped to this guest foreground process.
        DWORD pid{};
        GetWindowThreadProcessId(GetForegroundWindow(),&pid);
        if (pid!=GetCurrentProcessId()) return S_OK;
        WCHAR name[80]{};
        wsprintfW(name,L"Local\\QTFixtureSpace%lu",pid);
        HANDLE signal=OpenEventW(SYNCHRONIZE,FALSE,name);
        if (!signal) return S_OK;
        const bool permitted=WaitForSingleObject(signal,0)==WAIT_OBJECT_0;
        CloseHandle(signal);
        if (!permitted) return S_OK;
#endif
        if (pending) return S_OK;
        auto* session = new Session(this, ctx);
        HRESULT result = E_FAIL;
        const HRESULT hr = ctx->RequestEditSession(client, session, TF_ES_ASYNC | TF_ES_READWRITE, &result);
        session->Release();
        if (SUCCEEDED(hr) && SUCCEEDED(result)) { pending = true; ++c.requested; } else ++c.requestFailed;
        log();
        return S_OK;
    }

    void run(ITfContext* ctx, TfEditCookie ec) {
        pending = false;
        ++c.ran;
        if (ctx != context) { ++c.staleContext; log(); return; }
        TF_SELECTION selection{};
        ULONG fetched{};
        if (FAILED(ctx->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &fetched)) || fetched != 1 || !selection.range) {
            ++c.noSelection; log(); return;
        }
        ITfRange* caret = selection.range;
        BOOL empty{};
        ITfRange* read{};
        ITfRange* right{};
        ITfRange* word{};
        WCHAR text[kMaxRead]{};
        ULONG n{};
        if (FAILED(caret->IsEmpty(ec, &empty)) || !empty) { ++c.notCollapsed; goto done; }
        if (isComposing(ctx, ec, caret)) { ++c.composing; goto done; }
        switch (checkScope(ctx, ec, caret)) {
            case 0: ++c.scopeVeto; goto done;
            case -1: ++c.scopeMissing; if (!allowMissingScope) goto done; break;
            default: ++c.scopeDefault; break;
        }
        {
            LONG shifted{};
            if (FAILED(caret->Clone(&read)) || FAILED(read->ShiftStart(ec, -kMaxRead, &shifted, nullptr))) goto done;
            if (FAILED(read->GetText(ec, 0, text, kMaxRead, &n))) goto done;
            ++c.reads;
            c.readUnits += static_cast<LONG>(n);
            const bool atStart = shifted > -kMaxRead;
            if (atStart) ++c.atStart;
            if (!n || static_cast<LONG>(n) != -shifted) { ++c.rangeMismatch; goto done; }
            if (text[n-1] != L' ') { if (text[n-1] == 0x00a0) ++c.trailingNbsp; else ++c.noTrailingSpace; goto done; }
            // Right edge: caret must be at end of text or before whitespace.
            LONG moved{};
            if (FAILED(caret->Clone(&right)) || FAILED(right->ShiftEnd(ec, 1, &moved, nullptr)) ||
                (moved != 0 && moved != 1)) { ++c.rightEdgeBlocked; goto done; }
            if (moved == 1) {
                WCHAR edge[1]{};
                ULONG got{};
                ++c.reads;
                if (FAILED(right->GetText(ec, 0, edge, 1, &got)) || got != 1 ||
                    (edge[0] != L' ' && edge[0] != L'\r' && edge[0] != L'\n' && edge[0] != L'\t')) {
                    ++c.rightEdgeBlocked; goto done;
                }
            }
            const auto match = quiet::completed(reinterpret_cast<const char16_t*>(text), n, atStart);
            if (!match.decision.rule) { ++c.noMatch; goto done; }
            LONG a{}, b{};
            const LONG backStart = -static_cast<LONG>(n - match.start);
#ifdef QT_INCLUDE_DELIMITER
            const LONG backEnd = 0;
#else
            const LONG backEnd = -static_cast<LONG>(n - match.end);
#endif
            if (FAILED(caret->Clone(&word)) || FAILED(word->ShiftStart(ec, backStart, &a, nullptr)) ||
                FAILED(word->ShiftEnd(ec, backEnd, &b, nullptr)) || a != backStart || b != backEnd) {
                ++c.rangeMismatch; goto done;
            }
            WCHAR output[36]{};
            for (size_t i = 0; i < match.decision.length; ++i) output[i] = static_cast<WCHAR>(match.decision.replacement[i]);
            size_t length = match.decision.length;
#ifdef QT_INCLUDE_DELIMITER
            // Include punctuation and delimiter in the same host transaction.
            if (length + n - match.end > 36) { ++c.rangeMismatch; goto done; }
            for (size_t i=match.end;i<n;++i) output[length++]=text[i];
#endif
            inFlight = true;
            const HRESULT hr = word->SetText(ec, TF_ST_CORRECTION, output, static_cast<LONG>(length));
            inFlight = false;
            c.lastWriteHr = hr;
            if (hr == S_OK) ++c.writes; else ++c.writeFailures;
            SecureZeroMemory(output, sizeof output);
        }
    done:
        SecureZeroMemory(text, sizeof text);
        if (word) word->Release();
        if (right) right->Release();
        if (read) read->Release();
        caret->Release();
        log();
    }
};

Session::Session(Tip* tip, ITfContext* ctx) : owner(tip), context(ctx) {
    owner->AddRef();
    context->AddRef();
}
Session::~Session() {
    context->Release();
    owner->Release();
}
HRESULT STDMETHODCALLTYPE Session::DoEditSession(TfEditCookie ec) {
    owner->run(context, ec);
    return S_OK;
}

class Factory final : public IClassFactory {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out = (id == IID_IUnknown || id == IID_IClassFactory) ? static_cast<IClassFactory*>(this) : nullptr;
        return *out ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        auto* tip = new Tip();
        const HRESULT hr = tip->QueryInterface(id, out);
        tip->Release();
        return hr;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL lock) override {
        if (lock) InterlockedIncrement(&locks); else InterlockedDecrement(&locks);
        return S_OK;
    }
};
Factory factory;

void clsidKey(wchar_t* out) {
    wchar_t guid[40]{};
    StringFromGUID2(kTipClsid, guid, 40);
    wsprintfW(out, L"Software\\Classes\\CLSID\\%s", guid);
}

HRESULT registerTsf(bool add) {
    ITfInputProcessorProfileMgr* profiles{};
    ITfCategoryMgr* categories{};
    HRESULT hr = CoCreateInstance(kClsidProfiles, nullptr, CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profiles));
    if (SUCCEEDED(hr)) {
        if (add) {
            static const wchar_t name[] = L"QuietType Experiment";
            wchar_t path[MAX_PATH]{};
            const DWORD len = GetModuleFileNameW(module, path, MAX_PATH);
            hr = profiles->RegisterProfile(kTipClsid, kTipLang, kTipProfile, name, ARRAYSIZE(name) - 1,
                path, len, 0, kUsLayout, 0, TRUE, 0); // sit on top of the standard US keyboard layout
        } else {
            hr = profiles->UnregisterProfile(kTipClsid, kTipLang, kTipProfile, 0);
        }
        profiles->Release();
    }
    if (SUCCEEDED(CoCreateInstance(kClsidCategoryMgr, nullptr, CLSCTX_INPROC_SERVER, IID_ITfCategoryMgr, reinterpret_cast<void**>(&categories)))) {
        const GUID* cats[] = {&kCatTipKeyboard, &kCatUiElementEnabled, &kCatImmersiveSupport};
        for (const GUID* cat : cats) {
            const HRESULT r = add ? categories->RegisterCategory(kTipClsid, *cat, kTipClsid)
                                  : categories->UnregisterCategory(kTipClsid, *cat, kTipClsid);
            if (add && FAILED(r) && SUCCEEDED(hr)) hr = r;
        }
        categories->Release();
    }
    return hr;
}
}

extern "C" BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { module = instance; DisableThreadLibraryCalls(instance); }
    return TRUE;
}

extern "C" HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID id, void** out) {
    if (!out) return E_POINTER;
    *out = nullptr;
    if (clsid != kTipClsid) return CLASS_E_CLASSNOTAVAILABLE;
    return factory.QueryInterface(id, out);
}

extern "C" HRESULT WINAPI DllCanUnloadNow() { return (objects || locks) ? S_FALSE : S_OK; }

extern "C" HRESULT WINAPI DllRegisterServer() {
    wchar_t key[128]{}, path[MAX_PATH]{};
    clsidKey(key);
    const DWORD len = GetModuleFileNameW(module, path, MAX_PATH);
    HKEY server{};
    wchar_t sub[160]{};
    wsprintfW(sub, L"%s\\InprocServer32", key);
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, sub, 0, nullptr, 0, KEY_WRITE, nullptr, &server, nullptr) != ERROR_SUCCESS)
        return SELFREG_E_CLASS;
    static const wchar_t model[] = L"Apartment";
    RegSetValueExW(server, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(path), (len + 1) * sizeof(wchar_t));
    RegSetValueExW(server, L"ThreadingModel", 0, REG_SZ, reinterpret_cast<const BYTE*>(model), sizeof model);
    RegCloseKey(server);
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const HRESULT hr = registerTsf(true);
    if (SUCCEEDED(init)) CoUninitialize();
    return SUCCEEDED(hr) ? S_OK : hr;
}

extern "C" HRESULT WINAPI DllUnregisterServer() {
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    registerTsf(false);
    if (SUCCEEDED(init)) CoUninitialize();
    wchar_t key[128]{};
    clsidKey(key);
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, key);
    return S_OK;
}
