// © 2021 NVIDIA Corporation

Result TextureD3D12::Create(const TextureDesc& textureDesc) {
    m_Desc = FixTextureDesc(textureDesc);

    if (!(m_Desc.usage & TextureUsageBits::TILED))
        return Result::SUCCESS;

    D3D12_RESOURCE_DESC1 desc1 = {};
    m_Device.GetResourceDesc(m_Desc, desc1);

    // Tiled textures have a color format
    D3D12_CLEAR_VALUE clearValue = {GetDxgiFormat(m_Desc.format).typed};
    clearValue.Color[0] = m_Desc.optimizedClearValue.color.f.x;
    clearValue.Color[1] = m_Desc.optimizedClearValue.color.f.y;
    clearValue.Color[2] = m_Desc.optimizedClearValue.color.f.z;
    clearValue.Color[3] = m_Desc.optimizedClearValue.color.f.w;

    bool isRenderableSurface = desc1.Flags & (D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    if (m_Device.GetVersion() >= 10 && m_Device.GetDesc().features.enhancedBarriers) {
        HRESULT hr = m_Device->CreateReservedResource2((D3D12_RESOURCE_DESC*)&desc1, D3D12_BARRIER_LAYOUT_COMMON, isRenderableSurface ? &clearValue : nullptr, nullptr, NO_CASTABLE_FORMATS, IID_PPV_ARGS(&m_Texture));
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device10::CreateReservedResource2");
    } else
#endif
    {
        HRESULT hr = m_Device->CreateReservedResource1((D3D12_RESOURCE_DESC*)&desc1, D3D12_RESOURCE_STATE_COMMON, isRenderableSurface ? &clearValue : nullptr, nullptr, IID_PPV_ARGS(&m_Texture));
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device4::CreateReservedResource1");
    }

    InitializeTiling();

    return Result::SUCCESS;
}

Result TextureD3D12::Create(const TextureD3D12Desc& textureD3D12Desc) {
    if (!GetTextureDesc(textureD3D12Desc, m_Desc))
        return Result::INVALID_ARGUMENT;

    m_Texture = (ID3D12ResourceBest*)textureD3D12Desc.d3d12Resource;

    if (textureD3D12Desc.reserved) {
        m_Desc.usage |= TextureUsageBits::TILED;
        InitializeTiling();
    }

    return Result::SUCCESS;
}

void TextureD3D12::InitializeTiling() {
    D3D12_PACKED_MIP_INFO packedMipInfo = {};
    D3D12_TILE_SHAPE tileShape = {};
    m_Device->GetResourceTiling(m_Texture, nullptr, &packedMipInfo, &tileShape, nullptr, 0, nullptr);

    // The tile shape may be 0 if all mips are packed
    m_TilingDesc.tileWidth = (Dim_t)tileShape.WidthInTexels;
    m_TilingDesc.tileHeight = (Dim_t)tileShape.HeightInTexels;
    m_TilingDesc.tileDepth = (Dim_t)tileShape.DepthInTexels;
    m_TilingDesc.standardMipNum = packedMipInfo.NumStandardMips;
    m_TilingDesc.packedMipNum = packedMipInfo.NumPackedMips;
    m_TilingDesc.packedTileNum = packedMipInfo.NumTilesForPackedMips;
}

Result TextureD3D12::Allocate(MemoryLocation memoryLocation, float priority, bool committed) {
    NRI_CHECK(!m_Texture, "Unexpected");

    D3D12_CLEAR_VALUE clearValue = {GetDxgiFormat(m_Desc.format).typed};

    const FormatProps& formatProps = GetFormatProps(m_Desc.format);
    if (formatProps.isDepth || formatProps.isStencil) {
        clearValue.DepthStencil.Depth = m_Desc.optimizedClearValue.depthStencil.depth;
        clearValue.DepthStencil.Stencil = m_Desc.optimizedClearValue.depthStencil.stencil;
    } else {
        Color32f color = GetRenderTargetClearColorD3D(m_Desc.format, m_Desc.optimizedClearValue.color);
        clearValue.Color[0] = color.x;
        clearValue.Color[1] = color.y;
        clearValue.Color[2] = color.z;
        clearValue.Color[3] = color.w;
    }

    uint32_t flags = D3D12MA::ALLOCATION_FLAG_STRATEGY_MIN_MEMORY;
    flags |= committed ? D3D12MA::ALLOCATION_FLAG_COMMITTED : D3D12MA::ALLOCATION_FLAG_CAN_ALIAS;

    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    D3D12_HEAP_FLAGS heapFlags = D3D12_HEAP_FLAG_ALLOW_ALL_BUFFERS_AND_TEXTURES;
    if (deviceDesc.tiers.memory == 0) {
        if (m_Desc.usage & (TextureUsageBits::COLOR_ATTACHMENT | TextureUsageBits::DEPTH_STENCIL_ATTACHMENT))
            heapFlags = D3D12_HEAP_FLAG_ALLOW_ONLY_RT_DS_TEXTURES;
        else
            heapFlags = D3D12_HEAP_FLAG_ALLOW_ONLY_NON_RT_DS_TEXTURES;
    }

    if (m_Desc.shared)
        heapFlags |= D3D12_HEAP_FLAG_SHARED;

    D3D12MA::ALLOCATION_DESC allocationDesc = {};
    allocationDesc.HeapType = m_Device.GetHeapType(memoryLocation);
    allocationDesc.Flags = (D3D12MA::ALLOCATION_FLAGS)flags;
    allocationDesc.ExtraHeapFlags = heapFlags;

    D3D12_RESOURCE_DESC1 desc1 = {};
    m_Device.GetResourceDesc(m_Desc, desc1);

    desc1.Alignment = 0; // TODO: D3D12MA naively adds "D3D12_RESOURCE_FLAG_USE_TIGHT_ALIGNMENT" even if "Alignment" is already set (it's an error)

    bool isRenderableSurface = desc1.Flags & (D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    if (m_Device.GetVersion() >= 10 && m_Device.GetDesc().features.enhancedBarriers) {
        HRESULT hr = m_Device.GetVma()->CreateResource3(&allocationDesc, &desc1, D3D12_BARRIER_LAYOUT_COMMON, isRenderableSurface ? &clearValue : nullptr, NO_CASTABLE_FORMATS, &m_VmaAllocation, IID_PPV_ARGS(&m_Texture));
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "D3D12MA::CreateResource3");
    } else
#endif
    {
        HRESULT hr = m_Device.GetVma()->CreateResource2(&allocationDesc, &desc1, D3D12_RESOURCE_STATE_COMMON, isRenderableSurface ? &clearValue : nullptr, &m_VmaAllocation, IID_PPV_ARGS(&m_Texture));
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "D3D12MA::CreateResource");
    }

    // Priority
    D3D12_RESIDENCY_PRIORITY residencyPriority = (D3D12_RESIDENCY_PRIORITY)ConvertPriority(priority);
    if (residencyPriority != 0 && committed) {
        ID3D12Pageable* obj = m_Texture.GetInterface();
        HRESULT hr = m_Device->SetResidencyPriority(1, &obj, &residencyPriority);
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device1::SetResidencyPriority");
    }

    return Result::SUCCESS;
}

