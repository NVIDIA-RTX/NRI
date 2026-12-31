// © 2026 NVIDIA Corporation

#if NRI_ENABLE_LOADER_EXTENSION

#    if (NRI_ENABLE_VK_SUPPORT || NRI_ENABLE_WGPU_SUPPORT)
#        include "Loader.cs.spirv.h"
#    endif

#    include "libdeflate.h"

#    include <chrono>

//============================================================================================================================================================================================
#pragma region[  Files  ]

#    ifdef _WIN32

LoaderFileImpl::~LoaderFileImpl() {
    if (m_File != INVALID_HANDLE_VALUE)
        CloseHandle(m_File);

    if (m_CompletionPort)
        CloseHandle(m_CompletionPort);
}

Result LoaderFileImpl::Create(const char* path) {
    size_t length = strlen(path) + 1;
    Scratch<wchar_t> pathW = NRI_ALLOCATE_SCRATCH((DeviceBase&)m_Device, wchar_t, length);
    ConvertLoaderPath(path, pathW, length);

    m_File = CreateFileW(pathW, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED | FILE_FLAG_NO_BUFFERING, nullptr);

    // Fallback to buffered reads, if the alignment is not sufficient
    FILE_STORAGE_INFO storageInfo = {};
    if (m_File != INVALID_HANDLE_VALUE && GetFileInformationByHandleEx(m_File, FileStorageInfo, &storageInfo, sizeof(storageInfo)) && storageInfo.LogicalBytesPerSector > LOADER_READ_ALIGNMENT) {
        CloseHandle(m_File);
        m_File = CreateFileW(pathW, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    }

    LARGE_INTEGER size = {};
    if (m_File == INVALID_HANDLE_VALUE || !GetFileSizeEx(m_File, &size)) {
        NRI_REPORT_EXT_ERROR(&(DeviceBase&)m_Device, "can't open '%s', error = %u", path, GetLastError());

        return Result::EXT_ERROR;
    }

    m_Size = size.QuadPart;

    // Reads are cheaper for the host without file system filters. It's not an error if the OS, the drive or a filter doesn't support this
#        ifdef FS_BPIO_OUTPUT_ENABLE_SIZE // Windows 11 SDK ("FSCTL_MANAGE_BYPASS_IO" is not enough: SDK 20348 has it without the structs)
    FS_BPIO_INPUT bypassInput = {};
    bypassInput.Operation = FS_BPIO_OP_ENABLE;

    FS_BPIO_OUTPUT bypassOutput = {};
    OVERLAPPED overlapped = {};
    DWORD bypassOutputSize = 0;
    if (!DeviceIoControl(m_File, FSCTL_MANAGE_BYPASS_IO, &bypassInput, sizeof(bypassInput), &bypassOutput, sizeof(bypassOutput), nullptr, &overlapped) && GetLastError() == ERROR_IO_PENDING)
        GetOverlappedResult(m_File, &overlapped, &bypassOutputSize, TRUE);
#        endif

    // Without a completion port, pending reads get canceled if the thread, which has started them, exits.
    // The port must not limit the number of running threads, otherwise a thread polling its reads can stall reads of others
    constexpr DWORD CONCURRENT_THREAD_MAX_NUM = 0x7FFFFFFF;
    m_CompletionPort = CreateIoCompletionPort(m_File, nullptr, 0, CONCURRENT_THREAD_MAX_NUM);
    if (!m_CompletionPort) {
        NRI_REPORT_EXT_ERROR(&(DeviceBase&)m_Device, "CreateIoCompletionPort() failed, error = %u", GetLastError());

        return Result::EXT_ERROR;
    }

    return Result::SUCCESS;
}

LoaderReadQueue::~LoaderReadQueue() {
}

void LoaderReadQueue::Create(uint32_t) {
}

bool LoaderReadQueue::Read(LoaderRead& read, const LoaderFileImpl& file, uint64_t offset, uint32_t size, uint8_t* memory) {
    read = {};
    read.file = &file;
    read.overlapped.Offset = (DWORD)offset;
    read.overlapped.OffsetHigh = (DWORD)(offset >> 32);

    if (!ReadFile(file.m_File, memory, size, nullptr, &read.overlapped)) {
        DWORD error = GetLastError();
        bool isTooMany = error == ERROR_NO_SYSTEM_RESOURCES || error == ERROR_NOT_ENOUGH_QUOTA || error == ERROR_WORKING_SET_QUOTA || error == ERROR_INVALID_USER_BUFFER || error == ERROR_NOT_ENOUGH_MEMORY;
        if (isTooMany && m_PendingReadNum)
            return false;

        if (error != ERROR_IO_PENDING) {
            read.result = -(int64_t)error;

            return true;
        }
    }

    read.isPending = true;
    m_PendingReadNum++;

    return true;
}

bool LoaderReadQueue::IsCompleted(LoaderRead& read) {
    if (!read.isPending)
        return true;

    // Reads get completed only when removed from the port, even if they belong to other loaders
    std::array<OVERLAPPED_ENTRY, 64> entries;
    ULONG entryNum = 0;
    while (GetQueuedCompletionStatusEx(read.file->m_CompletionPort, entries.data(), (ULONG)entries.size(), &entryNum, 0, FALSE) && entryNum == entries.size())
        ;

    if (!HasOverlappedIoCompleted(&read.overlapped))
        return false;

    DWORD size = 0;
    read.result = GetOverlappedResult(read.file->m_File, &read.overlapped, &size, FALSE) ? size : -(int64_t)GetLastError();
    read.isPending = false;
    m_PendingReadNum--;

    return true;
}

void LoaderReadQueue::Cancel(LoaderRead& read) {
    if (read.isPending)
        CancelIoEx(read.file->m_File, &read.overlapped);

    while (!IsCompleted(read))
        SwitchToThread();
}

#    else

LoaderFileImpl::~LoaderFileImpl() {
    if (m_File >= 0)
        close(m_File);
}

Result LoaderFileImpl::Create(const char* path) {
    // Not all file systems support unbuffered reads, some refuse them only while reading
#        ifdef O_DIRECT
    m_File = open(path, O_RDONLY | O_CLOEXEC | O_DIRECT);
    if (m_File >= 0) {
        alignas(LOADER_READ_ALIGNMENT) std::array<uint8_t, LOADER_READ_ALIGNMENT> data;
        if (pread(m_File, data.data(), data.size(), 0) < 0) {
            close(m_File);
            m_File = -1;
        }
    }
#        endif

    if (m_File < 0)
        m_File = open(path, O_RDONLY | O_CLOEXEC);

    struct stat info = {};
    if (m_File < 0 || fstat(m_File, &info) != 0 || !S_ISREG(info.st_mode)) {
        NRI_REPORT_EXT_ERROR(&(DeviceBase&)m_Device, "can't open '%s', error = %d", path, errno);

        return Result::EXT_ERROR;
    }

#        ifdef F_NOCACHE
    fcntl(m_File, F_NOCACHE, 1);
#        endif

    m_Size = info.st_size;

    return Result::SUCCESS;
}

static int64_t ReadSynchronously(int file, uint64_t offset, uint32_t size, uint8_t* memory) {
    uint32_t total = 0;
    while (total < size) {
        ssize_t result = pread(file, memory + total, size - total, (off_t)(offset + total));
        if (result < 0 && errno == EINTR)
            continue;

        if (result < 0)
            return -(int64_t)errno;

        total += (uint32_t)result;

        // An unaligned result is the end of the file
        if (result == 0 || (result % LOADER_READ_ALIGNMENT) != 0)
            break;
    }

    return total;
}

LoaderReadQueue::~LoaderReadQueue() {
#        if NRI_LOADER_KERNEL_AIO
    if (m_IsAsync)
        syscall(__NR_io_destroy, m_Context);
#        endif
}

void LoaderReadQueue::Create(uint32_t readMaxNum) {
    MaybeUnused(readMaxNum);

#        if NRI_LOADER_KERNEL_AIO
    m_IsAsync = syscall(__NR_io_setup, readMaxNum, &m_Context) == 0;
    if (!m_IsAsync)
        NRI_REPORT_WARNING(&(DeviceBase&)m_Device, "'io_setup' failed, error = %d. Files will be read synchronously", errno);
#        elif !NRI_LOADER_POSIX_AIO
    NRI_REPORT_WARNING(&(DeviceBase&)m_Device, "Files will be read synchronously");
#        endif
}

bool LoaderReadQueue::Read(LoaderRead& read, const LoaderFileImpl& file, uint64_t offset, uint32_t size, uint8_t* memory) {
    read = {};
    read.file = &file;

#        if NRI_LOADER_KERNEL_AIO
    if (m_IsAsync) {
        iocb* controlBlock = &read.controlBlock;
        controlBlock->aio_data = (uint64_t)&read;
        controlBlock->aio_lio_opcode = IOCB_CMD_PREAD;
        controlBlock->aio_fildes = (uint32_t)file.m_File;
        controlBlock->aio_buf = (uint64_t)memory;
        controlBlock->aio_nbytes = size;
        controlBlock->aio_offset = (int64_t)offset;

        read.isPending = syscall(__NR_io_submit, m_Context, 1, &controlBlock) == 1;
    }
#        elif NRI_LOADER_POSIX_AIO
    read.controlBlock.aio_fildes = file.m_File;
    read.controlBlock.aio_buf = memory;
    read.controlBlock.aio_nbytes = size;
    read.controlBlock.aio_offset = (off_t)offset;
    read.controlBlock.aio_sigevent.sigev_notify = SIGEV_NONE;

    read.isPending = aio_read(&read.controlBlock) == 0;
#        endif

    if (read.isPending)
        m_PendingReadNum++;
    else {
        if (errno == EAGAIN && m_PendingReadNum)
            return false;

        read.result = ReadSynchronously(file.m_File, offset, size, memory);
    }

    return true;
}

bool LoaderReadQueue::IsCompleted(LoaderRead& read) {
    if (!read.isPending)
        return true;

#        if NRI_LOADER_KERNEL_AIO
    // Completes any reads, not only this one
    std::array<io_event, 64> events;
    timespec timeout = {};
    long eventNum = 0;
    do {
        eventNum = syscall(__NR_io_getevents, m_Context, 0, events.size(), events.data(), &timeout);

        for (long i = 0; i < eventNum; i++) {
            LoaderRead& completedRead = *(LoaderRead*)events[i].data;
            completedRead.result = events[i].res;
            completedRead.isPending = false;
            m_PendingReadNum--;
        }
    } while (eventNum == (long)events.size());
#        elif NRI_LOADER_POSIX_AIO
    int error = aio_error(&read.controlBlock);
    if (error != EINPROGRESS) {
        ssize_t size = aio_return(&read.controlBlock);
        read.result = error ? -(int64_t)error : size;
        read.isPending = false;
        m_PendingReadNum--;
    }
#        endif

    return !read.isPending;
}

void LoaderReadQueue::Cancel(LoaderRead& read) {
#        if NRI_LOADER_POSIX_AIO
    if (read.isPending)
        aio_cancel(read.file->m_File, &read.controlBlock);
#        endif

    while (!IsCompleted(read))
        sched_yield();
}

#    endif

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Helpers  ]

