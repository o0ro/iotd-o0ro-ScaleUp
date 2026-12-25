# ScaleUp (scaleup.dll) – Changelog

Quality-of-life mod for "The I of the Dragon" (no cheats). Menu as EmberSight panel "SCALEUP".
## v0.16 – 2026-12-25
- Less work per frame: all 256 keys were asked from Windows in every frame, now only while a key is being assigned.

## v0.15 – 2026-12-25
Not tested in the game yet.
- Fixed: the search for enemy names (v0.14), compass and elite enemies caused about nine slow frames per second in areas with many
  objects. Memory checks are now remembered per page, and the search for names runs less often.
- Compass: sliders HORIZONTAL and VERTICAL for the position, larger area to grab it with the mouse, yellow frame while the tab is open.

## v0.14 – 2026-12-25
Not tested in the game yet.
- Enemy names in the game: name, level and HP bar above the enemy in front of the dragon, or for 5 s above the enemy hit last.
  Switch NAMES IN GAME in the tab BESTIARY, on by default. `[Bestiary] EnemyNames`.
- Bestiary: button LAST SEEN opens the entry of the enemy named last.
- Fixed: compass, buff and bounty display, elite marker now disappear when the HUD is hidden with the graphics mod (HUD key,
  photo mode). Compass, elite marker and enemy names are also hidden by HUD OFF in the EmberSight hub.

## v0.13 – 2026-12-25
Not tested in the game yet.
- Autosave (tab EXTRA): saves every 5 to 30 minutes of play time into 1 to 5 rotating files `Saves\ScaleUp Auto 1.sav` to
  `5.sav`, with preview picture. Waits during a fight (until 10 s after the last hit, 3 minutes at most), during dialogs and
  below 25 % health; not in the tutorial, in network games, while transformed or as JetMan. Button SAVE NOW. Off by default.
  `[Autosave] AutosaveInterval, AutosaveSlots, Last`.
- New tab COMPASS: compass bar at the top or bottom of the screen with town and building site, lairs, items and mission
  targets, with distance to the nearest target in view direction. Shows only places already uncovered on the minimap, except
  mission targets. Each group can be switched off, size and place can be set, the bar can be dragged while the menu is open.
  On by default. `[Compass]`.
- New tab SPELLS: four spell sets per dragon type (save the current spell slots, load them by button or key) and the game's
  own description of every spell with its values. `[SpellSets]`.
- New tab BESTIARY: monsters, humans and lairs with health, damage, speed, resistances, XP value and what a lair produces,
  read from the running game.
- Elite enemies (tab DIFFICULTY): 2 to 35 % of the monsters are elites with more health (x2 / x3 / x5), damage, speed and XP,
  marked in the game with name and health bar; they count as star enemies and three times for the bounty. Locked in network
  games, off by default. `[Elite] EliteChance, EliteStrength, EliteMarker`.
- Tabs saved by older versions are converted once (`[Overlay] TabOrder=3`).

## v0.12 – 2026-12-25
- Network game guard: while a network game runs (host or client), enemy values (HP, attack speed, move speed, regeneration),
  invasions, new lairs despite town and lair speed are locked and the game values apply; they would only change the world on
  one PC. The settings stay saved and apply again in single player. Damage to player, XP for kills, bounty and all functions
  for the own dragon keep working. `[Network] Guard=0` in scaleup.ini switches the guard off.

## v0.11 – 2026-12-03
- Mission texts are no longer part of the source (src\mistext.h removed): ScaleUp reads them on first use from the
  game's own Data\Scripts\English\MainMission.dsc (log line "Missionstexte: n von 48"). Without the file the page shows a notice.

## v0.10 – 2026-12-03
- Buff and bounty display are hidden while dragon_gfx hides the game HUD (HUD key, photo mode; export DG_HudHidden,
  dragon_gfx v1.25+). The example window while moving stays visible.

## v0.09 – 2026-12-03
- Tab BUFFS: button MOVE WINDOW shows an example buff window (also without active buffs) while the menu is open;
  the buff window can be dragged with the mouse, the free position is saved ([Buffs] X/Y). < > switch back to fixed places.

## v0.08 – 2026-12-03
- SHOW ALL MISSIONS: missions are clickable and open a page with the full mission text (from MainMission.dsc,
  embedded as src\mistext.h), area, rewards and optional goals; < > go to the previous/next mission, BACK returns to the list.

