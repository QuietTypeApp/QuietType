// Synthetic, single-threaded warm path. Batch averages are not individual latencies.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "boundary.h"

int compare(const void* a,const void* b) {
    const auto x = *static_cast<const LONGLONG*>(a);
    const auto y = *static_cast<const LONGLONG*>(b);
    return (x>y)-(x<y);
}

int main() {
    constexpr char16_t words[][24] = {u"teh ",u"Thsi ",u"becuase ",u"mesage. ",
        u"their ",u"@teh ",u"hello ",u"already correct "};
    constexpr size_t lengths[] = {4,5,8,8,6,5,6,16};
    constexpr int batches=1000, perBatch=1024, warm=50;
    LONGLONG times[batches]{};
    LARGE_INTEGER frequency{},a{},b{};
    if (!QueryPerformanceFrequency(&frequency)) return 1;
    unsigned hits{};
    for (int batch=-warm;batch<batches;++batch) {
        QueryPerformanceCounter(&a);
        for (int i=0;i<perBatch;++i) {
            const unsigned index = static_cast<unsigned>(i+batch)&7;
            const auto result = quiet::completed(words[index],lengths[index],true);
            hits += result.decision.rule != 0;
        }
        QueryPerformanceCounter(&b);
        if (batch>=0) times[batch]=b.QuadPart-a.QuadPart;
    }
    if (hits != (batches+warm)*perBatch/2) return 1;
    qsort(times,batches,sizeof(times[0]),compare);
    const double scale = 1e9/frequency.QuadPart/perBatch;
    printf("Warm tokenizer + exact lookup, %d batches of %d, 50%% hits\n",batches,perBatch);
    printf("Batch mean ns/token p50 %.2f p95 %.2f p99 %.2f\n",
        times[499]*scale,times[949]*scale,times[989]*scale);
    return 0;
}
