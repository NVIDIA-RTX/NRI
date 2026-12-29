// © 2021 NVIDIA Corporation

BufferVK::~BufferVK() {
    if (m_OwnsNativeObjects) {
        const auto& vk = m_Device.GetDispatchTable();

        if (m_VmaAllocation)
            vmaDestroyBuffer(m_Device.GetVma(), m_Handle, m_VmaAllocation);
        else
            vk.DestroyBuffer(m_Device, m_Handle, m_Device.GetVkAllocationCallbacks());

        CloseSharedHandle(m_SharedHandle);

        if (m_SharedMemory)
            vk.FreeMemory(m_Device, m_SharedMemory, m_Device.GetVkAllocationCallbacks());
    }
}

void BufferVK::GetMemoryDesc(MemoryLocation memoryLocation, MemoryDesc& memoryDesc) const {
    VkMemoryDedicatedRequirements dedicatedRequirements = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS};
    const auto& vk = m_Device.GetDispatchTable();

    VkMemoryRequirements2 requirements = {VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2};
    requirements.pNext = &dedicatedRequirements;

    VkBufferMemoryRequirementsInfo2 bufferMemoryRequirements = {VK_STRUCTURE_TYPE_BUFFER_MEMORY_REQUIREMENTS_INFO_2};
    bufferMemoryRequirements.buffer = m_Handle;

    vk.GetBufferMemoryRequirements2(m_Device, &bufferMemoryRequirements, &requirements);

    requirements.memoryRequirements.alignment = std::max(requirements.memoryRequirements.alignment, m_MemoryAlignment);

    // Vulkan cannot infer scratch alignment from buffer usage. Honor it explicitly when suballocating
    if (m_Desc.usage & BufferUsageBits::SCRATCH) {
        VkDeviceSize scratchBufferOffset = m_Device.GetDesc().memoryAlignment.scratchBufferOffset;
        requirements.memoryRequirements.alignment = std::max(requirements.memoryRequirements.alignment, scratchBufferOffset);
    }

    memoryDesc = {};
    m_Device.GetMemoryDesc(memoryLocation, requirements.memoryRequirements, dedicatedRequirements, memoryDesc);
}

Result BufferVK::Create(const BufferDesc& bufferDesc) {
    m_Desc = bufferDesc;

    if ((bufferDesc.usage & (BufferUsageBits::VIDEO_DECODE | BufferUsageBits::VIDEO_ENCODE)) && !m_Device.m_IsSupported.videoMaintenance1)
        return Result::UNSUPPORTED;

    VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    FillCreateInfo(info);
    m_IsConcurrent = info.sharingMode == VK_SHARING_MODE_CONCURRENT;

    const auto& vk = m_Device.GetDispatchTable();

    VkExternalMemoryBufferCreateInfo externalInfo = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
    externalInfo.handleTypes = SHARED_MEMORY_HANDLE_TYPE;

    if (m_Desc.shared) {
        VkPhysicalDeviceExternalBufferInfo query = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO};
        query.flags = info.flags;
        query.usage = info.usage;
        query.handleType = SHARED_MEMORY_HANDLE_TYPE;

        VkExternalBufferProperties props = {VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES};
        vk.GetPhysicalDeviceExternalBufferProperties(m_Device, &query, &props);

        if (!(props.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT))
            return Result::UNSUPPORTED;

        externalInfo.pNext = info.pNext;
        info.pNext = &externalInfo;
    }

    VkBuffer handle = VK_NULL_HANDLE;
    VkResult vkResult = vk.CreateBuffer(m_Device, &info, m_Device.GetVkAllocationCallbacks(), &handle);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkCreateBuffer");

    m_Handle = handle;

    // Sparse buffers have an address before any tiles are bound
    if (m_Desc.usage & BufferUsageBits::SPARSE) {
        UpdateDeviceAddress();
        InitializeSparse();

        NRI_RETURN_ON_FAILURE(&m_Device, m_SparseAlignment && (SPARSE_TILE_SIZE % m_SparseAlignment) == 0, Result::UNSUPPORTED, "Sparse buffer blocks (%u bytes) don't divide 'SPARSE_TILE_SIZE'", m_SparseAlignment);
    }

    return Result::SUCCESS;
}

Result BufferVK::Create(const BufferVKDesc& bufferVKDesc) {
    m_OwnsNativeObjects = false;
    m_Handle = (VkBuffer)bufferVKDesc.vkBuffer;
    m_MappedMemory = bufferVKDesc.mappedMemory;
    m_NonCoherentDeviceMemory = (VkDeviceMemory)bufferVKDesc.vkDeviceMemory;
    m_DeviceAddress = (VkDeviceAddress)bufferVKDesc.deviceAddress;

    m_Desc.size = bufferVKDesc.size;
    m_Desc.structureStride = bufferVKDesc.structureStride;

    if (bufferVKDesc.vkBufferCreateFlags & VK_BUFFER_CREATE_SPARSE_RESIDENCY_BIT) {
        m_Desc.usage |= BufferUsageBits::SPARSE;
        InitializeSparse();
    }

    return Result::SUCCESS;
}

