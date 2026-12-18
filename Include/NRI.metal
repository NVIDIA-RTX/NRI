// © 2026 NVIDIA Corporation

#ifndef NRI_METAL
#define NRI_METAL

/*
Native Metal shader ABI (metallib shaders, not converted from DXIL).

Argument table:
    buffer(0)       - resource heap, "NriDescriptorEntry" array
    buffer(1)       - sampler heap, "NriDescriptorEntry" array
    buffer(2)       - root data (see below)
    buffer(3)       - "NriMultiview" (multiview pipelines only) or "NriRayDispatchArguments" (ray tracing pipelines only)
    buffer(4-5)     - reserved (converted shaders)
    buffer(6 + N)   - vertex stream with "bindingSlot = N"
    attribute(i)    - "VertexInputDesc::attributes[i]" (array order)
    color(i)        - input attachment "i" (i.e. "float4 value [[color(1)]]")

Descriptors ("NriDescriptorEntry", declare heaps and tables as arrays of argument-buffer structures with typed fields):
  - buffer: "bufferAddress" - GPU address (view offset applied), "metadata" - see "NriGetBufferSize"
  - typed buffer: "resourceId" - "texture_buffer", "bufferAddress" and "metadata" as for buffers
  - texture: "resourceId"
  - sampler: "bufferAddress" - "sampler", "metadata" - mip bias (see "NriGetSamplerMipBias")
  - acceleration structure: "bufferAddress" - "NriAccelerationStructureHeader"

Root data (buffer(2)), declare a matching "constant" structure including padding:
  - "uint baseVertex, baseInstance" - if "ENABLE_DRAW_PARAMETERS_EMULATION" is set and the layout has "VERTEX_SHADER" stage
  - "uint drawIndex" - if "ENABLE_DRAW_INDEX_EMULATION" is set and the layout has "VERTEX_SHADER" stage
  - root constants, tightly packed
  - root descriptors (GPU addresses), aligned to 8 bytes
  - per descriptor set: a pointer to its resource table, then a pointer to its sampler table (each only if the set has such ranges,
    "MUTABLE" and "INPUT_ATTACHMENT" ranges don't count)
  - a pointer to the root sampler table ("NriDescriptorEntry" per root sampler), if "rootSamplerNum != 0"
  - the whole block is padded to 16 bytes
  - within a table ranges keep declaration order, the variable-sized range goes last (offsets don't depend on the allocated count),
    "MUTABLE" and "INPUT_ATTACHMENT" ranges keep their slots

Draw parameters:
  - "[[vertex_id]]" and "[[instance_id]]" include the base vertex / instance: subtract "[[base_vertex]]" / "[[base_instance]]"
    (or the root data fields) to get zero-based NRI IDs
  - "drawIndex" is 0 for direct "Draw" calls

Multiview:
  - "[[amplification_id]]" indexes "NriMultiview::viewIndices", which stores the view indices of the set bits of the view mask
    (sparse masks are supported)
  - "LAYER_BASED" and "VIEWPORT_BASED" offsets are applied by Metal, "FLEXIBLE" shaders write "[[render_target_array_index]]"
    and/or "[[viewport_array_index]]" themselves

Textures:
  - 1D textures are height-one 2D textures: use "texture2d(_array)", Y = 0 for reads / writes, normalized Y = 0.5 for sampling
  - 3D shader views expose the full depth of their mips, "TextureViewDesc" slice ranges apply only to attachments and storage clears

Sample mask:
  - fragment shaders opt into "MultisampleDesc::sampleMask" by combining "NriApplyPipelineSampleMask(shaderMask)" into their
    "[[sample_mask]]" output, otherwise a non-default "sampleMask" makes pipeline creation return "UNSUPPORTED"
  - function constant index 65535 is reserved

Ray tracing:
  - an acceleration-structure descriptor points to a 64-byte header ("IRRaytracingAccelerationStructureGPUHeader" compatible),
    written by TLAS builds and copies. Bind it as "constant NriAccelerationStructureHeader*"
  - inline ray tracing: use "metal::raytracing::intersector" with "NriAccelerationStructureHeader::accelerationStructure"
  - ray tracing pipelines accept DXIL (converted) or native shaders, not both in one pipeline
  - native shaders of all stages (ray generation, miss, closest-hit, any-hit, intersection, callable) are visible functions with
    the "NriRayFunction" signature, called through a visible function table:
        [[visible]] void Raygen(thread NriRayContext& context, thread uchar* payload)
    NRI's dispatch kernel calls ray generation with a null "payload". Ray generation declares its payload as a local
    variable and passes it to "NriTraceRay", which calls any-hit, closest-hit or miss shaders with it. Those cast "payload"
    to the same structure ("thread Payload& p = *(thread Payload*)payload"), up to "RayTracingPipelineDesc::rayPayloadMaxSize".
    Callable shaders get the "parameter" of "NriCallShader" as "payload". Intersection shaders get a null "payload"
  - visible functions can't bind arguments: "NriRayContext" carries the resource heap, sampler heap and root data
    ("buffer(0-2)" of the dispatch kernel) and the dispatch index / size. Hit and miss shaders also get "NriRayContext::currentRay",
    closest-hit, any-hit and intersection shaders get "NriRayContext::hit", closest-hit and any-hit shaders get hit attributes
    ("NriGetHitAttributes", "float2" barycentrics for triangles)
  - intersection shaders report hits with "NriReportHit", any-hit shaders call "NriIgnoreHit" or "NriAcceptHitAndEndSearch" and return
  - "NriTraceRay" is DXR "TraceRay" (all "NRI_RAY_FLAG_*" flags), it can be called from ray generation, closest-hit and miss
    shaders, "NriCallShader" is DXR "CallShader". Recursion is limited by "RayTracingPipelineDesc::recursionMaxDepth"
  - shader binding table records start with "NriShaderIdentifier" ("shaderGroupIdentifierSize" bytes, written by
    "WriteShaderGroupIdentifiers"). The hit record index follows DXR: "TopLevelInstance::shaderBindingTableRecordOffset"
    + "rayContributionToHitGroupIndex" + geometry index * "multiplierForGeometryContributionToHitGroupIndex"
  - inline record constants follow the identifier; read them with "NriGetShaderRecordData<T>(context)".
    The structure must match "RayTracingPipelineDesc::shaderRecord.size" and the HLSL constant-buffer layout
  - "CmdDispatchRays" and "CmdDispatchRaysIndirect" are supported
*/

