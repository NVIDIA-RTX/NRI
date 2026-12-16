// © 2021 NVIDIA Corporation

// Goal: utilities

#pragma once

#define NRI_HELPER_H 1

NriNamespaceBegin

NriStruct(VideoMemoryInfo) {
    uint64_t budgetSize;    // the OS-provided video memory budget. If "usageSize" > "budgetSize", the application may incur stuttering or performance penalties
    uint64_t usageSize;     // specifies the application’s current video memory usage
};

NriStruct(TextureSubresourceUploadDesc) {
    const void* slices;
    uint32_t sliceNum;
    uint32_t rowPitch;
    uint32_t slicePitch;
};

// D3D11: data uploads cannot target multi-planar formats, combined depth/stencil formats or depth-stencil attachments.
// WGPU: depth data uploads require "D16_UNORM"
NriStruct(TextureUploadDesc) {
    NriOptional const NriPtr(TextureSubresourceUploadDesc) subresources; // if provided, must include ALL subresources = layerNum * mipNum
    NriPtr(Texture) texture;
    Nri(AccessLayoutStage) after;
    Nri(PlaneBits) planes;                                         // planes to upload and transition (data uploads require one plane for multi-planar or combined depth/stencil formats)
};

NriStruct(BufferUploadDesc) {
    NriOptional const void* data; // if provided, must be data for the whole buffer
    NriPtr(Buffer) buffer;
    Nri(AccessStage) after;
};

NriStruct(ResourceGroupDesc) {
    Nri(MemoryLocation) memoryLocation;
    NriPtr(Texture) const* textures;
    uint32_t textureNum;
    NriPtr(Buffer) const* buffers;
    uint32_t bufferNum;
    NriOptional uint64_t preferredMemorySize; // desired chunk size (but can be greater if a resource doesn't fit), 256 Mb if 0
    NriOptional float residencyPriority;      // [-1; 1]: low < 0, normal = 0, high > 0
    NriOptional bool vma;                     // memory allocation goes through "AMD Virtual Memory Allocator"
};

NriStruct(FormatProps) {
    const char* name;       // format name
    Nri(Format) format;     // self
    uint8_t redBits;        // R (or depth) bits
    uint8_t greenBits;      // G (or stencil) bits (0 if channels < 2)
    uint8_t blueBits;       // B bits (0 if channels < 3)
    uint8_t alphaBits;      // A (or shared exponent) bits (0 if channels < 4)
    uint8_t stride;         // block size in bytes
    uint8_t blockWidth;     // 1 for plain formats, >1 for compressed
    uint8_t blockHeight;    // 1 for plain formats, >1 for compressed
    bool isBgr;             // reversed channels (RGBA => BGRA)
    bool isCompressed;      // block-compressed format
    bool isDepth;           // has depth component
    bool isExpShared;       // shared exponent in alpha channel
    bool isFloat;           // floating point
    bool isPacked;          // 16- or 32- bit packed
    bool isInteger;         // integer
    bool isNorm;            // [0; 1] normalized
    bool isSigned;          // signed
    bool isSrgb;            // sRGB
    bool isStencil;         // has stencil component
};

// Threadsafe: yes
NriStruct(HelperInterface) {
    // Optimized memory allocation for a group of resources
    uint32_t    (NRI_CALL *CalculateAllocationNumber)   (const NriRef(Device) device, const NriRef(ResourceGroupDesc) resourceGroupDesc);
    Nri(Result) (NRI_CALL *AllocateAndBindMemory)       (NriRef(Device) device, const NriRef(ResourceGroupDesc) resourceGroupDesc, NriOut NriPtr(Memory)* allocations); // "allocations" must have entries >= returned by "CalculateAllocationNumber"

    // One-off uploads. Use "NRIStreamer" for streaming
    Nri(Result) (NRI_CALL *UploadData)                  (NriRef(Queue) queue, const NriPtr(TextureUploadDesc) textureUploadDescs, uint32_t textureUploadDescNum, const NriPtr(BufferUploadDesc) bufferUploadDescs, uint32_t bufferUploadDescNum);

    // Information about video memory
    Nri(Result) (NRI_CALL *QueryVideoMemoryInfo)        (const NriRef(Device) device, Nri(MemoryLocation) memoryLocation, NriOut NriRef(VideoMemoryInfo) videoMemoryInfo);
};

