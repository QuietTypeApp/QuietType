// Reads one token per line, or the previous word, a tab and the token. Prints strict, balanced and eager answers.
// QT_OVERLAY names a .qtpack file whose added words count.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "overlay.h"
static int order(const void* a,const void* b) {
    const float x=*static_cast<const float*>(a),y=*static_cast<const float*>(b);
    return (x>y)-(x<y);
}
int main(int argc,char** argv) {
    static quiet::Habits habits;
    for (int i=1;i<argc && i<=static_cast<int>(quiet::slipKinds);++i) habits.counts[i-1]=static_cast<uint32_t>(atoi(argv[i]));
    LARGE_INTEGER hz{},a{},b{};
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&a);
    static uint64_t pack[(16u<<20)/8]; // aligned, as a mapped file is
    FILE* file=fopen("build/en.qtpk","rb");
    const size_t size=file ? fread(pack,1,sizeof pack,file) : 0;
    if (file) fclose(file);
    if (!quiet::engineMount(pack,size)) { fputs("build/en.qtpk is missing or damaged. Run: node tools/pack/engine.js build\n",stderr); return 1; }
    quiet::CompiledOverlay overlay;
    if (const char* name=getenv("QT_OVERLAY")) {
        static char text[1u<<19];
        file=fopen(name,"rb");
        const size_t length=file ? fread(text,1,sizeof text,file) : 0;
        if (file) fclose(file);
        quiet::OverlayPack added;
        quiet::OverlayAudit audit;
        const quiet::OverlayPack* stack[]={&added};
        if (!quiet::parseOverlay(text,length,added,audit) || !overlay.compile(stack,1)) { fprintf(stderr,"%s line %u: %s\n",name,audit.errorLine,audit.error); return 1; }
        quiet::engineWords(overlay.words);
    }
    QueryPerformanceCounter(&b);
    fprintf(stderr,"Start %.1f ms\n",1e3*double(b.QuadPart-a.QuadPart)/double(hz.QuadPart));
    static float spent[200000];
    unsigned n=0;
    char line[80];
    while (fgets(line,sizeof line,stdin)) {
        line[strcspn(line,"\r\n")]=0;
        const char* previous=nullptr;
        const char* text=line;
        if (char* tab=strchr(line,'\t')) { *tab=0; previous=line; text=tab+1; }
        const size_t len=strlen(text);
        char16_t token[80]{};
        for (size_t i=0;i<len;++i) token[i]=static_cast<unsigned char>(text[i]);
        for (int care=0;care<3;++care) {
            QueryPerformanceCounter(&a);
            const auto d=quiet::engine(token,len,static_cast<quiet::Care>(care),argc>1 ? &habits : nullptr,previous);
            QueryPerformanceCounter(&b);
            if (!care && n<200000) spent[n++]=float(1e6*double(b.QuadPart-a.QuadPart)/double(hz.QuadPart));
            if (care) putchar('\t');
            if (!d.rule) fputs(text,stdout);
            else for (size_t i=0;i<d.length;++i) putchar(static_cast<char>(d.replacement[i]));
        }
        putchar('\n');
    }
    qsort(spent,n,sizeof *spent,order);
    if (n) fprintf(stderr,"Decision us p50 %.0f p95 %.0f p99 %.0f max %.0f over %u\n",spent[n/2],spent[n*95/100],spent[n*99/100],spent[n-1],n);
    return 0;
}
