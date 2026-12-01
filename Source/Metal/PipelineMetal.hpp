// © 2026 NVIDIA Corporation

#if NRI_ENABLE_METAL_SHADER_CONVERTER
#    include <dlfcn.h>
#    include <mach-o/loader.h>
#endif

constexpr uint8_t VERTEX_ATTRIBUTE_UNUSED = 0xFF;

#if NRI_ENABLE_METAL_SHADER_CONVERTER
// Indexed by the "StageBits" bit index (from "INDEX_INPUT" to "CALLABLE_SHADER")
constexpr std::array<IRShaderStage, 18> g_IRShaderStages = {
    IRShaderStageInvalid,       // INDEX_INPUT
    IRShaderStageVertex,        // VERTEX_SHADER
    IRShaderStageHull,          // TESS_CONTROL_SHADER
    IRShaderStageDomain,        // TESS_EVALUATION_SHADER
    IRShaderStageGeometry,      // GEOMETRY_SHADER
    IRShaderStageAmplification, // TASK_SHADER
    IRShaderStageMesh,          // MESH_SHADER
    IRShaderStageFragment,      // FRAGMENT_SHADER
    IRShaderStageInvalid,       // DEPTH_STENCIL_ATTACHMENT
    IRShaderStageInvalid,       // COLOR_ATTACHMENT
    IRShaderStageInvalid,       // SHADING_RATE_ATTACHMENT
    IRShaderStageCompute,       // COMPUTE_SHADER
    IRShaderStageRayGeneration, // RAYGEN_SHADER
    IRShaderStageMiss,          // MISS_SHADER
    IRShaderStageIntersection,  // INTERSECTION_SHADER
    IRShaderStageClosestHit,    // CLOSEST_HIT_SHADER
    IRShaderStageAnyHit,        // ANY_HIT_SHADER
    IRShaderStageCallable,      // CALLABLE_SHADER
};
NRI_VALIDATE_ARRAY(g_IRShaderStages);
static_assert((uint32_t)StageBits::CALLABLE_SHADER == 1u << 17, "Unexpected 'StageBits' layout");

static inline IRShaderStage GetIRShaderStage(StageBits stage) {
    const uint32_t index = (uint32_t)__builtin_ctz((uint32_t)stage);

    return index < g_IRShaderStages.size() ? g_IRShaderStages[index] : IRShaderStageInvalid;
}

// Stage-in synthesis for geometry/tessellation emulation. Vertex formats precede "R9_G9_B9_E5_UFLOAT", which Converter can't synthesize.
// "UNKNOWN" entries are rejected at pipeline creation
constexpr std::array<IRFormat, (size_t)Format::R9_G9_B9_E5_UFLOAT> g_IRVertexFormats = {
    IRFormatUnknown,           // UNKNOWN
    IRFormatR8Unorm,           // R8_UNORM
    IRFormatR8Snorm,           // R8_SNORM
    IRFormatR8Uint,            // R8_UINT
    IRFormatR8Sint,            // R8_SINT
    IRFormatR8G8Unorm,         // RG8_UNORM
    IRFormatR8G8Snorm,         // RG8_SNORM
    IRFormatR8G8Uint,          // RG8_UINT
    IRFormatR8G8Sint,          // RG8_SINT
    IRFormatB8G8R8A8Unorm,     // BGRA8_UNORM
    IRFormatUnknown,           // BGRA8_SRGB
    IRFormatR8G8B8A8Unorm,     // RGBA8_UNORM
    IRFormatUnknown,           // RGBA8_SRGB
    IRFormatR8G8B8A8Snorm,     // RGBA8_SNORM
    IRFormatR8G8B8A8Uint,      // RGBA8_UINT
    IRFormatR8G8B8A8Sint,      // RGBA8_SINT
    IRFormatR16Unorm,          // R16_UNORM
    IRFormatR16Snorm,          // R16_SNORM
    IRFormatR16Uint,           // R16_UINT
    IRFormatR16Sint,           // R16_SINT
    IRFormatR16Float,          // R16_SFLOAT
    IRFormatR16G16Unorm,       // RG16_UNORM
    IRFormatR16G16Snorm,       // RG16_SNORM
    IRFormatR16G16Uint,        // RG16_UINT
    IRFormatR16G16Sint,        // RG16_SINT
    IRFormatR16G16Float,       // RG16_SFLOAT
    IRFormatR16G16B16A16Unorm, // RGBA16_UNORM
    IRFormatR16G16B16A16Snorm, // RGBA16_SNORM
    IRFormatR16G16B16A16Uint,  // RGBA16_UINT
    IRFormatR16G16B16A16Sint,  // RGBA16_SINT
    IRFormatR16G16B16A16Float, // RGBA16_SFLOAT
    IRFormatR32Uint,           // R32_UINT
    IRFormatR32Sint,           // R32_SINT
    IRFormatR32Float,          // R32_SFLOAT
    IRFormatR32G32Uint,        // RG32_UINT
    IRFormatR32G32Sint,        // RG32_SINT
    IRFormatR32G32Float,       // RG32_SFLOAT
    IRFormatR32G32B32Uint,     // RGB32_UINT
    IRFormatR32G32B32Sint,     // RGB32_SINT
    IRFormatR32G32B32Float,    // RGB32_SFLOAT
    IRFormatR32G32B32A32Uint,  // RGBA32_UINT
    IRFormatR32G32B32A32Sint,  // RGBA32_SINT
    IRFormatR32G32B32A32Float, // RGBA32_SFLOAT
    IRFormatUnknown,           // B5_G6_R5_UNORM
    IRFormatUnknown,           // B5_G5_R5_A1_UNORM
    IRFormatUnknown,           // B4_G4_R4_A4_UNORM
    IRFormatR10G10B10A2Unorm,  // R10_G10_B10_A2_UNORM
    IRFormatUnknown,           // R10_G10_B10_A2_UINT (no Metal vertex format)
    IRFormatR11G11B10Float,    // R11_G11_B10_UFLOAT
};
NRI_VALIDATE_ARRAY(g_IRVertexFormats);

static inline IRFormat GetIRVertexFormat(Format format) {
    return (size_t)format < g_IRVertexFormats.size() ? g_IRVertexFormats[(size_t)format] : IRFormatUnknown;
}

#    if TARGET_OS_IPHONE && !TARGET_OS_MACCATALYST
constexpr IROperatingSystem CONVERTER_OPERATING_SYSTEM = IROperatingSystem_iOS; // no Converter for the simulator
#    else
constexpr IROperatingSystem CONVERTER_OPERATING_SYSTEM = IROperatingSystem_macOS;
#    endif

constexpr const char* CONVERTER_DEPLOYMENT_TARGET = "26.0.0"; // Metal 4

constexpr std::array<IRInputTopology, (size_t)Topology::MAX_NUM> g_InputTopologies = {
    IRInputTopologyPoint,    // POINT_LIST
    IRInputTopologyLine,     // LINE_LIST
    IRInputTopologyLine,     // LINE_STRIP
    IRInputTopologyTriangle, // TRIANGLE_LIST
    IRInputTopologyTriangle, // TRIANGLE_STRIP
    IRInputTopologyLine,     // LINE_LIST_WITH_ADJACENCY
    IRInputTopologyLine,     // LINE_STRIP_WITH_ADJACENCY
    IRInputTopologyTriangle, // TRIANGLE_LIST_WITH_ADJACENCY
    IRInputTopologyTriangle, // TRIANGLE_STRIP_WITH_ADJACENCY
    IRInputTopologyPatch,    // PATCH_LIST
};
NRI_VALIDATE_ARRAY(g_InputTopologies);

constexpr std::array<IRRuntimePrimitiveType, (size_t)Topology::MAX_NUM> g_EmulationPrimitives = {
    IRRuntimePrimitiveTypePoint,                  // POINT_LIST
    IRRuntimePrimitiveTypeLine,                   // LINE_LIST
    IRRuntimePrimitiveTypeLineStrip,              // LINE_STRIP
    IRRuntimePrimitiveTypeTriangle,               // TRIANGLE_LIST
    IRRuntimePrimitiveTypeTriangleStrip,          // TRIANGLE_STRIP
    IRRuntimePrimitiveTypeLineWithAdj,            // LINE_LIST_WITH_ADJACENCY
    IRRuntimePrimitiveTypeLineStripWithAdj,       // LINE_STRIP_WITH_ADJACENCY
    IRRuntimePrimitiveTypeTriangleWithAdj,        // TRIANGLE_LIST_WITH_ADJACENCY
    IRRuntimePrimitiveTypeTriangleWithAdj,        // TRIANGLE_STRIP_WITH_ADJACENCY (unsupported)
    IRRuntimePrimitiveType1ControlPointPatchlist, // PATCH_LIST
};
NRI_VALIDATE_ARRAY(g_EmulationPrimitives);

static inline IRGPUFamily GetIRGPUFamily(MTL::Device& device) {
    static constexpr std::pair<MTL::GPUFamily, IRGPUFamily> families[] = {
        {MTL::GPUFamilyApple10, IRGPUFamilyApple10},
        {MTL::GPUFamilyApple9, IRGPUFamilyApple9},
        {MTL::GPUFamilyApple8, IRGPUFamilyApple8},
        {MTL::GPUFamilyApple7, IRGPUFamilyApple7},
        {MTL::GPUFamilyApple6, IRGPUFamilyApple6},
    };

    for (const auto& family : families) {
        if (device.supportsFamily(family.first))
            return family.second;
    }

    return IRGPUFamilyMetal3;
}

// Samplers apply "mipBias" natively only on Apple10+, earlier GPUs take it from descriptor metadata (see "DescriptorMetal")
static inline IRCompatibilityFlags GetIRCompatibilityFlags(MTL::Device& device) {
    return device.supportsFamily(MTL::GPUFamilyApple10) ? IRCompatibilityFlagNone : IRCompatibilityFlagSamplerLODBias;
}

// Bump if NRI conversion settings change (converted shaders are persistent, see "PipelineCacheMetal")
constexpr uint32_t CONVERSION_REVISION = 1;

// Converted shaders are identified by the Converter header version and the "LC_UUID" of the loaded library
static inline uint64_t GetConverterHash(DeviceMetal& device) {
    static const uint64_t s_Hash = [&device] {
        const uint32_t version[] = {CONVERSION_REVISION, IR_VERSION_MAJOR, IR_VERSION_MINOR, IR_VERSION_PATCH};
        uint64_t hash = Fnv1a64(FNV_INIT, version, sizeof(version));

        Dl_info info = {};

        if (!dladdr((const void*)&IRCompilerCreate, &info) || !info.dli_fbase) {
            NRI_REPORT_WARNING(&device, "Metal Shader Converter image is unknown, cached conversions may be stale after a Converter update");

            return hash;
        }

        const mach_header_64* image = (const mach_header_64*)info.dli_fbase;
        const uint8_t* command = (const uint8_t*)(image + 1);

        for (uint32_t i = 0; image->magic == MH_MAGIC_64 && i < image->ncmds; i++) {
            load_command loadCommand = {};
            memcpy(&loadCommand, command, sizeof(loadCommand));

            if (loadCommand.cmd == LC_UUID) {
                uuid_command uuidCommand = {};
                memcpy(&uuidCommand, command, sizeof(uuidCommand));

                return Fnv1a64(hash, uuidCommand.uuid, sizeof(uuidCommand.uuid));
            }

            command += loadCommand.cmdsize;
        }

        NRI_REPORT_WARNING(&device, "Metal Shader Converter image has no 'LC_UUID', cached conversions may be stale after a Converter update");

        return hash;
    }();

    return s_Hash;
}

// Shared by graphics, compute and ray-tracing pipelines
static inline IRCompiler* CreateIRCompiler(MTL::Device& device, const PipelineLayoutMetal& layout) {
    IRCompiler* compiler = IRCompilerCreate();
    IRCompilerSetCompatibilityFlags(compiler, GetIRCompatibilityFlags(device));
    IRCompilerSetMinimumGPUFamily(compiler, GetIRGPUFamily(device));
    IRCompilerSetMinimumDeploymentTarget(compiler, CONVERTER_OPERATING_SYSTEM, CONVERTER_DEPLOYMENT_TARGET);
    IRCompilerSetGlobalRootSignature(compiler, layout.GetRootSignature());

    return compiler;
}

#endif

static inline bool IsDXIL(const ShaderDesc& shader) {
    return shader.size >= 4 && memcmp(shader.bytecode, "DXBC", 4) == 0;
}

// ShaderMake Metal converter bundle (see "NRIWrapperMetal.h")
static inline bool IsMetalBundle(const ShaderDesc& shader) {
    return shader.size >= 4 && memcmp(shader.bytecode, "SMMB", 4) == 0;
}

// DXIL or pre-converted DXIL (uses Converter's binding ABI)
static inline bool IsConvertedShader(const ShaderDesc& shader) {
    return IsDXIL(shader) || IsMetalBundle(shader);
}

struct ConvertedVertexInputDescMetal {
    const char* name;
    size_t nameLength;
    uint32_t attributeIndex;
};

// Fills "header" offsets and sizes, returns the metallib destination
static inline uint8_t* WriteConvertedShader(Vector<uint8_t>& storage, ConvertedShaderHeaderMetal& header, const char* entryPoint, const char* functionName, size_t functionNameLength,
    const ConvertedVertexInputDescMetal* vertexInputs, uint32_t vertexInputNum, size_t metallibSize) {
    auto append = [&](const char* string, size_t length) {
        const uint32_t offset = (uint32_t)storage.size();
        storage.insert(storage.end(), (const uint8_t*)string, (const uint8_t*)string + length);
        storage.push_back(0);

        return offset;
    };

    header.magic = CONVERTED_SHADER_MAGIC;
    header.version = CONVERTED_SHADER_VERSION;
    header.vertexInputOffset = sizeof(header);
    header.vertexInputNum = vertexInputNum;

    storage.resize(sizeof(header) + vertexInputNum * sizeof(ConvertedVertexInputMetal));
    header.entryPointOffset = append(entryPoint, strlen(entryPoint));
    header.functionNameOffset = append(functionName, functionNameLength);

    for (uint32_t i = 0; i < vertexInputNum; i++) {
        ConvertedVertexInputMetal vertexInput = {};
        vertexInput.nameOffset = append(vertexInputs[i].name, vertexInputs[i].nameLength);
        vertexInput.attributeIndex = vertexInputs[i].attributeIndex;

        memcpy(storage.data() + header.vertexInputOffset + i * sizeof(vertexInput), &vertexInput, sizeof(vertexInput));
    }

    storage.resize(Align(storage.size(), sizeof(uint64_t)));
    header.metallibOffset = (uint32_t)storage.size();
    header.metallibSize = (uint32_t)metallibSize;
    storage.resize(storage.size() + metallibSize);

    header.size = (uint32_t)storage.size();
    memcpy(storage.data(), &header, sizeof(header));

    return storage.data() + header.metallibOffset;
}

