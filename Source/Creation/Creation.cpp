// © 2021 NVIDIA Corporation

#ifdef _WIN32
#    include <windows.h> // OutputDebugStringA
#else
#    include <csignal> // raise
#    include <cstdlib> // malloc
#endif

#if NRI_ENABLE_NVTX_SUPPORT
#    include "nvtx3/nvToolsExt.h"
#endif

#if NRI_ENABLE_D3D11_SUPPORT
#    include <d3d11.h>
#    include <dxgidebug.h>
#endif

#if NRI_ENABLE_D3D12_SUPPORT
#    include <d3d12.h>
#    include <d3d12video.h>
#    include <dxgidebug.h>
#endif

#if (NRI_ENABLE_D3D11_SUPPORT || NRI_ENABLE_D3D12_SUPPORT)
#    include <winternl.h> // NTSTATUS, used by "d3dkmthk.h"
#    include <d3dkmthk.h>
#endif

#if NRI_ENABLE_VK_SUPPORT
#    include <vulkan/vulkan.h>
#endif

#if NRI_ENABLE_WGPU_SUPPORT
#    include <webgpu/wgpu.h>
#endif

#include "SharedExternal.h"

#include "LoaderDataLayout.h"

#define ADAPTER_MAX_NUM 32u

using namespace nri;

Result CreateDeviceNONE(const DeviceCreationDesc& deviceCreationDesc, DeviceBase*& device);
Result CreateDeviceD3D11(const DeviceCreationDesc& deviceCreationDesc, const DeviceCreationD3D11Desc& deviceCreationDescD3D11, DeviceBase*& device);
Result CreateDeviceD3D12(const DeviceCreationDesc& deviceCreationDesc, const DeviceCreationD3D12Desc& deviceCreationDescD3D12, DeviceBase*& device);
Result ApplyAgilitySdkPathD3D12(const char* agilitySdkPath);
Result CreateDeviceVK(const DeviceCreationDesc& deviceCreationDesc, const DeviceCreationVKDesc& deviceCreationDescVK, DeviceBase*& device);
Result CreateDeviceWGPU(const DeviceCreationDesc& deviceCreationDesc, DeviceBase*& device);
Result CreateDeviceMetal(const DeviceCreationDesc& deviceCreationDesc, const DeviceCreationMetalDesc& deviceCreationMetalDesc, DeviceBase*& device);
void UpdateAdaptersMetal(AdapterDesc* adapterDescs, uint32_t& adapterDescNum, uint32_t adapterDescMaxNum);
bool GetAdapterDescMetal(AdapterDesc& adapterDesc, void* device);
Result CreateDeviceValidation(const DeviceCreationDesc& deviceCreationDesc, DeviceBase& impl, DeviceBase*& device);

#if NRI_ENABLE_D3D12_SUPPORT
HRESULT CreateAdapterProbeD3D12(const char* agilitySdkPath, IUnknown* adapter, REFIID riid, void** device);
#endif

static inline Result EnumerateAdapters(AdapterDesc* outAdapterDescs, uint32_t& outAdapterDescNum, GraphicsAPI desiredGraphicsAPIs, const char* d3d12AgilitySdkPath);

static constexpr uint64_t Hash(const char* name) {
    return *name != 0 ? *name ^ (33 * Hash(name + 1)) : 5381;
}

constexpr std::array<const char*, (size_t)Message::MAX_NUM> g_messageTypes = {
    "INFO",    // INFO,
    "WARNING", // WARNING,
    "ERROR",   // ERROR
};
NRI_VALIDATE_ARRAY_BY_PTR(g_messageTypes);

static void NRI_CALL MessageCallback(Message messageType, const char* file, uint32_t line, const char* message, void*) {
    const char* messageTypeName = g_messageTypes[(size_t)messageType];

    char buf[NRI_MAX_MESSAGE_LENGTH];
    snprintf(buf, sizeof(buf), "%s (%s:%u) - %s\n", messageTypeName, file, line, message);

    fprintf(stderr, "%s", buf);
#ifdef _WIN32
    OutputDebugStringA(buf);
#endif
}

static void NRI_CALL AbortExecution(void*) {
#ifdef _WIN32
    DebugBreak();
#else
    raise(SIGTRAP);
#endif
}

#ifdef _WIN32

static void* NRI_CALL AlignedMalloc(void*, size_t size, size_t alignment) {
    return _aligned_malloc(size, alignment);
}

static void* NRI_CALL AlignedRealloc(void*, void* memory, size_t size, size_t alignment) {
    return _aligned_realloc(memory, size, alignment);
}

static void NRI_CALL AlignedFree(void*, void* memory) {
    _aligned_free(memory);
}

#else

struct AllocationHeader {
    void* memory;
    size_t size;
};

static void* NRI_CALL AlignedMalloc(void*, size_t size, size_t alignment) {
    size_t effectiveAlignment = std::max(alignment, alignof(AllocationHeader));

    if ((effectiveAlignment & (effectiveAlignment - 1)) || effectiveAlignment > std::numeric_limits<size_t>::max() - sizeof(AllocationHeader) + 1)
        return nullptr;

    size_t overhead = sizeof(AllocationHeader) + effectiveAlignment - 1;

    if (size > std::numeric_limits<size_t>::max() - overhead)
        return nullptr;

    uint8_t* memory = (uint8_t*)malloc(size + overhead);

    if (!memory)
        return nullptr;

    uint8_t* alignedMemory = Align(memory + sizeof(AllocationHeader), effectiveAlignment);
    AllocationHeader* header = (AllocationHeader*)alignedMemory - 1;
    header->memory = memory;
    header->size = size;

    return alignedMemory;
}

static void* NRI_CALL AlignedRealloc(void* userArg, void* memory, size_t size, size_t alignment) {
    if (!memory)
        return AlignedMalloc(userArg, size, alignment);

    AllocationHeader* oldHeader = (AllocationHeader*)memory - 1;
    void* newMemory = AlignedMalloc(userArg, size, alignment);

    if (!newMemory)
        return nullptr;

    memcpy(newMemory, memory, std::min(size, oldHeader->size));
    free(oldHeader->memory);

    return newMemory;
}

static void NRI_CALL AlignedFree(void*, void* memory) {
    if (!memory)
        return;

    free(((AllocationHeader*)memory - 1)->memory);
}

#endif

static void CheckAndSetDefaultCallbacks(DeviceCreationDesc& deviceCreationDesc) {
    if (!deviceCreationDesc.callbackInterface.MessageCallback)
        deviceCreationDesc.callbackInterface.MessageCallback = MessageCallback;

    if (!deviceCreationDesc.callbackInterface.AbortExecution)
        deviceCreationDesc.callbackInterface.AbortExecution = AbortExecution;

    if (!deviceCreationDesc.allocationCallbacks.Allocate || !deviceCreationDesc.allocationCallbacks.Reallocate || !deviceCreationDesc.allocationCallbacks.Free) {
        deviceCreationDesc.allocationCallbacks.Allocate = AlignedMalloc;
        deviceCreationDesc.allocationCallbacks.Reallocate = AlignedRealloc;
        deviceCreationDesc.allocationCallbacks.Free = AlignedFree;
    }
}

static int SortAdapters(const void* pa, const void* pb) {
    constexpr uint64_t SHIFT = 60ull;
    static_assert((uint64_t)Architecture::MAX_NUM <= 1ull << (64ull - SHIFT), "Adjust SHIFT");

    const AdapterDesc* a = (AdapterDesc*)pa;
    uint64_t sa = a->videoMemorySize + a->sharedSystemMemorySize;
    sa |= (uint64_t)(a->architecture) << SHIFT;

    const AdapterDesc* b = (AdapterDesc*)pb;
    uint64_t sb = b->videoMemorySize + b->sharedSystemMemorySize;
    sb |= (uint64_t)(b->architecture) << SHIFT;

    if (sa > sb)
        return -1;

    if (sa < sb)
        return 1;

    return 0;
}

#if (NRI_ENABLE_D3D11_SUPPORT || NRI_ENABLE_D3D12_SUPPORT)

// Indirect-display drivers (remote and virtual monitors) register display-only adapters that DXGI reports with
// the description of the GPU rendering for them. Devices created on them work, but vendor runtimes reject them (NGX:
// "unsupported hw"), and they duplicate the real adapter's identity. Enumeration exposes only render-capable adapters
static inline bool IsDisplayOnlyAdapter(const LUID& luid) {
    D3DKMT_OPENADAPTERFROMLUID openAdapter = {};
    openAdapter.AdapterLuid = luid;
    if (D3DKMTOpenAdapterFromLuid(&openAdapter) != 0)
        return false;

    D3DKMT_ADAPTERTYPE adapterType = {};
    D3DKMT_QUERYADAPTERINFO query = {};
    query.hAdapter = openAdapter.hAdapter;
    query.Type = KMTQAITYPE_ADAPTERTYPE;
    query.pPrivateDriverData = &adapterType;
    query.PrivateDriverDataSize = sizeof(adapterType);
    bool isDisplayOnly = D3DKMTQueryAdapterInfo(&query) == 0 && !adapterType.RenderSupported;

    D3DKMT_CLOSEADAPTER closeAdapter = {};
    closeAdapter.hAdapter = openAdapter.hAdapter;
    D3DKMTCloseAdapter(&closeAdapter);

    return isDisplayOnly;
}

