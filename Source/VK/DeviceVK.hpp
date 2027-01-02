// © 2021 NVIDIA Corporation

// Vulkan headers 1.4.370+ removed this provisional extension, but MoltenVK still exposes its original ABI
#if defined(__APPLE__) && !defined(VK_KHR_portability_subset)
#    define VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME "VK_KHR_portability_subset"
#    define VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR ((VkStructureType)1000163000)

struct VkPhysicalDevicePortabilitySubsetFeaturesKHR {
    VkStructureType sType;
    void* pNext;
    VkBool32 constantAlphaColorBlendFactors;
    VkBool32 events;
    VkBool32 imageViewFormatReinterpretation;
    VkBool32 imageViewFormatSwizzle;
    VkBool32 imageView2DOn3DImage;
    VkBool32 multisampleArrayImage;
    VkBool32 mutableComparisonSamplers;
    VkBool32 pointPolygons;
    VkBool32 samplerMipLodBias;
    VkBool32 separateStencilMaskRef;
    VkBool32 shaderSampleRateInterpolationFunctions;
    VkBool32 tessellationIsolines;
    VkBool32 tessellationPointMode;
    VkBool32 triangleFans;
    VkBool32 vertexAttributeAccessBeyondStride;
};
#endif

#ifdef VK_USE_PLATFORM_WIN32_KHR
// VK exports one NT handle per object and handle type: a repeated export returns the same handle, which the first "CloseHandle" closes
// for everyone (VUID-VkMemoryGetWin32HandleInfoKHR-handleType-00663, VUID-VkSemaphoreGetWin32HandleInfoKHR-handleType-01127).
// So the export is done once, retained until the object is destroyed, and each caller gets a duplicate it owns
static inline Result DuplicateSharedHandle(DeviceVK& device, void* exportedHandle, SharedHandle& sharedHandle) {
    HANDLE process = GetCurrentProcess();
    HANDLE handle = nullptr;

    if (!DuplicateHandle(process, (HANDLE)exportedHandle, process, &handle, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
        NRI_REPORT_ERROR(&device, "DuplicateHandle() failed, error = %u", (uint32_t)GetLastError());

        return Result::FAILURE;
    }

    sharedHandle.handle = handle;
    sharedHandle.type = SharedHandleType::OPAQUE_WIN32;

    return Result::SUCCESS;
}
#endif

constexpr bool VERBOSE = false;

static inline const char* GetDeviceLostAddressTypeName(VkDeviceFaultAddressTypeEXT type) {
    switch (type) {
        case VK_DEVICE_FAULT_ADDRESS_TYPE_NONE_EXT:
            return "None";
        case VK_DEVICE_FAULT_ADDRESS_TYPE_READ_INVALID_EXT:
            return "ReadInvalid";
        case VK_DEVICE_FAULT_ADDRESS_TYPE_WRITE_INVALID_EXT:
            return "WriteInvalid";
        case VK_DEVICE_FAULT_ADDRESS_TYPE_EXECUTE_INVALID_EXT:
            return "ExecuteInvalid";
        case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_UNKNOWN_EXT:
            return "InstructionPointerUnknown";
        case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_INVALID_EXT:
            return "InstructionPointerInvalid";
        case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_FAULT_EXT:
            return "InstructionPointerFault";
        default:
            return "Unknown";
    }
}

static inline uint32_t NextPow2(uint32_t n) {
    if (n <= 1)
        return 1;

    n--;
    n |= n >> 1;
    n |= n >> 2;
    n |= n >> 4;
    n |= n >> 8;
    n |= n >> 16;
    n++;

    return n;
}

static inline uint8_t GetMemoryTypeScore(MemoryLocation memoryLocation, VkMemoryPropertyFlags flags) {
    bool isDeviceLocal = flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    bool isHostVisible = flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    bool isHostCoherent = flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    bool isHostCached = flags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    switch (memoryLocation) {
        case MemoryLocation::DEVICE:
            return !isHostVisible;
        case MemoryLocation::DEVICE_UPLOAD:
            return isDeviceLocal * 4 + isHostCoherent * 2 + !isHostCached;
        case MemoryLocation::HOST_UPLOAD:
            return !isDeviceLocal * 4 + isHostCoherent * 2 + !isHostCached;
        case MemoryLocation::HOST_READBACK:
            // TODO: benchmark cached noncoherent memory before preferring coherent memory
            return !isDeviceLocal * 4 + isHostCached * 2 + isHostCoherent;
        default:
            return 0;
    }
}

static inline VkBufferImageCopy2 GetHostCopyBufferImageRegion(const TextureVK& texture, const TextureRegionDesc& textureRegion, const HostCopyLayoutVK& layout) {
    const TextureDesc& textureDesc = texture.GetDesc();
    const FormatProps& formatProps = GetFormatProps(textureDesc.format);

    VkBufferImageCopy2 region = {VK_STRUCTURE_TYPE_BUFFER_IMAGE_COPY_2};
    region.bufferOffset = layout.dataLayout.offset;
    region.bufferRowLength = layout.dataLayout.rowPitch / formatProps.stride * formatProps.blockWidth;
    region.bufferImageHeight = layout.rowNum * formatProps.blockHeight;
    region.imageSubresource = {GetImageAspectFlags(textureRegion.planes, textureDesc.format), textureRegion.mipOffset, textureRegion.layerOffset, 1};
    region.imageOffset = {textureRegion.x, textureRegion.y, textureRegion.z};
    region.imageExtent = {
        textureRegion.width == WHOLE_SIZE ? texture.GetSize(0, textureRegion.mipOffset) : textureRegion.width,
        textureRegion.height == WHOLE_SIZE ? texture.GetSize(1, textureRegion.mipOffset) : textureRegion.height,
        textureRegion.depth == WHOLE_SIZE ? texture.GetSize(2, textureRegion.mipOffset) : textureRegion.depth,
    };

    return region;
}

static inline VkBufferImageCopy GetLegacyBufferImageCopyRegion(const VkBufferImageCopy2& region) {
    VkBufferImageCopy legacyRegion = {};
    legacyRegion.bufferOffset = region.bufferOffset;
    legacyRegion.bufferRowLength = region.bufferRowLength;
    legacyRegion.bufferImageHeight = region.bufferImageHeight;
    legacyRegion.imageSubresource = region.imageSubresource;
    legacyRegion.imageOffset = region.imageOffset;
    legacyRegion.imageExtent = region.imageExtent;

    return legacyRegion;
}

static constexpr VkBufferUsageFlags GetBufferUsageFlags(const BufferDesc& bufferDesc, bool isDeviceAddressSupported) {
    VkBufferUsageFlags flags = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT; // TODO: ban "the opposite" for UPLOAD/READBACK?

    if (isDeviceAddressSupported && !IsVideoOnly(bufferDesc))
        flags |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;

    if (bufferDesc.usage & BufferUsageBits::VERTEX)
        flags |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;

    if (bufferDesc.usage & BufferUsageBits::INDEX)
        flags |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;

    if (bufferDesc.usage & BufferUsageBits::CONSTANT)
        flags |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;

    if (bufferDesc.usage & BufferUsageBits::ARGUMENT)
        flags |= VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;

    bool isSSBO = bufferDesc.structureStride != 0 || bufferDesc.byteAddress; // so called SSBO, can be R/W in shaders
    if ((bufferDesc.usage & BufferUsageBits::SCRATCH) || isSSBO)
        flags |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;

    if (bufferDesc.usage & BufferUsageBits::SHADER_BINDING_TABLE)
        flags |= VK_BUFFER_USAGE_SHADER_BINDING_TABLE_BIT_KHR;

    if (bufferDesc.usage & BufferUsageBits::ACCELERATION_STRUCTURE_STORAGE)
        flags |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR;

    if (bufferDesc.usage & BufferUsageBits::ACCELERATION_STRUCTURE_BUILD_INPUT)
        flags |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;

    if (bufferDesc.usage & BufferUsageBits::MICROMAP_STORAGE)
        flags |= VK_BUFFER_USAGE_MICROMAP_STORAGE_BIT_EXT;

    if (bufferDesc.usage & BufferUsageBits::MICROMAP_BUILD_INPUT)
        flags |= VK_BUFFER_USAGE_MICROMAP_BUILD_INPUT_READ_ONLY_BIT_EXT;

    if (bufferDesc.usage & BufferUsageBits::SHADER_RESOURCE)
        flags |= VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT;

    if (bufferDesc.usage & BufferUsageBits::SHADER_RESOURCE_STORAGE)
        flags |= VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT;

    if (bufferDesc.usage & BufferUsageBits::VIDEO_DECODE)
        flags |= VK_BUFFER_USAGE_VIDEO_DECODE_SRC_BIT_KHR;

    if (bufferDesc.usage & BufferUsageBits::VIDEO_ENCODE)
        flags |= VK_BUFFER_USAGE_VIDEO_ENCODE_DST_BIT_KHR;

    return flags;
}

static constexpr VkImageUsageFlags GetImageUsageFlags(TextureUsageBits textureUsageBits) {
    VkImageUsageFlags flags = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

    if (textureUsageBits & TextureUsageBits::SHADER_RESOURCE)
        flags |= VK_IMAGE_USAGE_SAMPLED_BIT;

    if (textureUsageBits & TextureUsageBits::SHADER_RESOURCE_STORAGE)
        flags |= VK_IMAGE_USAGE_STORAGE_BIT;

    if (textureUsageBits & TextureUsageBits::COLOR_ATTACHMENT)
        flags |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

    if (textureUsageBits & TextureUsageBits::DEPTH_STENCIL_ATTACHMENT)
        flags |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;

    if (textureUsageBits & TextureUsageBits::SHADING_RATE_ATTACHMENT)
        flags |= VK_IMAGE_USAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR;

    if (textureUsageBits & TextureUsageBits::INPUT_ATTACHMENT)
        flags |= VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT;

    if (textureUsageBits & TextureUsageBits::VIDEO_DECODE) {
        if (textureUsageBits & TextureUsageBits::VIDEO_REFERENCE_ONLY)
            flags |= VK_IMAGE_USAGE_VIDEO_DECODE_DPB_BIT_KHR;
        else if (textureUsageBits & TextureUsageBits::VIDEO_OUTPUT_ONLY)
            flags |= VK_IMAGE_USAGE_VIDEO_DECODE_DST_BIT_KHR;
        else
            flags |= VK_IMAGE_USAGE_VIDEO_DECODE_DST_BIT_KHR | VK_IMAGE_USAGE_VIDEO_DECODE_DPB_BIT_KHR;
    }

    if (textureUsageBits & TextureUsageBits::VIDEO_ENCODE) {
        if (textureUsageBits & TextureUsageBits::VIDEO_REFERENCE_ONLY)
            flags |= VK_IMAGE_USAGE_VIDEO_ENCODE_DPB_BIT_KHR;
        else if (textureUsageBits & TextureUsageBits::VIDEO_OUTPUT_ONLY)
            flags |= VK_IMAGE_USAGE_VIDEO_ENCODE_SRC_BIT_KHR;
        else
            flags |= VK_IMAGE_USAGE_VIDEO_ENCODE_SRC_BIT_KHR | VK_IMAGE_USAGE_VIDEO_ENCODE_DPB_BIT_KHR;
    }

    return flags;
}

static inline bool IsExtensionSupported(const char* ext, const Vector<VkExtensionProperties>& list) {
    for (auto& e : list) {
        if (!strcmp(ext, e.extensionName))
            return true;
    }

    return false;
}

static inline bool IsExtensionSupported(const char* ext, const Vector<const char*>& list) {
    for (auto& e : list) {
        if (!strcmp(ext, e))
            return true;
    }

    return false;
}

template <typename T>
static inline void CopyVector(Vector<T>& dst, const Vector<T>& src) {
    dst.clear();
    dst.reserve(src.size());
    dst.insert(dst.end(), src.begin(), src.end());
}

static inline void CopyRenderPassDesc(RenderPassDesc& dst, const RenderPassDesc& src) {
    CopyVector(dst.colors, src.colors);
    CopyVector(dst.colorResolves, src.colorResolves);
    CopyVector(dst.inputAttachmentIndices, src.inputAttachmentIndices);

    dst.depth = src.depth;
    dst.stencil = src.stencil;
    dst.depthResolve = src.depthResolve;
    dst.stencilResolve = src.stencilResolve;
    dst.shadingRate = src.shadingRate;
    dst.depthResolveMode = src.depthResolveMode;
    dst.stencilResolveMode = src.stencilResolveMode;
    dst.viewMask = src.viewMask;
    dst.hasDepth = src.hasDepth;
    dst.hasStencil = src.hasStencil;
    dst.hasDepthResolve = src.hasDepthResolve;
    dst.hasStencilResolve = src.hasStencilResolve;
    dst.hasShadingRate = src.hasShadingRate;
}

static inline void CopyFramebufferDesc(FramebufferDesc& dst, const FramebufferDesc& src) {
    CopyVector(dst.attachments, src.attachments);

    dst.renderPass = src.renderPass;
    dst.width = src.width;
    dst.height = src.height;
    dst.layerNum = src.layerNum;
}

static void* VKAPI_PTR vkAllocateHostMemory(void* pUserData, size_t size, size_t alignment, VkSystemAllocationScope) {
    const auto& allocationCallbacks = *(AllocationCallbacks*)pUserData;

    return allocationCallbacks.Allocate(allocationCallbacks.userArg, size, alignment);
}

static void* VKAPI_PTR vkReallocateHostMemory(void* pUserData, void* pOriginal, size_t size, size_t alignment, VkSystemAllocationScope) {
    const auto& allocationCallbacks = *(AllocationCallbacks*)pUserData;

    return allocationCallbacks.Reallocate(allocationCallbacks.userArg, pOriginal, size, alignment);
}

static void VKAPI_PTR vkFreeHostMemory(void* pUserData, void* pMemory) {
    const auto& allocationCallbacks = *(AllocationCallbacks*)pUserData;

    return allocationCallbacks.Free(allocationCallbacks.userArg, pMemory);
}

static VkBool32 VKAPI_PTR MessageCallback(VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* callbackData, void* userData) {
    DeviceVK& device = *(DeviceVK*)userData;

    { // TODO: some messages can be muted here
        uint32_t messageId = (uint32_t)callbackData->messageIdNumber;
        // Loader info message
        if (messageId == 0)
            return VK_FALSE;
        // Validation Information: [ WARNING-CreateInstance-status-message ] vkCreateInstance(): Khronos Validation Layer Active ...
        if (messageId == 601872502)
            return VK_FALSE;
        // Validation Warning: [ VALIDATION-SETTINGS ] vkCreateInstance(): DebugPrintf logs to the Information message severity, enabling Information level logging otherwise the message will not be seen
        if (messageId == 2132353751)
            return VK_FALSE;
        // Validation Warning: [ WARNING-DEBUG-PRINTF ] Internal Warning: Setting VkPhysicalDeviceVulkan12Properties::maxUpdateAfterBindDescriptorsInAllPools to 32
        if (messageId == 1985515673)
            return VK_FALSE;
        // vkGetPhysicalDeviceProperties2(): Internal Warning: Setting VkPhysicalDeviceVulkan12Properties::maxUpdateAfterBindDescriptorsInAllPools to 4194304
        if (messageId == 2264819489)
            return VK_FALSE;
    }

    Message severity = Message::INFO;
    Result result = Result::SUCCESS;
    if (messageSeverity == VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        severity = Message::ERROR;
        result = Result::FAILURE;
    } else if (messageSeverity == VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT)
        severity = Message::WARNING;

    device.ReportMessage(severity, result, __FILE__, __LINE__, "[%u] %s", callbackData->messageIdNumber, callbackData->pMessage);

    return VK_FALSE;
}

static inline uint32_t GetVideoCodecNum(VkVideoCodecOperationFlagsKHR videoCodecOperations, bool decode) {
    VkVideoCodecOperationFlagsKHR mask = decode ? VIDEO_DECODE_CODEC_OPERATION_MASK : VIDEO_ENCODE_CODEC_OPERATION_MASK;
    videoCodecOperations &= mask;

    uint32_t num = 0;
    while (videoCodecOperations) {
        num += videoCodecOperations & 1;
        videoCodecOperations >>= 1;
    }

    return num;
}

static uint32_t BuildQueueCreateInfos(const QueueFamilyDesc* queueFamilies, uint32_t queueFamilyNum, const std::array<uint32_t, (size_t)QueueType::MAX_NUM>& familyIndices,
    std::array<VkDeviceQueueCreateInfo, (size_t)QueueType::MAX_NUM>& queueCreateInfos, std::array<std::array<float, 256>, (size_t)QueueType::MAX_NUM>& queuePriorities) {
    uint32_t queueCreateInfoNum = 0;

    for (uint32_t i = 0; i < queueFamilyNum; i++) {
        const QueueFamilyDesc& queueFamily = queueFamilies[i];
        uint32_t queueFamilyIndex = familyIndices[(size_t)queueFamily.queueType];
        if (!queueFamily.queueNum || queueFamilyIndex == INVALID_FAMILY_INDEX)
            continue;

        uint32_t queueCreateInfoIndex = queueCreateInfoNum;
        for (uint32_t j = 0; j < queueCreateInfoNum; j++) {
            if (queueCreateInfos[j].queueFamilyIndex == queueFamilyIndex && queueCreateInfos[j].flags == 0) {
                queueCreateInfoIndex = j;
                break;
            }
        }

        if (queueCreateInfoIndex == queueCreateInfoNum) {
            VkDeviceQueueCreateInfo& queueCreateInfo = queueCreateInfos[queueCreateInfoNum++];
            queueCreateInfo = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
            queueCreateInfo.queueFamilyIndex = queueFamilyIndex;
            queueCreateInfo.pQueuePriorities = queuePriorities[queueCreateInfoIndex].data();
        }

        VkDeviceQueueCreateInfo& queueCreateInfo = queueCreateInfos[queueCreateInfoIndex];
        queueCreateInfo.queueCount = std::max(queueCreateInfo.queueCount, queueFamily.queueNum);
        for (uint32_t j = 0; j < queueFamily.queueNum; j++) {
            float priority = queueFamily.queuePriorities ? queueFamily.queuePriorities[j] : 0.0f;
            queuePriorities[queueCreateInfoIndex][j] = std::max(queuePriorities[queueCreateInfoIndex][j], priority);
        }
    }

    return queueCreateInfoNum;
}

static inline Lock* FindQueueLock(const std::array<Vector<QueueVK*>, (size_t)QueueType::MAX_NUM>& queueFamilies, VkQueue handle) {
    for (const auto& queueFamily : queueFamilies) {
        for (QueueVK* queue : queueFamily) {
            if ((VkQueue)*queue == handle)
                return &queue->GetLock();
        }
    }

    return nullptr;
}

static void WriteSamplers(VkWriteDescriptorSet& writeDescriptorSet, size_t& scratchOffset, uint8_t* scratch, const UpdateDescriptorRangeDesc& rangeUpdateDesc) {
    VkDescriptorImageInfo* imageInfos = (VkDescriptorImageInfo*)(scratch + scratchOffset);
    scratchOffset += rangeUpdateDesc.descriptorNum * sizeof(VkDescriptorImageInfo);

    for (uint32_t i = 0; i < rangeUpdateDesc.descriptorNum; i++) {
        const DescriptorVK& descriptorVK = *(DescriptorVK*)rangeUpdateDesc.descriptors[i];
        imageInfos[i].imageView = VK_NULL_HANDLE;
        imageInfos[i].imageLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imageInfos[i].sampler = descriptorVK.GetSampler();
    }

    writeDescriptorSet.pImageInfo = imageInfos;
}

static void WriteTextures(VkWriteDescriptorSet& writeDescriptorSet, size_t& scratchOffset, uint8_t* scratch, const UpdateDescriptorRangeDesc& rangeUpdateDesc) {
    VkDescriptorImageInfo* imageInfos = (VkDescriptorImageInfo*)(scratch + scratchOffset);
    scratchOffset += rangeUpdateDesc.descriptorNum * sizeof(VkDescriptorImageInfo);

    for (uint32_t i = 0; i < rangeUpdateDesc.descriptorNum; i++) {
        const DescriptorVK& descriptorVK = *(DescriptorVK*)rangeUpdateDesc.descriptors[i];

        imageInfos[i].imageView = descriptorVK.GetImageView();
        imageInfos[i].imageLayout = descriptorVK.GetTexViewDesc().expectedLayout;
        imageInfos[i].sampler = VK_NULL_HANDLE;
    }

    writeDescriptorSet.pImageInfo = imageInfos;
}

static void WriteBuffers(VkWriteDescriptorSet& writeDescriptorSet, size_t& scratchOffset, uint8_t* scratch, const UpdateDescriptorRangeDesc& rangeUpdateDesc) {
    VkDescriptorBufferInfo* bufferInfos = (VkDescriptorBufferInfo*)(scratch + scratchOffset);
    scratchOffset += rangeUpdateDesc.descriptorNum * sizeof(VkDescriptorBufferInfo);

    for (uint32_t i = 0; i < rangeUpdateDesc.descriptorNum; i++) {
        const DescriptorVK& descriptorVK = *(DescriptorVK*)rangeUpdateDesc.descriptors[i];
        bufferInfos[i] = descriptorVK.GetBufferInfo();
    }

    writeDescriptorSet.pBufferInfo = bufferInfos;
}

static void WriteBufferViews(VkWriteDescriptorSet& writeDescriptorSet, size_t& scratchOffset, uint8_t* scratch, const UpdateDescriptorRangeDesc& rangeUpdateDesc) {
    VkBufferView* bufferViews = (VkBufferView*)(scratch + scratchOffset);
    scratchOffset += rangeUpdateDesc.descriptorNum * sizeof(VkBufferView);

    for (uint32_t i = 0; i < rangeUpdateDesc.descriptorNum; i++) {
        const DescriptorVK& descriptorVK = *(DescriptorVK*)rangeUpdateDesc.descriptors[i];
        bufferViews[i] = descriptorVK.GetBufferView();
    }

    writeDescriptorSet.pTexelBufferView = bufferViews;
}

static void WriteAccelerationStructures(VkWriteDescriptorSet& writeDescriptorSet, size_t& scratchOffset, uint8_t* scratch, const UpdateDescriptorRangeDesc& rangeUpdateDesc) {
    VkAccelerationStructureKHR* accelerationStructures = (VkAccelerationStructureKHR*)(scratch + scratchOffset);
    scratchOffset += rangeUpdateDesc.descriptorNum * sizeof(VkAccelerationStructureKHR);

    for (uint32_t i = 0; i < rangeUpdateDesc.descriptorNum; i++) {
        const DescriptorVK& descriptorVK = *(DescriptorVK*)rangeUpdateDesc.descriptors[i];
        accelerationStructures[i] = descriptorVK.GetAccelerationStructure();
    }

    VkWriteDescriptorSetAccelerationStructureKHR* accelerationStructureInfo = (VkWriteDescriptorSetAccelerationStructureKHR*)(scratch + scratchOffset);
    scratchOffset += sizeof(VkWriteDescriptorSetAccelerationStructureKHR);

    accelerationStructureInfo->sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
    accelerationStructureInfo->pNext = nullptr;
    accelerationStructureInfo->accelerationStructureCount = rangeUpdateDesc.descriptorNum;
    accelerationStructureInfo->pAccelerationStructures = accelerationStructures;

    writeDescriptorSet.pNext = accelerationStructureInfo;
}

typedef void (*WriteDescriptorsFunc)(VkWriteDescriptorSet& writeDescriptorSet, size_t& scratchOffset, uint8_t* scratch, const UpdateDescriptorRangeDesc& rangeUpdateDesc);

constexpr std::array<WriteDescriptorsFunc, (size_t)DescriptorType::MAX_NUM> g_WriteFuncs = {
    WriteSamplers,               // SAMPLER
    nullptr,                     // MUTABLE (never used)
    WriteTextures,               // TEXTURE
    WriteTextures,               // STORAGE_TEXTURE
    WriteTextures,               // INPUT_ATTACHMENT
    WriteBufferViews,            // BUFFER
    WriteBufferViews,            // STORAGE_BUFFER
    WriteBuffers,                // CONSTANT_BUFFER
    WriteBuffers,                // STRUCTURED_BUFFER
    WriteBuffers,                // STORAGE_STRUCTURED_BUFFER
    WriteAccelerationStructures, // ACCELERATION_STRUCTURE
};
NRI_VALIDATE_ARRAY_BY_PTR(g_WriteFuncs);

DeviceVK::DeviceVK(const CallbackInterface& callbacks, const AllocationCallbacks& allocationCallbacks)
    : DeviceBase(callbacks, allocationCallbacks)
    , m_QueueFamilies{
          Vector<QueueVK*>(GetStdAllocator()),
          Vector<QueueVK*>(GetStdAllocator()),
          Vector<QueueVK*>(GetStdAllocator()),
          Vector<QueueVK*>(GetStdAllocator()),
          Vector<QueueVK*>(GetStdAllocator()),
      }
    , m_RenderPasses(GetStdAllocator())
    , m_Framebuffers(GetStdAllocator())
    , m_TransferContexts(GetStdAllocator()) {
    m_AllocationCallbacks.pUserData = (void*)&GetAllocationCallbacks();
    m_AllocationCallbacks.pfnAllocation = vkAllocateHostMemory;
    m_AllocationCallbacks.pfnReallocation = vkReallocateHostMemory;
    m_AllocationCallbacks.pfnFree = vkFreeHostMemory;

    m_Desc.graphicsAPI = GraphicsAPI::VK;
    m_Desc.nriVersion = NRI_VERSION;
}

DeviceVK::~DeviceVK() {
    if (m_DeviceLostDump.data)
        GetAllocationCallbacks().Free(GetAllocationCallbacks().userArg, (void*)m_DeviceLostDump.data);

    for (TransferContextVK* context : m_TransferContexts)
        Destroy(context);

    for (FramebufferCacheEntry& framebuffer : m_Framebuffers) {
        if (framebuffer.handle)
            m_VK.DestroyFramebuffer(m_Device, framebuffer.handle, m_AllocationCallbackPtr);
    }

    for (RenderPassCacheEntry& renderPass : m_RenderPasses)
        m_VK.DestroyRenderPass(m_Device, renderPass.handle, m_AllocationCallbackPtr);

    if (m_Vma)
        vmaDestroyAllocator(m_Vma);

    for (auto& queueFamily : m_QueueFamilies) {
        for (uint32_t i = 0; i < queueFamily.size(); i++)
            Destroy<QueueVK>(queueFamily[i]);
    }

    if (m_Messenger) {
        typedef PFN_vkDestroyDebugUtilsMessengerEXT Func;
        Func destroyCallback = (Func)m_VK.GetInstanceProcAddr(m_Instance, "vkDestroyDebugUtilsMessengerEXT");
        destroyCallback(m_Instance, m_Messenger, m_AllocationCallbackPtr);
    }

    if (m_OwnsNativeObjects) {
        if (m_Device)
            m_VK.DestroyDevice(m_Device, m_AllocationCallbackPtr);

        if (m_Instance)
            m_VK.DestroyInstance(m_Instance, m_AllocationCallbackPtr);
    }

    if (m_Loader)
        UnloadSharedLibrary(*m_Loader);
}

void DeviceVK::FillCreateInfo(const BufferDesc& bufferDesc, VkBufferCreateInfo& info) const {
    info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = bufferDesc.size;
    info.usage = GetBufferUsageFlags(bufferDesc, m_IsSupported.deviceAddress);
    info.sharingMode = m_NumActiveFamilyIndices <= 1 ? VK_SHARING_MODE_EXCLUSIVE : VK_SHARING_MODE_CONCURRENT;
    info.queueFamilyIndexCount = m_NumActiveFamilyIndices;
    info.pQueueFamilyIndices = m_ActiveQueueFamilyIndices.data();

    if (m_IsSupported.videoMaintenance1 && (bufferDesc.usage & (BufferUsageBits::VIDEO_DECODE | BufferUsageBits::VIDEO_ENCODE)))
        info.flags |= VK_BUFFER_CREATE_VIDEO_PROFILE_INDEPENDENT_BIT_KHR;

    if (bufferDesc.usage & BufferUsageBits::SPARSE)
        info.flags |= VK_BUFFER_CREATE_SPARSE_BINDING_BIT | VK_BUFFER_CREATE_SPARSE_RESIDENCY_BIT | VK_BUFFER_CREATE_SPARSE_ALIASED_BIT;
}

void DeviceVK::FillCreateInfo(const TextureDesc& textureDesc, VkImageCreateInfo& info) const {
    const FormatProps& formatProps = GetFormatProps(textureDesc.format);
    bool hasVideoUsage = (textureDesc.usage & (TextureUsageBits::VIDEO_DECODE | TextureUsageBits::VIDEO_ENCODE | TextureUsageBits::VIDEO_REFERENCE_ONLY)) != 0;
    VkImageCreateFlags flags = hasVideoUsage ? 0 : VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT // typeless (basic)
            | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT                                      // typeless (advanced)
            | VK_IMAGE_CREATE_ALIAS_BIT;                                              // matches https://learn.microsoft.com/en-us/windows/win32/direct3d12/memory-aliasing-and-data-inheritance#data-inheritance

    if (!hasVideoUsage && formatProps.blockWidth > 1 && (textureDesc.usage & TextureUsageBits::SHADER_RESOURCE_STORAGE))
        flags |= VK_IMAGE_CREATE_BLOCK_TEXEL_VIEW_COMPATIBLE_BIT; // format can be used to create a view with an uncompressed format (1 texel covers 1 block)

    if (textureDesc.layerNum >= 6 && textureDesc.width == textureDesc.height)
        flags |= VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT; // allow cube maps

    if (textureDesc.type == TextureType::TEXTURE_3D && m_IsSupported.imageView2DOn3D && !(textureDesc.usage & TextureUsageBits::SPARSE))
        flags |= VK_IMAGE_CREATE_2D_ARRAY_COMPATIBLE_BIT; // allow 3D demotion to a set of layers (not allowed with sparse binding) // TODO: hook up "VK_EXT_image_2d_view_of_3d"?

    if (m_Desc.tiers.sampleLocations && formatProps.isDepth)
        flags |= VK_IMAGE_CREATE_SAMPLE_LOCATIONS_COMPATIBLE_DEPTH_BIT_EXT;

    if (textureDesc.usage & TextureUsageBits::SPARSE)
        flags |= VK_IMAGE_CREATE_SPARSE_BINDING_BIT | VK_IMAGE_CREATE_SPARSE_RESIDENCY_BIT | VK_IMAGE_CREATE_SPARSE_ALIASED_BIT;

    VkImageUsageFlags usage = GetImageUsageFlags(textureDesc.usage);
    bool hasVideoDpbUsage = (usage & (VK_IMAGE_USAGE_VIDEO_DECODE_DPB_BIT_KHR | VK_IMAGE_USAGE_VIDEO_ENCODE_DPB_BIT_KHR)) != 0;
    if (hasVideoUsage && !hasVideoDpbUsage)
        flags |= VK_IMAGE_CREATE_VIDEO_PROFILE_INDEPENDENT_BIT_KHR;

    info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.flags = flags;
    info.imageType = ::GetImageType(textureDesc.type);
    info.format = ::GetVkFormat(textureDesc.format, true);
    info.extent.width = textureDesc.width;
    info.extent.height = std::max(textureDesc.height, (Dim_t)1);
    info.extent.depth = std::max(textureDesc.depth, (Dim_t)1);
    info.mipLevels = std::max(textureDesc.mipNum, (Dim_t)1);
    info.arrayLayers = std::max(textureDesc.layerNum, (Dim_t)1);
    info.samples = (VkSampleCountFlagBits)std::max(textureDesc.sampleNum, (Sample_t)1);
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = usage;
    if ((textureDesc.usage & TextureUsageBits::HOST_TRANSFER) && m_IsSupported.hostImageCopy)
        info.usage |= VK_IMAGE_USAGE_HOST_TRANSFER_BIT_EXT;
    info.sharingMode = (m_NumActiveFamilyIndices <= 1 || textureDesc.sharingMode == SharingMode::EXCLUSIVE) ? VK_SHARING_MODE_EXCLUSIVE : VK_SHARING_MODE_CONCURRENT;
    info.queueFamilyIndexCount = m_NumActiveFamilyIndices;
    info.pQueueFamilyIndices = m_ActiveQueueFamilyIndices.data();
    info.initialLayout = (IsMemoryZeroInitializationEnabled() && !(textureDesc.usage & TextureUsageBits::SPARSE)) ? VK_IMAGE_LAYOUT_ZERO_INITIALIZED_EXT : VK_IMAGE_LAYOUT_UNDEFINED; // newly bound tiles hold undefined data
}

void DeviceVK::FillCreateInfo(const SamplerDesc& samplerDesc, VkSamplerCreateInfo& info, VkSamplerReductionModeCreateInfo& reductionModeInfo, VkSamplerCustomBorderColorCreateInfoEXT& borderColorInfo) const {
    info = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    info.magFilter = GetFilter(samplerDesc.filters.mag);
    info.minFilter = GetFilter(samplerDesc.filters.min);
    info.mipmapMode = GetSamplerMipmapMode(samplerDesc.filters.mip);
    info.addressModeU = GetSamplerAddressMode(samplerDesc.addressModes.u);
    info.addressModeV = GetSamplerAddressMode(samplerDesc.addressModes.v);
    info.addressModeW = GetSamplerAddressMode(samplerDesc.addressModes.w);
    info.mipLodBias = samplerDesc.mipBias;
    info.anisotropyEnable = VkBool32(samplerDesc.anisotropy > 1.0f);
    info.maxAnisotropy = (float)samplerDesc.anisotropy;
    info.compareEnable = VkBool32(samplerDesc.compareOp != CompareOp::NONE);
    info.compareOp = GetCompareOp(samplerDesc.compareOp);
    info.minLod = samplerDesc.mipMin;
    info.maxLod = samplerDesc.mipMax;
    info.unnormalizedCoordinates = samplerDesc.unnormalizedCoordinates ? VK_TRUE : VK_FALSE;
    PNEXTCHAIN_DECLARE(info.pNext);

    reductionModeInfo = {VK_STRUCTURE_TYPE_SAMPLER_REDUCTION_MODE_CREATE_INFO};
    if (m_Desc.features.filterOpMinMax) {
        reductionModeInfo.reductionMode = GetFilterExt(samplerDesc.filters.op);

        PNEXTCHAIN_APPEND_STRUCT(reductionModeInfo);
    }

    borderColorInfo = {VK_STRUCTURE_TYPE_SAMPLER_CUSTOM_BORDER_COLOR_CREATE_INFO_EXT};
    const Color& borderColor = samplerDesc.borderColor;
    if (borderColor.ui.x == 0 && borderColor.ui.y == 0 && borderColor.ui.z == 0 && borderColor.ui.w == 0)
        info.borderColor = samplerDesc.isInteger ? VK_BORDER_COLOR_INT_TRANSPARENT_BLACK : VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    else if (samplerDesc.isInteger && borderColor.ui.x == 1 && borderColor.ui.y == 1 && borderColor.ui.z == 1 && borderColor.ui.w == 1)
        info.borderColor = VK_BORDER_COLOR_INT_OPAQUE_WHITE;
    else if (samplerDesc.isInteger && borderColor.ui.x == 0 && borderColor.ui.y == 0 && borderColor.ui.z == 0 && borderColor.ui.w == 1)
        info.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    else if (!samplerDesc.isInteger && borderColor.f.x == 1.0f && borderColor.f.y == 1.0f && borderColor.f.z == 1.0f && borderColor.f.w == 1.0f)
        info.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    else if (!samplerDesc.isInteger && borderColor.f.x == 0.0f && borderColor.f.y == 0.0f && borderColor.f.z == 0.0f && borderColor.f.w == 1.0f)
        info.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
    else if (m_IsSupported.customBorderColor) {
        info.borderColor = samplerDesc.isInteger ? VK_BORDER_COLOR_INT_CUSTOM_EXT : VK_BORDER_COLOR_FLOAT_CUSTOM_EXT;

        static_assert(sizeof(VkClearColorValue) == sizeof(samplerDesc.borderColor), "Unexpected sizeof");
        memcpy(&borderColorInfo.customBorderColor, &samplerDesc.borderColor, sizeof(borderColorInfo.customBorderColor));

        PNEXTCHAIN_APPEND_STRUCT(borderColorInfo);
    }
}

bool DeviceVK::IsSharedFenceSupported(VkSemaphoreType type) const {
    VkSemaphoreTypeCreateInfo semaphoreType = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
    semaphoreType.semaphoreType = type;

    VkPhysicalDeviceExternalSemaphoreInfo info = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO};
    info.pNext = &semaphoreType;
    info.handleType = SHARED_SEMAPHORE_HANDLE_TYPE;

    VkExternalSemaphoreProperties props = {VK_STRUCTURE_TYPE_EXTERNAL_SEMAPHORE_PROPERTIES};
    m_VK.GetPhysicalDeviceExternalSemaphoreProperties(m_PhysicalDevice, &info, &props);

    return (props.externalSemaphoreFeatures & VK_EXTERNAL_SEMAPHORE_FEATURE_EXPORTABLE_BIT) != 0;
}

