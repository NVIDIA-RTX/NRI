// © 2026 NVIDIA Corporation

#if NRI_ENABLE_LOADER_EXTENSION

NRI_INLINE void LoaderVal::GetProps(LoaderProps& loaderProps) const {
    loaderProps = m_Props;
}

NRI_INLINE void LoaderVal::GetBatchProps(LoaderBatch loaderBatch, LoaderBatchProps& loaderBatchProps) const {
    loaderBatchProps = {};

    NRI_RETURN_ON_FAILURE(&m_Device, loaderBatch && loaderBatch <= m_LastBatch, ReturnVoid(), "'loaderBatch' is not returned by 'SubmitLoaderBatch'");
    NRI_RETURN_ON_FAILURE(&m_Device, m_LastBatch - loaderBatch < m_Props.queuedRequestMaxNum, ReturnVoid(), "'loaderBatch' is too old, only the last %u batches can be used", m_Props.queuedRequestMaxNum);

    m_Device.GetLoaderInterfaceImpl().GetLoaderBatchProps(*GetImpl(), loaderBatch, loaderBatchProps);
}

NRI_INLINE LoaderDecompressionPath LoaderVal::GetDecompressionPath(LoaderCompression compression, LoaderDestination dstType, const TextureDesc* textureDesc) const {
    NRI_RETURN_ON_FAILURE(&m_Device, compression < LoaderCompression::MAX_NUM, LoaderDecompressionPath::NONE, "'compression' is invalid");
    NRI_RETURN_ON_FAILURE(&m_Device, dstType < LoaderDestination::MAX_NUM, LoaderDecompressionPath::NONE, "'dstType' is invalid");
    NRI_RETURN_ON_FAILURE(&m_Device, textureDesc || dstType == LoaderDestination::HOST_MEMORY || dstType == LoaderDestination::BUFFER, LoaderDecompressionPath::NONE, "'textureDesc' is NULL");

    return m_Device.GetLoaderInterfaceImpl().GetLoaderDecompressionPath(*GetImpl(), compression, dstType, textureDesc);
}