static inline void UpdateAdaptersD3D(AdapterDesc* adapterDescs, uint32_t& adapterDescNum, LUID* precreatedLuid, bool countOnly = false, GraphicsAPI desiredGraphicsAPIs = GraphicsAPI::D3D11 | GraphicsAPI::D3D12, const char* d3d12AgilitySdkPath = nullptr) {
    MaybeUnused(d3d12AgilitySdkPath);

    ComPtr<IDXGIFactory4> dxgifactory;
    if (FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(&dxgifactory))))
        return;

    for (uint32_t i = 0; i < 256 && adapterDescNum < ADAPTER_MAX_NUM; i++) {
        ComPtr<IDXGIAdapter1> adapter;
        HRESULT hr = dxgifactory->EnumAdapters1(i, &adapter);
        if (hr == DXGI_ERROR_NOT_FOUND)
            break;

        DXGI_ADAPTER_DESC1 desc = {};
        if (FAILED(adapter->GetDesc1(&desc)))
            continue;

        if (!precreatedLuid && IsDisplayOnlyAdapter(desc.AdapterLuid))
            continue;

        // Logic: append unique or wait for "precreated"
        Uid_t uid = {};
        memcpy(&uid.low, &desc.AdapterLuid, sizeof(uid.low));

        uint32_t n = 0;
        if (precreatedLuid) {
            Uid_t uidNeeded = {};
            memcpy(&uidNeeded.low, precreatedLuid, sizeof(uidNeeded.low));

            if (!CompareUid(uid, uidNeeded))
                continue;
        } else {
            for (; n < adapterDescNum; n++) {
                if (CompareUid(adapterDescs[n].uid, uid))
                    break;
            }
        }

        AdapterDesc& adapterDesc = adapterDescs[n];

        // DXGI adapters are counted regardless of API support. Keep the identity needed for backend deduplication only
        if (countOnly) {
            if (n == adapterDescNum) {
                adapterDescNum++;
                adapterDesc.uid = uid;
                adapterDesc.deviceId = desc.DeviceId;
                adapterDesc.vendor = GetVendorFromID(desc.VendorId);
            }
            continue;
        }

        // Update GAPI support
#    if NRI_ENABLE_D3D11_SUPPORT
        ComPtr<ID3D11Device> deviceD3D11;
        if (desiredGraphicsAPIs & GraphicsAPI::D3D11) {
            D3D_FEATURE_LEVEL levels[2] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
            uint32_t levelNum = GetCountOf(levels);
            hr = D3D11CreateDevice(adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, levels, levelNum, D3D11_SDK_VERSION, &deviceD3D11, nullptr, nullptr);
            if (SUCCEEDED(hr))
                adapterDesc.supportedGraphicsAPIs |= GraphicsAPI::D3D11;
        }
#    endif

#    if NRI_ENABLE_D3D12_SUPPORT
        ComPtr<ID3D12Device> probeDeviceD3D12;
        if (desiredGraphicsAPIs & GraphicsAPI::D3D12) {
            // Without D3D11, new adapters reuse a D3D12 device for support, architecture and video queries. Existing adapters keep support-only probes
            if (!(desiredGraphicsAPIs & GraphicsAPI::D3D11) && n == adapterDescNum)
                hr = CreateAdapterProbeD3D12(d3d12AgilitySdkPath, adapter, IID_PPV_ARGS(&probeDeviceD3D12));
            if (!probeDeviceD3D12)
                hr = CreateAdapterProbeD3D12(d3d12AgilitySdkPath, adapter, __uuidof(ID3D12Device), nullptr);
            if (SUCCEEDED(hr))
                adapterDesc.supportedGraphicsAPIs |= GraphicsAPI::D3D12;
        }
#    endif

        // Logic: advance or skip
        if (n != adapterDescNum)
            continue;

        adapterDescNum++;

        { // Driver version
            LARGE_INTEGER driverVersion;
            if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &driverVersion)))
                adapterDesc.driverVersion = driverVersion.LowPart;
        }

        // Architecture
        if (desc.Flags == DXGI_ADAPTER_FLAG_NONE) {
#    if NRI_ENABLE_D3D11_SUPPORT
            // Simpler and faster
            if (deviceD3D11) {
                D3D11_FEATURE_DATA_D3D11_OPTIONS2 options2 = {};
                hr = deviceD3D11->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS2, &options2, sizeof(options2));
                if (SUCCEEDED(hr))
                    adapterDesc.architecture = options2.UnifiedMemoryArchitecture ? Architecture::INTEGRATED : Architecture::DISCRETE;
            }
#    endif
#    if NRI_ENABLE_D3D12_SUPPORT
#        if NRI_ENABLE_D3D11_SUPPORT
            bool useD3D12Architecture = !(desiredGraphicsAPIs & GraphicsAPI::D3D11);
#        else
            const bool useD3D12Architecture = true;
#        endif
            if (useD3D12Architecture && (desiredGraphicsAPIs & GraphicsAPI::D3D12)) {
                ComPtr<ID3D12Device> deviceD3D12 = probeDeviceD3D12;
                if (!deviceD3D12)
                    CreateAdapterProbeD3D12(d3d12AgilitySdkPath, adapter, IID_PPV_ARGS(&deviceD3D12));
                if (deviceD3D12) {
                    D3D12_FEATURE_DATA_ARCHITECTURE architecture = {};
                    hr = deviceD3D12->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE, &architecture, sizeof(architecture));
                    if (SUCCEEDED(hr))
                        adapterDesc.architecture = architecture.UMA ? Architecture::INTEGRATED : Architecture::DISCRETE;
                }
            }
#    endif
        } else if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
            adapterDesc.architecture = Architecture::SOFTWARE;
        else if (desc.Flags & DXGI_ADAPTER_FLAG_REMOTE)
            adapterDesc.architecture = Architecture::VIRTUAL;

        // Advertise reasonable values for queue counts (can't be queried in D3D)
        adapterDesc.queueNum[(uint32_t)QueueType::GRAPHICS] = 4;
        adapterDesc.queueNum[(uint32_t)QueueType::COMPUTE] = 4;
        adapterDesc.queueNum[(uint32_t)QueueType::COPY] = 4;

#    if NRI_ENABLE_D3D12_SUPPORT
        if (desiredGraphicsAPIs & GraphicsAPI::D3D12) {
            ComPtr<ID3D12Device> deviceD3D12 = probeDeviceD3D12;
            if (!deviceD3D12)
                CreateAdapterProbeD3D12(d3d12AgilitySdkPath, adapter, IID_PPV_ARGS(&deviceD3D12));
            if (deviceD3D12) {
                ComPtr<ID3D12VideoDevice> videoDevice;
                if (SUCCEEDED(deviceD3D12->QueryInterface(IID_PPV_ARGS(&videoDevice)))) {
                    adapterDesc.queueNum[(uint32_t)QueueType::VIDEO_DECODE] = 4;
                    adapterDesc.queueNum[(uint32_t)QueueType::VIDEO_ENCODE] = 4;
                }
            }
        }
#    endif

        // Other fields
        adapterDesc.uid = uid;
        adapterDesc.deviceId = desc.DeviceId;
        adapterDesc.vendor = GetVendorFromID(desc.VendorId);
        adapterDesc.videoMemorySize = desc.DedicatedVideoMemory + desc.DedicatedSystemMemory;
        adapterDesc.sharedSystemMemorySize = desc.SharedSystemMemory;

        wcstombs(adapterDesc.name, desc.Description, GetCountOf(adapterDesc.name) - 1);

        // Logic: only one "adapterDesc" is needed for "precreated"
        if (precreatedLuid)
            break;
    }
}

#endif

#if NRI_ENABLE_VK_SUPPORT

static inline uint32_t GetVideoCodecNumVK(VkVideoCodecOperationFlagsKHR videoCodecOperations, bool decode) {
    constexpr VkVideoCodecOperationFlagsKHR VIDEO_DECODE_CODEC_OPERATION_MASK_CREATION = 0x0000FFFF;
    constexpr VkVideoCodecOperationFlagsKHR VIDEO_ENCODE_CODEC_OPERATION_MASK_CREATION = 0xFFFF0000;

    VkVideoCodecOperationFlagsKHR mask = decode ? VIDEO_DECODE_CODEC_OPERATION_MASK_CREATION : VIDEO_ENCODE_CODEC_OPERATION_MASK_CREATION;
    videoCodecOperations &= mask;

    uint32_t num = 0;
    while (videoCodecOperations) {
        num += videoCodecOperations & 1;
        videoCodecOperations >>= 1;
    }

    return num;
}

