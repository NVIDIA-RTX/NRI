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
    VkPipelineStageFlags2 unsupportedStages = m_Device.GetUnsupportedPipelineStages();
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
    if (queueSubmitDesc.swapChain && m_Device.GetDesc().features.latencyReport) {
        presentId.presentID = queueSubmitDesc.presentId;
        submitInfo.pNext = &presentId;
    }

    VkResult vkResult = vk.QueueSubmit2(m_Handle, 1, &submitInfo, VK_NULL_HANDLE);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "QueueSubmit2");

    return Result::SUCCESS;
}

NRI_INLINE Result QueueVK::BindSparseMemory(const BindSparseMemoryDesc& bindSparseMemoryDesc) {
    NRI_CHECK(m_Device.IsSparseBindingFamily(m_FamilyIndex), "The queue family has no sparse binding (see 'features.sparseBindingOnCompute' and 'features.sparseBindingOnCopy')");

    ExclusiveScope lock(*m_Lock);

    Scratch<VkSemaphore> waitSemaphores = NRI_ALLOCATE_SCRATCH(m_Device, VkSemaphore, bindSparseMemoryDesc.waitFenceNum);
    Scratch<uint64_t> waitValues = NRI_ALLOCATE_SCRATCH(m_Device, uint64_t, bindSparseMemoryDesc.waitFenceNum);

    for (uint32_t i = 0; i < bindSparseMemoryDesc.waitFenceNum; i++) {
        waitSemaphores[i] = *(FenceVK*)bindSparseMemoryDesc.waitFences[i].fence;
        waitValues[i] = bindSparseMemoryDesc.waitFences[i].value;
    }

    // Reusing one memory tile requires a separate native bind for each resource tile
    uint32_t bufferBindNum = 0;

    for (uint32_t i = 0; i < bindSparseMemoryDesc.bufferNum; i++) {
        const BindSparseBufferMemoryDesc& bindingDesc = bindSparseMemoryDesc.buffers[i];
        const BufferVK& buffer = *(BufferVK*)bindingDesc.buffer;
        uint64_t size = bindingDesc.size == WHOLE_SIZE ? buffer.GetDesc().size - bindingDesc.offset : bindingDesc.size;

        bufferBindNum += bindingDesc.singleMemoryTile ? (uint32_t)((size + SPARSE_TILE_SIZE - 1) / SPARSE_TILE_SIZE) : 1;
    }

    uint32_t imageBindNum = 0;
    uint32_t opaqueBindNum = 0;

    for (uint32_t i = 0; i < bindSparseMemoryDesc.textureNum; i++) {
        const BindSparseTextureMemoryDesc& bindingDesc = bindSparseMemoryDesc.textures[i];
        const TextureVK& texture = *(TextureVK*)bindingDesc.texture;
        const VkSparseImageMemoryRequirements& sparseMemoryRequirements = texture.GetSparseMemoryRequirements();
        const TextureRegionDesc& region = bindingDesc.region;
        if (region.mipOffset >= sparseMemoryRequirements.imageMipTailFirstLod)
            opaqueBindNum++;
        else {
            const VkExtent3D& granularity = sparseMemoryRequirements.formatProperties.imageGranularity;
            Dim_t width = region.width == WHOLE_SIZE ? texture.GetSize(0, region.mipOffset) - region.x : region.width;
            Dim_t height = region.height == WHOLE_SIZE ? texture.GetSize(1, region.mipOffset) - region.y : region.height;
            Dim_t depth = region.depth == WHOLE_SIZE ? texture.GetSize(2, region.mipOffset) - region.z : region.depth;

            imageBindNum += ((width + granularity.width - 1) / granularity.width) * ((height + granularity.height - 1) / granularity.height) * ((depth + granularity.depth - 1) / granularity.depth);
        }
    }

    // Consecutive bindings of the same buffer share one bind info
    Scratch<VkSparseMemoryBind> bufferBinds = NRI_ALLOCATE_SCRATCH(m_Device, VkSparseMemoryBind, bufferBindNum);
    Scratch<VkSparseBufferMemoryBindInfo> bufferBindInfos = NRI_ALLOCATE_SCRATCH(m_Device, VkSparseBufferMemoryBindInfo, bindSparseMemoryDesc.bufferNum);
    uint32_t bufferBindIndex = 0;
    uint32_t bufferBindInfoNum = 0;

    for (uint32_t i = 0; i < bindSparseMemoryDesc.bufferNum; i++) {
        const BindSparseBufferMemoryDesc& bindingDesc = bindSparseMemoryDesc.buffers[i];
        const BufferVK& buffer = *(BufferVK*)bindingDesc.buffer;
        const MemoryVK* memory = (MemoryVK*)bindingDesc.memory;
        NRI_CHECK(!memory || (memory->GetHandle() && ((memory->GetOffset() + bindingDesc.memoryOffset) % SPARSE_TILE_SIZE) == 0), "Tiles need memory with a handle and a tile-aligned offset");

        // Round the final buffer range up to a whole sparse block
        uint64_t bindingSize = bindingDesc.size == WHOLE_SIZE ? buffer.GetDesc().size - bindingDesc.offset : bindingDesc.size;
        uint64_t size = Align(bindingSize, (uint64_t)buffer.GetSparseAlignment());
        uint32_t tileNum = bindingDesc.singleMemoryTile ? (uint32_t)((bindingSize + SPARSE_TILE_SIZE - 1) / SPARSE_TILE_SIZE) : 1;

        if (bufferBindInfoNum && bufferBindInfos[bufferBindInfoNum - 1].buffer == buffer.GetHandle())
            bufferBindInfos[bufferBindInfoNum - 1].bindCount += tileNum;
        else
            bufferBindInfos[bufferBindInfoNum++] = {buffer.GetHandle(), tileNum, &bufferBinds[bufferBindIndex]};

        for (uint32_t j = 0; j < tileNum; j++) {
            VkSparseMemoryBind& bind = bufferBinds[bufferBindIndex++];
            bind = {};
            bind.resourceOffset = bindingDesc.offset + (uint64_t)j * SPARSE_TILE_SIZE;
            bind.size = bindingDesc.singleMemoryTile ? std::min((uint64_t)SPARSE_TILE_SIZE, size - (uint64_t)j * SPARSE_TILE_SIZE) : size;
            bind.memory = memory ? memory->GetHandle() : VK_NULL_HANDLE;
            bind.memoryOffset = memory ? memory->GetOffset() + bindingDesc.memoryOffset : 0;
        }
    }

    // Standard mips use image binds; packed mips use an opaque range per layer. Consecutive bindings of the same texture share one bind info
    Scratch<VkSparseImageMemoryBind> imageBinds = NRI_ALLOCATE_SCRATCH(m_Device, VkSparseImageMemoryBind, imageBindNum);
    Scratch<VkSparseImageMemoryBindInfo> imageBindInfos = NRI_ALLOCATE_SCRATCH(m_Device, VkSparseImageMemoryBindInfo, bindSparseMemoryDesc.textureNum);
    Scratch<VkSparseMemoryBind> opaqueBinds = NRI_ALLOCATE_SCRATCH(m_Device, VkSparseMemoryBind, opaqueBindNum);
    Scratch<VkSparseImageOpaqueMemoryBindInfo> opaqueBindInfos = NRI_ALLOCATE_SCRATCH(m_Device, VkSparseImageOpaqueMemoryBindInfo, bindSparseMemoryDesc.textureNum);
    uint32_t imageBindIndex = 0;
    uint32_t opaqueBindIndex = 0;
    uint32_t imageBindInfoNum = 0;
    uint32_t opaqueBindInfoNum = 0;

    for (uint32_t i = 0; i < bindSparseMemoryDesc.textureNum; i++) {
        const BindSparseTextureMemoryDesc& bindingDesc = bindSparseMemoryDesc.textures[i];
        const TextureRegionDesc& region = bindingDesc.region;
        const TextureVK& texture = *(TextureVK*)bindingDesc.texture;
        const MemoryVK* memory = (MemoryVK*)bindingDesc.memory;
        NRI_CHECK(!memory || (memory->GetHandle() && ((memory->GetOffset() + bindingDesc.memoryOffset) % SPARSE_TILE_SIZE) == 0), "Tiles need memory with a handle and a tile-aligned offset");

        const VkSparseImageMemoryRequirements& sparseMemoryRequirements = texture.GetSparseMemoryRequirements();
        VkDeviceMemory memoryHandle = memory ? memory->GetHandle() : VK_NULL_HANDLE;
        VkDeviceSize memoryOffset = memory ? memory->GetOffset() + bindingDesc.memoryOffset : 0;
        if (region.mipOffset >= sparseMemoryRequirements.imageMipTailFirstLod) {
            VkSparseMemoryBind& bind = opaqueBinds[opaqueBindIndex++];
            bind = {};
            bind.resourceOffset = sparseMemoryRequirements.imageMipTailOffset + region.layerOffset * sparseMemoryRequirements.imageMipTailStride;
            bind.size = sparseMemoryRequirements.imageMipTailSize;
            bind.memory = memoryHandle;
            bind.memoryOffset = memoryOffset;

            if (opaqueBindInfoNum && opaqueBindInfos[opaqueBindInfoNum - 1].image == texture.GetHandle())
                opaqueBindInfos[opaqueBindInfoNum - 1].bindCount++;
            else
                opaqueBindInfos[opaqueBindInfoNum++] = {texture.GetHandle(), 1, &bind};
        } else {
            const VkExtent3D& granularity = sparseMemoryRequirements.formatProperties.imageGranularity;
            Dim_t mipWidth = texture.GetSize(0, region.mipOffset);
            Dim_t mipHeight = texture.GetSize(1, region.mipOffset);
            Dim_t mipDepth = texture.GetSize(2, region.mipOffset);
            Dim_t width = region.width == WHOLE_SIZE ? mipWidth - region.x : region.width;
            Dim_t height = region.height == WHOLE_SIZE ? mipHeight - region.y : region.height;
            Dim_t depth = region.depth == WHOLE_SIZE ? mipDepth - region.z : region.depth;

            // Larger image binds do not define block order. Bind each tile separately to preserve NRI's "x", "y", "z" memory order
            VkDeviceSize memoryStep = bindingDesc.singleMemoryTile ? 0 : SPARSE_TILE_SIZE;
            uint32_t firstBind = imageBindIndex;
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

            if (imageBindInfoNum && imageBindInfos[imageBindInfoNum - 1].image == texture.GetHandle())
                imageBindInfos[imageBindInfoNum - 1].bindCount += imageBindIndex - firstBind;
            else
                imageBindInfos[imageBindInfoNum++] = {texture.GetHandle(), imageBindIndex - firstBind, &imageBinds[firstBind]};
        }
    }

    Scratch<VkSemaphore> signalSemaphores = NRI_ALLOCATE_SCRATCH(m_Device, VkSemaphore, bindSparseMemoryDesc.signalFenceNum);
    Scratch<uint64_t> signalValues = NRI_ALLOCATE_SCRATCH(m_Device, uint64_t, bindSparseMemoryDesc.signalFenceNum);

    for (uint32_t i = 0; i < bindSparseMemoryDesc.signalFenceNum; i++) {
        signalSemaphores[i] = *(FenceVK*)bindSparseMemoryDesc.signalFences[i].fence;
        signalValues[i] = bindSparseMemoryDesc.signalFences[i].value;
    }

    VkTimelineSemaphoreSubmitInfo timelineInfo = {VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
    timelineInfo.waitSemaphoreValueCount = bindSparseMemoryDesc.waitFenceNum;
    timelineInfo.pWaitSemaphoreValues = waitValues;
    timelineInfo.signalSemaphoreValueCount = bindSparseMemoryDesc.signalFenceNum;
    timelineInfo.pSignalSemaphoreValues = signalValues;

    VkBindSparseInfo bindSparseInfo = {VK_STRUCTURE_TYPE_BIND_SPARSE_INFO};
    bindSparseInfo.pNext = &timelineInfo;
    bindSparseInfo.waitSemaphoreCount = bindSparseMemoryDesc.waitFenceNum;
    bindSparseInfo.pWaitSemaphores = waitSemaphores;
    bindSparseInfo.bufferBindCount = bufferBindInfoNum;
    bindSparseInfo.pBufferBinds = bufferBindInfos;
    bindSparseInfo.imageOpaqueBindCount = opaqueBindInfoNum;
    bindSparseInfo.pImageOpaqueBinds = opaqueBindInfos;
    bindSparseInfo.imageBindCount = imageBindInfoNum;
    bindSparseInfo.pImageBinds = imageBindInfos;
    bindSparseInfo.signalSemaphoreCount = bindSparseMemoryDesc.signalFenceNum;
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
