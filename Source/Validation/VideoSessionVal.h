// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct VideoSessionVal final : public ObjectVal {
    VideoSessionVal(DeviceVal& device, VideoSession* impl, const VideoSessionDesc& desc, const VideoCapabilities& capabilities);
    bool IsResolvedMetadataRangeValid(const BufferVal& buffer, uint64_t offset) const;
    VideoSession* GetImpl() const;
    const VideoSessionDesc& GetDesc() const;
    const VideoCapabilities& GetCapabilities() const;

private:
    VideoCapabilities m_Capabilities = {};
    VideoSessionDesc m_Desc = {};
};
} // namespace nri
