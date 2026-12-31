// © 2024 NVIDIA Corporation

constexpr uint64_t CHUNK_SIZE = 65536;

static inline uint64_t AlignOffset(uint64_t offset, uint64_t alignment) {
    uint64_t remainder = offset % alignment;

    return remainder ? offset + (alignment - remainder) : offset;
}

static inline StreamerCopyBatch PackStreamerCopyBatch(uint32_t index, uint32_t generation) {
    return (uint64_t(generation) << 32) | uint64_t(index + 1);
}

static inline uint32_t GetStreamerCopyBatchIndex(StreamerCopyBatch copyBatch) {
    return uint32_t(copyBatch) - 1;
}

static inline uint32_t GetStreamerCopyBatchGeneration(StreamerCopyBatch copyBatch) {
    return uint32_t(copyBatch >> 32);
}

StreamerImpl::~StreamerImpl() {
    for (GarbageInFlight& garbageInFlight : m_GarbageInFlight)
        m_iCore.DestroyBuffer(garbageInFlight.buffer);

    m_iCore.DestroyBuffer(m_ConstantBuffer);
    m_iCore.DestroyBuffer(m_DynamicBuffer);
}

Result StreamerImpl::Create(const StreamerDesc& desc) {
    if (desc.constantBufferSize) {
        // Create the constant buffer
        BufferDesc bufferDesc = {};
        bufferDesc.size = desc.constantBufferSize;
        bufferDesc.usage = BufferUsageBits::CONSTANT;

        Result result = m_iCore.CreateCommittedBuffer(m_Device, desc.constantBufferMemoryLocation, 0.0f, bufferDesc, m_ConstantBuffer);
        if (result != Result::SUCCESS)
            return result;
    }

    if (desc.hostDataCapacity)
        m_HostData.resize((size_t)desc.hostDataCapacity);

    m_Desc = desc;
    m_Desc.queuedFrameNum++;

    // Pre-allocate the dynamic buffer if an initial per-frame size is requested (otherwise it grows on demand)
    if (desc.dynamicBufferDesc.size && !Grow(desc.dynamicBufferDesc.size))
        return Result::FAILURE;

    return Result::SUCCESS;
}

void StreamerImpl::CmdCopyStreamedData(CommandBuffer& commandBuffer, StreamerCopyBatch copyBatch) {
#if NRI_STREAMER_THREAD_SAFE
    ExclusiveScope lock(m_Lock);
#endif

    StreamerCopyBatchState& copyBatchState = m_CopyBatches[GetStreamerCopyBatchIndex(copyBatch)];
    NRI_CHECK(copyBatchState.active && copyBatchState.generation == GetStreamerCopyBatchGeneration(copyBatch), "Invalid 'copyBatch'");

    // TODO: verify that each backend keeps dynamic buffers in a state that allows copy reads without a barrier

    // Buffers
    for (const BufferUpdateRequest& request : copyBatchState.bufferRequests)
        m_iCore.CmdCopyBuffer(commandBuffer, *request.dstBuffer, request.dstOffset, *request.srcBuffer, request.srcOffset, request.size);

    // Textures
    for (const TextureUpdateRequest& request : copyBatchState.textureRequests)
        m_iCore.CmdUploadBufferToTexture(commandBuffer, *request.dstTexture, request.dstRegion, *request.srcBuffer, request.srcDataLayout);

    // Cleanup
    copyBatchState.bufferRequests.clear();
    copyBatchState.textureRequests.clear();
    copyBatchState.active = false;
}

