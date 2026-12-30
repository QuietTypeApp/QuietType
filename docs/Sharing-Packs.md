# Share and update QuietType packs

Use the GitHub issue forms to propose a pack or submit one for review. You can build and test files locally now. Donations have no bearing on review.

## Choose a submission

Use **GitHub → Issues → New issue** when submissions open. Search for duplicates first.

- **Report a correction** for a few missed or wrong edits. Group up to 20 related invented examples.
- **Propose a pack idea** for vocabulary or a language you would like to see.
- **Submit a finished pack** for review and listing. Link a source revision or pull request. For an overlay, provide the readable [overlay file](Packs.md). For a base language, provide the [language source folder](Languages.md) and a reproducible build. A compiled file alone cannot be reviewed.

### What to include

1. Give the language code, script, dialect, keyboard layout, stable pack ID or language code, version, compatible app version and changes since the previous release.
2. Include a license for your work and a source inventory. For **each** dictionary, frequency list, typo list, word-pair source and test set, give author, URL, snapshot, license link, changes, required attribution and permissions for commercial use, modification and redistribution. Say which data you created yourself. Public access alone does not establish permission. Flag uncertain terms and omit restricted material.
3. Supply small, shareable UTF-8 test files with tab-separated columns for typed text and expected text. Include both mistakes and unchanged controls. Describe the settings and boundary key. Use fictional text. Cover names, short words, common word pairs, accents, capitalization, nearby languages, and deliberate abbreviations. Explain strong frequency overrides. Keep evaluation examples separate from source rules where possible.
4. Explain how a reviewer can reproduce the results. Link any larger independent evaluation set with its license. Describe review by fluent speakers and any untested dialects. A lack of independent data is worth flagging.

## How maintainers publish packs

Use a dedicated GitHub packs repository for reviewed source, tests, notices and version history. The website will be a searchable directory linking to the same GitHub Releases assets. Neither destination is live yet. The Windows app stays offline and users choose what to install.

- Review rights for source and generated files separately. Resolve unclear permissions before listing. Test-only material must be allowed for the intended evaluation and kept out of releases unless distribution is permitted.
- Inspect changes as data. Build from reviewed source with the trusted QuietType compiler in isolation. Never run contributor scripts or publish their binaries directly. Review warnings and have a fluent speaker check behavior. Compare against the previous pack, or the base language for overlays. Count correct fixes, wrong fixes, misses and changes to already-correct text separately for each level. Record regressions and limitations.
- Publish each approved pack under a unique tag such as `language/pl/1.1.0` or `overlay/finance/1.2.0`. Include the pack, source revision, license and notices, changelog, test summary, supported app and format versions and SHA-256 checksum. Keep older releases available for rollback. Link the exact version from the site. Never silently replace an asset.

## Installing and updating

| Pack | Update path |
| --- | --- |
| Overlay `.qtpack` | Back up local edits. Use **Settings → Packs → Add pack…** with the same ID, confirm replacement and check assignments. |
| External base language `.qtpk` | Install a new language with **Settings → Languages → Add language**. Duplicate codes are rejected. For an update, exit QuietType completely, back up the old file outside the languages folder, then replace the same code's file in `%LOCALAPPDATA%\QuietType\languages\`. Restart and check the selected language. |
| Built-in English | English is embedded. An external `en.qtpk` cannot override it. Share additive vocabulary or correction updates as optional English overlays. A full embedded dictionary refresh currently requires an app build. |

Check the destination, version and published checksum first. Use only files from a trusted release. To roll back, restore the backup using the same steps. Leave learned data and My Words in place. A new file format or an engine feature may require a newer app.
