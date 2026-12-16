// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct DescriptorPoolWGPU final : public DebugNameBase {
    inline DeviceWGPU& GetDevice() const {
        return m_Device;
    }

    inline DescriptorPoolWGPU(DeviceWGPU& device)
        : m_DescriptorSets(device.GetStdAllocator())
        , m_Device(device) {
    }

    ~DescriptorPoolWGPU();

    Result Create(const DescriptorPoolDesc& descriptorPoolDesc);

    // NRI

    void Reset();
    Result AllocateDescriptorSets(const PipelineLayout& pipelineLayout, uint32_t setIndex, DescriptorSet** descriptorSets, uint32_t instanceNum, uint32_t variableDescriptorNum);

private:
    DescriptorPoolDesc m_Desc = {};
    Lock m_Lock;
    Vector<DescriptorSetWGPU*> m_DescriptorSets;
    DeviceWGPU& m_Device;
};

} // namespace nri
