// © 2021 NVIDIA Corporation

static inline bool IsTextureViewLayoutValid(const TextureViewDesc& desc, const TextureDesc& textureDesc) {
    if (desc.layout >= Layout::MAX_NUM)
        return false;

    if (desc.layout == Layout::UNDEFINED || desc.layout == Layout::GENERAL)
        return true;

    switch (desc.type) {
        case TextureView::TEXTURE:
        case TextureView::TEXTURE_ARRAY:
        case TextureView::TEXTURE_CUBE:
        case TextureView::TEXTURE_CUBE_ARRAY:
        case TextureView::SUBPASS_INPUT: {
            if (desc.type == TextureView::SUBPASS_INPUT) {
                if (desc.layout == Layout::INPUT_ATTACHMENT)
                    return true;
            } else if (desc.layout == Layout::SHADER_RESOURCE)
                return true;

            const FormatProps& props = GetFormatProps(desc.format);
            if ((!props.isDepth && !props.isStencil) || !(textureDesc.usage & TextureUsageBits::DEPTH_STENCIL_ATTACHMENT))
                return false;

            bool hasDepth = props.isDepth && (desc.planes == PlaneBits::ALL || (desc.planes & PlaneBits::DEPTH));
            bool hasStencil = props.isStencil && (desc.planes == PlaneBits::ALL || (desc.planes & PlaneBits::STENCIL));

            if (desc.layout == Layout::DEPTH_STENCIL_READONLY)
                return hasDepth != hasStencil;
            if (desc.layout == Layout::DEPTH_READONLY_STENCIL_ATTACHMENT)
                return hasDepth && !hasStencil;
            if (desc.layout == Layout::DEPTH_ATTACHMENT_STENCIL_READONLY)
                return hasStencil && !hasDepth;

            return false;
        }
        case TextureView::STORAGE_TEXTURE:
        case TextureView::STORAGE_TEXTURE_ARRAY:
            return desc.layout == Layout::SHADER_RESOURCE_STORAGE;
        case TextureView::DEPTH_STENCIL_ATTACHMENT:
            return desc.layout == Layout::DEPTH_STENCIL_ATTACHMENT || desc.layout == Layout::DEPTH_STENCIL_READONLY
                || desc.layout == Layout::DEPTH_READONLY_STENCIL_ATTACHMENT || desc.layout == Layout::DEPTH_ATTACHMENT_STENCIL_READONLY;
        case TextureView::COLOR_ATTACHMENT:
            return desc.layout == Layout::COLOR_ATTACHMENT || (desc.layout == Layout::INPUT_ATTACHMENT && (textureDesc.usage & TextureUsageBits::INPUT_ATTACHMENT));
        case TextureView::SHADING_RATE_ATTACHMENT:
            return desc.layout == Layout::SHADING_RATE_ATTACHMENT;
        default:
            return false;
    }
}

static inline bool IsChromaticityValid(const ChromaticityCoords& coords) {
    return coords.x >= 0.0f && coords.x <= 1.0f && coords.y >= 0.0f && coords.y <= 1.0f;
}

static inline bool IsLuminanceValid(float luminance) {
    return std::isfinite(luminance) && luminance >= 0.0f;
}

static inline Result WrapSwapChain(DeviceVal& device, SwapChain* swapChainImpl, SwapChainBits flags, SwapChain*& swapChain) {
    SwapChainDesc desc = {};
    desc.flags = flags;

    SwapChainVal* wrapper = Allocate<SwapChainVal>(device.GetAllocationCallbacks(), device, swapChainImpl, desc);
    Result result = CreateImplementation(device.GetAllocationCallbacks(), swapChain, wrapper);

    if (result != Result::SUCCESS)
        device.GetSwapChainInterfaceImpl().DestroySwapChain(swapChainImpl);

    return result;
}

static inline bool IsShaderStageMaskValid(StageBits shaderStages) {
    return (shaderStages & StageBits::ALL_SHADERS) == (uint32_t)shaderStages;
}

static inline bool IsShaderStageValid(StageBits shaderStages, uint32_t& uniqueShaderStages, StageBits allowedStages) {
    uint32_t x = (uint32_t)(shaderStages & allowedStages);
    uint32_t n = 0;
    while (x) {
        n += x & 1;
        x >>= 1;
    }

    x = (uint32_t)shaderStages;
    bool isUnique = (uniqueShaderStages & x) == 0;
    uniqueShaderStages |= x;

    return n == 1 && isUnique;
}

static inline bool IsRayTracingShaderStageValid(StageBits shaderStages, StageBits allowedStages) {
    uint32_t x = (uint32_t)(shaderStages & allowedStages);
    uint32_t n = 0;
    while (x) {
        n += x & 1;
        x >>= 1;
    }

    return n == 1 && (shaderStages & allowedStages) == (uint32_t)shaderStages;
}

#if NRI_ENABLE_D3D12_SUPPORT
static inline QueueType GetQueueTypeD3D12(D3D12_COMMAND_LIST_TYPE commandListType) {
    switch (commandListType) {
        case D3D12_COMMAND_LIST_TYPE_DIRECT:
            return QueueType::GRAPHICS;
        case D3D12_COMMAND_LIST_TYPE_COMPUTE:
            return QueueType::COMPUTE;
        case D3D12_COMMAND_LIST_TYPE_COPY:
            return QueueType::COPY;
        case D3D12_COMMAND_LIST_TYPE_VIDEO_DECODE:
            return QueueType::VIDEO_DECODE;
        case D3D12_COMMAND_LIST_TYPE_VIDEO_ENCODE:
            return QueueType::VIDEO_ENCODE;
        default:
            return QueueType::MAX_NUM;
    }
}
#endif

static inline bool IsShaderStageSupported(const DeviceDesc& deviceDesc, StageBits shaderStages) {
    if ((shaderStages & StageBits::TESSELLATION_SHADERS) != 0 && !deviceDesc.features.tessellationShader)
        return false;
    if ((shaderStages & StageBits::GEOMETRY_SHADER) != 0 && !deviceDesc.features.geometryShader)
        return false;
    if ((shaderStages & StageBits::MESH_SHADERS) != 0 && !deviceDesc.features.meshShader)
        return false;

    return true;
}

static inline bool IsConstantAlphaBlendFactor(BlendFactor blendFactor) {
    return blendFactor == BlendFactor::CONSTANT_ALPHA || blendFactor == BlendFactor::ONE_MINUS_CONSTANT_ALPHA;
}

static inline Dim_t GetMaxMipNum(uint16_t w, uint16_t h, uint16_t d) {
    Dim_t mipNum = 1;

    while (w > 1 || h > 1 || d > 1) {
        if (w > 1)
            w >>= 1;

        if (h > 1)
            h >>= 1;

        if (d > 1)
            d >>= 1;

        mipNum++;
    }

    return mipNum;
}

static bool IsViewTypeSupported(const TextureDesc& textureDesc, TextureView textureView) {
    if (textureDesc.type == TextureType::TEXTURE_1D) {
        switch (textureView) {
            case TextureView::TEXTURE:
            case TextureView::TEXTURE_ARRAY:
                return (textureDesc.usage & TextureUsageBits::SHADER_RESOURCE) != 0;
            case TextureView::STORAGE_TEXTURE:
            case TextureView::STORAGE_TEXTURE_ARRAY:
                return (textureDesc.usage & TextureUsageBits::SHADER_RESOURCE_STORAGE) != 0;
            case TextureView::COLOR_ATTACHMENT:
                return (textureDesc.usage & TextureUsageBits::COLOR_ATTACHMENT) != 0;
            case TextureView::DEPTH_STENCIL_ATTACHMENT:
                return (textureDesc.usage & TextureUsageBits::DEPTH_STENCIL_ATTACHMENT) != 0;
            default:
                return false;
        }
    } else if (textureDesc.type == TextureType::TEXTURE_2D) {
        switch (textureView) {
            case TextureView::TEXTURE:
            case TextureView::TEXTURE_ARRAY:
            case TextureView::TEXTURE_CUBE:
            case TextureView::TEXTURE_CUBE_ARRAY:
                return (textureDesc.usage & TextureUsageBits::SHADER_RESOURCE) != 0;
            case TextureView::STORAGE_TEXTURE:
            case TextureView::STORAGE_TEXTURE_ARRAY:
                return (textureDesc.usage & TextureUsageBits::SHADER_RESOURCE_STORAGE) != 0;
            case TextureView::SUBPASS_INPUT:
                return (textureDesc.usage & TextureUsageBits::INPUT_ATTACHMENT) != 0;
            case TextureView::COLOR_ATTACHMENT:
                return (textureDesc.usage & TextureUsageBits::COLOR_ATTACHMENT) != 0;
            case TextureView::DEPTH_STENCIL_ATTACHMENT:
                return (textureDesc.usage & TextureUsageBits::DEPTH_STENCIL_ATTACHMENT) != 0;
            case TextureView::SHADING_RATE_ATTACHMENT:
                return (textureDesc.usage & TextureUsageBits::SHADING_RATE_ATTACHMENT) != 0;
            default:
                return false;
        }
    } else {
        switch (textureView) {
            case TextureView::TEXTURE:
                return (textureDesc.usage & TextureUsageBits::SHADER_RESOURCE) != 0;
            case TextureView::STORAGE_TEXTURE:
                return (textureDesc.usage & TextureUsageBits::SHADER_RESOURCE_STORAGE) != 0;
            case TextureView::COLOR_ATTACHMENT:
                return (textureDesc.usage & TextureUsageBits::COLOR_ATTACHMENT) != 0;
            default:
                return false;
        }
    }
}

// Native metallib compute, mesh and task shaders don't embed their threadgroup size
static inline bool IsThreadGroupSizeValid(const DeviceDesc& deviceDesc, const ShaderDesc& shaderDesc) {
    const uint32_t* maxDim = nullptr;
    uint32_t invocationMaxNum = 0;

    if (shaderDesc.stage == StageBits::COMPUTE_SHADER) {
        maxDim = deviceDesc.shaderStage.compute.workGroupMaxDim;
        invocationMaxNum = deviceDesc.shaderStage.compute.workGroupInvocationMaxNum;
    } else if (shaderDesc.stage == StageBits::TASK_SHADER) {
        maxDim = deviceDesc.shaderStage.task.workGroupMaxDim;
        invocationMaxNum = deviceDesc.shaderStage.task.workGroupInvocationMaxNum;
    } else if (shaderDesc.stage == StageBits::MESH_SHADER) {
        maxDim = deviceDesc.shaderStage.mesh.workGroupMaxDim;
        invocationMaxNum = deviceDesc.shaderStage.mesh.workGroupInvocationMaxNum;
    }

    bool isMetallib = deviceDesc.features.shaderBytecodeMETALLIB && shaderDesc.size >= 4 && memcmp(shaderDesc.bytecode, "MTLB", 4) == 0;
    if (!maxDim || !isMetallib)
        return true;

    uint32_t x = shaderDesc.threadGroupSizeX;
    uint32_t y = shaderDesc.threadGroupSizeY;
    uint32_t z = shaderDesc.threadGroupSizeZ;
    if (!x || !y || !z)
        return false;

    return x <= maxDim[0] && y <= maxDim[1] && z <= maxDim[2] && (uint64_t(x) * y * z) <= invocationMaxNum;
}

// METAL: DXIL ("DXBC" container) requires Metal Shader Converter
static inline bool IsShaderBytecodeSupported(const DeviceDesc& deviceDesc, const ShaderDesc& shaderDesc) {
    bool isDXIL = shaderDesc.size >= 4 && memcmp(shaderDesc.bytecode, "DXBC", 4) == 0;

    return deviceDesc.graphicsAPI != GraphicsAPI::METAL || !isDXIL || deviceDesc.features.shaderBytecodeDXIL;
}

// METAL: pre-converted shaders (ShaderMake Metal converter bundles, see "NRIWrapperMetal.h"), returns an error or "nullptr"
static inline bool IsMetalBundle(GraphicsAPI graphicsAPI, const ShaderDesc& shaderDesc) {
    return graphicsAPI == GraphicsAPI::METAL && shaderDesc.size >= 4 && !memcmp(shaderDesc.bytecode, "SMMB", 4);
}

static const char* GetMetalBundleError(GraphicsAPI graphicsAPI, const ShaderDesc& shaderDesc) {
    if (!IsMetalBundle(graphicsAPI, shaderDesc))
        return nullptr;

    // "magic", "version", "metallibOffset", "metallibSize", "reflectionOffset", "reflectionSize"
    uint32_t header[6] = {};

    if (shaderDesc.size < sizeof(header))
        return "the header is truncated";

    memcpy(header, shaderDesc.bytecode, sizeof(header));

    if (header[1] != 1)
        return "'version' is unsupported";

    const StageBits stages = StageBits::VERTEX_SHADER | StageBits::FRAGMENT_SHADER | StageBits::COMPUTE_SHADER | StageBits::TASK_SHADER | StageBits::MESH_SHADER;
    if (!(shaderDesc.stage & stages))
        return "'stage' must be 'VERTEX_SHADER', 'FRAGMENT_SHADER', 'COMPUTE_SHADER', 'TASK_SHADER' or 'MESH_SHADER'";

    // Layout: header, metallib, reflection (with a zero terminator), non-overlapping and in this order
    uint64_t metallibEnd = header[2] + (uint64_t)header[3];

    if (header[2] < sizeof(header) || header[2] % 8 || !header[3] || metallibEnd > shaderDesc.size)
        return "'metallibOffset' or 'metallibSize' is invalid";

    uint64_t reflectionEnd = header[4] + (uint64_t)header[5];
    if (header[4] < metallibEnd || !header[5] || reflectionEnd >= shaderDesc.size || ((const uint8_t*)shaderDesc.bytecode)[reflectionEnd])
        return "'reflectionOffset' or 'reflectionSize' is invalid";

    return nullptr;
}

DeviceVal::DeviceVal(const CallbackInterface& callbacks, const AllocationCallbacks& allocationCallbacks, DeviceBase& device)
    : DeviceBase(callbacks, allocationCallbacks, NRI_OBJECT_SIGNATURE)
    , m_Impl(*(Device*)&device)
    , m_Queues(GetStdAllocator())
    , m_MemoryTypeMap(GetStdAllocator()) {
}

DeviceVal::~DeviceVal() {
    for (const auto& queue : m_Queues)
        Destroy(queue.second);

    if (m_Name) {
        const auto& allocationCallbacks = GetAllocationCallbacks();
        allocationCallbacks.Free(allocationCallbacks.userArg, m_Name);
    }

    ((DeviceBase*)&m_Impl)->Destruct();
}

void DeviceVal::RegisterMemoryType(MemoryType memoryType, MemoryLocation memoryLocation) {
    ExclusiveScope lock(m_Lock);

    m_MemoryTypeMap[memoryType] = memoryLocation;
}

template <typename Implementation, typename Interface, typename Backend, typename Deleter, typename... Args>
Result DeviceVal::WrapImplementation(Interface*& entity, Backend* impl, Deleter destroy, Args&&... args) {
    entity = nullptr;
    Implementation* wrapper = Allocate<Implementation>(GetAllocationCallbacks(), *this, impl, std::forward<Args>(args)...);
    if (!wrapper) {
        destroy(impl);

        return Result::OUT_OF_MEMORY;
    }

    entity = (Interface*)wrapper;

    return Result::SUCCESS;
}

Result DeviceVal::Create() {
    const DeviceBase& deviceBaseImpl = (DeviceBase&)m_Impl;
    Result result = deviceBaseImpl.FillFunctionTable(m_iCoreImpl);
    NRI_RETURN_ON_FAILURE(this, result == Result::SUCCESS, result, "Failed to get 'CoreInterface' interface");

    result = deviceBaseImpl.FillFunctionTable(m_iLegacyImpl);
    NRI_RETURN_ON_FAILURE(this, result == Result::SUCCESS, result, "Failed to get 'LegacyInterface' interface");

    result = deviceBaseImpl.FillFunctionTable(m_iHelperImpl);
    NRI_RETURN_ON_FAILURE(this, result == Result::SUCCESS, result, "Failed to get 'HelperInterface' interface");

    m_IsExtSupported.descriptorHeap = deviceBaseImpl.FillFunctionTable(m_iDescriptorHeapImpl) == Result::SUCCESS;
#if NRI_ENABLE_LOADER_EXTENSION
    m_IsExtSupported.loader = deviceBaseImpl.FillFunctionTable(m_iLoaderImpl) == Result::SUCCESS;
#endif
    m_IsExtSupported.lowLatency = deviceBaseImpl.FillFunctionTable(m_iLowLatencyImpl) == Result::SUCCESS;
    m_IsExtSupported.meshShader = deviceBaseImpl.FillFunctionTable(m_iMeshShaderImpl) == Result::SUCCESS;
    m_IsExtSupported.sparse = deviceBaseImpl.FillFunctionTable(m_iSparseImpl) == Result::SUCCESS;
    m_IsExtSupported.rayTracing = deviceBaseImpl.FillFunctionTable(m_iRayTracingImpl) == Result::SUCCESS;
    m_IsExtSupported.video = deviceBaseImpl.FillFunctionTable(m_iVideoImpl) == Result::SUCCESS;
    m_IsExtSupported.swapChain = deviceBaseImpl.FillFunctionTable(m_iSwapChainImpl) == Result::SUCCESS;
    m_IsExtSupported.wrapperD3D11 = deviceBaseImpl.FillFunctionTable(m_iWrapperD3D11Impl) == Result::SUCCESS;
    m_IsExtSupported.wrapperD3D12 = deviceBaseImpl.FillFunctionTable(m_iWrapperD3D12Impl) == Result::SUCCESS;
    m_IsExtSupported.wrapperMetal = deviceBaseImpl.FillFunctionTable(m_iWrapperMetalImpl) == Result::SUCCESS;
    m_IsExtSupported.wrapperVK = deviceBaseImpl.FillFunctionTable(m_iWrapperVKImpl) == Result::SUCCESS;

    m_Desc = GetDesc();

    return FillFunctionTable(m_iCore);
}

void DeviceVal::Destruct() {
    Destroy(GetAllocationCallbacks(), this);
}

NRI_INLINE void DeviceVal::FreeMemory(Memory* memory) {
    MemoryVal* memoryVal = (MemoryVal*)memory;
    if (!memoryVal)
        return;

    if (memoryVal->HasBoundResources()) {
        memoryVal->ReportBoundResources();
        NRI_REPORT_ERROR(this, "some resources are still bound to the memory");
        return;
    }

    m_iCoreImpl.FreeMemory(NRI_GET_IMPL(Memory, memory));

    Destroy(memoryVal);
}

NRI_INLINE void DeviceVal::DestroyFence(Fence* fence) {
    m_iCoreImpl.DestroyFence(NRI_GET_IMPL(Fence, fence));
    Destroy((FenceVal*)fence);
}

NRI_INLINE void DeviceVal::DestroyBuffer(Buffer* buffer) {
    m_iCoreImpl.DestroyBuffer(NRI_GET_IMPL(Buffer, buffer));
    Destroy((BufferVal*)buffer);
}

NRI_INLINE void DeviceVal::DestroyTexture(Texture* texture) {
    m_iCoreImpl.DestroyTexture(NRI_GET_IMPL(Texture, texture));
    Destroy((TextureVal*)texture);
}

NRI_INLINE void DeviceVal::DestroyPipeline(Pipeline* pipeline) {
    m_iCoreImpl.DestroyPipeline(NRI_GET_IMPL(Pipeline, pipeline));
    Destroy((PipelineVal*)pipeline);
}

NRI_INLINE void DeviceVal::DestroyPipelineCache(PipelineCache* pipelineCache) {
    m_iCoreImpl.DestroyPipelineCache(NRI_GET_IMPL(PipelineCache, pipelineCache));
    Destroy((PipelineCacheVal*)pipelineCache);
}

NRI_INLINE void DeviceVal::DestroyMicromap(Micromap* micromap) {
    m_iRayTracingImpl.DestroyMicromap(NRI_GET_IMPL(Micromap, micromap));
    Destroy((MicromapVal*)micromap);
}

NRI_INLINE void DeviceVal::DestroyQueryPool(QueryPool* queryPool) {
    m_iCoreImpl.DestroyQueryPool(NRI_GET_IMPL(QueryPool, queryPool));
    Destroy((QueryPoolVal*)queryPool);
}

NRI_INLINE void DeviceVal::DestroySwapChain(SwapChain* swapChain) {
    m_iSwapChainImpl.DestroySwapChain(NRI_GET_IMPL(SwapChain, swapChain));
    Destroy((SwapChainVal*)swapChain);
}

NRI_INLINE void DeviceVal::DestroyDescriptor(Descriptor* descriptor) {
    m_iCoreImpl.DestroyDescriptor(NRI_GET_IMPL(Descriptor, descriptor));
    Destroy((DescriptorVal*)descriptor);
}

NRI_INLINE void DeviceVal::DestroyDescriptorPool(DescriptorPool* descriptorPool) {
    m_iCoreImpl.DestroyDescriptorPool(NRI_GET_IMPL(DescriptorPool, descriptorPool));
    Destroy((DescriptorPoolVal*)descriptorPool);
}

NRI_INLINE void DeviceVal::DestroyPipelineLayout(PipelineLayout* pipelineLayout) {
    m_iCoreImpl.DestroyPipelineLayout(NRI_GET_IMPL(PipelineLayout, pipelineLayout));
    Destroy((PipelineLayoutVal*)pipelineLayout);
}

NRI_INLINE void DeviceVal::DestroyCommandBuffer(CommandBuffer* commandBuffer) {
    m_iCoreImpl.DestroyCommandBuffer(NRI_GET_IMPL(CommandBuffer, commandBuffer));
    Destroy((CommandBufferVal*)commandBuffer);
}

NRI_INLINE void DeviceVal::DestroyCommandAllocator(CommandAllocator* commandAllocator) {
    m_iCoreImpl.DestroyCommandAllocator(NRI_GET_IMPL(CommandAllocator, commandAllocator));
    Destroy((CommandAllocatorVal*)commandAllocator);
}

NRI_INLINE void DeviceVal::DestroyAccelerationStructure(AccelerationStructure* accelerationStructure) {
    m_iRayTracingImpl.DestroyAccelerationStructure(NRI_GET_IMPL(AccelerationStructure, accelerationStructure));
    Destroy((AccelerationStructureVal*)accelerationStructure);
}

