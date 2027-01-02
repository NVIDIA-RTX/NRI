// © 2021 NVIDIA Corporation

constexpr std::array<DXGI_FORMAT, (size_t)SwapChainFormat::MAX_NUM> g_swapChainFormat = {
    DXGI_FORMAT_R16G16B16A16_FLOAT, // BT709_G10_16BIT
    DXGI_FORMAT_R8G8B8A8_UNORM,     // BT709_G22_8BIT
    DXGI_FORMAT_R10G10B10A2_UNORM,  // BT709_G22_10BIT
    DXGI_FORMAT_R10G10B10A2_UNORM,  // BT2020_G2084_10BIT
};
NRI_VALIDATE_ARRAY(g_swapChainFormat);

constexpr std::array<DXGI_COLOR_SPACE_TYPE, (size_t)SwapChainFormat::MAX_NUM> g_colorSpace = {
    DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709,    // BT709_G10_16BIT
    DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709,    // BT709_G22_8BIT
    DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709,    // BT709_G22_10BIT
    DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020, // BT2020_G2084_10BIT
};
NRI_VALIDATE_ARRAY(g_colorSpace);

static inline uint8_t QueryLatestInterface(IDXGISwapChain* in, ComPtr<IDXGISwapChainBest>& out) {
    static constexpr IID versions[] = {
        __uuidof(IDXGISwapChain4),
        __uuidof(IDXGISwapChain3),
        __uuidof(IDXGISwapChain2),
        __uuidof(IDXGISwapChain1),
        __uuidof(IDXGISwapChain),
    };
    constexpr uint8_t n = (uint8_t)GetCountOf(versions);

    uint8_t i = 0;
    for (; i < n; i++) {
        HRESULT hr = in->QueryInterface(versions[i], (void**)&out);
        if (SUCCEEDED(hr))
            break;
    }

    NRI_CHECK(n > i, "Unexpected");

    return n - i - 1;
}

SwapChainD3D11::~SwapChainD3D11() {
    if (m_FrameLatencyWaitableObject)
        CloseHandle(m_FrameLatencyWaitableObject);

    Destroy<TextureD3D11>(m_Device.GetAllocationCallbacks(), m_Texture);
}

