#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "CheckpointCore.h"
#include "LibertyCheckpointAudio.h"

namespace
{
    // =========================================================================
    // GTA IV 1.2.0.59 Native Call Context & VM Definitions
    // =========================================================================
    struct scrNativeCallContext
    {
        void* m_pReturn;
        uint32_t m_nArgCount;
        void* m_pArgs;
        uint32_t m_nDataCount;
    };

    using NativeHandler = void(__cdecl*)(scrNativeCallContext*);
    using GtaThreadRunFn = uint32_t(__thiscall*)(void* self, uint32_t opsToExecute);
    using SetHelpMessageFn = void(__thiscall*)(
        void* hudHelpBox,
        const wchar_t* pText,
        const wchar_t* pSub1,
        uint32_t bPlaySound,
        uint32_t u3, uint32_t u4,
        const wchar_t* pSub2,
        uint32_t u6, uint32_t u7, uint32_t u8, uint32_t u9,
        uint32_t bForever,
        uint32_t u11, uint32_t u12, int32_t u13);

    // Verified GTA IV 1.2.0.59 Native Hashes
    constexpr uint32_t kNative_GET_PLAYER_ID                = 0x62E319C6u;
    constexpr uint32_t kNative_GET_PLAYER_CHAR              = 0x511454A9u;
    constexpr uint32_t kNative_SET_CHAR_COORDINATES         = 0x689D0F5Fu;
    constexpr uint32_t kNative_REQUEST_COLLISION_AT_POSN    = 0x12ED0BC9u;
    constexpr uint32_t kNative_LOAD_SCENE                   = 0x39F62BFBu;
    constexpr uint32_t kNative_DO_SCREEN_FADE_OUT           = 0x65DE621Cu;
    constexpr uint32_t kNative_DO_SCREEN_FADE_IN            = 0x04D72200u;
    constexpr uint32_t kNative_IS_SCREEN_FADED_OUT          = 0x59EE3A11u;
    constexpr uint32_t kNative_CLEAR_HELP                   = 0x07244253u;
    constexpr uint32_t kNative_CLEAR_PRINTS                 = 0x216CB1C5u;
    constexpr uint32_t kNative_GET_CHAR_DRAWABLE_VARIATION  = 0x1A1A6D83u;
    constexpr uint32_t kNative_GET_CHAR_TEXTURE_VARIATION   = 0x3A7B78C5u;
    constexpr uint32_t kNative_SET_CHAR_COMPONENT_VARIATION = 0x71A52973u;
    constexpr uint32_t kNative_DOES_CHAR_EXIST              = 0x46531797u;
    constexpr uint32_t kNative_IS_CHAR_DEAD                 = 0x6A6B4F18u;
    constexpr uint32_t kNative_DELETE_CHAR                  = 0x0E3B49BFu;
    constexpr uint32_t kNative_STORE_SCORE                  = 0x1E203014u;
    constexpr uint32_t kNative_ADD_SCORE                    = 0x537379A8u;
    constexpr uint32_t kNative_GET_CURRENT_CHAR_WEAPON      = 0x5AB8289Fu;
    constexpr uint32_t kNative_SET_CURRENT_CHAR_WEAPON      = 0x6CF44DD6u;
    constexpr uint32_t kNative_WARP_CHAR_INTO_CAR_PASSENGER = 0x172376FEu;
    constexpr uint32_t kNative_CLEAR_CHAR_TASKS_IMMEDIATELY = 0x3C116620u;
    constexpr uint32_t kNative_SET_CHAR_HEALTH              = 0x575E2880u;
    constexpr uint32_t kNative_GET_CHAR_HEALTH              = 0x4B6C2256u;
    constexpr uint32_t kNative_ADD_ARMOUR_TO_CHAR           = 0x1C623537u;
    constexpr uint32_t kNative_GET_CHAR_ARMOUR              = 0x3C756E54u;
    constexpr uint32_t kNative_ALTER_WANTED_LEVEL           = 0x60C80EC9u;
    constexpr uint32_t kNative_APPLY_WANTED_LEVEL_NOW       = 0x705A6ED9u;
    constexpr uint32_t kNative_GET_CHAR_WEAPON_IN_SLOT      = 0x74EC7580u;
    constexpr uint32_t kNative_GIVE_WEAPON_TO_CHAR          = 0x03E90416u;
    constexpr uint32_t kNative_REMOVE_ALL_CHAR_WEAPONS      = 0x6BA520F0u;
    constexpr uint32_t kNative_GET_TIME_OF_DAY              = 0x384B3876u;
    constexpr uint32_t kNative_SET_TIME_OF_DAY              = 0x52100540u;
    constexpr uint32_t kNative_GET_CURRENT_WEATHER          = 0x27E421EAu;
    constexpr uint32_t kNative_FORCE_WEATHER_NOW            = 0x63737D31u;
    constexpr uint32_t kNative_IS_CHAR_IN_ANY_CAR           = 0x71184DA3u;
    constexpr uint32_t kNative_STORE_CAR_CHAR_IS_IN_NO_SAVE = 0x21CC647Fu;
    constexpr uint32_t kNative_GET_CAR_MODEL                = 0x5FF84497u;
    constexpr uint32_t kNative_GET_CAR_COLOURS              = 0x6CAC3D62u;
    constexpr uint32_t kNative_CHANGE_CAR_COLOUR            = 0x06441EAFu;
    constexpr uint32_t kNative_GET_EXTRA_CAR_COLOURS        = 0x25B87BCAu;
    constexpr uint32_t kNative_SET_EXTRA_CAR_COLOURS        = 0x6CB14354u;
    constexpr uint32_t kNative_REQUEST_MODEL                = 0x502B5185u;
    constexpr uint32_t kNative_HAS_MODEL_LOADED             = 0x4E61480Au;
    constexpr uint32_t kNative_CREATE_CAR                   = 0x2F1D6843u;
    constexpr uint32_t kNative_SET_CAR_HEADING              = 0x75E40528u;
    constexpr uint32_t kNative_WARP_CHAR_INTO_CAR           = 0x73D3504Au;
    constexpr uint32_t kNative_SET_PLAYER_CONTROL           = 0x1A6203EAu;
    constexpr uint32_t kNative_ACTIVATE_SCRIPTED_CAMS       = 0x3EBE11B9u;
    constexpr uint32_t kNative_DESTROY_ALL_CAMS             = 0x614A3353u;
    constexpr uint32_t kNative_DISPLAY_HUD                  = 0x52632919u;
    constexpr uint32_t kNative_DISPLAY_RADAR                = 0x17920FA7u;
    constexpr uint32_t kNative_SET_WIDESCREEN_BORDERS       = 0x06C71148u;
    constexpr uint32_t kNative_GET_CHAR_COORDINATES         = 0x2B5C06E6u;
    constexpr uint32_t kNative_GET_KEY_FOR_CHAR_IN_ROOM     = 0x266D0801u;
    constexpr uint32_t kNative_SET_ROOM_FOR_CHAR_BY_KEY     = 0x620C26D8u;
    constexpr uint32_t kNative_GET_INTERIOR_AT_COORDS       = 0x29216610u;
    constexpr uint32_t kNative_ACTIVATE_INTERIOR            = 0x66DD4F67u;
    constexpr uint32_t kNative_LOAD_SCENE_FOR_ROOM_BY_KEY   = 0x6E904C1Au;
    constexpr uint32_t kNative_FREEZE_CHAR_POSITION         = 0x20266A86u;
    constexpr uint32_t kNative_SET_CHAR_VISIBLE             = 0x04CF0105u;
    constexpr uint32_t kNative_GET_GROUND_Z_FOR_3D_COORD    = 0x6D902EE3u;
    constexpr uint32_t kNative_CLEAR_TIMECYCLE_MODIFIER     = 0x60FB61A7u;
    constexpr uint32_t kNative_IS_PLAYER_CONTROL_ON         = 0x38861F3Au;
    constexpr uint32_t kNative_SET_CAM_BEHIND_PED           = 0x48740598u;

    // Verified GtaThread / scrThread::m_Context offsets (from GtaThread::Reset 0xB81B20 & scrThread::Run 0x86D0D0)
    constexpr uint32_t kOffThreadId      = 0x04;
    constexpr uint32_t kOffScriptHash    = 0x08;
    constexpr uint32_t kOffThreadState   = 0x0C; // 0=RUNNING, 1=BLOCKED, 2=KILLED
    constexpr uint32_t kOffThreadPC      = 0x10; // uint32_t m_ProgramCounter (live .sco bytecode IP!)
    constexpr uint32_t kOffThreadFP      = 0x14; // uint32_t m_FramePointer
    constexpr uint32_t kOffThreadSP      = 0x18; // uint32_t m_StackPointer
    constexpr uint32_t kOffThreadTimerA  = 0x1C; // uint32_t m_TimerA
    constexpr uint32_t kOffThreadWait    = 0x24; // uint32_t m_WaitTime
    constexpr uint32_t kOffThreadStack   = 0x58; // uint32_t* m_pStack (statics[0..N])
    constexpr uint32_t kOffProgramName   = 0x70; // char[24]
    constexpr uint32_t kOffMissionScript = 0x9C; // bool
    constexpr uint32_t kOffThreadHandler = 0xA8; // CGameScriptHandler* (mission resource/cleanup owner)

    std::string g_baseDir;
    std::string g_iniPath;
    std::string g_logPath;
    std::mutex g_mutex;

    lcp::StageCheckpointEngine g_engine;
    LibertyCheckpointAudioIPC g_cpAudio;
    std::string g_savedAudioCueSection; // Active CutsceneScoreIV cue at saved Stage Checkpoint
    std::string g_lastMissionAudioCue;  // Last non-empty CutsceneScoreIV cue seen during active mission
    std::atomic<bool> g_running{ false };
    std::atomic<bool> g_hookInstalled{ false };
    std::thread g_initThread;

    std::chrono::steady_clock::time_point g_startTime{};

    // Verified GTA IV 1.2.0.59 Globals
    uint32_t* g_pCutsceneState = nullptr;
    bool* g_pMenuActive = nullptr;
    uint8_t* g_pLoadscreenShown = nullptr;
    bool* g_pPhoneDisplay = nullptr;
    int32_t* g_pPlayerInFocus = nullptr;
    uintptr_t* g_ppPlayers = nullptr;
    uintptr_t* g_ppThreadsElements = nullptr;
    uint16_t* g_pThreadsCount = nullptr;
    uintptr_t* g_ppCurrentThread = nullptr; // scrThread::sm_CurrentThread (0x01BB54DC)
    uintptr_t* g_ppScriptGlobals = nullptr; // scrProgram::sm_Globals (0x018B9B3C)
    uintptr_t* g_ppScriptHandlerMgr = nullptr; // CGameScriptHandlerMgr* (0x012BD0C4 — 256 x 0x2C CMissionCleanup entries at +0x04)

    uint32_t g_offPlayerPed   = 0x598;
    uint32_t g_offPlayerState = 0x4E8; // 3=Wasted, 4=Busted
    uint32_t g_offWantedLevel = 0x3F4;
    uint32_t g_offPedHealth   = 0x1F0;
    uint32_t g_offPedArmour   = 0xB84;

    // GtaThread vtable hook state
    uintptr_t* g_pGtaThreadVtableRunSlot = nullptr;
    GtaThreadRunFn g_origGtaThreadRun = nullptr;

    // Native GTA IV top-left Help Box (CHud::SetHelpMessage + native notification sound)
    void* g_pHudHelpBox = nullptr;
    SetHelpMessageFn g_fnSetHelpMessage = nullptr;
    int64_t g_helpClearAtMs = 0; // Auto-clear top-left help box after 3.5s!
    bool g_retryFadeHeld = false;
    int64_t g_delayedFadeInAtMs = 0; // Hold black 650ms after warp so physics settles -> ZERO mid-air pop!
    int g_delayedFadeInDurMs = 1500;
    bool g_delayedFadeInShowHelp = true;
    int32_t* g_pMusicVolPref = nullptr;
    int32_t* g_pSfxVolPref = nullptr;
    bool g_retryAudioMuted = false;
    int32_t g_savedRetryMusicVol = -1;
    int32_t g_savedRetrySfxVol = -1;

