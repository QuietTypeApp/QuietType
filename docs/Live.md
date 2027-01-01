# Live correction

`build/QuietTypeLive.exe` corrects typos in ordinary Windows apps as you type. It replaces the TSF and hybrid experiments.

    key press -> keyboard hook -> Session (this line's last words, in memory) -> engine -> one SendInput batch

| Part | File | Job |
|---|---|---|
| Engine | `core/engine.cpp` | Weighs how common each candidate is and how likely the slip is, against "you meant what you typed" |
| Reviewed list | `packs/en/reviewed.tsv` | Common misspellings mined from frequency data and picked by hand |
| Session | `core/session.h` | Follows the current word, builds the edit, undo and "leave this word alone". Knows no Windows |
| Live layer | `windows/live.cpp` | Starts and stops the parts below |
| Keys | `windows/live_keys.h` | Keyboard hook, sending corrections |
| Field checks | `windows/live_field.h` | Asks Windows whether the focused field may be edited |
| Tray | `windows/live_tray.h` | Icon, menu, shortcuts, saving |
| Settings | `windows/settings_dialog.h` | The window. Each page has its own `windows/settings_*.h` |

## Behaviour

- Corrects on Space and Enter (including before Enter sends a message or starts a new line). Trailing punctuation stays attached. For example, typing `mesage?` leaves the text alone until Space or Enter, then produces `message?`. Waiting avoids treating the dot inside a domain as a completed sentence. Rewrites only from the first letter that differs.
- Ctrl+Z as the very next key after a Space fix restores the exact text and leaves that word alone from then on. Any other key keeps the correction, and Ctrl+Z belongs to the app again. Fixes on Enter do not arm Ctrl+Z replay so pressing Undo never re-sends a message.
- Ctrl+Shift+Space, or a click on the tray icon, turns it off and on. Blue means on, grey means off. Right-click for the flyout menu, or open Settings for caution levels, languages, packs, apps, My Words and Learned. The sidebar footer opens About QuietType. "Change..." in Settings picks other keys: at least two of Ctrl, Alt and Shift plus one more. While QuietType runs, other programs do not receive the shortcut.
- Built-in English is active when the Windows keyboard is English; other installed `.qtpk` languages follow the keyboard layout automatically (or can be pinned in Settings, Languages). Unsupported keyboard languages are left alone.
- Skips password fields, browser address bars, password managers, elevated apps and the apps that are switched off (see Choosing apps). If Windows cannot say what a field is, nothing is changed. The first letters in a new field may arrive before Windows has answered. They are held in memory only, and wiped the moment the answer is no. A later "no" for the same field beats an earlier "yes" and cancels every correction still waiting.
- After a click or arrow key the word at the caret is unknown. It is edited only if Windows confirms that exactly this word, with a boundary on both sides, sits at the caret. Apps answer through UI Automation or, where they offer no text there, through IAccessible2, the standard screen readers use (LibreOffice).
- ALL CAPS, URLs, identifiers, words with digits and clipped forms such as "lookin" are never changed. Capitalised words need far stronger evidence because they are often names.

## Privacy

In memory: the current word, the two before it, at most the last 64 characters of the current line (to tell whether a sentence just ended, and for the word before the previous one), and the last change, for Ctrl+Z. All of it is wiped at a click, a shortcut or a change of window or field. One exception: when an app reports a new field in the middle of a word, the letters of that word stay until the field is judged, since some apps report late where you already were. They are wiped if the field is refused. Kept until you quit: up to 32 typos you repaired by hand (only if suggestions are on), and with learning off up to 32 words whose fix you undid. There is no log and no network code. The first start asks for consent and defaults to No.

Two things are saved, in `%LOCALAPPDATA%\QuietType\QuietType-learned-v1.dat` (and `-<code>.dat` for extra languages), encrypted for the Windows account: the words whose fix was undone (at most 500 per language) and seven counters, one per kind of slip. Other programs running as the same user could still decrypt it. Settings → Learned shows both, lets you allow a word again, and can forget everything and delete the file.

## Learning

- **Your words.** Undo a fix and that word is never touched again, in any capitalisation.
- **Your slips.** When you backspace and repair a word yourself, the kind of slip is counted if the case is clear: the first attempt was not a word, the result is, and one slip explains it. Changes of mind teach nothing. Never counts in password fields.
- Habits only shift the odds between candidates. Any word seen in real-world text is judged as if nothing had been learned, so learning cannot make it bolder about names or jargon.
- `tests/habits.js` simulates five typists. After 300 repairs, typists with a strong habit get about 2 to 4 percent more fixes and an average typist changes by less than 1 percent. Learning faster made average typists worse. These are made-up typos, not real use.

## Testing

`verify.ps1` runs the engine and session tests and only builds the live program. It never hooks the host keyboard. Live tests run in Windows Sandbox, one app at a time:

    powershell -NoProfile -ExecutionPolicy Bypass -File windows/tip/sandbox.ps1 -Live -App notepad

Apps: `edge`, `chrome`, `notepad`, `wordpad`, `writer` (LibreOffice, if installed on the host), `first` (first word after a click), `install` (the real installer) and `learn` (undo and self-repair, then a restart). Keep the Sandbox window open. It may sit behind other windows, but minimizing it or locking the PC stops guest input. `window.txt` in the run folder records that. Host Caps Lock can carry over into the guest.

The guest build also follows scripted keys and refuses to run outside Sandbox. A real hardware keyboard has not been tested.

## Choosing apps

The tray menu has "Fix typos in <app>" for the app you typed in last. The choice is remembered. Terminals, code editors, Excel and remote screens start off, because a corrected name or command can break something. Everything else starts on. Password managers and sign-in screens are always off. Code editors have not been tested.

## Installing

`verify.ps1` builds `build/QuietTypeLive.exe`. A copy named `QuietTypeSetup.exe` is the installer: the word "Setup" in the file name switches it. It installs for the current user in `%LOCALAPPDATA%\Programs\QuietType`, needs no administrator rights and appears in Windows Settings under Apps. Starting with Windows is checked by default on a fresh install (unchanged on updates) and can be toggled in Settings. `--silent` installs without turning it on. The file is not signed, so Windows may warn about it.

An earlier installer triggered a Kaspersky behavioral alert on 22 December 2026. Its cause has not been independently confirmed. The installer is unsigned. If warned, stop and verify the source and checksum. Keep security software enabled. To update without the installer, exit QuietType, replace `QuietType.exe` in its folder and start it again.

## My corrections

Settings → My Words holds up to 200 of your own corrections per language. The typed side is 1 to 3 words; the result can be several words, up to 64 characters. They come before everything else, follow the capitals you type, and Ctrl+Z reverses one only that time. Adding a real word asks first, because it will be changed every time. They are saved encrypted in `%LOCALAPPDATA%\QuietType\QuietType-corrections-v1.dat` (and `-<code>.dat` for extra languages) and are not removed by "Forget everything".

## Common misspellings

`packs/en/reviewed.tsv` maps about 3,500 misspellings to one word each. An AI model wrote the list from general knowledge of common mistakes and a frequency list; no person has reviewed every line. Names, chat abbreviations such as "abt" and "pls", and typos with two likely meanings were left out. The human-typo test set comes from the same source, so its score rises with this list and says little about real use. The random-slip test is independent.

Another 22,000 or so come from the codespell project (`packs/en/codespell/`, CC BY-SA 3.0), filtered by `tools/pack/codespell.js`: entries with several meanings, real words and likely names are left out. `packs/en/slang.tsv` expands chat abbreviations ("abt", "pls", "idk", "u") and dropped g's ("goin"). Undoing one with Ctrl+Z keeps that abbreviation as typed from then on. "lol", "omg", "gonna", "ur" (your or you're) and similar are left alone.

## The word before

The engine weighs each candidate by how likely it is right after the previous word, using about 490,000 word pairs counted in Tatoeba sentences (`packs/en/context/`, CC BY 2.0 FR). So "better thn" becomes "than". It only picks between corrections: correctly spelled words are still never changed, and context never makes a string seen in the wild, such as a name, look more like a typo. "and thn" stays, because "and the" is likely too.

About 196,000 groups of three words from the same sentences (`triples.txt.gz`) add to that: the words on both sides together ("let em know"), and the two words before ("let me lnow"). They sit in the same table as the pairs and can only make a match stronger. A group nobody counted changes nothing, and single letters are left out. A language file without groups works as before.

The previous word is dropped at punctuation, a new line, a click, a shortcut and a focus change. The first word typed after a click counts only if it is a dictionary word of three letters or more, since it could be the end of a longer one.

On 10,000 simulated typos in held-out sentences that played no part in choosing the settings, the balanced level fixes 7,189 with context and 6,145 without, with 28 and 29 wrong changes. Tatoeba has many near-identical simple sentences, so expect a smaller gain in real writing.
