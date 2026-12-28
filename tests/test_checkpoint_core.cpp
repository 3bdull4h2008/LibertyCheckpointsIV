#include <cmath>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "CheckpointCore.h"

using namespace lcp;

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")\n"; \
        ++g_failed; \
        return; \
    } \
} while (0)

static Config MakePackie3Config()
{
    Config c;
    MissionStageConfig m;
    m.enabled = true;
    m.stageStaticIdx = 740;
    m.initDoneStage = 1;
    m.maxStageValue = 18;
    m.finalStage = 17;
    m.checkpointStages = { 3, 6, 11, 13, 17 };
    m.allyStaticIndices = { 1530, 1531 };
    c.minMissionTimeBeforeSaveMs = 0; // Individual tests control timestamps explicitly
    c.missions["packie3"] = m;
    SanitizeConfig(c);
    return c;
}

static GameObservation MakeObs(int64_t t, const std::string& mission, uint32_t tid, int stage, float x = 15.0f, float y = -45.0f, float z = 14.0f)
{
    GameObservation o{};
    o.nowMs = t;
    o.gameValid = true;
    o.missionActive = true;
    o.missionThreadId = tid;
    o.missionName = mission;
    o.hasStageValue = true;
    o.currentStage = stage;
    o.health = 195.0f;
    o.armor = 80.0f;
    o.x = x; o.y = y; o.z = z;
    return o;
}

void TestBadIniInputAndSanitization()
{
    std::string garbage =
        "[Settings]\n"
        "Enabled = not_a_bool\n"
        "PhoneRetryWindowMs = -500\n"
        "StageJumpWaitTimeoutMs = 999999\n"
        "RestoredMinHealth = NaN\n"
        "ClearCheckpointKey = 0x1B ; ESC rejected!\n"
        "ReloadConfigKey = 0x76 ; collides with default F7!\n"
        "MalformedLine\n"
        "[Mission.badmission]\n"
        "StageStaticIdx = -5\n"
        "[Mission.packie3]\n"
        "StageStaticIdx = 740\n"
        "InitDoneStage = 1\n"
        "MaxStageValue = 18\n"
        "CheckpointStages = 13, 3, 3, 0, -2, 99, 6\n"
        "AllyStaticIndices = 1531, 1530, 740, -1, 99999, 1530\n";

    std::istringstream iss(garbage);
    std::vector<std::string> warnings;
    Config c = ParseConfigStream(iss, &warnings);

    CHECK(c.enabled == true, "Invalid bool falls back to true");
    CHECK(c.phoneRetryWindowMs == 15000, "Negative window clamped to 15000");
    CHECK(c.stageJumpWaitTimeoutMs == 45000, "Huge timeout clamped to 45000");
    CHECK(std::isfinite(c.restoredMinHealth) && c.restoredMinHealth == 180.0f, "NaN health rejected");
    CHECK(c.clearCheckpointKey == 0x76, "ESC hotkey rejected -> F7");
    CHECK(c.reloadConfigKey == 0, "Colliding reload hotkey cleared");
    CHECK(c.missions.count("badmission") == 0, "Negative StageStaticIdx mission purged");
    CHECK(c.missions.count("packie3") == 1, "Valid packie3 mission kept");
    const auto& p3 = c.missions["packie3"];
    CHECK(p3.checkpointStages.size() == 3 && p3.checkpointStages[0] == 3 && p3.checkpointStages[1] == 6 && p3.checkpointStages[2] == 13,
          "CheckpointStages sorted, deduplicated, and out-of-range stripped");
    CHECK(p3.allyStaticIndices.size() == 2 && p3.allyStaticIndices[0] == 1530 && p3.allyStaticIndices[1] == 1531,
          "AllyStaticIndices deduplicated and invalid/stageStaticIdx stripped");
    ++g_passed;
}

