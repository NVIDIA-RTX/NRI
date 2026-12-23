// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

constexpr uint32_t FENCE_QUERY_NUM = 4;

// A signaled value, if "ID3D11Fence" is not supported
struct FenceQueryD3D11 {
    ComPtr<ID3D11Query> query;
    uint64_t value;
};

struct FenceD3D11 final : public DebugNameBase {
    inline DeviceD3D11& GetDevice() const {
        return m_Device;
    }

    inline FenceD3D11(DeviceD3D11& device)
        : m_Device(device) {
    }

    inline ~FenceD3D11() {
        if (m_Event != 0 && m_Event != INVALID_HANDLE_VALUE) {
            CloseHandle(m_Event);
        }
    }

    Result Create(uint64_t initialValue);

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        NRI_SET_D3D_DEBUG_OBJECT_NAME(m_Fence, name);

        for (FenceQueryD3D11& fenceQuery : m_Queries)
            NRI_SET_D3D_DEBUG_OBJECT_NAME(fenceQuery.query, name);
    }

    // NRI

    void QueueSignal(uint64_t value);
    void QueueWait(uint64_t value);
    void Wait(uint64_t value);
    uint64_t GetFenceValue();

private:
    DeviceD3D11& m_Device;
    ComPtr<ID3D11Fence> m_Fence;
    std::array<FenceQueryD3D11, FENCE_QUERY_NUM> m_Queries = {}; // a ring
    uint64_t m_Value = 0; // completed, only for queries
    HANDLE m_Event = 0;
    uint32_t m_PendingQueryOffset = 0;
    uint32_t m_PendingQueryNum = 0;
};

} // namespace nri
