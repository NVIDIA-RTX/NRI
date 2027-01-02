// © 2021 NVIDIA Corporation

static uint8_t QueryLatestInterface(ComPtr<ID3D12Device>& in, ComPtr<ID3D12DeviceBest>& out) {
    static constexpr IID versions[] = {
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
        __uuidof(ID3D12Device16),
        __uuidof(ID3D12Device15),
        __uuidof(ID3D12Device14),
        __uuidof(ID3D12Device13),
        __uuidof(ID3D12Device12),
        __uuidof(ID3D12Device11),
        __uuidof(ID3D12Device10),
        __uuidof(ID3D12Device9),
#endif
        // D3D12 Ultimate initial release
        __uuidof(ID3D12Device8),
        __uuidof(ID3D12Device7),
        __uuidof(ID3D12Device6),
        __uuidof(ID3D12Device5),
        __uuidof(ID3D12Device4),
        __uuidof(ID3D12Device3),
        __uuidof(ID3D12Device2),
        __uuidof(ID3D12Device1),
        __uuidof(ID3D12Device),
    };
    constexpr uint8_t n = (uint8_t)GetCountOf(versions);

    uint8_t i = 0;
    for (; i < n; i++) {
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
        // Nsight GPU Trace does not support Device16 yet
        if (versions[i] == __uuidof(ID3D12Device16) && IsNsightGpuTraceLoaded())
            continue;
#endif

        HRESULT hr = in->QueryInterface(versions[i], (void**)&out);
        if (SUCCEEDED(hr) && (i == (n - 1) || !IsUnwrappedByCaptureTool(in, out)))
            break;

        out = nullptr;
    }

    NRI_CHECK(n > i, "Unexpected");

    return n - i - 1;
}

static inline uint64_t HashRootSignatureAndStride(ID3D12RootSignature* rootSignature, uint32_t stride) {
    NRI_CHECK(stride < 4096, "Only stride < 4096 supported by encoding");
    return ((uint64_t)stride << 52ull) | ((uint64_t)rootSignature & ((1ull << 52) - 1));
}

static inline const char* GetDredDeviceStateName(D3D12_DRED_DEVICE_STATE state) {
    switch (state) {
        case D3D12_DRED_DEVICE_STATE_UNKNOWN:
            return "Unknown";
        case D3D12_DRED_DEVICE_STATE_HUNG:
            return "Hung";
        case D3D12_DRED_DEVICE_STATE_FAULT:
            return "Fault";
        case D3D12_DRED_DEVICE_STATE_PAGEFAULT:
            return "PageFault";
    }

    return "Invalid";
}

static const char* GetDredBreadcrumbOpName(D3D12_AUTO_BREADCRUMB_OP op) {
    switch (op) {
        case D3D12_AUTO_BREADCRUMB_OP_SETMARKER:
            return "SetMarker";
        case D3D12_AUTO_BREADCRUMB_OP_BEGINEVENT:
            return "BeginEvent";
        case D3D12_AUTO_BREADCRUMB_OP_ENDEVENT:
            return "EndEvent";
        case D3D12_AUTO_BREADCRUMB_OP_DRAWINSTANCED:
            return "DrawInstanced";
        case D3D12_AUTO_BREADCRUMB_OP_DRAWINDEXEDINSTANCED:
            return "DrawIndexedInstanced";
        case D3D12_AUTO_BREADCRUMB_OP_EXECUTEINDIRECT:
            return "ExecuteIndirect";
        case D3D12_AUTO_BREADCRUMB_OP_DISPATCH:
            return "Dispatch";
        case D3D12_AUTO_BREADCRUMB_OP_COPYBUFFERREGION:
            return "CopyBufferRegion";
        case D3D12_AUTO_BREADCRUMB_OP_COPYTEXTUREREGION:
            return "CopyTextureRegion";
        case D3D12_AUTO_BREADCRUMB_OP_COPYRESOURCE:
            return "CopyResource";
        case D3D12_AUTO_BREADCRUMB_OP_COPYTILES:
            return "CopyTiles";
        case D3D12_AUTO_BREADCRUMB_OP_RESOLVESUBRESOURCE:
            return "ResolveSubresource";
        case D3D12_AUTO_BREADCRUMB_OP_CLEARRENDERTARGETVIEW:
            return "ClearRenderTargetView";
        case D3D12_AUTO_BREADCRUMB_OP_CLEARUNORDEREDACCESSVIEW:
            return "ClearUnorderedAccessView";
        case D3D12_AUTO_BREADCRUMB_OP_CLEARDEPTHSTENCILVIEW:
            return "ClearDepthStencilView";
        case D3D12_AUTO_BREADCRUMB_OP_RESOURCEBARRIER:
            return "ResourceBarrier";
        case D3D12_AUTO_BREADCRUMB_OP_EXECUTEBUNDLE:
            return "ExecuteBundle";
        case D3D12_AUTO_BREADCRUMB_OP_PRESENT:
            return "Present";
        case D3D12_AUTO_BREADCRUMB_OP_RESOLVEQUERYDATA:
            return "ResolveQueryData";
        case D3D12_AUTO_BREADCRUMB_OP_BEGINSUBMISSION:
            return "BeginSubmission";
        case D3D12_AUTO_BREADCRUMB_OP_ENDSUBMISSION:
            return "EndSubmission";
        case D3D12_AUTO_BREADCRUMB_OP_DECODEFRAME:
            return "DecodeFrame";
        case D3D12_AUTO_BREADCRUMB_OP_PROCESSFRAMES:
            return "ProcessFrames";
        case D3D12_AUTO_BREADCRUMB_OP_ATOMICCOPYBUFFERUINT:
            return "AtomicCopyBufferUint";
        case D3D12_AUTO_BREADCRUMB_OP_ATOMICCOPYBUFFERUINT64:
            return "AtomicCopyBufferUint64";
        case D3D12_AUTO_BREADCRUMB_OP_RESOLVESUBRESOURCEREGION:
            return "ResolveSubresourceRegion";
        case D3D12_AUTO_BREADCRUMB_OP_WRITEBUFFERIMMEDIATE:
            return "WriteBufferImmediate";
        case D3D12_AUTO_BREADCRUMB_OP_DECODEFRAME1:
            return "DecodeFrame1";
        case D3D12_AUTO_BREADCRUMB_OP_SETPROTECTEDRESOURCESESSION:
            return "SetProtectedResourceSession";
        case D3D12_AUTO_BREADCRUMB_OP_DECODEFRAME2:
            return "DecodeFrame2";
        case D3D12_AUTO_BREADCRUMB_OP_PROCESSFRAMES1:
            return "ProcessFrames1";
        case D3D12_AUTO_BREADCRUMB_OP_BUILDRAYTRACINGACCELERATIONSTRUCTURE:
            return "BuildRayTracingAccelerationStructure";
        case D3D12_AUTO_BREADCRUMB_OP_EMITRAYTRACINGACCELERATIONSTRUCTUREPOSTBUILDINFO:
            return "EmitRayTracingAccelerationStructurePostbuildInfo";
        case D3D12_AUTO_BREADCRUMB_OP_COPYRAYTRACINGACCELERATIONSTRUCTURE:
            return "CopyRayTracingAccelerationStructure";
        case D3D12_AUTO_BREADCRUMB_OP_DISPATCHRAYS:
            return "DispatchRays";
        case D3D12_AUTO_BREADCRUMB_OP_INITIALIZEMETACOMMAND:
            return "InitializeMetaCommand";
        case D3D12_AUTO_BREADCRUMB_OP_EXECUTEMETACOMMAND:
            return "ExecuteMetaCommand";
        case D3D12_AUTO_BREADCRUMB_OP_ESTIMATEMOTION:
            return "EstimateMotion";
        case D3D12_AUTO_BREADCRUMB_OP_RESOLVEMOTIONVECTORHEAP:
            return "ResolveMotionVectorHeap";
        case D3D12_AUTO_BREADCRUMB_OP_SETPIPELINESTATE1:
            return "SetPipelineState1";
        case D3D12_AUTO_BREADCRUMB_OP_INITIALIZEEXTENSIONCOMMAND:
            return "InitializeExtensionCommand";
        case D3D12_AUTO_BREADCRUMB_OP_EXECUTEEXTENSIONCOMMAND:
            return "ExecuteExtensionCommand";
        case D3D12_AUTO_BREADCRUMB_OP_DISPATCHMESH:
            return "DispatchMesh";
        case D3D12_AUTO_BREADCRUMB_OP_ENCODEFRAME:
            return "EncodeFrame";
        case D3D12_AUTO_BREADCRUMB_OP_RESOLVEENCODEROUTPUTMETADATA:
            return "ResolveEncoderOutputMetadata";
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
        case D3D12_AUTO_BREADCRUMB_OP_BARRIER:
            return "Barrier";
        case D3D12_AUTO_BREADCRUMB_OP_BEGIN_COMMAND_LIST:
            return "BeginCommandList";
        case D3D12_AUTO_BREADCRUMB_OP_DISPATCHGRAPH:
            return "DispatchGraph";
        case D3D12_AUTO_BREADCRUMB_OP_SETPROGRAM:
            return "SetProgram";
        case D3D12_AUTO_BREADCRUMB_OP_ENCODEFRAME1:
            return "EncodeFrame1";
        case D3D12_AUTO_BREADCRUMB_OP_RESOLVEENCODEROUTPUTMETADATA1:
            return "ResolveEncoderOutputMetadata1";
        case D3D12_AUTO_BREADCRUMB_OP_RESOLVEINPUTPARAMLAYOUT:
            return "ResolveInputParamLayout";
        case D3D12_AUTO_BREADCRUMB_OP_PROCESSFRAMES2:
            return "ProcessFrames2";
        case D3D12_AUTO_BREADCRUMB_OP_SET_WORK_GRAPH_MAXIMUM_GPU_INPUT_RECORDS:
            return "SetWorkGraphMaximumGpuInputRecords";
#endif
        default:
            return "Unknown";
    }
}

static const char* GetDredObjectName(const char* ansiName, const wchar_t* wideName, char* storage, size_t storageSize) {
    if (ansiName && ansiName[0] != '\0')
        return ansiName;

    if (wideName && wideName[0] != L'\0') {
        ConvertWcharToChar(wideName, storage, storageSize);

        return storage;
    }

    return "<unnamed>";
}

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
static void __stdcall MessageCallback(D3D12_MESSAGE_CATEGORY category, D3D12_MESSAGE_SEVERITY severity, D3D12_MESSAGE_ID id, LPCSTR message, void* context) {
    MaybeUnused(id, category);

    Message messageType = Message::INFO;
    Result result = Result::SUCCESS;
    if (severity < D3D12_MESSAGE_SEVERITY_WARNING) {
        messageType = Message::ERROR;
        result = Result::FAILURE;
    } else if (severity == D3D12_MESSAGE_SEVERITY_WARNING)
        messageType = Message::WARNING;

    DeviceD3D12& device = *(DeviceD3D12*)context;
    device.ReportMessage(messageType, result, __FILE__, __LINE__, "[%u] %s", id, message);
}

#    if NRI_ENABLE_LOADER_EXTENSION

// Receives messages disabled in "DisableFalseDirectStorageErrors" and reports errors of the application
static void __stdcall DirectStorageMessageCallback(D3D12_MESSAGE_CATEGORY category, D3D12_MESSAGE_SEVERITY severity, D3D12_MESSAGE_ID id, LPCSTR message, void* context) {
    if (id != D3D12_MESSAGE_ID_OBJECT_ACCESSED_WHILE_STILL_IN_USE)
        return;

    // The message is false only if all queues belong to DirectStorage: "Command Queue (0x0123456789ABCDEF:'ds:copy/cmdqueue')"
    constexpr char QUEUE[] = "Command Queue (0x";
    constexpr char DIRECT_STORAGE_NAME[] = ":'ds:";
    uint32_t queueNum = 0;
    uint32_t directStorageQueueNum = 0;
    for (const char* queue = strstr(message, QUEUE); queue; queue = strstr(queue, QUEUE)) {
        queue += sizeof(QUEUE) - 1;
        queue += strspn(queue, "0123456789ABCDEFabcdef");

        queueNum++;
        directStorageQueueNum += strncmp(queue, DIRECT_STORAGE_NAME, sizeof(DIRECT_STORAGE_NAME) - 1) == 0 ? 1 : 0;
    }

    if (!queueNum || directStorageQueueNum != queueNum)
        MessageCallback(category, severity, id, message, context);
}

#    endif
#endif

#if NRI_ENABLE_NVAPI

static void __stdcall NvapiMessageCallback(void* context, NVAPI_D3D12_RAYTRACING_VALIDATION_MESSAGE_SEVERITY severity, const char* messageCode, const char* message, const char* messageDetails) {
    Message messageType = Message::INFO;
    Result result = Result::SUCCESS;
    if (severity == NVAPI_D3D12_RAYTRACING_VALIDATION_MESSAGE_SEVERITY_ERROR) {
        messageType = Message::ERROR;
        result = Result::FAILURE;
    } else if (severity == NVAPI_D3D12_RAYTRACING_VALIDATION_MESSAGE_SEVERITY_WARNING)
        messageType = Message::WARNING;

    DeviceD3D12& device = *(DeviceD3D12*)context;
    device.ReportMessage(Message::WARNING, Result::SUCCESS, __FILE__, __LINE__, "Details: %s", messageDetails);
    device.ReportMessage(messageType, result, __FILE__, __LINE__, "%s: %s (see above)", messageCode, message);
}

#endif

static inline D3D12_RESOURCE_FLAGS GetBufferFlags(BufferUsageBits bufferUsage) {
    D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE;

    if (bufferUsage & (BufferUsageBits::SHADER_RESOURCE_STORAGE | BufferUsageBits::SCRATCH))
        flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

    if (bufferUsage & (BufferUsageBits::ACCELERATION_STRUCTURE_STORAGE | BufferUsageBits::MICROMAP_STORAGE)) {
        flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

#if (D3D12_SDK_VERSION >= 6)
        flags |= D3D12_RESOURCE_FLAG_RAYTRACING_ACCELERATION_STRUCTURE;
#endif
    }

    return flags;
}

static inline D3D12_RESOURCE_FLAGS GetTextureFlags(TextureUsageBits textureUsage) {
    D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE;

    if (textureUsage & TextureUsageBits::SHADER_RESOURCE_STORAGE)
        flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

    if (textureUsage & TextureUsageBits::COLOR_ATTACHMENT)
        flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

    if (textureUsage & TextureUsageBits::DEPTH_STENCIL_ATTACHMENT) {
        flags |= D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

        bool isShaderResource = textureUsage & (TextureUsageBits::SHADER_RESOURCE | TextureUsageBits::INPUT_ATTACHMENT);
        if (!isShaderResource)
            flags |= D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;
    }

    if (textureUsage & TextureUsageBits::VIDEO_REFERENCE_ONLY) {
        if (textureUsage & TextureUsageBits::VIDEO_DECODE)
            flags |= D3D12_RESOURCE_FLAG_VIDEO_DECODE_REFERENCE_ONLY;
        if (textureUsage & TextureUsageBits::VIDEO_ENCODE)
            flags |= D3D12_RESOURCE_FLAG_VIDEO_ENCODE_REFERENCE_ONLY;
        flags |= D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;
    }

    return flags;
}

static void* vmaAllocate(size_t size, size_t alignment, void* pPrivateData) {
    const auto& allocationCallbacks = *(AllocationCallbacks*)pPrivateData;

    return allocationCallbacks.Allocate(allocationCallbacks.userArg, size, alignment);
}

static void vmaFree(void* pMemory, void* pPrivateData) {
    const auto& allocationCallbacks = *(AllocationCallbacks*)pPrivateData;

    return allocationCallbacks.Free(allocationCallbacks.userArg, pMemory);
}

static bool IsVideoDecodeCodecSupported(ID3D12VideoDevice* videoDevice, VideoCodec codec) {
    constexpr uint32_t width = 128;
    constexpr uint32_t height = 128;

    D3D12_VIDEO_DECODE_CONFIGURATION configuration = {};
    configuration.DecodeProfile = GetVideoDecodeProfile(codec, Format::NV12_UNORM);
    configuration.BitstreamEncryption = D3D12_BITSTREAM_ENCRYPTION_TYPE_NONE;
    configuration.InterlaceType = D3D12_VIDEO_FRAME_CODED_INTERLACE_TYPE_NONE;
    if (configuration.DecodeProfile == GUID{})
        return false;

    D3D12_FEATURE_DATA_VIDEO_DECODE_SUPPORT decodeSupport = {};
    decodeSupport.Configuration = configuration;
    decodeSupport.Width = width;
    decodeSupport.Height = height;
    decodeSupport.DecodeFormat = DXGI_FORMAT_NV12;
    decodeSupport.FrameRate = {30, 1};

    HRESULT hr = videoDevice->CheckFeatureSupport(D3D12_FEATURE_VIDEO_DECODE_SUPPORT, &decodeSupport, sizeof(decodeSupport));
    if (FAILED(hr))
        return false;

    if ((decodeSupport.SupportFlags & D3D12_VIDEO_DECODE_SUPPORT_FLAG_SUPPORTED) == 0)
        return false;

    if ((decodeSupport.ConfigurationFlags & D3D12_VIDEO_DECODE_CONFIGURATION_FLAG_REFERENCE_ONLY_ALLOCATIONS_REQUIRED) == 0)
        return true;

    return IsVideoDecodeConversionSupported(videoDevice, configuration, width, height, Format::NV12_UNORM);
}

static bool CanUseSmallAlignment(const D3D12_RESOURCE_DESC1& desc, const FormatProps& formatProps) {
    // https://learn.microsoft.com/en-us/windows/win32/api/d3d12/ns-d3d12-d3d12_resource_desc#alignment
    // Check eligibility locally because probing unsupported small alignment with "GetResourceAllocationInfo" triggers a debug error

    if (desc.Flags & (D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL))
        return false;

    // Tile dims
    uint32_t tW = 1;
    uint32_t tH = 1;
    uint32_t tD = 1;

    if (desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D) {
        // 3D standard swizzle (4KB tiles)
        switch (formatProps.stride) {
            case 1:
                tW = 16;
                tH = 16;
                tD = 16;
                break;
            case 2:
                tW = 16;
                tH = 16;
                tD = 8;
                break;
            case 4:
                tW = 16;
                tH = 8;
                tD = 8;
                break;
            case 8:
                tW = 8;
                tH = 8;
                tD = 8;
                break;
            case 16:
                tW = 8;
                tH = 8;
                tD = 4;
                break;
            default:
                return false;
        }
    } else if (desc.SampleDesc.Count > 1) {
        // 2D MSAA standard swizzle (64KB tiles)
        switch (formatProps.stride) {
            case 1:
                tW = 256;
                tH = 256;
                break;
            case 2:
                tW = 256;
                tH = 128;
                break;
            case 4:
                tW = 128;
                tH = 128;
                break;
            case 8:
                tW = 128;
                tH = 64;
                break;
            case 16:
                tW = 64;
                tH = 64;
                break;
            default:
                return false;
        }
    } else {
        // 1D and 2D standard swizzle (4KB tiles)
        if (formatProps.isCompressed) {
            tW = formatProps.stride == 8 ? 128 : 64;
            tH = 64;
        } else {
            switch (formatProps.stride) {
                case 1:
                    tW = 64;
                    tH = 64;
                    break;
                case 2:
                    tW = 64;
                    tH = 32;
                    break;
                case 4:
                    tW = 32;
                    tH = 32;
                    break;
                case 8:
                    tW = 32;
                    tH = 16;
                    break;
                case 16:
                    tW = 16;
                    tH = 16;
                    break;
                default:
                    return false;
            }
        }

        // For 1D textures, the height is effectively 1 texel, but the tile "shape" remains the same for the width calculation
        if (desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE1D)
            tH = 1;
    }

    // Calculate grid
    uint32_t tilesX = ((uint32_t)desc.Width + tW - 1) / tW;
    uint32_t tilesY = (desc.Height + tH - 1) / tH;
    uint32_t tilesZ = desc.DepthOrArraySize;

    if (desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D)
        tilesZ = (desc.DepthOrArraySize + tD - 1) / tD;

    // Must fit in 16 tiles
    uint32_t totalTiles = tilesX * tilesY * tilesZ;

    return totalTiles <= 16;
}

