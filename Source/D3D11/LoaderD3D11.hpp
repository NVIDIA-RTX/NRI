// © 2026 NVIDIA Corporation

#if NRI_ENABLE_LOADER_EXTENSION

#    include "Loader.cs.dxbc.h"
#    include "LoaderTiles.cs.dxbc.h"

static inline void GetTileRegion(const TextureD3D11& texture, const LoaderRequestDesc& requestDesc, D3D11_TILED_RESOURCE_COORDINATE& coordinate, D3D11_TILE_REGION_SIZE& regionSize) {
    const TextureSparseDesc& textureSparseDesc = texture.GetSparseDesc();

    TextureRegionDesc region = requestDesc.dst.textureRegion.region;
    ResolveLoaderTextureRegion(GraphicsAPI::D3D11, texture.GetDesc(), region);

    coordinate = {};
    coordinate.X = region.x / textureSparseDesc.tileWidth;
    coordinate.Y = region.y / textureSparseDesc.tileHeight;
    coordinate.Z = region.z / textureSparseDesc.tileDepth;
    coordinate.Subresource = texture.GetSubresourceIndex(region.layerOffset, region.mipOffset);

    regionSize = {};
    regionSize.bUseBox = TRUE;
    regionSize.Width = (region.width + textureSparseDesc.tileWidth - 1) / textureSparseDesc.tileWidth;
    regionSize.Height = (UINT16)((region.height + textureSparseDesc.tileHeight - 1) / textureSparseDesc.tileHeight);
    regionSize.Depth = (UINT16)((region.depth + textureSparseDesc.tileDepth - 1) / textureSparseDesc.tileDepth);
    regionSize.NumTiles = regionSize.Width * regionSize.Height * regionSize.Depth;
}

static inline D3D11_BOX GetBufferBox(uint64_t offset, uint64_t size) {
    D3D11_BOX box = {};
    box.left = (UINT)offset;
    box.right = (UINT)(offset + size);
    box.bottom = 1;
    box.back = 1;

    return box;
}

LoaderD3D11::~LoaderD3D11() {
    for (Descriptor* descriptor : m_TileDescriptors)
        m_iCore.DestroyDescriptor(descriptor);

    m_iCore.DestroyBuffer(m_GatherDescBuffer);
    m_iCore.DestroyBuffer(m_TileBuffer);
}

void LoaderD3D11::SetDebugName(const char* name) {
    LoaderImpl::SetDebugName(name);

    m_iCore.SetDebugName(m_GatherDescBuffer, name);
    m_iCore.SetDebugName(m_TileBuffer, name);

    NRI_SET_D3D_DEBUG_OBJECT_NAME(m_DecompressShader, name);
    NRI_SET_D3D_DEBUG_OBJECT_NAME(m_GatherShader, name);
    NRI_SET_D3D_DEBUG_OBJECT_NAME(m_ConstantBuffer, name);
    NRI_SET_D3D_DEBUG_OBJECT_NAME(m_TilePool, name);
}

// The staging buffer is needed only for decompression on the GPU
Result LoaderD3D11::CreateStaging() {
    return Result::SUCCESS;
}

Result LoaderD3D11::CreateDecompression(LoaderDecompressionPath decompressionPath) {
    if (decompressionPath != LoaderDecompressionPath::GPU_SHADER || !m_DeviceD3D11.GetDesc().tiers.sparseResources)
        return Result::UNSUPPORTED;

    { // Buffers. The staging buffer must be "DYNAMIC", because mapping of "STAGING" buffers waits for the GPU. It needs a binding, "NO_OVERWRITE" is always supported only for this one
        Result result = CreateBuffer(MemoryLocation::HOST_UPLOAD, GetStagingBufferSize(), BufferUsageBits::VERTEX, m_StagingBuffer);
        if (result != Result::SUCCESS)
            return result;

        result = CreateDecompressionBuffers();
        if (result != Result::SUCCESS)
            return result;
    }

    { // Native objects
        ID3D11DeviceBest* device = m_DeviceD3D11.GetNativeObject();

        HRESULT hr = device->CreateComputeShader(g_Loader_cs_dxbc, sizeof(g_Loader_cs_dxbc), nullptr, &m_DecompressShader);
        NRI_RETURN_ON_BAD_HRESULT(&m_DeviceD3D11, hr, "ID3D11Device::CreateComputeShader");

        hr = device->CreateComputeShader(g_LoaderTiles_cs_dxbc, sizeof(g_LoaderTiles_cs_dxbc), nullptr, &m_GatherShader);
        NRI_RETURN_ON_BAD_HRESULT(&m_DeviceD3D11, hr, "ID3D11Device::CreateComputeShader");

        D3D11_BUFFER_DESC constantBufferDesc = {};
        constantBufferDesc.ByteWidth = Align((uint32_t)sizeof(LoaderConstants), 16);
        constantBufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

        hr = device->CreateBuffer(&constantBufferDesc, nullptr, &m_ConstantBuffer);
        NRI_RETURN_ON_BAD_HRESULT(&m_DeviceD3D11, hr, "ID3D11Device::CreateBuffer");
    }

    return Result::SUCCESS;
}

