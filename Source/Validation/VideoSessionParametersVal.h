// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct VideoSessionParametersVal final : public ObjectVal {
    VideoSessionParametersVal(DeviceVal& device, VideoSessionParameters* impl, VideoSessionVal& session, const VideoSessionParametersDesc& desc);
    bool IsH264ParameterSetValid(uint8_t sequenceParameterSetId, uint8_t pictureParameterSetId) const;
    bool IsH265ParameterSetValid(uint8_t videoParameterSetId, uint8_t sequenceParameterSetId, uint8_t pictureParameterSetId) const;
    bool HasH265Parameters() const;
    bool IsH265ListsModificationPresent(uint8_t pictureParameterSetId) const;
    bool AreEncodeReferenceCountsValid(uint8_t pictureParameterSetId, uint32_t list0ReferenceNum, uint32_t list1ReferenceNum, bool isBFrame) const;
    VideoSessionVal& GetSession() const;
    VideoSessionParameters* GetImpl() const;

private:
    std::array<std::array<uint8_t, 2>, 256> m_ReferenceIndexDefaults = {};
    std::array<uint8_t, 256> m_H264PpsToSpsPlusOne = {};
    std::array<uint8_t, 64> m_H265PpsToSpsPlusOne = {};
    std::array<uint8_t, 64> m_H265PpsToVpsPlusOne = {};
    std::array<bool, 64> m_H265PpsListsModification = {};
    VideoSessionVal& m_Session;
    bool m_HasH265Parameters = false;
};
} // namespace nri