// Format utilities
NRI_API Nri(Format) NRI_CALL nriConvertDXGIFormatToNRI(uint32_t dxgiFormat); // returns best-matched typed format for "TYPELESS"
NRI_API Nri(Format) NRI_CALL nriConvertVKFormatToNRI(uint32_t vkFormat);
NRI_API uint32_t NRI_CALL nriConvertNRIFormatToDXGI(Nri(Format) format);
NRI_API uint32_t NRI_CALL nriConvertNRIFormatToVK(Nri(Format) format);
NRI_API const NriPtr(FormatProps) NRI_CALL nriGetFormatProps(Nri(Format) format);

// Strings
NRI_API const char* NRI_CALL nriGetGraphicsAPIString(Nri(GraphicsAPI) graphicsAPI);

// Choose a supported depth format for the requested precision and stencil usage
static inline Nri(Format) NriFunc(GetSupportedDepthFormat)(const NriRef(CoreInterface) coreInterface, const NriRef(Device) device, uint32_t minBits, bool stencil) {
    if (minBits <= 16 && !stencil) {
        if (NriDeref(coreInterface)->GetFormatSupport(device, NriScopedMember(Format, D16_UNORM)) & NriScopedMember(FormatSupportBits, DEPTH_STENCIL_ATTACHMENT))
            return NriScopedMember(Format, D16_UNORM);
    }

    if (minBits <= 24) {
        if (NriDeref(coreInterface)->GetFormatSupport(device, NriScopedMember(Format, D24_UNORM_S8_UINT)) & NriScopedMember(FormatSupportBits, DEPTH_STENCIL_ATTACHMENT))
            return NriScopedMember(Format, D24_UNORM_S8_UINT);
    }

    if (minBits <= 32 && !stencil) {
        if (NriDeref(coreInterface)->GetFormatSupport(device, NriScopedMember(Format, D32_SFLOAT)) & NriScopedMember(FormatSupportBits, DEPTH_STENCIL_ATTACHMENT))
            return NriScopedMember(Format, D32_SFLOAT);
    }

    if (NriDeref(coreInterface)->GetFormatSupport(device, NriScopedMember(Format, D32_SFLOAT_S8_UINT)) & NriScopedMember(FormatSupportBits, DEPTH_STENCIL_ATTACHMENT))
        return NriScopedMember(Format, D32_SFLOAT_S8_UINT);

    // Should be unreachable
    return NriScopedMember(Format, UNKNOWN);
}

// Fit a pipeline layout to the device limits
NriStruct(PipelineLayoutSettingsDesc) {
    uint32_t descriptorSetNum;
    uint32_t descriptorRangeNum;
    uint32_t rootConstantSize;
    uint32_t rootDescriptorNum;
    uint32_t rootSamplerNum;
    bool preferRootDescriptorsOverConstants;
    bool useDescriptorHeap; // uses "DeviceDesc::descriptorHeap" limits and fits descriptor sets and ranges to 0

    // D3D12: see "NRI.hlsl"
    bool enableD3D12DrawParametersEmulation;
    bool enableD3D12DrawIndexEmulation;
};

NRI_API Nri(PipelineLayoutSettingsDesc) NRI_CALL nriFitPipelineLayoutSettingsIntoDeviceLimits(const NriRef(DeviceDesc) deviceDesc, const NriRef(PipelineLayoutSettingsDesc) pipelineLayoutSettingsDesc);

NriNamespaceEnd
