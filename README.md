# Subtitle Hook for God of War (2018)

Subtitle Hook adds 12 translated lines for Jörmungandr, the Ogre, the Troll and the Dark Elf King in 20 text languages. It also enables the Language option in the pause menu. The first encounter uses “World Serpent” as the speaker name so the subtitles don't reveal Jörmungandr's name early.

**Platform:** God of War (2018) for Windows x64. This project does not support Ragnarök.

## Choose your starting point

| What you have | What to do |
| --- | --- |
| A mod ZIP containing `dxgi.dll` and an `exec` folder | [Install the mod](#install-the-mod). No build tools needed. |
| A GitHub download containing `CMakeLists.txt`, `src` and `translations` | [Build from source](#build-from-source). The repository includes the code and translations. You supply the game files. |
| A working installation and a translation you want to change | [Edit a translation](#edit-a-translation). Text and timing changes only require Python and the language files. |

## Install the mod

1. Close the game. Find the folder containing `GoW.exe`. In Steam, right-click **God of War** in your library and select **Manage → Browse local files**.
2. Back up the `r_lang_*.wad` files you plan to replace from `exec\wad\pc_le`. Keep those originals outside the game folder. If you're updating, keep your original backups.
3. Check for an existing `dxgi.dll` beside `GoW.exe`. Back it up before replacing it. If another mod uses that filename, replacing it can disable that mod. Mods that edit the same WADs can also overwrite each other's changes.
4. Extract the mod ZIP. Copy `dxgi.dll` and the `exec` folder into the folder containing `GoW.exe`. Merge the folders and replace the matching files. If you built from source, use the two outputs listed below.
5. Start the game, turn on subtitles and choose your text language. **Subtitle Speaker** can stay on. Open the pause menu and check that **Language** is available.

For English, the installed files should look like this. Other languages go in the same `pc_le` folder.

```text
GodOfWar/
├── GoW.exe
├── dxgi.dll
└── exec/
    └── wad/
        └── pc_le/
            └── r_lang_en.wad
```

**To update**, close the game and replace both the DLL and the language files from the same release.

**To uninstall**, close the game, remove this mod's `dxgi.dll` and restore your original WADs and any previous DLL. Leave the rest of the `exec` folder intact.

## Build from source

### 1. Set up your tools

- Install Visual Studio 2022 or newer with **Desktop development with C++**, the x64 MSVC tools, MASM and a Windows SDK.
- Install CMake 3.24 or newer and Python 3.10 or newer. MinHook and QuickDllProxy are included in `third_party`.
- Extract the source ZIP or clone the repository. Open the folder containing `CMakeLists.txt` and `localize.py` in File Explorer. Type `powershell` in the address bar and press Enter.

Run these commands in the same PowerShell window. When prompted, paste the **folder** containing `GoW.exe`, without quotes. Paths with spaces work.

```powershell
cmake --version
python --version
$game = Read-Host "Folder containing GoW.exe"
Test-Path -LiteralPath "$game\GoW.exe"
```

The last command should print `True`. If it prints `False`, repeat the last two commands with the correct folder.

### 2. Compile and test the DLL

```powershell
cmake -S . -B build -A x64 "-DGAME_DIR=$game"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Expect three passing tests for language selection, cinematic subtitles and the pause menu. The tests read local game files without launching the game. If a compatibility test fails, check your game version before installing.

To compile without a local game installation, use `cmake -S . -B build -A x64 "-DGAME_DIR="` for the first command. Only the language selection test will run.

### 3. Generate the subtitle files

```powershell
python localize.py
python localize.py --input "$game\exec\wad\pc_le"
```

The first command validates all 20 translation files. The second builds one WAD for each supported input file it finds. It updates the subtitle header, entry size and padding automatically. Your installed files stay untouched until you copy the results.

| Build output | Where to copy it |
| --- | --- |
| `build\Release\dxgi.dll` | Beside `GoW.exe` |
| `dist\exec` | Into the folder containing `GoW.exe`, merging with its existing `exec` folder |

Follow [Install the mod](#install-the-mod) to back up your files and install both outputs.

## Edit a translation

1. Open the matching UTF-8 JSON file in [translations](translations/). Examples include [English](translations/en.json), [Brazilian Portuguese](translations/pt-br.json), [Spanish (Spain)](translations/es.json) and [Spanish (Latin America)](translations/es-la.json).
2. Find the line you want to change. This example is a single entry in the JSON array.

```json
{
  "tag": "SNAKE:CINE_FinalFightIntro_SFX_Stem:14500-18100",
  "text": "(Impossible!)"
}
```

- `SNAKE` displays Jörmungandr's name. Keep `SERPENT` for the first encounter.
- `CINE_FinalFightIntro_SFX_Stem` identifies the audio event. An empty event between two colons continues the previous event.
- `14500-18100` shows the line from 14.5 to 18.1 seconds after that event starts.
- `text` is what the player reads. Use `\n` for a line break. Save the file as UTF-8 and keep all 12 entries in order.

### Rebuild just one language

For example, to test an English edit, create a folder named `inputs` beside `localize.py` and copy only your backed-up `r_lang_en.wad` into it. Run these commands from the repository folder.

```powershell
python localize.py
python localize.py --input ".\inputs" --output ".\dist\single"
```

Close the game. Copy `dist\single\r_lang_en.wad` into the game's `exec\wad\pc_le` folder, restart and test the scene. For another language, use the corresponding WAD and JSON filename.

Changing speaker labels in `src/speaker_names.inc` requires rebuilding the DLL. Adding a thirteenth cue also requires updating the validation and cue order in `localize.py`.

## Troubleshooting

| Problem | What to check |
| --- | --- |
| PowerShell can't find `python` | Try `py -3` in place of `python`. Check that it selects Python 3.10 or newer. |
| The script validates translations but creates no files | Include `--input` and point it at the folder directly containing the WADs. |
| The builder rejects a WAD | Use an uncompressed 2018 PC language file. The builder supports clean files and recognized seven- or twelve-cue blocks at the end of the subtitle text. It cannot recover edits absent from the input. |
| The game still shows the old text | Check the selected text language, confirm the WAD is in `exec\wad\pc_le` rather than `exec\exec\wad\pc_le`, then restart the game. |
| Speaker names or the Language menu are missing | Check that the matching DLL is beside `GoW.exe`, check for a conflicting mod and run the compatibility tests above. |

## License

Copyright (C) 2026 Subtitle Hook contributors.

The original project code is licensed under the [GNU General Public License, version 3 only](LICENSE) (`GPL-3.0-only`). It comes without warranty. Bundled dependencies retain their [own licenses](THIRD_PARTY.md). This license does not grant rights to third-party game assets, dialogue or other material owned by their respective rights holders.

## Credits

This is an unofficial fan project. Game assets and character names belong to their respective owners. See [third-party notices](THIRD_PARTY.md) for dependency sources and license texts.
