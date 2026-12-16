// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct DescriptorD3D11 final : public DebugNameBase {
    inline operator ID3D11View*() const {
        return (ID3D11View*)m_Descriptor.GetInterface();
    }

    inline operator ID3D11RenderTargetView*() const {
        return (ID3D11RenderTargetView*)m_Descriptor.GetInterface();
    }

    inline operator ID3D11DepthStencilView*() const {
        return (ID3D11DepthStencilView*)m_Descriptor.GetInterface();
    }

    inline operator ID3D11UnorderedAccessView*() const {
        return (ID3D11UnorderedAccessView*)m_Descriptor.GetInterface();
    }

#if NRI_ENABLE_NVAPI
    inline operator ID3D11NvShadingRateResourceView*() const {
        return (ID3D11NvShadingRateResourceView*)m_Descriptor.GetInterface();
    }
#endif

    inline DeviceD3D11& GetDevice() const {
        return m_Device;
    }

    inline Format GetFormat() const {
        return m_Format;
    }

    inline const SubresourceInfo& GetSubresourceInfo() const {
        return m_SubresourceInfo;
    }

    inline bool IsBufferView() const {
        return m_IsBufferView;
    }

    inline DescriptorD3D11(DeviceD3D11& device)
        : m_Device(device) {
    }

    Result Create(const TextureViewDesc& textureViewDesc);
    Result Create(const BufferViewDesc& bufferViewDesc);
    Result Create(const SamplerDesc& samplerDesc);

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        NRI_SET_D3D_DEBUG_OBJECT_NAME(m_Descriptor, name);
    }

private:
    SubresourceInfo m_SubresourceInfo = {};
    DeviceD3D11& m_Device;
    ComPtr<ID3D11DeviceChild> m_Descriptor;
    Format m_Format = Format::UNKNOWN;
    bool m_IsBufferView = false;
};

} // namespace nri