    // Saved Ped clothing/props (Ski Mask, Cash Duffel Bag, Mission Outfits) for Niko + up to 4 allies!
    struct PedOutfitSnapshot
    {
        bool valid = false;
        uint32_t drawable[11] = {};
        uint32_t texture[11] = {};
    };
    PedOutfitSnapshot g_savedPlayerOutfit{};
    PedOutfitSnapshot g_savedAllyOutfits[4]{};
    bool g_savedAllyStateCaptured = false;
    bool g_savedAllyAlive[4] = { true, true, true, true };
    uint32_t g_savedAllyHealth[4] = { 0, 0, 0, 0 };
    uint32_t g_savedAllyArmor[4] = { 0, 0, 0, 0 };
    bool g_savedAllyHasPos[4] = { false, false, false, false };
    float g_savedAllyX[4] = {}, g_savedAllyY[4] = {}, g_savedAllyZ[4] = {};
    uint32_t g_savedPlayerRoomKey = 0;
    uint32_t g_savedAllyRoomKey[4] = { 0, 0, 0, 0 };
    int32_t g_stagePeakWantedLevel = 0; // Tracks highest wanted level reached in current checkpoint stage!
    int32_t g_delayedWantedLevel = 0;   // Re-applied after 450ms settle so Stage 0 never wipes stars!
    bool g_hasSavedCash = false;
    int32_t g_savedCash = 0;
    uint32_t g_savedEquippedWeapon = 0;
    bool g_hasSavedCarColors = false;
    uint32_t g_savedCarCol1 = 0, g_savedCarCol2 = 0, g_savedCarExt1 = 0, g_savedCarExt2 = 0;
    bool g_hasSavedWeather = false;
    uint32_t g_savedWeather = 0;
    uintptr_t g_pendingCarMissionStack = 0;
    std::vector<int> g_pendingCarAllies;

    int64_t g_preRetryBlackLatchUntilMs = 0;
    bool g_sawPhoneDuringRetryWait = false;
    bool g_prevPhoneOpenInRetryWait = false;
    int64_t g_phoneClosedAtMs = 0;
    int64_t g_retryWaitEnteredAtMs = 0;
    int64_t g_lastCheckpointToastMs = -100000;

    // Non-blocking staged jump: preload all required mission models BEFORE writing m_pStack[stageIdx]!
    struct PendingModelPreload
    {
        bool active = false;
        lcp::EngineAction action{};
        uintptr_t pMissionStack = 0;
        int64_t startedAtMs = 0;
        bool requested = false;
    };
    PendingModelPreload g_pendingJump{};