// Needed only for decompression into textures, created on demand
Result LoaderD3D11::CreateTileResources() {
    if (m_TilePool)
        return Result::SUCCESS;

    std::array<Buffer**, 2> buffers = {&m_GatherDescBuffer, &m_TileBuffer};
    std::array<uint64_t, 2> sizes = {LOADER_TILE_MAX_NUM * sizeof(LoaderGatherDesc), LOADER_TILE_MAX_NUM * LOADER_TILE_SIZE};
    for (size_t i = 0; i < buffers.size(); i++) {
        if (!*buffers[i]) {
            Result result = CreateBuffer(MemoryLocation::DEVICE, sizes[i], BufferUsageBits::SHADER_RESOURCE_STORAGE, *buffers[i]);
            if (result != Result::SUCCESS)
                return result;
        }

        if (!m_TileDescriptors[i]) {
            BufferViewDesc bufferViewDesc = {};
            bufferViewDesc.buffer = *buffers[i];
            bufferViewDesc.type = BufferView::STORAGE_BYTE_ADDRESS_BUFFER;
            bufferViewDesc.size = WHOLE_SIZE;

            Result result = m_iCore.CreateBufferView(bufferViewDesc, m_TileDescriptors[i]);
            if (result != Result::SUCCESS)
                return result;
        }
    }

    m_GatherDescs.reserve(LOADER_TILE_MAX_NUM);

    D3D11_BUFFER_DESC tilePoolDesc = {};
    tilePoolDesc.ByteWidth = LOADER_TILE_MAX_NUM * LOADER_TILE_SIZE;
    tilePoolDesc.MiscFlags = D3D11_RESOURCE_MISC_TILE_POOL;

    HRESULT hr = m_DeviceD3D11.GetNativeObject()->CreateBuffer(&tilePoolDesc, nullptr, &m_TilePool);
    NRI_RETURN_ON_BAD_HRESULT(&m_DeviceD3D11, hr, "ID3D11Device::CreateBuffer");

    return Result::SUCCESS;
}

bool LoaderD3D11::IsStaged(const LoaderRequestDesc& requestDesc) {
    if (m_DecompressionPath != LoaderDecompressionPath::GPU_SHADER || requestDesc.compression == LoaderCompression::NONE)
        return false;

    if (requestDesc.dstType == LoaderDestination::BUFFER || requestDesc.dstType == LoaderDestination::SPARSE_TEXTURE_TILES)
        return true;

    const TextureD3D11& texture = (TextureD3D11&)(requestDesc.dstType == LoaderDestination::TEXTURE_MIPS ? *requestDesc.dst.textureMips.texture : *requestDesc.dst.textureRegion.texture);

    // "CopySubresourceRegion" requires resources of the same type
    return texture.GetDesc().type == TextureType::TEXTURE_2D && GetTileTexture(texture.GetDesc().format).texture;
}

bool LoaderD3D11::IsDecompressedOnDevice(LoaderDestination dstType, const TextureDesc* textureDesc) const {
    if (dstType == LoaderDestination::BUFFER || dstType == LoaderDestination::SPARSE_TEXTURE_TILES)
        return true;

    if (textureDesc->type != TextureType::TEXTURE_2D)
        return false;

    // Creation of a tiled texture could fail
    for (const LoaderTileTexture& tileTexture : m_TileTextures) {
        if (tileTexture.format == GetDxgiFormat(textureDesc->format).typeless)
            return tileTexture.texture != nullptr;
    }

    return (m_DeviceD3D11.GetFormatSupport(textureDesc->format) & FormatSupportBits::SPARSE) != 0;
}