#include <metal_stdlib>
#include <metal_raytracing>

struct NriDescriptorEntry {
    ulong bufferAddress;
    ulong resourceId;
    ulong metadata;
};

struct NriMultiview {
    uint viewIndices[32];
};

struct NriAccelerationStructureHeader {
    metal::raytracing::instance_acceleration_structure accelerationStructure;
    constant uint* instanceContributions; // indexed by the instance index, not by the user instance ID
    ulong reserved[6];
};

static_assert(sizeof(NriDescriptorEntry) == 24, "Descriptor ABI mismatch");
static_assert(sizeof(NriAccelerationStructureHeader) == 64, "Acceleration structure header ABI mismatch");

// Buffer metadata: bits 0-31 - view size in bytes, bits 32-39 - typed buffer element offset, bit 63 - typed buffer
inline uint NriGetBufferSize(ulong metadata) {
    return uint(metadata);
}

// "texture_buffer" views start at an aligned offset (the alignment depends on the device and format): add this to typed buffer element indices
inline uint NriGetTypedBufferElementOffset(ulong metadata) {
    return uint(metadata >> 32) & 0xFF;
}

// Pass as "metal::bias" when sampling with implicit LOD. 0 on Apple10+, where the sampler applies "mipBias" itself
// (earlier GPUs ignore "MTLSamplerDescriptor::lodBias")
inline float NriGetSamplerMipBias(ulong metadata) {
    return as_type<float>(uint(metadata));
}

constant uint NriPipelineSampleMask [[function_constant(65535)]];

inline uint NriApplyPipelineSampleMask(uint shaderSampleMask = 0xFFFFFFFFu) {
    return shaderSampleMask & NriPipelineSampleMask;
}

