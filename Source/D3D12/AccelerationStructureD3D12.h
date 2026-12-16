// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct AccelerationStructureD3D12 final : public DebugNameBase {
    inline DeviceD3D12& GetDevice() const {
        return m_Device;
    }

    inline AccelerationStructureBits GetFlags() const {
        return m_Flags;
    }

    inline uint64_t GetUpdateScratchBufferSize() const {
        return m_PrebuildInfo.UpdateScratchDataSizeInBytes;
    }

    inline uint64_t GetBuildScratchBufferSize() const {
        return m_PrebuildInfo.ScratchDataSizeInBytes;
    }

    inline BufferD3D12* GetBuffer() const {
        return m_Buffer;
    }

    inline AccelerationStructureD3D12(DeviceD3D12& device)
        : m_Device(device) {
    }

    ~AccelerationStructureD3D12();

    void GetMemoryDesc(MemoryLocation memoryLocation, MemoryDesc& memoryDesc) const;
    Result Create(const AccelerationStructureDesc& accelerationStructureDesc);
    Result Create(const AccelerationStructureD3D12Desc& accelerationStructureD3D12Desc);
    Result Allocate(MemoryLocation memoryLocation, float priority, bool committed);
    Result BindMemory(const MemoryD3D12& memory, uint64_t offset);

    // DebugNameBase

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

    // NRI

    operator ID3D12Resource*() const;
    Result CreateDescriptor(Descriptor*& descriptor) const;
    uint64_t GetHandle() const;

private:
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO m_PrebuildInfo = {};
    DeviceD3D12& m_Device;
    BufferD3D12* m_Buffer = nullptr;
    AccelerationStructureBits m_Flags = AccelerationStructureBits::NONE;
};

} // namespace nri