Result LoaderVal::ValidateTextureDestination(const LoaderRequestDesc& requestDesc, uint32_t i, uint32_t dataSize) const {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    bool isSparseTiles = requestDesc.dstType == LoaderDestination::SPARSE_TEXTURE_TILES;
    bool isMips = requestDesc.dstType == LoaderDestination::TEXTURE_MIPS;

    const TextureVal* textureVal = (TextureVal*)(isMips ? requestDesc.dst.textureMips.texture : requestDesc.dst.textureRegion.texture);
    NRI_RETURN_ON_FAILURE(&m_Device, textureVal, Result::INVALID_ARGUMENT, "'requests[%u]': destination texture is NULL", i);
    NRI_RETURN_ON_FAILURE(&m_Device, textureVal->IsBoundToMemory(), Result::INVALID_ARGUMENT, "'requests[%u]': destination texture is not bound to memory", i);
    NRI_RETURN_ON_FAILURE(&m_Device, textureVal->GetMemoryLocation() == MemoryLocation::DEVICE || textureVal->GetMemoryLocation() == MemoryLocation::MAX_NUM, Result::INVALID_ARGUMENT, "'requests[%u]': destination texture must be in 'MemoryLocation::DEVICE'", i);

    const TextureDesc& textureDesc = textureVal->GetDesc();
    const FormatProps& formatProps = GetFormatProps(textureDesc.format);
    NRI_RETURN_ON_FAILURE(&m_Device, textureDesc.sampleNum == 1, Result::INVALID_ARGUMENT, "'requests[%u]': destination texture is multisampled", i);

    // No depth-stencil, video and RGB32 formats
    bool isFormatSupported = !formatProps.isDepth && !formatProps.isStencil && (formatProps.blockWidth == 1 || formatProps.isCompressed) && formatProps.stride != 12;
    NRI_RETURN_ON_FAILURE(&m_Device, isFormatSupported, Result::INVALID_ARGUMENT, "'requests[%u]': format '%s' is not supported", i, formatProps.name);

    TextureSparseDesc textureSparseDesc = {};
    if (isMips) {
        const LoaderTextureMipsDesc& textureMips = requestDesc.dst.textureMips;
        NRI_RETURN_ON_FAILURE(&m_Device, (textureMips.mipOffset < textureDesc.mipNum) && (textureMips.layerOffset < textureDesc.layerNum), Result::INVALID_ARGUMENT, "'requests[%u].dst.textureMips' is out of bounds", i);

        NRI_RETURN_ON_FAILURE(&m_Device, textureMips.mipOffset + textureMips.mipNum <= textureDesc.mipNum, Result::INVALID_ARGUMENT, "'requests[%u].dst.textureMips' is out of bounds", i);

        // Native mips are bigger, because D3D12 textures are created with aligned dimensions
        if (deviceDesc.graphicsAPI == GraphicsAPI::D3D12) {
            bool isOnlyMip0 = textureMips.mipOffset == 0 && (textureMips.mipNum == 1 || textureDesc.mipNum == 1);
            bool isAligned = (textureDesc.width % formatProps.blockWidth) == 0 && (textureDesc.height % formatProps.blockHeight) == 0;
            NRI_RETURN_ON_FAILURE(&m_Device, isOnlyMip0 || isAligned, Result::INVALID_ARGUMENT, "'requests[%u]': 'TEXTURE_MIPS' requires texture dimensions aligned to blocks, use 'TEXTURE_REGION'", i);
        }
    } else {
        const TextureRegionDesc& region = requestDesc.dst.textureRegion.region;
        NRI_RETURN_ON_FAILURE(&m_Device, (region.mipOffset < textureDesc.mipNum) && (region.layerOffset < textureDesc.layerNum), Result::INVALID_ARGUMENT, "'requests[%u].dst.textureRegion.region' is out of bounds", i);

        // "VK" - not aligned to blocks
        uint32_t mipWidth = GetDimension(GraphicsAPI::VK, textureDesc, 0, region.mipOffset);
        uint32_t mipHeight = GetDimension(GraphicsAPI::VK, textureDesc, 1, region.mipOffset);
        uint32_t mipDepth = GetDimension(GraphicsAPI::VK, textureDesc, 2, region.mipOffset);
        NRI_RETURN_ON_FAILURE(&m_Device, (region.x < mipWidth) && (region.y < mipHeight) && (region.z < mipDepth), Result::INVALID_ARGUMENT, "'requests[%u].dst.textureRegion.region' is out of bounds", i);

        uint32_t right = region.width == WHOLE_SIZE ? mipWidth : region.x + region.width;
        uint32_t bottom = region.height == WHOLE_SIZE ? mipHeight : region.y + region.height;
        uint32_t back = region.depth == WHOLE_SIZE ? mipDepth : region.z + region.depth;

        // Incomplete blocks at the edge can be used as whole
        uint32_t maxRight = (mipWidth + formatProps.blockWidth - 1) / formatProps.blockWidth * formatProps.blockWidth;
        uint32_t maxBottom = (mipHeight + formatProps.blockHeight - 1) / formatProps.blockHeight * formatProps.blockHeight;
        NRI_RETURN_ON_FAILURE(&m_Device, (right <= maxRight) && (bottom <= maxBottom) && (back <= mipDepth), Result::INVALID_ARGUMENT, "'requests[%u].dst.textureRegion.region' is out of bounds", i);

        // Tiles are always aligned to blocks
        uint32_t alignmentX = formatProps.blockWidth;
        uint32_t alignmentY = formatProps.blockHeight;
        uint32_t alignmentZ = 1;
        if (isSparseTiles) {
            NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.tiers.sparseResources, Result::UNSUPPORTED, "'tiers.sparseResources' is 0");
            NRI_RETURN_ON_FAILURE(&m_Device, textureDesc.usage & TextureUsageBits::SPARSE, Result::INVALID_ARGUMENT, "'requests[%u]': destination texture is not 'SPARSE'", i);

            GetSparseInterfaceImpl().GetTextureSparseDesc(*textureVal->GetImpl(), textureSparseDesc);
            NRI_RETURN_ON_FAILURE(&m_Device, region.mipOffset < textureSparseDesc.standardMipNum, Result::INVALID_ARGUMENT, "'requests[%u]': 'SPARSE_TEXTURE_TILES' can't be used for packed mips, use 'TEXTURE_MIPS'", i);

            alignmentX = textureSparseDesc.tileWidth;
            alignmentY = textureSparseDesc.tileHeight;
            alignmentZ = textureSparseDesc.tileDepth;
        }

        bool isStartAligned = (region.x % alignmentX) == 0 && (region.y % alignmentY) == 0 && (region.z % alignmentZ) == 0;
        bool isEndAligned = ((right % alignmentX) == 0 || right >= mipWidth) && ((bottom % alignmentY) == 0 || bottom >= mipHeight) && ((back % alignmentZ) == 0 || back == mipDepth);
        NRI_RETURN_ON_FAILURE(&m_Device, isStartAligned && isEndAligned, Result::INVALID_ARGUMENT, "'requests[%u].dst.textureRegion.region' must be aligned to %s", i, isSparseTiles ? "tiles" : "blocks");
    }

    uint64_t expectedSize = ForEachLoaderTextureCopy(deviceDesc.graphicsAPI, textureDesc, textureSparseDesc, requestDesc, [](const LoaderTextureCopy&) {});
    NRI_RETURN_ON_FAILURE(&m_Device, dataSize == expectedSize, Result::INVALID_ARGUMENT, "'requests[%u]': destination needs %" PRIu64 " bytes, but the source has %u", i, expectedSize, dataSize);

    return Result::SUCCESS;
}

