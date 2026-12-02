# ScaleUp (scaleup.dll) – Changelog

Quality-of-life mod for "The I of the Dragon" (no cheats). Menu as EmberSight panel "SCALEUP".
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