void DeviceVK::AppendVideoProfileList(const TextureDesc& textureDesc, VkImageCreateInfo& info, VideoResourceProfileListVK& videoProfiles) const {
    bool isVideoDecode = (textureDesc.usage & TextureUsageBits::VIDEO_DECODE) != 0;
    bool isVideoEncode = (textureDesc.usage & TextureUsageBits::VIDEO_ENCODE) != 0;

    if (!isVideoDecode && !isVideoEncode)
        return;

    videoProfiles.Fill(isVideoDecode, isVideoEncode, textureDesc.format, textureDesc.videoCodec, textureDesc.videoAV1FilmGrain, GetVideoCodecOperations(isVideoDecode, isVideoEncode));

    if (videoProfiles.list.profileCount) {
        videoProfiles.list.pNext = info.pNext;
        info.pNext = &videoProfiles.list;
    }
}

void DeviceVK::GetMemoryDesc2(const BufferDesc& bufferDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) const {
    VkBufferCreateInfo createInfo = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    FillCreateInfo(bufferDesc, createInfo);

    VkMemoryDedicatedRequirements dedicatedRequirements = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS};
    const auto& vk = GetDispatchTable();

    VkMemoryRequirements2 requirements = {VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2};
    requirements.pNext = &dedicatedRequirements;

    VkDeviceBufferMemoryRequirements bufferMemoryRequirements = {VK_STRUCTURE_TYPE_DEVICE_BUFFER_MEMORY_REQUIREMENTS};
    bufferMemoryRequirements.pCreateInfo = &createInfo;

    vk.GetDeviceBufferMemoryRequirements(m_Device, &bufferMemoryRequirements, &requirements);

    if (bufferDesc.usage & BufferUsageBits::SCRATCH) {
        VkDeviceSize scratchBufferOffset = m_Desc.memoryAlignment.scratchBufferOffset;
        requirements.memoryRequirements.alignment = std::max(requirements.memoryRequirements.alignment, scratchBufferOffset);
    }

    memoryDesc = {};
    GetMemoryDesc(memoryLocation, requirements.memoryRequirements, dedicatedRequirements, memoryDesc);
}

void DeviceVK::GetMemoryDesc2(const TextureDesc& textureDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) const {
    VkImageCreateInfo createInfo = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    FillCreateInfo(textureDesc, createInfo);

    VkMemoryDedicatedRequirements dedicatedRequirements = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS};

    VkMemoryRequirements2 requirements = {VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2};
    requirements.pNext = &dedicatedRequirements;

    VideoResourceProfileListVK videoProfiles = {};
    AppendVideoProfileList(textureDesc, createInfo, videoProfiles);

    VkDeviceImageMemoryRequirements imageMemoryRequirements = {VK_STRUCTURE_TYPE_DEVICE_IMAGE_MEMORY_REQUIREMENTS};
    imageMemoryRequirements.pCreateInfo = &createInfo;

    const auto& vk = GetDispatchTable();
    vk.GetDeviceImageMemoryRequirements(m_Device, &imageMemoryRequirements, &requirements);

    memoryDesc = {};
    GetMemoryDesc(memoryLocation, requirements.memoryRequirements, dedicatedRequirements, memoryDesc);
}

void DeviceVK::GetMemoryDesc2(const AccelerationStructureDesc& accelerationStructureDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    VkAccelerationStructureBuildSizesInfoKHR sizesInfo = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
    GetAccelerationStructureBuildSizesInfo(accelerationStructureDesc, sizesInfo);

    BufferDesc bufferDesc = {};
    bufferDesc.size = sizesInfo.accelerationStructureSize;
    bufferDesc.usage = BufferUsageBits::ACCELERATION_STRUCTURE_STORAGE;

    GetMemoryDesc2(bufferDesc, memoryLocation, memoryDesc);
}

void DeviceVK::GetMemoryDesc2(const MicromapDesc& micromapDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    VkMicromapBuildSizesInfoEXT sizesInfo = {VK_STRUCTURE_TYPE_MICROMAP_BUILD_SIZES_INFO_EXT};
    GetMicromapBuildSizesInfo(micromapDesc, sizesInfo);

    BufferDesc bufferDesc = {};
    bufferDesc.size = sizesInfo.micromapSize;
    bufferDesc.usage = BufferUsageBits::ACCELERATION_STRUCTURE_STORAGE;

    GetMemoryDesc2(bufferDesc, memoryLocation, memoryDesc);
}

bool DeviceVK::GetMemoryDesc(MemoryLocation memoryLocation, const VkMemoryRequirements& memoryRequirements, const VkMemoryDedicatedRequirements& memoryDedicatedRequirements, MemoryDesc& memoryDesc) const {
    memoryDesc = {};

    VkMemoryPropertyFlags requiredFlags = memoryLocation == MemoryLocation::DEVICE ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT : VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    uint32_t memoryTypeIndex = UINT32_MAX;
    uint8_t bestScore = 0;
    for (uint32_t i = 0; i < m_MemoryProps.memoryTypeCount; i++) {
        if (!(memoryRequirements.memoryTypeBits & (1u << i)))
            continue;

        VkMemoryPropertyFlags flags = m_MemoryProps.memoryTypes[i].propertyFlags;
        if ((flags & requiredFlags) != requiredFlags)
            continue;

        // These memory features are not enabled by NRI
        if (flags & (VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD | VK_MEMORY_PROPERTY_PROTECTED_BIT))
            continue;

        uint8_t score = GetMemoryTypeScore(memoryLocation, flags);
        if (memoryTypeIndex == UINT32_MAX || score > bestScore) {
            memoryTypeIndex = i;
            bestScore = score;
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        NRI_CHECK(false, "Can't find suitable memory type");

        return false;
    }

    MemoryTypeInfo memoryTypeInfo = {};
    memoryTypeInfo.index = (MemoryTypeIndex)memoryTypeIndex;
    memoryTypeInfo.location = memoryLocation;

    // "prefersDedicatedAllocation" seems to be "too soft" making more allocations "dedicated", "requiresDedicatedAllocation" better matches D3D12
    memoryTypeInfo.mustBeDedicated = memoryDedicatedRequirements.requiresDedicatedAllocation;

    memoryDesc.size = memoryRequirements.size;
    memoryDesc.alignment = (uint32_t)memoryRequirements.alignment;
    memoryDesc.type = Pack(memoryTypeInfo);
    memoryDesc.mustBeDedicated = memoryTypeInfo.mustBeDedicated;

    return true;
}

bool DeviceVK::GetMemoryTypeByIndex(uint32_t index, MemoryTypeInfo& memoryTypeInfo) const {
    if (index >= m_MemoryProps.memoryTypeCount)
        return false;

    const VkMemoryType& memoryType = m_MemoryProps.memoryTypes[index];
    bool isHostVisible = memoryType.propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    bool isDevice = memoryType.propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

    memoryTypeInfo.index = (MemoryTypeIndex)index;
    if (isDevice)
        memoryTypeInfo.location = isHostVisible ? MemoryLocation::DEVICE_UPLOAD : MemoryLocation::DEVICE;
    else
        memoryTypeInfo.location = MemoryLocation::HOST_UPLOAD;

    return true;
}

void DeviceVK::GetAccelerationStructureBuildSizesInfo(const AccelerationStructureDesc& accelerationStructureDesc, VkAccelerationStructureBuildSizesInfoKHR& sizesInfo) {
    // Allocate scratch
    uint32_t geometryNum = 0;
    uint32_t micromapNum = 0;

    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL) {
        geometryNum = accelerationStructureDesc.geometryOrInstanceNum;

        for (uint32_t i = 0; i < geometryNum; i++) {
            const BottomLevelGeometryDesc& geometryDesc = accelerationStructureDesc.geometries[i];
            if (geometryDesc.type == BottomLevelGeometryType::TRIANGLES && geometryDesc.triangles.micromap)
                micromapNum++;
        }
    } else
        geometryNum = 1;

    Scratch<uint32_t> primitiveNums = NRI_ALLOCATE_SCRATCH(*this, uint32_t, geometryNum);
    Scratch<VkAccelerationStructureGeometryKHR> geometries = NRI_ALLOCATE_SCRATCH(*this, VkAccelerationStructureGeometryKHR, geometryNum);
    Scratch<VkAccelerationStructureTrianglesOpacityMicromapEXT> trianglesMicromaps = NRI_ALLOCATE_SCRATCH(*this, VkAccelerationStructureTrianglesOpacityMicromapEXT, micromapNum);

    // Convert geometries
    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL) {
        micromapNum = ConvertBottomLevelGeometries(nullptr, geometries, trianglesMicromaps, accelerationStructureDesc.geometries, geometryNum);

        for (uint32_t i = 0; i < geometryNum; i++) {
            const BottomLevelGeometryDesc& in = accelerationStructureDesc.geometries[i];
            if (in.type == BottomLevelGeometryType::TRIANGLES) {
                uint32_t triangleNum = (in.triangles.indexNum ? in.triangles.indexNum : in.triangles.vertexNum) / 3;
                primitiveNums[i] = triangleNum;
            } else if (in.type == BottomLevelGeometryType::AABBS)
                primitiveNums[i] = in.aabbs.num;
        }
    } else {
        geometries[0] = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        geometries[0].geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
        geometries[0].geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;

        primitiveNums[0] = accelerationStructureDesc.geometryOrInstanceNum;
    }

    // Get sizes
    VkAccelerationStructureBuildGeometryInfoKHR buildInfo = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
    buildInfo.type = GetAccelerationStructureType(accelerationStructureDesc.type);
    buildInfo.flags = GetBuildAccelerationStructureFlags(accelerationStructureDesc.flags);
    buildInfo.geometryCount = geometryNum;
    buildInfo.pGeometries = geometries;

    const auto& vk = GetDispatchTable();
    vk.GetAccelerationStructureBuildSizesKHR(m_Device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &buildInfo, primitiveNums, &sizesInfo);
}

void DeviceVK::GetMicromapBuildSizesInfo(const MicromapDesc& micromapDesc, VkMicromapBuildSizesInfoEXT& sizesInfo) {
    static_assert((uint32_t)MicromapFormat::OPACITY_2_STATE == VK_OPACITY_MICROMAP_FORMAT_2_STATE_EXT, "Format doesn't match");
    static_assert((uint32_t)MicromapFormat::OPACITY_4_STATE == VK_OPACITY_MICROMAP_FORMAT_4_STATE_EXT, "Format doesn't match");

    Scratch<VkMicromapUsageEXT> usages = NRI_ALLOCATE_SCRATCH(*this, VkMicromapUsageEXT, micromapDesc.usageNum);
    for (uint32_t i = 0; i < micromapDesc.usageNum; i++) {
        const MicromapUsageDesc& in = micromapDesc.usages[i];

        VkMicromapUsageEXT& out = usages[i];
        out = {};
        out.count = in.triangleNum;
        out.subdivisionLevel = in.subdivisionLevel;
        out.format = (VkOpacityMicromapFormatEXT)in.format;
    }

    VkMicromapBuildInfoEXT buildInfo = {VK_STRUCTURE_TYPE_MICROMAP_BUILD_INFO_EXT};
    buildInfo.type = VK_MICROMAP_TYPE_OPACITY_MICROMAP_EXT;
    buildInfo.flags = GetBuildMicromapFlags(micromapDesc.flags);
    buildInfo.usageCountsCount = micromapDesc.usageNum;
    buildInfo.pUsageCounts = usages;

    const auto& vk = GetDispatchTable();
    vk.GetMicromapBuildSizesEXT(m_Device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &buildInfo, &sizesInfo);
}

void DeviceVK::SetDebugNameToTrivialObject(VkObjectType objectType, uint64_t handle, const char* name) {
    if (!m_VK.SetDebugUtilsObjectNameEXT || !handle)
        return;

    VkDebugUtilsObjectNameInfoEXT objectNameInfo = {VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT, nullptr, objectType, (uint64_t)handle, name};
    VkResult vkResult = m_VK.SetDebugUtilsObjectNameEXT(m_Device, &objectNameInfo);
    NRI_RETURN_VOID_ON_BAD_VKRESULT(this, vkResult, "vkSetDebugUtilsObjectNameEXT");
}

NRI_INLINE void DeviceVK::DestroyFramebuffers(VkImageView imageView) {
    ExclusiveScope lock(m_Lock);

    const auto& vk = GetDispatchTable();
    for (size_t i = 0; i < m_Framebuffers.size(); i++) {
        FramebufferCacheEntry& entry = m_Framebuffers[i];
        if (!entry.handle)
            continue;

        bool found = false;

        for (VkImageView attachment : entry.desc.attachments) {
            if (attachment == imageView) {
                found = true;
                break;
            }
        }

        if (found) {
            vk.DestroyFramebuffer(m_Device, entry.handle, m_AllocationCallbackPtr);
            entry.handle = VK_NULL_HANDLE;
            entry.desc.attachments.clear();
        }
    }
}

Result DeviceVK::Create(const DeviceCreationDesc& desc, const DeviceCreationVKDesc& descVK) {
    bool isWrapper = descVK.vkDevice != nullptr;
    m_OwnsNativeObjects = !isWrapper;
    m_BindingOffsets = desc.vkBindingOffsets;

    if (!isWrapper && !GetAllocationCallbacks().disable3rdPartyAllocationCallbacks)
        m_AllocationCallbackPtr = &m_AllocationCallbacks;

    // Get adapter description as early as possible for meaningful error reporting
    m_Desc.adapterDesc = *desc.adapterDesc;

    { // Loader
        const char* loaderPath = descVK.libraryPath ? descVK.libraryPath : NRI_VULKAN_LOADER_NAME;
        m_Loader = LoadSharedLibrary(loaderPath);
        if (!m_Loader) {
            NRI_REPORT_ERROR(this, "Failed to load Vulkan loader: '%s'", loaderPath);
            return Result::UNSUPPORTED;
        }
    }

    { // Create instance
        // Temporary Vectors are acceptable during one-time device initialization
        Vector<const char*> desiredInstanceExts(GetStdAllocator());
        for (uint32_t i = 0; i < desc.vkExtensions.instanceExtensionNum; i++)
            desiredInstanceExts.push_back(desc.vkExtensions.instanceExtensions[i]);

        Result res = ResolvePreInstanceDispatchTable();
        if (res != Result::SUCCESS)
            return res;

        m_Instance = (VkInstance)descVK.vkInstance;

        if (!isWrapper) {
            ProcessInstanceExtensions(desiredInstanceExts);

            res = CreateInstance(desc.enableGraphicsAPIValidation, desc.enableVKSynchronizationValidation, desiredInstanceExts, desc.vkInstanceCreateInfoNext);
            if (res != Result::SUCCESS)
                return res;
        }

        res = ResolveInstanceDispatchTable(desiredInstanceExts);
        if (res != Result::SUCCESS)
            return res;
    }

    { // Physical device
        m_MinorVersion = descVK.minorVersion;
        m_PhysicalDevice = (VkPhysicalDevice)descVK.vkPhysicalDevice;

        if (!isWrapper) {
            // Physical devices, not groups: a device is created on one physical device, and some overlay layers (RTSS) know only physical devices returned by "vkEnumeratePhysicalDevices"
            uint32_t physicalDeviceNum = 0;
            VkResult vkResult = m_VK.EnumeratePhysicalDevices(m_Instance, &physicalDeviceNum, nullptr);
            NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vkEnumeratePhysicalDevices");

            Scratch<VkPhysicalDevice> physicalDevices = NRI_ALLOCATE_SCRATCH(*this, VkPhysicalDevice, physicalDeviceNum);
            vkResult = m_VK.EnumeratePhysicalDevices(m_Instance, &physicalDeviceNum, physicalDevices);
            NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vkEnumeratePhysicalDevices");

            uint32_t i = 0;
            for (i = 0; i < physicalDeviceNum; i++) {
                VkPhysicalDeviceProperties2 props = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};

                VkPhysicalDeviceIDProperties idProps = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
                props.pNext = &idProps;

                m_VK.GetPhysicalDeviceProperties2(physicalDevices[i], &props);

                uint32_t majorVersion = VK_API_VERSION_MAJOR(props.properties.apiVersion);
                m_MinorVersion = std::min(VK_API_VERSION_MINOR(props.properties.apiVersion), VK_API_VERSION_MINOR(m_InstanceVersion));

                bool isSupported = (majorVersion * 10 + m_MinorVersion) >= 12;
                if (desc.adapterDesc) {
                    Uid_t uid = ConstructUid(idProps.deviceLUID, idProps.deviceUUID, idProps.deviceLUIDValid);
                    if (CompareUid(uid, desc.adapterDesc->uid)) {
                        NRI_RETURN_ON_FAILURE(this, isSupported, Result::UNSUPPORTED, "Can't create a device: the specified physical device does not support Vulkan 1.2+!");
                        break;
                    }
                } else if (isSupported)
                    break;
            }

            NRI_RETURN_ON_FAILURE(this, i != physicalDeviceNum, Result::INVALID_ARGUMENT, "Can't create a device: physical device not found");

            m_PhysicalDevice = physicalDevices[i];
        }
    }

    // Queue family properties
    uint32_t familyNum = 0;
    m_VK.GetPhysicalDeviceQueueFamilyProperties2(m_PhysicalDevice, &familyNum, nullptr);

    Scratch<VkQueueFamilyProperties2> familyProps2 = NRI_ALLOCATE_SCRATCH(*this, VkQueueFamilyProperties2, familyNum);
    Scratch<VkQueueFamilyVideoPropertiesKHR> familyVideoProps = NRI_ALLOCATE_SCRATCH(*this, VkQueueFamilyVideoPropertiesKHR, familyNum);
    for (uint32_t i = 0; i < familyNum; i++) {
        familyProps2[i] = {VK_STRUCTURE_TYPE_QUEUE_FAMILY_PROPERTIES_2};
        familyVideoProps[i] = {VK_STRUCTURE_TYPE_QUEUE_FAMILY_VIDEO_PROPERTIES_KHR};
        familyProps2[i].pNext = &familyVideoProps[i];
    }

    m_VK.GetPhysicalDeviceQueueFamilyProperties2(m_PhysicalDevice, &familyNum, familyProps2);

    // Track which queue families can bind sparse memory
    for (uint32_t i = 0; i < familyNum && i < 64; i++) {
        if (familyProps2[i].queueFamilyProperties.queueFlags & VK_QUEUE_SPARSE_BINDING_BIT)
            m_SparseBindingFamilyMask |= 1ull << i;
    }

    // Queue family indices
    std::array<uint32_t, (size_t)QueueType::MAX_NUM> queueFamilyIndices = {};
    queueFamilyIndices.fill(INVALID_FAMILY_INDEX);

    if (isWrapper) {
        for (uint32_t i = 0; i < descVK.queueFamilyNum; i++) {
            const QueueFamilyVKDesc& queueFamilyVKDesc = descVK.queueFamilies[i];
            queueFamilyIndices[(size_t)queueFamilyVKDesc.queueType] = queueFamilyVKDesc.familyIndex;

            if (queueFamilyVKDesc.queueType == QueueType::VIDEO_DECODE && queueFamilyVKDesc.queueNum)
                m_VideoCodecOperations[(size_t)QueueType::VIDEO_DECODE] = familyVideoProps[queueFamilyVKDesc.familyIndex].videoCodecOperations & VIDEO_DECODE_CODEC_OPERATION_MASK;
            else if (queueFamilyVKDesc.queueType == QueueType::VIDEO_ENCODE && queueFamilyVKDesc.queueNum)
                m_VideoCodecOperations[(size_t)QueueType::VIDEO_ENCODE] = familyVideoProps[queueFamilyVKDesc.familyIndex].videoCodecOperations & VIDEO_ENCODE_CODEC_OPERATION_MASK;
        }
    } else {
        std::array<uint32_t, (size_t)QueueType::MAX_NUM> scores = {};
        for (uint32_t i = 0; i < familyNum; i++) {
            const VkQueueFamilyProperties& familyProps = familyProps2[i].queueFamilyProperties;
            VkVideoCodecOperationFlagsKHR videoCodecOperations = familyVideoProps[i].videoCodecOperations;

            QueueFamilyProps props = {};
            props.queueCount = familyProps.queueCount;
            props.videoDecodeCodecNum = GetVideoCodecNum(videoCodecOperations, true);
            props.videoEncodeCodecNum = GetVideoCodecNum(videoCodecOperations, false);
            props.graphics = familyProps.queueFlags & VK_QUEUE_GRAPHICS_BIT;
            props.compute = familyProps.queueFlags & VK_QUEUE_COMPUTE_BIT;
            props.copy = familyProps.queueFlags & VK_QUEUE_TRANSFER_BIT;
            props.sparse = familyProps.queueFlags & VK_QUEUE_SPARSE_BINDING_BIT;
            props.videoDecode = (familyProps.queueFlags & VK_QUEUE_VIDEO_DECODE_BIT_KHR) && props.videoDecodeCodecNum;
            props.videoEncode = (familyProps.queueFlags & VK_QUEUE_VIDEO_ENCODE_BIT_KHR) && props.videoEncodeCodecNum;
            props.protect = familyProps.queueFlags & VK_QUEUE_PROTECTED_BIT;
            props.opticalFlow = familyProps.queueFlags & VK_QUEUE_OPTICAL_FLOW_BIT_NV;

            QueueType queueType = TrySelectPreferredQueueType(props, scores);
            while (queueType != QueueType::MAX_NUM) {
                queueFamilyIndices[(size_t)queueType] = i;

                if (queueType == QueueType::VIDEO_DECODE)
                    m_VideoCodecOperations[(size_t)QueueType::VIDEO_DECODE] = videoCodecOperations & VIDEO_DECODE_CODEC_OPERATION_MASK;
                else if (queueType == QueueType::VIDEO_ENCODE)
                    m_VideoCodecOperations[(size_t)QueueType::VIDEO_ENCODE] = videoCodecOperations & VIDEO_ENCODE_CODEC_OPERATION_MASK;

                queueType = TrySelectPreferredQueueType(props, scores);
            }
        }
    }

    { // Memory props
        VkPhysicalDeviceMemoryProperties2 memoryProps = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2};
        m_VK.GetPhysicalDeviceMemoryProperties2(m_PhysicalDevice, &memoryProps);

        m_MemoryProps = memoryProps.memoryProperties;
    }

    // Device extensions
    Vector<const char*> desiredDeviceExts(GetStdAllocator());
    for (uint32_t i = 0; i < desc.vkExtensions.deviceExtensionNum; i++)
        desiredDeviceExts.push_back(desc.vkExtensions.deviceExtensions[i]);

    if (!isWrapper)
        ProcessDeviceExtensions(desiredDeviceExts, desc.disableVKRayTracing, desc.deviceLostInfoLevel);

    { // Video codec operations enabled on the device
        VkVideoCodecOperationFlagsKHR enabledDecodeCodecOperations = 0;
        VkVideoCodecOperationFlagsKHR enabledEncodeCodecOperations = 0;
        bool isVideoQueueEnabled = IsExtensionSupported(VK_KHR_VIDEO_QUEUE_EXTENSION_NAME, desiredDeviceExts);
        bool isVideoDecodeQueueEnabled = isVideoQueueEnabled && IsExtensionSupported(VK_KHR_VIDEO_DECODE_QUEUE_EXTENSION_NAME, desiredDeviceExts);
        bool isVideoEncodeQueueEnabled = isVideoQueueEnabled && IsExtensionSupported(VK_KHR_VIDEO_ENCODE_QUEUE_EXTENSION_NAME, desiredDeviceExts);

        if (isVideoDecodeQueueEnabled && IsExtensionSupported(VK_KHR_VIDEO_DECODE_H264_EXTENSION_NAME, desiredDeviceExts))
            enabledDecodeCodecOperations |= VK_VIDEO_CODEC_OPERATION_DECODE_H264_BIT_KHR;

        if (isVideoDecodeQueueEnabled && IsExtensionSupported(VK_KHR_VIDEO_DECODE_H265_EXTENSION_NAME, desiredDeviceExts))
            enabledDecodeCodecOperations |= VK_VIDEO_CODEC_OPERATION_DECODE_H265_BIT_KHR;

        if (isVideoDecodeQueueEnabled && IsExtensionSupported(VK_KHR_VIDEO_DECODE_AV1_EXTENSION_NAME, desiredDeviceExts))
            enabledDecodeCodecOperations |= VK_VIDEO_CODEC_OPERATION_DECODE_AV1_BIT_KHR;

        if (isVideoEncodeQueueEnabled && IsExtensionSupported(VK_KHR_VIDEO_ENCODE_H264_EXTENSION_NAME, desiredDeviceExts))
            enabledEncodeCodecOperations |= VK_VIDEO_CODEC_OPERATION_ENCODE_H264_BIT_KHR;

        if (isVideoEncodeQueueEnabled && IsExtensionSupported(VK_KHR_VIDEO_ENCODE_H265_EXTENSION_NAME, desiredDeviceExts))
            enabledEncodeCodecOperations |= VK_VIDEO_CODEC_OPERATION_ENCODE_H265_BIT_KHR;

        if (isVideoEncodeQueueEnabled && IsExtensionSupported(VK_KHR_VIDEO_ENCODE_AV1_EXTENSION_NAME, desiredDeviceExts))
            enabledEncodeCodecOperations |= VK_VIDEO_CODEC_OPERATION_ENCODE_AV1_BIT_KHR;

        m_VideoCodecOperations[(size_t)QueueType::VIDEO_DECODE] &= enabledDecodeCodecOperations;
        m_VideoCodecOperations[(size_t)QueueType::VIDEO_ENCODE] &= enabledEncodeCodecOperations;
    }

    NRI_REPORT_INFO(this, "Using Vulkan v1.%u (%u device extensions initialized)", m_MinorVersion, (uint32_t)desiredDeviceExts.size());

    // Device features
    VkPhysicalDeviceFeatures2 features = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    PNEXTCHAIN_DECLARE(features.pNext);

    VkPhysicalDeviceVulkan11Features features11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    PNEXTCHAIN_APPEND_STRUCT(features11);

    VkPhysicalDeviceVulkan12Features features12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    PNEXTCHAIN_APPEND_STRUCT(features12);

    VkPhysicalDeviceVulkan13Features features13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    if (m_MinorVersion >= 3)
        PNEXTCHAIN_APPEND_STRUCT(features13);

    VkPhysicalDeviceVulkan14Features features14 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES};
    if (m_MinorVersion >= 4)
        PNEXTCHAIN_APPEND_STRUCT(features14);

    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 3, KHR, DynamicRendering, DYNAMIC_RENDERING);
    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 3, KHR, Maintenance4, MAINTENANCE_4);
    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 3, KHR, Synchronization2, SYNCHRONIZATION_2);
    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 3, KHR, ShaderIntegerDotProduct, SHADER_INTEGER_DOT_PRODUCT);
    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 3, EXT, ExtendedDynamicState, EXTENDED_DYNAMIC_STATE);
    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 3, EXT, ImageRobustness, IMAGE_ROBUSTNESS);
    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 3, EXT, SubgroupSizeControl, SUBGROUP_SIZE_CONTROL);
    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 3, EXT, PipelineCreationCacheControl, PIPELINE_CREATION_CACHE_CONTROL);

    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 4, KHR, LineRasterization, LINE_RASTERIZATION);
    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 4, KHR, Maintenance5, MAINTENANCE_5);
    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 4, KHR, VertexAttributeDivisor, VERTEX_ATTRIBUTE_DIVISOR);
    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 4, KHR, Maintenance6, MAINTENANCE_6);
    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 4, EXT, PipelineRobustness, PIPELINE_ROBUSTNESS);
    PNEXTCHAIN_APPEND_FEATURES(m_MinorVersion < 4, EXT, HostImageCopy, HOST_IMAGE_COPY);

    PNEXTCHAIN_APPEND_FEATURES(true, KHR, AccelerationStructure, ACCELERATION_STRUCTURE);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, ComputeShaderDerivatives, COMPUTE_SHADER_DERIVATIVES);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, FragmentShaderBarycentric, FRAGMENT_SHADER_BARYCENTRIC);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, FragmentShadingRate, FRAGMENT_SHADING_RATE);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, Maintenance7, MAINTENANCE_7);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, Maintenance8, MAINTENANCE_8);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, Maintenance9, MAINTENANCE_9);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, Maintenance10, MAINTENANCE_10);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, PresentId2, PRESENT_ID_2);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, PresentWait2, PRESENT_WAIT_2);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, RayQuery, RAY_QUERY);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, RayTracingMaintenance1, RAY_TRACING_MAINTENANCE_1);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, RayTracingPipeline, RAY_TRACING_PIPELINE);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, RayTracingPositionFetch, RAY_TRACING_POSITION_FETCH);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, ShaderClock, SHADER_CLOCK);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, ShaderUntypedPointers, SHADER_UNTYPED_POINTERS);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, DynamicRenderingLocalRead, DYNAMIC_RENDERING_LOCAL_READ);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, UnifiedImageLayouts, UNIFIED_IMAGE_LAYOUTS);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, VideoEncodeAV1, VIDEO_ENCODE_AV1);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, VideoMaintenance1, VIDEO_MAINTENANCE_1);
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, VideoMaintenance2, VIDEO_MAINTENANCE_2);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, CustomBorderColor, CUSTOM_BORDER_COLOR);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, DescriptorHeap, DESCRIPTOR_HEAP);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, FragmentShaderInterlock, FRAGMENT_SHADER_INTERLOCK);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, ImageSlicedViewOf3D, IMAGE_SLICED_VIEW_OF_3D);
#if NRI_ENABLE_LOADER_EXTENSION
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, MemoryDecompression, MEMORY_DECOMPRESSION);
#endif
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, MemoryPriority, MEMORY_PRIORITY);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, MeshShader, MESH_SHADER);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, OpacityMicromap, OPACITY_MICROMAP);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, RayTracingInvocationReorder, RAY_TRACING_INVOCATION_REORDER);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, PresentModeFifoLatestReady, PRESENT_MODE_FIFO_LATEST_READY);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, PresentTiming, PRESENT_TIMING);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, Robustness2, ROBUSTNESS_2);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, ShaderAtomicFloat, SHADER_ATOMIC_FLOAT);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, ShaderAtomicFloat2, SHADER_ATOMIC_FLOAT_2);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, SwapchainMaintenance1, SWAPCHAIN_MAINTENANCE_1);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, ZeroInitializeDeviceMemory, ZERO_INITIALIZE_DEVICE_MEMORY);
    PNEXTCHAIN_APPEND_FEATURES(true, EXT, MutableDescriptorType, MUTABLE_DESCRIPTOR_TYPE);
    PNEXTCHAIN_APPEND_FEATURES(true, AMD, AntiLag, ANTI_LAG);