    void ShowTopLeftHelpMessage(const wchar_t* text, int64_t nowMs, bool playSound = true)
    {
        if (!g_pHudHelpBox || !g_fnSetHelpMessage || !text) return;
        __try
        {
            g_fnSetHelpMessage(
                g_pHudHelpBox,
                text, nullptr,
                playSound ? 1u : 0u,
                0u, 0u, nullptr,
                0u, 0u, 0u, 0u,
                0u,
                0u, 0u, -1); // arg12=0 (NOT permanent!)
            g_helpClearAtMs = (text[0] != L'\0') ? (nowMs + 3500) : 0;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
    }

    bool InvokeNativeRaw(uint32_t hash, uint32_t* args, uint32_t argCount, uint32_t* retOut = nullptr);

    void ClearTopLeftHelpMessage()
    {
        InvokeNativeRaw(kNative_CLEAR_HELP, nullptr, 0);
        if (g_pHudHelpBox && g_fnSetHelpMessage)
        {
            __try
            {
                g_fnSetHelpMessage(
                    g_pHudHelpBox,
                    L"", nullptr,
                    0u, 0u, 0u, nullptr,
                    0u, 0u, 0u, 0u,
                    0u, 0u, 0u, -1);
            }
            __except (EXCEPTION_EXECUTE_HANDLER) {}
        }
        g_helpClearAtMs = 0;
    }

    // Resolved native handlers
    std::unordered_map<uint32_t, NativeHandler> g_natives;

    // Frame-level throttle (we tick once per game frame on main script thread)
    int64_t g_lastTickMs = -1;
    bool g_prevClearDown = false;
    bool g_prevReloadDown = false;
    std::string g_lastLoggedMission;
    int32_t g_lastLoggedStage = -999;
    uint32_t g_lastMissionPC = 0;
    uint32_t g_lastMissionSP = 0;
    uint32_t g_lastMissionFP = 0;
    uintptr_t g_lastMissionHandler = 0;

    // Non-blocking pending vehicle respawn state (NEVER busy-waits on main thread!)
    struct PendingCarSpawn
    {
        bool active = false;
        uint32_t modelHash = 0;
        float x = 0.0f, y = 0.0f, z = 0.0f, heading = 0.0f;
        int64_t requestedAtMs = 0;
    };
    PendingCarSpawn g_pendingCar{};

    void LogLine(const std::string& msg)
    {
        if (g_logPath.empty()) return;
        std::ofstream f(g_logPath, std::ios::app);
        if (!f.is_open()) return;
        SYSTEMTIME st{};
        GetLocalTime(&st);
        char ts[32]{};
        std::snprintf(ts, sizeof(ts), "%02d:%02d:%02d.%03d", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
        f << "[" << ts << "] " << msg << "\n";
    }

    uint8_t* FindPattern(const char* patternStr)
    {
        HMODULE mod = GetModuleHandleW(nullptr);
        if (!mod) return nullptr;
        auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(mod);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
        auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const uint8_t*>(mod) + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;

        std::vector<int> pat;
        std::istringstream iss(patternStr);
        std::string tok;
        while (iss >> tok)
        {
            if (tok == "?" || tok == "??") pat.push_back(-1);
            else pat.push_back(static_cast<int>(std::strtoul(tok.c_str(), nullptr, 16)));
        }
        if (pat.empty()) return nullptr;

        auto* base = reinterpret_cast<uint8_t*>(mod);
        size_t size = nt->OptionalHeader.SizeOfImage;
        if (size < pat.size()) return nullptr;

        for (size_t i = 0; i <= size - pat.size(); ++i)
        {
            bool match = true;
            for (size_t j = 0; j < pat.size(); ++j)
            {
                if (pat[j] != -1 && base[i + j] != static_cast<uint8_t>(pat[j]))
                {
                    match = false;
                    break;
                }
            }
            if (match) return base + i;
        }
        return nullptr;
    }

    template <typename T>
    bool SafeRead(const T* ptr, T& out)
    {
        if (!ptr) return false;
        __try { out = *ptr; return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    template <typename T>
    bool SafeWrite(T* ptr, T val)
    {
        if (!ptr) return false;
        __try { *ptr = val; return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    size_t SafeCopyAscii(const char* ptr, char* out, size_t maxLen)
    {
        if (!ptr || !out || maxLen == 0) return 0;
        size_t i = 0;
        __try
        {
            for (; i < maxLen; ++i)
            {
                char c = ptr[i];
                if (c == '\0') break;
                if (c < 32 || c > 126) return 0;
                out[i] = c;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
        out[i] = '\0';
        return i;
    }

    bool IsGameWindowFocused()
    {
        HWND fg = GetForegroundWindow();
        if (!fg || IsIconic(fg)) return false;
        DWORD fgPid = 0;
        GetWindowThreadProcessId(fg, &fgPid);
        return fgPid == GetCurrentProcessId();
    }

    // Resolve all 11 needed natives dynamically from GTAIV.exe's RegisterCommand calls
    void ResolveNatives(uintptr_t registerCommandAddr)
    {
        HMODULE mod = GetModuleHandleW(nullptr);
        if (!mod || !registerCommandAddr) return;
        auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(mod);
        auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const uint8_t*>(mod) + dos->e_lfanew);
        auto* base = reinterpret_cast<const uint8_t*>(mod);
        size_t size = nt->OptionalHeader.SizeOfImage;

        static const uint32_t kWanted[] = {
            kNative_GET_PLAYER_ID, kNative_GET_PLAYER_CHAR, kNative_SET_CHAR_COORDINATES,
            kNative_REQUEST_COLLISION_AT_POSN, kNative_LOAD_SCENE, kNative_DO_SCREEN_FADE_OUT,
            kNative_DO_SCREEN_FADE_IN, kNative_IS_SCREEN_FADED_OUT, kNative_CLEAR_HELP, kNative_CLEAR_PRINTS,
            kNative_GET_CHAR_DRAWABLE_VARIATION, kNative_GET_CHAR_TEXTURE_VARIATION, kNative_SET_CHAR_COMPONENT_VARIATION,
            kNative_DOES_CHAR_EXIST, kNative_IS_CHAR_DEAD, kNative_DELETE_CHAR,
            kNative_STORE_SCORE, kNative_ADD_SCORE,
            kNative_GET_CURRENT_CHAR_WEAPON, kNative_SET_CURRENT_CHAR_WEAPON, kNative_WARP_CHAR_INTO_CAR_PASSENGER,
            kNative_CLEAR_CHAR_TASKS_IMMEDIATELY,
            kNative_SET_CHAR_HEALTH, kNative_GET_CHAR_HEALTH,
            kNative_ADD_ARMOUR_TO_CHAR, kNative_GET_CHAR_ARMOUR,
            kNative_ALTER_WANTED_LEVEL, kNative_APPLY_WANTED_LEVEL_NOW,
            kNative_GET_CHAR_WEAPON_IN_SLOT, kNative_GIVE_WEAPON_TO_CHAR, kNative_REMOVE_ALL_CHAR_WEAPONS,
            kNative_GET_TIME_OF_DAY, kNative_SET_TIME_OF_DAY,
            kNative_GET_CURRENT_WEATHER, kNative_FORCE_WEATHER_NOW,
            kNative_IS_CHAR_IN_ANY_CAR, kNative_STORE_CAR_CHAR_IS_IN_NO_SAVE,
            kNative_GET_CAR_MODEL, kNative_GET_CAR_COLOURS, kNative_CHANGE_CAR_COLOUR,
            kNative_GET_EXTRA_CAR_COLOURS, kNative_SET_EXTRA_CAR_COLOURS, kNative_REQUEST_MODEL, kNative_HAS_MODEL_LOADED,
            kNative_CREATE_CAR, kNative_SET_CAR_HEADING, kNative_WARP_CHAR_INTO_CAR,
            kNative_SET_PLAYER_CONTROL, kNative_ACTIVATE_SCRIPTED_CAMS, kNative_DESTROY_ALL_CAMS,
            kNative_DISPLAY_HUD, kNative_DISPLAY_RADAR, kNative_SET_WIDESCREEN_BORDERS,
            kNative_GET_CHAR_COORDINATES,
            kNative_GET_KEY_FOR_CHAR_IN_ROOM, kNative_SET_ROOM_FOR_CHAR_BY_KEY,
            kNative_GET_INTERIOR_AT_COORDS, kNative_ACTIVATE_INTERIOR, kNative_LOAD_SCENE_FOR_ROOM_BY_KEY,
            kNative_FREEZE_CHAR_POSITION, kNative_SET_CHAR_VISIBLE, kNative_GET_GROUND_Z_FOR_3D_COORD,
            kNative_CLEAR_TIMECYCLE_MODIFIER, kNative_IS_PLAYER_CONTROL_ON, kNative_SET_CAM_BEHIND_PED
        };

        auto isWanted = [](uint32_t h) {
            for (uint32_t w : kWanted) if (w == h) return true;
            return false;
        };

        // Scan for: 68 <fn> 68 <hash> E8 <rel32>
        for (size_t i = 0; i + 15 <= size; ++i)
        {
            if (base[i] == 0x68 && base[i + 5] == 0x68 && base[i + 10] == 0xE8)
            {
                uintptr_t callAddr = reinterpret_cast<uintptr_t>(base + i + 10);
                int32_t rel = *reinterpret_cast<const int32_t*>(base + i + 11);
                if (callAddr + 5 + rel == registerCommandAddr)
                {
                    uint32_t fn = *reinterpret_cast<const uint32_t*>(base + i + 1);
                    uint32_t hash = *reinterpret_cast<const uint32_t*>(base + i + 6);
                    if (isWanted(hash))
                        g_natives[hash] = reinterpret_cast<NativeHandler>(static_cast<uintptr_t>(fn));
                }
            }
        }
    }

    bool InvokeNativeRaw(uint32_t hash, uint32_t* args, uint32_t argCount, uint32_t* retOut)
    {
        auto it = g_natives.find(hash);
        if (it == g_natives.end() || !it->second) return false;
        uint32_t dummyRet[4]{};
        scrNativeCallContext ctx{};
        ctx.m_pReturn = retOut ? retOut : dummyRet;
        ctx.m_nArgCount = argCount;
        ctx.m_pArgs = args;
        ctx.m_nDataCount = 0;
        __try
        {
            it->second(&ctx);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    inline uint32_t FloatBits(float f)
    {
        uint32_t u = 0;
        std::memcpy(&u, &f, sizeof(u));
        return u;
    }

    void LoadConfigFromDisk()
    {
        std::vector<std::string> warnings;
        lcp::Config cfg = lcp::LoadConfigFile(g_iniPath, &warnings);
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_engine.UpdateConfig(cfg);
        }
        LogLine("Config loaded: enabled=" + std::to_string(cfg.enabled) +
                " stageJump=" + std::to_string(cfg.phoneRetryStageJump) +
                " loadoutRestore=" + std::to_string(cfg.phoneRetryLoadoutRestore) +
                " mappedMissions=" + std::to_string(cfg.missions.size()));
        for (const auto& w : warnings)
            LogLine("INI WARNING: " + w);
    }

    struct MissionResourceCounts
    {
        int cars = 0;
        int peds = 0;
        int objs = 0;
        int other = 0;
    };

    // Walks GTA IV 1.2.0.59 CGameScriptHandlerMgr::m_aEntries[256] (stride 0x2C at pMgr+0x04):
    // +0x00 uint8_t type (1=Car, 2=Ped, 3=Obj, 4..22=Blip/Pickup/etc.), +0x04 uint32_t handle, +0x08 uint32_t threadId
    MissionResourceCounts EnumerateMissionResources(uint32_t missionTid)
    {
        MissionResourceCounts rc{};
        if (!g_ppScriptHandlerMgr || missionTid == 0) return rc;
        uintptr_t pMgr = 0;
        if (!SafeRead(g_ppScriptHandlerMgr, pMgr) || pMgr < 0x10000) return rc;
        constexpr uint32_t kEntryBase = 0x04;
        constexpr uint32_t kEntryStride = 0x2C;
        constexpr uint32_t kEntryCount = 256;
        for (uint32_t i = 0; i < kEntryCount; ++i)
        {
            uintptr_t e = pMgr + kEntryBase + i * kEntryStride;
            uint8_t tp = 0;
            if (!SafeRead(reinterpret_cast<const uint8_t*>(e), tp) || tp == 0) continue;
            uint32_t tid = 0;
            if (!SafeRead(reinterpret_cast<const uint32_t*>(e + 0x08), tid) || tid != missionTid) continue;
            if (tp == 1) ++rc.cars;
            else if (tp == 2) ++rc.peds;
            else if (tp == 3) ++rc.objs;
            else ++rc.other;
        }
        return rc;
    }

    uintptr_t FindActiveMissionThreadPtr(uint32_t& outThreadId, std::string& outName)
    {
        if (!g_ppThreadsElements || !g_pThreadsCount) return 0;
        uintptr_t elementsPtr = 0;
        uint16_t count = 0;
        if (!SafeRead(g_ppThreadsElements, elementsPtr) || elementsPtr < 0x10000) return 0;
        if (!SafeRead(g_pThreadsCount, count) || count == 0 || count > 512) return 0;

        auto* arr = reinterpret_cast<const uintptr_t*>(elementsPtr);
        uintptr_t fallbackMissionPtr = 0;
        uint32_t fallbackTid = 0;
        std::string fallbackName;

        for (uint16_t i = 0; i < count; ++i)
        {
            uintptr_t pThread = 0;
            if (!SafeRead(arr + i, pThread) || pThread < 0x10000) continue;
            uint32_t tid = 0, st = 2;
            uint8_t isMission = 0;
            if (!SafeRead(reinterpret_cast<const uint32_t*>(pThread + kOffThreadId), tid) || tid == 0) continue;
            if (!SafeRead(reinterpret_cast<const uint32_t*>(pThread + kOffThreadState), st) || st == 2) continue;

            char nameBuf[25]{};
            size_t len = SafeCopyAscii(reinterpret_cast<const char*>(pThread + kOffProgramName), nameBuf, 24);
            if (len == 0) continue;

            std::string loName = lcp::ToLower(lcp::Trim(std::string(nameBuf, len)));

            // Pass 1 (Guaranteed match): Any running thread whose name is in our audited story missions INI!
            // (GTA IV 1.2.0.59 does NOT consistently set +0x9C == 1 on all story mission threads, e.g. finale1b.)
            bool isMapped = false;
            {
                std::lock_guard<std::mutex> lock(g_mutex);
                isMapped = (g_engine.FindMissionConfig(loName) != nullptr);
            }
            if (isMapped)
            {
                outThreadId = tid;
                outName = loName;
                return pThread;
            }

            // Pass 2 (Fallback for unmapped story missions): Only trust m_bMissionScript flag if non-zero
            SafeRead(reinterpret_cast<const uint8_t*>(pThread + kOffMissionScript), isMission);
            if (isMission != 0 && fallbackMissionPtr == 0)
            {
                fallbackMissionPtr = pThread;
                fallbackTid = tid;
                fallbackName = loName;
            }
        }
        if (fallbackMissionPtr != 0)
        {
            outThreadId = fallbackTid;
            outName = fallbackName;
            return fallbackMissionPtr;
        }
        return 0;
    }

    uintptr_t GetPlayerPedPtr(uintptr_t* outPlayerInfo = nullptr)
    {
        int32_t focusIdx = -1;
        if (!SafeRead(g_pPlayerInFocus, focusIdx) || focusIdx < 0 || focusIdx >= 32 || !g_ppPlayers)
            return 0;
        uintptr_t pPlayerInfo = 0;
        if (!SafeRead(g_ppPlayers + focusIdx, pPlayerInfo) || pPlayerInfo < 0x10000)
            return 0;
        if (outPlayerInfo) *outPlayerInfo = pPlayerInfo;
        uintptr_t pPed = 0;
        if (!SafeRead(reinterpret_cast<const uintptr_t*>(pPlayerInfo + g_offPlayerPed), pPed) || pPed < 0x10000)
            return 0;
        return pPed;
    }

    void CapturePedOutfit(uint32_t pedHandle, PedOutfitSnapshot& out)
    {
        out = PedOutfitSnapshot{};
        if (pedHandle == 0) return;
        for (uint32_t comp = 0; comp < 11; ++comp)
        {
            uint32_t args[2] = { pedHandle, comp };
            uint32_t d = 0, t = 0;
            InvokeNativeRaw(kNative_GET_CHAR_DRAWABLE_VARIATION, args, 2, &d);
            InvokeNativeRaw(kNative_GET_CHAR_TEXTURE_VARIATION, args, 2, &t);
            out.drawable[comp] = d;
            out.texture[comp] = t;
        }
        out.valid = true;
    }

    void RestorePedOutfit(uint32_t pedHandle, const PedOutfitSnapshot& snap)
    {
        if (pedHandle == 0 || !snap.valid) return;
        for (uint32_t comp = 0; comp < 11; ++comp)
        {
            uint32_t args[4] = { pedHandle, comp, snap.drawable[comp], snap.texture[comp] };
            InvokeNativeRaw(kNative_SET_CHAR_COMPONENT_VARIATION, args, 4);
        }
    }

    void SetRetryAudioMuted(bool mute)
    {
        if (!g_pMusicVolPref || !g_pSfxVolPref) return;
        if (mute)
        {
            if (!g_retryAudioMuted)
            {
                int32_t mv = -1, sv = -1;
                if (SafeRead(g_pMusicVolPref, mv) && mv >= 0 && mv <= 10 &&
                    SafeRead(g_pSfxVolPref, sv) && sv >= 0 && sv <= 10)
                {
                    g_savedRetryMusicVol = mv;
                    g_savedRetrySfxVol = sv;
                    SafeWrite(g_pMusicVolPref, static_cast<int32_t>(0));
                    SafeWrite(g_pSfxVolPref, static_cast<int32_t>(0));
                    g_retryAudioMuted = true;
                }
            }
            else
            {
                SafeWrite(g_pMusicVolPref, static_cast<int32_t>(0));
                SafeWrite(g_pSfxVolPref, static_cast<int32_t>(0));
            }
        }
        else if (g_retryAudioMuted)
        {
            if (g_savedRetryMusicVol >= 0 && g_savedRetryMusicVol <= 10)
                SafeWrite(g_pMusicVolPref, g_savedRetryMusicVol);
            if (g_savedRetrySfxVol >= 0 && g_savedRetrySfxVol <= 10)
                SafeWrite(g_pSfxVolPref, g_savedRetrySfxVol);
            g_retryAudioMuted = false;
            g_savedRetryMusicVol = -1;
            g_savedRetrySfxVol = -1;
        }
    }

    void ResetSavedRuntimeSnapshots()
    {
        g_savedPlayerOutfit = PedOutfitSnapshot{};
        g_savedPlayerRoomKey = 0;
        g_savedAllyStateCaptured = false;
        for (int k = 0; k < 4; ++k)
        {
            g_savedAllyOutfits[k] = PedOutfitSnapshot{};
            g_savedAllyAlive[k] = false;
            g_savedAllyHealth[k] = 0;
            g_savedAllyArmor[k] = 0;
            g_savedAllyHasPos[k] = false;
            g_savedAllyX[k] = g_savedAllyY[k] = g_savedAllyZ[k] = 0.0f;
            g_savedAllyRoomKey[k] = 0;
        }
        g_stagePeakWantedLevel = 0;
        g_delayedWantedLevel = 0;
        g_hasSavedCash = false;
        g_savedCash = 0;
        g_savedEquippedWeapon = 0;
        g_hasSavedCarColors = false;
        g_hasSavedWeather = false;
        g_pendingCar.active = false;
        g_pendingJump.active = false;
        g_savedAudioCueSection.clear();
    }

    void RestoreGameplayCameraAndControls()
    {
        // Clear any leftover Stage 0/1 scripted camera, cutscene DOF/timecycle, widescreen bars, hidden HUD/radar, or locked controls!
        uint32_t zero2[2] = { 0u, 0u };
        uint32_t zero1 = 0u;
        uint32_t one1 = 1u;
        InvokeNativeRaw(kNative_ACTIVATE_SCRIPTED_CAMS, zero2, 2);
        InvokeNativeRaw(kNative_DESTROY_ALL_CAMS, nullptr, 0);
        InvokeNativeRaw(kNative_CLEAR_TIMECYCLE_MODIFIER, nullptr, 0);
        InvokeNativeRaw(kNative_SET_WIDESCREEN_BORDERS, &zero1, 1);
        InvokeNativeRaw(kNative_DISPLAY_HUD, &one1, 1);
        InvokeNativeRaw(kNative_DISPLAY_RADAR, &one1, 1);
        uint32_t pid = 0;
        if (InvokeNativeRaw(kNative_GET_PLAYER_ID, nullptr, 0, &pid))
        {
            uint32_t ctrlArgs[2] = { pid, 1u };
            InvokeNativeRaw(kNative_SET_PLAYER_CONTROL, ctrlArgs, 2);
            uint32_t pPedH = 0;
            uint32_t gpc[2] = { pid, reinterpret_cast<uint32_t>(&pPedH) };
            if (InvokeNativeRaw(kNative_GET_PLAYER_CHAR, gpc, 2) && pPedH != 0)
            {
                uint32_t unfreezeArgs[2] = { pPedH, 0u };
                uint32_t visArgs[2] = { pPedH, 1u };
                InvokeNativeRaw(kNative_FREEZE_CHAR_POSITION, unfreezeArgs, 2);
                InvokeNativeRaw(kNative_SET_CHAR_VISIBLE, visArgs, 2);
                InvokeNativeRaw(kNative_SET_CAM_BEHIND_PED, &pPedH, 1);
            }
        }
        // Clear GTA IV cellphone3Dstructure.hideCellphone (global[116]) & disableCellphone (global[117])
        // so jumping out of a Stage 0/1 intro cutscene NEVER leaves Niko's phone locked!
        if (g_ppScriptGlobals)
        {
            uintptr_t pGlobals = 0;
            if (SafeRead(g_ppScriptGlobals, pGlobals) && pGlobals >= 0x10000)
            {
                SafeWrite(reinterpret_cast<uint32_t*>(pGlobals + 116 * 4), 0u);
                SafeWrite(reinterpret_cast<uint32_t*>(pGlobals + 117 * 4), 0u);
            }
        }
    }

    void KeepScreenBlackIfVisible()
    {
        // GTA IV ignores DO_SCREEN_FADE_OUT(0)! Use 1ms (instant black) ONLY when not already faded out.
        uint32_t fadedOut = 0;
        if (!InvokeNativeRaw(kNative_IS_SCREEN_FADED_OUT, nullptr, 0, &fadedOut) || fadedOut == 0)
        {
            uint32_t fade1 = 1;
            InvokeNativeRaw(kNative_DO_SCREEN_FADE_OUT, &fade1, 1);
        }
        SetRetryAudioMuted(true);
    }

    void CapturePlayerWeapons(uint32_t playerPedHandle, lcp::WeaponSlotData outSlots[8])
    {
        if (playerPedHandle == 0) return;
        for (uint32_t slot = 0; slot < 8; ++slot)
        {
            uint32_t wep = 0, ammo0 = 0, ammo1 = 0;
            uint32_t args[5] = {
                playerPedHandle, slot,
                reinterpret_cast<uint32_t>(&wep),
                reinterpret_cast<uint32_t>(&ammo0),
                reinterpret_cast<uint32_t>(&ammo1)
            };
            if (InvokeNativeRaw(kNative_GET_CHAR_WEAPON_IN_SLOT, args, 5) && wep != 0 && wep < 64)
            {
                outSlots[slot].weaponId = wep;
                outSlots[slot].ammo = std::min<uint32_t>(ammo0, 9999u);
            }
        }
    }

    int RestorePlayerWeapons(uint32_t playerPedHandle, const lcp::WeaponSlotData slots[8])
    {
        if (playerPedHandle == 0) return 0;
        // True rollback: clear any weapons/ammo picked up after the checkpoint first!
        bool hasAnySaved = false;
        for (int i = 0; i < 8; ++i)
            if (slots[i].weaponId != 0 && slots[i].weaponId < 64) hasAnySaved = true;
        if (hasAnySaved)
            InvokeNativeRaw(kNative_REMOVE_ALL_CHAR_WEAPONS, &playerPedHandle, 1);

        int restored = 0;
        for (int i = 0; i < 8; ++i)
        {
            if (slots[i].weaponId != 0 && slots[i].weaponId < 64)
            {
                uint32_t args[4] = { playerPedHandle, slots[i].weaponId, slots[i].ammo, 0u };
                if (InvokeNativeRaw(kNative_GIVE_WEAPON_TO_CHAR, args, 4))
                    ++restored;
            }
        }
        return restored;
    }

    void ProcessPendingCarSpawn(int64_t nowMs, bool logEvents)
    {
        if (!g_pendingCar.active) return;
        if (nowMs - g_pendingCar.requestedAtMs > 3000)
        {
            g_pendingCar.active = false;
            if (logEvents) LogLine("Vehicle respawn timed out safely (model did not finish loading in 3s).");
            return;
        }
        uint32_t loaded = 0;
        uint32_t mHash = g_pendingCar.modelHash;
        if (InvokeNativeRaw(kNative_HAS_MODEL_LOADED, &mHash, 1, &loaded) && loaded != 0)
        {
            uint32_t carHandle = 0;
            uint32_t cArgs[6] = {
                mHash,
                FloatBits(g_pendingCar.x), FloatBits(g_pendingCar.y), FloatBits(g_pendingCar.z),
                reinterpret_cast<uint32_t>(&carHandle), 1u
            };
            if (InvokeNativeRaw(kNative_CREATE_CAR, cArgs, 6) && carHandle != 0)
            {
                uint32_t hArgs[2] = { carHandle, FloatBits(g_pendingCar.heading) };
                InvokeNativeRaw(kNative_SET_CAR_HEADING, hArgs, 2);
                // Restore exact saved paint/rim colors (e.g., custom garage car!)
                if (g_hasSavedCarColors)
                {
                    uint32_t colArgs[3] = { carHandle, g_savedCarCol1, g_savedCarCol2 };
                    InvokeNativeRaw(kNative_CHANGE_CAR_COLOUR, colArgs, 3);
                    uint32_t extArgs[3] = { carHandle, g_savedCarExt1, g_savedCarExt2 };
                    InvokeNativeRaw(kNative_SET_EXTRA_CAR_COLOURS, extArgs, 3);
                }

                uint32_t pid = 0, pPedH = 0;
                if (InvokeNativeRaw(kNative_GET_PLAYER_ID, nullptr, 0, &pid))
                {
                    uint32_t gpc[2] = { pid, reinterpret_cast<uint32_t>(&pPedH) };
                    InvokeNativeRaw(kNative_GET_PLAYER_CHAR, gpc, 2);
                }
                if (pPedH != 0)
                {
                    uint32_t wArgs[2] = { pPedH, carHandle };
                    InvokeNativeRaw(kNative_WARP_CHAR_INTO_CAR, wArgs, 2);
                    InvokeNativeRaw(kNative_SET_CAM_BEHIND_PED, &pPedH, 1);
                }
                // Also seat alive mission allies into passenger seats!
                if (g_pendingCarMissionStack >= 0x10000)
                {
                    uint32_t seat = 0;
                    for (size_t i = 0; i < g_pendingCarAllies.size() && i < 4 && seat < 3; ++i)
                    {
                        if (g_savedAllyStateCaptured && !g_savedAllyAlive[i]) continue;
                        uint32_t allyH = 0;
                        if (SafeRead(reinterpret_cast<const uint32_t*>(g_pendingCarMissionStack + g_pendingCarAllies[i] * 4), allyH) && allyH != 0)
                        {
                            uint32_t ex = 0;
                            if (InvokeNativeRaw(kNative_DOES_CHAR_EXIST, &allyH, 1, &ex) && ex != 0)
                            {
                                uint32_t wpArgs[3] = { allyH, carHandle, seat++ };
                                InvokeNativeRaw(kNative_WARP_CHAR_INTO_CAR_PASSENGER, wpArgs, 3);
                            }
                        }
                    }
                }
                if (logEvents)
                {
                    char buf[128]{};
                    std::snprintf(buf, sizeof(buf), "VEHICLE RESTORED: model=0x%08X at (%.1f, %.1f, %.1f)",
                        mHash, g_pendingCar.x, g_pendingCar.y, g_pendingCar.z);
                    LogLine(buf);
                }
            }
            g_pendingCar.active = false;
        }
    }

    void ExecuteFinalStageJump(const lcp::EngineAction& act, uintptr_t pMissionStack, uintptr_t pPed, int64_t nowMs, int fadeInMs, bool showHelp, bool subtleAudio, bool logEvents)
    {
        // 1. Clean native GTA IV black transition while streaming destination collision
        uint32_t fade0 = 0;
        InvokeNativeRaw(kNative_DO_SCREEN_FADE_OUT, &fade0, 1);

        // 2. Load destination collision & map scene so Niko NEVER falls through the floor!
        uint32_t posArgs[3] = { FloatBits(act.targetX), FloatBits(act.targetY), FloatBits(act.targetZ) };
        InvokeNativeRaw(kNative_REQUEST_COLLISION_AT_POSN, posArgs, 3);
        InvokeNativeRaw(kNative_LOAD_SCENE, posArgs, 3);

        // 3. Get player Ped handle cleanly via natives
        uint32_t playerId = 0;
        uint32_t playerPedHandle = 0;
        if (InvokeNativeRaw(kNative_GET_PLAYER_ID, nullptr, 0, &playerId))
        {
            uint32_t gpcArgs[2] = { playerId, reinterpret_cast<uint32_t>(&playerPedHandle) };
            InvokeNativeRaw(kNative_GET_PLAYER_CHAR, gpcArgs, 2);
        }

        if (playerPedHandle != 0)
        {
            // Activate high-detail MLO interior & room geometry if checkpoint is inside a building/warehouse/garage!
            uint32_t interiorId = 0;
            uint32_t giArgs[4] = {
                FloatBits(act.targetX), FloatBits(act.targetY), FloatBits(act.targetZ),
                reinterpret_cast<uint32_t>(&interiorId)
            };
            if (InvokeNativeRaw(kNative_GET_INTERIOR_AT_COORDS, giArgs, 4) && interiorId != 0)
            {
                uint32_t actIntArgs[2] = { interiorId, 1u };
                InvokeNativeRaw(kNative_ACTIVATE_INTERIOR, actIntArgs, 2);
                if (g_savedPlayerRoomKey != 0)
                {
                    uint32_t lsrArgs[2] = { interiorId, g_savedPlayerRoomKey };
                    InvokeNativeRaw(kNative_LOAD_SCENE_FOR_ROOM_BY_KEY, lsrArgs, 2);
                }
            }

            InvokeNativeRaw(kNative_CLEAR_CHAR_TASKS_IMMEDIATELY, &playerPedHandle, 1);
            float spawnZ = act.targetZ;
            // Ground-snap outdoors so mid-jump/ragdoll/ledge checkpoints always spawn safely on solid ground!
            if (g_savedPlayerRoomKey == 0)
            {
                float gz = 0.0f;
                uint32_t gzRet = 0;
                uint32_t gzArgs[4] = {
                    FloatBits(act.targetX), FloatBits(act.targetY), FloatBits(act.targetZ + 1.5f),
                    reinterpret_cast<uint32_t>(&gz)
                };
                if (InvokeNativeRaw(kNative_GET_GROUND_Z_FOR_3D_COORD, gzArgs, 4, &gzRet) &&
                    gzRet != 0 && std::isfinite(gz) &&
                    gz >= (act.targetZ - 4.0f) && gz <= (act.targetZ + 1.5f))
                {
                    spawnZ = gz + 0.15f;
                }
            }
            uint32_t tpArgs[4] = { playerPedHandle, FloatBits(act.targetX), FloatBits(act.targetY), FloatBits(spawnZ) };
            InvokeNativeRaw(kNative_SET_CHAR_COORDINATES, tpArgs, 4);
            {
                uint32_t unfreezeArgs[2] = { playerPedHandle, 0u };
                uint32_t visArgs[2] = { playerPedHandle, 1u };
                InvokeNativeRaw(kNative_FREEZE_CHAR_POSITION, unfreezeArgs, 2);
                InvokeNativeRaw(kNative_SET_CHAR_VISIBLE, visArgs, 2);
                InvokeNativeRaw(kNative_SET_CAM_BEHIND_PED, &playerPedHandle, 1);
            }
            if (g_savedPlayerRoomKey != 0)
            {
                uint32_t srArgs[2] = { playerPedHandle, g_savedPlayerRoomKey };
                InvokeNativeRaw(kNative_SET_ROOM_FOR_CHAR_BY_KEY, srArgs, 2);
            }

            uint32_t hpArgs[2] = { playerPedHandle, static_cast<uint32_t>(act.targetHealth) };
            InvokeNativeRaw(kNative_SET_CHAR_HEALTH, hpArgs, 2);

            float curArmor = 0.0f;
            if (pPed >= 0x10000) SafeRead(reinterpret_cast<const float*>(pPed + g_offPedArmour), curArmor);
            float deltaArmor = act.targetArmor - curArmor;
            if (deltaArmor > 1.0f)
            {
                uint32_t armArgs[2] = { playerPedHandle, static_cast<uint32_t>(deltaArmor) };
                InvokeNativeRaw(kNative_ADD_ARMOUR_TO_CHAR, armArgs, 2);
            }
            else if (pPed >= 0x10000)
            {
                SafeWrite(reinterpret_cast<float*>(pPed + g_offPedArmour), act.targetArmor);
            }

            // Use the higher of saved checkpoint wanted level or peak wanted level seen during that stage!
            int32_t wantStars = std::max(act.targetWantedLevel, g_stagePeakWantedLevel);
            g_delayedWantedLevel = wantStars;
            if (wantStars > 0)
            {
                uint32_t wArgs[2] = { playerId, static_cast<uint32_t>(wantStars) };
                InvokeNativeRaw(kNative_ALTER_WANTED_LEVEL, wArgs, 2);
                InvokeNativeRaw(kNative_APPLY_WANTED_LEVEL_NOW, &playerId, 1);
            }

            if (act.restoreWeapons)
            {
                RestorePlayerWeapons(playerPedHandle, act.targetWeapons);
                if (g_savedEquippedWeapon != 0 && g_savedEquippedWeapon < 64)
                {
                    uint32_t eqArgs[3] = { playerPedHandle, g_savedEquippedWeapon, 1u };
                    InvokeNativeRaw(kNative_SET_CURRENT_CHAR_WEAPON, eqArgs, 3);
                }
            }

            // Exact bidirectional cash rollback (refunds hospital fees AND rolls back post-checkpoint cash!)
            if (g_hasSavedCash)
            {
                uint32_t curCash = 0;
                uint32_t scArgs[2] = { playerId, reinterpret_cast<uint32_t>(&curCash) };
                if (InvokeNativeRaw(kNative_STORE_SCORE, scArgs, 2))
                {
                    int32_t diff = g_savedCash - static_cast<int32_t>(curCash);
                    if (diff != 0 && diff >= -250000 && diff <= 250000)
                    {
                        uint32_t asArgs[2] = { playerId, static_cast<uint32_t>(diff) };
                        InvokeNativeRaw(kNative_ADD_SCORE, asArgs, 2);
                    }
                }
            }

            // Restore exact clothing / ski mask / cash duffel bag!
            RestorePedOutfit(playerPedHandle, g_savedPlayerOutfit);
        }

        if (act.restoreTime && act.targetHour >= 0 && act.targetMinute >= 0)
        {
            uint32_t tArgs[2] = { static_cast<uint32_t>(act.targetHour), static_cast<uint32_t>(act.targetMinute) };
            InvokeNativeRaw(kNative_SET_TIME_OF_DAY, tArgs, 2);
        }
        if (act.restoreTime && g_hasSavedWeather)
        {
            uint32_t wVal = g_savedWeather;
            InvokeNativeRaw(kNative_FORCE_WEATHER_NOW, &wVal, 1);
        }

        if (act.restoreVehicle && act.targetVehicleModel != 0)
        {
            uint32_t mHash = act.targetVehicleModel;
            InvokeNativeRaw(kNative_REQUEST_MODEL, &mHash, 1);
            g_pendingCar.active = true;
            g_pendingCar.modelHash = mHash;
            g_pendingCar.x = act.targetX;
            g_pendingCar.y = act.targetY;
            g_pendingCar.z = act.targetZ;
            g_pendingCar.heading = act.targetHeading;
            g_pendingCar.requestedAtMs = nowMs;
            g_pendingCarMissionStack = pMissionStack;
            g_pendingCarAllies = act.allyStaticIndices;
        }

        // 4. Warp ALIVE mission allies alongside Niko — and DELETE allies who were already DEAD at the checkpoint (e.g. Michael after vault)!
        int warpedAllies = 0;
        int deletedDeadAllies = 0;
        for (size_t i = 0; i < act.allyStaticIndices.size(); ++i)
        {
            int aIdx = act.allyStaticIndices[i];
            uint32_t allyHandle = 0;
            if (SafeRead(reinterpret_cast<const uint32_t*>(pMissionStack + aIdx * 4), allyHandle) && allyHandle != 0)
            {
                uint32_t exists = 0;
                if (InvokeNativeRaw(kNative_DOES_CHAR_EXIST, &allyHandle, 1, &exists) && exists != 0)
                {
                    if (g_savedAllyStateCaptured && i < 4 && !g_savedAllyAlive[i])
                    {
                        uint32_t delHandle = allyHandle;
                        uint32_t delArg = reinterpret_cast<uint32_t>(&delHandle);
                        InvokeNativeRaw(kNative_DELETE_CHAR, &delArg, 1);
                        SafeWrite(reinterpret_cast<uint32_t*>(pMissionStack + aIdx * 4), 0u);
                        ++deletedDeadAllies;
                        continue;
                    }
                    float offsetX = (i % 2 == 0) ? 1.5f : -1.5f;
                    float offsetY = (i < 2) ? 1.5f : -1.5f;
                    float ax = act.targetX + offsetX;
                    float ay = act.targetY + offsetY;
                    float az = act.targetZ;
                    if (i < 4 && g_savedAllyHasPos[i])
                    {
                        ax = g_savedAllyX[i];
                        ay = g_savedAllyY[i];
                        az = g_savedAllyZ[i];
                        uint32_t acolArgs[3] = { FloatBits(ax), FloatBits(ay), FloatBits(az) };
                        InvokeNativeRaw(kNative_REQUEST_COLLISION_AT_POSN, acolArgs, 3);
                    }
                    InvokeNativeRaw(kNative_CLEAR_CHAR_TASKS_IMMEDIATELY, &allyHandle, 1);
                    uint32_t atpArgs[4] = {
                        allyHandle,
                        FloatBits(ax),
                        FloatBits(ay),
                        FloatBits(az)
                    };
                    InvokeNativeRaw(kNative_SET_CHAR_COORDINATES, atpArgs, 4);
                    {
                        uint32_t aUnf[2] = { allyHandle, 0u };
                        uint32_t aVis[2] = { allyHandle, 1u };
                        InvokeNativeRaw(kNative_FREEZE_CHAR_POSITION, aUnf, 2);
                        InvokeNativeRaw(kNative_SET_CHAR_VISIBLE, aVis, 2);
                    }
                    if (i < 4 && g_savedAllyRoomKey[i] != 0)
                    {
                        uint32_t asrArgs[2] = { allyHandle, g_savedAllyRoomKey[i] };
                        InvokeNativeRaw(kNative_SET_ROOM_FOR_CHAR_BY_KEY, asrArgs, 2);
                    }
                    if (i < 4)
                    {
                        RestorePedOutfit(allyHandle, g_savedAllyOutfits[i]);
                        // Restore ally's mission health & armor (e.g. Packie/Derrick 375..1000 HP + armor!)
                        if (g_savedAllyHealth[i] >= 150)
                        {
                            uint32_t ahArgs[2] = { allyHandle, g_savedAllyHealth[i] };
                            InvokeNativeRaw(kNative_SET_CHAR_HEALTH, ahArgs, 2);
                        }
                        if (g_savedAllyArmor[i] > 0)
                        {
                            uint32_t aaArgs[2] = { allyHandle, g_savedAllyArmor[i] };
                            InvokeNativeRaw(kNative_ADD_ARMOUR_TO_CHAR, aaArgs, 2);
                        }
                    }
                    ++warpedAllies;
                }
            }
        }

        // 5. Advance Rockstar's mission_stage static directly to the saved Checkpoint Stage!
        bool stageWritten = SafeWrite(
            reinterpret_cast<int32_t*>(pMissionStack + act.stageStaticIdx * 4),
            act.targetStage);
        // For Rockstar's static[98] template (bell7, bernie1, bernie2, francis6, jacob1),
        // static[99] is mission_substage — reset it to 0 so the target stage initializes cleanly!
        if (stageWritten && act.stageStaticIdx == 98)
            SafeWrite(reinterpret_cast<int32_t*>(pMissionStack + 99 * 4), 0);

        // 6. Keep screen black for 450ms so physics settles Niko/allies on the ground (ZERO mid-air pop!),
        //    then smoothly fade in over FadeInDurationMs (default 1500ms)!
        KeepScreenBlackIfVisible();
        // Wipe any Stage 0 opening objective subtitle before fading in at the checkpoint
        InvokeNativeRaw(kNative_CLEAR_PRINTS, nullptr, 0);

        g_retryFadeHeld = true;
        g_delayedFadeInAtMs = nowMs + 650;
        g_delayedFadeInDurMs = std::max(fadeInMs, 800);
        g_delayedFadeInShowHelp = showHelp;

        if (!g_savedAudioCueSection.empty())
        {
            g_cpAudio.RequestRestoreCue(g_savedAudioCueSection);
            if (logEvents)
                LogLine("AUDIO SYNC -> CutsceneScoreIV: Restoring [" + g_savedAudioCueSection + "]");
        }
        if (subtleAudio)
            MessageBeep(MB_OK);

        if (logEvents)
        {
            char buf[340]{};
            std::snprintf(buf, sizeof(buf),
                "PHONE RETRY STAGE JUMP [%s]: static[%d] -> stage=%d (written=%d) pos=(%.1f, %.1f, %.1f) allies=%d deadDeleted=%d preloadedModels=%zu hp=%.0f arm=%.0f",
                act.missionName.c_str(), act.stageStaticIdx, act.targetStage, stageWritten ? 1 : 0,
                act.targetX, act.targetY, act.targetZ, warpedAllies, deletedDeadAllies, act.preloadModels.size(), act.targetHealth, act.targetArmor);
            LogLine(buf);
        }
    }

    // Executes synchronously on the main script thread right after GtaThread::Tick yields!
    void OnMainScriptTick(void* activeThreadPtr)
    {
        if (!g_running.load() || !activeThreadPtr) return;

        // CRITICAL: Bind scrThread::sm_CurrentThread FIRST — even before the every-frame black screen hold!
        uintptr_t prevCurThread = 0;
        bool patchedCurThread = false;
        if (g_ppCurrentThread && SafeRead(g_ppCurrentThread, prevCurThread))
        {
            if (prevCurThread == 0)
            {
                SafeWrite(g_ppCurrentThread, reinterpret_cast<uintptr_t>(activeThreadPtr));
                patchedCurThread = true;
            }
        }
        struct CurThreadGuard
        {
            uintptr_t* slot;
            uintptr_t prev;
            bool active;
            ~CurThreadGuard() { if (active && slot) SafeWrite(slot, prev); }
        } curGuard{ g_ppCurrentThread, prevCurThread, patchedCurThread };

        int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - g_startTime).count();

        // Hold screen solid black ONLY when not already faded out (never resets fade timer to transparent!)
        if (g_retryFadeHeld || g_pendingJump.active || g_delayedFadeInAtMs > 0)
        {
            if (g_delayedFadeInAtMs > 0 && nowMs >= g_delayedFadeInAtMs)
            {
                // Re-apply Wanted Level right after Stage 0 settles so stars are 100% preserved!
                if (g_delayedWantedLevel > 0)
                {
                    uint32_t pid = 0;
                    if (InvokeNativeRaw(kNative_GET_PLAYER_ID, nullptr, 0, &pid))
                    {
                        uint32_t wArgs[2] = { pid, static_cast<uint32_t>(g_delayedWantedLevel) };
                        InvokeNativeRaw(kNative_ALTER_WANTED_LEVEL, wArgs, 2);
                        InvokeNativeRaw(kNative_APPLY_WANTED_LEVEL_NOW, &pid, 1);
                    }
                    g_delayedWantedLevel = 0;
                }
                SetRetryAudioMuted(false);
                RestoreGameplayCameraAndControls();
                uint32_t fadeIn = static_cast<uint32_t>(g_delayedFadeInDurMs);
                InvokeNativeRaw(kNative_DO_SCREEN_FADE_IN, &fadeIn, 1);
                g_delayedFadeInAtMs = 0;
                g_retryFadeHeld = false;
                if (g_delayedFadeInShowHelp)
                    ShowTopLeftHelpMessage(L"Checkpoint restored.", nowMs, true);
            }
            else
            {
                KeepScreenBlackIfVisible();
            }
        }
        else if (g_retryAudioMuted)
        {
            // Safety fallback: never leave game audio muted once fade/jump is no longer active
            SetRetryAudioMuted(false);
        }

        // Bypass the 20ms throttle whenever a Phone Retry or Stage Jump is pending so Stage 0 NEVER renders a single frame!
        lcp::EngineState preState = lcp::EngineState::Idle;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            preState = g_engine.GetState();
        }
        bool urgentRetry = (preState == lcp::EngineState::FailedPendingPhoneRetry ||
                            preState == lcp::EngineState::PendingStageJump ||
                            g_pendingJump.active || g_retryFadeHeld);
        if (!urgentRetry && (nowMs - g_lastTickMs < 20)) return; // ~50Hz normal tick rate
        g_lastTickMs = nowMs;

        // Auto-clear top-left help notification cleanly after 3.5 seconds!
        if (g_helpClearAtMs > 0 && nowMs >= g_helpClearAtMs)
            ClearTopLeftHelpMessage();

        bool focused = IsGameWindowFocused();
        bool clearPressed = false;
        bool shiftHeld = false;
        int clearKey = 0, reloadKey = 0;
        bool logEvents = true, showHelp = true, subtleAudio = false;
        int fadeInMs = 600;

        {
            std::lock_guard<std::mutex> lock(g_mutex);
            const auto& cfg = g_engine.GetConfig();
            clearKey = cfg.clearCheckpointKey;
            reloadKey = cfg.reloadConfigKey;
            logEvents = cfg.logEvents;
            showHelp = cfg.showHelpNotifications;
            subtleAudio = cfg.subtleAudioCue;
            fadeInMs = cfg.fadeInDurationMs;
        }

        if (focused)
        {
            shiftHeld = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
            if (reloadKey != 0)
            {
                bool down = (GetAsyncKeyState(reloadKey) & 0x8000) != 0;
                if (down && !g_prevReloadDown)
                {
                    LogLine("Hot-reloading LibertyCheckpointsIV.ini...");
                    LoadConfigFromDisk();
                }
                g_prevReloadDown = down;
            }
            if (clearKey != 0)
            {
                bool down = (GetAsyncKeyState(clearKey) & 0x8000) != 0;
                clearPressed = (down && !g_prevClearDown);
                g_prevClearDown = down;
                if (clearPressed)
                {
                    ResetSavedRuntimeSnapshots();
                    if (showHelp)
                        ShowTopLeftHelpMessage(L"Checkpoint cleared. Next retry will restart the mission.", nowMs, true);
                    if (logEvents)
                        LogLine("Saved checkpoint cleared by user (F7) -> next Phone Retry starts from Stage 0.");
                }
            }
        }
        else
        {
            g_prevClearDown = false;
            g_prevReloadDown = false;
        }

        ProcessPendingCarSpawn(nowMs, logEvents);

        // If we are preloading skipped-stage models before executing a Stage Jump, poll HAS_MODEL_LOADED non-blockingly!
        if (g_pendingJump.active)
        {
            if (!g_pendingJump.requested)
            {
                for (uint32_t mHash : g_pendingJump.action.preloadModels)
                    InvokeNativeRaw(kNative_REQUEST_MODEL, &mHash, 1);
                g_pendingJump.requested = true;
            }
            bool allLoaded = true;
            for (uint32_t mHash : g_pendingJump.action.preloadModels)
            {
                uint32_t loaded = 0;
                if (!InvokeNativeRaw(kNative_HAS_MODEL_LOADED, &mHash, 1, &loaded) || loaded == 0)
                {
                    allLoaded = false;
                    break;
                }
            }
            // Also wait until any alive mission allies (e.g. Phil Bell, Packie, Derrick, Jacob) finish spawning
            // so Retry #2+ with cached models never races ally spawn by a few milliseconds!
            bool alliesReady = true;
            if (g_savedAllyStateCaptured && g_pendingJump.pMissionStack >= 0x10000)
            {
                for (size_t i = 0; i < g_pendingJump.action.allyStaticIndices.size() && i < 4; ++i)
                {
                    if (!g_savedAllyAlive[i]) continue;
                    uint32_t allyH = 0, ex = 0;
                    if (!SafeRead(reinterpret_cast<const uint32_t*>(g_pendingJump.pMissionStack + g_pendingJump.action.allyStaticIndices[i] * 4), allyH) ||
                        allyH == 0 ||
                        !InvokeNativeRaw(kNative_DOES_CHAR_EXIST, &allyH, 1, &ex) || ex == 0)
                    {
                        alliesReady = false;
                        break;
                    }
                }
            }
            if ((allLoaded && alliesReady) || (nowMs - g_pendingJump.startedAtMs > 2500))
            {
                uintptr_t pPedNow = GetPlayerPedPtr();
                ExecuteFinalStageJump(g_pendingJump.action, g_pendingJump.pMissionStack, pPedNow, nowMs, fadeInMs, showHelp, subtleAudio, logEvents);
                g_pendingJump.active = false;
            }
            return;
        }

        lcp::GameObservation obs{};
        obs.nowMs = nowMs;
        obs.clearCheckpointPressed = clearPressed;
        obs.forceFullRestartHeld = shiftHeld;

        uint32_t csState = 0;
        if (SafeRead(g_pCutsceneState, csState)) obs.inCutscene = (csState >= 8 && csState <= 11);
        // Also detect in-engine scripted cutscenes (widescreen/locked controls) & fade transitions
        // during normal mission play so "Checkpoint reached." NEVER pops inside a cutscene or fade!
        if (!obs.inCutscene && preState != lcp::EngineState::PendingStageJump)
        {
            uint32_t pidCtrl = 0, ctrlOn = 1, fadedOut = 0;
            if (InvokeNativeRaw(kNative_GET_PLAYER_ID, nullptr, 0, &pidCtrl))
                InvokeNativeRaw(kNative_IS_PLAYER_CONTROL_ON, &pidCtrl, 1, &ctrlOn);
            InvokeNativeRaw(kNative_IS_SCREEN_FADED_OUT, nullptr, 0, &fadedOut);
            if (ctrlOn == 0 || fadedOut != 0)
                obs.inCutscene = true;
        }
        bool menu = false;
        if (SafeRead(g_pMenuActive, menu)) obs.menuActive = menu;
        uint8_t load = 0;
        if (SafeRead(g_pLoadscreenShown, load)) obs.loading = (load != 0);
        bool phone = false;
        if (SafeRead(g_pPhoneDisplay, phone)) obs.phoneOpen = phone;

        uintptr_t pPlayerInfo = 0;
        uintptr_t pPed = GetPlayerPedPtr(&pPlayerInfo);
        if (pPed >= 0x10000)
        {
            obs.gameValid = true;
            int32_t pState = 0;
            if (SafeRead(reinterpret_cast<const int32_t*>(pPlayerInfo + g_offPlayerState), pState))
                obs.isWastedOrBusted = (pState == 3 || pState == 4);

            float hp = 200.0f, arm = 0.0f;
            if (SafeRead(reinterpret_cast<const float*>(pPed + g_offPedHealth), hp) && std::isfinite(hp))
                obs.health = hp;
            if (SafeRead(reinterpret_cast<const float*>(pPed + g_offPedArmour), arm) && std::isfinite(arm))
                obs.armor = std::clamp(arm, 0.0f, 100.0f);

            uintptr_t pPedPlayerInfo = 0;
            if (SafeRead(reinterpret_cast<const uintptr_t*>(pPed + 0x228), pPedPlayerInfo) && pPedPlayerInfo >= 0x10000)
            {
                int32_t wanted = 0;
                if (SafeRead(reinterpret_cast<const int32_t*>(pPedPlayerInfo + g_offWantedLevel), wanted) && wanted >= 0 && wanted <= 6)
                    obs.wantedLevel = wanted;
            }
            if (obs.wantedLevel == 0 && pPlayerInfo >= 0x10000)
            {
                int32_t wanted2 = 0;
                if (SafeRead(reinterpret_cast<const int32_t*>(pPlayerInfo + g_offWantedLevel), wanted2) && wanted2 >= 1 && wanted2 <= 6)
                    obs.wantedLevel = wanted2;
            }

            uintptr_t pMat = 0;
            if (SafeRead(reinterpret_cast<const uintptr_t*>(pPed + 0x20), pMat) && pMat >= 0x10000)
            {
                float px = 0, py = 0, pz = 0, fx = 0, fy = 1;
                if (SafeRead(reinterpret_cast<const float*>(pMat + 0x30), px) &&
                    SafeRead(reinterpret_cast<const float*>(pMat + 0x34), py) &&
                    SafeRead(reinterpret_cast<const float*>(pMat + 0x38), pz) &&
                    std::isfinite(px) && std::isfinite(py) && std::isfinite(pz))
                {
                    obs.x = px; obs.y = py; obs.z = pz;
                }
                if (SafeRead(reinterpret_cast<const float*>(pMat + 0x10), fx) &&
                    SafeRead(reinterpret_cast<const float*>(pMat + 0x14), fy) &&
                    std::isfinite(fx) && std::isfinite(fy))
                {
                    float deg = std::atan2(-fx, fy) * (180.0f / 3.14159265f);
                    if (deg < 0.0f) deg += 360.0f;
                    obs.heading = deg;
                }
            }
        }

        // Check active mission thread & read its exact mission_stage static variable!
        uint32_t mTid = 0;
        std::string mName;
        uintptr_t pMissionThread = FindActiveMissionThreadPtr(mTid, mName);
        uintptr_t pMissionStack = 0;

        if (pMissionThread >= 0x10000)
        {
            obs.missionActive = true;
            obs.missionThreadId = mTid;
            obs.missionName = mName;

            // Capture current weapons, vehicle model, and time-of-day while mission is active
            uint32_t pid = 0, pPedH = 0;
            if (obs.gameValid && InvokeNativeRaw(kNative_GET_PLAYER_ID, nullptr, 0, &pid))
            {
                uint32_t gpc[2] = { pid, reinterpret_cast<uint32_t>(&pPedH) };
                if (InvokeNativeRaw(kNative_GET_PLAYER_CHAR, gpc, 2) && pPedH != 0)
                {
                    CapturePlayerWeapons(pPedH, obs.weapons);

                    uint32_t inCar = 0;
                    if (InvokeNativeRaw(kNative_IS_CHAR_IN_ANY_CAR, &pPedH, 1, &inCar) && inCar != 0)
                    {
                        uint32_t carH = 0;
                        uint32_t scArgs[2] = { pPedH, reinterpret_cast<uint32_t>(&carH) };
                        if (InvokeNativeRaw(kNative_STORE_CAR_CHAR_IS_IN_NO_SAVE, scArgs, 2) && carH != 0)
                        {
                            uint32_t mHash = 0;
                            uint32_t gmArgs[2] = { carH, reinterpret_cast<uint32_t>(&mHash) };
                            if (InvokeNativeRaw(kNative_GET_CAR_MODEL, gmArgs, 2))
                                obs.vehicleModelHash = mHash;
                        }
                    }
                }
            }
            uint32_t hr = 0, mn = 0;
            uint32_t tArgs[2] = { reinterpret_cast<uint32_t>(&hr), reinterpret_cast<uint32_t>(&mn) };
            if (InvokeNativeRaw(kNative_GET_TIME_OF_DAY, tArgs, 2) && hr < 24 && mn < 60)
            {
                obs.timeHour = static_cast<int32_t>(hr);
                obs.timeMinute = static_cast<int32_t>(mn);
            }

            // Read live RAGE scrThread::m_Context telemetry (PC/SP/FP/Wait/Handler) for exact bytecode diagnostics!
            uint32_t curPC = 0, curSP = 0, curFP = 0, curWait = 0;
            uintptr_t curHandler = 0;
            SafeRead(reinterpret_cast<const uint32_t*>(pMissionThread + kOffThreadPC), curPC);
            SafeRead(reinterpret_cast<const uint32_t*>(pMissionThread + kOffThreadSP), curSP);
            SafeRead(reinterpret_cast<const uint32_t*>(pMissionThread + kOffThreadFP), curFP);
            SafeRead(reinterpret_cast<const uint32_t*>(pMissionThread + kOffThreadWait), curWait);
            SafeRead(reinterpret_cast<const uintptr_t*>(pMissionThread + kOffThreadHandler), curHandler);
            g_lastMissionPC = curPC;
            g_lastMissionSP = curSP;
            g_lastMissionFP = curFP;
            g_lastMissionHandler = curHandler;

            if (SafeRead(reinterpret_cast<const uintptr_t*>(pMissionThread + kOffThreadStack), pMissionStack) && pMissionStack >= 0x10000)
            {
                int stageIdx = -1;
                {
                    std::lock_guard<std::mutex> lock(g_mutex);
                    if (const auto* mc = g_engine.FindMissionConfig(mName))
                        stageIdx = mc->stageStaticIdx;
                }
                if (stageIdx >= 0 && stageIdx < 16384)
                {
                    int32_t curStage = 0;
                    if (SafeRead(reinterpret_cast<const int32_t*>(pMissionStack + stageIdx * 4), curStage))
                    {
                        obs.hasStageValue = true;
                        obs.currentStage = curStage;
                        if (logEvents && (mName != g_lastLoggedMission || curStage != g_lastLoggedStage))
                        {
                            char sbuf[220]{};
                            std::snprintf(sbuf, sizeof(sbuf),
                                "MISSION STAGE [%s]: tid=%u static[%d]=%d (pc=0x%05X sp=%u fp=%u wait=%u handler=0x%08X)",
                                mName.c_str(), mTid, stageIdx, curStage,
                                curPC, curSP, curFP, curWait, static_cast<uint32_t>(curHandler));
                            LogLine(sbuf);
                            g_lastLoggedMission = mName;
                            g_lastLoggedStage = curStage;
                        }
                    }
                }
            }
        }
        else if (!g_lastLoggedMission.empty())
        {
            if (logEvents)
            {
                char ebuf[200]{};
                std::snprintf(ebuf, sizeof(ebuf),
                    "MISSION ENDED: %s (lastStage=%d lastPC=0x%05X sp=%u fp=%u)",
                    g_lastLoggedMission.c_str(), g_lastLoggedStage, g_lastMissionPC, g_lastMissionSP, g_lastMissionFP);
                LogLine(ebuf);
            }
            g_lastLoggedMission.clear();
            g_lastLoggedStage = -999;
        }

        lcp::EngineAction act{};
        lcp::EngineState stAfter = lcp::EngineState::Idle;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            act = g_engine.Tick(obs);
            stAfter = g_engine.GetState();
        }

        // Seamless pre-retry black latch: the instant GTA IV fades black after accepting Phone Retry SMS,
        // hold black across the mission-start warp so Niko NEVER appears standing at Stage 0 before jumping!
        if (stAfter == lcp::EngineState::FailedPendingPhoneRetry)
        {
            if (g_retryWaitEnteredAtMs == 0)
                g_retryWaitEnteredAtMs = nowMs;
            if (obs.phoneOpen)
                g_sawPhoneDuringRetryWait = true;
            if (g_prevPhoneOpenInRetryWait && !obs.phoneOpen)
                g_phoneClosedAtMs = nowMs;
            g_prevPhoneOpenInRetryWait = obs.phoneOpen;

            bool withinPhoneCloseWindow = (g_phoneClosedAtMs > 0 && (nowMs - g_phoneClosedAtMs) <= 4000);
            if (g_sawPhoneDuringRetryWait && !obs.forceFullRestartHeld && (nowMs - g_retryWaitEnteredAtMs > 2500))
            {
                if (g_preRetryBlackLatchUntilMs == 0)
                {
                    uint32_t fadedOut = 0;
                    if ((obs.phoneOpen || withinPhoneCloseWindow) &&
                        InvokeNativeRaw(kNative_IS_SCREEN_FADED_OUT, nullptr, 0, &fadedOut) && fadedOut != 0)
                    {
                        g_preRetryBlackLatchUntilMs = nowMs + 6000; // 6s max safety timeout
                        g_retryFadeHeld = true;
                        SetRetryAudioMuted(true);
                    }
                }
                else if (nowMs < g_preRetryBlackLatchUntilMs)
                {
                    KeepScreenBlackIfVisible();
                    g_retryFadeHeld = true;
                }
                else
                {
                    // Safety timeout: player probably didn't accept retry
                    g_preRetryBlackLatchUntilMs = 0;
                    g_sawPhoneDuringRetryWait = false;
                    g_phoneClosedAtMs = 0;
                    if (g_retryFadeHeld && g_delayedFadeInAtMs == 0)
                    {
                        SetRetryAudioMuted(false);
                        uint32_t fadeIn = static_cast<uint32_t>(fadeInMs);
                        InvokeNativeRaw(kNative_DO_SCREEN_FADE_IN, &fadeIn, 1);
                        g_retryFadeHeld = false;
                    }
                }
            }
        }
        else
        {
            g_retryWaitEnteredAtMs = 0;
            g_sawPhoneDuringRetryWait = false;
            g_prevPhoneOpenInRetryWait = false;
            g_phoneClosedAtMs = 0;
            g_preRetryBlackLatchUntilMs = 0;
        }

        // Keep screen smoothly black while Stage 0 spawns allies during Phone Retry!
        if (stAfter == lcp::EngineState::PendingStageJump)
        {
            KeepScreenBlackIfVisible();
            g_retryFadeHeld = true;
        }
        else if (stAfter != lcp::EngineState::FailedPendingPhoneRetry &&
                 act.type != lcp::ActionType::ExecuteStageJump &&
                 g_retryFadeHeld && g_delayedFadeInAtMs == 0)
        {
            SetRetryAudioMuted(false);
            uint32_t fadeIn = static_cast<uint32_t>(fadeInMs);
            InvokeNativeRaw(kNative_DO_SCREEN_FADE_IN, &fadeIn, 1);
            g_retryFadeHeld = false;
        }

        if (act.type == lcp::ActionType::None)
            return;

        if (obs.missionActive)
        {
            std::string curAudio = g_cpAudio.ReadActiveCue();
            if (!curAudio.empty())
                g_lastMissionAudioCue = curAudio;
            if (obs.wantedLevel > g_stagePeakWantedLevel)
                g_stagePeakWantedLevel = obs.wantedLevel;
            // Track pre-failure cash while alive for hospital-fee refund on early retries too
            if (obs.gameValid && !obs.isWastedOrBusted && obs.health > 110.0f)
            {
                uint32_t pid = 0, cash = 0;
                if (InvokeNativeRaw(kNative_GET_PLAYER_ID, nullptr, 0, &pid))
                {
                    uint32_t scArgs[2] = { pid, reinterpret_cast<uint32_t>(&cash) };
                    if (InvokeNativeRaw(kNative_STORE_SCORE, scArgs, 2))
                    {
                        g_savedCash = static_cast<int32_t>(cash);
                        g_hasSavedCash = true;
                    }
                }
            }
        }
        else if (obs.loading)
        {
            g_savedAudioCueSection.clear();
            g_lastMissionAudioCue.clear();
            g_savedAllyStateCaptured = false;
            g_hasSavedCash = false;
            g_savedEquippedWeapon = 0;
            g_stagePeakWantedLevel = 0;
            g_delayedWantedLevel = 0;
            g_hasSavedCarColors = false;
            g_hasSavedWeather = false;
        }

        if (act.type == lcp::ActionType::StageCheckpointReached)
        {
            g_stagePeakWantedLevel = obs.wantedLevel;
            g_hasSavedCarColors = false;
            g_hasSavedWeather = false;
            // Capture exact weather
            uint32_t curW = 0;
            uint32_t gwArg = reinterpret_cast<uint32_t>(&curW);
            if (InvokeNativeRaw(kNative_GET_CURRENT_WEATHER, &gwArg, 1) && curW < 16)
            {
                g_savedWeather = curW;
                g_hasSavedWeather = true;
            }
            // Capture exact clothing/mask/bag, equipped weapon, car colors, cash, and ally alive/dead + health/armor status!
            uint32_t pid = 0, pPedH = 0;
            if (InvokeNativeRaw(kNative_GET_PLAYER_ID, nullptr, 0, &pid))
            {
                uint32_t gpc[2] = { pid, reinterpret_cast<uint32_t>(&pPedH) };
                if (InvokeNativeRaw(kNative_GET_PLAYER_CHAR, gpc, 2) && pPedH != 0)
                {
                    CapturePedOutfit(pPedH, g_savedPlayerOutfit);
                    uint32_t eqWep = 0;
                    uint32_t cwArgs[2] = { pPedH, reinterpret_cast<uint32_t>(&eqWep) };
                    if (InvokeNativeRaw(kNative_GET_CURRENT_CHAR_WEAPON, cwArgs, 2))
                        g_savedEquippedWeapon = eqWep;

                    // Capture exact car paint & extra colors if in a vehicle
                    uint32_t inCar = 0;
                    if (InvokeNativeRaw(kNative_IS_CHAR_IN_ANY_CAR, &pPedH, 1, &inCar) && inCar != 0)
                    {
                        uint32_t carH = 0;
                        uint32_t scArgs2[2] = { pPedH, reinterpret_cast<uint32_t>(&carH) };
                        if (InvokeNativeRaw(kNative_STORE_CAR_CHAR_IS_IN_NO_SAVE, scArgs2, 2) && carH != 0)
                        {
                            uint32_t c1 = 0, c2 = 0, e1 = 0, e2 = 0;
                            uint32_t gcArgs[3] = { carH, reinterpret_cast<uint32_t>(&c1), reinterpret_cast<uint32_t>(&c2) };
                            uint32_t geArgs[3] = { carH, reinterpret_cast<uint32_t>(&e1), reinterpret_cast<uint32_t>(&e2) };
                            if (InvokeNativeRaw(kNative_GET_CAR_COLOURS, gcArgs, 3))
                            {
                                InvokeNativeRaw(kNative_GET_EXTRA_CAR_COLOURS, geArgs, 3);
                                g_savedCarCol1 = c1; g_savedCarCol2 = c2;
                                g_savedCarExt1 = e1; g_savedCarExt2 = e2;
                                g_hasSavedCarColors = true;
                            }
                        }
                    }
                }
                uint32_t cash = 0;
                uint32_t scArgs[2] = { pid, reinterpret_cast<uint32_t>(&cash) };
                if (InvokeNativeRaw(kNative_STORE_SCORE, scArgs, 2))
                {
                    g_savedCash = static_cast<int32_t>(cash);
                    g_hasSavedCash = true;
                }
            }
            g_savedPlayerRoomKey = 0;
            if (pPedH != 0)
            {
                uint32_t rkArgs[2] = { pPedH, reinterpret_cast<uint32_t>(&g_savedPlayerRoomKey) };
                InvokeNativeRaw(kNative_GET_KEY_FOR_CHAR_IN_ROOM, rkArgs, 2);
            }
            for (int k = 0; k < 4; ++k)
            {
                g_savedAllyOutfits[k] = PedOutfitSnapshot{};
                g_savedAllyAlive[k] = false;
                g_savedAllyHealth[k] = 0;
                g_savedAllyArmor[k] = 0;
                g_savedAllyHasPos[k] = false;
                g_savedAllyX[k] = g_savedAllyY[k] = g_savedAllyZ[k] = 0.0f;
                g_savedAllyRoomKey[k] = 0;
            }
            g_savedAllyStateCaptured = false;
            if (pMissionStack >= 0x10000)
            {
                std::vector<int> allies;
                {
                    std::lock_guard<std::mutex> lock(g_mutex);
                    if (const auto* mc = g_engine.FindMissionConfig(act.missionName))
                        allies = mc->allyStaticIndices;
                }
                if (!allies.empty())
                    g_savedAllyStateCaptured = true;
                for (size_t i = 0; i < allies.size() && i < 4; ++i)
                {
                    uint32_t allyH = 0;
                    if (SafeRead(reinterpret_cast<const uint32_t*>(pMissionStack + allies[i] * 4), allyH) && allyH != 0)
                    {
                        uint32_t ex = 0, isDead = 1;
                        if (InvokeNativeRaw(kNative_DOES_CHAR_EXIST, &allyH, 1, &ex) && ex != 0)
                        {
                            InvokeNativeRaw(kNative_IS_CHAR_DEAD, &allyH, 1, &isDead);
                            if (isDead == 0)
                            {
                                g_savedAllyAlive[i] = true;
                                CapturePedOutfit(allyH, g_savedAllyOutfits[i]);
                                uint32_t aHp = 0, aArm = 0;
                                uint32_t ghArgs[2] = { allyH, reinterpret_cast<uint32_t>(&aHp) };
                                uint32_t gaArgs[2] = { allyH, reinterpret_cast<uint32_t>(&aArm) };
                                if (InvokeNativeRaw(kNative_GET_CHAR_HEALTH, ghArgs, 2))
                                    g_savedAllyHealth[i] = aHp;
                                if (InvokeNativeRaw(kNative_GET_CHAR_ARMOUR, gaArgs, 2))
                                    g_savedAllyArmor[i] = aArm;
                                float ax = 0.0f, ay = 0.0f, az = 0.0f;
                                uint32_t gcArgs[4] = {
                                    allyH,
                                    reinterpret_cast<uint32_t>(&ax),
                                    reinterpret_cast<uint32_t>(&ay),
                                    reinterpret_cast<uint32_t>(&az)
                                };
                                if (InvokeNativeRaw(kNative_GET_CHAR_COORDINATES, gcArgs, 4) &&
                                    std::isfinite(ax) && std::isfinite(ay) && std::isfinite(az) &&
                                    az > -25.0f && az < 550.0f)
                                {
                                    g_savedAllyHasPos[i] = true;
                                    g_savedAllyX[i] = ax;
                                    g_savedAllyY[i] = ay;
                                    g_savedAllyZ[i] = az + 0.15f;
                                }
                                uint32_t arkArgs[2] = { allyH, reinterpret_cast<uint32_t>(&g_savedAllyRoomKey[i]) };
                                InvokeNativeRaw(kNative_GET_KEY_FOR_CHAR_IN_ROOM, arkArgs, 2);
                            }
                        }
                    }
                }
            }

            std::string curAudio = g_cpAudio.ReadActiveCue();
            g_savedAudioCueSection = !curAudio.empty() ? curAudio : g_lastMissionAudioCue;
            // Fallback for iconic Bank Heist shootout if CutsceneScoreIV hadn't published yet
            if (g_savedAudioCueSection.empty() && act.missionName == "packie3" && act.targetStage >= 7)
                g_savedAudioCueSection = "CUE_IMBHST_BANK_HEIST";
            if (showHelp && (nowMs - g_lastCheckpointToastMs >= 4000))
            {
                ShowTopLeftHelpMessage(L"Checkpoint reached.", nowMs, true);
                g_lastCheckpointToastMs = nowMs;
            }
            if (logEvents)
            {
                auto rc = EnumerateMissionResources(mTid);
                char buf[300]{};
                std::snprintf(buf, sizeof(buf),
                    "STAGE CHECKPOINT REACHED [%s]: stage=%d (static[%d]) pos=(%.1f, %.1f, %.1f) hp=%.0f arm=%.0f res=(cars=%d peds=%d objs=%d other=%d)",
                    act.missionName.c_str(), act.targetStage, act.stageStaticIdx,
                    act.targetX, act.targetY, act.targetZ, act.targetHealth, act.targetArmor,
                    rc.cars, rc.peds, rc.objs, rc.other);
                LogLine(buf);
            }
            return;
        }

        if (act.type == lcp::ActionType::RestoreLoadoutOnly)
        {
            if (pPed >= 0x10000)
            {
                SafeWrite(reinterpret_cast<float*>(pPed + g_offPedHealth), act.targetHealth);
                SafeWrite(reinterpret_cast<float*>(pPed + g_offPedArmour), act.targetArmor);
            }
            int wepCount = 0;
            if (act.restoreWeapons)
            {
                uint32_t pid = 0, pPedH = 0;
                if (InvokeNativeRaw(kNative_GET_PLAYER_ID, nullptr, 0, &pid))
                {
                    uint32_t gpc[2] = { pid, reinterpret_cast<uint32_t>(&pPedH) };
                    if (InvokeNativeRaw(kNative_GET_PLAYER_CHAR, gpc, 2) && pPedH != 0)
                        wepCount = RestorePlayerWeapons(pPedH, act.targetWeapons);
                    // Refund hospital death fee on early Phone Retry too!
                    if (g_hasSavedCash)
                    {
                        uint32_t curCash = 0;
                        uint32_t scArgs[2] = { pid, reinterpret_cast<uint32_t>(&curCash) };
                        if (InvokeNativeRaw(kNative_STORE_SCORE, scArgs, 2))
                        {
                            int32_t diff = g_savedCash - static_cast<int32_t>(curCash);
                            if (diff > 0 && diff <= 250000)
                            {
                                uint32_t asArgs[2] = { pid, static_cast<uint32_t>(diff) };
                                InvokeNativeRaw(kNative_ADD_SCORE, asArgs, 2);
                            }
                        }
                    }
                }
            }
            // Also restore custom mission score (e.g. CUE_PM3_BANK_DRIVE) when retrying before Checkpoint #1!
            if (!g_lastMissionAudioCue.empty())
            {
                g_cpAudio.RequestRestoreCue(g_lastMissionAudioCue);
                if (logEvents)
                    LogLine("AUDIO SYNC (Early Retry) -> CutsceneScoreIV: Restoring [" + g_lastMissionAudioCue + "]");
            }
            if (logEvents)
            {
                char buf[256]{};
                std::snprintf(buf, sizeof(buf),
                    "PHONE RETRY LOADOUT RESTORED [%s]: hp=%.0f arm=%.0f weapons=%d (%s)",
                    act.missionName.c_str(), act.targetHealth, act.targetArmor, wepCount, act.reason.c_str());
                LogLine(buf);
            }
            return;
        }

        if (act.type == lcp::ActionType::ExecuteStageJump && pMissionStack >= 0x10000)
        {
            if (!act.preloadModels.empty())
            {
                // Request all skipped-stage models first so CREATE_CAR / CREATE_CHAR NEVER crashes!
                g_pendingJump.active = true;
                g_pendingJump.action = act;
                g_pendingJump.pMissionStack = pMissionStack;
                g_pendingJump.startedAtMs = nowMs;
                g_pendingJump.requested = false;
                g_retryFadeHeld = true;
                for (uint32_t mHash : act.preloadModels)
                    InvokeNativeRaw(kNative_REQUEST_MODEL, &mHash, 1);
                g_pendingJump.requested = true;
                return;
            }
            ExecuteFinalStageJump(act, pMissionStack, pPed, nowMs, fadeInMs, showHelp, subtleAudio, logEvents);
        }
    }

    uint32_t __fastcall HookedGtaThreadRun(void* self, void* /*edx*/, uint32_t opsToExecute)
    {
        uint32_t ret = g_origGtaThreadRun(self, opsToExecute);
        static thread_local bool s_inTick = false;
        if (!s_inTick)
        {
            s_inTick = true;
            OnMainScriptTick(self);
            s_inTick = false;
        }
        return ret;
    }

    void InitWorker()
    {
        uintptr_t registerCommandAddr = 0;
        uintptr_t gtaThreadVtable = 0;

        for (int attempt = 0; attempt < 30 && g_running.load(); ++attempt)
        {
            if (!g_pCutsceneState)
                if (auto* p = FindPattern("83 3D ? ? ? ? ? 75 ? 83 F8 ? 75 ? F3 0F 10 05 ? ? ? ? EB"))
                    g_pCutsceneState = *reinterpret_cast<uint32_t**>(p + 2);
            if (!g_pMenuActive)
                if (auto* p = FindPattern("80 3D ? ? ? ? ? 74 4B E8 ? ? ? ? 84 C0"))
                    g_pMenuActive = *reinterpret_cast<bool**>(p + 2);
            if (!g_pLoadscreenShown)
                if (auto* p = FindPattern("80 3D ? ? ? ? ? 53 56 8A FA"))
                    g_pLoadscreenShown = *reinterpret_cast<uint8_t**>(p + 2);
            if (!g_pPhoneDisplay)
                if (auto* p = FindPattern("C6 05 ? ? ? ? ? C6 05 ? ? ? ? ? C7 05 ? ? ? ? ? ? ? ? 8B 01"))
                    g_pPhoneDisplay = *reinterpret_cast<bool**>(p + 2);
            if (!g_pMusicVolPref)
            {
                if (auto* p = FindPattern("66 0F 6E 05 ? ? ? ? 83 3D ? ? ? ? 01"))
                {
                    g_pMusicVolPref = *reinterpret_cast<int32_t**>(p + 4);
                    g_pSfxVolPref = g_pMusicVolPref + 1;
                }
            }
            if (!g_pPlayerInFocus || !g_ppPlayers)
            {
                if (auto* p = FindPattern("8B 44 24 04 85 C0 75 18 A1"))
                {
                    g_pPlayerInFocus = *reinterpret_cast<int32_t**>(p + 9);
                    g_ppPlayers = *reinterpret_cast<uintptr_t**>(p + 21);
                    g_offPlayerPed = *reinterpret_cast<uint32_t*>(p + 34);
                }
            }
            if (!g_ppThreadsElements || !g_pThreadsCount)
            {
                if (auto* p = FindPattern("A1 ? ? ? ? 8B 0C B0 83 79 04 00 74 0C 8B 01 FF 50 10 66 8B 15 ? ? ? ?"))
                {
                    g_ppThreadsElements = *reinterpret_cast<uintptr_t**>(p + 1);
                    g_pThreadsCount = *reinterpret_cast<uint16_t**>(p + 22);
                }
            }
            if (!gtaThreadVtable)
            {
                if (auto* p = FindPattern("56 8B F1 E8 ? ? ? ? 8B CE C7 06 ? ? ? ? E8 ? ? ? ? C7 86 A8 00 00 00 00 00 00 00"))
                    gtaThreadVtable = *reinterpret_cast<uintptr_t*>(p + 12);
            }
            if (!registerCommandAddr)
            {
                if (auto* p = FindPattern("FF 74 24 08 FF 74 24 08 E8 ? ? ? ? 84 C0 75 13 6A 00 FF 74 24 08 68"))
                    registerCommandAddr = reinterpret_cast<uintptr_t>(p);
            }
            if (!g_ppCurrentThread)
            {
                if (auto* p = FindPattern("56 8B F1 39 35 ? ? ? ? 75 10 C7 46 6C"))
                    g_ppCurrentThread = *reinterpret_cast<uintptr_t**>(p + 5);
            }
            if (!g_ppScriptGlobals)
            {
                if (auto* p = FindPattern("A1 ? ? ? ? 89 44 24 4C A1 ? ? ? ? 89 44 24 44 8B 47 58"))
                    g_ppScriptGlobals = *reinterpret_cast<uintptr_t**>(p + 1);
            }
            if (!g_ppScriptHandlerMgr)
            {
                if (auto* p = FindPattern("57 8B F9 8B 0D ? ? ? ? 57 8B 01 FF 50 04"))
                    g_ppScriptHandlerMgr = *reinterpret_cast<uintptr_t**>(p + 5);
            }
            if (!g_pHudHelpBox || !g_fnSetHelpMessage)
            {
                if (auto* p = FindPattern("6A FF 6A 01 6A 00 FF 74 24 34 B9 ? ? ? ? 6A 00 6A 00 6A 00 6A 00 55 6A 00 6A 00 FF 74 24 50 6A 00 53 E8 ? ? ? ?"))
                {
                    g_pHudHelpBox = *reinterpret_cast<void**>(p + 11);
                    int32_t rel = *reinterpret_cast<int32_t*>(p + 36);
                    g_fnSetHelpMessage = reinterpret_cast<SetHelpMessageFn>(reinterpret_cast<uintptr_t>(p + 40) + rel);
                }
            }

            if (g_ppPlayers && g_ppThreadsElements && g_pThreadsCount && g_ppCurrentThread && gtaThreadVtable && registerCommandAddr)
                break;

            std::this_thread::sleep_for(std::chrono::milliseconds(400));
        }

        ResolveNatives(registerCommandAddr);

        LogLine(std::string("Pattern scan: cs=") + (g_pCutsceneState ? "OK" : "MISS") +
                " menu=" + (g_pMenuActive ? "OK" : "MISS") +
                " load=" + (g_pLoadscreenShown ? "OK" : "MISS") +
                " phone=" + (g_pPhoneDisplay ? "OK" : "MISS") +
                " vol=" + ((g_pMusicVolPref && g_pSfxVolPref) ? "OK" : "MISS") +
                " players=" + (g_ppPlayers ? "OK" : "MISS") +
                " threads=" + ((g_ppThreadsElements && g_pThreadsCount) ? "OK" : "MISS") +
                " curThr=" + (g_ppCurrentThread ? "OK" : "MISS") +
                " vtable=" + (gtaThreadVtable ? "OK" : "MISS") +
                " helpBox=" + ((g_pHudHelpBox && g_fnSetHelpMessage) ? "OK" : "MISS") +
                " natives=" + std::to_string(g_natives.size()) + "/64");

        if (!gtaThreadVtable || !g_ppThreadsElements || !g_pThreadsCount || g_natives.size() < 8)
        {
            LogLine("ERROR: Missing required GTA IV 1.2.0.59 patterns/natives. Hook NOT installed.");
            return;
        }

        // Install clean 4-byte vtable hook on GtaThread::vfn[3] (+0x0C, GtaThread::Tick called by scrThread::UpdateAll!)
        uintptr_t* runSlot = reinterpret_cast<uintptr_t*>(gtaThreadVtable + 12);
        DWORD oldProt = 0;
        if (VirtualProtect(runSlot, sizeof(uintptr_t), PAGE_READWRITE, &oldProt))
        {
            g_origGtaThreadRun = reinterpret_cast<GtaThreadRunFn>(*runSlot);
            *runSlot = reinterpret_cast<uintptr_t>(&HookedGtaThreadRun);
            VirtualProtect(runSlot, sizeof(uintptr_t), oldProt, &oldProt);
            g_pGtaThreadVtableRunSlot = runSlot;
            g_hookInstalled.store(true);
            LogLine("Main-thread GtaThread::Tick (vfn[3] +0x0C) vtable hook installed cleanly. True Stage Checkpoints ACTIVE!");
        }
        else
        {
            LogLine("ERROR: VirtualProtect failed on GtaThread vtable.");
        }
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    if (ul_reason_for_call == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(hModule);

        char path[MAX_PATH]{};
        GetModuleFileNameA(hModule, path, MAX_PATH);
        std::string fullPath(path);
        size_t pos = fullPath.find_last_of("\\/");
        g_baseDir = (pos != std::string::npos) ? fullPath.substr(0, pos) : ".";
        g_iniPath = g_baseDir + "\\LibertyCheckpointsIV.ini";
        g_logPath = g_baseDir + "\\LibertyCheckpointsIV.log";
        g_startTime = std::chrono::steady_clock::now();

        g_cpAudio.Init();
        LogLine("=== LibertyCheckpointsIV v0.4.3-alpha loaded (Wrapper-Switch Unwrap + Smooth Camera Snap + Live PC/Resource Telemetry) ===");
        LoadConfigFromDisk();

        g_running.store(true);
        g_initThread = std::thread(InitWorker);
    }
    else if (ul_reason_for_call == DLL_PROCESS_DETACH)
    {
        g_running.store(false);
        SetRetryAudioMuted(false);
        // Restore original vtable entry cleanly
        if (g_hookInstalled.load() && g_pGtaThreadVtableRunSlot && g_origGtaThreadRun)
        {
            DWORD oldProt = 0;
            if (VirtualProtect(g_pGtaThreadVtableRunSlot, sizeof(uintptr_t), PAGE_READWRITE, &oldProt))
            {
                *g_pGtaThreadVtableRunSlot = reinterpret_cast<uintptr_t>(g_origGtaThreadRun);
                VirtualProtect(g_pGtaThreadVtableRunSlot, sizeof(uintptr_t), oldProt, &oldProt);
            }
            g_hookInstalled.store(false);
        }
        if (lpReserved == nullptr && g_initThread.joinable())
            g_initThread.join();
        else if (g_initThread.joinable())
            g_initThread.detach();
        g_cpAudio.Shutdown();
        LogLine("=== LibertyCheckpointsIV v0.4.3-alpha unloaded ===");
    }
    return TRUE;
}