NRI_INLINE void DeviceVal::CopyDescriptorRanges(const CopyDescriptorRangeDesc* copyDescriptorRangeDescs, uint32_t copyDescriptorRangeDescNum) {
    Scratch<CopyDescriptorRangeDesc> copyDescriptorSetDescsImpl = NRI_ALLOCATE_SCRATCH(*this, CopyDescriptorRangeDesc, copyDescriptorRangeDescNum);
    for (uint32_t i = 0; i < copyDescriptorRangeDescNum; i++) {
        const CopyDescriptorRangeDesc& copyDescriptorSetDesc = copyDescriptorRangeDescs[i];

        NRI_RETURN_ON_FAILURE(this, copyDescriptorSetDesc.descriptorNum != 0, ReturnVoid(), "'[%u].descriptorNum' is 0", i);
        NRI_RETURN_ON_FAILURE(this, copyDescriptorSetDesc.dstDescriptorSet != nullptr, ReturnVoid(), "'[%u].dstDescriptorSet' is NULL", i);
        NRI_RETURN_ON_FAILURE(this, copyDescriptorSetDesc.srcDescriptorSet != nullptr, ReturnVoid(), "'[%u].srcDescriptorSet' is NULL", i);

        DescriptorSetVal& dstSetVal = *(DescriptorSetVal*)copyDescriptorSetDesc.dstDescriptorSet;
        DescriptorSetVal& srcSetVal = *(DescriptorSetVal*)copyDescriptorSetDesc.srcDescriptorSet;

        NRI_RETURN_ON_FAILURE(this, srcSetVal.IsCopySource(), ReturnVoid(), "'[%u].srcDescriptorSet' must be allocated from a pool with 'DescriptorPoolBits::COPY_SOURCE'", i);

        const DescriptorSetDesc& dstSetDesc = dstSetVal.GetDesc();
        const DescriptorSetDesc& srcSetDesc = srcSetVal.GetDesc();

        NRI_RETURN_ON_FAILURE(this, copyDescriptorSetDesc.dstRangeIndex < dstSetDesc.rangeNum, ReturnVoid(), "'[%u].dstRangeIndex = %u' is out of bounds", i, copyDescriptorSetDesc.dstRangeIndex);
        NRI_RETURN_ON_FAILURE(this, copyDescriptorSetDesc.srcRangeIndex < srcSetDesc.rangeNum, ReturnVoid(), "'[%u].srcRangeIndex = %u' is out of bounds", i, copyDescriptorSetDesc.srcRangeIndex);

        const DescriptorRangeDesc& dstRangeDesc = dstSetDesc.ranges[copyDescriptorSetDesc.dstRangeIndex];
        const DescriptorRangeDesc& srcRangeDesc = srcSetDesc.ranges[copyDescriptorSetDesc.srcRangeIndex];
        uint32_t descriptorNum = copyDescriptorSetDesc.descriptorNum;
        uint32_t dstDescriptorNum = dstSetVal.GetDescriptorNum(copyDescriptorSetDesc.dstRangeIndex);
        NRI_RETURN_ON_FAILURE(this, copyDescriptorSetDesc.dstBaseDescriptor <= dstDescriptorNum && descriptorNum <= dstDescriptorNum - copyDescriptorSetDesc.dstBaseDescriptor, ReturnVoid(), "'[%u].dstBaseDescriptor = %u + [%u].descriptorNum = %u' is greater than 'descriptorNum = %u' in the range (descriptorType=%s)", i, copyDescriptorSetDesc.dstBaseDescriptor, i, descriptorNum, dstDescriptorNum, GetDescriptorTypeName(dstRangeDesc.descriptorType));

        uint32_t srcDescriptorNum = srcSetVal.GetDescriptorNum(copyDescriptorSetDesc.srcRangeIndex);
        NRI_RETURN_ON_FAILURE(this, copyDescriptorSetDesc.srcBaseDescriptor <= srcDescriptorNum && descriptorNum <= srcDescriptorNum - copyDescriptorSetDesc.srcBaseDescriptor, ReturnVoid(), "'[%u].srcBaseDescriptor = %u + [%u].descriptorNum = %u' is greater than 'descriptorNum = %u' in the range (descriptorType=%s)", i, copyDescriptorSetDesc.srcBaseDescriptor, i, descriptorNum, srcDescriptorNum, GetDescriptorTypeName(srcRangeDesc.descriptorType));

        auto& copyDescriptorSetDescImpl = copyDescriptorSetDescsImpl[i];
        copyDescriptorSetDescImpl = copyDescriptorSetDesc;
        copyDescriptorSetDescImpl.dstDescriptorSet = NRI_GET_IMPL(DescriptorSet, copyDescriptorSetDesc.dstDescriptorSet);
        copyDescriptorSetDescImpl.srcDescriptorSet = NRI_GET_IMPL(DescriptorSet, copyDescriptorSetDesc.srcDescriptorSet);
    }

    GetCoreInterfaceImpl().CopyDescriptorRanges(copyDescriptorSetDescsImpl, copyDescriptorRangeDescNum);
}

NRI_INLINE void DeviceVal::UpdateDescriptorRanges(const UpdateDescriptorRangeDesc* updateDescriptorRangeDescs, uint32_t updateDescriptorRangeDescNum) {
    size_t descriptorNum = 0;
    for (uint32_t i = 0; i < updateDescriptorRangeDescNum; i++) {
        NRI_RETURN_ON_FAILURE(this, updateDescriptorRangeDescs[i].descriptorNum <= SIZE_MAX - descriptorNum, ReturnVoid(), "the total number of descriptors overflows 'size_t'");
        descriptorNum += updateDescriptorRangeDescs[i].descriptorNum;
    }

    NRI_RETURN_ON_FAILURE(this, descriptorNum <= (SIZE_MAX - alignof(Descriptor*)) / sizeof(Descriptor*), ReturnVoid(), "the descriptor pointer array size overflows 'size_t'");

    Scratch<UpdateDescriptorRangeDesc> updateDescriptorRangeDescsImpl = NRI_ALLOCATE_SCRATCH(*this, UpdateDescriptorRangeDesc, updateDescriptorRangeDescNum);
    Scratch<Descriptor*> descriptorsImpl = NRI_ALLOCATE_SCRATCH(*this, Descriptor*, descriptorNum);
    size_t descriptorOffset = 0;
    for (uint32_t i = 0; i < updateDescriptorRangeDescNum; i++) {
        const UpdateDescriptorRangeDesc& updateDescriptorRangeDesc = updateDescriptorRangeDescs[i];

        NRI_RETURN_ON_FAILURE(this, updateDescriptorRangeDesc.descriptorSet != nullptr, ReturnVoid(), "'[%u].descriptorSet' is NULL", i);

        const DescriptorSetVal& setVal = *(DescriptorSetVal*)updateDescriptorRangeDesc.descriptorSet;
        const DescriptorSetDesc& setDesc = setVal.GetDesc();

        NRI_RETURN_ON_FAILURE(this, updateDescriptorRangeDesc.rangeIndex < setDesc.rangeNum, ReturnVoid(), "'rangeIndex = %u' is out of 'rangeNum = %u' in the set", updateDescriptorRangeDesc.rangeIndex, setDesc.rangeNum);

        const DescriptorRangeDesc& rangeDesc = setDesc.ranges[updateDescriptorRangeDesc.rangeIndex];
        uint32_t rangeDescriptorNum = setVal.GetDescriptorNum(updateDescriptorRangeDesc.rangeIndex);

        NRI_RETURN_ON_FAILURE(this, updateDescriptorRangeDesc.descriptorNum != 0, ReturnVoid(), "'[%u].descriptorNum' is 0", i);
        NRI_RETURN_ON_FAILURE(this, updateDescriptorRangeDesc.descriptors != nullptr, ReturnVoid(), "'[%u].descriptors' is NULL", i);
        NRI_RETURN_ON_FAILURE(this, updateDescriptorRangeDesc.baseDescriptor <= rangeDescriptorNum && updateDescriptorRangeDesc.descriptorNum <= rangeDescriptorNum - updateDescriptorRangeDesc.baseDescriptor, ReturnVoid(), "'[%u].baseDescriptor = %u + [%u].descriptorNum = %u' is greater than 'descriptorNum = %u' in the range (descriptorType=%s)", i, updateDescriptorRangeDesc.baseDescriptor, i, updateDescriptorRangeDesc.descriptorNum, rangeDescriptorNum, GetDescriptorTypeName(rangeDesc.descriptorType));

        auto& updateDescriptorRangeDescImpl = updateDescriptorRangeDescsImpl[i];
        updateDescriptorRangeDescImpl = updateDescriptorRangeDesc;
        updateDescriptorRangeDescImpl.descriptorSet = NRI_GET_IMPL(DescriptorSet, updateDescriptorRangeDesc.descriptorSet);
        updateDescriptorRangeDescImpl.descriptors = descriptorsImpl + descriptorOffset;

        DescriptorType descriptorType = rangeDesc.descriptorType;
        Descriptor** descriptors = (Descriptor**)updateDescriptorRangeDescImpl.descriptors;
        for (uint32_t j = 0; j < updateDescriptorRangeDesc.descriptorNum; j++) {
            const DescriptorVal* descriptorVal = (DescriptorVal*)updateDescriptorRangeDesc.descriptors[j];

            NRI_RETURN_ON_FAILURE(this, descriptorVal != nullptr, ReturnVoid(), "'[%u].descriptors[%u]' is NULL", i, j);

            if (descriptorType == DescriptorType::MUTABLE)
                descriptorType = descriptorVal->GetType();
            else
                NRI_RETURN_ON_FAILURE(this, descriptorType == descriptorVal->GetType(), ReturnVoid(), "'[%u].descriptors[%u]' doesn't match the descriptor type of the range", i, j);

            descriptors[j] = NRI_GET_IMPL(Descriptor, updateDescriptorRangeDesc.descriptors[j]);
        }

        descriptorOffset += updateDescriptorRangeDesc.descriptorNum;
    }

    GetCoreInterfaceImpl().UpdateDescriptorRanges(updateDescriptorRangeDescsImpl, updateDescriptorRangeDescNum);
}

NRI_INLINE Result DeviceVal::CreateFence(const FenceDesc& fenceDesc, Fence*& fence) {
    NRI_RETURN_ON_FAILURE(this, !fenceDesc.shared || GetDesc().features.sharedFences, Result::UNSUPPORTED, "'shared' fences are not supported by the device");

    uint64_t initialValue = fenceDesc.initialValue;
    Fence* fenceImpl = nullptr;
    Result result = m_iCoreImpl.CreateFence(m_Impl, fenceDesc, fenceImpl);

    fence = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<FenceVal>(fence, fenceImpl, m_iCoreImpl.DestroyFence, initialValue == SWAPCHAIN_SEMAPHORE, fenceDesc.shared);

    return result;
}

#if NRI_ENABLE_VK_SUPPORT
NRI_INLINE Result DeviceVal::CreateFence(const FenceVKDesc& fenceVKDesc, Fence*& fence) {
    NRI_RETURN_ON_FAILURE(this, fenceVKDesc.vkTimelineSemaphore != 0, Result::INVALID_ARGUMENT, "'vkTimelineSemaphore' is NULL");

    Fence* fenceImpl = nullptr;
    Result result = m_iWrapperVKImpl.CreateFenceVK(m_Impl, fenceVKDesc, fenceImpl);

    fence = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<FenceVal>(fence, fenceImpl, m_iCoreImpl.DestroyFence);

    return result;
}
#endif

#if NRI_ENABLE_D3D12_SUPPORT
NRI_INLINE Result DeviceVal::CreateFence(const FenceD3D12Desc& fenceD3D12Desc, Fence*& fence) {
    NRI_RETURN_ON_FAILURE(this, fenceD3D12Desc.d3d12Fence != 0, Result::INVALID_ARGUMENT, "'d3d12Fence' is NULL");

    Fence* fenceImpl = nullptr;
    Result result = m_iWrapperD3D12Impl.CreateFenceD3D12(m_Impl, fenceD3D12Desc, fenceImpl);

    fence = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<FenceVal>(fence, fenceImpl, m_iCoreImpl.DestroyFence);

    return result;
}
#endif

#if NRI_ENABLE_METAL_SUPPORT
NRI_INLINE Result DeviceVal::CreateFence(const FenceMetalDesc& fenceMetalDesc, Fence*& fence) {
    NRI_RETURN_ON_FAILURE(this, fenceMetalDesc.mtlSharedEvent != nullptr, Result::INVALID_ARGUMENT, "'mtlSharedEvent' is NULL");

    Fence* fenceImpl = nullptr;
    Result result = m_iWrapperMetalImpl.CreateFenceMetal(m_Impl, fenceMetalDesc, fenceImpl);

    fence = nullptr;

    if (result == Result::SUCCESS)
        result = WrapImplementation<FenceVal>(fence, fenceImpl, m_iCoreImpl.DestroyFence);

    return result;
}
#endif

#if NRI_ENABLE_VK_SUPPORT
NRI_INLINE Result DeviceVal::CreateMemory(const MemoryVKDesc& memoryVKDesc, Memory*& memory) {
    NRI_RETURN_ON_FAILURE(this, memoryVKDesc.vkDeviceMemory != 0, Result::INVALID_ARGUMENT, "'vkDeviceMemory' is NULL");
    NRI_RETURN_ON_FAILURE(this, memoryVKDesc.size > 0, Result::INVALID_ARGUMENT, "'size' is 0");

    Memory* memoryImpl = nullptr;
    Result result = m_iWrapperVKImpl.CreateMemoryVK(m_Impl, memoryVKDesc, memoryImpl);

    memory = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<MemoryVal>(memory, memoryImpl, m_iCoreImpl.FreeMemory, memoryVKDesc.size, MemoryLocation::MAX_NUM);

    if (result == Result::SUCCESS)
        ((MemoryVal*)memory)->SetBaseOffset(memoryVKDesc.offset);

    return result;
}
#endif

#if NRI_ENABLE_D3D12_SUPPORT
NRI_INLINE Result DeviceVal::CreateMemory(const MemoryD3D12Desc& memoryD3D12Desc, Memory*& memory) {
    NRI_RETURN_ON_FAILURE(this, memoryD3D12Desc.d3d12Heap != nullptr, Result::INVALID_ARGUMENT, "'d3d12Heap' is NULL");

    Memory* memoryImpl = nullptr;
    Result result = m_iWrapperD3D12Impl.CreateMemoryD3D12(m_Impl, memoryD3D12Desc, memoryImpl);
    uint64_t size = GetMemorySizeD3D12(memoryD3D12Desc);

    memory = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<MemoryVal>(memory, memoryImpl, m_iCoreImpl.FreeMemory, size, MemoryLocation::MAX_NUM);

    if (result == Result::SUCCESS)
        ((MemoryVal*)memory)->SetBaseOffset(memoryD3D12Desc.offset);

    return result;
}
#endif

NRI_INLINE Result DeviceVal::CreateBuffer(const BufferDesc& bufferDesc, Buffer*& buffer) {
    NRI_RETURN_ON_FAILURE(this, !bufferDesc.shared, Result::INVALID_ARGUMENT, "'shared' buffers must be created with 'CreateCommittedBuffer'");
    NRI_RETURN_ON_FAILURE(this, bufferDesc.size != 0, Result::INVALID_ARGUMENT, "'size' is 0");

    bool isSparse = bufferDesc.usage & BufferUsageBits::SPARSE;
    NRI_RETURN_ON_FAILURE(this, !isSparse || GetDesc().tiers.sparseResources, Result::UNSUPPORTED, "'tiers.sparseResources' is 0");
    NRI_RETURN_ON_FAILURE(this, !isSparse || (GetDesc().graphicsAPI != GraphicsAPI::D3D11) || !(bufferDesc.usage & (BufferUsageBits::VERTEX | BufferUsageBits::INDEX | BufferUsageBits::CONSTANT)), Result::UNSUPPORTED, "D3D11: 'SPARSE' buffers cannot have vertex, index or constant buffer usage");
    NRI_RETURN_ON_FAILURE(this, !isSparse || !(bufferDesc.usage & (BufferUsageBits::VIDEO_DECODE | BufferUsageBits::VIDEO_ENCODE)), Result::INVALID_ARGUMENT, "'SPARSE' buffers can't have video usage");
    NRI_RETURN_ON_FAILURE(this, !isSparse || !(bufferDesc.usage & (BufferUsageBits::ACCELERATION_STRUCTURE_STORAGE | BufferUsageBits::MICROMAP_STORAGE)), Result::INVALID_ARGUMENT, "'SPARSE' buffers can't be acceleration structure or micromap storage");

    Buffer* bufferImpl = nullptr;
    Result result;
    if (isSparse)
        result = m_iSparseImpl.CreateSparseBuffer(m_Impl, bufferDesc, bufferImpl);
    else
        result = m_iLegacyImpl.CreateBuffer(m_Impl, bufferDesc, bufferImpl);

    // Sparse buffers use tile bindings and are never host visible
    buffer = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<BufferVal>(buffer, bufferImpl, m_iCoreImpl.DestroyBuffer, isSparse);

    if (result == Result::SUCCESS && isSparse)
        ((BufferVal*)buffer)->SetMemoryLocation(MemoryLocation::DEVICE);

    return result;
}

#if NRI_ENABLE_VK_SUPPORT
NRI_INLINE Result DeviceVal::CreateBuffer(const BufferVKDesc& bufferVKDesc, Buffer*& buffer) {
    NRI_RETURN_ON_FAILURE(this, bufferVKDesc.vkBuffer != 0, Result::INVALID_ARGUMENT, "'vkBuffer' is NULL");
    NRI_RETURN_ON_FAILURE(this, bufferVKDesc.size > 0, Result::INVALID_ARGUMENT, "'size' is 0");

    // Sparse: "VK_BUFFER_CREATE_SPARSE_RESIDENCY_BIT" (0x2) with "SPARSE_BINDING" (0x1) and "SPARSE_ALIASED" (0x4)
    bool isSparse = bufferVKDesc.vkBufferCreateFlags & 0x2;
    NRI_RETURN_ON_FAILURE(this, !isSparse || GetDesc().tiers.sparseResources, Result::UNSUPPORTED, "'tiers.sparseResources' is 0");
    NRI_RETURN_ON_FAILURE(this, !isSparse || (bufferVKDesc.vkBufferCreateFlags & 0x7) == 0x7, Result::INVALID_ARGUMENT, "'vkBufferCreateFlags' with sparse residency must have sparse binding and aliasing too");

    Buffer* bufferImpl = nullptr;
    Result result = m_iWrapperVKImpl.CreateBufferVK(m_Impl, bufferVKDesc, bufferImpl);

    buffer = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<BufferVal>(buffer, bufferImpl, m_iCoreImpl.DestroyBuffer, true);

    // Sparse buffers are never host visible
    if (result == Result::SUCCESS && (((BufferVal*)buffer)->GetDesc().usage & BufferUsageBits::SPARSE))
        ((BufferVal*)buffer)->SetMemoryLocation(MemoryLocation::DEVICE);

    return result;
}
#endif

#if NRI_ENABLE_D3D11_SUPPORT
NRI_INLINE Result DeviceVal::CreateBuffer(const BufferD3D11Desc& bufferD3D11Desc, Buffer*& buffer) {
    NRI_RETURN_ON_FAILURE(this, bufferD3D11Desc.d3d11Resource != nullptr, Result::INVALID_ARGUMENT, "'d3d11Resource' is NULL");

    Buffer* bufferImpl = nullptr;
    Result result = m_iWrapperD3D11Impl.CreateBufferD3D11(m_Impl, bufferD3D11Desc, bufferImpl);

    buffer = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<BufferVal>(buffer, bufferImpl, m_iCoreImpl.DestroyBuffer, true);

    if (result == Result::SUCCESS && (((BufferVal*)buffer)->GetDesc().usage & BufferUsageBits::SPARSE))
        ((BufferVal*)buffer)->SetMemoryLocation(MemoryLocation::DEVICE);

    return result;
}
#endif

#if NRI_ENABLE_D3D12_SUPPORT
NRI_INLINE Result DeviceVal::CreateBuffer(const BufferD3D12Desc& bufferD3D12Desc, Buffer*& buffer) {
    NRI_RETURN_ON_FAILURE(this, bufferD3D12Desc.d3d12Resource != nullptr, Result::INVALID_ARGUMENT, "'d3d12Resource' is NULL");

    Buffer* bufferImpl = nullptr;
    Result result = m_iWrapperD3D12Impl.CreateBufferD3D12(m_Impl, bufferD3D12Desc, bufferImpl);

    buffer = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<BufferVal>(buffer, bufferImpl, m_iCoreImpl.DestroyBuffer, true);

    // Sparse buffers are never host visible
    if (result == Result::SUCCESS && (((BufferVal*)buffer)->GetDesc().usage & BufferUsageBits::SPARSE))
        ((BufferVal*)buffer)->SetMemoryLocation(MemoryLocation::DEVICE);

    return result;
}
#endif

#if NRI_ENABLE_METAL_SUPPORT
NRI_INLINE Result DeviceVal::CreateBuffer(const BufferMetalDesc& bufferMetalDesc, Buffer*& buffer) {
    NRI_RETURN_ON_FAILURE(this, bufferMetalDesc.mtlBuffer != nullptr, Result::INVALID_ARGUMENT, "'mtlBuffer' is NULL");
    NRI_RETURN_ON_FAILURE(this, bufferMetalDesc.desc.size != 0, Result::INVALID_ARGUMENT, "'desc.size' is 0");

    Buffer* bufferImpl = nullptr;
    Result result = m_iWrapperMetalImpl.CreateBufferMetal(m_Impl, bufferMetalDesc, bufferImpl);

    buffer = nullptr;

    if (result == Result::SUCCESS)
        result = WrapImplementation<BufferVal>(buffer, bufferImpl, m_iCoreImpl.DestroyBuffer, true);

    return result;
}
#endif

