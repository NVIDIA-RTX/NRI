// © 2026 NVIDIA Corporation

#if NRI_ENABLE_LOADER_EXTENSION

// Built-in decompression can be moved to the CPU only for the whole process before the first usage of DirectStorage. A custom format is not limited by this
constexpr DSTORAGE_COMPRESSION_FORMAT LOADER_CUSTOM_GDEFLATE = (DSTORAGE_COMPRESSION_FORMAT)0xFB; // other custom formats can be used by the application

static inline DSTORAGE_PRIORITY GetLoaderPriority(LoaderPriority priority) {
    switch (priority) {
        case LoaderPriority::LOW:
            return DSTORAGE_PRIORITY_LOW;
        case LoaderPriority::HIGH:
            return DSTORAGE_PRIORITY_HIGH;
        case LoaderPriority::REALTIME:
            return DSTORAGE_PRIORITY_REALTIME;
        default:
            return DSTORAGE_PRIORITY_NORMAL;
    }
}

// If there are no queues, DirectStorage releases its decompression resources with the factory and in "SetStagingBufferSize" (not in "Close"), but doesn't wait for their initialization on the GPU.
// A decompression request can be completed only after it.
// Other loaders must not exist: their requests can occupy the process-wide staging buffer until "UpdateLoader" or "DecompressLoaderRequest"
static inline void WaitForDecompressionInitialization(DeviceD3D12& device) {
    if (FAILED(device->GetDeviceRemovedReason()))
        return;

    D3D12_HEAP_PROPERTIES heapProps = {};
    heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_RESOURCE_DESC bufferDesc = {};
    bufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bufferDesc.Width = LOADER_ZEROS_SIZE;
    bufferDesc.Height = 1;
    bufferDesc.DepthOrArraySize = 1;
    bufferDesc.MipLevels = 1;
    bufferDesc.SampleDesc.Count = 1;
    bufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    ComPtr<ID3D12Resource> buffer;
    HRESULT hr = device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&buffer));
    NRI_RETURN_VOID_ON_BAD_HRESULT(&device, hr, "ID3D12Device::CreateCommittedResource");

    ComPtr<ID3D12Fence> fence;
    hr = device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence));
    NRI_RETURN_VOID_ON_BAD_HRESULT(&device, hr, "ID3D12Device::CreateFence");

    DSTORAGE_QUEUE_DESC queueDesc = {};
    queueDesc.SourceType = DSTORAGE_REQUEST_SOURCE_MEMORY;
    queueDesc.Capacity = DSTORAGE_MIN_QUEUE_CAPACITY;
    queueDesc.Priority = DSTORAGE_PRIORITY_NORMAL;
    queueDesc.Device = device.GetNativeObject();

    ComPtr<IDStorageQueue2> queue;
    hr = device.GetDirectStorageFactory()->CreateQueue(&queueDesc, IID_PPV_ARGS(&queue));
    NRI_RETURN_VOID_ON_BAD_HRESULT(&device, hr, "IDStorageFactory::CreateQueue");

    // Nothing to wait for without decompression on the GPU. Also the request never completes, if the application has disabled built-in decompression on the CPU too
    constexpr uint32_t gpuBits = DSTORAGE_COMPRESSION_SUPPORT_GPU_OPTIMIZED | DSTORAGE_COMPRESSION_SUPPORT_GPU_FALLBACK;
    if (!(queue->GetCompressionSupport(DSTORAGE_COMPRESSION_FORMAT_GDEFLATE) & gpuBits)) {
        queue->Close();

        return;
    }

    DSTORAGE_REQUEST request = {};
    request.Options.CompressionFormat = DSTORAGE_COMPRESSION_FORMAT_GDEFLATE;
    request.Options.SourceType = DSTORAGE_REQUEST_SOURCE_MEMORY;
    request.Options.DestinationType = DSTORAGE_REQUEST_DESTINATION_BUFFER;
    request.Source.Memory.Source = LOADER_COMPRESSED_ZEROS.data();
    request.Source.Memory.Size = sizeof(LOADER_COMPRESSED_ZEROS);
    request.Destination.Buffer.Resource = buffer;
    request.Destination.Buffer.Size = LOADER_ZEROS_SIZE;
    request.UncompressedSize = LOADER_ZEROS_SIZE;

    queue->EnqueueRequest(&request);
    queue->EnqueueSignal(fence, 1);
    queue->Submit();

    fence->SetEventOnCompletion(1, nullptr); // "nullptr" means waiting

    queue->Close();
}

