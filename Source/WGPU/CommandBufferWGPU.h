// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

constexpr uint32_t COLOR_ATTACHMENT_MAX_NUM_WGPU = 8;

struct ClearPipelineWGPU {
    WGPUPipelineLayout layout = nullptr;
    WGPURenderPipeline pipeline = nullptr;
    std::array<Format, COLOR_ATTACHMENT_MAX_NUM_WGPU> colorFormats = {};
    uint32_t colorNum = 0;
    uint32_t colorAttachmentIndex = 0;
    Format depthStencilFormat = Format::UNKNOWN;
    PlaneBits planes = PlaneBits::NONE;
    Sample_t sampleNum = 1;
};

struct ClearStorageBufferPipelineWGPU {
    WGPUBindGroupLayout bindGroupLayout = nullptr;
    WGPUPipelineLayout pipelineLayout = nullptr;
    WGPUComputePipeline pipeline = nullptr;
};

struct ClearStorageTexturePipelineWGPU {
    WGPUBindGroupLayout bindGroupLayout = nullptr;
    WGPUPipelineLayout pipelineLayout = nullptr;
    WGPUComputePipeline pipeline = nullptr;
    WGPUTextureViewDimension dimension = WGPUTextureViewDimension_Undefined;
    Format format = Format::UNKNOWN;
};

struct RootConstantStateWGPU {
    inline RootConstantStateWGPU(const StdAllocator<uint8_t>& allocator)
        : data(allocator)
        , mask(allocator) {
    }

    Vector<uint8_t> data;
    Vector<uint8_t> mask;
};

// Root bindings snapshot buffer views because bind groups are created after descriptor handles may be destroyed
struct RootDescriptorBindingWGPU {
    WGPUBuffer buffer = nullptr;
    uint64_t bufferOffset = 0;
    uint64_t bufferSize = WGPU_WHOLE_SIZE;
    uint64_t offset = 0;
};

struct RootDescriptorStateWGPU {
    inline RootDescriptorStateWGPU(const StdAllocator<uint8_t>& allocator)
        : bindings(allocator)
        , dynamicOffsets(allocator) {
    }

    Vector<RootDescriptorBindingWGPU> bindings;
    Vector<uint32_t> dynamicOffsets;
};

enum class AnnotationScopeWGPU : uint8_t {
    COMMAND_ENCODER,
    RENDER_PASS,
    COMPUTE_PASS
};

struct CommandBufferWGPU final : public DebugNameBase {
    inline WGPUCommandBuffer GetCommandBuffer() const {
        return m_CommandBuffer;
    }

    inline DeviceWGPU& GetDevice() const {
        return m_Device;
    }

    inline CommandBufferWGPU(DeviceWGPU& device)
        : m_GraphicsRootDescriptors(device.GetStdAllocator())
        , m_ComputeRootDescriptors(device.GetStdAllocator())
        , m_GraphicsRootConstants(device.GetStdAllocator())
        , m_ComputeRootConstants(device.GetStdAllocator())
        , m_GraphicsDescriptorSets(device.GetStdAllocator())
        , m_ComputeDescriptorSets(device.GetStdAllocator())
        , m_GraphicsDescriptorSetVersions(device.GetStdAllocator())
        , m_ComputeDescriptorSetVersions(device.GetStdAllocator())
        , m_GraphicsDescriptorSetDirty(device.GetStdAllocator())
        , m_ComputeDescriptorSetDirty(device.GetStdAllocator())
        , m_ClearPipelines(device.GetStdAllocator())
        , m_ClearStorageTexturePipelines(device.GetStdAllocator())
        , m_AnnotationScopes(device.GetStdAllocator())
        , m_TemporaryBuffers(device.GetStdAllocator())
        , m_VertexBuffers(device.GetStdAllocator())
        , m_Device(device) {
    }

    ~CommandBufferWGPU();

