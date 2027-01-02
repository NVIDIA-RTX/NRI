// © 2021 NVIDIA Corporation

#pragma once

struct ID3D11Device5;
typedef ID3D11Device5 ID3D11DeviceBest;

namespace nri {

struct HostCopyLayoutD3D11 {
    uint32_t mipWidth;
    uint32_t mipHeight;
    uint32_t mipDepth;
    uint32_t width;
    uint32_t height;
    uint32_t depth;
    uint32_t rowSize;
    uint32_t rowNum;
};

struct HostCopyTextureD3D11 {
    TextureD3D11* texture;
    uint64_t size;
    bool isInUse;
};

struct HostCopyReadbackD3D11 {
    TextureD3D11* texture;
    HostCopyLayoutD3D11 layout;
    uint32_t subresource;
    bool useBox;
};

struct SparseMemoryRangeD3D11 {
    uint64_t offset;
    uint64_t size;
};

struct DeviceD3D11 final : public DeviceBase {
    inline ID3D11DeviceBest* operator->() const {
        return m_Device;
    }

    inline ID3D11DeviceBest* GetNativeObject() const {
        return m_Device.GetInterface();
    }

    inline uint8_t GetVersion() const {
        return m_Version;
    }

    inline IDXGIAdapter* GetAdapter() const {
        return m_Adapter;
    }

    inline ID3D11DeviceContextBest* GetImmediateContext() {
        return m_ImmediateContext;
    }

    inline ID3D11Buffer* GetZeroBuffer() const {
        return m_ZeroBuffer;
    }

    inline ID3D11Buffer* GetSparseTilePool() const {
        return m_SparseTilePool;
    }

    inline uint8_t GetImmediateContextVersion() {
        return m_ImmediateContextVersion;
    }

    inline const CoreInterface& GetCoreInterface() const {
        return m_iCore;
    }

    inline bool IsDeferredContextEmulated() const {
        return m_IsDeferredContextEmulated;
    }

    inline void EnterCriticalSection() {
        if (m_Multithread)
            m_Multithread->Enter();
        else
            ::EnterCriticalSection(&m_CriticalSection);
    }

    inline void LeaveCriticalSection() {
        if (m_Multithread)
            m_Multithread->Leave();
        else
            ::LeaveCriticalSection(&m_CriticalSection);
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
    inline const AmdExtD3D11& GetAmdExt() const {
        return m_AmdExt;
    }
#endif

#if NRI_ENABLE_ANTILAG
    inline AMD::AntiLag2DX11::Context& GetAntiLag() {
        return m_AntiLag;
    }
#endif

    template <typename Implementation, typename Interface, typename... Args>
    [[nodiscard]] inline Result CreateImplementation(Interface*& entity, Args&&... args) {
        return nri::CreateImplementation(GetAllocationCallbacks(), entity, Allocate<Implementation>(GetAllocationCallbacks(), *this), std::forward<Args>(args)...);
    }

    DeviceD3D11(const CallbackInterface& callbacks, const AllocationCallbacks& allocationCallbacks);
    ~DeviceD3D11();

    void GetMemoryDesc(const BufferDesc& bufferDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) const;
    void GetMemoryDesc(const TextureDesc& textureDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) const;
    Result Create(const DeviceCreationDesc& desc, const DeviceCreationD3D11Desc& descD3D11);

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        NRI_SET_D3D_DEBUG_OBJECT_NAME(m_Device, name);
        NRI_SET_D3D_DEBUG_OBJECT_NAME(m_ImmediateContext, name);
    }

    // DeviceBase

    inline const DeviceDesc& GetDesc() const override {
        return m_Desc;
    }

