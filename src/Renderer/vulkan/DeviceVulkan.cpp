#include "DeviceVulkan.h"

#include "Foundation/Debug.h"
#include "Foundation/Log.h"

#ifdef OMD_WINDOWS
    #define WIN32_LEAN_AND_MEAN
    #include <Windows.h>
    #include <vulkan/vulkan_win32.h>
#endif

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

namespace
{
    using Foundation::Log::Severity;

    // Same clear colour as DeviceDX12::ClearAndBindRenderTarget.
    constexpr float kClearColor[4] = { 0.05f, 0.32f, 0.5f, 1.0f };

    Foundation::NativeWindow g_window;

    VkInstance g_instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT g_debugMessenger = VK_NULL_HANDLE;
    bool g_validationEnabled = false;
    int g_validationErrors = 0;
    int g_validationWarnings = 0;

    VkSurfaceKHR g_surface = VK_NULL_HANDLE;
    VkPhysicalDevice g_physicalDevice = VK_NULL_HANDLE;
    VkDevice g_device = VK_NULL_HANDLE;
    uint32_t g_queueFamily = 0;
    VkQueue g_queue = VK_NULL_HANDLE;

    VkSwapchainKHR g_swapchain = VK_NULL_HANDLE;
    VkFormat g_colorFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D g_extent = {};
    std::vector<VkImage> g_swapchainImages;
    std::vector<VkImageView> g_swapchainViews;
    // One per swap chain image: a present may still be reading the semaphore signalled for an
    // image while the next frame (a different image) is being submitted.
    std::vector<VkSemaphore> g_renderFinished;
    bool g_vsync = true;
    bool g_swapchainDirty = false;

    VkFormat g_depthFormat = VK_FORMAT_UNDEFINED;
    VkImage g_depthImage = VK_NULL_HANDLE;
    VkDeviceMemory g_depthMemory = VK_NULL_HANDLE;
    VkImageView g_depthView = VK_NULL_HANDLE;

    VkCommandPool g_commandPool = VK_NULL_HANDLE;
    VkCommandBuffer g_commandBuffer = VK_NULL_HANDLE;
    VkSemaphore g_imageAcquired = VK_NULL_HANDLE;
    VkFence g_frameFence = VK_NULL_HANDLE;
    VkDescriptorPool g_frameDescriptorPool = VK_NULL_HANDLE;

    // Per-frame state.
    bool g_frameActive = false;     // an image was acquired and the command buffer is recording
    bool g_renderingActive = false; // inside vkCmdBeginRendering
    bool g_imageInRenderLayout = false;
    uint32_t g_imageIndex = 0;

    bool g_captureWarned = false;

    void Check(VkResult result, const char* what)
    {
        Renderer::CheckVk(result, what);
    }