Result LoaderFileD3D12::Create(const char* path) {
    Result result = m_Device.CreateDirectStorageFactory();
    if (result != Result::SUCCESS)
        return result;

    size_t length = strlen(path) + 1;
    Scratch<wchar_t> pathW = NRI_ALLOCATE_SCRATCH(m_Device, wchar_t, length);
    ConvertLoaderPath(path, pathW, length);

    BY_HANDLE_FILE_INFORMATION info = {};
    HRESULT hr = m_Device.GetDirectStorageFactory()->OpenFile(pathW, IID_PPV_ARGS(&m_File));
    if (SUCCEEDED(hr))
        hr = m_File->GetFileInformation(&info);

    NRI_RETURN_ON_EXT_FAILURE(&m_Device, SUCCEEDED(hr), Result::EXT_ERROR, "can't open '%s', result = 0x%08X", path, hr);

    m_Size = (uint64_t(info.nFileSizeHigh) << 32) | info.nFileSizeLow;

    return Result::SUCCESS;
}

LoaderD3D12::~LoaderD3D12() {
    if (m_Queue) {
        // If the loader has failed, nobody decompresses pending requests, but "Close" waits for them. Also they occupy the staging buffer
        if (m_IsCustomDecompression && m_CompletedRequestNum != m_SubmittedRequestNum) {
            m_Queue->CancelRequestsWithTag(0, 0);

            for (uint64_t i = m_CompletedRequestNum; i < m_SubmittedRequestNum; i++) {
                while (!m_StatusArray->IsComplete((uint32_t)(i % m_Requests.size()))) {
                    if (!DecompressRequest())
                        Sleep(1);
                }
            }
        }

        std::lock_guard<std::mutex> lock(DirectStorageExt::processMutex);

        if (m_IsCustomDecompression)
            DirectStorageExt::customLoaderNum--;

        if (--DirectStorageExt::loaderNum == 0) {
            for (DeviceD3D12* device : DirectStorageExt::decompressionDevices)
                WaitForDecompressionInitialization(*device);

            DirectStorageExt::decompressionDevices.clear();
        }

        // Released under the lock, because the staging buffer can't be changed if there are queues
        m_Queue->Close();
        m_Queue = nullptr;
    }
}

