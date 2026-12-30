#pragma once
// Worker thread: slow questions about the focused field. May it be edited, and does it show the word we expect?
#include "live_state.h"
#include <oleacc.h>
#include <servprov.h>

namespace {
constexpr const wchar_t* appsKey=L"Software\\QuietType\\Apps"; // one value per app the user decided about

// Full path of the program that owns a window. Fails for elevated or protected ones.
bool appPath(HWND top,wchar_t (&path)[MAX_PATH]) {
    DWORD pid{};
    if (!top || !GetWindowThreadProcessId(top,&pid)) return false;
    const HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!process) return false;
    DWORD size=MAX_PATH;
    const bool ok=QueryFullProcessImageNameW(process,0,path,&size)!=FALSE;
    CloseHandle(process);
    return ok;
}

const wchar_t* fileName(const wchar_t* path) {
    const wchar_t* name=wcsrchr(path,L'\\');
    return name ? name+1 : path;
}

// Password managers, sign-in screens and our own windows: never, whatever is stored.
bool neverApp(const wchar_t* name) {
    static const wchar_t* const list[]={L"KeePass.exe",L"KeePassXC.exe",L"1Password.exe",L"Bitwarden.exe",
        L"Dashlane.exe",L"NordPass.exe",L"ProtonPass.exe",L"Enpass.exe",L"LastPass.exe",L"RoboForm.exe",L"identities.exe",L"robotaskbaricon.exe",
        L"LogonUI.exe",L"CredentialUIBroker.exe",
        L"QuietType.exe",L"QuietTypeLive.exe"};
    for (const auto* item : list) if (!_wcsicmp(item,name)) return true;
    return false;
}

bool appOn(const wchar_t* name) {
    if (neverApp(name)) return false;
    DWORD chosen{},size=sizeof chosen;
    if (!RegGetValueW(HKEY_CURRENT_USER,appsKey,name,RRF_RT_REG_DWORD,nullptr,&chosen,&size)) return chosen!=0;
    // Off until the user turns them on: terminals, code editors, remote screens, spreadsheets that autocomplete.
    static const wchar_t* const list[]={L"cmd.exe",L"conhost.exe",L"powershell.exe",L"pwsh.exe",L"WindowsTerminal.exe",
        L"OpenConsole.exe",L"wt.exe",L"mintty.exe",L"putty.exe",L"Code.exe",L"Cursor.exe",L"devenv.exe",L"Ssms.exe",
        L"rider64.exe",L"idea64.exe",L"pycharm64.exe",L"webstorm64.exe",L"clion64.exe",L"studio64.exe",L"notepad++.exe",
        L"sublime_text.exe",L"mstsc.exe",L"vmconnect.exe",L"vmware.exe",L"VirtualBoxVM.exe",L"WindowsSandbox.exe",
        L"WindowsSandboxClient.exe",L"EXCEL.EXE",L"regedit.exe"};
    for (const auto* item : list) if (!_wcsicmp(item,name)) return false;
    return true;
}

bool blockedApp(HWND top) {
    wchar_t path[MAX_PATH]{};
    return !appPath(top,path) || !appOn(fileName(path));
}

bool editable(IUIAutomation* uia) {
    const HWND top=GetForegroundWindow();
    if (!top || top==window || blockedApp(top)) return false;
    IUIAutomationElement* e{};
    if (FAILED(uia->GetFocusedElement(&e)) || !e) return false;
    BOOL password=TRUE,enabled=FALSE;
    BSTR name{};
    // An unanswered question counts as a no.
    bool ok=SUCCEEDED(e->get_CurrentIsPassword(&password)) && !password &&
            SUCCEEDED(e->get_CurrentIsEnabled(&enabled)) && enabled;
    if (ok && SUCCEEDED(e->get_CurrentClassName(&name)) && name) {
        // Address bars complete the text inline, so a rewrite would fight them.
        ok=!wcsstr(name,L"Omnibox");
        SysFreeString(name);
    }
    e->Release();
    return ok;
}

