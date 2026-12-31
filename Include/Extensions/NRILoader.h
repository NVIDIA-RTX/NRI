// © 2026 NVIDIA Corporation

/*
Goal: load optionally compressed data from files or host memory into resources

Specs:
- https://github.com/microsoft/DirectStorage
- https://github.com/microsoft/DirectStorage/tree/main/GDeflate
- https://docs.vulkan.org/spec/latest/chapters/memory_decompression.html

Backends:
- D3D12: uses DirectStorage's threads and queues. Place "dstorage.dll" and "dstoragecore.dll" next to the executable. Configure threads with "DStorageSetConfiguration" before creating a loader or opening a file
- D3D11: uses the immediate context and clears compute bindings. Shader decompression requires tiled resources; 1D/3D textures (except "SPARSE_TEXTURE_TILES") and formats without "FormatSupportBits::SPARSE" fall back to the CPU with a "WARNING"
- METAL: unsupported

D3D12: DirectStorage is shared by all loaders on all devices:
- the staging size is process-wide (see "LoaderDesc::stagingBufferSize"). Requests waiting for "waitFence" or CPU decompression can block other loaders
- "LoaderDecompression::CPU" loaders process each other's requests. Keep calling "UpdateLoader" or "DecompressLoaderRequest" on them while CPU work is pending, even if only other loaders are active
- applications using DirectStorage must not call "SetStagingBufferSize" or use the custom decompression queue, and must release their factory before "nriDestroyDevice"
- DirectStorage 1.4: create a loader for each device before loading starts and keep it until all devices finish loading to avoid a crash
- with "enableGraphicsAPIValidation", NRI suppresses false "OBJECT_ACCESSED_WHILE_STILL_IN_USE" reports for DirectStorage queues (without Agility, suppression is device-wide). Applications configuring the debug layer should suppress these reports themselves

Usage:
- call "UpdateLoader" regularly while batches are pending. NRI starts no threads: this call advances reads, CPU decompression and GPU submissions (D3D12: custom decompression only)
- use "enableManualDecompression" and "DecompressLoaderRequest" to move CPU decompression to application threads
- synchronize GPU use with "signalFences" and check "GetLoaderBatchResult": fences also signal for failed requests
- do not wait for "signalFences" on the thread needed to advance the loader
- VK, D3D11, WGPU: do not submit waits for "signalFences" to "LoaderDesc::queue" before batch completion: the batch can be submitted later, i.e. behind the waiting work
- VK, D3D11, WGPU: batches without "signalFences" are merged into bigger submissions while the GPU is busy, if "UpdateLoader" is called often. It's faster for many small batches

Order:
- requests follow submission order. An unreached "waitFence" blocks later requests, so it must not depend on them. Use separate loaders for independent streams
- exception: "waitFence" protects only its batch's destinations. With manual decompression, later batches can decompress into "HOST_MEMORY" earlier
- reads can start before "waitFence" is reached, allowing early submission (e.g. before binding sparse tiles)

Lifetime:
- "SubmitLoaderBatch" copies descriptors and arrays
- keep files, "srcData", destinations and "waitFence" valid until batch completion, and "signalFences" until signaled (possibly later)

Setup:
 - GDEFLATE (2.27x compression ratio), "HOST_MEMORY" -> "BUFFER", 1 MiB requests; 8 requests/batch, 32 in flight, 64 MiB staging, continuous "UpdateLoader"
Performance (i9-13900K + RTX 4080):
- CPU:
  - 1 thread - 0.31 GiB/sec
- GPU_SHADER:
  - D3D12    - 4.11 GiB/sec
  - VK       - 1.08 GiB/sec
  - D3D11    - 1.43 GiB/sec
  - WGPU     - 0.86 GiB/sec
- GPU_DRIVER:
  - D3D12    - 5.26 GiB/sec
  - VK       - 4.57 GiB/sec

Destinations:
- textures must stay in "{AccessBits::NONE, Layout::GENERAL, StageBits::ALL}" until batch completion; buffers must be idle. The loader doesn't transition destinations
- resources must be in "MemoryLocation::DEVICE"
- destinations of pending requests must not overlap
- use "waitFence" to wait for prior GPU accesses and barriers before overwriting data
- bind sparse tiles before writes: signal a fence in "QueueBindSparseMemory" and use it as "waitFence"
- textures: single-plane color formats except "RGB32", with "sampleNum = 1"
- compressed texture regions must start at a block boundary and end at a block boundary or mip edge

Data layout after decompression (the size must match exactly):
- "TEXTURE_REGION" and "TEXTURE_MIPS": row pitch is aligned to 256 bytes, mip offsets to 512 bytes, and the last row of each mip is unpadded. Use "nriGetLoaderTextureDataLayout"
- "SPARSE_TEXTURE_TILES": "SPARSE_TILE_SIZE" bytes per tile with tightly packed rows; tiles are ordered by "x", then "y", then "z"

Compression:
- "GDEFLATE": "TileStream" data produced by "IDStorageCompressionCodec" or the "GDeflate" library, shared across backends
*/

