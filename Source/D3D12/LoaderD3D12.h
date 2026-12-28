// © 2026 NVIDIA Corporation

#pragma once

#if NRI_ENABLE_LOADER_EXTENSION

namespace nri {

struct LoaderFileD3D12 final : public DebugNameBase {
    inline DeviceD3D12& GetDevice() const {
        return m_Device;
    }

    inline IDStorageFile* GetFile() const {
        return m_File;
    }

    inline uint64_t GetSize() const {
        return m_Size;
    }

    inline LoaderFileD3D12(DeviceD3D12& device)
        : m_Device(device) {
    }

    Result Create(const char* path);

private:
    DeviceD3D12& m_Device;
    ComPtr<IDStorageFile> m_File;
    uint64_t m_Size = 0;
};

struct LoaderRequestD3D12 {
    uint64_t srcOffset;
    uint64_t cancellationTag;
    LoaderBatch batch;
    uint32_t srcSize;
    bool isCanceled;
};

struct LoaderBatchStateD3D12 {
    uint64_t requestEnd;
    LoaderBatchProps props;
};

struct LoaderD3D12 final : public DebugNameBase {
    inline DeviceD3D12& GetDevice() const {
        return m_Device;
    }

    inline LoaderD3D12(DeviceD3D12& device)
        : m_Device(device)
        , m_Requests(device.GetStdAllocator())
        , m_Batches(device.GetStdAllocator())
        , m_Decoder((Device&)device) {
    }

    ~LoaderD3D12();

    Result Create(const LoaderDesc& loaderDesc);

    // NRI

    void Cancel(uint64_t mask, uint64_t value);
    void GetProps(LoaderProps& loaderProps) const;
    void GetBatchProps(LoaderBatch loaderBatch, LoaderBatchProps& loaderBatchProps) const;
    bool DecompressRequest();
    Result Update();
    Result SubmitBatch(const LoaderBatchDesc& loaderBatchDesc, LoaderBatch& loaderBatch);
    Result GetBatchResult(LoaderBatch loaderBatch);
    LoaderDecompressionPath GetDecompressionPath(LoaderCompression compression, LoaderDestination dstType) const;

private:
    void FillRequest(const LoaderRequestDesc& requestDesc, DSTORAGE_REQUEST& request) const;
    Result CompleteRequests();

private:
    DeviceD3D12& m_Device;
    ComPtr<IDStorageQueue3> m_Queue;
    ComPtr<IDStorageStatusArray> m_StatusArray;                         // a status per request, because a status shared by several requests can't separate failures from cancellation
    ComPtr<IDStorageCustomDecompressionQueue1> m_CustomDecompressionQueue; // for "LoaderDecompression::CPU"
    Vector<LoaderRequestD3D12> m_Requests;                              // ring
    Vector<LoaderBatchStateD3D12> m_Batches;                            // ring
    LoaderDecoder m_Decoder;
    LoaderProps m_Props = {};
    uint64_t m_BatchNum = 0;
    uint64_t m_SubmittedRequestNum = 0;
    uint64_t m_CompletedRequestNum = 0;
    LoaderSource m_Source = LoaderSource::FILE;
    LoaderDecompressionPath m_DecompressionPath = LoaderDecompressionPath::CPU;
    bool m_IsCustomDecompression = false;
    bool m_IsManualDecompression = false;
};

} // namespace nri

#endif