Result SwapChainD3D11::Create(const SwapChainDesc& swapChainDesc) {
    HWND hwnd = (HWND)swapChainDesc.window.windows.hwnd;
    if (!hwnd)
        return Result::INVALID_ARGUMENT;

    // Query DXGIFactory2
    HRESULT hr = m_Device.GetAdapter()->GetParent(IID_PPV_ARGS(&m_DxgiFactory2));
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "IDXGIAdapter::GetParent");

    // Allow tearing?
    bool allowTearing = false;
    if (swapChainDesc.flags & SwapChainBits::ALLOW_TEARING) {
        ComPtr<IDXGIFactory5> dxgiFactory5;
        hr = m_DxgiFactory2->QueryInterface(IID_PPV_ARGS(&dxgiFactory5));
        if (SUCCEEDED(hr)) {
            uint32_t tearingSupport = 0;
            hr = dxgiFactory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearingSupport, sizeof(tearingSupport));
            allowTearing = SUCCEEDED(hr) && tearingSupport;
        }
    }

    DXGI_FORMAT format = g_swapChainFormat[(uint32_t)swapChainDesc.format];
    DXGI_COLOR_SPACE_TYPE colorSpace = g_colorSpace[(uint32_t)swapChainDesc.format];

    DXGI_SWAP_CHAIN_DESC1 desc = {};
    desc.Width = swapChainDesc.width;
    desc.Height = swapChainDesc.height;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = swapChainDesc.textureNum;
    desc.Scaling = swapChainDesc.scaling == Scaling::STRETCH ? DXGI_SCALING_STRETCH : DXGI_SCALING_NONE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

    if (swapChainDesc.flags & SwapChainBits::WAITABLE)
        desc.Flags |= DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    if (allowTearing)
        desc.Flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

    ComPtr<IDXGISwapChainBest> swapChain;
    hr = m_DxgiFactory2->CreateSwapChainForHwnd(m_Device.GetNativeObject(), hwnd, &desc, nullptr, nullptr, (IDXGISwapChain1**)&swapChain);
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "IDXGIFactory2::CreateSwapChainForHwnd");

    m_Version = QueryLatestInterface(swapChain, m_SwapChain);

    hr = m_DxgiFactory2->MakeWindowAssociation(hwnd, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "IDXGIFactory::MakeWindowAssociation");

    // Color space
    if (m_Version >= 3) {
        uint32_t colorSpaceSupport = 0;
        hr = m_SwapChain->CheckColorSpaceSupport(colorSpace, &colorSpaceSupport);

        if (!(colorSpaceSupport & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT))
            hr = E_FAIL;

        if (SUCCEEDED(hr))
            hr = m_SwapChain->SetColorSpace1(colorSpace);

        if (FAILED(hr))
            NRI_REPORT_WARNING(&m_Device, "IDXGISwapChain3::SetColorSpace1() failed!");
    } else
        NRI_REPORT_ERROR(&m_Device, "IDXGISwapChain3::SetColorSpace1() is not supported by the OS!");

    // Background color
    if (m_Version >= 1) {
        DXGI_RGBA color = {0.0f, 0.0f, 0.0f, 1.0f};
        hr = m_SwapChain->SetBackgroundColor(&color);
        if (FAILED(hr))
            NRI_REPORT_WARNING(&m_Device, "IDXGISwapChain1::SetBackgroundColor() failed!");
    }

    // Maximum frame latency
    uint8_t queuedFrameNum = swapChainDesc.queuedFrameNum;
    if ((swapChainDesc.flags & SwapChainBits::WAITABLE) && m_Version >= 2) {
        if (queuedFrameNum == 0)
            queuedFrameNum = 1;

        // https://docs.microsoft.com/en-us/windows/uwp/gaming/reduce-latency-with-dxgi-1-3-swap-chains#step-4-wait-before-rendering-each-frame
        // Set the frame latency before requesting its waitable object
        hr = m_SwapChain->SetMaximumFrameLatency(queuedFrameNum);
        NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "IDXGISwapChain2::SetMaximumFrameLatency");

        m_FrameLatencyWaitableObject = m_SwapChain->GetFrameLatencyWaitableObject();
    } else {
        if (queuedFrameNum == 0)
            queuedFrameNum = 2;

        ComPtr<IDXGIDevice1> dxgiDevice1;
        hr = m_Device->QueryInterface(IID_PPV_ARGS(&dxgiDevice1));
        if (SUCCEEDED(hr))
            dxgiDevice1->SetMaximumFrameLatency(queuedFrameNum);
    }

    Result result = CreateTexture();

    if (result != Result::SUCCESS)
        return result;

    // Finalize
    m_Hwnd = swapChainDesc.window.windows.hwnd;
    m_Flags = swapChainDesc.flags;
    if (!m_Device.GetDesc().features.lowLatency)
        m_Flags &= ~SwapChainBits::ALLOW_LOW_LATENCY;
    if (!allowTearing)
        m_Flags &= ~SwapChainBits::ALLOW_TEARING;
    if (!m_FrameLatencyWaitableObject)
        m_Flags &= ~SwapChainBits::WAITABLE;

    return Result::SUCCESS;
}

Result SwapChainD3D11::Create(const SwapChainD3D11Desc& swapChainDesc) {
    m_Version = QueryLatestInterface(swapChainDesc.dxgiSwapChain, m_SwapChain);

    DXGI_SWAP_CHAIN_DESC desc = {};
    HRESULT hr = m_SwapChain->GetDesc(&desc);
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "IDXGISwapChain::GetDesc");

    Result result = CreateTexture();

    if (result != Result::SUCCESS)
        return result;

    m_Hwnd = desc.OutputWindow;
    m_Flags = swapChainDesc.flags;

    if (!m_Device.GetDesc().features.lowLatency)
        m_Flags &= ~SwapChainBits::ALLOW_LOW_LATENCY;

    if (!desc.Windowed || !(desc.Flags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING))
        m_Flags &= ~SwapChainBits::ALLOW_TEARING;

    if ((m_Flags & SwapChainBits::WAITABLE) && (desc.Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) && m_Version >= 2)
        m_FrameLatencyWaitableObject = m_SwapChain->GetFrameLatencyWaitableObject();

    if (!m_FrameLatencyWaitableObject)
        m_Flags &= ~SwapChainBits::WAITABLE;

    return Result::SUCCESS;
}

