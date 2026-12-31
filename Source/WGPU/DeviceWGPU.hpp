// © 2026 NVIDIA Corporation

struct RequestDeviceContext {
    WGPUDevice device = nullptr;
    WGPURequestDeviceStatus status = WGPURequestDeviceStatus_Error;
    bool done = false;
};

static inline bool IsSameAdapter(const AdapterDesc& adapterDesc, const WGPUAdapterInfo& adapterInfo) {
    if (adapterDesc.vendor != Vendor::UNKNOWN && adapterDesc.deviceId && adapterInfo.vendorID && adapterInfo.deviceID)
        return adapterDesc.vendor == GetVendorFromID(adapterInfo.vendorID) && adapterDesc.deviceId == adapterInfo.deviceID;

    size_t nameLength = strlen(adapterDesc.name);

    return adapterInfo.device.data && adapterInfo.device.length == nameLength && memcmp(adapterInfo.device.data, adapterDesc.name, nameLength) == 0;
}

static inline bool IsAdapterSupported(WGPUAdapter adapter) {
    if (wgpuAdapterHasFeature(adapter, (WGPUFeatureName)WGPUNativeFeature_Immediates) != WGPU_TRUE)
        return false;

    WGPULimits limits = WGPU_LIMITS_INIT;

    return wgpuAdapterGetLimits(adapter, &limits) == WGPUStatus_Success && limits.maxImmediateSize >= 256;
}

static void OnDeviceRequested(WGPURequestDeviceStatus status, WGPUDevice device, WGPUStringView, void* userdata1, void*) {
    RequestDeviceContext& context = *(RequestDeviceContext*)userdata1;
    context.status = status;
    context.device = device;
    context.done = true;
}

static void WaitForAsyncRequest(WGPUInstance instance, const bool& done) {
    // TODO: use a blocking wait when wgpu-native supports it
    while (!done) {
        wgpuInstanceProcessEvents(instance);
        std::this_thread::yield();
    }
}

static bool IsBCFormat(Format format) {
    switch (format) {
        case Format::BC1_RGBA_UNORM:
        case Format::BC1_RGBA_SRGB:
        case Format::BC2_RGBA_UNORM:
        case Format::BC2_RGBA_SRGB:
        case Format::BC3_RGBA_UNORM:
        case Format::BC3_RGBA_SRGB:
        case Format::BC4_R_UNORM:
        case Format::BC4_R_SNORM:
        case Format::BC5_RG_UNORM:
        case Format::BC5_RG_SNORM:
        case Format::BC6H_RGB_UFLOAT:
        case Format::BC6H_RGB_SFLOAT:
        case Format::BC7_RGBA_UNORM:
        case Format::BC7_RGBA_SRGB:
            return true;
        default:
            return false;
    }
}

static bool IsETC2Format(Format format) {
    switch (format) {
        case Format::ETC2_RGB8_UNORM:
        case Format::ETC2_RGB8_SRGB:
        case Format::ETC2_RGB8_A1_UNORM:
        case Format::ETC2_RGB8_A1_SRGB:
        case Format::ETC2_RGB8_A8_UNORM:
        case Format::ETC2_RGB8_A8_SRGB:
        case Format::ETC2_R11_UNORM:
        case Format::ETC2_R11_SNORM:
        case Format::ETC2_R11_G11_UNORM:
        case Format::ETC2_R11_G11_SNORM:
            return true;
        default:
            return false;
    }
}

static bool IsASTCFormat(Format format) {
    switch (format) {
        case Format::ASTC_4X4_UNORM:
        case Format::ASTC_4X4_SRGB:
        case Format::ASTC_5X4_UNORM:
        case Format::ASTC_5X4_SRGB:
        case Format::ASTC_5X5_UNORM:
        case Format::ASTC_5X5_SRGB:
        case Format::ASTC_6X5_UNORM:
        case Format::ASTC_6X5_SRGB:
        case Format::ASTC_6X6_UNORM:
        case Format::ASTC_6X6_SRGB:
        case Format::ASTC_8X5_UNORM:
        case Format::ASTC_8X5_SRGB:
        case Format::ASTC_8X6_UNORM:
        case Format::ASTC_8X6_SRGB:
        case Format::ASTC_8X8_UNORM:
        case Format::ASTC_8X8_SRGB:
        case Format::ASTC_10X5_UNORM:
        case Format::ASTC_10X5_SRGB:
        case Format::ASTC_10X6_UNORM:
        case Format::ASTC_10X6_SRGB:
        case Format::ASTC_10X8_UNORM:
        case Format::ASTC_10X8_SRGB:
        case Format::ASTC_10X10_UNORM:
        case Format::ASTC_10X10_SRGB:
        case Format::ASTC_12X10_UNORM:
        case Format::ASTC_12X10_SRGB:
        case Format::ASTC_12X12_UNORM:
        case Format::ASTC_12X12_SRGB:
            return true;
        default:
            return false;
    }
}

static bool Is16BitNormFormat(Format format) {
    switch (format) {
        case Format::R16_UNORM:
        case Format::R16_SNORM:
        case Format::RG16_UNORM:
        case Format::RG16_SNORM:
        case Format::RGBA16_UNORM:
        case Format::RGBA16_SNORM:
            return true;
        default:
            return false;
    }
}

