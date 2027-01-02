// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct HostCopyLayoutD3D12 {
    TextureDataLayoutDesc dataLayout;
    uint64_t slicePitch;
    uint32_t rowSize;
    uint32_t rowNum;
    uint32_t depth;
};

struct DeviceD3D12 final : public DeviceBase {
    inline ID3D12DeviceBest* operator->() const {
        return m_Device;
    }

    inline ID3D12DeviceBest* GetNativeObject() const {
        return m_Device;
    }

    inline IDXGIAdapter* GetAdapter() const {
        return m_Adapter;
    }

    inline const CoreInterface& GetCoreInterface() const {
        return m_iCore;
    }

    inline D3D12MA::Allocator* GetVma() const {
        return m_Vma;
    }

    inline ID3D12Resource* GetZeroBuffer() const {
        return m_ZeroBuffer;
    }

    inline bool IsMemoryZeroInitializationEnabled() const {
        return m_IsMemoryZeroInitializationEnabled;
    }

    inline bool HasPix() const {
        return m_Pix.library != nullptr;
    }

    inline const PixExt& GetPix() const {
        return m_Pix;
    }

#if NRI_ENABLE_LOADER_EXTENSION
    inline IDStorageFactory1* GetDirectStorageFactory() const {
        return m_DirectStorage.factory;
    }

    Result CreateDirectStorageFactory();
    Result DisableFalseDirectStorageErrors();
#endif

    inline uint8_t GetTightAlignmentTier() const {
        return m_TightAlignmentTier;
    }

    inline uint8_t GetVersion() const {
        return m_Version;
    }

    inline bool HasNativeAsyncCommands() const {
        return m_HasNativeAsyncCommands;
    }

    inline bool HasNvExt() const {
#if NRI_ENABLE_NVAPI
        return m_NvExt.available;
#else
        return false;
#endif
    }

    inline bool HasAmdExt() const {
#if NRI_ENABLE_AMDAGS
        return m_AmdExt.context != nullptr;
#else
        return false;
#endif
    }

    inline bool HasAntiLag() const {
#if NRI_ENABLE_ANTILAG
        return m_AntiLag.m_pAntiLagAPI != nullptr;
#else
        return false;
#endif
    }

    inline LatencySleepMode GetLatencySleepMode() const {
        return m_LatencySleepMode;
    }

    inline void SetLatencySleepMode(const LatencySleepMode& latencySleepMode) {
        m_LatencySleepMode = latencySleepMode;
    }

#if NRI_ENABLE_AMDAGS
    inline const AmdExtD3D12& GetAmdExt() const {
        return m_AmdExt;
    }
#endif

#if NRI_ENABLE_ANTILAG
    inline AMD::AntiLag2DX12::Context& GetAntiLag() {
        return m_AntiLag;
    }
#endif

    template <typename Implementation, typename Interface, typename... Args>
    [[nodiscard]] inline Result CreateImplementation(Interface*& entity, Args&&... args) {
        return nri::CreateImplementation(GetAllocationCallbacks(), entity, Allocate<Implementation>(GetAllocationCallbacks(), *this), std::forward<Args>(args)...);
    }

    DeviceD3D12(const CallbackInterface& callbacks, const AllocationCallbacks& allocationCallbacks);
    ~DeviceD3D12();

    void FreeDescriptorHandle(const DescriptorHandle& descriptorHandle);
    void GetResourceDesc(const BufferDesc& bufferDesc, D3D12_RESOURCE_DESC1& desc) const;
    void GetResourceDesc(const TextureDesc& textureDesc, D3D12_RESOURCE_DESC1& desc) const;
    void GetMemoryDesc(MemoryLocation memoryLocation, const D3D12_RESOURCE_DESC1& resourceDesc, MemoryDesc& memoryDesc) const;
    void GetAccelerationStructurePrebuildInfo(const AccelerationStructureDesc& accelerationStructureDesc, D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO& prebuildInfo) const;
    void GetMicromapPrebuildInfo(const MicromapDesc& micromapDesc, D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO& prebuildInfo) const;
    Result Create(const DeviceCreationDesc& deviceCreationDesc, const DeviceCreationD3D12Desc& deviceCreationD3D12Desc);
    Result CreateDefaultDrawSignatures(const PipelineLayoutD3D12& pipelineLayout);
    Result GetDescriptorHandle(D3D12_DESCRIPTOR_HEAP_TYPE type, DescriptorHandle& descriptorHandle);

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    static HRESULT ApplyAgilitySdkPath(const char* agilitySdkPath);
#endif