// The first use of an app's text service can take far longer than later ones.
// Touch it early so a proof at the next Space is quick. Reads no text.
void warm(IUIAutomation* uia) {
    IUIAutomationElement* e{};
    IUIAutomationTextPattern* text{};
    IUIAutomationTextRangeArray* selection{};
    if (SUCCEEDED(uia->GetFocusedElement(&e)) && e &&
        SUCCEEDED(e->GetCurrentPatternAs(UIA_TextPatternId,IID_IUIAutomationTextPattern,reinterpret_cast<void**>(&text))) && text)
        text->GetSelection(&selection);
    if (selection) selection->Release();
    if (text) text->Release();
    if (e) e->Release();
}

bool space(wchar_t c) { return c==L' ' || c==L'\r' || c==L'\n' || c==L'\t' || c==0xa0 || c==0x2028 || c==0xfffc; }

// The parts of IAccessible2 used here, in the order the standard gives them. Windows brings the code that carries
// the calls to another program (ia2comproxy.dll). Where that is missing the question fails and nothing is changed.
constexpr GUID idAccessible2{0xe89f726e,0xc4f4,0x4c19,{0xbb,0x19,0xb6,0x47,0xd7,0xfa,0x84,0x78}};
constexpr GUID idAccessibleText{0x24fd2ffb,0x3aad,0x4a08,{0x83,0x35,0xa3,0xad,0x89,0xc0,0xfb,0x4b}};
struct Accessible2 : IAccessible {
    virtual HRESULT STDMETHODCALLTYPE nRelations(long*)=0;
    virtual HRESULT STDMETHODCALLTYPE relation(long,IUnknown**)=0;
    virtual HRESULT STDMETHODCALLTYPE relations(long,IUnknown**,long*)=0;
    virtual HRESULT STDMETHODCALLTYPE role(long*)=0;
};
struct AccessibleText : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE addSelection(long,long)=0;
    virtual HRESULT STDMETHODCALLTYPE attributes(long,long*,long*,BSTR*)=0;
    virtual HRESULT STDMETHODCALLTYPE caretOffset(long*)=0;
    virtual HRESULT STDMETHODCALLTYPE characterExtents(long,int,long*,long*,long*,long*)=0;
    virtual HRESULT STDMETHODCALLTYPE nSelections(long*)=0;
    virtual HRESULT STDMETHODCALLTYPE offsetAtPoint(long,long,int,long*)=0;
    virtual HRESULT STDMETHODCALLTYPE selection(long,long*,long*)=0;
    virtual HRESULT STDMETHODCALLTYPE text(long,long,BSTR*)=0;
    virtual HRESULT STDMETHODCALLTYPE textBeforeOffset(long,int,long*,long*,BSTR*)=0;
    virtual HRESULT STDMETHODCALLTYPE textAfterOffset(long,int,long*,long*,BSTR*)=0;
    virtual HRESULT STDMETHODCALLTYPE textAtOffset(long,int,long*,long*,BSTR*)=0;
    virtual HRESULT STDMETHODCALLTYPE removeSelection(long)=0;
    virtual HRESULT STDMETHODCALLTYPE setCaretOffset(long)=0;
    virtual HRESULT STDMETHODCALLTYPE setSelection(long,long,long)=0;
    virtual HRESULT STDMETHODCALLTYPE nCharacters(long*)=0;
};