NRI_INLINE Result SwapChainD3D11::GetDisplayRefreshInfo(DisplayRefreshInfo& info) const {
#if NRI_ENABLE_AMDAGS
    const auto& amdExt = m_Device.GetAmdExt();
    return QueryDisplayRefreshInfoD3D(m_Device, m_Hwnd, info, m_Device.HasNvExt(), amdExt.context, amdExt.library);
#else
    return QueryDisplayRefreshInfoD3D(m_Device, m_Hwnd, info, m_Device.HasNvExt());
#endif
}

NRI_INLINE Result SwapChainD3D11::AcquireNextTexture(uint32_t& textureIndex) {
    textureIndex = 0; // IMPORTANT: only 1 texture is available in D3D11

    return Result::SUCCESS;
}

NRI_INLINE Result SwapChainD3D11::WaitForPresent(uint64_t presentId) {
    MaybeUnused(presentId);

    if (m_FrameLatencyWaitableObject) {
        uint32_t result = WaitForSingleObjectEx(m_FrameLatencyWaitableObject, NRI_TIMEOUT_PRESENT, TRUE);

        return result == WAIT_OBJECT_0 ? Result::SUCCESS : Result::FAILURE;
    }

    return Result::UNSUPPORTED;
}

NRI_INLINE Result SwapChainD3D11::Present(uint64_t presentId) {
    MaybeUnused(presentId);

#if NRI_ENABLE_NVAPI
    if ((m_Flags & SwapChainBits::ALLOW_LOW_LATENCY) && presentId != 0)
        SetLatencyMarker(presentId, (LatencyMarker)PRESENT_START);
#endif

    bool vsync = (m_Flags & SwapChainBits::VSYNC) != 0;
    bool allowTearing = (m_Flags & SwapChainBits::ALLOW_TEARING) != 0;
    uint32_t flags = (!vsync && allowTearing) ? DXGI_PRESENT_ALLOW_TEARING : 0;
    HRESULT hr = m_SwapChain->Present(vsync ? 1 : 0, flags);
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "IDXGISwapChain::Present");

#if NRI_ENABLE_NVAPI
    if ((m_Flags & SwapChainBits::ALLOW_LOW_LATENCY) && presentId != 0)
        SetLatencyMarker(presentId, (LatencyMarker)PRESENT_END);
#endif

    return Result::SUCCESS;
}

NRI_INLINE Result SwapChainD3D11::SetLatencySleepMode(const LatencySleepMode& latencySleepMode) {
    if (m_Device.HasAntiLag()) {
        m_Device.SetLatencySleepMode(latencySleepMode); // applied in "LatencySleep"

        return Result::SUCCESS;
    }

#if NRI_ENABLE_NVAPI
    NV_SET_SLEEP_MODE_PARAMS params = {NV_SET_SLEEP_MODE_PARAMS_VER};
    params.bLowLatencyMode = latencySleepMode.lowLatencyMode;
    params.bLowLatencyBoost = latencySleepMode.lowLatencyBoost;
    params.minimumIntervalUs = latencySleepMode.minIntervalUs;
    params.bUseMarkersToOptimize = true;

    NvAPI_Status status = NvAPI_D3D_SetSleepMode(m_Device.GetNativeObject(), &params);
    NRI_RETURN_ON_EXT_FAILURE(&m_Device, status == NVAPI_OK, Result::EXT_ERROR, "NvAPI_D3D_SetSleepMode() failed, result = %d", (int32_t)status);

    return Result::SUCCESS;
#else
    MaybeUnused(latencySleepMode);

    return Result::UNSUPPORTED;
#endif
}

NRI_INLINE Result SwapChainD3D11::SetLatencyMarker(uint64_t presentId, LatencyMarker latencyMarker) {
    if (m_Device.HasAntiLag())
        return Result::SUCCESS;

#if NRI_ENABLE_NVAPI
    NV_LATENCY_MARKER_PARAMS params = {NV_LATENCY_MARKER_PARAMS_VER};
    params.frameID = presentId;
    params.markerType = (NV_LATENCY_MARKER_TYPE)latencyMarker;

    NvAPI_Status status = NvAPI_D3D_SetLatencyMarker(m_Device.GetNativeObject(), &params);
    NRI_RETURN_ON_EXT_FAILURE(&m_Device, status == NVAPI_OK, Result::EXT_ERROR, "NvAPI_D3D_SetLatencyMarker() failed, result = %d", (int32_t)status);

    return Result::SUCCESS;
#else
    MaybeUnused(presentId);
    MaybeUnused(latencyMarker);

    return Result::UNSUPPORTED;
#endif
}

