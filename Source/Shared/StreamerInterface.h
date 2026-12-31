// © 2024 NVIDIA Corporation

#pragma once

namespace nri {

struct BufferUpdateRequest {
    Buffer* dstBuffer;
    uint64_t dstOffset;
    Buffer* srcBuffer;
    uint64_t srcOffset;
    uint64_t size;
};

struct TextureUpdateRequest {
    Texture* dstTexture;
    TextureRegionDesc dstRegion;
    Buffer* srcBuffer;
    TextureDataLayoutDesc srcDataLayout;
};

struct StreamerCopyBatchState {
    inline StreamerCopyBatchState(const StdAllocator<uint8_t>& allocator)
        : bufferRequests(allocator)
        , textureRequests(allocator) {
    }

    Vector<BufferUpdateRequest> bufferRequests;
    Vector<TextureUpdateRequest> textureRequests;
    uint32_t generation = 0;
    bool active = false;
};

struct GarbageInFlight {
    Buffer* buffer;
    uint32_t frameNum;
};

struct StreamerImpl final : public DebugNameBase {
    inline Buffer* GetConstantBuffer() {
        return m_ConstantBuffer;
    }

    inline Device& GetDevice() {
        return m_Device;
    }

    inline StreamerImpl(Device& device, const CoreInterface& NRI)
        : m_CopyBatches(((DeviceBase&)device).GetStdAllocator())
        , m_GarbageInFlight(((DeviceBase&)device).GetStdAllocator())
        , m_HostData(((DeviceBase&)device).GetStdAllocator())
        , m_Device(device)
        , m_iCore(NRI) {
    }

    ~StreamerImpl();

    Result Create(const StreamerDesc& desc);

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        m_iCore.SetDebugName(m_ConstantBuffer, name);
        m_iCore.SetDebugName(m_DynamicBuffer, name);
    }

    // NRI

    void CmdCopyStreamedData(CommandBuffer& commandBuffer, StreamerCopyBatch copyBatch);
    void EndFrame();
    void* StreamHostData(const void* data, uint64_t dataSize, uint32_t placementAlignment);
    uint64_t StreamConstantData(const void* data, uint32_t dataSize);
    BufferOffset StreamBufferData(const StreamBufferDataDesc& streamBufferDataDesc);
    BufferOffset StreamTextureData(const StreamTextureDataDesc& streamTextureDataDesc);
    StreamerCopyBatch BeginCopyBatch();

private:
    bool AllocateDynamicBuffer(uint64_t size, uint32_t alignment, uint64_t& offset);
    bool Grow(uint64_t minSize);

private:
    StreamerDesc m_Desc = {};
    Vector<StreamerCopyBatchState> m_CopyBatches;
    Vector<GarbageInFlight> m_GarbageInFlight;
    Vector<uint8_t> m_HostData;
    Device& m_Device;
    const CoreInterface& m_iCore;
    Buffer* m_DynamicBuffer = nullptr;
    Buffer* m_ConstantBuffer = nullptr;
    uint64_t m_HostDataOffset = 0;
    uint64_t m_DynamicBufferOffset = 0;
    uint64_t m_DynamicBufferSizePerFrame = 0;
    uint64_t m_ConstantBufferOffset = 0;
    uint32_t m_FrameIndex = 0;

#if NRI_STREAMER_THREAD_SAFE
    Lock m_Lock;
#endif
};

}
