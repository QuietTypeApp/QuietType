#define INITGUID
#include "fixture_store.h"
#include "edit.h"
#include <stdio.h>

struct Observer final : FixtureObject<ITfTextEditSink, &IID_ITfTextEditSink> {
    int events{}, textEvents{}, errors{};
    HRESULT STDMETHODCALLTYPE OnEndEdit(ITfContext*, TfEditCookie, ITfEditRecord* record) override {
        ++events;
        IEnumTfRanges* ranges{};
        if (FAILED(record->GetTextAndPropertyUpdates(TF_GTP_INCL_TEXT,nullptr,0,&ranges))) {
            ++errors;
            return S_OK;
        }
        ITfRange* first{};
        ULONG count{};
        const HRESULT hr = ranges->Next(1,&first,&count);
        if (FAILED(hr)) ++errors;
        if (count) ++textEvents;
        if (first) first->Release();
        ranges->Release();
        return S_OK;
    }
};

struct Session final : FixtureObject<ITfEditSession, &IID_ITfEditSession> {
    ITfContext* context{};
    ITfRange* range{};
    TfEditCookie cookie{};
    quiet::State metadata{1,1,1,7,true,true,true,true,true,true,true,true,true};
    quiet::Pending pending{};
    quiet::State event{};
    Store* store{};
    char16_t scratch[8]{};
    int calls{};
    bool writing{}, applied{};
    quiet::State state() const { return metadata; }

    // Only the fixed one-word synthetic document is supported here.
    quiet::Token beforeSpace() {
        TF_SELECTION selection{};
        ULONG fetched{};
        if (FAILED(context->GetSelection(cookie, TF_DEFAULT_SELECTION, 1, &selection, &fetched))
            || fetched != 1) return {};
        range = selection.range;
        BOOL collapsed{};
        LONG shifted{};
        if (FAILED(range->IsEmpty(cookie, &collapsed)) || !collapsed ||
            FAILED(range->ShiftStart(cookie, -7, &shifted, nullptr)) || shifted != -7) return {};
        WCHAR value[7]{};
        if (FAILED(range->GetText(cookie, 0, value, 7, &fetched)) || fetched != 7 ||
            value[6] != L' ') return {};
        for (int i=0; i<6; ++i) scratch[i] = value[i];
        return {scratch,6,false};
    }
    bool replaceWord(const quiet::Pending& expected, const quiet::Decision& decision) {
        LONG moved{};
        if (FAILED(range->ShiftEnd(cookie,-1,&moved,nullptr)) || moved != -1) return false;
        WCHAR output[33]{};
        if (!metadata.stillValid(expected.state) || store->length!=7 ||
            store->selection.acpStart!=7 || store->selection.acpEnd!=7 ||
            store->text[6]!=L' ') return false;
        for (int i=0; i<6; ++i) scratch[i]=store->text[i];
        if (!expected.matches({scratch,6,false})) return false;
        for (size_t i=0; i<decision.length; ++i) output[i] = decision.replacement[i];
        return range->SetText(cookie, TF_ST_CORRECTION, output, static_cast<LONG>(decision.length)) == S_OK;
    }
    HRESULT STDMETHODCALLTYPE DoEditSession(TfEditCookie granted) override {
        ++calls;
        cookie = granted;
        if (writing) applied = quiet::commit(*this,pending);
        else pending = quiet::prepare(*this,event);
        if (range) range->Release();
        range = nullptr;
        SecureZeroMemory(scratch,sizeof scratch);
        return S_OK;
    }
};

