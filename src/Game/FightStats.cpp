#if defined(OMD_PROTOTYPE)

#include "FightStats.h"

namespace Game
{
    FightStats::FightStats() : m_tracker(2)
    {
        // Registered in enum order so the ids equal the enum values.
        const char* const names[StatCount] = { "hits_landed",      "hits_blocked",   "damage_dealt", "chip_damage",
                                               "fireballs_thrown", "fireball_hits",  "attacks_started", "jumps",
                                               "perfect_blocks",   "punishes",       "counters", "grabs", "smokes", "grab_attempts", "idle_ticks" };
        for (const char* name : names)
        {
            m_tracker.Register(name);
        }
    }

    void FightStats::OnHit(int attackerSide, int damage, bool blocked, bool byFireball, HitKind kind, bool perfectBlock)
    {
        const uint32_t actor = static_cast<uint32_t>(attackerSide);
        if (blocked)
        {
            m_tracker.Add(actor, HitsBlocked);
            m_tracker.Add(actor, ChipDamage, damage);
            if (perfectBlock)
            {
                m_tracker.Add(1u - actor, PerfectBlocks);
            }
            return;
        }
        if (kind == HitKind::Punish)
        {
            m_tracker.Add(actor, Punishes);
        }
        else if (kind == HitKind::Counter)
        {
            m_tracker.Add(actor, Counters);
        }
        m_tracker.Add(actor, HitsLanded);
        m_tracker.Add(actor, DamageDealt, damage);
        if (byFireball)
        {
            m_tracker.Add(actor, FireballHits);
        }
    }

    void FightStats::OnAttackStarted(int side, const std::string& moveId)
    {
        const uint32_t actor = static_cast<uint32_t>(side);
        m_tracker.Add(actor, AttacksStarted);
        if (moveId == "grab")
        {
            m_tracker.Add(actor, GrabAttempts);
        }
        if (moveId == "fireball" || moveId == "smoke")
        {
            m_tracker.Add(actor, FireballsThrown);
        }
    }

    void FightStats::OnJump(int side)
    {
        m_tracker.Add(static_cast<uint32_t>(side), Jumps);
    }

    void FightStats::OnGrab(int side)
    {
        m_tracker.Add(static_cast<uint32_t>(side), Grabs);
    }

    void FightStats::OnIdleTick(int side)
    {
        m_tracker.Add(static_cast<uint32_t>(side), IdleTicks);
    }

    void FightStats::OnSmoke(int side)
    {
        m_tracker.Add(static_cast<uint32_t>(side), Smokes);
    }
}

#endif // OMD_PROTOTYPE
