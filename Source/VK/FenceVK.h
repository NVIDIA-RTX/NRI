// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct FenceVK final : public DebugNameBase {
    inline operator VkSemaphore() const {
        return m_Handle;
    }

    inline DeviceVK& GetDevice() const {
        return m_Device;
    }

    inline FenceVK(DeviceVK& device)
        : m_Device(device) {
    }

    ~FenceVK();

    Result Create(const FenceDesc& fenceDesc);
    Result Create(const FenceVKDesc& fenceVKDesc);
    Result GetSharedHandle(SharedHandle& sharedHandle) const;

    // DebugNameBase

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

    // NRI

    Result Wait(uint64_t value);
    uint64_t GetFenceValue() const;

private:
    DeviceVK& m_Device;
    VkSemaphore m_Handle = VK_NULL_HANDLE;
    mutable void* m_SharedHandle = nullptr; // Win32: the one export of "m_Handle", duplicated for each "GetSharedHandle"
    bool m_OwnsNativeObjects = true;
};

} // namespace nri