#ifdef __APPLE__
    PNEXTCHAIN_APPEND_FEATURES(true, KHR, PortabilitySubset, PORTABILITY_SUBSET);
#endif

    VkPhysicalDeviceFaultFeaturesEXT DeviceFaultFeatures = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FAULT_FEATURES_EXT};
    if (desc.deviceLostInfoLevel != DeviceLostInfoLevel::NONE && IsExtensionSupported(VK_EXT_DEVICE_FAULT_EXTENSION_NAME, desiredDeviceExts))
        PNEXTCHAIN_APPEND_STRUCT(DeviceFaultFeatures);

    bool unknownFeatures = isWrapper && descVK.unknownFeatures;

    if (unknownFeatures) {
        VkPhysicalDeviceFeatures2 coreFeatures = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        m_VK.GetPhysicalDeviceFeatures2(m_PhysicalDevice, &coreFeatures);
        features.features = coreFeatures.features;
    } else
        m_VK.GetPhysicalDeviceFeatures2(m_PhysicalDevice, &features);

    if (m_MinorVersion < 3) {
        features13.dynamicRendering = DynamicRenderingFeatures.dynamicRendering;
        features13.synchronization2 = Synchronization2Features.synchronization2;
        features13.maintenance4 = Maintenance4Features.maintenance4;
        features13.robustImageAccess = ImageRobustnessFeatures.robustImageAccess;
        features13.shaderIntegerDotProduct = ShaderIntegerDotProductFeatures.shaderIntegerDotProduct;
        features13.pipelineCreationCacheControl = PipelineCreationCacheControlFeatures.pipelineCreationCacheControl;
        features13.subgroupSizeControl = SubgroupSizeControlFeatures.subgroupSizeControl;
    }

    if (m_MinorVersion < 4) {
        features14.maintenance5 = Maintenance5Features.maintenance5;
        features14.vertexAttributeInstanceRateDivisor = VertexAttributeDivisorFeatures.vertexAttributeInstanceRateDivisor;
        features14.maintenance6 = Maintenance6Features.maintenance6;
        features14.pipelineRobustness = PipelineRobustnessFeatures.pipelineRobustness;
        features14.rectangularLines = LineRasterizationFeatures.rectangularLines;
        features14.bresenhamLines = LineRasterizationFeatures.bresenhamLines;
        features14.smoothLines = LineRasterizationFeatures.smoothLines;
        features14.stippledRectangularLines = LineRasterizationFeatures.stippledRectangularLines;
        features14.stippledBresenhamLines = LineRasterizationFeatures.stippledBresenhamLines;
        features14.stippledSmoothLines = LineRasterizationFeatures.stippledSmoothLines;
        features14.dynamicRenderingLocalRead = DynamicRenderingLocalReadFeatures.dynamicRenderingLocalRead;
        features14.hostImageCopy = HostImageCopyFeatures.hostImageCopy;
    }

    if (m_MinorVersion > 2 && !unknownFeatures)
        ExtendedDynamicStateFeatures.extendedDynamicState = true;

    m_IsSupported.maintenance4 = features13.maintenance4;
    m_IsSupported.maintenance5 = features14.maintenance5;
    m_IsSupported.maintenance6 = features14.maintenance6;
    m_IsSupported.maintenance7 = Maintenance7Features.maintenance7;
    m_IsSupported.maintenance8 = Maintenance8Features.maintenance8;
    m_IsSupported.maintenance9 = Maintenance9Features.maintenance9;
    m_IsSupported.maintenance10 = Maintenance10Features.maintenance10;
    m_IsSupported.deviceAddress = features12.bufferDeviceAddress;
    m_IsSupported.dynamicRendering = features13.dynamicRendering;
    m_IsSupported.storeOpNone = (m_MinorVersion >= 3 && !unknownFeatures)
        || IsExtensionSupported(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME, desiredDeviceExts)
        || IsExtensionSupported(VK_KHR_LOAD_STORE_OP_NONE_EXTENSION_NAME, desiredDeviceExts)
        || IsExtensionSupported(VK_EXT_LOAD_STORE_OP_NONE_EXTENSION_NAME, desiredDeviceExts);
    m_IsSupported.copyCommands2 = (m_MinorVersion > 2 && !unknownFeatures) || IsExtensionSupported(VK_KHR_COPY_COMMANDS_2_EXTENSION_NAME, desiredDeviceExts);
    m_IsSupported.synchronization2 = features13.synchronization2;
    m_IsSupported.swapChainMutableFormat = IsExtensionSupported(VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME, desiredDeviceExts);
    m_IsSupported.presentId2 = PresentId2Features.presentId2;
    m_IsSupported.memoryPriority = MemoryPriorityFeatures.memoryPriority;
    m_IsSupported.memoryBudget = IsExtensionSupported(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME, desiredDeviceExts);
    m_IsSupported.imageSlicedView = ImageSlicedViewOf3DFeatures.imageSlicedViewOf3D != 0;
    m_IsSupported.customBorderColor = CustomBorderColorFeatures.customBorderColors != 0 && CustomBorderColorFeatures.customBorderColorWithoutFormat != 0;
    m_IsSupported.robustness = features.features.robustBufferAccess != 0 && features13.robustImageAccess != 0;
    m_IsSupported.robustness2 = Robustness2Features.robustBufferAccess2 != 0 && Robustness2Features.robustImageAccess2 != 0;
    m_IsSupported.pipelineRobustness = features14.pipelineRobustness;
    m_IsSupported.swapChainMaintenance1 = SwapchainMaintenance1Features.swapchainMaintenance1;
    m_IsSupported.fifoLatestReady = PresentModeFifoLatestReadyFeatures.presentModeFifoLatestReady;
    m_IsSupported.unifiedImageLayoutsVideo = UnifiedImageLayoutsFeatures.unifiedImageLayoutsVideo;
    m_IsSupported.hostImageCopy = features14.hostImageCopy;
    m_IsSupported.deviceFault = DeviceFaultFeatures.deviceFault;
    m_IsSupported.deviceFaultVendorBinary = DeviceFaultFeatures.deviceFaultVendorBinary;
    m_IsSupported.videoMaintenance1 = VideoMaintenance1Features.videoMaintenance1;
    m_IsSupported.videoMaintenance2 = VideoMaintenance2Features.videoMaintenance2;
    m_IsSupported.videoEncodeAV1 = VideoEncodeAV1Features.videoEncodeAV1;
    m_IsSupported.descriptorHeap = DescriptorHeapFeatures.descriptorHeap && ShaderUntypedPointersFeatures.shaderUntypedPointers && features12.bufferDeviceAddress;
#ifdef __APPLE__
    m_IsSupported.imageView2DOn3D = !IsExtensionSupported(VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME, desiredDeviceExts) || PortabilitySubsetFeatures.imageView2DOn3DImage;
#else
    m_IsSupported.imageView2DOn3D = true;
#endif

    m_IsMemoryZeroInitializationEnabled = desc.enableMemoryZeroInitialization && ZeroInitializeDeviceMemoryFeatures.zeroInitializeDeviceMemory;

    // Check hard requirements
    NRI_RETURN_ON_FAILURE(this, features13.synchronization2 || unknownFeatures, Result::UNSUPPORTED, "'synchronization2' is not supported");

    // Check soft requirement
    if (!ExtendedDynamicStateFeatures.extendedDynamicState)
        NRI_REPORT_INFO(this, "'extendedDynamicState' is not supported, using static vertex input stride and fixed viewport/scissor counts");

    if (!features13.dynamicRendering)
        NRI_REPORT_INFO(this, "'dynamicRendering' is not supported, using 'render passes'");

    { // Create device
        if (isWrapper)
            m_Device = (VkDevice)descVK.vkDevice;
        else {
            // Disable undesired features
            if (desc.robustness == Robustness::DEFAULT || desc.robustness == Robustness::VK) {
                Robustness2Features.robustBufferAccess2 = 0;
                Robustness2Features.robustImageAccess2 = 0;
            } else if (desc.robustness == Robustness::OFF) {
                Robustness2Features.robustBufferAccess2 = 0;
                Robustness2Features.robustImageAccess2 = 0;
                features.features.robustBufferAccess = 0;
                features13.robustImageAccess = 0;
            }

            // Create device
            std::array<VkDeviceQueueCreateInfo, (size_t)QueueType::MAX_NUM> queueCreateInfos = {};
            std::array<std::array<float, 256>, (size_t)QueueType::MAX_NUM> queuePriorities = {};

            VkDeviceCreateInfo deviceCreateInfo = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
            deviceCreateInfo.pNext = &features;
            deviceCreateInfo.pQueueCreateInfos = queueCreateInfos.data();
            deviceCreateInfo.enabledExtensionCount = (uint32_t)desiredDeviceExts.size();
            deviceCreateInfo.ppEnabledExtensionNames = desiredDeviceExts.data();

            deviceCreateInfo.queueCreateInfoCount = BuildQueueCreateInfos(desc.queueFamilies, desc.queueFamilyNum, queueFamilyIndices, queueCreateInfos, queuePriorities);

            VkResult vkResult = m_VK.CreateDevice(m_PhysicalDevice, &deviceCreateInfo, m_AllocationCallbackPtr, &m_Device);
            NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vkCreateDevice");
        }

        Result res = ResolveDispatchTable(desiredDeviceExts);
        if (res != Result::SUCCESS)
            return res;
    }

    // Calibrated timestamps: a CPU time domain is selected from the supported ones
    if (m_VK.GetPhysicalDeviceCalibrateableTimeDomainsEXT) {
        uint32_t timeDomainNum = 0;
        m_VK.GetPhysicalDeviceCalibrateableTimeDomainsEXT(m_PhysicalDevice, &timeDomainNum, nullptr);

        Scratch<VkTimeDomainKHR> timeDomains = NRI_ALLOCATE_SCRATCH(*this, VkTimeDomainKHR, timeDomainNum);
        m_VK.GetPhysicalDeviceCalibrateableTimeDomainsEXT(m_PhysicalDevice, &timeDomainNum, timeDomains);

#if defined(_WIN32)
        constexpr std::array<VkTimeDomainKHR, 1> preferredTimeDomainsCPU = {VK_TIME_DOMAIN_QUERY_PERFORMANCE_COUNTER_KHR}; // matches D3D12
#else
        constexpr std::array<VkTimeDomainKHR, 2> preferredTimeDomainsCPU = {VK_TIME_DOMAIN_CLOCK_MONOTONIC_KHR, VK_TIME_DOMAIN_CLOCK_MONOTONIC_RAW_KHR};
#endif

        bool isDeviceTimeDomainSupported = false;
        for (uint32_t i = 0; i < timeDomainNum; i++)
            isDeviceTimeDomainSupported |= timeDomains[i] == VK_TIME_DOMAIN_DEVICE_KHR;

        for (VkTimeDomainKHR preferredTimeDomainCPU : preferredTimeDomainsCPU) {
            for (uint32_t i = 0; i < timeDomainNum && isDeviceTimeDomainSupported && m_CalibratedTimestampCPUTimeDomain == VK_TIME_DOMAIN_DEVICE_KHR; i++) {
                if (timeDomains[i] == preferredTimeDomainCPU)
                    m_CalibratedTimestampCPUTimeDomain = preferredTimeDomainCPU;
            }
        }
    }

    // Create queues
    memset(m_Desc.adapterDesc.queueNum, 0, sizeof(m_Desc.adapterDesc.queueNum)); // patch to reflect available queues

    if (isWrapper) {
        for (uint32_t i = 0; i < descVK.queueFamilyNum; i++) {
            const QueueFamilyVKDesc& queueFamilyVKDesc = descVK.queueFamilies[i];
            auto& queueFamily = m_QueueFamilies[(size_t)queueFamilyVKDesc.queueType];
            uint32_t queueFamilyIndex = queueFamilyIndices[(size_t)queueFamilyVKDesc.queueType];
            if (queueFamilyIndex != INVALID_FAMILY_INDEX) {
                for (uint32_t j = 0; j < queueFamilyVKDesc.queueNum; j++) {
                    VkDeviceQueueInfo2 queueInfo = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_INFO_2};
                    queueInfo.queueFamilyIndex = queueFamilyIndex;
                    queueInfo.queueIndex = j;

                    VkQueue handle = VK_NULL_HANDLE;
                    m_VK.GetDeviceQueue2(m_Device, &queueInfo, &handle);

                    QueueVK* queue;
                    Lock* sharedLock = FindQueueLock(m_QueueFamilies, handle);
                    Result result = CreateImplementation<QueueVK>(queue, queueFamilyVKDesc.queueType, queueFamilyVKDesc.familyIndex, handle, sharedLock);
                    if (result == Result::SUCCESS)
                        queueFamily.push_back(queue);
                }

                m_Desc.adapterDesc.queueNum[(size_t)queueFamilyVKDesc.queueType] = queueFamilyVKDesc.queueNum;
            } else
                m_Desc.adapterDesc.queueNum[(size_t)queueFamilyVKDesc.queueType] = 0;
        }
    } else {
        for (uint32_t i = 0; i < desc.queueFamilyNum; i++) {
            const QueueFamilyDesc& queueFamilyDesc = desc.queueFamilies[i];
            auto& queueFamily = m_QueueFamilies[(size_t)queueFamilyDesc.queueType];
            uint32_t queueFamilyIndex = queueFamilyIndices[(size_t)queueFamilyDesc.queueType];
            if (queueFamilyIndex != INVALID_FAMILY_INDEX) {
                for (uint32_t j = 0; j < queueFamilyDesc.queueNum; j++) {
                    VkDeviceQueueInfo2 queueInfo = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_INFO_2};
                    queueInfo.queueFamilyIndex = queueFamilyIndices[(size_t)queueFamilyDesc.queueType];
                    queueInfo.queueIndex = j;

                    VkQueue handle = VK_NULL_HANDLE;
                    m_VK.GetDeviceQueue2(m_Device, &queueInfo, &handle);

                    QueueVK* queue;
                    Lock* sharedLock = FindQueueLock(m_QueueFamilies, handle);
                    Result result = CreateImplementation<QueueVK>(queue, queueFamilyDesc.queueType, queueInfo.queueFamilyIndex, handle, sharedLock);
                    if (result == Result::SUCCESS)
                        queueFamily.push_back(queue);
                }

                m_Desc.adapterDesc.queueNum[(size_t)queueFamilyDesc.queueType] = queueFamilyDesc.queueNum;
            } else
                m_Desc.adapterDesc.queueNum[(size_t)queueFamilyDesc.queueType] = 0;
        }
    }

    { // Desc
      // Device properties
        VkPhysicalDeviceProperties2 props = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        PNEXTCHAIN_SET(props.pNext);

        VkPhysicalDeviceMaintenance3Properties propsExtra = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_3_PROPERTIES};
        PNEXTCHAIN_APPEND_STRUCT(propsExtra);

        VkPhysicalDeviceVulkan11Properties props11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_PROPERTIES};
        PNEXTCHAIN_APPEND_STRUCT(props11);

        VkPhysicalDeviceVulkan12Properties props12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES};
        PNEXTCHAIN_APPEND_STRUCT(props12);

        VkPhysicalDeviceVulkan13Properties props13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_PROPERTIES};
        if (m_MinorVersion >= 3)
            PNEXTCHAIN_APPEND_STRUCT(props13);

        VkPhysicalDeviceVulkan14Properties props14 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_PROPERTIES};
        if (m_MinorVersion >= 4)
            PNEXTCHAIN_APPEND_STRUCT(props14);

        VkPhysicalDevicePipelineRobustnessProperties propsRobustness = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_ROBUSTNESS_PROPERTIES};
        if (m_MinorVersion >= 4)
            PNEXTCHAIN_APPEND_STRUCT(propsRobustness);

        PNEXTCHAIN_APPEND_PROPS(m_MinorVersion < 3, KHR, Maintenance4, MAINTENANCE_4);
        PNEXTCHAIN_APPEND_PROPS(m_MinorVersion < 3, EXT, SubgroupSizeControl, SUBGROUP_SIZE_CONTROL);

        PNEXTCHAIN_APPEND_PROPS(m_MinorVersion < 4, KHR, PushDescriptor, PUSH_DESCRIPTOR);
        PNEXTCHAIN_APPEND_PROPS(m_MinorVersion < 4, KHR, Maintenance5, MAINTENANCE_5);
        PNEXTCHAIN_APPEND_PROPS(m_MinorVersion < 4, KHR, Maintenance6, MAINTENANCE_6);
        PNEXTCHAIN_APPEND_PROPS(m_MinorVersion < 4, KHR, VertexAttributeDivisor, VERTEX_ATTRIBUTE_DIVISOR);

        PNEXTCHAIN_APPEND_PROPS(true, KHR, AccelerationStructure, ACCELERATION_STRUCTURE);
        PNEXTCHAIN_APPEND_PROPS(true, KHR, ComputeShaderDerivatives, COMPUTE_SHADER_DERIVATIVES);
        PNEXTCHAIN_APPEND_PROPS(true, KHR, FragmentShadingRate, FRAGMENT_SHADING_RATE);
        PNEXTCHAIN_APPEND_PROPS(true, KHR, LineRasterization, LINE_RASTERIZATION);
        PNEXTCHAIN_APPEND_PROPS(true, KHR, Maintenance7, MAINTENANCE_7);
        PNEXTCHAIN_APPEND_PROPS(true, KHR, Maintenance9, MAINTENANCE_9);
        PNEXTCHAIN_APPEND_PROPS(true, KHR, Maintenance10, MAINTENANCE_10);
        PNEXTCHAIN_APPEND_PROPS(true, KHR, RayTracingPipeline, RAY_TRACING_PIPELINE);
        PNEXTCHAIN_APPEND_PROPS(true, EXT, ConservativeRasterization, CONSERVATIVE_RASTERIZATION);
        PNEXTCHAIN_APPEND_PROPS(true, EXT, DescriptorHeap, DESCRIPTOR_HEAP);
#if NRI_ENABLE_LOADER_EXTENSION
        PNEXTCHAIN_APPEND_PROPS(true, EXT, MemoryDecompression, MEMORY_DECOMPRESSION);
#endif
        PNEXTCHAIN_APPEND_PROPS(true, EXT, MeshShader, MESH_SHADER);
        PNEXTCHAIN_APPEND_PROPS(true, EXT, OpacityMicromap, OPACITY_MICROMAP);
        PNEXTCHAIN_APPEND_PROPS(true, EXT, RayTracingInvocationReorder, RAY_TRACING_INVOCATION_REORDER);
        PNEXTCHAIN_APPEND_PROPS(true, EXT, SampleLocations, SAMPLE_LOCATIONS);

        m_VK.GetPhysicalDeviceProperties2(m_PhysicalDevice, &props);

        m_DescriptorHeapProps = DescriptorHeapProps;
        m_DescriptorHeapProps.pNext = nullptr;

#if NRI_ENABLE_LOADER_EXTENSION
        bool isGDeflateSupported = MemoryDecompressionFeatures.memoryDecompression && (MemoryDecompressionProps.decompressionMethods & VK_MEMORY_DECOMPRESSION_METHOD_GDEFLATE_1_0_BIT_EXT) != 0;
        if (isGDeflateSupported && m_IsSupported.deviceAddress && m_IsSupported.maintenance5 && m_IsSupported.synchronization2)
            m_GDeflateRegionMaxNum = MemoryDecompressionProps.maxDecompressionIndirectCount;