// Ray tracing pipelines (native shaders)
struct NriRayContext;

typedef void NriRayFunction(thread NriRayContext& context, thread uchar* payload);

// "shaderGroupIdentifierSize" bytes, the same size as "IRShaderIdentifier" (converted shaders). Handles are visible function table indices, 0 - none
struct NriShaderIdentifier {
    ulong intersectionShaderHandle; // hit groups with an intersection shader
    ulong shaderHandle;             // ray generation, miss, callable or closest-hit shader
    ulong anyHitShaderHandle;       // hit groups with an any-hit shader
    ulong reserved;
};

struct NriShaderTable {
    ulong startAddress;
    ulong size;
    ulong stride;
};

// "buffer(3)" of ray tracing pipelines
struct NriRayDispatchArguments {
    NriShaderTable raygen;
    NriShaderTable miss;
    NriShaderTable hit;
    NriShaderTable callable;
    metal::visible_function_table<NriRayFunction> functions;
    uint width;
    uint height;
    uint depth;
    uint padding;
};

// DXR "HIT_KIND_*"
constant uint NRI_HIT_KIND_TRIANGLE_FRONT_FACE = 0xFE;
constant uint NRI_HIT_KIND_TRIANGLE_BACK_FACE = 0xFF;

// DXR "D3D12_RAYTRACING_MAX_ATTRIBUTE_SIZE_IN_BYTES"
constant uint NRI_HIT_ATTRIBUTES_MAX_SIZE = 32;

// The current hit: the committed one in closest-hit, the candidate in any-hit and intersection ("distance" is the closest so far there)
struct NriHitInfo {
    float distance;        // "RayTCurrent"
    uint instanceIndex;    // "InstanceIndex"
    uint instanceId;       // "InstanceID", "TopLevelInstance::instanceId"
    uint primitiveIndex;   // "PrimitiveIndex"
    uint geometryIndex;    // "GeometryIndex"
    uint hitKind;          // "HitKind", "NRI_HIT_KIND_*" for triangles or the value passed to "NriReportHit"
};

// Any-hit results ("NriRayContext::internal.status")
constant uint NRI_HIT_STATUS_ACCEPT = 0;
constant uint NRI_HIT_STATUS_IGNORE = 1;
constant uint NRI_HIT_STATUS_ACCEPT_AND_END_SEARCH = 2;

// "NriTraceRay" state, used by "NriReportHit", "NriIgnoreHit" and "NriAcceptHitAndEndSearch"
struct NriRayContextInternal {
    thread uchar* payload; // the payload of the ray being traced
    ulong anyHitShaderHandle;
    uint status;           // any-hit: "NRI_HIT_STATUS_*", intersection: the number of hits accepted by "NriReportHit"
    uint isOpaque;
    uint rayFlags;
    uint isEndSearch;
};

struct NriRayContext {
    alignas(32) uchar attributes[NRI_HIT_ATTRIBUTES_MAX_SIZE]; // closest-hit and any-hit: hit attributes ("float2" barycentrics for triangles)
    metal::raytracing::ray currentRay; // "WorldRayOrigin", "WorldRayDirection", "RayTMin" (hit, miss and intersection shaders)
    uint3 dispatchIndex;              // "DispatchRaysIndex"
    uint3 dispatchDimensions;         // "DispatchRaysDimensions"
    NriRayContextInternal internal;
    constant NriDescriptorEntry* resourceHeap; // "buffer(0)", cast to the shader's heap structure
    constant NriDescriptorEntry* samplerHeap;  // "buffer(1)"
    constant uchar* rootData;                  // "buffer(2)", cast to the shader's root data structure
    constant uchar* shaderRecordData;          // inline constants of the current shader binding table record
    constant NriRayDispatchArguments* arguments;
    NriHitInfo hit; // closest-hit, any-hit and intersection shaders
    uint rayFlags;  // "RayFlags"
};

