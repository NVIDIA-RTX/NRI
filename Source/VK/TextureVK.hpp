// © 2021 NVIDIA Corporation

TextureVK::~TextureVK() {
    if (m_OwnsNativeObjects) {
        const auto& vk = m_Device.GetDispatchTable();

        if (m_VmaAllocation)
            vmaDestroyImage(m_Device.GetVma(), m_Handle, m_VmaAllocation);
        else
            vk.DestroyImage(m_Device, m_Handle, m_Device.GetVkAllocationCallbacks());

        CloseSharedHandle(m_SharedHandle);

        if (m_SharedMemory)
            vk.FreeMemory(m_Device, m_SharedMemory, m_Device.GetVkAllocationCallbacks());
    }
}

Result TextureVK::Create(const TextureDesc& textureDesc) {
    m_Desc = FixTextureDesc(textureDesc);

    VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    m_Device.FillCreateInfo(m_Desc, info);
    m_IsConcurrent = info.sharingMode == VK_SHARING_MODE_CONCURRENT;
    m_Is2DArrayCompatible = (info.flags & VK_IMAGE_CREATE_2D_ARRAY_COMPATIBLE_BIT) != 0;

    VideoResourceProfileListVK videoProfiles = {};
    m_Device.AppendVideoProfileList(m_Desc, info, videoProfiles);

    const auto& vk = m_Device.GetDispatchTable();

    VkExternalMemoryImageCreateInfo externalInfo = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
    externalInfo.handleTypes = SHARED_MEMORY_HANDLE_TYPE;

    if (m_Desc.shared) {
        VkPhysicalDeviceExternalImageFormatInfo externalQuery = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO};
        externalQuery.pNext = info.pNext;
        externalQuery.handleType = SHARED_MEMORY_HANDLE_TYPE;

        VkPhysicalDeviceImageFormatInfo2 query = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2};
        query.pNext = &externalQuery;
        query.format = info.format;
        query.type = info.imageType;
        query.tiling = info.tiling;
        query.usage = info.usage;
        query.flags = info.flags;

        VkExternalImageFormatProperties externalProps = {VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES};
        VkImageFormatProperties2 props = {VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2};
        props.pNext = &externalProps;

        VkResult vkResult = vk.GetPhysicalDeviceImageFormatProperties2(m_Device, &query, &props);
        if (vkResult == VK_ERROR_FORMAT_NOT_SUPPORTED)
            return Result::UNSUPPORTED;
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkGetPhysicalDeviceImageFormatProperties2");

        const VkImageFormatProperties& limits = props.imageFormatProperties;
        if (!(externalProps.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT)
            || !(limits.sampleCounts & info.samples)
            || info.extent.width > limits.maxExtent.width || info.extent.height > limits.maxExtent.height || info.extent.depth > limits.maxExtent.depth
            || info.mipLevels > limits.maxMipLevels || info.arrayLayers > limits.maxArrayLayers)
            return Result::UNSUPPORTED;

        externalInfo.pNext = info.pNext;
        info.pNext = &externalInfo;
    }

    bool isSparseSupported = !(m_Desc.usage & TextureUsageBits::SPARSE) || m_Device.IsSparseTextureSupported(m_Desc);
    NRI_RETURN_ON_FAILURE(&m_Device, isSparseSupported, Result::UNSUPPORTED, "The sparse texture is not supported by the image or sparse image format queries");

    VkImage handle = VK_NULL_HANDLE;
    VkResult vkResult = vk.CreateImage(m_Device, &info, m_Device.GetVkAllocationCallbacks(), &handle);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkCreateImage");

    m_Handle = handle;

    if (m_Desc.usage & TextureUsageBits::SPARSE)
        return InitializeSparse();

    return Result::SUCCESS;
}

