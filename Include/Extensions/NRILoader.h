// © 2026 NVIDIA Corporation

/*
Goal: loading optionally compressed data from files or host memory into resources

Specs:
- https://github.com/microsoft/DirectStorage
- https://github.com/microsoft/DirectStorage/tree/main/GDeflate
- https://docs.vulkan.org/spec/latest/chapters/memory_decompression.html

Implementation:
- D3D12: DirectStorage ("dstorage.dll" and "dstoragecore.dll" must be placed next to the executable), it uses its own threads and queues ("DStorageSetConfiguration" can be called before the first loader or file to change the number of threads). "DestroyLoader" waits for a tiny request per device if there are no more loaders in the process
- VK: OS file reads; "VK_EXT_memory_decompression", a compute shader or CPU decompression; copies are submitted to "LoaderDesc::queue"
- WGPU: OS file reads; a compute shader or CPU decompression; copies are submitted to "LoaderDesc::queue"
- D3D11: OS file reads; a compute shader or CPU decompression; everything is executed in the immediate context, which leaves no compute shader and resources bound. The shader needs tiled resources: the CPU is used for 1D and 3D textures (except "SPARSE_TEXTURE_TILES") and for formats without "FormatSupportBits::SPARSE" ("WARNING" is reported)

D3D12: DirectStorage is process-wide, i.e. shared by all loaders on all devices:
- the staging buffer has one size (see "LoaderDesc::stagingBufferSize"). A request waiting for "waitFence" or for decompression on the CPU occupies it and can block other loaders
- "LoaderDecompression::CPU" is a custom format processed by loaders: such loaders decompress requests of each other in "UpdateLoader" or "DecompressLoaderRequest", which must be called even if only other loaders are in use, because loaders without "LoaderDecompression::CPU" can't do it
- the application can use DirectStorage too, but it must not call "SetStagingBufferSize", must not use the "custom decompression queue" and must release the factory before "nriDestroyDevice", because it holds the device
- several devices: DirectStorage 1.4 can crash if the first loader of a device is created while another device is loading. Create a loader for each device in advance and keep it until loading on other devices is finished
- "OBJECT_ACCESSED_WHILE_STILL_IN_USE" debug layer message is falsely reported for queues of DirectStorage. If "enableGraphicsAPIValidation" is set, only these messages are ignored (without the Agility SDK the message gets disabled for the device by the first loader). If the application configures the debug layer itself, it should ignore them too

Usage:
- create a "Loader" and open files with "OpenLoaderFile"
- submit requests in batches with "SubmitLoaderBatch"
- call "UpdateLoader" regularly while batches are pending (e.g. once per frame). NRI has no threads: finished reads are decompressed on the CPU and submitted to the GPU only there (D3D12: only custom decompression)
- CPU decompression can take a while: it can be moved to threads of the application with "enableManualDecompression" and "DecompressLoaderRequest"
- synchronize GPU usage via "signalFences" and check "GetLoaderBatchResult" before using the data, because fences are signaled even if some requests have failed
- waiting for "signalFences" on the host in the thread responsible for "UpdateLoader" is a deadlock

Order:
- requests are processed in the order of submission: a request waiting for "waitFence" holds back all next requests of the loader, i.e. the fence must not depend on them. Use separate loaders for independent streams
- exception: "waitFence" protects only destinations of its batch, i.e. if "enableManualDecompression" is set, data of next batches can be decompressed into "HOST_MEMORY" earlier
- reading doesn't wait for "waitFence", i.e. a batch can be submitted in advance (e.g. before binding sparse tiles)

Lifetime:
- "SubmitLoaderBatch" copies all descs and arrays
- files, "srcData", destinations and "waitFence" must be valid until the batch completes, "signalFences" - until they are signaled, which can happen slightly later

Performance (except D3D12):
- "UpdateLoader" processes up to "stagingBufferSize" bytes, i.e. it's the maximum size of data loaded per call (before decompression, if it's done on the GPU). Memory gets reused only when the GPU has finished copying, i.e. throughput is "stagingBufferSize / (time between calls + GPU latency)": increase the size or use an "async compute" queue if it's not enough
- a request is decompressed on the CPU by a single thread: requests of 1-8 MB work well. Use "enableManualDecompression" if the thread calling "UpdateLoader" is frame-sensitive, otherwise a call can take tens of milliseconds
- pending requests share "stagingBufferSize", i.e. several threads are busy only if several requests fit into it
- keep enough requests pending to cover the time between "UpdateLoader" calls: small requests, a few pending requests and rare calls limit throughput together
- each signaled fence has a cost on the host: signal one fence with increasing values instead of a fence per batch
- use "LoaderCompression::NONE" for data, which can't be compressed
- use "LoaderDecompression::CPU" if there is nothing to decompress on the GPU: it saves GPU memory (2x "stagingBufferSize")

Destinations:
- the loader doesn't transition destinations: textures must be in "{AccessBits::NONE, Layout::GENERAL, StageBits::ALL}" state until the batch completes (other access bits are not allowed, because legacy D3D12 barriers require the "COMMON" state), buffers must be not in use
- resources must be in "MemoryLocation::DEVICE"
- destinations of pending requests must not overlap
- use "waitFence" before overwriting data still used by the GPU, including barriers
- sparse tiles must be bound before being written: signal a fence in "QueueBindSparseMemory" and use it as "waitFence"
- textures: only color formats with a single plane are supported, but not "RGB32" ones, "sampleNum" must be 1
- textures: regions must be aligned to blocks for compressed formats, but can end at a mip edge

Data layout after decompression (the size must match exactly):
- "TEXTURE_REGION" and "TEXTURE_MIPS": rows are aligned to 256 bytes and each mip starts at a multiple of 512 bytes, but the last row of each mip is not padded, as returned by "ID3D12Device::GetCopyableFootprints". Use "nriGetLoaderTextureDataLayout"
- "SPARSE_TEXTURE_TILES": "SPARSE_TILE_SIZE" bytes per tile with tightly packed rows, tiles are in "x", then "y", then "z" order, as expected by "ID3D12GraphicsCommandList::CopyTiles"

Compression:
- "GDEFLATE": the "TileStream" format produced by "IDStorageCompressionCodec" and the "GDeflate" library, i.e. the same file works on all backends
*/