Result LoaderD3D12::Create(const LoaderDesc& loaderDesc) {
    Result result = m_Device.CreateDirectStorageFactory();
    if (result != Result::SUCCESS)
        return result;

    IDStorageFactory1* factory = m_Device.GetDirectStorageFactory();

    m_Source = loaderDesc.source;
    m_IsCustomDecompression = loaderDesc.decompression == LoaderDecompression::CPU;
    m_IsManualDecompression = loaderDesc.enableManualDecompression;
    m_Requests.resize(loaderDesc.queuedRequestMaxNum);
    m_Batches.resize(loaderDesc.queuedRequestMaxNum);

    // Any batch must fit, otherwise enqueuing waits for free entries: each request needs a status, the rest is for signals
    static_assert(2 * LOADER_REQUEST_MAX_NUM + DSTORAGE_MIN_QUEUE_CAPACITY <= DSTORAGE_MAX_QUEUE_CAPACITY && LOADER_SIGNAL_FENCE_MAX_NUM < DSTORAGE_MIN_QUEUE_CAPACITY, "Unexpected limits");

    DSTORAGE_QUEUE_DESC1 queueDesc = {};
    queueDesc.SourceType = loaderDesc.source == LoaderSource::FILE ? DSTORAGE_REQUEST_SOURCE_FILE : DSTORAGE_REQUEST_SOURCE_MEMORY;
    queueDesc.Capacity = (UINT16)(loaderDesc.queuedRequestMaxNum * 2 + DSTORAGE_MIN_QUEUE_CAPACITY);
    queueDesc.Priority = GetLoaderPriority(loaderDesc.priority);
    queueDesc.Device = m_Device.GetNativeObject();
    queueDesc.CompressionFormat = m_IsCustomDecompression ? LOADER_CUSTOM_GDEFLATE : DSTORAGE_COMPRESSION_FORMAT_GDEFLATE; // memory for decompression on the GPU is allocated only if needed

    { // The size of the staging buffer is process-wide, can't be queried and can't be changed if there are queues or open files
        std::lock_guard<std::mutex> lock(DirectStorageExt::processMutex);

        // Loaders decompress requests of each other. Checked here, because the state is process-wide
        bool isCompatible = !m_IsCustomDecompression || !DirectStorageExt::customLoaderNum || DirectStorageExt::isManualDecompression == m_IsManualDecompression;
        NRI_RETURN_ON_FAILURE(&m_Device, isCompatible, Result::INVALID_ARGUMENT, "'enableManualDecompression' must be the same for all loaders in the process using 'LoaderDecompression::CPU'");

        uint32_t desiredSize = loaderDesc.stagingBufferSize ? loaderDesc.stagingBufferSize : LOADER_STAGING_BUFFER_SIZE;
        uint32_t stagingBufferSize = Align(std::min(desiredSize, LOADER_STAGING_BUFFER_MAX_SIZE), LOADER_TILE_SIZE);
        if (stagingBufferSize < desiredSize)
            NRI_REPORT_WARNING(&m_Device, "'stagingBufferSize' is too large, reduced to %u bytes", stagingBufferSize);

        // Setting the same size again makes DirectStorage 1.4 return zeros instead of file data without an error
        if (stagingBufferSize != DirectStorageExt::stagingBufferSize) {
            HRESULT hr = factory->SetStagingBufferSize(stagingBufferSize);
            if (SUCCEEDED(hr))
                DirectStorageExt::stagingBufferSize = stagingBufferSize;
            else {
                stagingBufferSize = DirectStorageExt::stagingBufferSize;
                NRI_REPORT_WARNING(&m_Device, "'stagingBufferSize' can't be changed%s. Using %u bytes, result = 0x%08X", hr == E_DSTORAGE_STAGING_BUFFER_LOCKED ? ", because there are other loaders or open files" : "", stagingBufferSize, hr);
            }
        }

        HRESULT hr = factory->CreateQueue1(&queueDesc, IID_PPV_ARGS(&m_Queue));
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "IDStorageFactory1::CreateQueue1");

        DirectStorageExt::loaderNum++;
        if (m_IsCustomDecompression) {
            DirectStorageExt::customLoaderNum++;
            DirectStorageExt::isManualDecompression = m_IsManualDecompression;
        } else {
            std::vector<DeviceD3D12*>& devices = DirectStorageExt::decompressionDevices;
            if (std::find(devices.begin(), devices.end(), &m_Device) == devices.end())
                devices.push_back(&m_Device);
        }

        m_Props.stagingBufferSize = stagingBufferSize;
        m_Props.queuedRequestMaxNum = loaderDesc.queuedRequestMaxNum;
    }

    HRESULT hr = factory->CreateStatusArray(loaderDesc.queuedRequestMaxNum, nullptr, IID_PPV_ARGS(&m_StatusArray));
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "IDStorageFactory::CreateStatusArray");

    result = m_Device.DisableFalseDirectStorageErrors();
    if (result != Result::SUCCESS)
        return result;

    if (m_IsCustomDecompression) {
        hr = factory->QueryInterface(IID_PPV_ARGS(&m_CustomDecompressionQueue));
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "IDStorageFactory::QueryInterface(IDStorageCustomDecompressionQueue1)");

        result = m_Decoder.Create();
        if (result != Result::SUCCESS)
            return result;
    } else {
        DSTORAGE_COMPRESSION_SUPPORT support = m_Queue->GetCompressionSupport(DSTORAGE_COMPRESSION_FORMAT_GDEFLATE);
        if (support & DSTORAGE_COMPRESSION_SUPPORT_GPU_OPTIMIZED)
            m_DecompressionPath = LoaderDecompressionPath::GPU_DRIVER;
        else if (support & DSTORAGE_COMPRESSION_SUPPORT_GPU_FALLBACK)
            m_DecompressionPath = LoaderDecompressionPath::GPU_SHADER;
        else if (loaderDesc.decompression == LoaderDecompression::GPU)
            NRI_REPORT_WARNING(&m_Device, "Decompression on the GPU is not supported, falling back to the CPU");
    }

    NRI_REPORT_INFO(&m_Device, "Loader: decompression path is '%s'", GetLoaderDecompressionPathName(GetDecompressionPath(LoaderCompression::GDEFLATE, LoaderDestination::BUFFER)));

    return Result::SUCCESS;
}

