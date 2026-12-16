// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct FenceSubmissionWGPU {
    uint64_t value = 0;
    WGPUSubmissionIndex index = 0;
};

struct FenceWGPU final : public DebugNameBase {
    inline DeviceWGPU& GetDevice() const {
        return m_Device;
    }

    inline FenceWGPU(DeviceWGPU& device)
        : m_Submissions(device.GetStdAllocator())
        , m_Device(device) {
    }

    void Signal(uint64_t value, WGPUSubmissionIndex submissionIndex);
    Result Create(uint64_t initialValue);

    // NRI

    void Wait(uint64_t value);
    uint64_t GetValue();

private:
    std::mutex m_Mutex;
    std::condition_variable m_ConditionVariable;
    Vector<FenceSubmissionWGPU> m_Submissions;
    DeviceWGPU& m_Device;
    uint64_t m_SubmittedValue = 0;
    uint64_t m_CompletedValue = 0;
    bool m_IsSwapChainSemaphore = false;
};

} // namespace nri