NRI_INLINE Result DeviceVal::CreateTexture(const TextureDesc& textureDesc, Texture*& texture) {
    NRI_RETURN_ON_FAILURE(this, !textureDesc.shared, Result::INVALID_ARGUMENT, "'shared' textures must be created with 'CreateCommittedTexture'");
    NRI_RETURN_ON_FAILURE(this, textureDesc.type < TextureType::MAX_NUM, Result::INVALID_ARGUMENT, "'type' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureDesc.format > Format::UNKNOWN && textureDesc.format < Format::MAX_NUM, Result::INVALID_ARGUMENT, "'format' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureDesc.sharingMode < SharingMode::MAX_NUM, Result::INVALID_ARGUMENT, "'sharingMode' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureDesc.width != 0, Result::INVALID_ARGUMENT, "'width' is 0");
    NRI_RETURN_ON_FAILURE(this, textureDesc.videoCodec < VideoCodec::MAX_NUM, Result::INVALID_ARGUMENT, "'videoCodec' is invalid");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & (TextureUsageBits::VIDEO_DECODE | TextureUsageBits::VIDEO_ENCODE)) || textureDesc.videoCodec != VideoCodec::NONE, Result::INVALID_ARGUMENT, "'videoCodec' must not be 'NONE' for video textures");
    NRI_RETURN_ON_FAILURE(this, !textureDesc.videoAV1FilmGrain || ((textureDesc.usage & TextureUsageBits::VIDEO_DECODE) && textureDesc.videoCodec == VideoCodec::AV1), Result::INVALID_ARGUMENT, "'videoAV1FilmGrain' requires 'VIDEO_DECODE' and 'videoCodec = AV1'");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & TextureUsageBits::VIDEO_OUTPUT_ONLY) || ((textureDesc.usage & (TextureUsageBits::VIDEO_DECODE | TextureUsageBits::VIDEO_ENCODE)) && !(textureDesc.usage & TextureUsageBits::VIDEO_REFERENCE_ONLY)), Result::INVALID_ARGUMENT, "'VIDEO_OUTPUT_ONLY' requires 'VIDEO_DECODE' or 'VIDEO_ENCODE' and is incompatible with 'VIDEO_REFERENCE_ONLY'");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & TextureUsageBits::HOST_TRANSFER) || (GetFormatSupport(textureDesc.format) & FormatSupportBits::HOST_COPY), Result::UNSUPPORTED, "'format' does not support 'FormatSupportBits::HOST_COPY'");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & TextureUsageBits::HOST_TRANSFER) || textureDesc.sampleNum == 1, Result::INVALID_ARGUMENT, "'TextureUsageBits::HOST_TRANSFER' is not supported for multisampled textures");

    Dim_t maxMipNum = GetMaxMipNum(textureDesc.width, textureDesc.height, textureDesc.depth);
    NRI_RETURN_ON_FAILURE(this, textureDesc.mipNum <= maxMipNum, Result::INVALID_ARGUMENT, "'mipNum=%u' can't be > %u", textureDesc.mipNum, maxMipNum);

    constexpr TextureUsageBits attachmentBits = TextureUsageBits::COLOR_ATTACHMENT | TextureUsageBits::DEPTH_STENCIL_ATTACHMENT | TextureUsageBits::SHADING_RATE_ATTACHMENT;
    NRI_RETURN_ON_FAILURE(this, textureDesc.sharingMode != SharingMode::EXCLUSIVE || (textureDesc.usage & attachmentBits), Result::INVALID_ARGUMENT, "'EXCLUSIVE' is needed only for attachments to enable DCC on some HW");

    bool isSparse = textureDesc.usage & TextureUsageBits::SPARSE;

    if (isSparse) {
        constexpr TextureUsageBits nonSparseBits = TextureUsageBits::HOST_TRANSFER | TextureUsageBits::VIDEO_DECODE | TextureUsageBits::VIDEO_ENCODE | TextureUsageBits::VIDEO_REFERENCE_ONLY | TextureUsageBits::VIDEO_OUTPUT_ONLY;
        const FormatProps& formatProps = GetFormatProps(textureDesc.format);
        FormatSupportBits formatSupport = GetFormatSupport(textureDesc.format);
        bool is3D = textureDesc.type == TextureType::TEXTURE_3D;

        NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.sparseResources, Result::UNSUPPORTED, "'tiers.sparseResources' is 0");
        NRI_RETURN_ON_FAILURE(this, (textureDesc.type == TextureType::TEXTURE_2D) || is3D, Result::UNSUPPORTED, "'SPARSE' textures must be 'TEXTURE_2D' or 'TEXTURE_3D'");
        NRI_RETURN_ON_FAILURE(this, textureDesc.sampleNum <= 1, Result::INVALID_ARGUMENT, "'SPARSE' textures must have 'sampleNum = 1'");
        NRI_RETURN_ON_FAILURE(this, !formatProps.isDepth && !formatProps.isStencil, Result::INVALID_ARGUMENT, "'SPARSE' textures must have a color format");
        NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & nonSparseBits), Result::INVALID_ARGUMENT, "'SPARSE' textures can't have host transfer or video usage");
        NRI_RETURN_ON_FAILURE(this, !is3D || !(textureDesc.usage & attachmentBits), Result::INVALID_ARGUMENT, "'SPARSE' 3D textures can't have attachment usage");
        NRI_RETURN_ON_FAILURE(this, is3D || (formatSupport & FormatSupportBits::SPARSE), Result::UNSUPPORTED, "'format' does not support 'FormatSupportBits::SPARSE'");
        NRI_RETURN_ON_FAILURE(this, !is3D || (formatSupport & FormatSupportBits::SPARSE_3D), Result::UNSUPPORTED, "'format' does not support 'FormatSupportBits::SPARSE_3D'");
    }

    Texture* textureImpl = nullptr;
    Result result;
    if (isSparse)
        result = m_iSparseImpl.CreateSparseTexture(m_Impl, textureDesc, textureImpl);
    else
        result = m_iLegacyImpl.CreateTexture(m_Impl, textureDesc, textureImpl);

    // The packed-mip layout is only known after creation
    if (result == Result::SUCCESS && isSparse && (textureDesc.layerNum > 1) && (GetDesc().tiers.sparseResources < 4)) {
        TextureSparseDesc textureSparseDesc = {};
        m_iSparseImpl.GetTextureSparseDesc(*textureImpl, textureSparseDesc);

        if (textureSparseDesc.packedMipNum) {
            m_iCoreImpl.DestroyTexture(textureImpl);
            NRI_RETURN_ON_FAILURE(this, false, Result::UNSUPPORTED, "'SPARSE' texture arrays with packed mips require 'tiers.sparseResources >= 4'");
        }
    }

    // Sparse textures use tile bindings instead of whole-resource bindings
    texture = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<TextureVal>(texture, textureImpl, m_iCoreImpl.DestroyTexture, isSparse);

    return result;
}

#if NRI_ENABLE_VK_SUPPORT
NRI_INLINE Result DeviceVal::CreateTexture(const TextureVKDesc& textureVKDesc, Texture*& texture) {
    NRI_RETURN_ON_FAILURE(this, textureVKDesc.vkImage != 0, Result::INVALID_ARGUMENT, "'vkImage' is NULL");
    NRI_RETURN_ON_FAILURE(this, nriConvertVKFormatToNRI(textureVKDesc.vkFormat) != Format::UNKNOWN, Result::INVALID_ARGUMENT, "'vkFormat' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureVKDesc.sampleNum > 0, Result::INVALID_ARGUMENT, "'sampleNum' is 0");
    NRI_RETURN_ON_FAILURE(this, textureVKDesc.layerNum > 0, Result::INVALID_ARGUMENT, "'layerNum' is 0");

    // Sparse: "VK_IMAGE_CREATE_SPARSE_RESIDENCY_BIT" (0x2) with "SPARSE_BINDING" (0x1) and "SPARSE_ALIASED" (0x4), without "2D_ARRAY_COMPATIBLE" (0x20)
    bool isSparse = textureVKDesc.vkImageCreateFlags & 0x2;
    NRI_RETURN_ON_FAILURE(this, !isSparse || GetDesc().tiers.sparseResources, Result::UNSUPPORTED, "'tiers.sparseResources' is 0");
    NRI_RETURN_ON_FAILURE(this, !isSparse || ((textureVKDesc.vkImageCreateFlags & 0x27) == 0x7), Result::INVALID_ARGUMENT, "'vkImageCreateFlags' with sparse residency must have sparse binding and aliasing too, and no 2D array compatibility");
    NRI_RETURN_ON_FAILURE(this, textureVKDesc.mipNum > 0, Result::INVALID_ARGUMENT, "'mipNum' is 0");

    Texture* textureImpl = nullptr;
    Result result = m_iWrapperVKImpl.CreateTextureVK(m_Impl, textureVKDesc, textureImpl);

    texture = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<TextureVal>(texture, textureImpl, m_iCoreImpl.DestroyTexture, true);

    return result;
}
#endif

#if NRI_ENABLE_D3D11_SUPPORT
NRI_INLINE Result DeviceVal::CreateTexture(const TextureD3D11Desc& textureD3D11Desc, Texture*& texture) {
    NRI_RETURN_ON_FAILURE(this, textureD3D11Desc.d3d11Resource != nullptr, Result::INVALID_ARGUMENT, "'d3d11Resource' is NULL");

    Texture* textureImpl = nullptr;
    Result result = m_iWrapperD3D11Impl.CreateTextureD3D11(m_Impl, textureD3D11Desc, textureImpl);

    texture = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<TextureVal>(texture, textureImpl, m_iCoreImpl.DestroyTexture, true);

    return result;
}
#endif

#if NRI_ENABLE_D3D12_SUPPORT
NRI_INLINE Result DeviceVal::CreateTexture(const TextureD3D12Desc& textureD3D12Desc, Texture*& texture) {
    NRI_RETURN_ON_FAILURE(this, textureD3D12Desc.d3d12Resource != nullptr, Result::INVALID_ARGUMENT, "'d3d12Resource' is NULL");

    Texture* textureImpl = nullptr;
    Result result = m_iWrapperD3D12Impl.CreateTextureD3D12(m_Impl, textureD3D12Desc, textureImpl);

    texture = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<TextureVal>(texture, textureImpl, m_iCoreImpl.DestroyTexture, true);

    return result;
}
#endif

#if NRI_ENABLE_METAL_SUPPORT
NRI_INLINE Result DeviceVal::CreateTexture(const TextureMetalDesc& textureMetalDesc, Texture*& texture) {
    const TextureDesc& textureDesc = textureMetalDesc.desc;
    NRI_RETURN_ON_FAILURE(this, textureMetalDesc.mtlTexture != nullptr, Result::INVALID_ARGUMENT, "'mtlTexture' is NULL");
    NRI_RETURN_ON_FAILURE(this, textureDesc.type < TextureType::MAX_NUM, Result::INVALID_ARGUMENT, "'desc.type' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureDesc.format > Format::UNKNOWN && textureDesc.format < Format::MAX_NUM, Result::INVALID_ARGUMENT, "'desc.format' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureDesc.sharingMode < SharingMode::MAX_NUM, Result::INVALID_ARGUMENT, "'desc.sharingMode' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureDesc.width != 0, Result::INVALID_ARGUMENT, "'desc.width' is 0");
    NRI_RETURN_ON_FAILURE(this, textureDesc.mipNum <= GetMaxMipNum(textureDesc.width, textureDesc.height, textureDesc.depth), Result::INVALID_ARGUMENT, "'desc.mipNum' is invalid");

    Texture* textureImpl = nullptr;
    Result result = m_iWrapperMetalImpl.CreateTextureMetal(m_Impl, textureMetalDesc, textureImpl);

    texture = nullptr;

    if (result == Result::SUCCESS)
        result = WrapImplementation<TextureVal>(texture, textureImpl, m_iCoreImpl.DestroyTexture, true);

    return result;
}

NRI_INLINE Result DeviceVal::GetRootSignature(const PipelineLayout& pipelineLayout, char* json, uint64_t& size) {
    NRI_RETURN_ON_FAILURE(this, json == nullptr || size != 0, Result::INVALID_ARGUMENT, "'size' is 0");

    const PipelineLayout* pipelineLayoutImpl = NRI_GET_IMPL(PipelineLayout, &pipelineLayout);

    return m_iWrapperMetalImpl.GetRootSignatureMetal(*pipelineLayoutImpl, json, size);
}
#endif

NRI_INLINE Result DeviceVal::CreatePipeline(const GraphicsPipelineDesc& graphicsPipelineDesc, Pipeline*& pipeline) {
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.pipelineLayout != nullptr, Result::INVALID_ARGUMENT, "'pipelineLayout' is NULL");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.shaders != nullptr, Result::INVALID_ARGUMENT, "'shaders' is NULL");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.shaderNum > 0, Result::INVALID_ARGUMENT, "'shaderNum' is 0");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.inputAssembly.topology < Topology::MAX_NUM, Result::INVALID_ARGUMENT, "'inputAssembly.topology' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.inputAssembly.primitiveRestart < PrimitiveRestart::MAX_NUM, Result::INVALID_ARGUMENT, "'inputAssembly.primitiveRestart' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.rasterization.fillMode < FillMode::MAX_NUM, Result::INVALID_ARGUMENT, "'rasterization.fillMode' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.rasterization.cullMode < CullMode::MAX_NUM, Result::INVALID_ARGUMENT, "'rasterization.cullMode' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.outputMerger.depthStencilFormat < Format::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger.depthStencilFormat' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.outputMerger.logicOp < LogicOp::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger.logicOp' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.outputMerger.multiview < Multiview::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger.multiview' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.robustness < Robustness::MAX_NUM, Result::INVALID_ARGUMENT, "'robustness' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.outputMerger.colorNum == 0 || graphicsPipelineDesc.outputMerger.colors != nullptr, Result::INVALID_ARGUMENT, "'outputMerger.colors' is NULL");

    if (graphicsPipelineDesc.vertexInput) {
        NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.vertexInput->attributeNum == 0 || graphicsPipelineDesc.vertexInput->attributes != nullptr, Result::INVALID_ARGUMENT, "'vertexInput->attributes' is NULL");
        NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.vertexInput->streamNum == 0 || graphicsPipelineDesc.vertexInput->streams != nullptr, Result::INVALID_ARGUMENT, "'vertexInput->streams' is NULL");
        NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.vertexInput->attributeNum <= GetDesc().shaderStage.vertex.attributeMaxNum, Result::INVALID_ARGUMENT, "'vertexInput->attributeNum' exceeds 'shaderStage.vertex.attributeMaxNum'");

        for (uint32_t i = 0; i < graphicsPipelineDesc.vertexInput->attributeNum; i++) {
            NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.vertexInput->attributes[i].format < Format::MAX_NUM, Result::INVALID_ARGUMENT, "'vertexInput->attributes[%u].format' is invalid", i);
            NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.vertexInput->attributes[i].streamIndex < graphicsPipelineDesc.vertexInput->streamNum, Result::INVALID_ARGUMENT, "'vertexInput->attributes[%u].streamIndex' must be < 'vertexInput->streamNum'", i);
        }

        for (uint32_t i = 0; i < graphicsPipelineDesc.vertexInput->streamNum; i++) {
            NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.vertexInput->streams[i].bindingSlot < GetDesc().shaderStage.vertex.streamMaxNum, Result::INVALID_ARGUMENT, "'vertexInput->streams[%u].bindingSlot' must be < 'shaderStage.vertex.streamMaxNum'", i);
            NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.vertexInput->streams[i].stepRate < VertexStreamStepRate::MAX_NUM, Result::INVALID_ARGUMENT, "'vertexInput->streams[%u].stepRate' is invalid", i);
            NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.vertexInput->streams[i].instanceStepRate <= 1 || graphicsPipelineDesc.vertexInput->streams[i].stepRate == VertexStreamStepRate::PER_INSTANCE, Result::INVALID_ARGUMENT, "'vertexInput->streams[%u].instanceStepRate' needs 'PER_INSTANCE'", i);
            NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.vertexInput->streams[i].instanceStepRate <= 1 || GetDesc().features.instanceStepRate, Result::INVALID_ARGUMENT, "'vertexInput->streams[%u].instanceStepRate' is > 1, but 'features.instanceStepRate' is false", i);
            NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.vertexInput->streams[i].instanceStepRate <= GetDesc().shaderStage.vertex.instanceStepRateMax, Result::INVALID_ARGUMENT, "'vertexInput->streams[%u].instanceStepRate' exceeds 'shaderStage.vertex.instanceStepRateMax'", i);
            NRI_RETURN_ON_FAILURE(this, GetDesc().features.extendedDynamicState || graphicsPipelineDesc.vertexInput->streams[i].stride != 0, Result::INVALID_ARGUMENT, "'vertexInput->streams[%u].stride' is 0, but 'features.extendedDynamicState' is false", i);
        }
    }

    const PipelineLayoutVal& pipelineLayout = *(PipelineLayoutVal*)graphicsPipelineDesc.pipelineLayout;
    StageBits shaderStages = pipelineLayout.GetPipelineLayoutDesc().shaderStages;
    bool hasEntryPoint = false;
    uint32_t uniqueShaderStages = 0;
    uint32_t bundleStages = 0;
    for (uint32_t i = 0; i < graphicsPipelineDesc.shaderNum; i++) {
        const ShaderDesc* shaderDesc = graphicsPipelineDesc.shaders + i;
        if (shaderDesc->stage == StageBits::VERTEX_SHADER || shaderDesc->stage == StageBits::MESH_SHADER)
            hasEntryPoint = true;

        NRI_RETURN_ON_FAILURE(this, shaderDesc->stage & shaderStages, Result::INVALID_ARGUMENT, "'shaders[%u].stage' is not enabled in the pipeline layout", i);
        NRI_RETURN_ON_FAILURE(this, shaderDesc->bytecode != nullptr, Result::INVALID_ARGUMENT, "'shaders[%u].bytecode' is invalid", i);
        NRI_RETURN_ON_FAILURE(this, shaderDesc->size != 0, Result::INVALID_ARGUMENT, "'shaders[%u].size' is 0", i);
        NRI_RETURN_ON_FAILURE(this, IsShaderStageValid(shaderDesc->stage, uniqueShaderStages, StageBits::GRAPHICS_SHADERS), Result::INVALID_ARGUMENT, "'shaders[%u].stage' must include only 1 graphics shader stage, unique for the entire pipeline", i);
        NRI_RETURN_ON_FAILURE(this, IsShaderStageSupported(GetDesc(), shaderDesc->stage), Result::INVALID_ARGUMENT, "'shaders[%u].stage' is not supported", i);
        NRI_RETURN_ON_FAILURE(this, IsThreadGroupSizeValid(GetDesc(), *shaderDesc), Result::INVALID_ARGUMENT, "'shaders[%u].threadGroupSizeX/Y/Z' must be non-zero and within 'shaderStage' limits for a native metallib mesh or task shader", i);
        NRI_RETURN_ON_FAILURE(this, IsShaderBytecodeSupported(GetDesc(), *shaderDesc), Result::UNSUPPORTED, "'shaders[%u]' is DXIL, but 'features.shaderBytecodeDXIL' is false", i);

        const char* bundleError = GetMetalBundleError(GetDesc().graphicsAPI, *shaderDesc);
        NRI_RETURN_ON_FAILURE(this, !bundleError, Result::INVALID_ARGUMENT, "'shaders[%u]' is an invalid Metal converter bundle: %s", i, bundleError);

        if (IsMetalBundle(GetDesc().graphicsAPI, *shaderDesc))
            bundleStages |= (uint32_t)shaderDesc->stage;
    }
    NRI_RETURN_ON_FAILURE(this, hasEntryPoint, Result::INVALID_ARGUMENT, "a VERTEX or MESH shader is not provided");

    // Metal converter bundles have no geometry / tessellation emulation, sample mask and input topology (see "NRIWrapperMetal.h")
    if (bundleStages) {
        bool hasEmulation = uniqueShaderStages & (uint32_t)(StageBits::GEOMETRY_SHADER | StageBits::TESSELLATION_SHADERS);
        bool hasSampleMask = graphicsPipelineDesc.multisample && graphicsPipelineDesc.multisample->sampleMask != ALL;
        NRI_RETURN_ON_FAILURE(this, !hasEmulation, Result::INVALID_ARGUMENT, "Metal converter bundles can't be used with geometry or tessellation shaders");
        NRI_RETURN_ON_FAILURE(this, !(bundleStages & (uint32_t)StageBits::FRAGMENT_SHADER) || !hasSampleMask, Result::INVALID_ARGUMENT, "a Metal converter bundle fragment shader requires 'sampleMask = ALL'");
        NRI_RETURN_ON_FAILURE(this, !(bundleStages & (uint32_t)StageBits::VERTEX_SHADER) || graphicsPipelineDesc.inputAssembly.topology != Topology::POINT_LIST, Result::INVALID_ARGUMENT, "a Metal converter bundle vertex shader can't be used with 'POINT_LIST'");
    }

    for (uint32_t i = 0; i < graphicsPipelineDesc.outputMerger.colorNum; i++) {
        const ColorAttachmentDesc* color = graphicsPipelineDesc.outputMerger.colors + i;
        NRI_RETURN_ON_FAILURE(this, color->format > Format::UNKNOWN && color->format < Format::BC1_RGBA_UNORM, Result::INVALID_ARGUMENT, "'outputMerger->color[%u].format=%u' is invalid", i, color->format);
        NRI_RETURN_ON_FAILURE(this, color->colorBlend.srcFactor < BlendFactor::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger->color[%u].colorBlend.srcFactor' is invalid", i);
        NRI_RETURN_ON_FAILURE(this, color->colorBlend.dstFactor < BlendFactor::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger->color[%u].colorBlend.dstFactor' is invalid", i);
        NRI_RETURN_ON_FAILURE(this, color->colorBlend.op < BlendOp::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger->color[%u].colorBlend.op' is invalid", i);
        NRI_RETURN_ON_FAILURE(this, color->alphaBlend.srcFactor < BlendFactor::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger->color[%u].alphaBlend.srcFactor' is invalid", i);
        NRI_RETURN_ON_FAILURE(this, color->alphaBlend.dstFactor < BlendFactor::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger->color[%u].alphaBlend.dstFactor' is invalid", i);
        NRI_RETURN_ON_FAILURE(this, color->alphaBlend.op < BlendOp::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger->color[%u].alphaBlend.op' is invalid", i);

        if (color->blendEnabled && !GetDesc().features.constantAlphaBlendFactors) {
            NRI_RETURN_ON_FAILURE(this, !IsConstantAlphaBlendFactor(color->colorBlend.srcFactor), Result::INVALID_ARGUMENT, "'outputMerger->color[%u].colorBlend.srcFactor' requires 'features.constantAlphaBlendFactors'", i);
            NRI_RETURN_ON_FAILURE(this, !IsConstantAlphaBlendFactor(color->colorBlend.dstFactor), Result::INVALID_ARGUMENT, "'outputMerger->color[%u].colorBlend.dstFactor' requires 'features.constantAlphaBlendFactors'", i);
        }
    }

    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.outputMerger.depth.compareOp < CompareOp::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger.depth.compareOp' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.outputMerger.stencil.front.compareOp < CompareOp::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger.stencil.front.compareOp' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.outputMerger.stencil.front.failOp < StencilOp::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger.stencil.front.failOp' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.outputMerger.stencil.front.passOp < StencilOp::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger.stencil.front.passOp' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.outputMerger.stencil.front.depthFailOp < StencilOp::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger.stencil.front.depthFailOp' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.outputMerger.stencil.back.compareOp < CompareOp::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger.stencil.back.compareOp' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.outputMerger.stencil.back.failOp < StencilOp::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger.stencil.back.failOp' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.outputMerger.stencil.back.passOp < StencilOp::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger.stencil.back.passOp' is invalid");
    NRI_RETURN_ON_FAILURE(this, graphicsPipelineDesc.outputMerger.stencil.back.depthFailOp < StencilOp::MAX_NUM, Result::INVALID_ARGUMENT, "'outputMerger.stencil.back.depthFailOp' is invalid");

    if (graphicsPipelineDesc.rasterization.conservativeRaster)
        NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.conservativeRaster, Result::INVALID_ARGUMENT, "'tiers.conservativeRaster' must be > 0");

    if (graphicsPipelineDesc.rasterization.lineSmoothing)
        NRI_RETURN_ON_FAILURE(this, GetDesc().features.lineSmoothing, Result::INVALID_ARGUMENT, "'features.lineSmoothing' is false");

    if (graphicsPipelineDesc.rasterization.shadingRate)
        NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.shadingRate, Result::INVALID_ARGUMENT, "'tiers.shadingRate' must be > 0");

    if (graphicsPipelineDesc.multisample && graphicsPipelineDesc.multisample->sampleLocations)
        NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.sampleLocations, Result::INVALID_ARGUMENT, "'tiers.sampleLocations' must be > 0");

    if (graphicsPipelineDesc.outputMerger.depth.boundsTest)
        NRI_RETURN_ON_FAILURE(this, GetDesc().features.depthBoundsTest, Result::INVALID_ARGUMENT, "'features.depthBoundsTest' is false");

    if (graphicsPipelineDesc.outputMerger.logicOp != LogicOp::NONE)
        NRI_RETURN_ON_FAILURE(this, GetDesc().features.logicOp, Result::INVALID_ARGUMENT, "'features.logicOp' is false");

    if (graphicsPipelineDesc.outputMerger.viewMask != 0)
        NRI_RETURN_ON_FAILURE(this, GetDesc().features.flexibleMultiview || GetDesc().features.layerBasedMultiview || GetDesc().features.viewportBasedMultiview, Result::INVALID_ARGUMENT, "multiview is not supported");

    if (graphicsPipelineDesc.flags & GraphicsPipelineBits::FAIL_ON_CACHE_MISS) {
        if (!GetDesc().features.pipelineCacheControl)
            NRI_REPORT_WARNING(this, "'features.pipelineCacheControl' is false - 'FAIL_ON_CACHE_MISS' will be silently ignored");
        else if (!graphicsPipelineDesc.cache)
            NRI_REPORT_WARNING(this, "'flags' has 'FAIL_ON_CACHE_MISS' set but 'cache' is NULL - the create will always fail");
    }

    auto graphicsPipelineDescImpl = graphicsPipelineDesc;
    graphicsPipelineDescImpl.pipelineLayout = NRI_GET_IMPL(PipelineLayout, graphicsPipelineDesc.pipelineLayout);
    graphicsPipelineDescImpl.cache = NRI_GET_IMPL(PipelineCache, graphicsPipelineDesc.cache);

    Pipeline* pipelineImpl = nullptr;
    Result result = m_iCoreImpl.CreateGraphicsPipeline(m_Impl, graphicsPipelineDescImpl, pipelineImpl);

    pipeline = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<PipelineVal>(pipeline, pipelineImpl, m_iCoreImpl.DestroyPipeline, graphicsPipelineDesc);

    return result;
}

NRI_INLINE Result DeviceVal::CreatePipeline(const ComputePipelineDesc& computePipelineDesc, Pipeline*& pipeline) {
    NRI_RETURN_ON_FAILURE(this, computePipelineDesc.pipelineLayout != nullptr, Result::INVALID_ARGUMENT, "'pipelineLayout' is NULL");
    NRI_RETURN_ON_FAILURE(this, computePipelineDesc.shader.size != 0, Result::INVALID_ARGUMENT, "'shader.size' is 0");
    NRI_RETURN_ON_FAILURE(this, computePipelineDesc.shader.bytecode != nullptr, Result::INVALID_ARGUMENT, "'shader.bytecode' is NULL");
    NRI_RETURN_ON_FAILURE(this, computePipelineDesc.shader.stage == StageBits::COMPUTE_SHADER, Result::INVALID_ARGUMENT, "'shader.stage' must be 'StageBits::COMPUTE_SHADER'");
    NRI_RETURN_ON_FAILURE(this, IsThreadGroupSizeValid(GetDesc(), computePipelineDesc.shader), Result::INVALID_ARGUMENT, "'shader.threadGroupSizeX/Y/Z' must be non-zero and within 'shaderStage.compute' limits for a native metallib compute shader");
    NRI_RETURN_ON_FAILURE(this, IsShaderBytecodeSupported(GetDesc(), computePipelineDesc.shader), Result::UNSUPPORTED, "'shader' is DXIL, but 'features.shaderBytecodeDXIL' is false");
    NRI_RETURN_ON_FAILURE(this, computePipelineDesc.robustness < Robustness::MAX_NUM, Result::INVALID_ARGUMENT, "'robustness' is invalid");

    const char* bundleError = GetMetalBundleError(GetDesc().graphicsAPI, computePipelineDesc.shader);
    NRI_RETURN_ON_FAILURE(this, !bundleError, Result::INVALID_ARGUMENT, "'shader' is an invalid Metal converter bundle: %s", bundleError);

    if (computePipelineDesc.flags & ComputePipelineBits::FAIL_ON_CACHE_MISS) {
        if (!GetDesc().features.pipelineCacheControl)
            NRI_REPORT_WARNING(this, "'features.pipelineCacheControl' is false - 'FAIL_ON_CACHE_MISS' will be silently ignored");
        else if (!computePipelineDesc.cache)
            NRI_REPORT_WARNING(this, "'flags' has 'FAIL_ON_CACHE_MISS' set but 'cache' is NULL - the create will always fail");
    }

    auto computePipelineDescImpl = computePipelineDesc;
    computePipelineDescImpl.pipelineLayout = NRI_GET_IMPL(PipelineLayout, computePipelineDesc.pipelineLayout);
    computePipelineDescImpl.cache = NRI_GET_IMPL(PipelineCache, computePipelineDesc.cache);

    Pipeline* pipelineImpl = nullptr;
    Result result = m_iCoreImpl.CreateComputePipeline(m_Impl, computePipelineDescImpl, pipelineImpl);

    pipeline = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<PipelineVal>(pipeline, pipelineImpl, m_iCoreImpl.DestroyPipeline, computePipelineDesc);

    return result;
}

NRI_INLINE Result DeviceVal::CreatePipeline(const RayTracingPipelineDesc& rayTracingPipelineDesc, Pipeline*& pipeline) {
    NRI_RETURN_ON_FAILURE(this, rayTracingPipelineDesc.pipelineLayout != nullptr, Result::INVALID_ARGUMENT, "'pipelineLayout' is NULL");
    NRI_RETURN_ON_FAILURE(this, rayTracingPipelineDesc.shaderLibrary != nullptr, Result::INVALID_ARGUMENT, "'shaderLibrary' is NULL");
    NRI_RETURN_ON_FAILURE(this, rayTracingPipelineDesc.shaderGroups != nullptr, Result::INVALID_ARGUMENT, "'shaderGroups' is NULL");
    NRI_RETURN_ON_FAILURE(this, rayTracingPipelineDesc.shaderGroupNum != 0, Result::INVALID_ARGUMENT, "'shaderGroupNum' is 0");
    NRI_RETURN_ON_FAILURE(this, rayTracingPipelineDesc.recursionMaxDepth != 0, Result::INVALID_ARGUMENT, "'recursionMaxDepth' is 0");
    NRI_RETURN_ON_FAILURE(this, rayTracingPipelineDesc.recursionMaxDepth <= GetDesc().shaderStage.rayTracing.recursionMaxDepth, Result::INVALID_ARGUMENT, "'recursionMaxDepth' exceeds the supported limit");
    NRI_RETURN_ON_FAILURE(this, rayTracingPipelineDesc.robustness < Robustness::MAX_NUM, Result::INVALID_ARGUMENT, "'robustness' is invalid");

    const ShaderRecordDesc& record = rayTracingPipelineDesc.shaderRecord;
    NRI_RETURN_ON_FAILURE(this, record.size % 4 == 0, Result::INVALID_ARGUMENT, "'shaderRecord.size' must be a multiple of 4");
    NRI_RETURN_ON_FAILURE(this, record.size <= GetDesc().shaderStage.rayTracing.shaderRecordMaxSize, Result::INVALID_ARGUMENT, "'shaderRecord.size' exceeds the supported limit");

    const ShaderLibraryDesc& shaderLibrary = *rayTracingPipelineDesc.shaderLibrary;
    NRI_RETURN_ON_FAILURE(this, shaderLibrary.shaders != nullptr, Result::INVALID_ARGUMENT, "'shaderLibrary->shaders' is NULL");
    NRI_RETURN_ON_FAILURE(this, shaderLibrary.shaderNum != 0, Result::INVALID_ARGUMENT, "'shaderLibrary->shaderNum' is 0");

    for (uint32_t i = 0; i < shaderLibrary.shaderNum; i++) {
        const ShaderDesc& shaderDesc = shaderLibrary.shaders[i];

        NRI_RETURN_ON_FAILURE(this, shaderDesc.bytecode != nullptr, Result::INVALID_ARGUMENT, "'shaderLibrary->shaders[%u].bytecode' is NULL", i);
        NRI_RETURN_ON_FAILURE(this, shaderDesc.size != 0, Result::INVALID_ARGUMENT, "'shaderLibrary->shaders[%u].size' is 0", i);
        NRI_RETURN_ON_FAILURE(this, IsRayTracingShaderStageValid(shaderDesc.stage, StageBits::RAY_TRACING_SHADERS), Result::INVALID_ARGUMENT, "'shaderLibrary->shaders[%u].stage' must include only 1 ray tracing shader stage", i);
    }

    uint32_t generalStages = (uint32_t)(StageBits::RAYGEN_SHADER | StageBits::MISS_SHADER | StageBits::CALLABLE_SHADER);
    for (uint32_t i = 0; i < rayTracingPipelineDesc.shaderGroupNum; i++) {
        uint32_t stages = 0;
        uint32_t shaderNum = 0;

        for (uint32_t index : rayTracingPipelineDesc.shaderGroups[i].shaderIndices) {
            if (!index)
                continue;

            NRI_RETURN_ON_FAILURE(this, index <= shaderLibrary.shaderNum, Result::INVALID_ARGUMENT, "'shaderGroups[%u].shaderIndices' is out of range", i);

            uint32_t stage = (uint32_t)shaderLibrary.shaders[index - 1].stage;
            NRI_RETURN_ON_FAILURE(this, !(stages & stage), Result::INVALID_ARGUMENT, "'shaderGroups[%u]' has more than one shader of a stage", i);
            stages |= stage;
            shaderNum++;
        }

        NRI_RETURN_ON_FAILURE(this, !(stages & generalStages) || shaderNum == 1, Result::INVALID_ARGUMENT, "'shaderGroups[%u]' must contain either one general shader or only hit shaders", i);
    }

    if (rayTracingPipelineDesc.flags & RayTracingPipelineBits::FAIL_ON_CACHE_MISS) {
        if (!GetDesc().features.pipelineCacheControl)
            NRI_REPORT_WARNING(this, "'features.pipelineCacheControl' is false - 'FAIL_ON_CACHE_MISS' will be silently ignored");
        else if (!rayTracingPipelineDesc.cache)
            NRI_REPORT_WARNING(this, "'flags' has 'FAIL_ON_CACHE_MISS' set but 'cache' is NULL - the create will always fail");
    }

    auto pipelineDescImpl = rayTracingPipelineDesc;
    pipelineDescImpl.pipelineLayout = NRI_GET_IMPL(PipelineLayout, rayTracingPipelineDesc.pipelineLayout);
    pipelineDescImpl.cache = NRI_GET_IMPL(PipelineCache, rayTracingPipelineDesc.cache);

    Pipeline* pipelineImpl = nullptr;
    Result result = m_iRayTracingImpl.CreateRayTracingPipeline(m_Impl, pipelineDescImpl, pipelineImpl);

    pipeline = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<PipelineVal>(pipeline, pipelineImpl, m_iCoreImpl.DestroyPipeline, rayTracingPipelineDesc);

    return result;
}

#if NRI_ENABLE_VK_SUPPORT
NRI_INLINE Result DeviceVal::CreatePipeline(const PipelineVKDesc& pipelineVKDesc, Pipeline*& pipeline) {
    NRI_RETURN_ON_FAILURE(this, pipelineVKDesc.vkPipeline != 0, Result::INVALID_ARGUMENT, "'vkPipeline' is NULL");

    Pipeline* pipelineImpl = nullptr;
    Result result = m_iWrapperVKImpl.CreatePipelineVK(m_Impl, pipelineVKDesc, pipelineImpl);

    pipeline = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<PipelineVal>(pipeline, pipelineImpl, m_iCoreImpl.DestroyPipeline);

    return result;
}
#endif

NRI_INLINE Result DeviceVal::CreatePipelineCache(const PipelineCacheDesc& pipelineCacheDesc, PipelineCache*& pipelineCache) {
    NRI_RETURN_ON_FAILURE(this, (pipelineCacheDesc.data == nullptr) == (pipelineCacheDesc.size == 0), Result::INVALID_ARGUMENT, "'data' and 'size' must be both NULL/0 (empty cache) or both non-NULL/non-0 (load from blob)");

    PipelineCache* pipelineCacheImpl = nullptr;
    Result result = m_iCoreImpl.CreatePipelineCache(m_Impl, pipelineCacheDesc, pipelineCacheImpl);

    pipelineCache = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<PipelineCacheVal>(pipelineCache, pipelineCacheImpl, m_iCoreImpl.DestroyPipelineCache);

    return result;
}

NRI_INLINE Result DeviceVal::CreateMicromap(const MicromapDesc& micromapDesc, Micromap*& micromap) {
    NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.rayTracing >= 3, Result::INVALID_ARGUMENT, "'tiers.rayTracing < 3'");
    NRI_RETURN_ON_FAILURE(this, micromapDesc.usageNum != 0, Result::INVALID_ARGUMENT, "'usageNum' is 0");
    NRI_RETURN_ON_FAILURE(this, micromapDesc.usages != nullptr, Result::INVALID_ARGUMENT, "'usages' is NULL");

    for (uint32_t i = 0; i < micromapDesc.usageNum; i++)
        NRI_RETURN_ON_FAILURE(this, micromapDesc.usages[i].format < MicromapFormat::MAX_NUM, Result::INVALID_ARGUMENT, "'usages[%u].format' is invalid", i);

    Micromap* micromapImpl = nullptr;
    Result result = m_iLegacyImpl.CreateMicromap(m_Impl, micromapDesc, micromapImpl);

    micromap = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<MicromapVal>(micromap, micromapImpl, m_iRayTracingImpl.DestroyMicromap, false);

    return result;
}

NRI_INLINE Result DeviceVal::CreateQueryPool(const QueryPoolDesc& queryPoolDesc, QueryPool*& queryPool) {
    NRI_RETURN_ON_FAILURE(this, queryPoolDesc.queryType < QueryType::MAX_NUM, Result::INVALID_ARGUMENT, "'queryType' is invalid");
    NRI_RETURN_ON_FAILURE(this, queryPoolDesc.capacity > 0, Result::INVALID_ARGUMENT, "'capacity' is 0");

    if (queryPoolDesc.queryType == QueryType::TIMESTAMP) {
        NRI_RETURN_ON_FAILURE(this, GetDesc().features.timestamp, Result::INVALID_ARGUMENT, "'features.timestamp' is false");
    } else if (queryPoolDesc.queryType == QueryType::TIMESTAMP_COPY_QUEUE) {
        NRI_RETURN_ON_FAILURE(this, GetDesc().features.timestampCopyQueue, Result::INVALID_ARGUMENT, "'features.timestampCopyQueue' is false");
    } else if (queryPoolDesc.queryType == QueryType::OCCLUSION) {
        NRI_RETURN_ON_FAILURE(this, GetDesc().features.occlusion, Result::INVALID_ARGUMENT, "'features.occlusion' is false");
    } else if (queryPoolDesc.queryType == QueryType::PIPELINE_STATISTICS) {
        NRI_RETURN_ON_FAILURE(this, GetDesc().features.pipelineStatistics, Result::INVALID_ARGUMENT, "'features.pipelineStatistics' is false");
    } else if (queryPoolDesc.queryType == QueryType::ACCELERATION_STRUCTURE_SIZE || queryPoolDesc.queryType == QueryType::ACCELERATION_STRUCTURE_COMPACTED_SIZE) {
        NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.rayTracing != 0, Result::INVALID_ARGUMENT, "'tiers.rayTracing = 0'");
    } else if (queryPoolDesc.queryType == QueryType::MICROMAP_COMPACTED_SIZE) {
        NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.rayTracing >= 3, Result::INVALID_ARGUMENT, "'tiers.rayTracing < 3'");
    }

    QueryPool* queryPoolImpl = nullptr;
    Result result = m_iCoreImpl.CreateQueryPool(m_Impl, queryPoolDesc, queryPoolImpl);

    queryPool = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<QueryPoolVal>(queryPool, queryPoolImpl, m_iCoreImpl.DestroyQueryPool, queryPoolDesc.queryType, queryPoolDesc.capacity);

    return result;
}