// The object that says it has the focus. The last focus notice names it. Before the first notice the window is
// asked instead, but its answer can be out of date.
IAccessible* focusedObject(HWND focus) {
    const VARIANT self{.vt=VT_I4,.lVal=CHILDID_SELF};
    const auto focused=[&](IAccessible* o) {
        VARIANT state{};
        const bool yes=SUCCEEDED(o->get_accState(self,&state)) && state.vt==VT_I4 && (state.lVal&STATE_SYSTEM_FOCUSED);
        VariantClear(&state);
        return yes;
    };
    IAccessible* now{};
    const HWND from=focusWindow;
    if (from && GetAncestor(from,GA_ROOT)==GetForegroundWindow()) {
        VARIANT child{};
        if (SUCCEEDED(AccessibleObjectFromEvent(from,static_cast<DWORD>(focusObject),static_cast<DWORD>(focusChild),&now,&child)) && now) {
            const bool whole=child.vt==VT_I4 && child.lVal==CHILDID_SELF;
            VariantClear(&child);
            if (whole && focused(now)) return now;
            now->Release();
        }
        now=nullptr;
    }
    if (FAILED(AccessibleObjectFromWindow(focus,static_cast<DWORD>(OBJID_CLIENT),IID_IAccessible,reinterpret_cast<void**>(&now)))) return nullptr;
    // A window names a child, which may name its own.
    for (int depth=0;now && depth<8;++depth) {
        VARIANT v{};
        IDispatch* child{};
        IAccessible* next{};
        if (FAILED(now->get_accFocus(&v))) break;
        if (v.vt==VT_DISPATCH) { child=v.pdispVal; v.vt=VT_EMPTY; }
        else if (v.vt==VT_I4 && v.lVal!=CHILDID_SELF) now->get_accChild(v,&child);
        VariantClear(&v);
        if (!child) break;
        child->QueryInterface(IID_IAccessible,reinterpret_cast<void**>(&next));
        child->Release();
        if (!next) break;
        now->Release();
        now=next;
    }
    if (now && !focused(now)) { now->Release(); now=nullptr; }
    return now;
}

// The same question for an app without a text pattern. Reads the word, one character on each side and,
// only when a capital may be due, the few letters before it.
bool accessibleProof(HWND focus,const quiet::Claim& asked,bool& definitive,bool& first,bool& stop) {
    if (!focus || IsHungAppWindow(focus)) return false;
    IAccessible* object=focusedObject(focus);
    if (!object) return false;
    VARIANT self{},state{},kind{};
    self.vt=VT_I4;
    IServiceProvider* provider{};
    Accessible2* more{};
    AccessibleText* text{};
    bool ok=false;
    // An unanswered question about a password counts as a yes.
    if (SUCCEEDED(object->get_accState(self,&state)) && state.vt==VT_I4 && !(state.lVal&STATE_SYSTEM_PROTECTED) &&
        SUCCEEDED(object->QueryInterface(IID_IServiceProvider,reinterpret_cast<void**>(&provider))) && provider &&
        SUCCEEDED(provider->QueryService(IID_IAccessible,idAccessible2,reinterpret_cast<void**>(&more))) && more &&
        SUCCEEDED(more->QueryInterface(idAccessibleText,reinterpret_cast<void**>(&text))) && text) {
        long role{},caret=-1,count=-1,marked{},from{},to{};
        object->get_accRole(self,&kind);
        more->role(&role);
        // Text field, document; heading, paragraph, section, text frame. Anything else may be a piece of a line.
        const bool block=(kind.vt==VT_I4 && (kind.lVal==ROLE_SYSTEM_TEXT || kind.lVal==ROLE_SYSTEM_DOCUMENT)) ||
            role==0x414 || role==0x41e || role==0x424 || role==0x429;
        // Not knowing what is selected counts as a selection.
        if (FAILED(text->nSelections(&marked)) || marked<0 || marked>1 ||
            (marked && (FAILED(text->selection(0,&from,&to)) || from!=to))) definitive=true;
        else if (SUCCEEDED(text->caretOffset(&caret)) && SUCCEEDED(text->nCharacters(&count)) && caret>0 && caret<=count) {
            const long want=static_cast<long>(asked.length)+1+(asked.capital ? 24 : 0),start=caret>want ? caret-want : 0;
            BSTR a{},b{};
            if (SUCCEEDED(text->text(start,caret,&a)) && a && static_cast<long>(SysStringLen(a))==caret-start &&
                (caret==count || (SUCCEEDED(text->text(caret,caret+1,&b)) && b && SysStringLen(b)==1))) {
                static_assert(sizeof(wchar_t)==sizeof(char16_t));
                ok=quiet::textProof(reinterpret_cast<const char16_t*>(a),SysStringLen(a),!start,block,b ? static_cast<char16_t>(b[0]) : u'\0',
                    asked.text,asked.length,asked.capital,definitive,first,stop);
            }
            if (a) SecureZeroMemory(a,SysStringLen(a)*sizeof(wchar_t));
            if (b) SecureZeroMemory(b,SysStringLen(b)*sizeof(wchar_t));
            SysFreeString(a);
            SysFreeString(b);
        }
    }
    VariantClear(&state);
    VariantClear(&kind);
    if (text) text->Release();
    if (more) more->Release();
    if (provider) provider->Release();
    object->Release();
    return ok;
}

