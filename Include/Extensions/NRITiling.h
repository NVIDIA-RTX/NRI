// © 2026 NVIDIA Corporation

// Goal: tiled resources (aka reserved or sparse), created without memory, whose tiles are bound to "Memory" on a queue
// https://learn.microsoft.com/en-us/windows/win32/direct3d12/volume-tiled-resources
// https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12commandqueue-updatetilemappings
// https://docs.vulkan.org/spec/latest/chapters/sparsemem.html

#pragma once

#define NRI_TILING_H 1

NriNamespaceBegin

static const uint32_t NriConstant(TILE_SIZE) = 65536; // bytes of memory in a tile

// Tiled resources:
// - created by "CreateBuffer" / "CreateTexture" with "BufferUsageBits::TILED" / "TextureUsageBits::TILED", never bound to memory as a whole,
//   or wrapped (D3D12: "reserved = true", see "NRIWrapperD3D12.h"; VK: created with sparse binding, residency and aliasing, see "NRIWrapperVK.h")
// - textures: "TEXTURE_2D" with "FormatSupportBits::TILED" (arrays with packed mips require "tiers.tiledResources >= 4"),
//   or "TEXTURE_3D" with "FormatSupportBits::TILED_3D" (no attachment usage); "sampleNum = 1", a color format
// - memory for tiles: "AllocateMemory" with the "type" of "GetBufferMemoryDesc" / "GetTextureMemoryDesc" in "MemoryLocation::DEVICE" ("size" there is the whole resource),
//   one "Memory" can hold tiles of many resources ("tiers.memory = 0": of one category only, i.e. buffers, attachments or other textures),
//   "vma.enable" requires "vma.alignment" to be a multiple of "TILE_SIZE"; "Memory" must outlive the GPU use of tiles bound to it
// - a tile newly bound to memory holds undefined data, as a placed resource: initialize it by a copy or a clear of its region
//   (attachments: "CmdClearAttachments" with rects; a barrier from "Layout::UNDEFINED" discards the whole subresource, i.e. only if all its tiles are new)
// - a tile not bound to memory: reads return undefined values and writes don't affect other memory ("tiers.tiledResources >= 2": reads return 0, writes are discarded)

NriStruct(TextureTilingDesc) {
    Nri(Dim_t) tileWidth;       // in texels (may be 0 if all mips are packed)
    Nri(Dim_t) tileHeight;      // in texels (may be 0 if all mips are packed)
    Nri(Dim_t) tileDepth;       // in texels (may be 0 if all mips are packed)
    Nri(Dim_t) standardMipNum;  // mips "[0; standardMipNum)" are bound by regions, tile by tile
    Nri(Dim_t) packedMipNum;    // mips "[standardMipNum; mipNum)" of a layer are packed into "packedTileNum" tiles, bound together
    uint32_t packedTileNum;     // per layer
};

NriStruct(BufferTileBindingDesc) {
    NriPtr(Buffer) buffer;
    uint64_t offset;                    // a multiple of "TILE_SIZE"
    uint64_t size;                      // a multiple of "TILE_SIZE", or up to the end of the buffer (the last tile is bound whole), can be "WHOLE_SIZE"
    NriOptional NriPtr(Memory) memory;  // NULL unbinds
    uint64_t memoryOffset;              // a multiple of "TILE_SIZE"; the tiles take consecutive tiles of memory
    NriOptional bool singleMemoryTile;  // all tiles take the one tile of memory at "memoryOffset" (not for packed mips in more than 1 tile)
};

NriStruct(TextureTileBindingDesc) {
    NriPtr(Texture) texture;
    Nri(TextureRegionDesc) region;      // in texels of the layer "layerOffset", a multiple of the tile size or up to the edge of the mip; a packed mip binds all packed mips of the layer ("x", "y", "z" and sizes are ignored)
    NriOptional NriPtr(Memory) memory;  // NULL unbinds
    uint64_t memoryOffset;              // a multiple of "TILE_SIZE"; the tiles take consecutive tiles of memory (a region: in "x", "y", "z" order)
    NriOptional bool singleMemoryTile;  // all tiles take the one tile of memory at "memoryOffset" (not for packed mips in more than 1 tile)
};

NriStruct(BindTilesDesc) {
    const NriPtr(FenceSubmitDesc) waitFences; // "stages" are ignored
    uint32_t waitFenceNum;
    const NriPtr(BufferTileBindingDesc) buffers;
    uint32_t bufferNum;
    const NriPtr(TextureTileBindingDesc) textures;
    uint32_t textureNum;
    const NriPtr(FenceSubmitDesc) signalFences; // "stages" are ignored
    uint32_t signalFenceNum;
};

// Available if "nriGetInterface" succeeds (requires "tiers.tiledResources != 0")
// Threadsafe: "GetTextureTiling" - yes, "QueueBindTiles" - no (as "QueueSubmit")
NriStruct(TilingInterface) {
    void        (NRI_CALL *GetTextureTiling)    (const NriRef(Texture) texture, NriOut NriRef(TextureTilingDesc) textureTilingDesc);

    // Binds tiles on a "GRAPHICS" queue ("COMPUTE" / "COPY": see "features.bindTilesOnCompute" / "features.bindTilesOnCopy"):
    // - ordered with other work only by "waitFences" and "signalFences" (VK: not ordered with "QueueSubmit" on the same queue), i.e. work using
    //   the new tiles must wait for a signal fence, and the binding must wait for work still using the old ones
    // - a tile must not be bound more than once in one call
    // - D3D12: consecutive bindings of the same resource to the same memory go into one "UpdateTileMappings" call (group them, each call has a fixed cost)
    Nri(Result) (NRI_CALL *QueueBindTiles)      (NriRef(Queue) queue, const NriRef(BindTilesDesc) bindTilesDesc);
};

NriNamespaceEnd
