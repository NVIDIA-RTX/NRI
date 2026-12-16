// © 2021 NVIDIA Corporation

Result BufferD3D12::Create(const BufferDesc& bufferDesc) {
    m_Desc = bufferDesc;

    if (m_Desc.usage & BufferUsageBits::SPARSE) {
        D3D12_RESOURCE_DESC1 desc1 = {};
        m_Device.GetResourceDesc(m_Desc, desc1);

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
        if (m_Device.GetVersion() >= 10 && m_Device.GetDesc().features.enhancedBarriers) {
            HRESULT hr = m_Device->CreateReservedResource2((D3D12_RESOURCE_DESC*)&desc1, D3D12_BARRIER_LAYOUT_UNDEFINED, nullptr, nullptr, NO_CASTABLE_FORMATS, IID_PPV_ARGS(&m_Buffer));
            NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device10::CreateReservedResource2");

            return Result::SUCCESS;
        }
#endif

        HRESULT hr = m_Device->CreateReservedResource((D3D12_RESOURCE_DESC*)&desc1, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&m_Buffer));
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device::CreateReservedResource");
    }

    return Result::SUCCESS;
}

Result BufferD3D12::Create(const BufferD3D12Desc& bufferD3D12Desc) {
    if (bufferD3D12Desc.desc)
        m_Desc = *bufferD3D12Desc.desc;
    else if (!GetBufferDesc(bufferD3D12Desc, m_Desc))
        return Result::INVALID_ARGUMENT;

    m_Buffer = (ID3D12ResourceBest*)bufferD3D12Desc.d3d12Resource;

    if (bufferD3D12Desc.reserved)
        m_Desc.usage |= BufferUsageBits::SPARSE;

    // Reserved resources have no heap properties and cannot be host-mapped
    if (!(m_Desc.usage & BufferUsageBits::SPARSE)) {
        D3D12_HEAP_PROPERTIES heapProps = {};
        HRESULT hr = m_Buffer->GetHeapProperties(&heapProps, nullptr);
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Resource::GetHeapProperties");

        return SetPriorityAndPersistentlyMap(0.0f, false, heapProps);
    }

    return Result::SUCCESS;
}

Result BufferD3D12::Allocate(MemoryLocation memoryLocation, float priority, bool committed) {
    NRI_CHECK(!m_Buffer, "Unexpected");

    uint32_t flags = D3D12MA::ALLOCATION_FLAG_STRATEGY_MIN_MEMORY;
    flags |= committed ? D3D12MA::ALLOCATION_FLAG_COMMITTED : D3D12MA::ALLOCATION_FLAG_CAN_ALIAS;

    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    D3D12_HEAP_FLAGS heapFlags = D3D12_HEAP_FLAG_ALLOW_ALL_BUFFERS_AND_TEXTURES;
    if (deviceDesc.tiers.memory == 0)
        heapFlags = D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS;

    if (m_Desc.shared)
        heapFlags |= D3D12_HEAP_FLAG_SHARED;

    D3D12MA::ALLOCATION_DESC allocationDesc = {};
    allocationDesc.HeapType = m_Device.GetHeapType(memoryLocation);
    allocationDesc.Flags = (D3D12MA::ALLOCATION_FLAGS)flags;
    allocationDesc.ExtraHeapFlags = heapFlags;

    D3D12_RESOURCE_DESC1 desc1 = {};
    m_Device.GetResourceDesc(m_Desc, desc1);

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    const D3D12_BARRIER_LAYOUT initialLayout = D3D12_BARRIER_LAYOUT_UNDEFINED;
    // Use legacy resource states for video buffers because D3D12 video validation rejects buffers created with "CreateResource3"
    bool useEnhancedBarriers = m_Device.GetVersion() >= 10
        && m_Device.GetDesc().features.enhancedBarriers
        && !(m_Desc.usage & (BufferUsageBits::VIDEO_DECODE | BufferUsageBits::VIDEO_ENCODE));
    if (useEnhancedBarriers) {
        HRESULT hr = m_Device.GetVma()->CreateResource3(&allocationDesc, &desc1, initialLayout, nullptr, NO_CASTABLE_FORMATS, &m_VmaAllocation, IID_PPV_ARGS(&m_Buffer));
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "D3D12MA::CreateResource3");
    } else
