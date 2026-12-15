// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

enum class MemoryResidencyPriority {
    DEFAULT,
    MINIMUM,
    LOW,
    NORMAL,
    HIGH,
    MAXIMUM
};

struct MemoryD3D11 final : public DebugNameBase {
    inline MemoryD3D11(DeviceD3D11& device)
        : m_Device(device) {
    }

    ~MemoryD3D11();

    inline DeviceD3D11& GetDevice() const {
        return m_Device;
    }

    inline MemoryLocation GetLocation() const {
        return m_Location;
    }

    inline float GetPriority() const {
        return m_Priority;
    }

    inline uint64_t GetSparseOffset() const {
        return m_SparseOffset;
    }

    Result Create(const AllocateMemoryDesc& allocateMemoryDesc);

private:
    DeviceD3D11& m_Device;
    MemoryLocation m_Location = MemoryLocation::DEVICE;
    float m_Priority = 0.0f;
    uint64_t m_SparseOffset = 0;
    uint64_t m_SparseSize = 0;
};

} // namespace nri