DeviceWGPU::DeviceWGPU(const CallbackInterface& callbacks, const AllocationCallbacks& allocationCallbacks)
    : DeviceBase(callbacks, allocationCallbacks)
    , m_QueueFamilies{
          Vector<QueueWGPU*>(GetStdAllocator()),
          Vector<QueueWGPU*>(GetStdAllocator()),
          Vector<QueueWGPU*>(GetStdAllocator()),
          Vector<QueueWGPU*>(GetStdAllocator()),
          Vector<QueueWGPU*>(GetStdAllocator()),
      }
    , m_HostCopyContexts(GetStdAllocator()) {
    m_Desc.graphicsAPI = GraphicsAPI::WGPU;
    m_Desc.nriVersion = NRI_VERSION;
}

DeviceWGPU::~DeviceWGPU() {
    WaitIdle();

    for (HostCopyContextWGPU* context : m_HostCopyContexts) {
        Destroy(GetAllocationCallbacks(), context->readbackBuffer);
        Destroy(GetAllocationCallbacks(), context);
    }

    for (auto& queueFamily : m_QueueFamilies) {
        for (QueueWGPU* queue : queueFamily)
            Destroy(GetAllocationCallbacks(), queue);
    }

    if (m_Queue)
        wgpuQueueRelease(m_Queue);
    if (m_Device)
        wgpuDeviceRelease(m_Device);
    if (m_Adapter)
        wgpuAdapterRelease(m_Adapter);
    if (m_Instance)
        wgpuInstanceRelease(m_Instance);
}

void DeviceWGPU::CompleteSubmission(WGPUSubmissionIndex submissionIndex) {
    // Threads can poll simultaneously
    WGPUSubmissionIndex completedSubmissionIndex = m_CompletedSubmissionIndex.load(std::memory_order_relaxed);
    while (completedSubmissionIndex < submissionIndex && !m_CompletedSubmissionIndex.compare_exchange_weak(completedSubmissionIndex, submissionIndex, std::memory_order_release, std::memory_order_relaxed))
        ;
}

void DeviceWGPU::WriteBuffer(WGPUBuffer buffer, uint64_t offset, const void* data, size_t size) {
    ExclusiveScope lock(m_QueueLock);

    wgpuQueueWriteBuffer(m_Queue, buffer, offset, data, size);
}

Result DeviceWGPU::Create(const DeviceCreationDesc& desc) {
    m_BindingOffsets = desc.vkBindingOffsets;

    Result result = CreateInstanceAndDevice(desc);
    if (result != Result::SUCCESS)
        return result;

    FillDesc(*desc.adapterDesc);

    for (uint32_t i = 0; i < desc.queueFamilyNum; i++) {
        const QueueFamilyDesc& queueFamilyDesc = desc.queueFamilies[i];
        Vector<QueueWGPU*>& queueFamily = m_QueueFamilies[(uint32_t)queueFamilyDesc.queueType];
        for (uint32_t j = 0; j < queueFamilyDesc.queueNum; j++) {
            QueueWGPU* queue = nullptr;
            result = CreateImplementation<QueueWGPU>(queue, queueFamilyDesc.queueType, j);
            if (result != Result::SUCCESS)
                return result;

            queueFamily.push_back(queue);
        }
    }

    return FillFunctionTable(m_iCore);
}

Result DeviceWGPU::ReadBufferWords(WGPUBuffer buffer, const uint64_t* offsets, uint32_t wordNum, uint8_t* data) {
    HostCopyContextWGPU* context = nullptr;
    Result result = AcquireHostCopyContext(context);
    if (result != Result::SUCCESS)
        return result;

    uint64_t size = uint64_t(wordNum) * 4;
    result = EnsureReadbackBuffer(*context, size);
    if (result == Result::SUCCESS) {
        WGPUCommandEncoderDescriptor encoderDesc = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(m_Device, &encoderDesc);
        if (encoder) {
            for (uint32_t i = 0; i < wordNum; i++)
                wgpuCommandEncoderCopyBufferToBuffer(encoder, buffer, offsets[i], *context->readbackBuffer, uint64_t(i) * 4, 4);

            WGPUCommandBufferDescriptor commandBufferDesc = WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
            WGPUCommandBuffer commandBuffer = wgpuCommandEncoderFinish(encoder, &commandBufferDesc);
            wgpuCommandEncoderRelease(encoder);

            if (commandBuffer) {
                {
                    ExclusiveScope lock(m_QueueLock);
                    wgpuQueueSubmitForIndex(m_Queue, 1, &commandBuffer);
                }

                wgpuCommandBufferRelease(commandBuffer);

                const void* mapped = context->readbackBuffer->Map(0, size);
                if (mapped) {
                    memcpy(data, mapped, size);
                    context->readbackBuffer->Unmap();
                } else
                    result = Result::FAILURE;
            } else
                result = Result::FAILURE;
        } else
            result = Result::FAILURE;
    }

    ReleaseHostCopyContext(*context);

    return result;
}

void DeviceWGPU::Destruct() {
    Destroy(GetAllocationCallbacks(), this);
}

Result DeviceWGPU::GetQueue(QueueType queueType, uint32_t queueIndex, Queue*& queue) {
    const Vector<QueueWGPU*>& queueFamily = m_QueueFamilies[(uint32_t)queueType];
    if (queueFamily.empty())
        return Result::UNSUPPORTED;

    if (queueIndex < queueFamily.size()) {
        queue = (Queue*)queueFamily[queueIndex];
        return Result::SUCCESS;
    }

    return Result::INVALID_ARGUMENT;
}

Result DeviceWGPU::WaitIdle() {
    ExclusiveScope lock(m_QueueLock);

    if (m_Device)
        wgpuDevicePoll(m_Device, WGPU_TRUE, nullptr);

    return Result::SUCCESS;
}