#endif

        if (m_MinorVersion < 3) {
            props13.maxBufferSize = Maintenance4Props.maxBufferSize;
            props13.minSubgroupSize = SubgroupSizeControlProps.minSubgroupSize;
            props13.maxSubgroupSize = SubgroupSizeControlProps.maxSubgroupSize;
            props13.requiredSubgroupSizeStages = SubgroupSizeControlProps.requiredSubgroupSizeStages;
        }

        if (m_MinorVersion < 4) {
            props14.earlyFragmentMultisampleCoverageAfterSampleCounting = Maintenance5Props.earlyFragmentMultisampleCoverageAfterSampleCounting;
            props14.earlyFragmentSampleMaskTestBeforeSampleCounting = Maintenance5Props.earlyFragmentSampleMaskTestBeforeSampleCounting;
            props14.depthStencilSwizzleOneSupport = Maintenance5Props.depthStencilSwizzleOneSupport;
            props14.polygonModePointSize = Maintenance5Props.polygonModePointSize;
            props14.nonStrictSinglePixelWideLinesUseParallelogram = Maintenance5Props.nonStrictSinglePixelWideLinesUseParallelogram;
            props14.nonStrictWideLinesUseParallelogram = Maintenance5Props.nonStrictWideLinesUseParallelogram;

            props14.blockTexelViewCompatibleMultipleLayers = Maintenance6Props.blockTexelViewCompatibleMultipleLayers;
            props14.maxCombinedImageSamplerDescriptorCount = Maintenance6Props.maxCombinedImageSamplerDescriptorCount;
            props14.fragmentShadingRateClampCombinerInputs = Maintenance6Props.fragmentShadingRateClampCombinerInputs;

            props14.maxPushDescriptors = PushDescriptorProps.maxPushDescriptors;

            props14.maxVertexAttribDivisor = VertexAttributeDivisorProps.maxVertexAttribDivisor;
            props14.supportsNonZeroFirstInstance = VertexAttributeDivisorProps.supportsNonZeroFirstInstance;

            // These "local read" features were "all or nothing" before 1.4
            props14.dynamicRenderingLocalReadDepthStencilAttachments = DynamicRenderingLocalReadFeatures.dynamicRenderingLocalRead;
            props14.dynamicRenderingLocalReadMultisampledAttachments = DynamicRenderingLocalReadFeatures.dynamicRenderingLocalRead;
        }

        // Fill desc
        const VkPhysicalDeviceLimits& limits = props.properties.limits;
        m_NonCoherentAtomSize = limits.nonCoherentAtomSize;

        uint32_t queueFamilyNum = 0;
        m_VK.GetPhysicalDeviceQueueFamilyProperties2(m_PhysicalDevice, &queueFamilyNum, nullptr);

        Scratch<VkQueueFamilyProperties2> queueFamilyProps2 = NRI_ALLOCATE_SCRATCH(*this, VkQueueFamilyProperties2, queueFamilyNum);
        for (uint32_t i = 0; i < queueFamilyNum; i++)
            queueFamilyProps2[i] = {VK_STRUCTURE_TYPE_QUEUE_FAMILY_PROPERTIES_2};

        m_VK.GetPhysicalDeviceQueueFamilyProperties2(m_PhysicalDevice, &queueFamilyNum, queueFamilyProps2);

        std::array<bool, (size_t)QueueType::MAX_NUM> isTimestampSupported = {};
        for (size_t i = 0; i < isTimestampSupported.size(); i++) {
            uint32_t familyIndex = queueFamilyIndices[i];
            isTimestampSupported[i] = m_Desc.adapterDesc.queueNum[i] != 0 && familyIndex != INVALID_FAMILY_INDEX && familyIndex < queueFamilyNum && queueFamilyProps2[familyIndex].queueFamilyProperties.timestampValidBits != 0;
        }

        m_Desc.viewport.maxNum = limits.maxViewports;
        m_Desc.viewport.boundsMin = (int32_t)limits.viewportBoundsRange[0];
        m_Desc.viewport.boundsMax = (int32_t)limits.viewportBoundsRange[1];

        m_Desc.dimensions.attachmentMaxDim = (Dim_t)std::min(limits.maxFramebufferWidth, limits.maxFramebufferHeight);
        m_Desc.dimensions.attachmentLayerMaxNum = (Dim_t)limits.maxFramebufferLayers;
        m_Desc.dimensions.texture1DMaxDim = (Dim_t)limits.maxImageDimension1D;
        m_Desc.dimensions.texture2DMaxDim = (Dim_t)limits.maxImageDimension2D;
        m_Desc.dimensions.texture3DMaxDim = (Dim_t)limits.maxImageDimension3D;
        m_Desc.dimensions.textureLayerMaxNum = (Dim_t)limits.maxImageArrayLayers;
        m_Desc.dimensions.typedBufferMaxDim = limits.maxTexelBufferElements;

        m_Desc.precision.viewportBits = limits.viewportSubPixelBits;
        m_Desc.precision.subPixelBits = limits.subPixelPrecisionBits;
        m_Desc.precision.subTexelBits = limits.subTexelPrecisionBits;
        m_Desc.precision.mipmapBits = limits.mipmapPrecisionBits;

        const VkMemoryPropertyFlags neededFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        for (uint32_t i = 0; i < m_MemoryProps.memoryTypeCount; i++) {
            const VkMemoryType& memoryType = m_MemoryProps.memoryTypes[i];
            if ((memoryType.propertyFlags & neededFlags) == neededFlags)
                m_Desc.memory.deviceUploadHeapSize += m_MemoryProps.memoryHeaps[memoryType.heapIndex].size;
        }

        m_Desc.memory.allocationMaxSize = propsExtra.maxMemoryAllocationSize;
        m_Desc.memory.allocationMaxNum = limits.maxMemoryAllocationCount;
        m_Desc.memory.samplerAllocationMaxNum = limits.maxSamplerAllocationCount;
        m_Desc.memory.constantBufferMaxRange = limits.maxUniformBufferRange;
        m_Desc.memory.storageBufferMaxRange = limits.maxStorageBufferRange;
        m_Desc.memory.bufferTextureGranularity = NextPow2((uint32_t)limits.bufferImageGranularity); // there is a vendor returning "9990"!
        m_Desc.memory.bufferMaxSize = props13.maxBufferSize;

        // VUID-VkCopyBufferToImageInfo2-dstImage-07975: If "dstImage" does not have either a depth/stencil format or a multi-planar format,
        //      "bufferOffset" must be a multiple of the texel block size
        // VUID-VkCopyBufferToImageInfo2-dstImage-07978: If "dstImage" has a depth/stencil format,
        //      "bufferOffset" must be a multiple of 4
        // Least Common Multiple stride across all formats except 12-byte formats: 1, 2, 4, 8, 16
        // Per-format copy paths additionally align to the texel block size
        constexpr uint32_t leastCommonMultipleStrideAccrossAllFormats = 16;

        m_Desc.memoryAlignment.uploadBufferTextureRow = (uint32_t)limits.optimalBufferCopyRowPitchAlignment;
        m_Desc.memoryAlignment.uploadBufferTextureSlice = std::lcm((uint32_t)limits.optimalBufferCopyOffsetAlignment, leastCommonMultipleStrideAccrossAllFormats);
        m_Desc.memoryAlignment.bufferShaderResourceOffset = std::lcm((uint32_t)limits.minTexelBufferOffsetAlignment, (uint32_t)limits.minStorageBufferOffsetAlignment); // see "GetBufferUsageFlags"
        m_Desc.memoryAlignment.constantBufferOffset = (uint32_t)limits.minUniformBufferOffsetAlignment;
        m_Desc.memoryAlignment.scratchBufferOffset = AccelerationStructureProps.minAccelerationStructureScratchOffsetAlignment;
        m_Desc.memoryAlignment.shaderBindingTableOffset = RayTracingPipelineProps.shaderGroupBaseAlignment;
        m_Desc.memoryAlignment.shaderRecord = RayTracingPipelineProps.shaderGroupHandleAlignment;
        m_Desc.memoryAlignment.accelerationStructureOffset = 256; // see the spec
        m_Desc.memoryAlignment.micromapOffset = 256;              // see the spec

        { // Estimate "worst-case" alignment
            // 1. Buffers
            uint32_t alignment = m_Desc.memoryAlignment.bufferShaderResourceOffset;
            alignment = std::max(alignment, m_Desc.memoryAlignment.constantBufferOffset);
            alignment = std::max(alignment, m_Desc.memoryAlignment.scratchBufferOffset);
            alignment = std::max(alignment, m_Desc.memoryAlignment.shaderBindingTableOffset);
            alignment = std::max(alignment, m_Desc.memoryAlignment.accelerationStructureOffset);
            alignment = std::max(alignment, m_Desc.memoryAlignment.micromapOffset);

            // 2. Buffer-texture neighborhood requirement
            alignment = std::max(alignment, m_Desc.memory.bufferTextureGranularity);

            // 3. Large non-MSAA texture
            MemoryDesc memoryDesc = {};

            TextureDesc texDesc = {};
            texDesc.type = TextureType::TEXTURE_2D;
            texDesc.usage = TextureUsageBits::COLOR_ATTACHMENT;
            texDesc.format = Format::RGBA8_UNORM;
            texDesc.width = 4096;
            texDesc.height = 4096;

            TextureVK tex(*this);
            tex.Create(texDesc);
            tex.GetMemoryDesc(MemoryLocation::DEVICE, memoryDesc);

            uint32_t textureAlignment = memoryDesc.alignment;

            // 4. Large MSAA texture
            FormatSupportBits formatSupportBits = GetFormatSupport(texDesc.format);
            if (formatSupportBits & FormatSupportBits::MULTISAMPLE_4X)
                texDesc.sampleNum = 4;
            else if (formatSupportBits & FormatSupportBits::MULTISAMPLE_2X)
                texDesc.sampleNum = 2;

            TextureVK texMs(*this);
            texMs.Create(texDesc);
            texMs.GetMemoryDesc(MemoryLocation::DEVICE, memoryDesc);

            uint32_t multisampleTextureAlignment = memoryDesc.alignment;

            // Final
            m_Desc.memory.alignmentDefault = std::max(textureAlignment, alignment);
            m_Desc.memory.alignmentMultisample = std::max(multisampleTextureAlignment, alignment);
        }

        m_Desc.pipelineLayout.descriptorSetMaxNum = limits.maxBoundDescriptorSets;
        m_Desc.pipelineLayout.rootConstantMaxSize = limits.maxPushConstantsSize;
        m_Desc.pipelineLayout.rootDescriptorMaxNum = props14.maxPushDescriptors;
        m_Desc.pipelineLayout.rootSamplerMaxNum = props14.maxPushDescriptors;

        if (m_IsSupported.descriptorHeap) {
            uint64_t resourceStride = std::max(DescriptorHeapProps.imageDescriptorSize, DescriptorHeapProps.bufferDescriptorSize);
            uint64_t resourceSize = DescriptorHeapProps.maxResourceHeapSize - DescriptorHeapProps.minResourceHeapReservedRange;
            uint64_t samplerSize = DescriptorHeapProps.maxSamplerHeapSize - DescriptorHeapProps.minSamplerHeapReservedRangeWithEmbedded;
            uint64_t rootDescriptorMaxNum = DescriptorHeapProps.maxPushDataSize / sizeof(uint64_t);

            m_Desc.descriptorHeap.resourceMaxNum = (uint32_t)std::min(resourceSize / resourceStride, (uint64_t)UINT32_MAX);
            m_Desc.descriptorHeap.samplerMaxNum = (uint32_t)std::min(samplerSize / DescriptorHeapProps.samplerDescriptorSize, (uint64_t)UINT32_MAX);
            m_Desc.descriptorHeap.rootConstantMaxSize = (uint32_t)std::min(DescriptorHeapProps.maxPushDataSize, (VkDeviceSize)UINT32_MAX);
            m_Desc.descriptorHeap.rootDescriptorMaxNum = (uint32_t)std::min(rootDescriptorMaxNum, (uint64_t)UINT32_MAX);
            m_Desc.descriptorHeap.rootSamplerMaxNum = DescriptorHeapProps.maxDescriptorHeapEmbeddedSamplers;
        }

        m_Desc.descriptorSet.samplerMaxNum = limits.maxDescriptorSetSamplers;
        m_Desc.descriptorSet.constantBufferMaxNum = limits.maxDescriptorSetUniformBuffers;
        m_Desc.descriptorSet.storageBufferMaxNum = limits.maxDescriptorSetStorageBuffers;
        m_Desc.descriptorSet.textureMaxNum = limits.maxDescriptorSetSampledImages;
        m_Desc.descriptorSet.storageTextureMaxNum = limits.maxDescriptorSetStorageImages;

        m_Desc.descriptorSet.updateAfterSet.samplerMaxNum = props12.maxDescriptorSetUpdateAfterBindSamplers;
        m_Desc.descriptorSet.updateAfterSet.constantBufferMaxNum = props12.maxDescriptorSetUpdateAfterBindUniformBuffers;
        m_Desc.descriptorSet.updateAfterSet.storageBufferMaxNum = props12.maxDescriptorSetUpdateAfterBindStorageBuffers;
        m_Desc.descriptorSet.updateAfterSet.textureMaxNum = props12.maxDescriptorSetUpdateAfterBindSampledImages;
        m_Desc.descriptorSet.updateAfterSet.storageTextureMaxNum = props12.maxDescriptorSetUpdateAfterBindStorageImages;

        m_Desc.shaderStage.descriptorSamplerMaxNum = limits.maxPerStageDescriptorSamplers;
        m_Desc.shaderStage.descriptorConstantBufferMaxNum = limits.maxPerStageDescriptorUniformBuffers;
        m_Desc.shaderStage.descriptorStorageBufferMaxNum = limits.maxPerStageDescriptorStorageBuffers;
        m_Desc.shaderStage.descriptorTextureMaxNum = limits.maxPerStageDescriptorSampledImages;
        m_Desc.shaderStage.descriptorStorageTextureMaxNum = limits.maxPerStageDescriptorStorageImages;
        m_Desc.shaderStage.resourceMaxNum = limits.maxPerStageResources;

        m_Desc.shaderStage.updateAfterSet.descriptorSamplerMaxNum = props12.maxPerStageDescriptorUpdateAfterBindSamplers;
        m_Desc.shaderStage.updateAfterSet.descriptorConstantBufferMaxNum = props12.maxPerStageDescriptorUpdateAfterBindUniformBuffers;
        m_Desc.shaderStage.updateAfterSet.descriptorStorageBufferMaxNum = props12.maxPerStageDescriptorUpdateAfterBindStorageBuffers;
        m_Desc.shaderStage.updateAfterSet.descriptorTextureMaxNum = props12.maxPerStageDescriptorUpdateAfterBindSampledImages;
        m_Desc.shaderStage.updateAfterSet.descriptorStorageTextureMaxNum = props12.maxPerStageDescriptorUpdateAfterBindStorageImages;
        m_Desc.shaderStage.updateAfterSet.resourceMaxNum = props12.maxPerStageUpdateAfterBindResources;

        m_Desc.shaderStage.vertex.attributeMaxNum = limits.maxVertexInputAttributes;
        m_Desc.shaderStage.vertex.streamMaxNum = limits.maxVertexInputBindings;
        m_Desc.shaderStage.vertex.instanceStepRateMax = (features14.vertexAttributeInstanceRateDivisor && props14.supportsNonZeroFirstInstance) ? props14.maxVertexAttribDivisor : 1;
        m_Desc.shaderStage.vertex.outputComponentMaxNum = limits.maxVertexOutputComponents;

        m_Desc.shaderStage.tesselationControl.generationMaxLevel = (float)limits.maxTessellationGenerationLevel;
        m_Desc.shaderStage.tesselationControl.patchPointMaxNum = limits.maxTessellationPatchSize;
        m_Desc.shaderStage.tesselationControl.perVertexInputComponentMaxNum = limits.maxTessellationControlPerVertexInputComponents;
        m_Desc.shaderStage.tesselationControl.perVertexOutputComponentMaxNum = limits.maxTessellationControlPerVertexOutputComponents;
        m_Desc.shaderStage.tesselationControl.perPatchOutputComponentMaxNum = limits.maxTessellationControlPerPatchOutputComponents;
        m_Desc.shaderStage.tesselationControl.totalOutputComponentMaxNum = limits.maxTessellationControlTotalOutputComponents;

        m_Desc.shaderStage.tesselationEvaluation.inputComponentMaxNum = limits.maxTessellationEvaluationInputComponents;
        m_Desc.shaderStage.tesselationEvaluation.outputComponentMaxNum = limits.maxTessellationEvaluationOutputComponents;

        m_Desc.shaderStage.geometry.invocationMaxNum = limits.maxGeometryShaderInvocations;
        m_Desc.shaderStage.geometry.inputComponentMaxNum = limits.maxGeometryInputComponents;
        m_Desc.shaderStage.geometry.outputComponentMaxNum = limits.maxGeometryOutputComponents;
        m_Desc.shaderStage.geometry.outputVertexMaxNum = limits.maxGeometryOutputVertices;
        m_Desc.shaderStage.geometry.totalOutputComponentMaxNum = limits.maxGeometryTotalOutputComponents;

        m_Desc.shaderStage.fragment.inputComponentMaxNum = limits.maxFragmentInputComponents;
        m_Desc.shaderStage.fragment.attachmentMaxNum = limits.maxFragmentOutputAttachments;
        m_Desc.shaderStage.fragment.dualSourceAttachmentMaxNum = limits.maxFragmentDualSrcAttachments;

        m_Desc.shaderStage.compute.dispatchMaxDim[0] = limits.maxComputeWorkGroupCount[0];
        m_Desc.shaderStage.compute.dispatchMaxDim[1] = limits.maxComputeWorkGroupCount[1];
        m_Desc.shaderStage.compute.dispatchMaxDim[2] = limits.maxComputeWorkGroupCount[2];
        m_Desc.shaderStage.compute.workGroupInvocationMaxNum = limits.maxComputeWorkGroupInvocations;
        m_Desc.shaderStage.compute.workGroupMaxDim[0] = limits.maxComputeWorkGroupSize[0];
        m_Desc.shaderStage.compute.workGroupMaxDim[1] = limits.maxComputeWorkGroupSize[1];
        m_Desc.shaderStage.compute.workGroupMaxDim[2] = limits.maxComputeWorkGroupSize[2];
        m_Desc.shaderStage.compute.sharedMemoryMaxSize = limits.maxComputeSharedMemorySize;

        m_Desc.shaderStage.task.dispatchWorkGroupMaxNum = MeshShaderProps.maxTaskWorkGroupTotalCount;
        m_Desc.shaderStage.task.dispatchMaxDim[0] = MeshShaderProps.maxTaskWorkGroupCount[0];
        m_Desc.shaderStage.task.dispatchMaxDim[1] = MeshShaderProps.maxTaskWorkGroupCount[1];
        m_Desc.shaderStage.task.dispatchMaxDim[2] = MeshShaderProps.maxTaskWorkGroupCount[2];
        m_Desc.shaderStage.task.workGroupInvocationMaxNum = MeshShaderProps.maxTaskWorkGroupInvocations;
        m_Desc.shaderStage.task.workGroupMaxDim[0] = MeshShaderProps.maxTaskWorkGroupSize[0];
        m_Desc.shaderStage.task.workGroupMaxDim[1] = MeshShaderProps.maxTaskWorkGroupSize[1];
        m_Desc.shaderStage.task.workGroupMaxDim[2] = MeshShaderProps.maxTaskWorkGroupSize[2];
        m_Desc.shaderStage.task.sharedMemoryMaxSize = MeshShaderProps.maxTaskSharedMemorySize;
        m_Desc.shaderStage.task.payloadMaxSize = MeshShaderProps.maxTaskPayloadSize;

        m_Desc.shaderStage.mesh.dispatchWorkGroupMaxNum = MeshShaderProps.maxMeshWorkGroupTotalCount;
        m_Desc.shaderStage.mesh.dispatchMaxDim[0] = MeshShaderProps.maxMeshWorkGroupCount[0];
        m_Desc.shaderStage.mesh.dispatchMaxDim[1] = MeshShaderProps.maxMeshWorkGroupCount[1];
        m_Desc.shaderStage.mesh.dispatchMaxDim[2] = MeshShaderProps.maxMeshWorkGroupCount[2];
        m_Desc.shaderStage.mesh.workGroupInvocationMaxNum = MeshShaderProps.maxMeshWorkGroupInvocations;
        m_Desc.shaderStage.mesh.workGroupMaxDim[0] = MeshShaderProps.maxMeshWorkGroupSize[0];
        m_Desc.shaderStage.mesh.workGroupMaxDim[1] = MeshShaderProps.maxMeshWorkGroupSize[1];
        m_Desc.shaderStage.mesh.workGroupMaxDim[2] = MeshShaderProps.maxMeshWorkGroupSize[2];
        m_Desc.shaderStage.mesh.sharedMemoryMaxSize = MeshShaderProps.maxMeshSharedMemorySize;
        m_Desc.shaderStage.mesh.outputVerticesMaxNum = MeshShaderProps.maxMeshOutputVertices;
        m_Desc.shaderStage.mesh.outputPrimitiveMaxNum = MeshShaderProps.maxMeshOutputPrimitives;
        m_Desc.shaderStage.mesh.outputComponentMaxNum = MeshShaderProps.maxMeshOutputComponents;

        bool isShaderExecutionReorderingSupported = RayTracingPipelineFeatures.rayTracingPipeline && RayTracingInvocationReorderFeatures.rayTracingInvocationReorder;
        m_Desc.shaderStage.rayTracing.shaderGroupIdentifierSize = RayTracingPipelineProps.shaderGroupHandleSize;
        m_Desc.shaderStage.rayTracing.shaderRecordMaxSize = AlignDown(RayTracingPipelineProps.maxShaderGroupStride, RayTracingPipelineProps.shaderGroupHandleAlignment) - RayTracingPipelineProps.shaderGroupHandleSize;
        m_Desc.shaderStage.rayTracing.shaderBindingTableMaxStride = RayTracingPipelineProps.maxShaderGroupStride;
        m_Desc.shaderStage.rayTracing.shaderBindingTableMaxHitGroupRecordIndex = isShaderExecutionReorderingSupported ? RayTracingInvocationReorderProps.maxShaderBindingTableRecordIndex : 0;
        m_Desc.shaderStage.rayTracing.shaderBindingTableMaxMissRecordIndex = isShaderExecutionReorderingSupported ? RayTracingInvocationReorderProps.maxShaderBindingTableRecordIndex : 0;
        m_Desc.shaderStage.rayTracing.recursionMaxDepth = RayTracingPipelineProps.maxRayRecursionDepth;

        m_Desc.accelerationStructure.primitiveMaxNum = AccelerationStructureProps.maxPrimitiveCount;
        m_Desc.accelerationStructure.geometryMaxNum = AccelerationStructureProps.maxGeometryCount;
        m_Desc.accelerationStructure.instanceMaxNum = AccelerationStructureProps.maxInstanceCount;
        m_Desc.accelerationStructure.micromapSubdivisionMaxLevel = OpacityMicromapProps.maxOpacity2StateSubdivisionLevel;

        m_Desc.wave.laneMinNum = props13.minSubgroupSize;
        m_Desc.wave.laneMaxNum = props13.maxSubgroupSize;

        m_Desc.wave.derivativeOpsStages = StageBits::FRAGMENT_SHADER;
        if (ComputeShaderDerivativesFeatures.computeDerivativeGroupQuads || ComputeShaderDerivativesFeatures.computeDerivativeGroupLinear)
            m_Desc.wave.derivativeOpsStages |= StageBits::COMPUTE_SHADER;
        if (ComputeShaderDerivativesProps.meshAndTaskShaderDerivatives)
            m_Desc.wave.derivativeOpsStages |= StageBits::TASK_SHADER | StageBits::MESH_SHADER;

        if (props11.subgroupSupportedOperations & VK_SUBGROUP_FEATURE_QUAD_BIT)
            m_Desc.wave.quadOpsStages = props11.subgroupQuadOperationsInAllStages ? StageBits::ALL_SHADERS : (StageBits::FRAGMENT_SHADER | StageBits::COMPUTE_SHADER);

        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_VERTEX_BIT)
            m_Desc.wave.waveOpsStages |= StageBits::VERTEX_SHADER;
        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT)
            m_Desc.wave.waveOpsStages |= StageBits::TESS_CONTROL_SHADER;
        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT)
            m_Desc.wave.waveOpsStages |= StageBits::TESS_EVALUATION_SHADER;
        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_GEOMETRY_BIT)
            m_Desc.wave.waveOpsStages |= StageBits::GEOMETRY_SHADER;
        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_FRAGMENT_BIT)
            m_Desc.wave.waveOpsStages |= StageBits::FRAGMENT_SHADER;
        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_COMPUTE_BIT)
            m_Desc.wave.waveOpsStages |= StageBits::COMPUTE_SHADER;
        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_RAYGEN_BIT_KHR)
            m_Desc.wave.waveOpsStages |= StageBits::RAYGEN_SHADER;
        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_ANY_HIT_BIT_KHR)
            m_Desc.wave.waveOpsStages |= StageBits::ANY_HIT_SHADER;
        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR)
            m_Desc.wave.waveOpsStages |= StageBits::CLOSEST_HIT_SHADER;
        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_MISS_BIT_KHR)
            m_Desc.wave.waveOpsStages |= StageBits::MISS_SHADER;
        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_INTERSECTION_BIT_KHR)
            m_Desc.wave.waveOpsStages |= StageBits::INTERSECTION_SHADER;
        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_CALLABLE_BIT_KHR)
            m_Desc.wave.waveOpsStages |= StageBits::CALLABLE_SHADER;
        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_TASK_BIT_EXT)
            m_Desc.wave.waveOpsStages |= StageBits::TASK_SHADER;
        if (props11.subgroupSupportedStages & VK_SHADER_STAGE_MESH_BIT_EXT)
            m_Desc.wave.waveOpsStages |= StageBits::MESH_SHADER;

        m_Desc.other.timestampFrequencyHz = uint64_t(1e9 / double(limits.timestampPeriod) + 0.5);
        m_Desc.other.drawIndirectMaxNum = limits.maxDrawIndirectCount;
        m_Desc.other.samplerLodBiasMax = limits.maxSamplerLodBias;

#ifdef __APPLE__
        if (IsExtensionSupported(VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME, desiredDeviceExts) && !PortabilitySubsetFeatures.samplerMipLodBias)
            m_Desc.other.samplerLodBiasMax = 0.0f;
#endif

        m_Desc.other.samplerAnisotropyMax = limits.maxSamplerAnisotropy;
        m_Desc.other.texelOffsetMin = (int8_t)limits.minTexelOffset;
        m_Desc.other.texelOffsetMax = (uint8_t)limits.maxTexelOffset;
        m_Desc.other.texelGatherOffsetMin = (int8_t)limits.minTexelGatherOffset;
        m_Desc.other.texelGatherOffsetMax = (uint8_t)limits.maxTexelGatherOffset;
        m_Desc.other.clipDistanceMaxNum = (uint8_t)limits.maxClipDistances;
        m_Desc.other.cullDistanceMaxNum = (uint8_t)limits.maxCullDistances;
        m_Desc.other.combinedClipAndCullDistanceMaxNum = (uint8_t)limits.maxCombinedClipAndCullDistances;
        m_Desc.other.viewMaxNum = features11.multiview ? (uint8_t)props11.maxMultiviewViewCount : 1;
        m_Desc.other.shadingRateAttachmentTileSize = (uint8_t)FragmentShadingRateProps.minFragmentShadingRateAttachmentTexelSize.width;

        if (IsExtensionSupported(VK_EXT_CONSERVATIVE_RASTERIZATION_EXTENSION_NAME, desiredDeviceExts)) {
            m_Desc.tiers.conservativeRaster = 1;
            if (ConservativeRasterizationProps.primitiveOverestimationSize < 1.0f / 2.0f && ConservativeRasterizationProps.degenerateTrianglesRasterized)
                m_Desc.tiers.conservativeRaster = 2;
            if (ConservativeRasterizationProps.primitiveOverestimationSize <= 1.0 / 256.0f && ConservativeRasterizationProps.degenerateTrianglesRasterized)
                m_Desc.tiers.conservativeRaster = 3;
        }

        if (IsExtensionSupported(VK_EXT_SAMPLE_LOCATIONS_EXTENSION_NAME, desiredDeviceExts)) {
            constexpr VkSampleCountFlags allSampleCounts = VK_SAMPLE_COUNT_1_BIT | VK_SAMPLE_COUNT_2_BIT | VK_SAMPLE_COUNT_4_BIT | VK_SAMPLE_COUNT_8_BIT | VK_SAMPLE_COUNT_16_BIT;
            if (SampleLocationsProps.sampleLocationSampleCounts == allSampleCounts) // like in D3D12 spec
                m_Desc.tiers.sampleLocations = 2;
        }

        if (AccelerationStructureFeatures.accelerationStructure)
            m_Desc.tiers.rayTracing = 1;
        if (m_Desc.tiers.rayTracing == 1 && RayTracingPipelineFeatures.rayTracingPipelineTraceRaysIndirect && RayQueryFeatures.rayQuery)
            m_Desc.tiers.rayTracing = 2;
        if (m_Desc.tiers.rayTracing == 2 && OpacityMicromapFeatures.micromap)
            m_Desc.tiers.rayTracing = 3;

        if (isShaderExecutionReorderingSupported)
            m_Desc.tiers.shaderExecutionReordering = RayTracingInvocationReorderProps.rayTracingInvocationReorderReorderingHint == VK_RAY_TRACING_INVOCATION_REORDER_MODE_REORDER_EXT ? 2 : 1;

        m_Desc.tiers.shadingRate = FragmentShadingRateFeatures.pipelineFragmentShadingRate != 0 ? 1 : 0;
        if (m_Desc.tiers.shadingRate && FragmentShadingRateFeatures.primitiveFragmentShadingRate && FragmentShadingRateFeatures.attachmentFragmentShadingRate)
            m_Desc.tiers.shadingRate = 2;

        // TODO: seems to be the best match
        m_Desc.tiers.bindless = (features12.descriptorIndexing && features12.descriptorBindingVariableDescriptorCount) ? 1 : 0;
        m_Desc.tiers.resourceBinding = features12.descriptorBindingPartiallyBound ? 2 : 0;
        m_Desc.tiers.memory = 1;

        // Require standard block shapes so NRI tiles match across backends
        const VkPhysicalDeviceSparseProperties& sparseProps = props.properties.sparseProperties;

        if (!unknownFeatures
            && IsSparseBindingFamily(queueFamilyIndices[(size_t)QueueType::GRAPHICS])
            && features.features.sparseBinding
            && features.features.sparseResidencyBuffer
            && features.features.sparseResidencyImage2D
            && features.features.sparseResidencyAliased
            && sparseProps.residencyStandard2DBlockShape)
            m_Desc.tiers.sparseResources = 1;

        if ((m_Desc.tiers.sparseResources == 1) && sparseProps.residencyNonResidentStrict && features.features.shaderResourceResidency && features.features.shaderResourceMinLod)
            m_Desc.tiers.sparseResources = 2;

        if ((m_Desc.tiers.sparseResources == 2) && features.features.sparseResidencyImage3D && sparseProps.residencyStandard3DBlockShape)
            m_Desc.tiers.sparseResources = 3;

        // Probe RGBA8 for per-layer mip tails; creation checks each texture's actual layout
        if (m_Desc.tiers.sparseResources == 3) {
            TextureDesc textureDesc = {};
            textureDesc.type = TextureType::TEXTURE_2D;
            textureDesc.usage = TextureUsageBits::SPARSE | TextureUsageBits::SHADER_RESOURCE;
            textureDesc.format = Format::RGBA8_UNORM;
            textureDesc.width = 1;
            textureDesc.layerNum = 2;

            VkImageCreateInfo createInfo = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            FillCreateInfo(FixTextureDesc(textureDesc), createInfo);

            VkPhysicalDeviceSparseImageFormatInfo2 sparseInfo = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SPARSE_IMAGE_FORMAT_INFO_2};
            sparseInfo.format = createInfo.format;
            sparseInfo.type = createInfo.imageType;
            sparseInfo.samples = VK_SAMPLE_COUNT_1_BIT;
            sparseInfo.usage = createInfo.usage;
            sparseInfo.tiling = createInfo.tiling;

            VkSparseImageFormatProperties2 sparseFormatProps = {VK_STRUCTURE_TYPE_SPARSE_IMAGE_FORMAT_PROPERTIES_2};
            uint32_t sparseFormatPropNum = 0;

            if (IsSparseTextureSupported(FixTextureDesc(textureDesc))) {
                sparseFormatPropNum = 1;
                m_VK.GetPhysicalDeviceSparseImageFormatProperties2(m_PhysicalDevice, &sparseInfo, &sparseFormatPropNum, &sparseFormatProps);
            }

            if (sparseFormatPropNum && !(sparseFormatProps.properties.flags & VK_SPARSE_IMAGE_FORMAT_SINGLE_MIPTAIL_BIT))
                m_Desc.tiers.sparseResources = 4;
        }

        // Buffer blocks must divide the fixed NRI tile size
        if (m_Desc.tiers.sparseResources) {
            BufferDesc bufferDesc = {};
            bufferDesc.size = SPARSE_TILE_SIZE;
            bufferDesc.usage = BufferUsageBits::SPARSE;

            BufferVK buffer(*this);
            MemoryDesc memoryDesc = {};

            if (buffer.Create(bufferDesc) == Result::SUCCESS)
                buffer.GetMemoryDesc(MemoryLocation::DEVICE, memoryDesc);

            if (!memoryDesc.alignment || (SPARSE_TILE_SIZE % memoryDesc.alignment) != 0)
                m_Desc.tiers.sparseResources = 0;
        }

        m_Desc.features.sparseBindingOnCompute = m_Desc.tiers.sparseResources && IsSparseBindingFamily(queueFamilyIndices[(size_t)QueueType::COMPUTE]);
        m_Desc.features.sparseBindingOnCopy = m_Desc.tiers.sparseResources && IsSparseBindingFamily(queueFamilyIndices[(size_t)QueueType::COPY]);

        m_Desc.features.swapChain = IsExtensionSupported(VK_KHR_SWAPCHAIN_EXTENSION_NAME, desiredDeviceExts);
        m_Desc.features.presentFromCompute = true;
        m_Desc.features.waitableSwapChain = m_Desc.features.swapChain != 0 && PresentId2Features.presentId2 != 0 && PresentWait2Features.presentWait2 != 0;
        m_Desc.features.resizableSwapChain = m_Desc.features.swapChain != 0 && m_IsSupported.swapChainMaintenance1 != 0;
        m_Desc.features.latestReadySwapChain = m_Desc.features.swapChain != 0 && m_IsSupported.fifoLatestReady != 0;
        m_Desc.features.presentTiming = m_Desc.features.swapChain != 0
            && PresentTimingFeatures.presentTiming != 0
            && PresentId2Features.presentId2 != 0
            && IsExtensionSupported(VK_KHR_CALIBRATED_TIMESTAMPS_EXTENSION_NAME, desiredDeviceExts)
            && m_CalibratedTimestampCPUTimeDomain != VK_TIME_DOMAIN_DEVICE_KHR;
        m_Desc.features.layerBasedMultiview = features11.multiview;
        m_Desc.features.textureCompressionBC = features.features.textureCompressionBC;
        m_Desc.features.textureCompressionETC2 = features.features.textureCompressionETC2;
        m_Desc.features.textureCompressionASTC = features.features.textureCompressionASTC_LDR;
        m_Desc.features.shaderBytecodeSPIRV = true;
        m_Desc.features.occlusion = true;
        m_Desc.features.timestamp = isTimestampSupported[(size_t)QueueType::GRAPHICS] || isTimestampSupported[(size_t)QueueType::COMPUTE];
        m_Desc.features.timestampCopyQueue = isTimestampSupported[(size_t)QueueType::COPY];
        m_Desc.features.calibratedTimestamps = m_CalibratedTimestampCPUTimeDomain != VK_TIME_DOMAIN_DEVICE_KHR;
        m_Desc.features.additionalShadingRates = FragmentShadingRateProps.maxFragmentSize.height > 2 || FragmentShadingRateProps.maxFragmentSize.width > 2;
        m_Desc.features.sumShadingRateCombiner = m_Desc.tiers.shadingRate != 0;
        m_Desc.features.rectColorClears = true;
        m_Desc.features.rectDepthStencilClears = true;
        m_Desc.features.regionResolve = true;

        { // Resolve: depth-stencil formats are resolvable only with "maintenance10" (see "GetFormatSupport"), color resolve modes are fixed
            auto toResolveOpBits = [](VkResolveModeFlags modes) {
                ResolveOpBits bits = ResolveOpBits::NONE;
                if (modes & VK_RESOLVE_MODE_AVERAGE_BIT)
                    bits |= ResolveOpBits::AVERAGE;
                if (modes & VK_RESOLVE_MODE_MIN_BIT)
                    bits |= ResolveOpBits::MIN;
                if (modes & VK_RESOLVE_MODE_MAX_BIT)
                    bits |= ResolveOpBits::MAX;
                if (modes & VK_RESOLVE_MODE_SAMPLE_ZERO_BIT)
                    bits |= ResolveOpBits::SAMPLE_ZERO;

                return bits;
            };

            ResolveOpBits depthOps = m_IsSupported.maintenance10 ? toResolveOpBits(props12.supportedDepthResolveModes) : ResolveOpBits::NONE;
            ResolveOpBits stencilOps = m_IsSupported.maintenance10 ? (ResolveOpBits)(toResolveOpBits(props12.supportedStencilResolveModes) & ~ResolveOpBits::AVERAGE) : ResolveOpBits::NONE;

            // Attachments: integer color formats require "SAMPLE_ZERO", which legacy render passes can't express
            m_Desc.resolve.attachment.color = ResolveOpBits::AVERAGE;
            m_Desc.resolve.attachment.colorInteger = (m_IsSupported.maintenance10 && m_IsSupported.dynamicRendering) ? ResolveOpBits::SAMPLE_ZERO : ResolveOpBits::NONE;
            m_Desc.resolve.attachment.depth = depthOps;
            m_Desc.resolve.attachment.stencil = stencilOps;

            // "CmdResolveTexture": resolve modes require "vkCmdResolveImage2" ("copyCommands2") and "maintenance10"
            bool isModeSupported = m_IsSupported.maintenance10 && m_IsSupported.copyCommands2;
            m_Desc.resolve.command.color = ResolveOpBits::AVERAGE;
            m_Desc.resolve.command.colorInteger = isModeSupported ? ResolveOpBits::SAMPLE_ZERO : ResolveOpBits::NONE;
            m_Desc.resolve.command.depth = isModeSupported ? depthOps : ResolveOpBits::NONE;
            m_Desc.resolve.command.stencil = isModeSupported ? stencilOps : ResolveOpBits::NONE;

            m_Desc.resolve.independentDepthStencil = props12.independentResolve;
            m_Desc.resolve.independentDepthStencilNone = props12.independentResolveNone;
        }
#if NRI_ENABLE_LOADER_EXTENSION
        m_Desc.features.loader = true;
#endif
        m_Desc.features.pipelineCache = true;
        m_Desc.features.pipelineCacheControl = features13.pipelineCreationCacheControl;
        m_Desc.features.getMemoryDesc2 = m_IsSupported.maintenance4;
        m_Desc.features.enhancedBarriers = true;
        m_Desc.features.tessellationShader = features.features.tessellationShader != 0;
        m_Desc.features.geometryShader = features.features.geometryShader != 0;
        m_Desc.features.meshShader = MeshShaderFeatures.meshShader != 0 && MeshShaderFeatures.taskShader != 0;

        // Remove unavailable shader stages from umbrella masks and explicit visibility masks
        if (!features.features.tessellationShader) {
            m_SupportedShaderStages &= ~StageBits::TESSELLATION_SHADERS;
            m_UnsupportedPipelineStages |= VK_PIPELINE_STAGE_2_TESSELLATION_CONTROL_SHADER_BIT | VK_PIPELINE_STAGE_2_TESSELLATION_EVALUATION_SHADER_BIT;
        }

        if (!features.features.geometryShader) {
            m_SupportedShaderStages &= ~StageBits::GEOMETRY_SHADER;
            m_UnsupportedPipelineStages |= VK_PIPELINE_STAGE_2_GEOMETRY_SHADER_BIT;
        }

        if (!MeshShaderFeatures.taskShader) {
            m_SupportedShaderStages &= ~StageBits::TASK_SHADER;
            m_UnsupportedPipelineStages |= VK_PIPELINE_STAGE_2_TASK_SHADER_BIT_EXT;
        }

        if (!MeshShaderFeatures.meshShader) {
            m_SupportedShaderStages &= ~StageBits::MESH_SHADER;
            m_UnsupportedPipelineStages |= VK_PIPELINE_STAGE_2_MESH_SHADER_BIT_EXT;
        }

        if (!RayTracingPipelineFeatures.rayTracingPipeline) {
            m_SupportedShaderStages &= ~StageBits::RAY_TRACING_SHADERS;
            m_UnsupportedPipelineStages |= VK_PIPELINE_STAGE_2_RAY_TRACING_SHADER_BIT_KHR;
        }

        m_Desc.features.latencyReport = m_IsSupported.presentId2 != 0 && IsExtensionSupported(VK_NV_LOW_LATENCY_2_EXTENSION_NAME, desiredDeviceExts);
        m_Desc.features.lowLatency = m_Desc.features.latencyReport || AntiLagFeatures.antiLag != 0;
        m_Desc.features.componentSwizzle = true;
        m_Desc.features.independentFrontAndBackStencilReferenceAndMasks = true;
        m_Desc.features.filterOpMinMax = features12.samplerFilterMinmax;
        m_Desc.features.constantAlphaBlendFactors = true;
        m_Desc.features.logicOp = features.features.logicOp;
        m_Desc.features.depthBoundsTest = features.features.depthBounds;
#ifdef VK_USE_PLATFORM_WIN32_KHR
        m_Desc.features.sharedResources = IsExtensionSupported(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, desiredDeviceExts);
        m_Desc.features.sharedFences = IsExtensionSupported(VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME, desiredDeviceExts);
#else
        m_Desc.features.sharedResources = IsExtensionSupported(VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME, desiredDeviceExts);
        m_Desc.features.sharedFences = IsExtensionSupported(VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME, desiredDeviceExts);