Result BufferVK::CreateDescriptorHeap(uint64_t size, uint64_t alignment) {
    m_Desc = {};
    m_Desc.size = size;
    m_IsDescriptorHeap = true;
    m_MemoryAlignment = alignment;

    VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    FillCreateInfo(info);

    const auto& vk = m_Device.GetDispatchTable();
    VkBuffer handle = VK_NULL_HANDLE;
    VkResult vkResult = vk.CreateBuffer(m_Device, &info, m_Device.GetVkAllocationCallbacks(), &handle);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkCreateBuffer");

    m_Handle = handle;

    return AllocateAndBindMemory(MemoryLocation::DEVICE_UPLOAD, 1.0f, true);
}

Result BufferVK::CreateDecompressionBuffer(uint64_t size) {
    m_Desc = {};
    m_Desc.size = size;

    VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    FillCreateInfo(info);

    VkBufferUsageFlags2CreateInfo usageInfo = {VK_STRUCTURE_TYPE_BUFFER_USAGE_FLAGS_2_CREATE_INFO};
    usageInfo.usage = info.usage | VK_BUFFER_USAGE_2_MEMORY_DECOMPRESSION_BIT_EXT;
    info.pNext = &usageInfo;

    const auto& vk = m_Device.GetDispatchTable();
    VkBuffer handle = VK_NULL_HANDLE;
    VkResult vkResult = vk.CreateBuffer(m_Device, &info, m_Device.GetVkAllocationCallbacks(), &handle);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkCreateBuffer");

    m_Handle = handle;

    return AllocateAndBindMemory(MemoryLocation::DEVICE, 0.0f, true);
}

Result BufferVK::FlushMappedRange(uint64_t offset, uint64_t size) {
    VkResult vkResult = VK_SUCCESS;
    if (m_VmaAllocation)
        vkResult = vmaFlushAllocation(m_Device.GetVma(), m_VmaAllocation, offset, size);
    else {
        VkMappedMemoryRange memoryRange = GetNonCoherentMappedMemoryRange(offset, size);
        const auto& vk = m_Device.GetDispatchTable();
        vkResult = vk.FlushMappedMemoryRanges(m_Device, 1, &memoryRange);
    }

    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkFlushMappedMemoryRanges");

    return Result::SUCCESS;
}