static_assert(__builtin_offsetof(NriRayContext, attributes) % 32 == 0, "Hit attributes must be aligned to 32 bytes");
static_assert(sizeof(NriShaderIdentifier) == 32, "Shader identifier ABI mismatch");
static_assert(sizeof(NriRayDispatchArguments) == 120, "Ray dispatch arguments ABI mismatch");
static_assert(__builtin_offsetof(NriRayDispatchArguments, functions) == 96 && __builtin_offsetof(NriRayDispatchArguments, width) == 104, "Ray dispatch arguments ABI mismatch");

// DXR "RAY_FLAG_*"
constant uint NRI_RAY_FLAG_NONE = 0x00;
constant uint NRI_RAY_FLAG_FORCE_OPAQUE = 0x01;
constant uint NRI_RAY_FLAG_FORCE_NON_OPAQUE = 0x02;
constant uint NRI_RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH = 0x04;
constant uint NRI_RAY_FLAG_SKIP_CLOSEST_HIT_SHADER = 0x08;
constant uint NRI_RAY_FLAG_CULL_BACK_FACING_TRIANGLES = 0x10;
constant uint NRI_RAY_FLAG_CULL_FRONT_FACING_TRIANGLES = 0x20;
constant uint NRI_RAY_FLAG_CULL_OPAQUE = 0x40;
constant uint NRI_RAY_FLAG_CULL_NON_OPAQUE = 0x80;
constant uint NRI_RAY_FLAG_SKIP_TRIANGLES = 0x100;
constant uint NRI_RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES = 0x200;

inline constant NriShaderIdentifier* NriGetShaderRecord(NriShaderTable table, uint index) {
    return (constant NriShaderIdentifier*)(table.startAddress + ulong(index) * table.stride);
}

template <typename T>
inline constant T& NriGetShaderRecordData(thread const NriRayContext& context) {
    return *(constant T*)context.shaderRecordData;
}

// Hit attributes ("float2" barycentrics for triangles, the structure passed to "NriReportHit" for procedural primitives)
template <typename T>
inline thread T& NriGetHitAttributes(thread NriRayContext& context) {
    static_assert(sizeof(T) <= NRI_HIT_ATTRIBUTES_MAX_SIZE, "Hit attributes are limited to 32 bytes");
    return *(thread T*)context.attributes;
}

// Any-hit shaders: DXR "IgnoreHit" and "AcceptHitAndEndSearch" (they don't return, "return" after calling them)
inline void NriIgnoreHit(thread NriRayContext& context) {
    context.internal.status = NRI_HIT_STATUS_IGNORE;
}

inline void NriAcceptHitAndEndSearch(thread NriRayContext& context) {
    context.internal.status = NRI_HIT_STATUS_ACCEPT_AND_END_SEARCH;
}

// Opaque candidates and candidates without an any-hit shader are accepted directly
inline uint _NriRunAnyHit(thread NriRayContext& candidate) {
    if (candidate.internal.isOpaque || !candidate.internal.anyHitShaderHandle)
        return NRI_HIT_STATUS_ACCEPT;

    candidate.internal.status = NRI_HIT_STATUS_ACCEPT;
    candidate.arguments->functions[candidate.internal.anyHitShaderHandle](candidate, candidate.internal.payload);

    return candidate.internal.status;
}

// Equivalent to DXR "ReportHit" in an intersection shader. Returns true on acceptance and updates the closest hit's distance, kind and attributes
template <typename T>
inline bool NriReportHit(thread NriRayContext& context, float distance, uint hitKind, thread const T& attributes) {
    static_assert(sizeof(T) <= NRI_HIT_ATTRIBUTES_MAX_SIZE, "Hit attributes are limited to 32 bytes");

    if (context.internal.isEndSearch || distance < context.currentRay.min_distance || distance > context.hit.distance)
        return false;

    NriRayContext candidate = context;
    candidate.hit.distance = distance;
    candidate.hit.hitKind = hitKind;
    *(thread T*)candidate.attributes = attributes;

    const uint status = _NriRunAnyHit(candidate);

    if (status == NRI_HIT_STATUS_IGNORE)
        return false;

    context.hit.distance = distance;
    context.hit.hitKind = hitKind;

    for (uint i = 0; i < NRI_HIT_ATTRIBUTES_MAX_SIZE; i++)
        context.attributes[i] = candidate.attributes[i];

    context.internal.status++;
    context.internal.isEndSearch = status == NRI_HIT_STATUS_ACCEPT_AND_END_SEARCH || (context.internal.rayFlags & NRI_RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH);

    return true;
}

