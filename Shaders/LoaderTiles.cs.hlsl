// © 2026 NVIDIA Corporation

#include "NRI.hlsl"

/*
D3D11 only: there are no buffer to texture copies, except "CopyTiles", which needs tightly packed 64 KB tiles.
Gathers rows of decompressed textures into such tiles, a thread group per tile.
*/

#define THREAD_NUM          64
#define TILE_SIZE           65536
#define TILE_DESC_SIZE      16

struct TileDesc {
    uint32_t inputOffset; // of the first row
    uint32_t inputRowPitch;
    uint32_t rowPitch; // in the tile
    uint32_t rowNum;
};

NRI_RESOURCE(RWByteAddressBuffer, g_TileDescs, u, 0, 0); // read-only
NRI_RESOURCE(RWByteAddressBuffer, g_Input, u, 1, 0); // read-only
NRI_RESOURCE(RWByteAddressBuffer, g_Output, u, 2, 0);

[numthreads(THREAD_NUM, 1, 1)]
void main(uint3 groupID : SV_GroupID, uint32_t threadIndex : SV_GroupIndex) {
    uint4 desc = g_TileDescs.Load4(groupID.x * TILE_DESC_SIZE);

    TileDesc tile;
    tile.inputOffset = desc.x;
    tile.inputRowPitch = desc.y;
    tile.rowPitch = desc.z;
    tile.rowNum = desc.w;

    uint32_t size = tile.rowPitch * tile.rowNum;

    [loop]
    for (uint32_t offset = threadIndex * 16; offset < size; offset += THREAD_NUM * 16) {
        uint32_t row = offset / tile.rowPitch;
        uint32_t inputOffset = tile.inputOffset + row * tile.inputRowPitch + offset % tile.rowPitch;

        g_Output.Store4(groupID.x * TILE_SIZE + offset, g_Input.Load4(inputOffset));
    }
}
