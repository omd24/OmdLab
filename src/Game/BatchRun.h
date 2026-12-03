#pragma once

#if defined(OMD_PROTOTYPE)

#include "AiOpponent.h"
#include "Engine/RunSummary.h"
#include "Engine/StatTracker.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Game
{
    // TODO(OM): replace with a standalone simulation runner that does not need the window or the
    // render loop, and with a configurable job list instead of the fixed preset pairings.

    // "--batch": run many AI-versus-AI fights back to back at far above real time, then write a
    // report and exit. Options: "--batch-seeds N" (seeds per pairing, default 10),
    // "--batch-first-seed S" (default 1), "--batch-seconds T" (fight time limit, default 90),
    // "--batch-pair A,B" (only plan A in the first slot against plan B in the second),
    // "--batch-gap D" (distance between the fighters at the start of each fight),
    // "--batch-points N" (instead of the fixed plans: allocations of N points over aggression /
    // zoning / grappling - the three pure builds, a balanced one and the three two-axis mixes).
    struct BatchOptions
    {
        bool enabled = false;
        uint32_t seedCount = 10;
        uint32_t firstSeed = 1;
        float maxFightSeconds = 90.0f;
        float startGap = 0.0f;  // 0 = the game's default opening distance.
        int pointBudget = 0;    // > 0: point-allocation plans instead of the fixed ones.
        std::string firstPlan;  // Empty = every plan.
        std::string secondPlan;
    };
    BatchOptions ParseBatchOptions(const wchar_t* commandLine);

    struct BatchSide
    {
        std::string label;
        GamePlan plan;
    };

    struct BatchJob
    {
        BatchSide side[2];
        uint32_t seed = 1;
    };

    // What the runner needs to see after each simulation tick.
    struct BatchObservation
    {
        int health[2] = { 0, 0 };
        bool knockedOut[2] = { false, false };
    };

    class BatchRun
    {
    public:
        explicit BatchRun(const BatchOptions& options);

        // True from construction until the last job has been recorded.
        bool Active() const { return m_enabled && m_index < m_jobs.size(); }
        const BatchJob& Current() const { return m_jobs[m_index]; }
        float StartGap() const { return m_startGap; }
        size_t JobIndex() const { return m_index; }
        size_t JobCount() const { return m_jobs.size(); }

        // Call once after every simulation tick of the current job. Returns true when that job has
        // ended (a knockout or the time limit) and was recorded; the caller then starts the next one.
        bool OnTick(const BatchObservation& observation, const Engine::StatTracker& stats);

        const Engine::RunSummary& Summary() const { return m_summary; }

    private:
        bool m_enabled = false;
        float m_startGap = 0.0f;
        std::vector<BatchJob> m_jobs;
        size_t m_index = 0;
        uint32_t m_fightTicks = 0;
        uint32_t m_maxFightTicks = 0;
        Engine::RunSummary m_summary;
    };

    // Writes the text report and the per-run CSV under logs/ and returns the report text.
    std::string WriteBatchReports(const BatchRun& run);
}

#endif // OMD_PROTOTYPE