// Minimal reader for Converter reflection JSON. Values are "[begin, end)" spans, escaped strings are not supported
struct JsonValueMetal {
    const char* begin;
    const char* end;
};

static inline const char* SkipJsonSpaces(const char* s, const char* end) {
    while (s < end && (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n'))
        s++;

    return s;
}

// Returns the end of the value at "s" or "nullptr"
static inline const char* SkipJsonValue(const char* s, const char* end, uint32_t depth);

// Calls "callback(key, value)" for object members or "callback(value, value)" for array elements
template <typename F>
static inline bool ForEachJsonValue(JsonValueMetal container, F callback, uint32_t depth = 0) {
    const char* s = container.begin;

    if (s >= container.end || (*s != '{' && *s != '['))
        return false;

    const bool isObject = *s == '{';
    const char close = isObject ? '}' : ']';
    s = SkipJsonSpaces(s + 1, container.end);

    if (s < container.end && *s == close)
        return true;

    while (s < container.end) {
        JsonValueMetal key = {s, nullptr};

        if (isObject) {
            if (*s != '"')
                return false;

            key.end = SkipJsonValue(s, container.end, depth + 1);
            s = key.end ? SkipJsonSpaces(key.end, container.end) : container.end;

            if (s >= container.end || *s != ':')
                return false;

            s = SkipJsonSpaces(s + 1, container.end);
        }

        JsonValueMetal value = {s, SkipJsonValue(s, container.end, depth + 1)};

        if (!value.end || !callback(isObject ? key : value, value))
            return false;

        s = SkipJsonSpaces(value.end, container.end);

        if (s < container.end && *s == close)
            return true;

        if (s >= container.end || *s != ',')
            return false;

        s = SkipJsonSpaces(s + 1, container.end);
    }

    return false;
}

static inline const char* SkipJsonValue(const char* s, const char* end, uint32_t depth) {
    if (s >= end || depth > 16)
        return nullptr;

    if (*s == '"') {
        for (s++; s < end; s++) {
            if (*s == '\\')
                s++;
            else if (*s == '"')
                return s + 1;
        }

        return nullptr;
    }

    if (*s == '{' || *s == '[') {
        const char close = *s == '{' ? '}' : ']';
        const char* last = nullptr;

        if (!ForEachJsonValue({s, end}, [&](JsonValueMetal, JsonValueMetal value) { last = value.end; return true; }, depth))
            return nullptr;

        s = SkipJsonSpaces(last ? last : s + 1, end);

        return (s < end && *s == close) ? s + 1 : nullptr;
    }

    // Numbers and literals
    const char* begin = s;

    while (s < end && (isalnum((unsigned char)*s) || *s == '-' || *s == '+' || *s == '.'))
        s++;

    return s != begin ? s : nullptr;
}

static inline bool FindJsonMember(JsonValueMetal object, const char* name, JsonValueMetal& value) {
    const size_t nameLength = strlen(name);
    bool isFound = false;

    ForEachJsonValue(object, [&](JsonValueMetal key, JsonValueMetal member) {
        isFound = size_t(key.end - key.begin) == (nameLength + 2) && !memcmp(key.begin + 1, name, nameLength);

        if (isFound)
            value = member;

        return !isFound;
    });

    return isFound;
}

static inline bool GetJsonString(JsonValueMetal value, const char*& string, size_t& length) {
    if ((value.end - value.begin) < 2 || *value.begin != '"' || memchr(value.begin, '\\', value.end - value.begin))
        return false;

    string = value.begin + 1;
    length = value.end - value.begin - 2;

    return true;
}

static inline bool GetJsonUint(JsonValueMetal value, uint32_t& result) {
    const ptrdiff_t length = value.end - value.begin;
    uint64_t number = 0;

    if (length < 1 || length > 10)
        return false;

    for (const char* s = value.begin; s < value.end; s++) {
        if (*s < '0' || *s > '9')
            return false;

        number = number * 10 + uint64_t(*s - '0');
    }

    result = (uint32_t)number;

    return number <= UINT32_MAX;
}

static inline bool GetJsonMemberString(JsonValueMetal object, const char* name, const char*& string, size_t& length) {
    JsonValueMetal value = {};

    return FindJsonMember(object, name, value) && GetJsonString(value, string, length);
}

static inline bool GetJsonMemberUint(JsonValueMetal object, const char* name, uint32_t& result) {
    JsonValueMetal value = {};

    return FindJsonMember(object, name, value) && GetJsonUint(value, result);
}

static inline bool GetJsonMemberUints(JsonValueMetal object, const char* name, uint32_t* results, uint32_t num) {
    JsonValueMetal value = {};
    uint32_t i = 0;

    if (!FindJsonMember(object, name, value))
        return false;

    const bool isParsed = ForEachJsonValue(value, [&](JsonValueMetal, JsonValueMetal element) {
        return i < num && GetJsonUint(element, results[i++]);
    });

    return isParsed && i == num;
}

// Reflection names converted vertex inputs as lower-case "semantic name + semantic index", i.e. "texcoord1".
// Without reflected inputs the default slots (array order) are kept
static inline void MapConvertedVertexAttributes(const VertexInputDesc& vertexInput, const uint8_t* container, const ConvertedShaderHeaderMetal& header, uint8_t* slots) {
    if (!header.vertexInputNum)
        return;

    for (uint32_t i = 0; i < vertexInput.attributeNum; i++) {
        const VertexAttributeDesc& attribute = vertexInput.attributes[i];
        const char* semanticName = attribute.d3d.semanticName ? attribute.d3d.semanticName : "";
        const size_t semanticNameLength = strlen(semanticName);

        char semanticIndex[16];
        snprintf(semanticIndex, sizeof(semanticIndex), "%u", attribute.d3d.semanticIndex);

        slots[i] = VERTEX_ATTRIBUTE_UNUSED;

        for (uint32_t j = 0; j < header.vertexInputNum; j++) {
            ConvertedVertexInputMetal input = {};
            memcpy(&input, container + header.vertexInputOffset + j * sizeof(input), sizeof(input));

            const char* name = (const char*)container + input.nameOffset;

            if (!strncasecmp(name, semanticName, semanticNameLength) && !strcmp(name + semanticNameLength, semanticIndex)) {
                slots[i] = uint8_t(CONVERTED_VERTEX_ATTRIBUTE_BASE + input.attributeIndex);
                break;
            }
        }
    }
}

static inline bool IsDualSourceBlendFactor(BlendFactor factor) {
    return factor == BlendFactor::SRC1_COLOR || factor == BlendFactor::ONE_MINUS_SRC1_COLOR || factor == BlendFactor::SRC1_ALPHA || factor == BlendFactor::ONE_MINUS_SRC1_ALPHA;
}

static inline MTL::Size GetNativeThreadGroupSize(const ShaderDesc& shader) {
    // Validation requires non-zero sizes for native compute, mesh and task shaders
    return MTL::Size(std::max(shader.threadGroupSizeX, (Dim_t)1), std::max(shader.threadGroupSizeY, (Dim_t)1), std::max(shader.threadGroupSizeZ, (Dim_t)1));
}

constexpr std::array<MTL::BlendFactor, (size_t)BlendFactor::MAX_NUM> g_BlendFactors = {
    MTL::BlendFactorZero,                     // ZERO
    MTL::BlendFactorOne,                      // ONE
    MTL::BlendFactorSourceColor,              // SRC_COLOR
    MTL::BlendFactorOneMinusSourceColor,      // ONE_MINUS_SRC_COLOR
    MTL::BlendFactorDestinationColor,         // DST_COLOR
    MTL::BlendFactorOneMinusDestinationColor, // ONE_MINUS_DST_COLOR
    MTL::BlendFactorSourceAlpha,              // SRC_ALPHA
    MTL::BlendFactorOneMinusSourceAlpha,      // ONE_MINUS_SRC_ALPHA
    MTL::BlendFactorDestinationAlpha,         // DST_ALPHA
    MTL::BlendFactorOneMinusDestinationAlpha, // ONE_MINUS_DST_ALPHA
    MTL::BlendFactorBlendColor,               // CONSTANT_COLOR
    MTL::BlendFactorOneMinusBlendColor,       // ONE_MINUS_CONSTANT_COLOR
    MTL::BlendFactorBlendAlpha,               // CONSTANT_ALPHA
    MTL::BlendFactorOneMinusBlendAlpha,       // ONE_MINUS_CONSTANT_ALPHA
    MTL::BlendFactorSourceAlphaSaturated,     // SRC_ALPHA_SATURATE
    MTL::BlendFactorSource1Color,             // SRC1_COLOR
    MTL::BlendFactorOneMinusSource1Color,     // ONE_MINUS_SRC1_COLOR
    MTL::BlendFactorSource1Alpha,             // SRC1_ALPHA
    MTL::BlendFactorOneMinusSource1Alpha,     // ONE_MINUS_SRC1_ALPHA
};
NRI_VALIDATE_ARRAY(g_BlendFactors);

constexpr std::array<MTL::BlendOperation, (size_t)BlendOp::MAX_NUM> g_BlendOps = {
    MTL::BlendOperationAdd,             // ADD
    MTL::BlendOperationSubtract,        // SUBTRACT
    MTL::BlendOperationReverseSubtract, // REVERSE_SUBTRACT
    MTL::BlendOperationMin,             // MIN
    MTL::BlendOperationMax,             // MAX
};
NRI_VALIDATE_ARRAY(g_BlendOps);

constexpr std::array<MTL::StencilOperation, (size_t)StencilOp::MAX_NUM> g_StencilOps = {
    MTL::StencilOperationKeep,           // KEEP
    MTL::StencilOperationZero,           // ZERO
    MTL::StencilOperationReplace,        // REPLACE
    MTL::StencilOperationIncrementClamp, // INCREMENT_AND_CLAMP
    MTL::StencilOperationDecrementClamp, // DECREMENT_AND_CLAMP
    MTL::StencilOperationInvert,         // INVERT
    MTL::StencilOperationIncrementWrap,  // INCREMENT_AND_WRAP
    MTL::StencilOperationDecrementWrap,  // DECREMENT_AND_WRAP
};
NRI_VALIDATE_ARRAY(g_StencilOps);

constexpr std::array<MTL::CullMode, (size_t)CullMode::MAX_NUM> g_CullModes = {
    MTL::CullModeNone,  // NONE
    MTL::CullModeFront, // FRONT
    MTL::CullModeBack,  // BACK
};
NRI_VALIDATE_ARRAY(g_CullModes);

// Adjacency and patch topologies are drawn only via Converter geometry/tessellation emulation, which doesn't use these
constexpr std::array<MTL::PrimitiveType, (size_t)Topology::MAX_NUM> g_PrimitiveTypes = {
    MTL::PrimitiveTypePoint,         // POINT_LIST
    MTL::PrimitiveTypeLine,          // LINE_LIST
    MTL::PrimitiveTypeLineStrip,     // LINE_STRIP
    MTL::PrimitiveTypeTriangle,      // TRIANGLE_LIST
    MTL::PrimitiveTypeTriangleStrip, // TRIANGLE_STRIP
    MTL::PrimitiveTypeLine,          // LINE_LIST_WITH_ADJACENCY
    MTL::PrimitiveTypeLineStrip,     // LINE_STRIP_WITH_ADJACENCY
    MTL::PrimitiveTypeTriangle,      // TRIANGLE_LIST_WITH_ADJACENCY
    MTL::PrimitiveTypeTriangleStrip, // TRIANGLE_STRIP_WITH_ADJACENCY
    MTL::PrimitiveTypeTriangle,      // PATCH_LIST
};
NRI_VALIDATE_ARRAY(g_PrimitiveTypes);

constexpr std::array<MTL::PrimitiveTopologyClass, (size_t)Topology::MAX_NUM> g_TopologyClasses = {
    MTL::PrimitiveTopologyClassPoint,    // POINT_LIST
    MTL::PrimitiveTopologyClassLine,     // LINE_LIST
    MTL::PrimitiveTopologyClassLine,     // LINE_STRIP
    MTL::PrimitiveTopologyClassTriangle, // TRIANGLE_LIST
    MTL::PrimitiveTopologyClassTriangle, // TRIANGLE_STRIP
    MTL::PrimitiveTopologyClassLine,     // LINE_LIST_WITH_ADJACENCY
    MTL::PrimitiveTopologyClassLine,     // LINE_STRIP_WITH_ADJACENCY
    MTL::PrimitiveTopologyClassTriangle, // TRIANGLE_LIST_WITH_ADJACENCY
    MTL::PrimitiveTopologyClassTriangle, // TRIANGLE_STRIP_WITH_ADJACENCY
    MTL::PrimitiveTopologyClassTriangle, // PATCH_LIST
};
NRI_VALIDATE_ARRAY(g_TopologyClasses);

// A face with "CompareOp::NONE" keeps the default descriptor (always passes, keeps the value)
static inline void SetStencil(MTL::StencilDescriptor* dst, const StencilDesc& src) {
    if (src.compareOp == CompareOp::NONE)
        return;

    dst->setStencilCompareFunction(GetCompareMetal(src.compareOp));
    dst->setStencilFailureOperation(g_StencilOps[(uint32_t)src.failOp]);
    dst->setDepthStencilPassOperation(g_StencilOps[(uint32_t)src.passOp]);
    dst->setDepthFailureOperation(g_StencilOps[(uint32_t)src.depthFailOp]);
    dst->setReadMask(src.compareMask);
    dst->setWriteMask(src.writeMask);
}

// "TopLevelArgumentBuffer" must match the pipeline layout, descriptor table accesses must fit into tables
static inline bool IsRootSignatureMatching(const PipelineLayoutMetal& layout, JsonValueMetal reflection) {
    const Vector<RootArgumentMetal>& arguments = layout.GetRootArguments();
    JsonValueMetal value = {};
    size_t index = 0;

    bool isMatching = FindJsonMember(reflection, "TopLevelArgumentBuffer", value) && ForEachJsonValue(value, [&](JsonValueMetal, JsonValueMetal element) {
        if (index >= arguments.size())
            return false;

        const RootArgumentMetal& argument = arguments[index++];
        const char* type = nullptr;
        size_t typeLength = 0;
        uint32_t offset = 0;
        uint32_t size = 0;
        uint32_t registerIndex = 0;
        uint32_t space = 0;

        if (!GetJsonMemberString(element, "Type", type, typeLength) || !GetJsonMemberUint(element, "EltOffset", offset) || !GetJsonMemberUint(element, "Size", size))
            return false;

        if (!GetJsonMemberUint(element, "Slot", registerIndex) || !GetJsonMemberUint(element, "Space", space))
            return false;

        return typeLength == strlen(argument.type) && !memcmp(type, argument.type, typeLength) && offset == argument.offset && size == argument.size && registerIndex == argument.registerIndex && space == argument.space;
    });

    isMatching = isMatching && index == arguments.size();

    return isMatching && FindJsonMember(reflection, "UsedResources", value) && ForEachJsonValue(value, [&](JsonValueMetal, JsonValueMetal element) {
        uint32_t argumentIndex = 0;
        uint32_t tableOffset = 0;
        uint32_t tableLength = 0;

        if (!GetJsonMemberUint(element, "bindingIndex", argumentIndex) || !GetJsonMemberUint(element, "tableStartIndex", tableOffset) || !GetJsonMemberUint(element, "tableLength", tableLength))
            return false;

        if (argumentIndex >= arguments.size())
            return false;

        const RootArgumentMetal& argument = arguments[argumentIndex];

        if (tableOffset == UINT32_MAX)
            return argument.registerIndex != UINT32_MAX;

        if (argument.registerIndex != UINT32_MAX)
            return false;

        // Unbounded arrays have "UINT32_MAX" length
        return tableLength == UINT32_MAX ? tableOffset < argument.descriptorNum : tableOffset + (uint64_t)tableLength <= argument.descriptorNum;
    });
}

// Converter reflection "ShaderType"
static inline const char* GetReflectionShaderType(StageBits stage) {
    if (stage == StageBits::VERTEX_SHADER)
        return "Vertex";

    if (stage == StageBits::FRAGMENT_SHADER)
        return "Fragment";

    if (stage == StageBits::COMPUTE_SHADER)
        return "Compute";

    if (stage == StageBits::TASK_SHADER)
        return "Amplification";

    if (stage == StageBits::MESH_SHADER)
        return "Mesh";

    return nullptr;
}

// Bundles are structurally checked by validation. Converter settings, which are not reflected, can't be checked
static inline Result LoadMetalBundle(DeviceMetal& device, const PipelineLayoutMetal& layout, const ShaderDesc& shader, const ShaderLoadDescMetal& load, Vector<uint8_t>& storage) {
    uint32_t bundle[6] = {}; // "magic", "version", "metallibOffset", "metallibSize", "reflectionOffset", "reflectionSize"
    NRI_CHECK(shader.size >= sizeof(bundle), "Unexpected bundle size");
    memcpy(bundle, shader.bytecode, sizeof(bundle));

    // Converter options have no emulation, sample mask and input topology (validated)
    MaybeUnused(load);
    NRI_CHECK(!load.emulation, "Unexpected emulation");
    NRI_CHECK(shader.stage != StageBits::FRAGMENT_SHADER || load.sampleMask == ALL, "Unexpected sample mask");
    NRI_CHECK(shader.stage != StageBits::VERTEX_SHADER || load.topology != Topology::POINT_LIST, "Unexpected topology");

    const uint8_t* data = (const uint8_t*)shader.bytecode;
    const JsonValueMetal reflection = {(const char*)data + bundle[4], (const char*)data + bundle[4] + bundle[5]};
    const char* shaderType = GetReflectionShaderType(shader.stage);

    ConvertedShaderHeaderMetal header = {};
    header.stage = shader.stage;
    header.sampleMask = UINT32_MAX;
    header.threadGroupSize[0] = 1;
    header.threadGroupSize[1] = 1;
    header.threadGroupSize[2] = 1;

    std::array<ConvertedVertexInputDescMetal, CONVERTED_VERTEX_ATTRIBUTE_NUM> vertexInputs = {};
    uint32_t vertexInputNum = 0;
    const char* type = nullptr;
    const char* functionName = nullptr;
    size_t typeLength = 0;
    size_t functionNameLength = 0;
    JsonValueMetal state = {};

    bool isValid = shaderType && GetJsonMemberString(reflection, "ShaderType", type, typeLength) && typeLength == strlen(shaderType) && !memcmp(type, shaderType, typeLength);
    isValid = isValid && GetJsonMemberString(reflection, "EntryPoint", functionName, functionNameLength) && FindJsonMember(reflection, "state", state);

    if (isValid && shader.stage == StageBits::COMPUTE_SHADER)
        isValid = GetJsonMemberUints(state, "tg_size", header.threadGroupSize, 3);
    else if (isValid && (shader.stage == StageBits::MESH_SHADER || shader.stage == StageBits::TASK_SHADER))
        isValid = GetJsonMemberUints(state, "num_threads", header.threadGroupSize, 3) && GetJsonMemberUint(state, "max_payload_size_in_bytes", header.payloadSize);
    else if (isValid && shader.stage == StageBits::VERTEX_SHADER) {
        JsonValueMetal inputs = {};

        isValid = !FindJsonMember(state, "vertex_inputs", inputs) || ForEachJsonValue(inputs, [&](JsonValueMetal, JsonValueMetal input) {
            if (vertexInputNum == vertexInputs.size())
                return false;

            ConvertedVertexInputDescMetal& vertexInput = vertexInputs[vertexInputNum++];
            const bool isParsed = GetJsonMemberString(input, "name", vertexInput.name, vertexInput.nameLength) && GetJsonMemberUint(input, "index", vertexInput.attributeIndex);

            return isParsed && vertexInput.attributeIndex < CONVERTED_VERTEX_ATTRIBUTE_NUM;
        });
    }

    isValid = isValid && header.threadGroupSize[0] && header.threadGroupSize[1] && header.threadGroupSize[2];

    if (!isValid) {
        NRI_REPORT_ERROR(&device, "Metal converter bundle: the reflection is invalid or doesn't match 'stage'");

        return Result::INVALID_ARGUMENT;
    }

    if (!IsRootSignatureMatching(layout, reflection)) {
        NRI_REPORT_ERROR(&device, "Metal converter bundle: the root signature doesn't match the pipeline layout");

        return Result::INVALID_ARGUMENT;
    }

    const char* entryPoint = shader.entryPointName ? shader.entryPointName : "main";
    uint8_t* metallib = WriteConvertedShader(storage, header, entryPoint, functionName, functionNameLength, vertexInputs.data(), vertexInputNum, bundle[3]);
    memcpy(metallib, data + bundle[2], bundle[3]);

    return Result::SUCCESS;
}

// "failOnMiss" without a cache fails, since there is nothing to look up in
static inline MTL::ComputePipelineState* NewComputePipeline(DeviceMetal& device, const PipelineCache* cache, bool failOnMiss, const MTL4::ComputePipelineDescriptor* desc, const MTL4::PipelineStageDynamicLinkingDescriptor* linking, NS::Error** error) {
    if (cache)
        return ((PipelineCacheMetal*)cache)->NewComputePipeline(desc, linking, failOnMiss, error);

    if (failOnMiss)
        return nullptr;

    MTL4::Compiler* compiler = device.GetCompiler();

    return linking ? compiler->newComputePipelineState(desc, linking, nullptr, error) : compiler->newComputePipelineState(desc, nullptr, error);
}

static inline MTL::RenderPipelineState* NewRenderPipeline(DeviceMetal& device, const PipelineCache* cache, bool failOnMiss, const MTL4::PipelineDescriptor* desc, NS::Error** error) {
    if (cache)
        return ((PipelineCacheMetal*)cache)->NewRenderPipeline(desc, failOnMiss, error);

    if (failOnMiss)
        return nullptr;

    return device.GetCompiler()->newRenderPipelineState(desc, nullptr, error);
}

PipelineMetal::PipelineMetal(DeviceMetal& device)
    : m_Device(device), m_ShaderGroupIdentifiers(device.GetStdAllocator()) {
}

PipelineMetal::~PipelineMetal() {
    if (m_Render)
        m_Render->release();

    if (m_Compute)
        m_Compute->release();

    if (m_VisibleFunctionTable) {
        m_Device.RemoveResidency(m_VisibleFunctionTable);
        m_VisibleFunctionTable->release();
    }

    if (m_IntersectionFunctionTable) {
        m_Device.RemoveResidency(m_IntersectionFunctionTable);
        m_IntersectionFunctionTable->release();
    }

    if (m_DepthStencil)
        m_DepthStencil->release();
}

#if NRI_ENABLE_METAL_SHADER_CONVERTER
Result PipelineMetal::ConvertShader(const ShaderDesc& shader, const ShaderLoadDescMetal& load, Vector<uint8_t>& storage, const uint8_t*& container) {
    const IRShaderStage stage = GetIRShaderStage(shader.stage);

    if (stage == IRShaderStageInvalid)
        return Result::UNSUPPORTED;

    MTL::Device& device = *m_Device.GetNativeObject();
    const char* entryPoint = shader.entryPointName ? shader.entryPointName : "main";

    ConvertedShaderHeaderMetal header = {};
    header.version = CONVERTED_SHADER_VERSION;
    header.rootSignatureHash = m_Layout->GetRootSignatureHash();
    header.stage = shader.stage;
    header.flags = (GetIRCompatibilityFlags(device) & IRCompatibilityFlagSamplerLODBias) ? CONVERTED_SHADER_SAMPLER_LOD_BIAS : 0;
    header.gpuFamily = GetIRGPUFamily(device);
    header.inputTopology = IRInputTopologyUndefined;
    header.sampleMask = UINT32_MAX;
    header.threadGroupSize[0] = 1;
    header.threadGroupSize[1] = 1;
    header.threadGroupSize[2] = 1;

    // Stage-irrelevant settings stay default, so shared shaders are converted (and cached) once
    if (stage == IRShaderStageVertex && load.topology != Topology::MAX_NUM)
        header.inputTopology = g_InputTopologies[(uint32_t)load.topology];

    if (stage == IRShaderStageFragment) {
        if (load.sampleMask != ALL)
            header.sampleMask = load.sampleMask;

        if (load.dualSourceBlending)
            header.flags |= CONVERTED_SHADER_DUAL_SOURCE_BLENDING;
    }

    // Emulation stages depend on other stages and the vertex input layout, thus they are not cached
    PipelineCacheMetal* cache = load.emulation ? nullptr : load.cache;
    uint64_t key = 0;

    if (cache) {
        // Everything affecting the output
        const uint32_t settings[] = {header.version, (uint32_t)header.stage, (uint32_t)header.flags, header.gpuFamily, header.inputTopology, header.sampleMask, FRAMEBUFFER_FETCH_SPACE, (uint32_t)CONVERTER_OPERATING_SYSTEM};
        key = Fnv1a64(GetConverterHash(m_Device), settings, sizeof(settings));
        key = Fnv1a64(key, &header.rootSignatureHash, sizeof(header.rootSignatureHash));
        key = Fnv1a64(key, CONVERTER_DEPLOYMENT_TARGET, strlen(CONVERTER_DEPLOYMENT_TARGET) + 1);
        key = Fnv1a64(key, entryPoint, strlen(entryPoint) + 1);
        key = Fnv1a64(key, shader.bytecode, shader.size);

        // Entries are structurally valid (see "PipelineCacheMetal::Create"), a mismatch is a key collision
        size_t size = 0;

        if (cache->FindConvertedShader(key, container, size)) {
            ConvertedShaderHeaderMetal cached = {};
            memcpy(&cached, container, sizeof(cached));

            if (cached.stage == header.stage && cached.rootSignatureHash == header.rootSignatureHash && !strcmp((const char*)container + cached.entryPointOffset, entryPoint))
                return Result::SUCCESS;

            container = nullptr;
        }

        if (load.failOnCacheMiss)
            return Result::FAILURE;
    }

    IRCompiler* compiler = CreateIRCompiler(device, *m_Layout);
    IRCompilerSetFramebufferFetchResourceSpace(compiler, FRAMEBUFFER_FETCH_SPACE);
    IRCompilerEnableGeometryAndTessellationEmulation(compiler, load.emulation);
    IRCompilerSetSampleMask(compiler, header.sampleMask);

    // Required for point rendering
    if (header.inputTopology != IRInputTopologyUndefined)
        IRCompilerSetInputTopology(compiler, (IRInputTopology)header.inputTopology);

    if (header.flags & CONVERTED_SHADER_DUAL_SOURCE_BLENDING)
        IRCompilerSetDualSourceBlendingConfiguration(compiler, IRDualSourceBlendingConfigurationForceEnabled);

    if (load.stageInLibrary)
        IRCompilerSetStageInGenerationMode(compiler, IRStageInCodeGenerationModeUseSeparateStageInFunction);

    IRObject* input = IRObjectCreateFromDXIL((const uint8_t*)shader.bytecode, shader.size, IRBytecodeOwnershipNone);

    IRError* error = nullptr;
    IRObject* output = IRCompilerAllocCompileAndLink(compiler, entryPoint, input, &error);
    IRObjectDestroy(input);

    if (!output) {
        NRI_REPORT_ERROR(&m_Device, "DXIL conversion failed for '%s' (converter error %u)", entryPoint, error ? IRErrorGetCode(error) : 0);

        if (error)
            IRErrorDestroy(error);

        IRCompilerDestroy(compiler);

        return Result::FAILURE;
    }

    if (error)
        IRErrorDestroy(error);

    IRMetalLibBinary* binary = IRMetalLibBinaryCreate();
    IRShaderReflection* reflection = IRShaderReflectionCreate();
    IRVersionedVSInfo vertexInfo = {};
    bool hasVertexInfo = false;
    const char* functionName = nullptr;
    Result result = Result::SUCCESS;

    if (!IRObjectGetMetalLibBinary(output, stage, binary))
        result = Result::FAILURE;
    else if (IRObjectGetReflection(output, stage, reflection)) {
        functionName = IRShaderReflectionGetEntryPointFunctionName(reflection);

        if (stage == IRShaderStageCompute) {
            IRVersionedCSInfo info = {};

            if (IRShaderReflectionCopyComputeInfo(reflection, IRReflectionVersion_1_0, &info)) {
                memcpy(header.threadGroupSize, info.info_1_0.tg_size, sizeof(header.threadGroupSize));
                IRShaderReflectionReleaseComputeInfo(&info);
            }
        } else if (stage == IRShaderStageMesh) {
            IRVersionedMSInfo info = {};

            if (IRShaderReflectionCopyMeshInfo(reflection, IRReflectionVersion_1_0, &info)) {
                memcpy(header.threadGroupSize, info.info_1_0.num_threads, sizeof(header.threadGroupSize));
                header.payloadSize = info.info_1_0.max_payload_size_in_bytes;
                IRShaderReflectionReleaseMeshInfo(&info);
            }
        } else if (stage == IRShaderStageAmplification) {
            IRVersionedASInfo info = {};

            if (IRShaderReflectionCopyAmplificationInfo(reflection, IRReflectionVersion_1_0, &info)) {
                memcpy(header.threadGroupSize, info.info_1_0.num_threads, sizeof(header.threadGroupSize));
                header.payloadSize = info.info_1_0.max_payload_size_in_bytes;
                IRShaderReflectionReleaseAmplificationInfo(&info);
            }
        } else if (stage == IRShaderStageVertex) {
            hasVertexInfo = IRShaderReflectionCopyVertexInfo(reflection, IRReflectionVersion_1_0, &vertexInfo);

            if (hasVertexInfo) {
                m_GeometryConfig.gsVertexSizeInBytes = vertexInfo.info_1_0.vertex_output_size_in_bytes;
                m_TessellationConfig.vsOutputSizeInBytes = vertexInfo.info_1_0.vertex_output_size_in_bytes;
            }
        } else if (stage == IRShaderStageGeometry) {
            IRVersionedGSInfo info = {};

            if (IRShaderReflectionCopyGeometryInfo(reflection, IRReflectionVersion_1_0, &info)) {
                m_GeometryConfig.gsMaxInputPrimitivesPerMeshThreadgroup = info.info_1_0.max_input_primitives_per_mesh_threadgroup;
                m_TessellationConfig.gsMaxInputPrimitivesPerMeshThreadgroup = info.info_1_0.max_input_primitives_per_mesh_threadgroup;
                m_TessellationConfig.gsInstanceCount = info.info_1_0.instance_count;
                m_MeshPayloadSize = info.info_1_0.max_payload_size_in_bytes;
                IRShaderReflectionReleaseGeometryInfo(&info);
            }
        } else if (stage == IRShaderStageHull) {
            IRVersionedHSInfo info = {};

            if (IRShaderReflectionCopyHullInfo(reflection, IRReflectionVersion_1_0, &info)) {
                m_TessellationConfig.outputPrimitiveType = (IRRuntimeTessellatorOutputPrimitive)info.info_1_0.tessellator_output_primitive;
                m_TessellationConfig.hsMaxPatchesPerObjectThreadgroup = info.info_1_0.max_patches_per_object_threadgroup;
                m_TessellationConfig.hsInputControlPointCount = info.info_1_0.input_control_point_count;
                m_TessellationConfig.hsMaxObjectThreadsPerThreadgroup = info.info_1_0.max_object_threads_per_patch;
                m_TessellationConfig.hsMaxTessellationFactor = info.info_1_0.max_tessellation_factor;
                IRShaderReflectionReleaseHullInfo(&info);
            }
        } else if (stage == IRShaderStageDomain) {
            IRVersionedDSInfo info = {};

            if (IRShaderReflectionCopyDomainInfo(reflection, IRReflectionVersion_1_0, &info)) {
                if (!m_GeometryEmulation)
                    m_TessellationConfig.gsMaxInputPrimitivesPerMeshThreadgroup = info.info_1_0.max_input_prims_per_mesh_threadgroup;

                IRShaderReflectionReleaseDomainInfo(&info);
            }
        }
    }

    if (result == Result::SUCCESS && load.stageInLibrary) {
        IRVersionedInputLayoutDescriptor layout = {};
        layout.version = IRInputLayoutDescriptorVersion_1;
        layout.desc_1_0.numElements = load.vertexInput ? load.vertexInput->attributeNum : 0;

        for (uint32_t i = 0; i < layout.desc_1_0.numElements; i++) {
            const VertexAttributeDesc& attribute = load.vertexInput->attributes[i];
            const VertexStreamDesc& stream = load.vertexInput->streams[attribute.streamIndex];
            const bool perInstance = stream.stepRate == VertexStreamStepRate::PER_INSTANCE;

            layout.desc_1_0.semanticNames[i] = attribute.d3d.semanticName;
            const uint32_t instanceStepRate = stream.instanceStepRate ? stream.instanceStepRate : 1;
            layout.desc_1_0.inputElementDescs[i] = {attribute.d3d.semanticIndex, GetIRVertexFormat(attribute.format), stream.bindingSlot, attribute.offset, perInstance ? instanceStepRate : 0u, perInstance ? IRInputClassificationPerInstanceData : IRInputClassificationPerVertexData};
        }

        IRMetalLibBinary* stageIn = IRMetalLibBinaryCreate();

        if (IRMetalLibSynthesizeStageInFunction(compiler, reflection, &layout, stageIn)) {
            NS::Error* stageInError = nullptr;
            *load.stageInLibrary = device.newLibrary(IRMetalLibGetBytecodeData(stageIn), &stageInError);

            if (!*load.stageInLibrary) {
                NRI_REPORT_ERROR(&m_Device, "Metal stage-in library creation failed: %s", stageInError ? stageInError->localizedDescription()->utf8String() : "unknown error");
                result = Result::FAILURE;
            }
        } else
            result = Result::FAILURE;

        IRMetalLibBinaryDestroy(stageIn);
    }

    // Converted vertex shaders have at most "CONVERTED_VERTEX_ATTRIBUTE_NUM" inputs
    const uint32_t vertexInputNum = hasVertexInfo ? (uint32_t)vertexInfo.info_1_0.num_vertex_inputs : 0;

    if (result == Result::SUCCESS && vertexInputNum > CONVERTED_VERTEX_ATTRIBUTE_NUM) {
        NRI_REPORT_WARNING(&m_Device, "Converted vertex shaders support up to %u vertex inputs", CONVERTED_VERTEX_ATTRIBUTE_NUM);
        result = Result::UNSUPPORTED;
    }

    // Container
    if (result == Result::SUCCESS) {
        std::array<ConvertedVertexInputDescMetal, CONVERTED_VERTEX_ATTRIBUTE_NUM> vertexInputs = {};

        for (uint32_t i = 0; i < vertexInputNum; i++) {
            const IRVertexInputInfo_1_0& source = vertexInfo.info_1_0.vertex_inputs[i];
            const char* name = source.name ? source.name : "";

            vertexInputs[i] = {name, strlen(name), source.attributeIndex};
        }

        const char* name = functionName ? functionName : entryPoint;
        uint8_t* metallib = WriteConvertedShader(storage, header, entryPoint, name, strlen(name), vertexInputs.data(), vertexInputNum, IRMetalLibGetBytecodeSize(binary));
        IRMetalLibGetBytecode(binary, metallib);

        if (cache)
            cache->AddConvertedShader(key, storage.data(), storage.size());

        container = storage.data();
    }

    if (hasVertexInfo)
        IRShaderReflectionReleaseVertexInfo(&vertexInfo);

    IRShaderReflectionDestroy(reflection);
    IRMetalLibBinaryDestroy(binary);
    IRObjectDestroy(output);
    IRCompilerDestroy(compiler);

    return result;
}
#endif

Result PipelineMetal::LoadFunction(const ShaderDesc& shader, MTL::Library*& library, MTL4::FunctionDescriptor*& function, const ShaderLoadDescMetal& load) {
    const char* functionName = shader.entryPointName ? shader.entryPointName : "main";
    const uint8_t* bytecode = (const uint8_t*)shader.bytecode;
    size_t bytecodeSize = shader.size;
    const uint8_t* container = nullptr;
    Vector<uint8_t> storage(m_Device.GetStdAllocator()); // converted shader container, its size is known only after conversion

#if NRI_ENABLE_METAL_SHADER_CONVERTER
    if (IsDXIL(shader)) {
        const Result result = ConvertShader(shader, load, storage, container);

        if (result != Result::SUCCESS)
            return result;
    }
#else
    if (IsDXIL(shader)) {
        NRI_REPORT_ERROR(&m_Device, "DXIL requires Metal Shader Converter ('NRI_ENABLE_METAL_SHADER_CONVERTER'), pass a pre-converted shader instead");

        return Result::UNSUPPORTED;
    }
#endif

    if (IsMetalBundle(shader)) {
        const Result result = LoadMetalBundle(m_Device, *m_Layout, shader, load, storage);

        if (result != Result::SUCCESS)
            return result;

        container = storage.data();
    }

    if (container) {
        ConvertedShaderHeaderMetal header = {};
        memcpy(&header, container, sizeof(header));

        const MTL::Size threadGroup = MTL::Size(header.threadGroupSize[0], header.threadGroupSize[1], header.threadGroupSize[2]);

        if (header.stage == StageBits::COMPUTE_SHADER)
            m_ThreadGroup = threadGroup;
        else if (header.stage == StageBits::MESH_SHADER) {
            m_MeshGroup = threadGroup;
            m_MeshPayloadSize = std::max(m_MeshPayloadSize, header.payloadSize);
        } else if (header.stage == StageBits::TASK_SHADER) {
            m_TaskGroup = threadGroup;
            m_MeshPayloadSize = std::max(m_MeshPayloadSize, header.payloadSize);
        } else if (header.stage == StageBits::VERTEX_SHADER && load.vertexInput && load.vertexAttributeSlots)
            MapConvertedVertexAttributes(*load.vertexInput, container, header, load.vertexAttributeSlots);

        functionName = (const char*)container + header.functionNameOffset;
        bytecode = container + header.metallibOffset;
        bytecodeSize = header.metallibSize;
        m_Converted = true;
    }

    // Pipelines are built by "MTL4Compiler", but metallibs are still loaded by the device ("MTL4LibraryDescriptor" compiles source only)
    dispatch_data_t data = dispatch_data_create(bytecode, bytecodeSize, dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), DISPATCH_DATA_DESTRUCTOR_DEFAULT);

    NS::Error* error = nullptr;
    library = m_Device.GetNativeObject()->newLibrary(data, &error);
    dispatch_release(data);

    if (!library)
        NRI_REPORT_ERROR(&m_Device, "Metal library creation failed: %s", error ? error->localizedDescription()->utf8String() : "unknown error");

    // Native fragment shaders opt into the sample mask ABI by referencing "NriPipelineSampleMask" ("NRI.metal")
    bool unsupportedSampleMask = false;

    if (library) {
        if (!container && shader.stage == StageBits::FRAGMENT_SHADER) {
            MTL::Function* reflected = library->newFunction(NS::String::string(functionName, NS::UTF8StringEncoding));

            if (reflected) {
                constexpr NS::UInteger sampleMaskConstantIndex = 65535;

                auto* constant = (MTL::FunctionConstant*)reflected->functionConstantsDictionary()->object(NS::String::string("NriPipelineSampleMask", NS::UTF8StringEncoding));
                const bool conforms = constant && constant->index() == sampleMaskConstantIndex && constant->type() == MTL::DataTypeUInt;
                reflected->release();

                if (conforms) {
                    const uint32_t nativeSampleMask = load.sampleMask == ALL ? UINT32_MAX : load.sampleMask;

                    MTL::FunctionConstantValues* constants = MTL::FunctionConstantValues::alloc()->init();
                    constants->setConstantValue(&nativeSampleMask, MTL::DataTypeUInt, sampleMaskConstantIndex);
                    function = NewFunctionDescriptor(library, functionName, constants);
                    constants->release();
                } else if (load.sampleMask != ALL)
                    unsupportedSampleMask = true;
                else
                    function = NewFunctionDescriptor(library, functionName);
            } else
                NRI_REPORT_ERROR(&m_Device, "Metal entry point '%s' was not found", functionName);
        } else
            function = NewFunctionDescriptor(library, functionName);
    }

    if (!library)
        return Result::FAILURE;

    if (unsupportedSampleMask) {
        NRI_REPORT_WARNING(&m_Device, "'sampleMask' requires the native fragment shader to use the 'NriPipelineSampleMask' function constant");

        return Result::UNSUPPORTED;
    }

    return function ? Result::SUCCESS : Result::FAILURE;
}

Result PipelineMetal::Create(const ComputePipelineDesc& desc) {
    AutoreleasePoolMetal autoreleasePool; // "NS::Error" is autoreleased

    m_Layout = (const PipelineLayoutMetal*)desc.pipelineLayout;

    const bool failOnCacheMiss = desc.flags & ComputePipelineBits::FAIL_ON_CACHE_MISS;

    ShaderLoadDescMetal loadDesc = {};
    loadDesc.cache = (PipelineCacheMetal*)desc.cache;
    loadDesc.failOnCacheMiss = failOnCacheMiss;

    MTL::Library* library = nullptr;
    MTL4::FunctionDescriptor* function = nullptr;
    Result result = LoadFunction(desc.shader, library, function, loadDesc);

    if (result == Result::SUCCESS) {
        if (!m_Converted)
            m_ThreadGroup = GetNativeThreadGroupSize(desc.shader);

        // Dispatches always use the pipeline threadgroup size
        MTL4::ComputePipelineDescriptor* pipelineDesc = MTL4::ComputePipelineDescriptor::alloc()->init();
        pipelineDesc->setComputeFunctionDescriptor(function);
        pipelineDesc->setRequiredThreadsPerThreadgroup(m_ThreadGroup);

        NS::Error* error = nullptr;
        m_Compute = NewComputePipeline(m_Device, desc.cache, failOnCacheMiss, pipelineDesc, nullptr, &error);

        if (!m_Compute) {
            result = Result::FAILURE;

            if (!failOnCacheMiss)
                NRI_REPORT_ERROR(&m_Device, "Metal compute pipeline creation failed: %s", error ? error->localizedDescription()->utf8String() : "unknown error");
        }

        pipelineDesc->release();
    }

    if (function)
        function->release();

    if (library)
        library->release();

    return result;
}

// Ray tracing pipelines take either DXIL shaders (Converter's DXR emulation ABI, conversions are not cached) or native metallibs ("NRI.metal" native
// ray tracing ABI), not both. Both use the same visible function table layout and 32-byte shader identifiers ("shaderGroupIdentifierSize")

static_assert(sizeof(ShaderIdentifierMetal) == 32, "'shaderGroupIdentifierSize' is the same for native and converted shaders");
#if NRI_ENABLE_METAL_SHADER_CONVERTER
static_assert(sizeof(IRShaderIdentifier) == sizeof(ShaderIdentifierMetal), "'shaderGroupIdentifierSize' is the same for native and converted shaders");
#endif

// Visible function table: slot 0 is "null", shader "i" is at "1 + i", intersection / any-hit function of hit group "i" is at "1 + shaderNum + i".
// Visible functions are renamed to "nri_rt_<slot>", since entry points of different shaders may have the same name
static inline void GetVisibleFunctionName(size_t slot, char (&name)[32]) {
    snprintf(name, sizeof(name), "nri_rt_%zu", slot);
}

Result PipelineMetal::Create(const RayTracingPipelineDesc& desc) {
    const ShaderLibraryDesc& shaderLibrary = *desc.shaderLibrary;

    uint32_t dxilNum = 0;
    for (uint32_t i = 0; i < shaderLibrary.shaderNum; i++) {
        if (IsDXIL(shaderLibrary.shaders[i]))
            dxilNum++;
        else if (IsMetalBundle(shaderLibrary.shaders[i])) {
            NRI_REPORT_WARNING(&m_Device, "Ray tracing pipelines take DXIL or native metallib shaders, not pre-converted bundles");

            return Result::UNSUPPORTED;
        }
    }

    if (dxilNum == 0)
        return CreateNativeRayTracing(desc);

    if (dxilNum != shaderLibrary.shaderNum) {
        NRI_REPORT_WARNING(&m_Device, "Ray tracing pipelines can't mix DXIL and native shaders");

        return Result::UNSUPPORTED;
    }

#if NRI_ENABLE_METAL_SHADER_CONVERTER
    return CreateConvertedRayTracing(desc);
#else
    NRI_REPORT_WARNING(&m_Device, "DXIL ray tracing shaders require Metal Shader Converter ('NRI_ENABLE_METAL_SHADER_CONVERTER')");

    return Result::UNSUPPORTED;
#endif
}

// The compute function is "nri_ray_dispatch" ("InternalMetal.metal"), the app's shaders are statically linked visible functions
Result PipelineMetal::CreateNativeRayTracing(const RayTracingPipelineDesc& desc) {
    const ShaderLibraryDesc& shaderLibrary = *desc.shaderLibrary;

    bool hasCallable = false;
    bool hasIntersection = false;

    for (uint32_t i = 0; i < shaderLibrary.shaderNum; i++) {
        const StageBits stage = shaderLibrary.shaders[i].stage;
        const uint32_t bits = (uint32_t)stage;

        if (!(stage & StageBits::RAY_TRACING_SHADERS) || (bits & (bits - 1)) != 0) {
            NRI_REPORT_WARNING(&m_Device, "'shaderLibrary->shaders[%u].stage' must be a single ray tracing stage", i);

            return Result::INVALID_ARGUMENT;
        }

        hasCallable |= stage == StageBits::CALLABLE_SHADER;
        hasIntersection |= stage == StageBits::INTERSECTION_SHADER;
    }

    // Shader group identifiers: shader indices are 1-based, i.e. the visible function table slot
    m_ShaderGroupIdentifiers.resize(desc.shaderGroupNum * sizeof(ShaderIdentifierMetal));

    for (uint32_t i = 0; i < desc.shaderGroupNum; i++) {
        ShaderIdentifierMetal identifier = {};

        for (uint32_t index : desc.shaderGroups[i].shaderIndices) {
            if (!index)
                continue;

            if (index > shaderLibrary.shaderNum) {
                NRI_REPORT_WARNING(&m_Device, "'shaderGroups[%u].shaderIndices' is out of range", i);

                return Result::INVALID_ARGUMENT;
            }

            const StageBits stage = shaderLibrary.shaders[index - 1].stage;
            uint64_t& handle = stage == StageBits::INTERSECTION_SHADER ? identifier.intersectionShaderHandle
                : stage == StageBits::ANY_HIT_SHADER                    ? identifier.anyHitShaderHandle
                                                                        : identifier.shaderHandle;

            if (handle) {
                NRI_REPORT_WARNING(&m_Device, "'shaderGroups[%u]' has more than one shader of a stage", i);

                return Result::INVALID_ARGUMENT;
            }

            handle = index;
        }

        memcpy(m_ShaderGroupIdentifiers.data() + i * sizeof(identifier), &identifier, sizeof(identifier));
    }

    AutoreleasePoolMetal autoreleasePool; // "NS::Error" is autoreleased

    m_Layout = (const PipelineLayoutMetal*)desc.pipelineLayout;
    m_Converted = false;
    m_ThreadGroup = MTL::Size(8, 8, 1);

    const uint32_t shaderNum = shaderLibrary.shaderNum;
    Scratch<MTL::Library*> libraries = NRI_ALLOCATE_SCRATCH(m_Device, MTL::Library*, shaderNum);
    Scratch<MTL4::FunctionDescriptor*> functions = NRI_ALLOCATE_SCRATCH(m_Device, MTL4::FunctionDescriptor*, shaderNum);
    std::fill_n((MTL::Library**)libraries, shaderNum, nullptr);
    std::fill_n((MTL4::FunctionDescriptor**)functions, shaderNum, nullptr);

    Result result = Result::SUCCESS;

    // Shaders
    for (uint32_t i = 0; i < shaderNum && result == Result::SUCCESS; i++) {
        const ShaderDesc& shader = shaderLibrary.shaders[i];
        const char* entry = shader.entryPointName ? shader.entryPointName : "main";

        dispatch_data_t data = dispatch_data_create(shader.bytecode, (size_t)shader.size, dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), DISPATCH_DATA_DESTRUCTOR_DEFAULT);

        NS::Error* error = nullptr;
        libraries[i] = m_Device.GetNativeObject()->newLibrary(data, &error);
        dispatch_release(data);

        if (!libraries[i]) {
            NRI_REPORT_ERROR(&m_Device, "Metal library creation failed for '%s': %s", entry, error ? error->localizedDescription()->utf8String() : "unknown error");
            result = Result::FAILURE;
            break;
        }

        MTL::Function* reflected = libraries[i]->newFunction(NS::String::string(entry, NS::UTF8StringEncoding));
        const bool isVisible = reflected && reflected->functionType() == MTL::FunctionTypeVisible;

        if (reflected)
            reflected->release();

        if (!isVisible) {
            NRI_REPORT_ERROR(&m_Device, "Native ray tracing entry point '%s' was not found or is not a '[[visible]]' function", entry);
            result = Result::FAILURE;
            break;
        }

        char visibleName[32];
        GetVisibleFunctionName(i, visibleName);
        functions[i] = NewFunctionDescriptor(libraries[i], entry, nullptr, visibleName);
    }

    // Pipeline
    MTL4::FunctionDescriptor* dispatchFunction = result == Result::SUCCESS ? m_Device.GetInternalShaders().NewRayDispatchFunction() : nullptr;

    if (result == Result::SUCCESS) {
        MTL4::StaticLinkingDescriptor* linking = MTL4::StaticLinkingDescriptor::alloc()->init();
        linking->setFunctionDescriptors(NS::Array::array((const NS::Object* const*)(MTL4::FunctionDescriptor**)functions, shaderNum));

        MTL4::ComputePipelineDescriptor* pipelineDesc = MTL4::ComputePipelineDescriptor::alloc()->init();
        pipelineDesc->setComputeFunctionDescriptor(dispatchFunction);
        pipelineDesc->setStaticLinkingDescriptor(linking);

        // Call depth: ray generation, then per recursion level a closest-hit or miss shader, or an intersection shader and the any-hit shader
        // it calls ("NriReportHit"), plus one. Callable shaders get 2 more levels
        const uint32_t recursionDepth = std::max(desc.recursionMaxDepth, 1u);
        const uint32_t callStackDepth = 2 + recursionDepth + (hasIntersection ? 1 : 0) + (hasCallable ? 2 : 0);

        MTL4::PipelineStageDynamicLinkingDescriptor* dynamicLinking = MTL4::PipelineStageDynamicLinkingDescriptor::alloc()->init();
        dynamicLinking->setMaxCallStackDepth(callStackDepth);

        const bool failOnCacheMiss = desc.flags & RayTracingPipelineBits::FAIL_ON_CACHE_MISS;

        NS::Error* error = nullptr;
        m_Compute = NewComputePipeline(m_Device, desc.cache, failOnCacheMiss, pipelineDesc, dynamicLinking, &error);

        if (!m_Compute) {
            result = Result::FAILURE;

            if (!failOnCacheMiss)
                NRI_REPORT_ERROR(&m_Device, "Metal native ray-tracing pipeline creation failed: %s", error ? error->localizedDescription()->utf8String() : "unknown error");
        }

        dynamicLinking->release();
        pipelineDesc->release();
        linking->release();
    }

    // Visible function table
    if (result == Result::SUCCESS) {
        MTL::VisibleFunctionTableDescriptor* tableDesc = MTL::VisibleFunctionTableDescriptor::alloc()->init();
        tableDesc->setFunctionCount(shaderNum + 1);
        m_VisibleFunctionTable = m_Compute->newVisibleFunctionTable(tableDesc);
        tableDesc->release();

        if (m_VisibleFunctionTable) {
            m_Device.AddResidency(m_VisibleFunctionTable); // released in the destructor

            for (uint32_t i = 0; i < shaderNum; i++) {
                char name[32];
                GetVisibleFunctionName(i, name);

                m_VisibleFunctionTable->setFunction(m_Compute->functionHandle(NS::String::string(name, NS::UTF8StringEncoding)), i + 1);
            }
        } else
            result = Result::OUT_OF_MEMORY;
    }

    // Cleanup
    if (dispatchFunction)
        dispatchFunction->release();

    for (uint32_t i = 0; i < shaderNum; i++) {
        if (functions[i])
            functions[i]->release();

        if (libraries[i])
            libraries[i]->release();
    }

    return result;
}

