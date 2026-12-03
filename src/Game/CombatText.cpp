#if defined(OMD_PROTOTYPE)

#include "CombatText.h"

#include <algorithm>
#include <cfloat>
#include <imgui.h>

namespace Game
{
    namespace
    {
        constexpr size_t kMaxItems = 24;
        constexpr float kBaseSizePixels = 28.0f; // At 720 px of screen height.
        constexpr float kRisePixels = 70.0f;     // Total rise over the lifetime, at 720 px.
        constexpr float kPopSeconds = 0.12f;
    }

    void SpawnCombatText(CombatTextState& state, const DirectX::XMFLOAT3& world, const std::string& text, CombatTextColor color, float size)
    {
        if (state.items.size() >= kMaxItems)
        {
            state.items.erase(state.items.begin());
        }
        CombatTextItem item;
        // Successive messages at one spot are nudged apart so they do not sit on each other.
        const float nudge = (state.spawnCount++ % 2 == 0) ? -0.12f : 0.12f;
        item.world = { world.x + nudge, world.y, world.z };
        item.text = text;
        item.color = color;
        item.size = size;
        state.items.push_back(std::move(item));
    }

    void ClearCombatText(CombatTextState& state)
    {
        state.items.clear();
    }

    void DrawCombatText(CombatTextState& state, const DirectX::XMFLOAT4X4& viewProjection, float deltaSeconds)
    {
        ImDrawList* list = ImGui::GetBackgroundDrawList();
        const ImVec2 screen = ImGui::GetIO().DisplaySize;
        if (screen.x <= 0.0f || screen.y <= 0.0f)
        {
            state.items.clear();
            return;
        }
        const float scale = screen.y / 720.0f;
        // The stored matrix is transposed for the shaders' column-vector layout; undo that so
        // DirectXMath's row-vector transform applies.
        const DirectX::XMMATRIX matrix = DirectX::XMMatrixTranspose(DirectX::XMLoadFloat4x4(&viewProjection));
        ImFont* font = ImGui::GetFont();

        for (CombatTextItem& item : state.items)
        {
            item.age += deltaSeconds;
        }
        state.items.erase(
            std::remove_if(state.items.begin(), state.items.end(), [](const CombatTextItem& item) { return item.age >= item.lifetime; }),
            state.items.end());

        for (const CombatTextItem& item : state.items)
        {
            const DirectX::XMVECTOR clip = DirectX::XMVector4Transform(DirectX::XMVectorSet(item.world.x, item.world.y, item.world.z, 1.0f), matrix);
            const float w = DirectX::XMVectorGetW(clip);
            if (w <= 0.0001f)
            {
                continue;
            }
            const float ndcX = DirectX::XMVectorGetX(clip) / w;
            const float ndcY = DirectX::XMVectorGetY(clip) / w;
            const float t = item.age / item.lifetime;
            const float easeOut = 1.0f - (1.0f - t) * (1.0f - t);
            const float pop = 1.0f + 0.5f * std::max(0.0f, 1.0f - item.age / kPopSeconds);
            const float fade = 1.0f - std::clamp((t - 0.6f) / 0.4f, 0.0f, 1.0f);

            const float pixelSize = kBaseSizePixels * scale * item.size * pop;
            const ImVec2 extent = font->CalcTextSizeA(pixelSize, FLT_MAX, 0.0f, item.text.c_str());
            const ImVec2 position(
                (ndcX * 0.5f + 0.5f) * screen.x - extent.x * 0.5f, (1.0f - (ndcY * 0.5f + 0.5f)) * screen.y - kRisePixels * scale * easeOut - extent.y);
            const int alpha = static_cast<int>(255.0f * fade);
            list->AddText(font, pixelSize, ImVec2(position.x + 2.0f * scale, position.y + 2.0f * scale), IM_COL32(0, 0, 0, alpha), item.text.c_str());
            list->AddText(font, pixelSize, position, IM_COL32(item.color.r, item.color.g, item.color.b, alpha), item.text.c_str());
        }
    }
}

#endif // OMD_PROTOTYPE
