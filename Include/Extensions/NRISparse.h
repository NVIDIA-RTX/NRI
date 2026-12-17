// © 2026 NVIDIA Corporation

/*
Goal: sparse resources whose memory is bound in tiles on a queue.

Specs:
- https://learn.microsoft.com/en-us/windows/win32/direct3d12/volume-tiled-resources
- https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12commandqueue-updatetilemappings
- https://docs.vulkan.org/spec/latest/chapters/sparsemem.html

Usage:
- create sparse resources with "CreateSparseBuffer" / "CreateSparseTexture"; the internal "SPARSE" usage bit is added automatically
- bind their tiles with "QueueBindSparseMemory"; never bind the whole resource with "BindBufferMemory" / "BindTextureMemory"
- query tile memory requirements with "GetSparseBufferMemoryDesc" / "GetSparseTextureMemoryDesc"; the queries use "MemoryLocation::DEVICE" and return the size of the whole resource
- one "Memory" can back tiles of many resources. If "tiers.memory = 0", those resources must belong to one category: buffers, attachments or other textures
- D3D11: sparse buffers cannot have vertex, index or constant buffer usage
- when "vma.enable = true", "vma.alignment" must be a multiple of "SPARSE_TILE_SIZE"
- newly bound tiles have undefined contents, as with placed resources. Initialize them with a copy or a clear of the bound region
- for attachments, use "CmdClearAttachments" with rects. A barrier from "Layout::UNDEFINED" discards the whole subresource; use it only if all its tiles are new
- access to unbound tiles is undefined at tier 1; reads return 0 and writes are discarded at tier 2+

To use an externally created resource as sparse in NRI:
- D3D12: create it with "CreateReservedResource*" and set "reserved = true" in the wrapper descriptor (see "NRIWrapperD3D12.h")
- VK: enable sparse binding, residency and aliasing when creating it, and pass the creation flags in "vkBufferCreateFlags" / "vkImageCreateFlags" of the wrapper descriptor (see "NRIWrapperVK.h")
- D3D11: create it with "D3D11_RESOURCE_MISC_TILED"; unbind mappings from external tile pools before binding NRI memory (see "NRIWrapperD3D11.h")

Sparse textures require a color format and "sampleNum = 1":
- "TEXTURE_2D" requires "FormatSupportBits::SPARSE"; arrays with packed mips also require "tiers.sparseResources >= 4"
- "TEXTURE_3D" requires "FormatSupportBits::SPARSE_3D" and cannot have attachment usage
*/

#pragma once

#define NRI_SPARSE_H 1

NriNamespaceBegin

static const uint32_t NriConstant(SPARSE_TILE_SIZE) = 65536; // bytes per tile

NriStruct(TextureSparseDesc) {
    Nri(Dim_t) tileWidth;               // in texels (may be 0 if all mips are packed)
    Nri(Dim_t) tileHeight;              // in texels (may be 0 if all mips are packed)
    Nri(Dim_t) tileDepth;               // in texels (may be 0 if all mips are packed)
    Nri(Dim_t) standardMipNum;          // mips "[0; standardMipNum)" are bound tile by tile
    Nri(Dim_t) packedMipNum;            // mips "[standardMipNum; mipNum)" of each layer share "packedTileNum" tiles and must be bound together
    uint32_t packedTileNum;             // per layer
};

NriStruct(BindSparseBufferMemoryDesc) {
    NriPtr(Buffer) buffer;
    uint64_t offset;                    // in the buffer, a multiple of "SPARSE_TILE_SIZE"
    uint64_t size;                      // a multiple of "SPARSE_TILE_SIZE" or the remaining bytes in the buffer; can be "WHOLE_SIZE" (the last tile is always bound whole)
    NriOptional NriPtr(Memory) memory;  // "NULL" unbinds
    uint64_t memoryOffset;              // a multiple of "SPARSE_TILE_SIZE"; tiles use consecutive memory tiles starting here
    NriOptional bool singleMemoryTile;  // bind every tile to the same memory tile at "memoryOffset"
};

NriStruct(BindSparseTextureMemoryDesc) {
    NriPtr(Texture) texture;
    Nri(TextureRegionDesc) region;      // in texels within the selected mip and array layer; starts at a tile boundary and ends at a tile boundary or mip edge. A packed mip binds all packed mips of that layer; "x", "y", "z" and sizes are ignored
    NriOptional NriPtr(Memory) memory;  // "NULL" unbinds
    uint64_t memoryOffset;              // a multiple of "SPARSE_TILE_SIZE"; tiles use consecutive memory tiles in "x", then "y", then "z" order
    NriOptional bool singleMemoryTile;  // bind every tile to the same memory tile at "memoryOffset"; packed mips must fit in one tile
};

NriStruct(BindSparseMemoryDesc) {
    const NriPtr(FenceSubmitDesc) waitFences;   // "stages" are ignored
    uint32_t waitFenceNum;
    const NriPtr(BindSparseBufferMemoryDesc) buffers;
    uint32_t bufferNum;
    const NriPtr(BindSparseTextureMemoryDesc) textures;
    uint32_t textureNum;
    const NriPtr(FenceSubmitDesc) signalFences; // "stages" are ignored
    uint32_t signalFenceNum;
};

// Requires "tiers.sparseResources != 0"
// Threadsafe: yes, except "QueueBindSparseMemory" - no (as with "QueueSubmit")
NriStruct(SparseInterface) {
    // Create
    Nri(Result)     (NRI_CALL *CreateSparseBuffer)          (NriRef(Device) device, const NriRef(BufferDesc) bufferDesc, NriOut NriRef(Buffer*) buffer);
    Nri(Result)     (NRI_CALL *CreateSparseTexture)         (NriRef(Device) device, const NriRef(TextureDesc) textureDesc, NriOut NriRef(Texture*) texture);

    // Get memory requirements for sparse resources in "DEVICE" memory
    void            (NRI_CALL *GetSparseBufferMemoryDesc)   (const NriRef(Buffer) buffer, NriOut NriRef(MemoryDesc) memoryDesc);
    void            (NRI_CALL *GetSparseTextureMemoryDesc)  (const NriRef(Texture) texture, NriOut NriRef(MemoryDesc) memoryDesc);

    void            (NRI_CALL *GetTextureSparseDesc)        (const NriRef(Texture) texture, NriOut NriRef(TextureSparseDesc) textureSparseDesc);

    // Bind tiles on a "GRAPHICS" queue; "COMPUTE" / "COPY" support is reported by "features.sparseBindingOnCompute" / "features.sparseBindingOnCopy". Bind each tile at most once per call.
    // Use "waitFences" to finish work using the old mappings, and make work using the new mappings wait for "signalFences".
    // VK: "QueueSubmit" on the same queue does not order these bindings; fences are still required.
    // D3D12: group consecutive bindings of the same resource to the same memory to reduce costly "UpdateTileMappings" calls
    Nri(Result)     (NRI_CALL *QueueBindSparseMemory)       (NriRef(Queue) queue, const NriRef(BindSparseMemoryDesc) bindSparseMemoryDesc);
};

NriNamespaceEnd