void pump() {
    MSG msg{};
    for (int i=0; i<100 && PeekMessageW(&msg,nullptr,0,0,PM_REMOVE); ++i) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

#define REQUIRE(expr) do { if (!(expr)) { printf("FAIL line %d: %s\n",__LINE__,#expr); return false; } } while (0)

bool exercise(Store& store, Observer& observer, Session& session, TfClientId client) {
    const int baseline = observer.events;
    const int initialText = observer.textEvents;
    REQUIRE(SUCCEEDED(store.hostSpace()));
    pump();
    printf("Host space: %d callbacks, %d text events\n",
        observer.events-baseline,observer.textEvents-initialText);
    REQUIRE(!observer.errors);
    session.store=&store;
    auto request = [&](DWORD flags) {
        if (!session.writing) session.event=session.state();
        HRESULT result = E_FAIL;
        HRESULT hr = session.context->RequestEditSession(client,&session,flags,&result);
        printf("Request %lX: %08lX / %08lX\n",flags,(ULONG)hr,(ULONG)result);
        return SUCCEEDED(hr) && SUCCEEDED(result);
    };
    const int reads = store.reads;
    session.metadata.typedSpace = false; // Host reports pasted delimiter.
    REQUIRE(request(TF_ES_SYNC | TF_ES_READ));
    REQUIRE(session.calls == 1 && !session.pending.rule && store.reads == reads);
    // A host-originated delete and reinsert are reported separately. Only the
    // host knows that this second insertion is approved synthetic typing.
    REQUIRE(SUCCEEDED(store.removeSpace()));
    pump();
    const int prior = observer.events;
    const int priorText = observer.textEvents;
    REQUIRE(SUCCEEDED(store.hostSpace()));
    pump();
    printf("Retyped space: %d callbacks, %d text events\n",
        observer.events-prior, observer.textEvents-priorText);
    REQUIRE(!observer.errors);
    session.metadata.typedSpace = true;
    REQUIRE(request(TF_ES_SYNC | TF_ES_READ));
    REQUIRE(session.pending.rule);
    session.writing = true;
    const int before = store.reads;
    REQUIRE(request(TF_ES_ASYNC | TF_ES_READWRITE));
    REQUIRE(session.calls == 2);
    session.metadata.enabled = false;
    for (int i=0; i<100 && session.calls == 2; ++i) {
        MsgWaitForMultipleObjects(0,nullptr,FALSE,10,QS_ALLINPUT);
        pump();
    }
    REQUIRE(session.calls == 3 && !session.applied && !store.writes && store.reads == before);
    puts("Paste and revoked grant: zero additional text reads or writes");
    session.metadata.enabled = true;
    session.writing = false;
    REQUIRE(request(TF_ES_SYNC | TF_ES_READ));
    REQUIRE(session.pending.rule);
    session.writing = true;
    const int previous = observer.events;
    const int requestedAt = session.calls;
    REQUIRE(request(TF_ES_ASYNC | TF_ES_READWRITE));
    REQUIRE(session.calls == requestedAt);
    for (int i=0; i<100 && session.calls == requestedAt; ++i) {
        MsgWaitForMultipleObjects(0,nullptr,FALSE,10,QS_ALLINPUT);
        pump();
    }
    REQUIRE(session.calls == requestedAt+1);
    pump();
    printf("TSF mutation OnEndEdit count: %d, writes: %d, caret: %ld\n",
        observer.events-previous,store.writes,store.selection.acpEnd);
    REQUIRE(session.applied && store.writes == 1 && wcscmp(store.text,L"message ") == 0);
    REQUIRE(store.selection.acpStart == 8 && store.selection.acpEnd == 8);
    return true;
}

int main() {
    constexpr GUID clsid{0x529a9e6b,0x6587,0x4f23,{0xab,0x9e,0x9c,0x7d,0x68,0x3e,0x3c,0x50}};
    Store store;
    Observer observer;
    Session session;
    ITfThreadMgr* manager{};
    ITfDocumentMgr* document{};
    ITfSource* source{};
    TfClientId client{};
    TfEditCookie cookie{};
    DWORD subscription{};
    if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return 1;
    const bool active = SUCCEEDED(CoCreateInstance(clsid,nullptr,CLSCTX_INPROC_SERVER,
        IID_ITfThreadMgr,reinterpret_cast<void**>(&manager))) && SUCCEEDED(manager->Activate(&client));
    const bool pushed = active && SUCCEEDED(manager->CreateDocumentMgr(&document)) &&
        SUCCEEDED(document->CreateContext(client,0,&store,&session.context,&cookie)) &&
        SUCCEEDED(document->Push(session.context));
    const bool advised = pushed && SUCCEEDED(session.context->QueryInterface(IID_ITfSource,
        reinterpret_cast<void**>(&source))) &&
        SUCCEEDED(source->AdviseSink(IID_ITfTextEditSink,&observer,&subscription));
    printf("Active %d, pushed %d, advised %d\n",active,pushed,advised);
    const bool ok = advised && exercise(store,observer,session,client);
    if (advised) source->UnadviseSink(subscription);
    if (source) source->Release();
    if (pushed) document->Pop(TF_POPF_ALL);
    if (session.context) session.context->Release();
    if (document) document->Release();
    if (active) manager->Deactivate();
    if (manager) manager->Release();
    CoUninitialize();
    return ok ? 0 : 1;
}
