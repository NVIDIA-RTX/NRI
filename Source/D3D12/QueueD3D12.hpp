// © 2021 NVIDIA Corporation

static inline void SetTileRange(const MemoryD3D12* memory, uint64_t memoryOffset, bool singleMemoryTile, UINT tileNum, D3D12_TILE_RANGE_FLAGS& rangeFlags, UINT& heapRangeStartOffset, UINT& rangeTileCount) {
    NRI_CHECK(!memory || ((ID3D12Heap*)*memory && ((memory->GetOffset() + memoryOffset) % SPARSE_TILE_SIZE) == 0), "Tiles need memory with a heap and a tile-aligned offset");

    rangeFlags = D3D12_TILE_RANGE_FLAG_NULL;
    heapRangeStartOffset = 0;
    rangeTileCount = tileNum;

    if (memory) {
        rangeFlags = singleMemoryTile ? D3D12_TILE_RANGE_FLAG_REUSE_SINGLE_TILE : D3D12_TILE_RANGE_FLAG_NONE;
        heapRangeStartOffset = (UINT)((memory->GetOffset() + memoryOffset) / SPARSE_TILE_SIZE);
    }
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

NRI_INLINE Result QueueD3D12::BindSparseMemory(const BindSparseMemoryDesc& bindSparseMemoryDesc) {
    for (uint32_t i = 0; i < bindSparseMemoryDesc.waitFenceNum; i++) {
        const FenceSubmitDesc& fenceSubmitDesc = bindSparseMemoryDesc.waitFences[i];
        FenceD3D12* fence = (FenceD3D12*)fenceSubmitDesc.fence;
        fence->QueueWait(*this, fenceSubmitDesc.value);
    }

    // Group consecutive bindings of the same resource and memory to reduce "UpdateTileMappings" calls
    const uint32_t bindingNum = std::max(bindSparseMemoryDesc.bufferNum, bindSparseMemoryDesc.textureNum);
    Scratch<D3D12_TILED_RESOURCE_COORDINATE> coordinates = NRI_ALLOCATE_SCRATCH(m_Device, D3D12_TILED_RESOURCE_COORDINATE, bindingNum);
    Scratch<D3D12_TILE_REGION_SIZE> regionSizes = NRI_ALLOCATE_SCRATCH(m_Device, D3D12_TILE_REGION_SIZE, bindingNum);
    Scratch<D3D12_TILE_RANGE_FLAGS> rangeFlags = NRI_ALLOCATE_SCRATCH(m_Device, D3D12_TILE_RANGE_FLAGS, bindingNum);
    Scratch<UINT> heapRangeStartOffsets = NRI_ALLOCATE_SCRATCH(m_Device, UINT, bindingNum);
    Scratch<UINT> rangeTileCounts = NRI_ALLOCATE_SCRATCH(m_Device, UINT, bindingNum);

    uint32_t runNum = 0;

    for (uint32_t i = 0; i < bindSparseMemoryDesc.bufferNum; i++) {
        const BindSparseBufferMemoryDesc& bindingDesc = bindSparseMemoryDesc.buffers[i];
        const BufferD3D12& buffer = *(BufferD3D12*)bindingDesc.buffer;

        D3D12_TILED_RESOURCE_COORDINATE& coordinate = coordinates[runNum];
        coordinate = {};
        coordinate.X = (UINT)(bindingDesc.offset / SPARSE_TILE_SIZE);

        const uint64_t size = bindingDesc.size == WHOLE_SIZE ? buffer.GetDesc().size - bindingDesc.offset : bindingDesc.size;

        D3D12_TILE_REGION_SIZE& regionSize = regionSizes[runNum];
        regionSize = {};
        regionSize.NumTiles = (UINT)((size + SPARSE_TILE_SIZE - 1) / SPARSE_TILE_SIZE);

        const MemoryD3D12* memory = (MemoryD3D12*)bindingDesc.memory;
        SetTileRange(memory, bindingDesc.memoryOffset, bindingDesc.singleMemoryTile, regionSize.NumTiles, rangeFlags[runNum], heapRangeStartOffsets[runNum], rangeTileCounts[runNum]);
        runNum++;

        const BindSparseBufferMemoryDesc* next = i + 1 < bindSparseMemoryDesc.bufferNum ? &bindSparseMemoryDesc.buffers[i + 1] : nullptr;

        if (!next || next->buffer != bindingDesc.buffer || next->memory != bindingDesc.memory) {
            ID3D12Heap* heap = memory ? (ID3D12Heap*)*memory : nullptr;
            m_Queue->UpdateTileMappings(buffer, runNum, coordinates, regionSizes, heap, runNum, rangeFlags, heapRangeStartOffsets, rangeTileCounts, D3D12_TILE_MAPPING_FLAG_NONE);

            runNum = 0;
        }
    }

    for (uint32_t i = 0; i < bindSparseMemoryDesc.textureNum; i++) {
        const BindSparseTextureMemoryDesc& bindingDesc = bindSparseMemoryDesc.textures[i];
        const TextureRegionDesc& region = bindingDesc.region;
        const TextureD3D12& texture = *(TextureD3D12*)bindingDesc.texture;

        const TextureSparseDesc& textureSparseDesc = texture.GetSparseDesc();

        D3D12_TILED_RESOURCE_COORDINATE& coordinate = coordinates[runNum];
        coordinate = {};

        D3D12_TILE_REGION_SIZE& regionSize = regionSizes[runNum];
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

            regionSize.UseBox = TRUE;
            regionSize.Width = (width + textureSparseDesc.tileWidth - 1) / textureSparseDesc.tileWidth;
            regionSize.Height = (UINT16)((height + textureSparseDesc.tileHeight - 1) / textureSparseDesc.tileHeight);
            regionSize.Depth = (UINT16)((depth + textureSparseDesc.tileDepth - 1) / textureSparseDesc.tileDepth);
            regionSize.NumTiles = regionSize.Width * regionSize.Height * regionSize.Depth;
        }

        const MemoryD3D12* memory = (MemoryD3D12*)bindingDesc.memory;
        SetTileRange(memory, bindingDesc.memoryOffset, bindingDesc.singleMemoryTile, regionSize.NumTiles, rangeFlags[runNum], heapRangeStartOffsets[runNum], rangeTileCounts[runNum]);
        runNum++;

        const BindSparseTextureMemoryDesc* next = i + 1 < bindSparseMemoryDesc.textureNum ? &bindSparseMemoryDesc.textures[i + 1] : nullptr;

        if (!next || next->texture != bindingDesc.texture || next->memory != bindingDesc.memory) {
            ID3D12Heap* heap = memory ? (ID3D12Heap*)*memory : nullptr;
            m_Queue->UpdateTileMappings(texture, runNum, coordinates, regionSizes, heap, runNum, rangeFlags, heapRangeStartOffsets, rangeTileCounts, D3D12_TILE_MAPPING_FLAG_NONE);

            runNum = 0;
        }
    }

    for (uint32_t i = 0; i < bindSparseMemoryDesc.signalFenceNum; i++) {
        const FenceSubmitDesc& fenceSubmitDesc = bindSparseMemoryDesc.signalFences[i];
        FenceD3D12* fence = (FenceD3D12*)fenceSubmitDesc.fence;
        fence->QueueSignal(*this, fenceSubmitDesc.value);
    }

    // Check for device loss
    HRESULT hr = m_Device->GetDeviceRemovedReason() == S_OK ? S_OK : DXGI_ERROR_DEVICE_REMOVED;
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "BindSparseMemory");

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