    D3D12_HEAP_TYPE GetHeapType(MemoryLocation memoryLocation) const;
    DescriptorHandleCPU GetDescriptorHandleCPU(const DescriptorHandle& descriptorHandle);
    ID3D12CommandSignature* GetDrawCommandSignature(const PipelineLayoutD3D12* pipelineLayout, uint32_t stride);
    ID3D12CommandSignature* GetDrawIndexedCommandSignature(const PipelineLayoutD3D12* pipelineLayout, uint32_t stride);
    ID3D12CommandSignature* GetDrawMeshCommandSignature(uint32_t stride);
    ID3D12CommandSignature* GetDispatchRaysCommandSignature() const;
    ID3D12CommandSignature* GetDispatchCommandSignature() const;

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        NRI_SET_D3D_DEBUG_OBJECT_NAME(m_Device, name);
    }

    // DeviceBase

    inline const DeviceDesc& GetDesc() const override {
        return m_Desc;
    }

    void Destruct() override;
    Result ReportDeviceLostInfo(DeviceLostDump& deviceLostDump) override;
    Result FillFunctionTable(CoreInterface& table) const override;
    Result FillFunctionTable(LegacyInterface& table) const override;
    Result FillFunctionTable(DescriptorHeapInterface& table) const override;
    Result FillFunctionTable(HelperInterface& table) const override;
    Result FillFunctionTable(LowLatencyInterface& table) const override;
    Result FillFunctionTable(MeshShaderInterface& table) const override;
    Result FillFunctionTable(SparseInterface& table) const override;
    Result FillFunctionTable(RayTracingInterface& table) const override;
    Result FillFunctionTable(VideoInterface& table) const override;
    Result FillFunctionTable(StreamerInterface& table) const override;
    Result FillFunctionTable(SwapChainInterface& table) const override;
    Result FillFunctionTable(UpscalerInterface& table) const override;
    Result FillFunctionTable(WrapperD3D12Interface& table) const override;

#if NRI_ENABLE_IMGUI_EXTENSION
    Result FillFunctionTable(ImguiInterface& table) const override;
#endif
#if NRI_ENABLE_LOADER_EXTENSION
    Result FillFunctionTable(LoaderInterface& table) const override;
#endif

    // NRI

    Result CreateCommittedBuffer(MemoryLocation memoryLocation, float priority, const BufferDesc& bufferDesc, Buffer*& buffer);
    Result CreateCommittedTexture(MemoryLocation memoryLocation, float priority, const TextureDesc& textureDesc, Texture*& texture);
    Result CreatePlacedBuffer(Memory* memory, uint64_t offset, const BufferDesc& bufferDesc, Buffer*& buffer);
    Result CreatePlacedTexture(Memory* memory, uint64_t offset, const TextureDesc& textureDesc, Texture*& texture);
    Result CreateCommittedAccelerationStructure(MemoryLocation memoryLocation, float priority, const AccelerationStructureDesc& accelerationStructureDesc, AccelerationStructure*& accelerationStructure);
    Result CreateCommittedMicromap(MemoryLocation memoryLocation, float priority, const MicromapDesc& micromapDesc, Micromap*& micromap);
    Result CreatePlacedAccelerationStructure(Memory* memory, uint64_t offset, const AccelerationStructureDesc& accelerationStructureDesc, AccelerationStructure*& accelerationStructure);
    Result CreatePlacedMicromap(Memory* memory, uint64_t offset, const MicromapDesc& micromapDesc, Micromap*& micromap);
    Result GetQueue(QueueType queueType, uint32_t queueIndex, Queue*& queue);
    Result WaitIdle();
    Result UploadHostMemoryToTexture(QueueD3D12& queue, const UploadHostMemoryToTextureDesc* copyDescs, uint32_t copyDescNum);
    Result ReadbackTextureToHostMemory(QueueD3D12& queue, const ReadbackTextureToHostMemoryDesc* copyDescs, uint32_t copyDescNum);
    FormatSupportBits GetFormatSupport(Format format) const;