// The header of a "TileStream":
//  - uint8_t: id = 4 (GDEFLATE)
//  - uint8_t: "id ^ 0xFF"
//  - uint16_t: number of tiles
//  - 2 bits: tile size (1 - 64 KB)
//  - 18 bits: decompressed size of the last tile (0 - full)
//  - 12 bits: reserved
// It is followed by "uint32_t" per tile: offsets in the data after this table. But the first element is the size of the last tile, because the first offset is always 0
struct LoaderTileStream {
    bool Create(const uint8_t* data, uint32_t size, uint32_t decompressedSize);
    LoaderTileDesc GetTile(uint32_t i) const;

private:
    inline uint32_t Read(uint32_t i) const {
        uint32_t value;
        memcpy(&value, m_Data + i * sizeof(uint32_t), sizeof(uint32_t));

        return value;
    }

public:
    uint32_t tileNum = 0;

private:
    const uint8_t* m_Data = nullptr;
    uint32_t m_DecompressedSize = 0;
};

bool LoaderTileStream::Create(const uint8_t* data, uint32_t size, uint32_t decompressedSize) {
    if (size < 2 * sizeof(uint32_t))
        return false;

    m_Data = data;
    m_DecompressedSize = decompressedSize;

    uint32_t id = Read(0) & 0xFFFF;
    tileNum = Read(0) >> 16;

    uint32_t tileSize = Read(1) & 0x3;
    uint32_t lastTileSize = (Read(1) >> 2) & 0x3FFFF;
    if (id != 0xFB04 || tileSize != 1 || lastTileSize >= LOADER_TILE_SIZE || tileNum == 0)
        return false;

    uint64_t realDecompressedSize = uint64_t(tileNum) * LOADER_TILE_SIZE;
    if (lastTileSize)
        realDecompressedSize -= LOADER_TILE_SIZE - lastTileSize;

    if (realDecompressedSize != decompressedSize)
        return false;

    // Tiles must be not empty, in ascending order and inside the data
    uint32_t dataOffset = (2 + tileNum) * sizeof(uint32_t);
    if (size < dataOffset)
        return false;

    uint32_t dataSize = size - dataOffset;
    uint32_t offset = 0;
    for (uint32_t i = 1; i < tileNum; i++) {
        uint32_t nextOffset = Read(2 + i);
        if (nextOffset <= offset || nextOffset > dataSize || (nextOffset % sizeof(uint32_t)) != 0)
            return false;

        offset = nextOffset;
    }

    return Read(2) && Read(2) <= dataSize - offset;
}

LoaderTileDesc LoaderTileStream::GetTile(uint32_t i) const {
    uint32_t offset = i ? Read(2 + i) : 0;

    LoaderTileDesc tileDesc = {};
    tileDesc.inputOffset = (2 + tileNum) * sizeof(uint32_t) + offset;
    tileDesc.inputSize = i == tileNum - 1 ? Read(2) : Read(3 + i) - offset;
    tileDesc.outputOffset = i * LOADER_TILE_SIZE;
    tileDesc.outputSize = std::min(m_DecompressedSize - tileDesc.outputOffset, LOADER_TILE_SIZE);

    return tileDesc;
}

LoaderDecoder::~LoaderDecoder() {
    for (LoaderDecoderContext& context : m_Contexts)
        DestroyContext(context);
}

// The first context is created in advance, others - if several threads decompress at once
Result LoaderDecoder::Create() {
    LoaderDecoderContext context = {};
    Result result = CreateContext(context);
    if (result != Result::SUCCESS)
        return result;

    m_Contexts.push_back(context);

    // Function pointers can be selected by "libdeflate" on first use, which is not threadsafe
    static std::once_flag isInitialized;
    std::call_once(isInitialized, [&] {
        std::array<uint8_t, LOADER_ZEROS_SIZE> zeros = {};
        Decompress((uint8_t*)LOADER_COMPRESSED_ZEROS.data(), sizeof(LOADER_COMPRESSED_ZEROS), zeros.data(), LOADER_ZEROS_SIZE, false);
    });

    return Result::SUCCESS;
}

Result LoaderDecoder::CreateContext(LoaderDecoderContext& context) const {
    const AllocationCallbacks& allocationCallbacks = ((DeviceBase&)m_Device).GetAllocationCallbacks();

    context.gdeflate = libdeflate_alloc_gdeflate_decompressor();
    context.tileMemory = (uint8_t*)allocationCallbacks.Allocate(allocationCallbacks.userArg, LOADER_TILE_SIZE, sizeof(uint64_t));
    if (context.gdeflate && context.tileMemory)
        return Result::SUCCESS;

    DestroyContext(context);

    return Result::OUT_OF_MEMORY;
}

void LoaderDecoder::DestroyContext(LoaderDecoderContext& context) const {
    const AllocationCallbacks& allocationCallbacks = ((DeviceBase&)m_Device).GetAllocationCallbacks();

    libdeflate_free_gdeflate_decompressor(context.gdeflate);
    if (context.tileMemory)
        allocationCallbacks.Free(allocationCallbacks.userArg, context.tileMemory);
}

Result LoaderDecoder::Decompress(const uint8_t* src, uint32_t srcSize, uint8_t* dst, uint32_t dstSize, bool isWriteCombined) {
    LoaderTileStream tileStream = {};
    if (!tileStream.Create(src, srcSize, dstSize))
        return Result::FAILURE;

    LoaderDecoderContext context = {};
    {
        ExclusiveScope lock(m_Lock);

        if (!m_Contexts.empty()) {
            context = m_Contexts.back();
            m_Contexts.pop_back();
        }
    }

    Result result = context.gdeflate ? Result::SUCCESS : CreateContext(context);
    if (result != Result::SUCCESS)
        return result;

    for (uint32_t i = 0; i < tileStream.tileNum && result == Result::SUCCESS; i++) {
        LoaderTileDesc tileDesc = tileStream.GetTile(i);

        // Decompression reads already decompressed data, which is slow in write-combined memory
        uint8_t* tileMemory = isWriteCombined ? context.tileMemory : dst + tileDesc.outputOffset;
        libdeflate_gdeflate_in_page page = {};
        page.data = src + tileDesc.inputOffset;
        page.nbytes = tileDesc.inputSize;

        size_t outputSize = 0;
        libdeflate_result libdeflateResult = libdeflate_gdeflate_decompress(context.gdeflate, &page, 1, tileMemory, tileDesc.outputSize, &outputSize);
        if (libdeflateResult != LIBDEFLATE_SUCCESS || outputSize != tileDesc.outputSize)
            result = Result::FAILURE;
        else if (isWriteCombined)
            memcpy(dst + tileDesc.outputOffset, tileMemory, tileDesc.outputSize);
    }

    ExclusiveScope lock(m_Lock);
    m_Contexts.push_back(context);

    return result;
}

