// © 2026 NVIDIA Corporation

#if NRI_ENABLE_LOADER_EXTENSION

LoaderVK::~LoaderVK() {
    m_iCore.DestroyBuffer(m_DecompressionRegionBuffer);
}

void LoaderVK::SetDebugName(const char* name) {
    LoaderImpl::SetDebugName(name);

    m_iCore.SetDebugName(m_DecompressionRegionBuffer, name);
}

Result LoaderVK::CreateDecompression(LoaderDecompressionPath decompressionPath) {
    if (decompressionPath != LoaderDecompressionPath::GPU_DRIVER)
        return LoaderImpl::CreateDecompression(decompressionPath);

    if (m_TileMaxNum > m_DeviceVK.GetGDeflateRegionMaxNum())
        return Result::UNSUPPORTED;

    std::array<Buffer**, 2> buffers = {&m_InputBuffer, &m_OutputBuffer};
    for (Buffer** buffer : buffers) {
        BufferVK* bufferVK = Allocate<BufferVK>(m_DeviceVK.GetAllocationCallbacks(), m_DeviceVK);
        if (!bufferVK)
            return Result::OUT_OF_MEMORY;

        *buffer = (Buffer*)bufferVK;

        Result result = bufferVK->CreateDecompressionBuffer(m_Desc.stagingBufferSize);
        if (result != Result::SUCCESS)
            return result;
    }

    // For each submission: the number of regions (occupies an element) and regions
    uint64_t regionBufferSize = uint64_t(1 + m_TileMaxNum) * sizeof(VkDecompressMemoryRegionEXT) * LOADER_SUBMISSION_MAX_NUM;

    return CreateBuffer(MemoryLocation::HOST_UPLOAD, regionBufferSize, BufferUsageBits::ARGUMENT, m_DecompressionRegionBuffer);
}

Result LoaderVK::CmdDecompress(CommandBuffer& commandBuffer) {
    if (m_DecompressionPath != LoaderDecompressionPath::GPU_DRIVER)
        return LoaderImpl::CmdDecompress(commandBuffer);

    // Regions
    uint32_t regionNum = (uint32_t)m_Tiles.size();
    uint64_t regionsOffset = (m_SubmissionNum % LOADER_SUBMISSION_MAX_NUM) * (1 + m_TileMaxNum) * sizeof(VkDecompressMemoryRegionEXT);

    VkDecompressMemoryRegionEXT* regions = (VkDecompressMemoryRegionEXT*)m_iCore.MapBuffer(*m_DecompressionRegionBuffer, regionsOffset, uint64_t(1 + regionNum) * sizeof(VkDecompressMemoryRegionEXT));
    if (!regions)
        return Result::FAILURE;

    memcpy(regions, &regionNum, sizeof(regionNum));

    VkDeviceAddress inputAddress = ((BufferVK*)m_InputBuffer)->GetDeviceAddress();
    VkDeviceAddress outputAddress = ((BufferVK*)m_OutputBuffer)->GetDeviceAddress();
    for (uint32_t i = 0; i < regionNum; i++) {
        const LoaderTileDesc& tileDesc = m_Tiles[i];
        regions[1 + i] = {inputAddress + tileDesc.inputOffset, outputAddress + tileDesc.outputOffset, tileDesc.inputSize, tileDesc.outputSize};
    }

    m_iCore.UnmapBuffer(*m_DecompressionRegionBuffer);

    // Decompression
    const auto& vk = m_DeviceVK.GetDispatchTable();
    VkCommandBuffer handle = (CommandBufferVK&)commandBuffer;

    VkMemoryBarrier2 memoryBarrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    VkDependencyInfo dependencyInfo = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependencyInfo.memoryBarrierCount = 1;
    dependencyInfo.pMemoryBarriers = &memoryBarrier;

    CmdCopyInput(commandBuffer);

    // "MEMORY_DECOMPRESSION" stage and accesses are sufficient, but "device lost" was observed with them (2026-12-23, NVIDIA 621.47, RTX 4070 SUPER)
    memoryBarrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    memoryBarrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    memoryBarrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    memoryBarrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    vk.CmdPipelineBarrier2(handle, &dependencyInfo);

    // Was faster than "vkCmdDecompressMemoryEXT" (2026-12-28, NVIDIA 621.47)
    VkDeviceAddress regionsAddress = ((BufferVK*)m_DecompressionRegionBuffer)->GetDeviceAddress() + regionsOffset;
    vk.CmdDecompressMemoryIndirectCountEXT(handle, VK_MEMORY_DECOMPRESSION_METHOD_GDEFLATE_1_0_BIT_EXT, regionsAddress + sizeof(VkDecompressMemoryRegionEXT), regionsAddress, regionNum, sizeof(VkDecompressMemoryRegionEXT));

    memoryBarrier.srcStageMask = VK_PIPELINE_STAGE_2_MEMORY_DECOMPRESSION_BIT_EXT;
    memoryBarrier.srcAccessMask = VK_ACCESS_2_MEMORY_DECOMPRESSION_WRITE_BIT_EXT;
    memoryBarrier.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    memoryBarrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    vk.CmdPipelineBarrier2(handle, &dependencyInfo);

    return Result::SUCCESS;
}

