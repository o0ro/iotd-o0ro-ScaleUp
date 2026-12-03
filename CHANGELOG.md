# ScaleUp (scaleup.dll) – Changelog

Quality-of-life mod for "The I of the Dragon" (no cheats). Menu as EmberSight panel "SCALEUP".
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