    void Destruct() override;
    Result FillFunctionTable(CoreInterface& table) const override;
    Result FillFunctionTable(LegacyInterface& table) const override;
    Result FillFunctionTable(HelperInterface& table) const override;
    Result FillFunctionTable(LowLatencyInterface& table) const override;
    Result FillFunctionTable(SparseInterface& table) const override;
    Result FillFunctionTable(StreamerInterface& table) const override;
    Result FillFunctionTable(SwapChainInterface& table) const override;
    Result FillFunctionTable(UpscalerInterface& table) const override;
    Result FillFunctionTable(WrapperD3D11Interface& table) const override;

#if NRI_ENABLE_IMGUI_EXTENSION
    Result FillFunctionTable(ImguiInterface& table) const override;
#endif
#if NRI_ENABLE_LOADER_EXTENSION
    Result FillFunctionTable(LoaderInterface& table) const override;
#endif

    // NRI

    void BeginUAVOverlap(); // on the immediate context
    void EndUAVOverlap();
    void FreeSparseMemory(uint64_t offset, uint64_t size);
    Result CreateCommittedBuffer(MemoryLocation memoryLocation, float priority, const BufferDesc& bufferDesc, Buffer*& buffer);
    Result CreateCommittedTexture(MemoryLocation memoryLocation, float priority, const TextureDesc& textureDesc, Texture*& texture);
    Result CreatePlacedBuffer(Memory* memory, uint64_t offset, const BufferDesc& bufferDesc, Buffer*& buffer);
    Result CreatePlacedTexture(Memory* memory, uint64_t offset, const TextureDesc& textureDesc, Texture*& texture);
    Result GetQueue(QueueType queueType, uint32_t queueIndex, Queue*& queue);
    Result WaitIdle();
    Result UploadHostMemoryToTexture(QueueD3D11& queue, const UploadHostMemoryToTextureDesc* copyDescs, uint32_t copyDescNum);
    Result ReadbackTextureToHostMemory(QueueD3D11& queue, const ReadbackTextureToHostMemoryDesc* copyDescs, uint32_t copyDescNum);
    Result AllocateSparseMemory(uint64_t size, uint64_t& offset);
    FormatSupportBits GetFormatSupport(Format format) const;

private:
    void ReleaseHostCopyTexture(TextureD3D11& hostCopyTexture);
    void FillDesc();
    void InitializeNvExt(bool disableNVAPIInitialization, bool isImported);
    void InitializeAmdExt(AGSContext* agsContext, bool isImported);
    void InitializeAntiLag();
    Result AcquireHostCopyTexture(const TextureD3D11& texture, uint32_t width, uint32_t height, uint32_t depth, TextureD3D11*& hostCopyTexture, uint32_t& hostCopySubresource);

private:
    // Extension wrappers must be last among derived members to be destroyed
#if NRI_ENABLE_NVAPI
    NvExt m_NvExt = {};
#endif

#if NRI_ENABLE_AMDAGS
    AmdExtD3D11 m_AmdExt = {};
#endif

#if NRI_ENABLE_ANTILAG
    AMD::AntiLag2DX11::Context m_AntiLag = {};
#endif

    ComPtr<ID3D11DeviceBest> m_Device;
    ComPtr<IDXGIAdapter> m_Adapter;
    ComPtr<ID3D11DeviceContextBest> m_ImmediateContext;
    ComPtr<ID3D11Multithread> m_Multithread;
    ComPtr<ID3D11Buffer> m_ZeroBuffer;
    ComPtr<ID3D11Buffer> m_SparseTilePool;
    Vector<SparseMemoryRangeD3D11> m_FreeSparseRanges;
    uint64_t m_SparseTilePoolSize = 0;
    Vector<HostCopyTextureD3D11> m_HostCopyTextures;
    uint64_t m_HostCopyTextureCacheSize = 0;
    std::array<Vector<QueueD3D11*>, (size_t)QueueType::MAX_NUM> m_QueueFamilies;
    DeviceDesc m_Desc = {};
    CoreInterface m_iCore = {};
    CRITICAL_SECTION m_CriticalSection = {};
    uint8_t m_Version = 0;
    uint8_t m_ImmediateContextVersion = 0;
    std::atomic<LatencySleepMode> m_LatencySleepMode = LatencySleepMode{}; // Anti-Lag 2
    bool m_IsWrapped = false;
    bool m_IsDeferredContextEmulated = false;
    bool m_IsCriticalSectionInitialized = false;
};

} // namespace nri
