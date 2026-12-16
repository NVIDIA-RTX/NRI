// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct MemoryD3D12 final : public DebugNameBase {
    // Starting from "0" (must be used with "GetOffset")
    inline operator ID3D12Heap*() const {
        return m_VmaAllocation ? m_VmaAllocation->GetHeap() : m_Heap.GetInterface();
    }

    inline DeviceD3D12& GetDevice() const {
        return m_Device;
    }

    inline const D3D12_HEAP_DESC& GetHeapDesc() const {
        return m_HeapDesc;
    }

    inline float GetPriority() const {
        return m_Priority;
    }

    inline bool IsDummy() const {
        return !m_VmaAllocation && !m_Heap;
    }

    inline uint64_t GetOffset() const {
        return m_VmaAllocation ? m_VmaAllocation->GetOffset() : m_Offset;
    }

    inline MemoryD3D12(DeviceD3D12& device)
        : m_Device(device) {
    }

    Result Create(const AllocateMemoryDesc& allocateMemoryDesc);
    Result Create(const MemoryD3D12Desc& memoryD3D12Desc);

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        NRI_SET_D3D_DEBUG_OBJECT_NAME(m_Heap, name);
        // TODO: "m_VmaAllocation->SetName()"?
    }

private:
    D3D12_HEAP_DESC m_HeapDesc = {};
    DeviceD3D12& m_Device;
    ComPtr<ID3D12Heap> m_Heap;
    ComPtr<D3D12MA::Allocation> m_VmaAllocation;
    uint64_t m_Offset = 0;
    float m_Priority = 0.0f;
};

} // namespace nri