constexpr std::array<D3D12_HEAP_TYPE, (size_t)MemoryLocation::MAX_NUM> g_HeapTypes = {
    D3D12_HEAP_TYPE_DEFAULT, // DEVICE
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    D3D12_HEAP_TYPE_GPU_UPLOAD, // DEVICE_UPLOAD (Prerequisite: "D3D12_FEATURE_D3D12_OPTIONS16")
#else
    D3D12_HEAP_TYPE_UPLOAD, // DEVICE_UPLOAD (silent fallback to HOST_UPLOAD)
#endif
    D3D12_HEAP_TYPE_UPLOAD,   // HOST_UPLOAD
    D3D12_HEAP_TYPE_READBACK, // HOST_READBACK
};
NRI_VALIDATE_ARRAY(g_HeapTypes);

NRI_INLINE Result BindBufferMemoryD3D12(const BindBufferMemoryDesc* descs, uint32_t descNum) {
    for (uint32_t i = 0; i < descNum; i++) {
        const BindBufferMemoryDesc& desc = descs[i];
        Result result = ((BufferD3D12*)desc.buffer)->BindMemory(*(MemoryD3D12*)desc.memory, desc.memoryOffset);
        if (result != Result::SUCCESS)
            return result;
    }

    return Result::SUCCESS;
}

NRI_INLINE Result BindTextureMemoryD3D12(const BindTextureMemoryDesc* descs, uint32_t descNum) {
    for (uint32_t i = 0; i < descNum; i++) {
        const BindTextureMemoryDesc& desc = descs[i];
        Result result = ((TextureD3D12*)desc.texture)->BindMemory(*(MemoryD3D12*)desc.memory, desc.memoryOffset);
        if (result != Result::SUCCESS)
            return result;
    }

    return Result::SUCCESS;
}

NRI_INLINE Result BindAccelerationStructureMemoryD3D12(const BindAccelerationStructureMemoryDesc* descs, uint32_t descNum) {
    for (uint32_t i = 0; i < descNum; i++) {
        const BindAccelerationStructureMemoryDesc& desc = descs[i];
        Result result = ((AccelerationStructureD3D12*)desc.accelerationStructure)->BindMemory(*(MemoryD3D12*)desc.memory, desc.memoryOffset);
        if (result != Result::SUCCESS)
            return result;
    }

    return Result::SUCCESS;
}

NRI_INLINE Result BindMicromapMemoryD3D12(const BindMicromapMemoryDesc* descs, uint32_t descNum) {
    for (uint32_t i = 0; i < descNum; i++) {
        const BindMicromapMemoryDesc& desc = descs[i];
        Result result = ((MicromapD3D12*)desc.micromap)->BindMemory(*(MemoryD3D12*)desc.memory, desc.memoryOffset);
        if (result != Result::SUCCESS)
            return result;
    }

    return Result::SUCCESS;
}

DeviceD3D12::DeviceD3D12(const CallbackInterface& callbacks, const AllocationCallbacks& allocationCallbacks)
    : DeviceBase(callbacks, allocationCallbacks)
    , m_DescriptorHeaps(GetStdAllocator())
    , m_FreeDescriptors(GetStdAllocator())
    , m_DrawCommandSignatures(GetStdAllocator())
    , m_DrawIndexedCommandSignatures(GetStdAllocator())
    , m_DrawMeshCommandSignatures(GetStdAllocator())
    , m_QueueFamilies{
          Vector<QueueD3D12*>(GetStdAllocator()),
          Vector<QueueD3D12*>(GetStdAllocator()),
          Vector<QueueD3D12*>(GetStdAllocator()),
          Vector<QueueD3D12*>(GetStdAllocator()),
          Vector<QueueD3D12*>(GetStdAllocator()),
      }
    , m_TransferContexts(GetStdAllocator()) {
    m_FreeDescriptors.resize(D3D12_DESCRIPTOR_HEAP_TYPE_NUM_TYPES, Vector<DescriptorHandle>(GetStdAllocator()));

    m_Desc.graphicsAPI = GraphicsAPI::D3D12;
    m_Desc.nriVersion = NRI_VERSION;
}

DeviceD3D12::~DeviceD3D12() {
    if (!m_Device)
        return;

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    ComPtr<ID3D12InfoQueueBest> pInfoQueue;
    HRESULT hr = m_Device->QueryInterface(&pInfoQueue);
    if (SUCCEEDED(hr)) {
        pInfoQueue->UnregisterMessageCallback(m_CallbackCookie);
#    if NRI_ENABLE_LOADER_EXTENSION
        pInfoQueue->UnregisterMessageCallback(m_DirectStorage.callbackCookie);
#    endif
    }
#endif

#if NRI_ENABLE_LOADER_EXTENSION
    {
        std::lock_guard<std::mutex> lock(DirectStorageExt::processMutex);

        std::vector<DeviceD3D12*>& devices = DirectStorageExt::decompressionDevices;
        devices.erase(std::remove(devices.begin(), devices.end(), this), devices.end());
    }

    m_DirectStorage.ReleaseFactory(); // holds a reference to the device, which must be destroyed before unloading extensions
#endif

    for (TransferContextD3D12* context : m_TransferContexts)
        Destroy(context);

    for (auto& queueFamily : m_QueueFamilies) {
        for (auto queue : queueFamily)
            Destroy<QueueD3D12>(queue);
    }

#if NRI_ENABLE_ANTILAG
    AMD::AntiLag2DX12::DeInitialize(&m_AntiLag);
#endif

#if NRI_ENABLE_AMDAGS
    if (m_IsAgsDevice)
        m_AmdExt.DestroyDeviceD3D12(m_AmdExt.context, m_Device, nullptr);
#endif

#if NRI_ENABLE_NVAPI
    if (HasNvExt() && m_CallbackHandle)
        NvAPI_D3D12_UnregisterRaytracingValidationMessageCallback(m_Device, m_CallbackHandle);
#endif
}

void DeviceD3D12::FreeDescriptorHandle(const DescriptorHandle& descriptorHandle) {
    ExclusiveScope lock(m_FreeDescriptorLocks[descriptorHandle.heapType]);

    auto& freeDescriptors = m_FreeDescriptors[descriptorHandle.heapType];
    freeDescriptors.push_back(descriptorHandle);
}

void DeviceD3D12::GetResourceDesc(const BufferDesc& bufferDesc, D3D12_RESOURCE_DESC1& desc) const {
    desc = {};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bufferDesc.size;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    desc.Flags = GetBufferFlags(bufferDesc.usage);

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    if (m_TightAlignmentTier != 0 && !(bufferDesc.usage & BufferUsageBits::SPARSE)) {
        desc.Flags |= D3D12_RESOURCE_FLAG_USE_TIGHT_ALIGNMENT;

        // Tight buffer alignment may be smaller than AS and micromap address requirements
        if (bufferDesc.usage & BufferUsageBits::ACCELERATION_STRUCTURE_STORAGE)
            desc.Alignment = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT;

        if (bufferDesc.usage & BufferUsageBits::MICROMAP_STORAGE)
            desc.Alignment = std::max(desc.Alignment, (uint64_t)D3D12_RAYTRACING_OPACITY_MICROMAP_ARRAY_BYTE_ALIGNMENT);
    }
#endif
}

void DeviceD3D12::GetResourceDesc(const TextureDesc& textureDesc, D3D12_RESOURCE_DESC1& desc) const {
    const FormatProps& formatProps = GetFormatProps(textureDesc.format);
    const DxgiFormat& dxgiFormat = GetDxgiFormat(textureDesc.format);

    desc = {};
    desc.Dimension = GetResourceDimension(textureDesc.type);
    desc.Width = Align(textureDesc.width, formatProps.blockWidth);
    desc.Height = Align(std::max(textureDesc.height, (Dim_t)1), formatProps.blockHeight);
    desc.DepthOrArraySize = std::max(textureDesc.type == TextureType::TEXTURE_3D ? textureDesc.depth : textureDesc.layerNum, (Dim_t)1);
    desc.MipLevels = std::max(textureDesc.mipNum, (Dim_t)1);
    desc.Format = (textureDesc.usage & TextureUsageBits::SHADING_RATE_ATTACHMENT) ? dxgiFormat.typed : dxgiFormat.typeless;
    desc.SampleDesc.Count = std::max(textureDesc.sampleNum, (Sample_t)1);
    desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    desc.Flags = GetTextureFlags(textureDesc.usage);

    if (textureDesc.sharingMode == SharingMode::SIMULTANEOUS)
        desc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;

    // https://learn.microsoft.com/en-us/windows/win32/api/d3d12/ne-d3d12-d3d12_texture_layout
    if (textureDesc.usage & TextureUsageBits::SPARSE) {
        desc.Layout = D3D12_TEXTURE_LAYOUT_64KB_UNDEFINED_SWIZZLE;

        return;
    }

    // https://github.com/microsoft/DirectX-Specs/blob/master/d3d/D3D12TightPlacedResourceAlignment.md
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    if (m_TightAlignmentTier > 1)
        desc.Flags |= D3D12_RESOURCE_FLAG_USE_TIGHT_ALIGNMENT;
    else
#endif
    {
        if (CanUseSmallAlignment(desc, formatProps))
            desc.Alignment = desc.SampleDesc.Count > 1 ? D3D12_SMALL_MSAA_RESOURCE_PLACEMENT_ALIGNMENT : D3D12_SMALL_RESOURCE_PLACEMENT_ALIGNMENT;
    }
}

void DeviceD3D12::GetMemoryDesc(MemoryLocation memoryLocation, const D3D12_RESOURCE_DESC1& resourceDesc, MemoryDesc& memoryDesc) const {
    D3D12_HEAP_TYPE heapType = GetHeapType(memoryLocation);
    D3D12_HEAP_FLAGS heapFlags = D3D12_HEAP_FLAG_ALLOW_ALL_BUFFERS_AND_TEXTURES;
    bool isRTorDS = resourceDesc.Flags & (D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
    bool mustBeDedicated = false;
    if (m_Desc.tiers.memory == 0) {
        if (resourceDesc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER)
            heapFlags = D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS;
        else if (isRTorDS) {
            heapFlags = D3D12_HEAP_FLAG_ALLOW_ONLY_RT_DS_TEXTURES;
            mustBeDedicated = resourceDesc.Layout != D3D12_TEXTURE_LAYOUT_64KB_UNDEFINED_SWIZZLE; // sparse textures share heap tiles
        } else
            heapFlags = D3D12_HEAP_FLAG_ALLOW_ONLY_NON_RT_DS_TEXTURES;
    }

    // Not "1" - "offset" is not needed (we always pass 1 resource, not an array)
    // Not "2" - "D3D12_RESOURCE_DESC1" is not in use
    // Not "3" - no castable formats
    D3D12_RESOURCE_ALLOCATION_INFO resourceAllocationInfo = m_Device->GetResourceAllocationInfo(NODE_MASK, 1, (D3D12_RESOURCE_DESC*)&resourceDesc);
    NRI_CHECK(resourceAllocationInfo.SizeInBytes != UINT64_MAX, "Invalid arg?");

    MemoryTypeInfo memoryTypeInfo = {};
    memoryTypeInfo.heapFlags = (uint16_t)heapFlags;
    memoryTypeInfo.heapType = (uint8_t)heapType;
    memoryTypeInfo.mustBeDedicated = mustBeDedicated;

    memoryDesc = {};
    memoryDesc.size = resourceAllocationInfo.SizeInBytes;
    memoryDesc.alignment = (uint32_t)std::max(resourceAllocationInfo.Alignment, resourceDesc.Alignment); // allocation queries may return less than the requested alignment floor
    memoryDesc.type = Pack(memoryTypeInfo);
    memoryDesc.mustBeDedicated = mustBeDedicated;
}

void DeviceD3D12::GetAccelerationStructurePrebuildInfo(const AccelerationStructureDesc& accelerationStructureDesc, D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO& prebuildInfo) const {
    // Scratch memory
    uint32_t geometryNum = 0;
    uint32_t micromapNum = 0;

    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL) {
        geometryNum = accelerationStructureDesc.geometryOrInstanceNum;

        for (uint32_t i = 0; i < geometryNum; i++) {
            const BottomLevelGeometryDesc& geometryDesc = accelerationStructureDesc.geometries[i];
            if (geometryDesc.type == BottomLevelGeometryType::TRIANGLES && geometryDesc.triangles.micromap)
                micromapNum++;
        }
    }

    Scratch<D3D12_RAYTRACING_GEOMETRY_DESC> geometryDescs = NRI_ALLOCATE_SCRATCH(*this, D3D12_RAYTRACING_GEOMETRY_DESC, geometryNum);
    Scratch<D3D12_RAYTRACING_GEOMETRY_TRIANGLES_DESC> trianglesDescs = NRI_ALLOCATE_SCRATCH(*this, D3D12_RAYTRACING_GEOMETRY_TRIANGLES_DESC, micromapNum);
    Scratch<D3D12_RAYTRACING_GEOMETRY_OMM_LINKAGE_DESC> ommDescs = NRI_ALLOCATE_SCRATCH(*this, D3D12_RAYTRACING_GEOMETRY_OMM_LINKAGE_DESC, micromapNum);

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS accelerationStructureInputs = {};
    accelerationStructureInputs.Type = GetAccelerationStructureType(accelerationStructureDesc.type);
    accelerationStructureInputs.Flags = GetAccelerationStructureFlags(accelerationStructureDesc.flags);
    accelerationStructureInputs.NumDescs = accelerationStructureDesc.geometryOrInstanceNum;
    accelerationStructureInputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY; // TODO: "D3D12_ELEMENTS_LAYOUT_ARRAY_OF_POINTERS" support?

    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL) {
        accelerationStructureInputs.pGeometryDescs = geometryDescs;
        ConvertBottomLevelGeometries(accelerationStructureDesc.geometries, geometryNum, geometryDescs, trianglesDescs, ommDescs);
    }

    m_Device->GetRaytracingAccelerationStructurePrebuildInfo(&accelerationStructureInputs, &prebuildInfo);
}

void DeviceD3D12::GetMicromapPrebuildInfo(const MicromapDesc& micromapDesc, D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO& prebuildInfo) const {
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    Scratch<D3D12_RAYTRACING_OPACITY_MICROMAP_HISTOGRAM_ENTRY> usages = NRI_ALLOCATE_SCRATCH(*this, D3D12_RAYTRACING_OPACITY_MICROMAP_HISTOGRAM_ENTRY, micromapDesc.usageNum);
    for (uint32_t i = 0; i < micromapDesc.usageNum; i++) {
        const MicromapUsageDesc& in = micromapDesc.usages[i];

        D3D12_RAYTRACING_OPACITY_MICROMAP_HISTOGRAM_ENTRY& out = usages[i];
        out = {};
        out.Count = in.triangleNum;
        out.SubdivisionLevel = in.subdivisionLevel;
        out.Format = (D3D12_RAYTRACING_OPACITY_MICROMAP_FORMAT)in.format;
    }

    D3D12_RAYTRACING_OPACITY_MICROMAP_ARRAY_DESC opacityMicromapArrayDesc = {};
    opacityMicromapArrayDesc.NumOmmHistogramEntries = micromapDesc.usageNum;
    opacityMicromapArrayDesc.pOmmHistogram = usages;

    // Not dereferenced, but may be checked for null: dummy non-zero values stand for the build's buffers (DXR spec, "GetRaytracingAccelerationStructurePrebuildInfo")
    opacityMicromapArrayDesc.InputBuffer = 256;
    opacityMicromapArrayDesc.PerOmmDescs.StartAddress = 256;
    opacityMicromapArrayDesc.PerOmmDescs.StrideInBytes = sizeof(MicromapTriangle);

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS accelerationStructureInputs = {};
    accelerationStructureInputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_OPACITY_MICROMAP_ARRAY;
    accelerationStructureInputs.Flags = GetMicromapFlags(micromapDesc.flags);
    accelerationStructureInputs.NumDescs = 1;
    accelerationStructureInputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY; // TODO: "D3D12_ELEMENTS_LAYOUT_ARRAY_OF_POINTERS" support?
    accelerationStructureInputs.pOpacityMicromapArrayDesc = &opacityMicromapArrayDesc;

    m_Device->GetRaytracingAccelerationStructurePrebuildInfo(&accelerationStructureInputs, &prebuildInfo);
#else
    MaybeUnused(micromapDesc, prebuildInfo);
#endif
}