    VKAPI_ATTR VkBool32 VKAPI_CALL DebugCallback(
        VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* data, void*)
    {
        const bool isError = (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0;
        if (isError)
        {
            ++g_validationErrors;
        }
        else
        {
            ++g_validationWarnings;
        }
        Foundation::Log::Write(isError ? Severity::Error : Severity::Warning, "Vulkan", "%s", data->pMessage ? data->pMessage : "(no message)");
        return VK_FALSE;
    }

    // Debug builds validate by default; OMD_VK_VALIDATION=1/0 overrides in either direction.
    bool WantValidation()
    {
#if defined(OMD_DEBUG)
        bool want = true;
#else
        bool want = false;
#endif
#ifdef _MSC_VER
        char* value = nullptr;
        size_t length = 0;
        if (_dupenv_s(&value, &length, "OMD_VK_VALIDATION") == 0 && value != nullptr)
        {
            want = value[0] == '1';
            free(value);
        }
#else
        if (const char* value = std::getenv("OMD_VK_VALIDATION"))
        {
            want = value[0] == '1';
        }
#endif
        return want;
    }

    bool HasLayer(const char* name)
    {
        uint32_t count = 0;
        vkEnumerateInstanceLayerProperties(&count, nullptr);
        std::vector<VkLayerProperties> layers(count);
        vkEnumerateInstanceLayerProperties(&count, layers.data());
        for (const VkLayerProperties& layer : layers)
        {
            if (std::strcmp(layer.layerName, name) == 0)
            {
                return true;
            }
        }
        return false;
    }

    void CreateInstance()
    {
        uint32_t loaderVersion = VK_API_VERSION_1_0;
        vkEnumerateInstanceVersion(&loaderVersion);
        Foundation::Log::Write(
            Severity::Info, "Renderer", "Vulkan loader: %u.%u.%u", VK_API_VERSION_MAJOR(loaderVersion), VK_API_VERSION_MINOR(loaderVersion),
            VK_API_VERSION_PATCH(loaderVersion));
        OMD_ASSERT(loaderVersion >= VK_API_VERSION_1_3, "Vulkan 1.3 loader required");

        constexpr const char* kValidationLayer = "VK_LAYER_KHRONOS_validation";
        g_validationEnabled = WantValidation();
        if (g_validationEnabled && !HasLayer(kValidationLayer))
        {
            Foundation::Log::Write(Severity::Warning, "Renderer", "Validation requested but %s is not installed - running without it", kValidationLayer);
            g_validationEnabled = false;
        }

        std::vector<const char*> extensions = { VK_KHR_SURFACE_EXTENSION_NAME };
#ifdef OMD_WINDOWS
        extensions.push_back(VK_KHR_WIN32_SURFACE_EXTENSION_NAME);
#endif
        if (g_validationEnabled)
        {
            extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }

        VkApplicationInfo appInfo = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
        appInfo.pApplicationName = "OmdLab";
        appInfo.pEngineName = "OmdLab";
        appInfo.apiVersion = VK_API_VERSION_1_3;

        VkDebugUtilsMessengerCreateInfoEXT messengerInfo = { VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT };
        messengerInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        messengerInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                    VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        messengerInfo.pfnUserCallback = DebugCallback;

        VkInstanceCreateInfo createInfo = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
        createInfo.pApplicationInfo = &appInfo;
        createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        createInfo.ppEnabledExtensionNames = extensions.data();
        if (g_validationEnabled)
        {
            createInfo.enabledLayerCount = 1;
            createInfo.ppEnabledLayerNames = &kValidationLayer;
            // Also covers vkCreateInstance/vkDestroyInstance themselves.
            createInfo.pNext = &messengerInfo;
        }
        Check(vkCreateInstance(&createInfo, nullptr, &g_instance), "vkCreateInstance");

        if (g_validationEnabled)
        {
            auto createMessenger =
                reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(g_instance, "vkCreateDebugUtilsMessengerEXT"));
            Check(createMessenger(g_instance, &messengerInfo, nullptr, &g_debugMessenger), "vkCreateDebugUtilsMessengerEXT");
        }
        Foundation::Log::Write(Severity::Info, "Renderer", "Vulkan validation: %s", g_validationEnabled ? "ON" : "off");
    }

    void CreateSurface()
    {
#ifdef OMD_WINDOWS
        VkWin32SurfaceCreateInfoKHR createInfo = { VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR };
        createInfo.hinstance = GetModuleHandleA(nullptr);
        createInfo.hwnd = g_window.hwnd;
        Check(vkCreateWin32SurfaceKHR(g_instance, &createInfo, nullptr, &g_surface), "vkCreateWin32SurfaceKHR");
#else
    #error "No Vulkan surface implementation for this platform"
#endif
    }

    const char* DeviceTypeName(VkPhysicalDeviceType type)
    {
        switch (type)
        {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return "discrete";
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return "integrated";
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return "virtual";
            case VK_PHYSICAL_DEVICE_TYPE_CPU: return "cpu";
            default: return "other";
        }
    }

    // NVIDIA packs its driver version differently from the VK_MAKE_VERSION layout.
    void FormatDriverVersion(const VkPhysicalDeviceProperties& props, char* out, size_t outSize)
    {
        const uint32_t v = props.driverVersion;
        if (props.vendorID == 0x10DE)
        {
            snprintf(out, outSize, "%u.%u", (v >> 22) & 0x3ff, (v >> 14) & 0xff);
        }
        else
        {
            snprintf(out, outSize, "%u.%u.%u", VK_API_VERSION_MAJOR(v), VK_API_VERSION_MINOR(v), VK_API_VERSION_PATCH(v));
        }
    }

