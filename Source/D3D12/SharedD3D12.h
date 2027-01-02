// © 2021 NVIDIA Corporation

#pragma once

#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <d3d12video.h>
#include <dxva.h>
#include <pix.h>

#if NRI_ENABLE_LOADER_EXTENSION
#    include <dstorage.h>
#endif

#include <mutex>

// Non-Agility diagnostics accept an opaque factory pointer
struct ID3D12DeviceFactory;

// Validate Windows SDK version
static_assert(D3D12_SDK_VERSION >= 3, "Outdated Windows SDK. D3D12 Ultimate needed (Windows SDK 10.0.20348). Always prefer using latest AgilitySDK!");

// "Must-have" constants and structs
#ifndef D3D12_RAYTRACING_OPACITY_MICROMAP_ARRAY_BYTE_ALIGNMENT
#    define D3D12_RAYTRACING_OPACITY_MICROMAP_ARRAY_BYTE_ALIGNMENT 128

struct D3D12_RAYTRACING_GEOMETRY_OMM_LINKAGE_DESC {
    bool unused;
};

struct D3D12_RAYTRACING_OPACITY_MICROMAP_HISTOGRAM_ENTRY {
    bool unused;
};
#endif

#ifndef D3D12_RAYTRACING_OPACITY_MICROMAP_OC1_MAX_SUBDIVISION_LEVEL
#    define D3D12_RAYTRACING_OPACITY_MICROMAP_OC1_MAX_SUBDIVISION_LEVEL 12
#endif

#ifndef D3D12_MS_DISPATCH_MAX_THREAD_GROUPS_PER_GRID
#    define D3D12_MS_DISPATCH_MAX_THREAD_GROUPS_PER_GRID 4194303
#endif

#ifndef D3D12_AS_TGSM_BYTES_MINIMUM_SUPPORT
#    define D3D12_AS_TGSM_BYTES_MINIMUM_SUPPORT 32768
#endif

#ifndef D3D12_MS_TGSM_BYTES_MINIMUM_SUPPORT
#    define D3D12_MS_TGSM_BYTES_MINIMUM_SUPPORT 28672
#endif

#include "SharedExternal.h"
#include "VideoHelpersD3D12.h"

namespace nri {

// Queried interfaces: newer versions retain runtime fallback when the query list is updated too
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
typedef ID3D12Device16 ID3D12DeviceBest;
typedef ID3D12GraphicsCommandList12 ID3D12GraphicsCommandListBest;
typedef ID3D12VideoDecodeCommandList4 ID3D12VideoDecodeCommandListBest;
typedef ID3D12VideoEncodeCommandList5 ID3D12VideoEncodeCommandListBest;
typedef ID3D12InfoQueue1 ID3D12InfoQueueBest;
#else
typedef ID3D12Device8 ID3D12DeviceBest;
typedef ID3D12GraphicsCommandList6 ID3D12GraphicsCommandListBest;
typedef ID3D12VideoDecodeCommandList2 ID3D12VideoDecodeCommandListBest;
typedef ID3D12VideoEncodeCommandList ID3D12VideoEncodeCommandListBest;
typedef ID3D12InfoQueue ID3D12InfoQueueBest;
#endif
typedef IDXGISwapChain4 IDXGISwapChainBest;

// Interfaces requested directly during creation: raising these versions raises the minimum runtime requirement (creation functions)
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
typedef ID3D12Resource2 ID3D12ResourceBest;
typedef ID3D12VideoDecoder1 ID3D12VideoDecoderBest;
typedef ID3D12VideoDecoderHeap1 ID3D12VideoDecoderHeapBest;
typedef ID3D12VideoEncoder ID3D12VideoEncoderBest;
typedef ID3D12VideoEncoderHeap1 ID3D12VideoEncoderHeapBest;
#else
typedef ID3D12Resource ID3D12ResourceBest;
typedef ID3D12VideoDecoder ID3D12VideoDecoderBest;
typedef ID3D12VideoDecoderHeap ID3D12VideoDecoderHeapBest;
#endif

struct AccelerationStructureD3D12;
struct BufferD3D12;
struct CommandAllocatorD3D12;
struct CommandBufferD3D12;
struct DescriptorD3D12;
struct DescriptorPoolD3D12;
struct DescriptorSetD3D12;
struct DescriptorSetMapping;
struct DeviceD3D12;
struct FenceD3D12;
struct MemoryD3D12;
struct MemoryAllocatorD3D12;
struct MicromapD3D12;
struct PipelineCacheD3D12;
struct PipelineD3D12;
struct PipelineLayoutD3D12;
struct QueryPoolD3D12;
struct QueueD3D12;
struct SwapChainD3D12;
struct TextureD3D12;
struct TransferContextD3D12;

typedef size_t DescriptorHandleCPU;   // "D3D12_CPU_DESCRIPTOR_HANDLE"
typedef uint64_t DescriptorHandleGPU; // "D3D12_GPU_DESCRIPTOR_HANDLE"

struct MemoryTypeInfo {
    uint16_t heapFlags;
    uint8_t heapType;
    bool mustBeDedicated;
};

inline MemoryType Pack(const MemoryTypeInfo& memoryTypeInfo) {
    return *(MemoryType*)&memoryTypeInfo;
}

inline MemoryTypeInfo Unpack(const MemoryType& memoryType) {
    return *(MemoryTypeInfo*)&memoryType;
}

static_assert(sizeof(MemoryTypeInfo) == sizeof(MemoryType), "Must be equal");

enum DescriptorHeapType : uint8_t {
    RESOURCE = 0,
    SAMPLER,
    MAX_NUM
};

#define DESCRIPTOR_HANDLE_HEAP_TYPE_BIT_NUM   2
#define DESCRIPTOR_HANDLE_HEAP_INDEX_BIT_NUM  16
#define DESCRIPTOR_HANDLE_HEAP_OFFSET_BIT_NUM 14

// TODO: no castable formats since typed resources are initially "TYPELESS"
#define NO_CASTABLE_FORMATS 0, nullptr

struct DescriptorHandle {
    inline bool IsAllocated() const {
        return heapOffsetPlusOne != 0;
    }