Result DeviceD3D12::Create(const DeviceCreationDesc& desc, const DeviceCreationD3D12Desc& descD3D12) {
    m_IsWrapped = descD3D12.d3d12Device != nullptr;

    // Get adapter description as early as possible for meaningful error reporting
    m_Desc.adapterDesc = *desc.adapterDesc;

    { // Get adapter
        ComPtr<IDXGIFactory4> dxgiFactory;
        HRESULT hr = CreateDXGIFactory2(desc.enableGraphicsAPIValidation ? DXGI_CREATE_FACTORY_DEBUG : 0, IID_PPV_ARGS(&dxgiFactory));
        if (FAILED(hr) && desc.enableGraphicsAPIValidation) {
            NRI_REPORT_WARNING(this, "DXGI debug factory is unavailable, retrying without DXGI validation");
            hr = CreateDXGIFactory2(0, IID_PPV_ARGS(&dxgiFactory));
        }

        NRI_RETURN_ON_BAD_HRESULT(this, hr, "CreateDXGIFactory2");

        LUID luid = *(LUID*)&desc.adapterDesc->uid.low;
        hr = dxgiFactory->EnumAdapterByLuid(luid, IID_PPV_ARGS(&m_Adapter));
        NRI_RETURN_ON_BAD_HRESULT(this, hr, "IDXGIFactory4::EnumAdapterByLuid");
    }

    // Extensions
    InitializePixExt();
    InitializeDirectStorageExt();

    if (m_Desc.adapterDesc.vendor == Vendor::NVIDIA)
        InitializeNvExt(descD3D12.disableNVAPIInitialization, descD3D12.d3d12Device != nullptr);
    else if (m_Desc.adapterDesc.vendor == Vendor::AMD)
        InitializeAmdExt(descD3D12.agsContext, descD3D12.d3d12Device != nullptr);

    // Device
    ComPtr<ID3D12Device> deviceTemp = (ID3D12Device*)descD3D12.d3d12Device;
    if (!m_IsWrapped) {
        bool isShaderAtomicsI64Supported = false;
        bool isShaderClockSupported = false;
        uint32_t d3dShaderExtRegister = desc.d3dShaderExtRegister ? desc.d3dShaderExtRegister : NRI_SHADER_EXT_REGISTER;
        MaybeUnused(d3dShaderExtRegister);

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
        // Try both runtimes independently before allowing singleton reuse.
        // On AMD, AGS is reserved for the legacy fallback because it cannot create independent devices
        const D3D12ExperimentalFeaturesDesc& experimentalFeatures = desc.d3d12ExperimentalFeatures;
        bool hasExperimentalFeatures = experimentalFeatures.featureNum != 0;
        HRESULT factoryResult = E_FAIL;
        for (uint32_t attempt = 0; attempt < 4 && !deviceTemp; attempt++) {
            const char* path = (attempt & 1) ? nullptr : desc.d3d12AgilitySdkPath;
            if (!(attempt & 1) && !path)
                continue;

            ComPtr<ID3D12DeviceFactory> factory;
            factoryResult = CreateDeviceFactory(path, &factory);

            if (SUCCEEDED(factoryResult) && hasExperimentalFeatures)
                factoryResult = factory->EnableExperimentalFeatures(experimentalFeatures.featureNum, (const IID*)experimentalFeatures.features, const_cast<void*>(experimentalFeatures.configurationData), const_cast<UINT*>(experimentalFeatures.configurationSizes));

            if (SUCCEEDED(factoryResult) && attempt >= 2) {
                D3D12_DEVICE_FACTORY_FLAGS flags = D3D12_DEVICE_FACTORY_FLAG_ALLOW_RETURNING_EXISTING_DEVICE;
                if (hasExperimentalFeatures)
                    flags |= D3D12_DEVICE_FACTORY_FLAG_DISALLOW_STORING_NEW_DEVICE_AS_SINGLETON;
                else
                    flags |= D3D12_DEVICE_FACTORY_FLAG_ALLOW_RETURNING_INCOMPATIBLE_EXISTING_DEVICE;

                factoryResult = factory->SetFlags(flags);
            }

            if (SUCCEEDED(factoryResult)) {
                auto warnings = ConfigureDiagnostics(desc, factory);
                for (const char* warning : warnings) {
                    if (warning)
                        NRI_REPORT_WARNING(this, "%s", warning);
                }

                factoryResult = factory->CreateDevice(m_Adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&deviceTemp));
            }

            if (FAILED(factoryResult)) {
                deviceTemp = nullptr;

                if (path)
                    NRI_REPORT_WARNING(this, "D3D12 factory device creation with AgilitySDK from '%s' failed (0x%08X), retrying the current runtime", path, (uint32_t)factoryResult);
            } else if (attempt >= 2)
                NRI_REPORT_WARNING(this, "Strict D3D12 independence is unavailable, allowing singleton fallback; requested device settings may not be honored");
        }

        if (!deviceTemp && hasExperimentalFeatures) {
            NRI_REPORT_WARNING(this, "Requested D3D12 experimental features could not be enabled (0x%08X); global fallback is disabled", (uint32_t)factoryResult);

            return Result::UNSUPPORTED;
        }

        if (FAILED(factoryResult))
            NRI_REPORT_WARNING(this, "D3D12 factory device creation failed (0x%08X), falling back to process-global configuration", (uint32_t)factoryResult);
#endif

        if (!deviceTemp) {
            std::array<const char*, 2> warnings = {};
            HRESULT hr = S_OK;
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
            HRESULT agilityResult = S_OK;
#endif
#if NRI_ENABLE_AMDAGS
            AGSReturnCode agsResult = AGS_SUCCESS;
#endif

            { // Global configuration and native creation must stay serialized
                std::lock_guard<std::mutex> lock(GetDeviceCreationMutex());

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
                if (desc.d3d12AgilitySdkPath)
                    agilityResult = ApplyAgilitySdkPath(desc.d3d12AgilitySdkPath);
#endif

                warnings = ConfigureDiagnostics(desc, nullptr);

                if (HasAmdExt()) {
#if NRI_ENABLE_AMDAGS
                    AGSDX12DeviceCreationParams deviceCreationParams = {};
                    AGSDX12ExtensionParams extensionsParams = {};
                    AGSDX12ReturnedParams agsParams = {};

                    deviceCreationParams.pAdapter = m_Adapter;
                    deviceCreationParams.iid = __uuidof(ID3D12DeviceBest);
                    deviceCreationParams.FeatureLevel = D3D_FEATURE_LEVEL_11_0;
                    extensionsParams.uavSlot = d3dShaderExtRegister;

                    agsResult = m_AmdExt.CreateDeviceD3D12(m_AmdExt.context, &deviceCreationParams, &extensionsParams, &agsParams);

                    if (agsResult == AGS_SUCCESS && agsParams.pDevice) {
                        deviceTemp = agsParams.pDevice;
                        m_IsAgsDevice = true;
                        isShaderAtomicsI64Supported = agsParams.extensionsSupported.intrinsics19;
                        isShaderClockSupported = agsParams.extensionsSupported.shaderClock;
                    }
#endif
                }

                if (!deviceTemp)
                    hr = D3D12CreateDevice(m_Adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&deviceTemp));
            }

            // User callbacks may reenter NRI, so report only after releasing the creation mutex
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
            if (FAILED(agilityResult))
                NRI_REPORT_WARNING(this, "Failed to apply global AgilitySDK from '%s' (0x%08X), using the current runtime", desc.d3d12AgilitySdkPath, (uint32_t)agilityResult);
#endif
#if NRI_ENABLE_AMDAGS
            if (HasAmdExt() && !m_IsAgsDevice)
                NRI_REPORT_WARNING(this, "AGS device creation failed (%d), retried without AMD extensions", (int32_t)agsResult);
#endif

            for (const char* warning : warnings) {
                if (warning)
                    NRI_REPORT_WARNING(this, "%s", warning);
            }

            NRI_RETURN_ON_BAD_HRESULT(this, hr, "D3D12CreateDevice");
        }

        if (HasNvExt()) {
#if NRI_ENABLE_NVAPI
            NRI_REPORT_ERROR_ON_BAD_NVAPI_STATUS(this, NvAPI_D3D12_SetNvShaderExtnSlotSpace(deviceTemp, d3dShaderExtRegister, 0));
            NRI_REPORT_ERROR_ON_BAD_NVAPI_STATUS(this, NvAPI_D3D12_IsNvShaderExtnOpCodeSupported(deviceTemp, NV_EXTN_OP_UINT64_ATOMIC, &isShaderAtomicsI64Supported));
            NRI_REPORT_ERROR_ON_BAD_NVAPI_STATUS(this, NvAPI_D3D12_IsNvShaderExtnOpCodeSupported(deviceTemp, NV_EXTN_OP_GET_SPECIAL, &isShaderClockSupported));
#endif
        }

        // Start filling here to avoid passing additional arguments into "FillDesc"
        m_Desc.shaderFeatures.atomicsI64 = isShaderAtomicsI64Supported;
        m_Desc.shaderFeatures.clock = isShaderClockSupported;
    }

    // Query latest interface
    m_Version = QueryLatestInterface(deviceTemp, m_Device);
    NRI_REPORT_INFO(this, "Using ID3D12Device%u", m_Version);

    if (desc.enableGraphicsAPIValidation) {
        ComPtr<ID3D12InfoQueueBest> pInfoQueue;
        HRESULT hr = m_Device->QueryInterface(&pInfoQueue);
        if (SUCCEEDED(hr)) {
            if (!desc.disableD3D12BreakOnError) {
                hr = pInfoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, true);
                NRI_RETURN_ON_BAD_HRESULT(this, hr, "ID3D12InfoQueue::SetBreakOnSeverity");

                hr = pInfoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, true);
                NRI_RETURN_ON_BAD_HRESULT(this, hr, "ID3D12InfoQueue::SetBreakOnSeverity");
            }

            // TODO: this code is currently needed to disable known false-positive errors reported by the debug layer
            D3D12_MESSAGE_ID disableMessageIDs[] = {
                // It's almost impossible to match. Doesn't hurt perf on modern HW
                D3D12_MESSAGE_ID_CLEARDEPTHSTENCILVIEW_MISMATCHINGCLEARVALUE,
                D3D12_MESSAGE_ID_CLEARRENDERTARGETVIEW_MISMATCHINGCLEARVALUE,
                D3D12_MESSAGE_ID_CREATEPIPELINELIBRARY_INVALIDLIBRARYBLOB,
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
                // Barrier-only command lists are needed for layout transitions around synchronous host copies.
                // Replacing their synchronization scopes with NONE / NO_ACCESS triggers invalid barrier access validation after a copy
                D3D12_MESSAGE_ID_NON_OPTIMAL_BARRIER_ONLY_EXECUTE_COMMAND_LISTS,
#else
                // Descriptor validation doesn't understand acceleration structures used outside of RAYGEN shaders
                D3D12_MESSAGE_ID_COMMAND_LIST_STATIC_DESCRIPTOR_RESOURCE_DIMENSION_MISMATCH,
#endif
            };

            D3D12_INFO_QUEUE_FILTER filter = {};
            filter.DenyList.pIDList = disableMessageIDs;
            filter.DenyList.NumIDs = GetCountOf(disableMessageIDs);
            hr = pInfoQueue->AddStorageFilterEntries(&filter);
            NRI_RETURN_ON_BAD_HRESULT(this, hr, "ID3D12InfoQueue::AddStorageFilterEntries");

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
            hr = pInfoQueue->RegisterMessageCallback(MessageCallback, D3D12_MESSAGE_CALLBACK_FLAG_NONE, this, &m_CallbackCookie);
            NRI_RETURN_ON_BAD_HRESULT(this, hr, "ID3D12InfoQueue1::RegisterMessageCallback");
#endif

            m_AreDebugMessagesConfigured = true;
        }
    }

    // Create queues
    memset(m_Desc.adapterDesc.queueNum, 0, sizeof(m_Desc.adapterDesc.queueNum)); // patch to reflect available queues

    if (m_IsWrapped) {
        for (uint32_t i = 0; i < descD3D12.queueFamilyNum; i++) {
            const QueueFamilyD3D12Desc& queueFamilyD3D12Desc = descD3D12.queueFamilies[i];
            auto& queueFamily = m_QueueFamilies[(size_t)queueFamilyD3D12Desc.queueType];
            for (uint32_t j = 0; j < queueFamilyD3D12Desc.queueNum; j++) {
                QueueD3D12* queue = nullptr;
                Result result = Result::FAILURE;
                if (queueFamilyD3D12Desc.d3d12Queues) {
                    ID3D12CommandQueue* commandQueue = queueFamilyD3D12Desc.d3d12Queues[j];
                    result = CreateImplementation<QueueD3D12>(queue, commandQueue);
                } else
                    result = CreateImplementation<QueueD3D12>(queue, queueFamilyD3D12Desc.queueType, 0.0f);

                if (result == Result::SUCCESS)
                    queueFamily.push_back(queue);
            }

            m_Desc.adapterDesc.queueNum[(size_t)queueFamilyD3D12Desc.queueType] = queueFamilyD3D12Desc.queueNum;
        }
    } else {
        for (uint32_t i = 0; i < desc.queueFamilyNum; i++) {
            const QueueFamilyDesc& queueFamilyDesc = desc.queueFamilies[i];
            auto& queueFamily = m_QueueFamilies[(size_t)queueFamilyDesc.queueType];
            for (uint32_t j = 0; j < queueFamilyDesc.queueNum; j++) {
                float priority = queueFamilyDesc.queuePriorities ? queueFamilyDesc.queuePriorities[j] : 0.0f;
                QueueD3D12* queue = nullptr;
                Result result = CreateImplementation<QueueD3D12>(queue, queueFamilyDesc.queueType, priority);
                if (result == Result::SUCCESS)
                    queueFamily.push_back(queue);
            }

            m_Desc.adapterDesc.queueNum[(size_t)queueFamilyDesc.queueType] = queueFamilyDesc.queueNum;
        }
    }

    // NV-specific ray tracing features
#if NRI_ENABLE_NVAPI
    if (HasNvExt()) {
        { // Check position fetch support
            bool isSupported = false;
            NRI_REPORT_ERROR_ON_BAD_NVAPI_STATUS(this, NvAPI_D3D12_IsNvShaderExtnOpCodeSupported(m_Device, NV_EXTN_OP_RT_TRIANGLE_OBJECT_POSITIONS, &isSupported));
            m_Desc.shaderFeatures.rayTracingPositionFetch = isSupported;
        }

        // Enable ray tracing validation
        if (desc.enableD3D12RayTracingValidation) {
            NvAPI_Status status = NvAPI_D3D12_EnableRaytracingValidation(m_Device, NVAPI_D3D12_RAYTRACING_VALIDATION_FLAG_NONE);
            if (status != NVAPI_OK)
                NRI_REPORT_WARNING(this, "Ray tracing validation is disabled, because 'NvAPI_D3D12_EnableRaytracingValidation()' failed, result = %d (requires envvar \"NV_ALLOW_RAYTRACING_VALIDATION=1\")", (int32_t)status);
            else {
                void* callbackHandle = nullptr;
                status = NvAPI_D3D12_RegisterRaytracingValidationMessageCallback(m_Device, NvapiMessageCallback, this, &callbackHandle);

                if (status == NVAPI_OK)
                    m_CallbackHandle = callbackHandle;
                else
                    NRI_REPORT_WARNING(this, "NvAPI_D3D12_RegisterRaytracingValidationMessageCallback() failed, result = %d", (int32_t)status);
            }

            // TODO: if enabled, call "NvAPI_D3D12_FlushRaytracingValidationMessages()" after each submit? present? DEVICE_LOST?
        }
    }
#endif

    { // Create zero buffer
        D3D12_RESOURCE_DESC zeroBufferDesc = {};
        zeroBufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        zeroBufferDesc.Width = desc.d3dZeroBufferSize ? desc.d3dZeroBufferSize : NRI_ZERO_BUFFER_SIZE;
        zeroBufferDesc.Height = 1;
        zeroBufferDesc.DepthOrArraySize = 1;
        zeroBufferDesc.MipLevels = 1;
        zeroBufferDesc.SampleDesc.Count = 1;
        zeroBufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        zeroBufferDesc.Flags = D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;

        D3D12_HEAP_PROPERTIES heapProps = {};
        heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;
        heapProps.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
        heapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
        heapProps.CreationNodeMask = NODE_MASK;
        heapProps.VisibleNodeMask = NODE_MASK;

        HRESULT hr = m_Device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &zeroBufferDesc, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&m_ZeroBuffer)); // yes, create zero-ed
        NRI_RETURN_ON_BAD_HRESULT(this, hr, "ID3D12Device::CreateCommittedResource");
    }

    m_IsMemoryZeroInitializationEnabled = desc.enableMemoryZeroInitialization;

    InitializeAntiLag();
    FillDesc(desc.disableD3D12EnhancedBarriers);

    m_DispatchCommandSignature = CreateCommandSignature(D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH, sizeof(DispatchDesc), nullptr, ROOT_CONSTANT_UNUSED, ROOT_CONSTANT_UNUSED);
    if (m_Desc.tiers.rayTracing >= 2)
        m_DispatchRaysCommandSignature = CreateCommandSignature(D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_RAYS, sizeof(DispatchRaysIndirectDesc), nullptr, ROOT_CONSTANT_UNUSED, ROOT_CONSTANT_UNUSED);

    HRESULT hr = CreateVma();
    NRI_RETURN_ON_BAD_HRESULT(this, hr, "D3D12MA::CreateAllocator");

    // Is device lost?
    hr = m_Device->GetDeviceRemovedReason() == S_OK ? S_OK : DXGI_ERROR_DEVICE_REMOVED;
    NRI_RETURN_ON_BAD_HRESULT(this, hr, "Create");

    return FillFunctionTable(m_iCore);
}

Result DeviceD3D12::CreateDefaultDrawSignatures(const PipelineLayoutD3D12& pipelineLayout) {
    ExclusiveScope lock(m_CommandSignatureLock);

    ID3D12RootSignature* rootSignature = pipelineLayout;

    // Draw parameters
    bool enableDrawParametersEmulation = pipelineLayout.IsDrawParametersEmulationEnabled();
    uint32_t drawParametersRootConstantIndex = enableDrawParametersEmulation ? pipelineLayout.GetDrawParametersRootConstantIndex() : ROOT_CONSTANT_UNUSED;
    uint32_t drawStride = enableDrawParametersEmulation ? sizeof(DrawBaseDesc) : sizeof(DrawDesc);
    uint32_t drawIndexedStride = enableDrawParametersEmulation ? sizeof(DrawIndexedBaseDesc) : sizeof(DrawIndexedDesc);

    // Draw index
    bool enableDrawIndexEmulation = pipelineLayout.IsDrawIndexEmulationEnabled();
    uint32_t drawIndexRootConstantIndex = enableDrawIndexEmulation ? pipelineLayout.GetDrawIndexRootConstantIndex() : ROOT_CONSTANT_UNUSED;

    // Draw signature
    ComPtr<ID3D12CommandSignature> drawCommandSignature = CreateCommandSignature(D3D12_INDIRECT_ARGUMENT_TYPE_DRAW, drawStride, rootSignature, drawParametersRootConstantIndex, drawIndexRootConstantIndex);
    if (!drawCommandSignature)
        return Result::FAILURE;

    auto key = HashRootSignatureAndStride(rootSignature, drawStride);
    m_DrawCommandSignatures.emplace(key, drawCommandSignature);

    ComPtr<ID3D12CommandSignature> drawIndexedCommandSignature = CreateCommandSignature(D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED, drawIndexedStride, rootSignature, drawParametersRootConstantIndex, drawIndexRootConstantIndex);
    if (!drawIndexedCommandSignature)
        return Result::FAILURE;

    key = HashRootSignatureAndStride(rootSignature, drawIndexedStride);
    m_DrawIndexedCommandSignatures.emplace(key, drawIndexedCommandSignature);

    return Result::SUCCESS;
}

