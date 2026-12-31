// © 2021 NVIDIA Corporation

#pragma once

#include <algorithm> // sort
#include <cassert>   // assert
#include <cinttypes> // PRIu64
#include <cstring>   // memcpy
#include <numeric>   // lcm

#include <array>
#include <limits>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#    include <windows.h>
#else
#    include <unistd.h>
#endif

#if (NRI_ENABLE_D3D11_SUPPORT || NRI_ENABLE_D3D12_SUPPORT)
#    include <dxgi1_6.h>
#else
typedef uint32_t DXGI_FORMAT;
#endif

#ifndef _WIN32
#    include <alloca.h>
#endif

// IMPORTANT: "SharedExternal.h" must be included after inclusion of "windows.h" (can be implicit) because ERROR gets undef-ed below
#include "NRI.h"
#include "NRI.hlsl"

#include "Extensions/NRIDescriptorHeap.h"
#include "Extensions/NRIDeviceCreation.h"
#include "Extensions/NRIHelper.h"
#include "Extensions/NRIImgui.h"
#include "Extensions/NRILegacy.h"
#include "Extensions/NRILoader.h"
#include "Extensions/NRILowLatency.h"
#include "Extensions/NRIMeshShader.h"
#include "Extensions/NRIRayTracing.h"
#include "Extensions/NRISparse.h"
#include "Extensions/NRIStreamer.h"
#include "Extensions/NRISwapChain.h"
#include "Extensions/NRIUpscaler.h"
#include "Extensions/NRIVideo.h"
#include "Extensions/NRIWrapperD3D11.h"
#include "Extensions/NRIWrapperD3D12.h"
#include "Extensions/NRIWrapperMetal.h"
#include "Extensions/NRIWrapperVK.h"

#include "Lock.h"
#include "SharedVideo.h"

// NRI default settings (if not provided in "NRIConfig.h")
#ifdef NRI_USER_CONFIG
#    include NRI_USER_CONFIG
#else
#    include "../NRIConfig.h"
#endif

#ifndef NRI_TIMEOUT_PRESENT
#    define NRI_TIMEOUT_PRESENT 1000u // 1 sec
#endif

#ifndef NRI_TIMEOUT_FENCE
#    define NRI_TIMEOUT_FENCE 5000u // 5 sec
#endif

#ifndef NRI_MAX_MESSAGE_LENGTH
#    define NRI_MAX_MESSAGE_LENGTH 2048u // 2 Kb
#endif

#ifndef NRI_ZERO_BUFFER_SIZE
#    define NRI_ZERO_BUFFER_SIZE 4194304u // 4 Mb
#endif

#ifndef NRI_MAX_STACK_ALLOC_SIZE
#    define NRI_MAX_STACK_ALLOC_SIZE 32768u // 32 Kb
#endif

#ifndef NRI_FILE_SEPARATOR
#    ifdef _WIN32
#        define NRI_FILE_SEPARATOR '\\'
#    else
#        define NRI_FILE_SEPARATOR '/'
#    endif
#endif

#ifndef NRI_CHECK
#    ifdef NDEBUG
#        define NRI_CHECK(condition, message)
#    else
#        define NRI_CHECK(condition, message) assert((condition) && message)
#    endif
#endif

#ifndef NRI_INLINE
#    define NRI_INLINE inline
#endif

// FFX default settings (if not provided in "NRIConfig.h")
#ifndef NRI_FFX_DEBUG_LOG
#    define NRI_FFX_DEBUG_LOG(messageType, message) \
        do { \
            MaybeUnused(messageType); \
            wprintf(L"FFX: %ls\n", message); \
        } while (false)
#endif

// D3D12MA default settings (if not provided in "NRIConfig.h")
#ifndef D3D12MA_DEBUG_LOG
#    define D3D12MA_DEBUG_LOG(format, ...) \
        do { \
            wprintf(format, __VA_ARGS__); \
            wprintf(L"\n"); \
        } while (false)
#endif

#ifndef D3D12MA_DEFAULT_BLOCK_SIZE
#    define D3D12MA_DEFAULT_BLOCK_SIZE 67108864u // 64 Mb
#endif

#ifndef D3D12MA_ASSERT
#    define D3D12MA_ASSERT(cond) NRI_CHECK(cond, "D3D12MA assert failed!")
#endif

#ifndef D3D12MA_HEAVY_ASSERT
#    define D3D12MA_HEAVY_ASSERT(expr)
#endif

// VMA default settings (if not provided in "NRIConfig.h")
#ifndef VMA_DEBUG_LOG_FORMAT
#    define VMA_DEBUG_LOG_FORMAT(format, ...) \
        do { \
            printf((format), __VA_ARGS__); \
            printf("\n"); \
        } while (false)
#endif

#ifndef VMA_DEFAULT_LARGE_HEAP_BLOCK_SIZE
#    define VMA_DEFAULT_LARGE_HEAP_BLOCK_SIZE 67108864u // 64 Mb
#endif

#ifndef VMA_ASSERT
#    define VMA_ASSERT(expr) NRI_CHECK(expr, "VMA assert failed!")
#endif

#ifndef VMA_ASSERT_LEAK
#    define VMA_ASSERT_LEAK(expr) VMA_ASSERT(expr)
#endif

#ifndef VMA_DEBUG_LOG
#    define VMA_DEBUG_LOG(str) VMA_DEBUG_LOG_FORMAT("%s", (str))
#endif

#ifndef VMA_LEAK_LOG_FORMAT
#    define VMA_LEAK_LOG_FORMAT(format, ...) VMA_DEBUG_LOG_FORMAT(format, __VA_ARGS__)
#endif

#ifndef VMA_HEAVY_ASSERT
#    define VMA_HEAVY_ASSERT(expr)
#endif

// ComPtr
#if (NRI_ENABLE_D3D11_SUPPORT || NRI_ENABLE_D3D12_SUPPORT)