NRI_INLINE Result PipelineMetal::WriteShaderGroupIdentifiers(uint32_t baseShaderGroupIndex, uint32_t shaderGroupNum, uint32_t dstStride, void* dst) const {
    const uint8_t* src = m_ShaderGroupIdentifiers.data() + baseShaderGroupIndex * sizeof(ShaderIdentifierMetal);
    uint8_t* destination = (uint8_t*)dst;

    for (uint32_t i = 0; i < shaderGroupNum; i++) {
        memcpy(destination, src, sizeof(ShaderIdentifierMetal));
        src += sizeof(ShaderIdentifierMetal);
        destination += dstStride;
    }

    return Result::SUCCESS;
}

#if NRI_ENABLE_METAL_SHADER_CONVERTER

Result PipelineMetal::CreateConvertedRayTracing(const RayTracingPipelineDesc& desc) {
    const ShaderLibraryDesc& shaderLibrary = *desc.shaderLibrary;

    AutoreleasePoolMetal autoreleasePool; // "NS::Error" is autoreleased

    m_Layout = (const PipelineLayoutMetal*)desc.pipelineLayout;
    m_Converted = true;

    const uint32_t slotNum = shaderLibrary.shaderNum + desc.shaderGroupNum;
    Scratch<MTL::Library*> libraries = NRI_ALLOCATE_SCRATCH(m_Device, MTL::Library*, slotNum);
    Scratch<MTL4::FunctionDescriptor*> functions = NRI_ALLOCATE_SCRATCH(m_Device, MTL4::FunctionDescriptor*, slotNum);
    std::fill_n((MTL::Library**)libraries, slotNum, nullptr);
    std::fill_n((MTL4::FunctionDescriptor**)functions, slotNum, nullptr);

    IRRayTracingPipelineConfiguration* configuration = IRRayTracingPipelineConfigurationCreate();
    IRRayTracingPipelineConfigurationSetMaxAttributeSizeInBytes(configuration, desc.rayHitAttributeMaxSize);
    IRRayTracingPipelineConfigurationSetMaxRecursiveDepth(configuration, (int)desc.recursionMaxDepth);
    IRRayTracingPipelineConfigurationSetRayGenerationCompilationMode(configuration, IRRayGenerationCompilationVisibleFunction);
    IRRayTracingPipelineConfigurationSetIntersectionFunctionCompilationMode(configuration, IRIntersectionFunctionCompilationVisibleFunction);

    IRRaytracingPipelineFlags flags = IRRaytracingPipelineFlagNone;

    if (desc.flags & RayTracingPipelineBits::SKIP_TRIANGLES)
        flags = (IRRaytracingPipelineFlags)(flags | IRRaytracingPipelineFlagSkipTriangles);

    if (desc.flags & RayTracingPipelineBits::SKIP_AABBS)
        flags = (IRRaytracingPipelineFlags)(flags | IRRaytracingPipelineFlagSkipProceduralPrimitives);
    IRRayTracingPipelineConfigurationSetPipelineFlags(configuration, flags);

    IRCompiler* compiler = CreateIRCompiler(*m_Device.GetNativeObject(), *m_Layout);
    IRCompilerSetRayTracingPipelineConfiguration(compiler, configuration);

    auto reportConversionError = [&](const char* name, IRError* error) {
        m_Device.ReportMessage(Message::ERROR, Result::FAILURE, __FILE__, __LINE__, "DXIL ray-tracing conversion failed for '%s' (converter error %u)", name, error ? IRErrorGetCode(error) : 0);
    };

    // A missing function is reported by pipeline creation
    auto loadBinary = [&](IRMetalLibBinary* binary, const char* name, MTL::Library*& library, MTL4::FunctionDescriptor*& function, const char* specializedName = nullptr) {
        NS::Error* error = nullptr;
        library = m_Device.GetNativeObject()->newLibrary(IRMetalLibGetBytecodeData(binary), &error);

        if (!library) {
            m_Device.ReportMessage(Message::ERROR, Result::FAILURE, __FILE__, __LINE__, "Metal library creation failed for '%s': %s", name, error ? error->localizedDescription()->utf8String() : "unknown error");

            return false;
        }

        function = NewFunctionDescriptor(library, name, nullptr, specializedName);

        return true;
    };

    // Compiles "output" to a Metal function, using the reflected entry point name
    auto loadOutput = [&](IRObject* output, IRShaderStage stage, const char* entry, size_t slot) {
        IRMetalLibBinary* binary = IRMetalLibBinaryCreate();
        IRShaderReflection* reflection = IRShaderReflectionCreate();

        const char* name = entry;

        if (IRObjectGetReflection(output, stage, reflection)) {
            const char* reflectedName = IRShaderReflectionGetEntryPointFunctionName(reflection);

            if (reflectedName)
                name = reflectedName;
        }

        char visibleName[32];
        GetVisibleFunctionName(slot, visibleName);

        bool isLoaded = IRObjectGetMetalLibBinary(output, stage, binary) && loadBinary(binary, name, libraries[slot], functions[slot], visibleName);

        IRShaderReflectionDestroy(reflection);
        IRMetalLibBinaryDestroy(binary);

        return isLoaded;
    };

    Result result = Result::SUCCESS;

    // Ray generation, miss, closest-hit and callable shaders
    for (uint32_t i = 0; i < shaderLibrary.shaderNum && result == Result::SUCCESS; i++) {
        const ShaderDesc& shader = shaderLibrary.shaders[i];

        // Intersection and any-hit shaders are combined per hit group below
        if (shader.stage == StageBits::INTERSECTION_SHADER || shader.stage == StageBits::ANY_HIT_SHADER)
            continue;

        // Closest-hit shaders of procedural hit groups read user-defined attributes, the converter needs the hit group type
        if (shader.stage == StageBits::CLOSEST_HIT_SHADER) {
            bool isProcedural = false;

            for (uint32_t j = 0; j < desc.shaderGroupNum; j++) {
                const uint32_t* indices = desc.shaderGroups[j].shaderIndices;
                bool hasShader = false;
                bool hasIntersection = false;

                for (uint32_t k = 0; k < 3; k++) {
                    hasShader |= indices[k] == i + 1;
                    hasIntersection |= indices[k] && shaderLibrary.shaders[indices[k] - 1].stage == StageBits::INTERSECTION_SHADER;
                }

                isProcedural |= hasShader && hasIntersection;
            }

            IRCompilerSetHitgroupType(compiler, isProcedural ? IRHitGroupTypeProceduralPrimitive : IRHitGroupTypeTriangles);
        }

        const char* entry = shader.entryPointName ? shader.entryPointName : "main";
        IRObject* input = IRObjectCreateFromDXIL((const uint8_t*)shader.bytecode, shader.size, IRBytecodeOwnershipNone);
        IRError* error = nullptr;
        IRObject* output = IRCompilerAllocCompileAndLink(compiler, entry, input, &error);

        if (!output) {
            reportConversionError(entry, error);
            result = Result::FAILURE;
        } else if (!loadOutput(output, GetIRShaderStage(shader.stage), entry, i))
            result = Result::FAILURE;

        if (error)
            IRErrorDestroy(error);

        if (output)
            IRObjectDestroy(output);
        IRObjectDestroy(input);
    }

    // Hit groups with intersection and / or any-hit shaders
    for (uint32_t i = 0; i < desc.shaderGroupNum && result == Result::SUCCESS; i++) {
        const ShaderDesc* intersection = nullptr;
        const ShaderDesc* anyHit = nullptr;

        for (uint32_t index : desc.shaderGroups[i].shaderIndices) {
            if (!index)
                continue;

            const ShaderDesc& shader = shaderLibrary.shaders[index - 1];

            if (shader.stage == StageBits::INTERSECTION_SHADER)
                intersection = &shader;
            else if (shader.stage == StageBits::ANY_HIT_SHADER)
                anyHit = &shader;
        }

        if (!intersection && !anyHit)
            continue;

        const char* intersectionEntry = intersection ? (intersection->entryPointName ? intersection->entryPointName : "main") : nullptr;
        const char* anyHitEntry = anyHit ? (anyHit->entryPointName ? anyHit->entryPointName : "main") : nullptr;
        IRObject* intersectionIR = intersection ? IRObjectCreateFromDXIL((const uint8_t*)intersection->bytecode, intersection->size, IRBytecodeOwnershipNone) : nullptr;
        IRObject* anyHitIR = anyHit ? IRObjectCreateFromDXIL((const uint8_t*)anyHit->bytecode, anyHit->size, IRBytecodeOwnershipNone) : nullptr;

        IRCompilerSetHitgroupType(compiler, intersection ? IRHitGroupTypeProceduralPrimitive : IRHitGroupTypeTriangles);

        // Any-hit shaders of triangle hit groups are compiled alone ("combining" without an intersection shader fails with "IRErrorCodeInvalidRaytracingAttribute")
        IRError* error = nullptr;
        IRObject* output = intersection ? IRCompilerAllocCombineCompileAndLink(compiler, intersectionEntry, intersectionIR, anyHitEntry, anyHitIR, &error)
                                        : IRCompilerAllocCompileAndLink(compiler, anyHitEntry, anyHitIR, &error);

        const uint32_t slot = shaderLibrary.shaderNum + i;
        const char* entry = intersection ? intersectionEntry : anyHitEntry;

        if (!output) {
            reportConversionError(entry, error);
            result = Result::FAILURE;
        } else if (!loadOutput(output, intersection ? IRShaderStageIntersection : IRShaderStageAnyHit, entry, slot))
            result = Result::FAILURE;

        if (error)
            IRErrorDestroy(error);

        if (output)
            IRObjectDestroy(output);

        if (intersectionIR)
            IRObjectDestroy(intersectionIR);

        if (anyHitIR)
            IRObjectDestroy(anyHitIR);
    }

    // Synthesized ray dispatch kernel and indirect intersection functions
    MTL::Library* dispatchLibrary = nullptr;
    MTL4::FunctionDescriptor* dispatchFunction = nullptr;

    if (result == Result::SUCCESS) {
        IRMetalLibBinary* binary = IRMetalLibBinaryCreate();

        if (!IRMetalLibSynthesizeIndirectRayDispatchFunction(compiler, binary) || !loadBinary(binary, kIRRayDispatchIndirectionKernelName, dispatchLibrary, dispatchFunction))
            result = Result::FAILURE;
        IRMetalLibBinaryDestroy(binary);
    }

    auto synthesizeIntersection = [&](bool isProcedural, MTL::Library*& library, MTL4::FunctionDescriptor*& function) {
        IRCompilerSetHitgroupType(compiler, isProcedural ? IRHitGroupTypeProceduralPrimitive : IRHitGroupTypeTriangles);

        IRMetalLibBinary* binary = IRMetalLibBinaryCreate();
        const char* name = isProcedural ? kIRIndirectProceduralIntersectionFunctionName : kIRIndirectTriangleIntersectionFunctionName;
        bool isLoaded = IRMetalLibSynthesizeIndirectIntersectionFunction(compiler, binary) && loadBinary(binary, name, library, function);
        IRMetalLibBinaryDestroy(binary);

        return isLoaded;
    };

    MTL::Library* triangleLibrary = nullptr;
    MTL4::FunctionDescriptor* triangleFunction = nullptr;

    if (result == Result::SUCCESS && !(desc.flags & RayTracingPipelineBits::SKIP_TRIANGLES) && !synthesizeIntersection(false, triangleLibrary, triangleFunction))
        result = Result::FAILURE;

    MTL::Library* proceduralLibrary = nullptr;
    MTL4::FunctionDescriptor* proceduralFunction = nullptr;

    if (result == Result::SUCCESS && !(desc.flags & RayTracingPipelineBits::SKIP_AABBS) && !synthesizeIntersection(true, proceduralLibrary, proceduralFunction))
        result = Result::FAILURE;

    // Pipeline
    if (result == Result::SUCCESS) {
        Scratch<MTL4::FunctionDescriptor*> linkedFunctions = NRI_ALLOCATE_SCRATCH(m_Device, MTL4::FunctionDescriptor*, slotNum + 2);
        uint32_t linkedFunctionNum = 0;

        for (uint32_t i = 0; i < slotNum; i++) {
            if (functions[i])
                linkedFunctions[linkedFunctionNum++] = functions[i];
        }

        if (triangleFunction)
            linkedFunctions[linkedFunctionNum++] = triangleFunction;

        if (proceduralFunction)
            linkedFunctions[linkedFunctionNum++] = proceduralFunction;

        MTL4::StaticLinkingDescriptor* linking = MTL4::StaticLinkingDescriptor::alloc()->init();
        linking->setFunctionDescriptors(NS::Array::array((const NS::Object* const*)(MTL4::FunctionDescriptor**)linkedFunctions, linkedFunctionNum));

        MTL4::ComputePipelineDescriptor* pipelineDesc = MTL4::ComputePipelineDescriptor::alloc()->init();
        pipelineDesc->setComputeFunctionDescriptor(dispatchFunction);
        pipelineDesc->setStaticLinkingDescriptor(linking);

        // Call depth: "RaygenIndirection", recursion levels, intersection / any-hit and callable shaders
        MTL4::PipelineStageDynamicLinkingDescriptor* dynamicLinking = MTL4::PipelineStageDynamicLinkingDescriptor::alloc()->init();
        dynamicLinking->setMaxCallStackDepth(desc.recursionMaxDepth + 3);

        const bool failOnCacheMiss = desc.flags & RayTracingPipelineBits::FAIL_ON_CACHE_MISS;

        NS::Error* error = nullptr;
        m_Compute = NewComputePipeline(m_Device, desc.cache, failOnCacheMiss, pipelineDesc, dynamicLinking, &error);

        if (!m_Compute) {
            result = Result::FAILURE;

            if (!failOnCacheMiss)
                NRI_REPORT_ERROR(&m_Device, "Metal ray-tracing pipeline creation failed: %s", error ? error->localizedDescription()->utf8String() : "unknown error");
        }

        dynamicLinking->release();
        pipelineDesc->release();
        linking->release();
    }

    // Function tables
    if (result == Result::SUCCESS) {
        MTL::VisibleFunctionTableDescriptor* tableDesc = MTL::VisibleFunctionTableDescriptor::alloc()->init();
        tableDesc->setFunctionCount(slotNum + 1);
        m_VisibleFunctionTable = m_Compute->newVisibleFunctionTable(tableDesc);
        tableDesc->release();

        MTL::IntersectionFunctionTableDescriptor* intersectionDesc = MTL::IntersectionFunctionTableDescriptor::alloc()->init();
        intersectionDesc->setFunctionCount(2); // matches "intersectionFunctionTableOffset" in "AccelerationStructureMetal"
        m_IntersectionFunctionTable = m_Compute->newIntersectionFunctionTable(intersectionDesc);
        intersectionDesc->release();

        // Residency is released in the destructor
        if (m_VisibleFunctionTable)
            m_Device.AddResidency(m_VisibleFunctionTable);

        if (m_IntersectionFunctionTable)
            m_Device.AddResidency(m_IntersectionFunctionTable);

        if (m_VisibleFunctionTable && m_IntersectionFunctionTable) {
            for (uint32_t i = 0; i < slotNum; i++) {
                if (functions[i]) {
                    char name[32];
                    GetVisibleFunctionName(i, name);

                    m_VisibleFunctionTable->setFunction(m_Compute->functionHandle(NS::String::string(name, NS::UTF8StringEncoding)), i + 1);
                }
            }

            if (triangleFunction)
                m_IntersectionFunctionTable->setFunction(m_Compute->functionHandle(NS::String::string(kIRIndirectTriangleIntersectionFunctionName, NS::UTF8StringEncoding)), 0);

            if (proceduralFunction)
                m_IntersectionFunctionTable->setFunction(m_Compute->functionHandle(NS::String::string(kIRIndirectProceduralIntersectionFunctionName, NS::UTF8StringEncoding)), 1);

            m_IntersectionFunctionTable->setVisibleFunctionTable(m_VisibleFunctionTable, 0);
        } else
            result = Result::OUT_OF_MEMORY;
    }

    // Shader group identifiers
    if (result == Result::SUCCESS) {
        m_ShaderGroupIdentifiers.resize(desc.shaderGroupNum * sizeof(IRShaderIdentifier));

        for (uint32_t i = 0; i < desc.shaderGroupNum; i++) {
            uint64_t shaderHandle = 0;
            uint64_t intersectionHandle = 0;

            for (uint32_t index : desc.shaderGroups[i].shaderIndices) {
                if (!index)
                    continue;

                const StageBits stage = shaderLibrary.shaders[index - 1].stage;

                if (stage == StageBits::INTERSECTION_SHADER || stage == StageBits::ANY_HIT_SHADER)
                    intersectionHandle = shaderLibrary.shaderNum + i + 1;
                else
                    shaderHandle = index;
            }

            IRShaderIdentifier identifier;

            if (intersectionHandle)
                IRShaderIdentifierInitWithCustomIntersection(&identifier, shaderHandle, intersectionHandle);
            else
                IRShaderIdentifierInit(&identifier, shaderHandle);

            memcpy(m_ShaderGroupIdentifiers.data() + i * sizeof(identifier), &identifier, sizeof(identifier));
        }
    }

    // Cleanup
    MTL4::FunctionDescriptor* synthesizedFunctions[] = {dispatchFunction, triangleFunction, proceduralFunction};

    for (MTL4::FunctionDescriptor* function : synthesizedFunctions) {
        if (function)
            function->release();
    }

    MTL::Library* synthesizedLibraries[] = {dispatchLibrary, triangleLibrary, proceduralLibrary};

    for (MTL::Library* library : synthesizedLibraries) {
        if (library)
            library->release();
    }

    for (uint32_t i = 0; i < slotNum; i++) {
        if (functions[i])
            functions[i]->release();

        if (libraries[i])
            libraries[i]->release();
    }

    IRCompilerDestroy(compiler);
    IRRayTracingPipelineConfigurationDestroy(configuration);

    return result;
}