    uint32_t heapType : DESCRIPTOR_HANDLE_HEAP_TYPE_BIT_NUM;
    uint32_t heapIndex : DESCRIPTOR_HANDLE_HEAP_INDEX_BIT_NUM;
    uint32_t heapOffsetPlusOne : DESCRIPTOR_HANDLE_HEAP_OFFSET_BIT_NUM; // 0 is reserved for an invalid handle
};

constexpr uint32_t DESCRIPTORS_BATCH_SIZE = 1024;
constexpr uint32_t ROOT_CONSTANT_UNUSED = uint32_t(-1);
constexpr uint64_t LOAD_LOCK_NUM = 16;
constexpr uint32_t DRED_BREADCRUMB_HISTORY_MAX_NUM = 64 * 1024;
constexpr uint32_t DRED_BREADCRUMB_RADIUS = 4;
constexpr AccessBits RESOLVE_ATTACHMENT_ACCESS = AccessBits::RESOLVE_ATTACHMENT_SOURCE | AccessBits::RESOLVE_ATTACHMENT_DESTINATION;

static_assert(D3D12_DESCRIPTOR_HEAP_TYPE_NUM_TYPES <= (1 << DESCRIPTOR_HANDLE_HEAP_TYPE_BIT_NUM), "Out of bounds");
static_assert(DESCRIPTORS_BATCH_SIZE < (1 << DESCRIPTOR_HANDLE_HEAP_OFFSET_BIT_NUM), "Out of bounds");

struct DescriptorHeapDescD3D12 {
    ComPtr<ID3D12DescriptorHeap> heap;
    DescriptorHandleGPU baseHandleGPU = 0;
    DescriptorHandleCPU baseHandleCPU = 0;
    uint32_t descriptorSize = 0;
    uint32_t num = 0;
};

inline uint32_t GetSubresourceIndex(uint32_t layerOffset, uint32_t resourceLayerNum, uint32_t mipOffset, uint32_t resourceMipNum, PlaneBits planes) {
    // https://learn.microsoft.com/en-us/windows/win32/direct3d12/subresources#plane-slice
    uint32_t planeIndex = 0;
    if ((planes & PlaneBits::PLANE_1) != 0)
        planeIndex = 1;
    if ((planes & PlaneBits::PLANE_2) != 0)
        planeIndex = 2;
    if (planes == PlaneBits::ALL || (planes & PlaneBits::STENCIL) != 0)
        planeIndex = 1;
    if (planes == PlaneBits::ALL || (planes & PlaneBits::DEPTH) != 0) // fallthrough
        planeIndex = 0;
    if (planes == PlaneBits::ALL || (planes & PlaneBits::COLOR) != 0) // fallthrough
        planeIndex = 0;

    return mipOffset + (layerOffset + planeIndex * resourceLayerNum) * resourceMipNum;
}

void ConvertBottomLevelGeometries(const BottomLevelGeometryDesc* geometries, uint32_t geometryNum,
    D3D12_RAYTRACING_GEOMETRY_DESC* geometryDescs,
    D3D12_RAYTRACING_GEOMETRY_TRIANGLES_DESC* triangleDescs,
    D3D12_RAYTRACING_GEOMETRY_OMM_LINKAGE_DESC* micromapDescs);

bool GetTextureDesc(const TextureD3D12Desc& textureD3D12Desc, TextureDesc& textureDesc);
bool GetBufferDesc(const BufferD3D12Desc& bufferD3D12Desc, BufferDesc& bufferDesc);
uint64_t GetMemorySizeD3D12(const MemoryD3D12Desc& memoryD3D12Desc);
D3D12_RESIDENCY_PRIORITY ConvertPriority(float priority);
D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE GetAccelerationStructureType(AccelerationStructureType accelerationStructureType);
D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAGS GetAccelerationStructureFlags(AccelerationStructureBits accelerationStructureBits);
D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAGS GetMicromapFlags(MicromapBits micromapBits);
D3D12_RAYTRACING_GEOMETRY_TYPE GetGeometryType(BottomLevelGeometryType geometryType);
D3D12_RAYTRACING_GEOMETRY_FLAGS GetGeometryFlags(BottomLevelGeometryBits bottomLevelGeometryBits);
D3D12_RAYTRACING_ACCELERATION_STRUCTURE_COPY_MODE GetCopyMode(CopyMode copyMode);
D3D12_TEXTURE_ADDRESS_MODE GetAddressMode(AddressMode addressMode);
D3D12_COMPARISON_FUNC GetCompareOp(CompareOp compareOp);
D3D12_COMMAND_LIST_TYPE GetCommandListType(QueueType queueType);
D3D12_DESCRIPTOR_HEAP_TYPE GetDescriptorHeapType(DescriptorType descriptorType);
D3D12_PRIMITIVE_TOPOLOGY_TYPE GetPrimitiveTopologyType(Topology topology);
D3D_PRIMITIVE_TOPOLOGY GetPrimitiveTopology(Topology topology, uint8_t tessControlPointNum);
D3D12_FILL_MODE GetFillMode(FillMode fillMode);
D3D12_CULL_MODE GetCullMode(CullMode cullMode);
D3D12_STENCIL_OP GetStencilOp(StencilOp stencilFunc);
UINT8 GetRenderTargetWriteMask(ColorWriteBits colorWriteMask);
D3D12_LOGIC_OP GetLogicOp(LogicOp logicOp);
D3D12_BLEND GetBlend(BlendFactor blendFactor, bool isAlphaBlend);
D3D12_BLEND_OP GetBlendOp(BlendOp blendFunc);
D3D12_DESCRIPTOR_RANGE_TYPE GetDescriptorRangesType(DescriptorType descriptorType);
D3D12_RESOURCE_DIMENSION GetResourceDimension(TextureType textureType);
D3D12_SHADING_RATE GetShadingRate(ShadingRate shadingRate);
D3D12_SHADING_RATE_COMBINER GetShadingRateCombiner(ShadingRateCombiner shadingRateCombiner);
D3D12_FILTER GetFilter(const SamplerDesc& samplerDesc);

// Device creation
std::mutex& GetDeviceCreationMutex();
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
decltype(&D3D12GetInterface) GetInterfaceFunction();
HRESULT CreateDeviceFactory(const char* agilitySdkPath, ID3D12DeviceFactory** factory);
#endif

} // namespace nri