Result DeviceWGPU::UploadHostMemoryToTexture(const UploadHostMemoryToTextureDesc* copyDescs, uint32_t copyDescNum) {
    if (!copyDescNum)
        return Result::SUCCESS;

    ExclusiveScope lock(m_QueueLock);

    for (uint32_t i = 0; i < copyDescNum; i++) {
        const UploadHostMemoryToTextureDesc& copyDesc = copyDescs[i];
        const TextureWGPU& texture = *(TextureWGPU*)copyDesc.dstTexture;
        uint64_t ignoredOffset = 0;
        HostCopyLayoutWGPU copyLayout = GetHostCopyLayout(texture, copyDesc.dstRegion, ignoredOffset, false);
        uint32_t rowPitch = copyDesc.srcRowPitch ? copyDesc.srcRowPitch : copyLayout.rowSize;
        uint32_t slicePitch = copyDesc.srcSlicePitch ? copyDesc.srcSlicePitch : rowPitch * copyLayout.rowNum;
        size_t dataSize = (size_t)(uint64_t(copyLayout.depth - 1) * slicePitch + uint64_t(copyLayout.rowNum - 1) * rowPitch + copyLayout.rowSize);

        WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        dst.texture = texture;
        dst.mipLevel = copyDesc.dstRegion.mipOffset;
        dst.origin.x = copyDesc.dstRegion.x;
        dst.origin.y = copyDesc.dstRegion.y;
        dst.origin.z = texture.GetDesc().type == TextureType::TEXTURE_3D ? copyDesc.dstRegion.z : copyDesc.dstRegion.layerOffset;
        dst.aspect = GetTextureAspect(copyDesc.dstRegion.planes);

        WGPUTexelCopyBufferInfo src = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
        src.layout.bytesPerRow = rowPitch;
        src.layout.rowsPerImage = slicePitch / rowPitch;

        WGPUExtent3D extent = {copyLayout.width, copyLayout.height, copyLayout.depth};
        wgpuQueueWriteTexture(m_Queue, &dst, copyDesc.srcData, dataSize, &src.layout, &extent);
    }

    WGPUSubmissionIndex submissionIndex = wgpuQueueSubmitForIndex(m_Queue, 0, nullptr);
    wgpuDevicePoll(m_Device, WGPU_TRUE, &submissionIndex);

    return Result::SUCCESS;
}

Result DeviceWGPU::ReadbackTextureToHostMemory(const ReadbackTextureToHostMemoryDesc* copyDescs, uint32_t copyDescNum) {
    if (!copyDescNum)
        return Result::SUCCESS;

    HostCopyContextWGPU* context = nullptr;
    Result result = AcquireHostCopyContext(context);
    if (result != Result::SUCCESS)
        return result;

    Scratch<HostCopyLayoutWGPU> layouts = NRI_ALLOCATE_SCRATCH(*this, HostCopyLayoutWGPU, copyDescNum);
    uint64_t stagingSize = 0;
    for (uint32_t i = 0; i < copyDescNum; i++)
        layouts[i] = GetHostCopyLayout(*(TextureWGPU*)copyDescs[i].srcTexture, copyDescs[i].srcRegion, stagingSize, true);

    result = EnsureReadbackBuffer(*context, stagingSize);

    WGPUCommandEncoder encoder = nullptr;
    WGPUCommandBuffer commandBuffer = nullptr;
    if (result == Result::SUCCESS) {
        WGPUCommandEncoderDescriptor encoderDesc = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
        encoder = wgpuDeviceCreateCommandEncoder(m_Device, &encoderDesc);
        if (!encoder)
            result = Result::FAILURE;
    }

    if (result == Result::SUCCESS) {
        for (uint32_t i = 0; i < copyDescNum; i++) {
            const ReadbackTextureToHostMemoryDesc& copyDesc = copyDescs[i];
            const TextureWGPU& texture = *(TextureWGPU*)copyDesc.srcTexture;
            const HostCopyLayoutWGPU& layout = layouts[i];

            WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
            src.texture = texture;
            src.mipLevel = copyDesc.srcRegion.mipOffset;
            src.origin.x = copyDesc.srcRegion.x;
            src.origin.y = copyDesc.srcRegion.y;
            src.origin.z = texture.GetDesc().type == TextureType::TEXTURE_3D ? copyDesc.srcRegion.z : copyDesc.srcRegion.layerOffset;
            src.aspect = GetTextureAspect(copyDesc.srcRegion.planes);

            WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
            dst.buffer = *context->readbackBuffer;
            dst.layout.offset = layout.offset;
            dst.layout.bytesPerRow = layout.rowPitch;
            dst.layout.rowsPerImage = layout.rowNum;

            WGPUExtent3D extent = {layout.width, layout.height, layout.depth};
            wgpuCommandEncoderCopyTextureToBuffer(encoder, &src, &dst, &extent);
        }

        WGPUCommandBufferDescriptor commandBufferDesc = WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
        commandBuffer = wgpuCommandEncoderFinish(encoder, &commandBufferDesc);
        if (!commandBuffer)
            result = Result::FAILURE;
    }

    if (result == Result::SUCCESS) {
        ExclusiveScope lock(m_QueueLock);
        wgpuQueueSubmitForIndex(m_Queue, 1, &commandBuffer);
    }

    if (commandBuffer)
        wgpuCommandBufferRelease(commandBuffer);
    if (encoder)
        wgpuCommandEncoderRelease(encoder);

    const uint8_t* stagingData = nullptr;
    if (result == Result::SUCCESS) {
        stagingData = (const uint8_t*)context->readbackBuffer->Map(0, stagingSize);
        if (!stagingData)
            result = Result::FAILURE;
    }

    for (uint32_t i = 0; result == Result::SUCCESS && i < copyDescNum; i++) {
        const ReadbackTextureToHostMemoryDesc& copyDesc = copyDescs[i];
        const HostCopyLayoutWGPU& layout = layouts[i];
        uint32_t dstRowPitch = copyDesc.dstRowPitch ? copyDesc.dstRowPitch : layout.rowSize;
        uint32_t dstSlicePitch = copyDesc.dstSlicePitch ? copyDesc.dstSlicePitch : dstRowPitch * layout.rowNum;
        CopyTextureData(copyDesc.dstData, dstRowPitch, dstSlicePitch, stagingData + layout.offset, layout.rowPitch, layout.slicePitch, layout.rowSize, layout.rowNum, layout.depth);
    }

    if (stagingData)
        context->readbackBuffer->Unmap();

    ReleaseHostCopyContext(*context);

    return result;
}

