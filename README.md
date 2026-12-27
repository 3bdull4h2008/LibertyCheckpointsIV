# LibertyCheckpointsIV (`v0.4.2-alpha`)

> [!WARNING]
> **ALPHA BUILD — Heavy Active Development:** This mod is in active **Alpha** with a lot of deep RAGE engine work still underway (multi-version `1.0.4.0 / 1.0.7.0 / 1.0.8.0` support, `scrThread` / `CGameScriptHandler` resource tracking, and mission-by-mission fixes). Currently built for **GTA IV: The Complete Edition (`1.2.0.59`)** only. (v4.1)

**True GTA V-style Mid-Mission Stage Checkpoints for Grand Theft Auto IV: The Complete Edition (1.2.0.59)** — engineered to preserve 100% of GTA IV's authentic identity.

> **Active Development Note:** This mod is part of a 3-mod GTA IV immersion suite (**LibertyCheckpointsIV**, **CutsceneScoreIV**, and **LibertyLiveAudio**). All three work 100% standalone or automatically sync together, and **all three are actively receiving ongoing fixes, edge-case hardening, and mission-by-mission refinements**. See [RULES.md](RULES.md) for our permanent engineering standards.

## Features
- **100% Authentic GTA IV Identity:** No GTA V fail screen or intrusive menus. Integrates directly with **Niko's native Phone Retry SMS** — tap **Yes** on the phone after failing a mission to resume directly from your last checkpoint stage!
- **91 Audited Story Missions:** Covers the entire GTA IV campaign (`packie3` *Three Leaf Clover*, `ray3` *Museum Piece*, `elizabeta2` *The Snow Storm*, `finale2` *Out of Commission*, and 87 more), automatically audited via Static Def-Use & Teardown bytecode analysis (`tools/audit_all_story_missions.py`).
- **Automatic Model Preloading:** Preloads skipped-stage vehicles & peds (`REQUEST_MODEL` / `HAS_MODEL_LOADED`) before jumping stages so `CREATE_CAR` / `CREATE_CHAR` never crashes.
- **Full Logical State Restore:** Restores your exact **Weapons & Ammo (all 8 slots)**, **Vehicle**, **Time of Day**, **Wanted Level**, **Mission Allies**, and **Health/Armor**.
- **Configurable INI Refill Options:** Optionally refill full Health (`RefillHealthOnRetry = 1`) or full Armor (`RefillArmorOnRetry = 1`) on every retry.
- **Native Top-Left HUD Notifications:** Uses GTA IV's own `CHud::SetHelpMessage` (`Checkpoint reached.` / `Checkpoint restored.`) with the authentic notification sound and clean 3.5-second auto-clear.
- **Seamless Audio Mod Sync:** Coordinates with `CutsceneScoreIV` and `LibertyLiveAudio` via shared IPC (`LibertyCheckpointAudio.h`) so custom mission scores (such as the Bank Heist theme) resume seamlessly on retry instead of generic wanted music.
- **Zero Game File Modifications:** Runs purely as a lightweight C++ `.asi` plugin via Ultimate ASI Loader / FusionFix.

## Requirements
- **Grand Theft Auto IV: The Complete Edition (`1.2.0.59`)**
- **Ultimate ASI Loader** (`dinput8.dll`) — already included with **FusionFix**

## Installation
1. Copy `plugins/LibertyCheckpointsIV.asi` and `plugins/LibertyCheckpointsIV.ini` into your GTA IV `plugins/` folder (e.g. `Grand Theft Auto IV\GTAIV\plugins\`).
2. Launch the game and play normally!

## Controls & Hotkeys (Configurable in `LibertyCheckpointsIV.ini`)
- **Phone Retry SMS (`Yes`):** Automatically resumes from your last saved checkpoint stage.
- **Hold `SHIFT` while accepting Retry (or press `F7`):** Clears the checkpoint and restarts the mission from the very beginning (`Stage 0`).
- **`F8`:** Hot-reload `LibertyCheckpointsIV.ini` in-game without restarting.

## Building from Source
Requires Visual Studio 2022 Build Tools (x86 C++17):
```bat
build.bat
```
Compiles `build\LibertyCheckpointsIV.asi` with `/W4` (zero warnings) and runs the full C++ unit test suite (`tests\test_checkpoint_core.cpp`).