#endif
    {
        D3D12_RESOURCE_STATES initialState = D3D12_RESOURCE_STATE_COMMON;
        if (memoryLocation == MemoryLocation::HOST_UPLOAD || memoryLocation == MemoryLocation::DEVICE_UPLOAD)
            initialState |= D3D12_RESOURCE_STATE_GENERIC_READ;
        else if (memoryLocation == MemoryLocation::HOST_READBACK)
            initialState |= D3D12_RESOURCE_STATE_COPY_DEST;

        if (m_Desc.usage & BufferUsageBits::ACCELERATION_STRUCTURE_STORAGE)
            initialState |= D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;

        HRESULT hr = m_Device.GetVma()->CreateResource2(&allocationDesc, &desc1, initialState, nullptr, &m_VmaAllocation, IID_PPV_ARGS(&m_Buffer));
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "D3D12MA::CreateResource");
    }

    D3D12_HEAP_PROPERTIES heapProps = {};
    heapProps.Type = allocationDesc.HeapType;

    return SetPriorityAndPersistentlyMap(priority, committed, heapProps);
}

Result BufferD3D12::BindMemory(const MemoryD3D12& memory, uint64_t offset) {
    NRI_CHECK(!m_Buffer, "Unexpected");

    const D3D12_HEAP_DESC& heapDesc = memory.GetHeapDesc();

    // STATE_CREATION ERROR #640: CREATERESOURCEANDHEAP_INVALIDHEAPMISCFLAGS
    D3D12_HEAP_FLAGS heapFlagsFixed = heapDesc.Flags & ~(D3D12_HEAP_FLAG_DENY_NON_RT_DS_TEXTURES | D3D12_HEAP_FLAG_DENY_RT_DS_TEXTURES | D3D12_HEAP_FLAG_DENY_BUFFERS);
    if (!m_Device.IsMemoryZeroInitializationEnabled())
        heapFlagsFixed |= D3D12_HEAP_FLAG_CREATE_NOT_ZEROED;

    offset += memory.GetOffset();

    D3D12_RESOURCE_DESC1 desc1 = {};
    m_Device.GetResourceDesc(m_Desc, desc1);

    bool isCommitted = memory.IsDummy();

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    const D3D12_BARRIER_LAYOUT initialLayout = D3D12_BARRIER_LAYOUT_UNDEFINED;
    // Use legacy resource states for video buffers because D3D12 video validation rejects buffers created with "CreateResource3"
    bool useEnhancedBarriers = m_Device.GetVersion() >= 10
        && m_Device.GetDesc().features.enhancedBarriers
        && !(m_Desc.usage & (BufferUsageBits::VIDEO_DECODE | BufferUsageBits::VIDEO_ENCODE));
    if (useEnhancedBarriers) {
        if (isCommitted) {
            HRESULT hr = m_Device->CreateCommittedResource3(&heapDesc.Properties, heapFlagsFixed, &desc1, initialLayout, nullptr, nullptr, NO_CASTABLE_FORMATS, IID_PPV_ARGS(&m_Buffer));
            NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device10::CreateCommittedResource3");
        } else {
            HRESULT hr = m_Device->CreatePlacedResource2(memory, offset, &desc1, initialLayout, nullptr, NO_CASTABLE_FORMATS, IID_PPV_ARGS(&m_Buffer));
            NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device10::CreatePlacedResource2");
        }
    } else
#endif
    {
        D3D12_RESOURCE_STATES initialState = D3D12_RESOURCE_STATE_COMMON;
        bool isUpload = heapDesc.Properties.Type == D3D12_HEAP_TYPE_UPLOAD
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
            || heapDesc.Properties.Type == D3D12_HEAP_TYPE_GPU_UPLOAD
#endif
            || (heapDesc.Properties.Type == D3D12_HEAP_TYPE_CUSTOM && heapDesc.Properties.CPUPageProperty == D3D12_CPU_PAGE_PROPERTY_WRITE_COMBINE);

        bool isReadback = heapDesc.Properties.Type == D3D12_HEAP_TYPE_READBACK
            || (heapDesc.Properties.Type == D3D12_HEAP_TYPE_CUSTOM && heapDesc.Properties.CPUPageProperty == D3D12_CPU_PAGE_PROPERTY_WRITE_BACK);

        if (isUpload)
            initialState |= D3D12_RESOURCE_STATE_GENERIC_READ;
        else if (isReadback)
            initialState |= D3D12_RESOURCE_STATE_COPY_DEST;

        if (m_Desc.usage & BufferUsageBits::ACCELERATION_STRUCTURE_STORAGE)
            initialState |= D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;

        if (isCommitted) {
            HRESULT hr = m_Device->CreateCommittedResource2(&heapDesc.Properties, heapFlagsFixed, &desc1, initialState, nullptr, nullptr, IID_PPV_ARGS(&m_Buffer));
            NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device8::CreateCommittedResource2");
        } else {
            HRESULT hr = m_Device->CreatePlacedResource1(memory, offset, &desc1, initialState, nullptr, IID_PPV_ARGS(&m_Buffer));
            NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device8::CreatePlacedResource1");
        }
    }

    return SetPriorityAndPersistentlyMap(memory.GetPriority(), isCommitted, heapDesc.Properties);
}