NRI_INLINE Result SwapChainD3D11::LatencySleep(uint64_t presentId) {
    MaybeUnused(presentId);

#if NRI_ENABLE_ANTILAG
    if (m_Device.HasAntiLag()) {
        LatencySleepMode latencySleepMode = m_Device.GetLatencySleepMode();

        HRESULT hr = AMD::AntiLag2DX11::Update(&m_Device.GetAntiLag(), latencySleepMode.lowLatencyMode, GetMaxFrameRate(latencySleepMode));
        NRI_RETURN_ON_EXT_FAILURE(&m_Device, hr == S_OK, Result::EXT_ERROR, "AMD::AntiLag2DX11::Update() failed, result = 0x%08X", (uint32_t)hr);

        return Result::SUCCESS;
    }
#endif

#if NRI_ENABLE_NVAPI
    NvAPI_Status status = NvAPI_D3D_Sleep(m_Device.GetNativeObject());
    NRI_RETURN_ON_EXT_FAILURE(&m_Device, status == NVAPI_OK, Result::EXT_ERROR, "NvAPI_D3D_Sleep() failed, result = %d", (int32_t)status);

    return Result::SUCCESS;
#else
    return Result::UNSUPPORTED;
#endif
}

NRI_INLINE Result SwapChainD3D11::GetLatencyReport(LatencyReport& latencyReport) {
    latencyReport = {};

    if (!m_Device.GetDesc().features.latencyReport)
        return Result::UNSUPPORTED;

#if NRI_ENABLE_NVAPI
    NV_LATENCY_RESULT_PARAMS params = {NV_LATENCY_RESULT_PARAMS_VER};
    NvAPI_Status status = NvAPI_D3D_GetLatency(m_Device.GetNativeObject(), &params);

    if (status == NVAPI_OK) {
        const uint32_t i = 63; // the most recent frame
        latencyReport.presentId = params.frameReport[i].frameID;
        latencyReport.inputSampleTimeUs = params.frameReport[i].inputSampleTime;
        latencyReport.simulationStartTimeUs = params.frameReport[i].simStartTime;
        latencyReport.simulationEndTimeUs = params.frameReport[i].simEndTime;
        latencyReport.renderSubmitStartTimeUs = params.frameReport[i].renderSubmitStartTime;
        latencyReport.renderSubmitEndTimeUs = params.frameReport[i].renderSubmitEndTime;
        latencyReport.presentStartTimeUs = params.frameReport[i].presentStartTime;
        latencyReport.presentEndTimeUs = params.frameReport[i].presentEndTime;
        latencyReport.driverStartTimeUs = params.frameReport[i].driverStartTime;
        latencyReport.driverEndTimeUs = params.frameReport[i].driverEndTime;
        latencyReport.osRenderQueueStartTimeUs = params.frameReport[i].osRenderQueueStartTime;
        latencyReport.osRenderQueueEndTimeUs = params.frameReport[i].osRenderQueueEndTime;
        latencyReport.gpuRenderStartTimeUs = params.frameReport[i].gpuRenderStartTime;
        latencyReport.gpuRenderEndTimeUs = params.frameReport[i].gpuRenderEndTime;

        return Result::SUCCESS;
    }

    NRI_REPORT_EXT_ERROR(&m_Device, "NvAPI_D3D_GetLatency() failed, result = %d", (int32_t)status);

    return Result::EXT_ERROR;
#else
    return Result::UNSUPPORTED;
#endif
}

NRI_INLINE Texture* const* SwapChainD3D11::GetTextures(uint32_t& textureNum) const {
    textureNum = 1;

    return (Texture**)&m_Texture;
}

Result SwapChainD3D11::CreateTexture() {
    // D3D11 exposes one logical back buffer, including for flip-model swap chains
    ComPtr<ID3D11Resource> textureNative;
    HRESULT hr = m_SwapChain->GetBuffer(0, IID_PPV_ARGS(&textureNative));
    NRI_RETURN_ON_BAD_HRESULT(&m_Device, hr, "IDXGISwapChain::GetBuffer");

    TextureD3D11Desc textureDesc = {};
    textureDesc.d3d11Resource = textureNative;

    return m_Device.CreateImplementation<TextureD3D11>(m_Texture, textureDesc);
}
