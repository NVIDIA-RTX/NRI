// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

constexpr uint32_t LOADER_ROW_ALIGNMENT = 256;       // "TEXTURE_REGION" and "TEXTURE_MIPS"
constexpr uint32_t LOADER_PLACEMENT_ALIGNMENT = 512; // same as above, and for all allocations from the staging buffer

struct LoaderTextureCopy {
    TextureRegionDesc region; // without "WHOLE_SIZE"
    TextureDataLayoutDesc dataLayout;
};

// Depth-stencil, video and RGB32 formats are not supported
static inline bool IsLoaderFormatSupported(Format format) {
    const FormatProps& formatProps = GetFormatProps(format);

    return !formatProps.isDepth && !formatProps.isStencil && (formatProps.blockWidth == 1 || formatProps.isCompressed) && formatProps.stride != 12;
}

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

        uint64_t slicePitch = uint64_t(copy.dataLayout.rowPitch) * rowNum;
        if (slicePitch > UINT32_MAX)
            return 0;

        copy.dataLayout.slicePitch = (uint32_t)slicePitch;

        func(copy);

        // The last row is not padded
        size = copy.dataLayout.offset + slicePitch * copy.region.depth - copy.dataLayout.rowPitch + rowSize;
    }

    return size;
}

} // namespace nri