void LoaderD3D11::Flush() {
    MultiThreadProtection multiThreadProtection(m_DeviceD3D11);

    // Otherwise fences can be not signaled for a long time
    m_DeviceD3D11.GetImmediateContext()->Flush();
}

Result LoaderD3D11::CopyFromHost(const LoaderRequestDesc& requestDesc, const uint8_t* data) {
    MultiThreadProtection multiThreadProtection(m_DeviceD3D11);
    ID3D11DeviceContextBest* context = m_DeviceD3D11.GetImmediateContext();

    if (requestDesc.dstType == LoaderDestination::BUFFER) {
        const LoaderBufferDesc& bufferDesc = requestDesc.dst.buffer;

        ID3D11Buffer* buffer = *(BufferD3D11*)bufferDesc.buffer;

        // Updates of a region are dropped for constant buffers, copies are not
        if (((BufferD3D11*)bufferDesc.buffer)->GetDesc().usage & BufferUsageBits::CONSTANT) {
            D3D11_BUFFER_DESC tempBufferDesc = {};
            tempBufferDesc.ByteWidth = bufferDesc.size;

            D3D11_SUBRESOURCE_DATA subresourceData = {};
            subresourceData.pSysMem = data;

            ComPtr<ID3D11Buffer> tempBuffer;
            HRESULT hr = m_DeviceD3D11.GetNativeObject()->CreateBuffer(&tempBufferDesc, &subresourceData, &tempBuffer);
            NRI_RETURN_ON_BAD_HRESULT(&m_DeviceD3D11, hr, "ID3D11Device::CreateBuffer");

            D3D11_BOX box = GetBufferBox(0, bufferDesc.size);
            context->CopySubresourceRegion(buffer, 0, (UINT)bufferDesc.offset, 0, 0, tempBuffer, 0, &box);
        } else {
            D3D11_BOX box = GetBufferBox(bufferDesc.offset, bufferDesc.size);
            context->UpdateSubresource1(buffer, 0, &box, data, 0, 0, 0);
        }

        return Result::SUCCESS;
    }

    const TextureD3D11& texture = (TextureD3D11&)(requestDesc.dstType == LoaderDestination::TEXTURE_MIPS ? *requestDesc.dst.textureMips.texture : *requestDesc.dst.textureRegion.texture);
    const TextureDesc& textureDesc = texture.GetDesc();

    if (requestDesc.dstType == LoaderDestination::SPARSE_TEXTURE_TILES) {
        D3D11_TILED_RESOURCE_COORDINATE coordinate;
        D3D11_TILE_REGION_SIZE regionSize;
        GetTileRegion(texture, requestDesc, coordinate, regionSize);

        context->UpdateTiles(texture, &coordinate, &regionSize, data, 0);

        return Result::SUCCESS;
    }

    ForEachLoaderTextureCopy(GraphicsAPI::D3D11, textureDesc, {}, requestDesc, [&](const LoaderTextureCopy& copy) {
        const TextureRegionDesc& region = copy.region;

        D3D11_BOX box = {};
        box.left = region.x;
        box.top = region.y;
        box.front = region.z;
        box.right = box.left + region.width;
        box.bottom = box.top + region.height;
        box.back = box.front + region.depth;

        bool isWholeSubresource = region.width == texture.GetSize(0, region.mipOffset) && region.height == texture.GetSize(1, region.mipOffset) && region.depth == texture.GetSize(2, region.mipOffset);
        uint32_t subresource = texture.GetSubresourceIndex(region.layerOffset, region.mipOffset);

        context->UpdateSubresource1(texture, subresource, isWholeSubresource ? nullptr : &box, data + copy.dataLayout.offset, copy.dataLayout.rowPitch, copy.dataLayout.slicePitch, 0);
    });

    return Result::SUCCESS;
}

