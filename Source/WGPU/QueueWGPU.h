// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

struct QueueWGPU final : public DebugNameBase {
    inline DeviceWGPU& GetDevice() const {
        return m_Device;
    }

    inline QueueWGPU(DeviceWGPU& device)
        : m_Device(device) {
    }

    Result Create(QueueType queueType, uint32_t queueIndex);

    // NRI

    void BeginAnnotation(const char* name, uint32_t bgra);
    void EndAnnotation();
    void Annotation(const char* name, uint32_t bgra);
    void GetCalibratedTimestamps(uint64_t& timestampGPU, uint64_t& timestampCPU);
    Result Submit(const QueueSubmitDesc& queueSubmitDesc);
    Result WaitIdle();

private:
    DeviceWGPU& m_Device;
    uint32_t m_Index = 0;
    QueueType m_Type = QueueType::MAX_NUM;
};

} // namespace nri