// Extensions
#if NRI_ENABLE_AMDAGS
#    define AGS_GCC // Fixes Clang warning: 'dllexport' attribute only applies to functions, variables, classes, and Objective-C interfaces [-Werror,-Wignored-attributes]
#    include "amd_ags.h"

struct AmdExtD3D12 {
    inline ~AmdExtD3D12() {
        if (context && !isWrapped)
            Deinitialize(context);

        if (library)
            UnloadSharedLibrary(*library);
    }

    // Funcs first
    AGS_INITIALIZE Initialize;
    AGS_DEINITIALIZE Deinitialize;
    AGS_DRIVEREXTENSIONSDX12_CREATEDEVICE CreateDeviceD3D12;
    AGS_DRIVEREXTENSIONSDX12_DESTROYDEVICE DestroyDeviceD3D12;
    nri::Library* library;
    AGSContext* context;
    bool isWrapped;
};

#endif

#if NRI_ENABLE_ANTILAG
#    include "ffx_antilag2_dx12.h"
#endif

#if NRI_ENABLE_NVAPI
#    include "nvShaderExtnEnums.h"
#    include "nvapi.h"

struct NvExt {
    inline ~NvExt() {
        if (available)
            NvAPI_Unload();
    }

    bool available;
};

#endif

typedef HRESULT(WINAPI* PIX_BEGINEVENTONCOMMANDLIST)(ID3D12GraphicsCommandList* commandList, UINT64 color, _In_ PCSTR formatString);
typedef HRESULT(WINAPI* PIX_ENDEVENTONCOMMANDLIST)(ID3D12GraphicsCommandList* commandList);
typedef HRESULT(WINAPI* PIX_SETMARKERONCOMMANDLIST)(ID3D12GraphicsCommandList* commandList, UINT64 color, _In_ PCSTR formatString);
typedef HRESULT(WINAPI* PIX_BEGINEVENTONCOMMANDQUEUE)(ID3D12CommandQueue* queue, UINT64 color, _In_ PCSTR formatString);
typedef HRESULT(WINAPI* PIX_ENDEVENTONCOMMANDQUEUE)(ID3D12CommandQueue* queue);
typedef HRESULT(WINAPI* PIX_SETMARKERONCOMMANDQUEUE)(ID3D12CommandQueue* queue, UINT64 color, _In_ PCSTR formatString);

