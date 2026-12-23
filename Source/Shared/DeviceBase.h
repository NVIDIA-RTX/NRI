// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

/*
TODO: inheritance is a bit tricky:
- "Objects => DebugNameBase"
- "Device => DeviceBase => DebugNameBaseVal"
- "ObjectVal => DebugNameBaseVal"
Why?
- validation objects should always have names (they ignore "NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS" state)
- non-validation objects should get "-8" bytes to their sizes if "NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS = 0" (-1 virtual function)
Notes:
- "DebugNameBaseVal" is used only inside validation
- "DebugNameBase" is used only inside implementations (gets transformed to NOP if "NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS = 0")
- implementations don't call "SetDebugName" from base classes if "NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS = 0"
- "DebugNameBaseVal" can be cast to "DebugNameBase" if "NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS = 1" (it happens for device in implementations)
*/
#if NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS
#    define NRI_DEBUG_NAME_OVERRIDE override

struct DebugNameBase {
    inline virtual void SetDebugName(const char*) {
    }
};

#else
#    define NRI_DEBUG_NAME_OVERRIDE

struct DebugNameBase {
};

#endif

struct DebugNameBaseVal {
    inline virtual void SetDebugName(const char*) {
    }
};

struct DeviceBase : public DebugNameBaseVal {
    inline StdAllocator<uint8_t>& GetStdAllocator() {
        return m_StdAllocator;
    }

    inline const AllocationCallbacks& GetAllocationCallbacks() const {
        return m_AllocationCallbacks;
    }

    inline DeviceBase(const CallbackInterface& callbacks, const AllocationCallbacks& allocationCallbacks, uint64_t signature = 0)
        : m_CallbackInterface(callbacks)
        , m_AllocationCallbacks(allocationCallbacks)
        , m_StdAllocator(m_AllocationCallbacks) {
#ifndef NDEBUG
        m_Signature = signature;
#else
        MaybeUnused(signature);
#endif
    }

    void ReportMessage(Message messageType, Result result, const char* file, uint32_t line, const char* format, ...) const;

    // Pure virtual

    virtual void Destruct() = 0;
    virtual const DeviceDesc& GetDesc() const = 0;

    // Virtual

    inline virtual Result ReportDeviceLostInfo(DeviceLostDump& deviceLostDump) {
        deviceLostDump = {};

        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(CoreInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(LegacyInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(DescriptorHeapInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(HelperInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(ImguiInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(LoaderInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(LowLatencyInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(MeshShaderInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(RayTracingInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(SparseInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(VideoInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(StreamerInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(SwapChainInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(UpscalerInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(WrapperD3D11Interface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(WrapperD3D12Interface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(WrapperMetalInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual Result FillFunctionTable(WrapperVKInterface&) const {
        return Result::UNSUPPORTED;
    }

    inline virtual ~DeviceBase() = default;

protected:
#ifndef NDEBUG
    uint64_t m_Signature = 0; // .natvis
#endif

    CallbackInterface m_CallbackInterface = {};
    AllocationCallbacks m_AllocationCallbacks = {}; // must outlive "m_StdAllocator" and derived allocator users
    StdAllocator<uint8_t> m_StdAllocator;
};

template <typename T>
inline void Destroy(T* object) {
    if (object) {
        // Preserve callbacks before destruction invalidates device-backed references
        AllocationCallbacks allocationCallbacks = ((DeviceBase&)(object->GetDevice())).GetAllocationCallbacks();
        object->~T();
        allocationCallbacks.Free(allocationCallbacks.userArg, object);
    }
}

} // namespace nri