#if NRI_ENABLE_VK_SUPPORT
NRI_INLINE Result DeviceVal::CreateQueryPool(const QueryPoolVKDesc& queryPoolVKDesc, QueryPool*& queryPool) {
    NRI_RETURN_ON_FAILURE(this, queryPoolVKDesc.vkQueryPool != 0, Result::INVALID_ARGUMENT, "'vkQueryPool' is NULL");

    QueryPool* queryPoolImpl = nullptr;
    Result result = m_iWrapperVKImpl.CreateQueryPoolVK(m_Impl, queryPoolVKDesc, queryPoolImpl);

    queryPool = nullptr;
    if (result == Result::SUCCESS) {
        QueryType queryType = GetQueryTypeVK(queryPoolVKDesc.vkQueryType);
        result = WrapImplementation<QueryPoolVal>(queryPool, queryPoolImpl, m_iCoreImpl.DestroyQueryPool, queryType, 0);
    }

    return result;
}
#endif

NRI_INLINE Result DeviceVal::CreateSwapChain(const SwapChainDesc& swapChainDesc, SwapChain*& swapChain) {
    NRI_RETURN_ON_FAILURE(this, swapChainDesc.queue != nullptr, Result::INVALID_ARGUMENT, "'queue' is NULL");

    bool isWindowValid = false;
#if defined(__ANDROID__)
    isWindowValid = swapChainDesc.window.android.nativeWindow != nullptr;
#elif defined(_WIN32)
    isWindowValid = swapChainDesc.window.windows.hwnd != nullptr;
#elif defined(__APPLE__)
    isWindowValid = swapChainDesc.window.metal.caMetalLayer != nullptr;
#else
#    if NRI_ENABLE_XLIB_SUPPORT
    isWindowValid = swapChainDesc.window.x11.dpy != nullptr && swapChainDesc.window.x11.window != 0;
#    endif
#    if NRI_ENABLE_WAYLAND_SUPPORT
    isWindowValid = isWindowValid || (swapChainDesc.window.wayland.display != nullptr && swapChainDesc.window.wayland.surface != nullptr);
#    endif
#endif
    NRI_RETURN_ON_FAILURE(this, isWindowValid, Result::INVALID_ARGUMENT, "'window' is invalid");
    NRI_RETURN_ON_FAILURE(this, swapChainDesc.width != 0, Result::INVALID_ARGUMENT, "'width' is 0");
    NRI_RETURN_ON_FAILURE(this, swapChainDesc.height != 0, Result::INVALID_ARGUMENT, "'height' is 0");
    NRI_RETURN_ON_FAILURE(this, swapChainDesc.textureNum != 0, Result::INVALID_ARGUMENT, "'textureNum' is invalid");
    NRI_RETURN_ON_FAILURE(this, swapChainDesc.format < SwapChainFormat::MAX_NUM, Result::INVALID_ARGUMENT, "'format' is invalid");
    NRI_RETURN_ON_FAILURE(this, swapChainDesc.scaling < Scaling::MAX_NUM, Result::INVALID_ARGUMENT, "'scaling' is invalid");
    NRI_RETURN_ON_FAILURE(this, swapChainDesc.gravityX < Gravity::MAX_NUM, Result::INVALID_ARGUMENT, "'gravityX' is invalid");
    NRI_RETURN_ON_FAILURE(this, swapChainDesc.gravityY < Gravity::MAX_NUM, Result::INVALID_ARGUMENT, "'gravityY' is invalid");

    if (swapChainDesc.hdrMetadata) {
        const HdrMetadata& metadata = *swapChainDesc.hdrMetadata;
        NRI_RETURN_ON_FAILURE(this, IsChromaticityValid(metadata.redPrimary), Result::INVALID_ARGUMENT, "'hdrMetadata.redPrimary' must be in [0; 1]");
        NRI_RETURN_ON_FAILURE(this, IsChromaticityValid(metadata.greenPrimary), Result::INVALID_ARGUMENT, "'hdrMetadata.greenPrimary' must be in [0; 1]");
        NRI_RETURN_ON_FAILURE(this, IsChromaticityValid(metadata.bluePrimary), Result::INVALID_ARGUMENT, "'hdrMetadata.bluePrimary' must be in [0; 1]");
        NRI_RETURN_ON_FAILURE(this, IsChromaticityValid(metadata.whitePoint), Result::INVALID_ARGUMENT, "'hdrMetadata.whitePoint' must be in [0; 1]");
        NRI_RETURN_ON_FAILURE(this, IsLuminanceValid(metadata.minLuminance), Result::INVALID_ARGUMENT, "'hdrMetadata.minLuminance' must be finite and non-negative");
        NRI_RETURN_ON_FAILURE(this, IsLuminanceValid(metadata.maxLuminance), Result::INVALID_ARGUMENT, "'hdrMetadata.maxLuminance' must be finite and non-negative");
        NRI_RETURN_ON_FAILURE(this, IsLuminanceValid(metadata.maxContentLightLevel), Result::INVALID_ARGUMENT, "'hdrMetadata.maxContentLightLevel' must be finite and non-negative");
        NRI_RETURN_ON_FAILURE(this, IsLuminanceValid(metadata.maxFrameAverageLightLevel), Result::INVALID_ARGUMENT, "'hdrMetadata.maxFrameAverageLightLevel' must be finite and non-negative");
        NRI_RETURN_ON_FAILURE(this, metadata.maxLuminance == 0.0f || metadata.minLuminance <= metadata.maxLuminance, Result::INVALID_ARGUMENT, "'hdrMetadata.minLuminance' exceeds 'maxLuminance'");
        NRI_RETURN_ON_FAILURE(this, metadata.maxContentLightLevel == 0.0f || metadata.maxFrameAverageLightLevel <= metadata.maxContentLightLevel, Result::INVALID_ARGUMENT, "'hdrMetadata.maxFrameAverageLightLevel' exceeds 'maxContentLightLevel'");
    }

    auto swapChainDescImpl = swapChainDesc;
    swapChainDescImpl.queue = NRI_GET_IMPL(Queue, swapChainDesc.queue);

    SwapChain* swapChainImpl = nullptr;
    Result result = m_iSwapChainImpl.CreateSwapChain(m_Impl, swapChainDescImpl, swapChainImpl);

    swapChain = nullptr;
    if (result == Result::SUCCESS) {
        SwapChainVal* impl = Allocate<SwapChainVal>(GetAllocationCallbacks(), *this, swapChainImpl, swapChainDesc);
        result = CreateImplementation(GetAllocationCallbacks(), swapChain, impl);
        if (result != Result::SUCCESS)
            m_iSwapChainImpl.DestroySwapChain(swapChainImpl);
    }

    return result;
}

#if NRI_ENABLE_D3D11_SUPPORT
NRI_INLINE Result DeviceVal::CreateSwapChain(const SwapChainD3D11Desc& swapChainD3D11Desc, SwapChain*& swapChain) {
    swapChain = nullptr;

    NRI_RETURN_ON_FAILURE(this, m_IsExtSupported.swapChain, Result::UNSUPPORTED, "Swap chains are not supported");
    NRI_RETURN_ON_FAILURE(this, swapChainD3D11Desc.dxgiSwapChain != nullptr, Result::INVALID_ARGUMENT, "'dxgiSwapChain' is NULL");

    SwapChain* swapChainImpl = nullptr;
    Result result = m_iWrapperD3D11Impl.CreateSwapChainD3D11(m_Impl, swapChainD3D11Desc, swapChainImpl);

    if (result == Result::SUCCESS)
        result = WrapSwapChain(*this, swapChainImpl, swapChainD3D11Desc.flags, swapChain);

    return result;
}
#endif

#if NRI_ENABLE_D3D12_SUPPORT
NRI_INLINE Result DeviceVal::CreateSwapChain(const SwapChainD3D12Desc& swapChainD3D12Desc, SwapChain*& swapChain) {
    swapChain = nullptr;

    NRI_RETURN_ON_FAILURE(this, m_IsExtSupported.swapChain, Result::UNSUPPORTED, "Swap chains are not supported");
    NRI_RETURN_ON_FAILURE(this, swapChainD3D12Desc.dxgiSwapChain != nullptr, Result::INVALID_ARGUMENT, "'dxgiSwapChain' is NULL");

    SwapChain* swapChainImpl = nullptr;
    Result result = m_iWrapperD3D12Impl.CreateSwapChainD3D12(m_Impl, swapChainD3D12Desc, swapChainImpl);

    if (result == Result::SUCCESS)
        result = WrapSwapChain(*this, swapChainImpl, swapChainD3D12Desc.flags, swapChain);

    return result;
}
#endif

