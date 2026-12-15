// © 2021 NVIDIA Corporation

static inline void SetTileRange(const MemoryD3D11* memory, uint64_t memoryOffset, bool singleMemoryTile, UINT tileNum, UINT& rangeFlags, UINT& poolRangeStartOffset, UINT& rangeTileCount) {
    rangeFlags = D3D11_TILE_RANGE_NULL;
    poolRangeStartOffset = 0;
    rangeTileCount = tileNum;

    if (memory) {
        rangeFlags = singleMemoryTile ? D3D11_TILE_RANGE_REUSE_SINGLE_TILE : 0;
        poolRangeStartOffset = (UINT)((memory->GetSparseOffset() + memoryOffset) / SPARSE_TILE_SIZE);
    }
}

NRI_INLINE Result QueueD3D11::Submit(const QueueSubmitDesc& queueSubmitDesc) {
    MultiThreadProtection multiThreadProtection(m_Device);

    for (uint32_t i = 0; i < queueSubmitDesc.waitFenceNum; i++) {
        const FenceSubmitDesc& fenceSubmitDesc = queueSubmitDesc.waitFences[i];
        FenceD3D11* fence = (FenceD3D11*)fenceSubmitDesc.fence;
        fence->QueueWait(fenceSubmitDesc.value);
    }

    for (uint32_t i = 0; i < queueSubmitDesc.commandBufferNum; i++) {
        CommandBufferBase* commandBuffer = (CommandBufferBase*)queueSubmitDesc.commandBuffers[i];
        commandBuffer->Submit();
    }

    for (uint32_t i = 0; i < queueSubmitDesc.signalFenceNum; i++) {
        const FenceSubmitDesc& fenceSubmitDesc = queueSubmitDesc.signalFences[i];
        FenceD3D11* fence = (FenceD3D11*)fenceSubmitDesc.fence;
        fence->QueueSignal(fenceSubmitDesc.value);
    }

    return Result::SUCCESS;
}