FormatSupportBits DeviceWGPU::GetFormatSupport(Format format) const {
    if (IsBCFormat(format) && !m_Desc.features.textureCompressionBC)
        return FormatSupportBits::UNSUPPORTED;
    if (IsETC2Format(format) && !m_Desc.features.textureCompressionETC2)
        return FormatSupportBits::UNSUPPORTED;
    if (IsASTCFormat(format) && !m_Desc.features.textureCompressionASTC)
        return FormatSupportBits::UNSUPPORTED;
    if (Is16BitNormFormat(format) && wgpuDeviceHasFeature(m_Device, (WGPUFeatureName)WGPUNativeFeature_TextureFormat16bitNorm) != WGPU_TRUE)
        return FormatSupportBits::VERTEX_BUFFER;
    if (format == Format::D32_SFLOAT_S8_UINT && wgpuDeviceHasFeature(m_Device, WGPUFeatureName_Depth32FloatStencil8) != WGPU_TRUE)
        return FormatSupportBits::UNSUPPORTED;

    FormatSupportBits support = GetFormatSupportWGPU(format);
    if (format == Format::R11_G11_B10_UFLOAT && wgpuDeviceHasFeature(m_Device, WGPUFeatureName_RG11B10UfloatRenderable) != WGPU_TRUE)
        support &= ~(FormatSupportBits::COLOR_ATTACHMENT | FormatSupportBits::MULTISAMPLE_4X | FormatSupportBits::MULTISAMPLE_RESOLVE | FormatSupportBits::BLEND);

    if (wgpuDeviceHasFeature(m_Device, WGPUFeatureName_Float32Blendable) == WGPU_TRUE) {
        if (format == Format::R32_SFLOAT || format == Format::RG32_SFLOAT || format == Format::RGBA32_SFLOAT)
            support |= FormatSupportBits::BLEND;
    }

    if (format == Format::BGRA8_UNORM && wgpuDeviceHasFeature(m_Device, WGPUFeatureName_BGRA8UnormStorage) == WGPU_TRUE)
        support |= FormatSupportBits::STORAGE_TEXTURE;

    return support;
}

void DeviceWGPU::ReleaseHostCopyContext(HostCopyContextWGPU& context) {
    if (context.readbackBuffer && context.readbackBuffer->GetDesc().size > MAX_CACHED_HOST_COPY_RESOURCE_SIZE) {
        Destroy(GetAllocationCallbacks(), context.readbackBuffer);
        context.readbackBuffer = nullptr;
    }

    ExclusiveScope lock(m_HostCopyContextLock);
    context.isInUse = false;
}