#endif
        m_Desc.features.sharedFences = m_Desc.features.sharedFences && (IsSharedFenceSupported(VK_SEMAPHORE_TYPE_TIMELINE) || IsSharedFenceSupported(VK_SEMAPHORE_TYPE_BINARY));
        m_Desc.features.drawIndirectCount = features12.drawIndirectCount;
        m_Desc.features.lineSmoothing = features14.smoothLines;
        m_Desc.features.meshShaderPipelineStats = MeshShaderFeatures.meshShaderQueries == VK_TRUE;
        m_Desc.features.dynamicDepthBias = true;
        m_Desc.features.viewportOriginBottomLeft = true;
        m_Desc.features.pipelineStatistics = features.features.pipelineStatisticsQuery;
        m_Desc.features.rootConstantsOffset = true;
        m_Desc.features.nonConstantBufferRootDescriptorOffset = true;
        m_Desc.features.mutableDescriptorType = MutableDescriptorTypeFeatures.mutableDescriptorType;
        m_Desc.features.descriptorHeap = m_IsSupported.descriptorHeap;
        m_Desc.features.video = m_IsSupported.videoMaintenance1
            && (m_Desc.adapterDesc.queueNum[(size_t)QueueType::VIDEO_DECODE] != 0 || m_Desc.adapterDesc.queueNum[(size_t)QueueType::VIDEO_ENCODE] != 0);
        m_Desc.features.extendedDynamicState = ExtendedDynamicStateFeatures.extendedDynamicState;
        m_Desc.features.unifiedTextureLayouts = UnifiedImageLayoutsFeatures.unifiedImageLayouts;
        m_Desc.features.resourceAliasing = true;
        m_Desc.features.waveLaneNumControl = features13.subgroupSizeControl && (props13.requiredSubgroupSizeStages & VK_SHADER_STAGE_COMPUTE_BIT);
        m_Desc.features.instanceStepRate = features14.vertexAttributeInstanceRateDivisor && props14.supportsNonZeroFirstInstance;

        VkVideoCodecOperationFlagsKHR decodeCodecOperations = m_IsSupported.videoMaintenance1 ? GetVideoCodecOperations(true, false) : 0;
        m_Desc.videoFeatures.decode.H264 = (decodeCodecOperations & VK_VIDEO_CODEC_OPERATION_DECODE_H264_BIT_KHR) != 0;
        m_Desc.videoFeatures.decode.H265 = (decodeCodecOperations & VK_VIDEO_CODEC_OPERATION_DECODE_H265_BIT_KHR) != 0;
        m_Desc.videoFeatures.decode.AV1 = (decodeCodecOperations & VK_VIDEO_CODEC_OPERATION_DECODE_AV1_BIT_KHR) != 0;

        VkVideoCodecOperationFlagsKHR encodeCodecOperations = m_IsSupported.videoMaintenance1 ? GetVideoCodecOperations(false, true) : 0;
        m_Desc.videoFeatures.encode.H264 = (encodeCodecOperations & VK_VIDEO_CODEC_OPERATION_ENCODE_H264_BIT_KHR) != 0;
        m_Desc.videoFeatures.encode.H265 = (encodeCodecOperations & VK_VIDEO_CODEC_OPERATION_ENCODE_H265_BIT_KHR) != 0;
        m_Desc.videoFeatures.encode.AV1 = (encodeCodecOperations & VK_VIDEO_CODEC_OPERATION_ENCODE_AV1_BIT_KHR) != 0;

        m_Desc.shaderFeatures.nativeI8 = features12.shaderInt8;
        m_Desc.shaderFeatures.nativeI16 = features.features.shaderInt16;
        m_Desc.shaderFeatures.nativeF16 = features12.shaderFloat16;
        m_Desc.shaderFeatures.nativeI64 = features.features.shaderInt64;
        m_Desc.shaderFeatures.nativeF64 = features.features.shaderFloat64;
        m_Desc.shaderFeatures.atomicsF16 = ShaderAtomicFloat2Features.shaderBufferFloat16Atomics || ShaderAtomicFloat2Features.shaderSharedFloat16Atomics;
        m_Desc.shaderFeatures.atomicsF32 = ShaderAtomicFloatFeatures.shaderBufferFloat32Atomics || ShaderAtomicFloatFeatures.shaderSharedFloat32Atomics;
        m_Desc.shaderFeatures.atomicsI64 = features12.shaderBufferInt64Atomics || features12.shaderSharedInt64Atomics;
        m_Desc.shaderFeatures.atomicsF64 = ShaderAtomicFloatFeatures.shaderBufferFloat64Atomics || ShaderAtomicFloatFeatures.shaderSharedFloat64Atomics;

        m_Desc.shaderFeatures.storageReadWithoutFormat = features.features.shaderStorageImageReadWithoutFormat;
        m_Desc.shaderFeatures.storageWriteWithoutFormat = features.features.shaderStorageImageWriteWithoutFormat;

        m_Desc.shaderFeatures.waveQuery = (props11.subgroupSupportedOperations & VK_SUBGROUP_FEATURE_BASIC_BIT) ? true : false;
        m_Desc.shaderFeatures.waveVote = (props11.subgroupSupportedOperations & VK_SUBGROUP_FEATURE_VOTE_BIT) ? true : false;
        m_Desc.shaderFeatures.waveShuffle = (props11.subgroupSupportedOperations & VK_SUBGROUP_FEATURE_SHUFFLE_BIT) ? true : false;
        m_Desc.shaderFeatures.waveArithmetic = (props11.subgroupSupportedOperations & VK_SUBGROUP_FEATURE_ARITHMETIC_BIT) ? true : false;
        m_Desc.shaderFeatures.waveReduction = (props11.subgroupSupportedOperations & VK_SUBGROUP_FEATURE_BALLOT_BIT) ? true : false;
        m_Desc.shaderFeatures.waveQuad = (props11.subgroupSupportedOperations & VK_SUBGROUP_FEATURE_QUAD_BIT) ? true : false;

        m_Desc.shaderFeatures.viewportIndex = features12.shaderOutputViewportIndex;
        m_Desc.shaderFeatures.layerIndex = features12.shaderOutputLayer;
        m_Desc.shaderFeatures.unnormalizedCoordinates = true;
        m_Desc.shaderFeatures.clock = ShaderClockFeatures.shaderDeviceClock || ShaderClockFeatures.shaderSubgroupClock;
        m_Desc.shaderFeatures.rasterizedOrderedView = FragmentShaderInterlockFeatures.fragmentShaderPixelInterlock != 0 && FragmentShaderInterlockFeatures.fragmentShaderSampleInterlock != 0;
        m_Desc.shaderFeatures.barycentric = FragmentShaderBarycentricFeatures.fragmentShaderBarycentric;
        m_Desc.shaderFeatures.rayTracingPositionFetch = RayTracingPositionFetchFeatures.rayTracingPositionFetch;
        m_Desc.shaderFeatures.integerDotProduct = features13.shaderIntegerDotProduct;
        m_Desc.shaderFeatures.inputAttachments = features14.dynamicRenderingLocalRead || !features13.dynamicRendering; // legacy render passes support "input attachments"
        m_Desc.shaderFeatures.drawParameters = features11.shaderDrawParameters ? true : false;                         // TODO: emulation is not implemented, because >99% devices support it!
        m_Desc.shaderFeatures.drawIndex = m_Desc.shaderFeatures.drawParameters;

        // Estimate shader model last since it depends on many "m_Desc" fields
        // Based on https://docs.vulkan.org/guide/latest/hlsl.html#_shader_model_coverage // TODO: code below needs to be improved
        m_Desc.shaderModel = NriShaderModel(5, 1);
        if (m_Desc.shaderFeatures.nativeI64)
            m_Desc.shaderModel = NriShaderModel(6, 0);
        if (m_Desc.other.viewMaxNum > 1 || m_Desc.shaderFeatures.barycentric)
            m_Desc.shaderModel = NriShaderModel(6, 1);
        if (m_Desc.shaderFeatures.nativeF16 || m_Desc.shaderFeatures.nativeI16)
            m_Desc.shaderModel = NriShaderModel(6, 2);
        if (m_Desc.tiers.rayTracing)
            m_Desc.shaderModel = NriShaderModel(6, 3);
        if (m_Desc.tiers.shadingRate >= 2)
            m_Desc.shaderModel = NriShaderModel(6, 4);
        if (m_Desc.features.meshShader || m_Desc.tiers.rayTracing >= 2)
            m_Desc.shaderModel = NriShaderModel(6, 5);
        // TODO: "m_Desc.features.mutableDescriptorType" is an optional feature, despite that it's needed to emulate SM 6.6 "ultimate" bindless
        if (m_Desc.shaderFeatures.atomicsI64 || m_Desc.features.descriptorHeap)
            m_Desc.shaderModel = NriShaderModel(6, 6);
        if (features.features.shaderStorageImageMultisample)
            m_Desc.shaderModel = NriShaderModel(6, 7);
        // TODO: add SM 6.8+ detection
    }

    // Create VMA
    VkResult vkResult = CreateVma();
    NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vmaCreateAllocator");

    if constexpr (VERBOSE)
        ReportMemoryTypes();

    return FillFunctionTable(m_iCore);
}

// Shared resources are dedicated allocations outside VMA, so the export info can be chained
Result DeviceVK::AllocateSharedMemory(const MemoryDesc& memoryDesc, float priority, VkBuffer buffer, VkImage image, VkDeviceMemory& memory) {
    MemoryTypeInfo memoryTypeInfo = Unpack(memoryDesc.type);

    VkExportMemoryAllocateInfo exportInfo = {VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO};
    exportInfo.handleTypes = SHARED_MEMORY_HANDLE_TYPE;

    VkMemoryPriorityAllocateInfoEXT priorityInfo = {VK_STRUCTURE_TYPE_MEMORY_PRIORITY_ALLOCATE_INFO_EXT};
    priorityInfo.pNext = &exportInfo;
    priorityInfo.priority = priority * 0.5f + 0.5f;

    VkMemoryDedicatedAllocateInfo dedicatedInfo = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
    dedicatedInfo.pNext = m_IsSupported.memoryPriority ? (const void*)&priorityInfo : (const void*)&exportInfo;
    dedicatedInfo.buffer = buffer;
    dedicatedInfo.image = image;

    VkMemoryAllocateFlagsInfo flagsInfo = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
    flagsInfo.pNext = &dedicatedInfo;
    flagsInfo.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;

    VkMemoryAllocateInfo allocateInfo = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocateInfo.pNext = (buffer && m_IsSupported.deviceAddress) ? (const void*)&flagsInfo : (const void*)&dedicatedInfo; // buffers get "VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT" (see "FillCreateInfo")
    allocateInfo.allocationSize = memoryDesc.size;
    allocateInfo.memoryTypeIndex = memoryTypeInfo.index;

    VkDeviceMemory handle = VK_NULL_HANDLE;
    VkResult vkResult = m_VK.AllocateMemory(m_Device, &allocateInfo, m_AllocationCallbackPtr, &handle);
    NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vkAllocateMemory");

    memory = handle;

    return Result::SUCCESS;
}

Result DeviceVK::GetSharedMemoryHandle(VkDeviceMemory memory, uint64_t size, void*& exportedHandle, SharedHandle& sharedHandle) {
    sharedHandle = {};
    sharedHandle.size = size;

#ifdef VK_USE_PLATFORM_WIN32_KHR
    ExclusiveScope lock(m_SharedHandleLock);

    if (!exportedHandle) {
        VkMemoryGetWin32HandleInfoKHR getInfo = {VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR};
        getInfo.memory = memory;
        getInfo.handleType = SHARED_MEMORY_HANDLE_TYPE;

        HANDLE handle = nullptr;
        VkResult vkResult = m_VK.GetMemoryWin32HandleKHR(m_Device, &getInfo, &handle);
        NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vkGetMemoryWin32HandleKHR");

        exportedHandle = handle;
    }

    return DuplicateSharedHandle(*this, exportedHandle, sharedHandle);
#else
    MaybeUnused(exportedHandle); // each FD export is independent

    VkMemoryGetFdInfoKHR getInfo = {VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR};
    getInfo.memory = memory;
    getInfo.handleType = SHARED_MEMORY_HANDLE_TYPE;

    int fd = -1;
    VkResult vkResult = m_VK.GetMemoryFdKHR(m_Device, &getInfo, &fd);
    NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vkGetMemoryFdKHR");

    sharedHandle.handle = (void*)(intptr_t)fd;
    sharedHandle.type = SharedHandleType::OPAQUE_FD;

    return Result::SUCCESS;
#endif
}

Result DeviceVK::GetSharedSemaphoreHandle(VkSemaphore semaphore, void*& exportedHandle, SharedHandle& sharedHandle) {
    sharedHandle = {};

#ifdef VK_USE_PLATFORM_WIN32_KHR
    ExclusiveScope lock(m_SharedHandleLock);

    if (!exportedHandle) {
        VkSemaphoreGetWin32HandleInfoKHR getInfo = {VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR};
        getInfo.semaphore = semaphore;
        getInfo.handleType = SHARED_SEMAPHORE_HANDLE_TYPE;

        HANDLE handle = nullptr;
        VkResult vkResult = m_VK.GetSemaphoreWin32HandleKHR(m_Device, &getInfo, &handle);
        NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vkGetSemaphoreWin32HandleKHR");

        exportedHandle = handle;
    }

    return DuplicateSharedHandle(*this, exportedHandle, sharedHandle);
#else
    MaybeUnused(exportedHandle); // each FD export is independent

    VkSemaphoreGetFdInfoKHR getInfo = {VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR};
    getInfo.semaphore = semaphore;
    getInfo.handleType = SHARED_SEMAPHORE_HANDLE_TYPE;

    int fd = -1;
    VkResult vkResult = m_VK.GetSemaphoreFdKHR(m_Device, &getInfo, &fd);
    NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vkGetSemaphoreFdKHR");

    sharedHandle.handle = (void*)(intptr_t)fd;
    sharedHandle.type = SharedHandleType::OPAQUE_FD;

    return Result::SUCCESS;
#endif
}

NRI_INLINE VkRenderPass DeviceVK::GetOrCreateRenderPass(const RenderPassDesc& desc) {
    ExclusiveScope lock(m_Lock);

    for (const RenderPassCacheEntry& entry : m_RenderPasses) {
        if (entry.desc == desc)
            return entry.handle;
    }

    Vector<VkAttachmentDescription2> attachments(GetStdAllocator());
    Vector<VkAttachmentReference2> colors(GetStdAllocator());
    Vector<VkAttachmentReference2> colorResolves(GetStdAllocator());
    Vector<VkAttachmentReference2> inputs(GetStdAllocator());
    Vector<uint32_t> colorAttachmentIndices(GetStdAllocator());
    attachments.reserve(desc.colors.size() + desc.colorResolves.size() + 4);
    colors.reserve(desc.colors.size());
    colorResolves.reserve(desc.colorResolves.size());
    inputs.reserve(desc.inputAttachmentIndices.size());
    colorAttachmentIndices.reserve(desc.colors.size());

    auto addAttachment = [&](const RenderPassAttachmentDesc& attachmentDesc) {
        VkAttachmentDescription2& attachment = attachments.emplace_back();
        attachment = {VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2};
        attachment.format = attachmentDesc.format;
        attachment.samples = attachmentDesc.sampleNum;
        attachment.loadOp = attachmentDesc.loadOp;
        attachment.storeOp = attachmentDesc.storeOp;
        attachment.stencilLoadOp = attachmentDesc.stencilLoadOp;
        attachment.stencilStoreOp = attachmentDesc.stencilStoreOp;
        attachment.initialLayout = attachmentDesc.layout;
        attachment.finalLayout = attachmentDesc.layout;

        return (uint32_t)attachments.size() - 1;
    };

    for (uint32_t i = 0; i < (uint32_t)desc.colors.size(); i++) {
        uint32_t attachmentIndex = addAttachment(desc.colors[i]);

        VkAttachmentReference2& color = colors.emplace_back();
        color = {VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2};
        color.attachment = attachmentIndex;
        color.layout = desc.colors[i].layout;
        color.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        colorAttachmentIndices.push_back(attachmentIndex);
    }

    for (uint32_t i = 0; i < (uint32_t)desc.inputAttachmentIndices.size(); i++) {
        uint32_t index = desc.inputAttachmentIndices[i];
        bool isUsed = index != RENDER_PASS_UNUSED_ATTACHMENT && index < colorAttachmentIndices.size();

        VkAttachmentReference2& input = inputs.emplace_back();
        input = {VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2};
        input.attachment = isUsed ? colorAttachmentIndices[index] : VK_ATTACHMENT_UNUSED;
        input.layout = isUsed ? desc.colors[index].layout : VK_IMAGE_LAYOUT_UNDEFINED;
        input.aspectMask = isUsed ? VK_IMAGE_ASPECT_COLOR_BIT : 0;
    }

    for (uint32_t i = 0; i < (uint32_t)desc.colorResolves.size(); i++) {
        VkAttachmentReference2& colorResolve = colorResolves.emplace_back();
        colorResolve = {VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2};

        if (desc.colorResolves[i].format == VK_FORMAT_UNDEFINED) {
            colorResolve.attachment = VK_ATTACHMENT_UNUSED;
            colorResolve.layout = VK_IMAGE_LAYOUT_UNDEFINED;
        } else {
            colorResolve.attachment = addAttachment(desc.colorResolves[i]);
            colorResolve.layout = desc.colorResolves[i].layout;
            colorResolve.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        }
    }

    VkAttachmentReference2 depthStencil = {VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2};
    if (desc.hasDepth)
        depthStencil.attachment = addAttachment(desc.depth);
    else if (desc.hasStencil)
        depthStencil.attachment = addAttachment(desc.stencil);
    else
        depthStencil.attachment = VK_ATTACHMENT_UNUSED;

    if (desc.hasDepth)
        depthStencil.layout = desc.depth.layout;
    else if (desc.hasStencil)
        depthStencil.layout = desc.stencil.layout;
    else
        depthStencil.layout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (desc.hasDepth)
        depthStencil.aspectMask |= VK_IMAGE_ASPECT_DEPTH_BIT;
    if (desc.hasStencil)
        depthStencil.aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;

    VkAttachmentReference2 depthStencilResolve = {VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2};
    if (desc.hasDepthResolve) {
        depthStencilResolve.attachment = addAttachment(desc.depthResolve);
        depthStencilResolve.layout = desc.depthResolve.layout;
    } else if (desc.hasStencilResolve) {
        depthStencilResolve.attachment = addAttachment(desc.stencilResolve);
        depthStencilResolve.layout = desc.stencilResolve.layout;
    } else
        depthStencilResolve.attachment = VK_ATTACHMENT_UNUSED;

    if (desc.hasDepthResolve)
        depthStencilResolve.aspectMask |= VK_IMAGE_ASPECT_DEPTH_BIT;
    if (desc.hasStencilResolve)
        depthStencilResolve.aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;

    VkAttachmentReference2 shadingRate = {VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2};
    if (desc.hasShadingRate) {
        shadingRate.attachment = addAttachment(desc.shadingRate);
        shadingRate.layout = desc.shadingRate.layout;
    }

    VkSubpassDescriptionDepthStencilResolve depthStencilResolveInfo = {VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_DEPTH_STENCIL_RESOLVE};
    if (desc.hasDepthResolve || desc.hasStencilResolve) {
        depthStencilResolveInfo.depthResolveMode = desc.hasDepthResolve ? desc.depthResolveMode : VK_RESOLVE_MODE_NONE;
        depthStencilResolveInfo.stencilResolveMode = desc.hasStencilResolve ? desc.stencilResolveMode : VK_RESOLVE_MODE_NONE;
        depthStencilResolveInfo.pDepthStencilResolveAttachment = &depthStencilResolve;
    }

    VkFragmentShadingRateAttachmentInfoKHR shadingRateInfo = {VK_STRUCTURE_TYPE_FRAGMENT_SHADING_RATE_ATTACHMENT_INFO_KHR};
    if (desc.hasShadingRate) {
        uint32_t tileSize = m_Desc.other.shadingRateAttachmentTileSize;
        shadingRateInfo.pFragmentShadingRateAttachment = &shadingRate;
        shadingRateInfo.shadingRateAttachmentTexelSize = {tileSize, tileSize};
    }

    VkSubpassDescription2 subpass = {VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.viewMask = desc.viewMask;
    subpass.colorAttachmentCount = (uint32_t)colors.size();
    subpass.pColorAttachments = colors.data();
    subpass.inputAttachmentCount = (uint32_t)inputs.size();
    subpass.pInputAttachments = inputs.empty() ? nullptr : inputs.data();
    subpass.pResolveAttachments = colorResolves.empty() ? nullptr : colorResolves.data();
    subpass.pDepthStencilAttachment = depthStencil.attachment == VK_ATTACHMENT_UNUSED ? nullptr : &depthStencil;

    PNEXTCHAIN_DECLARE(subpass.pNext);

    if (desc.hasDepthResolve || desc.hasStencilResolve)
        PNEXTCHAIN_APPEND_STRUCT(depthStencilResolveInfo);

    if (desc.hasShadingRate)
        PNEXTCHAIN_APPEND_STRUCT(shadingRateInfo);

    VkSubpassDependency2 dependencies[2] = {};
    uint32_t dependencyNum = 0;

    if (!inputs.empty()) {
        VkSubpassDependency2& selfDependency = dependencies[dependencyNum++];
        selfDependency = {VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2};
        selfDependency.srcSubpass = 0;
        selfDependency.dstSubpass = 0;
        selfDependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        selfDependency.dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        selfDependency.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        selfDependency.dstAccessMask = VK_ACCESS_INPUT_ATTACHMENT_READ_BIT;
        selfDependency.dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;
    }

    if (desc.hasShadingRate) {
        VkSubpassDependency2& dependency = dependencies[dependencyNum++];
        dependency = {VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2};
        dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
        dependency.dstSubpass = 0;
        dependency.srcStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        dependency.dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR;
        dependency.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        dependency.dstAccessMask = VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR;
    }

    VkRenderPassCreateInfo2 renderPassInfo = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO_2};
    renderPassInfo.attachmentCount = (uint32_t)attachments.size();
    renderPassInfo.pAttachments = attachments.data();
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    renderPassInfo.dependencyCount = dependencyNum;
    renderPassInfo.pDependencies = dependencyNum ? dependencies : nullptr;

    if (desc.viewMask) {
        renderPassInfo.correlatedViewMaskCount = 1;
        renderPassInfo.pCorrelatedViewMasks = &desc.viewMask;
    }

    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkResult vkResult = m_VK.CreateRenderPass2(m_Device, &renderPassInfo, m_AllocationCallbackPtr, &renderPass);
    if (vkResult < 0) {
        Result result = GetResultFromVkResult(vkResult);
        ReportMessage(Message::ERROR, result, __FILE__, __LINE__, "vkCreateRenderPass2(): failed, result = 0x%08X (%d)!", vkResult, vkResult);

        return VK_NULL_HANDLE;
    }

    RenderPassCacheEntry& entry = m_RenderPasses.emplace_back(GetStdAllocator());
    CopyRenderPassDesc(entry.desc, desc);
    entry.handle = renderPass;

    return renderPass;
}

NRI_INLINE VkFramebuffer DeviceVK::GetOrCreateFramebuffer(const FramebufferDesc& desc) {
    ExclusiveScope lock(m_Lock);

    for (const FramebufferCacheEntry& entry : m_Framebuffers) {
        if (entry.handle && entry.desc == desc)
            return entry.handle;
    }

    VkFramebufferCreateInfo framebufferInfo = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    framebufferInfo.renderPass = desc.renderPass;
    framebufferInfo.attachmentCount = (uint32_t)desc.attachments.size();
    framebufferInfo.pAttachments = desc.attachments.data();
    framebufferInfo.width = desc.width;
    framebufferInfo.height = desc.height;
    framebufferInfo.layers = desc.layerNum;

    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkResult vkResult = m_VK.CreateFramebuffer(m_Device, &framebufferInfo, m_AllocationCallbackPtr, &framebuffer);
    if (vkResult < 0) {
        Result result = GetResultFromVkResult(vkResult);
        ReportMessage(Message::ERROR, result, __FILE__, __LINE__, "vkCreateFramebuffer(): failed, result = 0x%08X (%d)!", vkResult, vkResult);

        return VK_NULL_HANDLE;
    }

    FramebufferCacheEntry* cacheEntry = nullptr;
    for (FramebufferCacheEntry& entry : m_Framebuffers) {
        if (!entry.handle) {
            cacheEntry = &entry;
            break;
        }
    }

    if (!cacheEntry)
        cacheEntry = &m_Framebuffers.emplace_back(GetStdAllocator());

    CopyFramebufferDesc(cacheEntry->desc, desc);
    cacheEntry->handle = framebuffer;

    return framebuffer;
}

NRI_INLINE void DeviceVK::SetDebugName(const char* name) {
    SetDebugNameToTrivialObject(VK_OBJECT_TYPE_DEVICE, (uint64_t)m_Device, name);
}

void DeviceVK::Destruct() {
    Destroy(GetAllocationCallbacks(), this);
}

Result DeviceVK::ReportDeviceLostInfo(DeviceLostDump& deviceLostDump) {
    deviceLostDump = {};

    if (!m_IsSupported.deviceFault)
        return Result::UNSUPPORTED;

    ExclusiveScope lock(m_DeviceLostLock);

    if (m_IsDeviceLostInfoReported) {
        deviceLostDump = m_DeviceLostDump;

        return Result::SUCCESS;
    }

    VkDeviceFaultCountsEXT faultCounts = {VK_STRUCTURE_TYPE_DEVICE_FAULT_COUNTS_EXT};
    VkResult vkResult = m_VK.GetDeviceFaultInfoEXT(m_Device, &faultCounts, nullptr);
    if (vkResult < 0)
        return GetResultFromVkResult(vkResult);

    Scratch<VkDeviceFaultAddressInfoEXT> addressInfos = NRI_ALLOCATE_SCRATCH(*this, VkDeviceFaultAddressInfoEXT, faultCounts.addressInfoCount);
    Scratch<VkDeviceFaultVendorInfoEXT> vendorInfos = NRI_ALLOCATE_SCRATCH(*this, VkDeviceFaultVendorInfoEXT, faultCounts.vendorInfoCount);
    if ((faultCounts.addressInfoCount && !addressInfos) || (faultCounts.vendorInfoCount && !vendorInfos))
        return Result::OUT_OF_MEMORY;

    if (!m_IsSupported.deviceFaultVendorBinary)
        faultCounts.vendorBinarySize = 0;

    const AllocationCallbacks& allocationCallbacks = GetAllocationCallbacks();
    uint8_t* deviceLostData = nullptr;
    if (faultCounts.vendorBinarySize) {
        deviceLostData = (uint8_t*)allocationCallbacks.Allocate(allocationCallbacks.userArg, (size_t)faultCounts.vendorBinarySize, alignof(uint8_t));
        if (!deviceLostData) {
            return Result::OUT_OF_MEMORY;
        }
    }

    VkDeviceFaultInfoEXT faultInfo = {VK_STRUCTURE_TYPE_DEVICE_FAULT_INFO_EXT};
    faultInfo.pAddressInfos = addressInfos;
    faultInfo.pVendorInfos = vendorInfos;
    faultInfo.pVendorBinaryData = deviceLostData;

    vkResult = m_VK.GetDeviceFaultInfoEXT(m_Device, &faultCounts, &faultInfo);
    if (vkResult < 0) {
        if (deviceLostData)
            allocationCallbacks.Free(allocationCallbacks.userArg, deviceLostData);

        return GetResultFromVkResult(vkResult);
    }

    if (vkResult == VK_INCOMPLETE) {
        if (deviceLostData)
            allocationCallbacks.Free(allocationCallbacks.userArg, deviceLostData);

        NRI_REPORT_WARNING(this, "Device lost data is incomplete");

        return Result::FAILURE;
    }

    if (!faultCounts.vendorBinarySize && deviceLostData) {
        allocationCallbacks.Free(allocationCallbacks.userArg, deviceLostData);
        deviceLostData = nullptr;
    }

    m_DeviceLostDump = {deviceLostData, faultCounts.vendorBinarySize};
    m_IsDeviceLostInfoReported = true;

    deviceLostDump = m_DeviceLostDump;

    NRI_REPORT_DEVICE_LOST_INFO(this,
        "[DeviceLost] description=%s addressInfoCount=%u vendorInfoCount=%u",
        faultInfo.description,
        faultCounts.addressInfoCount,
        faultCounts.vendorInfoCount);

    for (uint32_t i = 0; i < faultCounts.addressInfoCount; i++) {
        const VkDeviceFaultAddressInfoEXT& addressInfo = addressInfos[i];
        NRI_REPORT_DEVICE_LOST_INFO(this,
            "[DeviceLost]   Address[%u]: type=%s address=0x%016" PRIX64 " precision=0x%016" PRIX64,
            i,
            GetDeviceLostAddressTypeName(addressInfo.addressType),
            addressInfo.reportedAddress,
            addressInfo.addressPrecision);
    }

    for (uint32_t i = 0; i < faultCounts.vendorInfoCount; i++) {
        const VkDeviceFaultVendorInfoEXT& vendorInfo = vendorInfos[i];
        NRI_REPORT_DEVICE_LOST_INFO(this,
            "[DeviceLost]   VendorInfo[%u]: code=0x%016" PRIX64 " data=0x%016" PRIX64 " description=%s",
            i,
            vendorInfo.vendorFaultCode,
            vendorInfo.vendorFaultData,
            vendorInfo.description);
    }

    if (faultCounts.vendorBinarySize)
        NRI_REPORT_DEVICE_LOST_INFO(this, "[DeviceLost] vendorBinarySize=%" PRIu64, faultCounts.vendorBinarySize);

    return Result::SUCCESS;
}

NRI_INLINE void DeviceVK::CopyDescriptorRanges(const CopyDescriptorRangeDesc* copyDescriptorRangeDescs, uint32_t copyDescriptorRangeDescNum) {
    Scratch<VkCopyDescriptorSet> copies = NRI_ALLOCATE_SCRATCH(*this, VkCopyDescriptorSet, copyDescriptorRangeDescNum);
    for (uint32_t i = 0; i < copyDescriptorRangeDescNum; i++) {
        const CopyDescriptorRangeDesc& copyDescriptorSetDesc = copyDescriptorRangeDescs[i];
        const DescriptorSetVK& dst = *(DescriptorSetVK*)copyDescriptorSetDesc.dstDescriptorSet;
        const DescriptorSetVK& src = *(DescriptorSetVK*)copyDescriptorSetDesc.srcDescriptorSet;
        const DescriptorRangeDesc& dstRangeDesc = dst.GetDesc()->ranges[copyDescriptorSetDesc.dstRangeIndex];
        const DescriptorRangeDesc& srcRangeDesc = src.GetDesc()->ranges[copyDescriptorSetDesc.srcRangeIndex];
        bool isSrcArray = srcRangeDesc.flags & (DescriptorRangeBits::ARRAY | DescriptorRangeBits::VARIABLE_SIZED_ARRAY);
        bool isDstArray = dstRangeDesc.flags & (DescriptorRangeBits::ARRAY | DescriptorRangeBits::VARIABLE_SIZED_ARRAY);

        VkCopyDescriptorSet& copy = copies[i];
        copy = {VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET};
        copy.srcSet = src.GetHandle();
        copy.srcBinding = srcRangeDesc.baseRegisterIndex;
        copy.dstSet = dst.GetHandle();
        copy.dstBinding = dstRangeDesc.baseRegisterIndex;
        copy.descriptorCount = copyDescriptorSetDesc.descriptorNum;

        if (isSrcArray)
            copy.srcArrayElement = copyDescriptorSetDesc.srcBaseDescriptor;
        else
            copy.srcBinding += copyDescriptorSetDesc.srcBaseDescriptor;

        if (isDstArray)
            copy.dstArrayElement = copyDescriptorSetDesc.dstBaseDescriptor;
        else
            copy.dstBinding += copyDescriptorSetDesc.dstBaseDescriptor;
    }

    m_VK.UpdateDescriptorSets(m_Device, 0, nullptr, copyDescriptorRangeDescNum, copies);
}

