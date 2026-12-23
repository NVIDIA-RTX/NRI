// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct HostCopyLayoutWGPU {
    uint64_t offset;
    uint64_t slicePitch;
    uint32_t rowPitch;
    uint32_t rowSize;
    uint32_t rowNum;
    uint32_t width;
    uint32_t height;
    uint32_t depth;
};

struct HostCopyContextWGPU {
    BufferWGPU* readbackBuffer = nullptr;
    bool isInUse = false;
};

struct DeviceWGPU final : public DeviceBase {
    inline operator WGPUDevice() const {
        return m_Device;
    }

    inline WGPUInstance GetInstance() const {
        return m_Instance;
    }

    inline WGPUAdapter GetAdapter() const {
        return m_Adapter;
    }

    inline WGPUQueue GetQueue() const {
        return m_Queue;
    }

    inline const CoreInterface& GetCoreInterface() const {
        return m_iCore;
    }

    inline const VKBindingOffsets& GetBindingOffsets() const {
        return m_BindingOffsets;
    }

    inline bool IsTimestampQueryInsidePassesSupported() const {
        return m_IsTimestampQueryInsidePassesSupported;
    }

    inline WGPUSubmissionIndex GetCompletedSubmissionIndex() const {
        return m_CompletedSubmissionIndex.load(std::memory_order_acquire);
    }

    template <typename Implementation, typename Interface, typename... Args>
    [[nodiscard]] inline Result CreateImplementation(Interface*& entity, Args&&... args) {
        return nri::CreateImplementation(GetAllocationCallbacks(), entity, Allocate<Implementation>(GetAllocationCallbacks(), *this), std::forward<Args>(args)...);
    }

    DeviceWGPU(const CallbackInterface& callbacks, const AllocationCallbacks& allocationCallbacks);
    ~DeviceWGPU();

    void CompleteSubmission(WGPUSubmissionIndex submissionIndex);
    void WriteBuffer(WGPUBuffer buffer, uint64_t offset, const void* data, size_t size);
    Result Create(const DeviceCreationDesc& deviceCreationDesc);
    Result ReadBufferWords(WGPUBuffer buffer, const uint64_t* offsets, uint32_t wordNum, uint8_t* data);

    // DeviceBase

    inline const DeviceDesc& GetDesc() const override {
        return m_Desc;
    }

    void Destruct() override;
    Result FillFunctionTable(CoreInterface& table) const override;
    Result FillFunctionTable(LegacyInterface& table) const override;
    Result FillFunctionTable(HelperInterface& table) const override;
    Result FillFunctionTable(LowLatencyInterface& table) const override;
    Result FillFunctionTable(MeshShaderInterface& table) const override;
    Result FillFunctionTable(RayTracingInterface& table) const override;
    Result FillFunctionTable(StreamerInterface& table) const override;
    Result FillFunctionTable(SwapChainInterface& table) const override;
    Result FillFunctionTable(UpscalerInterface& table) const override;

#if NRI_ENABLE_IMGUI_EXTENSION
    Result FillFunctionTable(ImguiInterface& table) const override;
#endif
#if NRI_ENABLE_LOADER_EXTENSION
    Result FillFunctionTable(LoaderInterface& table) const override;
#endif

    // NRI

    Result GetQueue(QueueType queueType, uint32_t queueIndex, Queue*& queue);
    Result WaitIdle();
    Result UploadHostMemoryToTexture(const UploadHostMemoryToTextureDesc* copyDescs, uint32_t copyDescNum);
    Result ReadbackTextureToHostMemory(const ReadbackTextureToHostMemoryDesc* copyDescs, uint32_t copyDescNum);
    FormatSupportBits GetFormatSupport(Format format) const;

private:
    void ReleaseHostCopyContext(HostCopyContextWGPU& context);
    void FillDesc(const AdapterDesc& adapterDesc);
    Result AcquireHostCopyContext(HostCopyContextWGPU*& context);
    Result EnsureReadbackBuffer(HostCopyContextWGPU& context, uint64_t size);
    Result CreateInstanceAndDevice(const DeviceCreationDesc& deviceCreationDesc);
    HostCopyLayoutWGPU GetHostCopyLayout(const TextureWGPU& texture, const TextureRegionDesc& region, uint64_t& offset, bool alignForBufferCopy) const;

private:
    friend struct QueueWGPU;

private:
    std::array<Vector<QueueWGPU*>, (size_t)QueueType::MAX_NUM> m_QueueFamilies;
    Vector<HostCopyContextWGPU*> m_HostCopyContexts;
    DeviceDesc m_Desc = {};
    CoreInterface m_iCore = {};
    std::atomic<WGPUSubmissionIndex> m_CompletedSubmissionIndex = 0;
    Lock m_QueueLock;
    Lock m_HostCopyContextLock;
    VKBindingOffsets m_BindingOffsets = {};
    WGPUInstance m_Instance = nullptr;
    WGPUAdapter m_Adapter = nullptr;
    WGPUDevice m_Device = nullptr;
    WGPUQueue m_Queue = nullptr;
    bool m_IsTimestampQueryInsidePassesSupported = false;
    bool m_IsSubgroupsSupported = false;
};

} // namespace nri
