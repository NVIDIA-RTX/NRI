// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct BufferVK final : public DebugNameBase {
    inline BufferVK(DeviceVK& device)
        : m_Device(device) {
    }

    inline VkBuffer GetHandle() const {
        return m_Handle;
    }

    inline uint32_t GetSparseAlignment() const {
        return m_SparseAlignment;
    }

    inline VkDeviceAddress GetDeviceAddress() const {
        return m_DeviceAddress;
    }

    inline DeviceVK& GetDevice() const {
        return m_Device;
    }

    inline const BufferDesc& GetDesc() const {
        return m_Desc;
    }

    inline uint8_t* GetMappedMemory() const {
        return m_MappedMemory;
    }

    inline bool RequiresMappedMemoryFlush() const {
        return m_NonCoherentDeviceMemory != VK_NULL_HANDLE;
    }

    ~BufferVK();

    Result Create(const BufferDesc& bufferDesc);
    Result Create(const BufferVKDesc& bufferVKDesc);
    Result CreateDescriptorHeap(uint64_t size, uint64_t alignment);
    Result FlushMappedRange(uint64_t offset, uint64_t size);
    Result AllocateAndBindMemory(MemoryLocation memoryLocation, float priority, bool committed);
    Result BindMemory(MemoryVK& memory, uint64_t offset, bool bindMemory);
    Result GetSharedHandle(SharedHandle& sharedHandle) const;

    inline bool IsConcurrent() const {
        return m_IsConcurrent;
    }
    void GetMemoryDesc(MemoryLocation memoryLocation, MemoryDesc& memoryDesc) const;

    //================================================================================================================
    // DebugNameBase
    //================================================================================================================

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

    //================================================================================================================
    // NRI
    //================================================================================================================

    void* Map(uint64_t offset, uint64_t size);
    void Unmap();

private:
    void UpdateDeviceAddress();
    void InitializeSparse();
    void FillCreateInfo(VkBufferCreateInfo& info) const;
    VkMappedMemoryRange GetNonCoherentMappedMemoryRange(uint64_t offset, uint64_t size) const;

    DeviceVK& m_Device;
    VkBuffer m_Handle = VK_NULL_HANDLE;
    VkDeviceAddress m_DeviceAddress = 0;
    uint32_t m_SparseAlignment = 0; // sparse buffers
    uint8_t* m_MappedMemory = nullptr;
    VkDeviceMemory m_NonCoherentDeviceMemory = VK_NULL_HANDLE;
    uint64_t m_NonCoherentDeviceMemoryOffset = 0;
    uint64_t m_MappedMemoryRangeSize = 0;
    uint64_t m_MappedMemoryRangeOffset = 0;
    BufferDesc m_Desc = {};
    VmaAllocation m_VmaAllocation = nullptr;
    VkDeviceMemory m_SharedMemory = VK_NULL_HANDLE;
    uint64_t m_SharedSize = 0;
    mutable void* m_SharedHandle = nullptr; // Win32: the one export of "m_SharedMemory", duplicated for each "GetSharedHandle"
    uint64_t m_MemoryAlignment = 1;
    bool m_OwnsNativeObjects = true;
    bool m_IsDescriptorHeap = false;
    bool m_IsConcurrent = false; // TODO: sharing mode is unknown for wrapped buffers
};

inline VkDeviceAddress GetBufferDeviceAddress(const Buffer* buffer, uint64_t offset) {
    if (!buffer)
        return 0;

    if (buffer == HAS_BUFFER)
        return 1;

    return ((BufferVK*)buffer)->GetDeviceAddress() + offset;
}

} // namespace nri