bool LoaderRing::Allocate(uint64_t allocationSize, uint64_t& offset) {
    // An empty ring can fit everything
    if (head == tail) {
        head = 0;
        tail = 0;
    }

    // Skip the remaining space if it's too small
    uint64_t position = head;
    if (position % size + allocationSize > size)
        position = (position / size + 1) * size;

    if (position + allocationSize - tail > size)
        return false;

    offset = position % size;
    head = position + allocationSize;

    return true;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Loader  ]

static inline uint64_t GetLoaderTime() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Fence operations in a submission are unordered, thus only the last value can be used for each fence. Usually there are only a few fences, i.e. searching is limited and "MergeLoaderFences" does the rest
static inline void AddLoaderFence(Vector<FenceSubmitDesc>& fences, const FenceSubmitDesc& fenceSubmitDesc) {
    size_t searchNum = std::min<size_t>(fences.size(), LOADER_FENCE_SEARCH_MAX_NUM);
    auto end = fences.begin() + searchNum;
    auto it = std::find_if(fences.begin(), end, [&](const FenceSubmitDesc& other) { return other.fence == fenceSubmitDesc.fence; });

    if (it != end)
        it->value = std::max(it->value, fenceSubmitDesc.value);
    else
        fences.push_back({fenceSubmitDesc.fence, fenceSubmitDesc.value, StageBits::ALL});
}

static inline void MergeLoaderFences(Vector<FenceSubmitDesc>& fences) {
    if (fences.size() <= LOADER_FENCE_SEARCH_MAX_NUM)
        return;

    std::sort(fences.begin(), fences.end(), [](const FenceSubmitDesc& a, const FenceSubmitDesc& b) {
        return a.fence == b.fence ? a.value > b.value : std::less<Fence*>()(a.fence, b.fence);
    });

    auto isSame = [](const FenceSubmitDesc& a, const FenceSubmitDesc& b) { return a.fence == b.fence; };
    fences.erase(std::unique(fences.begin(), fences.end(), isSame), fences.end());
}

LoaderImpl::LoaderImpl(Device& device, const CoreInterface& NRI)
    : m_Device(device)
    , m_iCore(NRI)
    , m_Tiles(((DeviceBase&)device).GetStdAllocator())
    , m_ReadQueue(device)
    , m_Decoder(device)
    , m_Requests(((DeviceBase&)device).GetStdAllocator())
    , m_DecompressionRequests(((DeviceBase&)device).GetStdAllocator())
    , m_Batches(((DeviceBase&)device).GetStdAllocator())
    , m_WaitFences(((DeviceBase&)device).GetStdAllocator())
    , m_SignalFences(((DeviceBase&)device).GetStdAllocator()) {
}

LoaderImpl::~LoaderImpl() {
    // Memory can't be freed until pending reads get completed
    for (LoaderRequest& request : m_Requests)
        m_ReadQueue.Cancel(request.read);

    for (LoaderSubmission& submission : m_Submissions) {
        m_iCore.DestroyCommandBuffer(submission.commandBuffer);
        m_iCore.DestroyCommandAllocator(submission.commandAllocator);
        m_iCore.DestroyBuffer(submission.statusReadbackBuffer);
    }

    for (Descriptor* descriptor : m_Descriptors)
        m_iCore.DestroyDescriptor(descriptor);

    m_iCore.DestroyDescriptorPool(m_DescriptorPool);
    m_iCore.DestroyPipeline(m_Pipeline);
    m_iCore.DestroyPipelineLayout(m_PipelineLayout);
    m_iCore.DestroyBuffer(m_StagingBuffer);
    m_iCore.DestroyBuffer(m_InputBuffer);
    m_iCore.DestroyBuffer(m_OutputBuffer);
    m_iCore.DestroyBuffer(m_StatusBuffer);
    m_iCore.DestroyFence(m_Fence);

    const AllocationCallbacks& allocationCallbacks = ((DeviceBase&)m_Device).GetAllocationCallbacks();
    if (m_ReadBuffer)
        allocationCallbacks.Free(allocationCallbacks.userArg, m_ReadBuffer);
    if (m_HostMemory)
        allocationCallbacks.Free(allocationCallbacks.userArg, m_HostMemory);
}

Result LoaderImpl::Create(const LoaderDesc& loaderDesc) {
    const DeviceDesc& deviceDesc = m_iCore.GetDeviceDesc(m_Device);
    const DeviceBase& deviceBase = (DeviceBase&)m_Device;
    const AllocationCallbacks& allocationCallbacks = deviceBase.GetAllocationCallbacks();

    m_Desc = loaderDesc;

    if (loaderDesc.priority != LoaderPriority::NORMAL)
        NRI_REPORT_WARNING(&deviceBase, "'priority' is ignored");

    uint64_t bufferMaxSize = std::min<uint64_t>(deviceDesc.memory.storageBufferMaxRange, LOADER_STAGING_BUFFER_MAX_SIZE);
    if (deviceDesc.memory.bufferMaxSize)
        bufferMaxSize = std::min(bufferMaxSize, deviceDesc.memory.bufferMaxSize);

    // Tiles of a submission: all requests fit into the output buffer, only the last tile of a request can be smaller than others
    uint64_t desiredSize = loaderDesc.stagingBufferSize ? loaderDesc.stagingBufferSize : LOADER_STAGING_BUFFER_SIZE;
    uint64_t size = std::min(Align(desiredSize, LOADER_TILE_SIZE), bufferMaxSize);
    m_TileMaxNum = (uint32_t)(size / LOADER_TILE_SIZE) + loaderDesc.queuedRequestMaxNum;

    // The staging buffer also includes tile descs for each submission
    uint64_t tileDescsSize = uint64_t(m_TileMaxNum) * sizeof(LoaderTileDesc) * LOADER_SUBMISSION_MAX_NUM;
    if (size + tileDescsSize > bufferMaxSize)
        size = AlignDown(bufferMaxSize - tileDescsSize, LOADER_TILE_SIZE);

    if (size < desiredSize)
        NRI_REPORT_WARNING(&deviceBase, "'stagingBufferSize' is too large, reduced to %u bytes", (uint32_t)size);

    m_Desc.stagingBufferSize = (uint32_t)size;
    m_TileDescOffset = size;
    m_StagingRing.size = size;
    m_HostRing.size = size;

    // Requests
    m_Requests.resize(loaderDesc.queuedRequestMaxNum);
    m_Batches.reserve(loaderDesc.queuedRequestMaxNum);
    for (uint32_t i = 0; i < loaderDesc.queuedRequestMaxNum; i++)
        m_Batches.emplace_back(((DeviceBase&)m_Device).GetStdAllocator());

    if (loaderDesc.source == LoaderSource::FILE) {
        // Alignment of an unaligned request can add up to 2 blocks. Data gets slightly bigger, if it can't be compressed: with the additional space
        // requests, which fit into the staging buffer together, can be read (and decompressed by several threads) together too
        m_ReadRing.size = AlignDown(size + size / LOADER_READ_RESERVE + LOADER_READ_ALIGNMENT - 1, LOADER_READ_ALIGNMENT) + 4 * LOADER_READ_ALIGNMENT;
        m_ReadBuffer = (uint8_t*)allocationCallbacks.Allocate(allocationCallbacks.userArg, (size_t)m_ReadRing.size, LOADER_READ_ALIGNMENT);
        if (!m_ReadBuffer)
            return Result::OUT_OF_MEMORY;

        m_ReadQueue.Create(loaderDesc.queuedRequestMaxNum);
    }

    // Decompression on the CPU is always needed, at least for "LoaderDestination::HOST_MEMORY"
    Result result = m_Decoder.Create();
    if (result != Result::SUCCESS)
        return result;

    result = CreateStaging();
    if (result != Result::SUCCESS)
        return result;

    result = m_iCore.CreateFence(m_Device, FenceDesc{}, m_Fence);
    if (result != Result::SUCCESS)
        return result;

    // Decompression on the GPU
    if (loaderDesc.decompression != LoaderDecompression::CPU) {
        constexpr std::array<LoaderDecompressionPath, 2> decompressionPaths = {LoaderDecompressionPath::GPU_DRIVER, LoaderDecompressionPath::GPU_SHADER};
        for (LoaderDecompressionPath decompressionPath : decompressionPaths) {
            result = CreateDecompression(decompressionPath);
            if (result == Result::SUCCESS) {
                m_DecompressionPath = decompressionPath;
                break;
            }

            if (result != Result::UNSUPPORTED)
                return result;
        }

        if (m_DecompressionPath == LoaderDecompressionPath::CPU && loaderDesc.decompression == LoaderDecompression::GPU)
            NRI_REPORT_WARNING(&deviceBase, "Decompression on the GPU is not supported, falling back to the CPU");
    }

    if (m_DecompressionPath != LoaderDecompressionPath::CPU)
        m_Tiles.reserve(m_TileMaxNum);

    if (loaderDesc.enableManualDecompression) {
        m_DecompressionRequests.resize(loaderDesc.queuedRequestMaxNum);
        if (m_DecompressionPath == LoaderDecompressionPath::CPU && !AllocateHostMemory())
            return Result::OUT_OF_MEMORY;
    }

    NRI_REPORT_INFO(&deviceBase, "Loader: decompression path is '%s'", GetLoaderDecompressionPathName(GetDecompressionPath(LoaderCompression::GDEFLATE, LoaderDestination::BUFFER, nullptr)));

    return Result::SUCCESS;
}

