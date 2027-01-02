// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct SwapChainVK final : public DisplayDescHelper, DebugNameBase {
    inline DeviceVK& GetDevice() const {
        return m_Device;
    }

    inline VkSwapchainKHR GetNativeObject() const {
        return m_Handle;
    }

    inline Result GetDisplayDesc(DisplayDesc& displayDesc) {
        return DisplayDescHelper::GetDisplayDesc(m_Window.windows.hwnd, displayDesc);
    }

    inline SwapChainVK(DeviceVK& device)
        : m_Textures(device.GetStdAllocator())
        , m_Device(device) {
    }

    ~SwapChainVK();

    Result Create(const SwapChainDesc& swapChainDesc);
    Result Create(const SwapChainVKDesc& swapChainVKDesc);

    // DebugNameBase

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

    // NRI

    Result AcquireNextTexture(FenceVK& acquireSemaphore, uint32_t& textureIndex);
    Result WaitForPresent(uint64_t presentId);
    Result Present(FenceVK& releaseSemaphore, uint64_t presentId);
    Result GetPresentTimings(PresentTiming* presentTimings, uint32_t& presentTimingNum);
    Result GetDisplayRefreshInfo(DisplayRefreshInfo& displayRefreshInfo);
    Result SetLatencySleepMode(const LatencySleepMode& latencySleepMode);
    Result SetLatencyMarker(uint64_t presentId, LatencyMarker latencyMarker);
    Result LatencySleep(uint64_t presentId);
    Result GetLatencyReport(LatencyReport& latencyReport);
    Texture* const* GetTextures(uint32_t& textureNum) const;

private:
    void UpdateAntiLag(VkAntiLagStageAMD stage, uint64_t presentId);
    Result CreateTextures(VkFormat format, VkImageUsageFlags usage, Dim_t width, Dim_t height, Dim_t layerNum);
    Result UpdatePresentTimingDomain(uint64_t preferredDomainId = 0);

private:
    Window m_Window = {};
    Vector<TextureVK*> m_Textures;
    DeviceVK& m_Device;
    FenceVK* m_LatencyFence = nullptr;
    VkSwapchainKHR m_Handle = VK_NULL_HANDLE;
    VkSurfaceKHR m_Surface = VK_NULL_HANDLE;
    QueueVK* m_Queue = nullptr;
    uint64_t m_PresentTimingDomainId = 0;
    uint64_t m_PresentTimingDomainsCounter = 0;
    std::atomic<LatencySleepMode> m_LatencySleepMode = LatencySleepMode{}; // "VK_AMD_anti_lag"
    uint32_t m_PresentTimingPendingNum = 0; // includes incomplete reports
    uint32_t m_TextureIndex = 0;
    SwapChainBits m_Flags = SwapChainBits::NONE;
    bool m_OwnsNativeObjects = true;
    bool m_IsPresentIdEnabled = false;
};

} // namespace nri
