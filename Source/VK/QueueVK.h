// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct QueueVK final : public DebugNameBase {
    inline QueueVK(DeviceVK& device)
        : m_Device(device) {
    }

    inline operator VkQueue() const {
        return m_Handle;
    }

    inline DeviceVK& GetDevice() const {
        return m_Device;
    }

    inline uint32_t GetFamilyIndex() const {
        return m_FamilyIndex;
    }

    inline QueueType GetType() const {
        return m_Type;
    }

    inline Lock& GetLock() {
        return *m_Lock;
    }

    Result Create(QueueType type, uint32_t familyIndex, VkQueue handle, Lock* sharedLock);

    //================================================================================================================
    // DebugNameBase
    //================================================================================================================

    void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE;

    //================================================================================================================
    // NRI
    //================================================================================================================

    void BeginAnnotation(const char* name, uint32_t bgra);
    void EndAnnotation();
    void Annotation(const char* name, uint32_t bgra);
    void GetCalibratedTimestamps(uint64_t& timestampGPU, uint64_t& timestampCPU);
    Result Submit(const QueueSubmitDesc& queueSubmitDesc);
    Result BindSparseMemory(const BindSparseMemoryDesc& bindSparseMemoryDesc);
    Result WaitIdle();

private:
    DeviceVK& m_Device;
    VkQueue m_Handle = VK_NULL_HANDLE;
    Lock* m_Lock = nullptr; // lock actually used
    uint32_t m_FamilyIndex = INVALID_FAMILY_INDEX;
    QueueType m_Type = QueueType(-1);
    Lock m_OwnLock; // storage used when this wrapper owns the lock
};

} // namespace nri