#if NRI_ENABLE_VK_SUPPORT
NRI_INLINE Result DeviceVal::CreateSwapChain(const SwapChainVKDesc& swapChainVKDesc, SwapChain*& swapChain) {
    swapChain = nullptr;

    NRI_RETURN_ON_FAILURE(this, m_IsExtSupported.swapChain, Result::UNSUPPORTED, "Swap chains are not supported");
    NRI_RETURN_ON_FAILURE(this, swapChainVKDesc.vkSwapChain != 0, Result::INVALID_ARGUMENT, "'vkSwapChain' is NULL");
    NRI_RETURN_ON_FAILURE(this, swapChainVKDesc.queue != nullptr, Result::INVALID_ARGUMENT, "'queue' is NULL");
    NRI_RETURN_ON_FAILURE(this, nriConvertVKFormatToNRI(swapChainVKDesc.vkFormat) != Format::UNKNOWN, Result::INVALID_ARGUMENT, "'vkFormat' is invalid");
    NRI_RETURN_ON_FAILURE(this, swapChainVKDesc.vkImageUsageFlags != 0, Result::INVALID_ARGUMENT, "'vkImageUsageFlags' is 0");
    NRI_RETURN_ON_FAILURE(this, swapChainVKDesc.width != 0 && swapChainVKDesc.width <= m_Desc.dimensions.texture2DMaxDim, Result::INVALID_ARGUMENT, "'width' is invalid");
    NRI_RETURN_ON_FAILURE(this, swapChainVKDesc.height != 0 && swapChainVKDesc.height <= m_Desc.dimensions.texture2DMaxDim, Result::INVALID_ARGUMENT, "'height' is invalid");
    NRI_RETURN_ON_FAILURE(this, swapChainVKDesc.layerNum != 0 && swapChainVKDesc.layerNum <= m_Desc.dimensions.textureLayerMaxNum, Result::INVALID_ARGUMENT, "'layerNum' is invalid");
    NRI_RETURN_ON_FAILURE(this, (swapChainVKDesc.flags & SwapChainBits::WAITABLE) == 0 || m_Desc.features.waitableSwapChain, Result::INVALID_ARGUMENT, "'features.waitableSwapChain' is false");
    NRI_RETURN_ON_FAILURE(this, (swapChainVKDesc.flags & SwapChainBits::ALLOW_LOW_LATENCY) == 0 || m_Desc.features.lowLatency, Result::INVALID_ARGUMENT, "'features.lowLatency' is false");

    QueueType queueType = ((const QueueVal*)swapChainVKDesc.queue)->GetType();
    NRI_RETURN_ON_FAILURE(this, queueType == QueueType::GRAPHICS || queueType == QueueType::COMPUTE, Result::INVALID_ARGUMENT, "'queue' must be GRAPHICS or COMPUTE");
    NRI_RETURN_ON_FAILURE(this, queueType != QueueType::COMPUTE || m_Desc.features.presentFromCompute, Result::INVALID_ARGUMENT, "'features.presentFromCompute' is false");

    auto swapChainDescImpl = swapChainVKDesc;
    swapChainDescImpl.queue = NRI_GET_IMPL(Queue, swapChainVKDesc.queue);

    SwapChain* swapChainImpl = nullptr;
    Result result = m_iWrapperVKImpl.CreateSwapChainVK(m_Impl, swapChainDescImpl, swapChainImpl);

    if (result == Result::SUCCESS)
        result = WrapSwapChain(*this, swapChainImpl, swapChainVKDesc.flags, swapChain);

    return result;
}
#endif

NRI_INLINE Result DeviceVal::CreateDescriptor(const SamplerDesc& samplerDesc, Descriptor*& sampler) {
    NRI_RETURN_ON_FAILURE(this, samplerDesc.filters.mag < Filter::MAX_NUM, Result::INVALID_ARGUMENT, "'filters.mag' is invalid");
    NRI_RETURN_ON_FAILURE(this, samplerDesc.filters.min < Filter::MAX_NUM, Result::INVALID_ARGUMENT, "'filters.min' is invalid");
    NRI_RETURN_ON_FAILURE(this, samplerDesc.filters.mip < Filter::MAX_NUM, Result::INVALID_ARGUMENT, "'filters.mip' is invalid");
    NRI_RETURN_ON_FAILURE(this, samplerDesc.filters.op < FilterOp::MAX_NUM, Result::INVALID_ARGUMENT, "'filters.op' is invalid");
    NRI_RETURN_ON_FAILURE(this, samplerDesc.addressModes.u < AddressMode::MAX_NUM, Result::INVALID_ARGUMENT, "'addressModes.u' is invalid");
    NRI_RETURN_ON_FAILURE(this, samplerDesc.addressModes.v < AddressMode::MAX_NUM, Result::INVALID_ARGUMENT, "'addressModes.v' is invalid");
    NRI_RETURN_ON_FAILURE(this, samplerDesc.addressModes.w < AddressMode::MAX_NUM, Result::INVALID_ARGUMENT, "'addressModes.w' is invalid");
    NRI_RETURN_ON_FAILURE(this, samplerDesc.compareOp < CompareOp::MAX_NUM, Result::INVALID_ARGUMENT, "'compareOp' is invalid");

    if (samplerDesc.filters.op != FilterOp::AVERAGE)
        NRI_RETURN_ON_FAILURE(this, GetDesc().features.filterOpMinMax, Result::INVALID_ARGUMENT, "'features.filterOpMinMax' is false");

    if ((samplerDesc.addressModes.u != AddressMode::CLAMP_TO_BORDER && samplerDesc.addressModes.v != AddressMode::CLAMP_TO_BORDER && samplerDesc.addressModes.w != AddressMode::CLAMP_TO_BORDER)
        && (samplerDesc.borderColor.ui.x != 0 || samplerDesc.borderColor.ui.y != 0 || samplerDesc.borderColor.ui.z != 0 || samplerDesc.borderColor.ui.w != 0))
        NRI_REPORT_WARNING(this, "'borderColor' is provided, but 'CLAMP_TO_BORDER' is not requested");

    Descriptor* samplerImpl = nullptr;
    Result result = m_iCoreImpl.CreateSampler(m_Impl, samplerDesc, samplerImpl);

    sampler = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<DescriptorVal>(sampler, samplerImpl, m_iCoreImpl.DestroyDescriptor, DescriptorType::SAMPLER);

    return result;
}

NRI_INLINE Result DeviceVal::CreateDescriptor(const BufferViewDesc& bufferViewDesc, Descriptor*& bufferView) {
    NRI_RETURN_ON_FAILURE(this, bufferViewDesc.buffer != nullptr, Result::INVALID_ARGUMENT, "'buffer' is NULL");
    NRI_RETURN_ON_FAILURE(this, bufferViewDesc.format < Format::MAX_NUM, Result::INVALID_ARGUMENT, "'format' is invalid");
    NRI_RETURN_ON_FAILURE(this, bufferViewDesc.type < BufferView::MAX_NUM, Result::INVALID_ARGUMENT, "'viewType' is invalid");

    const BufferVal& bufferVal = *(BufferVal*)bufferViewDesc.buffer;
    const BufferDesc& bufferDesc = bufferVal.GetDesc();

    NRI_RETURN_ON_FAILURE(this, bufferVal.IsBoundToMemory(), Result::INVALID_ARGUMENT, "'bufferViewDesc.buffer' is not bound to memory");
    NRI_RETURN_ON_FAILURE(this, bufferViewDesc.offset < bufferDesc.size, Result::INVALID_ARGUMENT, "'offset=%" PRIu64 "' must be < buffer 'size=%" PRIu64 "'", bufferViewDesc.offset, bufferDesc.size);

    uint64_t size = bufferViewDesc.size == WHOLE_SIZE ? (bufferDesc.size - bufferViewDesc.offset) : bufferViewDesc.size;
    NRI_RETURN_ON_FAILURE(this, size <= bufferDesc.size - bufferViewDesc.offset, Result::INVALID_ARGUMENT, "'offset=%" PRIu64 "' + 'size=%" PRIu64 "' must be <= buffer 'size=%" PRIu64 "'", bufferViewDesc.offset, size, bufferDesc.size);

    if (bufferViewDesc.type != BufferView::STRUCTURED_BUFFER && bufferViewDesc.type != BufferView::STORAGE_STRUCTURED_BUFFER)
        NRI_RETURN_ON_FAILURE(this, bufferViewDesc.structureStride == 0, Result::INVALID_ARGUMENT, "'structureStride' must be 0 for non-structured views");

    if (bufferViewDesc.type != BufferView::BUFFER && bufferViewDesc.type != BufferView::STORAGE_BUFFER) {
        NRI_RETURN_ON_FAILURE(this, bufferViewDesc.format == Format::UNKNOWN, Result::INVALID_ARGUMENT, "'format' must be 'UNKNOWN' for non-typed views");
    } else {
        NRI_RETURN_ON_FAILURE(this, bufferViewDesc.format != Format::UNKNOWN, Result::INVALID_ARGUMENT, "'format' must not be 'UNKNOWN' for typed views");
    }

    auto bufferViewDescImpl = bufferViewDesc;
    bufferViewDescImpl.buffer = NRI_GET_IMPL(Buffer, bufferViewDesc.buffer);
    bufferViewDescImpl.size = size;

    Descriptor* descriptorImpl = nullptr;
    Result result = m_iCoreImpl.CreateBufferView(bufferViewDescImpl, descriptorImpl);

    bufferView = nullptr;
    if (result == Result::SUCCESS) {
        auto bufferViewDescVal = bufferViewDesc;
        bufferViewDescVal.size = size;
        result = WrapImplementation<DescriptorVal>(bufferView, descriptorImpl, m_iCoreImpl.DestroyDescriptor, bufferViewDescVal);
    }

    return result;
}

