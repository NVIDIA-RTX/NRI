// © 2026 NVIDIA Corporation

#pragma once

#include <atomic>

namespace nri {

struct FenceMetal final : public DebugNameBase {
    inline DeviceMetal& GetDevice() const {
        return m_Device;
    }

    inline MTL::SharedEvent* GetNativeObject() const {
        return m_Event;
    }

    inline bool IsSwapChainSemaphore() const {
        return m_IsSwapChainSemaphore;
    }

    inline uint64_t GetScheduledValue() const {
        return m_NextValue.load(std::memory_order_acquire);
    }

    inline FenceMetal(DeviceMetal& device) : m_Device(device) {
    }

    ~FenceMetal();

    Result Create(uint64_t initialValue);
    Result Create(const FenceMetalDesc& desc);
    uint64_t NextSignalValue();

    // DebugNameBase

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

    // NRI

    Result Wait(uint64_t value);
    uint64_t GetValue() const;

private:
    DeviceMetal& m_Device;
    MTL::SharedEvent* m_Event = nullptr;
    std::atomic<uint64_t> m_NextValue{0};
    bool m_IsSwapChainSemaphore = false;
};

} // namespace nri
