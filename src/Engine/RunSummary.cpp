#include "RunSummary.h"

#include "FixedTimestep.h"

#include <cstdio>
#include <map>

namespace Engine
{
    namespace
    {
        std::string Format(const char* format, double a = 0.0, double b = 0.0, double c = 0.0)
        {
            char buffer[256];
            std::snprintf(buffer, sizeof(buffer), format, a, b, c);
            return buffer;
        }

        std::string PairingKey(const RunRecord& record)
        {
            std::string key;
            for (size_t actor = 0; actor < record.actorLabels.size(); ++actor)
            {
                key += (actor == 0 ? "" : " vs ") + record.actorLabels[actor];
            }
            return key;
        }

        struct Group
        {
            std::string key;
            const RunRecord* first = nullptr;
            uint32_t runs = 0;
            uint32_t draws = 0;
            std::vector<uint32_t> wins;
            double totalTicks = 0.0;
            std::vector<double> statSums; // actor-major, same layout as StatSnapshot::values
        };

        struct LabelTotal
        {
            uint32_t games = 0;
            uint32_t wins = 0;
            uint32_t draws = 0;
        };
    }

    void RunSummary::Add(RunRecord record)
    {
        m_records.push_back(std::move(record));
    }

    std::string RunSummary::FormatReport() const
    {
        std::vector<Group> groups;
        std::map<std::string, size_t> groupIndex;
        std::map<std::string, LabelTotal> totals;
        std::vector<std::string> labelOrder;

        for (const RunRecord& record : m_records)
        {
            const std::string key = PairingKey(record);
            auto found = groupIndex.find(key);
            if (found == groupIndex.end())
            {
                Group group;
                group.key = key;
                group.first = &record;
                group.wins.assign(record.actorLabels.size(), 0);
                group.statSums.assign(record.stats.values.size(), 0.0);
                groupIndex[key] = groups.size();
                groups.push_back(std::move(group));
                found = groupIndex.find(key);
            }
            Group& group = groups[found->second];
            ++group.runs;
            group.totalTicks += record.ticks;
            if (record.winner >= 0 && static_cast<size_t>(record.winner) < group.wins.size())
            {
                ++group.wins[static_cast<size_t>(record.winner)];
            }
            else
            {
                ++group.draws;
            }
            for (size_t i = 0; i < record.stats.values.size() && i < group.statSums.size(); ++i)
            {
                group.statSums[i] += record.stats.values[i];
            }

            for (size_t actor = 0; actor < record.actorLabels.size(); ++actor)
            {
                const std::string& label = record.actorLabels[actor];
                if (totals.find(label) == totals.end())
                {
                    labelOrder.push_back(label);
                }
                LabelTotal& total = totals[label];
                ++total.games;
                if (record.winner < 0)
                {
                    ++total.draws;
                }
                else if (static_cast<size_t>(record.winner) == actor)
                {
                    ++total.wins;
                }
            }
        }

        std::string out;
        out += "Runs: " + std::to_string(m_records.size()) + "\n\n";
        for (const Group& group : groups)
        {
            const RunRecord& first = *group.first;
            out += group.key + "  (" + std::to_string(group.runs) + " runs)\n";
            for (size_t actor = 0; actor < group.wins.size(); ++actor)
            {
                out += "  " + first.actorLabels[actor] + " (slot " + std::to_string(actor) + ") wins " + std::to_string(group.wins[actor]) +
                       Format(" (%.0f%%)\n", 100.0 * group.wins[actor] / group.runs);
            }
            out += "  draws " + std::to_string(group.draws) +
                   Format("  mean length %.1fs\n", group.totalTicks / group.runs * FixedTimestepAccumulator::kFixedDeltaSeconds);
            const size_t statCount = first.stats.names.size();
            for (size_t stat = 0; stat < statCount; ++stat)
            {
                out += "    " + first.stats.names[stat] + ":";
                for (size_t actor = 0; actor < group.wins.size(); ++actor)
                {
                    out += Format("  %.2f", group.statSums[actor * statCount + stat] / group.runs);
                }
                out += "\n";
            }
            out += "\n";
        }

        out += "Per label, all pairings and slots:\n";
        for (const std::string& label : labelOrder)
        {
            const LabelTotal& total = totals[label];
            out += "  " + label + ": " + std::to_string(total.games) + " games, " + std::to_string(total.wins) + " wins, " +
                   std::to_string(total.draws) + " draws" + Format(", win rate %.1f%%\n", 100.0 * total.wins / total.games);
        }
        return out;
    }

    std::string RunSummary::FormatCsv() const
    {
        std::string out = "seed,ticks,winner";
        if (!m_records.empty())
        {
            const RunRecord& first = m_records.front();
            for (size_t actor = 0; actor < first.actorLabels.size(); ++actor)
            {
                out += ",label" + std::to_string(actor);
            }
            for (size_t actor = 0; actor < first.stats.actorCount; ++actor)
            {
                for (const std::string& name : first.stats.names)
                {
                    out += ",p" + std::to_string(actor) + "_" + name;
                }
            }
        }
        out += "\n";
        for (const RunRecord& record : m_records)
        {
            out += std::to_string(record.seed) + "," + std::to_string(record.ticks) + "," + std::to_string(record.winner);
            for (const std::string& label : record.actorLabels)
            {
                out += "," + label;
            }
            for (const double value : record.stats.values)
            {
                out += Format(",%.2f", value);
            }
            out += "\n";
        }
        return out;
    }
}