static void UpdateAdaptersVK(AdapterDesc* adapterDescs, uint32_t& adapterDescNum, VkPhysicalDevice precreatedPhysicalDevice) {
    // Variables first
    VkApplicationInfo applicationInfo = {};
    applicationInfo.apiVersion = VK_API_VERSION_1_2; // 1.3 not needed here

    VkInstanceCreateInfo instanceCreateInfo = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    instanceCreateInfo.pApplicationInfo = &applicationInfo;

    VkInstance instance = VK_NULL_HANDLE;
    Uid_t uidNeeded = {};
    VkResult vkResult = VK_SUCCESS;
    uint32_t physicalDeviceNum = 0;
    uint32_t maxFamilyNum = 1;
    VkPhysicalDevice* physicalDevices = nullptr;
    VkQueueFamilyProperties2* familyProps2 = nullptr;
    VkQueueFamilyVideoPropertiesKHR* familyVideoProps = nullptr;
    PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;
    PFN_vkCreateInstance vkCreateInstance = nullptr;
    PFN_vkDestroyInstance vkDestroyInstance = nullptr;
    PFN_vkEnumeratePhysicalDevices vkEnumeratePhysicalDevices = nullptr;
    PFN_vkGetPhysicalDeviceProperties2 vkGetPhysicalDeviceProperties2 = nullptr;
    PFN_vkGetPhysicalDeviceMemoryProperties vkGetPhysicalDeviceMemoryProperties = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties2 vkGetPhysicalDeviceQueueFamilyProperties2 = nullptr;

#    ifdef __APPLE__
    std::array<const char*, 2> instanceExtensions = {"VK_KHR_get_physical_device_properties2", VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME};

    instanceCreateInfo.enabledExtensionCount = (uint32_t)instanceExtensions.size();
    instanceCreateInfo.ppEnabledExtensionNames = instanceExtensions.data();
    instanceCreateInfo.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#    endif

    // Get loader
    Library* loader = LoadSharedLibrary(NRI_VULKAN_LOADER_NAME);
    if (!loader)
        goto CLEANUP;

    // Get the entry point
    vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)GetSharedLibraryFunction(*loader, "vkGetInstanceProcAddr");
    if (!vkGetInstanceProcAddr)
        goto CLEANUP;

    // Create instance
    vkCreateInstance = (PFN_vkCreateInstance)vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkCreateInstance");
    if (!vkCreateInstance)
        goto CLEANUP;

    vkResult = vkCreateInstance(&instanceCreateInfo, nullptr, &instance);
    if (vkResult != VK_SUCCESS)
        goto CLEANUP;

    // Get needed functions
    vkDestroyInstance = (PFN_vkDestroyInstance)vkGetInstanceProcAddr(instance, "vkDestroyInstance");
    vkEnumeratePhysicalDevices = (PFN_vkEnumeratePhysicalDevices)vkGetInstanceProcAddr(instance, "vkEnumeratePhysicalDevices");
    vkGetPhysicalDeviceProperties2 = (PFN_vkGetPhysicalDeviceProperties2)vkGetInstanceProcAddr(instance, "vkGetPhysicalDeviceProperties2");
    vkGetPhysicalDeviceMemoryProperties = (PFN_vkGetPhysicalDeviceMemoryProperties)vkGetInstanceProcAddr(instance, "vkGetPhysicalDeviceMemoryProperties");
    vkGetPhysicalDeviceQueueFamilyProperties2 = (PFN_vkGetPhysicalDeviceQueueFamilyProperties2)vkGetInstanceProcAddr(instance, "vkGetPhysicalDeviceQueueFamilyProperties2");

    if (!vkDestroyInstance || !vkEnumeratePhysicalDevices || !vkGetPhysicalDeviceProperties2)
        goto CLEANUP;

    vkResult = vkEnumeratePhysicalDevices(instance, &physicalDeviceNum, nullptr);
    if (vkResult != VK_SUCCESS)
        goto CLEANUP;

    // Query physical devices (a device is created on one physical device, not on a group)
    physicalDevices = (VkPhysicalDevice*)alloca(sizeof(VkPhysicalDevice) * physicalDeviceNum);
    vkEnumeratePhysicalDevices(instance, &physicalDeviceNum, physicalDevices);

    // Max queue families
    if (vkGetPhysicalDeviceQueueFamilyProperties2) {
        for (uint32_t i = 0; i < physicalDeviceNum; i++) {
            VkPhysicalDevice physicalDevice = physicalDevices[i];
            uint32_t familyNum = 0;
            vkGetPhysicalDeviceQueueFamilyProperties2(physicalDevice, &familyNum, nullptr);

            maxFamilyNum = std::max(maxFamilyNum, familyNum);
        }
    }

    familyProps2 = (VkQueueFamilyProperties2*)alloca(sizeof(VkQueueFamilyProperties2) * maxFamilyNum);
    familyVideoProps = (VkQueueFamilyVideoPropertiesKHR*)alloca(sizeof(VkQueueFamilyVideoPropertiesKHR) * maxFamilyNum);
    for (uint32_t i = 0; i < maxFamilyNum; i++) {
        familyProps2[i] = {VK_STRUCTURE_TYPE_QUEUE_FAMILY_PROPERTIES_2};
        familyVideoProps[i] = {VK_STRUCTURE_TYPE_QUEUE_FAMILY_VIDEO_PROPERTIES_KHR};
        familyProps2[i].pNext = &familyVideoProps[i];
    }

    // Precreated physical device
    if (precreatedPhysicalDevice) {
        VkPhysicalDeviceProperties2 deviceProps2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};

        VkPhysicalDeviceIDProperties deviceIDProperties = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
        deviceProps2.pNext = &deviceIDProperties;

        vkGetPhysicalDeviceProperties2(precreatedPhysicalDevice, &deviceProps2);

        uidNeeded = ConstructUid(deviceIDProperties.deviceLUID, deviceIDProperties.deviceUUID, deviceIDProperties.deviceLUIDValid);
    }

    // Query physical devices properties
    for (uint32_t i = 0; i < physicalDeviceNum && adapterDescNum < ADAPTER_MAX_NUM; i++) {
        VkPhysicalDevice physicalDevice = physicalDevices[i];

        VkPhysicalDeviceProperties2 deviceProps2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};

        VkPhysicalDeviceIDProperties deviceIDProperties = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
        deviceProps2.pNext = &deviceIDProperties;

        vkGetPhysicalDeviceProperties2(physicalDevice, &deviceProps2);

        // Logic: append unique or wait for "precreated"
        Uid_t uid = ConstructUid(deviceIDProperties.deviceLUID, deviceIDProperties.deviceUUID, deviceIDProperties.deviceLUIDValid);
        uint32_t n = 0;
        if (precreatedPhysicalDevice) {
            if (!CompareUid(uid, uidNeeded))
                continue;
        } else {
            for (; n < adapterDescNum; n++) {
                if (CompareUid(adapterDescs[n].uid, uid))
                    break;
            }
        }

        AdapterDesc& adapterDesc = adapterDescs[n];

        // Update GAPI support
        adapterDesc.supportedGraphicsAPIs |= GraphicsAPI::VK;

        // Logic: advance or skip
        if (n != adapterDescNum)
            continue;

        adapterDescNum++;

        // Architecture
        const VkPhysicalDeviceProperties& deviceProps = deviceProps2.properties;

        if (deviceProps.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
            adapterDesc.architecture = Architecture::DISCRETE;
        else if (deviceProps.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU)
            adapterDesc.architecture = Architecture::INTEGRATED;
        else if (deviceProps.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU)
            adapterDesc.architecture = Architecture::SOFTWARE;
        else if (deviceProps.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU)
            adapterDesc.architecture = Architecture::VIRTUAL;

        // Memory size
        if (vkGetPhysicalDeviceMemoryProperties) {
            VkPhysicalDeviceMemoryProperties memoryProperties = {};
            vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memoryProperties);

            // https://registry.khronos.org/vulkan/specs/1.3-extensions/man/html/VkPhysicalDeviceMemoryProperties.html
            for (uint32_t j = 0; j < memoryProperties.memoryHeapCount; j++) {
                // From spec: In UMA systems ... implementation must advertise the heap as device-local
                if ((memoryProperties.memoryHeaps[j].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0 && deviceProps.deviceType != VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU)
                    adapterDesc.videoMemorySize += memoryProperties.memoryHeaps[j].size;
                else
                    adapterDesc.sharedSystemMemorySize += memoryProperties.memoryHeaps[j].size;
            }
        }

        // Queues
        if (vkGetPhysicalDeviceQueueFamilyProperties2) {
            uint32_t familyNum = maxFamilyNum;
            vkGetPhysicalDeviceQueueFamilyProperties2(physicalDevice, &familyNum, familyProps2);

            std::array<uint32_t, (size_t)QueueType::MAX_NUM> scores = {};
            for (uint32_t j = 0; j < familyNum; j++) {
                const VkQueueFamilyProperties& familyProps = familyProps2[j].queueFamilyProperties;

                QueueFamilyProps props = {};
                props.queueCount = familyProps.queueCount;
                props.videoDecodeCodecNum = GetVideoCodecNumVK(familyVideoProps[j].videoCodecOperations, true);
                props.videoEncodeCodecNum = GetVideoCodecNumVK(familyVideoProps[j].videoCodecOperations, false);
                props.graphics = familyProps.queueFlags & VK_QUEUE_GRAPHICS_BIT;
                props.compute = familyProps.queueFlags & VK_QUEUE_COMPUTE_BIT;
                props.copy = familyProps.queueFlags & VK_QUEUE_TRANSFER_BIT;
                props.sparse = familyProps.queueFlags & VK_QUEUE_SPARSE_BINDING_BIT;
                props.videoDecode = (familyProps.queueFlags & VK_QUEUE_VIDEO_DECODE_BIT_KHR) && props.videoDecodeCodecNum;
                props.videoEncode = (familyProps.queueFlags & VK_QUEUE_VIDEO_ENCODE_BIT_KHR) && props.videoEncodeCodecNum;
                props.protect = familyProps.queueFlags & VK_QUEUE_PROTECTED_BIT;
                props.opticalFlow = familyProps.queueFlags & VK_QUEUE_OPTICAL_FLOW_BIT_NV;

                QueueType queueType = TrySelectPreferredQueueType(props, scores);
                while (queueType != QueueType::MAX_NUM) {
                    adapterDesc.queueNum[(size_t)queueType] = familyProps.queueCount;
                    queueType = TrySelectPreferredQueueType(props, scores);
                }
            }
        }

        // Other fields
        adapterDesc.uid = uid;
        adapterDesc.deviceId = deviceProps.deviceID;
        adapterDesc.driverVersion = deviceProps.driverVersion;
        adapterDesc.vendor = GetVendorFromID(deviceProps.vendorID);

        strncpy(adapterDesc.name, deviceProps.deviceName, sizeof(adapterDesc.name));

        // Logic: only one "adapterDesc" is needed for "precreated"
        if (precreatedPhysicalDevice)
            break;
    }

CLEANUP:
    if (vkDestroyInstance && instance)
        vkDestroyInstance(instance, nullptr);

    if (loader)
        UnloadSharedLibrary(*loader);
}

#endif

#if NRI_ENABLE_WGPU_SUPPORT

static inline Architecture GetArchitecture(WGPUAdapterType adapterType) {
    switch (adapterType) {
        case WGPUAdapterType_DiscreteGPU:
            return Architecture::DISCRETE;
        case WGPUAdapterType_IntegratedGPU:
            return Architecture::INTEGRATED;
        case WGPUAdapterType_CPU:
            return Architecture::SOFTWARE;
        default:
            return Architecture::UNKNOWN;
    }
}

static void CopyString(char* dst, size_t dstSize, WGPUStringView src) {
    if (!dstSize)
        return;

    size_t n = src.data ? std::min(src.length, dstSize - 1) : 0;
    if (n)
        memcpy(dst, src.data, n);

    dst[n] = 0;
}