void TestOnlySavesAtRealMilestonesNotTimed()
{
    StageCheckpointEngine eng(MakePackie3Config());
    // Stage 0, 1, 2 -> NOT checkpoint milestones -> must NEVER save!
    CHECK(eng.Tick(MakeObs(1000, "packie3", 10, 0)).type == ActionType::None, "Stage 0 does not save");
    CHECK(eng.Tick(MakeObs(25000, "packie3", 10, 1)).type == ActionType::None, "Stage 1 after 25s still does not save");
    CHECK(eng.Tick(MakeObs(60000, "packie3", 10, 2)).type == ActionType::None, "Stage 2 after 60s still does not save");
    CHECK(!eng.GetActiveCheckpoint().valid, "No checkpoint before Stage 3");

    // Stage 3 (Arrive at Bank) -> REAL checkpoint milestone!
    auto a3 = eng.Tick(MakeObs(65000, "packie3", 10, 3, 15.0f, -45.0f, 14.0f));
    CHECK(a3.type == ActionType::StageCheckpointReached, "Saves immediately upon reaching Stage 3");
    CHECK(a3.targetStage == 3, "Saved stage is 3");

    // Staying in Stage 3 or Stage 4 -> does NOT re-save!
    CHECK(eng.Tick(MakeObs(90000, "packie3", 10, 3)).type == ActionType::None, "No duplicate save in Stage 3");
    CHECK(eng.Tick(MakeObs(110000, "packie3", 10, 4)).type == ActionType::None, "Stage 4 is not a new milestone");
    CHECK(eng.Tick(MakeObs(120000, "packie3", 10, 7)).type == ActionType::None, "Skipping stage 6 straight to 7 does NOT save unvisited stage 6");

    // Stage 6 (Exiting Bank / NOOSE Ambush) -> advances checkpoint to Stage 6!
    auto a6 = eng.Tick(MakeObs(130000, "packie3", 10, 6, 22.0f, -60.0f, 14.5f));
    CHECK(a6.type == ActionType::StageCheckpointReached, "Advances checkpoint to Stage 6");
    CHECK(a6.targetStage == 6, "Saved stage is 6");

    // Verify MinMissionTimeBeforeSaveMs = 15000 rejects early post-intro setup saves (e.g. +7s parking lot)
    {
        Config cfg15 = MakePackie3Config();
        cfg15.minMissionTimeBeforeSaveMs = 15000;
        StageCheckpointEngine e15(cfg15);
        CHECK(e15.Tick(MakeObs(1000, "packie3", 20, 0)).type == ActionType::None, "Mission starts at t=1s");
        CHECK(e15.Tick(MakeObs(8000, "packie3", 20, 3)).type == ActionType::None, "Stage 3 at +7s rejected by 15s guard");
        CHECK(e15.Tick(MakeObs(20000, "packie3", 20, 3)).type == ActionType::StageCheckpointReached, "Stage 3 at +19s accepted after 15s guard");
    }
    ++g_passed;
}

void TestPhoneRetryJumpsDirectlyToSavedStageAfterStage0Init()
{
    StageCheckpointEngine eng(MakePackie3Config());

    // Reach Stage 6 (Bank Exit) with armor=80
    eng.Tick(MakeObs(1000, "packie3", 10, 1));
    auto cp = eng.Tick(MakeObs(5000, "packie3", 10, 6, 22.0f, -60.0f, 14.5f));
    CHECK(cp.type == ActionType::StageCheckpointReached && cp.targetStage == 6, "Stage 6 checkpoint saved");

    // Packie dies -> mission thread terminates (even if Niko didn't die!)
    GameObservation ended{};
    ended.nowMs = 8000;
    ended.gameValid = true;
    ended.missionActive = false;
    eng.Tick(ended);
    CHECK(eng.GetState() == EngineState::FailedPendingPhoneRetry, "Entered FailedPendingPhoneRetry after failure");

    // Niko opens phone and accepts native Phone Retry SMS
    ended.nowMs = 12000;
    ended.phoneOpen = true;
    eng.Tick(ended);

    // Fresh packie3 GtaThread (tid=11) starts at Stage 0 (spawning Packie & Derrick)
    auto retryS0 = eng.Tick(MakeObs(14000, "packie3", 11, 0, 1398.0f, 620.0f, 32.0f));
    CHECK(retryS0.type == ActionType::None, "Waits cleanly while Stage 0 spawns allies");
    CHECK(eng.GetState() == EngineState::PendingStageJump, "State is PendingStageJump");

    // Stage 0 completes -> stage transitions to 1 -> INSTANT CLEAN STAGE JUMP TO STAGE 6!
    auto jump = eng.Tick(MakeObs(15000, "packie3", 11, 1, 1398.0f, 620.0f, 32.0f));
    CHECK(jump.type == ActionType::ExecuteStageJump, "Executes stage jump right after Stage 0 init!");
    CHECK(jump.stageStaticIdx == 740, "Writes to packie3 static[740]");
    CHECK(jump.targetStage == 6, "Jumps directly to Stage 6 (Bank Exit)!");
    CHECK(std::fabs(jump.targetX - 22.0f) < 0.01f && std::fabs(jump.targetZ - 14.65f) < 0.01f, "Warps to Stage 6 coords +15cm");
    CHECK(jump.allyStaticIndices.size() == 2 && jump.allyStaticIndices[0] == 1530 && jump.allyStaticIndices[1] == 1531,
          "Warps Packie (1530) and Derrick (1531) alongside Niko!");
    CHECK(std::fabs(jump.targetArmor - 80.0f) < 0.01f, "Restores saved armor");

    // Verify PendingStageJump exits IMMEDIATELY (no 45s hang/mid-drive fade!) if retry skips straight to checkpointStage (e.g. roman2 0 -> 2)
    {
        Config cfgR = MakePackie3Config();
        StageCheckpointEngine eR(cfgR);
        CHECK(eR.Tick(MakeObs(1000, "packie3", 30, 3)).type == ActionType::StageCheckpointReached, "Stage 3 saved");
        auto failObs = MakeObs(5000, "packie3", 30, 3);
        failObs.missionActive = false;
        eR.Tick(failObs);
        eR.Tick(MakeObs(10000, "packie3", 31, 0));
        CHECK(eR.GetState() == EngineState::PendingStageJump, "In PendingStageJump at stage 0");
        CHECK(eR.Tick(MakeObs(11000, "packie3", 31, 3)).type == ActionType::None, "Already at stage 3 -> no redundant jump");
        CHECK(eR.GetState() == EngineState::MissionActive, "Exited PendingStageJump immediately (no 45s stuck fade)");
        CHECK(eR.Tick(MakeObs(12000, "packie3", 31, 3)).type == ActionType::None, "No fake re-save of stage 3 after exiting PendingStageJump");
    }
    ++g_passed;
}

