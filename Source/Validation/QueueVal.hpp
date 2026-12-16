// © 2021 NVIDIA Corporation

static inline bool ConvertFenceSubmits(DeviceVal& device, const FenceSubmitDesc* fences, uint32_t fenceNum, FenceSubmitDesc* fencesImpl) {
    NRI_RETURN_ON_FAILURE(&device, fenceNum == 0 || fences, false, "fence submit array is NULL");

    for (uint32_t i = 0; i < fenceNum; i++) {
        NRI_RETURN_ON_FAILURE(&device, fences[i].fence, false, "fence submit [%u] is NULL", i);

        fencesImpl[i] = fences[i];
        fencesImpl[i].fence = NRI_GET_IMPL(Fence, fences[i].fence);
    }

    return true;
}

NRI_INLINE void QueueVal::BeginAnnotation(const char* name, uint32_t bgra) {
    GetCoreInterfaceImpl().QueueBeginAnnotation(*GetImpl(), name, bgra);
}

NRI_INLINE void QueueVal::EndAnnotation() {
    GetCoreInterfaceImpl().QueueEndAnnotation(*GetImpl());
}

NRI_INLINE void QueueVal::Annotation(const char* name, uint32_t bgra) {
    GetCoreInterfaceImpl().QueueAnnotation(*GetImpl(), name, bgra);
}

NRI_INLINE void QueueVal::GetCalibratedTimestamps(uint64_t& timestampGPU, uint64_t& timestampCPU) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.features.calibratedTimestamps, ReturnVoid(), "'features.calibratedTimestamps' is false");

    GetCoreInterfaceImpl().GetCalibratedTimestamps(*GetImpl(), timestampGPU, timestampCPU);
}

NRI_INLINE Result QueueVal::Submit(const QueueSubmitDesc& queueSubmitDesc) {
    NRI_RETURN_ON_FAILURE(&m_Device, !queueSubmitDesc.swapChain || queueSubmitDesc.presentId != 0, Result::INVALID_ARGUMENT, "'presentId' is 0");

    NRI_RETURN_ON_FAILURE(&m_Device, queueSubmitDesc.commandBufferNum == 0 || queueSubmitDesc.commandBuffers, Result::INVALID_ARGUMENT, "'commandBuffers' is NULL");

    auto queueSubmitDescImpl = queueSubmitDesc;

    Scratch<FenceSubmitDesc> waitFences = NRI_ALLOCATE_SCRATCH(m_Device, FenceSubmitDesc, queueSubmitDesc.waitFenceNum);
    if (!ConvertFenceSubmits(m_Device, queueSubmitDesc.waitFences, queueSubmitDesc.waitFenceNum, waitFences))
        return Result::INVALID_ARGUMENT;
    queueSubmitDescImpl.waitFences = waitFences;

    Scratch<CommandBuffer*> commandBuffers = NRI_ALLOCATE_SCRATCH(m_Device, CommandBuffer*, queueSubmitDesc.commandBufferNum);
    for (uint32_t i = 0; i < queueSubmitDesc.commandBufferNum; i++) {
        NRI_RETURN_ON_FAILURE(&m_Device, queueSubmitDesc.commandBuffers[i], Result::INVALID_ARGUMENT, "'commandBuffers[%u]' is NULL", i);

        commandBuffers[i] = NRI_GET_IMPL(CommandBuffer, queueSubmitDesc.commandBuffers[i]);
    }
    queueSubmitDescImpl.commandBuffers = commandBuffers;

    Scratch<FenceSubmitDesc> signalFences = NRI_ALLOCATE_SCRATCH(m_Device, FenceSubmitDesc, queueSubmitDesc.signalFenceNum);
    if (!ConvertFenceSubmits(m_Device, queueSubmitDesc.signalFences, queueSubmitDesc.signalFenceNum, signalFences))
        return Result::INVALID_ARGUMENT;
    queueSubmitDescImpl.signalFences = signalFences;

    queueSubmitDescImpl.swapChain = NRI_GET_IMPL(SwapChain, queueSubmitDesc.swapChain);

    return GetCoreInterfaceImpl().QueueSubmit(*GetImpl(), queueSubmitDescImpl);
}