Result BufferD3D12::GetSharedHandle(SharedHandle& sharedHandle) const {
    sharedHandle = {};

    HANDLE handle = nullptr;
    HRESULT hr = m_Device->CreateSharedHandle(m_Buffer.GetInterface(), nullptr, GENERIC_ALL, nullptr, &handle);
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device::CreateSharedHandle");

    sharedHandle.handle = handle;
    sharedHandle.type = SharedHandleType::D3D12_RESOURCE;
    sharedHandle.size = m_VmaAllocation ? m_VmaAllocation->GetSize() : 0;

    return Result::SUCCESS;
}

NRI_INLINE void* BufferD3D12::Map(uint64_t offset) {
    NRI_CHECK(m_MappedMemory, "No CPU access");

    return m_MappedMemory + offset;
}

NRI_INLINE Result BufferD3D12::SetPriorityAndPersistentlyMap(float priority, bool committed, const D3D12_HEAP_PROPERTIES& heapProps) {
    // Priority
    D3D12_RESIDENCY_PRIORITY residencyPriority = (D3D12_RESIDENCY_PRIORITY)ConvertPriority(priority);
    if (residencyPriority != 0 && committed) {
        ID3D12Pageable* obj = m_Buffer.GetInterface();
        HRESULT hr = m_Device->SetResidencyPriority(1, &obj, &residencyPriority);
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device1::SetResidencyPriority");
    }

    // Mapping
    bool isUpload = heapProps.Type == D3D12_HEAP_TYPE_UPLOAD
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
        || heapProps.Type == D3D12_HEAP_TYPE_GPU_UPLOAD
#endif
        || (heapProps.Type == D3D12_HEAP_TYPE_CUSTOM && heapProps.CPUPageProperty == D3D12_CPU_PAGE_PROPERTY_WRITE_COMBINE);

    bool isReadback = heapProps.Type == D3D12_HEAP_TYPE_READBACK || (heapProps.Type == D3D12_HEAP_TYPE_CUSTOM && heapProps.CPUPageProperty == D3D12_CPU_PAGE_PROPERTY_WRITE_BACK);
    if (isUpload || isReadback) {
        D3D12_RANGE readRange = {};
        if (isReadback)
            readRange.End = m_Desc.size;

        HRESULT hr = m_Buffer->Map(0, &readRange, (void**)&m_MappedMemory);
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Resource::Map");
    }

    return Result::SUCCESS;
}