Result BufferVK::AllocateAndBindMemory(MemoryLocation memoryLocation, float priority, bool committed) {
    NRI_CHECK(m_Handle, "Unexpected");

    MemoryDesc memoryDesc = {};
    GetMemoryDesc(memoryLocation, memoryDesc);

    MemoryTypeInfo memoryTypeInfo = Unpack(memoryDesc.type);
    if (memoryTypeInfo.mustBeDedicated)
        committed = true;

    if (m_Desc.shared) {
        Result result = m_Device.AllocateSharedMemory(memoryDesc, priority, m_Handle, VK_NULL_HANDLE, m_SharedMemory);
        if (result != Result::SUCCESS)
            return result;

        m_SharedSize = memoryDesc.size;

        VkBindBufferMemoryInfo bindBufferMemoryInfo = {VK_STRUCTURE_TYPE_BIND_BUFFER_MEMORY_INFO};
        bindBufferMemoryInfo.buffer = m_Handle;
        bindBufferMemoryInfo.memory = m_SharedMemory;

        const auto& vk = m_Device.GetDispatchTable();
        VkResult vkResult = vk.BindBufferMemory2(m_Device, 1, &bindBufferMemoryInfo);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkBindBufferMemory2");

        UpdateDeviceAddress();

        return Result::SUCCESS;
    }

    VkMemoryRequirements memoryRequirements = {};
    memoryRequirements.size = memoryDesc.size;
    memoryRequirements.alignment = memoryDesc.alignment; // may exceed Vulkan's buffer-memory requirement for scratch buffers
    memoryRequirements.memoryTypeBits = 1u << memoryTypeInfo.index;

    if (IsVideoOnly(m_Desc)) {
        VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        FillCreateInfo(info);

        const auto& vk = m_Device.GetDispatchTable();
        vk.DestroyBuffer(m_Device, m_Handle, m_Device.GetVkAllocationCallbacks());
        m_Handle = VK_NULL_HANDLE;

        // Use "vmaCreateBuffer()" so VMA sees the video usage flags before allocating. Generic
        // "vmaAllocateMemory()" lacks buffer usage context and can select a block with
        // buffer-device-address allocation flags, which video bitstream buffers do not need
        VmaAllocationCreateInfo allocationCreateInfo = {};
        allocationCreateInfo.flags = VMA_ALLOCATION_CREATE_STRATEGY_MIN_MEMORY_BIT | VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
        allocationCreateInfo.flags |= IsHostVisibleMemory(memoryTypeInfo.location) ? VMA_ALLOCATION_CREATE_MAPPED_BIT : 0;
        allocationCreateInfo.priority = priority * 0.5f + 0.5f;
        allocationCreateInfo.memoryTypeBits = 1 << memoryTypeInfo.index;
        allocationCreateInfo.minAlignment = memoryDesc.alignment;

        // Receive outputs locally: a failed VMA call may leave the handle undefined
        VkBuffer handle = VK_NULL_HANDLE;
        VmaAllocation allocation = nullptr;
        VmaAllocationInfo allocationInfo = {};
        VkResult vkResult = vmaCreateBuffer(m_Device.GetVma(), &info, &allocationCreateInfo, &handle, &allocation, &allocationInfo);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vmaCreateBuffer");

        m_Handle = handle;
        m_VmaAllocation = allocation;

        if (IsHostVisibleMemory(memoryTypeInfo.location)) {
            m_MappedMemory = (uint8_t*)allocationInfo.pMappedData;

            if (!m_Device.IsHostCoherentMemory(memoryTypeInfo.index)) {
                m_NonCoherentDeviceMemory = allocationInfo.deviceMemory;
                m_NonCoherentDeviceMemoryOffset = allocationInfo.offset;
            }
        }

        return Result::SUCCESS;
    }

    VmaAllocationCreateInfo allocationCreateInfo = {};
    allocationCreateInfo.flags = VMA_ALLOCATION_CREATE_STRATEGY_MIN_MEMORY_BIT;
    allocationCreateInfo.flags |= committed ? VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT : VMA_ALLOCATION_CREATE_CAN_ALIAS_BIT;
    allocationCreateInfo.flags |= IsHostVisibleMemory(memoryTypeInfo.location) ? VMA_ALLOCATION_CREATE_MAPPED_BIT : 0;
    allocationCreateInfo.priority = priority * 0.5f + 0.5f;
    allocationCreateInfo.memoryTypeBits = 1u << memoryTypeInfo.index; // "usage, requiredFlags and preferredFlags" not needed because of this
    allocationCreateInfo.minAlignment = memoryDesc.alignment;

    VmaAllocationInfo allocationInfo = {};

    // Required dedicated allocations must name their resource in "VkMemoryDedicatedAllocateInfo"
    VkResult vkResult = memoryTypeInfo.mustBeDedicated
        ? vmaAllocateMemoryForBuffer(m_Device.GetVma(), m_Handle, &allocationCreateInfo, &m_VmaAllocation, &allocationInfo)
        : vmaAllocateMemory(m_Device.GetVma(), &memoryRequirements, &allocationCreateInfo, &m_VmaAllocation, &allocationInfo);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vmaAllocateMemory");

    vkResult = vmaBindBufferMemory(m_Device.GetVma(), m_VmaAllocation, m_Handle);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vmaBindBufferMemory");

    // Assign mapped memory
    if (IsHostVisibleMemory(memoryTypeInfo.location)) {
        m_MappedMemory = (uint8_t*)allocationInfo.pMappedData;

        if (!m_Device.IsHostCoherentMemory(memoryTypeInfo.index)) {
            m_NonCoherentDeviceMemory = allocationInfo.deviceMemory;
            m_NonCoherentDeviceMemoryOffset = allocationInfo.offset;
        }
    }

    UpdateDeviceAddress();

    return Result::SUCCESS;
}

