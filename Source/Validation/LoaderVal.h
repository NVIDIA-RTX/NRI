// © 2026 NVIDIA Corporation

#pragma once

#if NRI_ENABLE_LOADER_EXTENSION

namespace nri {

struct LoaderFileVal final : public ObjectVal {
    inline LoaderFile* GetImpl() const {
        return (LoaderFile*)m_Impl;
    }

    inline uint64_t GetSize() const {
        return m_Size;
    }

    inline LoaderFileVal(DeviceVal& device, LoaderFile* loaderFile)
        : ObjectVal(device, loaderFile) {
        m_Size = device.GetLoaderInterfaceImpl().GetLoaderFileSize(*loaderFile);
    }

private:
    uint64_t m_Size = 0;
};

struct LoaderVal final : public ObjectVal {
    inline Loader* GetImpl() const {
        return (Loader*)m_Impl;
    }

    inline LoaderVal(DeviceVal& device, Loader* loader, const LoaderDesc& loaderDesc)
        : ObjectVal(device, loader)
        , m_Desc(loaderDesc) {
        device.GetLoaderInterfaceImpl().GetLoaderProps(*loader, m_Props);
    }

    // NRI

    void Cancel(uint64_t mask, uint64_t value);
    void GetProps(LoaderProps& loaderProps) const;
    void GetBatchProps(LoaderBatch loaderBatch, LoaderBatchProps& loaderBatchProps) const;
    bool DecompressRequest();
    Result Update();
    Result SubmitBatch(const LoaderBatchDesc& loaderBatchDesc, LoaderBatch& loaderBatch);
    Result GetBatchResult(LoaderBatch loaderBatch);
    LoaderDecompressionPath GetDecompressionPath(LoaderCompression compression, LoaderDestination dstType, const TextureDesc* textureDesc) const;

private:
    Result ConvertRequest(const LoaderRequestDesc& requestDesc, uint32_t i, LoaderRequestDesc& requestDescImpl) const;
    Result ValidateTextureDestination(const LoaderRequestDesc& requestDesc, uint32_t i, uint32_t dataSize) const;

private:
    LoaderDesc m_Desc = {}; // .natvis
    LoaderProps m_Props = {};
    LoaderBatch m_LastBatch = 0;
};

} // namespace nri

#endif
