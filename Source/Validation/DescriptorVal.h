// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

enum class DescriptorTypeExt : uint8_t {
    // Must match "DescriptorType"
    SAMPLER,

    MUTABLE,

    TEXTURE,
    STORAGE_TEXTURE,
    INPUT_ATTACHMENT,

    BUFFER,
    STORAGE_BUFFER,
    CONSTANT_BUFFER,
    STRUCTURED_BUFFER,
    STORAGE_STRUCTURED_BUFFER,

    ACCELERATION_STRUCTURE,

    // Extra
    COLOR_ATTACHMENT,
    DEPTH_STENCIL_ATTACHMENT,
    SHADING_RATE_ATTACHMENT,

    MAX_NUM
};

struct DescriptorVal final : public ObjectVal {
    inline Descriptor* GetImpl() const {
        return (Descriptor*)m_Impl;
    }

    inline DescriptorType GetType() const {
        return (DescriptorType)m_Type;
    }

    inline uint64_t GetNativeObject() const {
        return GetCoreInterfaceImpl().GetDescriptorNativeObject(GetImpl());
    }

    inline bool CanBeRoot() const {
        return m_Type == DescriptorTypeExt::CONSTANT_BUFFER
            || m_Type == DescriptorTypeExt::STRUCTURED_BUFFER
            || m_Type == DescriptorTypeExt::STORAGE_STRUCTURED_BUFFER
            || m_Type == DescriptorTypeExt::ACCELERATION_STRUCTURE;
    }

    inline bool IsConstantBuffer() const {
        return m_Type == DescriptorTypeExt::CONSTANT_BUFFER;
    }

    inline bool IsShaderResourceStorage() const {
        return m_Type == DescriptorTypeExt::STORAGE_TEXTURE || m_Type == DescriptorTypeExt::STORAGE_BUFFER || m_Type == DescriptorTypeExt::STORAGE_STRUCTURED_BUFFER;
    }

    inline bool IsColorAttachment() const {
        return m_Type == DescriptorTypeExt::COLOR_ATTACHMENT;
    }

    inline bool IsDepthStencilAttachment() const {
        return m_Type == DescriptorTypeExt::DEPTH_STENCIL_ATTACHMENT;
    }

    inline bool IsShadingRateAttachment() const {
        return m_Type == DescriptorTypeExt::SHADING_RATE_ATTACHMENT;
    }

    inline bool IsAttachment() const {
        return m_Type == DescriptorTypeExt::COLOR_ATTACHMENT || m_Type == DescriptorTypeExt::DEPTH_STENCIL_ATTACHMENT;
    }

    inline Format GetFormat() const {
        return m_Format;
    }

    inline Sample_t GetSampleNum() const {
        return m_SampleNum;
    }

    inline SharingMode GetSharingMode() const {
        return m_SharingMode;
    }

    inline Layout GetLayout() const {
        return m_Layout;
    }

    inline uint64_t GetRootDescriptorOffsetMax() const {
        return m_RootDescriptorOffsetMax;
    }

    inline bool IsPartial3DSliceView() const {
        return m_IsPartial3DSliceView;
    }

    DescriptorVal(DeviceVal& device, Descriptor* descriptor, DescriptorType type);
    DescriptorVal(DeviceVal& device, Descriptor* descriptor, const BufferViewDesc& bufferViewDesc);
    DescriptorVal(DeviceVal& device, Descriptor* descriptor, const TextureViewDesc& textureViewDesc);

private:
    uint64_t m_RootDescriptorOffsetMax = 0;
    DescriptorTypeExt m_Type = DescriptorTypeExt::MAX_NUM;
    Format m_Format = Format::UNKNOWN;
    Layout m_Layout = Layout::UNDEFINED;
    Sample_t m_SampleNum = 0;
    SharingMode m_SharingMode = SharingMode::EXCLUSIVE;
    bool m_IsPartial3DSliceView = false;
};

} // namespace nri
