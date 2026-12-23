// © 2026 NVIDIA Corporation

#pragma once

#if NRI_ENABLE_LOADER_EXTENSION

#    if defined(_WIN32)
#        include <winioctl.h> // FSCTL_MANAGE_BYPASS_IO
#    elif defined(__linux__) && !defined(__ANDROID__)
#        define NRI_LOADER_KERNEL_AIO 1 // "libaio" is just a thin wrapper
#        include <linux/aio_abi.h>
#    elif defined(__APPLE__)
#        define NRI_LOADER_POSIX_AIO 1
#        include <aio.h>
#    endif

struct libdeflate_gdeflate_decompressor;

namespace nri {

constexpr uint32_t LOADER_REQUEST_MAX_NUM = 4032;
constexpr uint32_t LOADER_SIGNAL_FENCE_MAX_NUM = 64;
constexpr uint32_t LOADER_SUBMISSION_MAX_NUM = 4;
constexpr uint32_t LOADER_TILE_SIZE = 65536;           // "GDEFLATE"
constexpr uint32_t LOADER_ROW_ALIGNMENT = 256;         // "TEXTURE_REGION" and "TEXTURE_MIPS"
constexpr uint32_t LOADER_PLACEMENT_ALIGNMENT = 512;   // same as above, and for all allocations from the staging buffer
constexpr uint32_t LOADER_READ_ALIGNMENT = 4096;       // unbuffered reads
constexpr uint32_t LOADER_READ_MAX_SIZE = 1024 * 1024; // of merged requests
constexpr uint32_t LOADER_DISPATCH_MAX_NUM = 1024;     // thread groups
constexpr uint32_t LOADER_TILE_STEP_MAX_NUM = 1 << 16; // valid tiles need less than 25K, limits the time spent on corrupted data
constexpr uint32_t LOADER_STAGING_BUFFER_SIZE = 32 * 1024 * 1024;
constexpr uint32_t LOADER_STAGING_BUFFER_MAX_SIZE = 1u << 30; // Linux: a read is limited to "INT32_MAX" bytes

static inline const char* GetLoaderDecompressionPathName(LoaderDecompressionPath decompressionPath) {
    constexpr std::array<const char*, (size_t)LoaderDecompressionPath::MAX_NUM> names = {"NONE", "CPU", "GPU_SHADER", "GPU_DRIVER"};

    return names[(size_t)decompressionPath];
}

//============================================================================================================================================================================================
#pragma region[  Data layout  ]

struct LoaderTextureCopy {
    TextureRegionDesc region; // without "WHOLE_SIZE"
    TextureDataLayoutDesc dataLayout;
};

// D3D and WGPU need sizes aligned to blocks, VK needs sizes clamped to the mip edge
static inline void ResolveLoaderTextureRegion(GraphicsAPI api, const TextureDesc& textureDesc, TextureRegionDesc& region) {
    const FormatProps& formatProps = GetFormatProps(textureDesc.format);

    uint32_t mipWidth = GetDimension(api, textureDesc, 0, region.mipOffset);
    uint32_t mipHeight = GetDimension(api, textureDesc, 1, region.mipOffset);
    uint32_t mipDepth = GetDimension(api, textureDesc, 2, region.mipOffset);

    uint32_t right = (region.x + region.width + formatProps.blockWidth - 1) / formatProps.blockWidth * formatProps.blockWidth;
    uint32_t bottom = (region.y + region.height + formatProps.blockHeight - 1) / formatProps.blockHeight * formatProps.blockHeight;

    region.width = (Dim_t)((region.width == WHOLE_SIZE ? mipWidth : std::min(right, mipWidth)) - region.x);
    region.height = (Dim_t)((region.height == WHOLE_SIZE ? mipHeight : std::min(bottom, mipHeight)) - region.y);

    if (region.depth == WHOLE_SIZE)
        region.depth = (Dim_t)(mipDepth - region.z);
}

// Splits a texture destination into copies and returns the size of the data. "textureSparseDesc" is needed only for "SPARSE_TEXTURE_TILES"
template <typename Func>
static inline uint64_t ForEachLoaderTextureCopy(GraphicsAPI api, const TextureDesc& textureDesc, const TextureSparseDesc& textureSparseDesc, const LoaderRequestDesc& requestDesc, Func func) {
    uint64_t size = 0;

    if (requestDesc.dstType == LoaderDestination::SPARSE_TEXTURE_TILES) {
        const FormatProps& formatProps = GetFormatProps(textureDesc.format);

        TextureRegionDesc region = requestDesc.dst.textureRegion.region;
        ResolveLoaderTextureRegion(api, textureDesc, region);

        LoaderTextureCopy copy = {};
        copy.region = region;
        copy.dataLayout.rowPitch = textureSparseDesc.tileWidth / formatProps.blockWidth * formatProps.stride;
        copy.dataLayout.slicePitch = textureSparseDesc.tileHeight / formatProps.blockHeight * copy.dataLayout.rowPitch;

        for (uint32_t z = 0; z < region.depth; z += textureSparseDesc.tileDepth) {
            for (uint32_t y = 0; y < region.height; y += textureSparseDesc.tileHeight) {
                for (uint32_t x = 0; x < region.width; x += textureSparseDesc.tileWidth) {
                    copy.region.x = (Dim_t)(region.x + x);
                    copy.region.y = (Dim_t)(region.y + y);
                    copy.region.z = (Dim_t)(region.z + z);
                    copy.region.width = (Dim_t)std::min<uint32_t>(textureSparseDesc.tileWidth, region.width - x);
                    copy.region.height = (Dim_t)std::min<uint32_t>(textureSparseDesc.tileHeight, region.height - y);
                    copy.region.depth = (Dim_t)std::min<uint32_t>(textureSparseDesc.tileDepth, region.depth - z);
                    copy.dataLayout.offset = size;

                    func(copy);

                    size += SPARSE_TILE_SIZE;
                }
            }
        }

        return size;
    }

    TextureRegionDesc region = {};
    uint32_t mipNum = 1;
    if (requestDesc.dstType == LoaderDestination::TEXTURE_MIPS) {
        const LoaderTextureMipsDesc& textureMips = requestDesc.dst.textureMips;
        region.mipOffset = textureMips.mipOffset;
        region.layerOffset = textureMips.layerOffset;
        region.width = WHOLE_SIZE;
        region.height = WHOLE_SIZE;
        region.depth = WHOLE_SIZE;
        mipNum = textureMips.mipNum == REMAINING ? textureDesc.mipNum - textureMips.mipOffset : textureMips.mipNum;
    } else
        region = requestDesc.dst.textureRegion.region;

    for (uint32_t i = 0; i < mipNum; i++) {
        LoaderTextureCopy copy = {};
        copy.region = region;
        copy.region.mipOffset = (Dim_t)(region.mipOffset + i);
        ResolveLoaderTextureRegion(api, textureDesc, copy.region);

        uint64_t rowSize = 0;
        uint32_t rowNum = 0;
        GetTextureRegionRowLayout(api, textureDesc, copy.region, rowSize, rowNum);

        copy.dataLayout.offset = Align(size, (uint64_t)LOADER_PLACEMENT_ALIGNMENT);
        copy.dataLayout.rowPitch = Align((uint32_t)rowSize, LOADER_ROW_ALIGNMENT);
        copy.dataLayout.slicePitch = copy.dataLayout.rowPitch * rowNum;

        func(copy);

        // The last row is not padded
        size = copy.dataLayout.offset + uint64_t(copy.dataLayout.slicePitch) * copy.region.depth - copy.dataLayout.rowPitch + rowSize;
    }

    return size;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Files  ]

#    ifdef _WIN32

// "ConvertCharToWchar" doesn't support UTF-8. "strlen(path) + 1" elements are always enough
static inline void ConvertLoaderPath(const char* path, wchar_t* pathW, size_t length) {
    pathW[0] = 0;
    MultiByteToWideChar(CP_UTF8, 0, path, -1, pathW, (int32_t)length);
}

#    endif

struct LoaderFileImpl final : public DebugNameBase {
    inline Device& GetDevice() {
        return m_Device;
    }