Result DeviceD3D12::GetDescriptorHandle(D3D12_DESCRIPTOR_HEAP_TYPE type, DescriptorHandle& descriptorHandle) {
    ExclusiveScope lock1(m_FreeDescriptorLocks[type]);

    descriptorHandle = {};

    // Create a new descriptor heap if there is no a free descriptor
    auto& freeDescriptors = m_FreeDescriptors[type];
    if (freeDescriptors.empty()) {
        ExclusiveScope lock2(m_DescriptorHeapLock);

        // Can't create a new heap because the index doesn't fit into "DESCRIPTOR_HANDLE_HEAP_INDEX_BIT_NUM" bits
        size_t heapIndex = m_DescriptorHeaps.size();
        if (heapIndex >= (1 << DESCRIPTOR_HANDLE_HEAP_INDEX_BIT_NUM))
            return Result::OUT_OF_MEMORY;

        // Create a new batch of descriptors
        D3D12_DESCRIPTOR_HEAP_DESC desc = {};
        desc.Type = type;
        desc.NumDescriptors = DESCRIPTORS_BATCH_SIZE;
        desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        desc.NodeMask = NODE_MASK;

        ComPtr<ID3D12DescriptorHeap> descriptorHeap;
        HRESULT hr = m_Device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&descriptorHeap));
        NRI_RETURN_ON_BAD_HRESULT(this, hr, "ID3D12Device::CreateDescriptorHeap");

        DescriptorHeapDescD3D12 descriptorHeapDesc = {};
        descriptorHeapDesc.heap = descriptorHeap;
        descriptorHeapDesc.baseHandleCPU = descriptorHeap->GetCPUDescriptorHandleForHeapStart().ptr;
        descriptorHeapDesc.descriptorSize = m_Device->GetDescriptorHandleIncrementSize(type);
        m_DescriptorHeaps.push_back(descriptorHeapDesc);

        // Add the new batch of free descriptors
        freeDescriptors.reserve(desc.NumDescriptors);

        for (uint32_t i = 0; i < desc.NumDescriptors; i++) {
            DescriptorHandle handle = {};
            handle.heapType = type;
            handle.heapIndex = heapIndex;
            handle.heapOffsetPlusOne = i + 1;

            freeDescriptors.push_back(handle);
        }
    }

    // Reserve and return one descriptor
    descriptorHandle = freeDescriptors.back();
    freeDescriptors.pop_back();

    return Result::SUCCESS;
}

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
HRESULT DeviceD3D12::ApplyAgilitySdkPath(const char* agilitySdkPath) {
    auto getInterface = GetInterfaceFunction();
    if (!getInterface)
        return DXGI_ERROR_UNSUPPORTED;

    bool hasGlobalState = GetModuleHandleW(L"D3D12Core.dll") != nullptr;
    ComPtr<ID3D12SDKConfiguration1> sdkConfiguration;
    ComPtr<ID3D12DeviceFactory> deviceFactory;
    HRESULT hr = getInterface(CLSID_D3D12SDKConfiguration, IID_PPV_ARGS(&sdkConfiguration));
    if (FAILED(hr))
        return hr;

    hr = sdkConfiguration->CreateDeviceFactory(NRI_AGILITY_SDK_VERSION_MAJOR, agilitySdkPath, IID_PPV_ARGS(&deviceFactory));
    if (FAILED(hr))
        return hr;

    // Without a loaded runtime, "InitializeFromGlobalState" can return "D3D12_ERROR_INVALID_REDIST"
    hr = deviceFactory->InitializeFromGlobalState();
    if (FAILED(hr) && (hasGlobalState || hr != D3D12_ERROR_INVALID_REDIST))
        return hr;

    return deviceFactory->ApplyToGlobalState();
}
#endif

D3D12_HEAP_TYPE DeviceD3D12::GetHeapType(MemoryLocation memoryLocation) const {
    if (memoryLocation == MemoryLocation::DEVICE_UPLOAD && m_Desc.memory.deviceUploadHeapSize == 0)
        memoryLocation = MemoryLocation::HOST_UPLOAD;

    return g_HeapTypes[(size_t)memoryLocation];
}

DescriptorHandleCPU DeviceD3D12::GetDescriptorHandleCPU(const DescriptorHandle& descriptorHandle) {
    ExclusiveScope lock(m_DescriptorHeapLock);

    const DescriptorHeapDescD3D12& descriptorHeapDesc = m_DescriptorHeaps[descriptorHandle.heapIndex];
    DescriptorHandleCPU descriptorHandleCPU = descriptorHeapDesc.baseHandleCPU + (descriptorHandle.heapOffsetPlusOne - 1) * descriptorHeapDesc.descriptorSize;

    return descriptorHandleCPU;
}

ID3D12CommandSignature* DeviceD3D12::GetDrawCommandSignature(const PipelineLayoutD3D12* pipelineLayout, uint32_t stride) {
    ExclusiveScope lock(m_CommandSignatureLock);

    ID3D12RootSignature* rootSignature = *pipelineLayout;
    auto key = HashRootSignatureAndStride(rootSignature, stride);
    auto commandSignatureIt = m_DrawCommandSignatures.find(key);
    if (commandSignatureIt != m_DrawCommandSignatures.end())
        return commandSignatureIt->second;

    bool enableDrawParametersEmulation = pipelineLayout->IsDrawParametersEmulationEnabled();
    bool enableDrawIndexEmulation = pipelineLayout->IsDrawIndexEmulationEnabled();
    uint32_t drawParametersRootConstantIndex = enableDrawParametersEmulation ? pipelineLayout->GetDrawParametersRootConstantIndex() : ROOT_CONSTANT_UNUSED;
    uint32_t drawIndexRootConstantIndex = enableDrawIndexEmulation ? pipelineLayout->GetDrawIndexRootConstantIndex() : ROOT_CONSTANT_UNUSED;
    ComPtr<ID3D12CommandSignature> commandSignature = CreateCommandSignature(D3D12_INDIRECT_ARGUMENT_TYPE_DRAW, stride, rootSignature, drawParametersRootConstantIndex, drawIndexRootConstantIndex);
    m_DrawCommandSignatures[key] = commandSignature;

    return commandSignature;
}

ID3D12CommandSignature* DeviceD3D12::GetDrawIndexedCommandSignature(const PipelineLayoutD3D12* pipelineLayout, uint32_t stride) {
    ExclusiveScope lock(m_CommandSignatureLock);

    ID3D12RootSignature* rootSignature = *pipelineLayout;
    auto key = HashRootSignatureAndStride(rootSignature, stride);
    auto commandSignatureIt = m_DrawIndexedCommandSignatures.find(key);
    if (commandSignatureIt != m_DrawIndexedCommandSignatures.end())
        return commandSignatureIt->second;

    bool enableDrawParametersEmulation = pipelineLayout->IsDrawParametersEmulationEnabled();
    bool enableDrawIndexEmulation = pipelineLayout->IsDrawIndexEmulationEnabled();
    uint32_t drawParametersRootConstantIndex = enableDrawParametersEmulation ? pipelineLayout->GetDrawParametersRootConstantIndex() : ROOT_CONSTANT_UNUSED;
    uint32_t drawIndexRootConstantIndex = enableDrawIndexEmulation ? pipelineLayout->GetDrawIndexRootConstantIndex() : ROOT_CONSTANT_UNUSED;
    ComPtr<ID3D12CommandSignature> commandSignature = CreateCommandSignature(D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED, stride, rootSignature, drawParametersRootConstantIndex, drawIndexRootConstantIndex);
    m_DrawIndexedCommandSignatures[key] = commandSignature;

    return commandSignature;
}

ID3D12CommandSignature* DeviceD3D12::GetDrawMeshCommandSignature(uint32_t stride) {
    ExclusiveScope lock(m_CommandSignatureLock);

    auto commandSignatureIt = m_DrawMeshCommandSignatures.find(stride);
    if (commandSignatureIt != m_DrawMeshCommandSignatures.end())
        return commandSignatureIt->second;

    ComPtr<ID3D12CommandSignature> commandSignature = CreateCommandSignature(D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_MESH, stride, nullptr, ROOT_CONSTANT_UNUSED, ROOT_CONSTANT_UNUSED);
    m_DrawMeshCommandSignatures[stride] = commandSignature;

    return commandSignature;
}

ID3D12CommandSignature* DeviceD3D12::GetDispatchRaysCommandSignature() const {
    return m_DispatchRaysCommandSignature.GetInterface();
}

ID3D12CommandSignature* DeviceD3D12::GetDispatchCommandSignature() const {
    return m_DispatchCommandSignature.GetInterface();
}

void DeviceD3D12::Destruct() {
    Destroy(GetAllocationCallbacks(), this);
}

Result DeviceD3D12::ReportDeviceLostInfo(DeviceLostDump& deviceLostDump) {
    deviceLostDump = {};

    ID3D12Device* nativeDevice = GetNativeObject();
    HRESULT deviceRemovedReason = nativeDevice->GetDeviceRemovedReason();
    if (deviceRemovedReason != S_OK) {
        NRI_REPORT_DEVICE_LOST_INFO(this, "[DeviceLost] GetDeviceRemovedReason: 0x%08X, result=%d", (uint32_t)deviceRemovedReason, (int32_t)GetResultFromHRESULT(deviceRemovedReason));
        ReportDred(nativeDevice);
    }

    return Result::SUCCESS;
}

