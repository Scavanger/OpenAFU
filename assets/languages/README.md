# OpenAFU language packs

On **Game Source**, click **Text** to cycle through the available packs. **Voices** cycles independently. Click **Engage** or start a saved game to remember the selection. Select **Original** to use your own game's files again. These options work in Classic and Enhanced. A disabled voice button means there are no voice packs installed.

**Deutsch (Demo)** is a partial translation for the English edition. Try speaking to Data on the bridge. The sample includes the opening log, a selection of dialogue and bridge prompts, and the action templates. It does not contain a German dub. Untranslated entries use your game's text.

## Make a translation

1. Select your game copy in the launcher and play once. Close the game.
2. From the OpenAFU folder, run the following PowerShell command. Choose a new directory name for each export. The exporter refuses to overwrite an existing directory.

   ```powershell
   Start-Process -FilePath .\openafu.exe -ArgumentList '--export-language my-templates' -Wait
   ```

   Linux users can run `./openafu --export-language my-templates`. Exit 2 means incorrect arguments, 3 means the saved game source could not be opened, and 4 means the game data could not be exported or the destination already exists.

3. Create a folder such as `languages/de`. Use letters, digits, underscores or hyphens. Keep `original` reserved. Create a translation from a .pot file in Poedit. Save it as a UTF-8 .po file with the same base name in your new folder. No compilation to .mo is necessary. You can start with just a few entries. Restart OpenAFU after making changes.
4. Test the text on screen, including long words, choice boxes and both the idle and highlighted lettering. Keep the template with your working files. Share your pack separately from the original game.

| File | Contents |
| --- | --- |
| dialogue.po | Conversation choices, spoken dialogue and object descriptions. Comments identify sources and voice clips when known. |
| interface.po | Object names, library computer entries, texts on consoles, star charts, engineering, bridge labels, requests, pause headings and tooltips. Some object names are internal. |
| actions.po | Full action sentences. Keep each placeholder exactly once, in whatever order the language requires. |
| captions.po | Optional subtitles keyed by lowercase voice filenames for standalone announcements, such as computer greetings. The pause menu's Text option controls these captions. Regular dialogue uses dialogue.po. |
| resources.txt | Reference list of asset names from your copy. No need to install it. |

For example, an action can put the verb last.

```po
msgid "Use {item} on {target}"
msgstr "{item} bei {target} anwenden"
```

The source string must match exactly, including spacing and punctuation. A plain translation applies to every identical string. To distinguish a particular recording, add an entry with its lowercase filename as `msgctxt`. Other supported contexts are `computer`, `choice`, `object`, `action`, `caption`, `console` (texts scripts write on a console: keep the line breaks), `chart` (star charts), `engineering`, `contact` (the request to hail a ship), `panel` (the wide ship stations and the side panels of away missions), `film` (the film titles in the holodeck), `tactical` (space combat: messages, maneuvers, ships, keys) and `launcher` (the launcher, the F1 menu of Enhanced combat and OpenAFU's messages). A contextual translation wins over a plain one. Avoid conflicting entries across files. Texts that only OpenAFU has (the launcher, the F1 menu, the side panels of away missions, the wide consoles) and those of Tactical come with a German translation, which is used where a pack with `Language: de` in its header has no entry of its own. Other empty, fuzzy and unsupported entries fall back to the game. The reader handles singular entries, multiline strings, escaped quotes, backslashes, tabs and line breaks. Plural rules and compiled catalogues are unsupported.

The star charts put their descriptions together from whole sentences such as `This is a class {class} star with an absolute magnitude of {magnitude}.` Keep each placeholder exactly once, in whatever order the language requires. The names that stand in for `{place}` and `{unit}` are entries of their own. A sentence that lacks a placeholder is shown in English.

## Art, fonts, subtitles and recordings

All directories are optional. Use lowercase asset filenames. The text selection controls graphics, fonts and film subtitles. The voice selection controls recordings. Install only files from trusted authors.

- **graphics/** accepts native .mrg collections with matching image counts and dimensions, and same-size .img, .pic, .ast, .rm and sbNNNNNN.scr pictures. A .spr sprite file is accepted if it has the same animation script and picture sizes as the original. Preserve the original palette and file structure. This only affects resources loaded through the game file lookup. It cannot replace scripts, saved games or executables.
- **fonts/** accepts native .fon files with the same height and at least the original character range. Text is converted from UTF-8 to single-byte Latin-1 for the bitmap renderer. The accented letters of Western European languages are made from the English fonts' own letters. Letters outside Latin-1, such as œ, are not possible. Use straight quotation marks. This version does not support arbitrary Unicode scripts or right-to-left layout.
- **films/** accepts SubRip subtitles (UTF-8) named after the film, such as `films/teaser.srt` for teaser.fvf. Times count from the start of the film. Long lines are wrapped. Only plain text is shown, without formatting tags. The pause menu's Text option controls them.
- **voices/** accepts WAV or native VAC. For example, use `voices/fe000263.wav` to replace the matching .vac. OpenAFU converts WAV to 22,050 Hz mono and uses the replacement duration. WAV takes precedence over VAC, then the original recording. Use uncompressed PCM WAV and keep replacements under 32 MiB. Film soundtracks and audio embedded in sprites are separate.

These templates cover the conversation and description records read by the exporter, consoles, star charts, engineering and a selection of engine labels. Headings that are part of a picture (ASTROGATION, POWER) need a replacement in graphics. Tactical shortens a message that is too long for its place. The launcher uses the language chosen under **Text**. `openafu.log`, error details from the system and the additional programs (model viewer, `afu-lang`) stay in English. To convert a release that is already translated, see below.

## From a translated release

If you own the game in English and in another language, OpenAFU makes a pack from the two. Select the English copy on **Game Source**, click **Install Language Pack** and choose the translated copy. OpenAFU says what it found and asks before it makes the pack. The same button installs a finished pack from its folder (unzip it first). An installed pack is never overwritten: a second one is named `de-2`, for example.

The command line does the same with more control. Run it from the OpenAFU folder:

```
afu-lang import <English game> <translated game> languages/de
```

Each game is a folder, CD drive or CD image. The folder of a translation patch works too if it holds the whole game data (`STTNG.OVL` and `STTNG.ZIP`). The pack covers conversations, descriptions, object names, actions, the library computer, consoles, the star charts, engineering, Tactical, and labels such as "Look at" and the pause menu, which are read from the two programs (`STTNG.OVL`). It also takes the release's pictures into `graphics` and its film subtitles into `films`. Pictures that have another size there are fitted to the original's, because the game places them where the English ones go. Where the German example pack has a label, the launcher takes it from there. The sentences of the star charts are known for the German and French releases; for others they stay in English and can be added by hand.

- The texts are paired by their place in the game, not by their wording. `import-report.txt` in the pack lists what needs a look: entries marked fuzzy because other data differs there, texts translated in several ways, texts left out because they contain a character packs cannot show, and pictures that were fitted or left out.
- `afu-lang` does not touch an existing pack unless you add `--update`. Then the release's texts replace those in the pack, and your own translations stay where the release has none. Pictures and subtitles that are already in the pack are never replaced: delete a file to import it again.

The translation of a release belongs to its owners. Keep an imported pack for your own use.

## Diagnostics

The launcher remembers `language=de-sample` and `voices=original` in openafu.ini. For tests, set AFU_LANGUAGE and AFU_VOICES before starting. The first lines of openafu.log identify the selected folders and count translations and rejected entries. No game data needs to be patched.
