// © 2021 NVIDIA Corporation

Result FenceD3D11::Create(uint64_t initialValue) {
    if (initialValue == SWAPCHAIN_SEMAPHORE)
        return Result::SUCCESS;

    if (m_Device.GetVersion() >= 5) {
        // Try "monitored" fence (better) first
        HRESULT hr = m_Device->CreateFence(initialValue, D3D11_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_Fence));
        if (FAILED(hr)) {
            // Fallback to "non monitored" fence (legacy) for pre-WDDM 2.0 or virtualized environments
            hr = m_Device->CreateFence(initialValue, D3D11_FENCE_FLAG_NON_MONITORED, IID_PPV_ARGS(&m_Fence));
        }
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D11Device5::CreateFence");
    } else {
        D3D11_QUERY_DESC queryDesc = {};
        queryDesc.Query = D3D11_QUERY_EVENT;

        for (FenceQueryD3D11& fenceQuery : m_Queries) {
            HRESULT hr = m_Device->CreateQuery(&queryDesc, &fenceQuery.query);
            NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "ID3D11Device::CreateQuery");
        }
    }

    m_Event = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    m_Value = initialValue;

    return Result::SUCCESS;
}

NRI_INLINE void FenceD3D11::QueueSignal(uint64_t value) {
    if (m_Fence) {
        HRESULT hr = m_Device.GetImmediateContext()->Signal(m_Fence, value);
        NRI_RETURN_VOID_ON_BAD_HRESULT(&m_Device, hr, "D3D11DeviceContext4::Signal");
    } else if (m_Queries[0].query) {
        MultiThreadProtection multiThreadProtection(m_Device);

        // If the ring is full, the last query gets restarted: older values can still complete
        if (m_PendingQueryNum < FENCE_QUERY_NUM)
            m_PendingQueryNum++;

        FenceQueryD3D11& fenceQuery = m_Queries[(m_PendingQueryOffset + m_PendingQueryNum - 1) % FENCE_QUERY_NUM];
        fenceQuery.value = value;

        m_Device.GetImmediateContext()->End(fenceQuery.query);
    }
}

NRI_INLINE void FenceD3D11::QueueWait(uint64_t value) {
    if (m_Fence) {
        HRESULT hr = m_Device.GetImmediateContext()->Wait(m_Fence, value);
        NRI_RETURN_VOID_ON_BAD_HRESULT(&m_Device, hr, "D3D11DeviceContext4::Wait");
    }
}

NRI_INLINE void FenceD3D11::Wait(uint64_t value) {
    if (m_Fence) {
        if (m_Event == 0 || m_Event == INVALID_HANDLE_VALUE) {
            while (m_Fence->GetCompletedValue() < value)
                ;
        } else if (m_Fence->GetCompletedValue() < value) {
            HRESULT hr = m_Fence->SetEventOnCompletion(value, m_Event);
            NRI_RETURN_VOID_ON_BAD_HRESULT(&m_Device, hr, "ID3D11Fence::SetEventOnCompletion");

            uint32_t result = WaitForSingleObjectEx(m_Event, NRI_TIMEOUT_FENCE, TRUE);
            NRI_RETURN_ON_FAILURE(&m_Device, result == WAIT_OBJECT_0, ReturnVoid(), "WaitForSingleObjectEx() failed!");
        }
    } else if (m_Queries[0].query) {
        uint64_t startTime = GetTickCount64();
        while (GetFenceValue() < value)
            NRI_RETURN_ON_FAILURE(&m_Device, GetTickCount64() - startTime < NRI_TIMEOUT_FENCE, ReturnVoid(), "The fence value is not reached in time!");
    }
}

NRI_INLINE uint64_t FenceD3D11::GetFenceValue() {
    if (m_Fence)
        return m_Fence->GetCompletedValue();

    MultiThreadProtection multiThreadProtection(m_Device);

    if (m_Device->GetDeviceRemovedReason() != S_OK)
        return UINT64_MAX; // same as "ID3D11Fence"

    while (m_PendingQueryNum) {
        const FenceQueryD3D11& fenceQuery = m_Queries[m_PendingQueryOffset];
        HRESULT hr = m_Device.GetImmediateContext()->GetData(fenceQuery.query, nullptr, 0, 0);
        if (hr != S_OK)
            break;

        m_Value = fenceQuery.value;
        m_PendingQueryOffset = (m_PendingQueryOffset + 1) % FENCE_QUERY_NUM;
        m_PendingQueryNum--;
    }

    return m_Value;
}