bool LoaderImpl::AllocateHostMemory() {
    if (!m_HostMemory) {
        const AllocationCallbacks& allocationCallbacks = ((DeviceBase&)m_Device).GetAllocationCallbacks();
        m_HostMemory = (uint8_t*)allocationCallbacks.Allocate(allocationCallbacks.userArg, m_Desc.stagingBufferSize, LOADER_PLACEMENT_ALIGNMENT);
    }

    return m_HostMemory != nullptr;
}

Result LoaderImpl::CreateBuffer(MemoryLocation memoryLocation, uint64_t size, BufferUsageBits usage, Buffer*& buffer) {
    BufferDesc bufferDesc = {};
    bufferDesc.size = size;
    bufferDesc.usage = usage;
    bufferDesc.byteAddress = (usage & BufferUsageBits::SHADER_RESOURCE_STORAGE) != 0;

    return m_iCore.CreateCommittedBuffer(m_Device, memoryLocation, 0.0f, bufferDesc, buffer);
}

Result LoaderImpl::CreateStaging() {
    for (LoaderSubmission& submission : m_Submissions) {
        Result result = m_iCore.CreateCommandAllocator(*m_Desc.queue, submission.commandAllocator);
        if (result != Result::SUCCESS)
            return result;

        result = m_iCore.CreateCommandBuffer(*submission.commandAllocator, submission.commandBuffer);
        if (result != Result::SUCCESS)
            return result;
    }

    return CreateBuffer(MemoryLocation::HOST_UPLOAD, GetStagingBufferSize(), BufferUsageBits::NONE, m_StagingBuffer);
}

Result LoaderImpl::CreateDecompressionBuffers() {
    uint64_t statusSize = (1 + (m_TileMaxNum + 31) / 32) * sizeof(uint32_t);

    Result result = CreateBuffer(MemoryLocation::DEVICE, GetStagingBufferSize(), BufferUsageBits::SHADER_RESOURCE_STORAGE, m_InputBuffer);
    if (result != Result::SUCCESS)
        return result;

    result = CreateBuffer(MemoryLocation::DEVICE, m_Desc.stagingBufferSize + LOADER_OUTPUT_PADDING, BufferUsageBits::SHADER_RESOURCE_STORAGE, m_OutputBuffer);
    if (result != Result::SUCCESS)
        return result;

    result = CreateBuffer(MemoryLocation::DEVICE, statusSize, BufferUsageBits::SHADER_RESOURCE_STORAGE, m_StatusBuffer);
    if (result != Result::SUCCESS)
        return result;

    for (LoaderSubmission& submission : m_Submissions) {
        result = CreateBuffer(MemoryLocation::HOST_READBACK, statusSize, BufferUsageBits::NONE, submission.statusReadbackBuffer);
        if (result != Result::SUCCESS)
            return result;
    }

    std::array<Buffer*, 3> buffers = {m_InputBuffer, m_OutputBuffer, m_StatusBuffer};
    static_assert(sizeof(buffers) == sizeof(m_Descriptors), "Must be equal");

    for (size_t i = 0; i < buffers.size(); i++) {
        BufferViewDesc bufferViewDesc = {};
        bufferViewDesc.buffer = buffers[i];
        bufferViewDesc.type = BufferView::STORAGE_BYTE_ADDRESS_BUFFER;
        bufferViewDesc.size = WHOLE_SIZE;

        result = m_iCore.CreateBufferView(bufferViewDesc, m_Descriptors[i]);
        if (result != Result::SUCCESS)
            return result;
    }

    return Result::SUCCESS;
}

Result LoaderImpl::CreateDecompression(LoaderDecompressionPath decompressionPath) {
#    if (NRI_ENABLE_VK_SUPPORT || NRI_ENABLE_WGPU_SUPPORT)
    if (decompressionPath != LoaderDecompressionPath::GPU_SHADER)
        return Result::UNSUPPORTED;

    { // Pipeline layout
        RootConstantDesc rootConstantDesc = {};
        rootConstantDesc.registerIndex = 0;
        rootConstantDesc.size = sizeof(LoaderConstants);
        rootConstantDesc.shaderStages = StageBits::COMPUTE_SHADER;

        DescriptorRangeDesc descriptorRangeDesc = {};
        descriptorRangeDesc.baseRegisterIndex = 0;
        descriptorRangeDesc.descriptorNum = (uint32_t)m_Descriptors.size();
        descriptorRangeDesc.descriptorType = DescriptorType::STORAGE_STRUCTURED_BUFFER;
        descriptorRangeDesc.shaderStages = StageBits::COMPUTE_SHADER;

        DescriptorSetDesc descriptorSetDesc = {};
        descriptorSetDesc.registerSpace = 1;
        descriptorSetDesc.ranges = &descriptorRangeDesc;
        descriptorSetDesc.rangeNum = 1;

        PipelineLayoutDesc pipelineLayoutDesc = {};
        pipelineLayoutDesc.rootConstants = &rootConstantDesc;
        pipelineLayoutDesc.rootConstantNum = 1;
        pipelineLayoutDesc.descriptorSets = &descriptorSetDesc;
        pipelineLayoutDesc.descriptorSetNum = 1;
        pipelineLayoutDesc.shaderStages = StageBits::COMPUTE_SHADER;
        pipelineLayoutDesc.flags = PipelineLayoutBits::IGNORE_GLOBAL_SPIRV_OFFSETS;

        Result result = m_iCore.CreatePipelineLayout(m_Device, pipelineLayoutDesc, m_PipelineLayout);
        if (result != Result::SUCCESS)
            return result;
    }

    { // Pipeline
        ComputePipelineDesc computePipelineDesc = {};
        computePipelineDesc.pipelineLayout = m_PipelineLayout;
        computePipelineDesc.shader.stage = StageBits::COMPUTE_SHADER;
        computePipelineDesc.shader.bytecode = g_Loader_cs_spirv;
        computePipelineDesc.shader.size = sizeof(g_Loader_cs_spirv);

        Result result = m_iCore.CreateComputePipeline(m_Device, computePipelineDesc, m_Pipeline);
        if (result != Result::SUCCESS)
            return result;
    }

    { // Buffers and descriptors
        Result result = CreateDecompressionBuffers();
        if (result != Result::SUCCESS)
            return result;

        DescriptorPoolDesc descriptorPoolDesc = {};
        descriptorPoolDesc.descriptorSetMaxNum = 1;
        descriptorPoolDesc.storageStructuredBufferMaxNum = (uint32_t)m_Descriptors.size();

        result = m_iCore.CreateDescriptorPool(m_Device, descriptorPoolDesc, m_DescriptorPool);
        if (result != Result::SUCCESS)
            return result;

        result = m_iCore.AllocateDescriptorSets(*m_DescriptorPool, *m_PipelineLayout, 0, &m_DescriptorSet, 1, 0);
        if (result != Result::SUCCESS)
            return result;

        UpdateDescriptorRangeDesc updateDescriptorRangeDesc = {};
        updateDescriptorRangeDesc.descriptorSet = m_DescriptorSet;
        updateDescriptorRangeDesc.descriptors = m_Descriptors.data();
        updateDescriptorRangeDesc.descriptorNum = (uint32_t)m_Descriptors.size();

        m_iCore.UpdateDescriptorRanges(&updateDescriptorRangeDesc, 1);
    }

    return Result::SUCCESS;
#    else
    MaybeUnused(decompressionPath);

    return Result::UNSUPPORTED;
#    endif
}

void LoaderImpl::SetDebugName(const char* name) {
    std::array<Buffer*, 4> buffers = {m_StagingBuffer, m_InputBuffer, m_OutputBuffer, m_StatusBuffer};
    for (Buffer* buffer : buffers)
        m_iCore.SetDebugName(buffer, name);

    for (LoaderSubmission& submission : m_Submissions)
        m_iCore.SetDebugName(submission.commandBuffer, name);

    m_iCore.SetDebugName(m_Pipeline, name);
    m_iCore.SetDebugName(m_Fence, name);
}

void LoaderImpl::GetProps(LoaderProps& loaderProps) const {
    loaderProps = {};
    loaderProps.stagingBufferSize = m_Desc.stagingBufferSize;
    loaderProps.queuedRequestMaxNum = m_Desc.queuedRequestMaxNum;
}

void LoaderImpl::GetBatchProps(LoaderBatch loaderBatch, LoaderBatchProps& loaderBatchProps) {
    Result result = CompleteSubmissions(); // a failure is returned by other functions
    MaybeUnused(result);

    loaderBatchProps = m_Batches[loaderBatch % m_Batches.size()].props;
}