    Result Create(const CommandAllocator& commandAllocator);

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        MaybeUnused(name);
    }

    // NRI

    void SetViewports(const Viewport* viewports, uint32_t viewportNum);
    void SetScissors(const Rect* rects, uint32_t rectNum);
    void SetPipelineLayout(BindPoint bindPoint, const PipelineLayout& pipelineLayout);
    void SetPipeline(const Pipeline& pipeline);
    void SetDescriptorSet(const SetDescriptorSetDesc& setDescriptorSetDesc);
    void SetRootConstants(const SetRootConstantsDesc& setRootConstantsDesc);
    void SetRootDescriptor(const SetRootDescriptorDesc& setRootDescriptorDesc);
    void SetVertexBuffers(uint32_t baseSlot, const VertexBufferDesc* vertexBufferDescs, uint32_t vertexBufferNum);
    void SetIndexBuffer(const Buffer& buffer, uint64_t offset, IndexType indexType);
    void SetStencilReference(uint8_t frontRef, uint8_t backRef);
    void SetBlendConstants(const Color32f& color);
    void BeginRendering(const RenderingDesc& renderingDesc);
    void EndRendering();
    void ClearAttachments(const ClearAttachmentDesc* clearAttachmentDescs, uint32_t clearAttachmentDescNum, const Rect* rects, uint32_t rectNum);
    void Draw(const DrawDesc& drawDesc);
    void DrawIndexed(const DrawIndexedDesc& drawIndexedDesc);
    void DrawIndirect(const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset);
    void DrawIndexedIndirect(const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset);
    void Dispatch(const DispatchDesc& dispatchDesc);
    void DispatchIndirect(const Buffer& buffer, uint64_t offset);
    void CopyBuffer(Buffer& dstBuffer, uint64_t dstOffset, const Buffer& srcBuffer, uint64_t srcOffset, uint64_t size);
    void CopyTexture(Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion);
    void UploadBufferToTexture(Texture& dstTexture, const TextureRegionDesc& dstRegion, const Buffer& srcBuffer, const TextureDataLayoutDesc& srcDataLayout);
    void ReadbackTextureToBuffer(Buffer& dstBuffer, const TextureDataLayoutDesc& dstDataLayout, const Texture& srcTexture, const TextureRegionDesc& srcRegion);
    void ZeroBuffer(Buffer& buffer, uint64_t offset, uint64_t size);
    void ResolveTexture(Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion, ResolveOp resolveOp);
    void ClearStorage(const ClearStorageDesc& clearStorageDesc);
    void Barrier(const BarrierDesc& barrierDesc);
    void ResetQueries(QueryPool& queryPool, uint32_t offset, uint32_t num);
    void BeginQuery(QueryPool& queryPool, uint32_t offset);
    void EndQuery(QueryPool& queryPool, uint32_t offset);
    void CopyQueries(const QueryPool& queryPool, uint32_t offset, uint32_t num, Buffer& dstBuffer, uint64_t dstOffset);
    void BeginAnnotation(const char* name, uint32_t bgra);
    void EndAnnotation();
    void Annotation(const char* name, uint32_t bgra);
    Result Begin(const DescriptorPool* descriptorPool);
    Result End();

private:
    struct VertexBufferBinding {
        WGPUBuffer buffer = nullptr;
        uint64_t offset = 0;
        uint64_t size = 0;
    };

    void EndPass();
    void BindIndexBuffer();
    void BindRenderState();
    void BindVertexBuffers();
    bool SetScissorRect(const Rect& rect);
    bool BindDescriptorSets(BindPoint bindPoint);
    void ReleaseTransientObjects();
    bool CheckTextureCopyLayout(Format format, const TextureDataLayoutDesc& layout);
    void ReleaseRootBindGroup(BindPoint bindPoint);
    void ReleaseRootBindGroups();
    void MarkDescriptorSetDirty(BindPoint bindPoint, uint32_t bindGroupIndex);
    void MarkDescriptorSetsDirty(BindPoint bindPoint);
    void BindRootGroup(BindPoint bindPoint);
    void RestoreRootConstants(BindPoint bindPoint);
    void ReleaseRenderPassTransientObjects();
    void PopPassAnnotations(AnnotationScopeWGPU scope);
    void FlushDeferredEncoderAnnotationPops();
    WGPUBuffer CreateTemporaryBuffer(uint64_t size, WGPUBufferUsage usage);
    WGPUBindGroup CreateRootBindGroup(BindPoint bindPoint);
    WGPURenderPipeline GetClearPipeline(uint32_t colorAttachmentIndex, PlaneBits planes, WGPUPipelineLayout& pipelineLayout);
    WGPUComputePipeline GetClearStorageBufferPipeline(WGPUBindGroupLayout& bindGroupLayout);
    WGPUComputePipeline GetClearStorageTexturePipeline(Format format, WGPUTextureViewDimension dimension, WGPUBindGroupLayout& bindGroupLayout);
    RootConstantStateWGPU& GetRootConstantState(BindPoint bindPoint);
    RootDescriptorStateWGPU& GetRootDescriptorState(BindPoint bindPoint);
    const PipelineLayoutWGPU* GetPipelineLayout(BindPoint bindPoint) const;