NRI_INLINE void DeviceVK::UpdateDescriptorRanges(const UpdateDescriptorRangeDesc* updateDescriptorRangeDescs, uint32_t updateDescriptorRangeDescNum) {
    // Count and allocate scratch memory
    size_t scratchOffset = updateDescriptorRangeDescNum * sizeof(VkWriteDescriptorSet);
    size_t scratchSize = scratchOffset;
    for (uint32_t i = 0; i < updateDescriptorRangeDescNum; i++) {
        const UpdateDescriptorRangeDesc& updateDescriptorRangeDesc = updateDescriptorRangeDescs[i];
        const DescriptorVK& descriptor0 = *(DescriptorVK*)updateDescriptorRangeDesc.descriptors[0];
        DescriptorType descriptorType = descriptor0.GetType();
        switch (descriptorType) {
            case DescriptorType::SAMPLER:
            case DescriptorType::TEXTURE:
            case DescriptorType::STORAGE_TEXTURE:
            case DescriptorType::INPUT_ATTACHMENT:
                scratchSize += sizeof(VkDescriptorImageInfo) * updateDescriptorRangeDesc.descriptorNum;
                break;
            case DescriptorType::CONSTANT_BUFFER:
            case DescriptorType::STRUCTURED_BUFFER:
            case DescriptorType::STORAGE_STRUCTURED_BUFFER:
                scratchSize += sizeof(VkDescriptorBufferInfo) * updateDescriptorRangeDesc.descriptorNum;
                break;
            case DescriptorType::BUFFER:
            case DescriptorType::STORAGE_BUFFER:
                scratchSize += sizeof(VkBufferView) * updateDescriptorRangeDesc.descriptorNum;
                break;
            case DescriptorType::ACCELERATION_STRUCTURE:
                scratchSize += sizeof(VkAccelerationStructureKHR) * updateDescriptorRangeDesc.descriptorNum + sizeof(VkWriteDescriptorSetAccelerationStructureKHR);
                break;
            default:
                NRI_CHECK(false, "Unexpected 'descriptorType'");
                break;
        }
    }

    Scratch<uint8_t> writes = NRI_ALLOCATE_SCRATCH(*this, uint8_t, scratchSize);

    // Update ranges
    for (uint32_t i = 0; i < updateDescriptorRangeDescNum; i++) {
        const UpdateDescriptorRangeDesc& updateDescriptorRangeDesc = updateDescriptorRangeDescs[i];
        const DescriptorSetVK& dst = *(DescriptorSetVK*)updateDescriptorRangeDesc.descriptorSet;
        const DescriptorRangeDesc& rangeDesc = dst.GetDesc()->ranges[updateDescriptorRangeDesc.rangeIndex];
        DescriptorType descriptorType = rangeDesc.descriptorType; // this may be MUTABLE
        if (descriptorType == DescriptorType::MUTABLE) {
            const DescriptorVK& descriptor0 = *(DescriptorVK*)updateDescriptorRangeDesc.descriptors[0];
            descriptorType = descriptor0.GetType();
        }

        VkWriteDescriptorSet& write = *(VkWriteDescriptorSet*)(writes + i * sizeof(VkWriteDescriptorSet)); // must be first and consecutive in "scratch"
        bool isArray = rangeDesc.flags & (DescriptorRangeBits::ARRAY | DescriptorRangeBits::VARIABLE_SIZED_ARRAY);

        write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = dst.GetHandle();
        write.dstBinding = rangeDesc.baseRegisterIndex;
        write.descriptorCount = updateDescriptorRangeDesc.descriptorNum;
        write.descriptorType = GetDescriptorType(descriptorType);

        if (isArray)
            write.dstArrayElement = updateDescriptorRangeDesc.baseDescriptor;
        else
            write.dstBinding += updateDescriptorRangeDesc.baseDescriptor;

        g_WriteFuncs[(uint32_t)descriptorType](write, scratchOffset, writes, updateDescriptorRangeDesc);
    }

    m_VK.UpdateDescriptorSets(m_Device, updateDescriptorRangeDescNum, (VkWriteDescriptorSet*)(writes + 0), 0, nullptr);
}

bool DeviceVK::IsSparseTextureSupported(const TextureDesc& textureDesc) const {
    VkImageCreateInfo createInfo = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    FillCreateInfo(textureDesc, createInfo);

    // Check the image format and dimensions
    VkPhysicalDeviceImageFormatInfo2 imageInfo = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2};
    imageInfo.format = createInfo.format;
    imageInfo.type = createInfo.imageType;
    imageInfo.tiling = createInfo.tiling;
    imageInfo.usage = createInfo.usage;
    imageInfo.flags = createInfo.flags;

    VkImageFormatProperties2 imageProps = {VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2};
    VkResult vkResult = m_VK.GetPhysicalDeviceImageFormatProperties2(m_PhysicalDevice, &imageInfo, &imageProps);
    const VkImageFormatProperties& limits = imageProps.imageFormatProperties;

    if (vkResult != VK_SUCCESS || !(limits.sampleCounts & VK_SAMPLE_COUNT_1_BIT))
        return false;

    if ((createInfo.mipLevels > limits.maxMipLevels) || (createInfo.arrayLayers > limits.maxArrayLayers))
        return false;

    if ((createInfo.extent.width > limits.maxExtent.width) || (createInfo.extent.height > limits.maxExtent.height) || (createInfo.extent.depth > limits.maxExtent.depth))
        return false;

    // NRI requires standard color blocks and does not expose sparse metadata
    VkPhysicalDeviceSparseImageFormatInfo2 sparseInfo = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SPARSE_IMAGE_FORMAT_INFO_2};
    sparseInfo.format = createInfo.format;
    sparseInfo.type = createInfo.imageType;
    sparseInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    sparseInfo.usage = createInfo.usage;
    sparseInfo.tiling = createInfo.tiling;

    std::array<VkSparseImageFormatProperties2, 4> sparseProps = {};

    for (VkSparseImageFormatProperties2& props : sparseProps)
        props = {VK_STRUCTURE_TYPE_SPARSE_IMAGE_FORMAT_PROPERTIES_2};

    uint32_t sparsePropNum = (uint32_t)sparseProps.size();
    m_VK.GetPhysicalDeviceSparseImageFormatProperties2(m_PhysicalDevice, &sparseInfo, &sparsePropNum, sparseProps.data());

    bool hasColor = false;
    bool hasUnsupported = false;

    for (uint32_t i = 0; i < sparsePropNum; i++) {
        const VkSparseImageFormatProperties& props = sparseProps[i].properties;
        hasColor |= (props.aspectMask & VK_IMAGE_ASPECT_COLOR_BIT) != 0;
        hasUnsupported |= (props.aspectMask & VK_IMAGE_ASPECT_METADATA_BIT) || (props.flags & VK_SPARSE_IMAGE_FORMAT_NONSTANDARD_BLOCK_SIZE_BIT);
    }

    return hasColor && !hasUnsupported;
}

