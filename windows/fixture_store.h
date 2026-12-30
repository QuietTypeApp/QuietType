#pragma once
// Single-threaded, synthetic text store. Objects live through COM shutdown.
#include <windows.h>
#include <msctf.h>
#include <wchar.h>

template<class Interface, const IID* id>
struct FixtureObject : Interface {
    ULONG refs = 1;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID requested, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (requested != IID_IUnknown && requested != *id) return E_NOINTERFACE;
        *out = static_cast<Interface*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
};

struct Store final : FixtureObject<ITextStoreACP, &IID_ITextStoreACP> {
    ITextStoreACPSink* sink{};
    DWORD lock{}, mask{};
    wchar_t text[64] = L"mesage";
    LONG length = 6;
    TS_SELECTION_ACP selection{6, 6, {TS_AE_END, FALSE}};
    int reads{}, writes{};

    HRESULT STDMETHODCALLTYPE AdviseSink(REFIID id, IUnknown* object, DWORD flags) override {
        if (id != IID_ITextStoreACPSink || sink) return E_NOINTERFACE;
        mask = flags;
        return object->QueryInterface(id, reinterpret_cast<void**>(&sink));
    }
    HRESULT STDMETHODCALLTYPE UnadviseSink(IUnknown*) override {
        if (!sink) return E_UNEXPECTED;
        auto* old = sink;
        sink = nullptr;
        old->Release();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE RequestLock(DWORD flags, HRESULT* result) override {
        if (!sink || lock) return E_UNEXPECTED;
        lock = flags;
        *result = sink->OnLockGranted(flags);
        lock = 0;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetStatus(TS_STATUS* status) override {
        *status = {0, TS_SS_NOHIDDENTEXT};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE QueryInsert(LONG a, LONG b, ULONG n, LONG* start, LONG* end) override {
        if (a < 0 || b < a || b > length || n > 63 || length - (b-a) + n > 63)
            return TS_E_INVALIDPOS;
        *start = a;
        *end = a + n;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSelection(ULONG index, ULONG count, TS_SELECTION_ACP* out, ULONG* got) override {
        if (!lock) return TS_E_NOLOCK;
        *got = count && (index == 0 || index == TS_DEFAULT_SELECTION);
        if (*got) *out = selection;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetSelection(ULONG count, const TS_SELECTION_ACP* in) override {
        if ((lock & TS_LF_READWRITE) != TS_LF_READWRITE) return TS_E_NOLOCK;
        if (count != 1 || in->acpStart < 0 || in->acpEnd > length || in->acpStart > in->acpEnd)
            return E_INVALIDARG;
        selection = *in;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetText(LONG a, LONG b, WCHAR* out, ULONG capacity, ULONG* got,
        TS_RUNINFO* runs, ULONG runCount, ULONG* runGot, LONG* next) override {
        ++reads;
        if (!lock) return TS_E_NOLOCK;
        if (b == -1) b = length;
        if (a < 0 || b < a || b > length) return TS_E_INVALIDPOS;
        ULONG n = b-a;
        if (capacity && n > capacity) n = capacity;
        if (capacity && n) wmemcpy(out, text+a, n);
        if (got) *got = capacity ? n : 0;
        if (runCount && n) runs[0] = {n, TS_RT_PLAIN};
        if (runGot) *runGot = runCount && n ? 1 : 0;
        *next = a+n;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetText(DWORD, LONG a, LONG b, const WCHAR* input,
                                       ULONG n, TS_TEXTCHANGE* change) override {
        if ((lock & TS_LF_READWRITE) != TS_LF_READWRITE) return TS_E_NOLOCK;
        LONG start{}, end{};
        if (FAILED(QueryInsert(a,b,n,&start,&end))) return TS_E_INVALIDPOS;
        ++writes;
        wmemmove(text+end, text+b, length-b+1);
        if (n) wmemcpy(text+a, input, n);
        length += end-b;
        // Explicit fixture behavior. Real hosts must prove their own caret semantics.
        if (selection.acpStart >= b) {
            selection.acpStart += end-b;
            selection.acpEnd += end-b;
        } else if (selection.acpEnd > a) {
            selection.acpStart = selection.acpEnd = end;
        }
        *change = {a,b,end};
        return S_OK;
    }
    HRESULT removeSpace() {
        if (!sink || lock || !length || text[length-1] != L' ') return E_UNEXPECTED;
        TS_TEXTCHANGE change{length-1,length,length-1};
        text[--length] = 0;
        selection.acpStart = selection.acpEnd = length;
        HRESULT hr = sink->OnTextChange(0, &change);
        if (SUCCEEDED(hr) && (mask & TS_AS_SEL_CHANGE)) hr = sink->OnSelectionChange();
        return hr;
    }
    HRESULT hostSpace() {
        if (!sink || lock || length >= 63) return E_UNEXPECTED;
        TS_TEXTCHANGE change{length,length,length+1};
        text[length++] = L' ';
        text[length] = 0;
        selection.acpStart = selection.acpEnd = length;
        if (!(mask & TS_AS_TEXT_CHANGE)) return E_UNEXPECTED;
        HRESULT hr = sink->OnTextChange(0, &change);
        if (SUCCEEDED(hr) && (mask & TS_AS_SEL_CHANGE)) hr = sink->OnSelectionChange();
        return hr;
    }
    HRESULT STDMETHODCALLTYPE GetEndACP(LONG* end) override {
        if (!lock) return TS_E_NOLOCK;
        *end = length;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetActiveView(TsViewCookie* view) override { *view = 1; return S_OK; }
    HRESULT STDMETHODCALLTYPE RetrieveRequestedAttrs(ULONG, TS_ATTRVAL*, ULONG* got) override {
        *got = 0;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE RequestSupportedAttrs(DWORD, ULONG, const TS_ATTRID*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE RequestAttrsAtPosition(LONG, ULONG, const TS_ATTRID*, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE RequestAttrsTransitioningAtPosition(LONG, ULONG, const TS_ATTRID*, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE FindNextAttrTransition(LONG, LONG, ULONG, const TS_ATTRID*, DWORD, LONG*, BOOL*, LONG*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetFormattedText(LONG,LONG,IDataObject**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetEmbedded(LONG,REFGUID,REFIID,IUnknown**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE QueryInsertEmbedded(const GUID*,const FORMATETC*,BOOL*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE InsertEmbedded(DWORD,LONG,LONG,IDataObject*,TS_TEXTCHANGE*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE InsertTextAtSelection(DWORD,const WCHAR*,ULONG,LONG*,LONG*,TS_TEXTCHANGE*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE InsertEmbeddedAtSelection(DWORD,IDataObject*,LONG*,LONG*,TS_TEXTCHANGE*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetACPFromPoint(TsViewCookie,const POINT*,DWORD,LONG*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetTextExt(TsViewCookie,LONG,LONG,RECT*,BOOL*) override { return TS_E_NOLAYOUT; }
    HRESULT STDMETHODCALLTYPE GetScreenExt(TsViewCookie,RECT*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetWnd(TsViewCookie,HWND* window) override { *window = nullptr; return S_OK; }
};