// Buffer to texture copies don't exist in D3D11, except "CopyTiles": data is copied to tiled textures, which can be used as a source for any texture of the same format
LoaderTileTexture LoaderD3D11::GetTileTexture(Format format) {
    LoaderTileTexture tileTexture = {};
    tileTexture.format = GetDxgiFormat(format).typeless;

    for (const LoaderTileTexture& other : m_TileTextures) {
        if (other.format == tileTexture.format)
            return other;
    }

    // Standard tile shapes: from 256 x 256 blocks (1 byte) to 64 x 64 blocks (16 bytes)
    const FormatProps& formatProps = GetFormatProps(format);
    uint32_t blockNumLog2 = 0;
    while ((formatProps.stride << (blockNumLog2 + 1)) <= LOADER_TILE_SIZE)
        blockNumLog2++;

    tileTexture.tileWidth = formatProps.blockWidth << ((blockNumLog2 + 1) / 2);
    tileTexture.tileHeight = formatProps.blockHeight << (blockNumLog2 / 2);

    HRESULT hr = E_NOTIMPL;
    if ((m_DeviceD3D11.GetFormatSupport(format) & FormatSupportBits::SPARSE) && CreateTileResources() == Result::SUCCESS) {
        D3D11_TEXTURE2D_DESC textureDesc = {};
        textureDesc.Width = tileTexture.tileWidth * LOADER_TILE_GRID_SIZE;
        textureDesc.Height = tileTexture.tileHeight * LOADER_TILE_GRID_SIZE;
        textureDesc.MipLevels = 1;
        textureDesc.ArraySize = 1;
        textureDesc.Format = tileTexture.format;
        textureDesc.SampleDesc.Count = 1;
        textureDesc.MiscFlags = D3D11_RESOURCE_MISC_TILED;

        hr = m_DeviceD3D11.GetNativeObject()->CreateTexture2D(&textureDesc, nullptr, &tileTexture.texture);
    }

    if (SUCCEEDED(hr)) {
        MultiThreadProtection multiThreadProtection(m_DeviceD3D11);

        D3D11_TILED_RESOURCE_COORDINATE coordinate = {};
        D3D11_TILE_REGION_SIZE regionSize = {};
        regionSize.NumTiles = LOADER_TILE_MAX_NUM;
        UINT rangeFlags = 0;
        UINT rangeOffset = 0;
        UINT rangeTileNum = LOADER_TILE_MAX_NUM;

        hr = m_DeviceD3D11.GetImmediateContext()->UpdateTileMappings(tileTexture.texture, 1, &coordinate, &regionSize, m_TilePool, 1, &rangeFlags, &rangeOffset, &rangeTileNum, 0);
    }

    if (FAILED(hr)) {
        tileTexture.texture = nullptr;
        NRI_REPORT_WARNING(&m_DeviceD3D11, "Decompression on the GPU can't be used for '%s' textures, result = 0x%08X. Falling back to the CPU", formatProps.name, hr);
    }

    m_TileTextures.push_back(tileTexture);

    return tileTexture;
}