NRI_INLINE Result DeviceVal::CreateDescriptor(const TextureViewDesc& textureViewDesc, Descriptor*& textureView) {
    NRI_RETURN_ON_FAILURE(this, textureViewDesc.texture != nullptr, Result::INVALID_ARGUMENT, "'texture' is NULL");

    const TextureVal& textureVal = *(TextureVal*)textureViewDesc.texture;
    const TextureDesc& textureDesc = textureVal.GetDesc();
    TextureViewDesc textureViewDescFixed = FixTextureViewDesc(textureViewDesc, textureDesc);
    NRI_RETURN_ON_FAILURE(this, textureViewDescFixed.type < TextureView::MAX_NUM, Result::INVALID_ARGUMENT, "'viewType' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureViewDescFixed.format > Format::UNKNOWN && textureViewDescFixed.format < Format::MAX_NUM, Result::INVALID_ARGUMENT, "'format' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureViewDescFixed.components.r < ComponentSwizzle::MAX_NUM, Result::INVALID_ARGUMENT, "'components.r' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureViewDescFixed.components.g < ComponentSwizzle::MAX_NUM, Result::INVALID_ARGUMENT, "'components.g' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureViewDescFixed.components.b < ComponentSwizzle::MAX_NUM, Result::INVALID_ARGUMENT, "'components.b' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureViewDescFixed.components.a < ComponentSwizzle::MAX_NUM, Result::INVALID_ARGUMENT, "'components.a' is invalid");

    bool hasComponentSwizzle = textureViewDescFixed.components.r != ComponentSwizzle::IDENTITY || textureViewDescFixed.components.g != ComponentSwizzle::IDENTITY
        || textureViewDescFixed.components.b != ComponentSwizzle::IDENTITY || textureViewDescFixed.components.a != ComponentSwizzle::IDENTITY;
    if (hasComponentSwizzle)
        NRI_RETURN_ON_FAILURE(this, GetDesc().features.componentSwizzle, Result::INVALID_ARGUMENT, "'features.componentSwizzle' is false");

    NRI_RETURN_ON_FAILURE(this, IsTextureViewLayoutValid(textureViewDescFixed, textureDesc), Result::INVALID_ARGUMENT, "'layout' is incompatible with the view type, format, planes or texture usage");

    bool isSampled = textureViewDescFixed.type <= TextureView::TEXTURE_CUBE_ARRAY;
    bool isMixedDepthStencil = textureViewDescFixed.layout == Layout::DEPTH_READONLY_STENCIL_ATTACHMENT || textureViewDescFixed.layout == Layout::DEPTH_ATTACHMENT_STENCIL_READONLY;
    NRI_RETURN_ON_FAILURE(this, GetDesc().graphicsAPI != GraphicsAPI::WGPU || !isSampled || !isMixedDepthStencil, Result::UNSUPPORTED, "WGPU sampled views don't support mixed depth-stencil layouts; use 'DEPTH_STENCIL_READONLY'");
    NRI_RETURN_ON_FAILURE(this, textureViewDescFixed.mipOffset < textureDesc.mipNum, Result::INVALID_ARGUMENT, "'mipOffset' is out of bounds");

    Dim_t depth = GetDimension(GetDesc().graphicsAPI, textureDesc, 2, textureViewDescFixed.mipOffset);
    Dim_t mipNum = textureViewDescFixed.mipNum == REMAINING ? (textureDesc.mipNum - textureViewDescFixed.mipOffset) : textureViewDescFixed.mipNum;
    Dim_t layerNum = textureViewDescFixed.layerNum == REMAINING ? (textureDesc.layerNum - textureViewDescFixed.layerOffset) : textureViewDescFixed.layerNum;
    Dim_t sliceNum = textureViewDescFixed.sliceNum == REMAINING ? (depth - textureViewDescFixed.sliceOffset) : textureViewDescFixed.sliceNum;

    NRI_RETURN_ON_FAILURE(this, textureVal.IsBoundToMemory(), Result::INVALID_ARGUMENT, "'textureViewDesc.texture' is not bound to memory");
    NRI_RETURN_ON_FAILURE(this, IsViewTypeSupported(textureDesc, textureViewDescFixed.type), Result::INVALID_ARGUMENT, "'viewType' is not supported by the texture (type or usage)");
    NRI_RETURN_ON_FAILURE(this, textureViewDescFixed.mipOffset + mipNum <= textureDesc.mipNum, Result::INVALID_ARGUMENT, "'mipOffset=%u' + 'mipNum=%u' must be <= texture 'mipNum=%u'", textureViewDescFixed.mipOffset, mipNum, textureDesc.mipNum);
    NRI_RETURN_ON_FAILURE(this, textureViewDescFixed.layerOffset + layerNum <= textureDesc.layerNum, Result::INVALID_ARGUMENT, "'layerOffset=%u' + 'layerNum=%u' must be <= texture 'layerNum=%u'", textureViewDescFixed.layerOffset, layerNum, textureDesc.layerNum);
    NRI_RETURN_ON_FAILURE(this, textureDesc.type != TextureType::TEXTURE_3D || textureViewDescFixed.layerOffset == 0, Result::INVALID_ARGUMENT, "'layerOffset=%u' must be 0 for 'TEXTURE_3D'", textureViewDescFixed.layerOffset);
    NRI_RETURN_ON_FAILURE(this, GetDesc().graphicsAPI != GraphicsAPI::D3D11 || textureViewDescFixed.type != TextureView::STORAGE_TEXTURE || textureViewDescFixed.layerOffset == 0, Result::INVALID_ARGUMENT, "'layerOffset=%u' must be 0 for 'STORAGE_TEXTURE' on D3D11", textureViewDescFixed.layerOffset);
    NRI_RETURN_ON_FAILURE(this, textureViewDescFixed.sliceOffset < depth && (textureViewDescFixed.sliceOffset + sliceNum) <= depth, Result::INVALID_ARGUMENT, "'sliceOffset=%u' + 'sliceNum=%u' must be <= mip 'depth=%u'", textureViewDescFixed.sliceOffset, sliceNum, depth);

    bool isAttachment = textureViewDescFixed.type == TextureView::COLOR_ATTACHMENT || textureViewDescFixed.type == TextureView::DEPTH_STENCIL_ATTACHMENT;
    if (GetDesc().graphicsAPI == GraphicsAPI::WGPU && isAttachment) {
        Dim_t attachmentLayerNum = textureDesc.type == TextureType::TEXTURE_3D ? sliceNum : layerNum;
        NRI_RETURN_ON_FAILURE(this, attachmentLayerNum == 1, Result::UNSUPPORTED, "WGPU attachment views must expose one layer or depth slice");
    }

    auto textureViewDescImpl = textureViewDescFixed;
    textureViewDescImpl.texture = NRI_GET_IMPL(Texture, textureViewDescFixed.texture);

    Descriptor* descriptorImpl = nullptr;
    Result result = m_iCoreImpl.CreateTextureView(textureViewDescImpl, descriptorImpl);

    textureView = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<DescriptorVal>(textureView, descriptorImpl, m_iCoreImpl.DestroyDescriptor, textureViewDescFixed);

    return result;
}

#if NRI_ENABLE_VK_SUPPORT
NRI_INLINE Result DeviceVal::CreateCommandBuffer(const CommandBufferVKDesc& commandBufferVKDesc, CommandBuffer*& commandBuffer) {
    NRI_RETURN_ON_FAILURE(this, commandBufferVKDesc.vkCommandBuffer != 0, Result::INVALID_ARGUMENT, "'vkCommandBuffer' is NULL");
    NRI_RETURN_ON_FAILURE(this, commandBufferVKDesc.queueType < QueueType::MAX_NUM, Result::INVALID_ARGUMENT, "'queueType' is invalid");

    CommandBuffer* commandBufferImpl = nullptr;
    Result result = m_iWrapperVKImpl.CreateCommandBufferVK(m_Impl, commandBufferVKDesc, commandBufferImpl);

    commandBuffer = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<CommandBufferVal>(commandBuffer, commandBufferImpl, m_iCoreImpl.DestroyCommandBuffer, commandBufferVKDesc.queueType, true);

    return result;
}
#endif

#if NRI_ENABLE_D3D11_SUPPORT
NRI_INLINE Result DeviceVal::CreateCommandBuffer(const CommandBufferD3D11Desc& commandBufferD3D11Desc, CommandBuffer*& commandBuffer) {
    NRI_RETURN_ON_FAILURE(this, commandBufferD3D11Desc.d3d11DeviceContext != nullptr, Result::INVALID_ARGUMENT, "'d3d11DeviceContext' is NULL");

    CommandBuffer* commandBufferImpl = nullptr;
    Result result = m_iWrapperD3D11Impl.CreateCommandBufferD3D11(m_Impl, commandBufferD3D11Desc, commandBufferImpl);

    commandBuffer = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<CommandBufferVal>(commandBuffer, commandBufferImpl, m_iCoreImpl.DestroyCommandBuffer, QueueType::GRAPHICS, true);

    return result;
}
#endif

#if NRI_ENABLE_D3D12_SUPPORT
NRI_INLINE Result DeviceVal::CreateCommandBuffer(const CommandBufferD3D12Desc& commandBufferD3D12Desc, CommandBuffer*& commandBuffer) {
    NRI_RETURN_ON_FAILURE(this, commandBufferD3D12Desc.d3d12CommandList != nullptr, Result::INVALID_ARGUMENT, "'d3d12CommandList' is NULL");

    QueueType queueType = GetQueueTypeD3D12(commandBufferD3D12Desc.d3d12CommandList->GetType());
    NRI_RETURN_ON_FAILURE(this, queueType != QueueType::MAX_NUM, Result::INVALID_ARGUMENT, "'d3d12CommandList' has an unsupported command list type");

    CommandBuffer* commandBufferImpl = nullptr;
    Result result = m_iWrapperD3D12Impl.CreateCommandBufferD3D12(m_Impl, commandBufferD3D12Desc, commandBufferImpl);

    commandBuffer = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<CommandBufferVal>(commandBuffer, commandBufferImpl, m_iCoreImpl.DestroyCommandBuffer, queueType, true);

    return result;
}
#endif

NRI_INLINE Result DeviceVal::CreatePipelineLayout(const PipelineLayoutDesc& pipelineLayoutDescInput, PipelineLayout*& pipelineLayout) {
    PipelineLayoutDesc pipelineLayoutDesc = pipelineLayoutDescInput;
    pipelineLayoutDesc.shaderStages = GetEffectiveShaderStages(pipelineLayoutDesc.shaderStages);

    NRI_RETURN_ON_FAILURE(this, IsShaderStageMaskValid(pipelineLayoutDesc.shaderStages), Result::INVALID_ARGUMENT, "'shaderStages' must be 'ALL' or a shader stage mask");

    const DeviceDesc& deviceDesc = GetDesc();
    if (pipelineLayoutDesc.flags & PipelineLayoutBits::ENABLE_DRAW_PARAMETERS_EMULATION)
        NRI_RETURN_ON_FAILURE(this, deviceDesc.shaderFeatures.drawParameters, Result::INVALID_ARGUMENT, "'ENABLE_DRAW_PARAMETERS_EMULATION' requires 'shaderFeatures.drawParameters'");
    if (pipelineLayoutDesc.flags & PipelineLayoutBits::ENABLE_DRAW_INDEX_EMULATION)
        NRI_RETURN_ON_FAILURE(this, deviceDesc.shaderFeatures.drawIndex, Result::INVALID_ARGUMENT, "'ENABLE_DRAW_INDEX_EMULATION' requires 'shaderFeatures.drawIndex'");

    NRI_RETURN_ON_FAILURE(this, pipelineLayoutDesc.descriptorSetNum == 0 || pipelineLayoutDesc.descriptorSets != nullptr, Result::INVALID_ARGUMENT, "'descriptorSets' is NULL");
    Scratch<uint32_t> spaces = NRI_ALLOCATE_SCRATCH(*this, uint32_t, pipelineLayoutDesc.descriptorSetNum);
    uint32_t rangeNum = 0;
    for (uint32_t i = 0; i < pipelineLayoutDesc.descriptorSetNum; i++) {
        const DescriptorSetDesc& descriptorSetDesc = pipelineLayoutDesc.descriptorSets[i];
        NRI_RETURN_ON_FAILURE(this, descriptorSetDesc.rangeNum == 0 || descriptorSetDesc.ranges != nullptr, Result::INVALID_ARGUMENT, "'descriptorSets[%u].ranges' is NULL", i);
        uint32_t variableSizedArrayNum = 0;

        for (uint32_t j = 0; j < descriptorSetDesc.rangeNum; j++) {
            const DescriptorRangeDesc& range = descriptorSetDesc.ranges[j];

            if (range.flags & DescriptorRangeBits::VARIABLE_SIZED_ARRAY)
                variableSizedArrayNum++;

            NRI_RETURN_ON_FAILURE(this, range.descriptorNum > 0, Result::INVALID_ARGUMENT, "'descriptorSets[%u].ranges[%u].descriptorNum' is 0", i, j);
            NRI_RETURN_ON_FAILURE(this, range.descriptorType < DescriptorType::MAX_NUM, Result::INVALID_ARGUMENT, "'descriptorSets[%u].ranges[%u].descriptorType' is invalid", i, j);
            NRI_RETURN_ON_FAILURE(this, range.descriptorType != DescriptorType::MUTABLE || deviceDesc.features.mutableDescriptorType, Result::INVALID_ARGUMENT, "'descriptorSets[%u].ranges[%u].descriptorType' is 'MUTABLE', but 'features.mutableDescriptorType' is false", i, j);
            NRI_RETURN_ON_FAILURE(this, !(range.flags & DescriptorRangeBits::PARTIALLY_BOUND) || deviceDesc.tiers.resourceBinding != 0, Result::INVALID_ARGUMENT, "'descriptorSets[%u].ranges[%u].flags' has 'PARTIALLY_BOUND', but 'tiers.resourceBinding' is 0", i, j);
            NRI_RETURN_ON_FAILURE(this, !(range.flags & DescriptorRangeBits::VARIABLE_SIZED_ARRAY) || deviceDesc.tiers.bindless != 0, Result::INVALID_ARGUMENT, "'descriptorSets[%u].ranges[%u].flags' has 'VARIABLE_SIZED_ARRAY', but 'tiers.bindless' is 0", i, j);
            NRI_RETURN_ON_FAILURE(this, !(range.flags & DescriptorRangeBits::VARIABLE_SIZED_ARRAY) || deviceDesc.tiers.resourceBinding >= 2, Result::INVALID_ARGUMENT, "'descriptorSets[%u].ranges[%u].flags' has 'VARIABLE_SIZED_ARRAY', but 'tiers.resourceBinding' is less than 2", i, j);
            NRI_RETURN_ON_FAILURE(this, IsShaderStageMaskValid(range.shaderStages), Result::INVALID_ARGUMENT, "'descriptorSets[%u].ranges[%u].shaderStages' must be 'ALL' or a shader stage mask", i, j);
            StageBits shaderStages = GetEffectiveShaderStages(range.shaderStages, pipelineLayoutDesc.shaderStages);
            NRI_RETURN_ON_FAILURE(this, (shaderStages & pipelineLayoutDesc.shaderStages) == (uint32_t)shaderStages, Result::INVALID_ARGUMENT, "'descriptorSets[%u].ranges[%u].shaderStages' is not compatible with 'shaderStages'", i, j);
        }

        NRI_RETURN_ON_FAILURE(this, variableSizedArrayNum <= 1, Result::INVALID_ARGUMENT, "'descriptorSets[%u]' has more than one 'VARIABLE_SIZED_ARRAY' range", i);

        uint32_t n = 0;
        for (; n < i && spaces[n] != descriptorSetDesc.registerSpace; n++)
            ;

        NRI_RETURN_ON_FAILURE(this, n == i, Result::INVALID_ARGUMENT, "'descriptorSets[%u].registerSpace=%u' is already in use", i, descriptorSetDesc.registerSpace);
        spaces[i] = descriptorSetDesc.registerSpace;

        rangeNum += descriptorSetDesc.rangeNum;
    }

    if (pipelineLayoutDesc.rootDescriptorNum || pipelineLayoutDesc.rootSamplerNum) {
        uint32_t n = 0;
        for (; n < pipelineLayoutDesc.descriptorSetNum && spaces[n] != pipelineLayoutDesc.rootRegisterSpace; n++)
            ;

        NRI_RETURN_ON_FAILURE(this, n == pipelineLayoutDesc.descriptorSetNum, Result::INVALID_ARGUMENT, "'registerSpace=%u' is already in use", pipelineLayoutDesc.rootRegisterSpace);
    }

    NRI_RETURN_ON_FAILURE(this, pipelineLayoutDesc.rootDescriptorNum == 0 || pipelineLayoutDesc.rootDescriptors != nullptr, Result::INVALID_ARGUMENT, "'rootDescriptors' is NULL");
    for (uint32_t i = 0; i < pipelineLayoutDesc.rootDescriptorNum; i++) {
        const RootDescriptorDesc& rootDescriptorDesc = pipelineLayoutDesc.rootDescriptors[i];
        NRI_RETURN_ON_FAILURE(this, IsShaderStageMaskValid(rootDescriptorDesc.shaderStages), Result::INVALID_ARGUMENT, "'rootDescriptors[%u].shaderStages' must be 'ALL' or a shader stage mask", i);

        bool isDescriptorTypeValid = rootDescriptorDesc.descriptorType == DescriptorType::CONSTANT_BUFFER
            || rootDescriptorDesc.descriptorType == DescriptorType::STRUCTURED_BUFFER
            || rootDescriptorDesc.descriptorType == DescriptorType::STORAGE_STRUCTURED_BUFFER
            || rootDescriptorDesc.descriptorType == DescriptorType::ACCELERATION_STRUCTURE;

        NRI_RETURN_ON_FAILURE(this, isDescriptorTypeValid, Result::INVALID_ARGUMENT, "'rootDescriptors[%u].descriptorType' must be one of 'CONSTANT_BUFFER', 'STRUCTURED_BUFFER', 'STORAGE_STRUCTURED_BUFFER' or 'ACCELERATION_STRUCTURE'", i);
    }

    NRI_RETURN_ON_FAILURE(this, pipelineLayoutDesc.rootSamplerNum == 0 || pipelineLayoutDesc.rootSamplers != nullptr, Result::INVALID_ARGUMENT, "'rootSamplers' is NULL");
    for (uint32_t i = 0; i < pipelineLayoutDesc.rootSamplerNum; i++) {
        NRI_RETURN_ON_FAILURE(this, IsShaderStageMaskValid(pipelineLayoutDesc.rootSamplers[i].shaderStages), Result::INVALID_ARGUMENT, "'rootSamplers[%u].shaderStages' must be 'ALL' or a shader stage mask", i);
        const SamplerDesc& samplerDesc = pipelineLayoutDesc.rootSamplers[i].desc;
        NRI_RETURN_ON_FAILURE(this, samplerDesc.filters.mag < Filter::MAX_NUM, Result::INVALID_ARGUMENT, "'rootSamplers[%u].desc.filters.mag' is invalid", i);
        NRI_RETURN_ON_FAILURE(this, samplerDesc.filters.min < Filter::MAX_NUM, Result::INVALID_ARGUMENT, "'rootSamplers[%u].desc.filters.min' is invalid", i);
        NRI_RETURN_ON_FAILURE(this, samplerDesc.filters.mip < Filter::MAX_NUM, Result::INVALID_ARGUMENT, "'rootSamplers[%u].desc.filters.mip' is invalid", i);
        NRI_RETURN_ON_FAILURE(this, samplerDesc.filters.op < FilterOp::MAX_NUM, Result::INVALID_ARGUMENT, "'rootSamplers[%u].desc.filters.op' is invalid", i);
        NRI_RETURN_ON_FAILURE(this, samplerDesc.addressModes.u < AddressMode::MAX_NUM, Result::INVALID_ARGUMENT, "'rootSamplers[%u].desc.addressModes.u' is invalid", i);
        NRI_RETURN_ON_FAILURE(this, samplerDesc.addressModes.v < AddressMode::MAX_NUM, Result::INVALID_ARGUMENT, "'rootSamplers[%u].desc.addressModes.v' is invalid", i);
        NRI_RETURN_ON_FAILURE(this, samplerDesc.addressModes.w < AddressMode::MAX_NUM, Result::INVALID_ARGUMENT, "'rootSamplers[%u].desc.addressModes.w' is invalid", i);
        NRI_RETURN_ON_FAILURE(this, samplerDesc.compareOp < CompareOp::MAX_NUM, Result::INVALID_ARGUMENT, "'rootSamplers[%u].desc.compareOp' is invalid", i);
    }

    NRI_RETURN_ON_FAILURE(this, pipelineLayoutDesc.rootConstantNum == 0 || pipelineLayoutDesc.rootConstants != nullptr, Result::INVALID_ARGUMENT, "'rootConstants' is NULL");
    uint64_t rootConstantSize = 0;
    for (uint32_t i = 0; i < pipelineLayoutDesc.rootConstantNum; i++) {
        NRI_RETURN_ON_FAILURE(this, IsShaderStageMaskValid(pipelineLayoutDesc.rootConstants[i].shaderStages), Result::INVALID_ARGUMENT, "'rootConstants[%u].shaderStages' must be 'ALL' or a shader stage mask", i);
        NRI_RETURN_ON_FAILURE(this, pipelineLayoutDesc.rootConstants[i].size != 0 && IsAligned(pipelineLayoutDesc.rootConstants[i].size, 4), Result::INVALID_ARGUMENT, "'rootConstants[%u].size' must be non-zero and 4-byte aligned", i);
        rootConstantSize += pipelineLayoutDesc.rootConstants[i].size;
    }

    NRI_RETURN_ON_FAILURE(this, rootConstantSize <= UINT32_MAX, Result::INVALID_ARGUMENT, "total size of root constants exceeds UINT32_MAX");

    PipelineLayoutSettingsDesc origSettings = {};
    origSettings.useDescriptorHeap = pipelineLayoutDesc.descriptorSetNum == 0
        && ((pipelineLayoutDesc.flags & PipelineLayoutBits::RESOURCE_HEAP_DIRECTLY_INDEXED) != 0 || (pipelineLayoutDesc.flags & PipelineLayoutBits::SAMPLER_HEAP_DIRECTLY_INDEXED) != 0);
    NRI_RETURN_ON_FAILURE(this, !origSettings.useDescriptorHeap || deviceDesc.features.descriptorHeap, Result::INVALID_ARGUMENT, "'features.descriptorHeap' is false");

    origSettings.descriptorSetNum = pipelineLayoutDesc.descriptorSetNum;
    origSettings.descriptorRangeNum = rangeNum;
    origSettings.rootConstantSize = (uint32_t)rootConstantSize;
    origSettings.rootDescriptorNum = pipelineLayoutDesc.rootDescriptorNum;
    origSettings.rootSamplerNum = pipelineLayoutDesc.rootSamplerNum;
    origSettings.enableD3D12DrawParametersEmulation = (pipelineLayoutDesc.flags & PipelineLayoutBits::ENABLE_DRAW_PARAMETERS_EMULATION) != 0 && (pipelineLayoutDesc.shaderStages & StageBits::VERTEX_SHADER) != 0;
    origSettings.enableD3D12DrawIndexEmulation = (pipelineLayoutDesc.flags & PipelineLayoutBits::ENABLE_DRAW_INDEX_EMULATION) != 0 && (pipelineLayoutDesc.shaderStages & StageBits::VERTEX_SHADER) != 0;

    PipelineLayoutSettingsDesc fittedSettings = nriFitPipelineLayoutSettingsIntoDeviceLimits(deviceDesc, origSettings);
    NRI_RETURN_ON_FAILURE(this, origSettings.descriptorSetNum == fittedSettings.descriptorSetNum, Result::INVALID_ARGUMENT, "total number of descriptor sets (=%u) exceeds device limits", origSettings.descriptorSetNum);
    NRI_RETURN_ON_FAILURE(this, origSettings.descriptorRangeNum == fittedSettings.descriptorRangeNum, Result::INVALID_ARGUMENT, "total number of descriptor ranges (=%u) exceeds device limits", origSettings.descriptorRangeNum);
    NRI_RETURN_ON_FAILURE(this, origSettings.rootConstantSize == fittedSettings.rootConstantSize, Result::INVALID_ARGUMENT, "total size of root constants (=%u) exceeds device limits", origSettings.rootConstantSize);
    NRI_RETURN_ON_FAILURE(this, origSettings.rootDescriptorNum == fittedSettings.rootDescriptorNum, Result::INVALID_ARGUMENT, "total number of root descriptors (=%u) exceeds device limits", origSettings.rootDescriptorNum);
    NRI_RETURN_ON_FAILURE(this, origSettings.rootSamplerNum == fittedSettings.rootSamplerNum, Result::INVALID_ARGUMENT, "total number of root samplers (=%u) exceeds device limits", origSettings.rootSamplerNum);

    PipelineLayout* pipelineLayoutImpl = nullptr;
    Result result = m_iCoreImpl.CreatePipelineLayout(m_Impl, pipelineLayoutDesc, pipelineLayoutImpl);

    pipelineLayout = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<PipelineLayoutVal>(pipelineLayout, pipelineLayoutImpl, m_iCoreImpl.DestroyPipelineLayout, pipelineLayoutDesc);

    return result;
}

NRI_INLINE Result DeviceVal::CreateDescriptorPool(const DescriptorPoolDesc& descriptorPoolDesc, DescriptorPool*& descriptorPool) {
    NRI_RETURN_ON_FAILURE(this, descriptorPoolDesc.mutableMaxNum == 0 || GetDesc().features.mutableDescriptorType, Result::INVALID_ARGUMENT, "'features.mutableDescriptorType' is false");

    DescriptorPool* descriptorPoolImpl = nullptr;
    Result result = m_iCoreImpl.CreateDescriptorPool(m_Impl, descriptorPoolDesc, descriptorPoolImpl);

    descriptorPool = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<DescriptorPoolVal>(descriptorPool, descriptorPoolImpl, m_iCoreImpl.DestroyDescriptorPool, descriptorPoolDesc);

    return result;
}

#if NRI_ENABLE_VK_SUPPORT
NRI_INLINE Result DeviceVal::CreateDescriptorPool(const DescriptorPoolVKDesc& descriptorPoolVKDesc, DescriptorPool*& descriptorPool) {
    NRI_RETURN_ON_FAILURE(this, descriptorPoolVKDesc.vkDescriptorPool != 0, Result::INVALID_ARGUMENT, "'vkDescriptorPool' is NULL");
    NRI_RETURN_ON_FAILURE(this, descriptorPoolVKDesc.descriptorSetMaxNum != 0, Result::INVALID_ARGUMENT, "'descriptorSetMaxNum' is 0");

    DescriptorPool* descriptorPoolImpl = nullptr;
    Result result = m_iWrapperVKImpl.CreateDescriptorPoolVK(m_Impl, descriptorPoolVKDesc, descriptorPoolImpl);

    descriptorPool = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<DescriptorPoolVal>(descriptorPool, descriptorPoolImpl, m_iCoreImpl.DestroyDescriptorPool, descriptorPoolVKDesc.descriptorSetMaxNum);

    return result;
}
#endif

#if NRI_ENABLE_D3D12_SUPPORT
NRI_INLINE Result DeviceVal::CreateDescriptorPool(const DescriptorPoolD3D12Desc& descriptorPoolD3D12Desc, DescriptorPool*& descriptorPool) {
    NRI_RETURN_ON_FAILURE(this, descriptorPoolD3D12Desc.d3d12ResourceDescriptorHeap || descriptorPoolD3D12Desc.d3d12SamplerDescriptorHeap, Result::INVALID_ARGUMENT, "'d3d12ResourceDescriptorHeap' and 'd3d12SamplerDescriptorHeap' are both NULL");

    DescriptorPool* descriptorPoolImpl = nullptr;
    Result result = m_iWrapperD3D12Impl.CreateDescriptorPoolD3D12(m_Impl, descriptorPoolD3D12Desc, descriptorPoolImpl);

    descriptorPool = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<DescriptorPoolVal>(descriptorPool, descriptorPoolImpl, m_iCoreImpl.DestroyDescriptorPool, descriptorPoolD3D12Desc.descriptorSetMaxNum);

    return result;
}
#endif

NRI_INLINE Result DeviceVal::CreateCommandAllocator(const Queue& queue, CommandAllocator*& commandAllocator) {
    const QueueVal& queueVal = (const QueueVal&)queue;
    CommandAllocator* commandAllocatorImpl = nullptr;
    Result result = m_iCoreImpl.CreateCommandAllocator(*queueVal.GetImpl(), commandAllocatorImpl);

    commandAllocator = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<CommandAllocatorVal>(commandAllocator, commandAllocatorImpl, m_iCoreImpl.DestroyCommandAllocator, queueVal.GetType());

    return result;
}

#if NRI_ENABLE_VK_SUPPORT
NRI_INLINE Result DeviceVal::CreateCommandAllocator(const CommandAllocatorVKDesc& commandAllocatorVKDesc, CommandAllocator*& commandAllocator) {
    NRI_RETURN_ON_FAILURE(this, commandAllocatorVKDesc.vkCommandPool != 0, Result::INVALID_ARGUMENT, "'vkCommandPool' is NULL");
    NRI_RETURN_ON_FAILURE(this, commandAllocatorVKDesc.queueType < QueueType::MAX_NUM, Result::INVALID_ARGUMENT, "'queueType' is invalid");

    CommandAllocator* commandAllocatorImpl = nullptr;
    Result result = m_iWrapperVKImpl.CreateCommandAllocatorVK(m_Impl, commandAllocatorVKDesc, commandAllocatorImpl);

    commandAllocator = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<CommandAllocatorVal>(commandAllocator, commandAllocatorImpl, m_iCoreImpl.DestroyCommandAllocator, commandAllocatorVKDesc.queueType);

    return result;
}
#endif

NRI_INLINE Result DeviceVal::CreateAccelerationStructure(const AccelerationStructureDesc& accelerationStructureDesc, AccelerationStructure*& accelerationStructure) {
    NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.rayTracing >= 1, Result::INVALID_ARGUMENT, "'tiers.rayTracing < 1'");
    NRI_RETURN_ON_FAILURE(this, accelerationStructureDesc.geometryOrInstanceNum != 0, Result::INVALID_ARGUMENT, "'geometryOrInstanceNum' is 0");
    NRI_RETURN_ON_FAILURE(this, accelerationStructureDesc.type < AccelerationStructureType::MAX_NUM, Result::INVALID_ARGUMENT, "'type' is invalid");
    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL && accelerationStructureDesc.geometryOrInstanceNum != 0)
        NRI_RETURN_ON_FAILURE(this, accelerationStructureDesc.geometries != nullptr, Result::INVALID_ARGUMENT, "'geometries' is NULL");

    if (accelerationStructureDesc.flags & (AccelerationStructureBits::ALLOW_MICROMAP_UPDATE | AccelerationStructureBits::ALLOW_DISABLE_MICROMAPS))
        NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.rayTracing >= 3, Result::INVALID_ARGUMENT, "'ALLOW_MICROMAP_UPDATE' and 'ALLOW_DISABLE_MICROMAPS' require 'tiers.rayTracing >= 3'");

    // Convert desc
    uint32_t geometryNum = 0;
    uint32_t micromapNum = 0;

    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL) {
        geometryNum = accelerationStructureDesc.geometryOrInstanceNum;

        for (uint32_t i = 0; i < geometryNum; i++) {
            const BottomLevelGeometryDesc& geometryDesc = accelerationStructureDesc.geometries[i];
            NRI_RETURN_ON_FAILURE(this, geometryDesc.type < BottomLevelGeometryType::MAX_NUM, Result::INVALID_ARGUMENT, "'geometries[%u].type' is invalid", i);
            if (geometryDesc.type == BottomLevelGeometryType::TRIANGLES) {
                NRI_RETURN_ON_FAILURE(this, geometryDesc.triangles.vertexFormat < Format::MAX_NUM, Result::INVALID_ARGUMENT, "'geometries[%u].triangles.vertexFormat' is invalid", i);
                NRI_RETURN_ON_FAILURE(this, geometryDesc.triangles.indexType < IndexType::MAX_NUM, Result::INVALID_ARGUMENT, "'geometries[%u].triangles.indexType' is invalid", i);

                if (geometryDesc.triangles.micromap) {
                    NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.rayTracing >= 3, Result::INVALID_ARGUMENT, "'geometries[%u].triangles.micromap' requires 'tiers.rayTracing >= 3'", i);
                    NRI_RETURN_ON_FAILURE(this, geometryDesc.triangles.micromap->indexType < IndexType::MAX_NUM, Result::INVALID_ARGUMENT, "'geometries[%u].triangles.micromap->indexType' is invalid", i);
                }
            }

            if (geometryDesc.type == BottomLevelGeometryType::TRIANGLES && geometryDesc.triangles.micromap)
                micromapNum++;
        }
    }

    Scratch<BottomLevelGeometryDesc> geometriesImplScratch = NRI_ALLOCATE_SCRATCH(*this, BottomLevelGeometryDesc, geometryNum);
    Scratch<BottomLevelTrianglesMicromapDesc> micromapsImplScratch = NRI_ALLOCATE_SCRATCH(*this, BottomLevelTrianglesMicromapDesc, micromapNum);
    BottomLevelGeometryDesc* geometriesImpl = geometriesImplScratch;
    BottomLevelTrianglesMicromapDesc* micromapsImpl = micromapsImplScratch;
    auto accelerationStructureDescImpl = accelerationStructureDesc;
    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL) {
        accelerationStructureDescImpl.geometries = geometriesImplScratch;
        ConvertBottomLevelGeometries(accelerationStructureDesc.geometries, geometryNum, geometriesImpl, micromapsImpl);
    }

    // Create
    AccelerationStructure* accelerationStructureImpl = nullptr;
    Result result = m_iLegacyImpl.CreateAccelerationStructure(m_Impl, accelerationStructureDescImpl, accelerationStructureImpl);

    accelerationStructure = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<AccelerationStructureVal>(accelerationStructure, accelerationStructureImpl, m_iRayTracingImpl.DestroyAccelerationStructure, false, &accelerationStructureDesc);

    return result;
}

#if NRI_ENABLE_VK_SUPPORT
NRI_INLINE Result DeviceVal::CreateAccelerationStructure(const AccelerationStructureVKDesc& accelerationStructureVKDesc, AccelerationStructure*& accelerationStructure) {
    NRI_RETURN_ON_FAILURE(this, accelerationStructureVKDesc.vkAccelerationStructure != 0, Result::INVALID_ARGUMENT, "'vkAccelerationStructure' is NULL");

    AccelerationStructure* accelerationStructureImpl = nullptr;
    Result result = m_iWrapperVKImpl.CreateAccelerationStructureVK(m_Impl, accelerationStructureVKDesc, accelerationStructureImpl);

    accelerationStructure = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<AccelerationStructureVal>(accelerationStructure, accelerationStructureImpl, m_iRayTracingImpl.DestroyAccelerationStructure, true);

    return result;
}
#endif

#if NRI_ENABLE_D3D12_SUPPORT
NRI_INLINE Result DeviceVal::CreateAccelerationStructure(const AccelerationStructureD3D12Desc& accelerationStructureD3D12Desc, AccelerationStructure*& accelerationStructure) {
    NRI_RETURN_ON_FAILURE(this, accelerationStructureD3D12Desc.d3d12Resource != nullptr, Result::INVALID_ARGUMENT, "'d3d12Resource' is NULL");

    AccelerationStructure* accelerationStructureImpl = nullptr;
    Result result = m_iWrapperD3D12Impl.CreateAccelerationStructureD3D12(m_Impl, accelerationStructureD3D12Desc, accelerationStructureImpl);

    accelerationStructure = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<AccelerationStructureVal>(accelerationStructure, accelerationStructureImpl, m_iRayTracingImpl.DestroyAccelerationStructure, true);

    return result;
}
#endif

NRI_INLINE Result DeviceVal::CreateCommittedBuffer(MemoryLocation memoryLocation, float priority, const BufferDesc& bufferDesc, Buffer*& buffer) {
    NRI_RETURN_ON_FAILURE(this, !bufferDesc.shared || GetDesc().features.sharedResources, Result::UNSUPPORTED, "'shared' resources are not supported by the device");
    NRI_RETURN_ON_FAILURE(this, !bufferDesc.shared || memoryLocation == MemoryLocation::DEVICE, Result::INVALID_ARGUMENT, "'shared' resources must be in 'DEVICE' memory");
    NRI_RETURN_ON_FAILURE(this, priority >= -1.0f && priority <= 1.0f, Result::INVALID_ARGUMENT, "'priority' outside of [-1; 1] range");
    NRI_RETURN_ON_FAILURE(this, bufferDesc.size != 0, Result::INVALID_ARGUMENT, "'size' is 0");
    NRI_RETURN_ON_FAILURE(this, !(bufferDesc.usage & BufferUsageBits::SPARSE), Result::INVALID_ARGUMENT, "'SPARSE' buffers must be created with 'CreateSparseBuffer'");

    Buffer* bufferImpl = nullptr;
    Result result = m_iCoreImpl.CreateCommittedBuffer(m_Impl, memoryLocation, priority, bufferDesc, bufferImpl);

    buffer = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<BufferVal>(buffer, bufferImpl, m_iCoreImpl.DestroyBuffer, true);
    if (buffer)
        ((BufferVal*)buffer)->SetMemoryLocation(memoryLocation);

    return result;
}

