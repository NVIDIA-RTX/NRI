// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct ShaderLoadDescMetal {
    PipelineCacheMetal* cache = nullptr; // converted shaders are looked up and added
    const VertexInputDesc* vertexInput = nullptr;
    uint8_t* vertexAttributeSlots = nullptr; // converted vertex shaders: receives Metal attribute indices for "vertexInput->attributes"
    MTL::Library** stageInLibrary = nullptr;
    uint32_t sampleMask = ALL;
    Topology topology = Topology::MAX_NUM; // "MAX_NUM" - not a primitive pipeline
    bool emulation = false;
    bool dualSourceBlending = false;
    bool failOnCacheMiss = false;
};

struct PipelineMetal final : public DebugNameBase {
    PipelineMetal(DeviceMetal& device);
    ~PipelineMetal();

    bool IsDepthBoundsEnabled() const;
    bool HasSampleLocations() const;
    bool IsConverted() const;

#if NRI_ENABLE_METAL_SHADER_CONVERTER
    bool IsGeometryEmulation() const;
    bool IsTessellationEmulation() const;
    IRRuntimePrimitiveType GetEmulationPrimitive() const;
    const IRRuntimeGeometryPipelineConfig& GetGeometryConfig() const;
    const IRRuntimeTessellationPipelineConfig& GetTessellationConfig() const;
#endif

    Result Create(const GraphicsPipelineDesc& desc);
    Result Create(const ComputePipelineDesc& desc);
    Result Create(const RayTracingPipelineDesc& desc);
    uint32_t GetViewMask() const;
    Multiview GetMultiview() const;
    MTL::Size GetThreadGroupSize() const;
    MTL::Size GetMeshThreadGroupSize() const;
    MTL::Size GetTaskThreadGroupSize() const;
    DeviceMetal& GetDevice() const;
    MTL::Winding GetWinding() const;
    MTL::CullMode GetCullMode() const;
    MTL::ResourceID GetVisibleFunctionTableResourceID() const;
    MTL::ResourceID GetIntersectionFunctionTableResourceID() const;
    MTL::PrimitiveType GetPrimitiveType() const;
    MTL::DepthClipMode GetDepthClipMode() const;
    const DepthBiasDesc& GetDepthBias() const;
    MTL::TriangleFillMode GetFillMode() const;
    MTL::DepthStencilState* GetDepthStencilState() const;
    MTL::RenderPipelineState* GetRenderPipeline() const;
    MTL::ComputePipelineState* GetComputePipeline() const;

    // DebugNameBase

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

    // NRI

    Result WriteShaderGroupIdentifiers(uint32_t baseShaderGroupIndex, uint32_t shaderGroupNum, uint32_t dstStride, void* dst) const;

private:
    Result LoadFunction(const ShaderDesc& shader, MTL::Library*& library, MTL4::FunctionDescriptor*& function, const ShaderLoadDescMetal& loadDesc);
    Result CreateNativeRayTracing(const RayTracingPipelineDesc& desc);

#if NRI_ENABLE_METAL_SHADER_CONVERTER
    Result ConvertShader(const ShaderDesc& shader, const ShaderLoadDescMetal& loadDesc, Vector<uint8_t>& storage, const uint8_t*& container);
    Result CreateConvertedRayTracing(const RayTracingPipelineDesc& desc);
#endif

private:
    DeviceMetal& m_Device;
    const PipelineLayoutMetal* m_Layout = nullptr;
    MTL::RenderPipelineState* m_Render = nullptr;
    MTL::ComputePipelineState* m_Compute = nullptr;
    MTL::VisibleFunctionTable* m_VisibleFunctionTable = nullptr;
    MTL::IntersectionFunctionTable* m_IntersectionFunctionTable = nullptr;
    Vector<uint8_t> m_ShaderGroupIdentifiers;
    MTL::DepthStencilState* m_DepthStencil = nullptr;
    MTL::PrimitiveType m_Primitive = MTL::PrimitiveTypeTriangle;
    MTL::CullMode m_Cull = MTL::CullModeNone;
    MTL::Winding m_Winding = MTL::WindingClockwise;
    MTL::TriangleFillMode m_Fill = MTL::TriangleFillModeFill;
    MTL::DepthClipMode m_DepthClip = MTL::DepthClipModeClip;
    bool m_DepthBounds = false;
    bool m_SampleLocations = false;
    Multiview m_Multiview = Multiview::FLEXIBLE;
    uint32_t m_ViewMask = 0;
    DepthBiasDesc m_DepthBias = {};
    MTL::Size m_ThreadGroup = MTL::Size(1, 1, 1), m_MeshGroup = MTL::Size(1, 1, 1), m_TaskGroup = MTL::Size(1, 1, 1);
    uint32_t m_MeshPayloadSize = 0;
    bool m_Converted = false;

#if NRI_ENABLE_METAL_SHADER_CONVERTER
    IRRuntimeGeometryPipelineConfig m_GeometryConfig = {};
    IRRuntimeTessellationPipelineConfig m_TessellationConfig = {};
    IRRuntimePrimitiveType m_EmulationPrimitive = IRRuntimePrimitiveTypeTriangle;
    bool m_GeometryEmulation = false;
    bool m_TessellationEmulation = false;
#endif
};

} // namespace nri