LoaderDecompressionPath LoaderImpl::GetDecompressionPath(LoaderCompression compression, LoaderDestination dstType, const TextureDesc* textureDesc) const {
    if (compression == LoaderCompression::NONE)
        return LoaderDecompressionPath::NONE;

    if (m_DecompressionPath != LoaderDecompressionPath::CPU && dstType != LoaderDestination::HOST_MEMORY && IsDecompressedOnDevice(dstType, textureDesc))
        return m_DecompressionPath;

    return m_Desc.enableManualDecompression ? LoaderDecompressionPath::CPU_MANUAL : LoaderDecompressionPath::CPU;
}

Result LoaderImpl::SubmitBatch(const LoaderBatchDesc& loaderBatchDesc, LoaderBatch& loaderBatch) {
    loaderBatch = 0;

    Result result = CompleteSubmissions();
    if (result != Result::SUCCESS)
        return result;

    if (m_SubmittedRequestNum - m_CompletedRequestNum + loaderBatchDesc.requestNum > m_Desc.queuedRequestMaxNum)
        return Result::NOT_READY;

    // Every batch has at least 1 request, i.e. the state can't belong to a pending batch
    loaderBatch = ++m_BatchNum;

    for (uint32_t i = 0; i < loaderBatchDesc.requestNum; i++) {
        LoaderRequest& request = m_Requests[(m_SubmittedRequestNum + i) % m_Requests.size()];
        request = {};
        request.desc = loaderBatchDesc.requests[i];
        request.data = (uint8_t*)request.desc.srcData;
        request.batch = loaderBatch;
        request.state = m_Desc.source == LoaderSource::FILE ? LoaderRequestState::PENDING : LoaderRequestState::READY;
    }

    m_SubmittedRequestNum += loaderBatchDesc.requestNum;

    LoaderBatchState& batchState = m_Batches[loaderBatch % m_Batches.size()];
    batchState.signalFences.assign(loaderBatchDesc.signalFences, loaderBatchDesc.signalFences + loaderBatchDesc.signalFenceNum);
    batchState.waitFence = loaderBatchDesc.waitFence ? *loaderBatchDesc.waitFence : FenceSubmitDesc{};
    batchState.requestEnd = m_SubmittedRequestNum;
    batchState.props = {};

    StartReads();

    return Result::SUCCESS;
}

void LoaderImpl::StartReads() {
    while (m_StartedRequestNum < m_SubmittedRequestNum) {
        LoaderRequest& request = m_Requests[m_StartedRequestNum % m_Requests.size()];
        if (request.state != LoaderRequestState::PENDING || request.isCanceled) {
            if (request.state == LoaderRequestState::PENDING)
                request.state = LoaderRequestState::READY;

            m_StartedRequestNum++;
            continue;
        }

        uint64_t begin = AlignDown(request.desc.srcFileOffset, LOADER_READ_ALIGNMENT);
        uint64_t end = AlignDown(request.desc.srcFileOffset + request.desc.srcSize + LOADER_READ_ALIGNMENT - 1, LOADER_READ_ALIGNMENT); // "Align" is 32-bit in 32-bit builds

        // Starting a read is expensive for the host: next requests are included if there are no gaps in the file
        uint64_t readMaxSize = std::min<uint64_t>(m_ReadRing.size / LOADER_SUBMISSION_MAX_NUM, LOADER_READ_MAX_SIZE);
        uint32_t mergedNum = 0;
        for (uint64_t i = m_StartedRequestNum + 1; i < m_SubmittedRequestNum; i++) {
            const LoaderRequest& next = m_Requests[i % m_Requests.size()];
            uint64_t nextEnd = AlignDown(next.desc.srcFileOffset + next.desc.srcSize + LOADER_READ_ALIGNMENT - 1, LOADER_READ_ALIGNMENT);

            bool isAdjacent = next.desc.srcFile == request.desc.srcFile && next.desc.srcFileOffset >= begin && AlignDown(next.desc.srcFileOffset, LOADER_READ_ALIGNMENT) <= end;
            if (!isAdjacent || next.state != LoaderRequestState::PENDING || next.isCanceled || std::max(end, nextEnd) - begin > readMaxSize)
                break;

            end = std::max(end, nextEnd);
            mergedNum++;
        }

        LoaderRing readRing = m_ReadRing;
        uint64_t readOffset = 0;
        if (!readRing.Allocate(end - begin, readOffset))
            break;

        uint8_t* memory = m_ReadBuffer + readOffset;
        if (!m_ReadQueue.Read(request.read, *(LoaderFileImpl*)request.desc.srcFile, begin, (uint32_t)(end - begin), memory))
            break;

        m_ReadRing = readRing;
        request.mergedNum = mergedNum;

        for (uint32_t i = 0; i <= mergedNum; i++) {
            LoaderRequest& merged = m_Requests[(m_StartedRequestNum + i) % m_Requests.size()];
            merged.readOffset = (uint32_t)(merged.desc.srcFileOffset - begin);
            merged.data = memory + merged.readOffset;
            merged.readEnd = i == mergedNum ? readRing.head : 0; // memory is used until the last one is processed
            merged.state = LoaderRequestState::READING;
        }

        m_StartedRequestNum += mergedNum + 1;
    }
}

void LoaderImpl::FailRequest(LoaderRequest& request, const char* reason, int32_t error) {
    const LoaderRequestDesc& requestDesc = request.desc;
    NRI_REPORT_EXT_ERROR(&(DeviceBase&)m_Device, "request failed (batch = %" PRIu64 ", srcFileOffset = %" PRIu64 ", srcSize = %u): %s, error = %d", request.batch, requestDesc.srcFileOffset, requestDesc.srcSize, reason, error);

    m_Batches[request.batch % m_Batches.size()].props.failedRequestNum++;
    request.state = LoaderRequestState::DONE;
}

void LoaderImpl::FailDecompression(LoaderRequest& request, Result result) {
    FailRequest(request, result == Result::OUT_OF_MEMORY ? "out of memory" : "data is corrupted");
}

bool LoaderImpl::IsWaitFenceReached(const LoaderRequest& request) const {
    const FenceSubmitDesc& waitFence = m_Batches[request.batch % m_Batches.size()].waitFence;

    return !waitFence.fence || m_iCore.GetFenceValue(*waitFence.fence) >= waitFence.value;
}

// Returns "false" if the read is not completed
bool LoaderImpl::CompleteRead(uint64_t requestNum) {
    LoaderRequest& request = m_Requests[requestNum % m_Requests.size()];
    if (request.state == LoaderRequestState::PENDING)
        return false;

    if (request.state == LoaderRequestState::READING) {
        if (!m_ReadQueue.IsCompleted(request.read))
            return false;

        // Reads are completed in order, i.e. this request is the first using "read"
        for (uint32_t i = 0; i <= request.mergedNum; i++) {
            LoaderRequest& merged = m_Requests[(requestNum + i) % m_Requests.size()];
            merged.state = LoaderRequestState::READY;
            CheckRead(merged, request.read.result);
        }
    }

    return true;
}

void LoaderImpl::QueueManualDecompression(LoaderRequest& request) {
    ExclusiveScope lock(m_Lock);

    request.decompressionResult = Result::NOT_READY;
    m_DecompressionRequests[m_QueuedDecompressionNum++ % m_DecompressionRequests.size()] = &request;
}

// Passes requests to "DecompressRequest"
void LoaderImpl::StartManualDecompression() {
    // Requests waiting for "waitFence" don't hold back decompression of next ones
    FenceSubmitDesc waiting = {};
    for (uint64_t i = m_ProcessedRequestNum; i < m_PreparedRequestNum && m_WaitingRequestNum; i++) {
        LoaderRequest& request = m_Requests[i % m_Requests.size()];
        if (!request.isWaiting)
            continue;

        const FenceSubmitDesc& waitFence = m_Batches[request.batch % m_Batches.size()].waitFence;
        if (waiting.fence && waitFence.fence == waiting.fence && waitFence.value >= waiting.value)
            continue;

        if (!IsWaitFenceReached(request)) {
            waiting = waitFence;
            continue;
        }

        request.isWaiting = false;
        m_WaitingRequestNum--;

        if (request.isCanceled)
            request.decompressionResult = Result::SUCCESS;
        else
            QueueManualDecompression(request);
    }

    for (; m_PreparedRequestNum < m_StartedRequestNum && CompleteRead(m_PreparedRequestNum); m_PreparedRequestNum++) {
        LoaderRequest& request = m_Requests[m_PreparedRequestNum % m_Requests.size()];
        const LoaderRequestDesc& requestDesc = request.desc;
        if (request.state != LoaderRequestState::READY || request.isCanceled || requestDesc.compression == LoaderCompression::NONE)
            continue;

        if (requestDesc.dstType == LoaderDestination::HOST_MEMORY) {
            request.decompressedData = (uint8_t*)requestDesc.dst.hostMemory.data;

            if (!IsWaitFenceReached(request)) {
                request.decompressionResult = Result::NOT_READY;
                request.isWaiting = true;
                m_WaitingRequestNum++;
                continue;
            }
        } else if (m_DecompressionPath == LoaderDecompressionPath::CPU || !IsStaged(requestDesc)) {
            if (!AllocateHostMemory()) {
                FailDecompression(request, Result::OUT_OF_MEMORY);
                continue;
            }

            uint64_t offset = 0;
            if (!m_HostRing.Allocate(Align(requestDesc.decompressedSize, LOADER_PLACEMENT_ALIGNMENT), offset))
                break;

            request.decompressedData = m_HostMemory + offset;
            request.decompressedEnd = m_HostRing.head;
        } else
            continue;

        QueueManualDecompression(request);
    }
}