struct IUnknown;

template <typename T>
struct ComPtr {
    inline T* operator=(T* lComPtr) {
        if (m_ComPtr)
            m_ComPtr->Release();

        m_ComPtr = lComPtr;

        if (m_ComPtr)
            m_ComPtr->AddRef();

        return m_ComPtr;
    }

    inline T* operator=(const ComPtr<T>& lComPtrObj) {
        if (m_ComPtr)
            m_ComPtr->Release();

        m_ComPtr = lComPtrObj.m_ComPtr;

        if (m_ComPtr)
            m_ComPtr->AddRef();

        return m_ComPtr;
    }

    inline T** operator&() {
        // Overwriting a live pointer would leak its reference. Use "GetInterface()" for direct access
        assert(m_ComPtr == nullptr);

        return &m_ComPtr;
    }

    inline operator T*() const {
        return m_ComPtr;
    }

    inline T& operator*() const {
        return *m_ComPtr;
    }

    inline T* operator->() const {
        return m_ComPtr;
    }

    inline bool operator!() const {
        return (nullptr == m_ComPtr);
    }

    inline bool operator<(T* lComPtr) const {
        return m_ComPtr < lComPtr;
    }

    inline bool operator!=(T* lComPtr) const {
        return !operator==(lComPtr);
    }

    inline bool operator==(T* lComPtr) const {
        return m_ComPtr == lComPtr;
    }

    inline T* GetInterface() const {
        return m_ComPtr;
    }

    inline ComPtr(T* lComPtr = nullptr)
        : m_ComPtr(lComPtr) {
        static_assert(std::is_base_of<IUnknown, T>::value, "T needs to be IUnknown based");

        if (m_ComPtr)
            m_ComPtr->AddRef();
    }

    inline ComPtr(const ComPtr<T>& lComPtrObj) {
        static_assert(std::is_base_of<IUnknown, T>::value, "T needs to be IUnknown based");

        m_ComPtr = lComPtrObj.m_ComPtr;

        if (m_ComPtr)
            m_ComPtr->AddRef();
    }

    inline ComPtr(ComPtr<T>&& lComPtrObj) {
        m_ComPtr = lComPtrObj.m_ComPtr;
        lComPtrObj.m_ComPtr = nullptr;
    }

    inline ~ComPtr() {
        if (m_ComPtr) {
            m_ComPtr->Release();
            m_ComPtr = nullptr;
        }
    }

protected:
    T* m_ComPtr;
};

#endif

// Macro stuff
#define NRI_STRINGIFY_(token) #token
#define NRI_STRINGIFY(token)  NRI_STRINGIFY_(token)

#if defined(_WIN32)
#    define NRI_VULKAN_LOADER_NAME "vulkan-1.dll"
#elif defined(__APPLE__)
#    define NRI_VULKAN_LOADER_NAME "libvulkan.1.dylib"
#elif defined(__ANDROID__)
#    define NRI_VULKAN_LOADER_NAME "libvulkan.so"
#else
#    define NRI_VULKAN_LOADER_NAME "libvulkan.so.1"
#endif

// Message reporting
#define NRI_RETURN_ON_BAD_HRESULT(deviceBase, hr, funcName) \
    if (hr < 0) { \
        Result _result = GetResultFromHRESULT(hr); \
        (deviceBase)->ReportMessage(Message::ERROR, _result, __FILE__, __LINE__, funcName "(): failed, result = 0x%08X (%d)!", hr, hr); \
        return _result; \
    }

#define NRI_RETURN_VOID_ON_BAD_HRESULT(deviceBase, hr, funcName) \
    if (hr < 0) { \
        Result _result = GetResultFromHRESULT(hr); \
        (deviceBase)->ReportMessage(Message::ERROR, _result, __FILE__, __LINE__, funcName "(): failed, result = 0x%08X (%d)!", hr, hr); \
        return; \
    }

#define NRI_RETURN_ON_BAD_VKRESULT(deviceBase, vkResult, funcName) \
    if (vkResult < 0 || vkResult == VK_TIMEOUT || vkResult == VK_NOT_READY) { \
        Result _result = GetResultFromVkResult(vkResult); \
        (deviceBase)->ReportMessage(Message::ERROR, _result, __FILE__, __LINE__, funcName "(): failed, result = 0x%08X (%d)!", vkResult, vkResult); \
        return _result; \
    }

#define NRI_RETURN_VOID_ON_BAD_VKRESULT(deviceBase, vkResult, funcName) \
    if (vkResult < 0 || vkResult == VK_TIMEOUT || vkResult == VK_NOT_READY) { \
        Result _result = GetResultFromVkResult(vkResult); \
        (deviceBase)->ReportMessage(Message::ERROR, _result, __FILE__, __LINE__, funcName "(): failed, result = 0x%08X (%d)!", vkResult, vkResult); \
        return; \
    }

#define NRI_REPORT_ERROR_ON_BAD_NVAPI_STATUS(deviceBase, expression) \
    if ((expression) != 0) { \
        (deviceBase)->ReportMessage(Message::ERROR, Result::FAILURE, __FILE__, __LINE__, "%s: " NRI_STRINGIFY(expression) " failed!", __FUNCTION__); \
    }

