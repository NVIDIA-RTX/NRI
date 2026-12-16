// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct QueryPoolWGPU final : public DebugNameBase {
    inline operator WGPUQuerySet() const {
        return m_QuerySet;
    }

    inline DeviceWGPU& GetDevice() const {
        return m_Device;
    }

    inline QueryType GetType() const {
        return m_Desc.queryType;
    }

    inline uint32_t GetQuerySize() const {
        return m_QuerySize;
    }

    inline QueryPoolWGPU(DeviceWGPU& device)
        : m_Device(device) {
    }

    ~QueryPoolWGPU();

    Result Create(const QueryPoolDesc& queryPoolDesc);

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        if (m_QuerySet)
            wgpuQuerySetSetLabel(m_QuerySet, WGPUString(name));
    }

    // NRI

    void Reset(uint32_t offset, uint32_t num);

private:
    DeviceWGPU& m_Device;
    WGPUQuerySet m_QuerySet = nullptr;
    QueryPoolDesc m_Desc = {};
    uint32_t m_QuerySize = 0;
};

} // namespace nri