void StreamerImpl::EndFrame() {
#if NRI_STREAMER_THREAD_SAFE
    ExclusiveScope lock(m_Lock);
#endif

    // Process garbage
    for (size_t i = 0; i < m_GarbageInFlight.size(); i++) {
        GarbageInFlight& garbageInFlight = m_GarbageInFlight[i];
        if (garbageInFlight.frameNum < m_Desc.queuedFrameNum)
            garbageInFlight.frameNum++;
        else {
            m_iCore.DestroyBuffer(garbageInFlight.buffer);

            m_GarbageInFlight[i--] = m_GarbageInFlight.back();
            m_GarbageInFlight.pop_back();
        }
    }

    // Ignore unprocessed requests, they become invalid on the next frame
    for (StreamerCopyBatchState& copyBatchState : m_CopyBatches) {
        copyBatchState.bufferRequests.clear();
        copyBatchState.textureRequests.clear();
        copyBatchState.active = false;
    }

    // Next frame
    m_FrameIndex = (m_FrameIndex + 1) % m_Desc.queuedFrameNum;
    m_DynamicBufferOffset = 0;
}

void* StreamerImpl::StreamHostData(const void* data, uint64_t dataSize, uint32_t placementAlignment) {
#if NRI_STREAMER_THREAD_SAFE
    ExclusiveScope lock(m_Lock);
#endif

    if (m_HostData.empty())
        return nullptr;

    uint64_t capacity = m_HostData.size();
    uint64_t alignment = std::max(placementAlignment, 1u);
    uint64_t baseAddress = (uint64_t)m_HostData.data();
    uint64_t firstOffset = Align(baseAddress, alignment) - baseAddress;
    m_HostDataOffset = Align(baseAddress + m_HostDataOffset, alignment) - baseAddress;

    // Update
    if (m_HostDataOffset > capacity || dataSize > (capacity - m_HostDataOffset))
        m_HostDataOffset = firstOffset;

    if (m_HostDataOffset > capacity || dataSize > (capacity - m_HostDataOffset))
        return nullptr;

    uint64_t offset = m_HostDataOffset;

    // Increment head
    m_HostDataOffset += dataSize;

    // Copy
    uint8_t* dst = &m_HostData[(size_t)offset];

    if (dataSize)
        memcpy(dst, data, dataSize);

    return dst;
}

uint64_t StreamerImpl::StreamConstantData(const void* data, uint32_t dataSize) {
#if NRI_STREAMER_THREAD_SAFE
    ExclusiveScope lock(m_Lock);
#endif

    const DeviceDesc& deviceDesc = m_iCore.GetDeviceDesc(m_Device);
    m_ConstantBufferOffset = Align(m_ConstantBufferOffset, deviceDesc.memoryAlignment.constantBufferOffset);

    // Update
    if (m_ConstantBufferOffset + dataSize > m_Desc.constantBufferSize)
        m_ConstantBufferOffset = 0;

    uint64_t offset = m_ConstantBufferOffset;

    // Increment head
    m_ConstantBufferOffset += dataSize;

    // Copy
    if (dataSize) {
        uint8_t* dst = (uint8_t*)m_iCore.MapBuffer(*m_ConstantBuffer, offset, dataSize);
        if (!dst)
            return 0;

        memcpy(dst, data, dataSize);

        m_iCore.UnmapBuffer(*m_ConstantBuffer);
    }

    return offset;
}