static void UpdateAdaptersWGPU(AdapterDesc* adapterDescs, uint32_t& adapterDescNum) {
    WGPUInstanceExtras instanceExtras = {};
    instanceExtras.chain.sType = (WGPUSType)WGPUSType_InstanceExtras;
    instanceExtras.backends = WGPUInstanceBackend_Primary;

    WGPUInstanceDescriptor instanceDesc = WGPU_INSTANCE_DESCRIPTOR_INIT;
    instanceDesc.nextInChain = &instanceExtras.chain;

    WGPUInstance instance = wgpuCreateInstance(&instanceDesc);
    if (!instance)
        return;

    WGPUInstanceEnumerateAdapterOptions options = {};
    options.backends = WGPUInstanceBackend_Primary;

    size_t wgpuAdapterNum = wgpuInstanceEnumerateAdapters(instance, &options, nullptr);
    WGPUAdapter* wgpuAdapters = (WGPUAdapter*)alloca(sizeof(WGPUAdapter) * wgpuAdapterNum);
    wgpuAdapterNum = wgpuInstanceEnumerateAdapters(instance, &options, wgpuAdapters);

    for (size_t i = 0; i < wgpuAdapterNum; i++) {
        WGPUAdapterInfo adapterInfo = WGPU_ADAPTER_INFO_INIT;
        if (wgpuAdapterGetInfo(wgpuAdapters[i], &adapterInfo) != WGPUStatus_Success) {
            wgpuAdapterRelease(wgpuAdapters[i]);

            continue;
        }

        if (wgpuAdapterHasFeature(wgpuAdapters[i], (WGPUFeatureName)WGPUNativeFeature_Immediates) != WGPU_TRUE) {
            wgpuAdapterInfoFreeMembers(adapterInfo);
            wgpuAdapterRelease(wgpuAdapters[i]);

            continue;
        }

        WGPULimits limits = WGPU_LIMITS_INIT;
        if (wgpuAdapterGetLimits(wgpuAdapters[i], &limits) != WGPUStatus_Success || limits.maxImmediateSize < 256) {
            wgpuAdapterInfoFreeMembers(adapterInfo);
            wgpuAdapterRelease(wgpuAdapters[i]);

            continue;
        }

        Vendor vendor = GetVendorFromID(adapterInfo.vendorID);
        uint32_t n = 0;
        for (; n < adapterDescNum; n++) {
            bool isSameDevice = adapterInfo.vendorID != 0 && adapterInfo.deviceID != 0 && adapterDescs[n].vendor == vendor && adapterDescs[n].deviceId == adapterInfo.deviceID;
            if (isSameDevice)
                break;
        }

        if (n == adapterDescNum) {
            if (adapterDescNum == ADAPTER_MAX_NUM) {
                wgpuAdapterInfoFreeMembers(adapterInfo);
                wgpuAdapterRelease(wgpuAdapters[i]);

                continue;
            }

            AdapterDesc& adapterDesc = adapterDescs[adapterDescNum++];
            adapterDesc.sharedSystemMemorySize = 128ull << 30;
            adapterDesc.queueNum[(uint32_t)QueueType::GRAPHICS] = 1;
            adapterDesc.queueNum[(uint32_t)QueueType::COMPUTE] = 0;
            adapterDesc.queueNum[(uint32_t)QueueType::COPY] = 0;
            adapterDesc.vendor = vendor;
            adapterDesc.architecture = GetArchitecture(adapterInfo.adapterType);
            adapterDesc.deviceId = adapterInfo.deviceID;

            CopyString(adapterDesc.name, sizeof(adapterDesc.name), adapterInfo.device);

            if (!adapterDesc.name[0])
                strncpy(adapterDesc.name, "WGPU", sizeof(adapterDesc.name));
        }

        adapterDescs[n].supportedGraphicsAPIs |= GraphicsAPI::WGPU;

        wgpuAdapterInfoFreeMembers(adapterInfo);
        wgpuAdapterRelease(wgpuAdapters[i]);
    }

    wgpuInstanceRelease(instance);
}

#endif

static Result FinalizeDeviceCreation(const DeviceCreationDesc& deviceCreationDesc, DeviceBase& deviceImpl, Device*& device) {
    MaybeUnused(deviceCreationDesc);
#if NRI_ENABLE_VALIDATION_SUPPORT
    if (deviceCreationDesc.enableNRIValidation && deviceCreationDesc.graphicsAPI != GraphicsAPI::NONE) {
        DeviceBase* deviceVal = nullptr;
        Result result = CreateDeviceValidation(deviceCreationDesc, deviceImpl, deviceVal);
        if (result != Result::SUCCESS)
            return result;

        device = (Device*)deviceVal;
    } else
#endif
        device = (Device*)&deviceImpl;

#if NRI_ENABLE_NVTX_SUPPORT
    nvtxInitialize(nullptr); // needed only to avoid stalls on the first use
#endif

    return Result::SUCCESS;
}

