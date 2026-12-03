#pragma once

#if defined(OMD_PROTOTYPE)

#include "Engine/StatTracker.h"
#include "FighterState.h"

#include <string>

namespace Game
{
    // The fight's stat vocabulary on top of the generic tracker: slot 0 is the first fighter,
    // slot 1 the second. Counts are credited to the attacker (a fireball credits its owner),
    // except perfect blocks, which are credited to the defender who made them.
    //
    // TODO(OM): feed a post-match readout from the same tracker.
    class FightStats
    {
    public:
        enum Stat : Engine::StatId
        {
            HitsLanded,      // Strikes that connected unblocked.
            HitsBlocked,     // Strikes that were guarded.
            DamageDealt,     // Health removed by unblocked hits.
            ChipDamage,      // Health removed through a guard.
            FireballsThrown, // Fireball casts started.
            FireballHits,    // Fireballs that connected unblocked.
            AttacksStarted,  // Every new attack or cancel into one.
            Jumps,
            PerfectBlocks,   // Guards raised just before the impact (credited to the defender).
            Punishes,        // Hits that caught the defender in the recovery of its own attack.
            Counters,        // Hits that caught the defender mid-attack.
            Grabs,           // Throws that connected (the slam's damage counts as damage dealt).
            Smokes,          // Smoke projectiles that caught the opponent.
            GrabAttempts,    // Grabs started (Grabs counts the ones that connected).
            IdleTicks,       // Ticks standing with no input beyond the first 8 of a spell (a fighter doing nothing).
            StatCount
        };

        FightStats();

        Engine::StatTracker& Tracker() { return m_tracker; }
        const Engine::StatTracker& Tracker() const { return m_tracker; }

        void Reset() { m_tracker.Reset(); }

        void OnHit(int attackerSide, int damage, bool blocked, bool byFireball, HitKind kind, bool perfectBlock);
        void OnAttackStarted(int side, const std::string& moveId);
        void OnJump(int side);
        void OnGrab(int side);
        void OnSmoke(int side);
        void OnIdleTick(int side);

    private:
        Engine::StatTracker m_tracker;
    };
}

#endif // OMD_PROTOTYPE