#endif

Result PipelineMetal::Create(const GraphicsPipelineDesc& desc) {
    m_Layout = (const PipelineLayoutMetal*)desc.pipelineLayout;
    m_Multiview = desc.outputMerger.multiview;
    m_ViewMask = desc.outputMerger.viewMask;

    bool hasVertex = false;
    bool hasMesh = false;
    bool hasGeometry = false;
    bool hasTessellation = false;
    bool hasFragment = false;
    bool hasNativeShaders = false;
    bool hasConvertedShaders = false;
    bool hasConvertedVertex = false;

    for (uint32_t i = 0; i < desc.shaderNum; i++) {
        const ShaderDesc& shader = desc.shaders[i];
        const bool isConverted = IsConvertedShader(shader);

        hasNativeShaders |= !isConverted;
        hasConvertedShaders |= isConverted;
        hasConvertedVertex |= isConverted && shader.stage == StageBits::VERTEX_SHADER;
        hasVertex |= shader.stage == StageBits::VERTEX_SHADER;
        hasMesh |= shader.stage == StageBits::MESH_SHADER;
        hasGeometry |= shader.stage == StageBits::GEOMETRY_SHADER;
        hasTessellation |= shader.stage == StageBits::TESS_CONTROL_SHADER || shader.stage == StageBits::TESS_EVALUATION_SHADER;
        hasFragment |= shader.stage == StageBits::FRAGMENT_SHADER;
    }

    // Converter lacks "SV_ViewID". Native and converted stages share the binding ABI, but view indices are provided only for native pipelines
    if (hasConvertedShaders && m_ViewMask && (hasNativeShaders || m_Multiview == Multiview::FLEXIBLE)) {
        NRI_REPORT_WARNING(&m_Device, "Multiview with converted shaders requires converted shaders only and non-'FLEXIBLE' multiview");

        return Result::UNSUPPORTED;
    }

    // Geometry/tessellation emulation requires converted stages and a vertex shader
    if ((hasGeometry || hasTessellation) && (hasNativeShaders || !hasVertex || hasMesh)) {
        NRI_REPORT_WARNING(&m_Device, "Geometry and tessellation shaders require converted shaders only, with a vertex shader");

        return Result::UNSUPPORTED;
    }

    // The sample mask is applied by the fragment shader
    if (!hasFragment && desc.multisample && desc.multisample->sampleMask != ALL) {
        NRI_REPORT_WARNING(&m_Device, "'sampleMask' requires a fragment shader");

        return Result::UNSUPPORTED;
    }

    // Metal has no adjacency or patch primitives. They are consumed only by the geometry/tessellation emulation, which has no "strip with adjacency" type
    const Topology topology = desc.inputAssembly.topology;
    const bool isAdjacency = topology >= Topology::LINE_LIST_WITH_ADJACENCY && topology <= Topology::TRIANGLE_STRIP_WITH_ADJACENCY;

    if (!hasMesh) {
        if ((isAdjacency && !hasGeometry) || (topology == Topology::PATCH_LIST && !hasTessellation) || topology == Topology::TRIANGLE_STRIP_WITH_ADJACENCY) {
            NRI_REPORT_WARNING(&m_Device, "Adjacency topologies require a geometry shader, 'PATCH_LIST' requires tessellation, 'TRIANGLE_STRIP_WITH_ADJACENCY' is unsupported");

            return Result::UNSUPPORTED;
        }
    }

#if NRI_ENABLE_METAL_SHADER_CONVERTER
    m_GeometryEmulation = hasGeometry;
    m_TessellationEmulation = hasTessellation;
    m_TessellationConfig.gsInstanceCount = 1;
    m_EmulationPrimitive = g_EmulationPrimitives[(uint32_t)topology];
#endif

    const bool emulation = hasGeometry || hasTessellation;
    const bool isMesh = hasMesh || emulation;

    // Vertex formats not reported as "VERTEX_BUFFER" (or not synthesizable by the emulation stage-in)
    const uint32_t vertexAttributeNum = (desc.vertexInput && !hasMesh) ? desc.vertexInput->attributeNum : 0;

    for (uint32_t i = 0; i < vertexAttributeNum; i++) {
        const Format format = desc.vertexInput->attributes[i].format;

        if (GetVertexFormatMetal(format) == MTL::VertexFormatInvalid) {
            NRI_REPORT_WARNING(&m_Device, "'vertexInput->attributes[%u].format' doesn't support 'FormatSupportBits::VERTEX_BUFFER'", i);

            return Result::UNSUPPORTED;
        }

#if NRI_ENABLE_METAL_SHADER_CONVERTER
        if (emulation && GetIRVertexFormat(format) == IRFormatUnknown) {
            NRI_REPORT_WARNING(&m_Device, "'vertexInput->attributes[%u].format' is unsupported by geometry and tessellation emulation", i);

            return Result::UNSUPPORTED;
        }
#endif
    }

    bool dualSourceBlending = false;

    for (uint32_t i = 0; i < desc.outputMerger.colorNum; i++) {
        const ColorAttachmentDesc& color = desc.outputMerger.colors[i];

        if (color.blendEnabled) {
            dualSourceBlending |= IsDualSourceBlendFactor(color.colorBlend.srcFactor) || IsDualSourceBlendFactor(color.colorBlend.dstFactor);
            dualSourceBlending |= IsDualSourceBlendFactor(color.alphaBlend.srcFactor) || IsDualSourceBlendFactor(color.alphaBlend.dstFactor);
        }
    }

    // Vertex attribute slots: native - array order, converted - reflected by semantic (array order if no vertex inputs are reflected)
    const uint32_t attributeNum = (desc.vertexInput && !isMesh) ? desc.vertexInput->attributeNum : 0;
    uint8_t attributeSlots[256] = {};

    if (hasConvertedVertex && attributeNum > CONVERTED_VERTEX_ATTRIBUTE_NUM) {
        NRI_REPORT_ERROR(&m_Device, "Converted vertex shaders support up to %u vertex attributes", CONVERTED_VERTEX_ATTRIBUTE_NUM);

        return Result::UNSUPPORTED;
    }

    for (uint32_t i = 0; i < attributeNum; i++)
        attributeSlots[i] = uint8_t(hasConvertedVertex ? CONVERTED_VERTEX_ATTRIBUTE_BASE + i : i);

    AutoreleasePoolMetal autoreleasePool; // "NS::Error" is autoreleased

    MTL4::RenderPipelineDescriptor* pd = isMesh ? nullptr : MTL4::RenderPipelineDescriptor::alloc()->init();
    MTL4::MeshRenderPipelineDescriptor* mpd = isMesh ? MTL4::MeshRenderPipelineDescriptor::alloc()->init() : nullptr;
    // Shader functions and specialized emulation stages (at most 8)
    const uint32_t functionMaxNum = desc.shaderNum + 8;
    Scratch<MTL::Library*> libraries = NRI_ALLOCATE_SCRATCH(m_Device, MTL::Library*, desc.shaderNum);
    Scratch<MTL4::FunctionDescriptor*> functions = NRI_ALLOCATE_SCRATCH(m_Device, MTL4::FunctionDescriptor*, functionMaxNum);
    uint32_t libraryNum = 0;
    uint32_t functionNum = 0;
    MTL::Library* stageInLibrary = nullptr;
    bool hasFragmentFunction = false;
    Result result = Result::SUCCESS;

    for (uint32_t i = 0; i < desc.shaderNum; i++) {
        const ShaderDesc& shader = desc.shaders[i];

        ShaderLoadDescMetal loadDesc = {};
        loadDesc.cache = (PipelineCacheMetal*)desc.cache;
        loadDesc.vertexInput = desc.vertexInput;
        loadDesc.vertexAttributeSlots = attributeSlots;
        loadDesc.stageInLibrary = (shader.stage == StageBits::VERTEX_SHADER && emulation) ? &stageInLibrary : nullptr;
        loadDesc.sampleMask = desc.multisample ? desc.multisample->sampleMask : ALL;
        loadDesc.topology = (hasMesh || emulation) ? Topology::MAX_NUM : topology;
        loadDesc.emulation = emulation;
        loadDesc.dualSourceBlending = dualSourceBlending;
        loadDesc.failOnCacheMiss = desc.flags & GraphicsPipelineBits::FAIL_ON_CACHE_MISS;

        MTL::Library* library = nullptr;
        MTL4::FunctionDescriptor* function = nullptr;
        result = LoadFunction(shader, library, function, loadDesc);

        if (result != Result::SUCCESS) {
            if (function)
                function->release();

            if (library)
                library->release();

            break;
        }

        libraries[libraryNum++] = library;
        functions[functionNum++] = function;

        const bool isNative = !IsConvertedShader(shader);

        if (shader.stage == StageBits::VERTEX_SHADER) {
            if (!isMesh)
                pd->setVertexFunctionDescriptor(function);
        } else if (shader.stage == StageBits::FRAGMENT_SHADER) {
            hasFragmentFunction = true;

            if (isMesh)
                mpd->setFragmentFunctionDescriptor(function);
            else
                pd->setFragmentFunctionDescriptor(function);
        } else if (shader.stage == StageBits::MESH_SHADER) {
            mpd->setMeshFunctionDescriptor(function);

            if (isNative)
                m_MeshGroup = GetNativeThreadGroupSize(shader);
        } else if (shader.stage == StageBits::TASK_SHADER) {
            mpd->setObjectFunctionDescriptor(function);

            if (isNative)
                m_TaskGroup = GetNativeThreadGroupSize(shader);
        }
    }

    // Vertex amplification IDs are dense: "[[amplification_id]]" indexes the set bits of the view mask.
    // Metal ignores view mappings if the max amplification count is 1, so a single sparse view still needs 2
    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    uint32_t amplificationCount = 1;

    if (m_Multiview == Multiview::VIEWPORT_BASED) // the pipeline "viewMask" is unused
        amplificationCount = deviceDesc.other.viewMaxNum;
    else if (m_ViewMask)
        amplificationCount = std::min(std::max((uint32_t)__builtin_popcount(m_ViewMask), 2u), (uint32_t)deviceDesc.other.viewMaxNum);

    const uint32_t sampleNum = desc.multisample ? desc.multisample->sampleNum : 1;
    const MTL4::AlphaToCoverageState alphaToCoverage = (desc.multisample && desc.multisample->alphaToCoverage) ? MTL4::AlphaToCoverageStateEnabled : MTL4::AlphaToCoverageStateDisabled;

    if (isMesh) {
        // Metal mesh pipelines require a fragment function even for depth-only draws
        if (!hasFragmentFunction)
            mpd->setFragmentFunctionDescriptor(m_Device.GetInternalShaders().GetDepthOnlyFragmentFunction());

        mpd->setMaxVertexAmplificationCount(amplificationCount);
        mpd->setRasterSampleCount(sampleNum);
        mpd->setAlphaToCoverageState(alphaToCoverage);

        if (emulation) {
            mpd->setMaxTotalThreadsPerMeshThreadgroup(256);
            mpd->setMaxTotalThreadsPerObjectThreadgroup(256);
        } else {
            mpd->setMaxTotalThreadsPerMeshThreadgroup(m_MeshGroup.width * m_MeshGroup.height * m_MeshGroup.depth);
            mpd->setRequiredThreadsPerMeshThreadgroup(m_MeshGroup);

            if (mpd->objectFunctionDescriptor()) {
                mpd->setMaxTotalThreadsPerObjectThreadgroup(m_TaskGroup.width * m_TaskGroup.height * m_TaskGroup.depth);
                mpd->setRequiredThreadsPerObjectThreadgroup(m_TaskGroup);
            }
        }

        mpd->setPayloadMemoryLength(emulation ? 16384 : m_MeshPayloadSize);
    } else {
        pd->setInputPrimitiveTopology(g_TopologyClasses[(uint32_t)topology]);
        pd->setMaxVertexAmplificationCount(amplificationCount);
        pd->setRasterSampleCount(sampleNum);
        pd->setAlphaToCoverageState(alphaToCoverage);

        if (attributeNum) {
            MTL::VertexDescriptor* vertex = MTL::VertexDescriptor::alloc()->init();

            for (uint32_t i = 0; i < attributeNum; i++) {
                if (attributeSlots[i] == VERTEX_ATTRIBUTE_UNUSED)
                    continue;

                const VertexAttributeDesc& source = desc.vertexInput->attributes[i];

                MTL::VertexAttributeDescriptor* attribute = vertex->attributes()->object(attributeSlots[i]);
                attribute->setFormat(GetVertexFormatMetal(source.format));
                attribute->setOffset(source.offset);
                attribute->setBufferIndex(ARGUMENT_SLOT_VERTEX_BUFFER_BASE + desc.vertexInput->streams[source.streamIndex].bindingSlot);
            }

            for (uint32_t i = 0; i < desc.vertexInput->streamNum; i++) {
                const VertexStreamDesc& source = desc.vertexInput->streams[i];

                MTL::VertexBufferLayoutDescriptor* layout = vertex->layouts()->object(ARGUMENT_SLOT_VERTEX_BUFFER_BASE + source.bindingSlot);
                layout->setStride(MTL::BufferLayoutStrideDynamic);
                layout->setStepFunction(source.stepRate == VertexStreamStepRate::PER_INSTANCE ? MTL::VertexStepFunctionPerInstance : MTL::VertexStepFunctionPerVertex);
                layout->setStepRate((source.stepRate == VertexStreamStepRate::PER_INSTANCE && source.instanceStepRate) ? source.instanceStepRate : 1);
            }

            pd->setVertexDescriptor(vertex);
            vertex->release();
        }
    }

    // Metal 4 pipelines don't include depth / stencil attachment formats
    MTL4::RenderPipelineColorAttachmentDescriptorArray* colorAttachments = isMesh ? mpd->colorAttachments() : pd->colorAttachments();

    for (uint32_t i = 0; i < desc.outputMerger.colorNum; i++) {
        const ColorAttachmentDesc& color = desc.outputMerger.colors[i];

        MTL::ColorWriteMask mask = MTL::ColorWriteMaskNone;

        if (color.colorWriteMask & ColorWriteBits::R)
            mask |= MTL::ColorWriteMaskRed;

        if (color.colorWriteMask & ColorWriteBits::G)
            mask |= MTL::ColorWriteMaskGreen;

        if (color.colorWriteMask & ColorWriteBits::B)
            mask |= MTL::ColorWriteMaskBlue;

        if (color.colorWriteMask & ColorWriteBits::A)
            mask |= MTL::ColorWriteMaskAlpha;

        MTL4::RenderPipelineColorAttachmentDescriptor* attachment = colorAttachments->object(i);
        attachment->setPixelFormat(GetPixelFormatMetal(color.format));
        attachment->setBlendingState(color.blendEnabled ? MTL4::BlendStateEnabled : MTL4::BlendStateDisabled);
        attachment->setWriteMask(mask);
        attachment->setSourceRGBBlendFactor(g_BlendFactors[(uint32_t)color.colorBlend.srcFactor]);
        attachment->setDestinationRGBBlendFactor(g_BlendFactors[(uint32_t)color.colorBlend.dstFactor]);
        attachment->setRgbBlendOperation(g_BlendOps[(uint32_t)color.colorBlend.op]);
        attachment->setSourceAlphaBlendFactor(g_BlendFactors[(uint32_t)color.alphaBlend.srcFactor]);
        attachment->setDestinationAlphaBlendFactor(g_BlendFactors[(uint32_t)color.alphaBlend.dstFactor]);
        attachment->setAlphaBlendOperation(g_BlendOps[(uint32_t)color.alphaBlend.op]);
    }

    if (result == Result::SUCCESS) {
        const bool failOnCacheMiss = desc.flags & GraphicsPipelineBits::FAIL_ON_CACHE_MISS;
        NS::Error* error = nullptr;

#if NRI_ENABLE_METAL_SHADER_CONVERTER
        if (emulation) {
            auto findLibrary = [&](StageBits stage) -> MTL::Library* {
                for (uint32_t i = 0; i < desc.shaderNum; i++) {
                    if (desc.shaders[i].stage == stage)
                        return libraries[i];
                }

                return nullptr;
            };

            auto findName = [&](StageBits stage) -> const char* {
                for (uint32_t i = 0; i < desc.shaderNum; i++) {
                    if (desc.shaders[i].stage == stage)
                        return desc.shaders[i].entryPointName ? desc.shaders[i].entryPointName : "main";
                }

                return nullptr;
            };

            // Converter runtime ABI: the emulation stages are specialized and linked here, so archive lookups and pipelines without fragment shaders go through NRI's pipeline path
            auto specialize = [&](MTL::Library* library, const char* name, MTL::FunctionConstantValues* constants = nullptr) -> MTL4::FunctionDescriptor* {
                if (!library || !name) {
                    result = Result::FAILURE;

                    return nullptr;
                }

                MTL4::FunctionDescriptor* function = NewFunctionDescriptor(library, name, constants);
                functions[functionNum++] = function;

                return function;
            };

            MTL::FunctionConstantValues* constants = MTL::FunctionConstantValues::alloc()->init();
            constants->setConstantValue(&hasTessellation, MTL::DataTypeBool, NS::String::string("tessellationEnabled", NS::UTF8StringEncoding));

            // "FunctionConstantValues" are copied by the specialized function descriptor
            const char* vertexName = findName(StageBits::VERTEX_SHADER); // emulation requires a vertex shader
            const char objectSuffix[] = ".dxil_irconverter_object_shader";
            const size_t vertexNameLength = strlen(vertexName);
            Scratch<char> objectName = NRI_ALLOCATE_SCRATCH(m_Device, char, vertexNameLength + sizeof(objectSuffix));
            memcpy(objectName, vertexName, vertexNameLength);
            memcpy(objectName + vertexNameLength, objectSuffix, sizeof(objectSuffix));
            mpd->setObjectFunctionDescriptor(specialize(findLibrary(StageBits::VERTEX_SHADER), objectName, constants));

            const uint32_t vertexSize = hasTessellation ? m_TessellationConfig.vsOutputSizeInBytes : m_GeometryConfig.gsVertexSizeInBytes;
            constants->setConstantValue(&vertexSize, MTL::DataTypeInt, NS::String::string("vertex_shader_output_size_fc", NS::UTF8StringEncoding));

            const bool streamOut = false;
            constants->setConstantValue(&streamOut, MTL::DataTypeBool, NS::String::string("streamOutEnabled", NS::UTF8StringEncoding));

            MTL4::FunctionDescriptor* objectFunctions[2] = {specialize(stageInLibrary, "irconverter_stage_in_shader"), nullptr};
            MTL4::FunctionDescriptor* meshFunctions[2] = {};

            if (hasTessellation) {
                constants->setConstantValue(&m_TessellationConfig.hsMaxTessellationFactor, MTL::DataTypeFloat, NS::String::string("max_tessellation_factor_fc", NS::UTF8StringEncoding));
                objectFunctions[1] = specialize(findLibrary(StageBits::TESS_CONTROL_SHADER), "irconverter_hull_shader", constants);
                meshFunctions[0] = specialize(findLibrary(StageBits::TESS_CONTROL_SHADER), "irconverter_tessellator", constants);
                meshFunctions[1] = specialize(findLibrary(StageBits::TESS_EVALUATION_SHADER), "irconverter_dxil_domain_shader");
            }

            if (hasGeometry)
                mpd->setMeshFunctionDescriptor(specialize(findLibrary(StageBits::GEOMETRY_SHADER), findName(StageBits::GEOMETRY_SHADER), constants));
            else {
                const char* passthrough = kIRTrianglePassthroughGeometryShader;

                if (m_TessellationConfig.outputPrimitiveType == IRRuntimeTessellatorOutputPoint)
                    passthrough = kIRPointPassthroughGeometryShader;
                else if (m_TessellationConfig.outputPrimitiveType == IRRuntimeTessellatorOutputLine)
                    passthrough = kIRLinePassthroughGeometryShader;

                mpd->setMeshFunctionDescriptor(specialize(findLibrary(StageBits::TESS_EVALUATION_SHADER), passthrough));
            }

            constants->release();

            if (result == Result::SUCCESS) {
                MTL4::StaticLinkingDescriptor* linking = MTL4::StaticLinkingDescriptor::alloc()->init();
                linking->setFunctionDescriptors(NS::Array::array((const NS::Object* const*)objectFunctions, hasTessellation ? 2 : 1));
                mpd->setObjectStaticLinkingDescriptor(linking);
                linking->release();

                if (hasTessellation) {
                    linking = MTL4::StaticLinkingDescriptor::alloc()->init();
                    linking->setFunctionDescriptors(NS::Array::array((const NS::Object* const*)meshFunctions, 2));
                    mpd->setMeshStaticLinkingDescriptor(linking);
                    linking->release();
                }
            }
        }
#endif

        if (result == Result::SUCCESS) {
            m_Render = NewRenderPipeline(m_Device, desc.cache, failOnCacheMiss, isMesh ? (MTL4::PipelineDescriptor*)mpd : (MTL4::PipelineDescriptor*)pd, &error);

            if (!m_Render) {
                result = Result::FAILURE;

                if (!failOnCacheMiss)
                    NRI_REPORT_ERROR(&m_Device, "Metal render pipeline creation failed: %s", error ? error->localizedDescription()->utf8String() : "unknown error");
            }
        }
    }

    // "CompareOp::NONE" disables the test, including depth writes and stencil operations
    const DepthAttachmentDesc& depth = desc.outputMerger.depth;
    const StencilAttachmentDesc& stencil = desc.outputMerger.stencil;

    MTL::DepthStencilDescriptor* dd = MTL::DepthStencilDescriptor::alloc()->init();
    dd->setDepthCompareFunction(GetCompareMetal(depth.compareOp));
    dd->setDepthWriteEnabled(depth.compareOp != CompareOp::NONE && depth.write);

    if (stencil.front.compareOp != CompareOp::NONE || stencil.back.compareOp != CompareOp::NONE) {
        MTL::StencilDescriptor* front = MTL::StencilDescriptor::alloc()->init();
        SetStencil(front, stencil.front);

        MTL::StencilDescriptor* back = MTL::StencilDescriptor::alloc()->init();
        SetStencil(back, stencil.back);

        dd->setFrontFaceStencil(front);
        dd->setBackFaceStencil(back);

        front->release();
        back->release();
    }

    m_DepthStencil = m_Device.GetNativeObject()->newDepthStencilState(dd);
    dd->release();

    if (pd)
        pd->release();

    if (mpd)
        mpd->release();

    if (stageInLibrary)
        stageInLibrary->release();

    for (uint32_t i = 0; i < functionNum; i++)
        functions[i]->release();

    for (uint32_t i = 0; i < libraryNum; i++)
        libraries[i]->release();

    m_Primitive = g_PrimitiveTypes[(uint32_t)topology];
    m_Cull = g_CullModes[(uint32_t)desc.rasterization.cullMode];
    m_Winding = desc.rasterization.frontCounterClockwise ? MTL::WindingCounterClockwise : MTL::WindingClockwise;
    m_Fill = desc.rasterization.fillMode == FillMode::WIREFRAME ? MTL::TriangleFillModeLines : MTL::TriangleFillModeFill;
    m_DepthClip = desc.rasterization.depthClamp ? MTL::DepthClipModeClamp : MTL::DepthClipModeClip;
    m_DepthBounds = desc.outputMerger.depth.boundsTest;
    m_SampleLocations = desc.multisample && desc.multisample->sampleLocations;
    m_DepthBias = desc.rasterization.depthBias;

    return result;
}