void LoaderD3D11::CopyToTexture(const LoaderRequest& request) {
    const LoaderRequestDesc& requestDesc = request.desc;
    const TextureD3D11& texture = (TextureD3D11&)(requestDesc.dstType == LoaderDestination::TEXTURE_MIPS ? *requestDesc.dst.textureMips.texture : *requestDesc.dst.textureRegion.texture);
    const TextureDesc& textureDesc = texture.GetDesc();
    const FormatProps& formatProps = GetFormatProps(textureDesc.format);

    if (requestDesc.dstType == LoaderDestination::SPARSE_TEXTURE_TILES) {
        D3D11_TILED_RESOURCE_COORDINATE coordinate;
        D3D11_TILE_REGION_SIZE regionSize;
        GetTileRegion(texture, requestDesc, coordinate, regionSize);

        m_DeviceD3D11.GetImmediateContext()->CopyTiles(texture, &coordinate, &regionSize, *(BufferD3D11*)m_OutputBuffer, request.outputOffset, D3D11_TILE_COPY_LINEAR_BUFFER_TO_SWIZZLED_TILED_RESOURCE);

        return;
    }

    const LoaderTileTexture tileTexture = GetTileTexture(textureDesc.format);
    uint32_t tileWidth = tileTexture.tileWidth;
    uint32_t tileHeight = tileTexture.tileHeight;

    ForEachLoaderTextureCopy(GraphicsAPI::D3D11, textureDesc, {}, requestDesc, [&](const LoaderTextureCopy& copy) {
        const TextureRegionDesc& region = copy.region;
        uint32_t subresource = texture.GetSubresourceIndex(region.layerOffset, region.mipOffset);

        for (uint32_t y = 0; y < region.height; y += tileHeight) {
            uint64_t rowOffset = request.outputOffset + copy.dataLayout.offset + uint64_t(y / formatProps.blockHeight) * copy.dataLayout.rowPitch;
            uint32_t height = std::min<uint32_t>(tileHeight, region.height - y);

            for (uint32_t x = 0; x < region.width;) {
                if (m_GatherDescs.size() == LOADER_TILE_MAX_NUM)
                    CopyTiles();

                uint32_t tileIndex = (uint32_t)m_GatherDescs.size();
                uint32_t tileX = tileIndex % LOADER_TILE_GRID_SIZE;
                uint32_t tileY = tileIndex / LOADER_TILE_GRID_SIZE;
                uint32_t tileNum = std::min((region.width - x + tileWidth - 1) / tileWidth, LOADER_TILE_GRID_SIZE - tileX);
                uint32_t width = std::min(tileNum * tileWidth, region.width - x);

                if (m_TileRanges.empty() || m_TileRanges.back().texture != tileTexture.texture)
                    m_TileRanges.push_back({tileTexture.texture, tileIndex, 0});

                m_TileRanges.back().tileNum += tileNum;

                LoaderTileCopy& tileCopy = m_TileCopies.emplace_back();
                tileCopy = {};
                tileCopy.dst = texture;
                tileCopy.src = tileTexture.texture;
                tileCopy.srcBox.left = tileX * tileWidth;
                tileCopy.srcBox.top = tileY * tileHeight;
                tileCopy.srcBox.right = tileCopy.srcBox.left + width;
                tileCopy.srcBox.bottom = tileCopy.srcBox.top + height;
                tileCopy.srcBox.back = 1;
                tileCopy.dstSubresource = subresource;
                tileCopy.dstX = region.x + x;
                tileCopy.dstY = region.y + y;

                for (uint32_t i = 0; i < tileNum; i++) {
                    LoaderGatherDesc& gatherDesc = m_GatherDescs.emplace_back();
                    gatherDesc.inputOffset = (uint32_t)rowOffset + x / formatProps.blockWidth * formatProps.stride;
                    gatherDesc.inputRowPitch = copy.dataLayout.rowPitch;
                    gatherDesc.rowPitch = tileWidth / formatProps.blockWidth * formatProps.stride;
                    gatherDesc.rowNum = (height + formatProps.blockHeight - 1) / formatProps.blockHeight;

                    x += tileWidth;
                }
            }
        }
    });
}

void LoaderD3D11::CopyTiles() {
    if (m_GatherDescs.empty())
        return;

    ID3D11DeviceContextBest* context = m_DeviceD3D11.GetImmediateContext();
    ID3D11Buffer* tileBuffer = *(BufferD3D11*)m_TileBuffer;

    D3D11_BOX gatherDescBox = GetBufferBox(0, m_GatherDescs.size() * sizeof(LoaderGatherDesc));
    context->UpdateSubresource1(*(BufferD3D11*)m_GatherDescBuffer, 0, &gatherDescBox, m_GatherDescs.data(), 0, 0, 0);

    std::array<ID3D11UnorderedAccessView*, 3> storages = {*(DescriptorD3D11*)m_TileDescriptors[0], *(DescriptorD3D11*)m_Descriptors[1], *(DescriptorD3D11*)m_TileDescriptors[1]};
    context->CSSetShader(m_GatherShader, nullptr, 0);
    context->CSSetUnorderedAccessViews(0, (UINT)storages.size(), storages.data(), nullptr);
    context->Dispatch((UINT)m_GatherDescs.size(), 1, 1);

    storages = {};
    context->CSSetUnorderedAccessViews(0, (UINT)storages.size(), storages.data(), nullptr);

    // The same memory could be used by a texture with a different format
    context->TiledResourceBarrier(nullptr, nullptr);

    for (const LoaderTileRange& tileRange : m_TileRanges) {
        D3D11_TILED_RESOURCE_COORDINATE coordinate = {};
        coordinate.X = tileRange.tileOffset % LOADER_TILE_GRID_SIZE;
        coordinate.Y = tileRange.tileOffset / LOADER_TILE_GRID_SIZE;

        D3D11_TILE_REGION_SIZE regionSize = {};
        regionSize.NumTiles = tileRange.tileNum;

        context->CopyTiles(tileRange.texture, &coordinate, &regionSize, tileBuffer, uint64_t(tileRange.tileOffset) * LOADER_TILE_SIZE, D3D11_TILE_COPY_LINEAR_BUFFER_TO_SWIZZLED_TILED_RESOURCE);
    }

    for (const LoaderTileCopy& tileCopy : m_TileCopies)
        context->CopySubresourceRegion(tileCopy.dst, tileCopy.dstSubresource, tileCopy.dstX, tileCopy.dstY, 0, tileCopy.src, 0, &tileCopy.srcBox);

    m_GatherDescs.clear();
    m_TileRanges.clear();
    m_TileCopies.clear();
}