void DeviceWGPU::FillDesc(const AdapterDesc& adapterDesc) {
    m_Desc.adapterDesc = adapterDesc;
    m_Desc.adapterDesc.queueNum[(uint32_t)QueueType::GRAPHICS] = 1;
    m_Desc.adapterDesc.queueNum[(uint32_t)QueueType::COMPUTE] = 0;
    m_Desc.adapterDesc.queueNum[(uint32_t)QueueType::COPY] = 0;

    WGPULimits limits = WGPU_LIMITS_INIT;
    wgpuDeviceGetLimits(m_Device, &limits);

    // TODO: define a shader model value for WGSL
    m_Desc.shaderModel = NriShaderModel(6, 0);

    m_Desc.viewport.maxNum = 1;
    m_Desc.viewport.boundsMin = -32768;
    m_Desc.viewport.boundsMax = 32767;

    m_Desc.dimensions.attachmentMaxDim = (Dim_t)std::min<uint32_t>(limits.maxTextureDimension2D, UINT16_MAX);
    m_Desc.dimensions.attachmentLayerMaxNum = (Dim_t)std::min<uint32_t>(limits.maxTextureArrayLayers, UINT16_MAX);
    m_Desc.dimensions.texture1DMaxDim = (Dim_t)std::min<uint32_t>(limits.maxTextureDimension1D, UINT16_MAX);
    m_Desc.dimensions.texture2DMaxDim = (Dim_t)std::min<uint32_t>(limits.maxTextureDimension2D, UINT16_MAX);
    m_Desc.dimensions.texture3DMaxDim = (Dim_t)std::min<uint32_t>(limits.maxTextureDimension3D, UINT16_MAX);
    m_Desc.dimensions.textureLayerMaxNum = (Dim_t)std::min<uint32_t>(limits.maxTextureArrayLayers, UINT16_MAX);
    m_Desc.dimensions.typedBufferMaxDim = 128 * 1024 * 1024;

    m_Desc.precision.viewportBits = 8;
    m_Desc.precision.subPixelBits = 8;
    m_Desc.precision.subTexelBits = 8;
    m_Desc.precision.mipmapBits = 8;

    m_Desc.memory.deviceUploadHeapSize = 0;
    m_Desc.memory.bufferMaxSize = limits.maxBufferSize;
    m_Desc.memory.allocationMaxSize = limits.maxBufferSize;
    m_Desc.memory.allocationMaxNum = uint32_t(-1);
    m_Desc.memory.samplerAllocationMaxNum = 4096;
    m_Desc.memory.constantBufferMaxRange = (uint32_t)limits.maxUniformBufferBindingSize;
    m_Desc.memory.storageBufferMaxRange = (uint32_t)std::min<uint64_t>(limits.maxStorageBufferBindingSize, UINT32_MAX);
    m_Desc.memory.bufferTextureGranularity = 1;

    m_Desc.memoryAlignment.uploadBufferTextureRow = 256;
    m_Desc.memoryAlignment.uploadBufferTextureSlice = 1;
    m_Desc.memoryAlignment.bufferShaderResourceOffset = (uint32_t)limits.minStorageBufferOffsetAlignment;
    m_Desc.memoryAlignment.constantBufferOffset = (uint32_t)limits.minUniformBufferOffsetAlignment;
    m_Desc.memoryAlignment.scratchBufferOffset = 1;
    m_Desc.memoryAlignment.shaderBindingTableOffset = 1;
    m_Desc.memoryAlignment.accelerationStructureOffset = 1;
    m_Desc.memoryAlignment.micromapOffset = 1;

    m_Desc.pipelineLayout.descriptorSetMaxNum = limits.maxBindGroups;
    m_Desc.pipelineLayout.rootConstantMaxSize = 256;
    m_Desc.pipelineLayout.rootDescriptorMaxNum = 8;
    m_Desc.pipelineLayout.rootSamplerMaxNum = limits.maxSamplersPerShaderStage;

    m_Desc.descriptorSet.samplerMaxNum = limits.maxSamplersPerShaderStage;
    m_Desc.descriptorSet.constantBufferMaxNum = limits.maxUniformBuffersPerShaderStage;
    m_Desc.descriptorSet.storageBufferMaxNum = limits.maxStorageBuffersPerShaderStage;
    m_Desc.descriptorSet.textureMaxNum = limits.maxSampledTexturesPerShaderStage;
    m_Desc.descriptorSet.storageTextureMaxNum = limits.maxStorageTexturesPerShaderStage;

    m_Desc.shaderStage.descriptorSamplerMaxNum = limits.maxSamplersPerShaderStage;
    m_Desc.shaderStage.descriptorConstantBufferMaxNum = limits.maxUniformBuffersPerShaderStage;
    m_Desc.shaderStage.descriptorStorageBufferMaxNum = limits.maxStorageBuffersPerShaderStage;
    m_Desc.shaderStage.descriptorTextureMaxNum = limits.maxSampledTexturesPerShaderStage;
    m_Desc.shaderStage.descriptorStorageTextureMaxNum = limits.maxStorageTexturesPerShaderStage;
    m_Desc.shaderStage.resourceMaxNum = limits.maxBindingsPerBindGroup;

    m_Desc.shaderStage.vertex.attributeMaxNum = limits.maxVertexAttributes;
    m_Desc.shaderStage.vertex.streamMaxNum = limits.maxVertexBuffers;
    m_Desc.shaderStage.vertex.instanceStepRateMax = 1;
    m_Desc.shaderStage.vertex.outputComponentMaxNum = 60;

    m_Desc.shaderStage.fragment.inputComponentMaxNum = 60;
    m_Desc.shaderStage.fragment.attachmentMaxNum = limits.maxColorAttachments;
    m_Desc.shaderStage.fragment.dualSourceAttachmentMaxNum = wgpuDeviceHasFeature(m_Device, WGPUFeatureName_DualSourceBlending) == WGPU_TRUE ? 1 : 0;

    m_Desc.shaderStage.compute.dispatchMaxDim[0] = limits.maxComputeWorkgroupsPerDimension;
    m_Desc.shaderStage.compute.dispatchMaxDim[1] = limits.maxComputeWorkgroupsPerDimension;
    m_Desc.shaderStage.compute.dispatchMaxDim[2] = limits.maxComputeWorkgroupsPerDimension;
    m_Desc.shaderStage.compute.workGroupInvocationMaxNum = limits.maxComputeInvocationsPerWorkgroup;
    m_Desc.shaderStage.compute.workGroupMaxDim[0] = limits.maxComputeWorkgroupSizeX;
    m_Desc.shaderStage.compute.workGroupMaxDim[1] = limits.maxComputeWorkgroupSizeY;
    m_Desc.shaderStage.compute.workGroupMaxDim[2] = limits.maxComputeWorkgroupSizeZ;
    m_Desc.shaderStage.compute.sharedMemoryMaxSize = limits.maxComputeWorkgroupStorageSize;

    if (m_IsSubgroupsSupported) {
        WGPUAdapterInfo adapterInfo = WGPU_ADAPTER_INFO_INIT;
        wgpuAdapterGetInfo(m_Adapter, &adapterInfo);
        m_Desc.wave.laneMinNum = adapterInfo.subgroupMinSize;
        m_Desc.wave.laneMaxNum = adapterInfo.subgroupMaxSize;
        wgpuAdapterInfoFreeMembers(adapterInfo);

        m_Desc.wave.waveOpsStages = StageBits::COMPUTE_SHADER;
    }

    m_Desc.wave.derivativeOpsStages = StageBits::FRAGMENT_SHADER;

    if (m_IsTimestampQueryInsidePassesSupported) {
        float timestampPeriod = wgpuQueueGetTimestampPeriod(m_Queue);
        m_Desc.other.timestampFrequencyHz = timestampPeriod > 0.0f ? uint64_t(1e9 / double(timestampPeriod) + 0.5) : 1;
    } else
        m_Desc.other.timestampFrequencyHz = 1;

    m_Desc.other.drawIndirectMaxNum = 1;
    m_Desc.other.samplerLodBiasMax = 16.0f;
    m_Desc.other.samplerAnisotropyMax = 16;
    m_Desc.other.texelOffsetMin = -8;
    m_Desc.other.texelOffsetMax = 7;
    m_Desc.other.texelGatherOffsetMin = -8;
    m_Desc.other.texelGatherOffsetMax = 7;
    m_Desc.other.clipDistanceMaxNum = wgpuDeviceHasFeature(m_Device, WGPUFeatureName_ClipDistances) == WGPU_TRUE ? 8 : 0;
    m_Desc.other.cullDistanceMaxNum = 0;
    m_Desc.other.combinedClipAndCullDistanceMaxNum = m_Desc.other.clipDistanceMaxNum;
    m_Desc.other.viewMaxNum = 1;

    m_Desc.tiers.resourceBinding = 0;
    m_Desc.tiers.bindless = 0;
    m_Desc.tiers.memory = 1;

    m_Desc.resolve.attachment.color = ResolveOpBits::AVERAGE;
    m_Desc.resolve.command.color = ResolveOpBits::AVERAGE;

    m_Desc.features.swapChain = true;
    m_Desc.features.textureCompressionBC = wgpuDeviceHasFeature(m_Device, WGPUFeatureName_TextureCompressionBC) == WGPU_TRUE;
    m_Desc.features.textureCompressionETC2 = wgpuDeviceHasFeature(m_Device, WGPUFeatureName_TextureCompressionETC2) == WGPU_TRUE;
    m_Desc.features.textureCompressionASTC = wgpuDeviceHasFeature(m_Device, WGPUFeatureName_TextureCompressionASTC) == WGPU_TRUE;
    m_Desc.features.shaderBytecodeSPIRV = true;
    m_Desc.features.shaderBytecodeWGSL = true;
    m_Desc.features.timestamp = m_IsTimestampQueryInsidePassesSupported;
    m_Desc.features.rectColorClears = true;
    m_Desc.features.rectDepthStencilClears = true;
#if NRI_ENABLE_LOADER_EXTENSION
    m_Desc.features.loader = true;
#endif
    m_Desc.features.getMemoryDesc2 = true;
    m_Desc.features.componentSwizzle = wgpuDeviceHasFeature(m_Device, WGPUFeatureName_TextureComponentSwizzle) == WGPU_TRUE;
    m_Desc.features.rootConstantsOffset = true;
    m_Desc.shaderFeatures.nativeF16 = wgpuDeviceHasFeature(m_Device, WGPUFeatureName_ShaderF16) == WGPU_TRUE;
    m_Desc.shaderFeatures.drawParameters = wgpuDeviceHasFeature(m_Device, WGPUFeatureName_IndirectFirstInstance) == WGPU_TRUE;
}

