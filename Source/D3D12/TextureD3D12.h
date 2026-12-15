// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct TextureD3D12 final : public DebugNameBase {
    inline TextureD3D12(DeviceD3D12& device)
        : m_Device(device) {
    }

    inline ~TextureD3D12() {
    }

    inline DeviceD3D12& GetDevice() const {
        return m_Device;
    }

    inline const TextureDesc& GetDesc() const {
        return m_Desc;
    }

    inline operator ID3D12ResourceBest*() const {
        return m_Texture.GetInterface();
    }

    inline Dim_t GetSize(Dim_t dimensionIndex, Dim_t mip = 0) const {
        return GetDimension(GraphicsAPI::D3D12, m_Desc, dimensionIndex, mip);
    }

    inline const TextureSparseDesc& GetSparseDesc() const {
        return m_SparseDesc;
    }

    Result Create(const TextureDesc& textureDesc);
    Result Create(const TextureD3D12Desc& textureD3D12Desc);
    Result Allocate(MemoryLocation memoryLocation, float priority, bool committed);
    Result BindMemory(const MemoryD3D12& memory, uint64_t offset);
    Result GetSharedHandle(SharedHandle& sharedHandle) const;

    //================================================================================================================
    // DebugNameBase
    //================================================================================================================

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        NRI_SET_D3D_DEBUG_OBJECT_NAME(m_Texture, name);
    }

private:
    void InitializeSparse();

    DeviceD3D12& m_Device;
    ComPtr<ID3D12ResourceBest> m_Texture;
    ComPtr<D3D12MA::Allocation> m_VmaAllocation = nullptr;
    TextureDesc m_Desc = {};
    TextureSparseDesc m_SparseDesc = {}; // sparse textures
};

} // namespace nri
