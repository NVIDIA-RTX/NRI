// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct FenceVal final : public ObjectVal {
    inline Fence* GetImpl() const {
        return (Fence*)m_Impl;
    }

    inline bool IsSwapChainSemaphore() const {
        return m_IsSwapChainSemaphore;
    }

    inline bool IsShared() const {
        return m_IsShared;
    }

    inline FenceVal(DeviceVal& device, Fence* fence, bool isSwapChainSemaphore = false, bool isShared = false)
        : ObjectVal(device, fence)
        , m_IsSwapChainSemaphore(isSwapChainSemaphore)
        , m_IsShared(isShared) {
    }

    // NRI

    void Wait(uint64_t value);
    uint64_t GetFenceValue() const;

private:
    bool m_IsSwapChainSemaphore = false;
    bool m_IsShared = false;
};

} // namespace nri