Result LoaderVal::ConvertRequest(const LoaderRequestDesc& requestDesc, uint32_t i, LoaderRequestDesc& requestDescImpl) const {
    requestDescImpl = requestDesc;

    // Source
    NRI_RETURN_ON_FAILURE(&m_Device, requestDesc.srcSize, Result::INVALID_ARGUMENT, "'requests[%u].srcSize' is 0", i);
    NRI_RETURN_ON_FAILURE(&m_Device, requestDesc.srcSize <= m_Props.stagingBufferSize, Result::INVALID_ARGUMENT, "'requests[%u].srcSize=%u' is > 'stagingBufferSize=%u'", i, requestDesc.srcSize, m_Props.stagingBufferSize);

    if (m_Desc.source == LoaderSource::FILE) {
        NRI_RETURN_ON_FAILURE(&m_Device, requestDesc.srcFile, Result::INVALID_ARGUMENT, "'requests[%u].srcFile' is NULL", i);

        const LoaderFileVal& loaderFileVal = *(LoaderFileVal*)requestDesc.srcFile;
        uint64_t fileSize = loaderFileVal.GetSize();
        NRI_RETURN_ON_FAILURE(&m_Device, requestDesc.srcFileOffset <= fileSize && requestDesc.srcSize <= fileSize - requestDesc.srcFileOffset, Result::INVALID_ARGUMENT, "'requests[%u]' reads beyond the end of the file (%" PRIu64 " bytes)", i, fileSize);

        requestDescImpl.srcFile = loaderFileVal.GetImpl();
    } else
        NRI_RETURN_ON_FAILURE(&m_Device, requestDesc.srcData, Result::INVALID_ARGUMENT, "'requests[%u].srcData' is NULL", i);

    // Decompression
    NRI_RETURN_ON_FAILURE(&m_Device, requestDesc.compression < LoaderCompression::MAX_NUM, Result::INVALID_ARGUMENT, "'requests[%u].compression' is invalid", i);

    uint32_t dataSize = requestDesc.srcSize;
    if (requestDesc.compression != LoaderCompression::NONE) {
        dataSize = requestDesc.decompressedSize;
        NRI_RETURN_ON_FAILURE(&m_Device, dataSize, Result::INVALID_ARGUMENT, "'requests[%u].decompressedSize' is 0", i);
        NRI_RETURN_ON_FAILURE(&m_Device, dataSize <= m_Props.stagingBufferSize, Result::INVALID_ARGUMENT, "'requests[%u].decompressedSize=%u' is > 'stagingBufferSize=%u'", i, dataSize, m_Props.stagingBufferSize);
    }

    // Destination
    switch (requestDesc.dstType) {
        case LoaderDestination::HOST_MEMORY: {
            const LoaderHostMemoryDesc& hostMemory = requestDesc.dst.hostMemory;
            NRI_RETURN_ON_FAILURE(&m_Device, hostMemory.data, Result::INVALID_ARGUMENT, "'requests[%u].dst.hostMemory.data' is NULL", i);
            NRI_RETURN_ON_FAILURE(&m_Device, hostMemory.size == dataSize, Result::INVALID_ARGUMENT, "'requests[%u].dst.hostMemory.size=%u' must be equal to the size of the data (%u)", i, hostMemory.size, dataSize);
            break;
        }
        case LoaderDestination::BUFFER: {
            const LoaderBufferDesc& buffer = requestDesc.dst.buffer;
            NRI_RETURN_ON_FAILURE(&m_Device, buffer.buffer, Result::INVALID_ARGUMENT, "'requests[%u].dst.buffer.buffer' is NULL", i);

            const BufferVal& bufferVal = *(BufferVal*)buffer.buffer;
            uint64_t bufferSize = bufferVal.GetDesc().size;
            NRI_RETURN_ON_FAILURE(&m_Device, bufferVal.IsBoundToMemory(), Result::INVALID_ARGUMENT, "'requests[%u].dst.buffer.buffer' is not bound to memory", i);
            NRI_RETURN_ON_FAILURE(&m_Device, bufferVal.GetMemoryLocation() == MemoryLocation::DEVICE || bufferVal.GetMemoryLocation() == MemoryLocation::MAX_NUM, Result::INVALID_ARGUMENT, "'requests[%u].dst.buffer.buffer' must be in 'MemoryLocation::DEVICE'", i);
            NRI_RETURN_ON_FAILURE(&m_Device, buffer.size == dataSize, Result::INVALID_ARGUMENT, "'requests[%u].dst.buffer.size=%u' must be equal to the size of the data (%u)", i, buffer.size, dataSize);
            NRI_RETURN_ON_FAILURE(&m_Device, buffer.offset <= bufferSize && buffer.size <= bufferSize - buffer.offset, Result::INVALID_ARGUMENT, "'requests[%u].dst.buffer' is out of bounds", i);

            const BufferDesc& bufferDesc = bufferVal.GetDesc();
            if (m_Device.GetDesc().graphicsAPI == GraphicsAPI::D3D11 && bufferDesc.structureStride && !bufferDesc.byteAddress)
                NRI_RETURN_ON_FAILURE(&m_Device, (buffer.offset % bufferDesc.structureStride) == 0 && (buffer.size % bufferDesc.structureStride) == 0, Result::INVALID_ARGUMENT, "'requests[%u].dst.buffer.offset' and 'size' must be multiples of 'structureStride=%u'", i, bufferDesc.structureStride);

            if (m_Device.GetDesc().graphicsAPI == GraphicsAPI::WGPU)
                NRI_RETURN_ON_FAILURE(&m_Device, IsAligned(buffer.offset, 4) && IsAligned(buffer.size, 4), Result::INVALID_ARGUMENT, "'requests[%u].dst.buffer.offset' and 'size' must be multiples of 4", i);

            requestDescImpl.dst.buffer.buffer = bufferVal.GetImpl();
            break;
        }
        case LoaderDestination::TEXTURE_REGION:
        case LoaderDestination::SPARSE_TEXTURE_TILES:
        case LoaderDestination::TEXTURE_MIPS: {
            Result result = ValidateTextureDestination(requestDesc, i, dataSize);
            if (result != Result::SUCCESS)
                return result;

            if (requestDesc.dstType == LoaderDestination::TEXTURE_MIPS)
                requestDescImpl.dst.textureMips.texture = NRI_GET_IMPL(Texture, requestDesc.dst.textureMips.texture);
            else
                requestDescImpl.dst.textureRegion.texture = NRI_GET_IMPL(Texture, requestDesc.dst.textureRegion.texture);
            break;
        }
        default:
            NRI_RETURN_ON_FAILURE(&m_Device, false, Result::INVALID_ARGUMENT, "'requests[%u].dstType' is invalid", i);
    }

    return Result::SUCCESS;
}

