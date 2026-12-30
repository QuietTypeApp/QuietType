// Sandbox only. Query role, focus state and COM capability, never names or text.
#include <windows.h>
#include <oleacc.h>
#include <servprov.h>
#include <stdio.h>

GUID ia2{}, textId{}, editId{};
int visited{}, targets{}, focused{};
const char* app{};
DWORD pid{};
HWND frame{};

BOOL CALLBACK findWindow(HWND hwnd, LPARAM) {
    DWORD owner{};
    GetWindowThreadProcessId(hwnd,&owner);
    if (owner == pid && IsWindowVisible(hwnd) && !GetWindow(hwnd,GW_OWNER)) {
        frame = hwnd;
        return FALSE;
    }
    return TRUE;
}

HRESULT query(IUnknown* object, REFIID id) {
    IUnknown* result{};
    HRESULT hr = object->QueryInterface(id,reinterpret_cast<void**>(&result));
    if (result) result->Release();
    return hr;
}

void visit(IAccessible* object, int depth, bool inDocument = false) {
    if (depth > 24 || ++visited > 1200) return;
    VARIANT self{},role{},state{};
    self.vt = VT_I4;
    object->get_accRole(self,&role);
    object->get_accState(self,&state);
    const LONG flags = state.vt == VT_I4 ? state.lVal : 0;
    if (flags & STATE_SYSTEM_PROTECTED) {
        VariantClear(&role);
        VariantClear(&state);
        return;
    }
    if (role.vt == VT_I4 && role.lVal == ROLE_SYSTEM_DOCUMENT) inDocument = true;
    if (role.vt == VT_I4 && (role.lVal == ROLE_SYSTEM_TEXT || role.lVal == ROLE_SYSTEM_DOCUMENT ||
        (inDocument && (flags & STATE_SYSTEM_FOCUSED)) || (inDocument && role.lVal == ROLE_SYSTEM_STATICTEXT))
        && state.vt == VT_I4 && !(flags & (STATE_SYSTEM_PROTECTED|STATE_SYSTEM_INVISIBLE))) {
        ++targets;
        bool active = (flags & STATE_SYSTEM_FOCUSED) != 0;
        focused += active;
        IServiceProvider* provider{};
        IUnknown* base{};
        HRESULT hr = object->QueryInterface(IID_IServiceProvider,reinterpret_cast<void**>(&provider));
        if (provider) {
            hr = provider->QueryService(IID_IAccessible,ia2,reinterpret_cast<void**>(&base));
            provider->Release();
        }
        IUnknown* target = base ? base : object;
        printf("%s role=%ld document=%d focused=%d ia2=%08lX text=%08lX editable=%08lX\n",
            app,role.lVal,inDocument,active,(ULONG)hr,(ULONG)query(target,textId),(ULONG)query(target,editId));
        if (base) base->Release();
    }
    VariantClear(&role);
    VariantClear(&state);
    LONG count{};
    if (FAILED(object->get_accChildCount(&count))) return;
    for (LONG i=0; i<count && i<150 && visited<1200; ++i) {
        VARIANT child{};
        LONG got{};
        if (SUCCEEDED(AccessibleChildren(object,i,1,&child,&got)) && got && child.vt==VT_DISPATCH && child.pdispVal) {
            IAccessible* nested{};
            if (SUCCEEDED(child.pdispVal->QueryInterface(IID_IAccessible,reinterpret_cast<void**>(&nested)))) {
                visit(nested,depth+1,inDocument);
                nested->Release();
            }
        }
        VariantClear(&child);
    }
}

BOOL CALLBACK probeWindow(HWND hwnd, LPARAM) {
    DWORD owner{};
    GetWindowThreadProcessId(hwnd,&owner);
    if (owner != pid || !IsWindowVisible(hwnd)) return TRUE;
    IAccessible* root{};
    if (SUCCEEDED(AccessibleObjectFromWindow(hwnd,OBJID_CLIENT,IID_IAccessible,
            reinterpret_cast<void**>(&root)))) {
        visit(root,0);
        root->Release();
    }
    return !focused && visited<1200;
}

int main(int argc,char** argv) {
    wchar_t user[100]{};
    if (!GetEnvironmentVariableW(L"USERNAME",user,100) ||
        _wcsicmp(user,L"WDAGUtilityAccount") || FAILED(CoInitialize(nullptr))) return 2;
    if (argc==2 && !strcmp(argv[1],"--guest-accessibility")) {
        // Transient screen-reader hint only inside the disposable guest.
        printf("Guest accessibility=%d\n",SystemParametersInfoW(SPI_SETSCREENREADER,TRUE,nullptr,0));
        CoUninitialize();
        return 0;
    }
    if (argc!=4) return 2;
    app = argv[1];
    pid = strtoul(argv[2],nullptr,10);
    CLSIDFromString(L"{E89F726E-C4F4-4C19-BB19-B647D7FA8478}",&ia2);
    CLSIDFromString(L"{24FD2FFB-3AAD-4A08-8335-A3AD89C0FB4B}",&textId);
    CLSIDFromString(L"{A59AA09A-7011-4B65-939D-32B1FB5547E3}",&editId);
    frame = reinterpret_cast<HWND>(strtoull(argv[3],nullptr,10));
    if (!frame) EnumWindows(findWindow,0);
    if (frame) {
        probeWindow(frame,0);
        if (!focused) EnumChildWindows(frame,probeWindow,0);
    }
    printf("SUMMARY %s window=%d visited=%d targets=%d focused=%d\n",app,frame!=nullptr,visited,targets,focused);
    CoUninitialize();
    return focused ? 0 : 1;
}
