#include "StatTracker.h"

#include <algorithm>
#include <cstdio>

namespace Engine
{
    double StatSnapshot::Get(uint32_t actor, StatId id) const
    {
        if (actor >= actorCount || id >= names.size())
        {
            return 0.0;
        }
        return values[static_cast<size_t>(actor) * names.size() + id];
    }

    StatTracker::StatTracker(uint32_t actorCount) : m_actorCount(actorCount) {}

    StatId StatTracker::Register(const std::string& name)
    {
        const auto existing = std::find(m_names.begin(), m_names.end(), name);
        if (existing != m_names.end())
        {
            return static_cast<StatId>(existing - m_names.begin());
        }

        // Values are actor-major, so adding a stat re-lays the table out. Registration happens
        // at start-up, never per tick.
        const size_t oldCount = m_names.size();
        std::vector<double> grown((oldCount + 1) * m_actorCount, 0.0);
        for (uint32_t actor = 0; actor < m_actorCount; ++actor)
        {
            for (size_t stat = 0; stat < oldCount; ++stat)
            {
                grown[actor * (oldCount + 1) + stat] = m_values[actor * oldCount + stat];
            }
        }
        m_values = std::move(grown);
        m_names.push_back(name);
        return static_cast<StatId>(oldCount);
    }

    void StatTracker::Add(uint32_t actor, StatId id, double amount)
    {
        if (actor >= m_actorCount || id >= m_names.size())
        {
            return;
        }
        m_values[static_cast<size_t>(actor) * m_names.size() + id] += amount;
    }

    double StatTracker::Get(uint32_t actor, StatId id) const
    {
        if (actor >= m_actorCount || id >= m_names.size())
        {
            return 0.0;
        }
        return m_values[static_cast<size_t>(actor) * m_names.size() + id];
    }

    void StatTracker::Reset()
    {
        std::fill(m_values.begin(), m_values.end(), 0.0);
    }

    StatSnapshot StatTracker::Snapshot() const
    {
        StatSnapshot snapshot;
        snapshot.actorCount = m_actorCount;
        snapshot.names = m_names;
        snapshot.values = m_values;
        return snapshot;
    }

    std::string StatTracker::FormatTable(const std::vector<std::string>& actorLabels) const
    {
        size_t nameWidth = 4;
        for (const std::string& name : m_names)
        {
            nameWidth = (std::max)(nameWidth, name.size());
        }

        std::string out;
        char cell[64];
        std::snprintf(cell, sizeof(cell), "%-*s", static_cast<int>(nameWidth), "stat");
        out += cell;
        for (uint32_t actor = 0; actor < m_actorCount; ++actor)
        {
            const std::string label = actor < actorLabels.size() ? actorLabels[actor] : "actor" + std::to_string(actor);
            std::snprintf(cell, sizeof(cell), "  %12s", label.c_str());
            out += cell;
        }
        out += '\n';
        for (size_t stat = 0; stat < m_names.size(); ++stat)
        {
            std::snprintf(cell, sizeof(cell), "%-*s", static_cast<int>(nameWidth), m_names[stat].c_str());
            out += cell;
            for (uint32_t actor = 0; actor < m_actorCount; ++actor)
            {
                std::snprintf(cell, sizeof(cell), "  %12.2f", m_values[actor * m_names.size() + stat]);
                out += cell;
            }
            out += '\n';
        }
        return out;
    }
}
