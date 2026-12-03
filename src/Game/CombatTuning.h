#pragma once

#include <cstdint>

namespace Game::Tuning
{
    // Every number that shapes how hits, blocks and build points feel, in one place. Change a
    // value here to retune; nothing else in the code carries these as literals.

    // ---- Push-back -------------------------------------------------------------------------
    // Total distance queued into FighterState::pushbackRemaining when HitStun is entered, eased
    // out over the next several ticks (kPushbackDecayPerTick).
    constexpr float kHitPushbackDistance = 0.35f;            // Defender, unblocked hit.
    constexpr float kBlockPushbackDistance = 0.45f;          // Defender, blocked hit (a little more: spacing after a guard).
    constexpr float kProjectileHitPushbackDistance = 2.0f;   // Defender, unblocked projectile: knocked well clear.
    constexpr float kProjectileBlockPushbackDistance = 0.9f; // Defender, guarded projectile.
    constexpr float kAttackerRecoilDistance = 0.1f;          // Attacker, whatever the outcome.
    // String pushback: each further hit of a string pushes a little more (so a long string drifts the
    // defender away), and a string's ender (a *_heavy move) pushes much more - the defender ends up
    // out of reach and the attacker has to run or jump in again. Kept modest for the early links so
    // the whole string still connects. Against a wall the push goes to the attacker instead.
    constexpr float kPushbackPerLink = 0.25f;
    constexpr float kEnderPushbackScale = 3.0f;
    // Fraction of the remaining push-back applied each tick (an ease-out, about 90% done in 6 ticks).
    constexpr float kPushbackDecayPerTick = 0.35f;

    // ---- Blocking --------------------------------------------------------------------------
    constexpr float kBlockChipFraction = 0.15f;      // Share of a blocked hit's damage the defender still takes.
    // A guard raised no more than this many ticks before the impact is a perfect block: no chip,
    // a shorter block stun for the defender, and the attacker is left dragging and open.
    constexpr uint32_t kPerfectBlockWindowTicks = 3;
    constexpr float kPerfectBlockStunScale = 0.5f;   // Share of the normal block stun the defender keeps.
    // The attacker of a perfectly blocked strike recovers at half speed for this many ticks (so it
    // loses about half as many ticks to the slowdown).
    constexpr uint32_t kPerfectBlockStaggerTicks = 44;
    // The punish window: the attacker of a perfectly blocked strike is stunned for this many ticks - no
    // input at all, no guard - so every hit of the defender's answer lands as a punish and a full string connects.
    constexpr uint32_t kPerfectBlockPunishWindowTicks = 50;

    // ---- Damage scales by situation ---------------------------------------------------------
    // A hit that catches the defender mid-attack, running in or airborne (counter), or in the
    // recovery of its own attack or a staggered attacker (punish).
    constexpr float kCounterDamageScale = 1.25f;
    constexpr float kPunishDamageScale = 1.5f;

    // ---- Build points (aggression / zoning / grappling) ---------------------------------------
    // Power per point; behaviour comes from the shares instead (see PlanFromPoints).
    constexpr float kDamagePerAggressionPoint = 0.05f;   // Ordinary move damage, per point.
    constexpr float kFireballDamagePerZoningPoint = 0.1f; // Fireball damage, per point.
    constexpr float kHealthPerGuardPoint = 0.04f;        // Maximum health, per point in zoning or grappling (the guarding builds).
    // Fireball speed by input: a tap throws the normal (fast) one; holding Special past this many ticks
    // into the cast makes it a slow one - the cast then plays in slow motion (one tick in
    // kSlowCastSkipEvery is lost, until the release) and the ball travels at a fraction of the speed.
    // The smoke: an unblockable, damage-free projectile (Crouch + Special). It can be jumped over; anyone it
    // reaches is stunned (see smoke_projectile in moves.combat) and stumbles toward the thrower.
    constexpr float kSmokeSpeed = 5.0f;
    constexpr float kSmokedStumbleSpeed = 1.0f;
    constexpr uint32_t kFireballHoldTicks = 10;
    constexpr uint32_t kSlowCastSkipEvery = 3;
    constexpr float kSlowFireballSpeedFactor = 0.5f;
    // A rushdown zoner (points in both aggression and zoning): damage and health grow by this much per point
    // of the smaller of the two (less the points in grappling), on top of the per-axis bonuses.
    constexpr float kHybridPowerPerPoint = 0.07f;
    constexpr float kThrowDamagePerGrapplePoint = 0.12f; // Throw (slam) damage, per point; the grappler's other traits follow the shares.

    // ---- Grab, slam and knockdown --------------------------------------------------------
    // A throw that has run past its strike window without catching anyone ends after this many more
    // ticks (a slow, punishable recovery) instead of playing out the whole slam. The margin keeps a
    // catch registered on the last active tick from being mistaken for a whiff.
    constexpr uint32_t kGrabWhiffRecoveryFrames = 36;
    constexpr uint32_t kGrabWhiffCutMargin = 3;
    constexpr uint32_t kGrabConnectHitStop = 8;   // Both fighters freeze when a grab connects.
    constexpr uint32_t kSlamHitStop = 10;         // ...and again when the held fighter hits the floor.
    // The gap between throws: a fighter who has just got up cannot be thrown for this many ticks. It can
    // jump, poke or counter in that time, and a grab timed for the wake-up whiffs (and can be punished).
    constexpr uint32_t kGrabWakeUpImmunityTicks = 45;
    constexpr uint32_t kSlamKoHoldFrames = 34;    // A knockout from a slam stays lying flat: the knockdown clip is held at this tick (later in the clip the body starts to rise).
    constexpr uint32_t kKnockdownFrames = 56;     // Ticks lying down after a slam (the knockdown_slam clip is fitted to it).
    constexpr uint32_t kGetUpFrames = 44;         // Ticks of getting up (the stand_up clip is fitted to it).
    constexpr float kGrabDepthOffset = 0.01f;      // The held fighter is kept this far behind the grabber (away from the camera): no z-fighting where their bodies overlap.
    constexpr float kSlamLandingShift = 0.6f;      // The slammed fighter lands this far further in front of the grabber (during the slam freeze).
    constexpr float kBodyPivotHeight = 0.9f;       // Height of the body centre above the feet: what a roll turns around.

    // ---- Perfect-block presentation (does not touch the simulation) -------------------------
    constexpr float kParryBeatSeconds = 0.6f;     // Real time of the slow-motion beat, easing out at the end.
    constexpr float kParryMinTimeScale = 0.3f;    // Simulation speed at the peak of the beat.
    constexpr float kParryZoom = 0.10f;           // Field-of-view reduction at the peak (a punch-in).
    constexpr float kParryMusicDuck = 0.7f;       // Share of the music volume removed at the peak.

    // ---- Matches ---------------------------------------------------------------------------
    constexpr uint32_t kMatchRoundMaxTicks = 75u * 60u;  // A round without a knockout ends here, decided by health.
}
