#pragma once

#if defined(OMD_PROTOTYPE)

#include "CombatTuning.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

namespace Game
{
    // TODO(OM): replace with a proper feedback system (per-move hit-flash/shake data, a camera
    // rig that owns shake and zoom, screen effects, controller rumble).

    // Presentation-only reaction to a hit: a brief tint flash on the fighter that was hit and a
    // decaying camera shake. Nothing here feeds back into the simulation.
    struct JuiceState
    {
        static constexpr float kFlashSeconds = 0.14f;

        // Per fighter (0 = first, 1 = second): remaining flash time and whether it was a block.
        float flashSeconds[2] = { 0.0f, 0.0f };
        bool flashBlocked[2] = { false, false };
        // 0 plain, 1 counter, 2 punish, 3 perfect block, 4 grab: picks the flash colour.
        int flashEmphasis[2] = { 0, 0 };
        // A fighter whose recovery is being dragged out (stagger): tinted with a pulse. Set each frame.
        bool staggered[2] = { false, false };
        float staggerClock = 0.0f;
        // Perfect-block beat: remaining real seconds. The envelope drives slow motion, a camera
        // punch-in and a music dip.
        float parrySeconds = 0.0f;

        float shakeAmplitude = 0.0f; // World units at the camera.
        float shakeClock = 0.0f;

        void OnHit(int defenderSide, int damage, bool blocked, bool knockout, int emphasis = 0)
        {
            flashSeconds[defenderSide] = kFlashSeconds * (knockout ? 1.8f : 1.0f);
            flashBlocked[defenderSide] = blocked;
            flashEmphasis[defenderSide] = emphasis;
            if (emphasis == 3)
            {
                flashSeconds[defenderSide] = kFlashSeconds * 2.8f; // The parry flash lingers.
            }
            float amplitude = blocked ? 0.015f : 0.035f + 0.0035f * static_cast<float>((std::min)(damage, 30));
            if (knockout)
            {
                amplitude = 0.22f;
            }
            shakeAmplitude = (std::max)(shakeAmplitude, amplitude);
        }

        void OnParry() { parrySeconds = Game::Tuning::kParryBeatSeconds; }

        // 1 for the first part of the beat, easing to 0 over the rest.
        float ParryEnvelope() const
        {
            if (parrySeconds <= 0.0f)
            {
                return 0.0f;
            }
            const float t = parrySeconds / Game::Tuning::kParryBeatSeconds; // 1 -> 0
            if (t > 0.45f)
            {
                return 1.0f;
            }
            const float u = t / 0.45f;
            return u * u * (3.0f - 2.0f * u);
        }
        float ParryTimeScale() const { return 1.0f - (1.0f - Game::Tuning::kParryMinTimeScale) * ParryEnvelope(); }

        // Once per render frame, with real elapsed seconds.
        void Update(float deltaSeconds)
        {
            parrySeconds = (std::max)(0.0f, parrySeconds - deltaSeconds);
            staggerClock += deltaSeconds;
            for (float& seconds : flashSeconds)
            {
                seconds = (std::max)(0.0f, seconds - deltaSeconds);
            }
            shakeClock += deltaSeconds;
            shakeAmplitude *= std::exp(-deltaSeconds * 11.0f);
            if (shakeAmplitude < 0.0005f)
            {
                shakeAmplitude = 0.0f;
            }
        }

        // The fighter's base tint moved toward a flash colour: white-hot for a hit, a cool
        // blue-white for a block.
        DirectX::XMFLOAT4 TintFor(int side, const DirectX::XMFLOAT4& base) const
        {
            if (flashSeconds[side] <= 0.0f)
            {
                if (staggered[side])
                {
                    // Dazed: a slow violet pulse.
                    const float pulse = 0.5f + 0.5f * std::sin(staggerClock * 14.0f);
                    const DirectX::XMFLOAT3 daze = { 1.9f, 0.55f, 1.7f };
                    const float k = 0.25f + 0.45f * pulse;
                    return { base.x + (daze.x - base.x) * k, base.y + (daze.y - base.y) * k, base.z + (daze.z - base.z) * k, base.w };
                }
                return base;
            }
            const float t = (std::min)(flashSeconds[side] / kFlashSeconds, 1.0f);
            DirectX::XMFLOAT3 flash = flashBlocked[side] ? DirectX::XMFLOAT3{ 1.0f, 1.5f, 2.2f } : DirectX::XMFLOAT3{ 2.6f, 2.4f, 2.2f };
            if (flashEmphasis[side] == 3)
            {
                flash = { 0.6f, 2.2f, 2.8f }; // Perfect block: bright cyan.
            }
            else if (flashEmphasis[side] == 2)
            {
                flash = { 3.0f, 0.7f, 0.6f }; // Punish: hot red.
            }
            else if (flashEmphasis[side] == 1)
            {
                flash = { 2.9f, 1.7f, 0.6f }; // Counter: orange.
            }
            else if (flashEmphasis[side] == 4)
            {
                flash = { 3.0f, 2.3f, 0.5f }; // Grab: gold.
            }
            return { base.x + (flash.x - base.x) * t, base.y + (flash.y - base.y) * t, base.z + (flash.z - base.z) * t, base.w };
        }

        // Camera displacement (X, Y) for this frame.
        DirectX::XMFLOAT2 ShakeOffset() const
        {
            if (shakeAmplitude <= 0.0f)
            {
                return { 0.0f, 0.0f };
            }
            return { shakeAmplitude * std::sin(shakeClock * 83.0f), shakeAmplitude * 0.7f * std::cos(shakeClock * 67.0f) };
        }
    };
}

#endif // OMD_PROTOTYPE
