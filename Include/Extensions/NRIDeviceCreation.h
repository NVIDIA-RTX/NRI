// © 2021 NVIDIA Corporation

// Goal: device creation

#pragma once

#define NRI_DEVICE_CREATION_H 1

NriNamespaceBegin

NriEnum(Message, uint8_t,
    INFO,
    WARNING,
    ERROR // "wingdi.h" must not be included after
);

NriEnum(DeviceLostInfoLevel, uint8_t,
    NONE,
    BASIC,   // backend-supported basic device lost reporting
    VERBOSE  // D3D12: additionally enables DRED breadcrumb contexts
);

NriStruct(DeviceLostDump) {
    NriOptional const void* data; // opaque backend-specific binary data, NRI-owned and valid until device destruction
    uint64_t size;                // bytes, 0 if "data" is NULL
};

// Callbacks must be thread safe
NriStruct(AllocationCallbacks) {
    void* (NRI_CALL *Allocate)(void* userArg, size_t size, size_t alignment);
    void* (NRI_CALL *Reallocate)(void* userArg, void* memory, size_t size, size_t alignment);
    void (NRI_CALL *Free)(void* userArg, void* memory);
    void* userArg;
    bool disable3rdPartyAllocationCallbacks; // to use "AllocationCallbacks" only for NRI needs
};

NriStruct(CallbackInterface) {
    void (NRI_CALL *MessageCallback)(Nri(Message) messageType, const char* file, uint32_t line, const char* message, void* userArg);
    NriOptional void (NRI_CALL *AbortExecution)(void* userArg); // called when reporting a positive "Result"
    NriOptional void* userArg;
};

// Use largest offset for the resource type planned to be used as an unbounded array
NriStruct(VKBindingOffsets) {
    uint32_t sRegister; // samplers
    uint32_t tRegister; // shader resources, including acceleration structures (SRVs)
    uint32_t bRegister; // constant buffers
    uint32_t uRegister; // storage shader resources (UAVs)
};

NriStruct(VKExtensions) {
    const char* const* instanceExtensions;
    uint32_t instanceExtensionNum;
    const char* const* deviceExtensions;
    uint32_t deviceExtensionNum;
};

// A collection of queues of the same type
NriStruct(QueueFamilyDesc) {
    NriOptional const float* queuePriorities; // "queueNum" entries in range [-1; 1] (low < 0, normal = 0, high > 0, D3D12: low == normal)
    uint32_t queueNum;
    Nri(QueueType) queueType;
};

// For a nonzero count, "configurationData" and "configurationSizes" must either both be NULL or both be provided
NriStruct(D3D12ExperimentalFeaturesDesc) {
    const void* features;                               // experimental feature native GUIDs
    uint32_t featureNum;
    NriOptional const void* configurationData;          // native configuration data passed unchanged, not an array of pointers
    NriOptional const uint32_t* configurationSizes;     // "featureNum" native configuration sizes in bytes
};

// D3D12: with AgilitySDK support, creation prefers "independent devices", which affects validation, GBV, DRED, experimental features and AgilitySDK selection.
// On failure, NRI allows singleton reuse, then falls back to global configuration; requested settings may not be honored
NriStruct(DeviceCreationDesc) {
    Nri(GraphicsAPI) graphicsAPI;
    NriOptional Nri(Robustness) robustness;
    NriOptional Nri(DeviceLostInfoLevel) deviceLostInfoLevel;
    NriOptional const NriPtr(AdapterDesc) adapterDesc;
    NriOptional Nri(CallbackInterface) callbackInterface;
    NriOptional Nri(AllocationCallbacks) allocationCallbacks;

    // One "GRAPHICS" queue is created by default
    NriOptional const NriPtr(QueueFamilyDesc) queueFamilies;
    NriOptional uint32_t queueFamilyNum;                // put "GRAPHICS" queue at the beginning of the list

    // D3D specific (independent D3D12 devices do not enable AMD shader extensions)
    NriOptional Nri(D3D12ExperimentalFeaturesDesc) d3d12ExperimentalFeatures; // AgilitySDK only; requests cannot be silently dropped
    NriOptional uint32_t d3dShaderExtRegister;          // vendor specific shader extensions (default is "NRI_SHADER_EXT_REGISTER", space is always "0")
    NriOptional uint32_t d3dZeroBufferSize;             // no "memset" functionality in D3D, "CmdZeroBuffer" implemented via a bunch of copies (4 Mb by default)
    NriOptional const char* d3d12AgilitySdkPath;        // AgilitySDK directory override; "NULL" keeps the current runtime selection

    // Vulkan specific
    Nri(VKBindingOffsets) vkBindingOffsets;
    NriOptional Nri(VKExtensions) vkExtensions;         // to enable
    NriOptional const void* vkInstanceCreateInfoNext;   // appended to "VkInstanceCreateInfo::pNext"

    // Switches (disabled by default)
    bool enableNRIValidation;                   // embedded validation layer, checks for NRI specifics
    bool enableGraphicsAPIValidation;           // GAPI-provided validation layer (METAL: ignored, set "MTL_DEBUG_LAYER=1" instead)
    bool enableD3D11CommandBufferEmulation;     // enable? but why? (auto-enabled if deferred contexts are not supported)
    bool enableD3D12RayTracingValidation;       // slow but useful, can only be enabled if envvar "NV_ALLOW_RAYTRACING_VALIDATION" is set to "1"
    bool enableD3D12GpuBasedValidation;         // D3D12: very slow GPU-based validation (expects "enableGraphicsAPIValidation")
    bool enableVKSynchronizationValidation;     // VK: check GPU synchronization hazards (expects "enableGraphicsAPIValidation")
    bool enableMemoryZeroInitialization;        // VK: memory is not cleared by default; page clears are fast

    // Switches (enabled by default)
    bool disableVKRayTracing;                   // to save CPU memory in some implementations
    bool disableD3D12EnhancedBarriers;          // even if AgilitySDK is in use, some apps still use legacy barriers. It can be important for integrations
    bool disableD3D12BreakOnError;              // D3D12: don't "SetBreakOnSeverity" for "ERROR" and "CORRUPTION" (messages still go through "CallbackInterface", if supported)
};

// Pass "adapterDescs = NULL" to query the adapter count. With an array, set "adapterDescNum" to its capacity.
// "desiredGraphicsAPIs" controls which backends contribute adapter properties. "ALL" probes every enabled backend
NRI_API Nri(Result) NRI_CALL nriEnumerateAdapters(NriPtr(AdapterDesc) adapterDescs, NonNriRef(uint32_t) adapterDescNum, Nri(GraphicsAPI) desiredGraphicsAPIs NriDefault(GraphicsAPI::ALL));

// Sets Agility process-wide before D3D12 use (including adapter enumeration) and returns setup errors. NULL keeps the current selection
NRI_API Nri(Result) NRI_CALL nriSetD3D12AgilitySdkPath(const char* d3d12AgilitySdkPath);

NRI_API Nri(Result) NRI_CALL nriCreateDevice(const NriRef(DeviceCreationDesc) deviceCreationDesc, NriOut NriRef(Device*) device);
NRI_API void NRI_CALL nriDestroyDevice(NriPtr(Device) device);

// D3D12/D3D11: reports live DXGI objects when the debug interface is available
NRI_API void NRI_CALL nriReportLiveObjects();

// Call after "DEVICE_LOST" to report backend diagnostics and retrieve a binary dump, if available
NRI_API Nri(Result) NRI_CALL nriReportDeviceLostInfo(NriRef(Device) device, NriOut NriRef(DeviceLostDump) deviceLostDump);

NriNamespaceEnd