    inline uint64_t GetSize() const {
        return m_Size;
    }

    inline LoaderFileImpl(Device& device)
        : m_Device(device) {
    }

    ~LoaderFileImpl();

    Result Create(const char* path);

private:
    friend struct LoaderReadQueue;

    Device& m_Device;
    uint64_t m_Size = 0;

#    ifdef _WIN32
    HANDLE m_File = INVALID_HANDLE_VALUE;
    HANDLE m_CompletionPort = nullptr;
#    else
    int m_File = -1;
#    endif
};

struct LoaderRead {
#    ifdef _WIN32
    OVERLAPPED overlapped;
#    elif NRI_LOADER_KERNEL_AIO
    iocb controlBlock;
#    elif NRI_LOADER_POSIX_AIO
    aiocb controlBlock;
#    endif

    const LoaderFileImpl* file;
    int64_t result; // number of bytes or "-error", if completed
    bool isPending;
};

// Asynchronous reads bypassing OS cache if possible
struct LoaderReadQueue {
    inline LoaderReadQueue(Device& device)
        : m_Device(device) {
    }

    ~LoaderReadQueue();

    void Create(uint32_t readMaxNum);
    bool Read(LoaderRead& read, const LoaderFileImpl& file, uint64_t offset, uint32_t size, uint8_t* memory); // all aligned to "LOADER_READ_ALIGNMENT", returns "false" if too many reads are pending
    bool IsCompleted(LoaderRead& read);
    void Cancel(LoaderRead& read); // waits for completion

private:
    Device& m_Device;
    uint32_t m_PendingReadNum = 0;

#    if NRI_LOADER_KERNEL_AIO
    aio_context_t m_Context = 0;
    bool m_IsAsync = false;
#    endif
};

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Decompression on the host  ]