NRI_INLINE Result DeviceD3D12::CreateCommittedBuffer(MemoryLocation memoryLocation, float priority, const BufferDesc& bufferDesc, Buffer*& buffer) {
    Result result = CreateImplementation<BufferD3D12>(buffer, bufferDesc);

    if (result == Result::SUCCESS)
        result = ((BufferD3D12*)buffer)->Allocate(memoryLocation, priority, true);

    if (result != Result::SUCCESS) {
        Destroy((BufferD3D12*)buffer);
        buffer = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceD3D12::CreateCommittedTexture(MemoryLocation memoryLocation, float priority, const TextureDesc& textureDesc, Texture*& texture) {
    Result result = CreateImplementation<TextureD3D12>(texture, textureDesc);

    if (result == Result::SUCCESS)
        result = ((TextureD3D12*)texture)->Allocate(memoryLocation, priority, true);

    if (result != Result::SUCCESS) {
        Destroy((TextureD3D12*)texture);
        texture = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceD3D12::CreatePlacedBuffer(Memory* memory, uint64_t offset, const BufferDesc& bufferDesc, Buffer*& buffer) {
    Result result = CreateImplementation<BufferD3D12>(buffer, bufferDesc);

    if (result == Result::SUCCESS) {
        if (memory)
            result = ((BufferD3D12*)buffer)->BindMemory(*(MemoryD3D12*)memory, offset);
        else
            result = ((BufferD3D12*)buffer)->Allocate((MemoryLocation)offset, 0.0f, false);
    }

    if (result != Result::SUCCESS) {
        Destroy((BufferD3D12*)buffer);
        buffer = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceD3D12::CreatePlacedTexture(Memory* memory, uint64_t offset, const TextureDesc& textureDesc, Texture*& texture) {
    Result result = CreateImplementation<TextureD3D12>(texture, textureDesc);

    if (result == Result::SUCCESS) {
        if (memory)
            result = ((TextureD3D12*)texture)->BindMemory(*(MemoryD3D12*)memory, offset);
        else
            result = ((TextureD3D12*)texture)->Allocate((MemoryLocation)offset, 0.0f, false);
    }

    if (result != Result::SUCCESS) {
        Destroy((TextureD3D12*)texture);
        texture = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceD3D12::CreateCommittedAccelerationStructure(MemoryLocation memoryLocation, float priority, const AccelerationStructureDesc& accelerationStructureDesc, AccelerationStructure*& accelerationStructure) {
    Result result = CreateImplementation<AccelerationStructureD3D12>(accelerationStructure, accelerationStructureDesc);

    if (result == Result::SUCCESS)
        result = ((AccelerationStructureD3D12*)accelerationStructure)->Allocate(memoryLocation, priority, true);

    if (result != Result::SUCCESS) {
        Destroy((AccelerationStructureD3D12*)accelerationStructure);
        accelerationStructure = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceD3D12::CreateCommittedMicromap(MemoryLocation memoryLocation, float priority, const MicromapDesc& micromapDesc, Micromap*& micromap) {
    Result result = CreateImplementation<MicromapD3D12>(micromap, micromapDesc);

    if (result == Result::SUCCESS)
        result = ((MicromapD3D12*)micromap)->Allocate(memoryLocation, priority, true);

    if (result != Result::SUCCESS) {
        Destroy((MicromapD3D12*)micromap);
        micromap = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceD3D12::CreatePlacedAccelerationStructure(Memory* memory, uint64_t offset, const AccelerationStructureDesc& accelerationStructureDesc, AccelerationStructure*& accelerationStructure) {
    Result result = CreateImplementation<AccelerationStructureD3D12>(accelerationStructure, accelerationStructureDesc);

    if (result == Result::SUCCESS) {
        if (memory)
            result = ((AccelerationStructureD3D12*)accelerationStructure)->BindMemory(*(MemoryD3D12*)memory, offset);
        else
            result = ((AccelerationStructureD3D12*)accelerationStructure)->Allocate((MemoryLocation)offset, 0.0f, false);
    }

    if (result != Result::SUCCESS) {
        Destroy((AccelerationStructureD3D12*)accelerationStructure);
        accelerationStructure = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceD3D12::CreatePlacedMicromap(Memory* memory, uint64_t offset, const MicromapDesc& micromapDesc, Micromap*& micromap) {
    Result result = CreateImplementation<MicromapD3D12>(micromap, micromapDesc);

    if (result == Result::SUCCESS) {
        if (memory)
            result = ((MicromapD3D12*)micromap)->BindMemory(*(MemoryD3D12*)memory, offset);
        else
            result = ((MicromapD3D12*)micromap)->Allocate((MemoryLocation)offset, 0.0f, false);
    }

    if (result != Result::SUCCESS) {
        Destroy((MicromapD3D12*)micromap);
        micromap = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceD3D12::GetQueue(QueueType queueType, uint32_t queueIndex, Queue*& queue) {
    const auto& queueFamily = m_QueueFamilies[(uint32_t)queueType];
    if (queueFamily.empty())
        return Result::UNSUPPORTED;

    if (queueIndex < queueFamily.size()) {
        queue = (Queue*)m_QueueFamilies[(uint32_t)queueType].at(queueIndex);
        return Result::SUCCESS;
    }

    return Result::INVALID_ARGUMENT;
}

NRI_INLINE Result DeviceD3D12::WaitIdle() {
    for (auto& queueFamily : m_QueueFamilies) {
        for (auto queue : queueFamily) {
            Result result = queue->WaitIdle();
            if (result != Result::SUCCESS)
                return result;
        }
    }

    return Result::SUCCESS;
}

Result DeviceD3D12::UploadHostMemoryToTexture(QueueD3D12& queue, const UploadHostMemoryToTextureDesc* copyDescs, uint32_t copyDescNum) {
    if (!copyDescNum)
        return Result::SUCCESS;

    TransferContextD3D12* context = nullptr;
    Result result = AcquireTransferContext(queue, context);
    if (result != Result::SUCCESS)
        return result;

    Scratch<HostCopyLayoutD3D12> layouts = NRI_ALLOCATE_SCRATCH(*this, HostCopyLayoutD3D12, copyDescNum);
    uint64_t stagingSize = 0;
    for (uint32_t i = 0; i < copyDescNum; i++) {
        const UploadHostMemoryToTextureDesc& copyDesc = copyDescs[i];
        layouts[i] = GetHostCopyLayout(*(TextureD3D12*)copyDesc.dstTexture, copyDesc.dstRegion, stagingSize);
    }

    result = context->EnsureUploadBuffer(stagingSize);
    if (result == Result::SUCCESS) {
        uint8_t* stagingData = (uint8_t*)context->GetUploadBuffer().Map(0);
        for (uint32_t i = 0; i < copyDescNum; i++) {
            const UploadHostMemoryToTextureDesc& copyDesc = copyDescs[i];
            const HostCopyLayoutD3D12& layout = layouts[i];
            uint32_t srcRowPitch = copyDesc.srcRowPitch ? copyDesc.srcRowPitch : layout.rowSize;
            uint32_t srcSlicePitch = copyDesc.srcSlicePitch ? copyDesc.srcSlicePitch : srcRowPitch * layout.rowNum;
            CopyTextureData(stagingData + layout.dataLayout.offset, layout.dataLayout.rowPitch, layout.slicePitch, copyDesc.srcData, srcRowPitch, srcSlicePitch, layout.rowSize, layout.rowNum, layout.depth);
        }

        result = context->GetCommandBuffer().Begin(nullptr);
    }

    if (result == Result::SUCCESS) {
        bool restoreCommon = !m_Desc.features.enhancedBarriers && queue.GetType() != D3D12_COMMAND_LIST_TYPE_COPY;
        Scratch<D3D12_RESOURCE_BARRIER> restorationBarriers = NRI_ALLOCATE_SCRATCH(*this, D3D12_RESOURCE_BARRIER, restoreCommon ? copyDescNum : 0);
        Map<std::pair<uintptr_t, uint32_t>, bool> copiedSubresources(GetStdAllocator());
        uint32_t restorationBarrierNum = 0;

        for (uint32_t i = 0; i < copyDescNum; i++) {
            const UploadHostMemoryToTextureDesc& copyDesc = copyDescs[i];

            if (m_Desc.features.enhancedBarriers) {
                const TextureD3D12& texture = *(TextureD3D12*)copyDesc.dstTexture;
                uint32_t subresource = GetSubresourceIndex(copyDesc.dstRegion.layerOffset, texture.GetDesc().layerNum, copyDesc.dstRegion.mipOffset, texture.GetDesc().mipNum, copyDesc.dstRegion.planes);
                bool isRepeatedSubresource = !copiedSubresources.emplace(std::pair<uintptr_t, uint32_t>{(uintptr_t)&texture, subresource}, true).second;
                if (isRepeatedSubresource) {
                    TextureBarrierDesc textureBarrier = {};
                    textureBarrier.texture = copyDesc.dstTexture;
                    textureBarrier.mipOffset = copyDesc.dstRegion.mipOffset;
                    textureBarrier.mipNum = 1;
                    textureBarrier.layerOffset = copyDesc.dstRegion.layerOffset;
                    textureBarrier.layerNum = 1;
                    textureBarrier.planes = copyDesc.dstRegion.planes;
                    textureBarrier.before = {AccessBits::COPY_DESTINATION, Layout::GENERAL, StageBits::COPY};
                    textureBarrier.after = textureBarrier.before;

                    BarrierDesc barrierDesc = {};
                    barrierDesc.textures = &textureBarrier;
                    barrierDesc.textureNum = 1;
                    context->GetCommandBuffer().Barrier(barrierDesc);
                }
            }

            context->GetCommandBuffer().UploadBufferToTexture(*copyDesc.dstTexture, copyDesc.dstRegion, (Buffer&)context->GetUploadBuffer(), layouts[i].dataLayout);

            if (restoreCommon) {
                const TextureD3D12& texture = *(TextureD3D12*)copyDesc.dstTexture;
                ID3D12Resource* resource = texture;
                D3D12_RESOURCE_DESC resourceDesc = resource->GetDesc();
                if (!(resourceDesc.Flags & D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS)) {
                    D3D12_RESOURCE_BARRIER barrier = {};
                    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                    barrier.Transition.pResource = resource;
                    barrier.Transition.Subresource = GetSubresourceIndex(copyDesc.dstRegion.layerOffset, texture.GetDesc().layerNum, copyDesc.dstRegion.mipOffset, texture.GetDesc().mipNum, copyDesc.dstRegion.planes);
                    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
                    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COMMON;
                    restorationBarriers[restorationBarrierNum++] = barrier;
                }
            }
        }

        if (restorationBarrierNum) {
            D3D12_RESOURCE_BARRIER* restorationBarriersBegin = restorationBarriers;
            std::sort(restorationBarriersBegin, restorationBarriersBegin + restorationBarrierNum, [](const D3D12_RESOURCE_BARRIER& a, const D3D12_RESOURCE_BARRIER& b) {
                uintptr_t resourceA = (uintptr_t)a.Transition.pResource;
                uintptr_t resourceB = (uintptr_t)b.Transition.pResource;

                return resourceA == resourceB ? a.Transition.Subresource < b.Transition.Subresource : resourceA < resourceB;
            });

            D3D12_RESOURCE_BARRIER* end = std::unique(restorationBarriersBegin, restorationBarriersBegin + restorationBarrierNum, [](const D3D12_RESOURCE_BARRIER& a, const D3D12_RESOURCE_BARRIER& b) {
                return a.Transition.pResource == b.Transition.pResource && a.Transition.Subresource == b.Transition.Subresource;
            });

            uint32_t barrierNum = (uint32_t)(end - restorationBarriersBegin);
            ID3D12GraphicsCommandList* commandList = context->GetCommandBuffer().GetGraphicsCommandList();
            commandList->ResourceBarrier(barrierNum, restorationBarriersBegin);
        }

        result = context->GetCommandBuffer().End();
    }

    if (result == Result::SUCCESS)
        result = context->SubmitAndWait(queue);

    ReleaseTransferContext(*context);

    return result;
}

Result DeviceD3D12::ReadbackTextureToHostMemory(QueueD3D12& queue, const ReadbackTextureToHostMemoryDesc* copyDescs, uint32_t copyDescNum) {
    if (!copyDescNum)
        return Result::SUCCESS;

    TransferContextD3D12* context = nullptr;
    Result result = AcquireTransferContext(queue, context);
    if (result != Result::SUCCESS)
        return result;

    Scratch<HostCopyLayoutD3D12> layouts = NRI_ALLOCATE_SCRATCH(*this, HostCopyLayoutD3D12, copyDescNum);
    uint64_t stagingSize = 0;
    for (uint32_t i = 0; i < copyDescNum; i++) {
        const ReadbackTextureToHostMemoryDesc& copyDesc = copyDescs[i];
        layouts[i] = GetHostCopyLayout(*(TextureD3D12*)copyDesc.srcTexture, copyDesc.srcRegion, stagingSize);
    }

    result = context->EnsureReadbackBuffer(stagingSize);
    if (result == Result::SUCCESS)
        result = context->GetCommandBuffer().Begin(nullptr);

    if (result == Result::SUCCESS) {
        // COPY queues can access COPY_SOURCE / COPY_DESTINATION directly from GENERAL / COMMON and decay back to COMMON on submission completion
        for (uint32_t i = 0; i < copyDescNum; i++) {
            const ReadbackTextureToHostMemoryDesc& copyDesc = copyDescs[i];
            context->GetCommandBuffer().ReadbackTextureToBuffer((Buffer&)context->GetReadbackBuffer(), layouts[i].dataLayout, *copyDesc.srcTexture, copyDesc.srcRegion);
        }

        result = context->GetCommandBuffer().End();
    }

    if (result == Result::SUCCESS)
        result = context->SubmitAndWait(queue);

    if (result == Result::SUCCESS) {
        const uint8_t* stagingData = (const uint8_t*)context->GetReadbackBuffer().Map(0);
        for (uint32_t i = 0; i < copyDescNum; i++) {
            const ReadbackTextureToHostMemoryDesc& copyDesc = copyDescs[i];
            const HostCopyLayoutD3D12& layout = layouts[i];
            uint32_t dstRowPitch = copyDesc.dstRowPitch ? copyDesc.dstRowPitch : layout.rowSize;
            uint32_t dstSlicePitch = copyDesc.dstSlicePitch ? copyDesc.dstSlicePitch : dstRowPitch * layout.rowNum;
            CopyTextureData(copyDesc.dstData, dstRowPitch, dstSlicePitch, stagingData + layout.dataLayout.offset, layout.dataLayout.rowPitch, layout.slicePitch, layout.rowSize, layout.rowNum, layout.depth);
        }
    }

    ReleaseTransferContext(*context);

    return result;
}

#define UPDATE_SUPPORT_BITS(required, optional, bit) \
    if ((formatSupport.Support1 & (required)) == (required) && ((formatSupport.Support1 & (optional)) != 0 || (optional) == 0)) \
        supportBits |= bit;

#define UPDATE_SUPPORT2_BITS(optional, bit) \
    if ((formatSupport.Support2 & (optional)) != 0) \
        supportBits |= bit;

NRI_INLINE FormatSupportBits DeviceD3D12::GetFormatSupport(Format format) const {
    DXGI_FORMAT dxgiFormat = GetDxgiFormat(format).typed;
    if (dxgiFormat == DXGI_FORMAT_UNKNOWN)
        return FormatSupportBits::UNSUPPORTED;

    D3D12_FEATURE_DATA_FORMAT_SUPPORT formatSupport = {dxgiFormat};
    HRESULT hr = CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &formatSupport, sizeof(formatSupport));
    FormatSupportBits supportBits = FormatSupportBits::UNSUPPORTED;
    if (SUCCEEDED(hr)) {
        UPDATE_SUPPORT_BITS(0, D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE | D3D12_FORMAT_SUPPORT1_SHADER_LOAD, FormatSupportBits::TEXTURE);
        UPDATE_SUPPORT_BITS(D3D12_FORMAT_SUPPORT1_TYPED_UNORDERED_ACCESS_VIEW, 0, FormatSupportBits::STORAGE_TEXTURE);
        UPDATE_SUPPORT_BITS(D3D12_FORMAT_SUPPORT1_RENDER_TARGET, 0, FormatSupportBits::COLOR_ATTACHMENT);
        UPDATE_SUPPORT_BITS(D3D12_FORMAT_SUPPORT1_DEPTH_STENCIL, 0, FormatSupportBits::DEPTH_STENCIL_ATTACHMENT);
        UPDATE_SUPPORT_BITS(D3D12_FORMAT_SUPPORT1_BLENDABLE, 0, FormatSupportBits::BLEND);

        const FormatProps& formatProps = GetFormatProps(format);
        if (!formatProps.isDepth && !formatProps.isStencil) {
            constexpr uint32_t textureSupport = D3D12_FORMAT_SUPPORT1_TEXTURE1D | D3D12_FORMAT_SUPPORT1_TEXTURE2D | D3D12_FORMAT_SUPPORT1_TEXTURE3D | D3D12_FORMAT_SUPPORT1_TEXTURECUBE;
            UPDATE_SUPPORT_BITS(0, textureSupport, FormatSupportBits::HOST_COPY);
        }

        UPDATE_SUPPORT_BITS(D3D12_FORMAT_SUPPORT1_BUFFER, D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE | D3D12_FORMAT_SUPPORT1_SHADER_LOAD, FormatSupportBits::BUFFER);
        UPDATE_SUPPORT_BITS(D3D12_FORMAT_SUPPORT1_BUFFER | D3D12_FORMAT_SUPPORT1_TYPED_UNORDERED_ACCESS_VIEW, 0, FormatSupportBits::STORAGE_BUFFER);
        UPDATE_SUPPORT_BITS(D3D12_FORMAT_SUPPORT1_IA_VERTEX_BUFFER, 0, FormatSupportBits::VERTEX_BUFFER);
        UPDATE_SUPPORT_BITS(D3D12_FORMAT_SUPPORT1_MULTISAMPLE_RESOLVE, 0, FormatSupportBits::MULTISAMPLE_RESOLVE);

        constexpr uint32_t anyAtomics = D3D12_FORMAT_SUPPORT2_UAV_ATOMIC_ADD
            | D3D12_FORMAT_SUPPORT2_UAV_ATOMIC_BITWISE_OPS
            | D3D12_FORMAT_SUPPORT2_UAV_ATOMIC_COMPARE_STORE_OR_COMPARE_EXCHANGE
            | D3D12_FORMAT_SUPPORT2_UAV_ATOMIC_EXCHANGE
            | D3D12_FORMAT_SUPPORT2_UAV_ATOMIC_SIGNED_MIN_OR_MAX
            | D3D12_FORMAT_SUPPORT2_UAV_ATOMIC_UNSIGNED_MIN_OR_MAX;

        if (supportBits & FormatSupportBits::STORAGE_TEXTURE)
            UPDATE_SUPPORT2_BITS(anyAtomics, FormatSupportBits::STORAGE_TEXTURE_ATOMICS);

        if (supportBits & FormatSupportBits::STORAGE_BUFFER)
            UPDATE_SUPPORT2_BITS(anyAtomics, FormatSupportBits::STORAGE_BUFFER_ATOMICS);

        // Sparse depth-stencil textures are not exposed
        bool isSparse = m_Desc.tiers.sparseResources && !formatProps.isDepth && !formatProps.isStencil && (formatSupport.Support2 & D3D12_FORMAT_SUPPORT2_TILED);

        if (isSparse && (formatSupport.Support1 & D3D12_FORMAT_SUPPORT1_TEXTURE2D))
            supportBits |= FormatSupportBits::SPARSE;

        if (isSparse && m_Desc.tiers.sparseResources >= 3 && (formatSupport.Support1 & D3D12_FORMAT_SUPPORT1_TEXTURE3D))
            supportBits |= FormatSupportBits::SPARSE_3D;

        D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS qualityLevels = {dxgiFormat};
        for (uint32_t i = 0; i < 3; i++) {
            qualityLevels.SampleCount = 2 << i;
            if (SUCCEEDED(CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &qualityLevels, sizeof(qualityLevels))) && qualityLevels.NumQualityLevels > 0)
                supportBits |= (FormatSupportBits)((uint32_t)FormatSupportBits::MULTISAMPLE_2X << i);
        }
    }

    // D3D requires only "unorm / snorm" specification, not a fully qualified format like in VK
    if (supportBits & (FormatSupportBits::STORAGE_TEXTURE | FormatSupportBits::STORAGE_BUFFER))
        supportBits |= FormatSupportBits::STORAGE_READ_WITHOUT_FORMAT | FormatSupportBits::STORAGE_WRITE_WITHOUT_FORMAT;

    return supportBits;
}

#undef UPDATE_SUPPORT_BITS
#undef UPDATE_SUPPORT2_BITS

void DeviceD3D12::ReportDredAllocationList(const char* listName, const D3D12_DRED_ALLOCATION_NODE1* head) const {
    uint32_t index = 0;
    for (const D3D12_DRED_ALLOCATION_NODE1* node = head; node; node = node->pNext, index++) {
        char allocationName[NRI_MAX_MESSAGE_LENGTH];
        NRI_REPORT_DEVICE_LOST_INFO(this, "[DeviceLost] %s[%u]: type=%u name=%s", listName, index, (uint32_t)node->AllocationType, GetDredObjectName(node->ObjectNameA, node->ObjectNameW, allocationName, sizeof(allocationName)));
    }
}

void DeviceD3D12::ReportDred(ID3D12Device* nativeDevice) const {
    ComPtr<ID3D12DeviceRemovedExtendedData1> dred1;
    if (FAILED(nativeDevice->QueryInterface(IID_PPV_ARGS(&dred1))) || !dred1)
        return;

    ComPtr<ID3D12DeviceRemovedExtendedData2> dred2;
    if (SUCCEEDED(nativeDevice->QueryInterface(IID_PPV_ARGS(&dred2))) && dred2) {
        D3D12_DRED_DEVICE_STATE deviceState = dred2->GetDeviceState();
        NRI_REPORT_DEVICE_LOST_INFO(this, "[DeviceLost] Device state: %s", GetDredDeviceStateName(deviceState));
    }

    D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT1 breadcrumbs = {};
    if (SUCCEEDED(dred1->GetAutoBreadcrumbsOutput1(&breadcrumbs))) {
        uint32_t nodeIndex = 0;
        for (const D3D12_AUTO_BREADCRUMB_NODE1* node = breadcrumbs.pHeadAutoBreadcrumbNode; node; node = node->pNext, nodeIndex++) {
            uint32_t completedBreadcrumb = node->pLastBreadcrumbValue ? *node->pLastBreadcrumbValue : 0;
            char queueName[NRI_MAX_MESSAGE_LENGTH];
            char commandListName[NRI_MAX_MESSAGE_LENGTH];
            NRI_REPORT_DEVICE_LOST_INFO(this,
                "[DeviceLost] BreadcrumbNode[%u]: queue=%s commandList=%s completed=%u/%u",
                nodeIndex,
                GetDredObjectName(node->pCommandQueueDebugNameA, node->pCommandQueueDebugNameW, queueName, sizeof(queueName)),
                GetDredObjectName(node->pCommandListDebugNameA, node->pCommandListDebugNameW, commandListName, sizeof(commandListName)),
                completedBreadcrumb,
                node->BreadcrumbCount);

            if (!node->pCommandHistory || node->BreadcrumbCount == 0)
                continue;

            uint32_t firstRetainedBreadcrumb = node->BreadcrumbCount > DRED_BREADCRUMB_HISTORY_MAX_NUM ? node->BreadcrumbCount - DRED_BREADCRUMB_HISTORY_MAX_NUM : 0;
            uint32_t start = completedBreadcrumb > DRED_BREADCRUMB_RADIUS ? completedBreadcrumb - DRED_BREADCRUMB_RADIUS : 0;
            start = std::max(start, firstRetainedBreadcrumb);
            uint32_t end = (uint32_t)std::min<uint64_t>(node->BreadcrumbCount, (uint64_t)completedBreadcrumb + DRED_BREADCRUMB_RADIUS + 1);
            for (uint32_t breadcrumbIndex = start; breadcrumbIndex < end; breadcrumbIndex++)
                NRI_REPORT_DEVICE_LOST_INFO(this,
                    "[DeviceLost]   op[%u]%s %s",
                    breadcrumbIndex,
                    (completedBreadcrumb != 0 && breadcrumbIndex == completedBreadcrumb - 1) ? " <- last completed" : "",
                    GetDredBreadcrumbOpName(node->pCommandHistory[breadcrumbIndex % DRED_BREADCRUMB_HISTORY_MAX_NUM]));

            for (uint32_t contextIndex = 0; contextIndex < node->BreadcrumbContextsCount; contextIndex++) {
                const D3D12_DRED_BREADCRUMB_CONTEXT& context = node->pBreadcrumbContexts[contextIndex];
                if (context.BreadcrumbIndex >= start && context.BreadcrumbIndex < end) {
                    char contextString[NRI_MAX_MESSAGE_LENGTH];
                    const char* contextName = "<unnamed>";
                    if (context.pContextString) {
                        ConvertWcharToChar(context.pContextString, contextString, sizeof(contextString));
                        contextName = contextString;
                    }

                    NRI_REPORT_DEVICE_LOST_INFO(this, "[DeviceLost]   context[%u]: %s", context.BreadcrumbIndex, contextName);
                }
            }
        }
    }

    if (dred2) {
        D3D12_DRED_PAGE_FAULT_OUTPUT2 pageFault = {};
        if (SUCCEEDED(dred2->GetPageFaultAllocationOutput2(&pageFault))) {
            NRI_REPORT_DEVICE_LOST_INFO(this, "[DeviceLost] PageFaultVA=0x%016llX flags=%u", (unsigned long long)pageFault.PageFaultVA, (uint32_t)pageFault.PageFaultFlags);
            ReportDredAllocationList("ExistingAllocation", pageFault.pHeadExistingAllocationNode);
            ReportDredAllocationList("RecentFreedAllocation", pageFault.pHeadRecentFreedAllocationNode);
        }

        return;
    }

    D3D12_DRED_PAGE_FAULT_OUTPUT1 pageFault = {};
    if (SUCCEEDED(dred1->GetPageFaultAllocationOutput1(&pageFault))) {
        NRI_REPORT_DEVICE_LOST_INFO(this, "[DeviceLost] PageFaultVA=0x%016llX", (unsigned long long)pageFault.PageFaultVA);
        ReportDredAllocationList("ExistingAllocation", pageFault.pHeadExistingAllocationNode);
        ReportDredAllocationList("RecentFreedAllocation", pageFault.pHeadRecentFreedAllocationNode);
    }
}

void DeviceD3D12::ReleaseTransferContext(TransferContextD3D12& context) {
    context.Trim();

    ExclusiveScope lock(m_TransferContextLock);
    context.SetInUse(false);
}

void DeviceD3D12::FillDesc(bool disableD3D12EnhancedBarrier) {
    MaybeUnused(disableD3D12EnhancedBarrier);

    D3D12_FEATURE_DATA_D3D12_OPTIONS options = {};
    HRESULT hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof(options));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options) failed, result = 0x%08X!", hr);

    D3D12_FEATURE_DATA_D3D12_OPTIONS1 options1 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &options1, sizeof(options1));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options1) failed, result = 0x%08X!", hr);

    D3D12_FEATURE_DATA_D3D12_OPTIONS2 options2 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS2, &options2, sizeof(options2));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options2) failed, result = 0x%08X!", hr);

    D3D12_FEATURE_DATA_D3D12_OPTIONS3 options3 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS3, &options3, sizeof(options3));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options3) failed, result = 0x%08X!", hr);

    D3D12_FEATURE_DATA_D3D12_OPTIONS4 options4 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS4, &options4, sizeof(options4));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options4) failed, result = 0x%08X!", hr);

    // Windows 10 1809 (build 17763)
    D3D12_FEATURE_DATA_D3D12_OPTIONS5 options5 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &options5, sizeof(options5));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options5) failed, result = 0x%08X!", hr);

    // Windows 10 1903 (build 18362)
    D3D12_FEATURE_DATA_D3D12_OPTIONS6 options6 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS6, &options6, sizeof(options6));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options6) failed, result = 0x%08X!", hr);

    D3D12_FEATURE_DATA_SHADER_CACHE shaderCache = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_SHADER_CACHE, &shaderCache, sizeof(shaderCache));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(shaderCache) failed, result = 0x%08X!", hr);
    bool isPipelineLibrarySupported = (shaderCache.SupportFlags & D3D12_SHADER_CACHE_SUPPORT_LIBRARY) != 0;

    // Windows 10 2004 (build 19041)
    D3D12_FEATURE_DATA_D3D12_OPTIONS7 options7 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS7, &options7, sizeof(options7));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options7) failed, result = 0x%08X!", hr);

    // Windows Server 2022 / Windows 10 LTSC (build 20348)
    D3D12_FEATURE_DATA_D3D12_OPTIONS8 options8 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS8, &options8, sizeof(options8));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options8) failed, result = 0x%08X!", hr);

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    // Agility 1.4
    D3D12_FEATURE_DATA_D3D12_OPTIONS9 options9 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS9, &options9, sizeof(options9));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options9) failed, result = 0x%08X!", hr);
    m_Desc.features.meshShaderPipelineStats = options9.MeshShaderPipelineStatsSupported;
    m_Desc.shaderFeatures.atomicsI64 = options9.AtomicInt64OnGroupSharedSupported || options9.AtomicInt64OnTypedResourceSupported; // overwriting is safe

    D3D12_FEATURE_DATA_D3D12_OPTIONS10 options10 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS10, &options10, sizeof(options10));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options10) failed, result = 0x%08X!", hr);
    m_Desc.features.sumShadingRateCombiner = options10.VariableRateShadingSumCombinerSupported;

    D3D12_FEATURE_DATA_D3D12_OPTIONS11 options11 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS11, &options11, sizeof(options11));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options11) failed, result = 0x%08X!", hr);

    // Agility 1.602
    D3D12_FEATURE_DATA_D3D12_OPTIONS12 options12 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS12, &options12, sizeof(options12));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options12) failed, result = 0x%08X!", hr);
    m_Desc.features.enhancedBarriers = options12.EnhancedBarriersSupported && !disableD3D12EnhancedBarrier;

    // Agility 1.606
    D3D12_FEATURE_DATA_D3D12_OPTIONS13 options13 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS13, &options13, sizeof(options13));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options13) failed, result = 0x%08X!", hr);
    m_Desc.memoryAlignment.uploadBufferTextureRow = options13.UnrestrictedBufferTextureCopyPitchSupported ? 1 : D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;
    m_Desc.memoryAlignment.uploadBufferTextureSlice = options13.UnrestrictedBufferTextureCopyPitchSupported ? 1 : D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;
    m_Desc.features.constantAlphaBlendFactors = options13.AlphaBlendFactorSupported;
    m_Desc.features.viewportOriginBottomLeft = options13.InvertedViewportHeightFlipsYSupported;

    // Agility 1.608
    D3D12_FEATURE_DATA_D3D12_OPTIONS14 options14 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS14, &options14, sizeof(options14));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options14) failed, result = 0x%08X!", hr);
    m_Desc.features.independentFrontAndBackStencilReferenceAndMasks = options14.IndependentFrontAndBackStencilRefMaskSupported ? true : false;

    // Agility 1.610
    D3D12_FEATURE_DATA_D3D12_OPTIONS15 options15 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS15, &options15, sizeof(options15));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options15) failed, result = 0x%08X!", hr);

    D3D12_FEATURE_DATA_D3D12_OPTIONS16 options16 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS16, &options16, sizeof(options16));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options16) failed, result = 0x%08X!", hr);
    m_Desc.memory.deviceUploadHeapSize = options16.GPUUploadHeapSupported ? m_Desc.adapterDesc.videoMemorySize : 0;
    m_Desc.features.dynamicDepthBias = options16.DynamicDepthBiasSupported;

    // Agility 1.614
    D3D12_FEATURE_DATA_D3D12_OPTIONS17 options17 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS17, &options17, sizeof(options17));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options17) failed, result = 0x%08X!", hr);
    m_Desc.shaderFeatures.unnormalizedCoordinates = options17.NonNormalizedCoordinateSamplersSupported;

    D3D12_FEATURE_DATA_D3D12_OPTIONS18 options18 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS18, &options18, sizeof(options18));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options18) failed, result = 0x%08X!", hr);

    D3D12_FEATURE_DATA_D3D12_OPTIONS19 options19 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS19, &options19, sizeof(options19));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options19) failed, result = 0x%08X!", hr);

    D3D12_FEATURE_DATA_D3D12_OPTIONS20 options20 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS20, &options20, sizeof(options20));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options20) failed, result = 0x%08X!", hr);

    D3D12_FEATURE_DATA_D3D12_OPTIONS21 options21 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS21, &options21, sizeof(options21));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options21) failed, result = 0x%08X!", hr);
    m_Desc.shaderFeatures.drawIndex = options21.ExecuteIndirectTier >= D3D12_EXECUTE_INDIRECT_TIER_1_1;

    // Agility 1.618
    D3D12_FEATURE_DATA_TIGHT_ALIGNMENT tightAlignment = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_TIGHT_ALIGNMENT, &tightAlignment, sizeof(tightAlignment));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(tightAlignment) failed, result = 0x%08X!", hr);
    m_TightAlignmentTier = (uint8_t)tightAlignment.SupportTier;

    // Agility 1.619
    D3D12_FEATURE_DATA_D3D12_OPTIONS22 options22 = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS22, &options22, sizeof(options22));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(options22) failed, result = 0x%08X!", hr);
    m_Desc.shaderStage.compute.dispatchMaxDim[0] = options22.Max1DDispatchSize;
    m_Desc.shaderStage.task.dispatchMaxDim[0] = options22.Max1DDispatchMeshSize;

    // Agility 1.620
    D3D12_FEATURE_DATA_ASYNC_COMMANDS asyncCommands = {};
    hr = CheckFeatureSupport(D3D12_FEATURE_ASYNC_COMMANDS, &asyncCommands, sizeof(asyncCommands));
    m_HasNativeAsyncCommands = SUCCEEDED(hr) && asyncCommands.Impl == D3D12_ASYNC_COMMANDS_IMPL_NATIVE;
    // TODO: evaluate native "ID3D12GraphicsCommandList12" batched copies and "ClearTextureSubresources", "ClearBoundRenderTargetViews", "ClearBoundDepthStencilView" and "FillBuffers".
    // Preserve enhanced-barrier synchronization and legacy fallbacks when adopting these commands

