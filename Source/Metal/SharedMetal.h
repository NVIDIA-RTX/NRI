// © 2026 NVIDIA Corporation

#pragma once

// Keep metal-cpp's private implementation symbols out of the NRI binary's exported symbol table
#define METALCPP_SYMBOL_VISIBILITY_HIDDEN

#include <Metal/Metal.hpp>
#include <QuartzCore/QuartzCore.hpp>
#include <mutex>
#include <shared_mutex>

#if NRI_ENABLE_METAL_SHADER_CONVERTER
#    define IR_RUNTIME_METALCPP
#    define IR_RUNTIME_METAL4
#    include <metal_irconverter/metal_irconverter.h>

// "API_AVAILABLE" makes runtime functions visible (exported)
#    pragma push_macro("API_AVAILABLE")
#    undef API_AVAILABLE
#    define API_AVAILABLE(...)
#    include <metal_irconverter_runtime/metal_irconverter_runtime.h>
#    pragma pop_macro("API_AVAILABLE")
#endif

#include "SharedExternal.h"

namespace nri {

struct DeviceMetal;
struct MemoryMetal;
struct BufferMetal;
struct AccelerationStructureMetal;
struct TextureMetal;
struct QueueMetal;
struct FenceMetal;
struct CommandAllocatorMetal;
struct CommandBufferMetal;
struct DescriptorMetal;
struct DescriptorPoolMetal;
struct DescriptorSetMetal;
struct PipelineLayoutMetal;
struct PipelineMetal;
struct PipelineCacheMetal;
struct QueryPoolMetal;
struct SwapChainMetal;

// Metal factory methods and encoder creation return autoreleased objects. NRI can be called from threads without
// an autorelease pool, so drain them locally on paths that run repeatedly (retain what must outlive the scope)
struct AutoreleasePoolMetal final {
    inline AutoreleasePoolMetal()
        : m_Pool(NS::AutoreleasePool::alloc()->init()) {
    }