// Can be called by several threads at once and in parallel with other methods
bool LoaderImpl::DecompressRequest() {
    LoaderRequest* request = nullptr;
    {
        ExclusiveScope lock(m_Lock);

        if (m_StartedDecompressionNum == m_QueuedDecompressionNum)
            return false;

        request = m_DecompressionRequests[m_StartedDecompressionNum++ % m_DecompressionRequests.size()];
    }

    Result result = m_Decoder.Decompress(request->data, request->desc.srcSize, request->decompressedData, request->desc.decompressedSize, false);

    ExclusiveScope lock(m_Lock);
    request->decompressionResult = result;

    return true;
}

// Returns "false" if the request must be processed later
bool LoaderImpl::ProcessRequest(LoaderRequest& request) {
    if (m_Desc.enableManualDecompression && m_ProcessedRequestNum == m_PreparedRequestNum)
        return false;

    if (!IsWaitFenceReached(request))
        return false;

    FenceSubmitDesc& waitFence = m_Batches[request.batch % m_Batches.size()].waitFence;
    if (waitFence.fence) {
        // Not blocking, but a memory dependency is also needed
        AddLoaderFence(m_WaitFences, waitFence);
        waitFence.fence = nullptr;
    }

    if (!CompleteRead(m_ProcessedRequestNum))
        return false;

    if (request.state == LoaderRequestState::READY) {
        Result decompressionResult = Result::SUCCESS;
        if (request.decompressedData) {
            ExclusiveScope lock(m_Lock);
            decompressionResult = request.decompressionResult;
        }

        // Memory is in use, even if the request is canceled
        if (decompressionResult == Result::NOT_READY)
            return false;

        if (request.isCanceled) {
            m_Batches[request.batch % m_Batches.size()].props.canceledRequestNum++;
            request.state = LoaderRequestState::DONE;
        } else if (decompressionResult != Result::SUCCESS)
            FailDecompression(request, decompressionResult);
        else {
            const LoaderRequestDesc& requestDesc = request.desc;
            bool isHostMemory = requestDesc.dstType == LoaderDestination::HOST_MEMORY;
            bool isStaged = !isHostMemory && IsStaged(requestDesc);
            bool isDecompressedOnDevice = isStaged && m_DecompressionPath != LoaderDecompressionPath::CPU;

            uint32_t size = (requestDesc.compression == LoaderCompression::NONE || isDecompressedOnDevice) ? requestDesc.srcSize : requestDesc.decompressedSize;
            if (isHostMemory && request.decompressedData)
                size = 0; // already in place

            // Otherwise "Update" doesn't return while new data arrives
            if (m_UpdateSize && m_UpdateSize + size > m_Desc.stagingBufferSize) {
                m_IsSubmissionFull = true;

                return false;
            }

            if (!isStaged)
                CopyOnHost(request);
            else if (!Stage(request)) {
                m_IsSubmissionFull = true;

                return false;
            }

            m_UpdateSize += size;
        }
    }

    if (request.readEnd)
        m_ReadRing.Free(request.readEnd);

    if (request.decompressedEnd)
        m_HostRing.Free(request.decompressedEnd);

    if (!m_Batches[request.batch % m_Batches.size()].signalFences.empty())
        m_HasSignalFences = true;

    return true;
}

void LoaderImpl::CheckRead(LoaderRequest& request, int64_t result) {
    if (request.isCanceled || result >= int64_t(request.readOffset) + request.desc.srcSize)
        return;

    if (result < 0)
        FailRequest(request, "reading failed", (int32_t)-result);
    else
        FailRequest(request, "unexpected end of file");
}

// All work is done by the host
void LoaderImpl::CopyOnHost(LoaderRequest& request) {
    const LoaderRequestDesc& requestDesc = request.desc;
    const uint8_t* data = request.decompressedData ? request.decompressedData : request.data;
    bool isHostMemory = requestDesc.dstType == LoaderDestination::HOST_MEMORY;

    if (requestDesc.compression != LoaderCompression::NONE && !request.decompressedData) {
        Result result = (isHostMemory || AllocateHostMemory()) ? Result::SUCCESS : Result::OUT_OF_MEMORY;
        uint8_t* dst = isHostMemory ? (uint8_t*)requestDesc.dst.hostMemory.data : m_HostMemory;
        if (result == Result::SUCCESS)
            result = m_Decoder.Decompress(request.data, requestDesc.srcSize, dst, requestDesc.decompressedSize, false);

        if (result != Result::SUCCESS) {
            FailDecompression(request, result);

            return;
        }

        data = dst;
    }

    if (!isHostMemory) {
        if (CopyFromHost(requestDesc, data) != Result::SUCCESS) {
            FailRequest(request, "copying failed");

            return;
        }
    } else if (requestDesc.compression == LoaderCompression::NONE)
        memcpy(requestDesc.dst.hostMemory.data, data, requestDesc.srcSize);

    request.state = LoaderRequestState::DONE;
}

// Moves data to the staging buffer. Returns "false" if there is not enough space
bool LoaderImpl::Stage(LoaderRequest& request) {
    const LoaderRequestDesc& requestDesc = request.desc;
    const uint8_t* data = request.decompressedData ? request.decompressedData : request.data;
    bool isCompressed = requestDesc.compression != LoaderCompression::NONE;
    bool isDecompressedOnHost = isCompressed && m_DecompressionPath == LoaderDecompressionPath::CPU;
    bool isDecompressedOnDevice = isCompressed && !isDecompressedOnHost;

    // The output buffer is used only by the current submission
    uint64_t outputEnd = m_OutputEnd;
    if (isDecompressedOnDevice)
        outputEnd += Align(requestDesc.decompressedSize, LOADER_PLACEMENT_ALIGNMENT);

    if (outputEnd > m_Desc.stagingBufferSize)
        return false;

    uint32_t size = isDecompressedOnHost ? requestDesc.decompressedSize : requestDesc.srcSize;
    if (!m_StagingRing.Allocate(Align(size, LOADER_PLACEMENT_ALIGNMENT), request.stagingOffset))
        return false;

    m_StagingEnd = m_StagingRing.head;

    uint8_t* dst = (uint8_t*)m_iCore.MapBuffer(*m_StagingBuffer, request.stagingOffset, Align(size, sizeof(uint32_t)));
    if (!dst) {
        FailRequest(request, "can't map the staging buffer");

        return true;
    }

    Result result = Result::SUCCESS;
    if (isDecompressedOnHost && !request.decompressedData)
        result = m_Decoder.Decompress(data, requestDesc.srcSize, dst, requestDesc.decompressedSize, true);
    else
        memcpy(dst, data, size);

    m_iCore.UnmapBuffer(*m_StagingBuffer);

    if (isDecompressedOnDevice) {
        LoaderTileStream tileStream = {};
        if (!tileStream.Create(data, requestDesc.srcSize, requestDesc.decompressedSize))
            result = Result::FAILURE;
        else {
            request.outputOffset = m_OutputEnd;
            request.tileOffset = (uint32_t)m_Tiles.size();
            request.tileNum = tileStream.tileNum;

            for (uint32_t i = 0; i < tileStream.tileNum; i++) {
                LoaderTileDesc tileDesc = tileStream.GetTile(i);
                tileDesc.inputOffset += (uint32_t)request.stagingOffset;
                tileDesc.outputOffset += (uint32_t)request.outputOffset;

                m_Tiles.push_back(tileDesc);
            }

            m_OutputEnd = outputEnd;
        }
    }

    if (result == Result::SUCCESS)
        request.state = LoaderRequestState::COPYING;
    else
        FailDecompression(request, result);

    return true;
}

Result LoaderImpl::Update() {
    if (m_ProcessedRequestNum == m_RecordedRequestNum)
        m_UpdateSize = 0;

    uint64_t time = GetLoaderTime();
    for (uint64_t i = m_CompletedSubmissionNum; i < m_SubmissionNum; i++) {
        LoaderSubmission& submission = m_Submissions[i % m_Submissions.size()];
        submission.updateInterval = std::max(submission.updateInterval, time - std::max(m_UpdateTime, submission.time));
    }

    m_UpdateTime = time;

    while (true) {
        Result result = CompleteSubmissions();
        if (result != Result::SUCCESS)
            return result;

        if (m_Desc.enableManualDecompression)
            StartManualDecompression();

        if (m_SubmissionNum - m_CompletedSubmissionNum == LOADER_SUBMISSION_MAX_NUM)
            break;

        m_IsSubmissionFull = false;

        while (m_ProcessedRequestNum < m_SubmittedRequestNum && ProcessRequest(m_Requests[m_ProcessedRequestNum % m_Requests.size()]))
            m_ProcessedRequestNum++;

        StartReads();

        if (m_ProcessedRequestNum == m_RecordedRequestNum)
            break;

        if (CompleteOnHost())
            continue;

        if (CanMerge())
            break;

        m_Result = Submit();
        if (m_Result != Result::SUCCESS)
            return m_Result;
    }

    return Result::SUCCESS;
}

