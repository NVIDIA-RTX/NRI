// © 2021 NVIDIA Corporation

SwapChainVal::~SwapChainVal() {
    for (size_t i = 0; i < m_Textures.size(); i++)
        Destroy(m_Textures[i]);
}

Result SwapChainVal::Create() {
    uint32_t textureNum = 0;
    Texture* const* textures = GetSwapChainInterfaceImpl().GetSwapChainTextures(*GetImpl(), textureNum);
    m_Textures.reserve(textureNum);

    for (uint32_t i = 0; i < textureNum; i++) {
        TextureVal* textureVal = Allocate<TextureVal>(m_Device.GetAllocationCallbacks(), m_Device, textures[i], true);
        if (!textureVal)
            return Result::OUT_OF_MEMORY;

        m_Textures.push_back(textureVal);
    }

    return Result::SUCCESS;
}

NRI_INLINE Result SwapChainVal::AcquireNextTexture(Fence& acquireSemaphore, uint32_t& textureIndex) {
    const FenceVal& acquireSemaphoreVal = (FenceVal&)acquireSemaphore;
    NRI_RETURN_ON_FAILURE(&m_Device, acquireSemaphoreVal.IsSwapChainSemaphore(), Result::INVALID_ARGUMENT, "'acquireSemaphore' must be created with 'SWAPCHAIN_SEMAPHORE' initial value");

    Fence* textureAcquiredSemaphoreImpl = NRI_GET_IMPL(Fence, &acquireSemaphore);

    return GetSwapChainInterfaceImpl().AcquireNextTexture(*GetImpl(), *textureAcquiredSemaphoreImpl, textureIndex);
}

NRI_INLINE Result SwapChainVal::WaitForPresent(uint64_t presentId) {
    NRI_RETURN_ON_FAILURE(&m_Device, presentId != 0, Result::INVALID_ARGUMENT, "'presentId' is 0");
    NRI_RETURN_ON_FAILURE(&m_Device, m_SwapChainDesc.flags & SwapChainBits::WAITABLE, Result::FAILURE, "Swap chain has not been created with 'WAITABLE' flag");

    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.features.waitableSwapChain, Result::FAILURE, "'features.waitableSwapChain' is false");

    return GetSwapChainInterfaceImpl().WaitForPresent(*GetImpl(), presentId);
}

NRI_INLINE Result SwapChainVal::Present(Fence& releaseSemaphore, uint64_t presentId) {
    const FenceVal& releaseSemaphoreVal = (FenceVal&)releaseSemaphore;
    NRI_RETURN_ON_FAILURE(&m_Device, releaseSemaphoreVal.IsSwapChainSemaphore(), Result::INVALID_ARGUMENT, "'releaseSemaphore' must be created with 'SWAPCHAIN_SEMAPHORE' initial value");

    Fence* renderingFinishedSemaphoreImpl = NRI_GET_IMPL(Fence, &releaseSemaphore);

    return GetSwapChainInterfaceImpl().QueuePresent(*GetImpl(), *renderingFinishedSemaphoreImpl, presentId);
}

NRI_INLINE Result SwapChainVal::GetPresentTimings(PresentTiming* presentTimings, uint32_t& presentTimingNum) {
    NRI_RETURN_ON_FAILURE(&m_Device, presentTimings || presentTimingNum == 0, Result::INVALID_ARGUMENT, "'presentTimings' is NULL");
    NRI_RETURN_ON_FAILURE(&m_Device, m_SwapChainDesc.flags & SwapChainBits::PRESENT_TIMING, Result::FAILURE, "Swap chain has not been created with 'PRESENT_TIMING' flag");

    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.features.presentTiming, Result::FAILURE, "'features.presentTiming' is false");

    return GetSwapChainInterfaceImpl().GetPresentTimings(*GetImpl(), presentTimings, presentTimingNum);
}

NRI_INLINE Result SwapChainVal::GetDisplayDesc(DisplayDesc& displayDesc) const {
    return GetSwapChainInterfaceImpl().GetDisplayDesc(*GetImpl(), displayDesc);
}

NRI_INLINE Result SwapChainVal::GetDisplayRefreshInfo(DisplayRefreshInfo& displayRefreshInfo) const {
    return GetSwapChainInterfaceImpl().GetDisplayRefreshInfo(*GetImpl(), displayRefreshInfo);
}

NRI_INLINE Result SwapChainVal::SetLatencySleepMode(const LatencySleepMode& latencySleepMode) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_SwapChainDesc.flags & SwapChainBits::ALLOW_LOW_LATENCY, Result::FAILURE, "Swap chain has not been created with 'ALLOW_LOW_LATENCY' flag");

    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.features.lowLatency, Result::FAILURE, "'features.lowLatency' is false");

    return GetLowLatencyInterfaceImpl().SetLatencySleepMode(*GetImpl(), latencySleepMode);
}

NRI_INLINE Result SwapChainVal::SetLatencyMarker(uint64_t presentId, LatencyMarker latencyMarker) {
    NRI_RETURN_ON_FAILURE(&m_Device, presentId != 0, Result::INVALID_ARGUMENT, "'presentId' is 0");
    NRI_RETURN_ON_FAILURE(&m_Device, m_SwapChainDesc.flags & SwapChainBits::ALLOW_LOW_LATENCY, Result::FAILURE, "Swap chain has not been created with 'ALLOW_LOW_LATENCY' flag");

    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.features.lowLatency, Result::FAILURE, "'features.lowLatency' is false");

    return GetLowLatencyInterfaceImpl().SetLatencyMarker(*GetImpl(), presentId, latencyMarker);
}

NRI_INLINE Result SwapChainVal::LatencySleep(uint64_t presentId) {
    NRI_RETURN_ON_FAILURE(&m_Device, presentId != 0, Result::INVALID_ARGUMENT, "'presentId' is 0");
    NRI_RETURN_ON_FAILURE(&m_Device, m_SwapChainDesc.flags & SwapChainBits::ALLOW_LOW_LATENCY, Result::FAILURE, "Swap chain has not been created with 'ALLOW_LOW_LATENCY' flag");

    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.features.lowLatency, Result::FAILURE, "'features.lowLatency' is false");

    return GetLowLatencyInterfaceImpl().LatencySleep(*GetImpl(), presentId);
}

NRI_INLINE Result SwapChainVal::GetLatencyReport(LatencyReport& latencyReport) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_SwapChainDesc.flags & SwapChainBits::ALLOW_LOW_LATENCY, Result::FAILURE, "Swap chain has not been created with 'ALLOW_LOW_LATENCY' flag");

    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.features.latencyReport, Result::UNSUPPORTED, "'features.latencyReport' is false");

    return GetLowLatencyInterfaceImpl().GetLatencyReport(*GetImpl(), latencyReport);
}

NRI_INLINE Texture* const* SwapChainVal::GetTextures(uint32_t& textureNum) {
    textureNum = (uint32_t)m_Textures.size();

    return (Texture* const*)m_Textures.data();
}