    // Returns the graphics+present queue family, or -1 if the device can't be used.
    int UsableQueueFamily(VkPhysicalDevice device)
    {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(device, &props);
        if (props.apiVersion < VK_API_VERSION_1_3)
        {
            return -1;
        }

        uint32_t extensionCount = 0;
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr);
        std::vector<VkExtensionProperties> extensions(extensionCount);
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, extensions.data());
        const bool hasSwapchain = std::any_of(extensions.begin(), extensions.end(), [](const VkExtensionProperties& e) {
            return std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0;
        });
        if (!hasSwapchain)
        {
            return -1;
        }

        VkPhysicalDeviceVulkan13Features features13 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
        VkPhysicalDeviceFeatures2 features2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
        features2.pNext = &features13;
        vkGetPhysicalDeviceFeatures2(device, &features2);
        if (!features13.dynamicRendering || !features13.synchronization2)
        {
            return -1;
        }

        uint32_t familyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &familyCount, nullptr);
        std::vector<VkQueueFamilyProperties> families(familyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &familyCount, families.data());
        for (uint32_t i = 0; i < familyCount; ++i)
        {
            VkBool32 present = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(device, i, g_surface, &present);
            if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    // Prefers a discrete GPU (this laptop also exposes an integrated AMD GPU), then integrated.
    void PickPhysicalDevice()
    {
        uint32_t count = 0;
        vkEnumeratePhysicalDevices(g_instance, &count, nullptr);
        std::vector<VkPhysicalDevice> devices(count);
        vkEnumeratePhysicalDevices(g_instance, &count, devices.data());

        int bestScore = -1;
        for (VkPhysicalDevice device : devices)
        {
            VkPhysicalDeviceProperties props;
            vkGetPhysicalDeviceProperties(device, &props);
            const int family = UsableQueueFamily(device);
            char driver[32];
            FormatDriverVersion(props, driver, sizeof(driver));
            Foundation::Log::Write(
                Severity::Info, "Renderer", "Vulkan device: %s (%s, API %u.%u.%u, driver %s)%s", props.deviceName, DeviceTypeName(props.deviceType),
                VK_API_VERSION_MAJOR(props.apiVersion), VK_API_VERSION_MINOR(props.apiVersion), VK_API_VERSION_PATCH(props.apiVersion), driver,
                family < 0 ? " - not usable" : "");
            if (family < 0)
            {
                continue;
            }
            const int score = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? 1000
                              : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 100
                                                                                           : 10;
            if (score > bestScore)
            {
                bestScore = score;
                g_physicalDevice = device;
                g_queueFamily = static_cast<uint32_t>(family);
            }
        }
        OMD_ASSERT(g_physicalDevice != VK_NULL_HANDLE, "No Vulkan 1.3 device with dynamic rendering and presentation support");

        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(g_physicalDevice, &props);
        Foundation::Log::Write(Severity::Info, "Renderer", "Selected Vulkan device: %s (queue family %u)", props.deviceName, g_queueFamily);
    }

    void CreateDevice()
    {
        const float priority = 1.0f;
        VkDeviceQueueCreateInfo queueInfo = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
        queueInfo.queueFamilyIndex = g_queueFamily;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &priority;

        VkPhysicalDeviceVulkan13Features features13 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
        features13.dynamicRendering = VK_TRUE;
        features13.synchronization2 = VK_TRUE;

        const char* extensions[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };

        VkDeviceCreateInfo createInfo = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
        createInfo.pNext = &features13;
        createInfo.queueCreateInfoCount = 1;
        createInfo.pQueueCreateInfos = &queueInfo;
        createInfo.enabledExtensionCount = 1;
        createInfo.ppEnabledExtensionNames = extensions;
        Check(vkCreateDevice(g_physicalDevice, &createInfo, nullptr, &g_device), "vkCreateDevice");
        vkGetDeviceQueue(g_device, g_queueFamily, 0, &g_queue);
    }

    // DX12 uses D32_FLOAT_S8X24_UINT; neither D32S8 nor D24S8 is guaranteed on every device
    // (mobile especially), so take the first one that works as a depth/stencil attachment.
    VkFormat PickDepthFormat()
    {
        const VkFormat candidates[] = { VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT };
        for (VkFormat format : candidates)
        {
            VkFormatProperties props;
            vkGetPhysicalDeviceFormatProperties(g_physicalDevice, format, &props);
            if (props.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
            {
                return format;
            }
        }
        OMD_ASSERT(false, "No supported depth/stencil format");
        return VK_FORMAT_UNDEFINED;
    }

    VkImageView CreateView(VkImage image, VkFormat format, VkImageAspectFlags aspect)
    {
        VkImageViewCreateInfo viewInfo = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        viewInfo.image = image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = format;
        viewInfo.subresourceRange = { aspect, 0, 1, 0, 1 };
        VkImageView view = VK_NULL_HANDLE;
        Check(vkCreateImageView(g_device, &viewInfo, nullptr, &view), "vkCreateImageView");
        return view;
    }

    void DestroyDepth()
    {
        if (g_depthView)
        {
            vkDestroyImageView(g_device, g_depthView, nullptr);
            vkDestroyImage(g_device, g_depthImage, nullptr);
            vkFreeMemory(g_device, g_depthMemory, nullptr);
            g_depthView = VK_NULL_HANDLE;
            g_depthImage = VK_NULL_HANDLE;
            g_depthMemory = VK_NULL_HANDLE;
        }
    }

    void CreateDepth()
    {
        VkImageCreateInfo imageInfo = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.format = g_depthFormat;
        imageInfo.extent = { g_extent.width, g_extent.height, 1 };
        imageInfo.mipLevels = 1;
        imageInfo.arrayLayers = 1;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        Check(vkCreateImage(g_device, &imageInfo, nullptr, &g_depthImage), "vkCreateImage (depth)");

        VkMemoryRequirements requirements;
        vkGetImageMemoryRequirements(g_device, g_depthImage, &requirements);
        VkMemoryAllocateInfo allocInfo = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        allocInfo.allocationSize = requirements.size;
        allocInfo.memoryTypeIndex = Renderer::DeviceVulkan::FindMemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        Check(vkAllocateMemory(g_device, &allocInfo, nullptr, &g_depthMemory), "vkAllocateMemory (depth)");
        Check(vkBindImageMemory(g_device, g_depthImage, g_depthMemory, 0), "vkBindImageMemory (depth)");

        g_depthView = CreateView(g_depthImage, g_depthFormat, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
    }

    void DestroySwapchainResources()
    {
        for (VkImageView view : g_swapchainViews)
        {
            vkDestroyImageView(g_device, view, nullptr);
        }
        for (VkSemaphore semaphore : g_renderFinished)
        {
            vkDestroySemaphore(g_device, semaphore, nullptr);
        }
        g_swapchainViews.clear();
        g_renderFinished.clear();
        g_swapchainImages.clear();
        DestroyDepth();
    }

    // Current drawable size of the window in pixels; 0x0 while minimized.
    VkExtent2D QueryWindowExtent()
    {
#ifdef OMD_WINDOWS
        RECT rect = {};
        GetClientRect(g_window.hwnd, &rect);
        return { static_cast<uint32_t>(rect.right - rect.left), static_cast<uint32_t>(rect.bottom - rect.top) };
#endif
    }

    VkPresentModeKHR PickPresentMode()
    {
        if (g_vsync)
        {
            return VK_PRESENT_MODE_FIFO_KHR; // always supported
        }
        uint32_t count = 0;
        vkGetPhysicalDeviceSurfacePresentModesKHR(g_physicalDevice, g_surface, &count, nullptr);
        std::vector<VkPresentModeKHR> modes(count);
        vkGetPhysicalDeviceSurfacePresentModesKHR(g_physicalDevice, g_surface, &count, modes.data());
        for (VkPresentModeKHR wanted : { VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR })
        {
            if (std::find(modes.begin(), modes.end(), wanted) != modes.end())
            {
                return wanted;
            }
        }
        return VK_PRESENT_MODE_FIFO_KHR;
    }

    // (Re)creates the swap chain and everything sized to it. Returns false if the window has
    // no drawable area right now (minimized) - the caller skips the frame.
    bool CreateSwapchain()
    {
        VkSurfaceCapabilitiesKHR caps;
        Check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g_physicalDevice, g_surface, &caps), "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");

        VkExtent2D extent = caps.currentExtent;
        if (extent.width == UINT32_MAX)
        {
            extent = QueryWindowExtent();
            extent.width = std::clamp(extent.width, caps.minImageExtent.width, caps.maxImageExtent.width);
            extent.height = std::clamp(extent.height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }
        if (extent.width == 0 || extent.height == 0)
        {
            return false;
        }

        if (g_colorFormat == VK_FORMAT_UNDEFINED)
        {
            // UNORM like DX12's R8G8B8A8_UNORM: shaders output display values, no sRGB encode.
            uint32_t count = 0;
            vkGetPhysicalDeviceSurfaceFormatsKHR(g_physicalDevice, g_surface, &count, nullptr);
            std::vector<VkSurfaceFormatKHR> formats(count);
            vkGetPhysicalDeviceSurfaceFormatsKHR(g_physicalDevice, g_surface, &count, formats.data());
            for (VkFormat wanted : { VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8A8_UNORM })
            {
                for (const VkSurfaceFormatKHR& f : formats)
                {
                    if (g_colorFormat == VK_FORMAT_UNDEFINED && f.format == wanted && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
                    {
                        g_colorFormat = wanted;
                    }
                }
            }
            OMD_ASSERT(g_colorFormat != VK_FORMAT_UNDEFINED, "No R8G8B8A8/B8G8R8A8 UNORM surface format");
        }

        uint32_t imageCount = (std::max)(caps.minImageCount + 1, 2u);
        if (caps.maxImageCount != 0)
        {
            imageCount = (std::min)(imageCount, caps.maxImageCount);
        }

        VkCompositeAlphaFlagBitsKHR compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        if (!(caps.supportedCompositeAlpha & compositeAlpha))
        {
            compositeAlpha = static_cast<VkCompositeAlphaFlagBitsKHR>(caps.supportedCompositeAlpha & (~caps.supportedCompositeAlpha + 1));
        }

        const VkPresentModeKHR presentMode = PickPresentMode();
        VkSwapchainKHR oldSwapchain = g_swapchain;

        VkSwapchainCreateInfoKHR createInfo = { VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
        createInfo.surface = g_surface;
        createInfo.minImageCount = imageCount;
        createInfo.imageFormat = g_colorFormat;
        createInfo.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        createInfo.imageExtent = extent;
        createInfo.imageArrayLayers = 1;
        createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        createInfo.preTransform = caps.currentTransform;
        createInfo.compositeAlpha = compositeAlpha;
        createInfo.presentMode = presentMode;
        createInfo.clipped = VK_TRUE;
        createInfo.oldSwapchain = oldSwapchain;

        Renderer::DeviceVulkan::WaitIdle();
        Check(vkCreateSwapchainKHR(g_device, &createInfo, nullptr, &g_swapchain), "vkCreateSwapchainKHR");
        DestroySwapchainResources();
        if (oldSwapchain != VK_NULL_HANDLE)
        {
            vkDestroySwapchainKHR(g_device, oldSwapchain, nullptr);
        }

        g_extent = extent;
        uint32_t actualCount = 0;
        vkGetSwapchainImagesKHR(g_device, g_swapchain, &actualCount, nullptr);
        g_swapchainImages.resize(actualCount);
        vkGetSwapchainImagesKHR(g_device, g_swapchain, &actualCount, g_swapchainImages.data());

        VkSemaphoreCreateInfo semaphoreInfo = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        for (VkImage image : g_swapchainImages)
        {
            g_swapchainViews.push_back(CreateView(image, g_colorFormat, VK_IMAGE_ASPECT_COLOR_BIT));
            VkSemaphore semaphore = VK_NULL_HANDLE;
            Check(vkCreateSemaphore(g_device, &semaphoreInfo, nullptr, &semaphore), "vkCreateSemaphore (render finished)");
            g_renderFinished.push_back(semaphore);
        }
        CreateDepth();
        g_swapchainDirty = false;

        const char* modeName = presentMode == VK_PRESENT_MODE_FIFO_KHR ? "FIFO" : presentMode == VK_PRESENT_MODE_MAILBOX_KHR ? "MAILBOX" : "IMMEDIATE";
        Foundation::Log::Write(
            Severity::Info, "Renderer", "Swap chain %ux%u, %u images, %s, present %s", extent.width, extent.height, actualCount,
            g_colorFormat == VK_FORMAT_R8G8B8A8_UNORM ? "RGBA8" : "BGRA8", modeName);
        return true;
    }

    void ImageBarrier(
        VkImage image, VkImageAspectFlags aspect, VkImageLayout oldLayout, VkImageLayout newLayout, VkPipelineStageFlags2 srcStage,
        VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess)
    {
        VkImageMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
        barrier.srcStageMask = srcStage;
        barrier.srcAccessMask = srcAccess;
        barrier.dstStageMask = dstStage;
        barrier.dstAccessMask = dstAccess;
        barrier.oldLayout = oldLayout;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange = { aspect, 0, 1, 0, 1 };

        VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
        dependency.imageMemoryBarrierCount = 1;
        dependency.pImageMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(g_commandBuffer, &dependency);
    }
}

namespace Renderer
{
    void CheckVk(VkResult result, const char* what)
    {
        OMD_ASSERT(result == VK_SUCCESS, "%s failed with VkResult %d", what, static_cast<int>(result));
    }

    void DeviceVulkan::Init(const Foundation::NativeWindow& window, unsigned int width, unsigned int height)
    {
        g_window = window;

        CreateInstance();
        CreateSurface();
        PickPhysicalDevice();
        CreateDevice();
        g_depthFormat = PickDepthFormat();

        VkCommandPoolCreateInfo poolInfo = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
        poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        poolInfo.queueFamilyIndex = g_queueFamily;
        Check(vkCreateCommandPool(g_device, &poolInfo, nullptr, &g_commandPool), "vkCreateCommandPool");

        VkCommandBufferAllocateInfo allocInfo = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
        allocInfo.commandPool = g_commandPool;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;
        Check(vkAllocateCommandBuffers(g_device, &allocInfo, &g_commandBuffer), "vkAllocateCommandBuffers");

        VkSemaphoreCreateInfo semaphoreInfo = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        Check(vkCreateSemaphore(g_device, &semaphoreInfo, nullptr, &g_imageAcquired), "vkCreateSemaphore (image acquired)");
        VkFenceCreateInfo fenceInfo = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
        Check(vkCreateFence(g_device, &fenceInfo, nullptr, &g_frameFence), "vkCreateFence");

        // Sized well above one frame of the current scene; reset every BeginFrame().
        const VkDescriptorPoolSize poolSizes[] = {
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 8192 },
            { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 2048 },
            { VK_DESCRIPTOR_TYPE_SAMPLER, 2048 },
            { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 16 },
        };
        VkDescriptorPoolCreateInfo descriptorPoolInfo = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        descriptorPoolInfo.maxSets = 2048;
        descriptorPoolInfo.poolSizeCount = static_cast<uint32_t>(std::size(poolSizes));
        descriptorPoolInfo.pPoolSizes = poolSizes;
        Check(vkCreateDescriptorPool(g_device, &descriptorPoolInfo, nullptr, &g_frameDescriptorPool), "vkCreateDescriptorPool");

        CreateSwapchain();

        Foundation::Log::Write(
            Severity::Info, "Renderer", "Vulkan device initialized (requested %ux%u, depth %s)", width, height,
            g_depthFormat == VK_FORMAT_D32_SFLOAT_S8_UINT ? "D32S8" : "D24S8");
    }

    void DeviceVulkan::Shutdown()
    {
        WaitIdle();
        DestroySwapchainResources();
        vkDestroySwapchainKHR(g_device, g_swapchain, nullptr);
        vkDestroyDescriptorPool(g_device, g_frameDescriptorPool, nullptr);
        vkDestroyFence(g_device, g_frameFence, nullptr);
        vkDestroySemaphore(g_device, g_imageAcquired, nullptr);
        vkDestroyCommandPool(g_device, g_commandPool, nullptr);
        vkDestroyDevice(g_device, nullptr);
        vkDestroySurfaceKHR(g_instance, g_surface, nullptr);
        if (g_debugMessenger)
        {
            auto destroyMessenger =
                reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(g_instance, "vkDestroyDebugUtilsMessengerEXT"));
            destroyMessenger(g_instance, g_debugMessenger, nullptr);
        }
        vkDestroyInstance(g_instance, nullptr);

        if (g_validationEnabled)
        {
            Foundation::Log::Write(
                g_validationErrors > 0 ? Severity::Error : Severity::Info, "Renderer", "Vulkan validation summary: %d errors, %d warnings",
                g_validationErrors, g_validationWarnings);
        }
    }

    void DeviceVulkan::BeginFrame()
    {
        g_frameActive = false;
        g_renderingActive = false;
        g_imageInRenderLayout = false;

        const VkExtent2D windowExtent = QueryWindowExtent();
        if (windowExtent.width == 0 || windowExtent.height == 0)
        {
            return; // minimized: no frame
        }
        if (g_swapchainDirty || windowExtent.width != g_extent.width || windowExtent.height != g_extent.height)
        {
            if (!CreateSwapchain())
            {
                return;
            }
        }

        VkResult result = vkAcquireNextImageKHR(g_device, g_swapchain, UINT64_MAX, g_imageAcquired, VK_NULL_HANDLE, &g_imageIndex);
        if (result == VK_ERROR_OUT_OF_DATE_KHR)
        {
            if (!CreateSwapchain())
            {
                return;
            }
            result = vkAcquireNextImageKHR(g_device, g_swapchain, UINT64_MAX, g_imageAcquired, VK_NULL_HANDLE, &g_imageIndex);
        }
        if (result == VK_SUBOPTIMAL_KHR)
        {
            g_swapchainDirty = true; // still presentable; recreate next frame
        }
        else if (result != VK_SUCCESS)
        {
            Foundation::Log::Write(Severity::Warning, "Renderer", "vkAcquireNextImageKHR returned %d - skipping frame", static_cast<int>(result));
            return;
        }

        Check(vkResetDescriptorPool(g_device, g_frameDescriptorPool, 0), "vkResetDescriptorPool");
        Check(vkResetCommandPool(g_device, g_commandPool, 0), "vkResetCommandPool");
        VkCommandBufferBeginInfo beginInfo = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        Check(vkBeginCommandBuffer(g_commandBuffer, &beginInfo), "vkBeginCommandBuffer");
        g_frameActive = true;
    }

    void DeviceVulkan::CompositeComputeTarget()
    {
        // BackgroundPass is not implemented on Vulkan yet, so there is nothing to composite.
        ClearAndBindRenderTarget();
    }

    void DeviceVulkan::ClearAndBindRenderTarget()
    {
        if (!g_frameActive || g_renderingActive)
        {
            return;
        }

        const VkImage image = g_swapchainImages[g_imageIndex];
        ImageBarrier(
            image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        ImageBarrier(
            g_depthImage, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        g_imageInRenderLayout = true;

        VkRenderingAttachmentInfo colorAttachment = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        colorAttachment.imageView = g_swapchainViews[g_imageIndex];
        colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        std::memcpy(colorAttachment.clearValue.color.float32, kClearColor, sizeof(kClearColor));

        VkRenderingAttachmentInfo depthAttachment = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        depthAttachment.imageView = g_depthView;
        depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depthAttachment.clearValue.depthStencil = { 1.0f, 0 };

        VkRenderingInfo renderingInfo = { VK_STRUCTURE_TYPE_RENDERING_INFO };
        renderingInfo.renderArea = { { 0, 0 }, g_extent };
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachments = &colorAttachment;
        renderingInfo.pDepthAttachment = &depthAttachment;
        renderingInfo.pStencilAttachment = &depthAttachment;
        vkCmdBeginRendering(g_commandBuffer, &renderingInfo);
        g_renderingActive = true;

        // Negative-height viewport: keeps D3D's y-up clip space, so the HLSL shaders and
        // DirectXMath projection matrices work unchanged (core since Vulkan 1.1).
        const VkViewport viewport = { 0.0f, static_cast<float>(g_extent.height), static_cast<float>(g_extent.width),
                                      -static_cast<float>(g_extent.height), 0.0f, 1.0f };
        const VkRect2D scissor = { { 0, 0 }, g_extent };
        vkCmdSetViewport(g_commandBuffer, 0, 1, &viewport);
        vkCmdSetScissor(g_commandBuffer, 0, 1, &scissor);
    }

    void DeviceVulkan::SetVSync(bool enabled)
    {
        if (g_vsync != enabled)
        {
            g_vsync = enabled;
            g_swapchainDirty = true;
        }
    }

    void DeviceVulkan::EndFrame()
    {
        if (!g_frameActive)
        {
            return;
        }

        if (g_renderingActive)
        {
            vkCmdEndRendering(g_commandBuffer);
            g_renderingActive = false;
        }

        const VkImage image = g_swapchainImages[g_imageIndex];
        ImageBarrier(
            image, VK_IMAGE_ASPECT_COLOR_BIT, g_imageInRenderLayout ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE);
        Check(vkEndCommandBuffer(g_commandBuffer), "vkEndCommandBuffer");

        VkSemaphoreSubmitInfo waitInfo = { VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO };
        waitInfo.semaphore = g_imageAcquired;
        waitInfo.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSemaphoreSubmitInfo signalInfo = { VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO };
        signalInfo.semaphore = g_renderFinished[g_imageIndex];
        signalInfo.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        VkCommandBufferSubmitInfo commandInfo = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO };
        commandInfo.commandBuffer = g_commandBuffer;

        VkSubmitInfo2 submitInfo = { VK_STRUCTURE_TYPE_SUBMIT_INFO_2 };
        submitInfo.waitSemaphoreInfoCount = 1;
        submitInfo.pWaitSemaphoreInfos = &waitInfo;
        submitInfo.commandBufferInfoCount = 1;
        submitInfo.pCommandBufferInfos = &commandInfo;
        submitInfo.signalSemaphoreInfoCount = 1;
        submitInfo.pSignalSemaphoreInfos = &signalInfo;
        Check(vkQueueSubmit2(g_queue, 1, &submitInfo, g_frameFence), "vkQueueSubmit2");

        VkPresentInfoKHR presentInfo = { VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = &g_renderFinished[g_imageIndex];
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = &g_swapchain;
        presentInfo.pImageIndices = &g_imageIndex;
        const VkResult presentResult = vkQueuePresentKHR(g_queue, &presentInfo);
        if (presentResult == VK_ERROR_OUT_OF_DATE_KHR || presentResult == VK_SUBOPTIMAL_KHR)
        {
            g_swapchainDirty = true;
        }
        else
        {
            Check(presentResult, "vkQueuePresentKHR");
        }

        // Fully synchronous, like DeviceDX12::EndFrame's WaitForGpu().
        Check(vkWaitForFences(g_device, 1, &g_frameFence, VK_TRUE, UINT64_MAX), "vkWaitForFences");
        Check(vkResetFences(g_device, 1, &g_frameFence), "vkResetFences");
        g_frameActive = false;
    }

    unsigned int DeviceVulkan::GetWidth()
    {
        return g_extent.width;
    }

    unsigned int DeviceVulkan::GetHeight()
    {
        return g_extent.height;
    }

    void DeviceVulkan::RequestCapture()
    {
        if (!g_captureWarned)
        {
            g_captureWarned = true;
            Foundation::Log::Write(Severity::Warning, "Renderer", "Frame capture is not implemented on Vulkan yet");
        }
    }

    bool DeviceVulkan::TakeCapture(std::vector<unsigned char>&, unsigned&, unsigned&)
    {
        return false;
    }

    VkDevice DeviceVulkan::GetDevice()
    {
        return g_device;
    }

    VkPhysicalDevice DeviceVulkan::GetPhysicalDevice()
    {
        return g_physicalDevice;
    }

    VkCommandBuffer DeviceVulkan::GetCommandBuffer()
    {
        return g_renderingActive ? g_commandBuffer : VK_NULL_HANDLE;
    }

    VkFormat DeviceVulkan::GetColorFormat()
    {
        return g_colorFormat;
    }

    VkFormat DeviceVulkan::GetDepthFormat()
    {
        return g_depthFormat;
    }

    void DeviceVulkan::WaitIdle()
    {
        if (g_device)
        {
            vkDeviceWaitIdle(g_device);
        }
    }

    uint32_t DeviceVulkan::FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags properties)
    {
        VkPhysicalDeviceMemoryProperties memoryProps;
        vkGetPhysicalDeviceMemoryProperties(g_physicalDevice, &memoryProps);
        for (uint32_t i = 0; i < memoryProps.memoryTypeCount; ++i)
        {
            if ((typeBits & (1u << i)) && (memoryProps.memoryTypes[i].propertyFlags & properties) == properties)
            {
                return i;
            }
        }
        OMD_ASSERT(false, "No Vulkan memory type with properties 0x%x", static_cast<unsigned>(properties));
        return 0;
    }

    VkDescriptorSet DeviceVulkan::AllocateFrameDescriptorSet(VkDescriptorSetLayout layout)
    {
        VkDescriptorSetAllocateInfo allocInfo = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        allocInfo.descriptorPool = g_frameDescriptorPool;
        allocInfo.descriptorSetCount = 1;
        allocInfo.pSetLayouts = &layout;
        VkDescriptorSet set = VK_NULL_HANDLE;
        Check(vkAllocateDescriptorSets(g_device, &allocInfo, &set), "vkAllocateDescriptorSets (frame pool)");
        return set;
    }
}