Result TextureVK::Create(const TextureVKDesc& textureVKDesc) {
    m_Desc = {};
    m_Desc.type = GetTextureType((VkImageType)textureVKDesc.vkImageType);
    m_Desc.format = VKFormatToNRIFormat((VkFormat)textureVKDesc.vkFormat);
    m_Desc.width = textureVKDesc.width;
    m_Desc.height = textureVKDesc.height;
    m_Desc.depth = textureVKDesc.depth;
    m_Desc.mipNum = textureVKDesc.mipNum;
    m_Desc.layerNum = textureVKDesc.layerNum;
    m_Desc.sampleNum = textureVKDesc.sampleNum;

    if (textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_SAMPLED_BIT)
        m_Desc.usage |= TextureUsageBits::SHADER_RESOURCE;

    if (textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_STORAGE_BIT)
        m_Desc.usage |= TextureUsageBits::SHADER_RESOURCE_STORAGE;

    if (textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
        m_Desc.usage |= TextureUsageBits::COLOR_ATTACHMENT;

    if (textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)
        m_Desc.usage |= TextureUsageBits::DEPTH_STENCIL_ATTACHMENT;

    if (textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR)
        m_Desc.usage |= TextureUsageBits::SHADING_RATE_ATTACHMENT;

    if (textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT)
        m_Desc.usage |= TextureUsageBits::INPUT_ATTACHMENT;

    VkImageUsageFlags hostTransferUsage = m_Device.m_IsSupported.hostImageCopy
        ? VK_IMAGE_USAGE_HOST_TRANSFER_BIT_EXT
        : VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

    if ((textureVKDesc.vkImageUsageFlags & hostTransferUsage) == hostTransferUsage)
        m_Desc.usage |= TextureUsageBits::HOST_TRANSFER;

    if ((textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_VIDEO_DECODE_DST_BIT_KHR) && !(textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_VIDEO_DECODE_DPB_BIT_KHR))
        m_Desc.usage |= TextureUsageBits::VIDEO_DECODE | TextureUsageBits::VIDEO_OUTPUT_ONLY;
    else if (textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_VIDEO_DECODE_DST_BIT_KHR)
        m_Desc.usage |= TextureUsageBits::VIDEO_DECODE;
    else if (textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_VIDEO_DECODE_DPB_BIT_KHR)
        m_Desc.usage |= TextureUsageBits::VIDEO_DECODE | TextureUsageBits::VIDEO_REFERENCE_ONLY;

    if ((textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_VIDEO_ENCODE_SRC_BIT_KHR) && !(textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_VIDEO_ENCODE_DPB_BIT_KHR))
        m_Desc.usage |= TextureUsageBits::VIDEO_ENCODE | TextureUsageBits::VIDEO_OUTPUT_ONLY;
    else if (textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_VIDEO_ENCODE_SRC_BIT_KHR)
        m_Desc.usage |= TextureUsageBits::VIDEO_ENCODE;
    else if (textureVKDesc.vkImageUsageFlags & VK_IMAGE_USAGE_VIDEO_ENCODE_DPB_BIT_KHR)
        m_Desc.usage |= TextureUsageBits::VIDEO_ENCODE | TextureUsageBits::VIDEO_REFERENCE_ONLY;

    m_OwnsNativeObjects = false;
    m_Handle = (VkImage)textureVKDesc.vkImage;
    m_Is2DArrayCompatible = (textureVKDesc.vkImageCreateFlags & VK_IMAGE_CREATE_2D_ARRAY_COMPATIBLE_BIT) != 0;

    if (textureVKDesc.vkImageCreateFlags & VK_IMAGE_CREATE_SPARSE_RESIDENCY_BIT) {
        m_Desc.usage |= TextureUsageBits::SPARSE;

        return InitializeSparse();
    }

    return Result::SUCCESS;
}

Result TextureVK::AllocateAndBindMemory(MemoryLocation memoryLocation, float priority, bool committed) {
    NRI_CHECK(m_Handle, "Unexpected");

    MemoryDesc memoryDesc = {};
    GetMemoryDesc(memoryLocation, memoryDesc);

    MemoryTypeInfo memoryTypeInfo = Unpack(memoryDesc.type);
    if (memoryTypeInfo.mustBeDedicated)
        committed = true;

    if (m_Desc.shared) {
        Result result = m_Device.AllocateSharedMemory(memoryDesc, priority, VK_NULL_HANDLE, m_Handle, m_SharedMemory);
        if (result != Result::SUCCESS)
            return result;

        m_SharedSize = memoryDesc.size;

        VkBindImageMemoryInfo bindImageMemoryInfo = {VK_STRUCTURE_TYPE_BIND_IMAGE_MEMORY_INFO};
        bindImageMemoryInfo.image = m_Handle;
        bindImageMemoryInfo.memory = m_SharedMemory;

        const auto& vk = m_Device.GetDispatchTable();
        VkResult vkResult = vk.BindImageMemory2(m_Device, 1, &bindImageMemoryInfo);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkBindImageMemory2");

        return Result::SUCCESS;
    }

    VkMemoryRequirements memoryRequirements = {};
    memoryRequirements.size = memoryDesc.size;
    memoryRequirements.alignment = memoryDesc.alignment;
    memoryRequirements.memoryTypeBits = 1u << memoryTypeInfo.index;

    VmaAllocationCreateInfo allocationCreateInfo = {};
    allocationCreateInfo.flags = VMA_ALLOCATION_CREATE_STRATEGY_MIN_MEMORY_BIT;
    allocationCreateInfo.flags |= committed ? VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT : VMA_ALLOCATION_CREATE_CAN_ALIAS_BIT;
    allocationCreateInfo.flags |= IsHostVisibleMemory(memoryTypeInfo.location) ? VMA_ALLOCATION_CREATE_MAPPED_BIT : 0;
    allocationCreateInfo.priority = priority * 0.5f + 0.5f;
    allocationCreateInfo.memoryTypeBits = 1u << memoryTypeInfo.index; // "usage, requiredFlags and preferredFlags" not needed because of this

    VmaAllocationInfo allocationInfo = {};

    // Required dedicated allocations must name their resource in "VkMemoryDedicatedAllocateInfo"
    VkResult vkResult = memoryTypeInfo.mustBeDedicated
        ? vmaAllocateMemoryForImage(m_Device.GetVma(), m_Handle, &allocationCreateInfo, &m_VmaAllocation, &allocationInfo)
        : vmaAllocateMemory(m_Device.GetVma(), &memoryRequirements, &allocationCreateInfo, &m_VmaAllocation, &allocationInfo);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vmaAllocateMemory");

    vkResult = vmaBindImageMemory(m_Device.GetVma(), m_VmaAllocation, m_Handle);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vmaBindImageMemory");

    return Result::SUCCESS;
}

Result TextureVK::BindMemory(MemoryVK& memory, uint64_t offset) {
    NRI_CHECK(m_Handle, "Unexpected");
    NRI_CHECK(m_OwnsNativeObjects, "Not for wrapped objects");

    MemoryTypeInfo memoryTypeInfo = Unpack(memory.GetType());
    if (memoryTypeInfo.mustBeDedicated) {
        Result result = memory.CreateDedicated(nullptr, this);
        if (result != Result::SUCCESS)
            return result;
    }

    VkBindImageMemoryInfo bindImageMemoryInfo = {VK_STRUCTURE_TYPE_BIND_IMAGE_MEMORY_INFO};
    bindImageMemoryInfo.image = m_Handle;
    bindImageMemoryInfo.memory = memory.GetHandle();
    bindImageMemoryInfo.memoryOffset = memory.GetOffset() + offset;

    const auto& vk = m_Device.GetDispatchTable();
    VkResult vkResult = vk.BindImageMemory2(m_Device, 1, &bindImageMemoryInfo);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkBindImageMemory2");

    return Result::SUCCESS;
}

NRI_INLINE void TextureVK::SetDebugName(const char* name) {
    m_Device.SetDebugNameToTrivialObject(VK_OBJECT_TYPE_IMAGE, (uint64_t)m_Handle, name);
}

void TextureVK::GetMemoryDesc(MemoryLocation memoryLocation, MemoryDesc& memoryDesc) const {
    VkMemoryDedicatedRequirements dedicatedRequirements = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS};

    VkMemoryRequirements2 requirements = {VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2};
    requirements.pNext = &dedicatedRequirements;

    VkImageMemoryRequirementsInfo2 imageMemoryRequirements = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_REQUIREMENTS_INFO_2};
    imageMemoryRequirements.image = m_Handle;

    const auto& vk = m_Device.GetDispatchTable();
    vk.GetImageMemoryRequirements2(m_Device, &imageMemoryRequirements, &requirements);

    memoryDesc = {};
    m_Device.GetMemoryDesc(memoryLocation, requirements.memoryRequirements, dedicatedRequirements, memoryDesc);
}