#define NRI_RETURN_ON_FAILURE(deviceBase, condition, returnCode, format, ...) \
    if (!(condition)) { \
        (deviceBase)->ReportMessage(Message::ERROR, Result::FAILURE, __FILE__, __LINE__, "%s: " format, __FUNCTION__, ##__VA_ARGS__); \
        return returnCode; \
    }

#define NRI_RETURN_ON_EXT_FAILURE(deviceBase, condition, returnCode, format, ...) \
    if (!(condition)) { \
        (deviceBase)->ReportMessage(Message::ERROR, Result::EXT_ERROR, __FILE__, __LINE__, "%s: " format, __FUNCTION__, ##__VA_ARGS__); \
        return returnCode; \
    }

#define NRI_REPORT_INFO(deviceBase, format, ...)             (deviceBase)->ReportMessage(Message::INFO, Result::SUCCESS, __FILE__, __LINE__, format, ##__VA_ARGS__)
#define NRI_REPORT_WARNING(deviceBase, format, ...)          (deviceBase)->ReportMessage(Message::WARNING, Result::SUCCESS, __FILE__, __LINE__, "%s(): " format, __FUNCTION__, ##__VA_ARGS__)
#define NRI_REPORT_ERROR(deviceBase, format, ...)            (deviceBase)->ReportMessage(Message::ERROR, Result::FAILURE, __FILE__, __LINE__, "%s(): " format, __FUNCTION__, ##__VA_ARGS__)
#define NRI_REPORT_EXT_ERROR(deviceBase, format, ...)        (deviceBase)->ReportMessage(Message::ERROR, Result::EXT_ERROR, __FILE__, __LINE__, "%s(): " format, __FUNCTION__, ##__VA_ARGS__)
#define NRI_REPORT_DEVICE_LOST_INFO(deviceBase, format, ...) (deviceBase)->ReportMessage(Message::INFO, Result::DEVICE_LOST, __FILE__, __LINE__, format, ##__VA_ARGS__)

// Array validation
#define NRI_VALIDATE_ARRAY(x)                 static_assert((size_t)x[x.size() - 1] != 0, "Some elements are missing in '" NRI_STRINGIFY(x) "'");
#define NRI_VALIDATE_ARRAY_BY_PTR(x)          static_assert(x[x.size() - 1] != nullptr, "Some elements are missing in '" NRI_STRINGIFY(x) "'");
#define NRI_VALIDATE_ARRAY_BY_FIELD(x, field) static_assert(x[x.size() - 1].field != decltype(x[x.size() - 1].field){}, "Some elements are missing in '" NRI_STRINGIFY(x) "'");

// D3D
#define NRI_SET_D3D_DEBUG_OBJECT_NAME(obj, name) \
    if (obj) \
    obj->SetPrivateData(WKPDID_D3DDebugObjectName, (UINT)std::strlen(name), name)

// clang-format off
#define NRI_ALLOCATE_SCRATCH(device, T, elementNum) { \
        (device).GetAllocationCallbacks(), \
        !(elementNum) ? nullptr : ( \
            ((elementNum) * sizeof(T) + alignof(T)) > NRI_MAX_STACK_ALLOC_SIZE \
                ? (T*)(device).GetAllocationCallbacks().Allocate((device).GetAllocationCallbacks().userArg, (elementNum) * sizeof(T), alignof(T)) \
                : (T*)Align((T*)alloca((elementNum) * sizeof(T) + alignof(T)), alignof(T)) \
        ), \
        (elementNum) \
    }
// clang-format on

struct AGSContext;

namespace nri {

// Internal consts
constexpr uint32_t NODE_MASK = 0x1;               // mGPU is not planned
constexpr uint32_t ROOT_SIGNATURE_DWORD_NUM = 64; // https://learn.microsoft.com/en-us/windows/win32/direct3d12/root-signature-limits
constexpr uint64_t MAX_CACHED_HOST_COPY_RESOURCE_SIZE = 64 * 1024 * 1024;

// Scratch
template <typename T>
class Scratch {
public:
    inline operator T*() const {
        return m_Mem;
    }

    inline T& operator[](size_t i) const {
        assert(i < m_Num);

        return m_Mem[i];
    }

    inline Scratch(const AllocationCallbacks& allocator, T* mem, size_t num)
        : m_Allocator(allocator)
        , m_Mem(mem)
        , m_Num(num) {
        m_IsHeap = (num * sizeof(T) + alignof(T)) > NRI_MAX_STACK_ALLOC_SIZE;
    }

    inline ~Scratch() {
        if (m_IsHeap)
            m_Allocator.Free(m_Allocator.userArg, m_Mem);
    }

private:
    const AllocationCallbacks& m_Allocator;
    T* m_Mem = nullptr;
    size_t m_Num = 0;
    bool m_IsHeap = false;
};

// Shared library
struct Library;

Library* LoadSharedLibrary(const char* path);
void* GetSharedLibraryFunction(Library& library, const char* name);
void UnloadSharedLibrary(Library& library);

// Helpers
static inline StageBits GetEffectiveShaderStages(StageBits shaderStages, StageBits pipelineLayoutShaderStages = StageBits::ALL_SHADERS) {
    if (pipelineLayoutShaderStages == StageBits::ALL)
        pipelineLayoutShaderStages = StageBits::ALL_SHADERS;

    return (shaderStages == StageBits::ALL || shaderStages == StageBits::ALL_SHADERS) ? pipelineLayoutShaderStages : shaderStages;
}

static inline void NRI_CALL DestroySharedHandle(SharedHandle& sharedHandle) {
    switch (sharedHandle.type) {
#ifdef _WIN32
        case SharedHandleType::OPAQUE_WIN32:
        case SharedHandleType::D3D12_RESOURCE:
        case SharedHandleType::D3D12_FENCE:
            CloseHandle((HANDLE)sharedHandle.handle);

            break;
#else
        case SharedHandleType::OPAQUE_FD:
            close((int)(intptr_t)sharedHandle.handle);

            break;
#endif
        default:
            break;
    }

    sharedHandle = {};
}

template <typename T>
static inline T Align(T x, size_t alignment) {
    return (T)((size_t(x) + alignment - 1) & ~(alignment - 1));
}

template <typename T>
static inline T AlignDown(T x, uint64_t alignment) {
    return (T)(uint64_t(x) & ~(alignment - 1));
}

template <typename T>
static inline T AlignAny(T x, uint64_t alignment) {
    return (T)(((uint64_t(x) + alignment - 1) / alignment) * alignment);
}

// FNV-1a
constexpr uint64_t FNV_INIT = 0xCBF29CE484222325ull;
constexpr uint64_t FNV_PRIME = 0x100000001B3ull;

static inline uint64_t Fnv1a64(uint64_t hash, const void* data, size_t size) {
    const uint8_t* bytes = (const uint8_t*)data;
    for (size_t i = 0; i < size; i++) {
        hash ^= bytes[i];
        hash *= FNV_PRIME;
    }

    return hash;
}

static inline void CopyTextureData(void* dstData, uint64_t dstRowPitch, uint64_t dstSlicePitch, const void* srcData, uint64_t srcRowPitch, uint64_t srcSlicePitch, uint64_t rowSize, uint32_t rowNum, uint32_t sliceNum) {
    uint8_t* dst = (uint8_t*)dstData;
    const uint8_t* src = (const uint8_t*)srcData;
    uint64_t sliceSize = rowSize * rowNum;
    if (dstRowPitch == rowSize && srcRowPitch == rowSize) {
        if (dstSlicePitch == sliceSize && srcSlicePitch == sliceSize) {
            memcpy(dst, src, (size_t)(sliceSize * sliceNum));

            return;
        }

        for (uint32_t z = 0; z < sliceNum; z++)
            memcpy(dst + uint64_t(z) * dstSlicePitch, src + uint64_t(z) * srcSlicePitch, (size_t)sliceSize);

        return;
    }

    for (uint32_t z = 0; z < sliceNum; z++) {
        for (uint32_t y = 0; y < rowNum; y++)
            memcpy(dst + uint64_t(z) * dstSlicePitch + uint64_t(y) * dstRowPitch, src + uint64_t(z) * srcSlicePitch + uint64_t(y) * srcRowPitch, (size_t)rowSize);
    }
}

template <typename... Args>
constexpr void MaybeUnused([[maybe_unused]] const Args&... args) {
}

template <typename T, uint32_t N>
constexpr uint32_t GetCountOf(T const (&)[N]) {
    return N;
}

template <typename T, size_t N>
constexpr uint32_t GetCountOf(const std::array<T, N>& v) {
    return (uint32_t)v.size();
}

template <typename T, typename... Args>
constexpr void Construct(T* objects, size_t number, Args&&... args) {
    for (size_t i = 0; i < number; i++)
        new (objects + i) T(std::forward<Args>(args)...);
}

template <typename T, typename... Args>
static inline T* Allocate(const AllocationCallbacks& allocationCallbacks, Args&&... args) {
    T* object = (T*)allocationCallbacks.Allocate(allocationCallbacks.userArg, sizeof(T), alignof(T));
    if (object)
        new (object) T(std::forward<Args>(args)...);

    return object;
}

template <typename T>
static inline void Destroy(const AllocationCallbacks& allocationCallbacks, T* object) {
    if (object) {
        // Preserve callbacks before destruction invalidates object-backed references
        AllocationCallbacks allocationCallbacksCopy = allocationCallbacks;
        object->~T();
        allocationCallbacksCopy.Free(allocationCallbacksCopy.userArg, object);
    }
}

template <typename Implementation, typename Interface, typename... Args>
[[nodiscard]] static inline Result CreateImplementation(const AllocationCallbacks& allocationCallbacks, Interface*& entity, Implementation* impl, Args&&... args) {
    entity = nullptr;
    if (!impl)
        return Result::OUT_OF_MEMORY;

    Result result = impl->Create(std::forward<Args>(args)...);
    if (result != Result::SUCCESS)
        Destroy(allocationCallbacks, impl);
    else
        entity = (Interface*)impl;

    return result;
}

constexpr uint64_t MsToNs(uint32_t x) {
    return x * 1000000ull;
}

constexpr void ReturnVoid() {
}

static inline bool IsAligned(uint64_t value, uint64_t alignment) {
    return alignment <= 1 || value % alignment == 0;
}

// Allocator
template <typename T>
struct StdAllocator {
    typedef T value_type;
    typedef size_t size_type;
    typedef ptrdiff_t difference_type;
    typedef std::true_type propagate_on_container_move_assignment;
    typedef std::false_type is_always_equal;

    inline StdAllocator<T>& operator=(const StdAllocator<T>& allocator) {
        m_Interface = allocator.GetInterface();
        return *this;
    }

    inline T* allocate(size_t n) noexcept {
        return (T*)m_Interface.Allocate(m_Interface.userArg, n * sizeof(T), alignof(T));
    }

    inline void deallocate(T* memory, size_t) noexcept {
        m_Interface.Free(m_Interface.userArg, memory);
    }

    inline const AllocationCallbacks& GetInterface() const {
        return m_Interface;
    }

    inline StdAllocator(const AllocationCallbacks& allocationCallbacks)
        : m_Interface(allocationCallbacks) {
    }

    inline StdAllocator(const StdAllocator<T>& allocator)
        : m_Interface(allocator.GetInterface()) {
    }

    template <class U>
    inline StdAllocator(const StdAllocator<U>& allocator)
        : m_Interface(allocator.GetInterface()) {
    }

    template <typename U>
    using other = StdAllocator<U>;

private:
    const AllocationCallbacks& m_Interface = {}; // IMPORTANT: yes, it's a pointer to the real location (DeviceBase)
};

template <typename T>
bool operator==(const StdAllocator<T>& left, const StdAllocator<T>& right) {
    const AllocationCallbacks& l = left.GetInterface();
    const AllocationCallbacks& r = right.GetInterface();

    return l.Allocate == r.Allocate && l.Reallocate == r.Reallocate && l.Free == r.Free && l.userArg == r.userArg;
}

template <typename T>
bool operator!=(const StdAllocator<T>& left, const StdAllocator<T>& right) {
    return !operator==(left, right);
}

// Types with "StdAllocator"
template <typename T>
using Vector = std::vector<T, StdAllocator<T>>;

template <typename U, typename T>
using UnorderedMap = std::unordered_map<U, T, std::hash<U>, std::equal_to<U>, StdAllocator<std::pair<const U, T>>>;

template <typename U, typename T>
using Map = std::map<U, T, std::less<U>, StdAllocator<std::pair<const U, T>>>;

using String = std::basic_string<char, std::char_traits<char>, StdAllocator<char>>;

// Format conversion
struct DxgiFormat {
    DXGI_FORMAT typeless;
    DXGI_FORMAT typed;
};

const DxgiFormat& GetDxgiFormat(Format format);
const FormatProps& GetFormatProps(Format format);

Format DXGIFormatToNRIFormat(uint32_t dxgiFormat);
Format VKFormatToNRIFormat(uint32_t vkFormat);

uint32_t NRIFormatToDXGIFormat(Format format);
uint32_t NRIFormatToVKFormat(Format format);

// Misc
Result GetResultFromHRESULT(long result);

static inline Vendor GetVendorFromID(uint32_t vendorID) {
    switch (vendorID) {
        case 0x10DE:
            return Vendor::NVIDIA;
        case 0x1002:
            return Vendor::AMD;
        case 0x8086:
            return Vendor::INTEL;
    }

    return Vendor::UNKNOWN;
}

static inline Dim_t GetDimension(GraphicsAPI api, const TextureDesc& textureDesc, Dim_t dimensionIndex, Dim_t mip) {
    assert(dimensionIndex < 3);

    Dim_t dim = textureDesc.depth;
    if (dimensionIndex == 0)
        dim = textureDesc.width;
    else if (dimensionIndex == 1)
        dim = textureDesc.height;

    dim = (Dim_t)std::max(dim >> mip, 1);

    // TODO: VK doesn't require manual alignment, but probably we should use it here and during texture creation
    if (api != GraphicsAPI::VK && dimensionIndex < 2) {
        // Not "Align", because ASTC block dimensions can be non-power-of-2
        const FormatProps& formatProps = GetFormatProps(textureDesc.format);
        uint32_t blockDim = dimensionIndex == 0 ? formatProps.blockWidth : formatProps.blockHeight;
        dim = (Dim_t)((dim + blockDim - 1) / blockDim * blockDim);
    }

    return dim;
}

// A region of a compressed format can end at the mip edge inside a block: it's the only valid size in VK, but D3D and WGPU need the entire last block
static inline Dim_t GetRegionDimension(GraphicsAPI api, const TextureDesc& textureDesc, const TextureRegionDesc& region, Dim_t dimensionIndex) {
    assert(dimensionIndex < 3);

    Dim_t offset = region.z;
    Dim_t size = region.depth;
    if (dimensionIndex == 0) {
        offset = region.x;
        size = region.width;
    } else if (dimensionIndex == 1) {
        offset = region.y;
        size = region.height;
    }

    Dim_t mipSize = GetDimension(api, textureDesc, dimensionIndex, region.mipOffset);
    if (size == WHOLE_SIZE)
        return mipSize;

    bool isMipEdge = offset + size == GetDimension(GraphicsAPI::VK, textureDesc, dimensionIndex, region.mipOffset); // not aligned to blocks

    return (isMipEdge && GetFormatProps(textureDesc.format).isCompressed) ? (Dim_t)(mipSize - offset) : size;
}

static inline void GetPlaneLayout(Format format, PlaneBits planes, uint32_t& stride, uint32_t& blockWidth, uint32_t& blockHeight) {
    stride = GetFormatProps(format).stride;
    blockWidth = GetFormatProps(format).blockWidth;
    blockHeight = GetFormatProps(format).blockHeight;

    if (format == Format::NV12_UNORM) {
        stride = (planes & PlaneBits::PLANE_1) ? 2 : 1;
        blockWidth = 1;
        blockHeight = 1;
    } else if (format == Format::P010_UNORM || format == Format::P016_UNORM) {
        stride = (planes & PlaneBits::PLANE_1) ? 4 : 2;
        blockWidth = 1;
        blockHeight = 1;
    } else if (planes == PlaneBits::STENCIL && GetFormatProps(format).isStencil)
        stride = 1; // buffer texels of the stencil aspect are 8-bit
    else if (planes == PlaneBits::DEPTH && GetFormatProps(format).isStencil)
        stride = 4; // buffer texels of the depth aspect of a depth-stencil format don't include stencil
}

static inline uint32_t GetPlaneDivisor(Format format, PlaneBits planes) {
    return ((planes & PlaneBits::PLANE_1) && (format == Format::NV12_UNORM || format == Format::P010_UNORM || format == Format::P016_UNORM)) ? 2u : 1u;
}

static inline void GetTextureRegionRowLayout(GraphicsAPI api, const TextureDesc& textureDesc, const TextureRegionDesc& region, uint64_t& rowPitch, uint32_t& rowNum) {
    uint32_t stride = 0;
    uint32_t blockWidth = 0;
    uint32_t blockHeight = 0;
    GetPlaneLayout(textureDesc.format, region.planes, stride, blockWidth, blockHeight);

    uint32_t planeDivisor = GetPlaneDivisor(textureDesc.format, region.planes);

    // Buffer transfers use full-image coordinates, while each row stores only the selected plane
    uint32_t width = (region.width == WHOLE_SIZE ? GetDimension(api, textureDesc, 0, region.mipOffset) : region.width) / planeDivisor;
    uint32_t height = (region.height == WHOLE_SIZE ? GetDimension(api, textureDesc, 1, region.mipOffset) : region.height) / planeDivisor;
    rowPitch = uint64_t((width + blockWidth - 1) / blockWidth) * stride;
    rowNum = (height + blockHeight - 1) / blockHeight;
}

static inline uint32_t GetTextureUploadRowAlignment(const DeviceDesc& deviceDesc, Format format, PlaneBits planes) {
    uint32_t stride = 0;
    uint32_t blockWidth = 0;
    uint32_t blockHeight = 0;
    GetPlaneLayout(format, planes, stride, blockWidth, blockHeight);

    return std::lcm(std::max(deviceDesc.memoryAlignment.uploadBufferTextureRow, 1u), std::max(stride, 1u));
}

static inline uint32_t GetTextureUploadOffsetAlignment(const DeviceDesc& deviceDesc, Format format, PlaneBits planes) {
    uint32_t stride = 0;
    uint32_t blockWidth = 0;
    uint32_t blockHeight = 0;
    GetPlaneLayout(format, planes, stride, blockWidth, blockHeight);

    const FormatProps& formatProps = GetFormatProps(format);
    uint32_t formatAlignment = (formatProps.isDepth || formatProps.isStencil) ? std::lcm(4u, std::max(stride, 1u)) : std::max(stride, 1u);

    return std::lcm(std::max(deviceDesc.memoryAlignment.uploadBufferTextureSlice, 1u), formatAlignment);
}

static inline bool IsDepthBiasEnabled(const DepthBiasDesc& depthBiasDesc) {
    return depthBiasDesc.constant != 0.0f || depthBiasDesc.slope != 0.0f;
}

static inline bool IsDepthReadOnly(Layout layout) {
    return layout == Layout::DEPTH_STENCIL_READONLY || layout == Layout::DEPTH_READONLY_STENCIL_ATTACHMENT;
}

static inline bool IsStencilReadOnly(Layout layout) {
    return layout == Layout::DEPTH_STENCIL_READONLY || layout == Layout::DEPTH_ATTACHMENT_STENCIL_READONLY;
}

// D3D render target clears take numeric floats even for integer formats
static inline Color32f GetRenderTargetClearColorD3D(Format format, const Color& color) {
    const FormatProps& formatProps = GetFormatProps(format);

    if (!formatProps.isInteger)
        return color.f;

    if (formatProps.isSigned)
        return {(float)color.i.x, (float)color.i.y, (float)color.i.z, (float)color.i.w};

    return {(float)color.ui.x, (float)color.ui.y, (float)color.ui.z, (float)color.ui.w};
}

constexpr std::array<Layout, (size_t)TextureView::MAX_NUM> g_TextureViewLayouts = {
    Layout::SHADER_RESOURCE,          // TEXTURE
    Layout::SHADER_RESOURCE,          // TEXTURE_ARRAY
    Layout::SHADER_RESOURCE,          // TEXTURE_CUBE
    Layout::SHADER_RESOURCE,          // TEXTURE_CUBE_ARRAY
    Layout::SHADER_RESOURCE_STORAGE,  // STORAGE_TEXTURE
    Layout::SHADER_RESOURCE_STORAGE,  // STORAGE_TEXTURE_ARRAY
    Layout::INPUT_ATTACHMENT,         // SUBPASS_INPUT
    Layout::COLOR_ATTACHMENT,         // COLOR_ATTACHMENT
    Layout::DEPTH_STENCIL_ATTACHMENT, // DEPTH_STENCIL_ATTACHMENT
    Layout::SHADING_RATE_ATTACHMENT,  // SHADING_RATE_ATTACHMENT
};
NRI_VALIDATE_ARRAY(g_TextureViewLayouts);

static inline TextureViewDesc FixTextureViewDesc(const TextureViewDesc& textureViewDesc, const TextureDesc& textureDesc) {
    TextureViewDesc desc = textureViewDesc;
    desc.format = desc.format == Format::UNKNOWN ? textureDesc.format : desc.format;

    if (desc.type > TextureView::TEXTURE_CUBE_ARRAY)
        desc.mipNum = 1;

    return desc;
}

static inline bool HasUpdateAfterSetRanges(const DescriptorSetDesc& descriptorSetDesc) {
    for (uint32_t i = 0; i < descriptorSetDesc.rangeNum; i++) {
        if (descriptorSetDesc.ranges[i].flags & DescriptorRangeBits::ALLOW_UPDATE_AFTER_SET)
            return true;
    }

    return false;
}

static inline Layout GetTextureViewLayout(const TextureViewDesc& desc) {
    if (desc.layout != Layout::UNDEFINED)
        return desc.layout;

    Layout layout = g_TextureViewLayouts[(size_t)desc.type];
    if (desc.type != TextureView::DEPTH_STENCIL_ATTACHMENT && desc.type != TextureView::SUBPASS_INPUT)
        return layout;

    const FormatProps& formatProps = GetFormatProps(desc.format);
    if (formatProps.isDepth || formatProps.isStencil) {
        bool depthReadOnly = desc.planes != PlaneBits::ALL && !(desc.planes & PlaneBits::DEPTH);
        bool stencilReadOnly = desc.planes != PlaneBits::ALL && !(desc.planes & PlaneBits::STENCIL);
        if (depthReadOnly && stencilReadOnly)
            layout = Layout::DEPTH_STENCIL_READONLY;
        else if (depthReadOnly)
            layout = Layout::DEPTH_READONLY_STENCIL_ATTACHMENT;
        else if (stencilReadOnly)
            layout = Layout::DEPTH_ATTACHMENT_STENCIL_READONLY;
    }

    return layout;
}

static inline TextureDesc FixTextureDesc(const TextureDesc& textureDesc) {
    TextureDesc desc = textureDesc;
    desc.height = std::max(desc.height, (Dim_t)1);
    desc.depth = std::max(desc.depth, (Dim_t)1);
    desc.mipNum = std::max(desc.mipNum, (Dim_t)1);
    desc.layerNum = std::max(desc.layerNum, (Dim_t)1);
    desc.sampleNum = std::max(desc.sampleNum, (Sample_t)1);

    return desc;
}

static inline bool CompareUid(const Uid_t& a, const Uid_t& b) {
    return a.low == b.low && a.high == b.high;
}

// Strings
void ConvertCharToWchar(const char* in, wchar_t* out, size_t outLen);
void ConvertWcharToChar(const wchar_t* in, char* out, size_t outLen);

struct DeviceBase;

static inline Result GetDisplayRefreshInfoResult(const DisplayRefreshInfo& info) {
    if (info.nominalRefreshRate
        || info.minRefreshRate
        || info.maxRefreshRate
        || info.refreshMode != DisplayRefreshMode::UNKNOWN
        || info.variableRefreshSupport != VariableRefreshSupport::UNKNOWN)
        return Result::SUCCESS;

    return Result::UNSUPPORTED;
}

Result QueryDisplayRefreshInfo(const DeviceBase& device, const Window& window, DisplayRefreshInfo& info);

// Windows/D3D specific
#if (NRI_ENABLE_D3D11_SUPPORT || NRI_ENABLE_D3D12_SUPPORT)

Result QueryDisplayRefreshInfoD3D(const DeviceBase& device, void* hwnd, DisplayRefreshInfo& info, bool hasNvExt, AGSContext* agsContext = nullptr, Library* agsLibrary = nullptr);
bool HasOutput();
Result QueryVideoMemoryInfoDXGI(uint64_t luid, MemoryLocation memoryLocation, VideoMemoryInfo& videoMemoryInfo);

struct DisplayDescHelper {
    Result GetDisplayDesc(void* hwnd, DisplayDesc& displayDesc);

    ComPtr<IDXGIFactory2> m_DxgiFactory2;
    DisplayDesc m_DisplayDesc = {};
    bool m_HasDisplayDesc = false;
};

#else

struct DisplayDescHelper {
    inline Result GetDisplayDesc(void*, DisplayDesc& displayDesc) { // TODO: non-Windows - query somehow? Windows - allow DXGI usage even if D3D is disabled?
        displayDesc = {};
        displayDesc.sdrLuminance = 80.0f;
        displayDesc.maxLuminance = 80.0f;

        return Result::UNSUPPORTED;
    }
};

#endif

// VK related
#if NRI_ENABLE_VK_SUPPORT

struct QueueFamilyProps {
    uint32_t queueCount;
    uint32_t videoDecodeCodecNum;
    uint32_t videoEncodeCodecNum;
    bool graphics;
    bool compute;
    bool copy;
    bool sparse;
    bool videoDecode;
    bool videoEncode;
    bool protect;
    bool opticalFlow;
};

static inline QueueType TrySelectPreferredQueueType(const QueueFamilyProps& props, std::array<uint32_t, (size_t)QueueType::MAX_NUM>& scores) {
    // PREFERENCE_SCORE exceeds the maximum queue-count score plus all minor bonuses
    constexpr uint32_t QUEUE_COUNT_CAP = 256;
    constexpr uint32_t QUEUE_COUNT_WEIGHT = 16;
    constexpr uint32_t MAX_MINOR_SCORE = 11;
    constexpr uint32_t PREFERENCE_SCORE = ((QUEUE_COUNT_CAP * QUEUE_COUNT_WEIGHT + MAX_MINOR_SCORE) / 1000 + 1) * 1000;
    constexpr uint32_t MAJOR_SCORE = PREFERENCE_SCORE * 2;
    uint32_t queueCountScore = QUEUE_COUNT_WEIGHT * std::min(props.queueCount, QUEUE_COUNT_CAP);

    { // Prefer graphics+compute, then more queues, then other features
        // Graphics queues support transfers even if Vulkan omits "VK_QUEUE_TRANSFER_BIT"
        size_t index = (size_t)QueueType::GRAPHICS;
        uint32_t score = ((props.graphics ? MAJOR_SCORE : 0)
            + (props.compute ? PREFERENCE_SCORE : 0)
            + queueCountScore
            + (props.sparse ? 4 : 0)
            + (props.videoDecode ? 2 : 0)
            + (props.videoEncode ? 2 : 0)
            + (props.protect ? 1 : 0)
            + (props.opticalFlow ? 1 : 0));

        if (props.graphics && score > scores[index]) {
            scores[index] = score;
            return QueueType::GRAPHICS;
        }
    }

    { // Prefer compute-only, then more queues
        size_t index = (size_t)QueueType::COMPUTE;
        bool computeOnly = props.compute && !props.graphics && !props.videoDecode && !props.videoEncode && !props.opticalFlow;
        uint32_t score = ((computeOnly ? MAJOR_SCORE : 0)
            + (!props.graphics ? PREFERENCE_SCORE : 0)
            + queueCountScore + (props.sparse ? 4 : 0)
            + (!props.videoDecode ? 2 : 0)
            + (!props.videoEncode ? 2 : 0)
            + (props.protect ? 1 : 0)
            + (!props.opticalFlow ? 1 : 0));

        if (props.compute && score > scores[index]) {
            scores[index] = score;
            return QueueType::COMPUTE;
        }
    }

    { // Prefer copy-only, then more queues
        size_t index = (size_t)QueueType::COPY;
        bool copyOnly = props.copy && !props.graphics && !props.compute && !props.videoDecode && !props.videoEncode && !props.opticalFlow;
        uint32_t score = ((copyOnly ? MAJOR_SCORE : 0)
            + (!props.graphics ? PREFERENCE_SCORE : 0)
            + (!props.compute ? PREFERENCE_SCORE : 0)
            + queueCountScore
            + (props.sparse ? 4 : 0)
            + (!props.videoDecode ? 2 : 0)
            + (!props.videoEncode ? 2 : 0)
            + (props.protect ? 1 : 0)
            + (!props.opticalFlow ? 1 : 0));

        if (props.copy && score > scores[index]) {
            scores[index] = score;
            return QueueType::COPY;
        }
    }

    { // Prefer the most video decode codecs, then more queues
        size_t index = (size_t)QueueType::VIDEO_DECODE;
        uint32_t score = props.videoDecodeCodecNum * MAJOR_SCORE
            + queueCountScore
            + (!props.graphics ? 1 : 0)
            + (!props.compute ? 1 : 0)
            + (!props.copy ? 1 : 0)
            + (props.sparse ? 4 : 0)
            + (!props.videoEncode ? 2 : 0)
            + (props.protect ? 1 : 0)
            + (!props.opticalFlow ? 1 : 0);

        if (props.videoDecode && score > scores[index]) {
            scores[index] = score;
            return QueueType::VIDEO_DECODE;
        }
    }

    { // Prefer the most video encode codecs, then more queues
        size_t index = (size_t)QueueType::VIDEO_ENCODE;
        uint32_t score = props.videoEncodeCodecNum * MAJOR_SCORE
            + queueCountScore
            + (!props.graphics ? 1 : 0)
            + (!props.compute ? 1 : 0)
            + (!props.copy ? 1 : 0)
            + (props.sparse ? 4 : 0)
            + (!props.videoDecode ? 2 : 0)
            + (props.protect ? 1 : 0)
            + (!props.opticalFlow ? 1 : 0);

        if (props.videoEncode && score > scores[index]) {
            scores[index] = score;
            return QueueType::VIDEO_ENCODE;
        }
    }

    return QueueType::MAX_NUM;
}

static inline Uid_t ConstructUid(uint8_t luid[8], uint8_t uuid[16], bool isLuidValid) {
    Uid_t out = {};

    if (isLuidValid)
        memcpy(&out.low, luid, sizeof(out.low));
    else {
        memcpy(&out.low, uuid, sizeof(out.low));
        memcpy(&out.high, uuid + 8, sizeof(out.high));
    }

    return out;
}

#endif

static inline Result CalculateShaderBindingTableLayout(const DeviceDesc& deviceDesc, const ShaderBindingTableDesc& desc, ShaderBindingTableLayout& layout) {
    if (!deviceDesc.tiers.rayTracing)
        return Result::UNSUPPORTED;

    if (desc.recordDataSize % 4 || desc.recordDataSize > deviceDesc.shaderStage.rayTracing.shaderRecordMaxSize)
        return Result::INVALID_ARGUMENT;

    auto align = [](uint64_t size, uint64_t alignment) {
        return (size + alignment - 1) & ~(alignment - 1);
    };

    uint64_t stride = align(uint64_t(deviceDesc.shaderStage.rayTracing.shaderGroupIdentifierSize) + desc.recordDataSize, deviceDesc.memoryAlignment.shaderRecord);
    uint64_t alignment = deviceDesc.memoryAlignment.shaderBindingTableOffset;
    if (stride > deviceDesc.shaderStage.rayTracing.shaderBindingTableMaxStride)
        return Result::INVALID_ARGUMENT;

    ShaderBindingTableLayout result = {};
    ShaderTableLayout* tables[] = {&result.raygen, &result.miss, &result.hit, &result.callable};
    uint32_t counts[] = {1, desc.miss.recordNum, desc.hit.recordNum, desc.callable.recordNum};

    for (uint32_t i = 0; i < GetCountOf(tables); i++) {
        if (!counts[i])
            continue;

        if (result.size > UINT64_MAX - (alignment - 1))
            return Result::INVALID_ARGUMENT;

        uint64_t offset = align(result.size, alignment);
        uint64_t size = counts[i] * stride;
        if (size > UINT64_MAX - offset)
            return Result::INVALID_ARGUMENT;

        *tables[i] = {offset, size, stride};
        result.size = offset + size;
    }

    if (result.size > UINT64_MAX - (alignment - 1))
        return Result::INVALID_ARGUMENT;

    result.size = align(result.size, alignment);
    layout = result;

    return Result::SUCCESS;
}

template <typename T>
static inline Result WriteShaderBindingTableData(const T& pipeline, const ShaderBindingTableDesc& desc, uint64_t dstSize, void* dst) {
    const DeviceDesc& deviceDesc = pipeline.GetDevice().GetDesc();
    ShaderBindingTableLayout layout = {};
    Result result = CalculateShaderBindingTableLayout(deviceDesc, desc, layout);
    if (result != Result::SUCCESS)
        return result;

    if (!dst || dstSize < layout.size || layout.size > SIZE_MAX)
        return Result::INVALID_ARGUMENT;

    const ShaderTableDesc tables[] = {{&desc.raygen, 1}, desc.miss, desc.hit, desc.callable};
    const ShaderTableLayout regions[] = {layout.raygen, layout.miss, layout.hit, layout.callable};

    for (const ShaderTableDesc& table : tables) {
        if (table.recordNum && !table.records)
            return Result::INVALID_ARGUMENT;
    }

    uint32_t identifierSize = deviceDesc.shaderStage.rayTracing.shaderGroupIdentifierSize;
    uint32_t previousShaderGroupIndex = 0;
    const uint8_t* previousIdentifier = nullptr;

    for (uint32_t i = 0; i < GetCountOf(tables); i++) {
        for (uint32_t j = 0; j < tables[i].recordNum; j++) {
            const ShaderRecord& record = tables[i].records[j];
            uint8_t* data = (uint8_t*)dst + regions[i].offset + j * regions[i].stride;
            if (previousIdentifier && record.shaderGroupIndex == previousShaderGroupIndex)
                memcpy(data, previousIdentifier, identifierSize);
            else {
                result = pipeline.WriteShaderGroupIdentifiers(record.shaderGroupIndex, 1, identifierSize, data);
                if (result != Result::SUCCESS)
                    return result;

                previousShaderGroupIndex = record.shaderGroupIndex;
                previousIdentifier = data;
            }

            if (desc.recordDataSize && record.data)
                memcpy(data + identifierSize, record.data, desc.recordDataSize);
        }
    }

    return Result::SUCCESS;
}

} // namespace nri

#include "DeviceBase.h" // requires "StdAllocator"
