// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct DescriptorHeapD3D12 final : public DebugNameBase {
    inline DeviceD3D12& GetDevice() const {
        return m_Device;
    }

    inline DescriptorHeapD3D12(DeviceD3D12& device)
        : m_Device(device) {
    }

    void Bind(ID3D12GraphicsCommandList* commandList) const;
    Result Create(const DescriptorHeapDesc& descriptorHeapDesc);

    // DebugNameBase

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

    // NRI

    Result WriteResourceDescriptors(const WriteResourceDescriptorsDesc* writeDescs, uint32_t writeDescNum);
    Result WriteSamplerDescriptors(const WriteSamplerDescriptorsDesc* writeDescs, uint32_t writeDescNum);

private:
    Result CreateHeap(DescriptorHeapType type, uint32_t descriptorNum);

private:
    std::array<ComPtr<ID3D12DescriptorHeap>, DescriptorHeapType::MAX_NUM> m_Heaps;
    std::array<ID3D12DescriptorHeap*, DescriptorHeapType::MAX_NUM> m_HeapHandles = {};
    std::array<DescriptorHandleCPU, DescriptorHeapType::MAX_NUM> m_BaseHandles = {};
    DeviceD3D12& m_Device;
    std::array<uint32_t, DescriptorHeapType::MAX_NUM> m_DescriptorSizes = {};
    uint32_t m_HeapNum = 0;
};

} // namespace nri
