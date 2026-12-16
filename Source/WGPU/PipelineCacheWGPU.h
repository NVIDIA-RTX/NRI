// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct PipelineCacheWGPU final : public DebugNameBase {
    inline DeviceWGPU& GetDevice() const {
        return m_Device;
    }

    inline PipelineCacheWGPU(DeviceWGPU& device)
        : m_Data(device.GetStdAllocator())
        , m_Device(device) {
    }

    Result Create(const PipelineCacheDesc& pipelineCacheDesc);

    // NRI

    Result GetData(void* dst, uint64_t& size) const;

private:
    Vector<uint8_t> m_Data;
    DeviceWGPU& m_Device;
};

} // namespace nri