void LoaderD3D12::FillRequest(const LoaderRequestDesc& requestDesc, DSTORAGE_REQUEST& request) const {
    request = {};
    request.CancellationTag = requestDesc.cancellationTag;

    if (requestDesc.compression == LoaderCompression::GDEFLATE) {
        request.Options.CompressionFormat = m_CustomDecompressionQueue ? LOADER_CUSTOM_GDEFLATE : DSTORAGE_COMPRESSION_FORMAT_GDEFLATE;
        request.UncompressedSize = requestDesc.decompressedSize;
    }

    if (m_Source == LoaderSource::FILE) {
        request.Options.SourceType = DSTORAGE_REQUEST_SOURCE_FILE;
        request.Source.File.Source = ((LoaderFileD3D12*)requestDesc.srcFile)->GetFile();
        request.Source.File.Offset = requestDesc.srcFileOffset;
        request.Source.File.Size = requestDesc.srcSize;
    } else {
        request.Options.SourceType = DSTORAGE_REQUEST_SOURCE_MEMORY;
        request.Source.Memory.Source = requestDesc.srcData;
        request.Source.Memory.Size = requestDesc.srcSize;
    }

    switch (requestDesc.dstType) {
        case LoaderDestination::HOST_MEMORY: {
            request.Options.DestinationType = DSTORAGE_REQUEST_DESTINATION_MEMORY;
            request.Destination.Memory.Buffer = requestDesc.dst.hostMemory.data;
            request.Destination.Memory.Size = requestDesc.dst.hostMemory.size;
            break;
        }
        case LoaderDestination::BUFFER: {
            request.Options.DestinationType = DSTORAGE_REQUEST_DESTINATION_BUFFER;
            request.Destination.Buffer.Resource = *(BufferD3D12*)requestDesc.dst.buffer.buffer;
            request.Destination.Buffer.Offset = requestDesc.dst.buffer.offset;
            request.Destination.Buffer.Size = requestDesc.dst.buffer.size;
            break;
        }
        case LoaderDestination::TEXTURE_REGION: {
            const TextureD3D12& texture = *(TextureD3D12*)requestDesc.dst.textureRegion.texture;
            const TextureDesc& textureDesc = texture.GetDesc();

            TextureRegionDesc region = requestDesc.dst.textureRegion.region;
            ResolveLoaderTextureRegion(GraphicsAPI::D3D12, textureDesc, region);

            request.Options.DestinationType = DSTORAGE_REQUEST_DESTINATION_TEXTURE_REGION;
            request.Destination.Texture.Resource = texture;
            request.Destination.Texture.SubresourceIndex = region.layerOffset * textureDesc.mipNum + region.mipOffset;
            request.Destination.Texture.Region = {region.x, region.y, region.z, uint32_t(region.x + region.width), uint32_t(region.y + region.height), uint32_t(region.z + region.depth)};
            break;
        }
        case LoaderDestination::TEXTURE_MIPS: {
            const LoaderTextureMipsDesc& textureMips = requestDesc.dst.textureMips;
            const TextureD3D12& texture = *(TextureD3D12*)textureMips.texture;
            const TextureDesc& textureDesc = texture.GetDesc();

            request.Options.DestinationType = DSTORAGE_REQUEST_DESTINATION_MULTIPLE_SUBRESOURCES_RANGE;
            request.Destination.MultipleSubresourcesRange.Resource = texture;
            request.Destination.MultipleSubresourcesRange.FirstSubresource = textureMips.layerOffset * textureDesc.mipNum + textureMips.mipOffset;
            request.Destination.MultipleSubresourcesRange.NumSubresources = textureMips.mipNum == REMAINING ? textureDesc.mipNum - textureMips.mipOffset : textureMips.mipNum;
            break;
        }
        case LoaderDestination::SPARSE_TEXTURE_TILES: {
            const TextureD3D12& texture = *(TextureD3D12*)requestDesc.dst.textureRegion.texture;
            const TextureDesc& textureDesc = texture.GetDesc();
            const TextureSparseDesc& textureSparseDesc = texture.GetSparseDesc();

            TextureRegionDesc region = requestDesc.dst.textureRegion.region;
            ResolveLoaderTextureRegion(GraphicsAPI::D3D12, textureDesc, region);

            request.Options.DestinationType = DSTORAGE_REQUEST_DESTINATION_TILES;
            request.Destination.Tiles.Resource = texture;

            D3D12_TILED_RESOURCE_COORDINATE& coordinate = request.Destination.Tiles.TiledRegionStartCoordinate;
            coordinate.X = region.x / textureSparseDesc.tileWidth;
            coordinate.Y = region.y / textureSparseDesc.tileHeight;
            coordinate.Z = region.z / textureSparseDesc.tileDepth;
            coordinate.Subresource = region.layerOffset * textureDesc.mipNum + region.mipOffset;

            D3D12_TILE_REGION_SIZE& regionSize = request.Destination.Tiles.TileRegionSize;
            regionSize.UseBox = TRUE;
            regionSize.Width = (region.width + textureSparseDesc.tileWidth - 1) / textureSparseDesc.tileWidth;
            regionSize.Height = (UINT16)((region.height + textureSparseDesc.tileHeight - 1) / textureSparseDesc.tileHeight);
            regionSize.Depth = (UINT16)((region.depth + textureSparseDesc.tileDepth - 1) / textureSparseDesc.tileDepth);
            regionSize.NumTiles = regionSize.Width * regionSize.Height * regionSize.Depth;
            break;
        }
        default:
            NRI_CHECK(false, "Unexpected");
            break;
    }
}