NRI_API Result NRI_CALL nriGetInterface(const Device& device, const char* interfaceName, size_t interfaceSize, void* interfacePtr) {
    if (strstr(interfaceName, "nri::") == interfaceName)
        interfaceName += 5;
    else if (strstr(interfaceName, "Nri") == interfaceName)
        interfaceName += 3;

    uint64_t hash = Hash(interfaceName);
    size_t realInterfaceSize = size_t(-1);
    Result result = Result::INVALID_ARGUMENT;
    const DeviceBase& deviceBase = (DeviceBase&)device;

    memset(interfacePtr, 0, interfaceSize);

    if (hash == Hash(NRI_STRINGIFY(CoreInterface))) {
        realInterfaceSize = sizeof(CoreInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(CoreInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(LegacyInterface))) {
        realInterfaceSize = sizeof(LegacyInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(LegacyInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(DescriptorHeapInterface))) {
        realInterfaceSize = sizeof(DescriptorHeapInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(DescriptorHeapInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(ImguiInterface))) {
        realInterfaceSize = sizeof(ImguiInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(ImguiInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(HelperInterface))) {
        realInterfaceSize = sizeof(HelperInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(HelperInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(LoaderInterface))) {
        realInterfaceSize = sizeof(LoaderInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(LoaderInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(LowLatencyInterface))) {
        realInterfaceSize = sizeof(LowLatencyInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(LowLatencyInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(MeshShaderInterface))) {
        realInterfaceSize = sizeof(MeshShaderInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(MeshShaderInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(RayTracingInterface))) {
        realInterfaceSize = sizeof(RayTracingInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(RayTracingInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(SparseInterface))) {
        realInterfaceSize = sizeof(SparseInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(SparseInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(VideoInterface))) {
        realInterfaceSize = sizeof(VideoInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(VideoInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(StreamerInterface))) {
        realInterfaceSize = sizeof(StreamerInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(StreamerInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(SwapChainInterface))) {
        realInterfaceSize = sizeof(SwapChainInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(SwapChainInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(UpscalerInterface))) {
        realInterfaceSize = sizeof(UpscalerInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(UpscalerInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(WrapperD3D11Interface))) {
        realInterfaceSize = sizeof(WrapperD3D11Interface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(WrapperD3D11Interface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(WrapperD3D12Interface))) {
        realInterfaceSize = sizeof(WrapperD3D12Interface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(WrapperD3D12Interface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(WrapperMetalInterface))) {
        realInterfaceSize = sizeof(WrapperMetalInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(WrapperMetalInterface*)interfacePtr);
    } else if (hash == Hash(NRI_STRINGIFY(WrapperVKInterface))) {
        realInterfaceSize = sizeof(WrapperVKInterface);
        if (realInterfaceSize == interfaceSize)
            result = deviceBase.FillFunctionTable(*(WrapperVKInterface*)interfacePtr);
    }

    if (result == Result::INVALID_ARGUMENT)
        NRI_REPORT_ERROR(&deviceBase, "Unknown interface '%s'!", interfaceName);
    else if (interfaceSize != realInterfaceSize)
        NRI_REPORT_ERROR(&deviceBase, "Interface '%s' has invalid size=%u bytes, while %u bytes expected by the implementation", interfaceName, interfaceSize, realInterfaceSize);
    else if (result == Result::UNSUPPORTED)
        NRI_REPORT_WARNING(&deviceBase, "Interface '%s' is not supported by the device!", interfaceName);
    else {
        const void* const* const begin = (void**)interfacePtr;
        const void* const* const end = begin + realInterfaceSize / sizeof(void*);

        for (const void* const* current = begin; current != end; current++) {
            if (!(*current)) {
                NRI_REPORT_ERROR(&deviceBase, "Invalid function table: function #%u is NULL!", uint32_t(current - begin));
                return Result::FAILURE;
            }
        }
    }

    return result;
}

NRI_API void NRI_CALL nriBeginAnnotation(const char* name, uint32_t bgra) {
    MaybeUnused(name, bgra);

#if NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS
#    if NRI_ENABLE_NVTX_SUPPORT

    nvtxEventAttributes_t eventAttrib = {};
    eventAttrib.version = NVTX_VERSION;
    eventAttrib.size = NVTX_EVENT_ATTRIB_STRUCT_SIZE;
    eventAttrib.colorType = bgra == BGRA_UNUSED ? NVTX_COLOR_UNKNOWN : NVTX_COLOR_ARGB;
    eventAttrib.color = bgra;
    eventAttrib.messageType = NVTX_MESSAGE_TYPE_ASCII;
    eventAttrib.message.ascii = name;

    nvtxRangePushEx(&eventAttrib);

#    else

    // TODO: add PIX

#    endif
#endif
}

NRI_API void NRI_CALL nriEndAnnotation() {
#if NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS
#    if NRI_ENABLE_NVTX_SUPPORT

    nvtxRangePop();

#    else

    // TODO: add PIX

#    endif
#endif
}

NRI_API void NRI_CALL nriAnnotation(const char* name, uint32_t bgra) {
    MaybeUnused(name, bgra);

#if NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS
#    if NRI_ENABLE_NVTX_SUPPORT

    nvtxEventAttributes_t eventAttrib = {};
    eventAttrib.version = NVTX_VERSION;
    eventAttrib.size = NVTX_EVENT_ATTRIB_STRUCT_SIZE;
    eventAttrib.colorType = bgra == BGRA_UNUSED ? NVTX_COLOR_UNKNOWN : NVTX_COLOR_ARGB;
    eventAttrib.color = bgra;
    eventAttrib.messageType = NVTX_MESSAGE_TYPE_ASCII;
    eventAttrib.message.ascii = name;

    nvtxMarkEx(&eventAttrib);

#    else

    // TODO: add PIX

#    endif
#endif
}

#if NRI_ENABLE_NVTX_SUPPORT
#    if (defined __linux__)
#        include <sys/syscall.h>
#    elif (defined __APPLE__)
#        include <sys/syscall.h>
#    elif (defined __ANDROID__)
#        include <unistd.h>
#    elif (defined _WIN64)
#        include <processthreadsapi.h>
#    endif

NRI_API void NRI_CALL nriSetThreadName(const char* name) {
    uint64_t tid = 0;
#    if (defined __linux__)
    tid = syscall(SYS_gettid);
#    elif (defined __APPLE__)
    pthread_threadid_np(nullptr, &tid);
#    elif (defined __ANDROID__)
    tid = gettid();
#    elif (defined _WIN64)
    tid = GetCurrentThreadId();
#    endif

    nvtxNameOsThreadA((uint32_t)tid, name);
}

#else

NRI_API void NRI_CALL nriSetThreadName(const char*) {
}

#endif

NRI_API Result NRI_CALL nriCreateDevice(const DeviceCreationDesc& deviceCreationDesc, Device*& device) {
    device = nullptr;
    Result result = Result::UNSUPPORTED;
    DeviceBase* deviceImpl = nullptr;
    DeviceCreationDesc modifiedDeviceCreationDesc = deviceCreationDesc;
    CheckAndSetDefaultCallbacks(modifiedDeviceCreationDesc);

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    const D3D12ExperimentalFeaturesDesc& featureDesc = modifiedDeviceCreationDesc.d3d12ExperimentalFeatures;
    if (modifiedDeviceCreationDesc.graphicsAPI == GraphicsAPI::D3D12 && featureDesc.featureNum) {
        if (!featureDesc.features || ((featureDesc.configurationData == nullptr) != (featureDesc.configurationSizes == nullptr)))
            return Result::INVALID_ARGUMENT;
    }
#endif

    // Valid adapter expected (take 1st compatible)
    uint32_t adapterDescNum = ADAPTER_MAX_NUM;
    std::array<AdapterDesc, ADAPTER_MAX_NUM> adapterDescs = {};
    AdapterDesc adapterDesc = {};

#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    // The selected adapter's support mask may describe a different runtime
    if (modifiedDeviceCreationDesc.adapterDesc && modifiedDeviceCreationDesc.graphicsAPI == GraphicsAPI::D3D12
        && modifiedDeviceCreationDesc.d3d12AgilitySdkPath && !(modifiedDeviceCreationDesc.adapterDesc->supportedGraphicsAPIs & GraphicsAPI::D3D12)) {
        LUID luid = {};
        uint32_t matchedAdapterNum = 0;

        adapterDesc = *modifiedDeviceCreationDesc.adapterDesc;
        memcpy(&luid, &adapterDesc.uid.low, sizeof(luid));
        UpdateAdaptersD3D(&adapterDesc, matchedAdapterNum, &luid, false, GraphicsAPI::D3D12, modifiedDeviceCreationDesc.d3d12AgilitySdkPath);
        modifiedDeviceCreationDesc.adapterDesc = &adapterDesc;
    }
#endif

    if (!modifiedDeviceCreationDesc.adapterDesc) {
        // Skip the D3D probe for Vulkan so it cannot keep "D3D12Core.dll" loaded. D3D12 still uses Vulkan queue counts
        GraphicsAPI desiredGraphicsAPIs = modifiedDeviceCreationDesc.graphicsAPI == GraphicsAPI::VK ? GraphicsAPI::VK : GraphicsAPI::ALL;
        const char* d3d12AgilitySdkPath = (modifiedDeviceCreationDesc.graphicsAPI == GraphicsAPI::D3D12) ? modifiedDeviceCreationDesc.d3d12AgilitySdkPath : nullptr;
        EnumerateAdapters(adapterDescs.data(), adapterDescNum, desiredGraphicsAPIs, d3d12AgilitySdkPath);

        for (uint32_t i = 0; i < adapterDescNum; i++) {
            if (adapterDescs[i].supportedGraphicsAPIs & modifiedDeviceCreationDesc.graphicsAPI) {
                adapterDesc = adapterDescs[i];
                break;
            }
        }
        modifiedDeviceCreationDesc.adapterDesc = &adapterDesc;
    }

    if ((modifiedDeviceCreationDesc.adapterDesc->supportedGraphicsAPIs & modifiedDeviceCreationDesc.graphicsAPI) == 0)
        return Result::UNSUPPORTED;

    // Valid queue families expected
    Vector<QueueFamilyDesc> queueFamilies(modifiedDeviceCreationDesc.allocationCallbacks);

    if (!modifiedDeviceCreationDesc.queueFamilyNum) {
        QueueFamilyDesc graphicsQueue = {};
        graphicsQueue.queueNum = 1;
        graphicsQueue.queueType = QueueType::GRAPHICS;
        queueFamilies.push_back(graphicsQueue);

        modifiedDeviceCreationDesc.queueFamilyNum = 1;
    } else
        queueFamilies.assign(modifiedDeviceCreationDesc.queueFamilies, modifiedDeviceCreationDesc.queueFamilies + modifiedDeviceCreationDesc.queueFamilyNum);

    modifiedDeviceCreationDesc.queueFamilies = queueFamilies.data();

    for (uint32_t i = 0; i < modifiedDeviceCreationDesc.queueFamilyNum; i++) {
        QueueFamilyDesc& queueFamily = queueFamilies[i];
        uint32_t queueType = (uint32_t)queueFamily.queueType;
        if (queueType >= (uint32_t)QueueType::MAX_NUM)
            return Result::INVALID_ARGUMENT;

        uint32_t supportedQueueNum = modifiedDeviceCreationDesc.adapterDesc->queueNum[queueType];
        if (queueFamily.queueNum > supportedQueueNum)
            queueFamily.queueNum = supportedQueueNum;
    }

#if NRI_ENABLE_NONE_SUPPORT
    if (modifiedDeviceCreationDesc.graphicsAPI == GraphicsAPI::NONE)
        result = CreateDeviceNONE(modifiedDeviceCreationDesc, deviceImpl);
#endif

#if NRI_ENABLE_D3D11_SUPPORT
    if (modifiedDeviceCreationDesc.graphicsAPI == GraphicsAPI::D3D11)
        result = CreateDeviceD3D11(modifiedDeviceCreationDesc, {}, deviceImpl);
#endif

#if NRI_ENABLE_D3D12_SUPPORT
    if (modifiedDeviceCreationDesc.graphicsAPI == GraphicsAPI::D3D12)
        result = CreateDeviceD3D12(modifiedDeviceCreationDesc, {}, deviceImpl);
#endif

#if NRI_ENABLE_VK_SUPPORT
    if (modifiedDeviceCreationDesc.graphicsAPI == GraphicsAPI::VK)
        result = CreateDeviceVK(modifiedDeviceCreationDesc, {}, deviceImpl);
#endif

#if NRI_ENABLE_WGPU_SUPPORT
    if (modifiedDeviceCreationDesc.graphicsAPI == GraphicsAPI::WGPU)
        result = CreateDeviceWGPU(modifiedDeviceCreationDesc, deviceImpl);
#endif

#if NRI_ENABLE_METAL_SUPPORT
    if (modifiedDeviceCreationDesc.graphicsAPI == GraphicsAPI::METAL)
        result = CreateDeviceMetal(modifiedDeviceCreationDesc, {}, deviceImpl);
#endif

    if (result != Result::SUCCESS)
        return result;

    return FinalizeDeviceCreation(modifiedDeviceCreationDesc, *deviceImpl, device);
}

NRI_API Result NRI_CALL nriCreateDeviceFromMetalDevice(const DeviceCreationMetalDesc& deviceCreationMetalDesc, Device*& device) {
    device = nullptr;
    DeviceCreationDesc deviceCreationDesc = {};
    deviceCreationDesc.graphicsAPI = GraphicsAPI::METAL;

    AdapterDesc adapterDesc = {};
    deviceCreationDesc.adapterDesc = &adapterDesc;

    // Copy what is possible to the main "desc"
    deviceCreationDesc.callbackInterface = deviceCreationMetalDesc.callbackInterface;
    deviceCreationDesc.allocationCallbacks = deviceCreationMetalDesc.allocationCallbacks;
    deviceCreationDesc.enableNRIValidation = deviceCreationMetalDesc.enableNRIValidation;
    deviceCreationDesc.enableMemoryZeroInitialization = deviceCreationMetalDesc.enableMemoryZeroInitialization;

    CheckAndSetDefaultCallbacks(deviceCreationDesc);

    Result result = Result::UNSUPPORTED;
    DeviceBase* deviceImpl = nullptr;

#if NRI_ENABLE_METAL_SUPPORT
    // Valid adapter expected
    if (!deviceCreationMetalDesc.mtlDevice)
        return Result::INVALID_ARGUMENT;

    if (!GetAdapterDescMetal(adapterDesc, deviceCreationMetalDesc.mtlDevice))
        return Result::UNSUPPORTED;

    // Valid queue families expected (native queues are matched by family index)
    Vector<QueueFamilyDesc> queueFamilies(deviceCreationDesc.allocationCallbacks);

    for (uint32_t i = 0; i < deviceCreationMetalDesc.queueFamilyNum; i++) {
        const QueueFamilyMetalDesc& queueFamilyMetalDesc = deviceCreationMetalDesc.queueFamilies[i];
        uint32_t queueType = (uint32_t)queueFamilyMetalDesc.queueType;

        if (queueType >= (uint32_t)QueueType::MAX_NUM)
            return Result::INVALID_ARGUMENT;

        QueueFamilyDesc queueFamily = {};
        queueFamily.queueType = queueFamilyMetalDesc.queueType;
        queueFamily.queueNum = std::min(queueFamilyMetalDesc.queueNum, adapterDesc.queueNum[queueType]);
        queueFamilies.push_back(queueFamily);
    }

    deviceCreationDesc.queueFamilies = queueFamilies.data();
    deviceCreationDesc.queueFamilyNum = (uint32_t)queueFamilies.size();

    result = CreateDeviceMetal(deviceCreationDesc, deviceCreationMetalDesc, deviceImpl);
#endif

    if (result != Result::SUCCESS)
        return result;

    return FinalizeDeviceCreation(deviceCreationDesc, *deviceImpl, device);
}

NRI_API Result NRI_CALL nriCreateDeviceFromD3D11Device(const DeviceCreationD3D11Desc& deviceCreationD3D11Desc, Device*& device) {
    device = nullptr;
    DeviceCreationDesc deviceCreationDesc = {};
    deviceCreationDesc.graphicsAPI = GraphicsAPI::D3D11;

    AdapterDesc adapterDesc = {};
    deviceCreationDesc.adapterDesc = &adapterDesc;

    // Copy what is possible to the main "desc"
    deviceCreationDesc.callbackInterface = deviceCreationD3D11Desc.callbackInterface;
    deviceCreationDesc.allocationCallbacks = deviceCreationD3D11Desc.allocationCallbacks;
    deviceCreationDesc.d3dShaderExtRegister = deviceCreationD3D11Desc.d3dShaderExtRegister;
    deviceCreationDesc.d3dZeroBufferSize = deviceCreationD3D11Desc.d3dZeroBufferSize;
    deviceCreationDesc.enableNRIValidation = deviceCreationD3D11Desc.enableNRIValidation;
    deviceCreationDesc.enableD3D11CommandBufferEmulation = deviceCreationD3D11Desc.enableD3D11CommandBufferEmulation;

    CheckAndSetDefaultCallbacks(deviceCreationDesc);

    Result result = Result::UNSUPPORTED;
    DeviceBase* deviceImpl = nullptr;

#if NRI_ENABLE_D3D11_SUPPORT
    { // Valid adapter expected
        if (!deviceCreationD3D11Desc.d3d11Device)
            return Result::INVALID_ARGUMENT;

        ComPtr<IDXGIDevice> dxgiDevice;
        HRESULT hr = deviceCreationD3D11Desc.d3d11Device->QueryInterface(IID_PPV_ARGS(&dxgiDevice));
        if (SUCCEEDED(hr)) {
            ComPtr<IDXGIAdapter> adapter;
            hr = dxgiDevice->GetAdapter(&adapter);
            if (SUCCEEDED(hr)) {
                DXGI_ADAPTER_DESC desc = {};
                hr = adapter->GetDesc(&desc);
                if (SUCCEEDED(hr)) {
                    uint32_t unused = 0;
                    UpdateAdaptersD3D(&adapterDesc, unused, &desc.AdapterLuid);
                }
            }
        }
    }

    // Valid queue families expected
    QueueFamilyDesc qraphicsQueue = {};
    qraphicsQueue.queueNum = 1;
    qraphicsQueue.queueType = QueueType::GRAPHICS;

    if (!deviceCreationDesc.queueFamilyNum) {
        deviceCreationDesc.queueFamilyNum = 1;
        deviceCreationDesc.queueFamilies = &qraphicsQueue;
    }

    result = CreateDeviceD3D11(deviceCreationDesc, deviceCreationD3D11Desc, deviceImpl);
#endif

    if (result != Result::SUCCESS)
        return result;

    return FinalizeDeviceCreation(deviceCreationDesc, *deviceImpl, device);
}

NRI_API Result NRI_CALL nriCreateDeviceFromD3D12Device(const DeviceCreationD3D12Desc& deviceCreationD3D12Desc, Device*& device) {
    device = nullptr;
    DeviceCreationD3D12Desc modifiedDeviceCreationD3D12Desc = deviceCreationD3D12Desc;

    DeviceCreationDesc deviceCreationDesc = {};
    deviceCreationDesc.graphicsAPI = GraphicsAPI::D3D12;

    AdapterDesc adapterDesc = {};
    deviceCreationDesc.adapterDesc = &adapterDesc;

    // Copy what is possible to the main "desc"
    deviceCreationDesc.callbackInterface = deviceCreationD3D12Desc.callbackInterface;
    deviceCreationDesc.allocationCallbacks = deviceCreationD3D12Desc.allocationCallbacks;
    deviceCreationDesc.d3dShaderExtRegister = deviceCreationD3D12Desc.d3dShaderExtRegister;
    deviceCreationDesc.d3dZeroBufferSize = deviceCreationD3D12Desc.d3dZeroBufferSize;
    deviceCreationDesc.enableNRIValidation = deviceCreationD3D12Desc.enableNRIValidation;
    deviceCreationDesc.enableMemoryZeroInitialization = deviceCreationD3D12Desc.enableMemoryZeroInitialization;
    deviceCreationDesc.disableD3D12EnhancedBarriers = deviceCreationD3D12Desc.disableD3D12EnhancedBarriers;

    CheckAndSetDefaultCallbacks(deviceCreationDesc);

    Result result = Result::UNSUPPORTED;
    DeviceBase* deviceImpl = nullptr;

#if NRI_ENABLE_D3D12_SUPPORT
    // Valid adapter expected
    if (!deviceCreationD3D12Desc.d3d12Device)
        return Result::INVALID_ARGUMENT;

    LUID luid = deviceCreationD3D12Desc.d3d12Device->GetAdapterLuid();
    uint32_t unused = 0;
    UpdateAdaptersD3D(&adapterDesc, unused, &luid);

    // Valid queue families expected
    Vector<QueueFamilyD3D12Desc> queueFamilies(deviceCreationDesc.allocationCallbacks);
    if (modifiedDeviceCreationD3D12Desc.queueFamilyNum)
        queueFamilies.assign(modifiedDeviceCreationD3D12Desc.queueFamilies, modifiedDeviceCreationD3D12Desc.queueFamilies + modifiedDeviceCreationD3D12Desc.queueFamilyNum);

    modifiedDeviceCreationD3D12Desc.queueFamilies = queueFamilies.data();

    for (uint32_t i = 0; i < modifiedDeviceCreationD3D12Desc.queueFamilyNum; i++) {
        QueueFamilyD3D12Desc& queueFamilyD3D12Desc = queueFamilies[i];
        uint32_t queueType = (uint32_t)queueFamilyD3D12Desc.queueType;
        if (queueType >= (uint32_t)QueueType::MAX_NUM)
            return Result::INVALID_ARGUMENT;

        uint32_t supportedQueueNum = deviceCreationDesc.adapterDesc->queueNum[queueType];
        if (queueFamilyD3D12Desc.queueNum > supportedQueueNum)
            queueFamilyD3D12Desc.queueNum = supportedQueueNum;
    }

    result = CreateDeviceD3D12(deviceCreationDesc, modifiedDeviceCreationD3D12Desc, deviceImpl);
#endif

    if (result != Result::SUCCESS)
        return result;

    return FinalizeDeviceCreation(deviceCreationDesc, *deviceImpl, device);
}

NRI_API Result NRI_CALL nriCreateDeviceFromVKDevice(const DeviceCreationVKDesc& deviceCreationVKDesc, Device*& device) {
    device = nullptr;
    DeviceCreationVKDesc modifiedDeviceCreationVKDesc = deviceCreationVKDesc;

    DeviceCreationDesc deviceCreationDesc = {};
    deviceCreationDesc.graphicsAPI = GraphicsAPI::VK;

    AdapterDesc adapterDesc = {};
    deviceCreationDesc.adapterDesc = &adapterDesc;

    // Copy what is possible to the main "desc"
    deviceCreationDesc.callbackInterface = deviceCreationVKDesc.callbackInterface;
    deviceCreationDesc.allocationCallbacks = deviceCreationVKDesc.allocationCallbacks;
    deviceCreationDesc.enableNRIValidation = deviceCreationVKDesc.enableNRIValidation;
    deviceCreationDesc.enableMemoryZeroInitialization = deviceCreationVKDesc.enableMemoryZeroInitialization;
    deviceCreationDesc.vkBindingOffsets = deviceCreationVKDesc.vkBindingOffsets;
    deviceCreationDesc.vkExtensions = deviceCreationVKDesc.vkExtensions;

    CheckAndSetDefaultCallbacks(deviceCreationDesc);

    Result result = Result::UNSUPPORTED;
    DeviceBase* deviceImpl = nullptr;

#if NRI_ENABLE_VK_SUPPORT
    // Valid adapter expected
    if (!deviceCreationVKDesc.vkPhysicalDevice)
        return Result::INVALID_ARGUMENT;

    uint32_t unused = 0;
    UpdateAdaptersVK(&adapterDesc, unused, (VkPhysicalDevice)deviceCreationVKDesc.vkPhysicalDevice);

    // Valid queue families expected
    Vector<QueueFamilyVKDesc> queueFamilies(deviceCreationDesc.allocationCallbacks);
    if (modifiedDeviceCreationVKDesc.queueFamilyNum)
        queueFamilies.assign(modifiedDeviceCreationVKDesc.queueFamilies, modifiedDeviceCreationVKDesc.queueFamilies + modifiedDeviceCreationVKDesc.queueFamilyNum);

    modifiedDeviceCreationVKDesc.queueFamilies = queueFamilies.data();

    for (uint32_t i = 0; i < modifiedDeviceCreationVKDesc.queueFamilyNum; i++) {
        QueueFamilyVKDesc& queueFamilyVKDesc = queueFamilies[i];
        uint32_t queueType = (uint32_t)queueFamilyVKDesc.queueType;
        if (queueType >= (uint32_t)QueueType::MAX_NUM)
            return Result::INVALID_ARGUMENT;

        uint32_t supportedQueueNum = deviceCreationDesc.adapterDesc->queueNum[queueType];
        if (queueFamilyVKDesc.queueNum > supportedQueueNum)
            queueFamilyVKDesc.queueNum = supportedQueueNum;
    }

    result = CreateDeviceVK(deviceCreationDesc, modifiedDeviceCreationVKDesc, deviceImpl);
#endif

    if (result != Result::SUCCESS)
        return result;

    return FinalizeDeviceCreation(deviceCreationDesc, *deviceImpl, device);
}

NRI_API void NRI_CALL nriDestroyDevice(Device* device) {
    if (device)
        ((DeviceBase*)device)->Destruct();
}

NRI_API Format NRI_CALL nriConvertVKFormatToNRI(uint32_t vkFormat) {
    return VKFormatToNRIFormat(vkFormat);
}

NRI_API Format NRI_CALL nriConvertDXGIFormatToNRI(uint32_t dxgiFormat) {
    return DXGIFormatToNRIFormat(dxgiFormat);
}

NRI_API uint32_t NRI_CALL nriConvertNRIFormatToVK(Format format) {
    MaybeUnused(format);

#if NRI_ENABLE_VK_SUPPORT
    return NRIFormatToVKFormat(format);
#else
    return 0;
#endif
}

NRI_API uint32_t NRI_CALL nriConvertNRIFormatToDXGI(Format format) {
    MaybeUnused(format);

#if (NRI_ENABLE_D3D11_SUPPORT || NRI_ENABLE_D3D12_SUPPORT)
    return NRIFormatToDXGIFormat(format);
#else
    return 0;
#endif
}

NRI_API const FormatProps* NRI_CALL nriGetFormatProps(Format format) {
    return &GetFormatProps(format);
}

NRI_API const char* NRI_CALL nriGetGraphicsAPIString(GraphicsAPI graphicsAPI) {
    switch (graphicsAPI) {
        case GraphicsAPI::NONE:
            return "NONE";
        case GraphicsAPI::D3D11:
            return "D3D11";
        case GraphicsAPI::D3D12:
            return "D3D12";
        case GraphicsAPI::VK:
            return "VK";
        case GraphicsAPI::WGPU:
            return "WGPU";
        case GraphicsAPI::METAL:
            return "METAL";
        default:
            return "UNKNOWN";
    }
}

NRI_API Format NRI_CALL nriGetSupportedDepthFormat(const CoreInterface& coreInterface, const Device& device, uint32_t minBits, bool stencil) {
    if (minBits <= 16 && !stencil) {
        if (coreInterface.GetFormatSupport(device, Format::D16_UNORM) & FormatSupportBits::DEPTH_STENCIL_ATTACHMENT)
            return Format::D16_UNORM;
    }

    if (minBits <= 24) {
        if (coreInterface.GetFormatSupport(device, Format::D24_UNORM_S8_UINT) & FormatSupportBits::DEPTH_STENCIL_ATTACHMENT)
            return Format::D24_UNORM_S8_UINT;
    }

    if (minBits <= 32 && !stencil) {
        if (coreInterface.GetFormatSupport(device, Format::D32_SFLOAT) & FormatSupportBits::DEPTH_STENCIL_ATTACHMENT)
            return Format::D32_SFLOAT;
    }

    if (coreInterface.GetFormatSupport(device, Format::D32_SFLOAT_S8_UINT) & FormatSupportBits::DEPTH_STENCIL_ATTACHMENT)
        return Format::D32_SFLOAT_S8_UINT;

    return Format::UNKNOWN;
}

NRI_API uint64_t NRI_CALL nriGetLoaderTextureDataLayout(const TextureDesc& textureDesc, Dim_t mipOffset, Dim_t mipNum, TextureDataLayoutDesc* dataLayouts) {
    const TextureDesc desc = FixTextureDesc(textureDesc);
    if (mipOffset >= desc.mipNum || mipNum > desc.mipNum - mipOffset || !IsLoaderFormatSupported(desc.format))
        return 0;

    LoaderRequestDesc requestDesc = {};
    requestDesc.dstType = LoaderDestination::TEXTURE_MIPS;
    requestDesc.dst.textureMips.mipOffset = mipOffset;
    requestDesc.dst.textureMips.mipNum = mipNum;

    // The layout doesn't depend on the GAPI
    return ForEachLoaderTextureCopy(GraphicsAPI::VK, desc, {}, requestDesc, [&](const LoaderTextureCopy& copy) {
        if (dataLayouts)
            *dataLayouts++ = copy.dataLayout;
    });
}

NRI_API Result NRI_CALL nriAccumulateDescriptorPoolDesc(DescriptorPoolDesc& descriptorPoolDesc, const DescriptorSetDesc& descriptorSetDesc, uint32_t instanceNum, uint32_t variableDescriptorNum) {
    if (instanceNum == 0 || (descriptorSetDesc.rangeNum != 0 && descriptorSetDesc.ranges == nullptr))
        return Result::INVALID_ARGUMENT;

    DescriptorPoolDesc desc = descriptorPoolDesc;
    if (instanceNum > UINT32_MAX - desc.descriptorSetMaxNum)
        return Result::INVALID_ARGUMENT;

    desc.descriptorSetMaxNum += instanceNum;
    bool hasVariableRange = false;

    for (uint32_t i = 0; i < descriptorSetDesc.rangeNum; i++) {
        const DescriptorRangeDesc& range = descriptorSetDesc.ranges[i];
        if (range.descriptorNum == 0)
            return Result::INVALID_ARGUMENT;

        bool isVariable = range.flags & DescriptorRangeBits::VARIABLE_SIZED_ARRAY;
        if (isVariable) {
            if (hasVariableRange || variableDescriptorNum == 0 || variableDescriptorNum > range.descriptorNum)
                return Result::INVALID_ARGUMENT;

            hasVariableRange = true;
        }

        uint32_t* capacity = nullptr;
        switch (range.descriptorType) {
            case DescriptorType::SAMPLER:
                capacity = &desc.samplerMaxNum;
                break;
            case DescriptorType::MUTABLE:
                capacity = &desc.mutableMaxNum;
                break;
            case DescriptorType::TEXTURE:
                capacity = &desc.textureMaxNum;
                break;
            case DescriptorType::STORAGE_TEXTURE:
                capacity = &desc.storageTextureMaxNum;
                break;
            case DescriptorType::INPUT_ATTACHMENT:
                capacity = &desc.inputAttachmentMaxNum;
                break;
            case DescriptorType::BUFFER:
                capacity = &desc.bufferMaxNum;
                break;
            case DescriptorType::STORAGE_BUFFER:
                capacity = &desc.storageBufferMaxNum;
                break;
            case DescriptorType::CONSTANT_BUFFER:
                capacity = &desc.constantBufferMaxNum;
                break;
            case DescriptorType::STRUCTURED_BUFFER:
                capacity = &desc.structuredBufferMaxNum;
                break;
            case DescriptorType::STORAGE_STRUCTURED_BUFFER:
                capacity = &desc.storageStructuredBufferMaxNum;
                break;
            case DescriptorType::ACCELERATION_STRUCTURE:
                capacity = &desc.accelerationStructureMaxNum;
                break;
            default:
                NRI_CHECK(false, "Missing type?");
                return Result::INVALID_ARGUMENT;
        }

        uint32_t descriptorNum = isVariable ? variableDescriptorNum : range.descriptorNum;
        uint64_t requiredNum = uint64_t(descriptorNum) * instanceNum;
        if (requiredNum > UINT32_MAX - *capacity)
            return Result::INVALID_ARGUMENT;

        *capacity += (uint32_t)requiredNum;

        if (range.flags & DescriptorRangeBits::ALLOW_UPDATE_AFTER_SET)
            desc.flags |= DescriptorPoolBits::ALLOW_UPDATE_AFTER_SET;
    }

    descriptorPoolDesc = desc;

    return Result::SUCCESS;
}

static inline Result EnumerateAdapters(AdapterDesc* outAdapterDescs, uint32_t& outAdapterDescNum, GraphicsAPI desiredGraphicsAPIs, const char* d3d12AgilitySdkPath) {
    MaybeUnused(d3d12AgilitySdkPath);

    std::array<AdapterDesc, ADAPTER_MAX_NUM> adapterDescs = {};
    uint32_t adapterDescNum = 0;

    // Resolve desired GAPIs
    if (desiredGraphicsAPIs == GraphicsAPI::ALL)
        desiredGraphicsAPIs = ~GraphicsAPI::ALL;

#if !NRI_ENABLE_NONE_SUPPORT
    desiredGraphicsAPIs &= ~GraphicsAPI::NONE;
#endif
#if !NRI_ENABLE_D3D11_SUPPORT
    desiredGraphicsAPIs &= ~GraphicsAPI::D3D11;
#endif
#if !NRI_ENABLE_D3D12_SUPPORT
    desiredGraphicsAPIs &= ~GraphicsAPI::D3D12;
#endif
#if !NRI_ENABLE_VK_SUPPORT
    desiredGraphicsAPIs &= ~GraphicsAPI::VK;
#endif
#if !NRI_ENABLE_WGPU_SUPPORT
    desiredGraphicsAPIs &= ~GraphicsAPI::WGPU;
#endif
#if !NRI_ENABLE_METAL_SUPPORT
    desiredGraphicsAPIs &= ~GraphicsAPI::METAL;
#endif

    // Update adapters
#if NRI_ENABLE_VK_SUPPORT
    if (desiredGraphicsAPIs & GraphicsAPI::VK)
        UpdateAdaptersVK(adapterDescs.data(), adapterDescNum, nullptr);
#endif

#if (NRI_ENABLE_D3D11_SUPPORT || NRI_ENABLE_D3D12_SUPPORT)
    if (desiredGraphicsAPIs & (GraphicsAPI::D3D11 | GraphicsAPI::D3D12))
        UpdateAdaptersD3D(adapterDescs.data(), adapterDescNum, nullptr, !outAdapterDescs, desiredGraphicsAPIs, d3d12AgilitySdkPath);
#endif

#if NRI_ENABLE_WGPU_SUPPORT
    if (desiredGraphicsAPIs & GraphicsAPI::WGPU)
        UpdateAdaptersWGPU(adapterDescs.data(), adapterDescNum);
#endif

#if NRI_ENABLE_METAL_SUPPORT
    if (desiredGraphicsAPIs & GraphicsAPI::METAL)
        UpdateAdaptersMetal(adapterDescs.data(), adapterDescNum, ADAPTER_MAX_NUM);
#endif

#if NRI_ENABLE_NONE_SUPPORT
    if (!adapterDescNum) {
        AdapterDesc& adapterDesc = adapterDescs[adapterDescNum++];

        adapterDesc.videoMemorySize = 128ull << 30;
        adapterDesc.sharedSystemMemorySize = 128ull << 30;

        for (uint32_t i = 0; i < GetCountOf(adapterDesc.queueNum); i++)
            adapterDesc.queueNum[i] = 32;

        strncpy(adapterDesc.name, "NONE", sizeof(adapterDesc.name));
    }
#endif

    // Sort by video memory size and arhitecture (DISCRETE first)
    qsort(adapterDescs.data(), adapterDescNum, sizeof(adapterDescs[0]), SortAdapters);

    // Copy to output
    if (outAdapterDescs) {
        outAdapterDescNum = std::min(outAdapterDescNum, adapterDescNum);
        for (uint32_t i = 0; i < outAdapterDescNum; i++) {
            outAdapterDescs[i] = adapterDescs[i];
            if (desiredGraphicsAPIs & GraphicsAPI::NONE)
                outAdapterDescs[i].supportedGraphicsAPIs |= GraphicsAPI::NONE;
        }
    } else
        outAdapterDescNum = adapterDescNum;

    return outAdapterDescNum == 0 ? Result::UNSUPPORTED : Result::SUCCESS;
}

NRI_API Result NRI_CALL nriEnumerateAdapters(AdapterDesc* outAdapterDescs, uint32_t& outAdapterDescNum, GraphicsAPI desiredGraphicsAPIs) {
    return EnumerateAdapters(outAdapterDescs, outAdapterDescNum, desiredGraphicsAPIs, nullptr);
}

NRI_API Result NRI_CALL nriSetD3D12AgilitySdkPath(const char* d3d12AgilitySdkPath) {
#if NRI_ENABLE_AGILITY_SDK_SUPPORT
    return ApplyAgilitySdkPathD3D12(d3d12AgilitySdkPath);
#else
    MaybeUnused(d3d12AgilitySdkPath);

    return Result::UNSUPPORTED;
#endif
}

NRI_API void NRI_CALL nriReportLiveObjects() {
#if (NRI_ENABLE_D3D11_SUPPORT || NRI_ENABLE_D3D12_SUPPORT)
    ComPtr<IDXGIDebug1> pDebug;
    HRESULT hr = DXGIGetDebugInterface1(0, IID_PPV_ARGS(&pDebug));
    if (SUCCEEDED(hr))
        pDebug->ReportLiveObjects(DXGI_DEBUG_ALL, (DXGI_DEBUG_RLO_FLAGS)((uint32_t)DXGI_DEBUG_RLO_DETAIL | (uint32_t)DXGI_DEBUG_RLO_IGNORE_INTERNAL));
#endif
}

NRI_API Result NRI_CALL nriReportDeviceLostInfo(Device& device, DeviceLostDump& deviceLostDump) {
    return ((DeviceBase&)device).ReportDeviceLostInfo(deviceLostDump);
}

NRI_API PipelineLayoutSettingsDesc NRI_CALL nriFitPipelineLayoutSettingsIntoDeviceLimits(const DeviceDesc& deviceDesc, const PipelineLayoutSettingsDesc& pipelineLayoutSettingsDesc) {
    // D3D12 root signature costs and the cross-API root descriptor size, in bytes
    const uint32_t rootConstantCost = 4;
    const uint32_t descriptorTableCost = 4;
    const uint32_t rootDescriptorCost = 8;

    uint32_t descriptorSetNum = pipelineLayoutSettingsDesc.descriptorSetNum;
    uint32_t descriptorRangeNum = pipelineLayoutSettingsDesc.descriptorRangeNum;
    uint32_t rootConstantSize = pipelineLayoutSettingsDesc.rootConstantSize;
    uint32_t rootDescriptorNum = pipelineLayoutSettingsDesc.rootDescriptorNum;
    uint32_t rootSamplerNum = pipelineLayoutSettingsDesc.rootSamplerNum;

    if (pipelineLayoutSettingsDesc.useDescriptorHeap) {
        // "Descriptor heap" mode has no descriptor sets or ranges and uses its own root parameter limits
        descriptorSetNum = 0;
        descriptorRangeNum = 0;

        if (rootDescriptorNum > deviceDesc.descriptorHeap.rootDescriptorMaxNum)
            rootDescriptorNum = deviceDesc.descriptorHeap.rootDescriptorMaxNum;

        if (rootSamplerNum > deviceDesc.descriptorHeap.rootSamplerMaxNum)
            rootSamplerNum = deviceDesc.descriptorHeap.rootSamplerMaxNum;

        uint32_t freeRootDataSize = deviceDesc.descriptorHeap.rootConstantMaxSize;
        if (deviceDesc.graphicsAPI == GraphicsAPI::D3D12) {
            // D3D12 emulation injects root parameters that consume the same root-data budget
            uint32_t reservedRootDataSize = 0;

            if (pipelineLayoutSettingsDesc.enableD3D12DrawParametersEmulation)
                reservedRootDataSize += rootDescriptorCost;

            if (pipelineLayoutSettingsDesc.enableD3D12DrawIndexEmulation)
                reservedRootDataSize += rootConstantCost;

            freeRootDataSize = (reservedRootDataSize < freeRootDataSize) ? freeRootDataSize - reservedRootDataSize : 0;
        }

        // Root constants and descriptors share the root-data budget; fit them in the requested priority order
        if (pipelineLayoutSettingsDesc.preferRootDescriptorsOverConstants) {
            uint32_t availableRootDescriptorNum = freeRootDataSize / rootDescriptorCost;
            if (rootDescriptorNum > availableRootDescriptorNum)
                rootDescriptorNum = availableRootDescriptorNum;

            freeRootDataSize -= rootDescriptorNum * rootDescriptorCost;
            uint32_t availableRootConstantSize = rootDescriptorNum ? freeRootDataSize / rootDescriptorCost * rootDescriptorCost : freeRootDataSize;
            if (rootConstantSize > availableRootConstantSize)
                rootConstantSize = availableRootConstantSize;
        } else {
            if (rootConstantSize > freeRootDataSize)
                rootConstantSize = freeRootDataSize;

            uint32_t alignedRootConstantSize = Align(rootConstantSize, rootDescriptorCost);
            uint32_t availableRootDescriptorNum = (alignedRootConstantSize <= freeRootDataSize) ? (freeRootDataSize - alignedRootConstantSize) / rootDescriptorCost : 0;
            if (rootDescriptorNum > availableRootDescriptorNum)
                rootDescriptorNum = availableRootDescriptorNum;
        }
    } else {
        // Pipeline layouts using descriptor pools have independent root parameter limits
        if (rootConstantSize > deviceDesc.pipelineLayout.rootConstantMaxSize)
            rootConstantSize = deviceDesc.pipelineLayout.rootConstantMaxSize;

        if (rootDescriptorNum > deviceDesc.pipelineLayout.rootDescriptorMaxNum)
            rootDescriptorNum = deviceDesc.pipelineLayout.rootDescriptorMaxNum;

        if (rootSamplerNum > deviceDesc.pipelineLayout.rootSamplerMaxNum)
            rootSamplerNum = deviceDesc.pipelineLayout.rootSamplerMaxNum;

        // Vulkan root descriptors and root samplers share the push-descriptor limit
        if (deviceDesc.graphicsAPI == GraphicsAPI::VK) {
            uint32_t availableRootSamplerNum = (rootDescriptorNum < deviceDesc.pipelineLayout.rootSamplerMaxNum) ? (deviceDesc.pipelineLayout.rootSamplerMaxNum - rootDescriptorNum) : 0;
            if (rootSamplerNum > availableRootSamplerNum)
                rootSamplerNum = availableRootSamplerNum;
        }

        uint32_t pipelineLayoutDescriptorSetMaxNum = deviceDesc.pipelineLayout.descriptorSetMaxNum;

        if (deviceDesc.graphicsAPI == GraphicsAPI::D3D12) {
            // Descriptor tables, root constants, root descriptors and emulation parameters share the root signature budget
            uint32_t freeBytesInRootSignature = 256;

            if (pipelineLayoutSettingsDesc.enableD3D12DrawParametersEmulation)
                freeBytesInRootSignature -= rootDescriptorCost;

            if (pipelineLayoutSettingsDesc.enableD3D12DrawIndexEmulation)
                freeBytesInRootSignature -= rootConstantCost;

            uint32_t availableDescriptorRangeNum = freeBytesInRootSignature / descriptorTableCost;
            if (descriptorRangeNum > availableDescriptorRangeNum)
                descriptorRangeNum = availableDescriptorRangeNum;

            freeBytesInRootSignature -= descriptorRangeNum * descriptorTableCost;

            if (pipelineLayoutSettingsDesc.preferRootDescriptorsOverConstants) {
                uint32_t availableRootDescriptorNum = freeBytesInRootSignature / rootDescriptorCost;
                if (rootDescriptorNum > availableRootDescriptorNum)
                    rootDescriptorNum = availableRootDescriptorNum;

                freeBytesInRootSignature -= rootDescriptorNum * rootDescriptorCost;

                if (rootConstantSize > freeBytesInRootSignature)
                    rootConstantSize = freeBytesInRootSignature;
            } else {
                if (rootConstantSize > freeBytesInRootSignature)
                    rootConstantSize = freeBytesInRootSignature;

                freeBytesInRootSignature -= rootConstantSize;

                uint32_t availableRootDescriptorNum = freeBytesInRootSignature / rootDescriptorCost;
                if (rootDescriptorNum > availableRootDescriptorNum)
                    rootDescriptorNum = availableRootDescriptorNum;
            }
        } else {
            // Other backends reserve one internal descriptor set for root descriptors and samplers
            if ((rootDescriptorNum || rootSamplerNum) && pipelineLayoutDescriptorSetMaxNum)
                pipelineLayoutDescriptorSetMaxNum--;
        }

        if (descriptorSetNum > pipelineLayoutDescriptorSetMaxNum)
            descriptorSetNum = pipelineLayoutDescriptorSetMaxNum;
    }

    // Preserve preferences and report only the fitted quantities
    PipelineLayoutSettingsDesc modifiedPipelineLayoutLimitsDesc = pipelineLayoutSettingsDesc;
    modifiedPipelineLayoutLimitsDesc.descriptorSetNum = descriptorSetNum;
    modifiedPipelineLayoutLimitsDesc.descriptorRangeNum = descriptorRangeNum;
    modifiedPipelineLayoutLimitsDesc.rootConstantSize = rootConstantSize;
    modifiedPipelineLayoutLimitsDesc.rootDescriptorNum = rootDescriptorNum;
    modifiedPipelineLayoutLimitsDesc.rootSamplerNum = rootSamplerNum;

    return modifiedPipelineLayoutLimitsDesc;
}
