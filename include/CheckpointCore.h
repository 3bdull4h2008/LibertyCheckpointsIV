#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace lcp
{
    // =========================================================================
    // Utility helpers
    // =========================================================================
    inline std::string ToLower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return s;
    }

    inline std::string Trim(std::string s)
    {
        auto notSpace = [](unsigned char c) { return !std::isspace(c); };
        s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
        s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
        return s;
    }

    inline bool ParseBool(const std::string& val, bool fallback)
    {
        std::string lo = ToLower(Trim(val));
        if (lo == "1" || lo == "true" || lo == "yes" || lo == "on") return true;
        if (lo == "0" || lo == "false" || lo == "no" || lo == "off") return false;
        return fallback;
    }

    inline bool TryParseInt(const std::string& val, int& out)
    {
        std::string t = Trim(val);
        if (t.empty() || t.size() > 32) return false;
        try
        {
            size_t idx = 0;
            int v = std::stoi(t, &idx, 0);
            if (idx != t.size()) return false;
            out = v;
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    inline bool TryParseFloat(const std::string& val, float& out)
    {
        std::string t = Trim(val);
        if (t.empty() || t.size() > 32) return false;
        try
        {
            size_t idx = 0;
            float v = std::stof(t, &idx);
            if (idx != t.size() || !std::isfinite(v)) return false;
            out = v;
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    inline std::vector<int> ParseIntList(const std::string& val)
    {
        std::vector<int> out;
        std::stringstream ss(val);
        std::string tok;
        while (std::getline(ss, tok, ','))
        {
            int v = 0;
            if (TryParseInt(tok, v))
                out.push_back(v);
        }
        return out;
    }

    inline std::vector<uint32_t> ParseUint32List(const std::string& val)
    {
        std::vector<uint32_t> out;
        std::stringstream ss(val);
        std::string tok;
        while (std::getline(ss, tok, ','))
        {
            std::string t = Trim(tok);
            if (t.empty() || t.size() > 32) continue;
            try
            {
                size_t idx = 0;
                unsigned long v = std::stoul(t, &idx, 0);
                if (idx == t.size() && v != 0)
                    out.push_back(static_cast<uint32_t>(v));
            }
            catch (...) {}
        }
        return out;
    }

    inline uint32_t ComputeCRC32(const uint8_t* data, size_t len)
    {
        uint32_t crc = 0xFFFFFFFFu;
        for (size_t i = 0; i < len; ++i)
        {
            crc ^= data[i];
            for (int b = 0; b < 8; ++b)
                crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
        return ~crc;
    }

    inline bool IsAllowedHotkey(int vk)
    {
        if (vk == 0) return true;
        if (vk >= 0x70 && vk <= 0x7B) return true; // F1..F12
        if (vk >= 0x60 && vk <= 0x69) return true; // Numpad 0..9
        if (vk == 0x21 || vk == 0x22 || vk == 0x23 || vk == 0x24 || vk == 0x2D || vk == 0x2E) return true;
        return false;
    }

    // =========================================================================
    // Real Mission Stage Checkpoint Configuration
    // =========================================================================
    struct MissionStageConfig
    {
        bool enabled = true;
        int stageStaticIdx = -1;              // Index of mission_stage in GtaThread::m_pStack
        int initDoneStage = 1;                // Stage reached right after Stage 0 spawns entities/allies
        int maxStageValue = 64;               // Sanity upper bound for stage values
        int finalStage = 999;                 // Stage at or above which mission is considered near completion
        std::vector<int> checkpointStages;    // Real GTA V-style milestone stages (e.g. 3, 7, 12, 13, 17)
        std::vector<int> allyStaticIndices;   // Mission ally Ped handles in m_pStack (e.g. Packie=1530, Derrick=1531)
        std::vector<uint32_t> preloadModels;  // Models requested by skipped stages (prevents CREATE_CAR/CHAR crash!)
    };

    struct Config
    {
        bool enabled = true;
        bool logEvents = true;
        bool phoneRetryStageJump = true;      // Jump to last saved stage when accepting GTA IV Phone Retry SMS!
        bool phoneRetryLoadoutRestore = true; // Restore pre-failure Armor & Health on Phone Retry SMS
        bool refillHealthOnRetry = false;     // 1 = always refill Health to 200 (Full) on Retry; 0 = restore saved HP
        bool refillArmorOnRetry = false;      // 1 = always refill Armor to 100 (Full) on Retry; 0 = restore saved Armor
        bool restoreWeaponsOnRetry = true;    // Save & restore all 8 weapon slots + exact ammo counts
        bool restoreVehicleOnRetry = true;    // If in a car at checkpoint, respawn same vehicle & warp Niko in
        bool restoreTimeOnRetry = true;       // Save & restore exact in-game time (hour:minute)
        bool warpMissionAllies = true;        // Warp Packie/Derrick/allies alongside Niko on stage jump
        bool showHelpNotifications = true;    // Native GTA IV top-left help box + native notification sound!
        bool subtleAudioCue = false;          // Extra Windows beep (keep 0; top-left box already plays GTA IV's native sound)

        int phoneRetryWindowMs = 600000;      // 10 minutes after failure to accept Phone Retry SMS
        int stageJumpWaitTimeoutMs = 45000;   // Max time to wait for Stage 0 init on retry before cancelling safely
        int minMissionTimeBeforeSaveMs = 15000; // Ignore post-intro setup stages within first 15s of mission start!
        int fadeInDurationMs = 600;           // GTA IV native screen fade-in after stage jump
        float restoredMinHealth = 180.0f;     // Minimum health granted on stage checkpoint retry (100=dead, 200=full)

        // Optional hotkeys (0 = disabled)
        int clearCheckpointKey = 0x76;        // F7: Clear saved checkpoint (force full mission restart on next Phone Retry)
        int reloadConfigKey = 0x77;           // F8: Hot-reload INI

        // Per-mission stage definitions keyed by lowercase script name (e.g. "packie3")
        std::unordered_map<std::string, MissionStageConfig> missions;
    };

    inline void SanitizeConfig(Config& c)
    {
        c.phoneRetryWindowMs = std::clamp(c.phoneRetryWindowMs, 15000, 1800000);
        c.stageJumpWaitTimeoutMs = std::clamp(c.stageJumpWaitTimeoutMs, 3000, 45000);
        c.minMissionTimeBeforeSaveMs = std::clamp(c.minMissionTimeBeforeSaveMs, 0, 120000);
        c.fadeInDurationMs = std::clamp(c.fadeInDurationMs, 0, 3000);
        c.restoredMinHealth = std::clamp(c.restoredMinHealth, 125.0f, 200.0f);

        if (!IsAllowedHotkey(c.clearCheckpointKey)) c.clearCheckpointKey = 0x76;
        if (!IsAllowedHotkey(c.reloadConfigKey)) c.reloadConfigKey = 0x77;
        if (c.reloadConfigKey != 0 && c.reloadConfigKey == c.clearCheckpointKey)
            c.reloadConfigKey = 0;

        for (auto it = c.missions.begin(); it != c.missions.end(); )
        {
            auto& m = it->second;
            // Validate static index bounds (GTA IV max stack/statics < 16384)
            if (m.stageStaticIdx < 0 || m.stageStaticIdx >= 16384)
            {
                it = c.missions.erase(it);
                continue;
            }
            m.initDoneStage = std::clamp(m.initDoneStage, 0, 50);
            m.maxStageValue = std::clamp(m.maxStageValue, 2, 200);

            // Sanitize & deduplicate checkpoint milestone stages
            std::vector<int> cleanStages;
            for (int st : m.checkpointStages)
            {
                if (st > m.initDoneStage && st <= m.maxStageValue)
                    cleanStages.push_back(st);
            }
            std::sort(cleanStages.begin(), cleanStages.end());
            cleanStages.erase(std::unique(cleanStages.begin(), cleanStages.end()), cleanStages.end());
            m.checkpointStages = std::move(cleanStages);

            // Sanitize ally static indices
            std::vector<int> cleanAllies;
            for (int idx : m.allyStaticIndices)
            {
                if (idx >= 0 && idx < 16384 && idx != m.stageStaticIdx)
                    cleanAllies.push_back(idx);
            }
            std::sort(cleanAllies.begin(), cleanAllies.end());
            cleanAllies.erase(std::unique(cleanAllies.begin(), cleanAllies.end()), cleanAllies.end());
            if (cleanAllies.size() > 8) cleanAllies.resize(8);
            m.allyStaticIndices = std::move(cleanAllies);

            std::sort(m.preloadModels.begin(), m.preloadModels.end());
            m.preloadModels.erase(std::unique(m.preloadModels.begin(), m.preloadModels.end()), m.preloadModels.end());
            if (m.preloadModels.size() > 24) m.preloadModels.resize(24);

            ++it;
        }
    }

    inline Config ParseConfigStream(std::istream& in, std::vector<std::string>* warnings = nullptr)
    {
        Config c;
        std::string section;
        std::string line;
        int lineNum = 0;

        while (std::getline(in, line))
        {
            ++lineNum;
            if (line.size() > 1024)
            {
                if (warnings) warnings->push_back("Line " + std::to_string(lineNum) + " too long; skipped.");
                continue;
            }
            size_t comment = line.find_first_of(";#");
            if (comment != std::string::npos) line = line.substr(0, comment);
            line = Trim(line);
            if (line.empty()) continue;

            if (line.front() == '[' && line.back() == ']')
            {
                section = ToLower(Trim(line.substr(1, line.size() - 2)));
                continue;
            }

            size_t eq = line.find('=');
            if (eq == std::string::npos)
            {
                if (warnings) warnings->push_back("Line " + std::to_string(lineNum) + " missing '='; ignored.");
                continue;
            }

            std::string key = ToLower(Trim(line.substr(0, eq)));
            std::string val = Trim(line.substr(eq + 1));
            if (key.empty()) continue;

            int iv = 0;
            float fv = 0.0f;

            if (section == "settings" || section.empty())
            {
                if (key == "enabled") c.enabled = ParseBool(val, c.enabled);
                else if (key == "logevents") c.logEvents = ParseBool(val, c.logEvents);
                else if (key == "phoneretrystagejump") c.phoneRetryStageJump = ParseBool(val, c.phoneRetryStageJump);
                else if (key == "phoneretryloadoutrestore") c.phoneRetryLoadoutRestore = ParseBool(val, c.phoneRetryLoadoutRestore);
                else if (key == "refillhealthonretry") c.refillHealthOnRetry = ParseBool(val, c.refillHealthOnRetry);
                else if (key == "refillarmoronretry") c.refillArmorOnRetry = ParseBool(val, c.refillArmorOnRetry);
                else if (key == "restoreweaponsonretry") c.restoreWeaponsOnRetry = ParseBool(val, c.restoreWeaponsOnRetry);
                else if (key == "restorevehicleonretry") c.restoreVehicleOnRetry = ParseBool(val, c.restoreVehicleOnRetry);
                else if (key == "restoretimeonretry") c.restoreTimeOnRetry = ParseBool(val, c.restoreTimeOnRetry);
                else if (key == "warpmissionallies") c.warpMissionAllies = ParseBool(val, c.warpMissionAllies);
                else if (key == "showhelpnotifications") c.showHelpNotifications = ParseBool(val, c.showHelpNotifications);
                else if (key == "subtleaudiocue") c.subtleAudioCue = ParseBool(val, c.subtleAudioCue);
                else if (key == "phoneretrywindowms" && TryParseInt(val, iv)) c.phoneRetryWindowMs = iv;
                else if (key == "stagejumpwaittimeoutms" && TryParseInt(val, iv)) c.stageJumpWaitTimeoutMs = iv;
                else if (key == "minmissiontimebeforesavems" && TryParseInt(val, iv)) c.minMissionTimeBeforeSaveMs = iv;
                else if (key == "fadeindurationms" && TryParseInt(val, iv)) c.fadeInDurationMs = iv;
                else if (key == "restoredminhealth" && TryParseFloat(val, fv)) c.restoredMinHealth = fv;
                else if (key == "clearcheckpointkey" && TryParseInt(val, iv)) c.clearCheckpointKey = iv;
                else if (key == "reloadconfigkey" && TryParseInt(val, iv)) c.reloadConfigKey = iv;
                else if (warnings)
                {
                    warnings->push_back("Line " + std::to_string(lineNum) + " invalid/unknown setting '" + key + "=" + val + "'");
                }
            }
            else if (section.rfind("mission.", 0) == 0)
            {
                std::string mName = section.substr(8);
                if (mName.empty() || mName.size() > 24) continue;
                MissionStageConfig& mc = c.missions[mName];
                if (key == "enabled") mc.enabled = ParseBool(val, mc.enabled);
                else if (key == "stagestaticidx" && TryParseInt(val, iv)) mc.stageStaticIdx = iv;
                else if (key == "initdonestage" && TryParseInt(val, iv)) mc.initDoneStage = iv;
                else if (key == "maxstagevalue" && TryParseInt(val, iv)) mc.maxStageValue = iv;
                else if (key == "finalstage" && TryParseInt(val, iv)) mc.finalStage = iv;
                else if (key == "checkpointstages") mc.checkpointStages = ParseIntList(val);
                else if (key == "allystaticindices") mc.allyStaticIndices = ParseIntList(val);
                else if (key == "preloadmodels") mc.preloadModels = ParseUint32List(val);
            }
        }

        SanitizeConfig(c);
        return c;
    }

    inline Config LoadConfigFile(const std::string& path, std::vector<std::string>* warnings = nullptr)
    {
        std::ifstream f(path);
        if (!f.is_open())
        {
            Config def;
            SanitizeConfig(def);
            return def;
        }
        return ParseConfigStream(f, warnings);
    }

    struct WeaponSlotData
    {
        uint32_t weaponId = 0;
        uint32_t ammo = 0;
    };

    // =========================================================================
    // Stage Checkpoint Snapshot (CRC32 Protected — Full Logical World State)
    // =========================================================================
    struct StageCheckpointSnapshot
    {
        bool valid = false;
        uint64_t sessionId = 0;
        char missionName[24] = {};
        int32_t stageStaticIdx = -1;
        int32_t checkpointStage = 0;   // Exact Rockstar mission_stage reached!

        float x = 0.0f, y = 0.0f, z = 0.0f;
        float heading = 0.0f;
        float health = 200.0f;
        float armor = 0.0f;
        int32_t wantedLevel = 0;
        int32_t timeHour = -1;
        int32_t timeMinute = -1;
        uint32_t vehicleModelHash = 0; // 0 = on foot
        WeaponSlotData weapons[8] = {};
        int64_t savedAtMs = 0;

        uint32_t crc32 = 0;

        uint32_t ComputePayloadCRC() const
        {
            const auto* start = reinterpret_cast<const uint8_t*>(this);
            size_t len = offsetof(StageCheckpointSnapshot, crc32);
            return ComputeCRC32(start, len);
        }

        void Seal()
        {
            valid = true;
            crc32 = ComputePayloadCRC();
        }

        bool VerifyIntegrity() const
        {
            if (!valid) return false;
            if (missionName[0] == '\0') return false;
            if (stageStaticIdx < 0 || stageStaticIdx >= 16384) return false;
            if (checkpointStage <= 0) return false;
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
            if (z < -30.0f || z > 600.0f) return false;
            if (!std::isfinite(health) || health < 101.0f || health > 250.0f) return false;
            if (!std::isfinite(armor) || armor < 0.0f || armor > 150.0f) return false;
            return crc32 == ComputePayloadCRC();
        }
    };

    // =========================================================================
    // Per-Tick Main-Thread Observation
    // =========================================================================
    struct GameObservation
    {
        int64_t nowMs = 0;
        bool gameValid = false;
        bool inCutscene = false;
        bool menuActive = false;
        bool loading = false;
        bool phoneOpen = false;
        bool isWastedOrBusted = false;

        bool missionActive = false;
        uint32_t missionThreadId = 0;
        std::string missionName;
        bool hasStageValue = false;
        int32_t currentStage = 0;

        float health = 200.0f;
        float armor = 0.0f;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float heading = 0.0f;
        int32_t wantedLevel = 0;
        int32_t timeHour = -1;
        int32_t timeMinute = -1;
        uint32_t vehicleModelHash = 0;
        WeaponSlotData weapons[8] = {};

        bool clearCheckpointPressed = false;
        bool forceFullRestartHeld = false; // e.g., holding Shift while accepting Phone Retry
    };

    enum class ActionType
    {
        None = 0,
        StageCheckpointReached,   // Informational: player reached a real milestone stage!
        ExecuteStageJump,         // Phone Retry accepted -> jump m_pStack[stageStaticIdx] to saved stage + warp player & allies!
        RestoreLoadoutOnly        // Non-stage-mapped mission Phone Retry -> restore pre-failure armor/health only
    };

    struct EngineAction
    {
        ActionType type = ActionType::None;
        std::string missionName;
        int32_t stageStaticIdx = -1;
        int32_t targetStage = 0;
        float targetX = 0.0f, targetY = 0.0f, targetZ = 0.0f;
        float targetHeading = 0.0f;
        float targetHealth = 200.0f;
        float targetArmor = 0.0f;
        int32_t targetWantedLevel = 0;
        bool restoreTime = false;
        int32_t targetHour = -1;
        int32_t targetMinute = -1;
        bool restoreVehicle = false;
        uint32_t targetVehicleModel = 0;
        bool restoreWeapons = false;
        WeaponSlotData targetWeapons[8] = {};
        std::vector<int> allyStaticIndices;
        std::vector<uint32_t> preloadModels;
        std::string reason;
    };

    enum class EngineState
    {
        Idle = 0,
        MissionActive,
        FailedPendingPhoneRetry,
        PendingStageJump
    };

    // =========================================================================
    // True Stage-Checkpoint Finite State Machine (Zero timed saving!)
    // =========================================================================
    class StageCheckpointEngine
    {
    public:
        explicit StageCheckpointEngine(const Config& cfg = Config{}) : cfg_(cfg)
        {
            SanitizeConfig(cfg_);
        }

        void UpdateConfig(const Config& cfg)
        {
            cfg_ = cfg;
            SanitizeConfig(cfg_);
        }

        const Config& GetConfig() const { return cfg_; }
        EngineState GetState() const { return state_; }
        const StageCheckpointSnapshot& GetActiveCheckpoint() const { return activeCp_; }
        const StageCheckpointSnapshot& GetPendingRetryCheckpoint() const { return failedCp_; }
        uint64_t GetSessionId() const { return sessionId_; }

        const MissionStageConfig* FindMissionConfig(const std::string& missionLower) const
        {
            auto it = cfg_.missions.find(missionLower);
            return (it != cfg_.missions.end()) ? &it->second : nullptr;
        }

        void ResetAll(bool bumpSession = true)
        {
            if (bumpSession) ++sessionId_;
            state_ = EngineState::Idle;
            activeCp_ = StageCheckpointSnapshot{};
            failedCp_ = StageCheckpointSnapshot{};
            activeMissionName_.clear();
            activeThreadId_ = 0;
            lastArmorBeforeFail_ = 0.0f;
            lastHealthBeforeFail_ = 200.0f;
            std::memset(lastWeaponsBeforeFail_, 0, sizeof(lastWeaponsBeforeFail_));
            failedAtMs_ = 0;
            retryStartedAtMs_ = 0;
            lastStageJumpAtMs_ = -1000000;
            sawPhoneAfterFail_ = false;
            wasWastedDuringMission_ = false;
            highestStageSeen_ = -1;
            clearedUpToStage_ = 0;
        }

        void ClearSavedCheckpoints()
        {
            clearedUpToStage_ = std::max(clearedUpToStage_, std::max(activeCp_.checkpointStage, highestStageSeen_));
            activeCp_ = StageCheckpointSnapshot{};
            failedCp_ = StageCheckpointSnapshot{};
            if (state_ == EngineState::FailedPendingPhoneRetry || state_ == EngineState::PendingStageJump)
                state_ = activeMissionName_.empty() ? EngineState::Idle : EngineState::MissionActive;
        }

        EngineAction Tick(const GameObservation& obs)
        {
            EngineAction act{};
            if (!cfg_.enabled)
                return act;

            // 1. Loading screen -> save loaded or new game -> wipe stale checkpoints!
            if (obs.loading)
            {
                if (state_ != EngineState::Idle || activeCp_.valid || failedCp_.valid)
                    ResetAll(true);
                return act;
            }

            if (obs.clearCheckpointPressed)
            {
                ClearSavedCheckpoints();
                return act;
            }

            if (!obs.gameValid || obs.menuActive)
                return act;

            // 2. Mission NOT active
            if (!obs.missionActive)
            {
                if (state_ == EngineState::MissionActive || state_ == EngineState::PendingStageJump)
                {
                    // INSTANT-FAIL CIRCUIT BREAKER:
                    // If the mission failed within 6 seconds of executing a Stage Jump, that stage has an
                    // unmapped entity/escort dependency (e.g. "left VIP behind" / "lost convoy").
                    // Auto-clear the stage checkpoint so the next Phone Retry cleanly restarts from Stage 0
                    // (with loadout/cash/weapons still restored) instead of looping instant-fails!
                    bool instantFailAfterJump = (lastStageJumpAtMs_ > 0 && (obs.nowMs - lastStageJumpAtMs_) < 6000);
                    if (instantFailAfterJump)
                    {
                        failedCp_ = StageCheckpointSnapshot{};
                        lastStageJumpAtMs_ = -1000000;
                    }
                    else if (state_ == EngineState::PendingStageJump && failedCp_.VerifyIntegrity())
                    {
                        // Keep existing failedCp_ intact!
                    }
                    else if (activeCp_.VerifyIntegrity())
                    {
                        failedCp_ = activeCp_;
                    }
                    else
                    {
                        failedCp_ = StageCheckpointSnapshot{};
                    }
                    failedMissionName_ = activeMissionName_;
                    failedAtMs_ = obs.nowMs;
                    sawPhoneAfterFail_ = false;
                    state_ = EngineState::FailedPendingPhoneRetry;

                    activeCp_ = StageCheckpointSnapshot{};
                    activeMissionName_.clear();
                    activeThreadId_ = 0;
                    wasWastedDuringMission_ = false;
                    highestStageSeen_ = -1;
                    clearedUpToStage_ = 0;
                }
                else if (state_ == EngineState::FailedPendingPhoneRetry)
                {
                    if (obs.phoneOpen)
                        sawPhoneAfterFail_ = true;

                    if (obs.nowMs - failedAtMs_ > cfg_.phoneRetryWindowMs)
                    {
                        failedCp_ = StageCheckpointSnapshot{};
                        failedMissionName_.clear();
                        state_ = EngineState::Idle;
                    }
                }
                return act;
            }

            // 3. Mission IS active
            std::string mName = ToLower(Trim(obs.missionName));
            if (mName.empty())
                return act;

            const MissionStageConfig* mc = FindMissionConfig(mName);
            bool isNewThread = (mName != activeMissionName_) || (obs.missionThreadId != activeThreadId_);

            if (isNewThread)
            {
                bool isPhoneRetry = (state_ == EngineState::FailedPendingPhoneRetry) &&
                                    (failedMissionName_ == mName) &&
                                    ((obs.nowMs - failedAtMs_) <= cfg_.phoneRetryWindowMs) &&
                                    !obs.forceFullRestartHeld;

                activeMissionName_ = mName;
                activeThreadId_ = obs.missionThreadId;
                missionStartedAtMs_ = obs.nowMs;
                activeCp_ = StageCheckpointSnapshot{};
                wasWastedDuringMission_ = false;
                highestStageSeen_ = -1;
                clearedUpToStage_ = 0;

                if (isPhoneRetry && mc != nullptr)
                {
                    if (cfg_.phoneRetryStageJump &&
                        mc->enabled &&
                        failedCp_.VerifyIntegrity() &&
                        failedCp_.sessionId == sessionId_ &&
                        std::string(failedCp_.missionName) == mName)
                    {
                        // Wait cleanly for Stage 0 to finish spawning allies/entities before jumping!
                        state_ = EngineState::PendingStageJump;
                        retryStartedAtMs_ = obs.nowMs;
                        return act;
                    }
                    else if (cfg_.phoneRetryLoadoutRestore)
                    {
                        // Verified story mission failed before Checkpoint #1 (or stage-jump disabled):
                        // restore armor/health/weapons cleanly!
                        // NOTE: Repeatable side activities / dates / races (mc == nullptr) are NEVER touched!
                        state_ = EngineState::MissionActive;
                        failedCp_ = StageCheckpointSnapshot{};
                        failedMissionName_.clear();

                        act.type = ActionType::RestoreLoadoutOnly;
                        act.missionName = mName;
                        act.targetHealth = cfg_.refillHealthOnRetry
                            ? 200.0f
                            : std::clamp(std::max(lastHealthBeforeFail_, cfg_.restoredMinHealth), 125.0f, 200.0f);
                        act.targetArmor = cfg_.refillArmorOnRetry
                            ? 100.0f
                            : std::clamp(lastArmorBeforeFail_, 0.0f, 100.0f);
                        if (cfg_.restoreWeaponsOnRetry)
                        {
                            act.restoreWeapons = true;
                            std::memcpy(act.targetWeapons, lastWeaponsBeforeFail_, sizeof(act.targetWeapons));
                        }
                        act.reason = "Native Phone Retry -> restored story mission loadout";
                        return act;
                    }
                }

                // Started fresh mission (not a retry) -> discard old failed state & stale weapons
                failedCp_ = StageCheckpointSnapshot{};
                failedMissionName_.clear();
                std::memset(lastWeaponsBeforeFail_, 0, sizeof(lastWeaponsBeforeFail_));
                state_ = EngineState::MissionActive;
            }

            if (obs.isWastedOrBusted)
            {
                wasWastedDuringMission_ = true;
                return act;
            }

            // Track pre-failure loadout while alive & healthy
            if (std::isfinite(obs.health) && obs.health > 110.0f)
                lastHealthBeforeFail_ = std::clamp(obs.health, 125.0f, 200.0f);
            if (std::isfinite(obs.armor) && obs.armor >= 0.0f)
                lastArmorBeforeFail_ = std::clamp(obs.armor, 0.0f, 100.0f);
            for (int i = 0; i < 8; ++i)
            {
                if (obs.weapons[i].weaponId != 0)
                    lastWeaponsBeforeFail_[i] = obs.weapons[i];
            }

            // 4. Execute Pending Stage Jump once Stage 0 init finishes!
            if (state_ == EngineState::PendingStageJump)
            {
                // Safety timeout: never hang forever if Stage 0 behaves unexpectedly
                if (obs.nowMs - retryStartedAtMs_ > cfg_.stageJumpWaitTimeoutMs)
                {
                    failedCp_ = StageCheckpointSnapshot{};
                    failedMissionName_.clear();
                    state_ = EngineState::MissionActive;
                    return act;
                }

                if (!mc || !failedCp_.VerifyIntegrity() || !obs.hasStageValue)
                    return act;

                // If the mission already naturally reached/passed the checkpoint stage on retry
                // (e.g. roman2 going 0 -> 2 when checkpointStage == 2), cancel PendingStageJump IMMEDIATELY
                // instead of sitting stuck for 45s until timeout and causing a mid-drive fade + duplicate save!
                if (!obs.inCutscene && obs.currentStage >= failedCp_.checkpointStage)
                {
                    clearedUpToStage_ = std::max(clearedUpToStage_, failedCp_.checkpointStage);
                    failedCp_ = StageCheckpointSnapshot{};
                    failedMissionName_.clear();
                    state_ = EngineState::MissionActive;
                    return act;
                }

                // Wait until Rockstar's Stage 0 init completes (stage >= initDoneStage) and not in cutscene
                if (!obs.inCutscene && obs.currentStage >= mc->initDoneStage && obs.currentStage < failedCp_.checkpointStage)
                {
                    act.type = ActionType::ExecuteStageJump;
                    act.missionName = mName;
                    act.stageStaticIdx = failedCp_.stageStaticIdx;
                    act.targetStage = failedCp_.checkpointStage;
                    act.targetX = failedCp_.x;
                    act.targetY = failedCp_.y;
                    act.targetZ = failedCp_.z + 0.15f;
                    act.targetHeading = failedCp_.heading;
                    act.targetHealth = cfg_.refillHealthOnRetry
                        ? 200.0f
                        : std::clamp(std::max(failedCp_.health, cfg_.restoredMinHealth), 125.0f, 200.0f);
                    act.targetArmor = cfg_.refillArmorOnRetry
                        ? 100.0f
                        : std::clamp(failedCp_.armor, 0.0f, 100.0f);
                    act.targetWantedLevel = failedCp_.wantedLevel;
                    if (cfg_.restoreTimeOnRetry && failedCp_.timeHour >= 0 && failedCp_.timeHour < 24 &&
                        failedCp_.timeMinute >= 0 && failedCp_.timeMinute < 60)
                    {
                        act.restoreTime = true;
                        act.targetHour = failedCp_.timeHour;
                        act.targetMinute = failedCp_.timeMinute;
                    }
                    if (cfg_.restoreVehicleOnRetry && failedCp_.vehicleModelHash != 0)
                    {
                        act.restoreVehicle = true;
                        act.targetVehicleModel = failedCp_.vehicleModelHash;
                    }
                    if (cfg_.restoreWeaponsOnRetry)
                    {
                        act.restoreWeapons = true;
                        std::memcpy(act.targetWeapons, failedCp_.weapons, sizeof(act.targetWeapons));
                    }
                    if (cfg_.warpMissionAllies)
                        act.allyStaticIndices = mc->allyStaticIndices;
                    act.preloadModels = mc->preloadModels;
                    act.reason = sawPhoneAfterFail_
                        ? "Phone Retry SMS accepted -> jumped directly to saved mission stage"
                        : "Mission Retry detected -> jumped directly to saved mission stage";

                    // Keep the checkpoint active so dying again in the same stage can retry the same stage!
                    activeCp_ = failedCp_;
                    highestStageSeen_ = failedCp_.checkpointStage;
                    lastStageJumpAtMs_ = obs.nowMs;
                    failedCp_ = StageCheckpointSnapshot{};
                    failedMissionName_.clear();
                    state_ = EngineState::MissionActive;
                    return act;
                }
                return act;
            }

            // 5. Normal Mission Progress -> Watch for REAL GTA V-style Milestone Stage transitions!
            if (!mc || !mc->enabled || !obs.hasStageValue)
                return act;

            if (obs.currentStage < 0 || obs.currentStage > mc->maxStageValue)
                return act;

            if (obs.currentStage > highestStageSeen_)
                highestStageSeen_ = obs.currentStage;

            // Match ONLY an EXACT configured milestone stage that the player actually entered!
            // Never save an unvisited skipped branch (e.g. finale1a going 1 -> 3 must NOT save stage 2).
            int reachedMilestone = 0;
            for (int ms : mc->checkpointStages)
            {
                if (obs.currentStage == ms)
                {
                    reachedMilestone = ms;
                    break;
                }
            }

            // Commit ONLY when we advance to a NEW, HIGHER real milestone stage (and not within first MinMissionTimeBeforeSaveMs!)
            if (reachedMilestone > 0 &&
                reachedMilestone > clearedUpToStage_ &&
                (obs.nowMs - missionStartedAtMs_) >= cfg_.minMissionTimeBeforeSaveMs &&
                (!activeCp_.valid || reachedMilestone > activeCp_.checkpointStage) &&
                !obs.inCutscene &&
                std::isfinite(obs.x) && std::isfinite(obs.y) && std::isfinite(obs.z) &&
                obs.z > -25.0f && obs.z < 550.0f &&
                std::isfinite(obs.health) && obs.health > 105.0f)
            {
                StageCheckpointSnapshot snap{};
                snap.sessionId = sessionId_;
                size_t copyLen = std::min<size_t>(mName.size(), sizeof(snap.missionName) - 1);
                std::memcpy(snap.missionName, mName.data(), copyLen);
                snap.missionName[copyLen] = '\0';
                snap.stageStaticIdx = mc->stageStaticIdx;
                snap.checkpointStage = reachedMilestone;
                snap.x = obs.x;
                snap.y = obs.y;
                snap.z = obs.z;
                snap.heading = std::isfinite(obs.heading) ? obs.heading : 0.0f;
                snap.health = std::clamp(obs.health, 125.0f, 200.0f);
                snap.armor = std::clamp(obs.armor, 0.0f, 100.0f);
                snap.wantedLevel = std::clamp(obs.wantedLevel, 0, 6);
                snap.timeHour = (obs.timeHour >= 0 && obs.timeHour < 24) ? obs.timeHour : -1;
                snap.timeMinute = (obs.timeMinute >= 0 && obs.timeMinute < 60) ? obs.timeMinute : -1;
                snap.vehicleModelHash = obs.vehicleModelHash;
                std::memcpy(snap.weapons, obs.weapons, sizeof(snap.weapons));
                snap.savedAtMs = obs.nowMs;
                snap.Seal();

                if (snap.VerifyIntegrity())
                {
                    activeCp_ = snap;
                    act.type = ActionType::StageCheckpointReached;
                    act.missionName = mName;
                    act.stageStaticIdx = snap.stageStaticIdx;
                    act.targetStage = snap.checkpointStage;
                    act.targetX = snap.x;
                    act.targetY = snap.y;
                    act.targetZ = snap.z;
                    act.targetHealth = snap.health;
                    act.targetArmor = snap.armor;
                    act.reason = "Reached official mission stage checkpoint";
                }
            }

            return act;
        }

    private:
        Config cfg_;
        EngineState state_ = EngineState::Idle;
        uint64_t sessionId_ = 1;
        StageCheckpointSnapshot activeCp_{};
        StageCheckpointSnapshot failedCp_{};
        std::string activeMissionName_;
        std::string failedMissionName_;
        uint32_t activeThreadId_ = 0;
        float lastHealthBeforeFail_ = 200.0f;
        float lastArmorBeforeFail_ = 0.0f;
        WeaponSlotData lastWeaponsBeforeFail_[8] = {};
        int64_t failedAtMs_ = 0;
        int64_t retryStartedAtMs_ = 0;
        int64_t lastStageJumpAtMs_ = -1000000;
        int64_t missionStartedAtMs_ = 0;
        bool sawPhoneAfterFail_ = false;
        bool wasWastedDuringMission_ = false;
        int32_t highestStageSeen_ = -1;
        int32_t clearedUpToStage_ = 0;
    };
}