Result DeviceWGPU::AcquireHostCopyContext(HostCopyContextWGPU*& context) {
    ExclusiveScope lock(m_HostCopyContextLock);

    for (HostCopyContextWGPU* candidate : m_HostCopyContexts) {
        if (!candidate->isInUse) {
            candidate->isInUse = true;
            context = candidate;
            return Result::SUCCESS;
        }
    }

    context = Allocate<HostCopyContextWGPU>(GetAllocationCallbacks());
    if (!context)
        return Result::OUT_OF_MEMORY;

    context->isInUse = true;
    m_HostCopyContexts.push_back(context);

    return Result::SUCCESS;
}

Result DeviceWGPU::EnsureReadbackBuffer(HostCopyContextWGPU& context, uint64_t size) {
    uint64_t capacity = context.readbackBuffer ? context.readbackBuffer->GetDesc().size : 0;
    if (size <= capacity)
        return Result::SUCCESS;

    uint64_t newSize = size;
    if (size <= MAX_CACHED_HOST_COPY_RESOURCE_SIZE && capacity)
        newSize = std::min(std::max(capacity * 2, size), MAX_CACHED_HOST_COPY_RESOURCE_SIZE);
    newSize = Align(newSize, 4ull);

    BufferDesc bufferDesc = {};
    bufferDesc.size = newSize;

    BufferWGPU* buffer = nullptr;
    Result result = CreateImplementation<BufferWGPU>(buffer, bufferDesc, MemoryLocation::HOST_READBACK);
    if (result != Result::SUCCESS)
        return result;

    Destroy(GetAllocationCallbacks(), context.readbackBuffer);

    context.readbackBuffer = buffer;

    return Result::SUCCESS;
}

