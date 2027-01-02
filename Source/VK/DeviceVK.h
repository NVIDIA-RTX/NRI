// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct RenderPassAttachmentDesc {
    inline bool operator==(const RenderPassAttachmentDesc& other) const {
        return format == other.format
            && sampleNum == other.sampleNum
            && loadOp == other.loadOp
            && storeOp == other.storeOp
            && stencilLoadOp == other.stencilLoadOp
            && stencilStoreOp == other.stencilStoreOp
            && layout == other.layout;
    }

    VkFormat format = VK_FORMAT_UNDEFINED;
    VkSampleCountFlagBits sampleNum = VK_SAMPLE_COUNT_1_BIT;
    VkAttachmentLoadOp loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    VkAttachmentStoreOp storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    VkAttachmentLoadOp stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    VkAttachmentStoreOp stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

struct RenderPassDesc {
    inline bool operator==(const RenderPassDesc& other) const {
        return viewMask == other.viewMask
            && hasDepth == other.hasDepth
            && hasStencil == other.hasStencil
            && hasDepthResolve == other.hasDepthResolve
            && hasStencilResolve == other.hasStencilResolve
            && hasShadingRate == other.hasShadingRate
            && depthResolveMode == other.depthResolveMode
            && stencilResolveMode == other.stencilResolveMode
            && colors == other.colors
            && colorResolves == other.colorResolves
            && inputAttachmentIndices == other.inputAttachmentIndices
            && depth == other.depth
            && stencil == other.stencil
            && depthResolve == other.depthResolve
            && stencilResolve == other.stencilResolve
            && shadingRate == other.shadingRate;
    }

    inline RenderPassDesc(const StdAllocator<uint8_t>& allocator)
        : colors(allocator)
        , colorResolves(allocator)
        , inputAttachmentIndices(allocator) {
    }

    Vector<RenderPassAttachmentDesc> colors;
    Vector<RenderPassAttachmentDesc> colorResolves;
    Vector<uint32_t> inputAttachmentIndices;
    RenderPassAttachmentDesc depth = {};
    RenderPassAttachmentDesc stencil = {};
    RenderPassAttachmentDesc depthResolve = {};
    RenderPassAttachmentDesc stencilResolve = {};
    RenderPassAttachmentDesc shadingRate = {};
    VkResolveModeFlagBits depthResolveMode = VK_RESOLVE_MODE_NONE;
    VkResolveModeFlagBits stencilResolveMode = VK_RESOLVE_MODE_NONE;
    uint32_t viewMask = 0;
    bool hasDepth = false;
    bool hasStencil = false;
    bool hasDepthResolve = false;
    bool hasStencilResolve = false;
    bool hasShadingRate = false;
};

struct FramebufferDesc {
    inline bool operator==(const FramebufferDesc& other) const {
        return renderPass == other.renderPass && width == other.width && height == other.height && layerNum == other.layerNum && attachments == other.attachments;
    }

    inline FramebufferDesc(const StdAllocator<uint8_t>& allocator)
        : attachments(allocator) {
    }

    Vector<VkImageView> attachments;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t layerNum = 0;
};

struct RenderPassCacheEntry {
    inline RenderPassCacheEntry(const StdAllocator<uint8_t>& allocator)
        : desc(allocator) {
    }

    RenderPassDesc desc;
    VkRenderPass handle = VK_NULL_HANDLE;
};

struct FramebufferCacheEntry {
    inline FramebufferCacheEntry(const StdAllocator<uint8_t>& allocator)
        : desc(allocator) {
    }

    FramebufferDesc desc;
    VkFramebuffer handle = VK_NULL_HANDLE;
};