NRI_INLINE Result LoaderVal::SubmitBatch(const LoaderBatchDesc& loaderBatchDesc, LoaderBatch& loaderBatch) {
    loaderBatch = 0;

    NRI_RETURN_ON_FAILURE(&m_Device, loaderBatchDesc.requests, Result::INVALID_ARGUMENT, "'requests' is NULL");
    NRI_RETURN_ON_FAILURE(&m_Device, loaderBatchDesc.requestNum && loaderBatchDesc.requestNum <= m_Props.queuedRequestMaxNum, Result::INVALID_ARGUMENT, "'requestNum=%u' must be in range [1; %u]", loaderBatchDesc.requestNum, m_Props.queuedRequestMaxNum);
    NRI_RETURN_ON_FAILURE(&m_Device, loaderBatchDesc.signalFenceNum <= LOADER_SIGNAL_FENCE_MAX_NUM, Result::INVALID_ARGUMENT, "'signalFenceNum=%u' must be <= %u", loaderBatchDesc.signalFenceNum, LOADER_SIGNAL_FENCE_MAX_NUM);

    auto loaderBatchDescImpl = loaderBatchDesc;

    FenceSubmitDesc waitFence = {};
    if (loaderBatchDesc.waitFence) {
        if (!ConvertFenceSubmits(m_Device, loaderBatchDesc.waitFence, 1, &waitFence))
            return Result::INVALID_ARGUMENT;
        loaderBatchDescImpl.waitFence = &waitFence;
    }

    Scratch<LoaderRequestDesc> requests = NRI_ALLOCATE_SCRATCH(m_Device, LoaderRequestDesc, loaderBatchDesc.requestNum);
    for (uint32_t i = 0; i < loaderBatchDesc.requestNum; i++) {
        Result result = ConvertRequest(loaderBatchDesc.requests[i], i, requests[i]);
        if (result != Result::SUCCESS)
            return result;
    }
    loaderBatchDescImpl.requests = requests;

    Scratch<FenceSubmitDesc> signalFences = NRI_ALLOCATE_SCRATCH(m_Device, FenceSubmitDesc, loaderBatchDesc.signalFenceNum);
    if (!ConvertFenceSubmits(m_Device, loaderBatchDesc.signalFences, loaderBatchDesc.signalFenceNum, signalFences))
        return Result::INVALID_ARGUMENT;
    loaderBatchDescImpl.signalFences = signalFences;

    Result result = m_Device.GetLoaderInterfaceImpl().SubmitLoaderBatch(*GetImpl(), loaderBatchDescImpl, loaderBatch);
    if (result == Result::SUCCESS)
        m_LastBatch = loaderBatch;

    return result;
}

