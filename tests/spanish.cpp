// Types Spanish through the same path as the live program, with the unfinished pack of packs/es.
#include "typist.h"

int main() {
    if (!mount("build/test/es.qtpk")) { puts("build/test/es.qtpk is missing or damaged"); return 1; }
    CHECK(!strcmp(quiet::engineLang(),"es"));
    // Lost accents come back, and words that are right without one stay.
    WRITES(u"tambien manana Informacion ",u"también mañana Información ");
    WRITES(u"mas esta que solo si el tu ",u"mas esta que solo si el tu ");
    WRITES(u"niño está Árbol pingüino ",u"niño está Árbol pingüino ");
    WRITES(u"¿tambien? ¡dificil! ",u"¿también? ¡difícil! ");
    // Slips and common misspellings.
    WRITES(u"tmabien qeu porfavor grcaias ",u"también que por favor gracias ");
    WRITES(u"HOla ",u"Hola ");
    { Typist t; t.s.care=quiet::Care::eager; t.write(u"tambien ").undo(); CHECK(t.is(u"tambien ")); CHECK(t.write(u"tambien ").is(u"tambien tambien ")); }
    // English rules stay out.
    WRITES(u"i dont ",u"i dont ");
    STARTS(u"Hola. árbol y sol. y ya ",u"Hola. Árbol y sol. Y ya ");
    STARTS(u"El sr. perro, etc. y ya ",u"El sr. perro, etc. y ya ");
    printf("Spanish: %u checks, %u failures\n",checks,failures);
    return failures ? 1 : 0;
}
