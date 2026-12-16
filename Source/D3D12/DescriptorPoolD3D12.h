// © 2021 NVIDIA Corporation

#pragma once

#include "DescriptorSetD3D12.h"

namespace nri {

struct DescriptorPoolD3D12 final : public DebugNameBase {
    inline DeviceD3D12& GetDevice() const {
        return m_Device;
    }

    inline DescriptorPoolD3D12(DeviceD3D12& device)
        : m_DescriptorSets(device.GetStdAllocator())
        , m_Device(device) {
    }

    void Bind(ID3D12GraphicsCommandList* graphicsCommandList) const;
    Result Create(const DescriptorPoolDesc& descriptorPoolDesc);
    Result Create(const DescriptorPoolD3D12Desc& descriptorPoolD3D12Desc);
    DescriptorHandleCPU GetDescriptorHandleCPU(DescriptorHeapType descriptorHeapType, uint32_t offset) const;
    DescriptorHandleGPU GetDescriptorHandleGPU(DescriptorHeapType descriptorHeapType, uint32_t offset) const;

    // DebugNameBase

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

    // NRI

    void Reset();
    Result AllocateDescriptorSets(const PipelineLayout& pipelineLayout, uint32_t setIndex, DescriptorSet** descriptorSets, uint32_t instanceNum, uint32_t variableDescriptorNum);

private:
    std::array<DescriptorHeapDescD3D12, DescriptorHeapType::MAX_NUM> m_DescriptorHeapDescs = {};
    Vector<DescriptorSetD3D12> m_DescriptorSets;
    std::array<ID3D12DescriptorHeap*, DescriptorHeapType::MAX_NUM> m_DescriptorHeaps = {};
    Lock m_Lock;
    DeviceD3D12& m_Device;
    uint32_t m_DescriptorHeapNum = 0;
    uint32_t m_DescriptorSetNum = 0;
};

} // namespace nri