NRI_INLINE Result DeviceVK::CreateCommittedBuffer(MemoryLocation memoryLocation, float priority, const BufferDesc& bufferDesc, Buffer*& buffer) {
    Result result = CreateImplementation<BufferVK>(buffer, bufferDesc);

    if (result == Result::SUCCESS)
        result = ((BufferVK*)buffer)->AllocateAndBindMemory(memoryLocation, priority, true);

    if (result != Result::SUCCESS) {
        Destroy((BufferVK*)buffer);
        buffer = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceVK::CreateCommittedTexture(MemoryLocation memoryLocation, float priority, const TextureDesc& textureDesc, Texture*& texture) {
    Result result = CreateImplementation<TextureVK>(texture, textureDesc);

    if (result == Result::SUCCESS)
        result = ((TextureVK*)texture)->AllocateAndBindMemory(memoryLocation, priority, true);

    if (result != Result::SUCCESS) {
        Destroy((TextureVK*)texture);
        texture = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceVK::CreatePlacedBuffer(Memory* memory, uint64_t offset, const BufferDesc& bufferDesc, Buffer*& buffer) {
    Result result = CreateImplementation<BufferVK>(buffer, bufferDesc);

    if (result == Result::SUCCESS) {
        if (memory)
            result = ((BufferVK*)buffer)->BindMemory(*(MemoryVK*)memory, offset, true);
        else
            result = ((BufferVK*)buffer)->AllocateAndBindMemory((MemoryLocation)offset, 0.0f, false);
    }

    if (result != Result::SUCCESS) {
        Destroy((BufferVK*)buffer);
        buffer = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceVK::CreatePlacedTexture(Memory* memory, uint64_t offset, const TextureDesc& textureDesc, Texture*& texture) {
    Result result = CreateImplementation<TextureVK>(texture, textureDesc);

    if (result == Result::SUCCESS) {
        if (memory)
            result = ((TextureVK*)texture)->BindMemory(*(MemoryVK*)memory, offset);
        else
            result = ((TextureVK*)texture)->AllocateAndBindMemory((MemoryLocation)offset, 0.0f, false);
    }

    if (result != Result::SUCCESS) {
        Destroy((TextureVK*)texture);
        texture = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceVK::CreateCommittedAccelerationStructure(MemoryLocation memoryLocation, float priority, const AccelerationStructureDesc& accelerationStructureDesc, AccelerationStructure*& accelerationStructure) {
    Result result = CreateImplementation<AccelerationStructureVK>(accelerationStructure, accelerationStructureDesc);

    if (result == Result::SUCCESS)
        result = ((AccelerationStructureVK*)accelerationStructure)->AllocateAndBindMemory(memoryLocation, priority, true);

    if (result != Result::SUCCESS) {
        Destroy((AccelerationStructureVK*)accelerationStructure);
        accelerationStructure = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceVK::CreateCommittedMicromap(MemoryLocation memoryLocation, float priority, const MicromapDesc& micromapDesc, Micromap*& micromap) {
    Result result = CreateImplementation<MicromapVK>(micromap, micromapDesc);

    if (result == Result::SUCCESS)
        result = ((MicromapVK*)micromap)->AllocateAndBindMemory(memoryLocation, priority, true);

    if (result != Result::SUCCESS) {
        Destroy((MicromapVK*)micromap);
        micromap = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceVK::CreatePlacedAccelerationStructure(Memory* memory, uint64_t offset, const AccelerationStructureDesc& accelerationStructureDesc, AccelerationStructure*& accelerationStructure) {
    Result result = CreateImplementation<AccelerationStructureVK>(accelerationStructure, accelerationStructureDesc);

    if (result == Result::SUCCESS) {
        if (memory)
            result = ((AccelerationStructureVK*)accelerationStructure)->BindMemory((MemoryVK*)memory, offset);
        else
            result = ((AccelerationStructureVK*)accelerationStructure)->AllocateAndBindMemory((MemoryLocation)offset, 0.0f, false);
    }

    if (result != Result::SUCCESS) {
        Destroy((AccelerationStructureVK*)accelerationStructure);
        accelerationStructure = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceVK::CreatePlacedMicromap(Memory* memory, uint64_t offset, const MicromapDesc& micromapDesc, Micromap*& micromap) {
    Result result = CreateImplementation<MicromapVK>(micromap, micromapDesc);

    if (result == Result::SUCCESS) {
        if (memory)
            result = ((MicromapVK*)micromap)->BindMemory((MemoryVK*)memory, offset);
        else
            result = ((MicromapVK*)micromap)->AllocateAndBindMemory((MemoryLocation)offset, 0.0f, false);
    }

    if (result != Result::SUCCESS) {
        Destroy((MicromapVK*)micromap);
        micromap = nullptr;
    }

    return result;
}

NRI_INLINE Result DeviceVK::GetQueue(QueueType queueType, uint32_t queueIndex, Queue*& queue) {
    const auto& queueFamily = m_QueueFamilies[(uint32_t)queueType];
    if (queueFamily.empty())
        return Result::UNSUPPORTED;

    if (queueIndex < queueFamily.size()) {
        QueueVK* queueVK = m_QueueFamilies[(uint32_t)queueType].at(queueIndex);
        queue = (Queue*)queueVK;

        { // Update active family indices
            ExclusiveScope lock(m_Lock);

            uint32_t i = 0;
            for (; i < m_NumActiveFamilyIndices; i++) {
                if (m_ActiveQueueFamilyIndices[i] == queueVK->GetFamilyIndex())
                    break;
            }

            if (i == m_NumActiveFamilyIndices)
                m_ActiveQueueFamilyIndices[m_NumActiveFamilyIndices++] = queueVK->GetFamilyIndex();
        }

        return Result::SUCCESS;
    }

    return Result::INVALID_ARGUMENT;
}

NRI_INLINE Result DeviceVK::WaitIdle() {
    // Don't use "vkDeviceWaitIdle" because it requires host access synchronization to all queues, better do it one by one instead
    for (auto& queueFamily : m_QueueFamilies) {
        for (auto queue : queueFamily) {
            Result result = queue->WaitIdle();
            if (result != Result::SUCCESS)
                return result;
        }
    }

    return Result::SUCCESS;
}

Result DeviceVK::UploadHostMemoryToTexture(QueueVK& queue, const UploadHostMemoryToTextureDesc* copyDescs, uint32_t copyDescNum) {
    if (!copyDescNum)
        return Result::SUCCESS;

    const DispatchTable& vk = GetDispatchTable();
    if (m_IsSupported.hostImageCopy) {
        Scratch<VkMemoryToImageCopy> regions = NRI_ALLOCATE_SCRATCH(*this, VkMemoryToImageCopy, copyDescNum);
        Scratch<uint32_t> sortedIndices = NRI_ALLOCATE_SCRATCH(*this, uint32_t, copyDescNum);
        for (uint32_t i = 0; i < copyDescNum; i++)
            sortedIndices[i] = i;
        std::sort((uint32_t*)sortedIndices, (uint32_t*)sortedIndices + copyDescNum, [copyDescs](uint32_t a, uint32_t b) {
            return (uintptr_t)copyDescs[a].dstTexture < (uintptr_t)copyDescs[b].dstTexture;
        });

        for (uint32_t i = 0; i < copyDescNum;) {
            uint32_t copyIndex = sortedIndices[i];
            const TextureVK& texture = *(TextureVK*)copyDescs[copyIndex].dstTexture;
            const TextureDesc& textureDesc = texture.GetDesc();
            const FormatProps& formatProps = GetFormatProps(textureDesc.format);
            uint32_t regionNum = 0;
            uint32_t end = i;
            for (; end < copyDescNum && copyDescs[sortedIndices[end]].dstTexture == copyDescs[copyIndex].dstTexture; end++) {
                const UploadHostMemoryToTextureDesc& copyDesc = copyDescs[sortedIndices[end]];
                uint32_t width = copyDesc.dstRegion.width == WHOLE_SIZE ? texture.GetSize(0, copyDesc.dstRegion.mipOffset) : copyDesc.dstRegion.width;
                uint32_t rowSize = ((width + formatProps.blockWidth - 1) / formatProps.blockWidth) * formatProps.stride;
                uint32_t rowPitch = copyDesc.srcRowPitch ? copyDesc.srcRowPitch : rowSize;

                VkMemoryToImageCopy region = {VK_STRUCTURE_TYPE_MEMORY_TO_IMAGE_COPY};
                region.pHostPointer = copyDesc.srcData;
                if (copyDesc.srcRowPitch)
                    region.memoryRowLength = copyDesc.srcRowPitch / formatProps.stride * formatProps.blockWidth;
                if (copyDesc.srcSlicePitch)
                    region.memoryImageHeight = copyDesc.srcSlicePitch / rowPitch * formatProps.blockHeight;
                region.imageSubresource = {
                    GetImageAspectFlags(copyDesc.dstRegion.planes, textureDesc.format),
                    copyDesc.dstRegion.mipOffset,
                    copyDesc.dstRegion.layerOffset,
                    1,
                };
                region.imageOffset = {copyDesc.dstRegion.x, copyDesc.dstRegion.y, copyDesc.dstRegion.z};
                region.imageExtent = {
                    width,
                    copyDesc.dstRegion.height == WHOLE_SIZE ? texture.GetSize(1, copyDesc.dstRegion.mipOffset) : copyDesc.dstRegion.height,
                    copyDesc.dstRegion.depth == WHOLE_SIZE ? texture.GetSize(2, copyDesc.dstRegion.mipOffset) : copyDesc.dstRegion.depth,
                };
                regions[regionNum++] = region;
            }

            VkCopyMemoryToImageInfo info = {VK_STRUCTURE_TYPE_COPY_MEMORY_TO_IMAGE_INFO};
            info.dstImage = texture.GetHandle();
            info.dstImageLayout = VK_IMAGE_LAYOUT_GENERAL;
            info.regionCount = regionNum;
            info.pRegions = regions;

            VkResult result = vk.CopyMemoryToImage(*this, &info);
            if (result != VK_SUCCESS)
                return GetResultFromVkResult(result);

            i = end;
        }

        return Result::SUCCESS;
    }

    TransferContextVK* context = nullptr;
    Result result = AcquireTransferContext(queue, context);
    if (result != Result::SUCCESS)
        return result;

    Scratch<HostCopyLayoutVK> layouts = NRI_ALLOCATE_SCRATCH(*this, HostCopyLayoutVK, copyDescNum);
    uint64_t stagingSize = 0;
    for (uint32_t i = 0; i < copyDescNum; i++)
        layouts[i] = GetHostCopyLayout(*(TextureVK*)copyDescs[i].dstTexture, copyDescs[i].dstRegion, stagingSize);

    result = context->EnsureUploadBuffer(stagingSize);
    if (result == Result::SUCCESS) {
        uint8_t* stagingData = (uint8_t*)context->GetUploadBuffer().Map(0, stagingSize);
        if (!stagingData)
            result = Result::FAILURE;

        for (uint32_t i = 0; result == Result::SUCCESS && i < copyDescNum; i++) {
            const UploadHostMemoryToTextureDesc& copyDesc = copyDescs[i];
            const HostCopyLayoutVK& layout = layouts[i];
            uint32_t srcRowPitch = copyDesc.srcRowPitch ? copyDesc.srcRowPitch : layout.rowSize;
            uint32_t srcSlicePitch = copyDesc.srcSlicePitch ? copyDesc.srcSlicePitch : srcRowPitch * layout.rowNum;
            CopyTextureData(stagingData + layout.dataLayout.offset, layout.dataLayout.rowPitch, layout.slicePitch, copyDesc.srcData, srcRowPitch, srcSlicePitch, layout.rowSize, layout.rowNum, layout.depth);
        }

        context->GetUploadBuffer().Unmap();
    }

    CommandBufferVK& commandBuffer = context->GetCommandBuffer();
    if (result == Result::SUCCESS)
        result = commandBuffer.Begin(nullptr);

    Scratch<TextureBarrierDesc> textureBarriers = NRI_ALLOCATE_SCRATCH(*this, TextureBarrierDesc, copyDescNum);
    uint32_t textureBarrierNum = 0;
    if (result == Result::SUCCESS) {
        Scratch<uint32_t> sortedIndices = NRI_ALLOCATE_SCRATCH(*this, uint32_t, copyDescNum);
        for (uint32_t i = 0; i < copyDescNum; i++)
            sortedIndices[i] = i;

        std::sort((uint32_t*)sortedIndices, (uint32_t*)sortedIndices + copyDescNum, [copyDescs](uint32_t a, uint32_t b) {
            const UploadHostMemoryToTextureDesc& copyDescA = copyDescs[a];
            const UploadHostMemoryToTextureDesc& copyDescB = copyDescs[b];
            if (copyDescA.dstTexture != copyDescB.dstTexture)
                return (uintptr_t)copyDescA.dstTexture < (uintptr_t)copyDescB.dstTexture;
            if (copyDescA.dstRegion.layerOffset != copyDescB.dstRegion.layerOffset)
                return copyDescA.dstRegion.layerOffset < copyDescB.dstRegion.layerOffset;

            return copyDescA.dstRegion.mipOffset < copyDescB.dstRegion.mipOffset;
        });

        for (uint32_t i = 0; i < copyDescNum; i++) {
            const UploadHostMemoryToTextureDesc& copyDesc = copyDescs[sortedIndices[i]];
            if (i) {
                const UploadHostMemoryToTextureDesc& previousCopyDesc = copyDescs[sortedIndices[i - 1]];
                if (copyDesc.dstTexture == previousCopyDesc.dstTexture
                    && copyDesc.dstRegion.layerOffset == previousCopyDesc.dstRegion.layerOffset
                    && copyDesc.dstRegion.mipOffset == previousCopyDesc.dstRegion.mipOffset)
                    continue;
            }

            TextureBarrierDesc& barrier = textureBarriers[textureBarrierNum++];
            barrier = {};
            barrier.texture = copyDesc.dstTexture;
            barrier.mipOffset = copyDesc.dstRegion.mipOffset;
            barrier.mipNum = 1;
            barrier.layerOffset = copyDesc.dstRegion.layerOffset;
            barrier.layerNum = 1;
            barrier.planes = copyDesc.dstRegion.planes;
            barrier.before = {AccessBits::HOST_WRITE, Layout::GENERAL, StageBits::HOST};
            barrier.after = {AccessBits::COPY_DESTINATION, Layout::GENERAL, StageBits::COPY};
        }

        BufferBarrierDesc bufferBarrier = {};
        bufferBarrier.buffer = (Buffer*)&context->GetUploadBuffer();
        bufferBarrier.before = {AccessBits::HOST_WRITE, StageBits::HOST};
        bufferBarrier.after = {AccessBits::COPY_SOURCE, StageBits::COPY};

        BarrierDesc barrierDesc = {};
        barrierDesc.buffers = &bufferBarrier;
        barrierDesc.bufferNum = 1;
        barrierDesc.textures = textureBarriers;
        barrierDesc.textureNum = textureBarrierNum;
        commandBuffer.Barrier(barrierDesc);

        Scratch<VkBufferImageCopy2> regions = NRI_ALLOCATE_SCRATCH(*this, VkBufferImageCopy2, copyDescNum);
        Scratch<VkBufferImageCopy> legacyRegions = NRI_ALLOCATE_SCRATCH(*this, VkBufferImageCopy, m_IsSupported.copyCommands2 ? 0 : copyDescNum);
        VkCommandBuffer commandBufferHandle = commandBuffer;
        for (uint32_t begin = 0; begin < copyDescNum;) {
            uint32_t firstCopyIndex = sortedIndices[begin];
            const TextureVK& texture = *(TextureVK*)copyDescs[firstCopyIndex].dstTexture;
            uint32_t end = begin;
            uint32_t regionNum = 0;
            for (; end < copyDescNum && copyDescs[sortedIndices[end]].dstTexture == copyDescs[firstCopyIndex].dstTexture; end++) {
                uint32_t copyIndex = sortedIndices[end];
                const UploadHostMemoryToTextureDesc& copyDesc = copyDescs[copyIndex];
                regions[regionNum] = GetHostCopyBufferImageRegion(texture, copyDesc.dstRegion, layouts[copyIndex]);
                if (!m_IsSupported.copyCommands2)
                    legacyRegions[regionNum] = GetLegacyBufferImageCopyRegion(regions[regionNum]);
                regionNum++;
            }

            if (m_IsSupported.copyCommands2) {
                VkCopyBufferToImageInfo2 info = {VK_STRUCTURE_TYPE_COPY_BUFFER_TO_IMAGE_INFO_2};
                info.srcBuffer = context->GetUploadBuffer().GetHandle();
                info.dstImage = texture.GetHandle();
                info.dstImageLayout = VK_IMAGE_LAYOUT_GENERAL;
                info.regionCount = regionNum;
                info.pRegions = regions;
                vk.CmdCopyBufferToImage2(commandBufferHandle, &info);
            } else {
                vk.CmdCopyBufferToImage(commandBufferHandle, context->GetUploadBuffer().GetHandle(), texture.GetHandle(), VK_IMAGE_LAYOUT_GENERAL, regionNum, legacyRegions);
            }

            begin = end;
        }

        for (uint32_t i = 0; i < textureBarrierNum; i++)
            std::swap(textureBarriers[i].before, textureBarriers[i].after);

        BarrierDesc barrierDescAfter = {};
        barrierDescAfter.textures = textureBarriers;
        barrierDescAfter.textureNum = textureBarrierNum;
        commandBuffer.Barrier(barrierDescAfter);

        result = commandBuffer.End();
    }

    if (result == Result::SUCCESS)
        result = context->SubmitAndWait(queue);

    ReleaseTransferContext(*context);

    return result;
}

Result DeviceVK::ReadbackTextureToHostMemory(QueueVK& queue, const ReadbackTextureToHostMemoryDesc* copyDescs, uint32_t copyDescNum) {
    if (!copyDescNum)
        return Result::SUCCESS;

    const DispatchTable& vk = GetDispatchTable();
    if (m_IsSupported.hostImageCopy) {
        Scratch<VkImageToMemoryCopy> regions = NRI_ALLOCATE_SCRATCH(*this, VkImageToMemoryCopy, copyDescNum);
        for (uint32_t i = 0; i < copyDescNum;) {
            const TextureVK& texture = *(TextureVK*)copyDescs[i].srcTexture;
            const TextureDesc& textureDesc = texture.GetDesc();
            const FormatProps& formatProps = GetFormatProps(textureDesc.format);
            uint32_t regionNum = 0;
            uintptr_t hostRangeBegin = UINTPTR_MAX;
            uintptr_t hostRangeEnd = 0;
            uint32_t end = i;
            for (; end < copyDescNum && copyDescs[end].srcTexture == copyDescs[i].srcTexture; end++) {
                const ReadbackTextureToHostMemoryDesc& copyDesc = copyDescs[end];
                uint32_t width = copyDesc.srcRegion.width == WHOLE_SIZE ? texture.GetSize(0, copyDesc.srcRegion.mipOffset) : copyDesc.srcRegion.width;
                uint32_t height = copyDesc.srcRegion.height == WHOLE_SIZE ? texture.GetSize(1, copyDesc.srcRegion.mipOffset) : copyDesc.srcRegion.height;
                uint32_t depth = copyDesc.srcRegion.depth == WHOLE_SIZE ? texture.GetSize(2, copyDesc.srcRegion.mipOffset) : copyDesc.srcRegion.depth;
                uint32_t rowSize = ((width + formatProps.blockWidth - 1) / formatProps.blockWidth) * formatProps.stride;
                uint32_t rowNum = (height + formatProps.blockHeight - 1) / formatProps.blockHeight;
                uint32_t rowPitch = copyDesc.dstRowPitch ? copyDesc.dstRowPitch : rowSize;
                uint32_t slicePitch = copyDesc.dstSlicePitch ? copyDesc.dstSlicePitch : rowPitch * rowNum;
                uintptr_t regionBegin = (uintptr_t)copyDesc.dstData;
                uintptr_t regionEnd = regionBegin + uint64_t(depth - 1) * slicePitch + uint64_t(rowNum - 1) * rowPitch + rowSize;
                if (regionNum && regionBegin < hostRangeEnd && hostRangeBegin < regionEnd)
                    break;

                VkImageToMemoryCopy region = {VK_STRUCTURE_TYPE_IMAGE_TO_MEMORY_COPY};
                region.imageSubresource = {
                    GetImageAspectFlags(copyDesc.srcRegion.planes, textureDesc.format),
                    copyDesc.srcRegion.mipOffset,
                    copyDesc.srcRegion.layerOffset,
                    1,
                };
                region.imageOffset = {copyDesc.srcRegion.x, copyDesc.srcRegion.y, copyDesc.srcRegion.z};
                region.imageExtent = {width, height, depth};
                region.pHostPointer = copyDesc.dstData;
                if (copyDesc.dstRowPitch)
                    region.memoryRowLength = copyDesc.dstRowPitch / formatProps.stride * formatProps.blockWidth;
                if (copyDesc.dstSlicePitch)
                    region.memoryImageHeight = copyDesc.dstSlicePitch / rowPitch * formatProps.blockHeight;
                regions[regionNum++] = region;

                hostRangeBegin = std::min(hostRangeBegin, regionBegin);
                hostRangeEnd = std::max(hostRangeEnd, regionEnd);
            }

            VkCopyImageToMemoryInfo info = {VK_STRUCTURE_TYPE_COPY_IMAGE_TO_MEMORY_INFO};
            info.srcImage = texture.GetHandle();
            info.srcImageLayout = VK_IMAGE_LAYOUT_GENERAL;
            info.regionCount = regionNum;
            info.pRegions = regions;

            VkResult result = vk.CopyImageToMemory(*this, &info);
            if (result != VK_SUCCESS)
                return GetResultFromVkResult(result);

            i = end;
        }

        return Result::SUCCESS;
    }

    TransferContextVK* context = nullptr;
    Result result = AcquireTransferContext(queue, context);
    if (result != Result::SUCCESS)
        return result;

    Scratch<HostCopyLayoutVK> layouts = NRI_ALLOCATE_SCRATCH(*this, HostCopyLayoutVK, copyDescNum);
    uint64_t stagingSize = 0;
    for (uint32_t i = 0; i < copyDescNum; i++)
        layouts[i] = GetHostCopyLayout(*(TextureVK*)copyDescs[i].srcTexture, copyDescs[i].srcRegion, stagingSize);

    result = context->EnsureReadbackBuffer(stagingSize);

    CommandBufferVK& commandBuffer = context->GetCommandBuffer();
    if (result == Result::SUCCESS)
        result = commandBuffer.Begin(nullptr);

    Scratch<TextureBarrierDesc> textureBarriers = NRI_ALLOCATE_SCRATCH(*this, TextureBarrierDesc, copyDescNum);
    uint32_t textureBarrierNum = 0;
    if (result == Result::SUCCESS) {
        Scratch<uint32_t> sortedIndices = NRI_ALLOCATE_SCRATCH(*this, uint32_t, copyDescNum);
        for (uint32_t i = 0; i < copyDescNum; i++)
            sortedIndices[i] = i;

        std::sort((uint32_t*)sortedIndices, (uint32_t*)sortedIndices + copyDescNum, [copyDescs](uint32_t a, uint32_t b) {
            const ReadbackTextureToHostMemoryDesc& copyDescA = copyDescs[a];
            const ReadbackTextureToHostMemoryDesc& copyDescB = copyDescs[b];
            if (copyDescA.srcTexture != copyDescB.srcTexture)
                return (uintptr_t)copyDescA.srcTexture < (uintptr_t)copyDescB.srcTexture;
            if (copyDescA.srcRegion.layerOffset != copyDescB.srcRegion.layerOffset)
                return copyDescA.srcRegion.layerOffset < copyDescB.srcRegion.layerOffset;

            return copyDescA.srcRegion.mipOffset < copyDescB.srcRegion.mipOffset;
        });

        for (uint32_t i = 0; i < copyDescNum; i++) {
            const ReadbackTextureToHostMemoryDesc& copyDesc = copyDescs[sortedIndices[i]];
            if (i) {
                const ReadbackTextureToHostMemoryDesc& previousCopyDesc = copyDescs[sortedIndices[i - 1]];
                if (copyDesc.srcTexture == previousCopyDesc.srcTexture
                    && copyDesc.srcRegion.layerOffset == previousCopyDesc.srcRegion.layerOffset
                    && copyDesc.srcRegion.mipOffset == previousCopyDesc.srcRegion.mipOffset)
                    continue;
            }

            TextureBarrierDesc& barrier = textureBarriers[textureBarrierNum++];
            barrier = {};
            barrier.texture = copyDesc.srcTexture;
            barrier.mipOffset = copyDesc.srcRegion.mipOffset;
            barrier.mipNum = 1;
            barrier.layerOffset = copyDesc.srcRegion.layerOffset;
            barrier.layerNum = 1;
            barrier.planes = copyDesc.srcRegion.planes;
            barrier.before = {AccessBits::HOST_READ, Layout::GENERAL, StageBits::HOST};
            barrier.after = {AccessBits::COPY_SOURCE, Layout::GENERAL, StageBits::COPY};
        }

        BarrierDesc barrierDesc = {};
        barrierDesc.textures = textureBarriers;
        barrierDesc.textureNum = textureBarrierNum;
        commandBuffer.Barrier(barrierDesc);

        Scratch<VkBufferImageCopy2> regions = NRI_ALLOCATE_SCRATCH(*this, VkBufferImageCopy2, copyDescNum);
        Scratch<VkBufferImageCopy> legacyRegions = NRI_ALLOCATE_SCRATCH(*this, VkBufferImageCopy, m_IsSupported.copyCommands2 ? 0 : copyDescNum);
        VkCommandBuffer commandBufferHandle = commandBuffer;
        for (uint32_t begin = 0; begin < copyDescNum;) {
            uint32_t firstCopyIndex = sortedIndices[begin];
            const TextureVK& texture = *(TextureVK*)copyDescs[firstCopyIndex].srcTexture;
            uint32_t end = begin;
            uint32_t regionNum = 0;
            for (; end < copyDescNum && copyDescs[sortedIndices[end]].srcTexture == copyDescs[firstCopyIndex].srcTexture; end++) {
                uint32_t copyIndex = sortedIndices[end];
                const ReadbackTextureToHostMemoryDesc& copyDesc = copyDescs[copyIndex];
                regions[regionNum] = GetHostCopyBufferImageRegion(texture, copyDesc.srcRegion, layouts[copyIndex]);
                if (!m_IsSupported.copyCommands2)
                    legacyRegions[regionNum] = GetLegacyBufferImageCopyRegion(regions[regionNum]);
                regionNum++;
            }

            if (m_IsSupported.copyCommands2) {
                VkCopyImageToBufferInfo2 info = {VK_STRUCTURE_TYPE_COPY_IMAGE_TO_BUFFER_INFO_2};
                info.srcImage = texture.GetHandle();
                info.srcImageLayout = VK_IMAGE_LAYOUT_GENERAL;
                info.dstBuffer = context->GetReadbackBuffer().GetHandle();
                info.regionCount = regionNum;
                info.pRegions = regions;
                vk.CmdCopyImageToBuffer2(commandBufferHandle, &info);
            } else {
                vk.CmdCopyImageToBuffer(commandBufferHandle, texture.GetHandle(), VK_IMAGE_LAYOUT_GENERAL, context->GetReadbackBuffer().GetHandle(), regionNum, legacyRegions);
            }

            begin = end;
        }

        for (uint32_t i = 0; i < textureBarrierNum; i++)
            std::swap(textureBarriers[i].before, textureBarriers[i].after);

        BufferBarrierDesc bufferBarrier = {};
        bufferBarrier.buffer = (Buffer*)&context->GetReadbackBuffer();
        bufferBarrier.before = {AccessBits::COPY_DESTINATION, StageBits::COPY};
        bufferBarrier.after = {AccessBits::HOST_READ, StageBits::HOST};

        BarrierDesc barrierDescAfter = {};
        barrierDescAfter.buffers = &bufferBarrier;
        barrierDescAfter.bufferNum = 1;
        barrierDescAfter.textures = textureBarriers;
        barrierDescAfter.textureNum = textureBarrierNum;
        commandBuffer.Barrier(barrierDescAfter);

        result = commandBuffer.End();
    }

    if (result == Result::SUCCESS)
        result = context->SubmitAndWait(queue);

    if (result == Result::SUCCESS) {
        const uint8_t* stagingData = (const uint8_t*)context->GetReadbackBuffer().Map(0, stagingSize);
        if (!stagingData)
            result = Result::FAILURE;

        for (uint32_t i = 0; result == Result::SUCCESS && i < copyDescNum; i++) {
            const ReadbackTextureToHostMemoryDesc& copyDesc = copyDescs[i];
            const HostCopyLayoutVK& layout = layouts[i];
            uint32_t dstRowPitch = copyDesc.dstRowPitch ? copyDesc.dstRowPitch : layout.rowSize;
            uint32_t dstSlicePitch = copyDesc.dstSlicePitch ? copyDesc.dstSlicePitch : dstRowPitch * layout.rowNum;
            CopyTextureData(copyDesc.dstData, dstRowPitch, dstSlicePitch, stagingData + layout.dataLayout.offset, layout.dataLayout.rowPitch, layout.slicePitch, layout.rowSize, layout.rowNum, layout.depth);
        }

        context->GetReadbackBuffer().Unmap();
    }

    ReleaseTransferContext(*context);

    return result;
}

NRI_INLINE Result DeviceVK::BindBufferMemory(const BindBufferMemoryDesc* bindBufferMemoryDescs, uint32_t bindBufferMemoryDescNum) {
    Scratch<VkBindBufferMemoryInfo> infos = NRI_ALLOCATE_SCRATCH(*this, VkBindBufferMemoryInfo, bindBufferMemoryDescNum);
    for (uint32_t i = 0; i < bindBufferMemoryDescNum; i++) {
        const BindBufferMemoryDesc& bindBufferMemoryDesc = bindBufferMemoryDescs[i];
        BufferVK& bufferVK = *(BufferVK*)bindBufferMemoryDesc.buffer;
        MemoryVK& memoryVK = *(MemoryVK*)bindBufferMemoryDesc.memory;
        MemoryTypeInfo memoryTypeInfo = Unpack(memoryVK.GetType());
        if (memoryTypeInfo.mustBeDedicated) {
            Result result = memoryVK.CreateDedicated(&bufferVK, nullptr);
            if (result != Result::SUCCESS)
                return result;
        }

        VkBindBufferMemoryInfo& info = infos[i];
        info = {VK_STRUCTURE_TYPE_BIND_BUFFER_MEMORY_INFO};
        info.buffer = bufferVK.GetHandle();
        info.memory = memoryVK.GetHandle();
        info.memoryOffset = memoryVK.GetOffset() + bindBufferMemoryDesc.memoryOffset;
    }

    VkResult vkResult = m_VK.BindBufferMemory2(m_Device, bindBufferMemoryDescNum, infos);
    NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vkBindBufferMemory2");

    for (uint32_t i = 0; i < bindBufferMemoryDescNum; i++) {
        const BindBufferMemoryDesc& bindBufferMemoryDesc = bindBufferMemoryDescs[i];
        BufferVK& bufferVK = *(BufferVK*)bindBufferMemoryDesc.buffer;
        MemoryVK& memoryVK = *(MemoryVK*)bindBufferMemoryDesc.memory;

        bufferVK.BindMemory(memoryVK, bindBufferMemoryDesc.memoryOffset, false);
    }

    return Result::SUCCESS;
}

NRI_INLINE Result DeviceVK::BindTextureMemory(const BindTextureMemoryDesc* bindTextureMemoryDescs, uint32_t bindTextureMemoryDescNum) {
    Scratch<VkBindImageMemoryInfo> infos = NRI_ALLOCATE_SCRATCH(*this, VkBindImageMemoryInfo, bindTextureMemoryDescNum);
    for (uint32_t i = 0; i < bindTextureMemoryDescNum; i++) {
        const BindTextureMemoryDesc& bindTextureMemoryDesc = bindTextureMemoryDescs[i];
        MemoryVK& memoryVK = *(MemoryVK*)bindTextureMemoryDesc.memory;
        TextureVK& textureVK = *(TextureVK*)bindTextureMemoryDesc.texture;
        MemoryTypeInfo memoryTypeInfo = Unpack(memoryVK.GetType());
        if (memoryTypeInfo.mustBeDedicated) {
            Result result = memoryVK.CreateDedicated(nullptr, &textureVK);
            if (result != Result::SUCCESS)
                return result;
        }

        VkBindImageMemoryInfo& info = infos[i];
        info = {VK_STRUCTURE_TYPE_BIND_IMAGE_MEMORY_INFO};
        info.image = textureVK.GetHandle();
        info.memory = memoryVK.GetHandle();
        info.memoryOffset = memoryVK.GetOffset() + bindTextureMemoryDesc.memoryOffset;
    }

    VkResult vkResult = m_VK.BindImageMemory2(m_Device, bindTextureMemoryDescNum, infos);
    NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vkBindImageMemory2");

    return Result::SUCCESS;
}

NRI_INLINE Result DeviceVK::QueryVideoMemoryInfo(MemoryLocation memoryLocation, VideoMemoryInfo& videoMemoryInfo) const {
    videoMemoryInfo = {};

    if (!m_IsSupported.memoryBudget)
        return Result::UNSUPPORTED;

    VkPhysicalDeviceMemoryBudgetPropertiesEXT budgetProps = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};

    VkPhysicalDeviceMemoryProperties2 memoryProps = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2};
    memoryProps.pNext = &budgetProps;

    const auto& vk = GetDispatchTable();
    vk.GetPhysicalDeviceMemoryProperties2(m_PhysicalDevice, &memoryProps);

    bool isLocal = memoryLocation == MemoryLocation::DEVICE || memoryLocation == MemoryLocation::DEVICE_UPLOAD;

    for (uint32_t i = 0; i < GetCountOf(budgetProps.heapBudget); i++) {
        VkDeviceSize size = budgetProps.heapBudget[i];
        bool state = m_MemoryProps.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT;
        if (size && state == isLocal)
            videoMemoryInfo.budgetSize += size;
    }

    for (uint32_t i = 0; i < GetCountOf(budgetProps.heapUsage); i++) {
        VkDeviceSize size = budgetProps.heapUsage[i];
        bool state = m_MemoryProps.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT;
        if (size && state == isLocal)
            videoMemoryInfo.usageSize += size;
    }

    return Result::SUCCESS;
}

NRI_INLINE Result DeviceVK::BindAccelerationStructureMemory(const BindAccelerationStructureMemoryDesc* bindAccelerationStructureMemoryDescs, uint32_t bindAccelerationStructureMemoryDescNum) {
    Scratch<BindBufferMemoryDesc> bufferMemoryBindingDescs = NRI_ALLOCATE_SCRATCH(*this, BindBufferMemoryDesc, bindAccelerationStructureMemoryDescNum);
    for (uint32_t i = 0; i < bindAccelerationStructureMemoryDescNum; i++) {
        const BindAccelerationStructureMemoryDesc& bindAccelerationStructureMemoryDesc = bindAccelerationStructureMemoryDescs[i];
        AccelerationStructureVK& accelerationStructureVK = *(AccelerationStructureVK*)bindAccelerationStructureMemoryDesc.accelerationStructure;
        BindBufferMemoryDesc& desc = bufferMemoryBindingDescs[i];

        desc = {};
        desc.buffer = (Buffer*)accelerationStructureVK.GetBuffer();
        desc.memory = bindAccelerationStructureMemoryDesc.memory;
        desc.memoryOffset = bindAccelerationStructureMemoryDesc.memoryOffset;
    }

    Result result = BindBufferMemory(bufferMemoryBindingDescs, bindAccelerationStructureMemoryDescNum);

    for (uint32_t i = 0; i < bindAccelerationStructureMemoryDescNum && result == Result::SUCCESS; i++) {
        const BindAccelerationStructureMemoryDesc& bindAccelerationStructureMemoryDesc = bindAccelerationStructureMemoryDescs[i];
        AccelerationStructureVK& accelerationStructureVK = *(AccelerationStructureVK*)bindAccelerationStructureMemoryDesc.accelerationStructure;

        result = accelerationStructureVK.BindMemory(nullptr, 0);
    }

    return result;
}

NRI_INLINE Result DeviceVK::BindMicromapMemory(const BindMicromapMemoryDesc* bindMicromapMemoryDescs, uint32_t bindMicromapMemoryDescNum) {
    Scratch<BindBufferMemoryDesc> bindBufferMemoryDescs = NRI_ALLOCATE_SCRATCH(*this, BindBufferMemoryDesc, bindMicromapMemoryDescNum);
    for (uint32_t i = 0; i < bindMicromapMemoryDescNum; i++) {
        const BindMicromapMemoryDesc& bindMicromapMemoryDesc = bindMicromapMemoryDescs[i];
        MicromapVK& micromapVK = *(MicromapVK*)bindMicromapMemoryDesc.micromap;
        BindBufferMemoryDesc& desc = bindBufferMemoryDescs[i];

        desc = {};
        desc.buffer = (Buffer*)micromapVK.GetBuffer();
        desc.memory = bindMicromapMemoryDesc.memory;
        desc.memoryOffset = bindMicromapMemoryDesc.memoryOffset;
    }

    Result result = BindBufferMemory(bindBufferMemoryDescs, bindMicromapMemoryDescNum);

    for (uint32_t i = 0; i < bindMicromapMemoryDescNum && result == Result::SUCCESS; i++) {
        const BindMicromapMemoryDesc& bindMicromapMemoryDesc = bindMicromapMemoryDescs[i];
        MicromapVK& micromap = *(MicromapVK*)bindMicromapMemoryDesc.micromap;

        result = micromap.BindMemory(nullptr, 0);
    }

    return result;
}

#define UPDATE_TEXTURE_SUPPORT_BITS(required, bit) \
    if ((props3.optimalTilingFeatures & (required)) == (required)) \
        supportBits |= bit;

#define UPDATE_BUFFER_SUPPORT_BITS(required, bit) \
    if ((props3.bufferFeatures & (required)) == (required)) \
        supportBits |= bit;

NRI_INLINE FormatSupportBits DeviceVK::GetFormatSupport(Format format) const {
    FormatSupportBits supportBits = FormatSupportBits::UNSUPPORTED;
    VkFormat vkFormat = GetVkFormat(format);
    if (vkFormat == VK_FORMAT_UNDEFINED)
        return FormatSupportBits::UNSUPPORTED;

    VkFormatProperties3 props3 = {VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_3};
    VkFormatProperties2 props2 = {VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2, &props3};
    m_VK.GetPhysicalDeviceFormatProperties2(m_PhysicalDevice, vkFormat, &props2);

    UPDATE_TEXTURE_SUPPORT_BITS(VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_BIT, FormatSupportBits::TEXTURE);
    UPDATE_TEXTURE_SUPPORT_BITS(VK_FORMAT_FEATURE_2_STORAGE_IMAGE_BIT, FormatSupportBits::STORAGE_TEXTURE);
    UPDATE_TEXTURE_SUPPORT_BITS(VK_FORMAT_FEATURE_2_COLOR_ATTACHMENT_BIT, FormatSupportBits::COLOR_ATTACHMENT);
    UPDATE_TEXTURE_SUPPORT_BITS(VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT, FormatSupportBits::DEPTH_STENCIL_ATTACHMENT);
    UPDATE_TEXTURE_SUPPORT_BITS(VK_FORMAT_FEATURE_2_COLOR_ATTACHMENT_BLEND_BIT, FormatSupportBits::BLEND);
    UPDATE_TEXTURE_SUPPORT_BITS(VK_FORMAT_FEATURE_2_STORAGE_IMAGE_ATOMIC_BIT, FormatSupportBits::STORAGE_TEXTURE_ATOMICS);

    const FormatProps& formatProps = GetFormatProps(format);
    if (!formatProps.isDepth && !formatProps.isStencil) {
        VkFormatFeatureFlags2 hostCopyFeatures = m_IsSupported.hostImageCopy
            ? VK_FORMAT_FEATURE_2_HOST_IMAGE_TRANSFER_BIT_EXT
            : (VK_FORMAT_FEATURE_2_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_2_TRANSFER_DST_BIT);
        UPDATE_TEXTURE_SUPPORT_BITS(hostCopyFeatures, FormatSupportBits::HOST_COPY);
    }

    UPDATE_BUFFER_SUPPORT_BITS(VK_FORMAT_FEATURE_2_UNIFORM_TEXEL_BUFFER_BIT, FormatSupportBits::BUFFER);
    UPDATE_BUFFER_SUPPORT_BITS(VK_FORMAT_FEATURE_2_STORAGE_TEXEL_BUFFER_BIT, FormatSupportBits::STORAGE_BUFFER);
    UPDATE_BUFFER_SUPPORT_BITS(VK_FORMAT_FEATURE_2_VERTEX_BUFFER_BIT, FormatSupportBits::VERTEX_BUFFER);
    UPDATE_BUFFER_SUPPORT_BITS(VK_FORMAT_FEATURE_2_STORAGE_TEXEL_BUFFER_ATOMIC_BIT, FormatSupportBits::STORAGE_BUFFER_ATOMICS);

    // Integer color formats can be resolved only with "SAMPLE_ZERO", which "vkCmdResolveImage" guarantees only with "maintenance10" and
    // legacy render passes can't express (no resolve modes for color)
    bool isSampleZeroColorResolveSupported = m_IsSupported.maintenance10 && m_IsSupported.dynamicRendering;
    if ((supportBits & FormatSupportBits::COLOR_ATTACHMENT) && (!formatProps.isInteger || isSampleZeroColorResolveSupported))
        supportBits |= FormatSupportBits::MULTISAMPLE_RESOLVE;
    if ((supportBits & FormatSupportBits::DEPTH_STENCIL_ATTACHMENT) && m_IsSupported.maintenance10)
        supportBits |= FormatSupportBits::MULTISAMPLE_RESOLVE;

    if ((props3.optimalTilingFeatures | props3.bufferFeatures) & VK_FORMAT_FEATURE_2_STORAGE_READ_WITHOUT_FORMAT_BIT)
        supportBits |= FormatSupportBits::STORAGE_READ_WITHOUT_FORMAT;

    if ((props3.optimalTilingFeatures | props3.bufferFeatures) & VK_FORMAT_FEATURE_2_STORAGE_WRITE_WITHOUT_FORMAT_BIT)
        supportBits |= FormatSupportBits::STORAGE_WRITE_WITHOUT_FORMAT;

    VkPhysicalDeviceImageFormatInfo2 imageInfo = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2};
    imageInfo.format = vkFormat;
    imageInfo.type = VK_IMAGE_TYPE_2D;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.flags = 0; // TODO: kinda needed, but unknown here

    imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (supportBits & FormatSupportBits::TEXTURE)
        imageInfo.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
    if (supportBits & FormatSupportBits::DEPTH_STENCIL_ATTACHMENT)
        imageInfo.usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    if (supportBits & FormatSupportBits::COLOR_ATTACHMENT)
        imageInfo.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

    VkImageFormatProperties2 imageProps = {VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2};
    m_VK.GetPhysicalDeviceImageFormatProperties2(m_PhysicalDevice, &imageInfo, &imageProps);

    if (imageProps.imageFormatProperties.sampleCounts & VK_SAMPLE_COUNT_2_BIT)
        supportBits |= FormatSupportBits::MULTISAMPLE_2X;
    if (imageProps.imageFormatProperties.sampleCounts & VK_SAMPLE_COUNT_4_BIT)
        supportBits |= FormatSupportBits::MULTISAMPLE_4X;

    if (imageProps.imageFormatProperties.sampleCounts & VK_SAMPLE_COUNT_8_BIT)
        supportBits |= FormatSupportBits::MULTISAMPLE_8X;

    // Sparse depth-stencil textures are not exposed
    if (m_Desc.tiers.sparseResources && (supportBits & FormatSupportBits::TEXTURE) && !formatProps.isDepth && !formatProps.isStencil) {
        TextureDesc textureDesc = {};
        textureDesc.type = TextureType::TEXTURE_2D;
        textureDesc.usage = TextureUsageBits::SPARSE | TextureUsageBits::SHADER_RESOURCE;
        textureDesc.format = format;
        textureDesc.width = 1;

        if (IsSparseTextureSupported(FixTextureDesc(textureDesc)))
            supportBits |= FormatSupportBits::SPARSE;

        textureDesc.type = TextureType::TEXTURE_3D;

        if (m_Desc.tiers.sparseResources >= 3 && IsSparseTextureSupported(FixTextureDesc(textureDesc)))
            supportBits |= FormatSupportBits::SPARSE_3D;
    }

    return supportBits;
}

#undef UPDATE_TEXTURE_SUPPORT_BITS
#undef UPDATE_BUFFER_SUPPORT_BITS

NRI_INLINE VkVideoCodecOperationFlagsKHR DeviceVK::GetVideoCodecOperations(bool decode, bool encode) const {
    VkVideoCodecOperationFlagsKHR operations = 0;
    operations |= decode ? m_VideoCodecOperations[(size_t)QueueType::VIDEO_DECODE] : 0;
    operations |= encode ? m_VideoCodecOperations[(size_t)QueueType::VIDEO_ENCODE] : 0;

    if (!m_IsSupported.videoEncodeAV1)
        operations &= ~VK_VIDEO_CODEC_OPERATION_ENCODE_AV1_BIT_KHR;

    return operations;
}

void DeviceVK::ReleaseTransferContext(TransferContextVK& context) {
    context.Trim();

    ExclusiveScope lock(m_TransferContextLock);
    context.SetInUse(false);
}

void DeviceVK::FilterInstanceLayers(Vector<const char*>& layers) {
    uint32_t layerNum = 0;
    m_VK.EnumerateInstanceLayerProperties(&layerNum, nullptr);

    Vector<VkLayerProperties> supportedLayers(layerNum, GetStdAllocator());
    m_VK.EnumerateInstanceLayerProperties(&layerNum, supportedLayers.data());

    for (size_t i = 0; i < layers.size(); i++) {
        bool found = false;
        for (uint32_t j = 0; j < layerNum && !found; j++) {
            if (strcmp(supportedLayers[j].layerName, layers[i]) == 0)
                found = true;
        }

        if (!found)
            layers.erase(layers.begin() + i--);
    }
}

void DeviceVK::ProcessInstanceExtensions(Vector<const char*>& desiredInstanceExts) {
    // Query extensions
    uint32_t extensionNum = 0;
    m_VK.EnumerateInstanceExtensionProperties(nullptr, &extensionNum, nullptr);

    Vector<VkExtensionProperties> supportedExts(extensionNum, GetStdAllocator());
    m_VK.EnumerateInstanceExtensionProperties(nullptr, &extensionNum, supportedExts.data());

    if constexpr (VERBOSE) {
        NRI_REPORT_INFO(this, "Supported instance extensions:");
        for (const VkExtensionProperties& props : supportedExts)
            NRI_REPORT_INFO(this, "    %s (v%u)", props.extensionName, props.specVersion);
    }

#ifdef __APPLE__
    // Mandatory
    desiredInstanceExts.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
    desiredInstanceExts.push_back(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);
#endif

    // Optional
    if (IsExtensionSupported(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME, supportedExts))
        desiredInstanceExts.push_back(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME);

    if (IsExtensionSupported(VK_KHR_SURFACE_EXTENSION_NAME, supportedExts)) {
        desiredInstanceExts.push_back(VK_KHR_SURFACE_EXTENSION_NAME);

#ifdef VK_USE_PLATFORM_WIN32_KHR
        desiredInstanceExts.push_back(VK_KHR_WIN32_SURFACE_EXTENSION_NAME);
#endif
#ifdef VK_USE_PLATFORM_XLIB_KHR
        desiredInstanceExts.push_back(VK_KHR_XLIB_SURFACE_EXTENSION_NAME);
#endif
#ifdef VK_USE_PLATFORM_WAYLAND_KHR
        desiredInstanceExts.push_back(VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME);
#endif
#ifdef VK_USE_PLATFORM_METAL_EXT
        desiredInstanceExts.push_back(VK_EXT_METAL_SURFACE_EXTENSION_NAME);
#endif
#ifdef VK_USE_PLATFORM_ANDROID_KHR
        desiredInstanceExts.push_back(VK_KHR_ANDROID_SURFACE_EXTENSION_NAME);
#endif
    }

    if (IsExtensionSupported(VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME, supportedExts))
        desiredInstanceExts.push_back(VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME);

    if (IsExtensionSupported(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME, supportedExts))
        desiredInstanceExts.push_back(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME);

    if (IsExtensionSupported(VK_EXT_DEBUG_UTILS_EXTENSION_NAME, supportedExts))
        desiredInstanceExts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
}

void DeviceVK::ProcessDeviceExtensions(Vector<const char*>& desiredDeviceExts, bool disableRayTracing, DeviceLostInfoLevel deviceLostInfoLevel) {
    // Query extensions
    uint32_t extensionNum = 0;
    m_VK.EnumerateDeviceExtensionProperties(m_PhysicalDevice, nullptr, &extensionNum, nullptr);

    Vector<VkExtensionProperties> supportedExts(extensionNum, GetStdAllocator());
    m_VK.EnumerateDeviceExtensionProperties(m_PhysicalDevice, nullptr, &extensionNum, supportedExts.data());

    if constexpr (VERBOSE) {
        NRI_REPORT_INFO(this, "Supported device extensions:");
        for (const VkExtensionProperties& props : supportedExts)
            NRI_REPORT_INFO(this, "    %s (v%u)", props.extensionName, props.specVersion);
    }

#ifdef __APPLE__
    APPEND_EXT(true, VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME);
#endif

    APPEND_EXT(m_MinorVersion < 3, VK_KHR_COPY_COMMANDS_2_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 3, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 3, VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 3, VK_KHR_MAINTENANCE_4_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 3, VK_KHR_FORMAT_FEATURE_FLAGS_2_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 3, VK_KHR_SHADER_INTEGER_DOT_PRODUCT_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 3, VK_EXT_IMAGE_ROBUSTNESS_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 3, VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME); // TODO: there are 2 and 3 versions...
    APPEND_EXT(m_MinorVersion < 3, VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 3, VK_EXT_PIPELINE_CREATION_CACHE_CONTROL_EXTENSION_NAME);

    APPEND_EXT(m_MinorVersion < 4, VK_KHR_LINE_RASTERIZATION_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 4, VK_KHR_MAINTENANCE_5_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 4, VK_KHR_VERTEX_ATTRIBUTE_DIVISOR_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 4, VK_KHR_EXTENDED_FLAGS_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 4, VK_KHR_MAINTENANCE_6_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 4, VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 4, VK_KHR_DYNAMIC_RENDERING_LOCAL_READ_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 4, VK_KHR_LOAD_STORE_OP_NONE_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 4, VK_EXT_PIPELINE_ROBUSTNESS_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 4, VK_EXT_HOST_IMAGE_COPY_EXTENSION_NAME);
    APPEND_EXT(m_MinorVersion < 4, VK_EXT_LOAD_STORE_OP_NONE_EXTENSION_NAME);

    APPEND_EXT(!disableRayTracing, VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
    APPEND_EXT(!disableRayTracing, VK_KHR_RAY_QUERY_EXTENSION_NAME);
    APPEND_EXT(!disableRayTracing, VK_KHR_RAY_TRACING_MAINTENANCE_1_EXTENSION_NAME);
    APPEND_EXT(!disableRayTracing, VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME);
    APPEND_EXT(!disableRayTracing, VK_KHR_RAY_TRACING_POSITION_FETCH_EXTENSION_NAME);
    APPEND_EXT(!disableRayTracing, VK_EXT_OPACITY_MICROMAP_EXTENSION_NAME);
    APPEND_EXT(!disableRayTracing, VK_EXT_RAY_TRACING_INVOCATION_REORDER_EXTENSION_NAME);

    APPEND_EXT(deviceLostInfoLevel != DeviceLostInfoLevel::NONE, VK_EXT_DEVICE_FAULT_EXTENSION_NAME);

    // Shared handles (skipped if the app already asked for them via "vkExtensions")
#ifdef VK_USE_PLATFORM_WIN32_KHR
    APPEND_EXT(!IsExtensionSupported(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, desiredDeviceExts), VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME);
    APPEND_EXT(!IsExtensionSupported(VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME, desiredDeviceExts), VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME);
#else
    APPEND_EXT(!IsExtensionSupported(VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME, desiredDeviceExts), VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME);
    APPEND_EXT(!IsExtensionSupported(VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME, desiredDeviceExts), VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME);
#endif

    APPEND_EXT(true, VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_FRAGMENT_SHADER_BARYCENTRIC_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_FRAGMENT_SHADING_RATE_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_MAINTENANCE_7_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_MAINTENANCE_8_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_MAINTENANCE_9_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_MAINTENANCE_10_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_PRESENT_ID_2_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_PRESENT_WAIT_2_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_SHADER_CLOCK_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_SHADER_UNTYPED_POINTERS_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    APPEND_EXT(true, VK_GOOGLE_DISPLAY_TIMING_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_UNIFIED_IMAGE_LAYOUTS_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_SAMPLER_YCBCR_CONVERSION_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_VIDEO_QUEUE_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_VIDEO_DECODE_QUEUE_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_DESCRIPTOR_HEAP_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_VIDEO_DECODE_H264_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_VIDEO_DECODE_H265_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_VIDEO_DECODE_AV1_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_VIDEO_ENCODE_QUEUE_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_VIDEO_ENCODE_H264_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_VIDEO_ENCODE_H265_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_VIDEO_ENCODE_AV1_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_VIDEO_MAINTENANCE_1_EXTENSION_NAME);
    APPEND_EXT(true, VK_KHR_VIDEO_MAINTENANCE_2_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_CALIBRATED_TIMESTAMPS_EXTENSION_NAME); // TODO: use KHR (currently coverage is lower)
    APPEND_EXT(true, VK_KHR_CALIBRATED_TIMESTAMPS_EXTENSION_NAME); // required by "VK_EXT_present_timing"
    APPEND_EXT(true, VK_EXT_CONSERVATIVE_RASTERIZATION_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_CUSTOM_BORDER_COLOR_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_FRAGMENT_SHADER_INTERLOCK_EXTENSION_NAME);
#ifndef _WIN32
    APPEND_EXT(true, VK_EXT_HDR_METADATA_EXTENSION_NAME);
#endif
    APPEND_EXT(true, VK_EXT_IMAGE_SLICED_VIEW_OF_3D_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
#if NRI_ENABLE_LOADER_EXTENSION
    APPEND_EXT(true, VK_EXT_MEMORY_DECOMPRESSION_EXTENSION_NAME);
#endif
    APPEND_EXT(true, VK_EXT_MEMORY_PRIORITY_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_MESH_SHADER_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_PRESENT_MODE_FIFO_LATEST_READY_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_PRESENT_TIMING_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_ROBUSTNESS_2_EXTENSION_NAME); // TODO: use KHR (currently coverage is lower)
    APPEND_EXT(true, VK_EXT_SAMPLE_LOCATIONS_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_SHADER_ATOMIC_FLOAT_2_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_SHADER_ATOMIC_FLOAT_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_ZERO_INITIALIZE_DEVICE_MEMORY_EXTENSION_NAME);
    APPEND_EXT(true, VK_EXT_MUTABLE_DESCRIPTOR_TYPE_EXTENSION_NAME);
    APPEND_EXT(true, VK_NVX_BINARY_IMPORT_EXTENSION_NAME);
    APPEND_EXT(true, VK_NVX_IMAGE_VIEW_HANDLE_EXTENSION_NAME);
    APPEND_EXT(IsExtensionSupported(VK_KHR_PRESENT_ID_2_EXTENSION_NAME, desiredDeviceExts), VK_NV_LOW_LATENCY_2_EXTENSION_NAME);
    APPEND_EXT(!IsExtensionSupported(VK_NV_LOW_LATENCY_2_EXTENSION_NAME, desiredDeviceExts), VK_AMD_ANTI_LAG_EXTENSION_NAME);
}

void DeviceVK::ReportMemoryTypes() {
    String text(GetStdAllocator());

    NRI_REPORT_INFO(this, "Memory heaps:");
    for (uint32_t i = 0; i < m_MemoryProps.memoryHeapCount; i++) {
        text.clear();

        if (m_MemoryProps.memoryHeaps[i].flags == 0)
            text += "*SYSMEM* ";
        if (m_MemoryProps.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
            text += "DEVICE_LOCAL_BIT ";
        if (m_MemoryProps.memoryHeaps[i].flags & VK_MEMORY_HEAP_MULTI_INSTANCE_BIT)
            text += "MULTI_INSTANCE_BIT ";

        double size = double(m_MemoryProps.memoryHeaps[i].size) / (1024.0 * 1024.0);
        NRI_REPORT_INFO(this, "  Heap #%u: %.f Mb - %s", i, size, text.c_str());
    }

    NRI_REPORT_INFO(this, "Memory types:");
    for (uint32_t i = 0; i < m_MemoryProps.memoryTypeCount; i++) {
        text.clear();

        NRI_REPORT_INFO(this, "  Memory type #%u", i);
        NRI_REPORT_INFO(this, "    Heap #%u", m_MemoryProps.memoryTypes[i].heapIndex);

        VkMemoryPropertyFlags flags = m_MemoryProps.memoryTypes[i].propertyFlags;
        if (flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)
            text += "DEVICE_LOCAL_BIT ";
        if (flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)
            text += "HOST_VISIBLE_BIT ";
        if (flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)
            text += "HOST_COHERENT_BIT ";
        if (flags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT)
            text += "HOST_CACHED_BIT ";
        if (flags & VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT)
            text += "LAZILY_ALLOCATED_BIT ";
        if (flags & VK_MEMORY_PROPERTY_PROTECTED_BIT)
            text += "PROTECTED_BIT ";
        if (flags & VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD)
            text += "DEVICE_COHERENT_BIT_AMD ";
        if (flags & VK_MEMORY_PROPERTY_DEVICE_UNCACHED_BIT_AMD)
            text += "DEVICE_UNCACHED_BIT_AMD ";
        if (flags & VK_MEMORY_PROPERTY_RDMA_CAPABLE_BIT_NV)
            text += "RDMA_CAPABLE_BIT_NV ";

        if (!text.empty())
            NRI_REPORT_INFO(this, "    %s", text.c_str());
    }
}

Result DeviceVK::AcquireTransferContext(QueueVK& queue, TransferContextVK*& context) {
    ExclusiveScope lock(m_TransferContextLock);

    for (TransferContextVK* candidate : m_TransferContexts) {
        if (!candidate->IsInUse() && candidate->GetFamilyIndex() == queue.GetFamilyIndex() && candidate->TryRecover()) {
            candidate->SetInUse(true);
            context = candidate;

            return Result::SUCCESS;
        }
    }

    Result result = CreateImplementation<TransferContextVK>(context, queue);
    if (result != Result::SUCCESS)
        return result;

    context->SetInUse(true);
    m_TransferContexts.push_back(context);

    return Result::SUCCESS;
}

Result DeviceVK::CreateInstance(bool enableGraphicsAPIValidation, bool enableVKSynchronizationValidation, const Vector<const char*>& desiredInstanceExts, const void* instanceCreateInfoNext) {
    Vector<const char*> layers(GetStdAllocator());
    if (enableGraphicsAPIValidation)
        layers.push_back("VK_LAYER_KHRONOS_validation");

    FilterInstanceLayers(layers);

    PFN_vkEnumerateInstanceVersion vkEnumerateInstanceVersion = (PFN_vkEnumerateInstanceVersion)m_VK.GetInstanceProcAddr(VK_NULL_HANDLE, "vkEnumerateInstanceVersion");
    NRI_RETURN_ON_FAILURE(this, vkEnumerateInstanceVersion, Result::UNSUPPORTED, "Vulkan 1.0 loader is not supported");

    uint32_t instanceVersion = 0;
    VkResult vkResult = vkEnumerateInstanceVersion(&instanceVersion);
    NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vkEnumerateInstanceVersion");

    VkApplicationInfo appInfo = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
    appInfo.apiVersion = std::clamp(instanceVersion, VK_API_VERSION_1_2, VK_API_VERSION_1_4);
    m_InstanceVersion = appInfo.apiVersion;

    const VkValidationFeatureEnableEXT enabledValidationFeatures[] = {
        VK_VALIDATION_FEATURE_ENABLE_DEBUG_PRINTF_EXT,
        VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT,
    };

    VkInstanceCreateInfo instanceCreateInfo = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
#ifdef __APPLE__
    instanceCreateInfo.flags = (VkInstanceCreateFlags)VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR,
#endif
    instanceCreateInfo.pApplicationInfo = &appInfo;
    instanceCreateInfo.enabledLayerCount = (uint32_t)layers.size();
    instanceCreateInfo.ppEnabledLayerNames = layers.data();
    instanceCreateInfo.enabledExtensionCount = (uint32_t)desiredInstanceExts.size();
    instanceCreateInfo.ppEnabledExtensionNames = desiredInstanceExts.data();
    PNEXTCHAIN_DECLARE(instanceCreateInfo.pNext);

    VkDebugUtilsMessengerCreateInfoEXT messengerCreateInfo = {VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    messengerCreateInfo.pUserData = this;
    messengerCreateInfo.pfnUserCallback = MessageCallback;
    messengerCreateInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT
        | VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT
        | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT
        | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    messengerCreateInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT
        | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT
        | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;

    PNEXTCHAIN_APPEND_STRUCT(messengerCreateInfo);

    VkValidationFeaturesEXT validationFeatures = {VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT};
    validationFeatures.enabledValidationFeatureCount = enableVKSynchronizationValidation ? GetCountOf(enabledValidationFeatures) : 1;
    validationFeatures.pEnabledValidationFeatures = enabledValidationFeatures;

    if (enableGraphicsAPIValidation)
        PNEXTCHAIN_APPEND_STRUCT(validationFeatures);

    // Caller's structures go last
    *_tail = instanceCreateInfoNext;

    vkResult = m_VK.CreateInstance(&instanceCreateInfo, m_AllocationCallbackPtr, &m_Instance);
    NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vkCreateInstance");

    if (enableGraphicsAPIValidation) {
        PFN_vkCreateDebugUtilsMessengerEXT vkCreateDebugUtilsMessengerEXT = (PFN_vkCreateDebugUtilsMessengerEXT)m_VK.GetInstanceProcAddr(m_Instance, "vkCreateDebugUtilsMessengerEXT");
        vkResult = vkCreateDebugUtilsMessengerEXT(m_Instance, &messengerCreateInfo, m_AllocationCallbackPtr, &m_Messenger);

        NRI_RETURN_ON_BAD_VKRESULT(this, vkResult, "vkCreateDebugUtilsMessengerEXT");
    }

    return Result::SUCCESS;
}

#define MERGE_TOKENS2(a, b)    a##b
#define MERGE_TOKENS3(a, b, c) a##b##c

#define GET_DEVICE_OPTIONAL_CORE_FUNC(name) \
    { \
        /* Core */ \
        m_VK.name = (PFN_vk##name)m_VK.GetDeviceProcAddr(m_Device, NRI_STRINGIFY(MERGE_TOKENS2(vk, name))); \
        /* KHR */ \
        if (!m_VK.name) \
            m_VK.name = (PFN_vk##name)m_VK.GetDeviceProcAddr(m_Device, NRI_STRINGIFY(MERGE_TOKENS3(vk, name, KHR))); \
        /* EXT (some extensions were promoted to core from EXT bypassing KHR status) */ \
        if (!m_VK.name) \
            m_VK.name = (PFN_vk##name)m_VK.GetDeviceProcAddr(m_Device, NRI_STRINGIFY(MERGE_TOKENS3(vk, name, EXT))); \
    }

#define GET_DEVICE_CORE_FUNC(name) \
    { \
        GET_DEVICE_OPTIONAL_CORE_FUNC(name); \
        if (!m_VK.name) { \
            NRI_REPORT_ERROR(this, "Failed to get device function: '%s'", NRI_STRINGIFY(MERGE_TOKENS2(vk, name))); \
            return Result::UNSUPPORTED; \
        } \
    }

#define GET_DEVICE_FUNC(name) \
    { \
        m_VK.name = (PFN_vk##name)m_VK.GetDeviceProcAddr(m_Device, NRI_STRINGIFY(MERGE_TOKENS2(vk, name))); \
        if (!m_VK.name) { \
            NRI_REPORT_ERROR(this, "Failed to get device function: '%s'", NRI_STRINGIFY(MERGE_TOKENS2(vk, name))); \
            return Result::UNSUPPORTED; \
        } \
    }

#define GET_INSTANCE_FUNC(name) \
    { \
        m_VK.name = (PFN_vk##name)m_VK.GetInstanceProcAddr(m_Instance, NRI_STRINGIFY(MERGE_TOKENS2(vk, name))); \
        if (!m_VK.name) { \
            NRI_REPORT_ERROR(this, "Failed to get instance function: '%s'", NRI_STRINGIFY(MERGE_TOKENS2(vk, name))); \
            return Result::UNSUPPORTED; \
        } \
    }

Result DeviceVK::ResolvePreInstanceDispatchTable() {
    m_VK = {};

    m_VK.GetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)GetSharedLibraryFunction(*m_Loader, "vkGetInstanceProcAddr");
    if (!m_VK.GetInstanceProcAddr) {
        NRI_REPORT_ERROR(this, "Failed to get 'vkGetInstanceProcAddr'");
        return Result::UNSUPPORTED;
    }

    GET_INSTANCE_FUNC(CreateInstance);
    GET_INSTANCE_FUNC(EnumerateInstanceExtensionProperties);
    GET_INSTANCE_FUNC(EnumerateInstanceLayerProperties);

    return Result::SUCCESS;
}

Result DeviceVK::ResolveInstanceDispatchTable(const Vector<const char*>& desiredInstanceExts) {
    GET_INSTANCE_FUNC(GetDeviceProcAddr);
    GET_INSTANCE_FUNC(DestroyInstance);
    GET_INSTANCE_FUNC(DestroyDevice);
    GET_INSTANCE_FUNC(GetPhysicalDeviceMemoryProperties2);
    GET_INSTANCE_FUNC(GetDeviceGroupPeerMemoryFeatures);
    GET_INSTANCE_FUNC(GetPhysicalDeviceFormatProperties2);
    GET_INSTANCE_FUNC(GetPhysicalDeviceImageFormatProperties2);
    GET_INSTANCE_FUNC(GetPhysicalDeviceSparseImageFormatProperties2);
    GET_INSTANCE_FUNC(GetPhysicalDeviceExternalBufferProperties);
    GET_INSTANCE_FUNC(GetPhysicalDeviceExternalSemaphoreProperties);
    GET_INSTANCE_FUNC(CreateDevice);
    GET_INSTANCE_FUNC(GetDeviceQueue2);
    GET_INSTANCE_FUNC(EnumeratePhysicalDevices);
    GET_INSTANCE_FUNC(GetPhysicalDeviceProperties2);
    GET_INSTANCE_FUNC(GetPhysicalDeviceFeatures2);
    GET_INSTANCE_FUNC(GetPhysicalDeviceQueueFamilyProperties2);
    GET_INSTANCE_FUNC(EnumerateDeviceExtensionProperties);

    if (IsExtensionSupported(VK_EXT_DEBUG_UTILS_EXTENSION_NAME, desiredInstanceExts)) {
        GET_INSTANCE_FUNC(SetDebugUtilsObjectNameEXT);
        GET_INSTANCE_FUNC(CmdBeginDebugUtilsLabelEXT);
        GET_INSTANCE_FUNC(CmdEndDebugUtilsLabelEXT);
        GET_INSTANCE_FUNC(CmdInsertDebugUtilsLabelEXT);
        GET_INSTANCE_FUNC(QueueBeginDebugUtilsLabelEXT);
        GET_INSTANCE_FUNC(QueueEndDebugUtilsLabelEXT);
        GET_INSTANCE_FUNC(QueueInsertDebugUtilsLabelEXT);
    }

    if (IsExtensionSupported(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME, desiredInstanceExts)) {
        GET_INSTANCE_FUNC(GetPhysicalDeviceSurfaceFormats2KHR);
        GET_INSTANCE_FUNC(GetPhysicalDeviceSurfaceCapabilities2KHR);
    }

    if (IsExtensionSupported(VK_KHR_SURFACE_EXTENSION_NAME, desiredInstanceExts)) {
        GET_INSTANCE_FUNC(GetPhysicalDeviceSurfaceSupportKHR);
        GET_INSTANCE_FUNC(GetPhysicalDeviceSurfacePresentModesKHR);
        GET_INSTANCE_FUNC(DestroySurfaceKHR);

#ifdef VK_USE_PLATFORM_WIN32_KHR
        GET_INSTANCE_FUNC(CreateWin32SurfaceKHR);
#endif
#ifdef VK_USE_PLATFORM_XLIB_KHR
        GET_INSTANCE_FUNC(CreateXlibSurfaceKHR);
#endif
#ifdef VK_USE_PLATFORM_WAYLAND_KHR
        GET_INSTANCE_FUNC(CreateWaylandSurfaceKHR);
#endif
#ifdef VK_USE_PLATFORM_METAL_EXT
        GET_INSTANCE_FUNC(CreateMetalSurfaceEXT);
#endif
#ifdef VK_USE_PLATFORM_ANDROID_KHR
        GET_INSTANCE_FUNC(CreateAndroidSurfaceKHR);
#endif
    }

    return Result::SUCCESS;
}

Result DeviceVK::ResolveDispatchTable(const Vector<const char*>& desiredDeviceExts) {
    GET_DEVICE_CORE_FUNC(CreateBuffer);
    GET_DEVICE_CORE_FUNC(CreateImage);
    GET_DEVICE_CORE_FUNC(CreateBufferView);
    GET_DEVICE_CORE_FUNC(CreateImageView);
    GET_DEVICE_CORE_FUNC(CreateSampler);
    GET_DEVICE_CORE_FUNC(CreateQueryPool);
    GET_DEVICE_CORE_FUNC(CreateCommandPool);
    GET_DEVICE_CORE_FUNC(CreateSemaphore);
    GET_DEVICE_CORE_FUNC(CreateDescriptorPool);
    GET_DEVICE_CORE_FUNC(CreatePipelineLayout);
    GET_DEVICE_CORE_FUNC(CreateDescriptorSetLayout);
    GET_DEVICE_CORE_FUNC(CreateShaderModule);
    GET_DEVICE_CORE_FUNC(CreateFramebuffer);
    GET_DEVICE_CORE_FUNC(CreateGraphicsPipelines);
    GET_DEVICE_CORE_FUNC(CreateComputePipelines);
    GET_DEVICE_CORE_FUNC(CreatePipelineCache);
    GET_DEVICE_CORE_FUNC(DestroyPipelineCache);
    GET_DEVICE_CORE_FUNC(GetPipelineCacheData);
    GET_DEVICE_CORE_FUNC(AllocateMemory);
    GET_DEVICE_CORE_FUNC(DestroyBuffer);
    GET_DEVICE_CORE_FUNC(DestroyImage);
    GET_DEVICE_CORE_FUNC(DestroyBufferView);
    GET_DEVICE_CORE_FUNC(DestroyImageView);
    GET_DEVICE_CORE_FUNC(DestroySampler);
    GET_DEVICE_CORE_FUNC(DestroyFramebuffer);
    GET_DEVICE_CORE_FUNC(DestroyQueryPool);
    GET_DEVICE_CORE_FUNC(DestroyCommandPool);
    GET_DEVICE_CORE_FUNC(DestroySemaphore);
    GET_DEVICE_CORE_FUNC(DestroyDescriptorPool);
    GET_DEVICE_CORE_FUNC(DestroyPipelineLayout);
    GET_DEVICE_CORE_FUNC(DestroyDescriptorSetLayout);
    GET_DEVICE_CORE_FUNC(DestroyShaderModule);
    GET_DEVICE_CORE_FUNC(DestroyRenderPass);
    GET_DEVICE_CORE_FUNC(DestroyPipeline);
    GET_DEVICE_CORE_FUNC(FreeMemory);
    GET_DEVICE_CORE_FUNC(FreeCommandBuffers);
    GET_DEVICE_CORE_FUNC(MapMemory);
    GET_DEVICE_CORE_FUNC(FlushMappedMemoryRanges);
    GET_DEVICE_CORE_FUNC(InvalidateMappedMemoryRanges);
    GET_DEVICE_CORE_FUNC(QueueSubmit);
    GET_DEVICE_CORE_FUNC(QueueWaitIdle);
    GET_DEVICE_CORE_FUNC(QueueBindSparse);
    GET_DEVICE_CORE_FUNC(ResetCommandPool);
    GET_DEVICE_CORE_FUNC(ResetDescriptorPool);
    GET_DEVICE_CORE_FUNC(AllocateCommandBuffers);
    GET_DEVICE_CORE_FUNC(AllocateDescriptorSets);
    GET_DEVICE_CORE_FUNC(UpdateDescriptorSets);
    GET_DEVICE_CORE_FUNC(GetQueryPoolResults);
    GET_DEVICE_CORE_FUNC(BeginCommandBuffer);
    GET_DEVICE_CORE_FUNC(CmdSetDepthBounds);
    GET_DEVICE_CORE_FUNC(CmdSetStencilReference);
    GET_DEVICE_CORE_FUNC(CmdSetBlendConstants);
    GET_DEVICE_CORE_FUNC(CmdSetDepthBias);
    GET_DEVICE_CORE_FUNC(CmdClearAttachments);
    GET_DEVICE_CORE_FUNC(CmdClearColorImage);
    GET_DEVICE_CORE_FUNC(CmdSetViewport);
    GET_DEVICE_CORE_FUNC(CmdSetScissor);
    GET_DEVICE_CORE_FUNC(CmdBindIndexBuffer);
    GET_DEVICE_CORE_FUNC(CmdBindVertexBuffers);
    GET_DEVICE_CORE_FUNC(CmdBindPipeline);
    GET_DEVICE_CORE_FUNC(CmdBindDescriptorSets);
    GET_DEVICE_CORE_FUNC(CmdPushConstants);
    GET_DEVICE_CORE_FUNC(CmdDispatch);
    GET_DEVICE_CORE_FUNC(CmdDispatchIndirect);
    GET_DEVICE_CORE_FUNC(CmdDraw);
    GET_DEVICE_CORE_FUNC(CmdDrawIndexed);
    GET_DEVICE_CORE_FUNC(CmdDrawIndirect);
    GET_DEVICE_CORE_FUNC(CmdDrawIndexedIndirect);
    GET_DEVICE_CORE_FUNC(CmdBeginQuery);
    GET_DEVICE_CORE_FUNC(CmdEndQuery);
    GET_DEVICE_CORE_FUNC(CmdCopyQueryPoolResults);
    GET_DEVICE_CORE_FUNC(CmdCopyBuffer);
    GET_DEVICE_CORE_FUNC(CmdCopyImage);
    GET_DEVICE_CORE_FUNC(CmdResolveImage);
    GET_DEVICE_CORE_FUNC(CmdCopyBufferToImage);
    GET_DEVICE_CORE_FUNC(CmdCopyImageToBuffer);
    GET_DEVICE_CORE_FUNC(CmdResetQueryPool);
    GET_DEVICE_CORE_FUNC(CmdFillBuffer);
    GET_DEVICE_CORE_FUNC(CmdPipelineBarrier);
    GET_DEVICE_CORE_FUNC(CmdWriteTimestamp);
    GET_DEVICE_CORE_FUNC(CmdBeginRenderPass);
    GET_DEVICE_CORE_FUNC(CmdEndRenderPass);
    GET_DEVICE_CORE_FUNC(EndCommandBuffer);

    // v1.1
    GET_DEVICE_CORE_FUNC(BindBufferMemory2);
    GET_DEVICE_CORE_FUNC(BindImageMemory2);
    GET_DEVICE_CORE_FUNC(GetBufferMemoryRequirements2);
    GET_DEVICE_CORE_FUNC(GetImageMemoryRequirements2);
    GET_DEVICE_CORE_FUNC(GetImageSparseMemoryRequirements2);

    // v1.2
    GET_DEVICE_CORE_FUNC(CreateRenderPass2);
    GET_DEVICE_CORE_FUNC(GetSemaphoreCounterValue);
    GET_DEVICE_CORE_FUNC(WaitSemaphores);
    GET_DEVICE_CORE_FUNC(ResetQueryPool);
    GET_DEVICE_CORE_FUNC(GetBufferDeviceAddress);
    GET_DEVICE_CORE_FUNC(CmdDrawIndirectCount);
    GET_DEVICE_CORE_FUNC(CmdDrawIndexedIndirectCount);

    // v1.3 or VK_KHR_synchronization2
    GET_DEVICE_OPTIONAL_CORE_FUNC(QueueSubmit2);
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdPipelineBarrier2);
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdWriteTimestamp2);

    // v1.3 or VK_KHR_copy_commands2
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdCopyBuffer2);
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdCopyImage2);
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdResolveImage2);
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdCopyBufferToImage2);
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdCopyImageToBuffer2);

    // v1.3 or VK_KHR_dynamic_rendering
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdBeginRendering);
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdEndRendering);

    // v1.3 or VK_EXT_extended_dynamic_state
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdBindVertexBuffers2);
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdSetViewportWithCount);
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdSetScissorWithCount);

    // v1.3 or VK_KHR_maintenance4
    GET_DEVICE_OPTIONAL_CORE_FUNC(GetDeviceBufferMemoryRequirements);
    GET_DEVICE_OPTIONAL_CORE_FUNC(GetDeviceImageMemoryRequirements);

    // v1.4 or VK_KHR_push_descriptor
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdPushDescriptorSet);

    // v1.4 or VK_KHR_maintenance5
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdBindIndexBuffer2);

    // v1.4 or VK_KHR_maintenance6
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdBindDescriptorSets2);
    GET_DEVICE_OPTIONAL_CORE_FUNC(CmdPushConstants2);

    // v1.4 or VK_EXT_host_image_copy
    GET_DEVICE_OPTIONAL_CORE_FUNC(CopyMemoryToImage);
    GET_DEVICE_OPTIONAL_CORE_FUNC(CopyImageToMemory);

    if (IsExtensionSupported(VK_KHR_FRAGMENT_SHADING_RATE_EXTENSION_NAME, desiredDeviceExts))
        GET_DEVICE_FUNC(CmdSetFragmentShadingRateKHR);

    if (IsExtensionSupported(VK_KHR_SWAPCHAIN_EXTENSION_NAME, desiredDeviceExts)) {
        GET_DEVICE_FUNC(AcquireNextImage2KHR);
        GET_DEVICE_FUNC(QueuePresentKHR);
        GET_DEVICE_FUNC(CreateSwapchainKHR);
        GET_DEVICE_FUNC(DestroySwapchainKHR);
        GET_DEVICE_FUNC(GetSwapchainImagesKHR);
    }

    if (IsExtensionSupported(VK_EXT_PRESENT_TIMING_EXTENSION_NAME, desiredDeviceExts)) {
        GET_DEVICE_FUNC(SetSwapchainPresentTimingQueueSizeEXT);
        GET_DEVICE_FUNC(GetSwapchainTimingPropertiesEXT);
        GET_DEVICE_FUNC(GetSwapchainTimeDomainPropertiesEXT);
        GET_DEVICE_FUNC(GetPastPresentationTimingEXT);
    }

    if (IsExtensionSupported(VK_GOOGLE_DISPLAY_TIMING_EXTENSION_NAME, desiredDeviceExts))
        GET_DEVICE_FUNC(GetRefreshCycleDurationGOOGLE);

    if (IsExtensionSupported(VK_KHR_PRESENT_WAIT_2_EXTENSION_NAME, desiredDeviceExts))
        GET_DEVICE_FUNC(WaitForPresent2KHR);

#ifndef _WIN32
    if (IsExtensionSupported(VK_EXT_HDR_METADATA_EXTENSION_NAME, desiredDeviceExts))
        GET_DEVICE_FUNC(SetHdrMetadataEXT);
#endif

#ifdef VK_USE_PLATFORM_WIN32_KHR
    if (IsExtensionSupported(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, desiredDeviceExts))
        GET_DEVICE_FUNC(GetMemoryWin32HandlePropertiesKHR);
#endif

#ifdef VK_USE_PLATFORM_WIN32_KHR
    if (IsExtensionSupported(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, desiredDeviceExts))
        GET_DEVICE_FUNC(GetMemoryWin32HandleKHR);
    if (IsExtensionSupported(VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME, desiredDeviceExts))
        GET_DEVICE_FUNC(GetSemaphoreWin32HandleKHR);
#else
    if (IsExtensionSupported(VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME, desiredDeviceExts))
        GET_DEVICE_FUNC(GetMemoryFdKHR);
    if (IsExtensionSupported(VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME, desiredDeviceExts))
        GET_DEVICE_FUNC(GetSemaphoreFdKHR);
#endif

    if (IsExtensionSupported(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME, desiredDeviceExts)) {
        GET_DEVICE_FUNC(CreateAccelerationStructureKHR);
        GET_DEVICE_FUNC(DestroyAccelerationStructureKHR);
        GET_DEVICE_FUNC(GetAccelerationStructureDeviceAddressKHR);
        GET_DEVICE_FUNC(GetAccelerationStructureBuildSizesKHR);
        GET_DEVICE_FUNC(CmdBuildAccelerationStructuresKHR);
        GET_DEVICE_FUNC(CmdCopyAccelerationStructureKHR);
        GET_DEVICE_FUNC(CmdWriteAccelerationStructuresPropertiesKHR);
    }

    if (IsExtensionSupported(VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME, desiredDeviceExts)) {
        GET_DEVICE_FUNC(CreateRayTracingPipelinesKHR);
        GET_DEVICE_FUNC(GetRayTracingShaderGroupHandlesKHR);
        GET_DEVICE_FUNC(CmdTraceRaysKHR);
        GET_DEVICE_FUNC(CmdTraceRaysIndirect2KHR);
    }

    if (IsExtensionSupported(VK_EXT_CALIBRATED_TIMESTAMPS_EXTENSION_NAME, desiredDeviceExts)) {
        GET_INSTANCE_FUNC(GetPhysicalDeviceCalibrateableTimeDomainsEXT);
        GET_DEVICE_FUNC(GetCalibratedTimestampsEXT);
    } else if (IsExtensionSupported(VK_KHR_CALIBRATED_TIMESTAMPS_EXTENSION_NAME, desiredDeviceExts)) {
        // The KHR promotion has the same signatures
        m_VK.GetPhysicalDeviceCalibrateableTimeDomainsEXT = (PFN_vkGetPhysicalDeviceCalibrateableTimeDomainsEXT)m_VK.GetInstanceProcAddr(m_Instance, "vkGetPhysicalDeviceCalibrateableTimeDomainsKHR");
        m_VK.GetCalibratedTimestampsEXT = (PFN_vkGetCalibratedTimestampsEXT)m_VK.GetDeviceProcAddr(m_Device, "vkGetCalibratedTimestampsKHR");
    }

    if (IsExtensionSupported(VK_EXT_DEVICE_FAULT_EXTENSION_NAME, desiredDeviceExts))
        GET_DEVICE_FUNC(GetDeviceFaultInfoEXT);

    if (IsExtensionSupported(VK_EXT_MEMORY_DECOMPRESSION_EXTENSION_NAME, desiredDeviceExts))
        GET_DEVICE_FUNC(CmdDecompressMemoryIndirectCountEXT);

    if (IsExtensionSupported(VK_EXT_OPACITY_MICROMAP_EXTENSION_NAME, desiredDeviceExts)) {
        GET_DEVICE_FUNC(CreateMicromapEXT);
        GET_DEVICE_FUNC(DestroyMicromapEXT);
        GET_DEVICE_FUNC(GetMicromapBuildSizesEXT);
        GET_DEVICE_FUNC(CmdBuildMicromapsEXT);
        GET_DEVICE_FUNC(CmdCopyMicromapEXT);
        GET_DEVICE_FUNC(CmdWriteMicromapsPropertiesEXT);
    }

    if (IsExtensionSupported(VK_EXT_SAMPLE_LOCATIONS_EXTENSION_NAME, desiredDeviceExts)) {
        GET_DEVICE_FUNC(CmdSetSampleLocationsEXT);
    }

    if (IsExtensionSupported(VK_EXT_DESCRIPTOR_HEAP_EXTENSION_NAME, desiredDeviceExts)) {
        GET_DEVICE_FUNC(WriteSamplerDescriptorsEXT);
        GET_DEVICE_FUNC(WriteResourceDescriptorsEXT);
        GET_DEVICE_FUNC(CmdBindSamplerHeapEXT);
        GET_DEVICE_FUNC(CmdBindResourceHeapEXT);
        GET_DEVICE_FUNC(CmdPushDataEXT);

        if (IsExtensionSupported(VK_EXT_CUSTOM_BORDER_COLOR_EXTENSION_NAME, desiredDeviceExts)) {
            GET_DEVICE_FUNC(RegisterCustomBorderColorEXT);
            GET_DEVICE_FUNC(UnregisterCustomBorderColorEXT);
        }
    }

    if (IsExtensionSupported(VK_EXT_MESH_SHADER_EXTENSION_NAME, desiredDeviceExts)) {
        GET_DEVICE_FUNC(CmdDrawMeshTasksEXT);
        GET_DEVICE_FUNC(CmdDrawMeshTasksIndirectEXT);
        GET_DEVICE_FUNC(CmdDrawMeshTasksIndirectCountEXT);
    }

    if (IsExtensionSupported(VK_KHR_VIDEO_QUEUE_EXTENSION_NAME, desiredDeviceExts)) {
        GET_INSTANCE_FUNC(GetPhysicalDeviceVideoCapabilitiesKHR);
        GET_INSTANCE_FUNC(GetPhysicalDeviceVideoFormatPropertiesKHR);
        GET_DEVICE_FUNC(CreateVideoSessionKHR);
        GET_DEVICE_FUNC(DestroyVideoSessionKHR);
        GET_DEVICE_FUNC(GetVideoSessionMemoryRequirementsKHR);
        GET_DEVICE_FUNC(BindVideoSessionMemoryKHR);
        GET_DEVICE_FUNC(CreateVideoSessionParametersKHR);
        GET_DEVICE_FUNC(DestroyVideoSessionParametersKHR);
        GET_DEVICE_FUNC(CmdBeginVideoCodingKHR);
        GET_DEVICE_FUNC(CmdControlVideoCodingKHR);
        GET_DEVICE_FUNC(CmdEndVideoCodingKHR);
    }

    if (IsExtensionSupported(VK_KHR_VIDEO_DECODE_QUEUE_EXTENSION_NAME, desiredDeviceExts))
        GET_DEVICE_FUNC(CmdDecodeVideoKHR);

    if (IsExtensionSupported(VK_KHR_VIDEO_ENCODE_QUEUE_EXTENSION_NAME, desiredDeviceExts)) {
        GET_DEVICE_FUNC(GetEncodedVideoSessionParametersKHR);
        GET_DEVICE_FUNC(CmdEncodeVideoKHR);
    }

    if (IsExtensionSupported(VK_AMD_ANTI_LAG_EXTENSION_NAME, desiredDeviceExts))
        GET_DEVICE_FUNC(AntiLagUpdateAMD);

    if (IsExtensionSupported(VK_NV_LOW_LATENCY_2_EXTENSION_NAME, desiredDeviceExts)) {
        GET_DEVICE_FUNC(GetLatencyTimingsNV);
        GET_DEVICE_FUNC(LatencySleepNV);
        GET_DEVICE_FUNC(SetLatencyMarkerNV);
        GET_DEVICE_FUNC(SetLatencySleepModeNV);
    }

    return Result::SUCCESS;
}

#undef MERGE_TOKENS2
#undef MERGE_TOKENS3
#undef GET_DEVICE_OPTIONAL_CORE_FUNC
#undef GET_DEVICE_CORE_FUNC
#undef GET_DEVICE_FUNC
#undef GET_INSTANCE_FUNC

VkResult DeviceVK::CreateVma() {
    VmaVulkanFunctions vulkanFunctions = {};
    vulkanFunctions.vkGetInstanceProcAddr = m_VK.GetInstanceProcAddr;
    vulkanFunctions.vkGetDeviceProcAddr = m_VK.GetDeviceProcAddr;

    VmaAllocatorCreateInfo allocatorCreateInfo = {};
    allocatorCreateInfo.vulkanApiVersion = VK_MAKE_API_VERSION(0, 1, m_MinorVersion, 0);
    allocatorCreateInfo.physicalDevice = m_PhysicalDevice;
    allocatorCreateInfo.device = m_Device;
    allocatorCreateInfo.instance = m_Instance;
    allocatorCreateInfo.pVulkanFunctions = &vulkanFunctions;
    allocatorCreateInfo.pAllocationCallbacks = m_AllocationCallbackPtr;
    allocatorCreateInfo.preferredLargeHeapBlockSize = 0; // = "VMA_DEFAULT_LARGE_HEAP_BLOCK_SIZE"

    allocatorCreateInfo.flags = 0;
    if (m_IsSupported.memoryBudget)
        allocatorCreateInfo.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;
    if (m_IsSupported.deviceAddress)
        allocatorCreateInfo.flags |= VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
    if (m_IsSupported.memoryPriority)
        allocatorCreateInfo.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_PRIORITY_BIT;
    if (m_IsSupported.maintenance4)
        allocatorCreateInfo.flags |= VMA_ALLOCATOR_CREATE_KHR_MAINTENANCE4_BIT;
    if (m_IsSupported.maintenance5)
        allocatorCreateInfo.flags |= VMA_ALLOCATOR_CREATE_KHR_MAINTENANCE5_BIT;

    return vmaCreateAllocator(&allocatorCreateInfo, &m_Vma);
}

HostCopyLayoutVK DeviceVK::GetHostCopyLayout(const TextureVK& texture, const TextureRegionDesc& region, uint64_t& offset) const {
    const FormatProps& formatProps = GetFormatProps(texture.GetDesc().format);
    uint32_t width = region.width == WHOLE_SIZE ? texture.GetSize(0, region.mipOffset) : region.width;
    uint32_t height = region.height == WHOLE_SIZE ? texture.GetSize(1, region.mipOffset) : region.height;
    uint32_t depth = region.depth == WHOLE_SIZE ? texture.GetSize(2, region.mipOffset) : region.depth;
    uint32_t rowBlockNum = (width + formatProps.blockWidth - 1) / formatProps.blockWidth;
    uint32_t rowNum = (height + formatProps.blockHeight - 1) / formatProps.blockHeight;
    uint32_t rowSize = rowBlockNum * formatProps.stride;
    uint32_t rowPitchAlignment = std::lcm(GetDesc().memoryAlignment.uploadBufferTextureRow, formatProps.stride);
    uint32_t rowPitch = ((rowSize + rowPitchAlignment - 1) / rowPitchAlignment) * rowPitchAlignment;
    uint64_t offsetAlignment = std::lcm((uint64_t)GetDesc().memoryAlignment.uploadBufferTextureSlice, (uint64_t)formatProps.stride);
    offset = ((offset + offsetAlignment - 1) / offsetAlignment) * offsetAlignment;

    HostCopyLayoutVK layout = {};
    layout.dataLayout.offset = offset;
    layout.dataLayout.rowPitch = rowPitch;
    layout.slicePitch = uint64_t(rowPitch) * rowNum;
    layout.rowSize = rowSize;
    layout.rowNum = rowNum;
    layout.depth = depth;

    offset += layout.slicePitch * depth;

    return layout;
}