void TestShiftKeyForcesFullRestartFromStage0()
{
    StageCheckpointEngine eng(MakePackie3Config());
    eng.Tick(MakeObs(1000, "packie3", 10, 6));

    GameObservation ended{};
    ended.nowMs = 5000; ended.gameValid = true; ended.missionActive = false;
    eng.Tick(ended);

    auto retry = MakeObs(8000, "packie3", 11, 0);
    retry.forceFullRestartHeld = true; // User held SHIFT to replay from beginning!
    eng.Tick(retry);
    CHECK(eng.GetState() == EngineState::MissionActive, "Shift bypasses stage jump -> normal Stage 0 restart");
    CHECK(eng.Tick(MakeObs(9000, "packie3", 11, 1)).type == ActionType::None, "No stage jump executed");
    ++g_passed;
}

void TestLoadingScreenWipesCheckpoints()
{
    StageCheckpointEngine eng(MakePackie3Config());
    eng.Tick(MakeObs(1000, "packie3", 10, 6));
    CHECK(eng.GetActiveCheckpoint().valid, "Checkpoint valid");

    GameObservation load{};
    load.nowMs = 2000; load.loading = true;
    eng.Tick(load);
    CHECK(eng.GetState() == EngineState::Idle, "Loading screen resets to Idle");
    CHECK(!eng.GetActiveCheckpoint().valid, "Checkpoint wiped on load");
    ++g_passed;
}

void TestRepeatableSideActivityIsCompletelyIgnored()
{
    StageCheckpointEngine eng(MakePackie3Config());
    // Repeatable side activity / date / race (not in story mission config)
    auto m = MakeObs(1000, "date_michelle", 50, 0);
    m.hasStageValue = false;
    m.armor = 75.0f;
    eng.Tick(m);

    // Date ends (passed or cancelled)
    GameObservation ended{};
    ended.nowMs = 4000; ended.gameValid = true; ended.missionActive = false;
    eng.Tick(ended);

    // Player starts another date 10 seconds later -> MUST NOT trigger RestoreLoadoutOnly or roll back cash/weapons!
    auto nextDate = MakeObs(14000, "date_michelle", 51, 0);
    nextDate.hasStageValue = false;
    nextDate.armor = 0.0f;
    auto act = eng.Tick(nextDate);
    CHECK(act.type == ActionType::None, "Repeatable side activities/dates are 100% ignored!");
    ++g_passed;
}

void TestStoryMissionFailedBeforeCheckpoint1StillRestoresLoadout()
{
    StageCheckpointEngine eng(MakePackie3Config());
    // Story mission ("packie3") fails in Stage 2 (before Checkpoint #1 Stage 3)
    auto m = MakeObs(1000, "packie3", 50, 2);
    m.armor = 75.0f;
    eng.Tick(m);

    GameObservation ended{};
    ended.nowMs = 4000; ended.gameValid = true; ended.missionActive = false;
    eng.Tick(ended);

    auto retry = MakeObs(8000, "packie3", 51, 0);
    retry.armor = 0.0f;
    auto act = eng.Tick(retry);
    CHECK(act.type == ActionType::RestoreLoadoutOnly, "Story mission early retry restores loadout");
    CHECK(std::fabs(act.targetArmor - 75.0f) < 0.01f, "Restores 75 armor");
    ++g_passed;
}

