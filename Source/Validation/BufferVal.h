// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct BufferVal final : public ObjectVal {
    inline Buffer* GetImpl() const {
        return (Buffer*)m_Impl;
    }

    inline const BufferDesc& GetDesc() const {
        return m_Desc;
    }

    inline uint64_t GetNativeObject() const {
        return GetCoreInterfaceImpl().GetBufferNativeObject(GetImpl());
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

    inline bool IsHostVisible() const {
        return m_IsBoundToMemory && m_MemoryLocation != MemoryLocation::DEVICE; // "MAX_NUM" = unknown (wrapped)
    }

    inline BufferVal(DeviceVal& device, Buffer* buffer, bool isBoundToMemory)
        : ObjectVal(device, buffer)
        , m_IsBoundToMemory(isBoundToMemory) {
        m_Desc = GetCoreInterfaceImpl().GetBufferDesc(*buffer);
    }

    ~BufferVal();

    // NRI

    void Unmap();
    void* Map(uint64_t offset, uint64_t size);
    uint64_t GetDeviceAddress() const;

private:
    BufferDesc m_Desc = {}; // .natvis
    MemoryVal* m_Memory = nullptr;
    MemoryLocation m_MemoryLocation = MemoryLocation::MAX_NUM;
    bool m_IsBoundToMemory = false;
    bool m_IsMapped = false;
};

} // namespace nri
