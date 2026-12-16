// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct VideoSessionD3D12 final : public DebugNameBase {
    inline DeviceD3D12& GetDevice() const {
        return m_Device;
    }

    inline const VideoSessionDesc& GetDesc() const {
        return m_Desc;
    }

    inline uint32_t GetAV1FeatureFlags() const {
        return m_AV1FeatureFlags;
    }

    inline uint32_t GetAV1RequiredFeatureFlags() const {
        return m_AV1RequiredFeatureFlags;
    }

    inline uint32_t GetEncodeSupportFlags(VideoEncodeRateControlMode rateControlMode) const {
        return m_EncodeSupportFlags[(size_t)rateControlMode];
    }

    inline uint32_t GetRateControlModes() const {
        return m_RateControlModes;
    }

    inline bool IsBFrameSupported() const {
        return m_BFrameSupported;
    }

    inline ID3D12VideoDecoderBest* GetDecoder() const {
        NRI_CHECK(m_Desc.type == VideoSessionType::DECODE, "Unexpected");

        return static_cast<ID3D12VideoDecoderBest*>(m_Session.GetInterface());
    }

    inline ID3D12VideoDecoderHeapBest* GetDecoderHeap() const {
        NRI_CHECK(m_Desc.type == VideoSessionType::DECODE, "Unexpected");

        return static_cast<ID3D12VideoDecoderHeapBest*>(m_Heap.GetInterface());
    }

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    inline ID3D12VideoEncoderBest* GetEncoder() const {
        NRI_CHECK(m_Desc.type == VideoSessionType::ENCODE, "Unexpected");

        return static_cast<ID3D12VideoEncoderBest*>(m_Session.GetInterface());
    }

    inline ID3D12VideoEncoderHeapBest* GetEncoderHeap() const {
        NRI_CHECK(m_Desc.type == VideoSessionType::ENCODE, "Unexpected");

        return static_cast<ID3D12VideoEncoderHeapBest*>(m_Heap.GetInterface());
    }
#endif

    inline VideoSessionD3D12(DeviceD3D12& device)
        : m_Device(device) {
    }

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    D3D12_VIDEO_ENCODER_SEQUENCE_CONTROL_FLAGS UpdateEncodeGop(const D3D12_VIDEO_ENCODER_SEQUENCE_GOP_STRUCTURE& gop, VideoEncodeRateControlMode rateControlMode);
#endif

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        NRI_SET_D3D_DEBUG_OBJECT_NAME(m_Session, name);
        NRI_SET_D3D_DEBUG_OBJECT_NAME(m_Heap, name);
    }

    // NRI

    void Reset();
    Result Create(const VideoSessionDesc& videoSessionDesc);

private:
    VideoSessionDesc m_Desc = {};
    std::array<uint32_t, (size_t)VideoEncodeRateControlMode::MAX_NUM> m_EncodeSupportFlags = {}; // "D3D12_VIDEO_ENCODER_SUPPORT_FLAGS" per rate-control mode
    DeviceD3D12& m_Device;
    ComPtr<ID3D12Pageable> m_Session; // decoder or encoder
    ComPtr<ID3D12Pageable> m_Heap;
    uint32_t m_AV1FeatureFlags = 0;
    uint32_t m_AV1RequiredFeatureFlags = 0;
    uint32_t m_RateControlModes = 0;
    bool m_BFrameSupported = false;

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    bool m_EncodeGopInitialized = false;
    bool m_EncodeGopChangePending = false;
    std::array<uint32_t, 5> m_EncodeGop = {}; // GOP length, P period, POC type, frame_num width, POC width (no native struct padding)
#endif
};

} // namespace nri
