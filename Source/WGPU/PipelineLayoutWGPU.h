// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct RootSamplerMappingWGPU {
    WGPUSampler sampler = nullptr;
    WGPUShaderStage visibility = WGPUShaderStage_None;
    uint32_t binding = 0;
};

struct RootDescriptorMappingWGPU {
    WGPUShaderStage visibility = WGPUShaderStage_None;
    uint32_t binding = 0;
    uint32_t dynamicOffsetIndex = uint32_t(-1);
    DescriptorType type = DescriptorType::CONSTANT_BUFFER;
};

struct PipelineLayoutWGPU final : public DebugNameBase {
    inline DeviceWGPU& GetDevice() const {
        return m_Device;
    }

    inline uint32_t GetImmediateDataSize() const {
        return m_ImmediateDataSize;
    }

    inline WGPUBindGroup GetRootSamplerBindGroup() const {
        return m_RootSamplerBindGroup;
    }

    inline uint32_t GetRootSamplerGroupIndex() const {
        return m_RootSamplerGroupIndex;
    }

    inline WGPUBindGroupLayout GetRootBindGroupLayout() const {
        return m_RootSamplerLayout;
    }

    inline const Vector<RootSamplerMappingWGPU>& GetRootSamplers() const {
        return m_RootSamplers;
    }

    inline const Vector<RootDescriptorMappingWGPU>& GetRootDescriptors() const {
        return m_RootDescriptors;
    }

    inline const RootDescriptorMappingWGPU& GetRootDescriptorMapping(uint32_t rootDescriptorIndex) const {
        return m_RootDescriptors[rootDescriptorIndex];
    }

    inline uint32_t GetRootDynamicOffsetNum() const {
        return m_RootDynamicOffsetNum;
    }

    inline uint32_t GetRootConstantOffset(uint32_t rootConstantIndex) const {
        return rootConstantIndex < m_RootConstantOffsets.size() ? m_RootConstantOffsets[rootConstantIndex] : 0;
    }

    inline PipelineLayoutWGPU(DeviceWGPU& device)
        : m_SetMappings(device.GetStdAllocator())
        , m_BindGroupLayouts(device.GetStdAllocator())
        , m_RootSamplers(device.GetStdAllocator())
        , m_RootDescriptors(device.GetStdAllocator())
        , m_RootConstantOffsets(device.GetStdAllocator())
        , m_Device(device) {
    }

    ~PipelineLayoutWGPU();

    bool HasBindGroup(uint32_t bindGroupIndex, WGPUShaderStage visibility) const;
    Result Create(const PipelineLayoutDesc& pipelineLayoutDesc);
    Result CreatePipelineLayout(const ShaderDesc* shaderDescs, uint32_t shaderDescNum, WGPUShaderStage visibility, Vector<DescriptorSetMappingWGPU>& setMappings, WGPUPipelineLayout& pipelineLayout) const;
    const DescriptorSetMappingWGPU& GetDescriptorSetMapping(uint32_t setIndex) const;

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        MaybeUnused(name);
    }

private:
    Result UpdateTextureBindings(Vector<DescriptorSetMappingWGPU>& setMappings, const ShaderDesc* shaderDescs, uint32_t shaderDescNum) const;

private:
    Vector<DescriptorSetMappingWGPU> m_SetMappings;
    Vector<WGPUBindGroupLayout> m_BindGroupLayouts;
    Vector<RootSamplerMappingWGPU> m_RootSamplers;
    Vector<RootDescriptorMappingWGPU> m_RootDescriptors;
    Vector<uint32_t> m_RootConstantOffsets;
    DeviceWGPU& m_Device;
    WGPUBindGroupLayout m_EmptyBindGroupLayout = nullptr;
    WGPUBindGroupLayout m_RootSamplerLayout = nullptr;
    WGPUBindGroup m_RootSamplerBindGroup = nullptr;
    uint32_t m_RootSamplerGroupIndex = uint32_t(-1);
    uint32_t m_RootDynamicOffsetNum = 0;
    uint32_t m_ImmediateDataSize = 0;
};

} // namespace nri
