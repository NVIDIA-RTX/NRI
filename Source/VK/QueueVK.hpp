// © 2021 NVIDIA Corporation

Result QueueVK::Create(QueueType type, uint32_t familyIndex, VkQueue handle, Lock* sharedLock) {
    m_Type = type;
    m_FamilyIndex = familyIndex;
    m_Handle = handle;
    m_Lock = sharedLock ? sharedLock : &m_OwnLock;

    return Result::SUCCESS;
}

NRI_INLINE void QueueVK::SetDebugName(const char* name) {
    ExclusiveScope lock(*m_Lock);

    m_Device.SetDebugNameToTrivialObject(VK_OBJECT_TYPE_QUEUE, (uint64_t)m_Handle, name);
}

NRI_INLINE void QueueVK::BeginAnnotation(const char* name, uint32_t bgra) {
    ExclusiveScope lock(*m_Lock);

    VkDebugUtilsLabelEXT info = {VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT};
    info.pLabelName = name;
    info.color[0] = ((bgra >> 16) & 0xFF) / 255.0f;
    info.color[1] = ((bgra >> 8) & 0xFF) / 255.0f;
    info.color[2] = ((bgra >> 0) & 0xFF) / 255.0f;
    info.color[3] = 1.0f; // PIX sets alpha to 1

    const auto& vk = m_Device.GetDispatchTable();
    if (vk.QueueBeginDebugUtilsLabelEXT)
        vk.QueueBeginDebugUtilsLabelEXT(m_Handle, &info);
}

NRI_INLINE void QueueVK::EndAnnotation() {
    ExclusiveScope lock(*m_Lock);

    const auto& vk = m_Device.GetDispatchTable();
    if (vk.QueueEndDebugUtilsLabelEXT)
        vk.QueueEndDebugUtilsLabelEXT(m_Handle);
}

NRI_INLINE void QueueVK::Annotation(const char* name, uint32_t bgra) {
    ExclusiveScope lock(*m_Lock);

    VkDebugUtilsLabelEXT info = {VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT};
    info.pLabelName = name;
    info.color[0] = ((bgra >> 16) & 0xFF) / 255.0f;
    info.color[1] = ((bgra >> 8) & 0xFF) / 255.0f;
    info.color[2] = ((bgra >> 0) & 0xFF) / 255.0f;
    info.color[3] = 1.0f; // PIX sets alpha to 1

    const auto& vk = m_Device.GetDispatchTable();
    if (vk.QueueInsertDebugUtilsLabelEXT)
        vk.QueueInsertDebugUtilsLabelEXT(m_Handle, &info);
}

NRI_INLINE void QueueVK::GetCalibratedTimestamps(uint64_t& timestampGPU, uint64_t& timestampCPU) {
    timestampGPU = 0;
    timestampCPU = 0;

    VkCalibratedTimestampInfoKHR timestampInfos[2] = {};
    {
        // GPU
        timestampInfos[0].sType = VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_KHR;
        timestampInfos[0].timeDomain = VK_TIME_DOMAIN_DEVICE_KHR;

        // CPU
        timestampInfos[1].sType = VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_KHR;
        timestampInfos[1].timeDomain = m_Device.GetCalibratedTimestampCPUTimeDomain();
    }

    uint64_t timestamps[2] = {};
    uint64_t maxDeviation = 0;

    const auto& vk = m_Device.GetDispatchTable();
    VkResult vkResult = vk.GetCalibratedTimestampsEXT(m_Device, 2, timestampInfos, timestamps, &maxDeviation);
    NRI_RETURN_VOID_ON_BAD_VKRESULT(&m_Device, vkResult, "GetCalibratedTimestampsKHR");

    timestampGPU = timestamps[0];
    timestampCPU = timestamps[1];
}

