# RAGE Engine `GtaThread` / `scrThread` Internals (GTA IV 1.2.0.59)

Verified directly against `GTAIV.exe` (Complete Edition `1.2.0.59`, ImageBase `0x00400000`).

## 1. `GtaThread` / `rage::scrThread` Layout
- **vtable:** `0x00EB3CCC`
  - `vfn[0]` (`+0x00`): `0x00B81850` — scalar deleting destructor
  - `vfn[1]` (`+0x04`): `0x0086EB90` — `scrThread::Reset`
  - `vfn[2]` (`+0x08`): `0x0086D0A0` — `scrThread::Run`
  - `vfn[3]` (`+0x0C`): `0x00B82830` — `GtaThread::Tick` (hooked by `LibertyCheckpointsIV`)
  - `vfn[4]` (`+0x10`): `0x00B81B90` — `GtaThread::Kill` (detaches `CGameScriptHandler` via `0x012BD0C4`)
- **Constructor:** `0x00B81810` (calls `scrThread::scrThread` `0x0086CF00` + `GtaThread::Reset` `0x00B81B20`)

| Offset | Type | Field | Notes |
| :---: | :--- | :--- | :--- |
| `+0x00` | `uintptr_t` | `vtable` | `0x00EB3CCC` |
| `+0x04` | `uint32_t` | `m_Context.m_ThreadId` | Unique running thread ID |
| `+0x08` | `uint32_t` | `m_Context.m_ScriptHash` | JOAAT script name hash |
| `+0x0C` | `uint32_t` | `m_Context.m_State` | `0 = RUNNING`, `1 = BLOCKED`, `2 = KILLED` |
| `+0x10` | `uint32_t` | `m_Context.m_ProgramCounter` | Live `.sco` bytecode instruction pointer (IP) |
| `+0x14` | `uint32_t` | `m_Context.m_FramePointer` | Current call frame pointer |
| `+0x18` | `uint32_t` | `m_Context.m_StackPointer` | Current VM stack pointer |
| `+0x1C` | `uint32_t` | `m_Context.m_TimerA` | Script timer A |
| `+0x20` | `uint32_t` | `m_Context.m_TimerB` | Script timer B |
| `+0x24` | `uint32_t` | `m_Context.m_WaitTime` | Remaining `WAIT()` ms |
| `+0x58` | `uint32_t*` | `m_pStack` | Script static/stack buffer (`m_pStack[staticIdx]`) |
| `+0x70` | `char[24]` | `m_szProgramName` | Null-terminated script name (e.g. `"packie3"`) |
| `+0x88` | `uint32_t` | `m_nThisScriptId` | Internal script ID |
| `+0x9C` | `uint8_t` | `m_bMissionScript` | `1` for mission scripts |
| `+0x9D` | `uint8_t` | `m_bSafeForNetworkGame` | Network safety flag |
| `+0xA8` | `uintptr_t` | `m_pHandler` | `CGameScriptHandler*` (owns mission `CScriptResource` list) |

## 2. Verified Global Singletons (`1.2.0.59`)
| Address | Symbol | Purpose |
| :---: | :--- | :--- |
| `0x01B4AF04` | `scrThread::sm_Threads.m_Elements` | Active script thread pointer array |
| `0x01B4AF08` | `scrThread::sm_Threads.m_Count` | Active script thread count (`uint16_t`) |
| `0x01BB54DC` | `scrThread::sm_CurrentThread` | Currently executing `scrThread*` (MUST be bound before calling natives) |
| `0x018B9B3C` | `scrProgram::sm_Globals` | Base pointer of GTA IV script globals (`global[116]=hideCellphone`, `global[117]=disableCellphone`) |
| `0x012BD0C4` | `CTheScripts::m_pScriptHandlerMgr` | Script handler manager (`vfn[1]` = `DetachThread` called in `GtaThread::Kill`) |
| `0x0086E820` | `scrThread::RegisterCommand` | Native registration function (used to resolve all 63 natives dynamically) |
| `0x0086D16E` | `scrThread::Run` jump table (`0x0086E38C`) | RAGE SCO VM opcode dispatcher (`0x00..0x4D`) |
