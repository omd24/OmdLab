#include "TextureVulkan.h"

#include "NotImplementedVulkan.h"

namespace
{
    int g_textureCount = 0;
}

namespace Renderer
{
    TextureHandle TextureVulkan::Create(const void*, unsigned int, unsigned int)
    {
        OMD_VK_NOT_IMPLEMENTED("Texture::Create");
        TextureHandle handle;
        handle.index = g_textureCount++;
        return handle;
    }

    void TextureVulkan::Shutdown()
    {
        g_textureCount = 0;
    }
}
