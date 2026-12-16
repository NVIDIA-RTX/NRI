// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct MicromapVal final : public ObjectVal {
    inline Micromap* GetImpl() const {
        return (Micromap*)m_Impl;
    }

    inline bool IsBoundToMemory() const {
        return m_IsBoundToMemory;
    }

    inline void SetBoundToMemory(MemoryVal* memory) {
        m_Memory = memory;
        m_IsBoundToMemory = true;
    }

    inline MicromapVal(DeviceVal& device, Micromap* micromap, bool isBoundToMemory)
        : ObjectVal(device, micromap)
        , m_IsBoundToMemory(isBoundToMemory) {
    }

    ~MicromapVal();

    // NRI

    Buffer* GetBuffer();
    uint64_t GetBuildScratchBufferSize() const;
    uint64_t GetNativeObject() const;

private:
    MemoryVal* m_Memory = nullptr;
    BufferVal* m_Buffer = nullptr;
    bool m_IsBoundToMemory = false;
};

} // namespace nri
