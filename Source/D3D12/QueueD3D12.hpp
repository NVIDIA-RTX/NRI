// © 2021 NVIDIA Corporation

static inline void UpdateTileMappings(ID3D12CommandQueue* queue, ID3D12Resource* resource, const D3D12_TILED_RESOURCE_COORDINATE& coordinate, const D3D12_TILE_REGION_SIZE& regionSize, const MemoryD3D12* memory, uint64_t memoryOffset, bool singleMemoryTile) {
    D3D12_TILE_RANGE_FLAGS rangeFlags = D3D12_TILE_RANGE_FLAG_NULL;

    if (memory)
        rangeFlags = singleMemoryTile ? D3D12_TILE_RANGE_FLAG_REUSE_SINGLE_TILE : D3D12_TILE_RANGE_FLAG_NONE;

    UINT heapRangeStartOffset = memory ? (UINT)((memory->GetOffset() + memoryOffset) / TILE_SIZE) : 0;
    UINT rangeTileCount = regionSize.NumTiles;
    ID3D12Heap* heap = memory ? (ID3D12Heap*)*memory : nullptr;
    NRI_CHECK(!memory || (heap && ((memory->GetOffset() + memoryOffset) % TILE_SIZE) == 0), "Tiles need memory with a heap and a tile-aligned offset");

    queue->UpdateTileMappings(resource, 1, &coordinate, &regionSize, heap, 1, &rangeFlags, &heapRangeStartOffset, &rangeTileCount, D3D12_TILE_MAPPING_FLAG_NONE);
}

Result QueueD3D12::Create(QueueType queueType, float priority) {
    D3D12_COMMAND_QUEUE_DESC queueDesc = {};
    queueDesc.Priority = priority > 0.0f ? D3D12_COMMAND_QUEUE_PRIORITY_HIGH : D3D12_COMMAND_QUEUE_PRIORITY_NORMAL; // TODO: check priority support
    queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
    queueDesc.NodeMask = NODE_MASK;
    queueDesc.Type = GetCommandListType(queueType);

    HRESULT hr = m_Device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_Queue));
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device::CreateQueue");

    m_CommandListType = queueDesc.Type;

    return Result::SUCCESS;
}

Result QueueD3D12::Create(ID3D12CommandQueue* queue) {
    if (!queue)
        return Result::INVALID_ARGUMENT;

    const D3D12_COMMAND_QUEUE_DESC& queueDesc = queue->GetDesc();

    m_Queue = queue;
    m_CommandListType = queueDesc.Type;

    return Result::SUCCESS;
}

NRI_INLINE void QueueD3D12::BeginAnnotation(const char* name, uint32_t bgra) {
    if (m_Device.HasPix())
        m_Device.GetPix().BeginEventOnQueue(m_Queue, bgra, name);
    else
        PIXBeginEvent(m_Queue, bgra, name);
}

NRI_INLINE void QueueD3D12::EndAnnotation() {
    if (m_Device.HasPix())
        m_Device.GetPix().EndEventOnQueue(m_Queue);
    else
        PIXEndEvent(m_Queue);
}

NRI_INLINE void QueueD3D12::Annotation(const char* name, uint32_t bgra) {
    if (m_Device.HasPix())
        m_Device.GetPix().SetMarkerOnQueue(m_Queue, bgra, name);
    else
        PIXSetMarker(m_Queue, bgra, name);
}

NRI_INLINE void QueueD3D12::GetCalibratedTimestamps(uint64_t& timestampGPU, uint64_t& timestampCPU) {
    HRESULT hr = m_Queue->GetClockCalibration(&timestampGPU, &timestampCPU);
    NRI_RETURN_VOID_ON_BAD_HRESULT(&m_Device, hr, "GetClockCalibration");
}

NRI_INLINE Result QueueD3D12::Submit(const QueueSubmitDesc& queueSubmitDesc) {
    for (uint32_t i = 0; i < queueSubmitDesc.waitFenceNum; i++) {
        const FenceSubmitDesc& fenceSubmitDesc = queueSubmitDesc.waitFences[i];
        FenceD3D12* fence = (FenceD3D12*)fenceSubmitDesc.fence;
        fence->QueueWait(*this, fenceSubmitDesc.value);
    }

    if (queueSubmitDesc.commandBufferNum) {
        Scratch<ID3D12CommandList*> commandLists = NRI_ALLOCATE_SCRATCH(m_Device, ID3D12CommandList*, queueSubmitDesc.commandBufferNum);
        for (uint32_t j = 0; j < queueSubmitDesc.commandBufferNum; j++)
            commandLists[j] = *(CommandBufferD3D12*)queueSubmitDesc.commandBuffers[j];

        m_Queue->ExecuteCommandLists(queueSubmitDesc.commandBufferNum, commandLists);
    }

    for (uint32_t i = 0; i < queueSubmitDesc.signalFenceNum; i++) {
        const FenceSubmitDesc& fenceSubmitDesc = queueSubmitDesc.signalFences[i];
        FenceD3D12* fence = (FenceD3D12*)fenceSubmitDesc.fence;
        fence->QueueSignal(*this, fenceSubmitDesc.value);
    }

    // Is device lost?
    HRESULT hr = m_Device->GetDeviceRemovedReason() == S_OK ? S_OK : DXGI_ERROR_DEVICE_REMOVED;
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "Submit");

    return Result::SUCCESS;
}

