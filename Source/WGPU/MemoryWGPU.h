// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct MemoryWGPU final : public DebugNameBase {
    inline MemoryLocation GetMemoryLocation() const {
        return (MemoryLocation)m_Desc.type;
    }

    inline DeviceWGPU& GetDevice() const {
        return m_Device;
    }

    inline MemoryWGPU(DeviceWGPU& device)
        : m_Device(device) {
    }

    Result Create(const AllocateMemoryDesc& allocateMemoryDesc);

private:
    AllocateMemoryDesc m_Desc = {};
    DeviceWGPU& m_Device;
};

} // namespace nri