NRI_INLINE Result QueueVK::Submit(const QueueSubmitDesc& queueSubmitDesc) {
    ExclusiveScope lock(*m_Lock);
    const VkPipelineStageFlags2 unsupportedStages = m_Device.GetUnsupportedPipelineStages();

    Scratch<VkSemaphoreSubmitInfo> waitSemaphores = NRI_ALLOCATE_SCRATCH(m_Device, VkSemaphoreSubmitInfo, queueSubmitDesc.waitFenceNum);
    for (uint32_t i = 0; i < queueSubmitDesc.waitFenceNum; i++) {
        waitSemaphores[i] = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
        waitSemaphores[i].semaphore = *(FenceVK*)queueSubmitDesc.waitFences[i].fence;
        waitSemaphores[i].value = queueSubmitDesc.waitFences[i].value;
        waitSemaphores[i].stageMask = GetPipelineStageFlags(queueSubmitDesc.waitFences[i].stages) & ~unsupportedStages;
    }

    Scratch<VkCommandBufferSubmitInfo> commandBuffers = NRI_ALLOCATE_SCRATCH(m_Device, VkCommandBufferSubmitInfo, queueSubmitDesc.commandBufferNum);
    for (uint32_t i = 0; i < queueSubmitDesc.commandBufferNum; i++) {
        commandBuffers[i] = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
        commandBuffers[i].commandBuffer = *(CommandBufferVK*)queueSubmitDesc.commandBuffers[i];
    }

    Scratch<VkSemaphoreSubmitInfo> signalSemaphores = NRI_ALLOCATE_SCRATCH(m_Device, VkSemaphoreSubmitInfo, queueSubmitDesc.signalFenceNum);
    for (uint32_t i = 0; i < queueSubmitDesc.signalFenceNum; i++) {
        signalSemaphores[i] = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
        signalSemaphores[i].semaphore = *(FenceVK*)queueSubmitDesc.signalFences[i].fence;
        signalSemaphores[i].value = queueSubmitDesc.signalFences[i].value;
        signalSemaphores[i].stageMask = GetPipelineStageFlags(queueSubmitDesc.signalFences[i].stages) & ~unsupportedStages;
    }

    const auto& vk = m_Device.GetDispatchTable();

    // Without "synchronization2" (a wrapped device with unknown features): a Vulkan 1.0 submission with timeline semaphore values
    if (!m_Device.m_IsSupported.synchronization2) {
        Scratch<VkSemaphore> waitSemaphores1 = NRI_ALLOCATE_SCRATCH(m_Device, VkSemaphore, queueSubmitDesc.waitFenceNum);
        Scratch<uint64_t> waitValues = NRI_ALLOCATE_SCRATCH(m_Device, uint64_t, queueSubmitDesc.waitFenceNum);
        Scratch<VkPipelineStageFlags> waitStages = NRI_ALLOCATE_SCRATCH(m_Device, VkPipelineStageFlags, queueSubmitDesc.waitFenceNum);
        for (uint32_t i = 0; i < queueSubmitDesc.waitFenceNum; i++) {
            VkPipelineStageFlags stages = GetPipelineStageFlags1(waitSemaphores[i].stageMask);
            if (!stages)
                stages = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT; // "BOTTOM_OF_PIPE" in the second scope means none

            waitSemaphores1[i] = waitSemaphores[i].semaphore;
            waitValues[i] = waitSemaphores[i].value;
            waitStages[i] = stages;
        }

        Scratch<VkCommandBuffer> commandBuffers1 = NRI_ALLOCATE_SCRATCH(m_Device, VkCommandBuffer, queueSubmitDesc.commandBufferNum);
        for (uint32_t i = 0; i < queueSubmitDesc.commandBufferNum; i++)
            commandBuffers1[i] = commandBuffers[i].commandBuffer;

        Scratch<VkSemaphore> signalSemaphores1 = NRI_ALLOCATE_SCRATCH(m_Device, VkSemaphore, queueSubmitDesc.signalFenceNum);
        Scratch<uint64_t> signalValues = NRI_ALLOCATE_SCRATCH(m_Device, uint64_t, queueSubmitDesc.signalFenceNum);
        for (uint32_t i = 0; i < queueSubmitDesc.signalFenceNum; i++) {
            signalSemaphores1[i] = signalSemaphores[i].semaphore;
            signalValues[i] = signalSemaphores[i].value;
        }

        VkTimelineSemaphoreSubmitInfo timelineInfo = {VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
        timelineInfo.waitSemaphoreValueCount = queueSubmitDesc.waitFenceNum;
        timelineInfo.pWaitSemaphoreValues = waitValues;
        timelineInfo.signalSemaphoreValueCount = queueSubmitDesc.signalFenceNum;
        timelineInfo.pSignalSemaphoreValues = signalValues;

        VkSubmitInfo submitInfo1 = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submitInfo1.pNext = &timelineInfo;
        submitInfo1.waitSemaphoreCount = queueSubmitDesc.waitFenceNum;
        submitInfo1.pWaitSemaphores = waitSemaphores1;
        submitInfo1.pWaitDstStageMask = waitStages;
        submitInfo1.commandBufferCount = queueSubmitDesc.commandBufferNum;
        submitInfo1.pCommandBuffers = commandBuffers1;
        submitInfo1.signalSemaphoreCount = queueSubmitDesc.signalFenceNum;
        submitInfo1.pSignalSemaphores = signalSemaphores1;

        VkResult vkResult = vk.QueueSubmit(m_Handle, 1, &submitInfo1, VK_NULL_HANDLE);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "QueueSubmit");

        return Result::SUCCESS;
    }

    VkSubmitInfo2 submitInfo = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submitInfo.waitSemaphoreInfoCount = queueSubmitDesc.waitFenceNum;
    submitInfo.pWaitSemaphoreInfos = waitSemaphores;
    submitInfo.commandBufferInfoCount = queueSubmitDesc.commandBufferNum;
    submitInfo.pCommandBufferInfos = commandBuffers;
    submitInfo.signalSemaphoreInfoCount = queueSubmitDesc.signalFenceNum;
    submitInfo.pSignalSemaphoreInfos = signalSemaphores;

    VkLatencySubmissionPresentIdNV presentId = {VK_STRUCTURE_TYPE_LATENCY_SUBMISSION_PRESENT_ID_NV};
    if (queueSubmitDesc.swapChain && m_Device.GetDesc().features.lowLatency) {
        presentId.presentID = queueSubmitDesc.presentId;
        submitInfo.pNext = &presentId;
    }

    VkResult vkResult = vk.QueueSubmit2(m_Handle, 1, &submitInfo, VK_NULL_HANDLE);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "QueueSubmit2");

    return Result::SUCCESS;
}