Result TextureD3D12::BindMemory(const MemoryD3D12& memory, uint64_t offset) {
    NRI_CHECK(!m_Texture, "Unexpected");

    D3D12_CLEAR_VALUE clearValue = {GetDxgiFormat(m_Desc.format).typed};

    const FormatProps& formatProps = GetFormatProps(m_Desc.format);
    if (formatProps.isDepth || formatProps.isStencil) {
        clearValue.DepthStencil.Depth = m_Desc.optimizedClearValue.depthStencil.depth;
        clearValue.DepthStencil.Stencil = m_Desc.optimizedClearValue.depthStencil.stencil;
    } else {
        Color32f color = GetRenderTargetClearColorD3D(m_Desc.format, m_Desc.optimizedClearValue.color);
        clearValue.Color[0] = color.x;
        clearValue.Color[1] = color.y;
        clearValue.Color[2] = color.z;
        clearValue.Color[3] = color.w;
    }

    const D3D12_HEAP_DESC& heapDesc = memory.GetHeapDesc();
    // STATE_CREATION ERROR #640: CREATERESOURCEANDHEAP_INVALIDHEAPMISCFLAGS
    D3D12_HEAP_FLAGS heapFlagsFixed = heapDesc.Flags & ~(D3D12_HEAP_FLAG_DENY_NON_RT_DS_TEXTURES | D3D12_HEAP_FLAG_DENY_RT_DS_TEXTURES | D3D12_HEAP_FLAG_DENY_BUFFERS);
    if (!m_Device.IsMemoryZeroInitializationEnabled())
        heapFlagsFixed |= D3D12_HEAP_FLAG_CREATE_NOT_ZEROED;

    offset += memory.GetOffset();

    D3D12_RESOURCE_DESC1 desc1 = {};
    m_Device.GetResourceDesc(m_Desc, desc1);

    bool isCommitted = memory.IsDummy();
    bool isRenderableSurface = desc1.Flags & (D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    const D3D12_BARRIER_LAYOUT initialLayout = D3D12_BARRIER_LAYOUT_COMMON;

    if (m_Device.GetVersion() >= 10 && m_Device.GetDesc().features.enhancedBarriers) {
        if (isCommitted) {
            HRESULT hr = m_Device->CreateCommittedResource3(&heapDesc.Properties, heapFlagsFixed, &desc1, initialLayout, isRenderableSurface ? &clearValue : nullptr, nullptr, NO_CASTABLE_FORMATS, IID_PPV_ARGS(&m_Texture));
            NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device10::CreateCommittedResource3");
        } else {
            HRESULT hr = m_Device->CreatePlacedResource2(memory, offset, &desc1, initialLayout, isRenderableSurface ? &clearValue : nullptr, NO_CASTABLE_FORMATS, IID_PPV_ARGS(&m_Texture));
            NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device10::CreatePlacedResource2");
        }
    } else
#endif
    {
        // TODO: by design textures should not be created in UPLOAD/READBACK heaps, since they can't be mapped. But what about a wrapped texture?
        const D3D12_RESOURCE_STATES initialState = D3D12_RESOURCE_STATE_COMMON;

        if (isCommitted) {
            HRESULT hr = m_Device->CreateCommittedResource2(&heapDesc.Properties, heapFlagsFixed, &desc1, initialState, isRenderableSurface ? &clearValue : nullptr, nullptr, IID_PPV_ARGS(&m_Texture));
            NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device8::CreateCommittedResource2");
        } else {
            HRESULT hr = m_Device->CreatePlacedResource1(memory, offset, &desc1, initialState, isRenderableSurface ? &clearValue : nullptr, IID_PPV_ARGS(&m_Texture));
            NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device8::CreatePlacedResource1");
        }
    }

    // Priority (for committed resources only)
    D3D12_RESIDENCY_PRIORITY residencyPriority = (D3D12_RESIDENCY_PRIORITY)ConvertPriority(memory.GetPriority());
    if (residencyPriority != 0 && isCommitted) {
        ID3D12Pageable* obj = m_Texture.GetInterface();
        HRESULT hr = m_Device->SetResidencyPriority(1, &obj, &residencyPriority);
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device1::SetResidencyPriority");
    }

    return Result::SUCCESS;
}

Result TextureD3D12::GetSharedHandle(SharedHandle& sharedHandle) const {
    sharedHandle = {};

    HANDLE handle = nullptr;
    HRESULT hr = m_Device->CreateSharedHandle(m_Texture.GetInterface(), nullptr, GENERIC_ALL, nullptr, &handle);
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D12Device::CreateSharedHandle");

    sharedHandle.handle = handle;
    sharedHandle.type = SharedHandleType::D3D12_RESOURCE;
    sharedHandle.size = m_VmaAllocation ? m_VmaAllocation->GetSize() : 0;

    return Result::SUCCESS;
}