## v0.07 – 2026-12-02
- Tab WORLD renamed to MISSION: shows the recognised mission (number + name) with its description and target area,
  a field EXTRA GOALS AND REWARDS for the current mission and a button SHOW ALL MISSIONS (list of all 48 missions with
  area, rewards and optional goals; done = grey, current = green; 6 per page).
- Data from Data\Scripts\English\MainMission.dsc. The game has no real bonus system: "extra" means optional goals
  and conditional rewards (e.g. caravan survivors, Star of Health / Kindjal).

## v0.06 – 2026-12-02
- Bounty display can be dragged with the mouse while the ScaleUp menu (EmberSight overlay mouse) is open; the free position is saved ([Bounty] X/Y in 1/1000 of the screen). The < > buttons switch back to the fixed positions.

## v0.05 – 2026-12-02
- Bounty display: own position (6 places, default opposite of the buff display) and size 40–150 % (default 80 %), [Bounty] Position/Size.
- STAR ENEMIES challenge lowered to 1/2/3 (star enemies are rare).

## v0.04 – 2026-12-02
- New tab BOUNTY: reward strength OFF/LOW/NORMAL/HIGH ([Bounty] Strength, default NORMAL).
  - Bounty stages: kill 25 enemies (+15 per stage, max. 150) -> skill points (strength + 1) and XP (scales with the dragon's level).
  - Three challenges at a time, one of each kind with a random level and reward (XP, skill points or crystals):
    COMBO (3 kills in 10 s / 5 in 15 s / 8 in 20 s), NO HIT (5/10/20 kills without taking damage), STAR ENEMIES (3/6/12 enemies with a star).
    A done challenge is replaced by a new one; NEW rerolls one; RESET starts over.
  - Optional in-game display of the progress (opposite side of the buff display) with a message when something is done.
  - Uses the existing kill and damage hooks only; progress is saved in scaleup.ini [Bounty].
- Tab order: DBG moves behind BOUNTY (one-time migration, [Overlay] TabOrder=2).

## v0.03 – 2026-12-02
- Runs together with the Roar Trainer (v0.79 or newer, which no longer has these functions): no passive mode any more.
- Shared call places 0x41619C (souls) and 0x43CA9D (damage) are chained with the trainer in any load order; all other hooks still check the original bytes.

## v0.02 – 2026-12-02
- Removed tab SPELLS (reserve frames switch, hook 0x4F11DE) and "build lair type here": both stay in the Roar Trainer.
  "New lairs despite town" and lair speed stay in ScaleUp.
- Tab indices: old SPELLS -> DRAGON, EXTRA/DBG move up one (one-time migration, [Overlay] TabOrder=1); old [Spells] section removed.


## v0.01 – 2026-12-02
- First version. Functions taken over from the Roar Trainer v0.78 (roar.c unchanged):
  - DRAGON: no altitude limit (status display).
  - TARGET: auto target mode, range, near radius, view angle, min. distance (hook 0x42BDC5).
  - DIFFICULTY: presets Easy/Normal/Hard/Nightmare; damage to player (hook 0x43CA9D); enemy HP, attack speed,
    move speed, regeneration (all enemies, also new); XP for kills 25–1000 % (hook 0x4463F8); start invasion in the
    current area (small/medium/big) + time left; lairs despite town (byte 0x518DE6), build lair type here, lair speed x1–x10.
  - KEYS: keymapper (spells/weapons, dinput8 SetActionMap), menu key (EmberSight single mode, default F11), repair controls
    (only on request, INI DIRepair default 0).
  - BUFFS: buff display (on/off, position, size).
  - WORLD: current mission (text + target area, read only).
  - SPELLS: reserve frames switch (hook 0x4F11DE).
  - EXTRA: profiles 1–4 (all ScaleUp settings), statistics (kills, souls, soul energy, play time; hooks 0x41619C,
    0x61D2D4/0x446737).
  - Debug page (header DBG): detail log, hook status.
- Loading: EXE import "OLEAUT32.dll" -> "scaleup.dll" (Mod Patcher entry "scaleup"); ordinal 6 forwarded to oleaut32.SysFreeString.
- If roar.dll is loaded, ScaleUp stays passive (no hooks, no game writes; panel shows a notice). Every hook checks the
  original bytes first and stays off if they differ.
- Files: scaleup-mod\scaleup.ini, scaleup.log.
