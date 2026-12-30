# Create an overlay pack

Use a `.qtpack` to teach QuietType the vocabulary of one app, job or hobby. To build a dictionary for another language, see [Language packs](Languages.md). To share either kind, see [Submit and update packs](Sharing-Packs.md).

## Teach a word, protect it or replace it?

| Goal | Section | Example |
| --- | --- | --- |
| Recognize a word and correct typos **toward** it | `[words]` | `accrual = very common` |
| Leave a token alone without promoting it as a correction target | `[protect]` | `team_2` |
| Change one particular spelling or phrase | `[replace]` | `wfh -> working from home` |

### How much weight should a word have?

Start with a bare word. Give it a level only if you want to set its weight explicitly. The engine uses these weights when ranking possible corrections. They never guarantee a correction.

| Entry under `[words]` | Effect |
| --- | --- |
| `accrual` | At least common. Keeps the base dictionary's higher weight if it has one. |
| `accrual = rare` | Recognize it but give it little weight as a candidate. |
| `accrual = common` | Set the common weight even if this lowers the base weight. |
| `accrual = very common` | Give the word strong preference among similar spellings. Use sparingly. |

Here is what **Balanced** returned in the English engine with only that one entry and no surrounding words. Try one level at a time.

| Typed | Rare | Common | Very common |
| --- | --- | --- | --- |
| `accrul` | accrul | **accrual** | **accrual** |
| `accrua` | accrua | accrua | **accrual** |

A finance team might want this in a bookkeeping app. Test similar names, abbreviations and ordinary words before using it everywhere. Only apply high weights to terms you actually use. These are overlay settings. A base language uses numeric corpus counts in `words.txt`.

## A complete example

Save as `finance.qtpack` in UTF-8. Choose **Settings → Packs → Add pack…** and select the file. QuietType validates and copies it. For manual edits in **Open folder**, choose **Reload**. It also checks packs for errors and conflicts. On startup QuietType updates starter files only when their names and exact contents match a known older release. Edited files are preserved. Inspect the preview and choose the pack for a language or assign it to an app. Try the examples in the General test box. Compare with the pack off.

```ini
[pack]
id = "finance"
name = "Finance"
version = "1.0"
language = "en"

[flags]
care = balanced
slang = off

[words]
accrual = very common
ledger
escrow = rare

[protect]
team_2

[replace]
acctg -> accounting
```

## All overlay flags

Omit a flag to inherit normal behavior. Boolean values accept `on` / `off`, `true` / `false` or `1` / `0`. Language support and field safety checks still apply.

| Key in `[flags]` | Values | Purpose |
| --- | --- | --- |
| `care` | `strict`, `balanced`, `eager` | Set the correction confidence level. |
| `slang` | Boolean | Expand built-in chat abbreviations. Explicit replacements are separate. |
| `confusables` | Boolean | Use context for real-word slips. |
| `capitals` | Boolean | Apply sentence capitalization and supported standalone pronoun rules. |
| `phonetic` | Boolean | Allow corrections based on sound where the language supports them. |
| `delayed` | Boolean | Reconsider earlier text after the following word arrives. Disabling it can reduce context and spacing fixes. |

## File reference

- `[pack]` accepts `id` (47 UTF-8 bytes maximum), `name` (63), `version` (23) and `language` (15). Keep the ID unique and stable across updates. Language examples include `en`, `es` and `uz-Latn`. Omitting language or using `*` applies across languages. Specify the language for vocabulary packs.
- `[words]` allows 16,384 entries of 2–32 letters. Letters must be supported by the active language to work. No digits or punctuation.
- `[protect]` allows 4,096 entries of up to 32 characters. Letters, digits, straight apostrophes and underscores are accepted.
- `[replace]` allows 2,048 entries. Use `from -> to` with one to three trigger words of letters and straight apostrophes, at most 32 characters per word and 51 total. The output limit is 64 UTF-16 code units. Avoid conflicting triggers, self-replacements and cycles. Review warnings about real words and links.
- Limit each file to 256 KiB. The app loads up to 32 overlays. Start a separate comment line with `#` or `;`. Unknown keys and sections fail parsing. There is no `[confuse]` section, script or regular expression syntax.
- My Words takes priority over pack corrections. A successful audit cannot certify authorship or accuracy. Inspect the file before enabling it.

[Starter packs](../packs/overlays) · [Parser](../core/overlay.h) · [Vocabulary tests](../tests/pack_words.js)