NRI_INLINE Result QueueVal::BindSparseMemory(const BindSparseMemoryDesc& bindSparseMemoryDesc) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    const bool isQueueSupported = m_QueueType == QueueType::GRAPHICS
        || (m_QueueType == QueueType::COMPUTE && deviceDesc.features.sparseBindingOnCompute)
        || (m_QueueType == QueueType::COPY && deviceDesc.features.sparseBindingOnCopy);
    NRI_RETURN_ON_FAILURE(&m_Device, isQueueSupported, Result::UNSUPPORTED, "'QueueBindSparseMemory' is not supported on this queue (see 'features.sparseBindingOnCompute' and 'features.sparseBindingOnCopy')");

    NRI_RETURN_ON_FAILURE(&m_Device, bindSparseMemoryDesc.bufferNum == 0 || bindSparseMemoryDesc.buffers, Result::INVALID_ARGUMENT, "'buffers' is NULL");
    NRI_RETURN_ON_FAILURE(&m_Device, bindSparseMemoryDesc.textureNum == 0 || bindSparseMemoryDesc.textures, Result::INVALID_ARGUMENT, "'textures' is NULL");

    auto bindSparseMemoryDescImpl = bindSparseMemoryDesc;

    Scratch<FenceSubmitDesc> waitFences = NRI_ALLOCATE_SCRATCH(m_Device, FenceSubmitDesc, bindSparseMemoryDesc.waitFenceNum);

    if (!ConvertFenceSubmits(m_Device, bindSparseMemoryDesc.waitFences, bindSparseMemoryDesc.waitFenceNum, waitFences))
        return Result::INVALID_ARGUMENT;
    bindSparseMemoryDescImpl.waitFences = waitFences;

    Scratch<BindSparseBufferMemoryDesc> buffers = NRI_ALLOCATE_SCRATCH(m_Device, BindSparseBufferMemoryDesc, bindSparseMemoryDesc.bufferNum);

    for (uint32_t i = 0; i < bindSparseMemoryDesc.bufferNum; i++) {
        const BindSparseBufferMemoryDesc& bindingDesc = bindSparseMemoryDesc.buffers[i];
        NRI_RETURN_ON_FAILURE(&m_Device, bindingDesc.buffer, Result::INVALID_ARGUMENT, "'buffers[%u].buffer' is NULL", i);

        const BufferVal& bufferVal = *(BufferVal*)bindingDesc.buffer;
        const BufferDesc& bufferDesc = bufferVal.GetDesc();
        NRI_RETURN_ON_FAILURE(&m_Device, bufferDesc.usage & BufferUsageBits::SPARSE, Result::INVALID_ARGUMENT, "'buffers[%u].buffer' is not 'SPARSE'", i);
        NRI_RETURN_ON_FAILURE(&m_Device, bindingDesc.offset < bufferDesc.size, Result::INVALID_ARGUMENT, "'buffers[%u]' is out of bounds", i);

        const uint64_t size = bindingDesc.size == WHOLE_SIZE ? bufferDesc.size - bindingDesc.offset : bindingDesc.size;
        const uint64_t end = bindingDesc.offset + size;

        NRI_RETURN_ON_FAILURE(&m_Device, end <= bufferDesc.size, Result::INVALID_ARGUMENT, "'buffers[%u]' is out of bounds", i);
        NRI_RETURN_ON_FAILURE(&m_Device, ((bindingDesc.offset % SPARSE_TILE_SIZE) == 0) && (((size % SPARSE_TILE_SIZE) == 0) || (end == bufferDesc.size)), Result::INVALID_ARGUMENT,
            "'buffers[%u].offset' and 'size' must be multiples of 'SPARSE_TILE_SIZE'", i);

        // A tile can only be bound once per call
        for (uint32_t j = 0; j < i; j++) {
            const BindSparseBufferMemoryDesc& other = bindSparseMemoryDesc.buffers[j];

            if (other.buffer != bindingDesc.buffer)
                continue;

            const uint64_t otherSize = other.size == WHOLE_SIZE ? bufferDesc.size - other.offset : other.size;
            const bool isOverlapping = (other.offset < end) && (bindingDesc.offset < (other.offset + otherSize));
            NRI_RETURN_ON_FAILURE(&m_Device, !isOverlapping, Result::INVALID_ARGUMENT, "'buffers[%u]' overlaps 'buffers[%u]'", i, j);
        }

        if (bindingDesc.memory) {
            MemoryDesc memoryDesc = {};
            GetCoreInterfaceImpl().GetBufferMemoryDesc(*bufferVal.GetImpl(), MemoryLocation::DEVICE, memoryDesc);

            const uint64_t tileNum = bindingDesc.singleMemoryTile ? 1 : (size + SPARSE_TILE_SIZE - 1) / SPARSE_TILE_SIZE;
            Result result = ValidateTileMemory(*(MemoryVal*)bindingDesc.memory, memoryDesc.type, bindingDesc.memoryOffset, tileNum);

            if (result != Result::SUCCESS)
                return result;
        }

        buffers[i] = bindingDesc;
        buffers[i].buffer = NRI_GET_IMPL(Buffer, bindingDesc.buffer);
        buffers[i].memory = NRI_GET_IMPL(Memory, bindingDesc.memory);
    }
    bindSparseMemoryDescImpl.buffers = buffers;

    Scratch<BindSparseTextureMemoryDesc> textures = NRI_ALLOCATE_SCRATCH(m_Device, BindSparseTextureMemoryDesc, bindSparseMemoryDesc.textureNum);

    for (uint32_t i = 0; i < bindSparseMemoryDesc.textureNum; i++) {
        const BindSparseTextureMemoryDesc& bindingDesc = bindSparseMemoryDesc.textures[i];
        NRI_RETURN_ON_FAILURE(&m_Device, bindingDesc.texture, Result::INVALID_ARGUMENT, "'textures[%u].texture' is NULL", i);

        const TextureVal& textureVal = *(TextureVal*)bindingDesc.texture;
        const TextureDesc& textureDesc = textureVal.GetDesc();
        const TextureRegionDesc& region = bindingDesc.region;

        NRI_RETURN_ON_FAILURE(&m_Device, textureDesc.usage & TextureUsageBits::SPARSE, Result::INVALID_ARGUMENT, "'textures[%u].texture' is not 'SPARSE'", i);
        NRI_RETURN_ON_FAILURE(&m_Device, (region.mipOffset < textureDesc.mipNum) && (region.layerOffset < textureDesc.layerNum), Result::INVALID_ARGUMENT, "'textures[%u].region' is out of bounds", i);

        TextureSparseDesc textureSparseDesc = {};
        GetSparseInterfaceImpl().GetTextureSparseDesc(*textureVal.GetImpl(), textureSparseDesc);

        const bool isPacked = region.mipOffset >= textureSparseDesc.standardMipNum;
        NRI_RETURN_ON_FAILURE(&m_Device, !isPacked || !bindingDesc.singleMemoryTile || (textureSparseDesc.packedTileNum <= 1), Result::INVALID_ARGUMENT, "'textures[%u].singleMemoryTile' can't map packed mips in more than 1 tile", i);

        uint64_t tileNum = textureSparseDesc.packedTileNum;
        Dim_t x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;

        if (!isPacked) {
            const Dim_t mipWidth = GetDimension(deviceDesc.graphicsAPI, textureDesc, 0, region.mipOffset);
            const Dim_t mipHeight = GetDimension(deviceDesc.graphicsAPI, textureDesc, 1, region.mipOffset);
            const Dim_t mipDepth = GetDimension(deviceDesc.graphicsAPI, textureDesc, 2, region.mipOffset);

            NRI_RETURN_ON_FAILURE(&m_Device, (region.x < mipWidth) && (region.y < mipHeight) && (region.z < mipDepth), Result::INVALID_ARGUMENT, "'textures[%u].region' is out of bounds", i);

            const Dim_t width = region.width == WHOLE_SIZE ? mipWidth - region.x : region.width;
            const Dim_t height = region.height == WHOLE_SIZE ? mipHeight - region.y : region.height;
            const Dim_t depth = region.depth == WHOLE_SIZE ? mipDepth - region.z : region.depth;
            const Dim_t tileWidth = textureSparseDesc.tileWidth;
            const Dim_t tileHeight = textureSparseDesc.tileHeight;
            const Dim_t tileDepth = textureSparseDesc.tileDepth;

            NRI_RETURN_ON_FAILURE(&m_Device, ((region.x + width) <= mipWidth) && ((region.y + height) <= mipHeight) && ((region.z + depth) <= mipDepth), Result::INVALID_ARGUMENT, "'textures[%u].region' is out of bounds", i);
            NRI_RETURN_ON_FAILURE(&m_Device, (tileWidth != 0) && (tileHeight != 0) && (tileDepth != 0), Result::UNSUPPORTED, "'textures[%u].texture' has no tile shape", i);
            NRI_RETURN_ON_FAILURE(&m_Device, ((region.x % tileWidth) == 0) && ((region.y % tileHeight) == 0) && ((region.z % tileDepth) == 0), Result::INVALID_ARGUMENT,
                "'textures[%u].region' must start at a tile", i);
            NRI_RETURN_ON_FAILURE(&m_Device, (((width % tileWidth) == 0) || ((region.x + width) == mipWidth)) && (((height % tileHeight) == 0) || ((region.y + height) == mipHeight)) && (((depth % tileDepth) == 0) || ((region.z + depth) == mipDepth)), Result::INVALID_ARGUMENT,
                "'textures[%u].region' must end at a tile or at the edge of the mip", i);

            tileNum = (uint64_t)((width + tileWidth - 1) / tileWidth) * ((height + tileHeight - 1) / tileHeight) * ((depth + tileDepth - 1) / tileDepth);
            x0 = region.x;
            y0 = region.y;
            z0 = region.z;
            x1 = region.x + width;
            y1 = region.y + height;
            z1 = region.z + depth;
        }

        // A tile can only be bound once per call
        for (uint32_t j = 0; j < i; j++) {
            const BindSparseTextureMemoryDesc& other = bindSparseMemoryDesc.textures[j];

            if ((other.texture != bindingDesc.texture) || (other.region.layerOffset != region.layerOffset))
                continue;

            const bool isOtherPacked = other.region.mipOffset >= textureSparseDesc.standardMipNum;
            bool isOverlapping = isPacked && isOtherPacked;

            if (!isPacked && !isOtherPacked && (other.region.mipOffset == region.mipOffset)) {
                const Dim_t mipWidth = GetDimension(deviceDesc.graphicsAPI, textureDesc, 0, region.mipOffset);
                const Dim_t mipHeight = GetDimension(deviceDesc.graphicsAPI, textureDesc, 1, region.mipOffset);
                const Dim_t mipDepth = GetDimension(deviceDesc.graphicsAPI, textureDesc, 2, region.mipOffset);
                const Dim_t otherX1 = other.region.width == WHOLE_SIZE ? mipWidth : other.region.x + other.region.width;
                const Dim_t otherY1 = other.region.height == WHOLE_SIZE ? mipHeight : other.region.y + other.region.height;
                const Dim_t otherZ1 = other.region.depth == WHOLE_SIZE ? mipDepth : other.region.z + other.region.depth;

                isOverlapping = (other.region.x < x1) && (x0 < otherX1) && (other.region.y < y1) && (y0 < otherY1) && (other.region.z < z1) && (z0 < otherZ1);
            }

            NRI_RETURN_ON_FAILURE(&m_Device, !isOverlapping, Result::INVALID_ARGUMENT, "'textures[%u]' overlaps 'textures[%u]'", i, j);
        }

        if (bindingDesc.memory) {
            MemoryDesc memoryDesc = {};
            GetCoreInterfaceImpl().GetTextureMemoryDesc(*textureVal.GetImpl(), MemoryLocation::DEVICE, memoryDesc);

            Result result = ValidateTileMemory(*(MemoryVal*)bindingDesc.memory, memoryDesc.type, bindingDesc.memoryOffset, bindingDesc.singleMemoryTile ? 1 : tileNum);

            if (result != Result::SUCCESS)
                return result;
        }

        textures[i] = bindingDesc;
        textures[i].texture = NRI_GET_IMPL(Texture, bindingDesc.texture);
        textures[i].memory = NRI_GET_IMPL(Memory, bindingDesc.memory);
    }
    bindSparseMemoryDescImpl.textures = textures;

    Scratch<FenceSubmitDesc> signalFences = NRI_ALLOCATE_SCRATCH(m_Device, FenceSubmitDesc, bindSparseMemoryDesc.signalFenceNum);

    if (!ConvertFenceSubmits(m_Device, bindSparseMemoryDesc.signalFences, bindSparseMemoryDesc.signalFenceNum, signalFences))
        return Result::INVALID_ARGUMENT;
    bindSparseMemoryDescImpl.signalFences = signalFences;

    return GetSparseInterfaceImpl().QueueBindSparseMemory(*GetImpl(), bindSparseMemoryDescImpl);
}

