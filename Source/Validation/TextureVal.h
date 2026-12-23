// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct TextureVal final : public ObjectVal {
    inline Texture* GetImpl() const {
        return (Texture*)m_Impl;
    }

    inline const TextureDesc& GetDesc() const {
        return m_Desc;
    }

    inline uint64_t GetNativeObject() const {
        return GetCoreInterfaceImpl().GetTextureNativeObject(GetImpl());
    }

    inline bool IsBoundToMemory() const {
        return m_IsBoundToMemory;
    }

    inline void SetBoundToMemory(MemoryVal* memory) {
        m_Memory = memory;
        m_IsBoundToMemory = true;
    }

    inline void SetMemoryLocation(MemoryLocation memoryLocation) {
        m_MemoryLocation = memoryLocation;
    }

    inline MemoryLocation GetMemoryLocation() const {
        return m_MemoryLocation; // "MAX_NUM" = unknown (wrapped)
    }

    inline TextureVal(DeviceVal& device, Texture* texture, bool isBoundToMemory)
        : ObjectVal(device, texture)
        , m_IsBoundToMemory(isBoundToMemory) {
        m_Desc = GetCoreInterfaceImpl().GetTextureDesc(*texture);
    }

    ~TextureVal();

private:
    TextureDesc m_Desc = {}; // .natvis
    MemoryVal* m_Memory = nullptr;
    MemoryLocation m_MemoryLocation = MemoryLocation::MAX_NUM;
    bool m_IsBoundToMemory = false;
};

} // namespace nri