Result DeviceWGPU::CreateInstanceAndDevice(const DeviceCreationDesc& desc) {
    WGPUInstanceExtras instanceExtras = {};
    instanceExtras.chain.sType = (WGPUSType)WGPUSType_InstanceExtras;
    // Let wgpu-native pick the backend. Forcing D3D12 caused crashes during profiling
    instanceExtras.backends = WGPUInstanceBackend_Primary;
    instanceExtras.flags = desc.enableGraphicsAPIValidation ? WGPUInstanceFlag_Debugging : WGPUInstanceFlag_Empty;

    WGPUInstanceFeatureName instanceFeatures[] = {WGPUInstanceFeatureName_ShaderSourceSPIRV};

    WGPUInstanceDescriptor instanceDesc = WGPU_INSTANCE_DESCRIPTOR_INIT;
    instanceDesc.nextInChain = &instanceExtras.chain;
    instanceDesc.requiredFeatureCount = GetCountOf(instanceFeatures);
    instanceDesc.requiredFeatures = instanceFeatures;

    m_Instance = wgpuCreateInstance(&instanceDesc);
    if (!m_Instance)
        return Result::FAILURE;

    WGPUInstanceEnumerateAdapterOptions adapterOptions = {};
    adapterOptions.backends = WGPUInstanceBackend_Primary;

    size_t adapterNum = wgpuInstanceEnumerateAdapters(m_Instance, &adapterOptions, nullptr);
    Scratch<WGPUAdapter> adapters = NRI_ALLOCATE_SCRATCH(*this, WGPUAdapter, adapterNum);
    adapterNum = wgpuInstanceEnumerateAdapters(m_Instance, &adapterOptions, adapters);

    for (size_t i = 0; i < adapterNum; i++) {
        WGPUAdapterInfo adapterInfo = WGPU_ADAPTER_INFO_INIT;
        bool isSameAdapter = wgpuAdapterGetInfo(adapters[i], &adapterInfo) == WGPUStatus_Success && IsSameAdapter(*desc.adapterDesc, adapterInfo);
        wgpuAdapterInfoFreeMembers(adapterInfo);

        if (isSameAdapter && IsAdapterSupported(adapters[i])) {
            m_Adapter = adapters[i];
            adapters[i] = nullptr;
            break;
        }
    }

    for (size_t i = 0; i < adapterNum; i++) {
        if (adapters[i])
            wgpuAdapterRelease(adapters[i]);
    }

    if (!m_Adapter)
        return Result::FAILURE;

    std::array<WGPUFeatureName, 48> requiredFeatures = {};
    size_t requiredFeatureNum = 0;
    // Root constants require the wgpu-native "immediates" extension
    requiredFeatures[requiredFeatureNum++] = (WGPUFeatureName)WGPUNativeFeature_Immediates;

    if (wgpuAdapterHasFeature(m_Adapter, (WGPUFeatureName)WGPUNativeFeature_TextureAdapterSpecificFormatFeatures))
        requiredFeatures[requiredFeatureNum++] = (WGPUFeatureName)WGPUNativeFeature_TextureAdapterSpecificFormatFeatures;
    if (wgpuAdapterHasFeature(m_Adapter, (WGPUFeatureName)WGPUNativeFeature_TextureFormat16bitNorm))
        requiredFeatures[requiredFeatureNum++] = (WGPUFeatureName)WGPUNativeFeature_TextureFormat16bitNorm;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_TextureCompressionBC))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_TextureCompressionBC;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_TextureCompressionETC2))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_TextureCompressionETC2;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_TextureCompressionASTC))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_TextureCompressionASTC;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_DepthClipControl))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_DepthClipControl;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_IndirectFirstInstance))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_IndirectFirstInstance;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_Depth32FloatStencil8))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_Depth32FloatStencil8;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_ClipDistances))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_ClipDistances;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_BGRA8UnormStorage))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_BGRA8UnormStorage;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_ShaderF16))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_ShaderF16;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_RG11B10UfloatRenderable))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_RG11B10UfloatRenderable;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_Float32Filterable))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_Float32Filterable;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_Float32Blendable))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_Float32Blendable;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_DualSourceBlending))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_DualSourceBlending;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_Subgroups))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_Subgroups;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_TextureFormatsTier1))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_TextureFormatsTier1;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_TextureFormatsTier2))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_TextureFormatsTier2;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_PrimitiveIndex))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_PrimitiveIndex;
    if (wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_TextureComponentSwizzle))
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_TextureComponentSwizzle;
    if (wgpuAdapterHasFeature(m_Adapter, (WGPUFeatureName)WGPUNativeFeature_TextureBindingArray))
        requiredFeatures[requiredFeatureNum++] = (WGPUFeatureName)WGPUNativeFeature_TextureBindingArray;
    if (wgpuAdapterHasFeature(m_Adapter, (WGPUFeatureName)WGPUNativeFeature_SampledTextureAndStorageBufferArrayNonUniformIndexing))
        requiredFeatures[requiredFeatureNum++] = (WGPUFeatureName)WGPUNativeFeature_SampledTextureAndStorageBufferArrayNonUniformIndexing;
    if (wgpuAdapterHasFeature(m_Adapter, (WGPUFeatureName)WGPUNativeFeature_StorageResourceBindingArray))
        requiredFeatures[requiredFeatureNum++] = (WGPUFeatureName)WGPUNativeFeature_StorageResourceBindingArray;
    if (wgpuAdapterHasFeature(m_Adapter, (WGPUFeatureName)WGPUNativeFeature_BufferBindingArray))
        requiredFeatures[requiredFeatureNum++] = (WGPUFeatureName)WGPUNativeFeature_BufferBindingArray;
    if (wgpuAdapterHasFeature(m_Adapter, (WGPUFeatureName)WGPUNativeFeature_StorageTextureArrayNonUniformIndexing))
        requiredFeatures[requiredFeatureNum++] = (WGPUFeatureName)WGPUNativeFeature_StorageTextureArrayNonUniformIndexing;

    bool isTimestampQuerySupported = wgpuAdapterHasFeature(m_Adapter, WGPUFeatureName_TimestampQuery) == WGPU_TRUE;
    bool isTimestampQueryInsideEncodersSupported = wgpuAdapterHasFeature(m_Adapter, (WGPUFeatureName)WGPUNativeFeature_TimestampQueryInsideEncoders) == WGPU_TRUE;
    bool isTimestampQueryInsidePassesSupported = wgpuAdapterHasFeature(m_Adapter, (WGPUFeatureName)WGPUNativeFeature_TimestampQueryInsidePasses) == WGPU_TRUE;
    if (isTimestampQuerySupported && isTimestampQueryInsideEncodersSupported && isTimestampQueryInsidePassesSupported) {
        requiredFeatures[requiredFeatureNum++] = WGPUFeatureName_TimestampQuery;
        requiredFeatures[requiredFeatureNum++] = (WGPUFeatureName)WGPUNativeFeature_TimestampQueryInsideEncoders;
        requiredFeatures[requiredFeatureNum++] = (WGPUFeatureName)WGPUNativeFeature_TimestampQueryInsidePasses;
    }

    WGPUNativeLimits adapterNativeLimits = WGPU_NATIVE_LIMITS_INIT;
    WGPULimits adapterLimits = WGPU_LIMITS_INIT;
    adapterLimits.nextInChain = &adapterNativeLimits.chain;
    if (wgpuAdapterGetLimits(m_Adapter, &adapterLimits) != WGPUStatus_Success)
        return Result::FAILURE;

    WGPUNativeLimits requiredNativeLimits = WGPU_NATIVE_LIMITS_INIT;
    requiredNativeLimits.maxBindingArrayElementsPerShaderStage = adapterNativeLimits.maxBindingArrayElementsPerShaderStage;
    requiredNativeLimits.maxBindingArraySamplerElementsPerShaderStage = adapterNativeLimits.maxBindingArraySamplerElementsPerShaderStage;

    WGPULimits requiredLimits = WGPU_LIMITS_INIT;
    requiredLimits.nextInChain = &requiredNativeLimits.chain;
    requiredLimits.maxImmediateSize = 256;

    WGPUDeviceExtras deviceExtras = {};
    deviceExtras.chain.sType = (WGPUSType)WGPUSType_DeviceExtras;

    WGPUDeviceDescriptor deviceDesc = WGPU_DEVICE_DESCRIPTOR_INIT;
    deviceDesc.nextInChain = &deviceExtras.chain;
    deviceDesc.requiredFeatureCount = requiredFeatureNum;
    deviceDesc.requiredFeatures = requiredFeatures.data();
    deviceDesc.requiredLimits = &requiredLimits;

    RequestDeviceContext deviceContext = {};
    WGPURequestDeviceCallbackInfo deviceCallbackInfo = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    deviceCallbackInfo.mode = WGPUCallbackMode_AllowProcessEvents;
    deviceCallbackInfo.callback = OnDeviceRequested;
    deviceCallbackInfo.userdata1 = &deviceContext;

    wgpuAdapterRequestDevice(m_Adapter, &deviceDesc, deviceCallbackInfo);
    WaitForAsyncRequest(m_Instance, deviceContext.done);

    if (deviceContext.status != WGPURequestDeviceStatus_Success || !deviceContext.device)
        return Result::FAILURE;

    m_Device = deviceContext.device;
    m_Queue = wgpuDeviceGetQueue(m_Device);
    m_IsSubgroupsSupported = wgpuDeviceHasFeature(m_Device, WGPUFeatureName_Subgroups) == WGPU_TRUE;
    m_IsTimestampQueryInsidePassesSupported = wgpuDeviceHasFeature(m_Device, WGPUFeatureName_TimestampQuery) == WGPU_TRUE
        && wgpuDeviceHasFeature(m_Device, (WGPUFeatureName)WGPUNativeFeature_TimestampQueryInsideEncoders) == WGPU_TRUE
        && wgpuDeviceHasFeature(m_Device, (WGPUFeatureName)WGPUNativeFeature_TimestampQueryInsidePasses) == WGPU_TRUE;

    return m_Queue ? Result::SUCCESS : Result::FAILURE;
}