void LoaderVK::CmdCopyToTexture(CommandBuffer& commandBuffer, const LoaderRequestDesc& requestDesc, const Buffer& srcBuffer, uint64_t srcOffset) {
    const TextureVK& texture = (TextureVK&)(requestDesc.dstType == LoaderDestination::TEXTURE_MIPS ? *requestDesc.dst.textureMips.texture : *requestDesc.dst.textureRegion.texture);
    const TextureDesc& textureDesc = texture.GetDesc();
    const FormatProps& formatProps = GetFormatProps(textureDesc.format);

    TextureSparseDesc textureSparseDesc = {};
    if (requestDesc.dstType == LoaderDestination::SPARSE_TEXTURE_TILES)
        texture.GetSparseDesc(textureSparseDesc);

    m_Regions.clear();
    ForEachLoaderTextureCopy(GraphicsAPI::VK, textureDesc, textureSparseDesc, requestDesc, [&](const LoaderTextureCopy& copy) {
        VkBufferImageCopy2& region = m_Regions.emplace_back();
        region = {VK_STRUCTURE_TYPE_BUFFER_IMAGE_COPY_2};
        region.bufferOffset = srcOffset + copy.dataLayout.offset;
        region.bufferRowLength = copy.dataLayout.rowPitch / formatProps.stride * formatProps.blockWidth;
        region.bufferImageHeight = copy.dataLayout.slicePitch / copy.dataLayout.rowPitch * formatProps.blockHeight;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, copy.region.mipOffset, copy.region.layerOffset, 1};
        region.imageOffset = {copy.region.x, copy.region.y, copy.region.z};
        region.imageExtent = {copy.region.width, copy.region.height, copy.region.depth};
    });

    const auto& vk = m_DeviceVK.GetDispatchTable();
    VkCommandBuffer handle = (CommandBufferVK&)commandBuffer;
    if (m_DeviceVK.m_IsSupported.copyCommands2) {
        VkCopyBufferToImageInfo2 info = {VK_STRUCTURE_TYPE_COPY_BUFFER_TO_IMAGE_INFO_2};
        info.srcBuffer = ((BufferVK&)srcBuffer).GetHandle();
        info.dstImage = texture.GetHandle();
        info.dstImageLayout = VK_IMAGE_LAYOUT_GENERAL;
        info.regionCount = (uint32_t)m_Regions.size();
        info.pRegions = m_Regions.data();

        vk.CmdCopyBufferToImage2(handle, &info);
    } else {
        Scratch<VkBufferImageCopy> legacyRegions = NRI_ALLOCATE_SCRATCH(m_DeviceVK, VkBufferImageCopy, m_Regions.size());
        for (size_t i = 0; i < m_Regions.size(); i++)
            legacyRegions[i] = GetLegacyBufferImageCopyRegion(m_Regions[i]);

        vk.CmdCopyBufferToImage(handle, ((BufferVK&)srcBuffer).GetHandle(), texture.GetHandle(), VK_IMAGE_LAYOUT_GENERAL, (uint32_t)m_Regions.size(), legacyRegions);
    }
}

// Destinations are ready for any usage. Also synchronizes internal buffers with the next submission
void LoaderVK::CmdEnd(CommandBuffer& commandBuffer) {
    VkMemoryBarrier memoryBarrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    memoryBarrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    memoryBarrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;

    const auto& vk = m_DeviceVK.GetDispatchTable();
    vk.CmdPipelineBarrier((CommandBufferVK&)commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &memoryBarrier, 0, nullptr, 0, nullptr);
}

#endif
