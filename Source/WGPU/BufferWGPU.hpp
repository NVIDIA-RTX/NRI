// © 2026 NVIDIA Corporation

BufferWGPU::~BufferWGPU() {
    if (m_Buffer)
        wgpuBufferRelease(m_Buffer);
}

Result BufferWGPU::Create(const BufferDesc& bufferDesc) {
    return Create(bufferDesc, MemoryLocation::DEVICE);
}

Result BufferWGPU::Create(const BufferDesc& bufferDesc, MemoryLocation memoryLocation) {
    m_Desc = bufferDesc;
    m_MemoryLocation = memoryLocation;

    return CreateNativeBuffer();
}

Result BufferWGPU::SetHostVisible(MemoryLocation memoryLocation) {
    if (m_MemoryLocation == memoryLocation)
        return Result::SUCCESS;

    MemoryLocation oldMemoryLocation = m_MemoryLocation;
    m_MemoryLocation = memoryLocation;

    if (m_Buffer && CreateNativeBuffer() != Result::SUCCESS) {
        m_MemoryLocation = oldMemoryLocation;
        return Result::FAILURE;
    }

    if (m_MemoryLocation != MemoryLocation::DEVICE && m_MemoryLocation != MemoryLocation::HOST_READBACK && m_CpuMemory.empty())
        m_CpuMemory.resize((size_t)Align(std::max<uint64_t>(m_Desc.size, 4), 4));

    return Result::SUCCESS;
}

void BufferWGPU::Unmap() {
    if (m_MemoryLocation == MemoryLocation::HOST_READBACK) {
        if (m_MappedReadback) {
            wgpuBufferUnmap(m_Buffer);
            m_MappedReadback = nullptr;
        }

        m_MapOffset = 0;
        m_MapSize = 0;
        return;
    }

    if (m_MapSize) {
        uint64_t writeOffset = AlignDown(m_MapOffset, 4);
        uint64_t writeEnd = Align(m_MapOffset + m_MapSize, 4);

        m_Device.WriteBuffer(m_Buffer, writeOffset, m_CpuMemory.data() + writeOffset, (size_t)(writeEnd - writeOffset));
    }

    m_MapOffset = 0;
    m_MapSize = 0;
}

void* BufferWGPU::Map(uint64_t offset, uint64_t size) {
    if (offset >= m_Desc.size || (size != WHOLE_SIZE && size > m_Desc.size - offset)) {
        NRI_REPORT_WARNING(&m_Device, "invalid buffer map range");

        return nullptr;
    }

    m_MapOffset = offset;
    m_MapSize = size == WHOLE_SIZE ? m_Desc.size - offset : size;

    if (m_MemoryLocation == MemoryLocation::HOST_READBACK) {
        struct MapContext {
            std::atomic<bool> completed = false;
            WGPUMapAsyncStatus status;
        } context = {};

        WGPUBufferMapCallbackInfo callbackInfo = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
        callbackInfo.mode = WGPUCallbackMode_AllowProcessEvents;
        callbackInfo.userdata1 = &context;
        callbackInfo.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* userdata1, void*) {
            MapContext& context = *(MapContext*)userdata1;
            context.status = status;
            context.completed.store(true, std::memory_order_release);
        };

        size_t mapOffset = (size_t)AlignDown(m_MapOffset, 8);
        size_t mapSize = (size_t)Align(m_MapOffset + m_MapSize - mapOffset, 4);
        wgpuBufferMapAsync(m_Buffer, WGPUMapMode_Read, mapOffset, mapSize, callbackInfo);

        // Poll the device so the readback callback can complete before we return. Waiting is for the whole queue, i.e. not wanted if the buffer is already not in use
        for (WGPUBool wait = WGPU_FALSE; !context.completed.load(std::memory_order_acquire); wait = WGPU_TRUE) {
            wgpuDevicePoll(m_Device, wait, nullptr);
            wgpuInstanceProcessEvents(m_Device.GetInstance());
        }

        if (context.status != WGPUMapAsyncStatus_Success) {
            m_MapOffset = 0;
            m_MapSize = 0;
            return nullptr;
        }

        m_MappedReadback = wgpuBufferGetConstMappedRange(m_Buffer, mapOffset, mapSize);
        if (!m_MappedReadback) {
            wgpuBufferUnmap(m_Buffer);
            m_MapOffset = 0;
            m_MapSize = 0;
            return nullptr;
        }

        return (uint8_t*)m_MappedReadback + (m_MapOffset - mapOffset);
    }

    if (m_CpuMemory.empty())
        m_CpuMemory.resize((size_t)Align(std::max<uint64_t>(m_Desc.size, 4), 4));

    if (m_MapSize) {
        uint64_t end = offset + m_MapSize;
        uint64_t offsets[2];
        uint32_t wordNum = 0;

        if (offset & 3)
            offsets[wordNum++] = AlignDown(offset, 4);

        if ((end & 3) && end < m_Desc.size) {
            uint64_t last = AlignDown(end, 4);
            if (!wordNum || last != offsets[0])
                offsets[wordNum++] = last;
        }

        // Read the partial words from the GPU because the CPU copy can be stale
        if (wordNum) {
            uint8_t words[8];
            if (m_Device.ReadBufferWords(m_Buffer, offsets, wordNum, words) != Result::SUCCESS) {
                NRI_REPORT_WARNING(&m_Device, "cannot preserve adjacent bytes of an unaligned buffer upload");
                m_MapOffset = 0;
                m_MapSize = 0;

                return nullptr;
            }

            for (uint32_t i = 0; i < wordNum; i++)
                memcpy(m_CpuMemory.data() + offsets[i], words + i * 4, 4);
        }
    }

    return m_CpuMemory.data() + offset;
}

Result BufferWGPU::CreateNativeBuffer() {
    uint64_t nativeSize = Align(std::max<uint64_t>(m_Desc.size, 4), 4);

    WGPUBufferDescriptor desc = WGPU_BUFFER_DESCRIPTOR_INIT;
    desc.size = nativeSize;
    desc.usage = m_MemoryLocation == MemoryLocation::HOST_READBACK ? WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst : GetBufferUsage(m_Desc.usage);

    WGPUBuffer buffer = wgpuDeviceCreateBuffer(m_Device, &desc);
    if (!buffer)
        return Result::FAILURE;

    if (m_Buffer)
        wgpuBufferRelease(m_Buffer);

    m_Buffer = buffer;

    if (m_MemoryLocation != MemoryLocation::DEVICE && m_MemoryLocation != MemoryLocation::HOST_READBACK)
        m_CpuMemory.resize((size_t)nativeSize);
    else
        m_CpuMemory.clear();

    return Result::SUCCESS;
}