    inline ~AutoreleasePoolMetal() {
        m_Pool->release();
    }

private:
    NS::AutoreleasePool* m_Pool;
};

// Metal command queues are untyped, so each supported "QueueType" can be backed by several native queues
constexpr uint32_t QUEUE_TYPE_NUM = 3;
constexpr uint32_t QUEUE_NUM_PER_TYPE = 4;
constexpr uint32_t DRAW_INDIRECT_MAX_NUM = 1 << 16;

// Argument-table slots shared by native and converted shaders (see "NRI.metal"). Converted slots match "kIR*BindPoint"
constexpr uint32_t ARGUMENT_SLOT_RESOURCE_HEAP = 0;
constexpr uint32_t ARGUMENT_SLOT_SAMPLER_HEAP = 1;
constexpr uint32_t ARGUMENT_SLOT_ROOT = 2;
constexpr uint32_t ARGUMENT_SLOT_MULTIVIEW = 3;      // native only
constexpr uint32_t ARGUMENT_SLOT_RAY_DISPATCH = 3;   // native ray tracing pipelines ("NriRayDispatchArguments"), matches "kIRRayDispatchArgumentsBindPoint"
constexpr uint32_t ARGUMENT_SLOT_DRAW_ARGUMENTS = 4; // converted only
constexpr uint32_t ARGUMENT_SLOT_DRAW_UNIFORMS = 5;  // converted only
constexpr uint32_t ARGUMENT_SLOT_VERTEX_BUFFER_BASE = 6;

// Native and converted ray dispatches use 8x8x1 threadgroups
constexpr uint32_t RAY_DISPATCH_GROUP_SIZE = 8;

// Native ray tracing pipelines ("NRI.metal"): shader binding table records start with "NriShaderIdentifier"
struct ShaderIdentifierMetal {
    uint64_t intersectionShaderHandle; // visible function table index, 0 - none
    uint64_t shaderHandle;             // visible function table index, 0 - none
    uint64_t anyHitShaderHandle;       // visible function table index, 0 - none
    uint64_t reserved;
};

struct ShaderTableMetal {
    MTL::GPUAddress startAddress;
    uint64_t size;
    uint64_t stride;
};

// "NriRayDispatchArguments", bound at "ARGUMENT_SLOT_RAY_DISPATCH" for "nri_ray_dispatch"
struct RayDispatchArgumentsMetal {
    ShaderTableMetal raygen;
    ShaderTableMetal miss;
    ShaderTableMetal hit;
    ShaderTableMetal callable;
    MTL::ResourceID functions; // "visible_function_table<NriRayFunction>"
    uint32_t width;
    uint32_t height;
    uint32_t depth;
    uint32_t padding;
};

static_assert(sizeof(ShaderIdentifierMetal) == 32, "Must match 'NriShaderIdentifier' ('NRI.metal')");
#if NRI_ENABLE_METAL_SHADER_CONVERTER
static_assert(sizeof(IRShaderIdentifier) == sizeof(ShaderIdentifierMetal), "'shaderGroupIdentifierSize' is the same for native and converted shaders");
#endif
static_assert(sizeof(RayDispatchArgumentsMetal) == 120, "Must match 'NriRayDispatchArguments' ('NRI.metal')");
static_assert(offsetof(RayDispatchArgumentsMetal, functions) == 96 && offsetof(RayDispatchArgumentsMetal, width) == 104, "Must match 'NriRayDispatchArguments' ('NRI.metal')");

// Converted vertex shaders read stage-in attributes from "kIRStageInAttributeStartIndex + reflected attribute index"
constexpr uint32_t CONVERTED_VERTEX_ATTRIBUTE_BASE = 11;
constexpr uint32_t CONVERTED_VERTEX_ATTRIBUTE_NUM = 20;
static_assert(CONVERTED_VERTEX_ATTRIBUTE_BASE + CONVERTED_VERTEX_ATTRIBUTE_NUM == 31, "'MTLVertexDescriptor' has 31 attributes");

// Argument table slots of internal shaders ("Shaders/InternalMetal.metal"). "CmdClearAttachments" uses "INTERNAL_SLOT_CONSTANTS" in the
// app's argument table, it must not overlap resource heap, sampler heap and root slots. It shares a slot with "ARGUMENT_SLOT_MULTIVIEW",
// which is rebound by the next draw (the pipeline becomes dirty)
constexpr uint32_t INTERNAL_SLOT_KERNEL_CONSTANTS = 0; // indirect draw preparation
constexpr uint32_t INTERNAL_SLOT_CONSTANTS = 3;
constexpr uint32_t INTERNAL_SLOT_CLEAR_VALUE = 4;
constexpr uint32_t INTERNAL_SLOT_CLEAR_OFFSET = 5; // 3D slice or typed buffer element offset
constexpr uint32_t INTERNAL_SLOT_TEXTURE = 0;

static_assert(INTERNAL_SLOT_CONSTANTS > ARGUMENT_SLOT_ROOT, "'INTERNAL_SLOT_CONSTANTS' must not overlap heap and root slots");

// Reserved DXIL register spaces
constexpr uint32_t DRAW_EMULATION_SPACE = 999;    // "NRI_BASE_ATTRIBUTES_EMULATION_SPACE" in "NRI.hlsl"
constexpr uint32_t FRAMEBUFFER_FETCH_SPACE = 998; // input attachments

// Descriptor table entry ("IRDescriptorTableEntry" / "NriDescriptorEntry")
struct DescriptorEntryMetal {
    uint64_t bufferAddress; // buffer GPU address or sampler resource ID
    uint64_t resourceId;    // texture resource ID
    uint64_t metadata;      // see "NRI.metal"
};

static_assert(sizeof(DescriptorEntryMetal) == 24, "Metal Shader Converter descriptor ABI changed");

constexpr uint64_t DESCRIPTOR_ENTRY_SIZE = sizeof(DescriptorEntryMetal);

// Converted shader, a private format for "PipelineCacheMetal" entries and Metal converter bundles (little-endian): the header, then data at offsets
// from the start (within "size"): 4-byte aligned "ConvertedVertexInputMetal" array, null-terminated strings and the 8-byte aligned metallib
constexpr uint32_t CONVERTED_SHADER_MAGIC = 0x5343524E; // "NRCS"
constexpr uint32_t CONVERTED_SHADER_VERSION = 1;
constexpr uint32_t CONVERTED_SHADER_SAMPLER_LOD_BIAS = 1 << 0;
constexpr uint32_t CONVERTED_SHADER_DUAL_SOURCE_BLENDING = 1 << 1;

struct ConvertedVertexInputMetal {
    uint32_t nameOffset;     // lower-case semantic name and index, i.e. "texcoord1" (reflection "vertex_inputs[].name")
    uint32_t attributeIndex; // reflection "vertex_inputs[].index", less than "CONVERTED_VERTEX_ATTRIBUTE_NUM"
};

struct ConvertedShaderHeaderMetal {
    uint32_t magic;
    uint32_t version;
    uint64_t rootSignatureHash;
    uint32_t size;
    StageBits stage;
    uint32_t flags; // "CONVERTED_SHADER_*"
    uint32_t gpuFamily;
    uint32_t inputTopology;
    uint32_t sampleMask;
    uint32_t threadGroupSize[3];
    uint32_t payloadSize;
    uint32_t entryPointOffset;
    uint32_t functionNameOffset;
    uint32_t vertexInputOffset;
    uint32_t vertexInputNum;
    uint32_t metallibOffset;
    uint32_t metallibSize;
};

static_assert(sizeof(ConvertedShaderHeaderMetal) == 80 && sizeof(ConvertedVertexInputMetal) == 8, "Converted shader layout is fixed");

// "DispatchRaysIndirectDesc" is read by "NriPrepareRaysIndirect" and matches "IRDispatchRaysDescriptor"
static_assert(offsetof(DispatchRaysIndirectDesc, width) == 88 && sizeof(DispatchRaysIndirectDesc) == 104, "'NriPrepareRaysIndirect' layout mismatch");
#if NRI_ENABLE_METAL_SHADER_CONVERTER
static_assert(sizeof(DispatchRaysIndirectDesc) == sizeof(IRDispatchRaysDescriptor), "'DispatchRaysIndirectDesc' must match 'IRDispatchRaysDescriptor'");
static_assert(offsetof(DispatchRaysIndirectDesc, width) == offsetof(IRDispatchRaysDescriptor, Width), "'DispatchRaysIndirectDesc' must match 'IRDispatchRaysDescriptor'");
#endif

// Texture atomics: 32-bit "R32Uint" and "R32Sint", 64-bit min/max "RG32Uint" (Apple8+)
static inline bool IsAtomicFormat(MTL::Device& device, Format format) {
    if (format == Format::RG32_UINT)
        return device.supportsFamily(MTL::GPUFamilyApple8);

    return format == Format::R32_UINT || format == Format::R32_SINT;
}

// Metal 4 function descriptor for a library function, optionally specialized with function constants and / or renamed
// (a unique name is required for visible functions of different libraries linked into one pipeline). Owned by the caller
static inline MTL4::FunctionDescriptor* NewFunctionDescriptor(MTL::Library* library, const char* name, const MTL::FunctionConstantValues* constants = nullptr, const char* specializedName = nullptr) {
    MTL4::LibraryFunctionDescriptor* function = MTL4::LibraryFunctionDescriptor::alloc()->init();
    function->setLibrary(library);
    function->setName(NS::String::string(name, NS::UTF8StringEncoding));

    if (!constants && !specializedName)
        return function;

    MTL4::SpecializedFunctionDescriptor* specialized = MTL4::SpecializedFunctionDescriptor::alloc()->init();
    specialized->setFunctionDescriptor(function);
    function->release();

    if (constants)
        specialized->setConstantValues(constants);

    if (specializedName)
        specialized->setSpecializedName(NS::String::string(specializedName, NS::UTF8StringEncoding));

    return specialized;
}

} // namespace nri

#include "DeviceMetal.h"