// True only if the caret follows exactly this word with a boundary on both sides.
// Sets definitive=true when the control answered synchronously and retrying cannot help.
bool proof(IUIAutomation* uia,const quiet::Claim& asked,bool& definitive,bool& first,bool& stop) {
    const char16_t* const claim=asked.text;
    const size_t claimLength=asked.length;
    const bool claimCapital=asked.capital;
    definitive=false;
    first=stop=false;
    HWND top=GetForegroundWindow();
    GUITHREADINFO info{};
    info.cbSize=sizeof info;
    wchar_t cls[16]{};
    if (GetGUIThreadInfo(GetWindowThreadProcessId(top,nullptr),&info) && info.hwndFocus &&
        GetClassNameW(info.hwndFocus,cls,16) && !_wcsicmp(cls,L"Edit")) {
        // Classic edit boxes: prove within the current line without reading the whole document.
        DWORD start{},end{};
        DWORD_PTR length{},line{},lineStart{},lineLen{};
        if (!SendMessageTimeoutW(info.hwndFocus,WM_GETTEXTLENGTH,0,0,SMTO_ABORTIFHUNG,40,&length) ||
            !SendMessageTimeoutW(info.hwndFocus,EM_GETSEL,reinterpret_cast<WPARAM>(&start),reinterpret_cast<LPARAM>(&end),SMTO_ABORTIFHUNG,40,nullptr))
            return false;
        if (start!=end) { definitive=true; return false; }
        if (start<claimLength) return false; // last keystroke may still be in the app's queue
        definitive=true;
        if (!SendMessageTimeoutW(info.hwndFocus,EM_LINEFROMCHAR,start,0,SMTO_ABORTIFHUNG,40,&line) ||
            !SendMessageTimeoutW(info.hwndFocus,EM_LINEINDEX,line,0,SMTO_ABORTIFHUNG,40,&lineStart) ||
            !SendMessageTimeoutW(info.hwndFocus,EM_LINELENGTH,start,0,SMTO_ABORTIFHUNG,40,&lineLen))
            return false;
        if (start<lineStart+claimLength || lineLen>512) return false;
        const size_t col=static_cast<size_t>(start-lineStart);
        if (col>lineLen) return false;
        wchar_t buf[516]{};
        buf[0]=514;
        DWORD_PTR got{};
        bool ok=false;
        if (SendMessageTimeoutW(info.hwndFocus,EM_GETLINE,line,reinterpret_cast<LPARAM>(buf),SMTO_ABORTIFHUNG,40,&got) && got>=col) {
            const bool leftOk=col==claimLength || space(buf[col-claimLength-1]);
            const bool rightOk=col==got || space(buf[col]);
            ok=leftOk && rightOk;
            for (size_t i=0;ok && i<claimLength;++i) ok=buf[col-claimLength+i]==static_cast<wchar_t>(claim[i]);
            if (!ok && col>=1 && claimLength>=2 && buf[col-1]==static_cast<wchar_t>(claim[claimLength-2]))
                definitive=false; // last character may still be arriving in the app's queue
            static_assert(sizeof(wchar_t)==sizeof(char16_t));
            stop=ok && claimCapital && quiet::Session::endsWithSentence(reinterpret_cast<const char16_t*>(buf),col-claimLength);
        }
        SecureZeroMemory(buf,sizeof buf);
        if (ok && col==claimLength) {
            // A long line that merely wrapped has no line break before it.
            DWORD_PTR prior{},priorLen{};
            first=!lineStart || (line &&
                SendMessageTimeoutW(info.hwndFocus,EM_LINEINDEX,line-1,0,SMTO_ABORTIFHUNG,40,&prior) &&
                SendMessageTimeoutW(info.hwndFocus,EM_LINELENGTH,prior,0,SMTO_ABORTIFHUNG,40,&priorLen) && prior+priorLen<lineStart);
        }
        return ok;
    }
    if (info.hwndFocus && !_wcsicmp(cls,L"Scintilla")) {
        const auto question=[&](unsigned message,size_t position,size_t& answer) {
            DWORD_PTR got{};
            if (!SendMessageTimeoutW(info.hwndFocus,message,position,0,SMTO_ABORTIFHUNG,40,&got)) return false;
            answer=static_cast<size_t>(got);
            return true;
        };
        return quiet::scintillaProof(question,claim,claimLength,claimCapital,definitive,first,stop);
    }
    IUIAutomationElement* e{};
    IUIAutomationTextPattern* pattern{};
    IUIAutomationTextRangeArray* selections{};
    IUIAutomationTextRange *caret{},*left{},*right{},*all{};
    bool ok=false;
    int count{};
    if (SUCCEEDED(uia->GetFocusedElement(&e)) && e &&
        SUCCEEDED(e->GetCurrentPatternAs(UIA_TextPatternId,IID_IUIAutomationTextPattern,reinterpret_cast<void**>(&pattern))) && pattern &&
        SUCCEEDED(pattern->GetSelection(&selections)) && selections &&
        SUCCEEDED(selections->get_Length(&count)) && count==1 &&
        SUCCEEDED(selections->GetElement(0,&caret)) && caret &&
        SUCCEEDED(pattern->get_DocumentRange(&all)) && all &&
        SUCCEEDED(caret->Clone(&left)) && left && SUCCEEDED(caret->Clone(&right)) && right) {
        int same=1,moved{},edge{};
        caret->CompareEndpoints(TextPatternRangeEndpoint_Start,caret,TextPatternRangeEndpoint_End,&same);
        const int want=static_cast<int>(claimLength)+1;
        left->MoveEndpointByUnit(TextPatternRangeEndpoint_Start,TextUnit_Character,-want,&moved);
        if (SUCCEEDED(left->CompareEndpoints(TextPatternRangeEndpoint_Start,all,TextPatternRangeEndpoint_Start,&edge)) && edge<0)
            left->MoveEndpointByRange(TextPatternRangeEndpoint_Start,all,TextPatternRangeEndpoint_Start);
        right->MoveEndpointByUnit(TextPatternRangeEndpoint_End,TextUnit_Character,1,&moved);
        edge=0;
        if (SUCCEEDED(right->CompareEndpoints(TextPatternRangeEndpoint_End,all,TextPatternRangeEndpoint_End,&edge)) && edge>0)
            right->MoveEndpointByRange(TextPatternRangeEndpoint_End,all,TextPatternRangeEndpoint_End);
        BSTR a{},b{};
        if (!same && SUCCEEDED(left->GetText(want+1,&a)) && a && SUCCEEDED(right->GetText(2,&b))) {
            const size_t n=SysStringLen(a);
            const size_t skip=n==claimLength+1 ? 1 : 0;
            ok=n==claimLength+skip && (!skip || space(a[0])) && (!b || !SysStringLen(b) || space(b[0]));
            for (size_t i=0;ok && i<claimLength;++i) ok=a[skip+i]==static_cast<wchar_t>(claim[i]);
            // The word is there but is the tail of a longer one: asking again cannot help.
            bool tail=!ok && n==claimLength+1;
            for (size_t i=0;tail && i<claimLength;++i) tail=a[1+i]==static_cast<wchar_t>(claim[i]);
            if (tail) definitive=true;
            first=ok && (!skip || a[0]==L'\r' || a[0]==L'\n' || a[0]==0x2028);
            SecureZeroMemory(a,n*sizeof(wchar_t));
            if (b) SecureZeroMemory(b,SysStringLen(b)*sizeof(wchar_t));
        }
        // Only the few letters before the word, and only when a capital may be due.
        if (ok && !first && claimCapital) {
            constexpr int look=24;
            BSTR c{};
            left->MoveEndpointByUnit(TextPatternRangeEndpoint_Start,TextUnit_Character,-look,&moved);
            edge=0;
            if (SUCCEEDED(left->CompareEndpoints(TextPatternRangeEndpoint_Start,all,TextPatternRangeEndpoint_Start,&edge)) && edge<0)
                left->MoveEndpointByRange(TextPatternRangeEndpoint_Start,all,TextPatternRangeEndpoint_Start);
            if (SUCCEEDED(left->GetText(want+look+1,&c)) && c) {
                const size_t n=SysStringLen(c);
                // The word itself must still close this text, or it is not the text before it.
                bool same2=n>claimLength;
                for (size_t i=0;same2 && i<claimLength;++i) same2=c[n-claimLength+i]==static_cast<wchar_t>(claim[i]);
                stop=same2 && quiet::Session::endsWithSentence(reinterpret_cast<const char16_t*>(c),n-claimLength);
                SecureZeroMemory(c,n*sizeof(wchar_t));
            }
            SysFreeString(c);
        }
        SysFreeString(a);
        SysFreeString(b);
    } else if (e && !pattern) ok=accessibleProof(info.hwndFocus,asked,definitive,first,stop);
    if (left) left->Release();
    if (right) right->Release();
    if (all) all->Release();
    if (caret) caret->Release();
    if (selections) selections->Release();
    if (pattern) pattern->Release();
    if (e) e->Release();
    return ok;
}