#else
    m_Desc.memoryAlignment.uploadBufferTextureRow = D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;
    m_Desc.memoryAlignment.uploadBufferTextureSlice = D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;
#endif

    // Feature level
    const std::array<D3D_FEATURE_LEVEL, 5> levelsList = {
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_12_0,
        D3D_FEATURE_LEVEL_12_1,
        D3D_FEATURE_LEVEL_12_2,
    };

    D3D12_FEATURE_DATA_FEATURE_LEVELS levels = {};
    levels.NumFeatureLevels = (uint32_t)levelsList.size();
    levels.pFeatureLevelsRequested = levelsList.data();
    hr = CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS, &levels, sizeof(levels));
    if (FAILED(hr))
        NRI_REPORT_WARNING(this, "ID3D12Device::CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS) failed, result = 0x%08X!", hr);

    // Timestamp frequency
    uint64_t timestampFrequency = 0;
    {
        Queue* queue = nullptr;
        Result result = GetQueue(QueueType::GRAPHICS, 0, queue);
        if (result == Result::SUCCESS) {
            ID3D12CommandQueue* queueD3D12 = *(QueueD3D12*)queue;
            queueD3D12->GetTimestampFrequency(&timestampFrequency);
        }
    }

    // Shader model
#if (D3D12_SDK_VERSION >= 6)
    uint32_t currentShaderModel = (uint32_t)D3D_HIGHEST_SHADER_MODEL;
#else
    uint32_t currentShaderModel = 0x69;
#endif
    for (; currentShaderModel >= (uint32_t)D3D_SHADER_MODEL_6_0; currentShaderModel--) {
        D3D12_FEATURE_DATA_SHADER_MODEL shaderModel = {(D3D_SHADER_MODEL)currentShaderModel};
        hr = CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &shaderModel, sizeof(shaderModel));
        if (SUCCEEDED(hr)) {
            currentShaderModel = (uint32_t)shaderModel.HighestShaderModel;
            break;
        }
    }
    if (currentShaderModel < D3D_SHADER_MODEL_6_0)
        currentShaderModel = D3D_SHADER_MODEL_5_1;

    m_Desc.shaderModel = (uint16_t)((currentShaderModel >> 4) * 100 + (currentShaderModel & 0xF));

    m_Desc.viewport.maxNum = D3D12_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    m_Desc.viewport.boundsMin = D3D12_VIEWPORT_BOUNDS_MIN;
    m_Desc.viewport.boundsMax = D3D12_VIEWPORT_BOUNDS_MAX;

    m_Desc.dimensions.attachmentMaxDim = D3D12_REQ_RENDER_TO_BUFFER_WINDOW_WIDTH;
    m_Desc.dimensions.attachmentLayerMaxNum = D3D12_REQ_TEXTURE2D_ARRAY_AXIS_DIMENSION;
    m_Desc.dimensions.texture1DMaxDim = D3D12_REQ_TEXTURE1D_U_DIMENSION;
    m_Desc.dimensions.texture2DMaxDim = D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION;
    m_Desc.dimensions.texture3DMaxDim = D3D12_REQ_TEXTURE3D_U_V_OR_W_DIMENSION;
    m_Desc.dimensions.textureLayerMaxNum = D3D12_REQ_TEXTURE2D_ARRAY_AXIS_DIMENSION;
    m_Desc.dimensions.typedBufferMaxDim = 1 << D3D12_REQ_BUFFER_RESOURCE_TEXEL_COUNT_2_TO_EXP;

    m_Desc.precision.viewportBits = D3D12_SUBPIXEL_FRACTIONAL_BIT_COUNT;
    m_Desc.precision.subPixelBits = D3D12_SUBPIXEL_FRACTIONAL_BIT_COUNT;
    m_Desc.precision.subTexelBits = D3D12_SUBTEXEL_FRACTIONAL_BIT_COUNT;
    m_Desc.precision.mipmapBits = D3D12_MIP_LOD_FRACTIONAL_BIT_COUNT;

    m_Desc.memory.bufferMaxSize = D3D12_REQ_RESOURCE_SIZE_IN_MEGABYTES_EXPRESSION_C_TERM * 1024ull * 1024ull;
    m_Desc.memory.allocationMaxSize = 0xFFFFFFFF;
    m_Desc.memory.allocationMaxNum = 0xFFFFFFFF;
    m_Desc.memory.samplerAllocationMaxNum = D3D12_REQ_SAMPLER_OBJECT_COUNT_PER_DEVICE;
    m_Desc.memory.constantBufferMaxRange = D3D12_REQ_IMMEDIATE_CONSTANT_BUFFER_ELEMENT_COUNT * 16;
    m_Desc.memory.storageBufferMaxRange = 1 << D3D12_REQ_BUFFER_RESOURCE_TEXEL_COUNT_2_TO_EXP;
    m_Desc.memory.bufferTextureGranularity = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
    m_Desc.memory.alignmentDefault = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
    m_Desc.memory.alignmentMultisample = D3D12_DEFAULT_MSAA_RESOURCE_PLACEMENT_ALIGNMENT;

    m_Desc.memoryAlignment.shaderBindingTableOffset = D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT;
    m_Desc.memoryAlignment.shaderRecord = D3D12_RAYTRACING_SHADER_RECORD_BYTE_ALIGNMENT;
    m_Desc.memoryAlignment.bufferShaderResourceOffset = D3D12_RAW_UAV_SRV_BYTE_ALIGNMENT;
    m_Desc.memoryAlignment.constantBufferOffset = D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT;
    m_Desc.memoryAlignment.scratchBufferOffset = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT;
    m_Desc.memoryAlignment.accelerationStructureOffset = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT;
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    m_Desc.memoryAlignment.micromapOffset = D3D12_RAYTRACING_OPACITY_MICROMAP_ARRAY_BYTE_ALIGNMENT;
#endif

    m_Desc.pipelineLayout.descriptorSetMaxNum = ROOT_SIGNATURE_DWORD_NUM / 1;
    m_Desc.pipelineLayout.rootConstantMaxSize = sizeof(uint32_t) * ROOT_SIGNATURE_DWORD_NUM / 1;
    m_Desc.pipelineLayout.rootDescriptorMaxNum = ROOT_SIGNATURE_DWORD_NUM / 2;
    m_Desc.pipelineLayout.rootSamplerMaxNum = 2032; // https://learn.microsoft.com/en-us/windows/win32/direct3d12/hardware-support

    m_Desc.descriptorHeap.resourceMaxNum = D3D12_MAX_SHADER_VISIBLE_DESCRIPTOR_HEAP_SIZE_TIER_2;
    m_Desc.descriptorHeap.samplerMaxNum = D3D12_MAX_SHADER_VISIBLE_SAMPLER_HEAP_SIZE;
    m_Desc.descriptorHeap.rootConstantMaxSize = m_Desc.pipelineLayout.rootConstantMaxSize;
    m_Desc.descriptorHeap.rootDescriptorMaxNum = m_Desc.pipelineLayout.rootDescriptorMaxNum;
    m_Desc.descriptorHeap.rootSamplerMaxNum = m_Desc.pipelineLayout.rootSamplerMaxNum;

    // https://learn.microsoft.com/en-us/windows/win32/direct3d12/hardware-support
    if (options.ResourceBindingTier == D3D12_RESOURCE_BINDING_TIER_1) {
        m_Desc.descriptorSet.samplerMaxNum = 16;
        m_Desc.descriptorSet.constantBufferMaxNum = 14;
        m_Desc.descriptorSet.storageBufferMaxNum = levels.MaxSupportedFeatureLevel >= D3D_FEATURE_LEVEL_11_1 ? 64 : 8;
        m_Desc.descriptorSet.textureMaxNum = 128;
    } else if (options.ResourceBindingTier == D3D12_RESOURCE_BINDING_TIER_2) {
        m_Desc.descriptorSet.samplerMaxNum = 2048;
        m_Desc.descriptorSet.constantBufferMaxNum = 14;
        m_Desc.descriptorSet.storageBufferMaxNum = 64;
        m_Desc.descriptorSet.textureMaxNum = D3D12_MAX_SHADER_VISIBLE_DESCRIPTOR_HEAP_SIZE_TIER_2;
    } else {
        m_Desc.descriptorSet.samplerMaxNum = 2048;
        m_Desc.descriptorSet.constantBufferMaxNum = D3D12_MAX_SHADER_VISIBLE_DESCRIPTOR_HEAP_SIZE_TIER_2;
        m_Desc.descriptorSet.storageBufferMaxNum = D3D12_MAX_SHADER_VISIBLE_DESCRIPTOR_HEAP_SIZE_TIER_2;
        m_Desc.descriptorSet.textureMaxNum = D3D12_MAX_SHADER_VISIBLE_DESCRIPTOR_HEAP_SIZE_TIER_2;
    }
    m_Desc.descriptorSet.storageTextureMaxNum = m_Desc.descriptorSet.storageBufferMaxNum;

    m_Desc.descriptorSet.updateAfterSet.samplerMaxNum = m_Desc.descriptorSet.samplerMaxNum;
    m_Desc.descriptorSet.updateAfterSet.constantBufferMaxNum = m_Desc.descriptorSet.constantBufferMaxNum;
    m_Desc.descriptorSet.updateAfterSet.storageBufferMaxNum = m_Desc.descriptorSet.storageBufferMaxNum;
    m_Desc.descriptorSet.updateAfterSet.textureMaxNum = m_Desc.descriptorSet.textureMaxNum;
    m_Desc.descriptorSet.updateAfterSet.storageTextureMaxNum = m_Desc.descriptorSet.storageTextureMaxNum;

    m_Desc.shaderStage.descriptorSamplerMaxNum = m_Desc.descriptorSet.samplerMaxNum;
    m_Desc.shaderStage.descriptorConstantBufferMaxNum = m_Desc.descriptorSet.constantBufferMaxNum;
    m_Desc.shaderStage.descriptorStorageBufferMaxNum = m_Desc.descriptorSet.storageBufferMaxNum;
    m_Desc.shaderStage.descriptorTextureMaxNum = m_Desc.descriptorSet.textureMaxNum;
    m_Desc.shaderStage.descriptorStorageTextureMaxNum = m_Desc.descriptorSet.storageTextureMaxNum;
    m_Desc.shaderStage.resourceMaxNum = m_Desc.descriptorSet.textureMaxNum;

    m_Desc.shaderStage.updateAfterSet.descriptorSamplerMaxNum = m_Desc.shaderStage.descriptorSamplerMaxNum;
    m_Desc.shaderStage.updateAfterSet.descriptorConstantBufferMaxNum = m_Desc.shaderStage.descriptorConstantBufferMaxNum;
    m_Desc.shaderStage.updateAfterSet.descriptorStorageBufferMaxNum = m_Desc.shaderStage.descriptorStorageBufferMaxNum;
    m_Desc.shaderStage.updateAfterSet.descriptorTextureMaxNum = m_Desc.shaderStage.descriptorTextureMaxNum;
    m_Desc.shaderStage.updateAfterSet.descriptorStorageTextureMaxNum = m_Desc.shaderStage.descriptorStorageTextureMaxNum;
    m_Desc.shaderStage.updateAfterSet.resourceMaxNum = m_Desc.shaderStage.resourceMaxNum;

    m_Desc.shaderStage.vertex.attributeMaxNum = D3D12_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT;
    m_Desc.shaderStage.vertex.streamMaxNum = D3D12_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT;
    m_Desc.shaderStage.vertex.instanceStepRateMax = UINT32_MAX;
    m_Desc.shaderStage.vertex.outputComponentMaxNum = D3D12_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT * 4;

    m_Desc.shaderStage.tesselationControl.generationMaxLevel = D3D12_HS_MAXTESSFACTOR_UPPER_BOUND;
    m_Desc.shaderStage.tesselationControl.patchPointMaxNum = D3D12_IA_PATCH_MAX_CONTROL_POINT_COUNT;
    m_Desc.shaderStage.tesselationControl.perVertexInputComponentMaxNum = D3D12_HS_CONTROL_POINT_PHASE_INPUT_REGISTER_COUNT * D3D12_HS_CONTROL_POINT_REGISTER_COMPONENTS;
    m_Desc.shaderStage.tesselationControl.perVertexOutputComponentMaxNum = D3D12_HS_CONTROL_POINT_PHASE_OUTPUT_REGISTER_COUNT * D3D12_HS_CONTROL_POINT_REGISTER_COMPONENTS;
    m_Desc.shaderStage.tesselationControl.perPatchOutputComponentMaxNum = D3D12_HS_OUTPUT_PATCH_CONSTANT_REGISTER_SCALAR_COMPONENTS;
    m_Desc.shaderStage.tesselationControl.totalOutputComponentMaxNum
        = m_Desc.shaderStage.tesselationControl.patchPointMaxNum * m_Desc.shaderStage.tesselationControl.perVertexOutputComponentMaxNum
        + m_Desc.shaderStage.tesselationControl.perPatchOutputComponentMaxNum;

    m_Desc.shaderStage.tesselationEvaluation.inputComponentMaxNum = D3D12_DS_INPUT_CONTROL_POINT_REGISTER_COUNT * D3D12_DS_INPUT_CONTROL_POINT_REGISTER_COMPONENTS;
    m_Desc.shaderStage.tesselationEvaluation.outputComponentMaxNum = D3D12_DS_INPUT_CONTROL_POINT_REGISTER_COUNT * D3D12_DS_INPUT_CONTROL_POINT_REGISTER_COMPONENTS;

    m_Desc.shaderStage.geometry.invocationMaxNum = D3D12_GS_MAX_INSTANCE_COUNT;
    m_Desc.shaderStage.geometry.inputComponentMaxNum = D3D12_GS_INPUT_REGISTER_COUNT * D3D12_GS_INPUT_REGISTER_COMPONENTS;
    m_Desc.shaderStage.geometry.outputComponentMaxNum = D3D12_GS_OUTPUT_REGISTER_COUNT * D3D12_GS_INPUT_REGISTER_COMPONENTS;
    m_Desc.shaderStage.geometry.outputVertexMaxNum = D3D12_GS_MAX_OUTPUT_VERTEX_COUNT_ACROSS_INSTANCES;
    m_Desc.shaderStage.geometry.totalOutputComponentMaxNum = D3D12_REQ_GS_INVOCATION_32BIT_OUTPUT_COMPONENT_LIMIT;

    m_Desc.shaderStage.fragment.inputComponentMaxNum = D3D12_PS_INPUT_REGISTER_COUNT * D3D12_PS_INPUT_REGISTER_COMPONENTS;
    m_Desc.shaderStage.fragment.attachmentMaxNum = D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT;
    m_Desc.shaderStage.fragment.dualSourceAttachmentMaxNum = 1;

    m_Desc.shaderStage.compute.dispatchMaxDim[0] = std::max(m_Desc.shaderStage.compute.dispatchMaxDim[0], (uint32_t)D3D12_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION);
    m_Desc.shaderStage.compute.dispatchMaxDim[1] = D3D12_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION;
    m_Desc.shaderStage.compute.dispatchMaxDim[2] = D3D12_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION;
    m_Desc.shaderStage.compute.workGroupInvocationMaxNum = D3D12_CS_THREAD_GROUP_MAX_THREADS_PER_GROUP;
    m_Desc.shaderStage.compute.workGroupMaxDim[0] = D3D12_CS_THREAD_GROUP_MAX_X;
    m_Desc.shaderStage.compute.workGroupMaxDim[1] = D3D12_CS_THREAD_GROUP_MAX_Y;
    m_Desc.shaderStage.compute.workGroupMaxDim[2] = D3D12_CS_THREAD_GROUP_MAX_Z;
    m_Desc.shaderStage.compute.sharedMemoryMaxSize = D3D12_CS_THREAD_LOCAL_TEMP_REGISTER_POOL;

    // https://microsoft.github.io/DirectX-Specs/d3d/MeshShader.html#dispatchmesh-api
    m_Desc.shaderStage.task.dispatchWorkGroupMaxNum = D3D12_MS_DISPATCH_MAX_THREAD_GROUPS_PER_GRID;
    m_Desc.shaderStage.task.dispatchMaxDim[0] = std::max(m_Desc.shaderStage.task.dispatchMaxDim[0], (uint32_t)D3D12_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION);
    m_Desc.shaderStage.task.dispatchMaxDim[1] = D3D12_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION;
    m_Desc.shaderStage.task.dispatchMaxDim[2] = D3D12_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION;
    m_Desc.shaderStage.task.workGroupInvocationMaxNum = 128;
    m_Desc.shaderStage.task.workGroupMaxDim[0] = 128;
    m_Desc.shaderStage.task.workGroupMaxDim[1] = 128;
    m_Desc.shaderStage.task.workGroupMaxDim[2] = 128;
    m_Desc.shaderStage.task.sharedMemoryMaxSize = D3D12_AS_TGSM_BYTES_MINIMUM_SUPPORT;
    m_Desc.shaderStage.task.payloadMaxSize = 16 * 1024;

    m_Desc.shaderStage.mesh.dispatchWorkGroupMaxNum = D3D12_MS_DISPATCH_MAX_THREAD_GROUPS_PER_GRID;
    m_Desc.shaderStage.mesh.dispatchMaxDim[0] = m_Desc.shaderStage.task.dispatchMaxDim[0];
    m_Desc.shaderStage.mesh.dispatchMaxDim[1] = m_Desc.shaderStage.task.dispatchMaxDim[1];
    m_Desc.shaderStage.mesh.dispatchMaxDim[2] = m_Desc.shaderStage.task.dispatchMaxDim[2];
    m_Desc.shaderStage.mesh.workGroupInvocationMaxNum = 128;
    m_Desc.shaderStage.mesh.workGroupMaxDim[0] = 128;
    m_Desc.shaderStage.mesh.workGroupMaxDim[1] = 128;
    m_Desc.shaderStage.mesh.workGroupMaxDim[2] = 128;
    m_Desc.shaderStage.mesh.sharedMemoryMaxSize = D3D12_MS_TGSM_BYTES_MINIMUM_SUPPORT;
    m_Desc.shaderStage.mesh.outputVerticesMaxNum = 256;
    m_Desc.shaderStage.mesh.outputPrimitiveMaxNum = 256;
    m_Desc.shaderStage.mesh.outputComponentMaxNum = 128;

    m_Desc.shaderStage.rayTracing.shaderGroupIdentifierSize = D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES;
    m_Desc.shaderStage.rayTracing.shaderRecordMaxSize = D3D12_RAYTRACING_MAX_SHADER_RECORD_STRIDE - D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES;

    // NVIDIA driver workaround: 512 bytes succeeds, but 516 bytes removes the device on RTX 4080 with driver 621.47
    if (m_Desc.adapterDesc.vendor == Vendor::NVIDIA)
        m_Desc.shaderStage.rayTracing.shaderRecordMaxSize = 512;

    m_Desc.shaderStage.rayTracing.shaderBindingTableMaxStride = D3D12_RAYTRACING_MAX_SHADER_RECORD_STRIDE;
    m_Desc.shaderStage.rayTracing.recursionMaxDepth = D3D12_RAYTRACING_MAX_DECLARABLE_TRACE_RECURSION_DEPTH;

    m_Desc.accelerationStructure.primitiveMaxNum = D3D12_RAYTRACING_MAX_PRIMITIVES_PER_BOTTOM_LEVEL_ACCELERATION_STRUCTURE;
    m_Desc.accelerationStructure.geometryMaxNum = D3D12_RAYTRACING_MAX_GEOMETRIES_PER_BOTTOM_LEVEL_ACCELERATION_STRUCTURE;
    m_Desc.accelerationStructure.instanceMaxNum = D3D12_RAYTRACING_MAX_INSTANCES_PER_TOP_LEVEL_ACCELERATION_STRUCTURE;
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    m_Desc.accelerationStructure.micromapSubdivisionMaxLevel = D3D12_RAYTRACING_OPACITY_MICROMAP_OC1_MAX_SUBDIVISION_LEVEL;
#endif

    m_Desc.wave.laneMinNum = options1.WaveLaneCountMin;
    m_Desc.wave.laneMaxNum = options1.WaveLaneCountMax;

    m_Desc.wave.derivativeOpsStages = StageBits::FRAGMENT_SHADER;
    if (m_Desc.shaderModel >= NriShaderModel(6, 6)) {
        m_Desc.wave.derivativeOpsStages |= StageBits::COMPUTE_SHADER;
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
        if (options9.DerivativesInMeshAndAmplificationShadersSupported)
            m_Desc.wave.derivativeOpsStages |= StageBits::TASK_SHADER | StageBits::MESH_SHADER;
#endif
    }

    if (m_Desc.shaderModel >= NriShaderModel(6, 0) && options1.WaveOps) {
        m_Desc.wave.waveOpsStages = StageBits::ALL_SHADERS;
        m_Desc.wave.quadOpsStages = StageBits::FRAGMENT_SHADER | StageBits::COMPUTE_SHADER;
    }

    m_Desc.other.timestampFrequencyHz = timestampFrequency;
    m_Desc.other.timestampCopyQueueResolveOnCopyQueue = true;
    m_Desc.other.drawIndirectMaxNum = (1ull << D3D12_REQ_DRAWINDEXED_INDEX_COUNT_2_TO_EXP) - 1;
    m_Desc.other.samplerLodBiasMax = D3D12_MIP_LOD_BIAS_MAX;
    m_Desc.other.samplerAnisotropyMax = D3D12_DEFAULT_MAX_ANISOTROPY;
    m_Desc.other.texelOffsetMin = D3D12_COMMONSHADER_TEXEL_OFFSET_MAX_NEGATIVE;
    m_Desc.other.texelOffsetMax = D3D12_COMMONSHADER_TEXEL_OFFSET_MAX_POSITIVE;
    m_Desc.other.texelGatherOffsetMin = D3D12_COMMONSHADER_TEXEL_OFFSET_MAX_NEGATIVE;
    m_Desc.other.texelGatherOffsetMax = D3D12_COMMONSHADER_TEXEL_OFFSET_MAX_POSITIVE;
    m_Desc.other.clipDistanceMaxNum = D3D12_CLIP_OR_CULL_DISTANCE_COUNT;
    m_Desc.other.cullDistanceMaxNum = D3D12_CLIP_OR_CULL_DISTANCE_COUNT;
    m_Desc.other.combinedClipAndCullDistanceMaxNum = D3D12_CLIP_OR_CULL_DISTANCE_COUNT;
    m_Desc.other.viewMaxNum = options3.ViewInstancingTier != D3D12_VIEW_INSTANCING_TIER_NOT_SUPPORTED ? D3D12_MAX_VIEW_INSTANCE_COUNT : 1;
    m_Desc.other.shadingRateAttachmentTileSize = (uint8_t)options6.ShadingRateImageTileSize;

    m_Desc.tiers.conservativeRaster = (uint8_t)options.ConservativeRasterizationTier;
    m_Desc.tiers.sampleLocations = (uint8_t)options2.ProgrammableSamplePositionsTier;
    m_Desc.tiers.rayTracing = (uint8_t)std::max(options5.RaytracingTier - D3D12_RAYTRACING_TIER_1_0 + 1, 0);
    m_Desc.tiers.shadingRate = (uint8_t)options6.VariableShadingRateTier;
    m_Desc.tiers.memory = options.ResourceHeapTier == D3D12_RESOURCE_HEAP_TIER_2 ? 1 : 0;
    m_Desc.tiers.sparseResources = (uint8_t)options.TiledResourcesTier;
    m_Desc.features.sparseBindingOnCompute = m_Desc.tiers.sparseResources != 0;
    m_Desc.features.sparseBindingOnCopy = m_Desc.tiers.sparseResources != 0;

    if (m_Desc.tiers.rayTracing && m_Desc.shaderModel >= NriShaderModel(6, 9)) {
        m_Desc.tiers.shaderExecutionReordering = 1;
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
        if (options22.ShaderExecutionReorderingActuallyReorders)
            m_Desc.tiers.shaderExecutionReordering = 2;
#endif
        // https://microsoft.github.io/DirectX-Specs/d3d/Raytracing.html#hitobject-setshadertableindex
        m_Desc.shaderStage.rayTracing.shaderBindingTableMaxHitGroupRecordIndex = 0x0FFFFFFF;
        m_Desc.shaderStage.rayTracing.shaderBindingTableMaxMissRecordIndex = 0xFFFF;
    }

    if (options.ResourceBindingTier == D3D12_RESOURCE_BINDING_TIER_3 && currentShaderModel >= D3D_SHADER_MODEL_6_6)
        m_Desc.tiers.bindless = 2;
    else if (levels.MaxSupportedFeatureLevel >= D3D_FEATURE_LEVEL_12_0)
        m_Desc.tiers.bindless = 1;

    if (options.ResourceBindingTier == D3D12_RESOURCE_BINDING_TIER_3)
        m_Desc.tiers.resourceBinding = 2;
    else if (options.ResourceBindingTier == D3D12_RESOURCE_BINDING_TIER_2)
        m_Desc.tiers.resourceBinding = 1;

    ComPtr<IDXGIFactory3> dxgiFactory3;
    hr = m_Adapter->GetParent(IID_PPV_ARGS(&dxgiFactory3));

    m_Desc.features.swapChain = HasOutput();
    m_Desc.features.waitableSwapChain = m_Desc.features.swapChain && SUCCEEDED(hr);
    m_Desc.features.presentTiming = m_Desc.features.swapChain;
    m_Desc.features.resizableSwapChain = m_Desc.features.swapChain;
    m_Desc.features.flexibleMultiview = options3.ViewInstancingTier != D3D12_VIEW_INSTANCING_TIER_NOT_SUPPORTED;
    m_Desc.features.layerBasedMultiview = options3.ViewInstancingTier != D3D12_VIEW_INSTANCING_TIER_NOT_SUPPORTED;
    m_Desc.features.viewportBasedMultiview = options3.ViewInstancingTier != D3D12_VIEW_INSTANCING_TIER_NOT_SUPPORTED;
    m_Desc.features.textureCompressionBC = true;
    m_Desc.features.shaderBytecodeDXBC = true;
    m_Desc.features.shaderBytecodeDXIL = true;
    m_Desc.features.occlusion = true;
    m_Desc.features.timestamp = true;
    m_Desc.features.timestampCopyQueue = options3.CopyQueueTimestampQueriesSupported;
    m_Desc.features.calibratedTimestamps = true;
    m_Desc.features.additionalShadingRates = options6.AdditionalShadingRatesSupported;
    m_Desc.features.rectColorClears = true;
    m_Desc.features.rectDepthStencilClears = true;
    m_Desc.features.regionResolve = true;

    // Resolve: "ResolveSubresourceRegion" is used for attachments and "CmdResolveTexture", "AVERAGE" can be used with the depth plane
    m_Desc.resolve.attachment.color = ResolveOpBits::AVERAGE | ResolveOpBits::MIN | ResolveOpBits::MAX;
    m_Desc.resolve.attachment.colorInteger = ResolveOpBits::MIN | ResolveOpBits::MAX;
    m_Desc.resolve.attachment.depth = ResolveOpBits::AVERAGE | ResolveOpBits::MIN | ResolveOpBits::MAX;
    m_Desc.resolve.attachment.stencil = ResolveOpBits::MIN | ResolveOpBits::MAX;
    m_Desc.resolve.command = m_Desc.resolve.attachment;
    m_Desc.resolve.independentDepthStencil = true;
    m_Desc.resolve.independentDepthStencilNone = true;
    m_Desc.features.pipelineCache = isPipelineLibrarySupported;
    m_Desc.features.pipelineCacheControl = isPipelineLibrarySupported; // emulated via "ID3D12PipelineLibrary::Load*Pipeline" miss-detection
    m_Desc.features.getMemoryDesc2 = true;
    m_Desc.features.tessellationShader = true;
    m_Desc.features.geometryShader = true;
    m_Desc.features.meshShader = options7.MeshShaderTier >= D3D12_MESH_SHADER_TIER_1;
    m_Desc.features.lowLatency = HasNvExt() || HasAntiLag();
    m_Desc.features.latencyReport = HasNvExt();
