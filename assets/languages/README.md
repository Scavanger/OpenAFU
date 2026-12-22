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
| interface.po | Object names, library computer entries, bridge labels, requests, pause headings and tooltips. Some object names are internal. |
| actions.po | Full action sentences. Keep each placeholder exactly once, in whatever order the language requires. |
| captions.po | Optional subtitles keyed by lowercase voice filenames for standalone announcements, such as computer greetings. The pause menu's Text option controls these captions. Regular dialogue uses dialogue.po. |
| resources.txt | Reference list of asset names from your copy. No need to install it. |

For example, an action can put the verb last.

```po
msgid "Use {item} on {target}"
msgstr "{item} bei {target} anwenden"
```

The source string must match exactly, including spacing and punctuation. A plain translation applies to every identical string. To distinguish a particular recording, add an entry with its lowercase filename as `msgctxt`. Other supported contexts are `computer`, `choice`, `object`, `action` and `caption`. A contextual translation wins over a plain one. Avoid conflicting entries across files. Empty, fuzzy and unsupported entries fall back to the game. The reader handles singular entries, multiline strings, escaped quotes, backslashes, tabs and line breaks. Plural rules and compiled catalogues are unsupported.

## Art, fonts and recordings

All directories are optional. Use lowercase asset filenames. The text selection controls graphics and fonts. The voice selection controls recordings. Install only files from trusted authors.

- **graphics/** accepts native .mrg collections with matching image counts and dimensions, and same-size .img, .pic, .rm and sbNNNNNN.scr pictures. Preserve the original palette and file structure. This only affects resources loaded through the game file lookup. It cannot replace scripts, saved games or executables.
- **fonts/** accepts native .fon files with the same height and at least the original character range. Text is converted from UTF-8 to single-byte Latin-1 for the bitmap renderer. German umlauts and sharp s are provided for the English dialogue fonts. Other accented letters require appropriate font glyphs. Use straight quotation marks. This version does not support arbitrary Unicode scripts or right-to-left layout.
- **voices/** accepts WAV or native VAC. For example, use `voices/fe000263.wav` to replace the matching .vac. OpenAFU converts WAV to 22,050 Hz mono and uses the replacement duration. WAV takes precedence over VAC, then the original recording. Use uncompressed PCM WAV and keep replacements under 32 MiB. Film soundtracks and audio embedded in sprites are separate.

These templates cover the conversation and description records read by the exporter and a selection of engine labels. Some script-generated text, logs, Tactical displays, the launcher and films remain outside the catalogue. The exporter does not convert a German patch into a complete language pack.

## Diagnostics

The launcher remembers `language=de-sample` and `voices=original` in openafu.ini. For tests, set AFU_LANGUAGE and AFU_VOICES before starting. The first lines of openafu.log identify the selected folders and count translations and rejected entries. No game data needs to be patched.
