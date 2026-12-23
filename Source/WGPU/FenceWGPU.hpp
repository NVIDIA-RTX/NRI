// © 2026 NVIDIA Corporation

void FenceWGPU::Signal(uint64_t value, WGPUSubmissionIndex submissionIndex) {
    if (m_IsSwapChainSemaphore)
        return;

    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_SubmittedValue = std::max(m_SubmittedValue, value);
        if (submissionIndex)
            m_Submissions.push_back({value, submissionIndex});
        else
            m_CompletedValue = std::max(m_CompletedValue, value);
    }

    m_ConditionVariable.notify_all();
}

Result FenceWGPU::Create(uint64_t initialValue) {
    m_IsSwapChainSemaphore = initialValue == SWAPCHAIN_SEMAPHORE;
    m_SubmittedValue = m_IsSwapChainSemaphore ? 0 : initialValue;
    m_CompletedValue = m_SubmittedValue;

    return Result::SUCCESS;
}

void FenceWGPU::Wait(uint64_t value) {
    if (m_IsSwapChainSemaphore)
        return;

    std::unique_lock<std::mutex> lock(m_Mutex);
    while (m_CompletedValue < value) {
        m_ConditionVariable.wait(lock, [this, value] {
            return m_SubmittedValue >= value;
        });

        uint32_t completedNum = 0;
        for (const FenceSubmissionWGPU& submission : m_Submissions) {
            WGPUSubmissionIndex index = submission.index;
            wgpuDevicePoll(m_Device, WGPU_TRUE, &index);
            m_CompletedValue = std::max(m_CompletedValue, submission.value);
            completedNum++;

            if (m_CompletedValue >= value)
                break;
        }

        if (completedNum)
            m_Submissions.erase(m_Submissions.begin(), m_Submissions.begin() + completedNum);
    }
}

uint64_t FenceWGPU::GetValue() {
    // TODO: fences are emulated with WGPUSubmissionIndex polling, not native timeline fence objects
    std::lock_guard<std::mutex> lock(m_Mutex);

    // The result only says if the queue is empty, i.e. can't be used for a particular submission. "OnSubmittedWorkDone" callbacks are called inside
    if (!m_Submissions.empty())
        wgpuDevicePoll(m_Device, WGPU_FALSE, nullptr);

    uint32_t completedNum = 0;
    for (const FenceSubmissionWGPU& submission : m_Submissions) {
        if (submission.index > m_Device.GetCompletedSubmissionIndex())
            break;

        m_CompletedValue = std::max(m_CompletedValue, submission.value);
        completedNum++;
    }

    if (completedNum) {
        m_Submissions.erase(m_Submissions.begin(), m_Submissions.begin() + completedNum);
    }

    return m_CompletedValue;
}