#if NRI_ENABLE_LOADER_EXTENSION
    m_Desc.features.loader = m_DirectStorage.getFactory != nullptr;
#endif
    m_Desc.features.componentSwizzle = true;
    m_Desc.features.filterOpMinMax = levels.MaxSupportedFeatureLevel >= D3D_FEATURE_LEVEL_11_1 ? true : false;
    m_Desc.features.logicOp = options.OutputMergerLogicOp != 0;
    m_Desc.features.depthBoundsTest = options2.DepthBoundsTestSupported != 0;
    m_Desc.features.sharedResources = true;
    m_Desc.features.sharedFences = true;
    m_Desc.features.drawIndirectCount = true;
    m_Desc.features.lineSmoothing = true;
    m_Desc.features.pipelineStatistics = true;
    m_Desc.features.rootConstantsOffset = true;
    m_Desc.features.nonConstantBufferRootDescriptorOffset = true;
    m_Desc.features.mutableDescriptorType = true;
    m_Desc.features.descriptorHeap = m_Desc.tiers.bindless >= 2;
    m_Desc.features.video = m_Desc.adapterDesc.queueNum[(size_t)QueueType::VIDEO_DECODE] != 0 || m_Desc.adapterDesc.queueNum[(size_t)QueueType::VIDEO_ENCODE] != 0;
    m_Desc.features.extendedDynamicState = true;
    m_Desc.features.instanceStepRate = true;
    m_Desc.features.resourceAliasing = true;

    ComPtr<ID3D12VideoDevice> videoDevice;
    m_Device->QueryInterface(IID_PPV_ARGS(&videoDevice));

    if (videoDevice && IsUnwrappedByCaptureTool(m_Device, videoDevice)) {
        NRI_REPORT_WARNING(this, "Video is disabled, because the capture tool doesn't support it");

        m_Desc.features.video = false;
    } else if (videoDevice) {
        m_Desc.videoFeatures.decode.H264 = IsVideoDecodeCodecSupported(videoDevice, VideoCodec::H264);
        m_Desc.videoFeatures.decode.H265 = IsVideoDecodeCodecSupported(videoDevice, VideoCodec::H265);
        m_Desc.videoFeatures.decode.AV1 = IsVideoDecodeCodecSupported(videoDevice, VideoCodec::AV1);

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
        m_Desc.videoFeatures.encode.H264 = IsVideoEncodeCodecSupported(videoDevice, VideoCodec::H264);
        m_Desc.videoFeatures.encode.H265 = IsVideoEncodeCodecSupported(videoDevice, VideoCodec::H265);
        m_Desc.videoFeatures.encode.AV1 = IsVideoEncodeCodecSupported(videoDevice, VideoCodec::AV1);
#endif
    }

    bool isShaderAtomicsF16Supported = false;
    bool isShaderAtomicsF32Supported = false;
#if NRI_ENABLE_NVAPI
    if (HasNvExt()) {
        NRI_REPORT_ERROR_ON_BAD_NVAPI_STATUS(this, NvAPI_D3D12_IsNvShaderExtnOpCodeSupported(m_Device, NV_EXTN_OP_FP16_ATOMIC, &isShaderAtomicsF16Supported));
        NRI_REPORT_ERROR_ON_BAD_NVAPI_STATUS(this, NvAPI_D3D12_IsNvShaderExtnOpCodeSupported(m_Device, NV_EXTN_OP_FP32_ATOMIC, &isShaderAtomicsF32Supported));
    }
#endif

    m_Desc.shaderFeatures.nativeI8 = m_Desc.shaderModel >= NriShaderModel(6, 2); // TODO: ?
    m_Desc.shaderFeatures.nativeI16 = options4.Native16BitShaderOpsSupported;
    m_Desc.shaderFeatures.nativeF16 = options4.Native16BitShaderOpsSupported;
    m_Desc.shaderFeatures.nativeI64 = options1.Int64ShaderOps;
    m_Desc.shaderFeatures.nativeF64 = options.DoublePrecisionFloatShaderOps;
    m_Desc.shaderFeatures.atomicsF16 = isShaderAtomicsF16Supported;
    m_Desc.shaderFeatures.atomicsF32 = isShaderAtomicsF32Supported;
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    m_Desc.shaderFeatures.atomicsI64 = m_Desc.shaderFeatures.atomicsI64
        || options9.AtomicInt64OnTypedResourceSupported
        || options9.AtomicInt64OnGroupSharedSupported
        || options11.AtomicInt64OnDescriptorHeapResourceSupported;
#endif

    m_Desc.shaderFeatures.storageReadWithoutFormat = true; // All desktop GPUs support it since 2014
    m_Desc.shaderFeatures.storageWriteWithoutFormat = true;

    if (m_Desc.wave.waveOpsStages != StageBits::NONE) {
        m_Desc.shaderFeatures.waveQuery = true;
        m_Desc.shaderFeatures.waveVote = true;
        m_Desc.shaderFeatures.waveShuffle = true;
        m_Desc.shaderFeatures.waveArithmetic = true;
        m_Desc.shaderFeatures.waveReduction = true;
        m_Desc.shaderFeatures.waveQuad = true;
    }

    m_Desc.shaderFeatures.viewportIndex = options.VPAndRTArrayIndexFromAnyShaderFeedingRasterizerSupportedWithoutGSEmulation;
    m_Desc.shaderFeatures.layerIndex = options.VPAndRTArrayIndexFromAnyShaderFeedingRasterizerSupportedWithoutGSEmulation;
    m_Desc.shaderFeatures.rasterizedOrderedView = options.ROVsSupported;
    m_Desc.shaderFeatures.barycentric = options3.BarycentricsSupported;
    m_Desc.shaderFeatures.integerDotProduct = m_Desc.shaderModel >= NriShaderModel(6, 4);
    m_Desc.shaderFeatures.inputAttachments = true;
    m_Desc.shaderFeatures.drawParameters = true;
}

void DeviceD3D12::InitializeNvExt(bool disableNVAPIInitialization, bool isImported) {
    MaybeUnused(disableNVAPIInitialization, isImported);
#if NRI_ENABLE_NVAPI
    if (GetModuleHandleA("renderdoc.dll") != nullptr) {
        NRI_REPORT_WARNING(this, "NVAPI is disabled, because RenderDoc library has been loaded");
        return;
    }

    if (isImported && !disableNVAPIInitialization)
        NRI_REPORT_WARNING(this, "NVAPI is disabled, because it's not loaded on the application side");
    else {
        NvAPI_Status status = NvAPI_Initialize();

        if (status != NVAPI_OK)
            NRI_REPORT_WARNING(this, "NVAPI is disabled, because 'NvAPI_Initialize()' failed, result = %d", (int32_t)status);

        m_NvExt.available = (status == NVAPI_OK);
    }
#endif
}