Result LoaderD3D12::CompleteRequests() {
    uint64_t completedRequestNum = m_CompletedRequestNum;
    while (completedRequestNum < m_SubmittedRequestNum && m_StatusArray->IsComplete((uint32_t)(completedRequestNum % m_Requests.size())))
        completedRequestNum++;

    // If the device is lost, requests get completed without a failure
    if (completedRequestNum != m_CompletedRequestNum && FAILED(m_Device->GetDeviceRemovedReason()))
        return Result::DEVICE_LOST;

    for (; m_CompletedRequestNum < completedRequestNum; m_CompletedRequestNum++) {
        uint32_t index = (uint32_t)(m_CompletedRequestNum % m_Requests.size());

        const LoaderRequestD3D12& request = m_Requests[index];
        HRESULT hr = m_StatusArray->GetHResult(index);
        if (SUCCEEDED(hr))
            continue;

        // Canceled requests are completed with "ERROR_OPERATION_ABORTED"
        LoaderBatchProps& batchProps = m_Batches[request.batch % m_Batches.size()].props;
        if (request.isCanceled) {
            batchProps.canceledRequestNum++;
            continue;
        }

        NRI_REPORT_EXT_ERROR(&m_Device, "request failed (batch = %" PRIu64 ", srcFileOffset = %" PRIu64 ", srcSize = %u): result = 0x%08X", request.batch, request.srcOffset, request.srcSize, hr);

        batchProps.failedRequestNum++;
    }

    return Result::SUCCESS;
}

NRI_INLINE void LoaderD3D12::GetProps(LoaderProps& loaderProps) const {
    loaderProps = m_Props;
}

NRI_INLINE void LoaderD3D12::GetBatchProps(LoaderBatch loaderBatch, LoaderBatchProps& loaderBatchProps) {
    Result result = CompleteRequests(); // a failure is returned by other functions
    MaybeUnused(result);

    loaderBatchProps = m_Batches[loaderBatch % m_Batches.size()].props;
}

NRI_INLINE LoaderDecompressionPath LoaderD3D12::GetDecompressionPath(LoaderCompression compression, LoaderDestination dstType) const {
    if (compression == LoaderCompression::NONE)
        return LoaderDecompressionPath::NONE;

    if (m_IsCustomDecompression)
        return m_IsManualDecompression ? LoaderDecompressionPath::CPU_MANUAL : LoaderDecompressionPath::CPU;

    return dstType == LoaderDestination::HOST_MEMORY ? LoaderDecompressionPath::CPU : m_DecompressionPath;
}

