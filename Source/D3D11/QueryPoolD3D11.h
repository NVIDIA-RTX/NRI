// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct QueryPoolD3D11 final : public DebugNameBase {
    inline DeviceD3D11& GetDevice() const {
        return m_Device;
    }

    inline uint32_t GetQuerySize() const {
        return m_Type == QueryType::PIPELINE_STATISTICS ? sizeof(D3D11_QUERY_DATA_PIPELINE_STATISTICS) : sizeof(uint64_t);
    }

    inline QueryPoolD3D11(DeviceD3D11& device)
        : m_QueryPool(device.GetStdAllocator())
        , m_Device(device) {
    }

    void BeginQuery(ID3D11DeviceContextBest* deferredContext, uint32_t offset);
    void EndQuery(ID3D11DeviceContextBest* deferredContext, uint32_t offset);
    void GetData(uint8_t* dstMemory, uint32_t offset, uint32_t num) const;
    Result Create(const QueryPoolDesc& queryPoolDesc);

    // DebugNameBase

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

    // NRI

private:
    Vector<ComPtr<ID3D11Query>> m_QueryPool;
    DeviceD3D11& m_Device;
    QueryType m_Type = QueryType::MAX_NUM;
};

} // namespace nri
