// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct PresentCountD3D12 {
    uint64_t presentId;
    uint32_t presentCount;
};

struct SwapChainD3D12 final : public DisplayDescHelper, DebugNameBase {
    inline SwapChainD3D12(DeviceD3D12& device)
        : m_Device(device)
        , m_Textures(device.GetStdAllocator()) {
    }

    inline DeviceD3D12& GetDevice() const {
        return m_Device;
    }

    ~SwapChainD3D12();

    Result Create(const SwapChainDesc& swapChainDesc);
    Result Create(const SwapChainD3D12Desc& swapChainDesc);

    inline IDXGISwapChain* GetNativeObject() const {
        return m_SwapChain;
    }

    //================================================================================================================
    // DebugNameBase
    //================================================================================================================

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        NRI_SET_D3D_DEBUG_OBJECT_NAME(m_SwapChain, name);
    }

    //================================================================================================================
    // NRI
    //================================================================================================================

    inline Result GetDisplayDesc(DisplayDesc& displayDesc) {
        return DisplayDescHelper::GetDisplayDesc(m_Hwnd, displayDesc);
    }

    Texture* const* GetTextures(uint32_t& textureNum) const;
    Result AcquireNextTexture(uint32_t& textureIndex);
    Result WaitForPresent(uint64_t presentId);
    Result Present(uint64_t presentId);
    Result GetPresentTimings(PresentTiming* presentTimings, uint32_t& presentTimingNum);

    Result SetLatencySleepMode(const LatencySleepMode& latencySleepMode);
    Result SetLatencyMarker(uint64_t presentId, LatencyMarker latencyMarker);
    Result LatencySleep(uint64_t presentId);
    Result GetLatencyReport(LatencyReport& latencyReport);

private:
    Result CreateTextures(uint32_t textureNum);

    DeviceD3D12& m_Device;
    ComPtr<IDXGISwapChainBest> m_SwapChain;
    Vector<TextureD3D12*> m_Textures;
    HANDLE m_FrameLatencyWaitableObject = nullptr;
    std::array<PresentCountD3D12, 64> m_PresentCounts = {}; // "presentId" to "GetLastPresentCount", for "PRESENT_TIMING"
    uint32_t m_PresentCountNum = 0;
    uint64_t m_ReportedPresentId = 0;
    uint64_t m_SyncQPCTime = 0; // the last vblank sample
    uint32_t m_SyncRefreshCount = 0;
    uint64_t m_RefreshDuration = 0; // QPC ticks, measured between vblank samples
    Lock m_Lock;                    // "Present" and "GetPresentTimings" may be called from different threads
    Lock m_PresentLock;             // "Present" and its present count, taken together with "PRESENT_TIMING"
    void* m_Hwnd = nullptr;
    uint8_t m_Version = 0;
    SwapChainBits m_Flags = SwapChainBits::NONE;
};

} // namespace nri