#pragma once

#define NRI_LOADER_H 1

NriNamespaceBegin

NriForwardStruct(Loader);
NriForwardStruct(LoaderFile);

typedef uint64_t Nri(LoaderBatch); // valid only for the "Loader" that returned it, 0 is invalid

NriEnum(LoaderSource, uint8_t,
    FILE,                                           // "LoaderRequestDesc::srcFile"
    HOST_MEMORY                                     // "LoaderRequestDesc::srcData"
);

NriEnum(LoaderDestination, uint8_t,
    HOST_MEMORY,                                    // "dst.hostMemory"
    BUFFER,                                         // "dst.buffer"
    TEXTURE_REGION,                                 // "dst.textureRegion"
    TEXTURE_MIPS,                                   // "dst.textureMips" (use it for packed mips of sparse textures)
    SPARSE_TEXTURE_TILES                            // "dst.textureRegion" (standard mips only, see "TextureSparseDesc"), requires "tiers.sparseResources != 0"
);

// Priority between loaders (D3D11, VK, WGPU: ignored, "WARNING" is reported if not "NORMAL")
NriEnum(LoaderPriority, uint8_t,
    NORMAL,
    LOW,
    HIGH,
    REALTIME
);

NriEnum(LoaderCompression, uint8_t,
    NONE,
    GDEFLATE
);

// Desired decompression: if not available, the next one is used in this order "GPU_DRIVER => GPU_SHADER => CPU"
NriEnum(LoaderDecompression, uint8_t,
    AUTO,                                           // best available
    GPU,                                            // driver or shader ("WARNING" is reported if the CPU has to be used)
    CPU                                             // never use the GPU
);

// Real decompression
// Compressed data must be valid, checking the integrity is up to the app: only some problems are detected and reported as a failure, others lead to wrong data, a crash or "DEVICE_LOST"
NriEnum(LoaderDecompressionPath, uint8_t,
    NONE,                                           // for "LoaderCompression::NONE"
    CPU,                                            // in "UpdateLoader" (D3D12: in threads of DirectStorage, if "LoaderDecompression::CPU" is not requested)
    CPU_MANUAL,                                     // in "DecompressLoaderRequest", which must be called by the application
    GPU_SHADER,
    GPU_DRIVER
);

NriStruct(LoaderDesc) {
    NriOptional NriPtr(Queue) queue;                // executes copies and decompression, must be "GRAPHICS" or "COMPUTE" (D3D12: ignored, can be NULL)
    Nri(LoaderSource) source;                       // of all requests
    Nri(LoaderPriority) priority;
    Nri(LoaderDecompression) decompression;         // desired, use "GetLoaderDecompressionPath" to query the real one
    uint32_t queuedRequestMaxNum;                   // number of requests "in-flight", must be in range [1; 4032]
    NriOptional uint32_t stagingBufferSize;         // desired, use "GetLoaderProps" to query the real one (0 - 32 MB). D3D12: shared by all loaders in the process, can be changed only if there are no loaders and no open files ("WARNING" is reported otherwise)
    NriOptional bool enableManualDecompression;     // decompress on the CPU in "DecompressLoaderRequest" instead of "UpdateLoader" (needs up to "stagingBufferSize" bytes of host memory). D3D12: used only for "LoaderDecompression::CPU", must be the same for all such loaders in the process (otherwise "INVALID_ARGUMENT" is returned)
};