NRI_INLINE Result QueueVK::BindTiles(const BindTilesDesc& bindTilesDesc) {
    NRI_CHECK(m_Device.IsSparseBindingFamily(m_FamilyIndex), "The queue family has no sparse binding (see 'features.bindTilesOnCompute' and 'features.bindTilesOnCopy')");

    ExclusiveScope lock(*m_Lock);

    Scratch<VkSemaphore> waitSemaphores = NRI_ALLOCATE_SCRATCH(m_Device, VkSemaphore, bindTilesDesc.waitFenceNum);
    Scratch<uint64_t> waitValues = NRI_ALLOCATE_SCRATCH(m_Device, uint64_t, bindTilesDesc.waitFenceNum);

    for (uint32_t i = 0; i < bindTilesDesc.waitFenceNum; i++) {
        waitSemaphores[i] = *(FenceVK*)bindTilesDesc.waitFences[i].fence;
        waitValues[i] = bindTilesDesc.waitFences[i].value;
    }

    // Count native binds: "singleMemoryTile" maps every tile to the same memory, one bind per tile
    uint32_t bufferBindNum = 0;

    for (uint32_t i = 0; i < bindTilesDesc.bufferNum; i++) {
        const BufferTileBindingDesc& bufferTileBindingDesc = bindTilesDesc.buffers[i];
        const BufferVK& buffer = *(BufferVK*)bufferTileBindingDesc.buffer;
        const uint64_t size = bufferTileBindingDesc.size == WHOLE_SIZE ? buffer.GetDesc().size - bufferTileBindingDesc.offset : bufferTileBindingDesc.size;

        bufferBindNum += bufferTileBindingDesc.singleMemoryTile ? (uint32_t)((size + TILE_SIZE - 1) / TILE_SIZE) : 1;
    }

    uint32_t imageBindNum = 0;
    uint32_t opaqueBindNum = 0;

    for (uint32_t i = 0; i < bindTilesDesc.textureNum; i++) {
        const TextureTileBindingDesc& textureTileBindingDesc = bindTilesDesc.textures[i];
        const TextureVK& texture = *(TextureVK*)textureTileBindingDesc.texture;
        const VkSparseImageMemoryRequirements& sparseMemoryRequirements = texture.GetSparseMemoryRequirements();
        const TextureRegionDesc& region = textureTileBindingDesc.region;

        if (region.mipOffset >= sparseMemoryRequirements.imageMipTailFirstLod)
            opaqueBindNum += textureTileBindingDesc.singleMemoryTile ? (uint32_t)(sparseMemoryRequirements.imageMipTailSize / TILE_SIZE) : 1;
        else {
            const VkExtent3D& granularity = sparseMemoryRequirements.formatProperties.imageGranularity;
            const Dim_t width = region.width == WHOLE_SIZE ? texture.GetSize(0, region.mipOffset) - region.x : region.width;
            const Dim_t height = region.height == WHOLE_SIZE ? texture.GetSize(1, region.mipOffset) - region.y : region.height;
            const Dim_t depth = region.depth == WHOLE_SIZE ? texture.GetSize(2, region.mipOffset) - region.z : region.depth;

            imageBindNum += ((width + granularity.width - 1) / granularity.width) * ((height + granularity.height - 1) / granularity.height) * ((depth + granularity.depth - 1) / granularity.depth);
        }
    }

    Scratch<VkSparseMemoryBind> bufferBinds = NRI_ALLOCATE_SCRATCH(m_Device, VkSparseMemoryBind, bufferBindNum);
    Scratch<VkSparseBufferMemoryBindInfo> bufferBindInfos = NRI_ALLOCATE_SCRATCH(m_Device, VkSparseBufferMemoryBindInfo, bindTilesDesc.bufferNum);
    uint32_t bufferBindIndex = 0;

    for (uint32_t i = 0; i < bindTilesDesc.bufferNum; i++) {
        const BufferTileBindingDesc& bufferTileBindingDesc = bindTilesDesc.buffers[i];
        const BufferVK& buffer = *(BufferVK*)bufferTileBindingDesc.buffer;
        const MemoryVK* memory = (MemoryVK*)bufferTileBindingDesc.memory;
        NRI_CHECK(!memory || (memory->GetHandle() && ((memory->GetOffset() + bufferTileBindingDesc.memoryOffset) % TILE_SIZE) == 0), "Tiles need memory with a handle and a tile-aligned offset");

        // The size of a bind is a multiple of the sparse block size, even at the end of the buffer
        const uint64_t bindingSize = bufferTileBindingDesc.size == WHOLE_SIZE ? buffer.GetDesc().size - bufferTileBindingDesc.offset : bufferTileBindingDesc.size;
        const uint64_t size = Align(bindingSize, (uint64_t)buffer.GetSparseAlignment());
        const uint32_t tileNum = bufferTileBindingDesc.singleMemoryTile ? (uint32_t)((bindingSize + TILE_SIZE - 1) / TILE_SIZE) : 1;

        bufferBindInfos[i] = {buffer.GetHandle(), tileNum, &bufferBinds[bufferBindIndex]};

        for (uint32_t j = 0; j < tileNum; j++) {
            VkSparseMemoryBind& bind = bufferBinds[bufferBindIndex++];
            bind = {};
            bind.resourceOffset = bufferTileBindingDesc.offset + (uint64_t)j * TILE_SIZE;
            bind.size = bufferTileBindingDesc.singleMemoryTile ? std::min((uint64_t)TILE_SIZE, size - (uint64_t)j * TILE_SIZE) : size;
            bind.memory = memory ? memory->GetHandle() : VK_NULL_HANDLE;
            bind.memoryOffset = memory ? memory->GetOffset() + bufferTileBindingDesc.memoryOffset : 0;
        }
    }

    // Standard mips are bound by regions, packed mips as an opaque range per layer
    Scratch<VkSparseImageMemoryBind> imageBinds = NRI_ALLOCATE_SCRATCH(m_Device, VkSparseImageMemoryBind, imageBindNum);
    Scratch<VkSparseImageMemoryBindInfo> imageBindInfos = NRI_ALLOCATE_SCRATCH(m_Device, VkSparseImageMemoryBindInfo, bindTilesDesc.textureNum);
    Scratch<VkSparseMemoryBind> opaqueBinds = NRI_ALLOCATE_SCRATCH(m_Device, VkSparseMemoryBind, opaqueBindNum);
    Scratch<VkSparseImageOpaqueMemoryBindInfo> opaqueBindInfos = NRI_ALLOCATE_SCRATCH(m_Device, VkSparseImageOpaqueMemoryBindInfo, bindTilesDesc.textureNum);
    uint32_t imageBindIndex = 0;
    uint32_t opaqueBindIndex = 0;
    uint32_t imageBindInfoNum = 0;
    uint32_t opaqueBindInfoNum = 0;

    for (uint32_t i = 0; i < bindTilesDesc.textureNum; i++) {
        const TextureTileBindingDesc& textureTileBindingDesc = bindTilesDesc.textures[i];
        const TextureRegionDesc& region = textureTileBindingDesc.region;
        const TextureVK& texture = *(TextureVK*)textureTileBindingDesc.texture;
        const MemoryVK* memory = (MemoryVK*)textureTileBindingDesc.memory;
        NRI_CHECK(!memory || (memory->GetHandle() && ((memory->GetOffset() + textureTileBindingDesc.memoryOffset) % TILE_SIZE) == 0), "Tiles need memory with a handle and a tile-aligned offset");

        const VkSparseImageMemoryRequirements& sparseMemoryRequirements = texture.GetSparseMemoryRequirements();
        const VkDeviceMemory memoryHandle = memory ? memory->GetHandle() : VK_NULL_HANDLE;
        const VkDeviceSize memoryOffset = memory ? memory->GetOffset() + textureTileBindingDesc.memoryOffset : 0;

        if (region.mipOffset >= sparseMemoryRequirements.imageMipTailFirstLod) {
            const VkDeviceSize tailOffset = sparseMemoryRequirements.imageMipTailOffset + region.layerOffset * sparseMemoryRequirements.imageMipTailStride;
            const uint32_t chunkNum = textureTileBindingDesc.singleMemoryTile ? (uint32_t)(sparseMemoryRequirements.imageMipTailSize / TILE_SIZE) : 1;

            opaqueBindInfos[opaqueBindInfoNum++] = {texture.GetHandle(), chunkNum, &opaqueBinds[opaqueBindIndex]};

            for (uint32_t j = 0; j < chunkNum; j++) {
                VkSparseMemoryBind& bind = opaqueBinds[opaqueBindIndex++];
                bind = {};
                bind.resourceOffset = tailOffset + (uint64_t)j * TILE_SIZE;
                bind.size = textureTileBindingDesc.singleMemoryTile ? TILE_SIZE : sparseMemoryRequirements.imageMipTailSize;
                bind.memory = memoryHandle;
                bind.memoryOffset = memoryOffset;
            }
        } else {
            const VkExtent3D& granularity = sparseMemoryRequirements.formatProperties.imageGranularity;
            const Dim_t mipWidth = texture.GetSize(0, region.mipOffset);
            const Dim_t mipHeight = texture.GetSize(1, region.mipOffset);
            const Dim_t mipDepth = texture.GetSize(2, region.mipOffset);
            const Dim_t width = region.width == WHOLE_SIZE ? mipWidth - region.x : region.width;
            const Dim_t height = region.height == WHOLE_SIZE ? mipHeight - region.y : region.height;
            const Dim_t depth = region.depth == WHOLE_SIZE ? mipDepth - region.z : region.depth;

            // One bind per tile: the memory order of the blocks of a larger bind is not defined, D3D12 walks tiles in "x", "y", "z" order
            const VkDeviceSize memoryStep = textureTileBindingDesc.singleMemoryTile ? 0 : TILE_SIZE;
            const uint32_t firstBind = imageBindIndex;
            uint32_t tileIndex = 0;

            for (uint32_t z = 0; z < depth; z += granularity.depth) {
                for (uint32_t y = 0; y < height; y += granularity.height) {
                    for (uint32_t x = 0; x < width; x += granularity.width) {
                        VkSparseImageMemoryBind& bind = imageBinds[imageBindIndex++];
                        bind = {};
                        bind.subresource = {VK_IMAGE_ASPECT_COLOR_BIT, region.mipOffset, region.layerOffset};
                        bind.offset = {(int32_t)(region.x + x), (int32_t)(region.y + y), (int32_t)(region.z + z)};
                        bind.extent = {std::min(granularity.width, width - x), std::min(granularity.height, height - y), std::min(granularity.depth, depth - z)};
                        bind.memory = memoryHandle;
                        bind.memoryOffset = memory ? memoryOffset + memoryStep * tileIndex++ : 0;
                    }
                }
            }

            imageBindInfos[imageBindInfoNum++] = {texture.GetHandle(), imageBindIndex - firstBind, &imageBinds[firstBind]};
        }
    }

    Scratch<VkSemaphore> signalSemaphores = NRI_ALLOCATE_SCRATCH(m_Device, VkSemaphore, bindTilesDesc.signalFenceNum);
    Scratch<uint64_t> signalValues = NRI_ALLOCATE_SCRATCH(m_Device, uint64_t, bindTilesDesc.signalFenceNum);

    for (uint32_t i = 0; i < bindTilesDesc.signalFenceNum; i++) {
        signalSemaphores[i] = *(FenceVK*)bindTilesDesc.signalFences[i].fence;
        signalValues[i] = bindTilesDesc.signalFences[i].value;
    }

    VkTimelineSemaphoreSubmitInfo timelineInfo = {VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
    timelineInfo.waitSemaphoreValueCount = bindTilesDesc.waitFenceNum;
    timelineInfo.pWaitSemaphoreValues = waitValues;
    timelineInfo.signalSemaphoreValueCount = bindTilesDesc.signalFenceNum;
    timelineInfo.pSignalSemaphoreValues = signalValues;

    VkBindSparseInfo bindSparseInfo = {VK_STRUCTURE_TYPE_BIND_SPARSE_INFO};
    bindSparseInfo.pNext = &timelineInfo;
    bindSparseInfo.waitSemaphoreCount = bindTilesDesc.waitFenceNum;
    bindSparseInfo.pWaitSemaphores = waitSemaphores;
    bindSparseInfo.bufferBindCount = bindTilesDesc.bufferNum;
    bindSparseInfo.pBufferBinds = bufferBindInfos;
    bindSparseInfo.imageOpaqueBindCount = opaqueBindInfoNum;
    bindSparseInfo.pImageOpaqueBinds = opaqueBindInfos;
    bindSparseInfo.imageBindCount = imageBindInfoNum;
    bindSparseInfo.pImageBinds = imageBindInfos;
    bindSparseInfo.signalSemaphoreCount = bindTilesDesc.signalFenceNum;
    bindSparseInfo.pSignalSemaphores = signalSemaphores;

    const auto& vk = m_Device.GetDispatchTable();
    VkResult vkResult = vk.QueueBindSparse(m_Handle, 1, &bindSparseInfo, VK_NULL_HANDLE);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkQueueBindSparse");

    return Result::SUCCESS;
}

NRI_INLINE Result QueueVK::WaitIdle() {
    ExclusiveScope lock(*m_Lock);

    const auto& vk = m_Device.GetDispatchTable();
    VkResult vkResult = vk.QueueWaitIdle(m_Handle);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "QueueWaitIdle");

    return Result::SUCCESS;
}
