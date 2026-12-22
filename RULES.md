# Permanent Engineering Rules — LibertyCheckpointsIV

These 6 non-negotiable engineering rules were codified directly from real bugs discovered during live testing on GTA IV (1.2.0.59). Every future feature, mission profile, or refactor MUST obey them.

---

## Rule 1 — Verify Everything in Binary & Bytecode (Zero Guessing)
- Every `mission_stage` variable MUST be proven statically: `staticIdx >= 400` (outside shared Rockstar header statics like `static[98]`) AND `REF_SET write count >= switch_cases - 2`.
- Every game offset, vtable slot (e.g. `GtaThread::vfn[3] +0x0C`), and native hash MUST be verified directly against `GTAIV.exe 1.2.0.59`.

## Rule 2 — Always Bind `scrThread::sm_CurrentThread` Before Calling Natives
- Calling RAGE natives (`CREATE_CAR`, `REQUEST_MODEL`, `DO_SCREEN_FADE_OUT`, etc.) while `sm_CurrentThread == NULL` causes instant crashes or silently ignored commands.
- Every hook entry MUST bind `sm_CurrentThread` via an RAII `CurThreadGuard` **before** any native call (including pre-throttle per-frame fade holds).

## Rule 3 — Satisfy All Skipped-Stage Dependencies Before Jumping
- **Models:** Automatically extract all `REQUEST_MODEL` hashes (`PreloadModels`) and wait non-blockingly for `HAS_MODEL_LOADED` before writing `m_pStack[stageIdx]` (prevents `CREATE_CAR`/`CREATE_CHAR` crashes).
- **Teardowns & Dataflow:** Reject stages with MLO/interior teardown natives (`teardown == 0`), high cross-stage static dependencies (`crossDeps <= 1`), or tiny glue blocks (`natives >= 15`).
- **Escort / Convoy / VIP Missions:** Never enable stage-jumping on missions with unmapped mission vehicles or VIP/convoy proximity fail checks (`LEFTVIP`, `CFAIL`, `ABANDON`, `CONVOY`, `ESCAPED`, or `>= 4 CREATE_CAR` + `>= 15 IS_CHAR_DEAD`) unless all required entity handles are explicitly mapped and moved.

## Rule 4 — Strict Scope Isolation (Story Missions Only)
- Repeatable side activities (girlfriend dates, friend hangouts, races, vigilante, drug deliveries) and ambient phone scripts (`jacob3p`, `roman8p`) MUST NEVER trigger stage jumps or loadout/cash rollbacks.
- Require BOTH `GtaThread::m_bMissionScript (+0x9C) == 1` AND an explicit verified non-repeatable Story Mission config (`mc != nullptr`) for all checkpoint and retry actions.

## Rule 5 — True Checkpoint Rollback Parity
A checkpoint must accurately roll back everything modified after it:
- **Weapons:** `REMOVE_ALL_CHAR_WEAPONS` first, then restore exact 8 slots + ammo + `SET_CURRENT_CHAR_WEAPON`.
- **Cash:** Exact bidirectional rollback via `STORE_SCORE` / `ADD_SCORE` (refunds hospital fees and undoes post-checkpoint cash changes).
- **Allies:** Track alive vs. dead at checkpoint (`IS_CHAR_DEAD`); `DELETE_CHAR` dead allies on retry (so dead characters never reappear), warp alive allies + seat them as passengers if in a car, and restore their outfits + mission health/armor.
- **Player & World:** Restore outfits/masks/bags (11 components), vehicle model + heading + all 4 paint colors, peak wanted level (re-applied after settle), time of day, weather, and inter-mod audio sync (`LibertyCheckpointAudioIPC`).

## Rule 6 — Runtime Fail-Safe Circuit Breakers & Smooth Transitions
- **Never guess "Mission Passed" from stage numbers** (passed story missions never retry; failing in `FinalStage` must still retry cleanly).
- **6-Second Instant-Fail Circuit Breaker:** If a mission fails within `< 6s` of a stage jump, automatically clear that stage checkpoint so the next Retry starts cleanly from Stage 0 (zero infinite "Try Again" loops).
- **Clean Screen Fades:** Check `IS_SCREEN_FADED_OUT()` before calling `DO_SCREEN_FADE_OUT(0)` (never reset fade alpha every frame); hold black `450ms` after teleport for physics settle before a smooth `1500ms` fade-in; auto-clear top-left HUD notifications after `3.5s`.
- **Automated Regression Tests:** Every bug fix must add a deterministic unit test in `tests/test_checkpoint_core.cpp` and pass with `/W4` and 0 warnings.
