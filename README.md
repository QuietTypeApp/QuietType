<p align="center">
  <img src="docs/mark.svg" width="72" height="72" alt="">
</p>
<h1 align="center">QuietType</h1>
<p align="center">
  <strong>Offline autocorrect for Windows. QuietType never sends your typing anywhere.</strong><br>
  Fast native C++ · No AI · No account · No telemetry
</p>
<p align="center">
  <a href="https://quiettype.app/">quiettype.app</a> ·
  <a href="#get-started">Get started</a> ·
  <a href="#packs">Packs</a> ·
  <a href="#privacy">Privacy</a> ·
  <a href="#build-and-test">Build</a> ·
  <a href="#user-content-donate">♥ Donate</a>
</p>

<p align="center">
  <img src="docs/quiettype.gif" width="720" alt="QuietType corrects typos as you type in notes, chat and email."><br>
  <em>Animated demo. The highlights and correction counter are for illustration only.</em>
</p>

| You type | QuietType fixes it as you go |
| :--- | :--- |
| Thsi is teh mesage I wanted to send. | **This** is **the message** I wanted to send. |

QuietType sits in the Windows tray. Type in a supported text field and press **Space** or **Enter**. It checks the word you just finished, uses nearby words to resolve some mistakes, and leaves uncertain spellings alone. Most words are checked in well under a millisecond. You can keep typing in the same app, including in your browser. No extension required.

> **Known side effect:** typing on any device without QuietType. Suddenly nothing fixes itself, adn yuo relaize it was nevr you.

## Get started

