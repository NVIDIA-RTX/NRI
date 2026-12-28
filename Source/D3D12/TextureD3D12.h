// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct TextureD3D12 final : public DebugNameBase {
    inline operator ID3D12ResourceBest*() const {
        return m_Texture.GetInterface();
    }

    inline DeviceD3D12& GetDevice() const {
        return m_Device;
    }

    inline const TextureDesc& GetDesc() const {
        return m_Desc;
    }

    inline Dim_t GetSize(Dim_t dimensionIndex, Dim_t mip = 0) const {
        return GetDimension(GraphicsAPI::D3D12, m_Desc, dimensionIndex, mip);
    }

    inline Dim_t GetRegionSize(Dim_t dimensionIndex, const TextureRegionDesc& region) const {
        return GetRegionDimension(GraphicsAPI::D3D12, m_Desc, region, dimensionIndex);
    }

    inline const TextureSparseDesc& GetSparseDesc() const {
        return m_SparseDesc;
    }

    inline TextureD3D12(DeviceD3D12& device)
        : m_Device(device) {
    }

    Result Create(const TextureDesc& textureDesc);
    Result Create(const TextureD3D12Desc& textureD3D12Desc);
    Result Allocate(MemoryLocation memoryLocation, float priority, bool committed);
    Result BindMemory(const MemoryD3D12& memory, uint64_t offset);

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        NRI_SET_D3D_DEBUG_OBJECT_NAME(m_Texture, name);
    }

    // NRI

    Result GetSharedHandle(SharedHandle& sharedHandle) const;

private:
    void InitializeSparse();

private:
    TextureDesc m_Desc = {};
    TextureSparseDesc m_SparseDesc = {}; // sparse textures
    DeviceD3D12& m_Device;
    ComPtr<ID3D12ResourceBest> m_Texture;
    ComPtr<D3D12MA::Allocation> m_VmaAllocation = nullptr;
};

} // namespace nri
