// © 2026 NVIDIA Corporation

#pragma once

#if NRI_ENABLE_LOADER_EXTENSION

namespace nri {

struct LoaderVK final : public LoaderImpl {
    inline LoaderVK(DeviceVK& device)
        : LoaderImpl((Device&)device, device.GetCoreInterface())
        , m_DeviceVK(device)
        , m_Regions(device.GetStdAllocator()) {
    }

    ~LoaderVK();

    // DebugNameBase

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

private:
    void CmdCopyToTexture(CommandBuffer& commandBuffer, const LoaderRequestDesc& requestDesc, const Buffer& srcBuffer, uint64_t srcOffset) override;
    Result CmdDecompress(CommandBuffer& commandBuffer) override;
    void CmdEnd(CommandBuffer& commandBuffer) override;
    Result CreateDecompression(LoaderDecompressionPath decompressionPath) override;

private:
    DeviceVK& m_DeviceVK;
    Vector<VkBufferImageCopy2> m_Regions;
    Buffer* m_DecompressionRegionBuffer = nullptr;
};

} // namespace nri

#endif