struct LoaderDecoderContext {
    libdeflate_gdeflate_decompressor* gdeflate;
    uint8_t* tileMemory; // for write-combined memory
};

// Threadsafe
struct LoaderDecoder {
    inline LoaderDecoder(Device& device)
        : m_Device(device)
        , m_Contexts(((DeviceBase&)device).GetStdAllocator()) {
    }

    ~LoaderDecoder();

    Result Create();
    Result Decompress(const uint8_t* src, uint32_t srcSize, uint8_t* dst, uint32_t dstSize, bool isWriteCombined); // "FAILURE" - corrupted data

private:
    void DestroyContext(LoaderDecoderContext& context) const;
    Result CreateContext(LoaderDecoderContext& context) const;

private:
    Device& m_Device;
    Vector<LoaderDecoderContext> m_Contexts; // not in use
    Lock m_Lock;
};

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Loader  ]

enum class LoaderRequestState : uint8_t {
    PENDING,
    READING,
    READY,   // source data is available
    COPYING, // has work for the GPU
    DONE
};

struct LoaderRequest {
    LoaderRequestDesc desc;
    LoaderRead read;
    const uint8_t* data;
    LoaderBatch batch;
    uint64_t readEnd;    // in the read buffer, 0 - unused
    uint32_t readOffset; // in "read", if merged
    uint32_t mergedNum;  // number of next requests using "read"
    uint64_t stagingOffset;
    uint64_t outputOffset; // decompression on the GPU
    uint8_t* decompressedData;  // manual decompression, "NULL" - unused
    uint64_t decompressedEnd;   // in the host memory, 0 - unused
    uint32_t tileOffset;
    uint32_t tileNum;
    Result decompressionResult; // "NOT_READY" - in progress, protected by "m_Lock"
    LoaderRequestState state;
    bool isCanceled;
};

struct LoaderBatchState {
    inline LoaderBatchState(const StdAllocator<uint8_t>& allocator)
        : signalFences(allocator) {
    }

    Vector<FenceSubmitDesc> signalFences;
    FenceSubmitDesc waitFence = {};
    uint64_t requestEnd = 0;
    bool isFailed = false;
};

