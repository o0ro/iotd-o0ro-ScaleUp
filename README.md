# ScaleUp – Quality of life mod for The I of the Dragon

Quality of life mod (`scaleup.dll`) for **The I of the Dragon** – **no cheats**: adjustable difficulty (enemy strength, XP, invasions, lairs), bounty stages and challenges, auto target settings, key mapper, movable buff display, no altitude limit, full mission texts and statistics. Press **F11** in game to open the menu (key can be changed).

![ScaleUp](screenshots/banner.jpg)

These functions were part of the [ROAR Trainer](https://github.com/o0ro/iotd-o0ro-ROAR-Trainer) up to v0.78. ScaleUp has them on its own, so you can use them without the cheats – or together with the trainer (v0.79 or newer).

## Contents
- [Requirements](#requirements) · [Installation](#installation) · [Usage](#usage)
- [Functions](#functions)
  - [DRAGON](#dragon) – status, no altitude limit
  - [TARGET](#target) – auto target mode and range
  - [DIFFICULTY](#difficulty) – [Presets and sliders](#presets-and-sliders) · [Elite enemies](#elite-enemies) · [Invasion](#invasion) · [Lairs](#lairs)
  - [KEYS](#keys) – menu key, key mapper, repair controls
  - [BUFFS](#buffs) – [buff display](#buff-display), move it with the mouse
  - [MISSION](#mission) – current mission, [all 48 missions with full text](#mission-list)
  - [EXTRA](#extra) – profiles, statistics, autosave
  - [BOUNTY](#bounty) – bounty stages, challenges, progress display
  - [COMPASS](#compass) – compass bar with towns, lairs, items and mission targets
  - [SPELLS](#spells) – spell sets, spell descriptions
  - [BESTIARY](#bestiary) – enemy values, enemy names in game
  - [Debug page](#debug-page-dbg) · [Network games](#network-games)
- [Files](#files) · [How it is loaded](#how-it-is-loaded)
- [Build](#build) · [Changelog](#changelog) · [License](#license)

## Requirements
- **The I of the Dragon – English Steam version.** Other versions are not supported.
- **[o0ro Modpatcher](https://github.com/o0ro/iotd-o0ro-Modpatcher) – required for installation.** It patches the game EXE so the mod is loaded, and ships **EmberSight**, the shared overlay that draws the menu.
- Works together with the [ROAR Trainer](https://github.com/o0ro/iotd-o0ro-ROAR-Trainer) (v0.79 or newer), [Dragon GFX](https://github.com/o0ro/iotd-o0ro-Dragon-GFX) and [NetWing](https://github.com/o0ro/iotd-o0ro-NetWing).

## Installation
1. Extract the release ZIP (`scaleup.dll`) into the game folder.
2. Run the **o0ro Modpatcher** and enable **ScaleUp** (it makes the game load `scaleup.dll` instead of `OLEAUT32.dll`; EmberSight is enabled with it).
3. Start the game and press **F11**. On the first start ScaleUp creates the folder `scaleup-mod` with `scaleup.ini` (settings) and `scaleup.log`.

The Modpatcher makes a backup of `TheIOfTheDragon.exe` before every change.

## Usage
- **F11** opens and closes the menu (changeable in the KEYS tab).
- Drag the header to move the window. Header buttons: **DE / EN** (language), **ZOOM − / +** (size), **DBG** (debug page). Language, zoom and position are shared with the other mods (`embersight-mod/embersight.ini`).
- All settings are saved in `scaleup.ini` and restored on the next start.
- With an older ROAR Trainer (before v0.79) the functions that use the same game code stay off; the menu and the log say which.

## Functions

### DRAGON
| Function | Description |
|---|---|
| Status | Level, XP, HP, stamina and food of your dragon |
| No altitude limit | Fly higher than the game allows; shows current height, target height and maximum |

| Menu | No altitude limit in game |
|---|---|
| <img src="screenshots/scaleup_menu_dragon.png" width="400"> | ![](screenshots/scaleup_no-height-limit.jpg) |

### TARGET
| Function | Description |
|---|---|
| Auto target | Picks the target with the game's target key. Modes: standard (view direction), nearest first, farthest first, strongest (most HP), weakest (least HP) |
| Range, near radius, view angle, min. distance | Fine-tune which enemies the auto target picks (or leave at game default) |

<p align="center"><img src="screenshots/scaleup_menu_target.png" width="500" alt="TARGET tab"></p>

### DIFFICULTY
Global settings for all enemies. They apply to every enemy (not your own side, no civilians), also to newly spawned ones; values changed by buffs are kept.

<p align="center"><img src="screenshots/scaleup_menu_difficulty.png" width="500" alt="DIFFICULTY tab"></p>

#### Presets and sliders
| Function | Description |
|---|---|
| Presets | EASY, NORMAL, HARD, NIGHTMARE |
| Damage to the player | 25 – 1000 % |
| Enemy hit points | 25 – 1000 % (current HP are scaled with the maximum) |
| Attack speed | 25 – 1000 % |
| Move speed | 25 – 1000 % |
| Regeneration | 25 – 1000 % |
| XP for kills | 25 – 1000 % |

#### Elite enemies
2 to 35 % of the monsters become elites with more health (x2 / x3 / x5), damage, speed and XP, marked in game with name and health bar. They count as star enemies and three times for the bounty. Off by default, locked in network games. `[Elite] EliteChance, EliteStrength, EliteMarker`.

<p align="center"><img src="screenshots/scaleup_menu_difficulty-elite.png" width="500" alt="DIFFICULTY tab with elite enemies"></p>

#### Invasion
| Function | Description |
|---|---|
| Small / medium / big | Starts an invasion in the current area now; the monsters come from the lairs of a neighbouring area |
| Next invasion | Shows when the next invasion of each size is due and about how many monsters it brings |

#### Lairs
| Function | Description |
|---|---|
| New lairs despite town | A living town normally stops new lairs in its whole area – this switch lifts that block |
| Lair speed | ×1 – ×10: build time, production time and respawn delay of all lair types |

### KEYS
| Function | Description |
|---|---|
| Menu key | Change the key that opens ScaleUp (default **F11**) |
| Key mapper | Remap weapon and spell keys; a key that is already in use gets swapped (green = remapped). Reset single keys or all |
| Repair controls | Restores the game's default key bindings (only when you press it) |

<p align="center"><img src="screenshots/scaleup_menu_keys.png" width="500" alt="KEYS tab"></p>

### BUFFS
| Function | Description |
|---|---|
| Buff display | Shows the remaining time of your buffs and debuffs in game with a bar; on / off, size. Hidden while Dragon GFX hides the HUD (HUD key, photo mode) |
| Position | Six fixed places (< >), or **MOVE WINDOW**: shows an example buff window (also without active buffs) that you drag with the mouse; the free position is saved |

<p align="center"><img src="screenshots/scaleup_menu_buffs.png" width="500" alt="BUFFS tab"></p>

#### Buff display
| Moving the buff window (example buffs, top left) | Buff display in game (middle left) |
|---|---|
| ![](screenshots/scaleup_buff-display-move.jpg) | ![](screenshots/scaleup_buff_display.jpg) |

### MISSION
| Function | Description |
|---|---|
| Current mission | Number, name, description and target area of the recognised mission. The mission texts are read from the game's own `Data/Scripts/English/MainMission.dsc` (nothing from the game is included in the mod) |
| Extra goals and rewards | Optional goals and conditional rewards of the current mission (the game has no real bonus system – e.g. caravan survivors) |
| Show all missions | List of all 48 missions (6 per page): area, rewards and optional goals; done = grey, current = green |
| Mission text | Click a mission: full mission text from the game's script, area, rewards and optional goals; < > previous / next, BACK to the list |

<p align="center"><img src="screenshots/scaleup_menu_mission.png" width="500" alt="MISSION tab"></p>

#### Mission list
| All missions | Mission text |
|---|---|
| ![](screenshots/scaleup_menu_mission-list.png) | ![](screenshots/scaleup_menu_mission-text-1.png) |

<details>
<summary>Another mission text (caravan escort)</summary>

<p align="center"><img src="screenshots/scaleup_menu_mission-text-2.png" width="500"></p>

</details>

### EXTRA
| Function | Description |
|---|---|
| Profiles 1–4 | Save and load all ScaleUp settings. Names can be set in `scaleup.ini` (`[Profile1..4] Name=`) |
| Statistics | Kills by the dragon, souls delivered, soul energy and play time – per session and total; reset button |
| Autosave | Saves every 5 to 30 minutes of play time into 1 to 5 rotating files `Saves\ScaleUp Auto 1.sav` … `5.sav`, with preview picture. Waits during a fight, dialogs and below 25 % health; not in the tutorial, in network games, while transformed or as JetMan. **SAVE NOW** button. Off by default |

<p align="center"><img src="screenshots/scaleup_menu_extra.png" width="500" alt="EXTRA tab"></p>

### BOUNTY
Extra rewards for fighting – optional, no cheat: you earn them by playing.

| Function | Description |
|---|---|
| Reward strength | OFF, LOW, NORMAL (default), HIGH |
| Bounty stages | Kill 25 enemies (+15 per stage, max. 150) → skill points and XP (grows with the dragon's level) |
| Challenges | Three at a time, one of each kind, with random level and reward (XP, skill points or crystals): **COMBO** (3 kills in 10 s / 5 in 15 s / 8 in 20 s), **NO HIT** (5 / 10 / 20 kills without taking damage), **STAR ENEMIES** (1 / 2 / 3 enemies with a star). A done challenge is replaced; **NEW** rerolls one, **RESET** starts over |
| Progress display | Optional in game, with a message when something is done; six fixed places or dragged freely with the mouse while the menu is open; size 40 – 150 %. Hidden while Dragon GFX hides the HUD |

<p align="center"><img src="screenshots/scaleup_menu_bounty.png" width="500" alt="BOUNTY tab"></p>

### COMPASS
Compass bar at the top or bottom of the screen with town and building site, lairs, items and mission targets, and the distance to the nearest target in view direction. Shows only places already uncovered on the minimap, except mission targets. Each group can be switched off; size and position can be set with sliders or by dragging the bar while the menu is open. On by default. Hidden while Dragon GFX hides the HUD.

<p align="center"><img src="screenshots/scaleup_menu_compass.png" width="500" alt="COMPASS tab"></p>

### SPELLS
| Function | Description |
|---|---|
| Spell sets | Four sets per dragon type: save the current spell slots, load them by button or key |
| Spell descriptions | The game's own description of every spell with its values |

<p align="center"><img src="screenshots/scaleup_menu_spells.png" width="500" alt="SPELLS tab"></p>

### BESTIARY
| Function | Description |
|---|---|
| Bestiary | Monsters, humans and lairs with health, damage, speed, resistances, XP value and what a lair produces, read from the running game. **LAST SEEN** opens the entry of the enemy named last |
| Names in game | Name, level and HP bar above the enemy in front of the dragon, or for 5 s above the enemy hit last. On by default. `[Bestiary] EnemyNames` |

<p align="center"><img src="screenshots/scaleup_menu_bestiary.png" width="500" alt="BESTIARY tab"></p>

### Network games
While a network game runs ([NetWing](https://github.com/o0ro/iotd-o0ro-NetWing), host or client), enemy values (HP, attack speed, move speed, regeneration), invasions, new lairs despite town, lair speed and elite enemies are locked and the game values apply, since they would change the world on one PC only. The settings stay saved and apply again in single player. Damage to the player, XP for kills, bounty and all functions for the own dragon keep working. `[Network] Guard=0` in `scaleup.ini` switches the guard off.

### Debug page (DBG)
Detailed log in `scaleup.log` and the status of every hook (active / off and why). Off by default; version, hooks and errors are always logged.

## Files
| File | Purpose |
|---|---|
| `scaleup.dll` | The mod (game folder) |
| `scaleup-mod/scaleup.ini` | Settings (created by the mod): `[ScaleUp]` (Key = virtual key code, 122 = F11), `[Overlay]`, `[Dragon]`, `[AutoTarget]`, `[Buffs]`, `[Bounty]`, `[Difficulty]`, `[Keys]`, `[Elite]`, `[Autosave]`, `[Compass]`, `[SpellSets]`, `[Bestiary]`, `[Network]`, `[Profile1..4]`, `[Statistics]`, `[Debug]` |
| `scaleup-mod/scaleup.log` | Log |

### How it is loaded
`OLEAUT32.dll` is not removed. The game only uses one function of it (`SysFreeString`), which `scaleup.dll` forwards to the real one:

```
Original:  TheIOfTheDragon.exe -> OLEAUT32.dll
Modded:    TheIOfTheDragon.exe -> scaleup.dll -> oleaut32.dll
```

All changes to the game are made in memory only. Every hook checks the original game code first and stays off if it is different. The two places that the ROAR Trainer also uses (damage and souls) are chained, so both mods work in any load order.

## Build

Requires LLVM (clang + lld) and a Bash shell (e.g. Git Bash):

```sh
cd src
MSYS_NO_PATHCONV=1 PATH="$PATH:/c/Program Files/LLVM/bin" sh build.sh
```

Output: `src/out/scaleup.dll` → copy it into the game folder. `src/embersight.h` is a copy of the EmberSight header from the [Modpatcher](https://github.com/o0ro/iotd-o0ro-Modpatcher) repository.

## Changelog

See [CHANGELOG.md](CHANGELOG.md).

## License

© 2026 [**o0ro**](https://github.com/o0ro) – [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/)

- You may share and modify this work **with credit to [o0ro](https://github.com/o0ro)** and a link to this repository.
- **No commercial use.**
- Modified versions must use the same license.

"The I of the Dragon" and all game files belong to their respective owners. This repository contains no original game files.