BufferOffset StreamerImpl::StreamBufferData(const StreamBufferDataDesc& streamBufferDataDesc) {
#if NRI_STREAMER_THREAD_SAFE
    ExclusiveScope lock(m_Lock);
#endif

    uint64_t dataSize = 0;
    for (uint32_t i = 0; i < streamBufferDataDesc.dataChunkNum; i++)
        dataSize += streamBufferDataDesc.dataChunks[i].size;

    uint64_t offset = 0;
    if (!AllocateDynamicBuffer(dataSize, streamBufferDataDesc.placementAlignment, offset))
        return {};

    // Copy
    if (dataSize) {
        uint8_t* dst = (uint8_t*)m_iCore.MapBuffer(*m_DynamicBuffer, offset, dataSize);
        if (!dst)
            return {};

        for (uint32_t i = 0; i < streamBufferDataDesc.dataChunkNum; i++) {
            const DataSize& dataChunk = streamBufferDataDesc.dataChunks[i];
            memcpy(dst, dataChunk.data, dataChunk.size);
            dst += dataChunk.size;
        }

        m_iCore.UnmapBuffer(*m_DynamicBuffer);

        // Gather requests with destinations
        if (streamBufferDataDesc.dstBuffer) {
            StreamerCopyBatchState& copyBatchState = m_CopyBatches[GetStreamerCopyBatchIndex(streamBufferDataDesc.copyBatch)];
            NRI_CHECK(copyBatchState.active && copyBatchState.generation == GetStreamerCopyBatchGeneration(streamBufferDataDesc.copyBatch), "Invalid 'copyBatch'");

            BufferUpdateRequest& request = copyBatchState.bufferRequests.emplace_back();
            request = {};
            request.dstBuffer = streamBufferDataDesc.dstBuffer;
            request.dstOffset = streamBufferDataDesc.dstOffset;
            request.srcBuffer = m_DynamicBuffer;
            request.srcOffset = offset;
            request.size = dataSize;
        }
    }

    return {m_DynamicBuffer, offset};
}

BufferOffset StreamerImpl::StreamTextureData(const StreamTextureDataDesc& streamTextureDataDesc) {
#if NRI_STREAMER_THREAD_SAFE
    ExclusiveScope lock(m_Lock);
#endif

    const DeviceDesc& deviceDesc = m_iCore.GetDeviceDesc(m_Device);
    const TextureDesc& textureDesc = m_iCore.GetTextureDesc(*streamTextureDataDesc.dstTexture);

    Dim_t d = streamTextureDataDesc.dstRegion.depth;
    d = d == WHOLE_SIZE ? GetDimension(deviceDesc.graphicsAPI, textureDesc, 2, streamTextureDataDesc.dstRegion.mipOffset) : d;

    uint64_t rowPitch = 0;
    uint32_t rowNum = 0;
    GetTextureRegionRowLayout(deviceDesc.graphicsAPI, textureDesc, streamTextureDataDesc.dstRegion, rowPitch, rowNum);

    uint64_t dataRowPitch = streamTextureDataDesc.dataRowPitch ? streamTextureDataDesc.dataRowPitch : rowPitch;
    uint64_t dataSlicePitch = streamTextureDataDesc.dataSlicePitch ? streamTextureDataDesc.dataSlicePitch : dataRowPitch * rowNum;
    uint64_t alignedRowPitch = Align(rowPitch, deviceDesc.memoryAlignment.uploadBufferTextureRow);
    uint64_t alignedSlicePitch = Align(alignedRowPitch * rowNum, deviceDesc.memoryAlignment.uploadBufferTextureSlice);
    uint64_t dataSize = alignedSlicePitch * d;

    uint64_t offset = 0;
    if (!AllocateDynamicBuffer(dataSize, deviceDesc.memoryAlignment.uploadBufferTextureSlice, offset))
        return {};

    // Copy
    if (dataSize) {
        uint8_t* dst = (uint8_t*)m_iCore.MapBuffer(*m_DynamicBuffer, offset, dataSize);
        if (!dst)
            return {};

        for (uint32_t z = 0; z < d; z++) {
            for (uint32_t y = 0; y < rowNum; y++) {
                uint8_t* dstRow = dst + uint64_t(z) * alignedSlicePitch + uint64_t(y) * alignedRowPitch;
                const uint8_t* srcRow = (uint8_t*)streamTextureDataDesc.data + z * dataSlicePitch + uint64_t(y) * dataRowPitch;
                memcpy(dstRow, srcRow, rowPitch);
            }
        }

        m_iCore.UnmapBuffer(*m_DynamicBuffer);

        // Gather request
        StreamerCopyBatchState& copyBatchState = m_CopyBatches[GetStreamerCopyBatchIndex(streamTextureDataDesc.copyBatch)];
        NRI_CHECK(copyBatchState.active && copyBatchState.generation == GetStreamerCopyBatchGeneration(streamTextureDataDesc.copyBatch), "Invalid 'copyBatch'");

        TextureUpdateRequest& request = copyBatchState.textureRequests.emplace_back();
        request = {};
        request.dstTexture = streamTextureDataDesc.dstTexture;
        request.dstRegion = streamTextureDataDesc.dstRegion;
        request.srcBuffer = m_DynamicBuffer;
        request.srcDataLayout = {offset, (uint32_t)alignedRowPitch, (uint32_t)alignedSlicePitch};
    }

    return {m_DynamicBuffer, offset};
}

