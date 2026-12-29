// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct BindingSet {
    uint32_t descriptorNum;
    uint32_t startRange;
    uint32_t endRange;
};

struct BindingRange {
    uint32_t baseSlot;
    uint32_t descriptorNum;
    uint32_t descriptorOffset;
    StageBits shaderStages;
    DescriptorTypeDX11 descriptorType;
};

struct ConstantBuffer {
    ComPtr<ID3D11Buffer> buffer;
    uint32_t slot;
    uint32_t offset;
    uint32_t size;
    StageBits shaderStages;
};

struct RootSampler {
    ComPtr<ID3D11SamplerState> sampler;
    uint32_t slot;
    StageBits shaderStages;
};

struct PipelineLayoutD3D11 final : public DebugNameBase {
    inline DeviceD3D11& GetDevice() const {
        return m_Device;
    }

    inline const BindingSet& GetBindingSet(uint32_t set) const {
        return m_BindingSets[set];
    }

    inline const BindingRange& GetBindingRange(uint32_t range) const {
        return m_BindingRanges[range];
    }

    inline uint32_t GetRootBindingIndex(uint32_t rootDescriptorIndex) const {
        return m_RootBindingOffset + rootDescriptorIndex;
    }

    inline uint32_t GetRootConstantTotalSize() const {
        return m_RootConstantTotalSize;
    }

    inline PipelineLayoutD3D11(DeviceD3D11& device)
        : m_BindingSets(device.GetStdAllocator())
        , m_BindingRanges(device.GetStdAllocator())
        , m_ConstantBuffers(device.GetStdAllocator())
        , m_RootSamplers(device.GetStdAllocator())
        , m_Device(device) {
    }

    void Bind(ID3D11DeviceContextBest* deferredContext);
    void SetRootConstants(ID3D11DeviceContextBest* deferredContext, uint8_t* rootConstants, const SetRootConstantsDesc& setRootConstantsDesc) const;
    void SetDescriptorSet(BindPoint bindPoint, BindingState& currentBindingState, ID3D11DeviceContextBest* deferredContext, uint32_t setIndex, const DescriptorSetD3D11* descriptorSet, const DescriptorD3D11* descriptor, uint64_t bufferOffset) const;
    Result Create(const PipelineLayoutDesc& pipelineDesc);

private:
    Vector<BindingSet> m_BindingSets;
    Vector<BindingRange> m_BindingRanges;
    Vector<ConstantBuffer> m_ConstantBuffers;
    Vector<RootSampler> m_RootSamplers;
    DeviceD3D11& m_Device;
    uint32_t m_RootBindingOffset = 0;
    uint32_t m_RootConstantTotalSize = 0;
};

} // namespace nri
