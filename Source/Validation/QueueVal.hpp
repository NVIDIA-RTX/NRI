// © 2021 NVIDIA Corporation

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

    auto queueSubmitDescImpl = queueSubmitDesc;

    Scratch<FenceSubmitDesc> waitFences = NRI_ALLOCATE_SCRATCH(m_Device, FenceSubmitDesc, queueSubmitDesc.waitFenceNum);
    for (uint32_t i = 0; i < queueSubmitDesc.waitFenceNum; i++) {
        waitFences[i] = queueSubmitDesc.waitFences[i];
        waitFences[i].fence = NRI_GET_IMPL(Fence, waitFences[i].fence);
    }
    queueSubmitDescImpl.waitFences = waitFences;

    Scratch<CommandBuffer*> commandBuffers = NRI_ALLOCATE_SCRATCH(m_Device, CommandBuffer*, queueSubmitDesc.commandBufferNum);
    for (uint32_t i = 0; i < queueSubmitDesc.commandBufferNum; i++)
        commandBuffers[i] = NRI_GET_IMPL(CommandBuffer, queueSubmitDesc.commandBuffers[i]);
    queueSubmitDescImpl.commandBuffers = commandBuffers;

    Scratch<FenceSubmitDesc> signalFences = NRI_ALLOCATE_SCRATCH(m_Device, FenceSubmitDesc, queueSubmitDesc.signalFenceNum);
    for (uint32_t i = 0; i < queueSubmitDesc.signalFenceNum; i++) {
        signalFences[i] = queueSubmitDesc.signalFences[i];
        signalFences[i].fence = NRI_GET_IMPL(Fence, signalFences[i].fence);
    }
    queueSubmitDescImpl.signalFences = signalFences;

    queueSubmitDescImpl.swapChain = NRI_GET_IMPL(SwapChain, queueSubmitDesc.swapChain);

    return GetCoreInterfaceImpl().QueueSubmit(*GetImpl(), queueSubmitDescImpl);
}

