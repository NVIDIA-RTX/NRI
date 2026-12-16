// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct PipelineCacheVal final : public ObjectVal {
    inline PipelineCache* GetImpl() const {
        return (PipelineCache*)m_Impl;
    }

    PipelineCacheVal(DeviceVal& device, PipelineCache* pipelineCache);

    // NRI

    Result GetData(void* dst, uint64_t& size);
};

} // namespace nri
