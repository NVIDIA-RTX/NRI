// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct AttachmentDescD3D11 {
    DescriptorD3D11* attachment;
    DescriptorD3D11* resolveDst;
};

struct PendingTextureReadbackD3D11 {
    BufferD3D11* dstBuffer;
    TextureReadbackD3D11 textureReadback;
};

struct PendingQueryRangeD3D11 {
    BufferD3D11* dstBuffer;
    QueryRange queryRange;
};

struct RootConstantLayoutD3D11 {
    const PipelineLayoutD3D11* pipelineLayout;
    uint64_t dirtyMask;
    uint32_t offset;
};

struct CommandBufferD3D11 final : public CommandBufferBase {
    inline DeviceD3D11& GetDevice() const {
        return m_Device;
    }

    inline void ResetAttachments() {
        memset(m_RenderTargets.data(), 0, sizeof(m_RenderTargets));

        m_DepthStencil = nullptr;
        m_RenderTargetNum = 0;
    }

    CommandBufferD3D11(DeviceD3D11& device);
    ~CommandBufferD3D11();

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        NRI_SET_D3D_DEBUG_OBJECT_NAME(m_DeferredContext, name);
        NRI_SET_D3D_DEBUG_OBJECT_NAME(m_CommandList, name);
    }

    // CommandBufferBase

    inline ID3D11DeviceContextBest* GetNativeObject() const override {
        return m_DeferredContext;
    }

    inline const AllocationCallbacks& GetAllocationCallbacks() const override {
        return m_Device.GetAllocationCallbacks();
    }

    void Submit() override;
    Result Create(ID3D11DeviceContext* precreatedContext) override;

    // NRI

    void SetViewports(const Viewport* viewports, uint32_t viewportNum);
    void SetScissors(const Rect* rects, uint32_t rectNum);
    void SetDepthBounds(float boundsMin, float boundsMax);
    void SetStencilReference(uint8_t frontRef, uint8_t backRef);
    void SetSampleLocations(const SampleLocation* locations, Sample_t locationNum, Sample_t sampleNum);
    void SetBlendConstants(const Color32f& color);
    void ClearAttachments(const ClearAttachmentDesc* clearAttachmentDescs, uint32_t clearAttachmentDescNum, const Rect* rects, uint32_t rectNum);
    void ClearStorage(const ClearStorageDesc& clearStorageDesc);
    void BeginRendering(const RenderingDesc& renderingDesc);
    void EndRendering();
    void SetVertexBuffers(uint32_t baseSlot, const VertexBufferDesc* vertexBufferDescs, uint32_t vertexBufferNum);
    void SetIndexBuffer(const Buffer& buffer, uint64_t offset, IndexType indexType);
    void SetPipelineLayout(BindPoint bindPoint, const PipelineLayout& pipelineLayout);
    void SetPipeline(const Pipeline& pipeline);
    void SetDescriptorPool(const DescriptorPool& descriptorPool);
    void SetDescriptorSet(const SetDescriptorSetDesc& setDescriptorSetDesc);
    void SetRootConstants(const SetRootConstantsDesc& setRootConstantsDesc);
    void SetRootDescriptor(const SetRootDescriptorDesc& setRootDescriptorDesc);
    void Draw(const DrawDesc& drawDesc);
    void DrawIndexed(const DrawIndexedDesc& drawIndexedDesc);
    void DrawIndirect(const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset);
    void DrawIndexedIndirect(const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset);
    void CopyBuffer(Buffer& dstBuffer, uint64_t dstOffset, const Buffer& srcBuffer, uint64_t srcOffset, uint64_t size);
    void CopyTexture(Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion);
    void UploadBufferToTexture(Texture& dstTexture, const TextureRegionDesc& dstRegion, const Buffer& srcBuffer, const TextureDataLayoutDesc& srcDataLayout);
    void ReadbackTextureToBuffer(Buffer& dstBuffer, const TextureDataLayoutDesc& dstDataLayout, const Texture& srcTexture, const TextureRegionDesc& srcRegion);
    void ZeroBuffer(Buffer& buffer, uint64_t offset, uint64_t size);
    void ResolveTexture(Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion);
    void Dispatch(const DispatchDesc& dispatchDesc);
    void DispatchIndirect(const Buffer& buffer, uint64_t offset);
    void Barrier(const BarrierDesc& barrierDesc);
    void BeginQuery(QueryPool& queryPool, uint32_t offset);
    void EndQuery(QueryPool& queryPool, uint32_t offset);
    void CopyQueries(const QueryPool& queryPool, uint32_t offset, uint32_t num, Buffer& dstBuffer, uint64_t dstOffset);
    void BeginAnnotation(const char* name, uint32_t bgra);
    void EndAnnotation();
    void Annotation(const char* name, uint32_t bgra);
    Result Begin(const DescriptorPool* descriptorPool);
    Result End();

private:
    void DiscardTextureReadbacks();
    void FlushRootConstants();

private:
    BindingState m_BindingState;
    std::array<AttachmentDescD3D11, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> m_RenderTargets = {};
    SamplePositionsState m_SamplePositionsState = {};
    Vector<PendingTextureReadbackD3D11> m_PendingTextureReadbacks;
    Vector<PendingQueryRangeD3D11> m_PendingQueryRanges;
    Vector<uint8_t> m_RootConstants;
    Vector<uint32_t> m_PendingRootConstants;
    Vector<RootConstantLayoutD3D11> m_RootConstantLayouts;
    Color32f m_BlendFactor = {};
    DeviceD3D11& m_Device;
    ComPtr<ID3D11DeviceContextBest> m_DeferredContext; // can be immediate to redirect data from emulation
    ComPtr<ID3D11CommandList> m_CommandList;
    ComPtr<ID3DUserDefinedAnnotation> m_Annotation;
    ID3D11DepthStencilView* m_DepthStencil = nullptr;
    PipelineLayoutD3D11* m_PipelineLayout = nullptr;
    PipelineD3D11* m_Pipeline = nullptr;
    float m_DepthBounds[2] = {0.0f, 1.0f};
    uint32_t m_RenderTargetNum = 0;
    uint32_t m_RootConstantOffset = 0;
    uint32_t m_RootConstantLayoutIndex = UINT32_MAX;
    BindPoint m_PipelineBindPoint = BindPoint::INHERIT;
    uint8_t m_StencilRef = 0;
    uint8_t m_Version = 0;
    bool m_IsShadingRateLookupTableSet = false;
};

} // namespace nri
