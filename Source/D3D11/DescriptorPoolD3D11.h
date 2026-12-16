// © 2021 NVIDIA Corporation

#pragma once

#include "DescriptorSetD3D11.h"

namespace nri {

struct DescriptorPoolD3D11 final : public DebugNameBase {
    inline DeviceD3D11& GetDevice() const {
        return m_Device;
    }

    inline DescriptorPoolD3D11(DeviceD3D11& device)
        : m_DescriptorSets(device.GetStdAllocator())
        , m_Device(device)
        , m_DescriptorPool(device.GetStdAllocator()) {
    }

    Result Create(const DescriptorPoolDesc& descriptorPoolDesc);

    // NRI

    void Reset();
    Result AllocateDescriptorSets(const PipelineLayout& pipelineLayout, uint32_t setIndex, DescriptorSet** descriptorSets, uint32_t instanceNum, uint32_t variableDescriptorNum);

private:
    Vector<DescriptorSetD3D11> m_DescriptorSets;
    DeviceD3D11& m_Device;
    uint32_t m_DescriptorNum = 0;
    uint32_t m_DescriptorSetNum = 0;
    Lock m_Lock;
    Vector<const DescriptorD3D11*> m_DescriptorPool;
};

} // namespace nri
