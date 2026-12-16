// © 2025 NVIDIA Corporation

#pragma once

namespace nri {

struct MicromapD3D12 final : public DebugNameBase {
    inline DeviceD3D12& GetDevice() const {
        return m_Device;
    }

    inline MicromapBits GetFlags() const {
        return m_Flags;
    }

    inline const D3D12_RAYTRACING_OPACITY_MICROMAP_HISTOGRAM_ENTRY* GetUsages() const {
        return m_Usages.data();
    }

    inline uint32_t GetUsageNum() const {
        return (uint32_t)m_Usages.size();
    }

    inline uint64_t GetBuildScratchBufferSize() const {
        return m_PrebuildInfo.ScratchDataSizeInBytes;
    }

    inline BufferD3D12* GetBuffer() const {
        return m_Buffer;
    }

    inline MicromapD3D12(DeviceD3D12& device)
        : m_Usages(device.GetStdAllocator())
        , m_Device(device) {
    }

    ~MicromapD3D12();

    void GetMemoryDesc(MemoryLocation memoryLocation, MemoryDesc& memoryDesc) const;
    Result Create(const MicromapDesc& micromapDesc);
    Result Allocate(MemoryLocation memoryLocation, float priority, bool committed);
    Result BindMemory(const MemoryD3D12& memory, uint64_t offset);

    // DebugNameBase

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

    // NRI

    operator ID3D12Resource*() const;
    uint64_t GetHandle() const;

private:
    Vector<D3D12_RAYTRACING_OPACITY_MICROMAP_HISTOGRAM_ENTRY> m_Usages;
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO m_PrebuildInfo = {};
    DeviceD3D12& m_Device;
    BufferD3D12* m_Buffer = nullptr;
    MicromapBits m_Flags = MicromapBits::NONE;
};

} // namespace nri
