// © 2021 NVIDIA Corporation

Result TextureD3D11::Allocate(MemoryLocation memoryLocation, float priority) {
    NRI_CHECK(!m_Texture, "Unexpected");

    const DxgiFormat& dxgiFormat = GetDxgiFormat(m_Desc.format);

    uint32_t bindFlags = 0;
    if (m_Desc.usage & (TextureUsageBits::SHADER_RESOURCE | TextureUsageBits::INPUT_ATTACHMENT))
        bindFlags |= D3D11_BIND_SHADER_RESOURCE;
    if (m_Desc.usage & TextureUsageBits::SHADER_RESOURCE_STORAGE)
        bindFlags |= D3D11_BIND_UNORDERED_ACCESS;
    if (m_Desc.usage & TextureUsageBits::COLOR_ATTACHMENT)
        bindFlags |= D3D11_BIND_RENDER_TARGET;
    if (m_Desc.usage & TextureUsageBits::DEPTH_STENCIL_ATTACHMENT)
        bindFlags |= D3D11_BIND_DEPTH_STENCIL;

    D3D11_USAGE usage = D3D11_USAGE_DEFAULT;
    uint32_t cpuAccessFlags = 0;
    switch (memoryLocation) {
        case MemoryLocation::DEVICE_UPLOAD:
        case MemoryLocation::HOST_UPLOAD:
            usage = D3D11_USAGE_DYNAMIC;
            cpuAccessFlags = D3D11_CPU_ACCESS_WRITE;
            break;
        case MemoryLocation::HOST_READBACK:
            usage = D3D11_USAGE_STAGING;
            cpuAccessFlags = D3D11_CPU_ACCESS_READ;
            break;
        default:
            break;
    }

    HRESULT hr = E_INVALIDARG;
    if (m_Desc.type == TextureType::TEXTURE_1D) {
        D3D11_TEXTURE1D_DESC desc = {};
        desc.Width = m_Desc.width;
        desc.MipLevels = m_Desc.mipNum;
        desc.ArraySize = m_Desc.layerNum;
        desc.Format = dxgiFormat.typeless;
        desc.Usage = usage;
        desc.BindFlags = bindFlags;
        desc.CPUAccessFlags = cpuAccessFlags;

        hr = m_Device->CreateTexture1D(&desc, nullptr, (ID3D11Texture1D**)&m_Texture);
    } else if (m_Desc.type == TextureType::TEXTURE_3D) {
        D3D11_TEXTURE3D_DESC desc = {};
        desc.Width = m_Desc.width;
        desc.Height = m_Desc.height;
        desc.Depth = m_Desc.depth;
        desc.MipLevels = m_Desc.mipNum;
        desc.Format = dxgiFormat.typeless;
        desc.Usage = usage;
        desc.BindFlags = bindFlags;
        desc.CPUAccessFlags = cpuAccessFlags;

        if (m_Desc.usage & TextureUsageBits::SPARSE)
            desc.MiscFlags |= D3D11_RESOURCE_MISC_TILED;

        hr = m_Device->CreateTexture3D(&desc, nullptr, (ID3D11Texture3D**)&m_Texture);
    } else {
        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = m_Desc.width;
        desc.Height = m_Desc.height;
        desc.MipLevels = m_Desc.mipNum;
        desc.ArraySize = m_Desc.layerNum;
        desc.Format = dxgiFormat.typeless;
        desc.SampleDesc.Count = m_Desc.sampleNum;
        desc.Usage = usage;
        desc.BindFlags = bindFlags;
        desc.CPUAccessFlags = cpuAccessFlags;

        if (m_Desc.usage & TextureUsageBits::SPARSE)
            desc.MiscFlags |= D3D11_RESOURCE_MISC_TILED;

        if (m_Desc.sampleNum == 1 && desc.Width == desc.Height && (m_Desc.layerNum % 6 == 0))
            desc.MiscFlags |= D3D11_RESOURCE_MISC_TEXTURECUBE; // TODO: valid assumption?

        hr = m_Device->CreateTexture2D(&desc, nullptr, (ID3D11Texture2D**)&m_Texture);
    }

    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D11Device::CreateTextureXx");

    // Priority
    uint32_t evictionPriority = ConvertPriority(priority);
    if (evictionPriority != 0)
        m_Texture->SetEvictionPriority(evictionPriority);

    return Result::SUCCESS;
}

Result TextureD3D11::Create(const TextureDesc& textureDesc) {
    m_Desc = FixTextureDesc(textureDesc);

    if (m_Desc.usage & TextureUsageBits::SPARSE) {
        Result result = Allocate(MemoryLocation::DEVICE, 0.0f);

        if (result != Result::SUCCESS)
            return result;

        InitializeSparse();
    }

    return Result::SUCCESS;
}

Result TextureD3D11::Create(const TextureD3D11Desc& textureD3D11Desc) {
    if (!GetTextureDesc(textureD3D11Desc, m_Desc))
        return Result::INVALID_ARGUMENT;

    m_Texture = textureD3D11Desc.d3d11Resource;

    if (m_Desc.usage & TextureUsageBits::SPARSE)
        InitializeSparse();

    return Result::SUCCESS;
}

void TextureD3D11::InitializeSparse() {
    D3D11_PACKED_MIP_DESC packedMipDesc = {};
    D3D11_TILE_SHAPE tileShape = {};
    m_Device->GetResourceTiling(m_Texture, &m_SparseTileNum, &packedMipDesc, &tileShape, nullptr, 0, nullptr);

    m_SparseDesc.tileWidth = (Dim_t)tileShape.WidthInTexels;
    m_SparseDesc.tileHeight = (Dim_t)tileShape.HeightInTexels;
    m_SparseDesc.tileDepth = (Dim_t)tileShape.DepthInTexels;
    m_SparseDesc.standardMipNum = packedMipDesc.NumStandardMips;
    m_SparseDesc.packedMipNum = packedMipDesc.NumPackedMips;
    m_SparseDesc.packedTileNum = packedMipDesc.NumTilesForPackedMips;
}
