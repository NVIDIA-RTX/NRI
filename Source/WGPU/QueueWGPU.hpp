// © 2026 NVIDIA Corporation

Result QueueWGPU::Create(QueueType queueType, uint32_t queueIndex) {
    m_Type = queueType;
    m_Index = queueIndex;

    return Result::SUCCESS;
}

void QueueWGPU::BeginAnnotation(const char* name, uint32_t bgra) {
    // WebGPU can label queues but cannot annotate queue work
    MaybeUnused(name, bgra);
}

void QueueWGPU::EndAnnotation() {
}

void QueueWGPU::Annotation(const char* name, uint32_t bgra) {
    // WebGPU can label queues but cannot annotate queue work
    MaybeUnused(name, bgra);
}

void QueueWGPU::GetCalibratedTimestamps(uint64_t& timestampGPU, uint64_t& timestampCPU) {
    // WebGPU exposes no calibrated CPU/GPU timestamp pairs
    timestampGPU = 0;
    timestampCPU = 0;
}

Result QueueWGPU::Submit(const QueueSubmitDesc& queueSubmitDesc) {
    // WebGPU's single queue has no native semaphore waits
    for (uint32_t i = 0; i < queueSubmitDesc.waitFenceNum; i++)
        ((FenceWGPU*)queueSubmitDesc.waitFences[i].fence)->Wait(queueSubmitDesc.waitFences[i].value);

    Scratch<WGPUCommandBuffer> commandBuffers = NRI_ALLOCATE_SCRATCH(m_Device, WGPUCommandBuffer, queueSubmitDesc.commandBufferNum);

    for (uint32_t i = 0; i < queueSubmitDesc.commandBufferNum; i++)
        commandBuffers[i] = ((CommandBufferWGPU*)queueSubmitDesc.commandBuffers[i])->GetCommandBuffer();

    ExclusiveScope lock(m_Device.m_QueueLock);

    WGPUSubmissionIndex submissionIndex = wgpuQueueSubmitForIndex(m_Device.GetQueue(), queueSubmitDesc.commandBufferNum, commandBuffers);

    if (queueSubmitDesc.signalFenceNum) {
        WGPUQueueWorkDoneCallbackInfo callbackInfo = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
        callbackInfo.mode = WGPUCallbackMode_AllowProcessEvents;
        callbackInfo.userdata1 = &m_Device;
        callbackInfo.userdata2 = (void*)(size_t)submissionIndex;
        callbackInfo.callback = [](WGPUQueueWorkDoneStatus, WGPUStringView, void* userdata1, void* userdata2) {
            ((DeviceWGPU*)userdata1)->CompleteSubmission((WGPUSubmissionIndex)(size_t)userdata2);
        };

        wgpuQueueOnSubmittedWorkDone(m_Device.GetQueue(), callbackInfo);
    }

    for (uint32_t i = 0; i < queueSubmitDesc.signalFenceNum; i++)
        ((FenceWGPU*)queueSubmitDesc.signalFences[i].fence)->Signal(queueSubmitDesc.signalFences[i].value, submissionIndex);

    return Result::SUCCESS;
}

Result QueueWGPU::WaitIdle() {
    return m_Device.WaitIdle();
}