#pragma once

#define NRI_LOADER_H 1

NriNamespaceBegin

NriForwardStruct(Loader);
NriForwardStruct(LoaderFile);

typedef uint64_t Nri(LoaderBatch); // local to its "Loader", 0 is invalid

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

// VK/D3D11/WGPU: ignored; non-"NORMAL" priorities report a "WARNING"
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

// Preferred decompression (fallback order: "GPU_DRIVER => GPU_SHADER => CPU")
NriEnum(LoaderDecompression, uint8_t,
    AUTO,                                           // best available
    GPU,                                            // driver or shader; CPU fallback reports a "WARNING"
    CPU                                             // never use the GPU
);

// Actual decompression (compressed input must be valid; integrity checks are the app's responsibility)
NriEnum(LoaderDecompressionPath, uint8_t,
    NONE,                                           // for "LoaderCompression::NONE"
    CPU,                                            // in "UpdateLoader" (D3D12: DirectStorage threads unless "LoaderDecompression::CPU" is requested)
    CPU_MANUAL,                                     // requires calls to "DecompressLoaderRequest"
    GPU_SHADER,
    GPU_DRIVER
);

NriStruct(LoaderDesc) {
    NriOptional NriPtr(Queue) queue;                // "GRAPHICS" or "COMPUTE" for copies and decompression (D3D12: ignored, can be NULL)
    Nri(LoaderSource) source;
    Nri(LoaderPriority) priority;
    Nri(LoaderDecompression) decompression;         // preferred; query the actual path with "GetLoaderDecompressionPath"
    uint32_t queuedRequestMaxNum;                   // maximum in-flight requests: [1; 4032]
    NriOptional uint32_t stagingBufferSize;         // bytes, 0 = 32 MB; query the actual size with "GetLoaderProps". D3D12: process-wide, cannot change while loaders or files exist (otherwise a "WARNING" is reported)
    NriOptional bool enableManualDecompression;     // CPU work uses "DecompressLoaderRequest"; needs up to "stagingBufferSize" bytes of host memory. D3D12: only for "LoaderDecompression::CPU"; all such loaders must agree or creation returns "INVALID_ARGUMENT"
};

NriStruct(LoaderProps) {
    uint32_t stagingBufferSize;                     // maximum request size before and after decompression
    uint32_t queuedRequestMaxNum;
};

NriStruct(LoaderHostMemoryDesc) {
    void* data;
    uint32_t size;                                  // must equal the output size in bytes
};

NriStruct(LoaderBufferDesc) {
    NriPtr(Buffer) buffer;
    uint64_t offset;                                // D3D11: multiple of "structureStride" for structured buffers; WGPU: multiple of 4
    uint32_t size;                                  // must equal the output size in bytes; same alignment as "offset"
};

NriStruct(LoaderTextureRegionDesc) {
    NriPtr(Texture) texture;
    Nri(TextureRegionDesc) region;                  // "SPARSE_TEXTURE_TILES": tile-aligned start; end at a tile boundary or mip edge
};

// Mip range of a single layer.
// D3D12: compressed texture dimensions must be block-aligned unless loading only mip 0; use "TEXTURE_REGION" otherwise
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
    NriOptional const void* srcData;                // for "LoaderSource::HOST_MEMORY"
    uint32_t srcSize;                               // bytes before decompression

    // Decompression
    Nri(LoaderCompression) compression;
    NriOptional uint32_t decompressedSize;          // bytes, required if "compression != NONE"

    // Destination
    Nri(LoaderDestination) dstType;
    union {
        Nri(LoaderHostMemoryDesc) hostMemory;       // always decompressed on the CPU
        Nri(LoaderBufferDesc) buffer;
        Nri(LoaderTextureRegionDesc) textureRegion;
        Nri(LoaderTextureMipsDesc) textureMips;
    } dst;

    // Cancellation
    NriOptional uint64_t cancellationTag;           // see "CancelLoaderRequests"
};

NriStruct(LoaderBatchDesc) {
    NriOptional const NriPtr(FenceSubmitDesc) waitFence;    // delays destination writes until "value" is reached; "stages" ignored
    const NriPtr(LoaderRequestDesc) requests;
    uint32_t requestNum;                                    // [1; queuedRequestMaxNum]
    NriOptional const NriPtr(FenceSubmitDesc) signalFences; // signaled after this and all earlier batches complete; "stages" ignored
    uint32_t signalFenceNum;                                // must be <= 64
};

// Failed or canceled requests have undefined destinations
NriStruct(LoaderBatchProps) {
    uint32_t failedRequestNum;                      // details are reported
    uint32_t canceledRequestNum;                    // excludes requests completed before "CancelLoaderRequests"
};