NriStruct(LoaderProps) {
    uint32_t stagingBufferSize;                     // also the maximum size of a request before and after decompression
    uint32_t queuedRequestMaxNum;
};

NriStruct(LoaderHostMemoryDesc) {
    void* data;                                     // must be valid until the batch completes
    uint32_t size;                                  // must be equal to the size of the data after decompression
};

NriStruct(LoaderBufferDesc) {
    NriPtr(Buffer) buffer;
    uint64_t offset;                                // must be a multiple of 4 (WGPU), "structureStride" for structured buffers (D3D11)
    uint32_t size;                                  // same as above, must be equal to the size of the data after decompression
};

NriStruct(LoaderTextureRegionDesc) {
    NriPtr(Texture) texture;
    Nri(TextureRegionDesc) region;                  // "SPARSE_TEXTURE_TILES": must start at a tile boundary and end at a tile boundary or mip edge
};

// Mips of a single layer. D3D12: if there is not only mip 0, dimensions of textures with compressed formats must be aligned to blocks (use "TEXTURE_REGION" otherwise)
NriStruct(LoaderTextureMipsDesc) {
    NriPtr(Texture) texture;
    Nri(Dim_t) mipOffset;
    Nri(Dim_t) mipNum;                              // can be "REMAINING"
    Nri(Dim_t) layerOffset;
};

NriStruct(LoaderRequestDesc) {
    // Source
    NriOptional const NriPtr(LoaderFile) srcFile;   // for "LoaderSource::FILE"
    NriOptional uint64_t srcFileOffset;
    NriOptional const void* srcData;                // for "LoaderSource::HOST_MEMORY", must be valid until the batch completes
    uint32_t srcSize;                               // in bytes (before decompression)

    // Decompression
    Nri(LoaderCompression) compression;
    NriOptional uint32_t decompressedSize;          // in bytes, if "compression != NONE"

    // Destination
    Nri(LoaderDestination) dstType;
    union {                                     // Chosen based on "dstType"
        Nri(LoaderHostMemoryDesc) hostMemory;       //      HOST_MEMORY (always decompressed on the CPU)
        Nri(LoaderBufferDesc) buffer;               //      BUFFER
        Nri(LoaderTextureRegionDesc) textureRegion; //      TEXTURE_REGION, SPARSE_TEXTURE_TILES
        Nri(LoaderTextureMipsDesc) textureMips;     //      TEXTURE_MIPS
    } dst;

    // Cancellation
    NriOptional uint64_t cancellationTag;           // see "CancelLoaderRequests"
};

NriStruct(LoaderBatchDesc) {
    NriOptional const NriPtr(FenceSubmitDesc) waitFence;    // destinations are not written before the fence reaches "value" ("stages" are ignored)
    const NriPtr(LoaderRequestDesc) requests;
    uint32_t requestNum;                                    // must be in range [1; queuedRequestMaxNum]
    NriOptional const NriPtr(FenceSubmitDesc) signalFences; // signaled when this and all previous batches are completed ("stages" are ignored)
    uint32_t signalFenceNum;                                // must be <= 64
};

// Destinations of these requests are undefined
NriStruct(LoaderBatchProps) {
    uint32_t failedRequestNum;                      // details are reported
    uint32_t canceledRequestNum;                    // requests, which have been completed before "CancelLoaderRequests", are not included
};

// Returns the exact size of data needed by "TEXTURE_MIPS" and the layout of each mip (optional). Can be used offline, because it doesn't need a device and is the same for all GAPIs
// Returns 0 if mips are out of bounds, the format is not supported or "slicePitch" exceeds 32 bits
// "TEXTURE_REGION" needs the same data as "TEXTURE_MIPS" for a texture with 1 mip and dimensions of the region
NRI_API uint64_t NRI_CALL nriGetLoaderTextureDataLayout(const NriRef(TextureDesc) textureDesc, Nri(Dim_t) mipOffset, Nri(Dim_t) mipNum, NriOptional NriPtr(TextureDataLayoutDesc) dataLayouts);