NRI_INLINE Result DeviceVal::CreateCommittedTexture(MemoryLocation memoryLocation, float priority, const TextureDesc& textureDesc, Texture*& texture) {
    NRI_RETURN_ON_FAILURE(this, !textureDesc.shared || GetDesc().features.sharedResources, Result::UNSUPPORTED, "'shared' resources are not supported by the device");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & TextureUsageBits::SPARSE), Result::INVALID_ARGUMENT, "'SPARSE' textures must be created with 'CreateSparseTexture'");
    NRI_RETURN_ON_FAILURE(this, !textureDesc.shared || memoryLocation == MemoryLocation::DEVICE, Result::INVALID_ARGUMENT, "'shared' resources must be in 'DEVICE' memory");
    NRI_RETURN_ON_FAILURE(this, priority >= -1.0f && priority <= 1.0f, Result::INVALID_ARGUMENT, "'priority' outside of [-1; 1] range");
    NRI_RETURN_ON_FAILURE(this, textureDesc.type < TextureType::MAX_NUM, Result::INVALID_ARGUMENT, "'type' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureDesc.format > Format::UNKNOWN && textureDesc.format < Format::MAX_NUM, Result::INVALID_ARGUMENT, "'format' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureDesc.sharingMode < SharingMode::MAX_NUM, Result::INVALID_ARGUMENT, "'sharingMode' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureDesc.width != 0, Result::INVALID_ARGUMENT, "'width' is 0");
    NRI_RETURN_ON_FAILURE(this, textureDesc.videoCodec < VideoCodec::MAX_NUM, Result::INVALID_ARGUMENT, "'videoCodec' is invalid");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & (TextureUsageBits::VIDEO_DECODE | TextureUsageBits::VIDEO_ENCODE)) || textureDesc.videoCodec != VideoCodec::NONE, Result::INVALID_ARGUMENT, "'videoCodec' must not be 'NONE' for video textures");
    NRI_RETURN_ON_FAILURE(this, !textureDesc.videoAV1FilmGrain || ((textureDesc.usage & TextureUsageBits::VIDEO_DECODE) && textureDesc.videoCodec == VideoCodec::AV1), Result::INVALID_ARGUMENT, "'videoAV1FilmGrain' requires 'VIDEO_DECODE' and 'videoCodec = AV1'");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & TextureUsageBits::VIDEO_OUTPUT_ONLY) || ((textureDesc.usage & (TextureUsageBits::VIDEO_DECODE | TextureUsageBits::VIDEO_ENCODE)) && !(textureDesc.usage & TextureUsageBits::VIDEO_REFERENCE_ONLY)), Result::INVALID_ARGUMENT, "'VIDEO_OUTPUT_ONLY' requires 'VIDEO_DECODE' or 'VIDEO_ENCODE' and is incompatible with 'VIDEO_REFERENCE_ONLY'");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & TextureUsageBits::HOST_TRANSFER) || (GetFormatSupport(textureDesc.format) & FormatSupportBits::HOST_COPY), Result::UNSUPPORTED, "'format' does not support 'FormatSupportBits::HOST_COPY'");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & TextureUsageBits::HOST_TRANSFER) || textureDesc.sampleNum == 1, Result::INVALID_ARGUMENT, "'TextureUsageBits::HOST_TRANSFER' is not supported for multisampled textures");

    Dim_t maxMipNum = GetMaxMipNum(textureDesc.width, textureDesc.height, textureDesc.depth);
    NRI_RETURN_ON_FAILURE(this, textureDesc.mipNum <= maxMipNum, Result::INVALID_ARGUMENT, "'mipNum=%u' can't be > %u", textureDesc.mipNum, maxMipNum);

    constexpr TextureUsageBits attachmentBits = TextureUsageBits::COLOR_ATTACHMENT | TextureUsageBits::DEPTH_STENCIL_ATTACHMENT | TextureUsageBits::SHADING_RATE_ATTACHMENT;
    NRI_RETURN_ON_FAILURE(this, textureDesc.sharingMode != SharingMode::EXCLUSIVE || (textureDesc.usage & attachmentBits), Result::INVALID_ARGUMENT, "'EXCLUSIVE' is needed only for attachments to enable DCC on some HW");

    Texture* textureImpl = nullptr;
    Result result = m_iCoreImpl.CreateCommittedTexture(m_Impl, memoryLocation, priority, textureDesc, textureImpl);

    texture = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<TextureVal>(texture, textureImpl, m_iCoreImpl.DestroyTexture, true);
    if (texture)
        ((TextureVal*)texture)->SetMemoryLocation(memoryLocation);

    return result;
}

NRI_INLINE Result DeviceVal::CreateCommittedMicromap(MemoryLocation memoryLocation, float priority, const MicromapDesc& micromapDesc, Micromap*& micromap) {
    NRI_RETURN_ON_FAILURE(this, priority >= -1.0f && priority <= 1.0f, Result::INVALID_ARGUMENT, "'priority' outside of [-1; 1] range");
    NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.rayTracing >= 3, Result::INVALID_ARGUMENT, "'tiers.rayTracing < 3'");
    NRI_RETURN_ON_FAILURE(this, micromapDesc.usageNum != 0, Result::INVALID_ARGUMENT, "'usageNum' is 0");
    NRI_RETURN_ON_FAILURE(this, micromapDesc.usages != nullptr, Result::INVALID_ARGUMENT, "'usages' is NULL");

    for (uint32_t i = 0; i < micromapDesc.usageNum; i++)
        NRI_RETURN_ON_FAILURE(this, micromapDesc.usages[i].format < MicromapFormat::MAX_NUM, Result::INVALID_ARGUMENT, "'usages[%u].format' is invalid", i);

    Micromap* micromapImpl = nullptr;
    Result result = m_iRayTracingImpl.CreateCommittedMicromap(m_Impl, memoryLocation, priority, micromapDesc, micromapImpl);

    micromap = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<MicromapVal>(micromap, micromapImpl, m_iRayTracingImpl.DestroyMicromap, true);

    return result;
}

NRI_INLINE Result DeviceVal::CreateCommittedAccelerationStructure(MemoryLocation memoryLocation, float priority, const AccelerationStructureDesc& accelerationStructureDesc, AccelerationStructure*& accelerationStructure) {
    NRI_RETURN_ON_FAILURE(this, priority >= -1.0f && priority <= 1.0f, Result::INVALID_ARGUMENT, "'priority' outside of [-1; 1] range");
    NRI_RETURN_ON_FAILURE(this, accelerationStructureDesc.geometryOrInstanceNum != 0, Result::INVALID_ARGUMENT, "'geometryOrInstanceNum' is 0");
    NRI_RETURN_ON_FAILURE(this, accelerationStructureDesc.type < AccelerationStructureType::MAX_NUM, Result::INVALID_ARGUMENT, "'type' is invalid");
    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL && accelerationStructureDesc.geometryOrInstanceNum != 0)
        NRI_RETURN_ON_FAILURE(this, accelerationStructureDesc.geometries != nullptr, Result::INVALID_ARGUMENT, "'geometries' is NULL");

    if (accelerationStructureDesc.flags & (AccelerationStructureBits::ALLOW_MICROMAP_UPDATE | AccelerationStructureBits::ALLOW_DISABLE_MICROMAPS))
        NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.rayTracing >= 3, Result::INVALID_ARGUMENT, "'ALLOW_MICROMAP_UPDATE' and 'ALLOW_DISABLE_MICROMAPS' require 'tiers.rayTracing >= 3'");

    // Convert desc
    uint32_t geometryNum = 0;
    uint32_t micromapNum = 0;

    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL) {
        geometryNum = accelerationStructureDesc.geometryOrInstanceNum;

        for (uint32_t i = 0; i < geometryNum; i++) {
            const BottomLevelGeometryDesc& geometryDesc = accelerationStructureDesc.geometries[i];
            NRI_RETURN_ON_FAILURE(this, geometryDesc.type < BottomLevelGeometryType::MAX_NUM, Result::INVALID_ARGUMENT, "'geometries[%u].type' is invalid", i);
            if (geometryDesc.type == BottomLevelGeometryType::TRIANGLES) {
                NRI_RETURN_ON_FAILURE(this, geometryDesc.triangles.vertexFormat < Format::MAX_NUM, Result::INVALID_ARGUMENT, "'geometries[%u].triangles.vertexFormat' is invalid", i);
                NRI_RETURN_ON_FAILURE(this, geometryDesc.triangles.indexType < IndexType::MAX_NUM, Result::INVALID_ARGUMENT, "'geometries[%u].triangles.indexType' is invalid", i);

                if (geometryDesc.triangles.micromap) {
                    NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.rayTracing >= 3, Result::INVALID_ARGUMENT, "'geometries[%u].triangles.micromap' requires 'tiers.rayTracing >= 3'", i);
                    NRI_RETURN_ON_FAILURE(this, geometryDesc.triangles.micromap->indexType < IndexType::MAX_NUM, Result::INVALID_ARGUMENT, "'geometries[%u].triangles.micromap->indexType' is invalid", i);
                }
            }

            if (geometryDesc.type == BottomLevelGeometryType::TRIANGLES && geometryDesc.triangles.micromap)
                micromapNum++;
        }
    }

    Scratch<BottomLevelGeometryDesc> geometriesImplScratch = NRI_ALLOCATE_SCRATCH(*this, BottomLevelGeometryDesc, geometryNum);
    Scratch<BottomLevelTrianglesMicromapDesc> micromapsImplScratch = NRI_ALLOCATE_SCRATCH(*this, BottomLevelTrianglesMicromapDesc, micromapNum);
    BottomLevelGeometryDesc* geometriesImpl = geometriesImplScratch;
    BottomLevelTrianglesMicromapDesc* micromapsImpl = micromapsImplScratch;
    auto accelerationStructureDescImpl = accelerationStructureDesc;
    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL) {
        accelerationStructureDescImpl.geometries = geometriesImplScratch;
        ConvertBottomLevelGeometries(accelerationStructureDesc.geometries, geometryNum, geometriesImpl, micromapsImpl);
    }

    // Create
    AccelerationStructure* accelerationStructureImpl = nullptr;
    Result result = m_iRayTracingImpl.CreateCommittedAccelerationStructure(m_Impl, memoryLocation, priority, accelerationStructureDescImpl, accelerationStructureImpl);

    accelerationStructure = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<AccelerationStructureVal>(accelerationStructure, accelerationStructureImpl, m_iRayTracingImpl.DestroyAccelerationStructure, true, &accelerationStructureDesc);

    return result;
}

NRI_INLINE Result DeviceVal::CreatePlacedBuffer(Memory* memory, uint64_t offset, const BufferDesc& bufferDesc, Buffer*& buffer) {
    NRI_RETURN_ON_FAILURE(this, !bufferDesc.shared, Result::INVALID_ARGUMENT, "'shared' buffers must be created with 'CreateCommittedBuffer'");
    NRI_RETURN_ON_FAILURE(this, bufferDesc.size != 0, Result::INVALID_ARGUMENT, "'size' is 0");
    NRI_RETURN_ON_FAILURE(this, !(bufferDesc.usage & BufferUsageBits::SPARSE), Result::INVALID_ARGUMENT, "'SPARSE' buffers must be created with 'CreateSparseBuffer'");

    if (memory) {
        MemoryVal& memoryVal = *(MemoryVal*)memory;
        if (!memoryVal.IsWrapped() && GetDesc().features.getMemoryDesc2) {
            MemoryDesc memoryDesc = {};
            m_iCoreImpl.GetBufferMemoryDesc2(m_Impl, bufferDesc, memoryVal.GetMemoryLocation(), memoryDesc);

            uint64_t rangeMax = offset + memoryDesc.size;
            bool memorySizeIsUnknown = memoryVal.GetSize() == 0;

            NRI_RETURN_ON_FAILURE(this, !memoryDesc.mustBeDedicated || offset == 0, Result::INVALID_ARGUMENT, "'offset' must be 0 for dedicated allocation");
            NRI_RETURN_ON_FAILURE(this, memoryDesc.alignment != 0, Result::INVALID_ARGUMENT, "'alignment' is 0");
            NRI_RETURN_ON_FAILURE(this, offset % memoryDesc.alignment == 0, Result::INVALID_ARGUMENT, "'offset' is misaligned");
            NRI_RETURN_ON_FAILURE(this, memorySizeIsUnknown || rangeMax <= memoryVal.GetSize(), Result::INVALID_ARGUMENT, "'offset' is invalid");
        }
    } else
        NRI_RETURN_ON_FAILURE(this, offset < (uint64_t)MemoryLocation::MAX_NUM, Result::INVALID_ARGUMENT, "'offset' is not a valid 'MemoryLocation'");

    // Create
    Memory* memoryImpl = NRI_GET_IMPL(Memory, memory);
    Buffer* bufferImpl = nullptr;
    Result result = m_iCoreImpl.CreatePlacedBuffer(m_Impl, memoryImpl, offset, bufferDesc, bufferImpl);

    buffer = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<BufferVal>(buffer, bufferImpl, m_iCoreImpl.DestroyBuffer, !memory);
    if (buffer && !memory)
        ((BufferVal*)buffer)->SetMemoryLocation((MemoryLocation)offset);

    // Update
    if (buffer && memory) {
        MemoryVal& memoryVal = *(MemoryVal*)memory;
        memoryVal.Bind(*(BufferVal*)buffer);
    }

    return result;
}

NRI_INLINE Result DeviceVal::CreatePlacedTexture(Memory* memory, uint64_t offset, const TextureDesc& textureDesc, Texture*& texture) {
    NRI_RETURN_ON_FAILURE(this, !textureDesc.shared, Result::INVALID_ARGUMENT, "'shared' textures must be created with 'CreateCommittedTexture'");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & TextureUsageBits::SPARSE), Result::INVALID_ARGUMENT, "'SPARSE' textures must be created with 'CreateSparseTexture'");
    NRI_RETURN_ON_FAILURE(this, textureDesc.type < TextureType::MAX_NUM, Result::INVALID_ARGUMENT, "'type' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureDesc.format > Format::UNKNOWN && textureDesc.format < Format::MAX_NUM, Result::INVALID_ARGUMENT, "'format' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureDesc.sharingMode < SharingMode::MAX_NUM, Result::INVALID_ARGUMENT, "'sharingMode' is invalid");
    NRI_RETURN_ON_FAILURE(this, textureDesc.width != 0, Result::INVALID_ARGUMENT, "'width' is 0");
    NRI_RETURN_ON_FAILURE(this, textureDesc.videoCodec < VideoCodec::MAX_NUM, Result::INVALID_ARGUMENT, "'videoCodec' is invalid");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & (TextureUsageBits::VIDEO_DECODE | TextureUsageBits::VIDEO_ENCODE)) || textureDesc.videoCodec != VideoCodec::NONE, Result::INVALID_ARGUMENT, "'videoCodec' must not be 'NONE' for video textures");
    NRI_RETURN_ON_FAILURE(this, !textureDesc.videoAV1FilmGrain || ((textureDesc.usage & TextureUsageBits::VIDEO_DECODE) && textureDesc.videoCodec == VideoCodec::AV1), Result::INVALID_ARGUMENT, "'videoAV1FilmGrain' requires 'VIDEO_DECODE' and 'videoCodec = AV1'");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & TextureUsageBits::VIDEO_OUTPUT_ONLY) || ((textureDesc.usage & (TextureUsageBits::VIDEO_DECODE | TextureUsageBits::VIDEO_ENCODE)) && !(textureDesc.usage & TextureUsageBits::VIDEO_REFERENCE_ONLY)), Result::INVALID_ARGUMENT, "'VIDEO_OUTPUT_ONLY' requires 'VIDEO_DECODE' or 'VIDEO_ENCODE' and is incompatible with 'VIDEO_REFERENCE_ONLY'");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & TextureUsageBits::HOST_TRANSFER) || (GetFormatSupport(textureDesc.format) & FormatSupportBits::HOST_COPY), Result::UNSUPPORTED, "'format' does not support 'FormatSupportBits::HOST_COPY'");
    NRI_RETURN_ON_FAILURE(this, !(textureDesc.usage & TextureUsageBits::HOST_TRANSFER) || textureDesc.sampleNum == 1, Result::INVALID_ARGUMENT, "'TextureUsageBits::HOST_TRANSFER' is not supported for multisampled textures");

    Dim_t maxMipNum = GetMaxMipNum(textureDesc.width, textureDesc.height, textureDesc.depth);
    NRI_RETURN_ON_FAILURE(this, textureDesc.mipNum <= maxMipNum, Result::INVALID_ARGUMENT, "'mipNum=%u' can't be > %u", textureDesc.mipNum, maxMipNum);

    constexpr TextureUsageBits attachmentBits = TextureUsageBits::COLOR_ATTACHMENT | TextureUsageBits::DEPTH_STENCIL_ATTACHMENT | TextureUsageBits::SHADING_RATE_ATTACHMENT;
    NRI_RETURN_ON_FAILURE(this, textureDesc.sharingMode != SharingMode::EXCLUSIVE || (textureDesc.usage & attachmentBits), Result::INVALID_ARGUMENT, "'EXCLUSIVE' is needed only for attachments to enable DCC on some HW");

    if (memory) {
        MemoryVal& memoryVal = *(MemoryVal*)memory;
        if (!memoryVal.IsWrapped() && GetDesc().features.getMemoryDesc2) {
            MemoryDesc memoryDesc = {};
            m_iCoreImpl.GetTextureMemoryDesc2(m_Impl, textureDesc, memoryVal.GetMemoryLocation(), memoryDesc);

            uint64_t rangeMax = offset + memoryDesc.size;
            bool memorySizeIsUnknown = memoryVal.GetSize() == 0;

            NRI_RETURN_ON_FAILURE(this, !memoryDesc.mustBeDedicated || offset == 0, Result::INVALID_ARGUMENT, "'offset' must be 0 for dedicated allocation");
            NRI_RETURN_ON_FAILURE(this, memoryDesc.alignment != 0, Result::INVALID_ARGUMENT, "'alignment' is 0");
            NRI_RETURN_ON_FAILURE(this, offset % memoryDesc.alignment == 0, Result::INVALID_ARGUMENT, "'offset' is misaligned");
            NRI_RETURN_ON_FAILURE(this, memorySizeIsUnknown || rangeMax <= memoryVal.GetSize(), Result::INVALID_ARGUMENT, "'offset' is invalid");
        }
    } else
        NRI_RETURN_ON_FAILURE(this, offset < (uint64_t)MemoryLocation::MAX_NUM, Result::INVALID_ARGUMENT, "'offset' is not a valid 'MemoryLocation'");

    // Create
    Memory* memoryImpl = NRI_GET_IMPL(Memory, memory);
    Texture* textureImpl = nullptr;
    Result result = m_iCoreImpl.CreatePlacedTexture(m_Impl, memoryImpl, offset, textureDesc, textureImpl);

    texture = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<TextureVal>(texture, textureImpl, m_iCoreImpl.DestroyTexture, !memory);
    if (texture && !memory)
        ((TextureVal*)texture)->SetMemoryLocation((MemoryLocation)offset);

    // Update
    if (texture && memory) {
        MemoryVal& memoryVal = *(MemoryVal*)memory;
        memoryVal.Bind(*(TextureVal*)texture);
    }

    return result;
}

NRI_INLINE Result DeviceVal::CreatePlacedMicromap(Memory* memory, uint64_t offset, const MicromapDesc& micromapDesc, Micromap*& micromap) {
    NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.rayTracing >= 3, Result::INVALID_ARGUMENT, "'tiers.rayTracing < 3'");
    NRI_RETURN_ON_FAILURE(this, micromapDesc.usageNum != 0, Result::INVALID_ARGUMENT, "'usageNum' is 0");
    NRI_RETURN_ON_FAILURE(this, micromapDesc.usages != nullptr, Result::INVALID_ARGUMENT, "'usages' is NULL");

    for (uint32_t i = 0; i < micromapDesc.usageNum; i++)
        NRI_RETURN_ON_FAILURE(this, micromapDesc.usages[i].format < MicromapFormat::MAX_NUM, Result::INVALID_ARGUMENT, "'usages[%u].format' is invalid", i);

    if (memory) {
        MemoryVal& memoryVal = *(MemoryVal*)memory;
        if (!memoryVal.IsWrapped() && GetDesc().features.getMemoryDesc2) {
            MemoryDesc memoryDesc = {};
            m_iRayTracingImpl.GetMicromapMemoryDesc2(m_Impl, micromapDesc, memoryVal.GetMemoryLocation(), memoryDesc);

            uint64_t rangeMax = offset + memoryDesc.size;
            bool memorySizeIsUnknown = memoryVal.GetSize() == 0;

            NRI_RETURN_ON_FAILURE(this, !memoryDesc.mustBeDedicated || offset == 0, Result::INVALID_ARGUMENT, "'offset' must be 0 for dedicated allocation");
            NRI_RETURN_ON_FAILURE(this, memoryDesc.alignment != 0, Result::INVALID_ARGUMENT, "'alignment' is 0");
            NRI_RETURN_ON_FAILURE(this, offset % memoryDesc.alignment == 0, Result::INVALID_ARGUMENT, "'offset' is misaligned");
            NRI_RETURN_ON_FAILURE(this, memorySizeIsUnknown || rangeMax <= memoryVal.GetSize(), Result::INVALID_ARGUMENT, "'offset' is invalid");
        }
    } else
        NRI_RETURN_ON_FAILURE(this, offset < (uint64_t)MemoryLocation::MAX_NUM, Result::INVALID_ARGUMENT, "'offset' is not a valid 'MemoryLocation'");

    // Create
    Memory* memoryImpl = NRI_GET_IMPL(Memory, memory);
    Micromap* micromapImpl = nullptr;
    Result result = m_iRayTracingImpl.CreatePlacedMicromap(m_Impl, memoryImpl, offset, micromapDesc, micromapImpl);

    micromap = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<MicromapVal>(micromap, micromapImpl, m_iRayTracingImpl.DestroyMicromap, !memory);

    // Update
    if (micromap && memory) {
        MemoryVal& memoryVal = *(MemoryVal*)memory;
        memoryVal.Bind(*(MicromapVal*)micromap);
    }

    return result;
}

