// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct CommandAllocatorWGPU final : public DebugNameBase {
    inline DeviceWGPU& GetDevice() const {
        return m_Device;
    }

    inline CommandAllocatorWGPU(DeviceWGPU& device)
        : m_Device(device) {
    }

    Result Create(const Queue& queue);

    // NRI

    void Reset();
    Result CreateCommandBuffer(CommandBuffer*& commandBuffer);

private:
    DeviceWGPU& m_Device;
};

} // namespace nri
