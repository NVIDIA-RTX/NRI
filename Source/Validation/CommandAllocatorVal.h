// © 2021 NVIDIA Corporation

#pragma once

namespace nri {

struct CommandAllocatorVal final : public ObjectVal {
    inline CommandAllocator* GetImpl() const {
        return (CommandAllocator*)m_Impl;
    }

    inline CommandAllocatorVal(DeviceVal& device, CommandAllocator* commandAllocator, QueueType queueType)
        : ObjectVal(device, commandAllocator)
        , m_QueueType(queueType) {
    }

    // NRI

    void Reset();
    Result CreateCommandBuffer(CommandBuffer*& commandBuffer);

private:
    QueueType m_QueueType = QueueType::MAX_NUM;
};

} // namespace nri
