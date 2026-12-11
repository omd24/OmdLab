#include "ImGuiHelperVulkan.h"

#include "Foundation/Log.h"
#include "NotImplementedVulkan.h"

#include <algorithm>
#include <backends/imgui_impl_win32.h>
#include <imgui.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace
{
    // Any non-invalid id: nothing samples it.
    const ImTextureID kNullTextureId = static_cast<ImTextureID>(1);

    void AcknowledgeTextureRequests(ImVector<ImTextureData*>* textures)
    {
        if (textures == nullptr)
        {
            return;
        }
        for (ImTextureData* tex : *textures)
        {
            switch (tex->Status)
            {
                case ImTextureStatus_WantCreate:
                    tex->SetTexID(kNullTextureId);
                    tex->SetStatus(ImTextureStatus_OK);
                    break;
                case ImTextureStatus_WantUpdates:
                    tex->SetStatus(ImTextureStatus_OK);
                    break;
                case ImTextureStatus_WantDestroy:
                    tex->SetTexID(ImTextureID_Invalid);
                    tex->SetStatus(ImTextureStatus_Destroyed);
                    break;
                default:
                    break;
            }
        }
    }
}

namespace Renderer
{
    void ImGuiHelperVulkan::Init(const Foundation::NativeWindow& window)
    {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        ImGui::StyleColorsDark();

        ImGui_ImplWin32_Init(window.hwnd);
        Foundation::SetWindowMessageHook(ImGui_ImplWin32_WndProcHandler);

        io.BackendRendererName = "omdlab_vulkan_null";
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;

        Foundation::Log::Write(Foundation::Log::Severity::Info, "Renderer", "ImGui initialized (Vulkan: no renderer backend yet, UI not drawn)");
    }

    void ImGuiHelperVulkan::Shutdown()
    {
        for (ImTextureData* tex : ImGui::GetPlatformIO().Textures)
        {
            if (tex->RefCount == 1)
            {
                tex->SetTexID(ImTextureID_Invalid);
                tex->SetStatus(ImTextureStatus_Destroyed);
            }
        }
        ImGuiIO& io = ImGui::GetIO();
        io.BackendRendererName = nullptr;
        io.BackendFlags &= ~(ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset);

        Foundation::SetWindowMessageHook(nullptr);
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
    }

    void ImGuiHelperVulkan::NewFrame()
    {
        ImGui_ImplWin32_NewFrame();
        ImGui::GetStyle().FontScaleMain = std::clamp(ImGui::GetIO().DisplaySize.y / 1080.0f, 1.0f, 4.0f);
        ImGui::NewFrame();
    }

    void ImGuiHelperVulkan::Render()
    {
        ImGui::Render();
        AcknowledgeTextureRequests(ImGui::GetDrawData()->Textures);
        OMD_VK_NOT_IMPLEMENTED("ImGui rendering");
    }
}