DeviceMetal& PipelineMetal::GetDevice() const {
    return m_Device;
}

MTL::RenderPipelineState* PipelineMetal::GetRenderPipeline() const {
    return m_Render;
}

MTL::ComputePipelineState* PipelineMetal::GetComputePipeline() const {
    return m_Compute;
}

MTL::ResourceID PipelineMetal::GetVisibleFunctionTableResourceID() const {
    return m_VisibleFunctionTable ? m_VisibleFunctionTable->gpuResourceID() : MTL::ResourceID{};
}

MTL::ResourceID PipelineMetal::GetIntersectionFunctionTableResourceID() const {
    return m_IntersectionFunctionTable ? m_IntersectionFunctionTable->gpuResourceID() : MTL::ResourceID{};
}

Multiview PipelineMetal::GetMultiview() const {
    return m_Multiview;
}

uint32_t PipelineMetal::GetViewMask() const {
    return m_ViewMask;
}

MTL::DepthStencilState* PipelineMetal::GetDepthStencilState() const {
    return m_DepthStencil;
}

MTL::PrimitiveType PipelineMetal::GetPrimitiveType() const {
    return m_Primitive;
}

MTL::CullMode PipelineMetal::GetCullMode() const {
    return m_Cull;
}

MTL::Winding PipelineMetal::GetWinding() const {
    return m_Winding;
}