NRI_INLINE Result DeviceVal::CreatePlacedAccelerationStructure(Memory* memory, uint64_t offset, const AccelerationStructureDesc& accelerationStructureDesc, AccelerationStructure*& accelerationStructure) {
    NRI_RETURN_ON_FAILURE(this, accelerationStructureDesc.geometryOrInstanceNum != 0, Result::INVALID_ARGUMENT, "'geometryOrInstanceNum' is 0");
    NRI_RETURN_ON_FAILURE(this, accelerationStructureDesc.type < AccelerationStructureType::MAX_NUM, Result::INVALID_ARGUMENT, "'type' is invalid");
    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL && accelerationStructureDesc.geometryOrInstanceNum != 0)
        NRI_RETURN_ON_FAILURE(this, accelerationStructureDesc.geometries != nullptr, Result::INVALID_ARGUMENT, "'geometries' is NULL");

    if (accelerationStructureDesc.flags & (AccelerationStructureBits::ALLOW_MICROMAP_UPDATE | AccelerationStructureBits::ALLOW_DISABLE_MICROMAPS))
        NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.rayTracing >= 3, Result::INVALID_ARGUMENT, "'ALLOW_MICROMAP_UPDATE' and 'ALLOW_DISABLE_MICROMAPS' require 'tiers.rayTracing >= 3'");

    // Convert desc
    uint32_t geometryNum = 0;
    uint32_t micromapNum = 0;

    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL) {
        geometryNum = accelerationStructureDesc.geometryOrInstanceNum;

        for (uint32_t i = 0; i < geometryNum; i++) {
            const BottomLevelGeometryDesc& geometryDesc = accelerationStructureDesc.geometries[i];
            NRI_RETURN_ON_FAILURE(this, geometryDesc.type < BottomLevelGeometryType::MAX_NUM, Result::INVALID_ARGUMENT, "'geometries[%u].type' is invalid", i);
            if (geometryDesc.type == BottomLevelGeometryType::TRIANGLES) {
                NRI_RETURN_ON_FAILURE(this, geometryDesc.triangles.vertexFormat < Format::MAX_NUM, Result::INVALID_ARGUMENT, "'geometries[%u].triangles.vertexFormat' is invalid", i);
                NRI_RETURN_ON_FAILURE(this, geometryDesc.triangles.indexType < IndexType::MAX_NUM, Result::INVALID_ARGUMENT, "'geometries[%u].triangles.indexType' is invalid", i);

                if (geometryDesc.triangles.micromap) {
                    NRI_RETURN_ON_FAILURE(this, GetDesc().tiers.rayTracing >= 3, Result::INVALID_ARGUMENT, "'geometries[%u].triangles.micromap' requires 'tiers.rayTracing >= 3'", i);
                    NRI_RETURN_ON_FAILURE(this, geometryDesc.triangles.micromap->indexType < IndexType::MAX_NUM, Result::INVALID_ARGUMENT, "'geometries[%u].triangles.micromap->indexType' is invalid", i);
                }
            }

            if (geometryDesc.type == BottomLevelGeometryType::TRIANGLES && geometryDesc.triangles.micromap)
                micromapNum++;
        }
    }

    Scratch<BottomLevelGeometryDesc> geometriesImplScratch = NRI_ALLOCATE_SCRATCH(*this, BottomLevelGeometryDesc, geometryNum);
    Scratch<BottomLevelTrianglesMicromapDesc> micromapsImplScratch = NRI_ALLOCATE_SCRATCH(*this, BottomLevelTrianglesMicromapDesc, micromapNum);
    BottomLevelGeometryDesc* geometriesImpl = geometriesImplScratch;
    BottomLevelTrianglesMicromapDesc* micromapsImpl = micromapsImplScratch;
    auto accelerationStructureDescImpl = accelerationStructureDesc;
    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL) {
        accelerationStructureDescImpl.geometries = geometriesImplScratch;
        ConvertBottomLevelGeometries(accelerationStructureDesc.geometries, geometryNum, geometriesImpl, micromapsImpl);
    }

    if (memory) {
        MemoryVal& memoryVal = *(MemoryVal*)memory;
        if (!memoryVal.IsWrapped() && GetDesc().features.getMemoryDesc2) {
            MemoryDesc memoryDesc = {};
            m_iRayTracingImpl.GetAccelerationStructureMemoryDesc2(m_Impl, accelerationStructureDescImpl, memoryVal.GetMemoryLocation(), memoryDesc);

            uint64_t rangeMax = offset + memoryDesc.size;
            bool memorySizeIsUnknown = memoryVal.GetSize() == 0;

            NRI_RETURN_ON_FAILURE(this, !memoryDesc.mustBeDedicated || offset == 0, Result::INVALID_ARGUMENT, "'offset' must be 0 for dedicated allocation");
            NRI_RETURN_ON_FAILURE(this, memoryDesc.alignment != 0, Result::INVALID_ARGUMENT, "'alignment' is 0");
            NRI_RETURN_ON_FAILURE(this, offset % memoryDesc.alignment == 0, Result::INVALID_ARGUMENT, "'offset' is misaligned");
            NRI_RETURN_ON_FAILURE(this, memorySizeIsUnknown || rangeMax <= memoryVal.GetSize(), Result::INVALID_ARGUMENT, "'offset' is invalid");
        }
    } else
        NRI_RETURN_ON_FAILURE(this, offset < (uint64_t)MemoryLocation::MAX_NUM, Result::INVALID_ARGUMENT, "'offset' is not a valid 'MemoryLocation'");

    // Create
    Memory* memoryImpl = NRI_GET_IMPL(Memory, memory);
    AccelerationStructure* accelerationStructureImpl = nullptr;
    Result result = m_iRayTracingImpl.CreatePlacedAccelerationStructure(m_Impl, memoryImpl, offset, accelerationStructureDescImpl, accelerationStructureImpl);

    accelerationStructure = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<AccelerationStructureVal>(accelerationStructure, accelerationStructureImpl, m_iRayTracingImpl.DestroyAccelerationStructure, !memory, &accelerationStructureDesc);

    // Update
    if (accelerationStructure && memory) {
        MemoryVal& memoryVal = *(MemoryVal*)memory;
        memoryVal.Bind(*(AccelerationStructureVal*)accelerationStructure);
    }

    return result;
}

NRI_INLINE Result DeviceVal::AllocateMemory(const AllocateMemoryDesc& allocateMemoryDesc, Memory*& memory) {
    NRI_RETURN_ON_FAILURE(this, allocateMemoryDesc.size != 0, Result::INVALID_ARGUMENT, "'size' is 0");
    NRI_RETURN_ON_FAILURE(this, allocateMemoryDesc.priority >= -1.0f && allocateMemoryDesc.priority <= 1.0f, Result::INVALID_ARGUMENT, "'priority' outside of [-1; 1] range");

    MemoryLocation memoryLocation = {};
    bool memoryTypeFound = false;
    {
        ExclusiveScope lock(m_Lock);
        auto it = m_MemoryTypeMap.find(allocateMemoryDesc.type);
        if (it != m_MemoryTypeMap.end()) {
            memoryLocation = it->second;
            memoryTypeFound = true;
        }
    }

    NRI_RETURN_ON_FAILURE(this, memoryTypeFound, Result::FAILURE, "'memoryType' is invalid");

    Memory* memoryImpl = nullptr;
    Result result = m_iCoreImpl.AllocateMemory(m_Impl, allocateMemoryDesc, memoryImpl);

    memory = nullptr;
    if (result == Result::SUCCESS)
        result = WrapImplementation<MemoryVal>(memory, memoryImpl, m_iCoreImpl.FreeMemory, allocateMemoryDesc.size, memoryLocation);

    // Remember the suballocation alignment for sparse binding validation
    if (result == Result::SUCCESS) {
        uint32_t vmaAlignment = 0;

        if (allocateMemoryDesc.vma.enable) {
            vmaAlignment = allocateMemoryDesc.vma.alignment;

            if (!vmaAlignment)
                vmaAlignment = allocateMemoryDesc.allowMultisampleTextures ? GetDesc().memory.alignmentMultisample : GetDesc().memory.alignmentDefault;
        }

        ((MemoryVal*)memory)->SetAllocation(allocateMemoryDesc.type, vmaAlignment);
    }

    return result;
}

NRI_INLINE Result DeviceVal::BindBufferMemory(const BindBufferMemoryDesc* bindBufferMemoryDescs, uint32_t bindBufferMemoryDescNum) {
    Scratch<BindBufferMemoryDesc> bindBufferMemoryDescsImpl = NRI_ALLOCATE_SCRATCH(*this, BindBufferMemoryDesc, bindBufferMemoryDescNum);
    for (uint32_t i = 0; i < bindBufferMemoryDescNum; i++) {
        const BindBufferMemoryDesc& bindBufferMemoryDesc = bindBufferMemoryDescs[i];

        NRI_RETURN_ON_FAILURE(this, bindBufferMemoryDesc.buffer != nullptr, Result::INVALID_ARGUMENT, "'[%u].buffer' is NULL", i);
        NRI_RETURN_ON_FAILURE(this, bindBufferMemoryDesc.memory != nullptr, Result::INVALID_ARGUMENT, "'[%u].memory' is NULL", i);

        MemoryVal& memoryVal = *(MemoryVal*)bindBufferMemoryDesc.memory;
        BufferVal& bufferVal = *(BufferVal*)bindBufferMemoryDesc.buffer;

        NRI_RETURN_ON_FAILURE(this, !(bufferVal.GetDesc().usage & BufferUsageBits::SPARSE), Result::INVALID_ARGUMENT, "'[%u].buffer' is sparse (see 'QueueBindSparseMemory')", i);
        NRI_RETURN_ON_FAILURE(this, !bufferVal.IsBoundToMemory(), Result::INVALID_ARGUMENT, "'[%u].buffer' is already bound to memory", i);

        BindBufferMemoryDesc& bindBufferMemoryDescImpl = bindBufferMemoryDescsImpl[i];
        bindBufferMemoryDescImpl = bindBufferMemoryDesc;
        bindBufferMemoryDescImpl.memory = memoryVal.GetImpl();
        bindBufferMemoryDescImpl.buffer = bufferVal.GetImpl();

        if (!memoryVal.IsWrapped()) {
            MemoryDesc memoryDesc = {};
            m_iLegacyImpl.GetBufferMemoryDesc(*bufferVal.GetImpl(), memoryVal.GetMemoryLocation(), memoryDesc);

            uint64_t rangeMax = bindBufferMemoryDesc.memoryOffset + memoryDesc.size;
            bool memorySizeIsUnknown = memoryVal.GetSize() == 0;

            NRI_RETURN_ON_FAILURE(this, !memoryDesc.mustBeDedicated || bindBufferMemoryDesc.memoryOffset == 0, Result::INVALID_ARGUMENT, "'[%u].memoryOffset' must be 0 for dedicated allocation", i);
            NRI_RETURN_ON_FAILURE(this, memoryDesc.alignment != 0, Result::INVALID_ARGUMENT, "'[%u].alignment' is 0", i);
            NRI_RETURN_ON_FAILURE(this, bindBufferMemoryDesc.memoryOffset % memoryDesc.alignment == 0, Result::INVALID_ARGUMENT, "'[%u].memoryOffset' is misaligned", i);
            NRI_RETURN_ON_FAILURE(this, memorySizeIsUnknown || rangeMax <= memoryVal.GetSize(), Result::INVALID_ARGUMENT, "'[%u].memoryOffset' is invalid", i);
        }
    }

    Result result = m_iLegacyImpl.BindBufferMemory(bindBufferMemoryDescsImpl, bindBufferMemoryDescNum);

    if (result == Result::SUCCESS) {
        for (uint32_t i = 0; i < bindBufferMemoryDescNum; i++) {
            MemoryVal& memoryVal = *(MemoryVal*)bindBufferMemoryDescs[i].memory;
            memoryVal.Bind(*(BufferVal*)bindBufferMemoryDescs[i].buffer);
        }
    }

    return result;
}

NRI_INLINE Result DeviceVal::BindTextureMemory(const BindTextureMemoryDesc* bindTextureMemoryDescs, uint32_t bindTextureMemoryDescNum) {
    Scratch<BindTextureMemoryDesc> bindTextureMemoryDescsImpl = NRI_ALLOCATE_SCRATCH(*this, BindTextureMemoryDesc, bindTextureMemoryDescNum);
    for (uint32_t i = 0; i < bindTextureMemoryDescNum; i++) {
        const BindTextureMemoryDesc& bindTextureMemoryDesc = bindTextureMemoryDescs[i];

        NRI_RETURN_ON_FAILURE(this, bindTextureMemoryDesc.texture != nullptr, Result::INVALID_ARGUMENT, "'[%u].texture' is NULL", i);
        NRI_RETURN_ON_FAILURE(this, bindTextureMemoryDesc.memory != nullptr, Result::INVALID_ARGUMENT, "'[%u].memory' is NULL", i);

        MemoryVal& memoryVal = *(MemoryVal*)bindTextureMemoryDesc.memory;
        TextureVal& textureVal = *(TextureVal*)bindTextureMemoryDesc.texture;

        NRI_RETURN_ON_FAILURE(this, !(textureVal.GetDesc().usage & TextureUsageBits::SPARSE), Result::INVALID_ARGUMENT, "'[%u].texture' is sparse (see 'QueueBindSparseMemory')", i);
        NRI_RETURN_ON_FAILURE(this, !textureVal.IsBoundToMemory(), Result::INVALID_ARGUMENT, "'[%u].texture' is already bound to memory", i);

        BindTextureMemoryDesc& bindTextureMemoryDescImpl = bindTextureMemoryDescsImpl[i];
        bindTextureMemoryDescImpl = bindTextureMemoryDesc;
        bindTextureMemoryDescImpl.memory = memoryVal.GetImpl();
        bindTextureMemoryDescImpl.texture = textureVal.GetImpl();

        if (!memoryVal.IsWrapped()) {
            MemoryDesc memoryDesc = {};
            m_iLegacyImpl.GetTextureMemoryDesc(*textureVal.GetImpl(), memoryVal.GetMemoryLocation(), memoryDesc);

            uint64_t rangeMax = bindTextureMemoryDesc.memoryOffset + memoryDesc.size;
            bool memorySizeIsUnknown = memoryVal.GetSize() == 0;

            NRI_RETURN_ON_FAILURE(this, !memoryDesc.mustBeDedicated || bindTextureMemoryDesc.memoryOffset == 0, Result::INVALID_ARGUMENT, "'[%u].memoryOffset' must be 0 for dedicated allocation", i);
            NRI_RETURN_ON_FAILURE(this, memoryDesc.alignment != 0, Result::INVALID_ARGUMENT, "'[%u].alignment' is 0", i);
            NRI_RETURN_ON_FAILURE(this, bindTextureMemoryDesc.memoryOffset % memoryDesc.alignment == 0, Result::INVALID_ARGUMENT, "'[%u].memoryOffset' is misaligned", i);
            NRI_RETURN_ON_FAILURE(this, memorySizeIsUnknown || rangeMax <= memoryVal.GetSize(), Result::INVALID_ARGUMENT, "'[%u].memoryOffset' is invalid", i);
        }
    }

    Result result = m_iLegacyImpl.BindTextureMemory(bindTextureMemoryDescsImpl, bindTextureMemoryDescNum);

    if (result == Result::SUCCESS) {
        for (uint32_t i = 0; i < bindTextureMemoryDescNum; i++) {
            MemoryVal& memoryVal = *(MemoryVal*)bindTextureMemoryDescs[i].memory;
            memoryVal.Bind(*(TextureVal*)bindTextureMemoryDescs[i].texture);
        }
    }

    return result;
}

NRI_INLINE Result DeviceVal::BindMicromapMemory(const BindMicromapMemoryDesc* bindMicromapMemoryDescs, uint32_t bindMicromapMemoryDescNum) {
    Scratch<BindMicromapMemoryDesc> bindMicromapMemoryDescsImpl = NRI_ALLOCATE_SCRATCH(*this, BindMicromapMemoryDesc, bindMicromapMemoryDescNum);
    for (uint32_t i = 0; i < bindMicromapMemoryDescNum; i++) {
        const BindMicromapMemoryDesc& bindMicromapMemoryDesc = bindMicromapMemoryDescs[i];

        NRI_RETURN_ON_FAILURE(this, bindMicromapMemoryDesc.micromap != nullptr, Result::INVALID_ARGUMENT, "'[%u].micromap' is NULL", i);
        NRI_RETURN_ON_FAILURE(this, bindMicromapMemoryDesc.memory != nullptr, Result::INVALID_ARGUMENT, "'[%u].memory' is NULL", i);

        MemoryVal& memoryVal = *(MemoryVal*)bindMicromapMemoryDesc.memory;
        MicromapVal& micromapVal = *(MicromapVal*)bindMicromapMemoryDesc.micromap;

        NRI_RETURN_ON_FAILURE(this, !micromapVal.IsBoundToMemory(), Result::INVALID_ARGUMENT, "'[%u].micromap' is already bound to memory", i);

        BindMicromapMemoryDesc& bindMicromapMemoryDescImpl = bindMicromapMemoryDescsImpl[i];
        bindMicromapMemoryDescImpl = bindMicromapMemoryDesc;
        bindMicromapMemoryDescImpl.memory = memoryVal.GetImpl();
        bindMicromapMemoryDescImpl.micromap = micromapVal.GetImpl();

        if (!memoryVal.IsWrapped()) {
            MemoryDesc memoryDesc = {};
            m_iLegacyImpl.GetMicromapMemoryDesc(*micromapVal.GetImpl(), memoryVal.GetMemoryLocation(), memoryDesc);

            uint64_t rangeMax = bindMicromapMemoryDesc.memoryOffset + memoryDesc.size;
            bool memorySizeIsUnknown = memoryVal.GetSize() == 0;

            NRI_RETURN_ON_FAILURE(this, !memoryDesc.mustBeDedicated || bindMicromapMemoryDesc.memoryOffset == 0, Result::INVALID_ARGUMENT, "'[%u].memoryOffset' must be 0 for dedicated allocation", i);
            NRI_RETURN_ON_FAILURE(this, memoryDesc.alignment != 0, Result::INVALID_ARGUMENT, "'[%u].alignment' is 0", i);
            NRI_RETURN_ON_FAILURE(this, bindMicromapMemoryDesc.memoryOffset % memoryDesc.alignment == 0, Result::INVALID_ARGUMENT, "'[%u].memoryOffset' is misaligned", i);
            NRI_RETURN_ON_FAILURE(this, memorySizeIsUnknown || rangeMax <= memoryVal.GetSize(), Result::INVALID_ARGUMENT, "'[%u].memoryOffset' is invalid", i);
        }
    }

    Result result = m_iLegacyImpl.BindMicromapMemory(bindMicromapMemoryDescsImpl, bindMicromapMemoryDescNum);

    if (result == Result::SUCCESS) {
        for (uint32_t i = 0; i < bindMicromapMemoryDescNum; i++) {
            MemoryVal& memoryVal = *(MemoryVal*)bindMicromapMemoryDescs[i].memory;
            memoryVal.Bind(*(MicromapVal*)bindMicromapMemoryDescs[i].micromap);
        }
    }

    return result;
}

NRI_INLINE Result DeviceVal::BindAccelerationStructureMemory(const BindAccelerationStructureMemoryDesc* bindAccelerationStructureMemoryDescs, uint32_t bindAccelerationStructureMemoryDescNum) {
    Scratch<BindAccelerationStructureMemoryDesc> memoryBindingDescsImpl = NRI_ALLOCATE_SCRATCH(*this, BindAccelerationStructureMemoryDesc, bindAccelerationStructureMemoryDescNum);
    for (uint32_t i = 0; i < bindAccelerationStructureMemoryDescNum; i++) {
        const BindAccelerationStructureMemoryDesc& srcDesc = bindAccelerationStructureMemoryDescs[i];

        NRI_RETURN_ON_FAILURE(this, srcDesc.accelerationStructure != nullptr, Result::INVALID_ARGUMENT, "'[%u].accelerationStructure' is NULL", i);
        NRI_RETURN_ON_FAILURE(this, srcDesc.memory != nullptr, Result::INVALID_ARGUMENT, "'[%u].memory' is NULL", i);

        MemoryVal& memoryVal = (MemoryVal&)*srcDesc.memory;
        AccelerationStructureVal& accelerationStructureVal = (AccelerationStructureVal&)*srcDesc.accelerationStructure;

        NRI_RETURN_ON_FAILURE(this, !accelerationStructureVal.IsBoundToMemory(), Result::INVALID_ARGUMENT, "'[%u].accelerationStructure' is already bound to memory", i);

        BindAccelerationStructureMemoryDesc& destDesc = memoryBindingDescsImpl[i];
        destDesc = srcDesc;
        destDesc.memory = memoryVal.GetImpl();
        destDesc.accelerationStructure = accelerationStructureVal.GetImpl();

        if (!memoryVal.IsWrapped()) {
            MemoryDesc memoryDesc = {};
            m_iLegacyImpl.GetAccelerationStructureMemoryDesc(*accelerationStructureVal.GetImpl(), memoryVal.GetMemoryLocation(), memoryDesc);

            uint64_t rangeMax = srcDesc.memoryOffset + memoryDesc.size;
            bool memorySizeIsUnknown = memoryVal.GetSize() == 0;

            NRI_RETURN_ON_FAILURE(this, !memoryDesc.mustBeDedicated || srcDesc.memoryOffset == 0, Result::INVALID_ARGUMENT, "'[%u].memoryOffset' must be 0 for dedicated allocation", i);
            NRI_RETURN_ON_FAILURE(this, memoryDesc.alignment != 0, Result::INVALID_ARGUMENT, "'[%u].alignment' is 0", i);
            NRI_RETURN_ON_FAILURE(this, srcDesc.memoryOffset % memoryDesc.alignment == 0, Result::INVALID_ARGUMENT, "'[%u].memoryOffset' is misaligned", i);
            NRI_RETURN_ON_FAILURE(this, memorySizeIsUnknown || rangeMax <= memoryVal.GetSize(), Result::INVALID_ARGUMENT, "'[%u].memoryOffset' is invalid", i);
        }
    }

    Result result = m_iLegacyImpl.BindAccelerationStructureMemory(memoryBindingDescsImpl, bindAccelerationStructureMemoryDescNum);

    if (result == Result::SUCCESS) {
        for (uint32_t i = 0; i < bindAccelerationStructureMemoryDescNum; i++) {
            MemoryVal& memoryVal = *(MemoryVal*)bindAccelerationStructureMemoryDescs[i].memory;
            memoryVal.Bind(*(AccelerationStructureVal*)bindAccelerationStructureMemoryDescs[i].accelerationStructure);
        }
    }

    return result;
}

NRI_INLINE Result DeviceVal::GetQueue(QueueType queueType, uint32_t queueIndex, Queue*& queue) {
    NRI_RETURN_ON_FAILURE(this, queueType < QueueType::MAX_NUM, Result::INVALID_ARGUMENT, "'queueType' is invalid");

    Queue* queueImpl = nullptr;
    Result result = m_iCoreImpl.GetQueue(m_Impl, queueType, queueIndex, queueImpl);

    queue = nullptr;
    if (result == Result::SUCCESS) {
        ExclusiveScope lock(m_Lock);

        uint64_t key = ((uint64_t)queueType << 32) | queueIndex;
        QueueVal*& queueVal = m_Queues[key];
        if (!queueVal)
            queueVal = Allocate<QueueVal>(GetAllocationCallbacks(), *this, queueImpl, queueType);

        queue = (Queue*)queueVal;
        if (!queue)
            result = Result::OUT_OF_MEMORY;
    }

    return result;
}

NRI_INLINE Result DeviceVal::GetShaderBindingTableLayout(const ShaderBindingTableDesc& desc, ShaderBindingTableLayout& layout) const {
    NRI_RETURN_ON_FAILURE(this, desc.recordDataSize % 4 == 0, Result::INVALID_ARGUMENT, "'recordDataSize' must be a multiple of 4");
    NRI_RETURN_ON_FAILURE(this, desc.recordDataSize <= GetDesc().shaderStage.rayTracing.shaderRecordMaxSize, Result::INVALID_ARGUMENT, "'recordDataSize' exceeds the supported limit");

    return m_iRayTracingImpl.GetShaderBindingTableLayout(m_Impl, desc, layout);
}

NRI_INLINE Result DeviceVal::WaitIdle() {
    return GetCoreInterfaceImpl().DeviceWaitIdle(&m_Impl);
}

NRI_INLINE FormatSupportBits DeviceVal::GetFormatSupport(Format format) const {
    return m_iCoreImpl.GetFormatSupport(m_Impl, format);
}