DWORD WINAPI worker(void*) {
    IUIAutomation* uia{};
    if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)) ||
        FAILED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_IUIAutomation,
            reinterpret_cast<void**>(&uia)))) return 1; // nothing is ever approved
    editable(uia); // load the accessibility libraries before the first word
    HANDLE events[]={prove,ask,wake};
    for (;;) {
        const DWORD which=WaitForMultipleObjects(3,events,FALSE,INFINITE);
        // Browsers build their accessibility view on first use. Start that at the click.
        // This approves nothing: focus may not have settled yet.
        if (which==WAIT_OBJECT_0+2) { if (!blockedApp(GetForegroundWindow())) warm(uia); continue; }
        const LONG now=field;
        const bool ok=editable(uia);
        if (field==now) {
            InterlockedExchange(ok ? &approved : &refused,now);
            SetEvent(checked);
            // A password box, or an app that is off: forget what was typed meanwhile now, not at the next key.
            if (!ok && hookThread) PostThreadMessageW(hookThread,refusedMessage,0,0);
        }
        if (which==WAIT_OBJECT_0) {
            quiet::Claim asked;
            claims.take(asked);
            // Browsers publish typed text a moment late. Ask again briefly; an exact
            // match is still required, so waiting can only turn a miss into a fix.
            const ULONGLONG end=GetTickCount64()+130;
            bool definitive=false,first=false,stop=false;
            bool yes=ok && asked.length && proof(uia,asked,definitive,first,stop);
            while (ok && !yes && !definitive && field==now && claims.current(asked.id) && GetTickCount64()<end) {
                Sleep(8);
                yes=proof(uia,asked,definitive,first,stop);
            }
            claims.answer(asked.id,{yes && field==now,yes && first,yes && stop,yes || definitive},proved);
            SecureZeroMemory(asked.text,sizeof asked.text);
        } else if (ok) warm(uia);
    }
}
}
