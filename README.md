# TrueMorph

A client DLL for World of Warcraft 1.12.1 (build 5875, the client Turtle WoW–based servers use). It makes race morphs look like real characters of the new race.

When you morph into another race with [VanillaHelpers](https://github.com/isfir/VanillaHelpers) (`SetUnitDisplayID` with a race's display ID), the client still builds the model from your own skin, face and hair choices. Those numbers often don't exist for the new race, so the morph comes out with white skin, no hair, or, for goblins, no head. TrueMorph fixes those choices before the model is built.

| Without TrueMorph | With TrueMorph |
|---|---|
| Wrong skin, missing hair, missing goblin heads | Correct skin, hair and head for the morphed race, in your own gear |

## How it works

A player's model is built from a component-data block: race, sex, skin, face, hair style, hair color and facial hair. TrueMorph hooks two client functions:

- `0x5FB200`, which builds a unit's character component. TrueMorph notes which player is being built.
- `0x476B90`, `CCharacterComponent::Init`. While a player is being built, TrueMorph:
  1. applies any look chosen from Lua with `SetUnitCustomization`, then
  2. maps each choice the race doesn't have onto one it does, using `CharSections.dbc`, `CharHairGeosets.dbc` and `CharacterFacialHairStyles.dbc`, read from the client's own MPQ files (so custom races such as Turtle's High Elf and Goblin work). The same out-of-range value always maps to the same replacement, so a character keeps a stable look.

Real characters aren't changed, because their choices are already valid. NPC models and character select aren't touched at all. UI models such as the character panel and dressing room copy the unit's built model, so they show the fixed look too.

## Requirements

- WoW 1.12.1 build 5875. The function addresses are hard-coded for this build.
- A DLL loader that reads `dlls.txt`, such as [VanillaFixes](https://github.com/hannesmann/vanillafixes) or your server's launcher.
- [VanillaHelpers](https://github.com/isfir/VanillaHelpers) to do the race morph itself. TrueMorph only fixes how the morph looks.
- Optional: [VanillaHelpersHelper](https://github.com/medarrow/VanillaHelpersHelper), an addon with a window and `/vhh` slash commands for race morphs, a true Orb of Deception, and `/vhh look` for TrueMorph's looks.

## Install

1. Download `TrueMorph.dll` from the [latest release](https://github.com/medarrow/TrueMorph/releases/latest) and put it in the game folder, next to `WoW.exe`.
2. Add a line `TrueMorph.dll` to `dlls.txt`.
3. Restart the game. A `/reload` isn't enough to load a new DLL.

## Lua API

| Function | What it does |
|---|---|
| `SetUnitCustomization(unit [, skin, face, hairStyle, hairColor, facialHair])` | Chooses an exact look for a player. A `nil` value keeps the character's own choice (still fitted to the race). With no numbers at all, the chosen look is cleared. The model rebuilds right away. |
| `race, sex, skin, face, hairStyle, hairColor, facialHair = GetUnitCustomization(unit)` | What the unit's model is showing. Returns `nil` while the model is being rebuilt, which takes a few frames after a morph. |
| `skins, faces, hairStyles, hairColors, facialHairs = GetCustomizationCounts(race, sex)` | How many of each option a race has (`sex` 0 male, 1 female; faces counted for skin 0, hair colors for style 0). |
| `enabled, fixes, tables = TrueMorphStatus([enabled])` | Turns the automatic fitting on (1) or off (0), and reports how many models it has fixed and how many race/sex tables it loaded. |

Example, after `SetUnitDisplayID("player", 6895)` (goblin female):

```lua
SetUnitCustomization("player", 2, nil, 5, 1)  -- skin 2, own face, hair style 5, hair color 1
SetUnitCustomization("player")                -- back to the automatic look
```

Choices are kept in memory for the session, per character, until cleared.

To do this without Lua, [VanillaHelpersHelper](https://github.com/medarrow/VanillaHelpersHelper) has `/vhh race goblin female`, then `/vhh look 2 - 5 1` (`-` keeps a value, `/vhh look ?` lists how many of each the race has, `/vhh look` clears).

## Building

Needs Visual Studio 2022 with the C++ x86 tools.

```
git clone --recursive https://github.com/medarrow/TrueMorph.git
cd TrueMorph
build.cmd
```

`build.cmd` produces `build\TrueMorph.dll` (32-bit, static runtime). It expects Visual Studio under `D:\Program Files\Microsoft Visual Studio\2022\Community`; change the `vcvars32.bat` path at the top if yours is elsewhere.

## Repository layout

- `src/TrueMorph.cpp`: the DLL.
- `external/minhook`: [MinHook](https://github.com/TsudaKageyu/minhook), as a submodule.
- `re/`: Python scripts (capstone, pefile) used to disassemble `WoW.exe` and find the hook points.
- `tools/Inject.ps1`: loads the DLL into a running client for testing without a restart. Run it from the 32-bit PowerShell, as administrator if the game runs elevated.
- `tools/Gno.ps1`: a test helper for an in-game test harness addon, which sends a Lua command to the client logged in as a given character.

## Status

Prototype. Tested in game on all ten races (female), plus tauren and goblin male. Not yet tested on morphs of other players.

## Credits and license

- Several client addresses, and the overall approach of hooking the client with MinHook, come from [VanillaHelpers](https://github.com/isfir/VanillaHelpers) by isfir.
- [MinHook](https://github.com/TsudaKageyu/minhook) by Tsuda Kageyu, BSD 2-Clause license.

TrueMorph is released under the [MIT license](LICENSE).
