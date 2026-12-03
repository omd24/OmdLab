#pragma once

#if defined(OMD_PROTOTYPE)

#include "Engine/Input.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Game
{
    // TODO(OM): replace with a real decision system (spacing model, frame-data-aware option
    // selection, per-character profiles) and a real match-flow director.
    // TODO(OM): explore learned/adversarial agents: two agents that model each other and
    // develop strategies for winning (zoning, baiting, punishing habits) from self-play, instead
    // of the scripted, director-shaped behaviour here.

    // What a fighter's brain is currently trying to do, as chosen by the director (or Neutral
    // when a brain runs on its own).
    enum class AiRole
    {
        Neutral,
        Attacker,
        Defender,
    };

    // The knobs of a brain. A profile or a director role fills these in.
    struct AiTuning
    {
        float blockChance = 0.8f;    // Per opponent attack: chance to guard it.
        float perfectBlockChance = 0.0f; // Of those guards: share timed to land just before the strike (a perfect block).
        int perfectBlockSpread = 4;      // A perfect attempt raises the guard 0..spread ticks too early (only <= 2 early is inside the perfect window).
        int perfectBlockCooldownTicks = 150; // After an attempt, no new one for this long (a failed or a landed one alike).
        float fireballAnswerSkill = 0.0f; // Chance that the answer to an incoming fireball is a sound one (guard or jump).
        int fireballCooldownTicks = 0;    // Minimum gap between this brain's fireballs for "fireball ready" rules (0 = the brain's own random gap).
        float punishChance = 0.8f;   // Chance to punish an opponent attack that has just ended.
        float fillerFireballWeight = 0.05f; // Weight of a (poor, close-range) fireball among the filler actions.
        float grabPunishChance = 0.0f; // Chance to punish a long recovery with a grab instead of a string.
        float antiAirChance = 0.0f;  // Chance to answer a jump-in that comes close with the rising kick.
        float grabAnswerChance = 0.0f; // Chance to answer an incoming grab (a poke or a jump-out, then a full string).
        int grabReactionTicks = 16;    // Ticks after the grab begins at which the answer is made (a fast reaction pokes, a later one jumps).
        float mistakeChance = 0.0f;  // When not guarding: chance to walk into the attack instead of standing.
        float attackRate = 1.0f;     // Scales how soon the next action is chosen (higher = busier).
        float fireballChance = 0.12f;
        float jumpChance = 0.15f;    // Share of approaches that are jump-ins.
        float runChance = 0.5f;      // Share of long approaches that are runs.
        bool allowCombos = true;
        bool lethal = true;          // False: never starts an attack on an opponent that is nearly out of health.
    };

    // What a brain may observe about one fighter, filled in by the caller from game state.
    struct AiFighterView
    {
        float x = 0.0f;
        bool facingRight = true;
        bool airborne = false;
        bool stunned = false;  // HitStun or KO.
        bool knockedOut = false;
        bool attacking = false;
        bool grabbing = false; // Attacking with a throw that has not connected yet.
        bool smoked = false;   // Stunned by a smoke.
        bool guarding = false; // Holding the guard up (or in the stun of a blocked hit).
        uint32_t punishWindowLeft = 0; // Ticks left of the punish window after this fighter's strike was perfectly blocked.
        uint32_t attackInstance = 0;
        uint32_t framesInMove = 0;
        uint32_t strikeStartFrame = 0; // The frame the current move's first hitbox becomes active.
        uint32_t strikeEndFrame = 0; // startup + active of the current move.
        int health = 100;
        int maxHealth = 100;

        // Casting a fireball (until the move ends), and the move frame it is released on.
        bool castingFireball = false;
        uint32_t releaseFrame = 0;
        // Attacking and past the point where it could still hit (a spent strike, or a fireball
        // that has already left the hand): a punish opportunity.
        bool exposed = false;
        bool running = false; // In the Run state.
        bool blockStunned = false; // In the stun of a blocked hit (the guard should stay up).
        // Attacking: ticks until the current move ends on its own (a staggered attacker's slowed
        // recovery counted in full ticks). How long a punish has before the opponent is free again.
        uint32_t recoveryTicksLeft = 0;
        // The nearest enemy fireball heading for this fighter.
        bool incomingProjectile = false;
        float incomingDistance = 0.0f;
        uint32_t incomingId = 0;
    };

    // The inputs a brain wants held this tick.
    struct AiIntent
    {
        float axis = 0.0f;
        bool punch = false;
        bool kick = false;
        bool special = false;
        bool block = false;
        bool run = false;
        bool jump = false;
        bool grab = false;
        bool crouch = false; // Held with Kick: the rising kick.
    };

    // One scripted step of a plan: hold these inputs for this many ticks.
    struct AiStep
    {
        int ticks = 1;
        float axis = 0.0f;
        uint8_t held = 0; // Bit mask, see the button bits in the .cpp.
    };

    struct AiBrain
    {
        uint32_t rng = 1;
        std::vector<AiStep> plan;
        size_t planIndex = 0;
        int stepTicksLeft = 0;
        int cooldownTicks = 0;
        uint32_t lastReactedInstance = 0;
        uint32_t lastPunishedInstance = 0;
        // Ticks since the last fireball / jump - a long gap makes that action the preferred
        // next choice, so a fight shows variety instead of only ground strikes.
        // Ticks left in which a guard carried over from block stun stays up while the opponent is
        // still attacking (the next link of a string).
        int guardCarryTicks = 0;
        int ticksSinceFireball = 0;
        int ticksSinceJump = 0;
        // Gap before the next fireball is preferred - re-rolled after each throw so two brains
        // do not fall into step.
        int fireballGapTicks = 420;
        uint32_t lastProjectileId = 0;
        // After answering a fireball (from its cast) the same ball is not answered again.
        int fireballReactionLock = 0;
        int antiAirLock = 0; // Ticks left before another jump-in is considered.
        int perfectCooldown = 0; // Ticks left before another perfect-block attempt.
        bool windowPunished = false; // The current punish window has already been answered.
        // Filler: when nothing else is happening for a few ticks the fighter does something (see
        // AiOpponent.cpp) instead of standing - a short step, a jump, a poor strike or fireball.
        int idleTicks = 0;
        std::vector<AiStep> filler;
        size_t fillerIndex = 0;
        int fillerTicksLeft = 0;
        int smokeFollowLock = 0; // Ticks left before another smoked opponent is chased.
    };

    // Seeded generator shared by brains and the director: deterministic for a given seed.
    float AiRand01(uint32_t& state);

    void ResetAiBrain(AiBrain& brain, uint32_t seed);

    // What a plan rule tests, evaluated when the brain chooses its next action in neutral.
    enum class AiCondition
    {
        Always,
        DistanceAbove,       // value = world units between the fighters.
        DistanceBelow,
        OpponentRunning,
        OpponentAirborne,
        OpponentApproaching, // Running or airborne.
        OpponentStunned,
        OpponentExposed,     // Mid-attack and past the point where it can still hit (or staggered).
        SelfHealthBelow,     // value = percent of maximum.
        OpponentHealthBelow,
        FireballReady,
        OpponentGuarding,    // The opponent has its guard up.
    };

    enum class AiAction
    {
        WalkToward,
        RunToward,
        WalkAway,
        RunAway,
        JumpIn,   // Jump at the opponent with an aerial strike.
        JumpAway,
        Fireball,
        Guard,    // Hold block for `ticks`.
        Strike,   // One punch or kick.
        String,   // A cancel combo.
        Wait,     // Stand still for `ticks`.
        Grab,     // The command throw.
        Smoke,    // The no-damage smoke projectile.
        FireballRush, // A fireball, then a run in behind it into a string (the rushdown zoner).
        FireballMix, // A slow fireball, then a fast one timed for the opponent's landing.
        AntiAir,  // The rising kick.
    };

    // One line of a plan: when both conditions hold (and the chance roll passes), do the action.
    struct AiRule
    {
        AiCondition condition = AiCondition::Always;
        float value = 0.0f;
        AiCondition condition2 = AiCondition::Always;
        float value2 = 0.0f;
        AiAction action = AiAction::Wait;
        float chance = 1.0f; // Rolled after the conditions pass; a failed roll moves on to the next rule.
        int ticks = 12;      // Duration for Walk / Guard / Wait.
    };

    // A fighter's game plan: traits (the tuning) plus an ordered rule list, first match wins. When
    // no rule matches, the brain's built-in choice runs.
    struct GamePlan
    {
        std::string name;
        AiTuning tuning;
        std::vector<AiRule> rules;
        bool fastFireball = false; // Modifier: a quicker fireball cast (see SetFastFireball).
        // Points spent on aggression / zoning / grappling when the plan was built from an allocation
        // (all zero for the fixed presets). Their shares drive the behaviour; their absolute values
        // drive the power (see PlanFromPoints).
        int points[3] = { 0, 0, 0 };
    };

    // A plan from an allocation of points. Behaviour follows the shares (points in an axis divided
    // by the total), so a build that puts everything in one axis never does the other things;
    // power (damage, fireball strength, health) follows the absolute points.
    // TODO(OM): replace the fixed formulas with data and let upgrades lift the caps.
    GamePlan PlanFromPoints(int aggression, int zoning, int grappling);

    // The shipped plans: Zoner, Rushdown, Defensive and a rule-less Reactive baseline.
    const std::vector<GamePlan>& BuiltinGamePlans();

    // Standard tunings for the preset opponents.
    enum class AiProfile
    {
        Passive,
        Reactive,
        Aggressive,
        Defensive,
    };
    AiTuning TuningForProfile(AiProfile profile);

    // Advances one fixed tick and returns the inputs to hold.
    AiIntent TickAiBrain(
        AiBrain& brain, const AiFighterView& self, const AiFighterView& opponent, AiRole role, const AiTuning& tuning,
        const GamePlan* plan = nullptr);

    // Converts an intent into a command, deriving pressed/released edges from `previous`.
    void ApplyAiIntent(const AiIntent& intent, uint32_t tick, const Engine::InputCommand& previous, Engine::InputCommand& out);

    // Steers two brains into a back-and-forth fight: alternates which fighter is on the
    // offensive, makes the other guard imperfectly, forces action whenever nothing has happened
    // for a moment, and lets the round end in a knockout after a set time. Only the brains'
    // choices are shaped - hits, blocks and damage are real results.
    struct FightDirector
    {
        uint32_t seed = 1;
        float fightLengthSeconds = 70.0f;

        AiRole role[2] = { AiRole::Neutral, AiRole::Neutral };
        AiTuning tuning[2];
        float elapsedSeconds = 0.0f;
        bool finale = false;

        void Reset(uint32_t newSeed, int health0, int health1);

        // Once per fixed tick. `activity`: either fighter is attacking or stunned this tick.
        void Update(float deltaSeconds, int health0, int health1, bool activity);

    private:
        enum class Phase
        {
            Neutral,
            Offense,
        };
        Phase m_phase = Phase::Neutral;
        float m_phaseSeconds = 0.0f;
        float m_neutralSeconds = 0.8f;
        float m_quietSeconds = 0.0f;
        int m_maxHealth = 100;
        bool m_allIn = false;
        float m_urgentSeconds = 0.0f;
        int m_attacker = 0;
        int m_hitsThisOffense = 0;
        int m_swapAfterHits = 3;
        int m_lastHealth[2] = { 100, 100 };
        uint32_t m_rng = 1;

        void BeginNeutral();
        void BeginOffense(int attacker);
        // Who should be pressing: the offense alternates between the fighters, except that a
        // fighter that is nearly out of health takes it (a last stand) before the lethal phase.
        int ChooseAttacker(int health0, int health1) const;
        void ApplyTunings();
    };
}

#endif // OMD_PROTOTYPE