struct IsSupported {
    uint32_t deviceAddress                : 1;
    uint32_t deviceFault                  : 1;
    uint32_t deviceFaultVendorBinary      : 1;
    uint32_t dynamicRendering             : 1;
    uint32_t storeOpNone                  : 1;
    uint32_t copyCommands2                : 1;
    uint32_t swapChainMutableFormat       : 1;
    uint32_t presentId2                   : 1;
    uint32_t memoryPriority               : 1;
    uint32_t memoryBudget                 : 1;
    uint32_t maintenance4                 : 1;
    uint32_t maintenance5                 : 1;
    uint32_t maintenance6                 : 1;
    uint32_t maintenance7                 : 1;
    uint32_t maintenance8                 : 1;
    uint32_t maintenance9                 : 1;
    uint32_t maintenance10                : 1;
    uint32_t imageSlicedView              : 1;
    uint32_t customBorderColor            : 1;
    uint32_t robustness                   : 1;
    uint32_t robustness2                  : 1;
    uint32_t pipelineRobustness           : 1;
    uint32_t swapChainMaintenance1        : 1;
    uint32_t fifoLatestReady              : 1;
    uint32_t unifiedImageLayoutsVideo     : 1;
    uint32_t hostImageCopy                : 1;
    uint32_t videoMaintenance1            : 1;
    uint32_t videoMaintenance2            : 1;
    uint32_t videoEncodeAV1               : 1;
    uint32_t descriptorHeap               : 1;
    uint32_t imageView2DOn3D              : 1;
    uint32_t synchronization2             : 1;
};

static_assert(sizeof(IsSupported) == sizeof(uint32_t), "4 bytes expected");

struct HostCopyLayoutVK {
    TextureDataLayoutDesc dataLayout;
    uint64_t slicePitch;
    uint32_t rowSize;
    uint32_t rowNum;
    uint32_t depth;
};

struct DeviceVK final : public DeviceBase {
    inline operator VkDevice() const {
        return m_Device;
    }

    inline operator VkPhysicalDevice() const {
        return m_PhysicalDevice;
    }

    inline operator VkInstance() const {
        return m_Instance;
    }

    inline bool IsSparseBindingFamily(uint32_t familyIndex) const {
        return familyIndex < 64 && ((m_SparseBindingFamilyMask >> familyIndex) & 1) != 0;
    }

    inline VkTimeDomainKHR GetCalibratedTimestampCPUTimeDomain() const {
        return m_CalibratedTimestampCPUTimeDomain;
    }

    inline bool HasAntiLag() const {
        return m_Desc.features.lowLatency && !m_Desc.features.latencyReport; // "VK_NV_low_latency2" is preferred
    }

    inline const DispatchTable& GetDispatchTable() const {
        return m_VK;
    }

    inline uint64_t GetGDeflateRegionMaxNum() const { // 0 - unsupported
        return m_GDeflateRegionMaxNum;
    }

    inline const VkAllocationCallbacks* GetVkAllocationCallbacks() const {
        return m_AllocationCallbackPtr;
    }

    inline const VKBindingOffsets& GetBindingOffsets() const {
        return m_BindingOffsets;
    }

    inline const VkPhysicalDeviceDescriptorHeapPropertiesEXT& GetDescriptorHeapProperties() const {
        return m_DescriptorHeapProps;
    }

    inline const CoreInterface& GetCoreInterface() const {
        return m_iCore;
    }