void TextureVK::GetSparseDesc(TextureSparseDesc& textureSparseDesc) const {
    const VkSparseImageMemoryRequirements& sparseMemoryRequirements = m_SparseMemoryRequirements;
    const VkExtent3D& granularity = sparseMemoryRequirements.formatProperties.imageGranularity;
    Dim_t standardMipNum = (Dim_t)std::min(sparseMemoryRequirements.imageMipTailFirstLod, (uint32_t)m_Desc.mipNum);

    textureSparseDesc = {};
    textureSparseDesc.tileWidth = (Dim_t)granularity.width;
    textureSparseDesc.tileHeight = (Dim_t)granularity.height;
    textureSparseDesc.tileDepth = (Dim_t)granularity.depth;
    textureSparseDesc.standardMipNum = standardMipNum;
    textureSparseDesc.packedMipNum = m_Desc.mipNum - standardMipNum;
    textureSparseDesc.packedTileNum = textureSparseDesc.packedMipNum ? (uint32_t)(sparseMemoryRequirements.imageMipTailSize / SPARSE_TILE_SIZE) : 0;
}

Result TextureVK::GetSharedHandle(SharedHandle& sharedHandle) const {
    return m_Device.GetSharedMemoryHandle(m_SharedMemory, m_SharedSize, m_SharedHandle, sharedHandle);
}

