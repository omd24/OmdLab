#pragma once

#include "StatTracker.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Engine
{
    // Outcome of one simulated run (a match, a round, a fight...) between labelled actors.
    struct RunRecord
    {
        std::vector<std::string> actorLabels; // One per actor; the same label may appear in many runs.
        int winner = -1;                      // Actor index, or -1 for a draw.
        uint32_t seed = 0;
        uint32_t ticks = 0;
        StatSnapshot stats;
    };

    // Collects run records and reports win rates and mean stats, per pairing of labels and per
    // label overall. Used to compare strategies over many seeded runs.
    class RunSummary
    {
    public:
        void Add(RunRecord record);
        size_t RunCount() const { return m_records.size(); }
        const std::vector<RunRecord>& Records() const { return m_records; }

        // Human-readable report: one block per pairing, then a per-label total.
        std::string FormatReport() const;

        // One row per run: seed, ticks, winner, labels, then every stat per actor.
        std::string FormatCsv() const;

    private:
        std::vector<RunRecord> m_records;
    };
}