    inline bool IsHostCoherentMemory(MemoryTypeIndex memoryTypeIndex) const {
        return (m_MemoryProps.memoryTypes[memoryTypeIndex].propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0;
    }

    inline uint64_t GetNonCoherentAtomSize() const {
        return m_NonCoherentAtomSize;
    }

    inline bool IsMemoryZeroInitializationEnabled() const {
        return m_IsMemoryZeroInitializationEnabled;
    }

    inline VmaAllocator_T* GetVma() const {
        return m_Vma;
    }

    inline StageBits GetSupportedShaderStages() const {
        return m_SupportedShaderStages;
    }

    inline VkPipelineStageFlags2 GetUnsupportedPipelineStages() const {
        return m_UnsupportedPipelineStages;
    }

    template <typename Implementation, typename Interface, typename... Args>
    [[nodiscard]] inline Result CreateImplementation(Interface*& entity, Args&&... args) {
        return nri::CreateImplementation(GetAllocationCallbacks(), entity, Allocate<Implementation>(GetAllocationCallbacks(), *this), std::forward<Args>(args)...);
    }

    DeviceVK(const CallbackInterface& callbacks, const AllocationCallbacks& allocationCallbacks);
    ~DeviceVK();

    void FillCreateInfo(const BufferDesc& bufferDesc, VkBufferCreateInfo& info) const;
    void FillCreateInfo(const TextureDesc& bufferDesc, VkImageCreateInfo& info) const;
    void FillCreateInfo(const SamplerDesc& samplerDesc, VkSamplerCreateInfo& info, VkSamplerReductionModeCreateInfo& reductionModeInfo, VkSamplerCustomBorderColorCreateInfoEXT& borderColorInfo) const;
    bool IsSharedFenceSupported(VkSemaphoreType type) const;
    void AppendVideoProfileList(const TextureDesc& textureDesc, VkImageCreateInfo& info, VideoResourceProfileListVK& videoProfiles) const; // "videoProfiles" must outlive "info"
    void GetMemoryDesc2(const BufferDesc& bufferDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) const;
    void GetMemoryDesc2(const TextureDesc& textureDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) const;
    void GetMemoryDesc2(const AccelerationStructureDesc& accelerationStructureDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc);
    void GetMemoryDesc2(const MicromapDesc& micromapDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc);
    bool GetMemoryDesc(MemoryLocation memoryLocation, const VkMemoryRequirements& memoryRequirements, const VkMemoryDedicatedRequirements& memoryDedicatedRequirements, MemoryDesc& memoryDesc) const;
    bool GetMemoryTypeByIndex(uint32_t index, MemoryTypeInfo& memoryTypeInfo) const;
    void GetAccelerationStructureBuildSizesInfo(const AccelerationStructureDesc& accelerationStructureDesc, VkAccelerationStructureBuildSizesInfoKHR& sizesInfo);
    void GetMicromapBuildSizesInfo(const MicromapDesc& micromapDesc, VkMicromapBuildSizesInfoEXT& sizesInfo);
    void SetDebugNameToTrivialObject(VkObjectType objectType, uint64_t handle, const char* name);
    void DestroyFramebuffers(VkImageView imageView);
    Result Create(const DeviceCreationDesc& desc, const DeviceCreationVKDesc& descVK);
    Result AllocateSharedMemory(const MemoryDesc& memoryDesc, float priority, VkBuffer buffer, VkImage image, VkDeviceMemory& memory);
    Result GetSharedMemoryHandle(VkDeviceMemory memory, uint64_t size, void*& exportedHandle, SharedHandle& sharedHandle);
    Result GetSharedSemaphoreHandle(VkSemaphore semaphore, void*& exportedHandle, SharedHandle& sharedHandle);
    VkRenderPass GetOrCreateRenderPass(const RenderPassDesc& desc);
    VkFramebuffer GetOrCreateFramebuffer(const FramebufferDesc& desc);

    // DebugNameBase

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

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
    Result FillFunctionTable(WrapperVKInterface& table) const override;

#if NRI_ENABLE_IMGUI_EXTENSION
    Result FillFunctionTable(ImguiInterface& table) const override;
#endif
#if NRI_ENABLE_LOADER_EXTENSION
    Result FillFunctionTable(LoaderInterface& table) const override;
#endif

    // NRI

    void CopyDescriptorRanges(const CopyDescriptorRangeDesc* copyDescriptorRangeDescs, uint32_t copyDescriptorRangeDescNum);
    void UpdateDescriptorRanges(const UpdateDescriptorRangeDesc* updateDescriptorRangeDescs, uint32_t updateDescriptorRangeDescNum);
    bool IsSparseTextureSupported(const TextureDesc& textureDesc) const; // a sparse image with this desc can be created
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
    Result UploadHostMemoryToTexture(QueueVK& queue, const UploadHostMemoryToTextureDesc* copyDescs, uint32_t copyDescNum);
    Result ReadbackTextureToHostMemory(QueueVK& queue, const ReadbackTextureToHostMemoryDesc* copyDescs, uint32_t copyDescNum);
    Result BindBufferMemory(const BindBufferMemoryDesc* bindBufferMemoryDescs, uint32_t bindBufferMemoryDescNum);
    Result BindTextureMemory(const BindTextureMemoryDesc* bindTextureMemoryDescs, uint32_t bindTextureMemoryDescNum);
    Result QueryVideoMemoryInfo(MemoryLocation memoryLocation, VideoMemoryInfo& videoMemoryInfo) const;
    Result BindAccelerationStructureMemory(const BindAccelerationStructureMemoryDesc* bindAccelerationStructureMemoryDescs, uint32_t bindAccelerationStructureMemoryDescNum);
    Result BindMicromapMemory(const BindMicromapMemoryDesc* bindMicromapMemoryDescs, uint32_t bindMicromapMemoryDescNum);
    FormatSupportBits GetFormatSupport(Format format) const;
    VkVideoCodecOperationFlagsKHR GetVideoCodecOperations(bool decode, bool encode) const;

private:
    void ReleaseTransferContext(TransferContextVK& context);
    void FilterInstanceLayers(Vector<const char*>& layers);
    void ProcessInstanceExtensions(Vector<const char*>& desiredInstanceExts);
    void ProcessDeviceExtensions(Vector<const char*>& desiredDeviceExts, bool disableRayTracing, DeviceLostInfoLevel deviceLostInfoLevel);
    void ReportMemoryTypes();
    Result AcquireTransferContext(QueueVK& queue, TransferContextVK*& context);
    Result CreateInstance(bool enableGraphicsAPIValidation, bool enableVKSynchronizationValidation, const Vector<const char*>& desiredInstanceExts, const void* instanceCreateInfoNext);
    Result ResolvePreInstanceDispatchTable();
    Result ResolveInstanceDispatchTable(const Vector<const char*>& desiredInstanceExts);
    Result ResolveDispatchTable(const Vector<const char*>& desiredDeviceExts);
    VkResult CreateVma();
    HostCopyLayoutVK GetHostCopyLayout(const TextureVK& texture, const TextureRegionDesc& region, uint64_t& offset) const;

public:
    union {
        uint32_t m_IsSupportedStorage = 0;
        IsSupported m_IsSupported;
    };

private:
    std::array<uint32_t, (size_t)QueueType::MAX_NUM> m_ActiveQueueFamilyIndices = {};
    std::array<VkVideoCodecOperationFlagsKHR, (size_t)QueueType::MAX_NUM> m_VideoCodecOperations = {};
    VkPhysicalDevice m_PhysicalDevice = nullptr;
    uint64_t m_SparseBindingFamilyMask = 0; // families with "VK_QUEUE_SPARSE_BINDING_BIT"
    uint64_t m_GDeflateRegionMaxNum = 0;
    std::array<Vector<QueueVK*>, (size_t)QueueType::MAX_NUM> m_QueueFamilies;
    Vector<RenderPassCacheEntry> m_RenderPasses;
    Vector<FramebufferCacheEntry> m_Framebuffers;
    Vector<TransferContextVK*> m_TransferContexts;
    DispatchTable m_VK = {};
    VkPhysicalDeviceMemoryProperties m_MemoryProps = {};
    VkPhysicalDeviceDescriptorHeapPropertiesEXT m_DescriptorHeapProps = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_HEAP_PROPERTIES_EXT};
    DeviceDesc m_Desc = {};
    CoreInterface m_iCore = {};
    VkAllocationCallbacks m_AllocationCallbacks = {};
    VKBindingOffsets m_BindingOffsets = {};
    Library* m_Loader = nullptr;
    VkDevice m_Device = VK_NULL_HANDLE;
    VkInstance m_Instance = VK_NULL_HANDLE;
    VkAllocationCallbacks* m_AllocationCallbackPtr = nullptr;
    VkDebugUtilsMessengerEXT m_Messenger = VK_NULL_HANDLE;
    VmaAllocator_T* m_Vma = nullptr;
    uint64_t m_NonCoherentAtomSize = 1;
    VkPipelineStageFlags2 m_UnsupportedPipelineStages = 0;
    uint32_t m_NumActiveFamilyIndices = 0;
    uint32_t m_InstanceVersion = 0;
    uint32_t m_MinorVersion = 0;
    VkTimeDomainKHR m_CalibratedTimestampCPUTimeDomain = VK_TIME_DOMAIN_DEVICE_KHR;
    StageBits m_SupportedShaderStages = StageBits::ALL_SHADERS;
    DeviceLostDump m_DeviceLostDump = {};
    bool m_OwnsNativeObjects = true;
    bool m_IsMemoryZeroInitializationEnabled = false;
    bool m_IsDeviceLostInfoReported = false;

    Lock m_Lock;
    Lock m_TransferContextLock;
    Lock m_DeviceLostLock;
    Lock m_SharedHandleLock;
};

} // namespace nri
