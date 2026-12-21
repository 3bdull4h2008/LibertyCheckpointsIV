#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <string>

// Shared inter-mod coordination block between LibertyCheckpointsIV.asi and CutsceneScoreIV.asi.
// Lets LibertyCheckpointsIV capture which custom mission score cue was active at a Stage Checkpoint
// and seamlessly resume that exact cue on Phone Retry (preventing LibertyLiveAudio's generic 5-star music!).
struct LibertyCheckpointAudioData
{
    uint32_t magic;                 // 0x4C434131 ('LCA1')
    uint32_t version;               // 1
    volatile LONG activeCueSeq;     // Bumped by CutsceneScoreIV when active cue changes
    char activeCueSection[64];      // Current/last active CutsceneScoreIV cue section (e.g. "CUE_IMBHST_BANK_HEIST")
    volatile LONG restoreSeq;       // Bumped by LibertyCheckpointsIV on Phone Retry Stage Jump
    char restoreCueSection[64];     // Exact cue section to resume in linger mode
};

class LibertyCheckpointAudioIPC
{
public:
    static constexpr uint32_t kMagic = 0x4C434131u; // 'LCA1'
    static constexpr uint32_t kVersion = 1u;

    bool Init()
    {
        if (m_data) return true;
        m_map = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            nullptr,
            PAGE_READWRITE,
            0,
            static_cast<DWORD>(sizeof(LibertyCheckpointAudioData)),
            "Local\\LibertyCheckpointAudio_v1");
        if (!m_map) return false;
        bool alreadyExists = (GetLastError() == ERROR_ALREADY_EXISTS);
        m_data = static_cast<LibertyCheckpointAudioData*>(
            MapViewOfFile(m_map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(LibertyCheckpointAudioData)));
        if (!m_data)
        {
            CloseHandle(m_map);
            m_map = nullptr;
            return false;
        }
        if (!alreadyExists || m_data->magic != kMagic || m_data->version != kVersion)
        {
            std::memset(m_data, 0, sizeof(LibertyCheckpointAudioData));
            m_data->magic = kMagic;
            m_data->version = kVersion;
        }
        return true;
    }

    void Shutdown()
    {
        if (m_data) { UnmapViewOfFile(m_data); m_data = nullptr; }
        if (m_map) { CloseHandle(m_map); m_map = nullptr; }
    }

    // Called by CutsceneScoreIV to publish currently playing/lingering cue section
    void PublishActiveCue(const std::string& section)
    {
        if (!m_data) return;
        size_t len = section.size() < 63 ? section.size() : 63;
        std::memcpy(m_data->activeCueSection, section.data(), len);
        m_data->activeCueSection[len] = '\0';
        InterlockedIncrement(&m_data->activeCueSeq);
    }

    // Called by LibertyCheckpointsIV to read the currently active CutsceneScoreIV cue section
    std::string ReadActiveCue() const
    {
        if (!m_data) return {};
        char buf[65]{};
        std::memcpy(buf, m_data->activeCueSection, 64);
        buf[64] = '\0';
        return std::string(buf);
    }

    // Called by LibertyCheckpointsIV on Phone Retry Stage Jump to resume the checkpoint's custom score!
    void RequestRestoreCue(const std::string& section)
    {
        if (!m_data || section.empty()) return;
        size_t len = section.size() < 63 ? section.size() : 63;
        std::memcpy(m_data->restoreCueSection, section.data(), len);
        m_data->restoreCueSection[len] = '\0';
        InterlockedIncrement(&m_data->restoreSeq);
    }

    // Called by CutsceneScoreIV to poll for a restore request
    bool PollRestoreCue(LONG& lastSeenSeq, std::string& outSection) const
    {
        if (!m_data) return false;
        LONG cur = InterlockedCompareExchange(&m_data->restoreSeq, 0, 0);
        if (cur == lastSeenSeq) return false;
        lastSeenSeq = cur;
        char buf[65]{};
        std::memcpy(buf, m_data->restoreCueSection, 64);
        buf[64] = '\0';
        outSection = std::string(buf);
        return !outSection.empty();
    }

private:
    HANDLE m_map = nullptr;
    LibertyCheckpointAudioData* m_data = nullptr;
};