NRI_INLINE Result QueueD3D11::BindSparseMemory(const BindSparseMemoryDesc& bindSparseMemoryDesc) {
    MultiThreadProtection multiThreadProtection(m_Device);
    ID3D11DeviceContextBest* context = m_Device.GetImmediateContext();

    for (uint32_t i = 0; i < bindSparseMemoryDesc.waitFenceNum; i++) {
        const FenceSubmitDesc& fenceSubmitDesc = bindSparseMemoryDesc.waitFences[i];
        FenceD3D11* fence = (FenceD3D11*)fenceSubmitDesc.fence;
        fence->QueueWait(fenceSubmitDesc.value);
    }

    // The shared pool lets consecutive bindings of one resource use one native call
    const uint32_t bindingNum = std::max(bindSparseMemoryDesc.bufferNum, bindSparseMemoryDesc.textureNum);
    Scratch<D3D11_TILED_RESOURCE_COORDINATE> coordinates = NRI_ALLOCATE_SCRATCH(m_Device, D3D11_TILED_RESOURCE_COORDINATE, bindingNum);
    Scratch<D3D11_TILE_REGION_SIZE> regionSizes = NRI_ALLOCATE_SCRATCH(m_Device, D3D11_TILE_REGION_SIZE, bindingNum);
    Scratch<UINT> rangeFlags = NRI_ALLOCATE_SCRATCH(m_Device, UINT, bindingNum);
    Scratch<UINT> poolRangeStartOffsets = NRI_ALLOCATE_SCRATCH(m_Device, UINT, bindingNum);
    Scratch<UINT> rangeTileCounts = NRI_ALLOCATE_SCRATCH(m_Device, UINT, bindingNum);

    uint32_t runNum = 0;

    for (uint32_t i = 0; i < bindSparseMemoryDesc.bufferNum; i++) {
        const BindSparseBufferMemoryDesc& bindingDesc = bindSparseMemoryDesc.buffers[i];
        const BufferD3D11& buffer = *(BufferD3D11*)bindingDesc.buffer;

        D3D11_TILED_RESOURCE_COORDINATE& coordinate = coordinates[runNum];
        coordinate = {};
        coordinate.X = (UINT)(bindingDesc.offset / SPARSE_TILE_SIZE);

        const uint64_t size = bindingDesc.size == WHOLE_SIZE ? buffer.GetDesc().size - bindingDesc.offset : bindingDesc.size;

        D3D11_TILE_REGION_SIZE& regionSize = regionSizes[runNum];
        regionSize = {};
        regionSize.NumTiles = (UINT)((size + SPARSE_TILE_SIZE - 1) / SPARSE_TILE_SIZE);

        const MemoryD3D11* memory = (MemoryD3D11*)bindingDesc.memory;
        SetTileRange(memory, bindingDesc.memoryOffset, bindingDesc.singleMemoryTile, regionSize.NumTiles, rangeFlags[runNum], poolRangeStartOffsets[runNum], rangeTileCounts[runNum]);
        runNum++;

        const BindSparseBufferMemoryDesc* next = i + 1 < bindSparseMemoryDesc.bufferNum ? &bindSparseMemoryDesc.buffers[i + 1] : nullptr;

        if (!next || next->buffer != bindingDesc.buffer) {
            HRESULT hr = context->UpdateTileMappings(buffer, runNum, coordinates, regionSizes, m_Device.GetSparseTilePool(), runNum, rangeFlags, poolRangeStartOffsets, rangeTileCounts, 0);
            NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D11DeviceContext2::UpdateTileMappings");

            runNum = 0;
        }
    }

    for (uint32_t i = 0; i < bindSparseMemoryDesc.textureNum; i++) {
        const BindSparseTextureMemoryDesc& bindingDesc = bindSparseMemoryDesc.textures[i];
        const TextureRegionDesc& region = bindingDesc.region;
        const TextureD3D11& texture = *(TextureD3D11*)bindingDesc.texture;

        const TextureSparseDesc& textureSparseDesc = texture.GetSparseDesc();

        D3D11_TILED_RESOURCE_COORDINATE& coordinate = coordinates[runNum];
        coordinate = {};

        D3D11_TILE_REGION_SIZE& regionSize = regionSizes[runNum];
        regionSize = {};

        if (region.mipOffset >= textureSparseDesc.standardMipNum) {
            // Bind all packed mips of the layer together
            coordinate.Subresource = textureSparseDesc.standardMipNum + region.layerOffset * texture.GetDesc().mipNum;
            regionSize.NumTiles = textureSparseDesc.packedTileNum;
        } else {
            Dim_t width = region.width == WHOLE_SIZE ? texture.GetSize(0, region.mipOffset) - region.x : region.width;
            Dim_t height = region.height == WHOLE_SIZE ? texture.GetSize(1, region.mipOffset) - region.y : region.height;
            Dim_t depth = region.depth == WHOLE_SIZE ? texture.GetSize(2, region.mipOffset) - region.z : region.depth;

            coordinate.X = region.x / textureSparseDesc.tileWidth;
            coordinate.Y = region.y / textureSparseDesc.tileHeight;
            coordinate.Z = region.z / textureSparseDesc.tileDepth;
            coordinate.Subresource = region.mipOffset + region.layerOffset * texture.GetDesc().mipNum;

            regionSize.bUseBox = TRUE;
            regionSize.Width = (width + textureSparseDesc.tileWidth - 1) / textureSparseDesc.tileWidth;
            regionSize.Height = (UINT16)((height + textureSparseDesc.tileHeight - 1) / textureSparseDesc.tileHeight);
            regionSize.Depth = (UINT16)((depth + textureSparseDesc.tileDepth - 1) / textureSparseDesc.tileDepth);
            regionSize.NumTiles = regionSize.Width * regionSize.Height * regionSize.Depth;
        }

        const MemoryD3D11* memory = (MemoryD3D11*)bindingDesc.memory;
        SetTileRange(memory, bindingDesc.memoryOffset, bindingDesc.singleMemoryTile, regionSize.NumTiles, rangeFlags[runNum], poolRangeStartOffsets[runNum], rangeTileCounts[runNum]);
        runNum++;

        const BindSparseTextureMemoryDesc* next = i + 1 < bindSparseMemoryDesc.textureNum ? &bindSparseMemoryDesc.textures[i + 1] : nullptr;

        if (!next || next->texture != bindingDesc.texture) {
            HRESULT hr = context->UpdateTileMappings(texture, runNum, coordinates, regionSizes, m_Device.GetSparseTilePool(), runNum, rangeFlags, poolRangeStartOffsets, rangeTileCounts, 0);
            NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D11DeviceContext2::UpdateTileMappings");

            runNum = 0;
        }
    }

    for (uint32_t i = 0; i < bindSparseMemoryDesc.signalFenceNum; i++) {
        const FenceSubmitDesc& fenceSubmitDesc = bindSparseMemoryDesc.signalFences[i];
        FenceD3D11* fence = (FenceD3D11*)fenceSubmitDesc.fence;
        fence->QueueSignal(fenceSubmitDesc.value);
    }

    // Check for device loss
    HRESULT hr = m_Device->GetDeviceRemovedReason() == S_OK ? S_OK : DXGI_ERROR_DEVICE_REMOVED;
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "BindSparseMemory");

    return Result::SUCCESS;
}

NRI_INLINE Result QueueD3D11::WaitIdle() {
    FenceD3D11* fence = nullptr;
    Result result = m_Device.CreateImplementation<FenceD3D11>(fence, 0);
    if (result == Result::SUCCESS) {
        fence->QueueSignal(1);
        fence->Wait(1);

        Destroy(fence);
    }

    return result;
}