struct PixExt {
    inline ~PixExt() {
        if (library)
            UnloadSharedLibrary(*library);
    }

    // Funcs first
    PIX_BEGINEVENTONCOMMANDLIST BeginEventOnCommandList;
    PIX_ENDEVENTONCOMMANDLIST EndEventOnCommandList;
    PIX_SETMARKERONCOMMANDLIST SetMarkerOnCommandList;
    PIX_BEGINEVENTONCOMMANDQUEUE BeginEventOnQueue;
    PIX_ENDEVENTONCOMMANDQUEUE EndEventOnQueue;
    PIX_SETMARKERONCOMMANDQUEUE SetMarkerOnQueue;
    nri::Library* library;
};

// NRILoader
#if NRI_ENABLE_LOADER_EXTENSION

typedef HRESULT(WINAPI* DSTORAGE_GETFACTORY)(REFIID riid, _COM_Outptr_ void** ppv);

struct DirectStorageExt {
    inline ~DirectStorageExt() {
        ReleaseFactory();

        if (coreLibrary)
            UnloadSharedLibrary(*coreLibrary);

        if (library)
            UnloadSharedLibrary(*library);
    }

    // If there are no other references, the factory has just been created or is about to be destroyed (the app can have one too)
    inline void ResetStagingBufferSizeIfUnique() {
        factory->AddRef();
        if (factory->Release() == 1)
            stagingBufferSize = DSTORAGE_STAGING_BUFFER_SIZE_32MB;
    }

    inline void ReleaseFactory() {
        if (!factory)
            return;

        std::lock_guard<std::mutex> processLock(processMutex);

        ResetStagingBufferSizeIfUnique();
        factory = nullptr;
    }

    // Process-wide, because the factory is
    inline static std::mutex processMutex;
    inline static std::mutex customDecompressionMutex; // "GetRequests1" is not documented as threadsafe
    inline static uint32_t stagingBufferSize = DSTORAGE_STAGING_BUFFER_SIZE_32MB; // can't be queried, the app must not change it
    inline static uint32_t loaderNum = 0;
    inline static std::vector<nri::DeviceD3D12*> decompressionDevices; // used by loaders with built-in decompression since there were no loaders
    inline static uint32_t customLoaderNum = 0; // using custom decompression
    inline static bool isManualDecompression = false; // of these loaders

    ComPtr<IDStorageFactory1> factory; // process-wide, created on demand
    DSTORAGE_GETFACTORY getFactory = nullptr;
    nri::Library* library = nullptr;
    nri::Library* coreLibrary = nullptr;
    DWORD callbackCookie = 0; // lock
    Lock lock;
    bool areFalseErrorsDisabled = false; // lock
};

#endif

// Capture tools
static inline bool IsNsightGpuTraceLoaded() {
    // GPU Trace currently exposes "ID3D12Device16" without supporting its methods
    return GetModuleHandleA("WarpVizTarget.dll") != nullptr;
}

static inline bool IsUnwrappedByCaptureTool(IUnknown* in, IUnknown* out) {
    // Capture tools can return the real object for an unknown interface, bypassing their hooks. COM requires the same "IUnknown"
    if (!GetModuleHandleA("renderdoc.dll") && !IsNsightGpuTraceLoaded())
        return false;

    ComPtr<IUnknown> inIdentity;
    ComPtr<IUnknown> outIdentity;
    in->QueryInterface(IID_PPV_ARGS(&inIdentity));
    out->QueryInterface(IID_PPV_ARGS(&outIdentity));

    return inIdentity.GetInterface() != outIdentity.GetInterface();
}

#include "DeviceD3D12.h"
