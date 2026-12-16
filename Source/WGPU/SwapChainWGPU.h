// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct SwapChainWGPU final : public DisplayDescHelper, public DebugNameBase {
    inline DeviceWGPU& GetDevice() const {
        return m_Device;
    }

    inline WGPUSurface GetNativeObject() const {
        return m_Surface;
    }

    inline SwapChainWGPU(DeviceWGPU& device)
        : m_Textures(device.GetStdAllocator())
        , m_Device(device) {
    }

    ~SwapChainWGPU();

    Result Create(const SwapChainDesc& swapChainDesc);

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        MaybeUnused(name);
    }

    // NRI

    Result GetDisplayRefreshInfo(DisplayRefreshInfo& info) const;
    Result GetDisplayDesc(DisplayDesc& displayDesc);
    Result AcquireNextTexture(uint32_t& textureIndex);
    Result WaitForPresent();
    Result Present();
    Texture* const* GetTextures(uint32_t& textureNum) const;

private:
    Window m_Window = {};
    Vector<TextureWGPU*> m_Textures;
    DeviceWGPU& m_Device;
    WGPUSurface m_Surface = nullptr;
    uint32_t m_TextureIndex = 0;
    uint32_t m_CurrentTextureIndex = uint32_t(-1);
    Dim_t m_Width = 0;
    Dim_t m_Height = 0;
    Format m_Format = Format::UNKNOWN;
};

} // namespace nri