private:
    RootDescriptorStateWGPU m_GraphicsRootDescriptors;
    RootDescriptorStateWGPU m_ComputeRootDescriptors;
    RootConstantStateWGPU m_GraphicsRootConstants;
    RootConstantStateWGPU m_ComputeRootConstants;
    Vector<DescriptorSetWGPU*> m_GraphicsDescriptorSets;
    Vector<DescriptorSetWGPU*> m_ComputeDescriptorSets;
    Vector<uint64_t> m_GraphicsDescriptorSetVersions;
    Vector<uint64_t> m_ComputeDescriptorSetVersions;
    Vector<uint8_t> m_GraphicsDescriptorSetDirty;
    Vector<uint8_t> m_ComputeDescriptorSetDirty;
    Vector<ClearPipelineWGPU> m_ClearPipelines;
    Vector<ClearStorageTexturePipelineWGPU> m_ClearStorageTexturePipelines;
    Vector<AnnotationScopeWGPU> m_AnnotationScopes;
    Vector<WGPUBuffer> m_TemporaryBuffers;
    Vector<VertexBufferBinding> m_VertexBuffers;
    ClearStorageBufferPipelineWGPU m_ClearStorageBufferPipeline = {};
    DeviceWGPU& m_Device;
    WGPUCommandEncoder m_CommandEncoder = nullptr;
    WGPUCommandBuffer m_CommandBuffer = nullptr;
    WGPURenderPassEncoder m_RenderPass = nullptr;
    WGPUComputePassEncoder m_ComputePass = nullptr;
    WGPUTextureView m_RenderDepthStencilView = nullptr;
    WGPUBindGroup m_GraphicsRootBindGroup = nullptr;
    WGPUBindGroup m_ComputeRootBindGroup = nullptr;
    const PipelineLayoutWGPU* m_GraphicsPipelineLayout = nullptr;
    const PipelineLayoutWGPU* m_ComputePipelineLayout = nullptr;
    const PipelineWGPU* m_GraphicsPipelineWGPU = nullptr;
    const PipelineWGPU* m_ComputePipelineWGPU = nullptr;
    WGPURenderPipeline m_RenderPipeline = nullptr;
    WGPUComputePipeline m_ComputePipeline = nullptr;
    WGPUComputePipeline m_BoundComputePipeline = nullptr;
    WGPUColor m_BlendConstants = {};
    VertexBufferBinding m_IndexBuffer = {};
    Viewport m_Viewport = {};
    WGPUIndexFormat m_IndexFormat = WGPUIndexFormat_Undefined;
    uint32_t m_RenderColorNum = 0;
    uint32_t m_DeferredEncoderAnnotationPopNum = 0;
    uint32_t m_GraphicsDirtyDescriptorSetMin = uint32_t(-1);
    uint32_t m_GraphicsDirtyDescriptorSetMax = 0;
    uint32_t m_ComputeDirtyDescriptorSetMin = uint32_t(-1);
    uint32_t m_ComputeDirtyDescriptorSetMax = 0;
    Rect m_Scissor = {};
    Dim_t m_RenderWidth = 0;
    Dim_t m_RenderHeight = 0;
    std::array<Format, COLOR_ATTACHMENT_MAX_NUM_WGPU> m_RenderColorFormats = {};
    Result m_Result = Result::SUCCESS;
    Format m_RenderDepthStencilFormat = Format::UNKNOWN;
    Sample_t m_RenderSampleNum = 1;
    uint8_t m_StencilReference = 0;
    BindPoint m_BindPoint = BindPoint::GRAPHICS;
    bool m_GraphicsRootGroupDirty = true;
    bool m_ComputeRootGroupDirty = true;
    bool m_VertexBuffersDirty = true;
    bool m_IndexBufferDirty = true;
    bool m_RenderStateDirty = true;
    bool m_HasViewport = false;
    bool m_HasScissor = false;
};

} // namespace nri
