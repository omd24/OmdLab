#if defined(OMD_PROTOTYPE)

#include "AiOpponent.h"

#include "GameConstants.h"
#include "InputBindings.h"
#include "Foundation/Log.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace Game
{
    namespace
    {
        enum AiButtonBits : uint8_t
        {
            kBitPunch = 1,
            kBitKick = 2,
            kBitSpecial = 4,
            kBitBlock = 8,
            kBitRun = 16,
            kBitJump = 32,
            kBitGrab = 64,
            kBitCrouch = 128,
        };

        constexpr float kStrikeRange = 1.25f;     // Close enough that a ground strike connects.
        constexpr float kThreatRange = 1.8f;      // An opponent attack inside this is worth reacting to.
        constexpr float kFireballMinRange = 2.3f;
        // The grab reaches about 1.7 units (see the grab's hitbox in moves.combat); an attempt is made a little
        // beyond that, so a grab can be slightly mistimed or misjudged, but never thrown from far away.
        constexpr float kGrabAttemptRange = 1.95f;
        constexpr float kJumpInMinRange = 1.4f;
        constexpr float kJumpInMaxRange = 3.4f;
        constexpr int kSafeHealth = 22;           // Below this a non-lethal brain stops attacking.
        constexpr int kComboSafeHealth = 42;      // ...and below this it stops starting combos.
        constexpr float kWalkSpeed = 2.0f;        // Mirrors the character's walk speed, for plan lengths.
        constexpr int kGrabPokeReactionTicks = 8; // Up to this long after a grab begins a punch still beats it; later only a jump gets out (measured with --grab-test).

        int RandRange(uint32_t& rng, int lo, int hi)
        {
            return lo + static_cast<int>(AiRand01(rng) * static_cast<float>(hi - lo + 1));
        }

        void Push(AiBrain& brain, int ticks, float axis, uint8_t held)
        {
            brain.plan.push_back(AiStep{ std::max(1, ticks), axis, held });
        }

        void Tap(AiBrain& brain, uint8_t bit, int gapAfter, float axis = 0.0f)
        {
            Push(brain, 1, axis, bit);
            Push(brain, gapAfter, axis, 0);
        }

        void StartPlan(AiBrain& brain)
        {
            brain.planIndex = 0;
            brain.stepTicksLeft = brain.plan.empty() ? 0 : brain.plan[0].ticks;
        }

        // Combo strings reuse the existing cancel chains: the gaps keep each press inside the
        // previous move's cancel window.
        void AppendCombo(AiBrain& brain, int kind)
        {
            switch (kind)
            {
            case 0: // punch, punch, punch
                Tap(brain, kBitPunch, 9);
                Tap(brain, kBitPunch, 9);
                Tap(brain, kBitPunch, 14);
                break;
            case 1: // punch, punch, kick
                Tap(brain, kBitPunch, 9);
                Tap(brain, kBitPunch, 9);
                Tap(brain, kBitKick, 18);
                break;
            case 2: // kick, kick, kick
                Tap(brain, kBitKick, 13);
                Tap(brain, kBitKick, 13);
                Tap(brain, kBitKick, 22);
                break;
            default: // kick, kick, punch
                Tap(brain, kBitKick, 13);
                Tap(brain, kBitKick, 13);
                Tap(brain, kBitPunch, 18);
                break;
            }
        }

        void BuildCombo(AiBrain& brain, int kind)
        {
            brain.plan.clear();
            AppendCombo(brain, kind);
            StartPlan(brain);
        }

        // Run toward the opponent, then start a string: a punish that has to cover some distance first.
        void BuildRunThenCombo(AiBrain& brain, float towardAxis, int runTicks, int kind)
        {
            brain.plan.clear();
            Push(brain, std::max(4, runTicks), towardAxis, kBitRun);
            AppendCombo(brain, kind);
            StartPlan(brain);
        }

        void BuildSingle(AiBrain& brain, uint8_t bit, int recovery)
        {
            brain.plan.clear();
            Tap(brain, bit, recovery);
            if (bit == kBitSpecial)
            {
                brain.ticksSinceFireball = 0;
                brain.fireballGapTicks = RandRange(brain.rng, 420, 760);
            }
            StartPlan(brain);
        }

        // The rising kick: Crouch + Kick pressed together.
        void BuildAntiAir(AiBrain& brain)
        {
            brain.plan.clear();
            Push(brain, 1, 0.0f, kBitCrouch | kBitKick);
            Push(brain, 16, 0.0f, 0);
            StartPlan(brain);
        }

        // A held Special throws a slow fireball (the opponent is tempted to jump it); a quick tap once the
        // cast is over throws the fast one while the opponent is still in the air or landing.
        void BuildFireballMix(AiBrain& brain)
        {
            brain.plan.clear();
            Push(brain, 14, 0.0f, kBitSpecial);
            Push(brain, 70, 0.0f, 0);
            Tap(brain, kBitSpecial, 40);
            brain.ticksSinceFireball = 0;
            brain.fireballGapTicks = RandRange(brain.rng, 420, 760);
            StartPlan(brain);
        }

        // A fireball, then a run in behind it: the ball goes first and the string arrives as it lands.
        void BuildFireballRush(AiBrain& brain, float towardAxis, float distance, int comboKind)
        {
            brain.plan.clear();
            Tap(brain, kBitSpecial, 6);
            Push(brain, 16, 0.0f, 0);
            const int runTicks = std::clamp(static_cast<int>((distance - 1.0f) / 4.0f * 60.0f) - 14, 10, 60);
            Push(brain, runTicks, towardAxis, kBitRun);
            AppendCombo(brain, comboKind);
            brain.ticksSinceFireball = 0;
            brain.fireballGapTicks = RandRange(brain.rng, 420, 760);
            StartPlan(brain);
        }

        // The smoke: Crouch + Special pressed together.
        void BuildSmoke(AiBrain& brain)
        {
            brain.plan.clear();
            Push(brain, 1, 0.0f, kBitCrouch | kBitSpecial);
            Push(brain, 46, 0.0f, 0);
            brain.ticksSinceFireball = 0;
            brain.fireballGapTicks = RandRange(brain.rng, 420, 760);
            StartPlan(brain);
        }

        void BuildMove(AiBrain& brain, float axis, int ticks, bool run = false)
        {
            brain.plan.clear();
            Push(brain, ticks, axis, run ? kBitRun : 0);
            StartPlan(brain);
        }

        void BuildBlock(AiBrain& brain, int delayTicks, int holdTicks)
        {
            brain.plan.clear();
            if (delayTicks > 0)
            {
                Push(brain, delayTicks, 0.0f, 0);
            }
            Push(brain, holdTicks, 0.0f, kBitBlock);
            StartPlan(brain);
        }

        // Jump toward the opponent and throw an aerial strike on the way down (a strike thrown
        // early passes over a standing opponent), or jump away.
        void BuildJumpIn(AiBrain& brain, float towardAxis)
        {
            brain.plan.clear();
            brain.ticksSinceJump = 0;
            Push(brain, 1, towardAxis, kBitJump);
            Push(brain, RandRange(brain.rng, 17, 21), towardAxis, 0);
            Tap(brain, (AiRand01(brain.rng) < 0.5f) ? kBitPunch : kBitKick, 26, towardAxis);
            StartPlan(brain);
        }

        // Escape from a corner: jump toward the opponent and over them, landing on the open side.
        void BuildJumpOver(AiBrain& brain, float towardAxis)
        {
            brain.plan.clear();
            brain.ticksSinceJump = 0;
            Push(brain, 1, towardAxis, kBitJump);
            Push(brain, 44, towardAxis, 0);
            StartPlan(brain);
        }

        void BuildJumpAway(AiBrain& brain, float awayAxis)
        {
            brain.plan.clear();
            brain.ticksSinceJump = 0;
            Push(brain, 1, awayAxis, kBitJump);
            Push(brain, 40, awayAxis, 0);
            StartPlan(brain);
        }

        AiIntent IntentFromStep(const AiStep& step)
        {
            AiIntent intent;
            intent.axis = step.axis;
            intent.punch = (step.held & kBitPunch) != 0;
            intent.kick = (step.held & kBitKick) != 0;
            intent.special = (step.held & kBitSpecial) != 0;
            intent.block = (step.held & kBitBlock) != 0;
            intent.run = (step.held & kBitRun) != 0;
            intent.jump = (step.held & kBitJump) != 0;
            intent.grab = (step.held & kBitGrab) != 0;
            intent.crouch = (step.held & kBitCrouch) != 0;
            return intent;
        }

        // The first input of the plan that was just built.
        AiIntent Begin(const AiBrain& brain)
        {
            return IntentFromStep(brain.plan[0]);
        }

        // Closing the distance: always something active - run, jump-in, fireball or walk.
        AiIntent ChooseApproach(
            AiBrain& brain, float distance, float toward, AiRole role, const AiTuning& tuning, int opponentHealth, bool targetFree)
        {
            const float roll = AiRand01(brain.rng);
            const bool fireballOk = tuning.lethal || opponentHealth > 30;
            if (distance > kFireballMinRange && fireballOk && roll < tuning.fireballChance && (targetFree || AiRand01(brain.rng) < 0.25f))
            {
                BuildSingle(brain, kBitSpecial, 46);
                return Begin(brain);
            }
            if (distance > kJumpInMinRange && distance < kJumpInMaxRange && (tuning.lethal || opponentHealth > kSafeHealth) &&
                AiRand01(brain.rng) < tuning.jumpChance)
            {
                BuildJumpIn(brain, toward);
                return Begin(brain);
            }
            if (distance > 2.2f && AiRand01(brain.rng) < tuning.runChance)
            {
                const float seconds = std::max(0.0f, distance - kStrikeRange) / 4.0f;
                BuildMove(brain, toward, std::clamp(static_cast<int>(seconds * 60.0f), 10, 60), true);
                return Begin(brain);
            }
            (void)role;
            const float walkSeconds = std::max(0.0f, distance - kStrikeRange + 0.1f) / kWalkSpeed;
            BuildMove(brain, toward, std::clamp(static_cast<int>(walkSeconds * 60.0f), 8, 50));
            return Begin(brain);
        }

        // In striking range with the initiative: a combo or a single strike.
        AiIntent ChooseStrike(AiBrain& brain, AiRole role, const AiTuning& tuning, int opponentHealth)
        {
            const bool combosOk = tuning.allowCombos && (tuning.lethal || opponentHealth > kComboSafeHealth);
            const float comboShare = combosOk ? (role == AiRole::Attacker ? 0.6f : 0.3f) : 0.0f;
            const float roll = AiRand01(brain.rng);
            if (roll < comboShare)
            {
                BuildCombo(brain, RandRange(brain.rng, 0, 3));
            }
            else if (roll < comboShare + (1.0f - comboShare) * 0.5f)
            {
                BuildSingle(brain, kBitPunch, 12);
            }
            else
            {
                BuildSingle(brain, kBitKick, 16);
            }
            return Begin(brain);
        }

        bool ConditionHolds(
            AiCondition condition, float value, const AiBrain& brain, const AiFighterView& self, const AiFighterView& opponent,
            float distance, const AiTuning& tuning)
        {
            const int selfPercent = self.health * 100 / std::max(1, self.maxHealth);
            const int opponentPercent = opponent.health * 100 / std::max(1, opponent.maxHealth);
            switch (condition)
            {
            case AiCondition::Always: return true;
            case AiCondition::DistanceAbove: return distance > value;
            case AiCondition::DistanceBelow: return distance < value;
            case AiCondition::OpponentRunning: return opponent.running;
            case AiCondition::OpponentAirborne: return opponent.airborne;
            case AiCondition::OpponentApproaching: return opponent.running || opponent.airborne;
            case AiCondition::OpponentStunned: return opponent.stunned;
            case AiCondition::OpponentExposed: return opponent.exposed;
            case AiCondition::SelfHealthBelow: return static_cast<float>(selfPercent) < value;
            case AiCondition::OpponentHealthBelow: return static_cast<float>(opponentPercent) < value;
            case AiCondition::OpponentGuarding: return opponent.guarding;
            case AiCondition::FireballReady:
                return brain.ticksSinceFireball > (tuning.fireballCooldownTicks > 0 ? tuning.fireballCooldownTicks : brain.fireballGapTicks);
            }
            return false;
        }

        // First rule whose conditions hold and whose chance roll passes, or nothing.
        std::optional<AiIntent> TryPlanRules(
            AiBrain& brain, const GamePlan& plan, const AiFighterView& self, const AiFighterView& opponent, float distance, float toward)
        {
            for (const AiRule& rule : plan.rules)
            {
                if (!ConditionHolds(rule.condition, rule.value, brain, self, opponent, distance, plan.tuning) ||
                    !ConditionHolds(rule.condition2, rule.value2, brain, self, opponent, distance, plan.tuning))
                {
                    continue;
                }
                if (rule.chance < 1.0f && AiRand01(brain.rng) >= rule.chance)
                {
                    continue;
                }
                switch (rule.action)
                {
                case AiAction::WalkToward: BuildMove(brain, toward, rule.ticks); break;
                case AiAction::RunToward:
                {
                    const float seconds = std::max(0.0f, distance - kStrikeRange) / 4.0f;
                    BuildMove(brain, toward, std::clamp(static_cast<int>(seconds * 60.0f), 10, 60), true);
                    break;
                }
                case AiAction::WalkAway: BuildMove(brain, -toward, rule.ticks); break;
                case AiAction::RunAway: BuildMove(brain, -toward, rule.ticks, true); break;
                case AiAction::JumpIn: BuildJumpIn(brain, toward); break;
                case AiAction::JumpAway: BuildJumpAway(brain, -toward); break;
                case AiAction::Fireball: BuildSingle(brain, kBitSpecial, 46); break;
                case AiAction::Guard: BuildBlock(brain, 0, rule.ticks); break;
                case AiAction::Strike: BuildSingle(brain, (AiRand01(brain.rng) < 0.5f) ? kBitPunch : kBitKick, 14); break;
                case AiAction::String: BuildCombo(brain, RandRange(brain.rng, 0, 3)); break;
                case AiAction::Grab: BuildSingle(brain, kBitGrab, 40); break;
                case AiAction::FireballMix: BuildFireballMix(brain); break;
                case AiAction::Smoke: BuildSmoke(brain); break;
                case AiAction::FireballRush: BuildFireballRush(brain, toward, distance, RandRange(brain.rng, 0, 3)); break;
                case AiAction::AntiAir: BuildAntiAir(brain); break;
                case AiAction::Wait:
                    brain.plan.clear();
                    Push(brain, rule.ticks, 0.0f, 0);
                    StartPlan(brain);
                    break;
                }
                return Begin(brain);
            }
            return std::nullopt;
        }
    }

    float AiRand01(uint32_t& state)
    {
        state = state * 1664525u + 1013904223u;
        return static_cast<float>(state >> 8) / 16777216.0f;
    }

    void ResetAiBrain(AiBrain& brain, uint32_t seed)
    {
        brain = AiBrain{};
        brain.rng = seed * 2654435761u + 12345u;
        brain.fireballGapTicks = RandRange(brain.rng, 420, 760);
    }

    AiTuning TuningForProfile(AiProfile profile)
    {
        AiTuning tuning;
        switch (profile)
        {
        case AiProfile::Passive:
            tuning.blockChance = 0.6f;
            tuning.punishChance = 0.5f;
            tuning.grabAnswerChance = 0.2f;
            tuning.grabReactionTicks = 20;
            tuning.attackRate = 0.6f;
            tuning.fireballChance = 0.08f;
            tuning.jumpChance = 0.08f;
            tuning.allowCombos = false;
            break;
        case AiProfile::Reactive:
            tuning.blockChance = 0.8f;
            tuning.punishChance = 0.8f;
            tuning.grabAnswerChance = 0.5f;
            tuning.grabReactionTicks = 14;
            tuning.attackRate = 1.0f;
            tuning.fireballChance = 0.12f;
            break;
        case AiProfile::Aggressive:
            tuning.blockChance = 0.5f;
            tuning.punishChance = 0.7f;
            tuning.grabAnswerChance = 0.35f;
            tuning.grabReactionTicks = 17;
            tuning.attackRate = 1.8f;
            tuning.fireballChance = 0.15f;
            tuning.jumpChance = 0.22f;
            break;
        case AiProfile::Defensive:
            tuning.blockChance = 0.95f;
            tuning.perfectBlockChance = 0.6f;
            tuning.punishChance = 0.9f;
            tuning.grabAnswerChance = 0.8f;
            tuning.grabReactionTicks = 9;
            tuning.attackRate = 0.6f;
            tuning.fireballChance = 0.05f;
            tuning.jumpChance = 0.05f;
            tuning.allowCombos = false;
            break;
        }
        return tuning;
    }

    namespace
    {
    AiIntent TickAiBrainCore(
        AiBrain& brain, const AiFighterView& self, const AiFighterView& opponent, AiRole role, const AiTuning& tuning,
        const GamePlan* plan)
    {
        ++brain.ticksSinceFireball;
        ++brain.ticksSinceJump;
        if (brain.fireballReactionLock > 0)
        {
            --brain.fireballReactionLock;
        }
        if (brain.antiAirLock > 0)
        {
            --brain.antiAirLock;
        }
        if (brain.perfectCooldown > 0)
        {
            --brain.perfectCooldown;
        }
        if (brain.smokeFollowLock > 0)
        {
            --brain.smokeFollowLock;
        }
        // Thresholds below are percentages, so they hold at any max health.
        const int opponentPercent = opponent.health * 100 / std::max(1, opponent.maxHealth);
        // Hurt, or the fight is over (the opponent is down): no input at all.
        if (self.stunned || opponent.knockedOut)
        {
            brain.plan.clear();
            brain.planIndex = 0;
            brain.stepTicksLeft = 0;
            brain.cooldownTicks = std::max(brain.cooldownTicks, 4);
            if (self.blockStunned && !opponent.knockedOut)
            {
                // Still guarding: the next link of a string has to meet a raised guard.
                brain.guardCarryTicks = 10;
                AiIntent guard;
                guard.block = true;
                return guard;
            }
            return {};
        }
        if (brain.guardCarryTicks > 0)
        {
            --brain.guardCarryTicks;
            if (opponent.attacking && !opponent.exposed && std::fabs(opponent.x - self.x) < kThreatRange)
            {
                brain.plan.clear();
                brain.planIndex = 0;
                brain.stepTicksLeft = 0;
                AiIntent guard;
                guard.block = true;
                return guard;
            }
            brain.guardCarryTicks = 0;
        }

        const float dx = opponent.x - self.x;
        const float distance = std::fabs(dx);
        const float toward = dx >= 0.0f ? 1.0f : -1.0f;

        // An enemy fireball is coming: decide once, with a deliberately mixed bag of answers -
        // guard, jump it (the timing can be right or off), run into it, or throw one back.
        // The cast itself is the earliest warning: the thrower is visible for ~0.4 s before the
        // ball exists, which is what gives a jump time to be timed.
        const bool castWarning = opponent.castingFireball && opponent.framesInMove < opponent.releaseFrame &&
                                 (opponent.attackInstance | 0x80000000u) != brain.lastProjectileId && distance > 1.6f;
        const bool flightWarning = self.incomingProjectile && self.incomingId != brain.lastProjectileId &&
                                   self.incomingDistance < 4.0f && brain.fireballReactionLock == 0;
        if (!self.attacking && !self.airborne && (castWarning || flightWarning))
        {
            brain.lastProjectileId = castWarning ? (opponent.attackInstance | 0x80000000u) : self.incomingId;
            brain.fireballReactionLock = 80;
            float r = AiRand01(brain.rng);
            if (tuning.fireballAnswerSkill > 0.0f && AiRand01(brain.rng) < tuning.fireballAnswerSkill)
            {
                r *= 0.65f; // A sound answer: only the guard and jump bands.
            }
            // Ticks until the ball reaches this fighter: the rest of the cast, then 6 units/s
            // from just in front of the thrower (the body edge is ~0.6 away).
            const float travelDistance = castWarning ? std::max(0.0f, distance - 0.7f) : self.incomingDistance;
            const int untilRelease = castWarning ? static_cast<int>(opponent.releaseFrame - opponent.framesInMove) : 0;
            const int arrival = std::max(0, untilRelease + static_cast<int>((travelDistance - 0.6f) * 10.0f));
            Foundation::Log::Write(
                Foundation::Log::Severity::Info, "AI", "fireball reaction: roll=%.2f arrival=%d ticks (%s)", r, arrival,
                castWarning ? "cast" : "in flight");
            if (r < 0.25f)
            {
                // A guard timed to the ball's arrival lands inside the perfect-block window.
                const bool timedGuard = tuning.perfectBlockChance > 0.0f && brain.perfectCooldown == 0 && AiRand01(brain.rng) < tuning.perfectBlockChance;
                if (timedGuard)
                {
                    brain.perfectCooldown = tuning.perfectBlockCooldownTicks;
                }
                BuildBlock(brain, std::max(0, arrival - (timedGuard ? 1 + RandRange(brain.rng, 0, tuning.perfectBlockSpread) : 8)), 26);
                return Begin(brain);
            }
            if (r < 0.65f)
            {
                // The apex of a jump is ~21 ticks in and is the only part that clears the ball:
                // jump so the apex meets it, with a timing error that is sometimes too big.
                const int error = RandRange(brain.rng, -6, 6);
                const int wait = std::max(0, arrival - 21 + error);
                brain.plan.clear();
                if (wait > 0)
                {
                    Push(brain, wait, 0.0f, 0);
                }
                const float axis = (AiRand01(brain.rng) < 0.6f) ? toward : 0.0f;
                brain.ticksSinceJump = 0;
                Push(brain, 1, axis, kBitJump);
                Push(brain, 44, axis, 0);
                StartPlan(brain);
                return Begin(brain);
            }
            if (r < 0.8f)
            {
                // A mistake: run straight into it.
                BuildMove(brain, toward, 22, true);
                return Begin(brain);
            }
            if (r < 0.86f && travelDistance > 2.0f)
            {
                BuildSingle(brain, kBitSpecial, 46); // Trade: the two fireballs cancel.
                return Begin(brain);
            }
            BuildBlock(brain, 0, 24);
            return Begin(brain);
        }

        // The opponent's strike was just perfectly blocked (by this fighter): it cannot act or guard for a
        // while, so go for it - always, with a full string, running in first if need be.
        if (opponent.punishWindowLeft == 0)
        {
            brain.windowPunished = false;
        }
        else if (!brain.windowPunished && !self.attacking && !self.airborne)
        {
            brain.windowPunished = true;
            const int comboKind = RandRange(brain.rng, 0, 3);
            if (distance < kStrikeRange + 0.15f)
            {
                BuildCombo(brain, comboKind);
            }
            else
            {
                BuildRunThenCombo(brain, toward, std::max(0, static_cast<int>((distance - 1.0f) / 4.0f * 60.0f)), comboKind);
            }
            Foundation::Log::Write(
                Foundation::Log::Severity::Info, "AI", "punish window: string at distance %.2f (%u ticks left)", distance, opponent.punishWindowLeft);
            return Begin(brain);
        }

        // The opponent is stunned by a smoke: run in and start a full string (not a punish - it was set up).
        if (opponent.smoked && !self.attacking && !self.airborne && brain.smokeFollowLock == 0)
        {
            brain.smokeFollowLock = 100;
            const int arrival = std::max(0, static_cast<int>((distance - 1.0f) / 4.0f * 60.0f));
            BuildRunThenCombo(brain, toward, arrival, RandRange(brain.rng, 0, 3));
            Foundation::Log::Write(
                Foundation::Log::Severity::Info, "AI", "smoke follow-up: run in (%d ticks) then a string, distance %.2f", arrival, distance);
            return Begin(brain);
        }

        // A jump-in that has come close: answer it once with the rising kick.
        if (!self.attacking && !self.airborne && opponent.airborne && distance < 1.7f && brain.antiAirLock == 0)
        {
            brain.antiAirLock = 50;
            if (AiRand01(brain.rng) < tuning.antiAirChance)
            {
                BuildAntiAir(brain);
                Foundation::Log::Write(Foundation::Log::Severity::Info, "AI", "anti-air at distance %.2f", distance);
                return Begin(brain);
            }
        }

        // An incoming grab cannot be guarded: answer it with a poke (a fast reaction) or by jumping out
        // (a slower one), then punish with a full string - or get caught.
        if (!self.attacking && !self.airborne && opponent.grabbing && opponent.attackInstance != brain.lastReactedInstance &&
            distance < kThreatRange)
        {
            brain.lastReactedInstance = opponent.attackInstance;
            if (AiRand01(brain.rng) < tuning.grabAnswerChance)
            {
                const int reaction = std::max(2, tuning.grabReactionTicks + RandRange(brain.rng, -3, 3));
                const int wait = std::max(0, reaction - static_cast<int>(opponent.framesInMove));
                brain.plan.clear();
                if (wait > 0)
                {
                    Push(brain, wait, 0.0f, 0);
                }
                if (reaction <= kGrabPokeReactionTicks)
                {
                    AppendCombo(brain, RandRange(brain.rng, 0, 1)); // The poke is the string's first punch.
                }
                else
                {
                    brain.ticksSinceJump = 0;
                    Push(brain, 1, toward, kBitJump);
                    Push(brain, 18, toward, 0);
                    Tap(brain, kBitPunch, 26, toward); // The aerial strike, then the string on landing.
                    AppendCombo(brain, RandRange(brain.rng, 0, 3));
                }
                StartPlan(brain);
                Foundation::Log::Write(
                    Foundation::Log::Severity::Info, "AI", "grab answer: %s after %d ticks", reaction <= kGrabPokeReactionTicks ? "poke" : "jump out", reaction);
                return Begin(brain);
            }
        }

        // React to a fresh opponent attack, once per attack: guard it (with some reaction
        // delay) or, when not guarding, sometimes walk into it.
        if (!self.attacking && !self.airborne && opponent.attacking && !opponent.grabbing && opponent.attackInstance != brain.lastReactedInstance &&
            distance < kThreatRange && opponent.framesInMove < opponent.strikeEndFrame)
        {
            brain.lastReactedInstance = opponent.attackInstance;
            if (AiRand01(brain.rng) < tuning.blockChance)
            {
                const int remaining = static_cast<int>(opponent.strikeEndFrame) - static_cast<int>(opponent.framesInMove);
                int guardDelay = RandRange(brain.rng, 0, 3);
                if (tuning.perfectBlockChance > 0.0f && brain.perfectCooldown == 0 && AiRand01(brain.rng) < tuning.perfectBlockChance)
                {
                    // Try to raise the guard just before the strike lands, inside the perfect-block window.
                    // The timing is never exact: the guard goes up 1 to 1 + spread ticks early, so only some
                    // attempts are perfect and the rest are ordinary blocks - and an attempt has a cooldown.
                    brain.perfectCooldown = tuning.perfectBlockCooldownTicks;
                    const int untilStrike = static_cast<int>(opponent.strikeStartFrame) - static_cast<int>(opponent.framesInMove);
                    guardDelay = std::max(0, untilStrike - 1 - RandRange(brain.rng, 0, tuning.perfectBlockSpread));
                }
                BuildBlock(brain, guardDelay, std::clamp(remaining + 8, 12, 40));
                return Begin(brain);
            }
            if (AiRand01(brain.rng) < tuning.mistakeChance)
            {
                BuildMove(brain, toward, RandRange(brain.rng, 8, 16));
                return Begin(brain);
            }
        }

        // Punish an attack that has run out (whiffed, blocked or perfectly blocked) while the attacker
        // is still recovering - with what fits the time it has left: a full string when close, a run-in
        // and a string when it can arrive in time, otherwise a fireball from range.
        if (!self.attacking && !self.airborne && opponent.attacking && opponent.exposed &&
            opponent.attackInstance != brain.lastPunishedInstance)
        {
            brain.lastPunishedInstance = opponent.attackInstance;
            if (AiRand01(brain.rng) < tuning.punishChance && (tuning.lethal || opponentPercent > kSafeHealth))
            {
                const int remaining = static_cast<int>(opponent.recoveryTicksLeft);
                const int comboKind = RandRange(brain.rng, 0, 3);
                // A long recovery is a chance for the big one: a throw cannot be guarded and hits hard.
                if (remaining >= 22 && distance < kGrabAttemptRange - 0.25f && AiRand01(brain.rng) < tuning.grabPunishChance)
                {
                    BuildSingle(brain, kBitGrab, 40);
                    Foundation::Log::Write(
                        Foundation::Log::Severity::Info, "AI", "punish: grab at distance %.2f (%d ticks of recovery left)", distance, remaining);
                    return Begin(brain);
                }
                if (distance < kStrikeRange + 0.15f)
                {
                    if (remaining >= 12)
                    {
                        BuildCombo(brain, comboKind);
                    }
                    else
                    {
                        BuildSingle(brain, (AiRand01(brain.rng) < 0.5f) ? kBitPunch : kBitKick, 12);
                    }
                    Foundation::Log::Write(
                        Foundation::Log::Severity::Info, "AI", "punish: %s at distance %.2f (%d ticks of recovery left)", remaining >= 12 ? "string" : "single strike",
                        distance, remaining);
                    return Begin(brain);
                }
                // Running covers ~4 units/s; a string needs about 9 ticks to start hitting.
                const int arrival = static_cast<int>((distance - 1.0f) / 4.0f * 60.0f);
                if (arrival + 9 <= remaining - 2)
                {
                    BuildRunThenCombo(brain, toward, arrival, comboKind);
                    Foundation::Log::Write(
                        Foundation::Log::Severity::Info, "AI", "punish: run in (%d ticks) then a string, distance %.2f, %d ticks of recovery left", arrival,
                        distance, remaining);
                    return Begin(brain);
                }
                if (distance > kFireballMinRange && brain.ticksSinceFireball > 90)
                {
                    BuildSingle(brain, kBitSpecial, 46);
                    Foundation::Log::Write(
                        Foundation::Log::Severity::Info, "AI", "punish: fireball from distance %.2f (%d ticks of recovery left)", distance, remaining);
                    return Begin(brain);
                }
            }
        }

        // Run the current plan.
        if (brain.planIndex < brain.plan.size())
        {
            const AiIntent intent = IntentFromStep(brain.plan[brain.planIndex]);
            if (--brain.stepTicksLeft <= 0)
            {
                ++brain.planIndex;
                if (brain.planIndex < brain.plan.size())
                {
                    brain.stepTicksLeft = brain.plan[brain.planIndex].ticks;
                }
                else
                {
                    brain.plan.clear();
                    brain.planIndex = 0;
                    const float rate = std::max(0.1f, tuning.attackRate);
                    brain.cooldownTicks = static_cast<int>(static_cast<float>(RandRange(brain.rng, 3, 10)) / rate);
                }
            }
            return intent;
        }

        if (self.attacking || self.airborne)
        {
            return {};
        }
        if (brain.cooldownTicks > 0)
        {
            --brain.cooldownTicks;
            return {};
        }

        // Choose something new. There is no "stand and wait" option: every choice moves the
        // fighter or attacks.

        // Cornered: the wall is behind this fighter (the opponent stands between it and the
        // open stage). Walking toward a wall to chase does not count - then the opponent is on
        // the wall side. Mostly escape by jumping over the opponent.
        constexpr float kCornerZone = 0.9f;
        const float wallSide = self.x >= 0.0f ? 1.0f : -1.0f;
        if (std::fabs(self.x) > kStageFighterLimit - kCornerZone && toward * wallSide < 0.0f && distance < 2.4f &&
            AiRand01(brain.rng) < 0.6f)
        {
            Foundation::Log::Write(Foundation::Log::Severity::Info, "AI", "corner escape at x=%.2f", self.x);
            BuildJumpOver(brain, toward);
            return Begin(brain);
        }
        if (plan != nullptr)
        {
            if (const std::optional<AiIntent> planned = TryPlanRules(brain, *plan, self, opponent, distance, toward))
            {
                return *planned;
            }
        }
        const bool opponentLow = !tuning.lethal && opponentPercent <= kSafeHealth;
        // A fireball is only worth throwing when the target can answer it (not mid-attack,
        // airborne or stunned) - otherwise it is a free hit rather than an exchange.
        const bool targetFree = !opponent.attacking && !opponent.airborne && !opponent.stunned;
        const float roll = AiRand01(brain.rng);

        // Variety: an action that has not happened for a while goes first.
        const int kFireballGapTicks = brain.fireballGapTicks;
        constexpr int kJumpGapTicks = 300;
        if (!opponentLow)
        {
            if (brain.ticksSinceFireball > kFireballGapTicks && (tuning.lethal || opponentPercent > 30) &&
                !(opponent.castingFireball && AiRand01(brain.rng) < 0.75f) && (targetFree || brain.ticksSinceFireball > kFireballGapTicks + 240))
            {
                if (distance > kFireballMinRange)
                {
                    BuildSingle(brain, kBitSpecial, 46);
                }
                else
                {
                    // Too close for the throw to read: step back to range first, then throw.
                    const float needed = kFireballMinRange + 0.4f - distance;
                    brain.plan.clear();
                    Push(brain, std::clamp(static_cast<int>(needed / kWalkSpeed * 60.0f), 15, 70), -toward, 0);
                    Tap(brain, kBitSpecial, 46);
                    brain.ticksSinceFireball = 0;
                    StartPlan(brain);
                }
                return Begin(brain);
            }
            if (brain.ticksSinceJump > kJumpGapTicks && distance > 1.0f && distance < kJumpInMaxRange &&
                (tuning.lethal || opponentPercent > kSafeHealth))
            {
                BuildJumpIn(brain, toward);
                return Begin(brain);
            }
        }

        if (role == AiRole::Defender || opponentLow)
        {
            // Not the one pressing: keep moving - back off, jump away, throw a fireball from
            // range, guard for a beat, or counter when the opponent is right there.
            if (distance < kStrikeRange + 0.2f)
            {
                if (roll < 0.35f)
                {
                    BuildMove(brain, -toward, RandRange(brain.rng, 14, 28));
                }
                else if (roll < 0.62f)
                {
                    BuildJumpAway(brain, -toward);
                }
                else if (roll < 0.82f || opponentLow)
                {
                    BuildBlock(brain, 0, RandRange(brain.rng, 8, 16));
                }
                else
                {
                    return ChooseStrike(brain, role, tuning, opponentPercent);
                }
                return Begin(brain);
            }
            if (distance > kFireballMinRange && !opponentLow && roll < 0.4f && targetFree)
            {
                BuildSingle(brain, kBitSpecial, 46);
                return Begin(brain);
            }
            // A short step back only while still close - a fighter that keeps backing away from
            // the one pressing it opens the distance and stalls the fight.
            if (distance < 2.0f && roll < 0.7f)
            {
                BuildMove(brain, -toward, RandRange(brain.rng, 6, 12));
                return Begin(brain);
            }
            return ChooseApproach(brain, distance, toward, role, tuning, opponentPercent, targetFree);
        }

        if (distance > kStrikeRange)
        {
            return ChooseApproach(brain, distance, toward, role, tuning, opponentPercent, targetFree);
        }
        return ChooseStrike(brain, role, tuning, opponentPercent);
    }

    // A filler action for a fighter that has been standing: not necessarily a good one. A step back or
    // forward, a jump back or a jump-in, a strike that may well whiff, a short guard, or (mostly for a
    // zoner) a fireball thrown at whatever range it happens to be - which a rushdown opponent can
    // interrupt for a counter. Weights depend on what the situation allows.
    void BuildFiller(AiBrain& brain, const AiFighterView& self, const AiFighterView& opponent, const AiTuning& tuning)
    {
        const float dx = opponent.x - self.x;
        const float distance = std::fabs(dx);
        const float toward = dx >= 0.0f ? 1.0f : -1.0f;
        const float wallSide = self.x >= 0.0f ? 1.0f : -1.0f;
        const bool cornered = std::fabs(self.x) > kStageFighterLimit - 0.9f && toward * wallSide < 0.0f;
        enum Option { StepBack, StepForward, JumpBack, JumpIn, JumpOver, Whiff, FireballClose, Guard, Count };
        float weight[Count] = {};
        weight[StepBack] = (!cornered && distance < 3.5f) ? 0.22f : 0.0f;
        weight[StepForward] = distance > 1.5f ? 0.12f : 0.0f;
        weight[JumpBack] = (!cornered && distance < 3.0f && brain.ticksSinceJump > 45) ? 0.14f : 0.0f;
        weight[JumpIn] = (distance > 1.4f && distance < 3.4f && brain.ticksSinceJump > 45) ? 0.12f : 0.0f;
        weight[JumpOver] = (cornered && distance < 2.4f) ? 0.3f : 0.0f;
        weight[Whiff] = distance < 2.4f ? 0.14f : 0.0f;
        weight[FireballClose] = brain.ticksSinceFireball > 50 ? tuning.fillerFireballWeight : 0.0f;
        weight[Guard] = distance < 2.5f ? 0.08f : 0.0f;
        float total = 0.0f;
        for (const float w : weight)
        {
            total += w;
        }
        if (total <= 0.0f)
        {
            return;
        }
        float pick = AiRand01(brain.rng) * total;
        int chosen = StepBack;
        for (int i = 0; i < Count; ++i)
        {
            if (weight[i] > 0.0f && pick < weight[i])
            {
                chosen = i;
                break;
            }
            pick -= weight[i];
        }
        // Built into a scratch copy of the brain so the running plan is left alone.
        AiBrain scratch = brain;
        switch (chosen)
        {
        case StepBack: BuildMove(scratch, -toward, RandRange(scratch.rng, 10, 18)); break;
        case StepForward: BuildMove(scratch, toward, RandRange(scratch.rng, 8, 14)); break;
        case JumpBack: BuildJumpAway(scratch, -toward); break;
        case JumpIn: BuildJumpIn(scratch, toward); break;
        case JumpOver: BuildJumpOver(scratch, toward); break;
        case Whiff: BuildSingle(scratch, (AiRand01(scratch.rng) < 0.5f) ? kBitPunch : kBitKick, 10); break;
        case FireballClose: BuildSingle(scratch, kBitSpecial, 30); break;
        default: BuildBlock(scratch, 0, RandRange(scratch.rng, 10, 16)); break;
        }
        brain.filler = scratch.plan;
        brain.fillerIndex = 0;
        brain.fillerTicksLeft = brain.filler.empty() ? 0 : brain.filler[0].ticks;
        brain.rng = scratch.rng;
        brain.ticksSinceFireball = scratch.ticksSinceFireball;
        brain.ticksSinceJump = scratch.ticksSinceJump;
        brain.fireballGapTicks = scratch.fireballGapTicks;
    }
    }

    AiIntent TickAiBrain(
        AiBrain& brain, const AiFighterView& self, const AiFighterView& opponent, AiRole role, const AiTuning& tuning,
        const GamePlan* plan)
    {
        const AiIntent intent = TickAiBrainCore(brain, self, opponent, role, tuning, plan);
        const bool empty = intent.axis == 0.0f && !intent.punch && !intent.kick && !intent.special && !intent.block && !intent.run &&
                           !intent.jump && !intent.grab && !intent.crouch;
        const bool free = !self.attacking && !self.airborne && !self.stunned && !opponent.knockedOut;
        if (!free || !empty)
        {
            brain.idleTicks = 0;
            brain.filler.clear();
            return intent;
        }
        constexpr int kFillerAfterTicks = 3; // Short gaps between actions are fine; standing longer is not.
        ++brain.idleTicks;
        if (brain.filler.empty() && brain.idleTicks >= kFillerAfterTicks)
        {
            BuildFiller(brain, self, opponent, tuning);
        }
        if (brain.filler.empty())
        {
            return intent;
        }
        const AiIntent filler = IntentFromStep(brain.filler[brain.fillerIndex]);
        if (--brain.fillerTicksLeft <= 0)
        {
            ++brain.fillerIndex;
            if (brain.fillerIndex < brain.filler.size())
            {
                brain.fillerTicksLeft = brain.filler[brain.fillerIndex].ticks;
            }
            else
            {
                brain.filler.clear();
                brain.idleTicks = 0;
            }
        }
        return filler;
    }

    const std::vector<GamePlan>& BuiltinGamePlans()
    {
        static const std::vector<GamePlan> plans = []()
        {
            std::vector<GamePlan> list;
            const auto rule = [](AiCondition c, float v, AiAction a, float chance = 1.0f, int ticks = 12, AiCondition c2 = AiCondition::Always, float v2 = 0.0f)
            {
                AiRule r;
                r.condition = c;
                r.value = v;
                r.condition2 = c2;
                r.value2 = v2;
                r.action = a;
                r.chance = chance;
                r.ticks = ticks;
                return r;
            };

            // Zoner: keeps its distance and throws fireballs, hardest on an approach.
            GamePlan zoner;
            zoner.name = "Zoner";
            zoner.tuning.blockChance = 0.7f;
            zoner.tuning.punishChance = 0.6f;
            zoner.tuning.grabAnswerChance = 0.3f;
            zoner.tuning.fillerFireballWeight = 0.35f;
            zoner.tuning.antiAirChance = 0.85f;
            zoner.tuning.grabReactionTicks = 19;
            zoner.tuning.attackRate = 1.0f;
            zoner.tuning.fireballCooldownTicks = 70;
            zoner.tuning.fireballAnswerSkill = 0.5f;
            zoner.tuning.allowCombos = false;
            zoner.rules = {
                rule(AiCondition::OpponentApproaching, 0.0f, AiAction::Fireball, 0.9f, 12, AiCondition::FireballReady),
                rule(AiCondition::OpponentApproaching, 0.0f, AiAction::Smoke, 0.55f, 12, AiCondition::FireballReady),
                rule(AiCondition::DistanceAbove, 2.8f, AiAction::Smoke, 0.35f, 12, AiCondition::FireballReady),
                rule(AiCondition::DistanceAbove, 2.6f, AiAction::FireballMix, 0.4f, 12, AiCondition::FireballReady),
                rule(AiCondition::DistanceAbove, 2.3f, AiAction::Fireball, 0.85f, 12, AiCondition::FireballReady),
                rule(AiCondition::DistanceBelow, 1.3f, AiAction::Strike, 0.4f),
                rule(AiCondition::DistanceBelow, 1.9f, AiAction::JumpAway, 0.25f),
                rule(AiCondition::DistanceBelow, 2.2f, AiAction::RunAway, 0.7f, 14),
                rule(AiCondition::Always, 0.0f, AiAction::Wait, 1.0f, 10),
            };
            list.push_back(zoner);
            GamePlan zonerPlus = zoner;
            zonerPlus.name = "Zoner+";
            zonerPlus.fastFireball = true;
            list.push_back(zonerPlus);

            // Rushdown: closes the distance fast and strings attacks together.
            GamePlan rushdown;
            rushdown.name = "Rushdown";
            rushdown.tuning.blockChance = 0.4f;
            rushdown.tuning.punishChance = 0.7f;
            rushdown.tuning.grabAnswerChance = 0.35f;
            rushdown.tuning.antiAirChance = 0.2f;
            rushdown.tuning.grabReactionTicks = 17;
            rushdown.tuning.attackRate = 1.8f;
            rushdown.tuning.allowCombos = true;
            rushdown.rules = {
                rule(AiCondition::DistanceAbove, 2.4f, AiAction::RunToward),
                rule(AiCondition::DistanceAbove, 1.5f, AiAction::JumpIn, 0.3f),
                rule(AiCondition::DistanceAbove, 1.3f, AiAction::WalkToward, 1.0f, 6),
                rule(AiCondition::DistanceBelow, 1.35f, AiAction::String, 0.75f),
                rule(AiCondition::Always, 0.0f, AiAction::Strike),
            };
            list.push_back(rushdown);

            // Defensive: patient; guards, answers fireballs soundly and punishes.
            GamePlan defensive;
            defensive.name = "Defensive";
            defensive.tuning.blockChance = 0.95f;
            defensive.tuning.perfectBlockChance = 0.2f;
            defensive.tuning.punishChance = 0.9f;
            defensive.tuning.grabAnswerChance = 0.8f;
            defensive.tuning.antiAirChance = 0.6f;
            defensive.tuning.grabReactionTicks = 9;
            defensive.tuning.attackRate = 0.6f;
            defensive.tuning.fireballAnswerSkill = 0.8f;
            defensive.tuning.allowCombos = false;
            defensive.rules = {
                rule(AiCondition::OpponentExposed, 0.0f, AiAction::RunToward, 1.0f, 12, AiCondition::DistanceAbove, 1.4f),
                rule(AiCondition::DistanceBelow, 1.4f, AiAction::Guard, 0.6f, 10),
                rule(AiCondition::DistanceBelow, 1.4f, AiAction::Strike),
                rule(AiCondition::DistanceAbove, 3.0f, AiAction::WalkToward, 1.0f, 15),
                rule(AiCondition::DistanceAbove, 1.8f, AiAction::Wait, 0.6f, 20),
                rule(AiCondition::DistanceAbove, 1.4f, AiAction::WalkToward, 1.0f, 8),
            };
            list.push_back(defensive);

            // Grappler: runs in and throws (a first version, to exercise the throw and its punish).
            GamePlan grappler;
            grappler.name = "Grappler";
            grappler.tuning.blockChance = 0.5f;
            grappler.tuning.punishChance = 0.7f;
            grappler.tuning.grabAnswerChance = 0.5f;
            grappler.tuning.grabPunishChance = 0.8f;
            grappler.tuning.antiAirChance = 0.3f;
            grappler.tuning.grabReactionTicks = 14;
            grappler.tuning.attackRate = 1.2f;
            grappler.tuning.allowCombos = false;
            grappler.rules = {
                rule(AiCondition::DistanceAbove, 1.6f, AiAction::RunToward),
                rule(AiCondition::DistanceBelow, kGrabAttemptRange, AiAction::Grab, 0.8f),
                rule(AiCondition::Always, 0.0f, AiAction::Strike),
            };
            list.push_back(grappler);

            // Reactive: the built-in behaviour with no rules, as a reference opponent.
            GamePlan reactive;
            reactive.name = "Reactive";
            reactive.tuning = TuningForProfile(AiProfile::Reactive);
            list.push_back(reactive);
            return list;
        }();
        return plans;
    }

    GamePlan PlanFromPoints(int aggression, int zoning, int grappling)
    {
        const int total = std::max(1, aggression + zoning + grappling);
        const float sa = static_cast<float>(aggression) / static_cast<float>(total);
        const float sz = static_cast<float>(zoning) / static_cast<float>(total);
        const float sg = static_cast<float>(grappling) / static_cast<float>(total);

        GamePlan plan;
        plan.name = "A" + std::to_string(aggression) + " Z" + std::to_string(zoning) + (grappling > 0 ? " G" + std::to_string(grappling) : std::string());
        plan.points[0] = aggression;
        plan.points[1] = zoning;
        plan.points[2] = grappling;

        AiTuning& t = plan.tuning;
        // The guarding builds: a zoner defends well from range and with perfect blocks, a grappler has
        // to get close in one piece.
        t.blockChance = std::min(1.0f, 0.35f + 0.55f * sz + 0.55f * sg);
        t.fillerFireballWeight = 0.05f + 0.3f * sz;
        t.grabPunishChance = std::min(1.0f, 1.5f * sg);
        t.perfectBlockChance = std::min(1.0f, 0.65f * sz + 0.3f * sg);
        // How exact the perfect-block timing is (fewer ticks early = more attempts land in the 3-tick window)
        // and how long between attempts: a zoner is the sharpest, a rushdown build the least.
        t.perfectBlockSpread = static_cast<int>(std::lround(8.0f - 4.0f * sz - 2.0f * sg));
        t.perfectBlockCooldownTicks = static_cast<int>(std::lround(260.0f - 140.0f * sz - 60.0f * sg));
        t.punishChance = 0.5f + 0.4f * sz + 0.3f * sg;
        // Answering a grab: a zoner reacts fast (pokes), a grappler knows the throw (jumps out), a
        // rushdown build is mostly caught.
        t.antiAirChance = std::min(1.0f, 0.15f + 0.7f * sz + 0.2f * sg);
        t.grabAnswerChance = std::min(1.0f, 0.25f + 0.5f * sz + 0.3f * sg + 0.1f * sa);
        t.grabReactionTicks = static_cast<int>(std::lround(20.0f - 10.0f * sz - 6.0f * sg - 3.0f * sa));
        t.attackRate = 0.6f + 1.4f * sa;
        t.allowCombos = sa > 0.2f;
        t.fireballAnswerSkill = std::min(1.0f, 0.8f * sz + 0.6f * sg);
        t.fireballCooldownTicks = 110;
        t.jumpChance = 0.05f + 0.25f * sa;
        t.runChance = 0.2f + 0.6f * sa;
        // A build that is both aggressive and a zoner is a rushdown zoner: busier and sturdier than
        // either half alone, and it follows its projectiles in (see the FireballRush rule below).
        const float hybrid = std::clamp(2.0f * (std::min(sa, sz) - sg), 0.0f, 1.0f); // Points in a third axis dilute it.
        t.attackRate += 0.5f * hybrid;
        t.blockChance = std::min(1.0f, t.blockChance + 0.2f * hybrid);
        t.perfectBlockChance = std::min(1.0f, t.perfectBlockChance + 0.15f * hybrid);
        t.allowCombos = t.allowCombos || hybrid > 0.0f;

        const auto rule = [](AiCondition c, float v, AiAction a, float chance = 1.0f, int ticks = 12, AiCondition c2 = AiCondition::Always, float v2 = 0.0f)
        {
            AiRule r;
            r.condition = c;
            r.value = v;
            r.condition2 = c2;
            r.value2 = v2;
            r.action = a;
            r.chance = chance;
            r.ticks = ticks;
            return r;
        };
        // Every rule's chance is scaled by the share of the axis it belongs to, so an axis with
        // no points never fires and the generic fall-through behaviour takes over.
        const auto add = [&](float share, AiRule r)
        {
            if (share > 0.001f)
            {
                r.chance = std::clamp(r.chance * share, 0.0f, 1.0f);
                plan.rules.push_back(r);
            }
        };
        // Run in on an exposed opponent (a punish), for the guarding builds.
        add(sz * 1.6f, rule(AiCondition::OpponentExposed, 0.0f, AiAction::RunToward, 1.0f, 12, AiCondition::DistanceAbove, 1.4f));
        add(sg * 1.6f, rule(AiCondition::OpponentExposed, 0.0f, AiAction::RunToward, 1.0f, 12, AiCondition::DistanceAbove, 1.4f));
        // Zoning: fireballs on an approach and at range, and keep a gap.
        add(hybrid * 1.6f, rule(AiCondition::DistanceAbove, 2.4f, AiAction::FireballRush, 0.6f, 12, AiCondition::FireballReady));
        // Smoke first against a charge: a runner that is caught is stunned, and the zoner goes in.
        add(sz * 1.3f, rule(AiCondition::OpponentApproaching, 0.0f, AiAction::Smoke, 0.55f, 12, AiCondition::FireballReady));
        add(sz * 1.3f, rule(AiCondition::OpponentApproaching, 0.0f, AiAction::Fireball, 0.9f, 12, AiCondition::FireballReady));
        add(sz * 1.4f, rule(AiCondition::DistanceAbove, 2.8f, AiAction::Smoke, 0.35f, 12, AiCondition::FireballReady));
        add(sz * 1.0f, rule(AiCondition::DistanceAbove, 2.6f, AiAction::FireballMix, 0.4f, 12, AiCondition::FireballReady));
        add(sz * 1.2f, rule(AiCondition::DistanceAbove, 2.3f, AiAction::Fireball, 0.85f, 12, AiCondition::FireballReady));
        // Grappling: walk or run in behind the guard and throw once close.
        // A guard is what a throw beats: grab an opponent that is guarding, from anywhere in range.
        add(sg * 1.6f, rule(AiCondition::OpponentGuarding, 0.0f, AiAction::Grab, 1.0f, 12, AiCondition::DistanceBelow, kGrabAttemptRange));
        add(sg * 1.5f, rule(AiCondition::DistanceBelow, kGrabAttemptRange, AiAction::Grab, 0.7f));
        add(sg * 1.2f, rule(AiCondition::DistanceBelow, 1.4f, AiAction::Guard, 0.5f, 10));
        add(sg * 1.3f, rule(AiCondition::DistanceAbove, 2.2f, AiAction::RunToward, 0.8f, 12));
        add(sg, rule(AiCondition::DistanceAbove, kGrabAttemptRange, AiAction::WalkToward, 1.0f, 8));
        add(sg * 0.8f, rule(AiCondition::Always, 0.0f, AiAction::Strike));
        // A zoner that is rushed holds its guard up close (and perfect-blocks), then keeps its gap.
        add(sz * 1.5f, rule(AiCondition::DistanceBelow, 1.4f, AiAction::Guard, 0.6f, 10));
        add(sa * 1.4f, rule(AiCondition::DistanceBelow, 1.35f, AiAction::String, 0.75f));
        add(sz, rule(AiCondition::DistanceBelow, 1.3f, AiAction::Strike, 0.4f));
        add(sz * 1.2f, rule(AiCondition::DistanceBelow, 1.9f, AiAction::JumpAway, 0.25f));
        add(sz * 1.2f, rule(AiCondition::DistanceBelow, 2.2f, AiAction::RunAway, 0.7f, 14));
        // Aggression: close the distance.
        add(sa * 1.4f, rule(AiCondition::DistanceAbove, 2.4f, AiAction::RunToward));
        add(sa, rule(AiCondition::DistanceAbove, 1.5f, AiAction::JumpIn, 0.3f));
        add(sa * 1.2f, rule(AiCondition::DistanceAbove, 1.3f, AiAction::WalkToward, 1.0f, 6));
        add(sa * 1.2f, rule(AiCondition::Always, 0.0f, AiAction::Strike));
        return plan;
    }

    void ApplyAiIntent(const AiIntent& intent, uint32_t tick, const Engine::InputCommand& previous, Engine::InputCommand& out)
    {
        out.tick = tick;
        out.axis = intent.axis;
        const auto set = [&](FighterButton button, bool held)
        {
            const size_t slot = static_cast<size_t>(button);
            const bool wasHeld = previous.buttons[slot].held;
            out.buttons[slot].held = held;
            out.buttons[slot].pressedThisTick = held && !wasHeld;
            out.buttons[slot].releasedThisTick = !held && wasHeld;
        };
        set(FighterButton::Punch, intent.punch);
        set(FighterButton::Kick, intent.kick);
        set(FighterButton::Special, intent.special);
        set(FighterButton::Block, intent.block);
        set(FighterButton::Run, intent.run);
        set(FighterButton::Jump, intent.jump);
        set(FighterButton::Grab, intent.grab);
        set(FighterButton::Crouch, intent.crouch);
    }

    void FightDirector::Reset(uint32_t newSeed, int health0, int health1)
    {
        seed = newSeed;
        m_rng = newSeed * 2246822519u + 99u;
        elapsedSeconds = 0.0f;
        finale = false;
        m_quietSeconds = 0.0f;
        m_urgentSeconds = 0.0f;
        m_lastHealth[0] = health0;
        m_lastHealth[1] = health1;
        m_maxHealth = std::max(std::max(health0, health1), 1);
        m_allIn = false;
        m_attacker = (AiRand01(m_rng) < 0.5f) ? 0 : 1;
        BeginNeutral();
    }

    void FightDirector::BeginNeutral()
    {
        m_phase = Phase::Neutral;
        m_phaseSeconds = 0.0f;
        m_neutralSeconds = 0.5f + AiRand01(m_rng) * 0.7f;
        role[0] = role[1] = AiRole::Neutral;
        ApplyTunings();
    }

    void FightDirector::BeginOffense(int attacker)
    {
        m_phase = Phase::Offense;
        m_phaseSeconds = 0.0f;
        m_attacker = attacker;
        m_hitsThisOffense = 0;
        m_swapAfterHits = RandRange(m_rng, 3, 5);
        role[attacker] = AiRole::Attacker;
        role[1 - attacker] = AiRole::Defender;
        ApplyTunings();
    }

    int FightDirector::ChooseAttacker(int health0, int health1) const
    {
        constexpr int kLastStandPercent = 22;
        // Before the lethal phase nobody is finished off: a fighter that is nearly out of health
        // takes the offense instead (a last stand) and the other one has to defend.
        const bool lethalPhase = finale || elapsedSeconds > fightLengthSeconds * 0.45f;
        if (!lethalPhase)
        {
            const int percent0 = health0 * 100 / m_maxHealth;
            const int percent1 = health1 * 100 / m_maxHealth;
            if (percent0 <= kLastStandPercent && percent1 > kLastStandPercent)
            {
                return 0;
            }
            if (percent1 <= kLastStandPercent && percent0 > kLastStandPercent)
            {
                return 1;
            }
        }
        return m_attacker;
    }

    void FightDirector::ApplyTunings()
    {
        const float urgent = m_urgentSeconds > 0.0f ? 1.8f : 1.0f;
        for (int i = 0; i < 2; ++i)
        {
            AiTuning t;
            if (m_allIn)
            {
                // Both fighters are low: no more holding back - open attacks, little guarding,
                // combos allowed, no health floor.
                t.blockChance = 0.3f;
                t.punishChance = 0.9f;
                t.attackRate = 2.4f * urgent;
                t.fireballChance = 0.25f;
                t.jumpChance = 0.35f;
                t.runChance = 0.7f;
                t.allowCombos = true;
                t.lethal = true;
                tuning[i] = t;
                continue;
            }
            switch (role[i])
            {
            case AiRole::Attacker:
                t.blockChance = 0.75f;
                t.punishChance = 0.9f;
                t.attackRate = 2.2f * urgent;
                t.fireballChance = 0.2f;
                t.jumpChance = 0.4f;
                t.runChance = 0.7f;
                // No health floor once the fight is well under way - a pressing fighter that
                // stops attacking near a win is what makes a lead feel slow.
                t.lethal = finale || elapsedSeconds > fightLengthSeconds * 0.45f;
                break;
            case AiRole::Defender:
                // Guards imperfectly and sometimes just walks into the attack - these are the
                // intentional mistakes that let the exchange land. Barely guards in the finale.
                t.blockChance = finale ? 0.12f : 0.55f;
                t.mistakeChance = 0.25f;
                t.punishChance = 0.6f;
                t.attackRate = 1.4f * urgent;
                t.fireballChance = 0.22f;
                t.jumpChance = 0.25f;
                t.allowCombos = false;
                t.lethal = false;
                break;
            case AiRole::Neutral:
                t.blockChance = 0.7f;
                t.punishChance = 0.6f;
                t.attackRate = 1.6f * urgent;
                t.fireballChance = 0.14f;
                t.jumpChance = 0.3f;
                t.lethal = false;
                break;
            }
            tuning[i] = t;
        }
    }

    void FightDirector::Update(float deltaSeconds, int health0, int health1, bool activity)
    {
        // A new round (a fighter back at higher health) restarts the choreography.
        const int health[2] = { health0, health1 };
        if (health0 > m_lastHealth[0] || health1 > m_lastHealth[1])
        {
            Reset(seed, health0, health1);
            return;
        }

        elapsedSeconds += deltaSeconds;
        m_phaseSeconds += deltaSeconds;
        m_quietSeconds = activity ? 0.0f : m_quietSeconds + deltaSeconds;
        if (m_urgentSeconds > 0.0f)
        {
            m_urgentSeconds -= deltaSeconds;
            if (m_urgentSeconds <= 0.0f)
            {
                ApplyTunings();
            }
        }

        // A health drop is a hit landed by the other fighter.
        for (int i = 0; i < 2; ++i)
        {
            if (health[i] < m_lastHealth[i] && m_phase == Phase::Offense && i != m_attacker)
            {
                ++m_hitsThisOffense;
            }
            m_lastHealth[i] = health[i];
        }

        // Both at or below half health: everybody goes for the win (a one-sided exchange is
        // fine early on, a stand-off between two hurt fighters is not).
        if (!m_allIn && health0 * 2 <= m_maxHealth && health1 * 2 <= m_maxHealth)
        {
            m_allIn = true;
            role[0] = role[1] = AiRole::Attacker;
            m_phase = Phase::Offense;
            m_phaseSeconds = 0.0f;
            ApplyTunings();
            return;
        }
        if (m_allIn)
        {
            // No more role swaps or neutral phases; only the quiet watchdog below still applies.
            if (m_phase == Phase::Neutral)
            {
                m_phase = Phase::Offense;
            }
            return;
        }

        if (!finale && elapsedSeconds >= fightLengthSeconds)
        {
            finale = true;
            // The fighter ahead takes the offense for the finish.
            BeginOffense(health[0] >= health[1] ? 0 : 1);
            return;
        }

        // Nothing has happened for a moment (nobody attacking or hurt): cut the neutral phase
        // short, put somebody on the offense, and raise the tempo for a couple of seconds.
        constexpr float kQuietLimitSeconds = 1.1f;
        if (m_quietSeconds > kQuietLimitSeconds)
        {
            m_quietSeconds = 0.0f;
            m_urgentSeconds = 2.0f;
            if (m_phase == Phase::Neutral)
            {
                BeginOffense(ChooseAttacker(health0, health1));
            }
            else
            {
                ApplyTunings();
            }
            return;
        }

        if (m_phase == Phase::Neutral)
        {
            if (m_phaseSeconds >= m_neutralSeconds)
            {
                BeginOffense(ChooseAttacker(health0, health1));
            }
        }
        else if (!finale)
        {
            const int desired = ChooseAttacker(health0, health1);
            if (desired != m_attacker && m_phaseSeconds > 0.8f)
            {
                BeginOffense(desired); // Last stand / the leader takes over the initiative.
            }
            else if (m_hitsThisOffense >= m_swapAfterHits || m_phaseSeconds > 7.0f)
            {
                m_attacker = 1 - m_attacker;
                BeginNeutral();
            }
        }
    }
}

#endif // OMD_PROTOTYPE