void DeviceD3D12::InitializeAmdExt(AGSContext* agsContext, bool isImported) {
    MaybeUnused(agsContext, isImported);
#if NRI_ENABLE_AMDAGS
    if (isImported && !agsContext) {
        NRI_REPORT_WARNING(this, "AMDAGS is disabled, because 'agsContext' is not provided");
        return;
    }

    // Load library
    Library* agsLibrary = LoadSharedLibrary("amd_ags_x64.dll");
    if (!agsLibrary) {
        NRI_REPORT_WARNING(this, "AMDAGS is disabled, because 'amd_ags_x64' is not found");
        return;
    }

    m_AmdExt.Initialize = (AGS_INITIALIZE)GetSharedLibraryFunction(*agsLibrary, "agsInitialize");
    m_AmdExt.Deinitialize = (AGS_DEINITIALIZE)GetSharedLibraryFunction(*agsLibrary, "agsDeInitialize");
    m_AmdExt.CreateDeviceD3D12 = (AGS_DRIVEREXTENSIONSDX12_CREATEDEVICE)GetSharedLibraryFunction(*agsLibrary, "agsDriverExtensionsDX12_CreateDevice");
    m_AmdExt.DestroyDeviceD3D12 = (AGS_DRIVEREXTENSIONSDX12_DESTROYDEVICE)GetSharedLibraryFunction(*agsLibrary, "agsDriverExtensionsDX12_DestroyDevice");

    // Verify
    const void** functionArray = (const void**)&m_AmdExt;
    const size_t functionArraySize = 4;
    size_t i = 0;
    for (; i < functionArraySize && functionArray[i] != nullptr; i++)
        ;

    if (i != functionArraySize) {
        NRI_REPORT_WARNING(this, "AMDAGS is disabled, because not all functions are found in the DLL");
        UnloadSharedLibrary(*agsLibrary);

        return;
    }

    AGSGPUInfo gpuInfo = {};
    AGSConfiguration config = {};
    if (!agsContext) {
        AGSReturnCode result = m_AmdExt.Initialize(AGS_CURRENT_VERSION, &config, &agsContext, &gpuInfo);
        if (result != AGS_SUCCESS || !agsContext) {
            NRI_REPORT_WARNING(this, "AMDAGS is disabled, because 'agsInitialize()' failed, result = %d", (int32_t)result);
            UnloadSharedLibrary(*agsLibrary);

            return;
        }
    }

    m_AmdExt.library = agsLibrary;
    m_AmdExt.context = agsContext;
    m_AmdExt.isWrapped = isImported;
#endif
}

void DeviceD3D12::InitializeAntiLag() {
#if NRI_ENABLE_ANTILAG
    // "Initialize" turns Anti-Lag 2 off, overriding the state set by the application for a wrapped device
    if (m_IsWrapped)
        return;

    // The driver DLL can be loaded by a device on another adapter
    if (m_Desc.adapterDesc.vendor != Vendor::AMD)
        return;

    if (GetModuleHandleA("renderdoc.dll") != nullptr) {
        NRI_REPORT_WARNING(this, "Anti-Lag 2 is disabled, because RenderDoc library has been loaded");
        return;
    }

    AMD::AntiLag2DX12::Initialize(&m_AntiLag, m_Device); // fails if unsupported by the GPU or driver
#endif
}

void DeviceD3D12::InitializePixExt() {
    // Load library
    Library* pixLibrary = LoadSharedLibrary("WinPixEventRuntime.dll");
    if (!pixLibrary)
        return;

    m_Pix.BeginEventOnCommandList = (PIX_BEGINEVENTONCOMMANDLIST)GetSharedLibraryFunction(*pixLibrary, "PIXBeginEventOnCommandList");
    m_Pix.EndEventOnCommandList = (PIX_ENDEVENTONCOMMANDLIST)GetSharedLibraryFunction(*pixLibrary, "PIXEndEventOnCommandList");
    m_Pix.SetMarkerOnCommandList = (PIX_SETMARKERONCOMMANDLIST)GetSharedLibraryFunction(*pixLibrary, "PIXSetMarkerOnCommandList");
    m_Pix.BeginEventOnQueue = (PIX_BEGINEVENTONCOMMANDQUEUE)GetSharedLibraryFunction(*pixLibrary, "PIXBeginEventOnQueue");
    m_Pix.EndEventOnQueue = (PIX_ENDEVENTONCOMMANDQUEUE)GetSharedLibraryFunction(*pixLibrary, "PIXEndEventOnQueue");
    m_Pix.SetMarkerOnQueue = (PIX_SETMARKERONCOMMANDQUEUE)GetSharedLibraryFunction(*pixLibrary, "PIXSetMarkerOnQueue");

    // Verify
    const void** functionArray = (const void**)&m_Pix;
    const size_t functionArraySize = 6;
    size_t i = 0;
    for (; i < functionArraySize && functionArray[i] != nullptr; i++)
        ;

    if (i != functionArraySize) {
        NRI_REPORT_WARNING(this, "PIX is disabled, because not all functions are found in the DLL");
        UnloadSharedLibrary(*pixLibrary);

        return;
    }

    m_Pix.library = pixLibrary;
}

void DeviceD3D12::InitializeDirectStorageExt() {
#if NRI_ENABLE_LOADER_EXTENSION
    // Load library
    Library* directStorageLibrary = LoadSharedLibrary("dstorage.dll");
    if (!directStorageLibrary) {
        NRI_REPORT_WARNING(this, "'NRILoader' is disabled, because 'dstorage.dll' is not found");
        return;
    }

    m_DirectStorage.library = directStorageLibrary;
    m_DirectStorage.coreLibrary = LoadSharedLibrary("dstoragecore.dll");
    if (!m_DirectStorage.coreLibrary) {
        NRI_REPORT_WARNING(this, "'NRILoader' is disabled, because 'dstoragecore.dll' is not found");
        return;
    }

    m_DirectStorage.getFactory = (DSTORAGE_GETFACTORY)GetSharedLibraryFunction(*directStorageLibrary, "DStorageGetFactory");
    if (!m_DirectStorage.getFactory)
        NRI_REPORT_WARNING(this, "'NRILoader' is disabled, because 'DStorageGetFactory()' is not found");
#endif
}

#if NRI_ENABLE_LOADER_EXTENSION

// The factory has threads, i.e. it must not be created if the extension is not used
Result DeviceD3D12::CreateDirectStorageFactory() {
    std::lock_guard<std::mutex> lock(DirectStorageExt::processMutex);

    if (m_DirectStorage.factory)
        return Result::SUCCESS;

    HRESULT hr = m_DirectStorage.getFactory(IID_PPV_ARGS(&m_DirectStorage.factory));
    NRI_RETURN_ON_BAD_HRESULT(this, hr, "DStorageGetFactory");

    m_DirectStorage.ResetStagingBufferSizeIfUnique();

    return Result::SUCCESS;
}

Result DeviceD3D12::DisableFalseDirectStorageErrors() {
    ExclusiveScope lock(m_DirectStorage.lock);

    // Otherwise the debug layer belongs to the application: errors must not be hidden and are not reported by NRI
    ComPtr<ID3D12InfoQueueBest> infoQueue;
    if (!m_AreDebugMessagesConfigured || m_DirectStorage.areFalseErrorsDisabled || FAILED(m_Device->QueryInterface(IID_PPV_ARGS(&infoQueue))))
        return Result::SUCCESS;

    HRESULT hr = S_OK;

    // Different regions of a buffer are written by the copy queue (uncompressed) and the decompression queue of DirectStorage in parallel, but the debug layer doesn't track regions.
    // The filter can't distinguish queues and avoids breaking into the debugger. The callback ignores it and reports the rest
#    if NRI_ENABLE_AGILITY_SDK_SUPPORT
    if (!m_DirectStorage.callbackCookie) {
        hr = infoQueue->RegisterMessageCallback(DirectStorageMessageCallback, D3D12_MESSAGE_CALLBACK_IGNORE_FILTERS, this, &m_DirectStorage.callbackCookie);
        NRI_RETURN_ON_BAD_HRESULT(this, hr, "ID3D12InfoQueue1::RegisterMessageCallback");
    }
#    endif

    D3D12_MESSAGE_ID disableMessageID = D3D12_MESSAGE_ID_OBJECT_ACCESSED_WHILE_STILL_IN_USE;

    D3D12_INFO_QUEUE_FILTER filter = {};
    filter.DenyList.pIDList = &disableMessageID;
    filter.DenyList.NumIDs = 1;
    hr = infoQueue->AddStorageFilterEntries(&filter);
    NRI_RETURN_ON_BAD_HRESULT(this, hr, "ID3D12InfoQueue::AddStorageFilterEntries");

    m_DirectStorage.areFalseErrorsDisabled = true;

    return Result::SUCCESS;
}

#endif

Result DeviceD3D12::AcquireTransferContext(QueueD3D12& queue, TransferContextD3D12*& context) {
    ExclusiveScope lock(m_TransferContextLock);

    for (TransferContextD3D12* candidate : m_TransferContexts) {
        if (!candidate->IsInUse() && candidate->GetType() == queue.GetType() && candidate->TryRecover()) {
            candidate->SetInUse(true);
            context = candidate;

            return Result::SUCCESS;
        }
    }

    Result result = CreateImplementation<TransferContextD3D12>(context, queue);
    if (result != Result::SUCCESS)
        return result;

    context->SetInUse(true);
    m_TransferContexts.push_back(context);

    return Result::SUCCESS;
}

HRESULT DeviceD3D12::CheckFeatureSupport(D3D12_FEATURE feature, void* data, uint32_t size) const {
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    if (m_Version >= 16)
        return m_Device->CheckFeatureSupport1(feature, data, size, NRI_AGILITY_SDK_VERSION_MAJOR);
#endif

    return m_Device->CheckFeatureSupport(feature, data, size);
}

HRESULT DeviceD3D12::CreateVma() {
    uint32_t flags = (IsMemoryZeroInitializationEnabled() ? 0 : D3D12MA::ALLOCATOR_FLAG_DEFAULT_POOLS_NOT_ZEROED)
        // NRI uses "tight alignment" under the hood
        | (m_TightAlignmentTier != 0 ? D3D12MA::ALLOCATOR_FLAG_DONT_PREFER_SMALL_BUFFERS_COMMITTED : 0)
        // TODO: the doc says "you should always use this flag", but D3D12MA could do better and respect "heap alignment" in "D3D12MA::AllocateMemory"
        // The presence of this flag can trigger a "wrong alignment" issue if a "Memory" is created via "AllocateMemory(useVMA = true)" and a big MSAA texture gets placed into it.
        // "D3D12MA::ALLOCATION_FLAG_COMMITTED" could be applied on an allocation inside "AllocateMemory", but it ruins the idea of using VMA for "AllocateMemory"
        // | D3D12MA::ALLOCATOR_FLAG_MSAA_TEXTURES_ALWAYS_COMMITTED
        // TODO: currently broken on D3D12MA side. Most likely not needed at all, because NRI passes proper "alignment" and "tight alignment" flag
        | D3D12MA::ALLOCATOR_FLAG_DONT_USE_TIGHT_ALIGNMENT;

    D3D12MA::ALLOCATION_CALLBACKS allocationCallbacks = {};
    allocationCallbacks.pPrivateData = (void*)&GetAllocationCallbacks();
    allocationCallbacks.pAllocate = vmaAllocate;
    allocationCallbacks.pFree = vmaFree;

    D3D12MA::ALLOCATOR_DESC allocatorDesc = {};
    allocatorDesc.pDevice = m_Device;
    allocatorDesc.pAdapter = m_Adapter;
    allocatorDesc.Flags = (D3D12MA::ALLOCATOR_FLAGS)flags;
    allocatorDesc.PreferredBlockSize = 0; // = "D3D12MA_DEFAULT_BLOCK_SIZE"

    if (!GetAllocationCallbacks().disable3rdPartyAllocationCallbacks)
        allocatorDesc.pAllocationCallbacks = &allocationCallbacks;

    return D3D12MA::CreateAllocator(&allocatorDesc, &m_Vma);
}

HostCopyLayoutD3D12 DeviceD3D12::GetHostCopyLayout(const TextureD3D12& texture, const TextureRegionDesc& region, uint64_t& offset) const {
    const TextureDesc& textureDesc = texture.GetDesc();
    const FormatProps& formatProps = GetFormatProps(textureDesc.format);
    uint32_t width = region.width == WHOLE_SIZE ? texture.GetSize(0, region.mipOffset) : region.width;
    uint32_t height = region.height == WHOLE_SIZE ? texture.GetSize(1, region.mipOffset) : region.height;
    uint32_t depth = region.depth == WHOLE_SIZE ? texture.GetSize(2, region.mipOffset) : region.depth;
    uint32_t rowBlockNum = (width + formatProps.blockWidth - 1) / formatProps.blockWidth;
    uint32_t rowNum = (height + formatProps.blockHeight - 1) / formatProps.blockHeight;
    uint32_t rowSize = rowBlockNum * formatProps.stride;
    uint32_t rowPitch = Align(rowSize, GetDesc().memoryAlignment.uploadBufferTextureRow);

    offset = Align(offset, (uint64_t)GetDesc().memoryAlignment.uploadBufferTextureSlice);

    HostCopyLayoutD3D12 layout = {};
    layout.dataLayout.offset = offset;
    layout.dataLayout.rowPitch = rowPitch;
    layout.slicePitch = uint64_t(rowPitch) * rowNum;
    layout.rowSize = rowSize;
    layout.rowNum = rowNum;
    layout.depth = depth;

    offset += layout.slicePitch * depth;

    return layout;
}

std::array<const char*, 2> DeviceD3D12::ConfigureDiagnostics(const DeviceCreationDesc& desc, ID3D12DeviceFactory* factory) {
    std::array<const char*, 2> warnings = {};
    auto getConfigurationInterface = [factory](REFCLSID clsid, REFIID iid, void** object) {
        MaybeUnused(factory, clsid);

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
        if (factory)
            return factory->GetConfigurationInterface(clsid, iid, object);
#endif

        return D3D12GetDebugInterface(iid, object);
    };

    if (desc.enableGraphicsAPIValidation) {
        ComPtr<ID3D12Debug> debugController;
        if (SUCCEEDED(getConfigurationInterface(CLSID_D3D12Debug, IID_PPV_ARGS(&debugController)))) {
            debugController->EnableDebugLayer();

            if (desc.enableD3D12GpuBasedValidation) {
                ComPtr<ID3D12Debug1> debugController1;
                if (SUCCEEDED(debugController->QueryInterface(IID_PPV_ARGS(&debugController1))))
                    debugController1->SetEnableGPUBasedValidation(true);
            }
        } else
            warnings[0] = "D3D12 debug layer is not available";
    }

    if (desc.deviceLostInfoLevel != DeviceLostInfoLevel::NONE) {
        ComPtr<ID3D12DeviceRemovedExtendedDataSettings> dredSettings;
        HRESULT hr = getConfigurationInterface(CLSID_D3D12DeviceRemovedExtendedData, IID_PPV_ARGS(&dredSettings));
        if (FAILED(hr) || !dredSettings)
            warnings[1] = "DRED is not supported, device lost diagnostics disabled";
        else {
            dredSettings->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
            dredSettings->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);

            ComPtr<ID3D12DeviceRemovedExtendedDataSettings1> dredSettings1;
            hr = dredSettings->QueryInterface(IID_PPV_ARGS(&dredSettings1));

            if (SUCCEEDED(hr) && dredSettings1) {
                D3D12_DRED_ENABLEMENT contextEnablement = D3D12_DRED_ENABLEMENT_SYSTEM_CONTROLLED;
                if (desc.deviceLostInfoLevel == DeviceLostInfoLevel::VERBOSE)
                    contextEnablement = D3D12_DRED_ENABLEMENT_FORCED_ON;
                dredSettings1->SetBreadcrumbContextEnablement(contextEnablement);
            } else if (desc.deviceLostInfoLevel == DeviceLostInfoLevel::VERBOSE)
                warnings[1] = "DRED breadcrumb contexts are not supported, using BASIC device lost diagnostics";
        }
    }

    return warnings;
}

ComPtr<ID3D12CommandSignature> DeviceD3D12::CreateCommandSignature(D3D12_INDIRECT_ARGUMENT_TYPE type, uint32_t stride, ID3D12RootSignature* rootSignature, uint32_t drawParametersRootConstantIndex, uint32_t drawIndexRootConstantIndex) {
    bool isDrawArgument = type == D3D12_INDIRECT_ARGUMENT_TYPE_DRAW || type == D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED;
    bool enableDrawParametersEmulation = isDrawArgument && drawParametersRootConstantIndex != ROOT_CONSTANT_UNUSED;
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    bool enableDrawIndexEmulation = isDrawArgument && drawIndexRootConstantIndex != ROOT_CONSTANT_UNUSED;
#else
    bool enableDrawIndexEmulation = false;
    MaybeUnused(drawIndexRootConstantIndex);
#endif

    D3D12_INDIRECT_ARGUMENT_DESC indirectArgumentDescs[3] = {};
    uint32_t indirectArgumentNum = 0;
    if (enableDrawParametersEmulation) {
        // Draw base parameters emulation
        // Based on: https://github.com/google/dawn/blob/e72fa969ad72e42064cd33bd99572ea12b0bcdaf/src/dawn/native/d3d12/PipelineLayoutD3D12.cpp#L504
        indirectArgumentDescs[indirectArgumentNum].Type = D3D12_INDIRECT_ARGUMENT_TYPE_CONSTANT;
        indirectArgumentDescs[indirectArgumentNum].Constant.RootParameterIndex = drawParametersRootConstantIndex;
        indirectArgumentDescs[indirectArgumentNum].Constant.DestOffsetIn32BitValues = 0;
        indirectArgumentDescs[indirectArgumentNum].Constant.Num32BitValuesToSet = 2;
        indirectArgumentNum++;
    }

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    if (enableDrawIndexEmulation) {
        indirectArgumentDescs[indirectArgumentNum].Type = D3D12_INDIRECT_ARGUMENT_TYPE_INCREMENTING_CONSTANT;
        indirectArgumentDescs[indirectArgumentNum].Constant.RootParameterIndex = drawIndexRootConstantIndex;
        indirectArgumentDescs[indirectArgumentNum].Constant.DestOffsetIn32BitValues = 0;
        indirectArgumentDescs[indirectArgumentNum].Constant.Num32BitValuesToSet = 1;
        indirectArgumentNum++;
    }
#endif

    indirectArgumentDescs[indirectArgumentNum].Type = type;
    indirectArgumentNum++;

    D3D12_COMMAND_SIGNATURE_DESC commandSignatureDesc = {};
    commandSignatureDesc.NumArgumentDescs = indirectArgumentNum;
    commandSignatureDesc.pArgumentDescs = indirectArgumentDescs;
    commandSignatureDesc.NodeMask = NODE_MASK;
    commandSignatureDesc.ByteStride = stride;

    ComPtr<ID3D12CommandSignature> commandSignature = nullptr;
    HRESULT hr = m_Device->CreateCommandSignature(&commandSignatureDesc, (enableDrawParametersEmulation || enableDrawIndexEmulation) ? rootSignature : nullptr, IID_PPV_ARGS(&commandSignature));
    if (FAILED(hr))
        NRI_REPORT_ERROR(this, "ID3D12Device::CreateCommandSignature() failed, result = 0x%08X!", hr);

    return commandSignature;
}
