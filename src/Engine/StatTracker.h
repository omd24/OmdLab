#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Engine
{
    using StatId = uint32_t;

    // Copy of a tracker's values at one moment. Values are stored actor-major.
    struct StatSnapshot
    {
        uint32_t actorCount = 0;
        std::vector<std::string> names;
        std::vector<double> values; // values[actor * names.size() + statId]

        double Get(uint32_t actor, StatId id) const;
    };

    // Named per-actor counters. An actor is a slot index (a side, a player, a unit - whatever the
    // caller counts); the stat vocabulary belongs to the caller. Nothing here knows about any
    // particular game.
    class StatTracker
    {
    public:
        explicit StatTracker(uint32_t actorCount = 2);

        // Returns the id for `name`, registering it on first use. Ids are dense and stable, so a
        // caller may register in a fixed order and treat the ids as an enum.
        StatId Register(const std::string& name);

        void Add(uint32_t actor, StatId id, double amount = 1.0);
        double Get(uint32_t actor, StatId id) const;

        // Zeroes every value; registrations are kept.
        void Reset();

        uint32_t ActorCount() const { return m_actorCount; }
        size_t StatCount() const { return m_names.size(); }
        const std::vector<std::string>& Names() const { return m_names; }

        StatSnapshot Snapshot() const;

        // Plain-text table, one row per stat and one column per actor.
        std::string FormatTable(const std::vector<std::string>& actorLabels) const;

    private:
        uint32_t m_actorCount;
        std::vector<std::string> m_names;
        std::vector<double> m_values; // actor-major, grown as stats are registered
    };
}