NRI_INLINE Result LoaderD3D12::SubmitBatch(const LoaderBatchDesc& loaderBatchDesc, LoaderBatch& loaderBatch) {
    loaderBatch = 0;

    Result result = CompleteRequests();
    if (result != Result::SUCCESS)
        return result;

    if (m_SubmittedRequestNum - m_CompletedRequestNum + loaderBatchDesc.requestNum > m_Requests.size())
        return Result::NOT_READY;

    // Avoid waiting for free entries
    DSTORAGE_QUEUE_INFO queueInfo = {};
    m_Queue->Query(&queueInfo);

    if (queueInfo.EmptySlotCount < loaderBatchDesc.requestNum * 2 + loaderBatchDesc.signalFenceNum)
        return Result::NOT_READY;

    // Every batch has at least 1 request, i.e. the state can't belong to a pending batch
    loaderBatch = ++m_BatchNum;

    ID3D12Fence* waitFence = nullptr;
    uint64_t waitValue = 0;
    if (loaderBatchDesc.waitFence) {
        waitFence = *(FenceD3D12*)loaderBatchDesc.waitFence->fence;
        waitValue = loaderBatchDesc.waitFence->value;
    }

    for (uint32_t i = 0; i < loaderBatchDesc.requestNum; i++) {
        const LoaderRequestDesc& requestDesc = loaderBatchDesc.requests[i];
        uint32_t index = (uint32_t)(m_SubmittedRequestNum++ % m_Requests.size());

        DSTORAGE_REQUEST request;
        FillRequest(requestDesc, request);

        m_Queue->EnqueueRequests(&request, 1, waitFence, waitValue, DSTORAGE_ENQUEUE_REQUEST_FLAG_NONE);
        m_Queue->EnqueueStatus(m_StatusArray, index);

        m_Requests[index] = {requestDesc.srcFileOffset, requestDesc.cancellationTag, loaderBatch, requestDesc.srcSize, false};
    }

    m_Batches[loaderBatch % m_Batches.size()] = {m_SubmittedRequestNum, {}};

    for (uint32_t i = 0; i < loaderBatchDesc.signalFenceNum; i++) {
        const FenceSubmitDesc& fenceSubmitDesc = loaderBatchDesc.signalFences[i];
        m_Queue->EnqueueSignal(*(FenceD3D12*)fenceSubmitDesc.fence, fenceSubmitDesc.value);
    }

    m_Queue->Submit();

    return Result::SUCCESS;
}

// The queue is process-wide, i.e. requests can belong to other loaders. Can be called by several threads at once and in parallel with other methods. A canceled request also needs a result: DirectStorage doesn't complete it earlier, because the destination can be in use
NRI_INLINE bool LoaderD3D12::DecompressRequest() {
    if (!m_CustomDecompressionQueue)
        return false;

    DSTORAGE_CUSTOM_DECOMPRESSION_REQUEST request = {};
    uint32_t requestNum = 0;
    {
        std::lock_guard<std::mutex> lock(DirectStorageExt::customDecompressionMutex);

        HRESULT hr = m_CustomDecompressionQueue->GetRequests1(DSTORAGE_GET_REQUEST_FLAG_SELECT_CUSTOM, 1, &request, &requestNum);
        if (FAILED(hr) || !requestNum)
            return false;
    }

    DSTORAGE_CUSTOM_DECOMPRESSION_RESULT customResult = {};
    customResult.Id = request.Id;

    if (request.CompressionFormat == LOADER_CUSTOM_GDEFLATE) {
        bool isWriteCombined = (request.Flags & DSTORAGE_CUSTOM_DECOMPRESSION_FLAG_DEST_IN_UPLOAD_HEAP) != 0;

        Result result = m_Decoder.Decompress((uint8_t*)request.SrcBuffer, (uint32_t)request.SrcSize, (uint8_t*)request.DstBuffer, (uint32_t)request.DstSize, isWriteCombined);
        if (result != Result::SUCCESS)
            customResult.Result = result == Result::OUT_OF_MEMORY ? E_OUTOFMEMORY : HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    } else
        customResult.Result = E_NOTIMPL;

    m_CustomDecompressionQueue->SetRequestResults(1, &customResult);

    return true;
}

NRI_INLINE Result LoaderD3D12::Update() {
    if (!m_IsManualDecompression) {
        while (DecompressRequest())
            ;
    }

    return CompleteRequests();
}

NRI_INLINE Result LoaderD3D12::GetBatchResult(LoaderBatch loaderBatch) {
    Result result = CompleteRequests();
    if (result != Result::SUCCESS)
        return result;

    const LoaderBatchStateD3D12& batchState = m_Batches[loaderBatch % m_Batches.size()];
    if (batchState.requestEnd > m_CompletedRequestNum)
        return Result::NOT_READY;

    return batchState.props.failedRequestNum ? Result::EXT_ERROR : Result::SUCCESS;
}

NRI_INLINE void LoaderD3D12::Cancel(uint64_t mask, uint64_t value) {
    for (uint64_t i = m_CompletedRequestNum; i < m_SubmittedRequestNum; i++) {
        LoaderRequestD3D12& request = m_Requests[i % m_Requests.size()];
        if ((request.cancellationTag & mask) == value)
            request.isCanceled = true;
    }

    m_Queue->CancelRequestsWithTag(mask, value);
}

#endif
