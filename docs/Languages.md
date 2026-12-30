# Making a Language

A language is one folder of text files. One command packs it into one `.qtpk` file. The program itself is not changed.

```
node tools/pack/engine.js build my-language
```

Add the result (`build/<code>.qtpk`) via **Add language...** in Settings, Languages — or place it in
`%LOCALAPPDATA%\QuietType\languages`. It is used whenever the Windows keyboard is set to that language,
or always when chosen in Settings, Languages (which also opens that folder).
`tests/language` is a tiny complete example.

All files are UTF-8, with a **tab** between columns. Lines starting with `#` are skipped. Mistakes are reported with file and line.

## Needed

**`language.txt`**

```
name = Polish
code = pl
letters = ą ć ę ł=l ń ó ś ź ż
rules =
```

- `code`: the language as Windows names it (`de`, `pl`, `uz`). Add the alphabet when a language has two: `uz-Latn`, `uz-Cyrl`.
- `letters`: small letters besides a to z, up to 96. Capitals are found automatically. `ł=l` says that people type l when
  they skip the accent, which is only needed when it cannot be seen from the letter. `ı:I` gives a capital by hand.
- `rules` takes a space-separated list. Start empty. Enable only the rules you can test.

| Rule | Effect |
| --- | --- |
| `english-words` | English typo handling, contraction spacing safeguards and long-word confidence. Exact spellings and contextual exceptions can be supplied separately in the data files. |
| `split` | Try splitting words joined by a missing space. Tuned for English. |
| `sound` | Build and use English phonetic candidates. |
| `lone-i` | Capitalize standalone i when capitalization is enabled. |
| `dropped-g` | Preserve familiar clipped endings such as `lookin`. |
| `real-words` | Enable context-based correction of valid words. Supply word pairs and test false changes carefully. |

The current format is QTPK v3. Codes use two or three lowercase letters with an optional four-letter title-case script suffix, up to seven characters total. Overlay options such as `very common` belong in [overlay packs](Packs.md).

**`words.txt`**: every correctly spelled word, and how often it was seen in a large amount of text.

```
dom	15210
żaba	2204
```

Real words are left alone (except by `real-words` and `confusables.tsv`), so a missing word is a word QuietType may "fix". Give a count for every word: short words
without one are not trusted. Words with an apostrophe, hyphen or digit are left out.

## Optional

| File | Columns | For |
|---|---|---|
| `seen.txt` | word, count | names and slang that are not in the dictionary but are written on purpose |
| `reviewed.tsv` | typo, correction | typos to always fix. The correction may have spaces and capitals |
| `accents.tsv` | typo, correction | words written without their accents, always fixed. `tools/pack/wordfreq.js` can make it, see `packs/es` |
| `slang.tsv` | short, full | chat abbreviations, which the user can turn off |
| `pairs.txt` | first, second, count | words that follow each other, to choose by context |
| `confusables.tsv` | written, meant | real words often mixed up. Needs `pairs.txt` |
| `neighbours.tsv` | written, meant, `after` or `before`, words | a fix that is certain only beside one of these words: `yo`, `you`, `after`, `will can are`. The user can turn it off with the real-word option |
| `short-forms.txt` | word | `mr`, `etc`: a full stop after these does not end a sentence |

### Advanced context data

For most languages start with `pairs.txt` and raw counts. The English build also accepts precomputed `context/pairs.txt.gz` and `context/triples.txt.gz`. These contain encoded relative weights, not raw counts. See [pair generation](../tools/pack/context.js) and [triple generation](../tools/pack/triples.js). Both scripts target English paths. Adapt them in an isolated working copy before using a different corpus. Keep evaluation sentences separate and include attribution for derived statistics.

## Before Sharing

Follow the [submission and update guide](Sharing-Packs.md). Include reproducible build instructions, rights information for each source, and tests reviewed by a speaker of the language.

- Write down where the word list comes from and its licence. Do not use lists that forbid sharing.
- Type ordinary text for a while. Changing a correct word is worse than missing a typo.

## Limits

- Languages without spaces between words (Chinese, Japanese, Thai) do not work.
- Letters made of several characters (Hindi vowel signs, Vietnamese typed with separate accents) are not tested.
- In Notepad++, words with letters outside a to z are fixed only in UTF-8 files, its default.
