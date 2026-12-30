#pragma once
#include <windows.h>

namespace quiet::ui {

// Round shapes with smooth edges. Plain GDI cannot blend an edge, so this uses GDI+, which is part of
// Windows. It is loaded the first time a window of ours is drawn, and GDI steps in if that fails.
struct SmoothApi {
    using Startup=int(WINAPI*)(ULONG_PTR*,const void*,void*);
    using FromDc=int(WINAPI*)(HDC,void**);
    using Mode=int(WINAPI*)(void*,int);
    using Free=int(WINAPI*)(void*);
    using NewPath=int(WINAPI*)(int,void**);
    using Arc=int(WINAPI*)(void*,float,float,float,float,float,float);
    using NewFill=int(WINAPI*)(DWORD,void**);
    using NewPen=int(WINAPI*)(DWORD,float,int,void**);
    using Draw=int(WINAPI*)(void*,void*,void*);
    FromDc fromDc{}; Mode smoothing{},offset{}; Free freeGraphics{},freePath{},freeBrush{},freePen{},close{};
    NewPath newPath{}; Arc arc{}; NewFill newFill{}; NewPen newPen{}; Draw fill{},stroke{};
    bool tried{},ready{};

    template<class Fn> static void load(HMODULE m,Fn& fn,const char* name) { fn=reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(m,name))); }

    void open() {
        tried=true;
        const HMODULE m=LoadLibraryExW(L"gdiplus.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!m) return;
        bool all=true;
        const auto get=[&](auto& fn,const char* name) { load(m,fn,name); all=all && fn; };
        Startup startup{};
        get(startup,"GdiplusStartup");
        get(fromDc,"GdipCreateFromHDC"); get(smoothing,"GdipSetSmoothingMode"); get(offset,"GdipSetPixelOffsetMode");
        get(freeGraphics,"GdipDeleteGraphics"); get(newPath,"GdipCreatePath"); get(freePath,"GdipDeletePath");
        get(arc,"GdipAddPathArc"); get(close,"GdipClosePathFigure");
        get(newFill,"GdipCreateSolidFill"); get(freeBrush,"GdipDeleteBrush"); get(newPen,"GdipCreatePen1"); get(freePen,"GdipDeletePen");
        get(fill,"GdipFillPath"); get(stroke,"GdipDrawPath");
        if (!all) return;
        struct { UINT32 version=1; void* debug{}; BOOL noThread{},noCodecs{}; } input;
        ULONG_PTR token{};
        ready=startup(&token,&input,nullptr)==0; // kept until the program ends
    }
};

// Round corners of the given diameter. The same width, height and corner make a circle. border may be CLR_INVALID.
inline void smoothShape(HDC dc,int x,int y,int w,int h,int corner,COLORREF inside,COLORREF border=CLR_INVALID) {
    static constinit SmoothApi api; // our windows all live on one thread
    if (!api.tried) api.open();
    const bool line=border!=CLR_INVALID;
    if (api.ready) {
        const auto argb=[](COLORREF c) { return 0xff000000u | static_cast<DWORD>(GetRValue(c))<<16 | static_cast<DWORD>(GetGValue(c))<<8 | GetBValue(c); };
        void *g{},*path{},*brush{},*pen{};
        bool ok=!api.fromDc(dc,&g) && !api.newPath(0,&path) && !api.newFill(argb(inside),&brush) && (!line || !api.newPen(argb(border),1.f,2,&pen));
        if (ok) {
            api.smoothing(g,4); // blend edges
            api.offset(g,4);    // whole numbers are pixel edges, so straight sides stay sharp
            const float in=line ? .5f : 0.f,l=static_cast<float>(x)+in,t=static_cast<float>(y)+in,d=static_cast<float>(corner);
            const float r=static_cast<float>(x+w)-in-d,b=static_cast<float>(y+h)-in-d;
            api.arc(path,l,t,d,d,180,90); api.arc(path,r,t,d,d,270,90); api.arc(path,r,b,d,d,0,90); api.arc(path,l,b,d,d,90,90);
            api.close(path);
            ok=!api.fill(g,brush,path) && (!line || !api.stroke(g,pen,path));
        }
        if (pen) api.freePen(pen);
        if (brush) api.freeBrush(brush);
        if (path) api.freePath(path);
        if (g) api.freeGraphics(g);
        if (ok) return;
    }
    const HBRUSH br=CreateSolidBrush(inside);
    const HPEN pen=line ? CreatePen(PS_SOLID,1,border) : nullptr;
    const HGDIOBJ p0=SelectObject(dc,line ? static_cast<HGDIOBJ>(pen) : GetStockObject(NULL_PEN));
    const HGDIOBJ b0=SelectObject(dc,br);
    RoundRect(dc,x,y,x+w,y+h,corner,corner);
    SelectObject(dc,b0); SelectObject(dc,p0);
    DeleteObject(br);
    if (pen) DeleteObject(pen);
}

} // namespace quiet::ui