struct LoaderSubmission {
    CommandAllocator* commandAllocator = nullptr;
    CommandBuffer* commandBuffer = nullptr;
    Buffer* statusReadbackBuffer = nullptr;
    uint64_t requestEnd = 0;
    uint64_t stagingEnd = 0; // 0 - unused
    uint32_t tileNum = 0;
};

struct LoaderTileDesc { // see "Loader.cs.hlsl"
    uint32_t inputOffset;
    uint32_t inputSize;
    uint32_t outputOffset;
    uint32_t outputSize;
};

// Allocations are contiguous and must be freed in the order of allocation
struct LoaderRing {
    bool Allocate(uint64_t allocationSize, uint64_t& offset);

    inline void Free(uint64_t allocationEnd) {
        tail = allocationEnd;
    }

    uint64_t size = 0;
    uint64_t head = 0; // "head" and "tail" are not wrapped
    uint64_t tail = 0;
};

struct LoaderConstants { // see "Loader.cs.hlsl"
    uint32_t tileDescOffset;
    uint32_t tileNum;
    uint32_t tileStepMaxNum;
};

// Everything needed for WGPU, other GAPIs override some functions
struct LoaderImpl : public DebugNameBase {
    inline Device& GetDevice() {
        return m_Device;
    }

    LoaderImpl(Device& device, const CoreInterface& NRI);

    virtual ~LoaderImpl();

    Result Create(const LoaderDesc& loaderDesc);

    // DebugNameBase

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

    // NRI

    void Cancel(uint64_t mask, uint64_t value);
    void GetProps(LoaderProps& loaderProps) const;
    bool DecompressRequest();
    Result Update();
    Result SubmitBatch(const LoaderBatchDesc& loaderBatchDesc, LoaderBatch& loaderBatch);
    Result GetBatchResult(LoaderBatch loaderBatch);
    LoaderDecompressionPath GetDecompressionPath(LoaderCompression compression) const;

protected:
    // Overridables
    virtual void Flush();
    virtual bool IsStaged(const LoaderRequestDesc& requestDesc); // "false" - "CopyFromHost" is used
    virtual void CopyFromHost(const LoaderRequestDesc& requestDesc, const uint8_t* data);
    virtual void CmdCopyToTexture(CommandBuffer& commandBuffer, const LoaderRequestDesc& requestDesc, const Buffer& srcBuffer, uint64_t srcOffset);
    virtual Result CmdDecompress(CommandBuffer& commandBuffer);
    virtual void CmdEnd(CommandBuffer& commandBuffer);
    virtual Result CreateDecompression(LoaderDecompressionPath decompressionPath); // "UNSUPPORTED" is not an error
    virtual Result CreateStaging();
    virtual Result Record(LoaderSubmission& submission);

    void CmdCopyInput(CommandBuffer& commandBuffer);
    Result CreateBuffer(MemoryLocation memoryLocation, uint64_t size, BufferUsageBits usage, Buffer*& buffer);
    Result CreateDecompressionBuffers();
    Result StageTileDescs(LoaderConstants& constants);

    inline uint64_t GetStagingBufferSize() const {
        return m_TileDescOffset + uint64_t(m_TileMaxNum) * sizeof(LoaderTileDesc) * LOADER_SUBMISSION_MAX_NUM;
    }

    // Requests of the current submission having work for the GPU
    template <typename Func>
    inline void ForEachRecordedRequest(Func func) const {
        for (uint64_t i = m_RecordedRequestNum; i < m_ProcessedRequestNum; i++) {
            const LoaderRequest& request = m_Requests[i % m_Requests.size()];
            if (request.state == LoaderRequestState::COPYING)
                func(request);
        }
    }

