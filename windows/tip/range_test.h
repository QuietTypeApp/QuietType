// Guest-only experiment. The harness authorizes a blank synthetic field and
// signals a boundary. It does not supply text or a replacement to this path.
inline void* operator new(size_t,void* address) noexcept { return address; }
#include <initguid.h>
#include <uiautomation.h>
namespace range_test {
template<class T> struct Ref {
    T* p{};
    ~Ref(){ if (p) p->Release(); }
    T* operator->() const { return p; }
};
struct Sample {
    BSTR text{};
    ~Sample(){ if (text) { SecureZeroMemory(text,SysStringByteLen(text)); SysFreeString(text); } }
};
IUIAutomation* client{};
// Independent DOM observation in the synthetic page title. Never drives edits.
void reportBounds(FILE* log,HWND frame,size_t start,size_t end,int stage) {
    wchar_t title[512]{};
    GetWindowTextW(frame,title,512);
    auto* bounds=wcsstr(title,L"|S");
    int a=-1,b=-1;
    if (bounds) swscanf(bounds+2,L"%d:%d",&a,&b);
    fprintf(log,"BOUNDS\twanted=%zu:%zu actual=%d:%d stage=%d\n",start,end,a,b,stage);
}
// Only fixed public lab strings in a disposable guest with clipboard sharing off.
bool stageFixture(const quiet::Decision& d, size_t suffix) {
    const wchar_t* value=d.rule==6 && suffix==1 ? L"message " :
                         d.rule==1 && suffix==2 ? L"the. " : nullptr;
    if (!value || !OpenClipboard(nullptr)) return false;
    bool ok=false;
    if (EmptyClipboard()) {
        const auto bytes=(wcslen(value)+1)*sizeof(wchar_t);
        HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE,bytes);
        if (mem) {
            if (auto* dest=GlobalLock(mem)) {
                memcpy(dest,value,bytes);
                GlobalUnlock(mem);
                ok=SetClipboardData(CF_UNICODETEXT,mem)!=nullptr;
            }
            if (!ok) GlobalFree(mem);
        }
    }
    CloseClipboard();
    return ok;
}
bool same(HWND frame,IUIAutomationElement* field) {
    Ref<IUIAutomationElement> now;
    BOOL equal{},pass=TRUE,focus{};
    return frame==GetForegroundWindow() && SUCCEEDED(client->GetFocusedElement(&now.p)) &&
        now.p && SUCCEEDED(client->CompareElements(field,now.p,&equal)) && equal &&
        SUCCEEDED(now->get_CurrentHasKeyboardFocus(&focus)) && focus &&
        SUCCEEDED(now->get_CurrentIsPassword(&pass)) && !pass;
}
// Count field-scoped notifications independently of scripted input. No text
// is requested on the callback thread. Each subscription owns a separate sink.
struct Changes final : IUIAutomationEventHandler {
    volatile LONG refs=1,events=0;
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto n=InterlockedDecrement(&refs);
        if (!n) { this->~Changes(); HeapFree(GetProcessHeap(),0,this); }
        return n;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** result) override {
        if (!result) return E_POINTER;
        *result=nullptr;
        if (id!=IID_IUnknown && id!=IID_IUIAutomationEventHandler) return E_NOINTERFACE;
        *result=static_cast<IUIAutomationEventHandler*>(this);
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE HandleAutomationEvent(IUIAutomationElement*,EVENTID event) override {
        if (event==UIA_Text_TextChangedEventId) InterlockedIncrement(&events);
        return S_OK;
    }
};
struct Subscription {
    Ref<IUIAutomationElement> field;
    Changes* sink{};
    explicit Subscription(HWND frame) {
        if (FAILED(client->GetFocusedElement(&field.p)) || !field.p || !same(frame,field.p)) return;
        void* mem=HeapAlloc(GetProcessHeap(),0,sizeof(Changes));
        if (!mem) return;
        sink=new(mem) Changes;
        if (FAILED(client->AddAutomationEventHandler(UIA_Text_TextChangedEventId,field.p,
                TreeScope_Element,nullptr,sink))) { sink->Release(); sink=nullptr; }
    }
    LONG count() const { return sink ? InterlockedCompareExchange(&sink->events,0,0) : -1; }
    ~Subscription() {
        if (sink) {
            client->RemoveAutomationEventHandler(UIA_Text_TextChangedEventId,field.p,sink);
            sink->Release();
        }
    }
};
// Shared classic Edit fallback for one short synthetic line. Selection and
// replace are separate messages, so this is not a production transaction.
const char* classic(HWND frame,IUIAutomationElement* field) {
    GUITHREADINFO info{};
    info.cbSize=sizeof info;
    if (!GetGUIThreadInfo(0,&info)) return "thread";
    HWND edit=info.hwndFocus;
    wchar_t cls[32]{};
    if (!edit || GetAncestor(edit,GA_ROOT)!=frame || !GetClassNameW(edit,cls,32) ||
        _wcsicmp(cls,L"Edit") || (GetWindowLongPtrW(edit,GWL_STYLE)&(ES_PASSWORD|ES_READONLY)) ||
        SendMessageW(edit,EM_GETPASSWORDCHAR,0,0) || !same(frame,field)) return "pattern";
    const auto n=SendMessageW(edit,WM_GETTEXTLENGTH,0,0);
    if (n<4 || n>36 || SendMessageW(edit,EM_GETSEL,0,0)!=MAKELONG(n,n)) return "edge";
    wchar_t raw[37]{};
    if (SendMessageW(edit,WM_GETTEXT,37,reinterpret_cast<LPARAM>(raw))!=n) return "read";
    char16_t word[36]{};
    for (int i=0;i<n;++i) word[i]=raw[i];
    auto m=quiet::completed(word,n,true);
    SecureZeroMemory(word,sizeof word);
    if (!m.decision.rule) return "unchanged";
    wchar_t replacement[37]{},verify[37]{};
    size_t k=0;
    for (;k<m.decision.length;++k) replacement[k]=m.decision.replacement[k];
    for (size_t i=m.end;i<size_t(n);++i) replacement[k++]=raw[i];
    if (!same(frame,field) || SendMessageW(edit,EM_GETSEL,0,0)!=MAKELONG(n,n) ||
        SendMessageW(edit,WM_GETTEXT,37,reinterpret_cast<LPARAM>(verify))!=n ||
        wcscmp(raw,verify)) return "stale";
    SendMessageW(edit,EM_SETSEL,m.start,n);
    if (SendMessageW(edit,EM_GETSEL,0,0)!=MAKELONG(m.start,n)) return "select";
    SendMessageW(edit,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(replacement));
    return "classic";
}
const char* correct(HWND frame,IUIAutomationElement* authorized,FILE* log) {
    Ref<IUIAutomationElement> field;
    if (!client || !frame || !authorized || !same(frame,authorized)) return "lost-target";
    if (FAILED(client->GetFocusedElement(&field.p)) || !field.p ||
        !same(frame,field.p) || !same(frame,authorized)) return "focus";
    Ref<IUIAutomationTextPattern> pattern;
    if (FAILED(field->GetCurrentPatternAs(UIA_TextPatternId,IID_IUIAutomationTextPattern,
        reinterpret_cast<void**>(&pattern.p))) || !pattern.p) return classic(frame,field.p);
    Ref<IUIAutomationTextRangeArray> selections;
    Ref<IUIAutomationTextRange> range;
    int count{},cmp{},moved{};
    constexpr auto start=TextPatternRangeEndpoint_Start, end=TextPatternRangeEndpoint_End;
    if (FAILED(pattern->GetSelection(&selections.p)) || !selections.p ||
        FAILED(selections->get_Length(&count)) || count!=1 ||
        FAILED(selections->GetElement(0,&range.p)) || !range.p ||
        FAILED(range->CompareEndpoints(start,range.p,end,&cmp)) || cmp) return "selection";
    Ref<IUIAutomationTextRange> doc;
    if (FAILED(pattern->get_DocumentRange(&doc.p)) || !doc.p ||
        FAILED(range->CompareEndpoints(end,doc.p,end,&cmp)) || cmp) return "right-edge";
    if (FAILED(range->MoveEndpointByUnit(start,TextUnit_Character,-36,&moved)) ||
        moved>=0 || FAILED(range->CompareEndpoints(start,doc.p,start,&cmp))) return "move";
    // Chromium can move a character endpoint outside the control. Never
    // read until the start is proven to lie within this provider's document.
    const bool clipped=cmp<0;
    if (clipped && (FAILED(range->MoveEndpointByRange(start,doc.p,start)) ||
        FAILED(range->CompareEndpoints(start,doc.p,start,&cmp)) || cmp)) return "bounds";
    Sample sample;
    if (FAILED(range->GetText(37,&sample.text)) || !sample.text) return "read";
    const size_t n=SysStringLen(sample.text);
    if (n>36 || (!clipped && n!=size_t(-moved))) return "units";
    char16_t token[36]{};
    for (size_t i=0;i<n;++i) token[i]=sample.text[i]==0xa0 ? u' ' : sample.text[i];
    const auto m=quiet::completed(token,n,cmp==0);
    SecureZeroMemory(token,sizeof token);
    if (!m.decision.rule) return "unchanged";
    if (m.start && (FAILED(range->MoveEndpointByUnit(start,TextUnit_Character,int(m.start),&moved)) ||
        moved!=int(m.start))) return "trim";
    if (!stageFixture(m.decision,n-m.end)) return "fixture";
    const DWORD version=GetClipboardSequenceNumber();
    int stage=0;
    if (!same(frame,field.p) || FAILED(range->Select())) return "select";
    // Chromium may return the previous collapsed selection until the renderer
    // publishes its next accessibility update. Never accept different endpoints.
    auto verified=[&]() {
        Ref<IUIAutomationTextRangeArray> after;
        Ref<IUIAutomationTextRange> selected;
        Sample check;
        if (FAILED(pattern->GetSelection(&after.p)) || !after.p ||
            FAILED(after->get_Length(&count)) || count!=1 ||
            FAILED(after->GetElement(0,&selected.p)) || !selected.p ||
            (stage=1,FAILED(selected->CompareEndpoints(start,range.p,start,&cmp))) || cmp ||
            (stage=2,FAILED(selected->CompareEndpoints(end,range.p,end,&cmp))) || cmp ||
            (stage=3,FAILED(selected->GetText(37,&check.text))) || !check.text ||
            SysStringLen(check.text)!=n-m.start ||
            wmemcmp(check.text,sample.text+m.start,n-m.start)) return false;
        return true;
    };
    for (int i=0;!verified();++i) {
        if (i==4 || !same(frame,field.p)) { reportBounds(log,frame,m.start,n,stage); return "recheck"; }
        Sleep(15);
    }
    if (!same(frame,field.p)) return "lost-target";
    // Selection and delivery are NOT atomic. Restricted to the disposable fixture.
    reportBounds(log,frame,m.start,n,4);
    if (!same(frame,field.p) || !version || version!=GetClipboardSequenceNumber()) return "changed";
    INPUT batch[4]{};
    const WORD keys[]={VK_CONTROL,'V','V',VK_CONTROL};
    for (unsigned i=0;i<4;++i) {
        batch[i].type=INPUT_KEYBOARD;
        batch[i].ki.wVk=keys[i];
        if (i>=2) batch[i].ki.dwFlags=KEYEVENTF_KEYUP;
    }
    return SendInput(4,batch,sizeof(INPUT))==4 ? "fixture-paste" : "partial";
}
}
