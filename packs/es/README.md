# Spanish, unfinished

A small proof that a second language works. It is not part of the program and is not meant for daily use yet.

```
node tools/pack/wordfreq.js packs/es
node tools/pack/engine.js build/test packs/es
```

The first command makes `words.txt`, `seen.txt` and `accents.tsv` from the word counts in `source`. They are not kept in the
repository. Then add `build/test/es.qtpk` via **Add language...** in Settings, Languages (or drop it into `%LOCALAPPDATA%\QuietType\languages`).

Missing before it can be finished:

- A real dictionary. "Used often enough" stands in for "spelled correctly" now, so rare correct words can be changed.
- Word pairs, to choose by context. "mas", "esta" and "solo" are therefore never changed.
- Someone who writes Spanish every day to go through `reviewed.tsv` and try it.