private:
    void ReportDredAllocationList(const char* listName, const D3D12_DRED_ALLOCATION_NODE1* head) const;
    void ReportDred(ID3D12Device* nativeDevice) const;
    void ReleaseTransferContext(TransferContextD3D12& context);
    void FillDesc(bool disableD3D12EnhancedBarrier);
    void InitializeNvExt(bool disableNVAPIInitialization, bool isImported);
    void InitializeAmdExt(AGSContext* agsContext, bool isImported);
    void InitializeAntiLag();
    void InitializePixExt();
    void InitializeDirectStorageExt();
    Result AcquireTransferContext(QueueD3D12& queue, TransferContextD3D12*& context);
    HRESULT CheckFeatureSupport(D3D12_FEATURE feature, void* data, uint32_t size) const;
    HRESULT CreateVma();
    HostCopyLayoutD3D12 GetHostCopyLayout(const TextureD3D12& texture, const TextureRegionDesc& region, uint64_t& offset) const;
    static std::array<const char*, 2> ConfigureDiagnostics(const DeviceCreationDesc& desc, ID3D12DeviceFactory* factory);
    ComPtr<ID3D12CommandSignature> CreateCommandSignature(D3D12_INDIRECT_ARGUMENT_TYPE type, uint32_t stride, ID3D12RootSignature* rootSignature, uint32_t drawParametersRootConstantIndex, uint32_t drawIndexRootConstantIndex);

private:
    // Extension wrappers must be last among derived members to be destroyed
    PixExt m_Pix = {};

#if NRI_ENABLE_LOADER_EXTENSION
    DirectStorageExt m_DirectStorage;
#endif

#if NRI_ENABLE_NVAPI
    NvExt m_NvExt = {};
#endif

#if NRI_ENABLE_AMDAGS
    AmdExtD3D12 m_AmdExt = {};
#endif

#if NRI_ENABLE_ANTILAG
    AMD::AntiLag2DX12::Context m_AntiLag = {};
#endif

    ComPtr<ID3D12DeviceBest> m_Device;
    ComPtr<IDXGIAdapter> m_Adapter;
    ComPtr<ID3D12CommandSignature> m_DispatchCommandSignature;
    ComPtr<ID3D12CommandSignature> m_DispatchRaysCommandSignature;
    ComPtr<D3D12MA::Allocator> m_Vma;
    ComPtr<ID3D12Resource> m_ZeroBuffer;
    Vector<DescriptorHeapDescD3D12> m_DescriptorHeaps;                                     // m_DescriptorHeapLock
    Vector<Vector<DescriptorHandle>> m_FreeDescriptors;                                    // m_FreeDescriptorLocks
    UnorderedMap<uint64_t, ComPtr<ID3D12CommandSignature>> m_DrawCommandSignatures;        // m_CommandSignatureLock
    UnorderedMap<uint64_t, ComPtr<ID3D12CommandSignature>> m_DrawIndexedCommandSignatures; // m_CommandSignatureLock
    UnorderedMap<uint32_t, ComPtr<ID3D12CommandSignature>> m_DrawMeshCommandSignatures;    // m_CommandSignatureLock
    std::array<Vector<QueueD3D12*>, (size_t)QueueType::MAX_NUM> m_QueueFamilies;
    Vector<TransferContextD3D12*> m_TransferContexts;
    std::array<Lock, D3D12_DESCRIPTOR_HEAP_TYPE_NUM_TYPES> m_FreeDescriptorLocks;
    Lock m_DescriptorHeapLock;
    Lock m_CommandSignatureLock;
    Lock m_TransferContextLock;
    DeviceDesc m_Desc = {};
    CoreInterface m_iCore = {};
    void* m_CallbackHandle = nullptr;
    DWORD m_CallbackCookie = 0;
    bool m_AreDebugMessagesConfigured = false;
    uint8_t m_TightAlignmentTier = 0;
    uint8_t m_Version = 0;
    std::atomic<LatencySleepMode> m_LatencySleepMode = LatencySleepMode{}; // Anti-Lag 2
    bool m_IsWrapped = false;
    bool m_IsAgsDevice = false;
    bool m_IsMemoryZeroInitializationEnabled = false;
    bool m_HasNativeAsyncCommands = false;
};

} // namespace nri