// The GPU executed submissions one after another, even without barriers (2026-12-31, NVIDIA and AMD): while it's busy, it's faster to collect requests for a bigger one.
// It must not delay requests: "Update" must be called soon after the completion, i.e. not once per frame. Batches with "signalFences" are always submitted, because GPU work
// waiting for them can be submitted to the same queue next
bool LoaderImpl::CanMerge() const {
    bool isBusy = m_CompletedSubmissionNum != m_SubmissionNum;
    bool isDecompressedOnDevice = !m_Tiles.empty();
    if (!isBusy || !isDecompressedOnDevice || m_IsSubmissionFull || m_HasSignalFences)
        return false;

    const LoaderSubmission& submission = m_Submissions[m_CompletedSubmissionNum % m_Submissions.size()];
    uint64_t updateInterval = std::max(m_UpdateInterval, submission.updateInterval);

    return updateInterval * LOADER_MERGE_UPDATE_MIN_NUM < m_ExecutionTime;
}

// The queue is not needed for host destinations if there is nothing to wait for and to signal
bool LoaderImpl::CompleteOnHost() {
    if (m_CompletedSubmissionNum != m_SubmissionNum || m_StagingEnd || !m_WaitFences.empty())
        return false;

    for (uint64_t i = m_RecordedRequestNum; i < m_ProcessedRequestNum; i++) {
        if (m_Requests[i % m_Requests.size()].desc.dstType != LoaderDestination::HOST_MEMORY)
            return false;
    }

    uint64_t recordedBatchNum = m_RecordedBatchNum;
    for (; recordedBatchNum < m_BatchNum; recordedBatchNum++) {
        const LoaderBatchState& batchState = m_Batches[(recordedBatchNum + 1) % m_Batches.size()];
        if (batchState.requestEnd > m_ProcessedRequestNum)
            break;

        if (!batchState.signalFences.empty())
            return false;
    }

    m_RecordedBatchNum = recordedBatchNum;
    m_RecordedRequestNum = m_ProcessedRequestNum;
    m_CompletedRequestNum = m_ProcessedRequestNum;

    return true;
}

Result LoaderImpl::Submit() {
    MergeLoaderFences(m_WaitFences);

    LoaderSubmission& submission = m_Submissions[m_SubmissionNum % m_Submissions.size()];
    submission.requestEnd = m_ProcessedRequestNum;
    submission.stagingEnd = m_StagingEnd;
    submission.tileNum = (uint32_t)m_Tiles.size();
    submission.time = GetLoaderTime();
    submission.updateInterval = 0;

    bool hasCommands = false;
    for (uint64_t i = m_RecordedRequestNum; i < m_ProcessedRequestNum && !hasCommands; i++)
        hasCommands = m_Requests[i % m_Requests.size()].state == LoaderRequestState::COPYING;

    if (hasCommands) {
        Result result = Record(submission);
        if (result != Result::SUCCESS)
            return result;
    }

    // The internal fence must be signaled before user fences, otherwise "GetBatchResult" can return "NOT_READY" for a batch with a signaled fence
    FenceSubmitDesc signalFence = {};
    signalFence.fence = m_Fence;
    signalFence.value = ++m_SubmissionNum;
    signalFence.stages = StageBits::ALL;

    QueueSubmitDesc queueSubmitDesc = {};
    queueSubmitDesc.waitFences = m_WaitFences.data();
    queueSubmitDesc.waitFenceNum = (uint32_t)m_WaitFences.size();
    queueSubmitDesc.commandBuffers = &submission.commandBuffer;
    queueSubmitDesc.commandBufferNum = (hasCommands && submission.commandBuffer) ? 1 : 0; // D3D11 uses the immediate context
    queueSubmitDesc.signalFences = &signalFence;
    queueSubmitDesc.signalFenceNum = 1;

    m_RecordedRequestNum = m_ProcessedRequestNum;
    m_StagingEnd = 0;
    m_OutputEnd = 0;
    m_HasSignalFences = false;
    m_Tiles.clear();

    Result result = m_iCore.QueueSubmit(*m_Desc.queue, queueSubmitDesc);
    if (result != Result::SUCCESS)
        return result;

    m_WaitFences.clear();
    m_SignalFences.clear();
    for (; m_RecordedBatchNum < m_BatchNum; m_RecordedBatchNum++) {
        const LoaderBatchState& batchState = m_Batches[(m_RecordedBatchNum + 1) % m_Batches.size()];
        if (batchState.requestEnd > m_RecordedRequestNum)
            break;

        for (const FenceSubmitDesc& fenceSubmitDesc : batchState.signalFences)
            AddLoaderFence(m_SignalFences, fenceSubmitDesc);
    }
    MergeLoaderFences(m_SignalFences);

    if (!m_SignalFences.empty()) {
        queueSubmitDesc = {};
        queueSubmitDesc.signalFences = m_SignalFences.data();
        queueSubmitDesc.signalFenceNum = (uint32_t)m_SignalFences.size();

        result = m_iCore.QueueSubmit(*m_Desc.queue, queueSubmitDesc);
    }

    Flush();

    return result;
}

Result LoaderImpl::Record(LoaderSubmission& submission) {
    CommandBuffer& commandBuffer = *submission.commandBuffer;
    m_iCore.ResetCommandAllocator(*submission.commandAllocator);

    Result result = m_iCore.BeginCommandBuffer(commandBuffer, m_DescriptorPool);
    if (result != Result::SUCCESS)
        return result;

    if (submission.tileNum) {
        result = CmdDecompress(commandBuffer);
        if (result != Result::SUCCESS)
            return result;
    }

    ForEachRecordedRequest([&](const LoaderRequest& request) {
        const Buffer& srcBuffer = request.tileNum ? *m_OutputBuffer : *m_StagingBuffer;
        uint64_t srcOffset = request.tileNum ? request.outputOffset : request.stagingOffset;

        if (request.desc.dstType == LoaderDestination::BUFFER) {
            const LoaderBufferDesc& bufferDesc = request.desc.dst.buffer;
            m_iCore.CmdCopyBuffer(commandBuffer, *bufferDesc.buffer, bufferDesc.offset, srcBuffer, srcOffset, bufferDesc.size);
        } else
            CmdCopyToTexture(commandBuffer, request.desc, srcBuffer, srcOffset);
    });

    CmdEnd(commandBuffer);

    return m_iCore.EndCommandBuffer(commandBuffer);
}

Result LoaderImpl::CompleteSubmissions() {
    // The fence of a failed submission is never signaled
    while (m_Result == Result::SUCCESS && m_CompletedSubmissionNum < m_SubmissionNum) {
        uint64_t fenceValue = m_iCore.GetFenceValue(*m_Fence);
        if (fenceValue == uint64_t(-1)) {
            m_Result = Result::DEVICE_LOST;
            break;
        }

        if (fenceValue <= m_CompletedSubmissionNum)
            break;

        LoaderSubmission& submission = m_Submissions[m_CompletedSubmissionNum % m_Submissions.size()];
        if (submission.tileNum && submission.statusReadbackBuffer) {
            const uint32_t* status = (uint32_t*)m_iCore.MapBuffer(*submission.statusReadbackBuffer, 0, WHOLE_SIZE);
            if (!status) {
                m_Result = Result::FAILURE;
                break;
            }

            for (uint64_t i = m_CompletedRequestNum; i < submission.requestEnd; i++) {
                LoaderRequest& request = m_Requests[i % m_Requests.size()];

                uint32_t corruptedTileNum = 0;
                for (uint32_t j = request.tileOffset; j < request.tileOffset + request.tileNum; j++)
                    corruptedTileNum += (status[1 + j / 32] >> (j % 32)) & 1;

                if (corruptedTileNum)
                    FailRequest(request, "data is corrupted");
            }

            m_iCore.UnmapBuffer(*submission.statusReadbackBuffer);
        }

        if (submission.stagingEnd)
            m_StagingRing.Free(submission.stagingEnd);

        uint64_t time = GetLoaderTime();
        uint64_t updateInterval = std::max(submission.updateInterval, time - std::max(m_UpdateTime, submission.time));
        m_UpdateInterval = std::max(updateInterval, m_UpdateInterval / 2);    // not only the last one, because "Update" can be called only during a part of a frame
        m_ExecutionTime = time - std::max(submission.time, m_CompletionTime); // without waiting for the previous submission
        m_CompletionTime = time;

        m_CompletedRequestNum = submission.requestEnd;
        m_CompletedSubmissionNum++;
    }

    return m_Result;
}