void TestCRC32CorruptionRejected()
{
    StageCheckpointSnapshot s{};
    s.sessionId = 1;
    std::snprintf(s.missionName, sizeof(s.missionName), "packie3");
    s.stageStaticIdx = 740;
    s.checkpointStage = 6;
    s.x = 10.0f; s.y = 20.0f; s.z = 14.0f;
    s.health = 190.0f; s.armor = 50.0f;
    s.Seal();
    CHECK(s.VerifyIntegrity(), "Valid CRC passes");
    s.checkpointStage = 7; // Tamper!
    CHECK(!s.VerifyIntegrity(), "Tampered snapshot rejected by CRC32");
    ++g_passed;
}

void TestRealIniFileParsesCleanlyWithZeroWarnings()
{
    std::vector<std::string> warnings;
    Config c = LoadConfigFile(R"(C:\Users\abdullah\.gemini\antigravity\scratch\LibertyCheckpointsIV\config\LibertyCheckpointsIV.ini)", &warnings);
    CHECK(warnings.empty(), "Production INI has zero warnings");
    CHECK(c.missions.size() >= 60, "All 60+ verified pure story missions loaded from INI");
    CHECK(c.missions.count("jacob3p") == 0, "Ambient script jacob3p excluded from INI");
    CHECK(c.missions.count("michelle1") == 0, "Date script michelle1 excluded from INI");
    CHECK(c.missions["bernie1"].stageStaticIdx == 98, "bernie1 dominant-span static[98] template verified");
    CHECK(c.missions["finale1a"].enabled && c.missions["finale1a"].stageStaticIdx == 2713 && !c.missions["finale1a"].allyStaticIndices.empty(), "finale1a enabled with static[2713] and Phil Bell ally mapped");
    CHECK(c.missions["finale2"].enabled && c.missions["finale2"].stageStaticIdx == 2976, "finale2 enabled and static[2976] verified");
    CHECK(c.missions["gambetti1"].enabled && c.missions["gambetti1"].stageStaticIdx == 558, "gambetti1 enabled and static[558] verified");
    CHECK(c.missions["packie3"].stageStaticIdx == 740, "packie3 static[740] verified");
    CHECK(c.missions["packie3"].allyStaticIndices.size() == 3, "packie3 allies (Packie, Derrick, Michael) verified");
    ++g_passed;
}

void TestRefillHealthAndArmorIniOptionsAndFullStateRestore()
{
    Config cfg = MakePackie3Config();
    cfg.refillHealthOnRetry = true;
    cfg.refillArmorOnRetry = true;
    cfg.restoreWeaponsOnRetry = true;
    cfg.restoreVehicleOnRetry = true;
    cfg.restoreTimeOnRetry = true;
    StageCheckpointEngine eng(cfg);

    auto obs = MakeObs(1000, "packie3", 10, 6, 22.0f, -60.0f, 14.5f);
    obs.health = 135.0f;
    obs.armor = 15.0f;
    obs.timeHour = 14;
    obs.timeMinute = 35;
    obs.vehicleModelHash = 0x1F52A43Fu;
    obs.weapons[3] = { 15u, 240u }; // M4 with 240 rounds
    CHECK(eng.Tick(obs).type == ActionType::StageCheckpointReached, "Checkpoint saved with full logical state");
    // F7 clear must NOT immediately re-save the same stage on the next tick
    {
        auto clr = obs;
        clr.nowMs = 1100;
        clr.clearCheckpointPressed = true;
        eng.Tick(clr);
        auto nextObs = obs;
        nextObs.nowMs = 1200;
        CHECK(eng.Tick(nextObs).type == ActionType::None, "F7 clear suppresses immediate re-save of same stage");
        // Re-advance to higher milestone (stage 11) saves normally
        nextObs.nowMs = 1300;
        nextObs.currentStage = 11;
        CHECK(eng.Tick(nextObs).type == ActionType::StageCheckpointReached, "Higher milestone after F7 saves normally");
    }
    // Reset to stage 6 for the remaining retry test
    eng = StageCheckpointEngine(cfg);
    CHECK(eng.Tick(obs).type == ActionType::StageCheckpointReached, "Checkpoint re-saved for retry verification");

    GameObservation ended{};
    ended.nowMs = 5000; ended.gameValid = true; ended.missionActive = false;
    eng.Tick(ended);

    eng.Tick(MakeObs(8000, "packie3", 11, 0));
    auto jump = eng.Tick(MakeObs(9000, "packie3", 11, 1));
    CHECK(jump.type == ActionType::ExecuteStageJump, "Stage jump executed");
    CHECK(std::fabs(jump.targetHealth - 200.0f) < 0.01f, "RefillHealthOnRetry=1 refills Health to 200");
    CHECK(std::fabs(jump.targetArmor - 100.0f) < 0.01f, "RefillArmorOnRetry=1 refills Armor to 100");
    CHECK(jump.restoreTime && jump.targetHour == 14 && jump.targetMinute == 35, "Time of day restored (14:35)");
    CHECK(jump.restoreVehicle && jump.targetVehicleModel == 0x1F52A43Fu, "Vehicle model hash restored");
    CHECK(jump.restoreWeapons && jump.targetWeapons[3].weaponId == 15u && jump.targetWeapons[3].ammo == 240u,
          "Weapon & exact ammo restored");
    ++g_passed;
}