NRI_INLINE Result QueueD3D12::BindTiles(const BindTilesDesc& bindTilesDesc) {
    for (uint32_t i = 0; i < bindTilesDesc.waitFenceNum; i++) {
        const FenceSubmitDesc& fenceSubmitDesc = bindTilesDesc.waitFences[i];
        FenceD3D12* fence = (FenceD3D12*)fenceSubmitDesc.fence;
        fence->QueueWait(*this, fenceSubmitDesc.value);
    }

    for (uint32_t i = 0; i < bindTilesDesc.bufferNum; i++) {
        const BufferTileBindingDesc& bufferTileBindingDesc = bindTilesDesc.buffers[i];
        const BufferD3D12& buffer = *(BufferD3D12*)bufferTileBindingDesc.buffer;

        D3D12_TILED_RESOURCE_COORDINATE coordinate = {};
        coordinate.X = (UINT)(bufferTileBindingDesc.offset / TILE_SIZE);

        const uint64_t size = bufferTileBindingDesc.size == WHOLE_SIZE ? buffer.GetDesc().size - bufferTileBindingDesc.offset : bufferTileBindingDesc.size;

        D3D12_TILE_REGION_SIZE regionSize = {};
        regionSize.NumTiles = (UINT)((size + TILE_SIZE - 1) / TILE_SIZE);

        UpdateTileMappings(m_Queue, buffer, coordinate, regionSize, (MemoryD3D12*)bufferTileBindingDesc.memory, bufferTileBindingDesc.memoryOffset, bufferTileBindingDesc.singleMemoryTile);
    }

    for (uint32_t i = 0; i < bindTilesDesc.textureNum; i++) {
        const TextureTileBindingDesc& textureTileBindingDesc = bindTilesDesc.textures[i];
        const TextureRegionDesc& region = textureTileBindingDesc.region;
        const TextureD3D12& texture = *(TextureD3D12*)textureTileBindingDesc.texture;

        const TextureTilingDesc& textureTilingDesc = texture.GetTilingDesc();

        D3D12_TILED_RESOURCE_COORDINATE coordinate = {};
        D3D12_TILE_REGION_SIZE regionSize = {};

        if (region.mipOffset >= textureTilingDesc.standardMipNum) {
            // Any packed mip addresses the packed tiles
            coordinate.Subresource = textureTilingDesc.standardMipNum + region.layerOffset * texture.GetDesc().mipNum;
            regionSize.NumTiles = textureTilingDesc.packedTileNum;
        } else {
            Dim_t width = region.width == WHOLE_SIZE ? texture.GetSize(0, region.mipOffset) - region.x : region.width;
            Dim_t height = region.height == WHOLE_SIZE ? texture.GetSize(1, region.mipOffset) - region.y : region.height;
            Dim_t depth = region.depth == WHOLE_SIZE ? texture.GetSize(2, region.mipOffset) - region.z : region.depth;

            coordinate.X = region.x / textureTilingDesc.tileWidth;
            coordinate.Y = region.y / textureTilingDesc.tileHeight;
            coordinate.Z = region.z / textureTilingDesc.tileDepth;
            coordinate.Subresource = region.mipOffset + region.layerOffset * texture.GetDesc().mipNum;

            regionSize.UseBox = TRUE;
            regionSize.Width = (width + textureTilingDesc.tileWidth - 1) / textureTilingDesc.tileWidth;
            regionSize.Height = (UINT16)((height + textureTilingDesc.tileHeight - 1) / textureTilingDesc.tileHeight);
            regionSize.Depth = (UINT16)((depth + textureTilingDesc.tileDepth - 1) / textureTilingDesc.tileDepth);
            regionSize.NumTiles = regionSize.Width * regionSize.Height * regionSize.Depth;
        }

        UpdateTileMappings(m_Queue, texture, coordinate, regionSize, (MemoryD3D12*)textureTileBindingDesc.memory, textureTileBindingDesc.memoryOffset, textureTileBindingDesc.singleMemoryTile);
    }

    for (uint32_t i = 0; i < bindTilesDesc.signalFenceNum; i++) {
        const FenceSubmitDesc& fenceSubmitDesc = bindTilesDesc.signalFences[i];
        FenceD3D12* fence = (FenceD3D12*)fenceSubmitDesc.fence;
        fence->QueueSignal(*this, fenceSubmitDesc.value);
    }

    // Is device lost?
    HRESULT hr = m_Device->GetDeviceRemovedReason() == S_OK ? S_OK : DXGI_ERROR_DEVICE_REMOVED;
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "BindTiles");

    return Result::SUCCESS;
}

NRI_INLINE Result QueueD3D12::WaitIdle() {
    FenceD3D12* fence = nullptr;
    FenceDesc fenceDesc = {};
    Result result = m_Device.CreateImplementation<FenceD3D12>(fence, fenceDesc);
    if (result == Result::SUCCESS) {
        fence->QueueSignal(*this, 1);
        result = fence->Wait(1);

        Destroy(fence);
    }

    return result;
}