MTL::TriangleFillMode PipelineMetal::GetFillMode() const {
    return m_Fill;
}

MTL::DepthClipMode PipelineMetal::GetDepthClipMode() const {
    return m_DepthClip;
}

bool PipelineMetal::IsDepthBoundsEnabled() const {
    return m_DepthBounds;
}

bool PipelineMetal::HasSampleLocations() const {
    return m_SampleLocations;
}

const DepthBiasDesc& PipelineMetal::GetDepthBias() const {
    return m_DepthBias;
}

MTL::Size PipelineMetal::GetThreadGroupSize() const {
    return m_ThreadGroup;
}

MTL::Size PipelineMetal::GetMeshThreadGroupSize() const {
    return m_MeshGroup;
}

MTL::Size PipelineMetal::GetTaskThreadGroupSize() const {
    return m_TaskGroup;
}

bool PipelineMetal::IsConverted() const {
    return m_Converted;
}

#if NRI_ENABLE_METAL_SHADER_CONVERTER
bool PipelineMetal::IsGeometryEmulation() const {
    return m_GeometryEmulation;
}

bool PipelineMetal::IsTessellationEmulation() const {
    return m_TessellationEmulation;
}

const IRRuntimeGeometryPipelineConfig& PipelineMetal::GetGeometryConfig() const {
    return m_GeometryConfig;
}

const IRRuntimeTessellationPipelineConfig& PipelineMetal::GetTessellationConfig() const {
    return m_TessellationConfig;
}

IRRuntimePrimitiveType PipelineMetal::GetEmulationPrimitive() const {
    return m_EmulationPrimitive;
}
#endif

NRI_INLINE void PipelineMetal::SetDebugName(const char* name) {
    // Pipeline state labels are immutable after creation
    MaybeUnused(name);
}