    // Parts of the staging buffer with compressed data of the current submission, adjacent requests are merged
    template <typename Func>
    inline void ForEachInputRange(Func func) const {
        uint64_t offset = 0;
        uint64_t end = 0;
        ForEachRecordedRequest([&](const LoaderRequest& request) {
            if (!request.tileNum)
                return;

            if (request.stagingOffset != end) {
                if (end)
                    func(offset, end - offset);

                offset = request.stagingOffset;
            }

            end = request.stagingOffset + Align(request.desc.srcSize, LOADER_PLACEMENT_ALIGNMENT);
        });

        func(offset, end - offset);
    }

private:
    void StartReads();
    void StartManualDecompression();
    void CheckRead(LoaderRequest& request, int64_t result);
    void CopyOnHost(LoaderRequest& request);
    void FailDecompression(LoaderRequest& request, Result result);
    void FailRequest(LoaderRequest& request, const char* reason, int32_t error = 0);
    bool AllocateHostMemory();
    bool CompleteRead(uint64_t requestNum);
    bool IsWaitFenceReached(const LoaderRequest& request) const;
    bool Stage(LoaderRequest& request);
    bool ProcessRequest(LoaderRequest& request);

    Result CompleteSubmissions();
    Result Submit();

protected:
    LoaderDesc m_Desc = {};
    Device& m_Device;
    const CoreInterface& m_iCore;
    Vector<LoaderTileDesc> m_Tiles;                // of the current submission
    std::array<Descriptor*, 3> m_Descriptors = {}; // "Input", "Output" and "Status"
    Buffer* m_StagingBuffer = nullptr;
    Buffer* m_InputBuffer = nullptr; // mirrors "m_StagingBuffer"
    Buffer* m_OutputBuffer = nullptr;
    Buffer* m_StatusBuffer = nullptr;
    uint64_t m_TileDescOffset = 0;
    uint64_t m_SubmissionNum = 0;
    uint32_t m_TileMaxNum = 0; // of a submission
    LoaderDecompressionPath m_DecompressionPath = LoaderDecompressionPath::CPU;

private:
    std::array<LoaderSubmission, LOADER_SUBMISSION_MAX_NUM> m_Submissions = {};
    LoaderReadQueue m_ReadQueue;
    LoaderDecoder m_Decoder;
    LoaderRing m_ReadRing;
    LoaderRing m_HostRing; // manual decompression
    LoaderRing m_StagingRing;
    Vector<LoaderRequest> m_Requests;                // ring
    Vector<LoaderRequest*> m_DecompressionRequests;  // ring, protected by "m_Lock"
    Vector<LoaderBatchState> m_Batches;              // ring
    Vector<FenceSubmitDesc> m_WaitFences;            // of the current submission
    Vector<FenceSubmitDesc> m_SignalFences;          // of the current submission
    uint8_t* m_ReadBuffer = nullptr;
    uint8_t* m_HostMemory = nullptr; // for "CopyFromHost" and manual decompression, allocated on demand

    Fence* m_Fence = nullptr;
    PipelineLayout* m_PipelineLayout = nullptr;
    Pipeline* m_Pipeline = nullptr;
    DescriptorPool* m_DescriptorPool = nullptr;
    DescriptorSet* m_DescriptorSet = nullptr;

    // Total number of requests which are...
    uint64_t m_SubmittedRequestNum = 0; // ...submitted by the user
    uint64_t m_StartedRequestNum = 0;   // ...reading or read
    uint64_t m_PreparedRequestNum = 0;  // ...read and passed to manual decompression, if needed
    uint64_t m_ProcessedRequestNum = 0; // ...ready for "Submit"
    uint64_t m_RecordedRequestNum = 0;  // ...submitted to the GPU
    uint64_t m_CompletedRequestNum = 0;

    // Manual decompression, protected by "m_Lock"
    uint64_t m_QueuedDecompressionNum = 0;
    uint64_t m_StartedDecompressionNum = 0;

    uint64_t m_BatchNum = 0;
    uint64_t m_RecordedBatchNum = 0;
    uint64_t m_CompletedSubmissionNum = 0;
    uint64_t m_StagingEnd = 0; // of the current submission
    uint64_t m_OutputEnd = 0;  // of the current submission
    Result m_Result = Result::SUCCESS; // a failed submission can't be repeated
    Lock m_Lock;                       // manual decompression
};

#pragma endregion

} // namespace nri

#endif
