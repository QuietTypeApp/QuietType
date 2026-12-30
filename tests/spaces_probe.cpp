// Types each line and a space, and prints what stands there on Careful, Balanced and Eager.
#include "typist.h"
int main() {
    if (!mount("build/en.qtpk")) return 1;
    char line[200];
    while (fgets(line,sizeof line,stdin)) {
        line[strcspn(line,"\r\n")]=0;
        char16_t text[200]{};
        for (size_t i=0;line[i];++i) text[i]=static_cast<unsigned char>(line[i]);
        for (int care=0;care<3;++care) {
            Typist t;
            t.s.care=static_cast<quiet::Care>(care);
            t.write(text).write(u" ");
            if (care) putchar('\t');
            for (size_t i=0;i+1<t.n;++i) putchar(static_cast<char>(t.text[i]));
        }
        putchar('\n');
    }
}