// DXR "TraceRay": runs intersection and any-hit shaders of candidates, then calls the closest-hit or miss shader with "payload".
// Can be called from ray generation, closest-hit and miss shaders, up to "RayTracingPipelineDesc::recursionMaxDepth" levels.
// The caller's context is not modified
inline void NriTraceRay(thread NriRayContext& context, constant NriAccelerationStructureHeader& accelerationStructure, uint rayFlags,
    uint instanceInclusionMask, uint rayContributionToHitGroupIndex, uint multiplierForGeometryContributionToHitGroupIndex,
    uint missShaderIndex, metal::raytracing::ray r, thread uchar* payload) {
    using namespace metal::raytracing;

    intersection_params params;
    params.accept_any_intersection((rayFlags & NRI_RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH) != 0);

    if (rayFlags & NRI_RAY_FLAG_FORCE_OPAQUE)
        params.force_opacity(forced_opacity::opaque);
    else if (rayFlags & NRI_RAY_FLAG_FORCE_NON_OPAQUE)
        params.force_opacity(forced_opacity::non_opaque);

    if (rayFlags & NRI_RAY_FLAG_CULL_BACK_FACING_TRIANGLES)
        params.set_triangle_cull_mode(triangle_cull_mode::back);
    else if (rayFlags & NRI_RAY_FLAG_CULL_FRONT_FACING_TRIANGLES)
        params.set_triangle_cull_mode(triangle_cull_mode::front);

    if (rayFlags & NRI_RAY_FLAG_CULL_OPAQUE)
        params.set_opacity_cull_mode(opacity_cull_mode::opaque);
    else if (rayFlags & NRI_RAY_FLAG_CULL_NON_OPAQUE)
        params.set_opacity_cull_mode(opacity_cull_mode::non_opaque);

    if (rayFlags & NRI_RAY_FLAG_SKIP_TRIANGLES)
        params.set_geometry_cull_mode(geometry_cull_mode::triangle);
    else if (rayFlags & NRI_RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES)
        params.set_geometry_cull_mode(geometry_cull_mode::bounding_box);

    intersection_query<triangle_data, instancing> query(r, accelerationStructure.accelerationStructure, instanceInclusionMask, params);

    NriRayContext callee = context;
    callee.currentRay = r;
    callee.rayFlags = rayFlags;
    callee.hit.distance = r.max_distance;
    callee.internal.payload = payload;
    callee.internal.rayFlags = rayFlags;
    callee.internal.isEndSearch = 0;

    uchar committedAttributes[NRI_HIT_ATTRIBUTES_MAX_SIZE] = {};
    uint committedHitKind = 0;

    // Opaque triangles are committed by the query, non-opaque triangles and all bounding boxes are returned as candidates
    while (query.next()) {
        const uint instanceIndex = query.get_candidate_instance_id();
        const uint geometryIndex = query.get_candidate_geometry_id();
        const uint hitIndex = accelerationStructure.instanceContributions[instanceIndex] + rayContributionToHitGroupIndex
            + geometryIndex * multiplierForGeometryContributionToHitGroupIndex;
        constant NriShaderIdentifier* record = NriGetShaderRecord(context.arguments->hit, hitIndex);

        NriRayContext candidate = callee;
        candidate.shaderRecordData = (constant uchar*)(record + 1);
        candidate.hit.distance = query.get_committed_intersection_type() == intersection_type::none ? r.max_distance : query.get_committed_distance();
        candidate.hit.instanceIndex = instanceIndex;
        candidate.hit.instanceId = query.get_candidate_user_instance_id();
        candidate.hit.primitiveIndex = query.get_candidate_primitive_id();
        candidate.hit.geometryIndex = geometryIndex;
        candidate.internal.anyHitShaderHandle = record->anyHitShaderHandle;
        candidate.internal.status = 0;

        bool isEndSearch = false;

        if (query.get_candidate_intersection_type() == intersection_type::triangle) {
            candidate.internal.isOpaque = 0; // non-opaque, otherwise it would be committed by the query
            candidate.hit.distance = query.get_candidate_triangle_distance();
            candidate.hit.hitKind = query.is_candidate_triangle_front_facing() ? NRI_HIT_KIND_TRIANGLE_FRONT_FACE : NRI_HIT_KIND_TRIANGLE_BACK_FACE;
            *(thread float2*)candidate.attributes = query.get_candidate_triangle_barycentric_coord();

            const uint status = _NriRunAnyHit(candidate);

            if (status != NRI_HIT_STATUS_IGNORE) {
                query.commit_triangle_intersection();

                committedHitKind = candidate.hit.hitKind;

                for (uint i = 0; i < NRI_HIT_ATTRIBUTES_MAX_SIZE; i++)
                    committedAttributes[i] = candidate.attributes[i];

                isEndSearch = status == NRI_HIT_STATUS_ACCEPT_AND_END_SEARCH || (rayFlags & NRI_RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH);
            }
        } else if (record->intersectionShaderHandle) {
            candidate.internal.isOpaque = !query.is_candidate_non_opaque_bounding_box();
            context.arguments->functions[record->intersectionShaderHandle](candidate, nullptr);

            if (candidate.internal.status) {
                query.commit_bounding_box_intersection(candidate.hit.distance);

                committedHitKind = candidate.hit.hitKind;

                for (uint i = 0; i < NRI_HIT_ATTRIBUTES_MAX_SIZE; i++)
                    committedAttributes[i] = candidate.attributes[i];

                isEndSearch = candidate.internal.isEndSearch;
            }
        }

        if (isEndSearch)
            query.abort();
    }

    constant NriShaderIdentifier* record = nullptr;
    const intersection_type type = query.get_committed_intersection_type();

    if (type != intersection_type::none) {
        if (rayFlags & NRI_RAY_FLAG_SKIP_CLOSEST_HIT_SHADER)
            return;

        const uint instanceIndex = query.get_committed_instance_id();
        const uint geometryIndex = query.get_committed_geometry_id();

        callee.hit.distance = query.get_committed_distance();
        callee.hit.instanceIndex = instanceIndex;
        callee.hit.instanceId = query.get_committed_user_instance_id();
        callee.hit.primitiveIndex = query.get_committed_primitive_id();
        callee.hit.geometryIndex = geometryIndex;

        if (type == intersection_type::triangle) {
            callee.hit.hitKind = query.is_committed_triangle_front_facing() ? NRI_HIT_KIND_TRIANGLE_FRONT_FACE : NRI_HIT_KIND_TRIANGLE_BACK_FACE;
            *(thread float2*)callee.attributes = query.get_committed_triangle_barycentric_coord(); // opaque triangles are never candidates
        } else {
            callee.hit.hitKind = committedHitKind;

            for (uint i = 0; i < NRI_HIT_ATTRIBUTES_MAX_SIZE; i++)
                callee.attributes[i] = committedAttributes[i];
        }

        const uint hitIndex = accelerationStructure.instanceContributions[instanceIndex] + rayContributionToHitGroupIndex
            + geometryIndex * multiplierForGeometryContributionToHitGroupIndex;
        record = NriGetShaderRecord(context.arguments->hit, hitIndex);
    } else
        record = NriGetShaderRecord(context.arguments->miss, missShaderIndex);

    callee.shaderRecordData = (constant uchar*)(record + 1);
    if (record->shaderHandle)
        context.arguments->functions[record->shaderHandle](callee, payload);
}

// DXR "CallShader": calls the callable shader at "shaderIndex" in the callable shader table with "parameter" as its "payload"
inline void NriCallShader(thread NriRayContext& context, uint shaderIndex, thread uchar* parameter) {
    constant NriShaderIdentifier* record = NriGetShaderRecord(context.arguments->callable, shaderIndex);

    if (record->shaderHandle) {
        NriRayContext callee = context;
        callee.shaderRecordData = (constant uchar*)(record + 1);
        context.arguments->functions[record->shaderHandle](callee, parameter);
    }
}

#endif
