# Dirt Town - Mod Settings

A **library mod** that lets other mods add categories and entries (toggles, sliders, choice lists) to the game's **Settings window**,
drawn in the game's own style, **without conflicts between mods**. Two mods that each hook the end of the Settings window break each
other; here one library owns the hook, and mods only register what they want to show.

![Settings window with the ROAD WORKS and ADVANCED sections added by mods](assets/preview.webp)

*The game's Settings window with sections added by mods through Mod Settings: Road Works (a toggle), Simple Sprint (a slider) and Advanced Settings.*

On its own it adds nothing visible. Install it when a mod you use asks for it (for example Simple Sprint, Road Works) or if you
write mods.

## Requirements
- **[Dirt Town Community Loader](https://www.nexusmods.com/dirttown/mods/575)** (loader 4.0 or newer) on Dirt Town v0.2.0 (game id `8bc760ee0dcf`).
- No other mod.

## Installation
1. Install the [Dirt Town Community Loader](https://www.nexusmods.com/dirttown/mods/575) and check that the game starts with it.
2. Copy this folder (`mod_settings`, with its `mod.toml`, DLL and `lang` folder; the `src` folder is only needed to build) into `<Dirt Town>/mods/`.
3. Start the game. `mods/modloader.log` says what the mod did (its lines start with ` mod_settings:`).

## For players
- The settings of the mods appear at the end of the game's Settings window, after the game's own rows and Advanced Settings, one heading per mod category.
- Values are saved in `<Dirt Town>/mod_configs/mod_settings.ini` as `mod.id = value`. It is plain text, read again about once a
  second, so you can edit it while the game runs. The first time a mod registers an entry, the file gets the entry with its default
  value and a comment line describing it (in the game's language). A value outside the allowed range is brought back into it.
- Changes made in the window are written about 0.4 s after you stop moving a slider.
- The values are shared by all the game profiles of the machine.

## For mod authors
Copy [`include/mod_settings.h`](include/mod_settings.h) into your mod. The library is found at run time by name, so your mod does not
link to it; if it is not installed the calls simply return 0 / your fallback value.

```c
static MSEntry e = { "simple_sprint",            /* your mod's folder name */
                     "category",                 /* heading: a key of your lang/en.txt, or plain text */
                     "sprint_speed",             /* id, unique in your mod */
                     "sprint_speed.label", "sprint_speed.desc",
                     MS_SLIDER, 1.5f, 5.0f, 1.5f, 0.1f,   /* kind, min, max, default, step */
                     "x%.1f",                    /* slider: printf format of the value in the label */
                     0, 0 };                     /* choice: names, count */

if (!done) done = MS_Register(&e);                         /* each frame or in a short thread, until it returns 1 */
float v = MS_Get("simple_sprint", "sprint_speed", 1.5f);   /* whenever you need the value; cheap */
MS_Set("simple_sprint", "sprint_speed", 2.0f);             /* e.g. from a shortcut key; saved like a change in the window */
```
- Kinds: `MS_TOGGLE` (value 0 or 1), `MS_SLIDER` (min, max, step; step 0 = free), `MS_CHOICE` (`names`, `nnames`; the value is the index).
- Entries with the same `category` share one heading. The heading, label, description and choice names are **text keys**: they are
  looked up in your `lang/<language>.txt`, then in your `lang/en.txt`; a text found nowhere is shown as written, so plain English works too.
- `MS_RegisterSection(mod, heading, fn)` lets you draw a section yourself with the game's own UI functions, if the three kinds are
  not enough. `fn` receives the frame the game gives (`MSFrame`). `MS_Tr(mod, key)` translates a key for your own drawing.
- Register from any thread, at any time (the library may load after your mod: call again until it returns 1).

## Limits
- At most **128 entries** and **16 own sections**; a choice list has at most **16 names**; labels are cut at 79 characters and descriptions at 239.
- Entries are drawn only while the game's Settings window is open.
- A section drawn by a mod runs inside the window's frame: a fault in it is caught and logged once, and the other sections are still drawn.
- Only the Settings window of the game's own UI is handled (not the main menu's other pages).

## Compatibility
The mod hooks the game at fixed addresses found in **one build** of Dirt Town (game id `8bc760ee0dcf`, v0.2.0). On another build it
switches itself off and says why in `mods/modloader.log` instead of hooking the wrong code. After a game update it may need to be checked again.

## Languages
The texts are in `lang/en.txt` (the source) and `lang/fr.txt`, as lines `key = text`. The language is the game's own setting; a text
missing from a language is shown in English. To add a language, copy `en.txt` to `<language>.txt` (`de.txt`, `es.txt`...) and
translate what is after each `=`; pull requests are welcome.

## Troubleshooting
- Nothing appears: check `mods/modloader.log` for `mod_settings:` lines. `hook at the end of the Settings window: in` is expected;
  `NOT in` or a return-address message means the game build is not the supported one.
- A text shows as `some.key.name`: that key is missing from the mod's `lang/en.txt`.

## Uninstall
Delete the folder from `<Dirt Town>/mods/`. The settings files in `<Dirt Town>/mod_configs/` can stay or go; nothing is written to the game's own files.

## Building from source
This repository is meant to live as the `src` folder of the mod's own folder (`<Dirt Town>/mods/mod_settings/src`), but it builds anywhere.

1. Install Visual Studio with the C++ desktop tools (MSVC, x86-64).
2. Copy **`modloader.h`** from the Dirt Town Community Loader SDK (`sdk/modloader.h` in the loader's package) to `include/modloader.h`:
   the file belongs to the loader and is not part of this repository.
3. Run `build.bat` (the result is in `dist/mod_settings/`: the DLL, `mod.toml` and `lang/`), or `build.bat deploy` to put it straight in the
   parent folder. If Visual Studio is not in its default place, set the `VCVARS` environment variable to your `vcvars64.bat` first.

Layout: `mod_settings.c` (the mod), `include/` (headers of the libraries it talks to), `lang/` (texts), `mod.toml` (the loader's manifest).

## AI disclosure
This mod was written with the help of an AI assistant (Anthropic's Claude, through Claude Code): the code, the documentation and the translations were drafted by the AI, from my requests, game analysis and feedback. I reviewed and tested the result in the game, but it may still contain mistakes: please report any problem you find.

## License
GPL-3.0, see [LICENSE](LICENSE).

## Support
If you enjoy this mod, you can support my work by buying me a coffee. It is never expected, and the mod stays free either way. Thank you!

<p align="center">
  <a href="https://buymeacoffee.com/TontonSamael"><img src="assets/buymeacoffee.png" alt="Buy me a coffee" width="200"></a>
</p>