// Returns the exact "TEXTURE_MIPS" data size and optional per-mip layouts. Device-independent; usable offline.
// Returns 0 for invalid mip ranges, unsupported formats or "slicePitch" exceeding 32 bits.
// For "TEXTURE_REGION", use a single-mip "TextureDesc" with the region's dimensions
NRI_API uint64_t NRI_CALL nriGetLoaderTextureDataLayout(const NriRef(TextureDesc) textureDesc, Nri(Dim_t) mipOffset, Nri(Dim_t) mipNum, NriOptional NriPtr(TextureDataLayoutDesc) dataLayouts);

// Requires "features.loader".
// Synchronize calls on the same loader except as noted below. Different loaders can run concurrently.
// - "OpenLoaderFile", "CloseLoaderFile" and "GetLoaderFileSize" are threadsafe.
// - synchronize "UpdateLoader" with other uses of "LoaderDesc::queue", as with "QueueSubmit".
// - "DecompressLoaderRequest" can run concurrently with itself and other loader calls, but must finish before "DestroyLoader"
NriStruct(LoaderInterface) {
    Nri(Result)                     (NRI_CALL *CreateLoader)                (NriRef(Device) device, const NriRef(LoaderDesc) loaderDesc, NriOut NriRef(Loader*) loader);
    void                            (NRI_CALL *DestroyLoader)               (NriPtr(Loader) loader); // requires completed batches unless the loader failed (see "UpdateLoader")

    // Files can be shared by loaders. Windows: open files cannot be overwritten, replaced or deleted
    Nri(Result)                     (NRI_CALL *OpenLoaderFile)              (NriRef(Device) device, const char* path, NriOut NriRef(LoaderFile*) loaderFile); // "path" is in UTF-8
    void                            (NRI_CALL *CloseLoaderFile)             (NriPtr(LoaderFile) loaderFile); // finish all batches using the file or destroy their loaders first
    uint64_t                        (NRI_CALL *GetLoaderFileSize)           (const NriRef(LoaderFile) loaderFile);

    void                            (NRI_CALL *GetLoaderProps)              (const NriRef(Loader) loader, NriOut NriRef(LoaderProps) loaderProps);

    // "textureDesc" is required only for textures; only "type" and "format" are used.
    // D3D11: texture decompression may fall back to the CPU if resources cannot be created ("WARNING" is reported)
    Nri(LoaderDecompressionPath)    (NRI_CALL *GetLoaderDecompressionPath)  (const NriRef(Loader) loader, Nri(LoaderCompression) compression, Nri(LoaderDestination) dstType, NriOptional const NriPtr(TextureDesc) textureDesc);

    // Returns "NOT_READY" without submitting when full: call "UpdateLoader" and retry. May read files synchronously
    Nri(Result)                     (NRI_CALL *SubmitLoaderBatch)           (NriRef(Loader) loader, const NriRef(LoaderBatchDesc) loaderBatchDesc, NriOut NriRef(LoaderBatch) loaderBatch);

    // Advances batches without waiting for the GPU or pending reads. CPU decompression and fallback file reads are synchronous.
    // Failure makes the loader unusable and leaves pending "signalFences" unsignaled.
    // Check "GetLoaderBatchResult" on device loss: "GetFenceValue" may return "UINT64_MAX".
    // Failed-loader cleanup: wait for idle, stop "DecompressLoaderRequest", call "DestroyLoader", then "CloseLoaderFile"
    Nri(Result)                     (NRI_CALL *UpdateLoader)                (NriRef(Loader) loader);

    // Requires "enableManualDecompression". Returns "false" when no CPU work is ready.
    // Call from any number of application threads while batches need CPU work, even if canceled
    bool                            (NRI_CALL *DecompressLoaderRequest)     (NriRef(Loader) loader);

    // "NOT_READY": pending; "SUCCESS": completed; "EXT_ERROR": completed with failed requests. Other errors mean loader failure (see "UpdateLoader").
    // Canceled requests can accompany "SUCCESS"; check "GetLoaderBatchProps" for completed batches.
    // Results and properties are retained only for the last "queuedRequestMaxNum" submitted batches
    Nri(Result)                     (NRI_CALL *GetLoaderBatchResult)        (NriRef(Loader) loader, Nri(LoaderBatch) loaderBatch);
    void                            (NRI_CALL *GetLoaderBatchProps)         (NriRef(Loader) loader, Nri(LoaderBatch) loaderBatch, NriOut NriRef(LoaderBatchProps) loaderBatchProps);

    // Cancels pending requests matching "(cancellationTag & mask) == value". Cancellation is not failure; destinations are undefined
    void                            (NRI_CALL *CancelLoaderRequests)        (NriRef(Loader) loader, uint64_t mask, uint64_t value);
};

NriNamespaceEnd