Result BufferVK::BindMemory(MemoryVK& memory, uint64_t offset, bool bindMemory) {
    NRI_CHECK(m_Handle, "Unexpected");
    NRI_CHECK(m_OwnsNativeObjects, "Not for wrapped objects");

    // Bind memory
    if (bindMemory) {
        MemoryTypeInfo memoryTypeInfo = Unpack(memory.GetType());
        if (memoryTypeInfo.mustBeDedicated) {
            Result result = memory.CreateDedicated(this, nullptr);
            if (result != Result::SUCCESS)
                return result;
        }

        VkBindBufferMemoryInfo bindBufferMemoryInfo = {VK_STRUCTURE_TYPE_BIND_BUFFER_MEMORY_INFO};
        bindBufferMemoryInfo.buffer = m_Handle;
        bindBufferMemoryInfo.memory = memory.GetHandle();
        bindBufferMemoryInfo.memoryOffset = memory.GetOffset() + offset;

        const auto& vk = m_Device.GetDispatchTable();
        VkResult vkResult = vk.BindBufferMemory2(m_Device, 1, &bindBufferMemoryInfo);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkBindBufferMemory2");
    }

    // Assign mapped memory
    MemoryTypeInfo memoryTypeInfo = Unpack(memory.GetType());
    if (IsHostVisibleMemory(memoryTypeInfo.location)) {
        m_MappedMemory = memory.GetMappedMemory() + offset;

        if (!m_Device.IsHostCoherentMemory(memoryTypeInfo.index)) {
            m_NonCoherentDeviceMemory = memory.GetHandle();
            m_NonCoherentDeviceMemoryOffset = memory.GetOffset() + offset;
        }
    }

    UpdateDeviceAddress();

    return Result::SUCCESS;
}

Result BufferVK::GetSharedHandle(SharedHandle& sharedHandle) const {
    return m_Device.GetSharedMemoryHandle(m_SharedMemory, m_SharedSize, m_SharedHandle, sharedHandle);
}

NRI_INLINE void BufferVK::SetDebugName(const char* name) {
    m_Device.SetDebugNameToTrivialObject(VK_OBJECT_TYPE_BUFFER, (uint64_t)m_Handle, name);
}

NRI_INLINE void BufferVK::Unmap() {
    if (m_NonCoherentDeviceMemory)
        FlushMappedRange(m_MappedMemoryRangeOffset, m_MappedMemoryRangeSize);
}

NRI_INLINE void* BufferVK::Map(uint64_t offset, uint64_t size) {
    NRI_CHECK(m_MappedMemory, "No CPU access");

    if (size == WHOLE_SIZE)
        size = m_Desc.size - offset;

    m_MappedMemoryRangeSize = size;
    m_MappedMemoryRangeOffset = offset;

    if (m_NonCoherentDeviceMemory) {
        VkResult vkResult = VK_SUCCESS;
        if (m_VmaAllocation)
            vkResult = vmaInvalidateAllocation(m_Device.GetVma(), m_VmaAllocation, offset, size);
        else {
            VkMappedMemoryRange memoryRange = GetNonCoherentMappedMemoryRange(offset, size);
            const auto& vk = m_Device.GetDispatchTable();
            vkResult = vk.InvalidateMappedMemoryRanges(m_Device, 1, &memoryRange);
        }

        if (vkResult < 0) {
            Result result = GetResultFromVkResult(vkResult);
            m_Device.ReportMessage(Message::ERROR, result, __FILE__, __LINE__, "vkInvalidateMappedMemoryRanges(): failed, result = 0x%08X (%d)!", vkResult, vkResult);

            return nullptr;
        }
    }

    return m_MappedMemory + offset;
}

void BufferVK::UpdateDeviceAddress() {
    if (!m_Device.m_IsSupported.deviceAddress || IsVideoOnly(m_Desc))
        return;

    VkBufferDeviceAddressInfo info = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
    info.buffer = m_Handle;

    const auto& vk = m_Device.GetDispatchTable();
    m_DeviceAddress = vk.GetBufferDeviceAddress(m_Device, &info);
}

void BufferVK::InitializeSparse() {
    // Native sparse blocks must divide an NRI tile
    MemoryDesc memoryDesc = {};
    GetMemoryDesc(MemoryLocation::DEVICE, memoryDesc);

    m_SparseAlignment = memoryDesc.alignment;
}

void BufferVK::FillCreateInfo(VkBufferCreateInfo& info) const {
    m_Device.FillCreateInfo(m_Desc, info);

    if (m_IsDescriptorHeap)
        info.usage |= VK_BUFFER_USAGE_DESCRIPTOR_HEAP_BIT_EXT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
}

VkMappedMemoryRange BufferVK::GetNonCoherentMappedMemoryRange(uint64_t offset, uint64_t size) const {
    uint64_t atomSize = m_Device.GetNonCoherentAtomSize();
    uint64_t rangeBegin = m_NonCoherentDeviceMemoryOffset + offset;
    uint64_t rangeEnd = rangeBegin + size;
    uint64_t bufferEnd = m_NonCoherentDeviceMemoryOffset + m_Desc.size;

    VkMappedMemoryRange memoryRange = {VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
    memoryRange.memory = m_NonCoherentDeviceMemory;
    memoryRange.offset = AlignDown(rangeBegin, atomSize);
    memoryRange.size = (bufferEnd - rangeEnd < atomSize) ? VK_WHOLE_SIZE : (Align(rangeEnd, atomSize) - memoryRange.offset);

    return memoryRange;
}