NRI_INLINE Result QueueVal::BindTiles(const BindTilesDesc& bindTilesDesc) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    const bool isQueueSupported = m_QueueType == QueueType::GRAPHICS
        || (m_QueueType == QueueType::COMPUTE && deviceDesc.features.bindTilesOnCompute)
        || (m_QueueType == QueueType::COPY && deviceDesc.features.bindTilesOnCopy);
    NRI_RETURN_ON_FAILURE(&m_Device, isQueueSupported, Result::UNSUPPORTED, "'QueueBindTiles' is not supported on this queue (see 'features.bindTilesOnCompute' and 'features.bindTilesOnCopy')");

    auto bindTilesDescImpl = bindTilesDesc;

    Scratch<FenceSubmitDesc> waitFences = NRI_ALLOCATE_SCRATCH(m_Device, FenceSubmitDesc, bindTilesDesc.waitFenceNum);

    for (uint32_t i = 0; i < bindTilesDesc.waitFenceNum; i++) {
        waitFences[i] = bindTilesDesc.waitFences[i];
        waitFences[i].fence = NRI_GET_IMPL(Fence, waitFences[i].fence);
    }
    bindTilesDescImpl.waitFences = waitFences;

    Scratch<BufferTileBindingDesc> buffers = NRI_ALLOCATE_SCRATCH(m_Device, BufferTileBindingDesc, bindTilesDesc.bufferNum);

    for (uint32_t i = 0; i < bindTilesDesc.bufferNum; i++) {
        const BufferTileBindingDesc& bufferTileBindingDesc = bindTilesDesc.buffers[i];
        NRI_RETURN_ON_FAILURE(&m_Device, bufferTileBindingDesc.buffer, Result::INVALID_ARGUMENT, "'buffers[%u].buffer' is NULL", i);

        const BufferVal& bufferVal = *(BufferVal*)bufferTileBindingDesc.buffer;
        const BufferDesc& bufferDesc = bufferVal.GetDesc();
        NRI_RETURN_ON_FAILURE(&m_Device, bufferDesc.usage & BufferUsageBits::TILED, Result::INVALID_ARGUMENT, "'buffers[%u].buffer' is not 'TILED'", i);
        NRI_RETURN_ON_FAILURE(&m_Device, bufferTileBindingDesc.offset < bufferDesc.size, Result::INVALID_ARGUMENT, "'buffers[%u]' is out of bounds", i);

        const uint64_t size = bufferTileBindingDesc.size == WHOLE_SIZE ? bufferDesc.size - bufferTileBindingDesc.offset : bufferTileBindingDesc.size;
        const uint64_t end = bufferTileBindingDesc.offset + size;

        NRI_RETURN_ON_FAILURE(&m_Device, end <= bufferDesc.size, Result::INVALID_ARGUMENT, "'buffers[%u]' is out of bounds", i);
        NRI_RETURN_ON_FAILURE(&m_Device, ((bufferTileBindingDesc.offset % TILE_SIZE) == 0) && (((size % TILE_SIZE) == 0) || (end == bufferDesc.size)), Result::INVALID_ARGUMENT,
            "'buffers[%u].offset' and 'size' must be multiples of 'TILE_SIZE'", i);

        // Not more than once per call
        for (uint32_t j = 0; j < i; j++) {
            const BufferTileBindingDesc& other = bindTilesDesc.buffers[j];
            const uint64_t otherSize = other.size == WHOLE_SIZE ? bufferDesc.size - other.offset : other.size;
            const bool isOverlapping = (other.buffer == bufferTileBindingDesc.buffer) && (other.offset < end) && (bufferTileBindingDesc.offset < (other.offset + otherSize));
            NRI_RETURN_ON_FAILURE(&m_Device, !isOverlapping, Result::INVALID_ARGUMENT, "'buffers[%u]' overlaps 'buffers[%u]'", i, j);
        }

        if (bufferTileBindingDesc.memory) {
            MemoryDesc memoryDesc = {};
            GetCoreInterfaceImpl().GetBufferMemoryDesc(*bufferVal.GetImpl(), MemoryLocation::DEVICE, memoryDesc);

            const uint64_t tileNum = bufferTileBindingDesc.singleMemoryTile ? 1 : (size + TILE_SIZE - 1) / TILE_SIZE;
            Result result = ValidateTileMemory(*(MemoryVal*)bufferTileBindingDesc.memory, memoryDesc.type, bufferTileBindingDesc.memoryOffset, tileNum);

            if (result != Result::SUCCESS)
                return result;
        }

        buffers[i] = bufferTileBindingDesc;
        buffers[i].buffer = NRI_GET_IMPL(Buffer, bufferTileBindingDesc.buffer);
        buffers[i].memory = NRI_GET_IMPL(Memory, bufferTileBindingDesc.memory);
    }
    bindTilesDescImpl.buffers = buffers;

    Scratch<TextureTileBindingDesc> textures = NRI_ALLOCATE_SCRATCH(m_Device, TextureTileBindingDesc, bindTilesDesc.textureNum);

    for (uint32_t i = 0; i < bindTilesDesc.textureNum; i++) {
        const TextureTileBindingDesc& textureTileBindingDesc = bindTilesDesc.textures[i];
        NRI_RETURN_ON_FAILURE(&m_Device, textureTileBindingDesc.texture, Result::INVALID_ARGUMENT, "'textures[%u].texture' is NULL", i);

        const TextureVal& textureVal = *(TextureVal*)textureTileBindingDesc.texture;
        const TextureDesc& textureDesc = textureVal.GetDesc();
        const TextureRegionDesc& region = textureTileBindingDesc.region;

        NRI_RETURN_ON_FAILURE(&m_Device, textureDesc.usage & TextureUsageBits::TILED, Result::INVALID_ARGUMENT, "'textures[%u].texture' is not 'TILED'", i);
        NRI_RETURN_ON_FAILURE(&m_Device, (region.mipOffset < textureDesc.mipNum) && (region.layerOffset < textureDesc.layerNum), Result::INVALID_ARGUMENT, "'textures[%u].region' is out of bounds", i);

        TextureTilingDesc textureTilingDesc = {};
        GetTilingInterfaceImpl().GetTextureTiling(*textureVal.GetImpl(), textureTilingDesc);

        const bool isPacked = region.mipOffset >= textureTilingDesc.standardMipNum;
        NRI_RETURN_ON_FAILURE(&m_Device, !isPacked || !textureTileBindingDesc.singleMemoryTile || (textureTilingDesc.packedTileNum <= 1), Result::INVALID_ARGUMENT, "'textures[%u].singleMemoryTile' can't map packed mips in more than 1 tile", i);

        uint64_t tileNum = textureTilingDesc.packedTileNum;
        Dim_t x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;

        if (!isPacked) {
            const Dim_t mipWidth = GetDimension(deviceDesc.graphicsAPI, textureDesc, 0, region.mipOffset);
            const Dim_t mipHeight = GetDimension(deviceDesc.graphicsAPI, textureDesc, 1, region.mipOffset);
            const Dim_t mipDepth = GetDimension(deviceDesc.graphicsAPI, textureDesc, 2, region.mipOffset);

            NRI_RETURN_ON_FAILURE(&m_Device, (region.x < mipWidth) && (region.y < mipHeight) && (region.z < mipDepth), Result::INVALID_ARGUMENT, "'textures[%u].region' is out of bounds", i);

            const Dim_t width = region.width == WHOLE_SIZE ? mipWidth - region.x : region.width;
            const Dim_t height = region.height == WHOLE_SIZE ? mipHeight - region.y : region.height;
            const Dim_t depth = region.depth == WHOLE_SIZE ? mipDepth - region.z : region.depth;
            const Dim_t tileWidth = textureTilingDesc.tileWidth;
            const Dim_t tileHeight = textureTilingDesc.tileHeight;
            const Dim_t tileDepth = textureTilingDesc.tileDepth;

            NRI_RETURN_ON_FAILURE(&m_Device, (region.x + width <= mipWidth) && (region.y + height <= mipHeight) && (region.z + depth <= mipDepth), Result::INVALID_ARGUMENT, "'textures[%u].region' is out of bounds", i);
            NRI_RETURN_ON_FAILURE(&m_Device, (tileWidth != 0) && (tileHeight != 0) && (tileDepth != 0), Result::UNSUPPORTED, "'textures[%u].texture' has no tile shape", i);
            NRI_RETURN_ON_FAILURE(&m_Device, ((region.x % tileWidth) == 0) && ((region.y % tileHeight) == 0) && ((region.z % tileDepth) == 0), Result::INVALID_ARGUMENT,
                "'textures[%u].region' must start at a tile", i);
            NRI_RETURN_ON_FAILURE(&m_Device, (((width % tileWidth) == 0) || (region.x + width == mipWidth)) && (((height % tileHeight) == 0) || (region.y + height == mipHeight)) && (((depth % tileDepth) == 0) || (region.z + depth == mipDepth)), Result::INVALID_ARGUMENT,
                "'textures[%u].region' must end at a tile or at the edge of the mip", i);

            tileNum = (uint64_t)((width + tileWidth - 1) / tileWidth) * ((height + tileHeight - 1) / tileHeight) * ((depth + tileDepth - 1) / tileDepth);
            x0 = region.x;
            y0 = region.y;
            z0 = region.z;
            x1 = region.x + width;
            y1 = region.y + height;
            z1 = region.z + depth;
        }

        // Not more than once per call
        for (uint32_t j = 0; j < i; j++) {
            const TextureTileBindingDesc& other = bindTilesDesc.textures[j];

            if ((other.texture != textureTileBindingDesc.texture) || (other.region.layerOffset != region.layerOffset))
                continue;

            const bool isOtherPacked = other.region.mipOffset >= textureTilingDesc.standardMipNum;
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

        if (textureTileBindingDesc.memory) {
            MemoryDesc memoryDesc = {};
            GetCoreInterfaceImpl().GetTextureMemoryDesc(*textureVal.GetImpl(), MemoryLocation::DEVICE, memoryDesc);

            Result result = ValidateTileMemory(*(MemoryVal*)textureTileBindingDesc.memory, memoryDesc.type, textureTileBindingDesc.memoryOffset, textureTileBindingDesc.singleMemoryTile ? 1 : tileNum);

            if (result != Result::SUCCESS)
                return result;
        }

        textures[i] = textureTileBindingDesc;
        textures[i].texture = NRI_GET_IMPL(Texture, textureTileBindingDesc.texture);
        textures[i].memory = NRI_GET_IMPL(Memory, textureTileBindingDesc.memory);
    }
    bindTilesDescImpl.textures = textures;

    Scratch<FenceSubmitDesc> signalFences = NRI_ALLOCATE_SCRATCH(m_Device, FenceSubmitDesc, bindTilesDesc.signalFenceNum);

    for (uint32_t i = 0; i < bindTilesDesc.signalFenceNum; i++) {
        signalFences[i] = bindTilesDesc.signalFences[i];
        signalFences[i].fence = NRI_GET_IMPL(Fence, signalFences[i].fence);
    }
    bindTilesDescImpl.signalFences = signalFences;

    return GetTilingInterfaceImpl().QueueBindTiles(*GetImpl(), bindTilesDescImpl);
}