Result LoaderImpl::GetBatchResult(LoaderBatch loaderBatch) {
    Result result = CompleteSubmissions();
    if (result != Result::SUCCESS)
        return result;

    const LoaderBatchState& batchState = m_Batches[loaderBatch % m_Batches.size()];
    if (batchState.requestEnd > m_CompletedRequestNum)
        return Result::NOT_READY;

    return batchState.props.failedRequestNum ? Result::EXT_ERROR : Result::SUCCESS;
}

void LoaderImpl::Cancel(uint64_t mask, uint64_t value) {
    for (uint64_t i = m_ProcessedRequestNum; i < m_SubmittedRequestNum; i++) {
        LoaderRequest& request = m_Requests[i % m_Requests.size()];
        if ((request.desc.cancellationTag & mask) == value)
            request.isCanceled = true;
    }

    // Skip manual decompression, if not started
    ExclusiveScope lock(m_Lock);

    uint64_t queuedDecompressionNum = m_StartedDecompressionNum;
    for (uint64_t i = m_StartedDecompressionNum; i < m_QueuedDecompressionNum; i++) {
        LoaderRequest* request = m_DecompressionRequests[i % m_DecompressionRequests.size()];
        if (request->isCanceled)
            request->decompressionResult = Result::SUCCESS;
        else
            m_DecompressionRequests[queuedDecompressionNum++ % m_DecompressionRequests.size()] = request;
    }
    m_QueuedDecompressionNum = queuedDecompressionNum;
}

void LoaderImpl::Flush() {
}

bool LoaderImpl::IsStaged(const LoaderRequestDesc&) {
    return true;
}

bool LoaderImpl::IsDecompressedOnDevice(LoaderDestination, const TextureDesc*) const {
    return true;
}

Result LoaderImpl::CopyFromHost(const LoaderRequestDesc&, const uint8_t*) {
    return Result::UNSUPPORTED;
}

void LoaderImpl::CmdEnd(CommandBuffer&) {
}

void LoaderImpl::CmdCopyToTexture(CommandBuffer& commandBuffer, const LoaderRequestDesc& requestDesc, const Buffer& srcBuffer, uint64_t srcOffset) {
    Texture& texture = requestDesc.dstType == LoaderDestination::TEXTURE_MIPS ? *requestDesc.dst.textureMips.texture : *requestDesc.dst.textureRegion.texture;
    GraphicsAPI graphicsAPI = m_iCore.GetDeviceDesc(m_Device).graphicsAPI;

    ForEachLoaderTextureCopy(graphicsAPI, m_iCore.GetTextureDesc(texture), {}, requestDesc, [&](const LoaderTextureCopy& copy) {
        TextureDataLayoutDesc dataLayout = copy.dataLayout;
        dataLayout.offset += srcOffset;

        m_iCore.CmdUploadBufferToTexture(commandBuffer, texture, copy.region, srcBuffer, dataLayout);
    });
}

void LoaderImpl::CmdCopyInput(CommandBuffer& commandBuffer) {
    ForEachInputRange([&](uint64_t offset, uint64_t size) {
        m_iCore.CmdCopyBuffer(commandBuffer, *m_InputBuffer, offset, *m_StagingBuffer, offset, size);
    });
}

Result LoaderImpl::StageTileDescs(LoaderConstants& constants) {
    uint32_t submissionIndex = (uint32_t)(m_SubmissionNum % m_Submissions.size());

    constants = {};
    constants.tileDescOffset = (uint32_t)m_TileDescOffset + submissionIndex * m_TileMaxNum * sizeof(LoaderTileDesc);
    constants.tileNum = (uint32_t)m_Tiles.size();
    constants.tileStepMaxNum = LOADER_TILE_STEP_MAX_NUM;

    uint64_t size = m_Tiles.size() * sizeof(LoaderTileDesc);
    void* tileDescs = m_iCore.MapBuffer(*m_StagingBuffer, constants.tileDescOffset, size);
    if (!tileDescs)
        return Result::FAILURE;

    memcpy(tileDescs, m_Tiles.data(), (size_t)size);
    m_iCore.UnmapBuffer(*m_StagingBuffer);

    return Result::SUCCESS;
}

Result LoaderImpl::CmdDecompress(CommandBuffer& commandBuffer) {
    constexpr AccessStage copySource = {AccessBits::COPY_SOURCE, StageBits::COPY};
    constexpr AccessStage copyDestination = {AccessBits::COPY_DESTINATION, StageBits::COPY};
    constexpr AccessStage storage = {AccessBits::SHADER_RESOURCE_STORAGE, StageBits::COMPUTE_SHADER};

    LoaderConstants constants = {};
    Result result = StageTileDescs(constants);
    if (result != Result::SUCCESS)
        return result;

    { // Wait for the previous submission
        std::array<BufferBarrierDesc, 2> bufferBarriers = {};
        bufferBarriers[0].buffer = m_InputBuffer;
        bufferBarriers[0].before = storage;
        bufferBarriers[0].after = copyDestination;
        bufferBarriers[1].buffer = m_StatusBuffer;
        bufferBarriers[1].before = copySource;
        bufferBarriers[1].after = copyDestination; // "CmdZeroBuffer"

        BarrierDesc barrierDesc = {};
        barrierDesc.buffers = bufferBarriers.data();
        barrierDesc.bufferNum = (uint32_t)bufferBarriers.size();
        m_iCore.CmdBarrier(commandBuffer, barrierDesc);
    }

    CmdCopyInput(commandBuffer);
    m_iCore.CmdCopyBuffer(commandBuffer, *m_InputBuffer, constants.tileDescOffset, *m_StagingBuffer, constants.tileDescOffset, constants.tileNum * sizeof(LoaderTileDesc));
    m_iCore.CmdZeroBuffer(commandBuffer, *m_StatusBuffer, 0, WHOLE_SIZE);

    {
        std::array<BufferBarrierDesc, 3> bufferBarriers = {};
        bufferBarriers[0].buffer = m_InputBuffer;
        bufferBarriers[0].before = copyDestination;
        bufferBarriers[0].after = storage;
        bufferBarriers[1].buffer = m_StatusBuffer;
        bufferBarriers[1].before = copyDestination;
        bufferBarriers[1].after = storage;
        bufferBarriers[2].buffer = m_OutputBuffer; // used by the previous submission
        bufferBarriers[2].before = copySource;
        bufferBarriers[2].after = storage;

        BarrierDesc barrierDesc = {};
        barrierDesc.buffers = bufferBarriers.data();
        barrierDesc.bufferNum = (uint32_t)bufferBarriers.size();
        m_iCore.CmdBarrier(commandBuffer, barrierDesc);
    }

    { // Decompress
        SetRootConstantsDesc setRootConstantsDesc = {};
        setRootConstantsDesc.data = &constants;
        setRootConstantsDesc.size = sizeof(constants);

        SetDescriptorSetDesc setDescriptorSetDesc = {};
        setDescriptorSetDesc.descriptorSet = m_DescriptorSet;

        m_iCore.CmdSetPipelineLayout(commandBuffer, BindPoint::COMPUTE, *m_PipelineLayout);
        m_iCore.CmdSetPipeline(commandBuffer, *m_Pipeline);
        m_iCore.CmdSetDescriptorSet(commandBuffer, setDescriptorSetDesc);
        m_iCore.CmdSetRootConstants(commandBuffer, setRootConstantsDesc);

        // Groups take tiles until nothing is left
        m_iCore.CmdDispatch(commandBuffer, {std::min(constants.tileNum, LOADER_DISPATCH_MAX_NUM), 1, 1});
    }

    {
        std::array<BufferBarrierDesc, 2> bufferBarriers = {};
        bufferBarriers[0].buffer = m_OutputBuffer;
        bufferBarriers[0].before = storage;
        bufferBarriers[0].after = copySource;
        bufferBarriers[1].buffer = m_StatusBuffer;
        bufferBarriers[1].before = storage;
        bufferBarriers[1].after = copySource;

        BarrierDesc barrierDesc = {};
        barrierDesc.buffers = bufferBarriers.data();
        barrierDesc.bufferNum = (uint32_t)bufferBarriers.size();
        m_iCore.CmdBarrier(commandBuffer, barrierDesc);
    }

    Buffer* statusReadbackBuffer = m_Submissions[m_SubmissionNum % m_Submissions.size()].statusReadbackBuffer;
    m_iCore.CmdCopyBuffer(commandBuffer, *statusReadbackBuffer, 0, *m_StatusBuffer, 0, WHOLE_SIZE);

    {
        BufferBarrierDesc bufferBarrier = {};
        bufferBarrier.buffer = statusReadbackBuffer;
        bufferBarrier.before = copyDestination;
        bufferBarrier.after = {AccessBits::HOST_READ, StageBits::HOST};

        BarrierDesc barrierDesc = {};
        barrierDesc.buffers = &bufferBarrier;
        barrierDesc.bufferNum = 1;
        m_iCore.CmdBarrier(commandBuffer, barrierDesc);
    }

    return Result::SUCCESS;
}

#pragma endregion

#endif