Result LoaderD3D11::Record(LoaderSubmission& submission) {
    MultiThreadProtection multiThreadProtection(m_DeviceD3D11);
    ID3D11DeviceContextBest* context = m_DeviceD3D11.GetImmediateContext();
    ID3D11Buffer* outputBuffer = *(BufferD3D11*)m_OutputBuffer;

    LoaderConstants constants = {};
    Result result = StageTileDescs(constants);
    if (result != Result::SUCCESS)
        return result;

    // Clears and dispatches below depend on each other
    m_DeviceD3D11.EndUAVOverlap();

    { // Decompress
        auto copyInput = [&](uint64_t offset, uint64_t size) {
            D3D11_BOX box = GetBufferBox(offset, size);
            context->CopySubresourceRegion(*(BufferD3D11*)m_InputBuffer, 0, box.left, 0, 0, *(BufferD3D11*)m_StagingBuffer, 0, &box);
        };
        ForEachInputRange(copyInput);
        copyInput(constants.tileDescOffset, constants.tileNum * sizeof(LoaderTileDesc));

        std::array<uint8_t, 16> constantData = {};
        static_assert(sizeof(constants) <= sizeof(constantData), "Unexpected size");
        memcpy(constantData.data(), &constants, sizeof(constants));
        context->UpdateSubresource(m_ConstantBuffer, 0, nullptr, constantData.data(), 0, 0);

        std::array<UINT, 4> zeros = {};
        context->ClearUnorderedAccessViewUint(*(DescriptorD3D11*)m_Descriptors[2], zeros.data());

        ID3D11Buffer* constantBuffer = m_ConstantBuffer;
        std::array<ID3D11UnorderedAccessView*, 3> storages = {*(DescriptorD3D11*)m_Descriptors[0], *(DescriptorD3D11*)m_Descriptors[1], *(DescriptorD3D11*)m_Descriptors[2]};
        context->CSSetShader(m_DecompressShader, nullptr, 0);
        context->CSSetConstantBuffers(0, 1, &constantBuffer);
        context->CSSetUnorderedAccessViews(0, (UINT)storages.size(), storages.data(), nullptr);

        // Groups take tiles until nothing is left
        context->Dispatch(std::min(constants.tileNum, LOADER_DISPATCH_MAX_NUM), 1, 1);

        storages = {};
        context->CSSetUnorderedAccessViews(0, (UINT)storages.size(), storages.data(), nullptr);

        context->CopyResource(*(BufferD3D11*)submission.statusReadbackBuffer, *(BufferD3D11*)m_StatusBuffer);
    }

    // Copy
    ForEachRecordedRequest([&](const LoaderRequest& request) {
        if (request.desc.dstType == LoaderDestination::BUFFER) {
            const LoaderBufferDesc& bufferDesc = request.desc.dst.buffer;
            D3D11_BOX box = GetBufferBox(request.outputOffset, bufferDesc.size);

            context->CopySubresourceRegion(*(BufferD3D11*)bufferDesc.buffer, 0, (UINT)bufferDesc.offset, 0, 0, outputBuffer, 0, &box);
        } else
            CopyToTexture(request);
    });

    CopyTiles();

    ID3D11Buffer* constantBuffer = nullptr;
    context->CSSetConstantBuffers(0, 1, &constantBuffer);
    context->CSSetShader(nullptr, nullptr, 0);

    m_DeviceD3D11.BeginUAVOverlap();

    return Result::SUCCESS;
}

#endif