NRI_INLINE Result LoaderVal::Update() {
    return m_Device.GetLoaderInterfaceImpl().UpdateLoader(*GetImpl());
}

NRI_INLINE bool LoaderVal::DecompressRequest() {
    NRI_RETURN_ON_FAILURE(&m_Device, m_Desc.enableManualDecompression, false, "'LoaderDesc::enableManualDecompression' is 'false'");

    return m_Device.GetLoaderInterfaceImpl().DecompressLoaderRequest(*GetImpl());
}

NRI_INLINE Result LoaderVal::GetBatchResult(LoaderBatch loaderBatch) {
    NRI_RETURN_ON_FAILURE(&m_Device, loaderBatch && loaderBatch <= m_LastBatch, Result::INVALID_ARGUMENT, "'loaderBatch' is not returned by 'SubmitLoaderBatch'");
    NRI_RETURN_ON_FAILURE(&m_Device, m_LastBatch - loaderBatch < m_Props.queuedRequestMaxNum, Result::INVALID_ARGUMENT, "'loaderBatch' is too old, only the last %u batches can be used", m_Props.queuedRequestMaxNum);

    return m_Device.GetLoaderInterfaceImpl().GetLoaderBatchResult(*GetImpl(), loaderBatch);
}

NRI_INLINE void LoaderVal::Cancel(uint64_t mask, uint64_t value) {
    m_Device.GetLoaderInterfaceImpl().CancelLoaderRequests(*GetImpl(), mask, value);
}

#endif