**[Download QuietType 1.0.0-beta.1 for Windows x64](https://github.com/QuietTypeApp/QuietType/releases/download/v1.0.0-beta.1/QuietTypeSetup-1.0.0-beta.1.exe)** · English included · [Release notes and checksums](https://github.com/QuietTypeApp/QuietType/releases/tag/v1.0.0-beta.1) · [Build from source](#build-and-test)

On a managed PC, check with IT before installing.

**Windows security warnings.** Windows may warn you because the beta installer is unsigned. Antivirus software may also flag the way QuietType detects and corrects typing across apps. If you see a warning, stop and check the download source. Keep your security software enabled.

1. **Install.** Verify the installer checksum, run it and review the first-run prompt.
2. **Try it.** In a blank Notepad document, type `teh` followed by <kbd>Space</kbd>. You should see `the`.
3. **Undo it.** Immediately press <kbd>Ctrl</kbd> + <kbd>Z</kbd>. You get `teh` back and QuietType leaves that spelling alone for the rest of the session.
4. **Make it yours.** Start with **Balanced**. Pick **Strict** for fewer edits or **Eager** for more. Use **Apps** to turn correction off where it gets in the way.

<details>
<summary><strong>See the Windows settings window</strong></summary>

![QuietType General settings with correction levels, optional rules, keyboard controls and a typing test](docs/settings.png)

*Example settings with the optional Fix last word shortcut cleared. Its default is Ctrl+Space.*

</details>

| Action | How |
| --- | --- |
| Pause or resume | Click the tray icon or press <kbd>Ctrl</kbd> + <kbd>Shift</kbd> + <kbd>Space</kbd>. Grey means paused. |
| Switch packs for the current app | Right-click the tray icon and choose a pack or a temporary override. |
| Undo a Space correction | Press <kbd>Ctrl</kbd> + <kbd>Z</kbd> as your very next action. After that, the app handles undo. Enter corrections never replay a send. |
| Fix the last word on demand | Press <kbd>Ctrl</kbd> + <kbd>Space</kbd>. Change or clear it under **General → Fix last word**. |
| Start at sign-in | Enable it in **General**. |

<details>
<summary><strong>Install for one Windows account or remove the app</strong></summary>

For a local test install, copy the built executable as `QuietTypeSetup.exe` and run that copy. The filename selects installer mode. It installs to `%LOCALAPPDATA%\Programs\QuietType\` without an administrator account, driver or service.

Remove QuietType from Windows **Installed apps**. The uninstaller offers to keep or delete your personal data, including custom packs. Back up anything you want to keep first.

**About** identifies a build. A version label alone cannot authenticate a download. When using a published release, check the file against its independently obtained SHA-256 checksum before opening it.

</details>

## What gets corrected

| Kind of slip | You type | Result |
| --- | --- | --- |
| Letters out of order | `becuase` | `because` |
| Space in the wrong place | `ont he` | `on the` |
| Extra space | `com puter` | `computer` |
| Missing space, with context | `froma friend` | `from a friend` |
| Real word in the wrong place¹ | `come form` | `come from` |
| Spelling by sound¹ | `filosofy` | `philosophy` |
| Chat shorthand¹ | `pls` | `please` |

¹ Turn these options on or off separately in **General**. Sentence capitalization and standalone `I` are optional too. Some fixes wait for the next word. QuietType uses dictionary frequencies, common typing errors and groups of two or three words to weigh a change against keeping what you typed.

**Where it works.** Try ordinary text boxes in editors, email, chat and browser pages. Windows needs to identify an editable field, and the app needs to accept replacement keystrokes. Custom editors, remote sessions and games can behave differently. QuietType works on live typing and does not proofread a pasted document.

**Where it holds back.** Detected password fields, password managers, recognized browser address bars and elevated apps are excluded. Listed terminals and code editors are off by default. Detection can miss unusual controls. Pause before entering sensitive information in an unfamiliar field.

## My Words and learning

**My Words** is for corrections you choose. Add `omw` → `on my way` once and use it across apps. The input can be one to three words. You can import and export up to 200 corrections per language. Your entries take priority over packs.

**Learned** is for patterns you teach by editing. Learning is optional.

- Undo a fix and QuietType can remember the spelling across restarts. You can let it try that word again in **Learned**.
- Repair a clear typo yourself and QuietType can count the kind of slip, such as swapping adjacent letters. Those counts help it choose between similar candidates. Simply continuing to type never counts as approval.
- Enable recurring typo suggestions to review repeated repairs and add the ones you want to **My Words**. Suggestions stay in memory until you quit.

## Packs

**A language pack supplies the dictionary. An overlay changes how you use it.** For example, keep English everywhere, leave `pls` alone in chat and expand it to `please` at work.

### Language packs · `.qtpk`

English is built in. Open **Settings → Languages → Add language** to load another compiled dictionary. QuietType can follow your Windows keyboard language or use a language you pin. In automatic mode, unsupported keyboard languages are left alone.

[Build a language pack](docs/Languages.md) · [Spanish proof of concept](packs/es/README.md) (experimental)

### Overlay packs · `.qtpack`

Choose a default per language in **Packs** and override it for specific programs in **Apps**. The starter packs are editable text files.

| Starter pack | What changes |
| --- | --- |
| [Casual Chat](packs/overlays/casual-chat.qtpack) | Keeps slang and familiar chat abbreviations. |
| [Work Polish](packs/overlays/work-polish.qtpack) | Expands `wfh` to `working from home` and adds vocabulary such as `accrual`. |
| [Coding & Dev](packs/overlays/coding.qtpack) | Uses stricter rules and adds 193 technical correction targets. App exclusions still apply. |
| [Fast Typing](packs/overlays/fast-typing.qtpack) | Uses Eager mode and adds short corrections like `oyu` → `you`. |

**Optional English packs** · [Legal English](packs/overlays/legal.qtpack) · [Electronics](packs/overlays/electronics.qtpack) · [Design](packs/overlays/design.qtpack) · [Medical terms](packs/overlays/medical.qtpack)

Choose **Settings → Packs → Add pack…** to install a downloaded file. Medical terms protects listed spellings only. Other corrections remain active. Avoid use in clinical workflows.

**Teach QuietType a specialist word.** Under `[words]`, add `accrual` to make it a correction target, or `accrual = very common` to give it more weight. Use `[protect]` for tokens that should simply stay untouched. See [frequency examples and all six flags](docs/Packs.md).

[Submit a finished language or overlay pack and learn how updates work](docs/Sharing-Packs.md)

<details>
<summary><strong>Make your own overlay in a text editor</strong></summary>

Create `team.qtpack` as UTF-8 plain text. This example protects a project name and fixes a recurring typo.

```ini
[pack]
id = "team"
name = "Team vocabulary"
version = "1.0"
language = "en"

[protect]
lumora

[replace]
spritn -> sprint
```

Choose **Settings → Packs → Add pack…**, select the file, review its effects and assign it. Try `spritn` followed by Space in the test box. Inspect shared packs before using them. Their rules can change your writing.

[More examples](packs/overlays) · [Pack design and format](docs/Packs.md)

</details>

## Privacy

**No automatic updates. You decide when to upgrade.**

QuietType uses a Windows keyboard hook, checks the focused field and sends replacement keystrokes through Windows. It runs locally with no network client, writing history or telemetry. A keyboard hook has access to sensitive input, so only run a build you trust.

| Data | Where it lives |
| --- | --- |
| Current word, two preceding words, up to 64 characters of line context and the last edit for undo | In memory. A click, keyboard command or focus change clears typing context, except a word in progress when an app reports a new field. Input can arrive while Windows checks the field. A negative result discards it. |
| Up to 32 recurring typo samples when suggestions are enabled, or up to 32 session exceptions with learning off | In memory until exit. |
| Saved exceptions and seven counts of typing habits | Up to 500 exceptions per language in `QuietType-learned-v1*.dat`. Review or clear them in **Learned**. |
| Settings, per-app rules (including app names), fixed and undone totals and their start date | Stored without encryption in your Windows user registry. |
| Personal corrections | `QuietType-corrections-v1*.dat`, managed in **My Words**. |
| Added languages and editable overlays | `languages\` and `packs\`. Overlay text is readable by anyone with access to the files. |

User files live under `%LOCALAPPDATA%\QuietType\`. Windows DPAPI protects the two kinds of `.dat` files for your Windows account. Software running as you may still decrypt them. Windows paging and crash dumps can also contain memory. My Words exports are plain text and include kept words from undo. Review them before sharing.

[How live correction works](docs/Live.md) · [Field checks](windows/live_field.h) · [Keyboard handling](windows/live_keys.h) · [Correction engine](core/engine.cpp)

## Support QuietType

QuietType is free. If it saves you a few backspaces, share it with a friend, [report a missed fix](#contributing) or help improve a pack.

<!-- support:start -->
<details><summary><strong>Crypto donation addresses</strong></summary>

<a id="donate"></a>Check the network and compare the entire address in your wallet with the official listing before sending.

**BTC** · Bitcoin

```
bc1qeqgz3l6txmvpln3jkg6f3x8dywh3e4zvvpda60
```

**ETH** · Ethereum & EVM-compatible L2s<br>**BNB** · BNB Smart Chain

```
0x2111c4a979A72782d7256D162Bb921f20Fb3214F
```

**SOL** · Solana

```
5cgk44uv94jSEPB2RWAZsE4M2LyXtjUtDkCAohR4aBiS
```

**XMR** · Monero

```
88oNNV2FJCLUCfkh2bFU9F3x1joKWvPw6VUsFZfGjGzsZN5y3hrmBfn749nCkzggwCZfBic6bbS5kPd616h4uqy33KuBpuA
```

**ZEC** · Zcash (shielded only)

```
u1umn2w9f6l7l5xdm090fmzme9x2tmhmz62lnraf25x3upnp2974mwtgfzt8f2v5uzyu8e35m4hstt08028v73jgl94a249jahwukfwa7q
```

Native coins, stablecoins and other compatible tokens are welcome on supported networks, including Base, Arbitrum and Optimism.

</details>
<!-- support:end -->

## Build and test

From the repository root on Windows, use **Node.js** and **Zig 0.14.1** on `PATH` or in `.tools/ziglang`. Zig supplies the Clang/LLD toolchain for C++20.

```powershell
.\verify.ps1
```

This builds the English pack and `build\QuietTypeLive.exe` and runs automated checks for correction quality, spacing, undo, languages and encrypted storage. Verification does not activate the desktop keyboard hook. See [live testing in Windows Sandbox](docs/Live.md#testing) for the separate app tests.

<details>
<summary><strong>Alternative build with Visual Studio C++ and CMake 3.20+</strong></summary>

Keep Node.js installed for data generation.

```powershell
cmake -S . -B build-msvc -A x64
cmake --build build-msvc --config Release
ctest --test-dir build-msvc -C Release --output-on-failure
```

</details>

## Contributing

Choose **Issues → New issue** on GitHub to report a correction, propose a pack idea, submit a finished pack for review or report an app bug. Search for an existing report first. Group up to 20 related examples in one issue. Reports are public and reviewed before any change ships.

**A wrong correction is especially useful to report.** Use a made-up sentence that reproduces it. Include the boundary key, expected and actual result, app, keyboard layout, correction level and active pack. Mention any options you changed.

```text
Typed      We met at Lumora [Space]
Expected   Lumora
Got        Lumbar
Setup      Notepad · English (US) · Balanced · no overlay
```

The example above is fictional. Never attach real messages, personal dictionaries, memory dumps or screenshots containing private text. For a rule change, include a case that should change and a similar case that must stay untouched.

## License and credits

QuietType is free software under [GPL-3.0-only](LICENSE). Original documentation is [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See [licensing and data terms](LICENSING.md), [contributing](CONTRIBUTING.md), [security and donation verification](SECURITY.md) and [brand policy](TRADEMARK.md).

English data credits · [word-list](packs/en/README.md) · [wordfreq](packs/en/wordfreq/NOTICE.md) · [Tatoeba](packs/en/context/NOTICE.md) · [codespell](packs/en/codespell/NOTICE.md)

English word-pair and word-group statistics and test examples derive from sentences by [Tatoeba contributors](https://tatoeba.org/), released under [CC BY 2.0 France](https://creativecommons.org/licenses/by/2.0/fr/).

Experimental Spanish data · [Sources and terms](packs/es/source/NOTICE.md)
