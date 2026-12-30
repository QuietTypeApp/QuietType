# Word pairs from Tatoeba (CC BY 2.0 FR)

`pairs.txt.gz` holds statistics on which English words follow which. They were counted by
`tools/pack/context.js` in the English sentence export of Tatoeba, https://tatoeba.org,
written by its contributors and released under the Creative Commons Attribution 2.0 France
License: https://creativecommons.org/licenses/by/2.0/fr/

Source: https://downloads.tatoeba.org/exports/per_language/eng/eng_sentences.tsv.bz2,
export of 2026-12-19 (SHA-256 3de4dfae557e97f78f579501f465af0623981aa51bcc56254277196c7258c347).
`triples.txt.gz` holds the same kind of statistics for groups of three words, counted by `tools/pack/triples.js`.
Only groups found at least four times are in it.
No sentence is included. `tests/data/context-v1.tsv` holds single word pairs from the same
source, with typos added, and `tests/data/spaces-v1.tsv` holds groups of three words from it.

The English pack contains aggregate scores. The test datasets use held-out
source material and are separate from the app. When redistributing the pack
or derived test files, include this credit and the license link.

Tatoeba's attribution guidance for textual data is in the FAQ:
https://en.wiki.tatoeba.org/articles/show/faq
