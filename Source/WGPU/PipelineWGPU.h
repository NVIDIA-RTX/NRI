// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct PipelineWGPU final : public DebugNameBase {
    inline PipelineWGPU(DeviceWGPU& device)
        : m_Device(device)
        , m_SetMappings(device.GetStdAllocator())
        , m_VertexBindingSlots(device.GetStdAllocator()) {
    }

    ~PipelineWGPU();

    inline WGPURenderPipeline GetRenderPipeline() const {
        return m_RenderPipeline;
    }

    inline WGPUComputePipeline GetComputePipeline() const {
        return m_ComputePipeline;
    }

    inline DeviceWGPU& GetDevice() const {
        return m_Device;
    }

    inline const PipelineLayoutWGPU* GetPipelineLayout() const {
        return m_PipelineLayoutWGPU;
    }

    inline const Vector<uint16_t>& GetVertexBindingSlots() const {
        return m_VertexBindingSlots;
    }

    inline bool IsIndexedDrawSupported() const {
        return m_IsIndexedDrawSupported;
    }

    bool HasBindGroup(uint32_t bindGroupIndex) const;
    const DescriptorSetMappingWGPU* GetDescriptorSetMapping(uint32_t bindGroupIndex) const;

    Result Create(const GraphicsPipelineDesc& graphicsPipelineDesc);
    Result Create(const ComputePipelineDesc& computePipelineDesc);

    //================================================================================================================
    // DebugNameBase
    //================================================================================================================

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        MaybeUnused(name);
    }

private:
    WGPUShaderModule CreateShaderModule(const ShaderDesc& shaderDesc);

private:
    DeviceWGPU& m_Device;
    Vector<DescriptorSetMappingWGPU> m_SetMappings;
    Vector<uint16_t> m_VertexBindingSlots;
    WGPURenderPipeline m_RenderPipeline = nullptr;
    WGPUComputePipeline m_ComputePipeline = nullptr;
    WGPUPipelineLayout m_PipelineLayout = nullptr;
    PipelineLayoutWGPU* m_PipelineLayoutWGPU = nullptr;
    bool m_IsIndexedDrawSupported = true;
};

} // namespace nri