void TestFailureInFinalStageStillRetriesFinalStage()
{
    StageCheckpointEngine eng(MakePackie3Config());
    // Reach FinalStage (Stage 17)
    CHECK(eng.Tick(MakeObs(1000, "packie3", 10, 17, 26.5f, -90.0f, 9.4f)).type == ActionType::StageCheckpointReached,
          "Stage 17 (FinalStage) checkpoint saved");

    // Fail during Stage 17 (even without Niko dying, e.g., Packie died)
    GameObservation ended{};
    ended.nowMs = 5000; ended.gameValid = true; ended.missionActive = false;
    eng.Tick(ended);
    CHECK(eng.GetState() == EngineState::FailedPendingPhoneRetry, "FinalStage failure keeps checkpoint pending!");

    // Accept Phone Retry -> jumps straight back to Stage 17!
    eng.Tick(MakeObs(8000, "packie3", 11, 0));
    auto jump = eng.Tick(MakeObs(9000, "packie3", 11, 1));
    CHECK(jump.type == ActionType::ExecuteStageJump && jump.targetStage == 17,
          "Phone Retry jumps directly back to FinalStage (Stage 17)!");
    ++g_passed;
}

void TestInstantFailCircuitBreakerClearsBrokenStageJump()
{
    StageCheckpointEngine eng(MakePackie3Config());
    CHECK(eng.Tick(MakeObs(1000, "packie3", 10, 6)).type == ActionType::StageCheckpointReached, "Stage 6 armed");

    // First failure
    GameObservation ended{};
    ended.nowMs = 5000; ended.gameValid = true; ended.missionActive = false;
    eng.Tick(ended);

    // First retry -> executes stage jump at t=9000
    eng.Tick(MakeObs(8000, "packie3", 11, 0));
    auto jump1 = eng.Tick(MakeObs(9000, "packie3", 11, 1));
    CHECK(jump1.type == ActionType::ExecuteStageJump, "First retry executes stage jump");

    // Mission INSTANT-FAILS 1.5 seconds later (t=10500 < 6000ms threshold!)
    ended.nowMs = 10500;
    eng.Tick(ended);

    // Next retry MUST NOT loop into ExecuteStageJump — falls back cleanly to RestoreLoadoutOnly (Stage 0)!
    auto retry2 = eng.Tick(MakeObs(13000, "packie3", 12, 0));
    CHECK(retry2.type == ActionType::RestoreLoadoutOnly, "Circuit breaker cleared broken stage jump -> clean Stage 0 retry!");
    CHECK(eng.Tick(MakeObs(14000, "packie3", 12, 1)).type == ActionType::None, "No infinite fail loop!");
    ++g_passed;
}

int main()
{
    TestBadIniInputAndSanitization();
    TestOnlySavesAtRealMilestonesNotTimed();
    TestPhoneRetryJumpsDirectlyToSavedStageAfterStage0Init();
    TestShiftKeyForcesFullRestartFromStage0();
    TestLoadingScreenWipesCheckpoints();
    TestRepeatableSideActivityIsCompletelyIgnored();
    TestStoryMissionFailedBeforeCheckpoint1StillRestoresLoadout();
    TestCRC32CorruptionRejected();
    TestRealIniFileParsesCleanlyWithZeroWarnings();
    TestRefillHealthAndArmorIniOptionsAndFullStateRestore();
    TestFailureInFinalStageStillRetriesFinalStage();
    TestInstantFailCircuitBreakerClearsBrokenStageJump();

    std::cout << "LibertyCheckpointsIV v4.1 Unit Tests: " << g_passed << " passed, " << g_failed << " failed.\n";
    return (g_failed == 0) ? 0 : 1;
}