NRI_INLINE Result QueueVal::ValidateTileMemory(const MemoryVal& memoryVal, MemoryType resourceMemoryType, uint64_t memoryOffset, uint64_t tileNum) {
    NRI_RETURN_ON_FAILURE(&m_Device, (memoryOffset % SPARSE_TILE_SIZE) == 0, Result::INVALID_ARGUMENT, "'memoryOffset' must be a multiple of 'SPARSE_TILE_SIZE'");
    NRI_RETURN_ON_FAILURE(&m_Device, (memoryVal.GetBaseOffset() % SPARSE_TILE_SIZE) == 0, Result::INVALID_ARGUMENT, "the native memory offset must be a multiple of 'SPARSE_TILE_SIZE'");

    if (memoryVal.IsWrapped())
        return Result::SUCCESS;

    NRI_RETURN_ON_FAILURE(&m_Device, (memoryOffset + tileNum * SPARSE_TILE_SIZE) <= memoryVal.GetSize(), Result::INVALID_ARGUMENT, "the tiles are out of memory bounds");
    NRI_RETURN_ON_FAILURE(&m_Device, memoryVal.GetMemoryLocation() == MemoryLocation::DEVICE, Result::INVALID_ARGUMENT, "the memory must be in 'DEVICE' memory");
    NRI_RETURN_ON_FAILURE(&m_Device, memoryVal.GetType() == resourceMemoryType, Result::INVALID_ARGUMENT, "the memory 'type' must match the resource (see 'GetBufferMemoryDesc' / 'GetTextureMemoryDesc')");
    NRI_RETURN_ON_FAILURE(&m_Device, (memoryVal.GetVmaAlignment() % SPARSE_TILE_SIZE) == 0, Result::INVALID_ARGUMENT, "the 'vma' alignment must be a multiple of 'SPARSE_TILE_SIZE'");

    return Result::SUCCESS;
}

NRI_INLINE Result QueueVal::WaitIdle() {
    return GetCoreInterfaceImpl().QueueWaitIdle(GetImpl());
}
