# English pack v1

words.txt.gz contains the unmodified words.txt compressed locally from https://registry.npmjs.org/word-list/-/word-list-4.1.0.tgz (MIT.txt). The package credits https://github.com/atebits/Words (CC0.txt). Archive SHA-256 c0cd6e2a112392204960e9998d79347a8ae1571dab5e3fdbfa685ef5977faedb. The compiler checks the decompressed hash.

From the repo root run node tools/pack/build.js to validate the checked-in table. After reviewing changes to rules.tsv run node tools/pack/build.js --write and review the generated diff. Columns are immutable numeric ID, typo and replacement. Never recycle retired IDs. ID 1 has a title-case exception. No runtime file parsing or network access. The compiler protects dictionary entries from exact rules and requires every target to exist. The list includes uncommon game words and has no frequency information.