HostCopyLayoutWGPU DeviceWGPU::GetHostCopyLayout(const TextureWGPU& texture, const TextureRegionDesc& region, uint64_t& offset, bool alignForBufferCopy) const {
    const TextureDesc& textureDesc = texture.GetDesc();
    const FormatProps& formatProps = GetFormatProps(textureDesc.format);

    HostCopyLayoutWGPU layout = {};
    uint32_t width = region.width == WHOLE_SIZE ? GetDimension(GraphicsAPI::WGPU, textureDesc, 0, region.mipOffset) : region.width;
    uint32_t height = region.height == WHOLE_SIZE ? GetDimension(GraphicsAPI::WGPU, textureDesc, 1, region.mipOffset) : region.height;
    layout.width = (width + formatProps.blockWidth - 1) / formatProps.blockWidth * formatProps.blockWidth;
    layout.height = (height + formatProps.blockHeight - 1) / formatProps.blockHeight * formatProps.blockHeight;
    layout.depth = textureDesc.type == TextureType::TEXTURE_3D ? (region.depth == WHOLE_SIZE ? GetDimension(GraphicsAPI::WGPU, textureDesc, 2, region.mipOffset) : region.depth) : 1;
    layout.rowNum = (layout.height + formatProps.blockHeight - 1) / formatProps.blockHeight;
    layout.rowSize = ((layout.width + formatProps.blockWidth - 1) / formatProps.blockWidth) * formatProps.stride;
    layout.rowPitch = alignForBufferCopy ? Align(layout.rowSize, 256u) : layout.rowSize;
    layout.slicePitch = uint64_t(layout.rowPitch) * layout.rowNum;

    uint64_t offsetAlignment = alignForBufferCopy ? std::lcm<uint64_t>(4, formatProps.stride) : 1;
    offset = Align(offset, offsetAlignment);
    layout.offset = offset;
    offset += layout.slicePitch * layout.depth;

    return layout;
}