NRI_INLINE Result QueueVal::ValidateTileMemory(const MemoryVal& memoryVal, MemoryType resourceMemoryType, uint64_t memoryOffset, uint64_t tileNum) {
    NRI_RETURN_ON_FAILURE(&m_Device, (memoryOffset % TILE_SIZE) == 0, Result::INVALID_ARGUMENT, "'memoryOffset' must be a multiple of 'TILE_SIZE'");

    NRI_RETURN_ON_FAILURE(&m_Device, (memoryVal.GetBaseOffset() % TILE_SIZE) == 0, Result::INVALID_ARGUMENT, "the memory starts at an offset that is not a multiple of 'TILE_SIZE'");

    if (memoryVal.IsWrapped())
        return Result::SUCCESS;

    NRI_RETURN_ON_FAILURE(&m_Device, (memoryOffset + tileNum * TILE_SIZE) <= memoryVal.GetSize(), Result::INVALID_ARGUMENT, "the tiles are out of memory bounds");
    NRI_RETURN_ON_FAILURE(&m_Device, memoryVal.GetMemoryLocation() == MemoryLocation::DEVICE, Result::INVALID_ARGUMENT, "the memory must be in 'DEVICE' memory");
    NRI_RETURN_ON_FAILURE(&m_Device, memoryVal.GetType() == resourceMemoryType, Result::INVALID_ARGUMENT, "the memory 'type' must be the resource's (see 'GetBufferMemoryDesc' / 'GetTextureMemoryDesc')");
    NRI_RETURN_ON_FAILURE(&m_Device, (memoryVal.GetVmaAlignment() % TILE_SIZE) == 0, Result::INVALID_ARGUMENT, "the memory comes from 'vma' with an alignment that is not a multiple of 'TILE_SIZE'");

    return Result::SUCCESS;
}

NRI_INLINE Result QueueVal::WaitIdle() {
    return GetCoreInterfaceImpl().QueueWaitIdle(GetImpl());
}
