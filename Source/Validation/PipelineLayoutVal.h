// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct PipelineLayoutVal final : public ObjectVal {
    inline PipelineLayout* GetImpl() const {
        return (PipelineLayout*)m_Impl;
    }

    inline const PipelineLayoutDesc& GetPipelineLayoutDesc() const {
        return m_PipelineLayoutDesc;
    }

    PipelineLayoutVal(DeviceVal& device, PipelineLayout* pipelineLayout, const PipelineLayoutDesc& pipelineLayoutDesc);

private:
    PipelineLayoutDesc m_PipelineLayoutDesc = {}; // .natvis
    Vector<DescriptorSetDesc> m_DescriptorSetDescs;
    Vector<RootConstantDesc> m_RootConstantDescs;
    Vector<RootDescriptorDesc> m_RootDescriptorDescs;
    Vector<DescriptorRangeDesc> m_DescriptorRangeDescs;
};

} // namespace nri
