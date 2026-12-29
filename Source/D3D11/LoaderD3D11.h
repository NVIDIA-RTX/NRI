// © 2026 NVIDIA Corporation

#pragma once

#if NRI_ENABLE_LOADER_EXTENSION

namespace nri {

constexpr uint32_t LOADER_TILE_GRID_SIZE = 16; // "BC1" tiles are 512 texels wide, i.e. "32" is the maximum
constexpr uint32_t LOADER_TILE_MAX_NUM = LOADER_TILE_GRID_SIZE * LOADER_TILE_GRID_SIZE;

struct LoaderGatherDesc { // see "LoaderTiles.cs.hlsl"
    uint32_t inputOffset;
    uint32_t inputRowPitch;
    uint32_t rowPitch;
    uint32_t rowNum;
};

struct LoaderTileTexture {
    ComPtr<ID3D11Texture2D> texture; // "nullptr" - can't be used, i.e. decompression on the CPU is needed
    DXGI_FORMAT format;
    uint32_t tileWidth;
    uint32_t tileHeight;
};

struct LoaderTileRange { // tiles of different formats never overlap
    ID3D11Texture2D* texture;
    uint32_t tileOffset;
    uint32_t tileNum;
};

struct LoaderTileCopy { // a horizontal run of tiles
    ID3D11Resource* dst;
    ID3D11Texture2D* src;
    D3D11_BOX srcBox;
    uint32_t dstSubresource;
    uint32_t dstX;
    uint32_t dstY;
};

// Data, which doesn't need decompression on the GPU, is copied from host memory. Everything is executed in the immediate context, because emulated command buffers can't record native commands
struct LoaderD3D11 final : public LoaderImpl {
    inline LoaderD3D11(DeviceD3D11& device)
        : LoaderImpl((Device&)device, device.GetCoreInterface())
        , m_DeviceD3D11(device)
        , m_TileTextures(device.GetStdAllocator())
        , m_GatherDescs(device.GetStdAllocator())
        , m_TileRanges(device.GetStdAllocator())
        , m_TileCopies(device.GetStdAllocator()) {
    }

    ~LoaderD3D11();

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

private:
    void Flush() override;
    bool IsStaged(const LoaderRequestDesc& requestDesc) override;
    bool IsDecompressedOnDevice(LoaderDestination dstType, const TextureDesc* textureDesc) const override;
    Result CopyFromHost(const LoaderRequestDesc& requestDesc, const uint8_t* data) override;
    Result CreateDecompression(LoaderDecompressionPath decompressionPath) override;
    Result CreateStaging() override;
    Result Record(LoaderSubmission& submission) override;

    void CopyToTexture(const LoaderRequest& request);
    void CopyTiles();
    Result CreateTileResources();
    LoaderTileTexture GetTileTexture(Format format);

private:
    DeviceD3D11& m_DeviceD3D11;
    ComPtr<ID3D11ComputeShader> m_DecompressShader;
    ComPtr<ID3D11ComputeShader> m_GatherShader;
    ComPtr<ID3D11Buffer> m_ConstantBuffer;
    ComPtr<ID3D11Buffer> m_TilePool;
    Vector<LoaderTileTexture> m_TileTextures; // per format, all use the entire "m_TilePool"
    Vector<LoaderGatherDesc> m_GatherDescs;   // per tile
    Vector<LoaderTileRange> m_TileRanges;
    Vector<LoaderTileCopy> m_TileCopies;
    std::array<Descriptor*, 2> m_TileDescriptors = {};
    Buffer* m_GatherDescBuffer = nullptr;
    Buffer* m_TileBuffer = nullptr;
};

} // namespace nri

#endif