StreamerCopyBatch StreamerImpl::BeginCopyBatch() {
#if NRI_STREAMER_THREAD_SAFE
    ExclusiveScope lock(m_Lock);
#endif

    uint32_t index = 0;
    for (; index < m_CopyBatches.size(); index++) {
        if (!m_CopyBatches[index].active)
            break;
    }

    if (index == m_CopyBatches.size())
        m_CopyBatches.emplace_back(((DeviceBase&)m_Device).GetStdAllocator());

    StreamerCopyBatchState& copyBatchState = m_CopyBatches[index];
    copyBatchState.bufferRequests.clear();
    copyBatchState.textureRequests.clear();
    copyBatchState.generation++;
    copyBatchState.active = true;

    return PackStreamerCopyBatch(index, copyBatchState.generation);
}

bool StreamerImpl::AllocateDynamicBuffer(uint64_t size, uint32_t alignment, uint64_t& offset) {
    uint64_t align = std::max(alignment, 1u);
    uint64_t frameBase = m_FrameIndex * m_DynamicBufferSizePerFrame;
    uint64_t alignedOffset = AlignOffset(frameBase + m_DynamicBufferOffset, align) - frameBase;

    if (alignedOffset + size > m_DynamicBufferSizePerFrame) {
        uint64_t minSize = Align(std::max(AlignOffset(m_DynamicBufferOffset, align) + size, m_DynamicBufferSizePerFrame), CHUNK_SIZE);
        uint64_t newFrameBase = m_FrameIndex * minSize;
        uint64_t newAlignedOffset = AlignOffset(newFrameBase + m_DynamicBufferOffset, align) - newFrameBase;

        if (newAlignedOffset + size > minSize)
            minSize = Align(std::max(m_DynamicBufferOffset + (align - 1) + size, m_DynamicBufferSizePerFrame), CHUNK_SIZE);

        if (!Grow(minSize))
            return false;

        frameBase = m_FrameIndex * m_DynamicBufferSizePerFrame;
        alignedOffset = AlignOffset(frameBase + m_DynamicBufferOffset, align) - frameBase;
    }

    offset = frameBase + alignedOffset;
    m_DynamicBufferOffset = alignedOffset + size;

    return true;
}

bool StreamerImpl::Grow(uint64_t minSize) {
    if (minSize <= m_DynamicBufferSizePerFrame)
        return true;

    uint64_t newSize = Align(minSize, CHUNK_SIZE);

    // Allocate before retiring the current buffer so a failed growth leaves it usable
    BufferDesc bufferDesc = m_Desc.dynamicBufferDesc;
    bufferDesc.size = newSize * m_Desc.queuedFrameNum;

    Buffer* buffer = nullptr;
    Result result = m_iCore.CreateCommittedBuffer(m_Device, m_Desc.dynamicBufferMemoryLocation, 0.0f, bufferDesc, buffer);
    if (result != Result::SUCCESS)
        return false;

    // Add to garbage, keeping it alive for some frames
    if (m_DynamicBuffer)
        m_GarbageInFlight.push_back({m_DynamicBuffer, 0});

    m_DynamicBuffer = buffer;
    m_DynamicBufferSizePerFrame = newSize;

    return true;
}