// Requires "features.loader". It's "false" only if something mandatory is missing (NRI is built without the extension, D3D12: DirectStorage can't be loaded, METAL: not implemented), decompression is always supported because of the CPU path
// Threadsafe: no, calls using the same "Loader" must be synchronized externally, but different loaders can be used in different threads
// - "OpenLoaderFile", "CloseLoaderFile" and "GetLoaderFileSize" are threadsafe
// - "UpdateLoader" must be synchronized with other usages of "LoaderDesc::queue" (as with "QueueSubmit")
// - "DecompressLoaderRequest" is threadsafe, i.e. can be called in parallel with itself and other functions using the same "Loader", but must be not in progress in "DestroyLoader"
NriStruct(LoaderInterface) {
    Nri(Result)                     (NRI_CALL *CreateLoader)                (NriRef(Device) device, const NriRef(LoaderDesc) loaderDesc, NriOut NriRef(Loader*) loader);
    void                            (NRI_CALL *DestroyLoader)               (NriPtr(Loader) loader); // all batches must be completed, if the loader has not failed (see "UpdateLoader")

    // Files can be used by all loaders. Windows: an open file can't be overwritten, replaced or deleted
    Nri(Result)                     (NRI_CALL *OpenLoaderFile)              (NriRef(Device) device, const char* path, NriOut NriRef(LoaderFile*) loaderFile); // "path" is in UTF-8
    void                            (NRI_CALL *CloseLoaderFile)             (NriPtr(LoaderFile) loaderFile); // all batches using the file must be completed or their loader destroyed
    uint64_t                        (NRI_CALL *GetLoaderFileSize)           (const NriRef(LoaderFile) loaderFile);

    // What is really used
    void                            (NRI_CALL *GetLoaderProps)              (const NriRef(Loader) loader, NriOut NriRef(LoaderProps) loaderProps);

    // How requests are decompressed, "CPU_MANUAL" means that "DecompressLoaderRequest" is needed. "textureDesc" is needed only for textures ("type" and "format" are used)
    // D3D11: the CPU can be used for textures instead of "GPU_SHADER", if resources can't be created ("WARNING" is reported)
    Nri(LoaderDecompressionPath)    (NRI_CALL *GetLoaderDecompressionPath)  (const NriRef(Loader) loader, Nri(LoaderCompression) compression, Nri(LoaderDestination) dstType, NriOptional const NriPtr(TextureDesc) textureDesc);

    // Starts loading, can read files synchronously (see "UpdateLoader"). If "queuedRequestMaxNum" gets exceeded, nothing is submitted and "NOT_READY" is returned: call "UpdateLoader" and try again
    Nri(Result)                     (NRI_CALL *SubmitLoaderBatch)           (NriRef(Loader) loader, const NriRef(LoaderBatchDesc) loaderBatchDesc, NriOut NriRef(LoaderBatch) loaderBatch);

    // Advances pending batches. Doesn't wait for the GPU and for pending reads, but decompresses on the CPU and reads files synchronously, if the OS or the file system doesn't support asynchronous reads
    // If it fails, the loader can't be used anymore and doesn't signal "signalFences" of pending batches ("GetFenceValue" can return "UINT64_MAX" if the device is lost, i.e. check "GetLoaderBatchResult"): wait for idle, stop using "DecompressLoaderRequest", call "DestroyLoader" and only then "CloseLoaderFile"
    Nri(Result)                     (NRI_CALL *UpdateLoader)                (NriRef(Loader) loader);

    // Decompresses the next request on the CPU, "false" - nothing to do at the moment. Requires "enableManualDecompression"
    // Batches needing CPU decompression don't complete without it, even if canceled: call it after "UpdateLoader" while batches are pending, from any number of threads
    // See "LoaderDecompressionPath::CPU_MANUAL"
    bool                            (NRI_CALL *DecompressLoaderRequest)     (NriRef(Loader) loader);

    // "NOT_READY" - pending, "SUCCESS" - completed, "EXT_ERROR" - completed, but some requests have failed, otherwise the loader has failed (see "UpdateLoader")
    // "SUCCESS" doesn't mean that all destinations are valid if there are canceled requests: use "GetLoaderBatchProps" for completed batches
    // Can be used only for the last "queuedRequestMaxNum" submitted batches, results of older ones are lost
    Nri(Result)                     (NRI_CALL *GetLoaderBatchResult)        (NriRef(Loader) loader, Nri(LoaderBatch) loaderBatch);
    void                            (NRI_CALL *GetLoaderBatchProps)         (NriRef(Loader) loader, Nri(LoaderBatch) loaderBatch, NriOut NriRef(LoaderBatchProps) loaderBatchProps);

    // Cancels pending requests, if "(cancellationTag & mask) == value". A canceled request is not a failure, but its destination is undefined
    void                            (NRI_CALL *CancelLoaderRequests)        (NriRef(Loader) loader, uint64_t mask, uint64_t value);
};

NriNamespaceEnd
