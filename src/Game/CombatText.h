#pragma once

#if defined(OMD_PROTOTYPE)

#include <DirectXMath.h>
#include <cstdint>
#include <string>
#include <vector>

namespace Game
{
    // TODO(OM): replace with the screen-space UI renderer's text and a data-driven feedback
    // vocabulary (per-event colours, sizes, sounds); this draws through the ImGui background
    // draw list.

    struct CombatTextColor
    {
        uint8_t r = 255;
        uint8_t g = 255;
        uint8_t b = 255;
    };

    struct CombatTextItem
    {
        DirectX::XMFLOAT3 world = { 0.0f, 0.0f, 0.0f };
        std::string text;
        CombatTextColor color;
        float size = 1.0f; // Relative to the base size.
        float age = 0.0f;
        float lifetime = 0.9f;
    };

    // Short messages that rise from a world position and fade (damage numbers, "PUNISH",
    // "PERFECT"). Presentation only.
    struct CombatTextState
    {
        std::vector<CombatTextItem> items;
        uint32_t spawnCount = 0;
    };

    void SpawnCombatText(CombatTextState& state, const DirectX::XMFLOAT3& world, const std::string& text, CombatTextColor color, float size);
    void ClearCombatText(CombatTextState& state);

    // Ages the items by `deltaSeconds` (real time) and draws them over the scene.
    void DrawCombatText(CombatTextState& state, const DirectX::XMFLOAT4X4& viewProjection, float deltaSeconds);
}

#endif // OMD_PROTOTYPE
