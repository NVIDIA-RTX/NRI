// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct PipelineVal final : public ObjectVal {
    inline Pipeline* GetImpl() const {
        return (Pipeline*)m_Impl;
    }

    inline const PipelineLayout* GetPipelineLayout() const {
        return m_PipelineLayout;
    }

    inline uint32_t GetShaderRecordSize() const {
        return m_ShaderRecordSize;
    }

    PipelineVal(DeviceVal& device, Pipeline* pipeline);
    PipelineVal(DeviceVal& device, Pipeline* pipeline, const GraphicsPipelineDesc& graphicsPipelineDesc);
    PipelineVal(DeviceVal& device, Pipeline* pipeline, const ComputePipelineDesc& computePipelineDesc);
    PipelineVal(DeviceVal& device, Pipeline* pipeline, const RayTracingPipelineDesc& rayTracingPipelineDesc);

    // NRI

    Result WriteShaderBindingTable(const ShaderBindingTableDesc& desc, uint64_t dstSize, void* dst) const;
    Result WriteShaderGroupIdentifiers(uint32_t baseShaderGroupIndex, uint32_t shaderGroupNum, uint32_t dstStride, void* dst);

private:
    const PipelineLayout* m_PipelineLayout = nullptr;
    uint32_t m_ShaderGroupNum = 0; // unknown for wrapped pipelines
    uint32_t m_ShaderRecordSize = 0;
};

} // namespace nri