Result TextureVK::InitializeSparse() {
    VkImageSparseMemoryRequirementsInfo2 sparseInfo = {VK_STRUCTURE_TYPE_IMAGE_SPARSE_MEMORY_REQUIREMENTS_INFO_2};
    sparseInfo.image = m_Handle;

    const auto& vk = m_Device.GetDispatchTable();
    uint32_t requirementNum = 0;
    vk.GetImageSparseMemoryRequirements2(m_Device, &sparseInfo, &requirementNum, nullptr);

    Scratch<VkSparseImageMemoryRequirements2> requirements = NRI_ALLOCATE_SCRATCH(m_Device, VkSparseImageMemoryRequirements2, requirementNum);

    for (uint32_t i = 0; i < requirementNum; i++)
        requirements[i] = {VK_STRUCTURE_TYPE_SPARSE_IMAGE_MEMORY_REQUIREMENTS_2};

    vk.GetImageSparseMemoryRequirements2(m_Device, &sparseInfo, &requirementNum, requirements);

    // NRI exposes color tiles and per-layer mip tails, but no sparse metadata
    bool isColorFound = false;

    for (uint32_t i = 0; i < requirementNum; i++) {
        const VkSparseImageMemoryRequirements& sparseMemoryRequirements = requirements[i].memoryRequirements;
        VkImageAspectFlags aspects = sparseMemoryRequirements.formatProperties.aspectMask;

        NRI_RETURN_ON_FAILURE(&m_Device, !(aspects & VK_IMAGE_ASPECT_METADATA_BIT), Result::UNSUPPORTED, "The sparse texture needs sparse metadata, which is not supported");

        if (aspects & VK_IMAGE_ASPECT_COLOR_BIT) {
            m_SparseMemoryRequirements = sparseMemoryRequirements;
            isColorFound = true;
        }
    }

    VkSparseImageFormatFlags flags = m_SparseMemoryRequirements.formatProperties.flags;
    NRI_RETURN_ON_FAILURE(&m_Device, isColorFound && !(flags & VK_SPARSE_IMAGE_FORMAT_NONSTANDARD_BLOCK_SIZE_BIT), Result::UNSUPPORTED, "The sparse texture has no color aspect in standard sparse blocks");

    // Each layer must have its own mip tail
    bool hasPackedMips = m_SparseMemoryRequirements.imageMipTailFirstLod < m_Desc.mipNum;
    NRI_RETURN_ON_FAILURE(&m_Device, !hasPackedMips || (m_Desc.layerNum == 1) || !(flags & VK_SPARSE_IMAGE_FORMAT_SINGLE_MIPTAIL_BIT), Result::UNSUPPORTED, "The sparse texture array shares one mip tail between layers, which is not supported");

    return Result::SUCCESS;
}
