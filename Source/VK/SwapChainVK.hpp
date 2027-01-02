// © 2021 NVIDIA Corporation

constexpr uint32_t PRESENT_MODE_MAX_NUM = 16;
constexpr uint32_t PRESENT_TIMING_QUEUE_SIZE = 64;

static inline int64_t NanosecondsToCpuTicks(int64_t ns, VkTimeDomainKHR cpuTimeDomain) {
#if defined(_WIN32)
    if (cpuTimeDomain == VK_TIME_DOMAIN_QUERY_PERFORMANCE_COUNTER_KHR) {
        LARGE_INTEGER frequency = {};
        QueryPerformanceFrequency(&frequency);

        return (int64_t)((double)ns * (double)frequency.QuadPart / 1e9);
    }
#endif

    MaybeUnused(cpuTimeDomain);

    return ns; // "CLOCK_MONOTONIC" and "CLOCK_MONOTONIC_RAW" count nanoseconds
}

static constexpr VkPresentGravityFlagBitsKHR GetGravity(Gravity gravity) {
    switch (gravity) {
        case Gravity::CENTERED:
            return VK_PRESENT_GRAVITY_CENTERED_BIT_KHR;

        case Gravity::MAX:
            return VK_PRESENT_GRAVITY_MAX_BIT_KHR;

        default:
            return VK_PRESENT_GRAVITY_MIN_BIT_KHR;
    }
}

SwapChainVK::~SwapChainVK() {
    // TODO: use "vkReleaseSwapchainImagesEXT" to release acquired but not presented images?

    for (size_t i = 0; i < m_Textures.size(); i++)
        Destroy(m_Textures[i]);

    Destroy(m_LatencyFence);

    const auto& vk = m_Device.GetDispatchTable();

    if (m_Device.HasAntiLag() && (m_Flags & SwapChainBits::ALLOW_LOW_LATENCY)) {
        VkAntiLagDataAMD antiLagData = {VK_STRUCTURE_TYPE_ANTI_LAG_DATA_AMD}; // the state belongs to the device
        antiLagData.mode = VK_ANTI_LAG_MODE_DRIVER_CONTROL_AMD;

        vk.AntiLagUpdateAMD(m_Device, &antiLagData);
    }

    if (m_Handle && m_OwnsNativeObjects)
        vk.DestroySwapchainKHR(m_Device, m_Handle, m_Device.GetVkAllocationCallbacks());

    if (m_Surface)
        vk.DestroySurfaceKHR(m_Device, m_Surface, m_Device.GetVkAllocationCallbacks());
}

Result SwapChainVK::Create(const SwapChainDesc& swapChainDesc) {
    const auto& vk = m_Device.GetDispatchTable();

    m_Queue = (QueueVK*)swapChainDesc.queue;
    uint32_t familyIndex = m_Queue->GetFamilyIndex();

    { // Create surface
#ifdef VK_USE_PLATFORM_WIN32_KHR
        if (swapChainDesc.window.windows.hwnd) {
            VkWin32SurfaceCreateInfoKHR win32SurfaceInfo = {VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
            win32SurfaceInfo.hwnd = (HWND)swapChainDesc.window.windows.hwnd;
            win32SurfaceInfo.hinstance = (HINSTANCE)GetWindowLongPtrW(win32SurfaceInfo.hwnd, GWLP_HINSTANCE);

            VkResult vkResult = vk.CreateWin32SurfaceKHR(m_Device, &win32SurfaceInfo, m_Device.GetVkAllocationCallbacks(), &m_Surface);
            NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkCreateWin32SurfaceKHR");
        }
#endif
#ifdef VK_USE_PLATFORM_XLIB_KHR
        if (swapChainDesc.window.x11.dpy && swapChainDesc.window.x11.window) {
            VkXlibSurfaceCreateInfoKHR xlibSurfaceInfo = {VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR};
            xlibSurfaceInfo.dpy = (::Display*)swapChainDesc.window.x11.dpy;
            xlibSurfaceInfo.window = (::Window)swapChainDesc.window.x11.window;

            VkResult vkResult = vk.CreateXlibSurfaceKHR(m_Device, &xlibSurfaceInfo, m_Device.GetVkAllocationCallbacks(), &m_Surface);
            NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkCreateXlibSurfaceKHR");
        }
#endif
#ifdef VK_USE_PLATFORM_WAYLAND_KHR
        if (swapChainDesc.window.wayland.display && swapChainDesc.window.wayland.surface) {
            VkWaylandSurfaceCreateInfoKHR waylandSurfaceInfo = {VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR};
            waylandSurfaceInfo.display = (wl_display*)swapChainDesc.window.wayland.display;
            waylandSurfaceInfo.surface = (wl_surface*)swapChainDesc.window.wayland.surface;

            VkResult vkResult = vk.CreateWaylandSurfaceKHR(m_Device, &waylandSurfaceInfo, m_Device.GetVkAllocationCallbacks(), &m_Surface);
            NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkCreateWaylandSurfaceKHR");
        }
#endif
#ifdef VK_USE_PLATFORM_METAL_EXT
        if (swapChainDesc.window.metal.caMetalLayer) {
            VkMetalSurfaceCreateInfoEXT metalSurfaceCreateInfo = {VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT};
            metalSurfaceCreateInfo.pLayer = (CAMetalLayer*)swapChainDesc.window.metal.caMetalLayer;

            VkResult vkResult = vk.CreateMetalSurfaceEXT(m_Device, &metalSurfaceCreateInfo, m_Device.GetVkAllocationCallbacks(), &m_Surface);
            NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkCreateMetalSurfaceEXT");
        }
#endif
#ifdef VK_USE_PLATFORM_ANDROID_KHR
        {
            VkAndroidSurfaceCreateInfoKHR androidSurfaceInfo = {VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
            androidSurfaceInfo.window = (ANativeWindow*)swapChainDesc.window.android.nativeWindow;

            VkResult vkResult = vk.CreateAndroidSurfaceKHR(m_Device, &androidSurfaceInfo, m_Device.GetVkAllocationCallbacks(), &m_Surface);
            NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkCreateAndroidSurfaceKHR");
        }
#endif
        VkBool32 supported = VK_FALSE;
        VkResult vkResult = vk.GetPhysicalDeviceSurfaceSupportKHR(m_Device, familyIndex, m_Surface, &supported);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "GetPhysicalDeviceSurfaceSupportKHR");

        NRI_RETURN_ON_FAILURE(&m_Device, supported, Result::FAILURE, "Surface is not supported");
    }

    // Low latency
    std::array<VkPresentModeKHR, PRESENT_MODE_MAX_NUM> lowLatencyPresentModes = {};

    VkLatencySurfaceCapabilitiesNV latencySurfaceCaps = {VK_STRUCTURE_TYPE_LATENCY_SURFACE_CAPABILITIES_NV};
    latencySurfaceCaps.presentModeCount = (uint32_t)lowLatencyPresentModes.size();
    latencySurfaceCaps.pPresentModes = lowLatencyPresentModes.data();

    bool allowPresentId = m_Device.m_IsSupported.presentId2;
    bool allowWaitable = m_Device.GetDesc().features.waitableSwapChain && (swapChainDesc.flags & SwapChainBits::WAITABLE);
    bool allowAntiLag = m_Device.HasAntiLag() && (swapChainDesc.flags & SwapChainBits::ALLOW_LOW_LATENCY);
    bool allowLowLatency = m_Device.GetDesc().features.lowLatency && !allowAntiLag && (swapChainDesc.flags & SwapChainBits::ALLOW_LOW_LATENCY);

    if (allowPresentId) {
        VkPhysicalDeviceSurfaceInfo2KHR surfaceInfo = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SURFACE_INFO_2_KHR};
        surfaceInfo.surface = m_Surface;

        VkSurfaceCapabilities2KHR surfaceCaps2 = {VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_2_KHR};

        VkSurfaceCapabilitiesPresentId2KHR presentIdSurfaceCaps = {VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_PRESENT_ID_2_KHR};
        VkSurfaceCapabilitiesPresentWait2KHR presentWaitSurfaceCaps = {VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_PRESENT_WAIT_2_KHR};

        PNEXTCHAIN_DECLARE(surfaceCaps2.pNext);
        PNEXTCHAIN_APPEND_STRUCT(presentIdSurfaceCaps);

        if (allowWaitable)
            PNEXTCHAIN_APPEND_STRUCT(presentWaitSurfaceCaps);

        if (allowLowLatency)
            PNEXTCHAIN_APPEND_STRUCT(latencySurfaceCaps);

        VkResult vkResult = vk.GetPhysicalDeviceSurfaceCapabilities2KHR(m_Device, &surfaceInfo, &surfaceCaps2);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkGetPhysicalDeviceSurfaceCapabilities2KHR");

        allowPresentId = presentIdSurfaceCaps.presentId2Supported != 0;
        allowWaitable = allowWaitable && allowPresentId && presentWaitSurfaceCaps.presentWait2Supported != 0;
        allowLowLatency = allowLowLatency && allowPresentId;
    }

    // Surface format
    VkSurfaceFormat2KHR surfaceFormat = {VK_STRUCTURE_TYPE_SURFACE_FORMAT_2_KHR};
    {
        VkPhysicalDeviceSurfaceInfo2KHR surfaceInfo = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SURFACE_INFO_2_KHR};
        surfaceInfo.surface = m_Surface;

        uint32_t formatNum = 0;
        VkResult vkResult = vk.GetPhysicalDeviceSurfaceFormats2KHR(m_Device, &surfaceInfo, &formatNum, nullptr);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkGetPhysicalDeviceSurfaceFormats2KHR");

        Scratch<VkSurfaceFormat2KHR> surfaceFormats = NRI_ALLOCATE_SCRATCH(m_Device, VkSurfaceFormat2KHR, formatNum);
        for (uint32_t i = 0; i < formatNum; i++)
            surfaceFormats[i] = {VK_STRUCTURE_TYPE_SURFACE_FORMAT_2_KHR};

        vkResult = vk.GetPhysicalDeviceSurfaceFormats2KHR(m_Device, &surfaceInfo, &formatNum, surfaceFormats);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkGetPhysicalDeviceSurfaceFormats2KHR");

        auto priority_BT709_G22_16BIT = [](const VkSurfaceFormat2KHR& s) -> uint32_t {
            if (s.surfaceFormat.format != VK_FORMAT_R16G16B16A16_SFLOAT)
                return 0;

            // Only scRGB (extended range, linear)
            return s.surfaceFormat.colorSpace == VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT ? 1 : 0;
        };

        auto priority_BT709_G22_8BIT = [](const VkSurfaceFormat2KHR& s) -> uint32_t {
            // https://registry.khronos.org/vulkan/specs/1.3-extensions/man/html/vkGetPhysicalDeviceSurfaceFormatsKHR.html
            // Every sRGB format has a matching UNORM format
            uint32_t priority = 0;
            if (s.surfaceFormat.format == VK_FORMAT_R8G8B8A8_UNORM)
                priority = 4;
            else if (s.surfaceFormat.format == VK_FORMAT_B8G8R8A8_UNORM)
                priority = 3;
            else if (s.surfaceFormat.format == VK_FORMAT_R8G8B8A8_SRGB)
                priority = 2;
            else if (s.surfaceFormat.format == VK_FORMAT_B8G8R8A8_SRGB)
                priority = 1;
            else
                return 0;

            priority += s.surfaceFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR ? 10 : 0;

            return priority;
        };

        auto priority_BT709_G22_10BIT = [](const VkSurfaceFormat2KHR& s) -> uint32_t {
            uint32_t priority = 0;
            if (s.surfaceFormat.format == VK_FORMAT_A2B10G10R10_UNORM_PACK32)
                priority = 1;
            else
                return 0;

            priority += s.surfaceFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR ? 10 : 0;

            return priority;
        };

        auto priority_BT2020_G2084_10BIT = [](const VkSurfaceFormat2KHR& s) -> uint32_t {
            if (s.surfaceFormat.format != VK_FORMAT_A2B10G10R10_UNORM_PACK32)
                return 0;

            // Only HDR10 (BT.2020 primaries, PQ)
            return s.surfaceFormat.colorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT ? 1 : 0;
        };

        switch (swapChainDesc.format) {
            case SwapChainFormat::BT709_G10_16BIT:
                std::sort(surfaceFormats + 0, surfaceFormats + formatNum, [&](VkSurfaceFormat2KHR& a1, VkSurfaceFormat2KHR& b1) {
                    return priority_BT709_G22_16BIT(a1) > priority_BT709_G22_16BIT(b1);
                });

                break;
            case SwapChainFormat::BT709_G22_8BIT:
                std::sort(surfaceFormats + 0, surfaceFormats + formatNum, [&](VkSurfaceFormat2KHR& a1, VkSurfaceFormat2KHR& b1) {
                    return priority_BT709_G22_8BIT(a1) > priority_BT709_G22_8BIT(b1);
                });

                break;
            case SwapChainFormat::BT709_G22_10BIT:
                std::sort(surfaceFormats + 0, surfaceFormats + formatNum, [&](VkSurfaceFormat2KHR& a1, VkSurfaceFormat2KHR& b1) {
                    return priority_BT709_G22_10BIT(a1) > priority_BT709_G22_10BIT(b1);
                });

                break;
            case SwapChainFormat::BT2020_G2084_10BIT:
                std::sort(surfaceFormats + 0, surfaceFormats + formatNum, [&](VkSurfaceFormat2KHR& a1, VkSurfaceFormat2KHR& b1) {
                    return priority_BT2020_G2084_10BIT(a1) > priority_BT2020_G2084_10BIT(b1);
                });

                break;
            default:
                NRI_CHECK(false, "Unexpected 'swapChainDesc.format'");
                break;
        }

        // HDR formats don't fall back to another color space: the content would be shown wrong, and the texture format wouldn't tell
        uint32_t priority = 1;
        if (swapChainDesc.format == SwapChainFormat::BT709_G10_16BIT)
            priority = formatNum ? priority_BT709_G22_16BIT(surfaceFormats[0]) : 0;
        else if (swapChainDesc.format == SwapChainFormat::BT2020_G2084_10BIT)
            priority = formatNum ? priority_BT2020_G2084_10BIT(surfaceFormats[0]) : 0;

        if (priority == 0) {
            NRI_REPORT_WARNING(&m_Device, "The surface has no format in the color space of 'swapChainDesc.format=%u'", (uint32_t)swapChainDesc.format);
            return Result::UNSUPPORTED;
        }

        surfaceFormat = surfaceFormats[0];
    }

    /* Present modes:
        Capped frame rate            Vsync  Comments
            FIFO                       Y       Classic VSYNC, always supported
            FIFO_RELAXED              Y/N      FIFO with fallback to IMMEDIATE if framerate < monitor refresh rate

        Uncapped frame rate          Vsync  Comments
            IMMEDIATE                  N       Classic tearing, most likely supported
            MAILBOX                    Y       No tearing, but almost uncapped FPS
            FIFO_LATEST_READY          Y       Similar to MAILBOX, but offers lower latency
    */
    VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR; // the only one 100% supported (see spec)
    {
        uint32_t surfacePresentModeNum = PRESENT_MODE_MAX_NUM;
        std::array<VkPresentModeKHR, PRESENT_MODE_MAX_NUM> surfacePresentModes = {};
        VkResult vkResult = vk.GetPhysicalDeviceSurfacePresentModesKHR(m_Device, m_Surface, &surfacePresentModeNum, surfacePresentModes.data());
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkGetPhysicalDeviceSurfacePresentModesKHR");

        // "LATEST_READY" with "VSYNC": queued like "FIFO", but the newest ready image is taken at vblank
        bool latestReady = (swapChainDesc.flags & SwapChainBits::LATEST_READY) && m_Device.m_IsSupported.fifoLatestReady;
        VkPresentModeKHR cappedMode = (swapChainDesc.flags & SwapChainBits::ALLOW_TEARING) ? VK_PRESENT_MODE_FIFO_RELAXED_KHR : VK_PRESENT_MODE_FIFO_KHR;

        const VkPresentModeKHR cappedModes[] = {
            latestReady ? VK_PRESENT_MODE_FIFO_LATEST_READY_EXT : cappedMode,
            cappedMode,
            VK_PRESENT_MODE_FIFO_KHR, // guaranteed to be supported
        };

        const VkPresentModeKHR uncappedModes[] = {
            (swapChainDesc.flags & SwapChainBits::ALLOW_TEARING) ? VK_PRESENT_MODE_IMMEDIATE_KHR : VK_PRESENT_MODE_MAILBOX_KHR,
            (swapChainDesc.flags & SwapChainBits::ALLOW_TEARING) ? VK_PRESENT_MODE_IMMEDIATE_KHR : (m_Device.m_IsSupported.fifoLatestReady ? VK_PRESENT_MODE_FIFO_LATEST_READY_EXT : VK_PRESENT_MODE_FIFO_KHR),
            VK_PRESENT_MODE_FIFO_KHR, // guaranteed to be supported
        };

        const VkPresentModeKHR* wantedModes = uncappedModes;
        uint32_t wantedModeNum = GetCountOf(uncappedModes);

        if (swapChainDesc.flags & SwapChainBits::VSYNC) {
            wantedModes = cappedModes;
            wantedModeNum = GetCountOf(cappedModes);
        }

        const VkPresentModeKHR* availableModes = surfacePresentModes.data();
        uint32_t availableModeNum = surfacePresentModeNum;
        if (allowLowLatency) {
            availableModes = lowLatencyPresentModes.data();
            availableModeNum = latencySurfaceCaps.presentModeCount;
        }

        bool isFound = false;
        for (uint32_t j = 0; j < wantedModeNum && !isFound; j++) {
            for (uint32_t i = 0; i < availableModeNum && !isFound; i++) {
                if (wantedModes[j] == availableModes[i]) {
                    presentMode = wantedModes[j];
                    isFound = true;
                }
            }
        }
    }

    // Scaling mode and caps
    VkExtent2D swapChainExtent = {};
    bool isScalingSupported = false;
    bool allowPresentTiming = allowPresentId && m_Device.GetDesc().features.presentTiming && (swapChainDesc.flags & SwapChainBits::PRESENT_TIMING);
    uint32_t textureNum = swapChainDesc.textureNum;
    VkSurfaceTransformFlagBitsKHR preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    VkCompositeAlphaFlagBitsKHR compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    VkImageUsageFlags swapchainImageUsageFlags = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    {
        VkPhysicalDeviceSurfaceInfo2KHR surfaceInfo = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SURFACE_INFO_2_KHR};
        surfaceInfo.surface = m_Surface;

        VkSurfacePresentModeKHR surfacePresentMode = {VK_STRUCTURE_TYPE_SURFACE_PRESENT_MODE_KHR};
        surfacePresentMode.presentMode = presentMode;

        VkSurfaceCapabilities2KHR surfaceCaps2 = {VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_2_KHR};

        VkSurfacePresentScalingCapabilitiesKHR surfacePresentScalingCaps = {VK_STRUCTURE_TYPE_SURFACE_PRESENT_SCALING_CAPABILITIES_KHR};

        VkPresentTimingSurfaceCapabilitiesEXT presentTimingSurfaceCaps = {VK_STRUCTURE_TYPE_PRESENT_TIMING_SURFACE_CAPABILITIES_EXT};

        PNEXTCHAIN_DECLARE(surfaceCaps2.pNext);

        if (m_Device.m_IsSupported.swapChainMaintenance1)
            PNEXTCHAIN_APPEND_STRUCT(surfacePresentScalingCaps);

        if (allowPresentTiming)
            PNEXTCHAIN_APPEND_STRUCT(presentTimingSurfaceCaps);

        PNEXTCHAIN_SET(surfaceInfo.pNext);

        if (m_Device.m_IsSupported.swapChainMaintenance1)
            PNEXTCHAIN_APPEND_STRUCT(surfacePresentMode);

        VkResult vkResult = vk.GetPhysicalDeviceSurfaceCapabilities2KHR(m_Device, &surfaceInfo, &surfaceCaps2);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkGetPhysicalDeviceSurfaceCapabilities2KHR");

        if (!presentTimingSurfaceCaps.presentTimingSupported || !(presentTimingSurfaceCaps.presentStageQueries & VK_PRESENT_STAGE_IMAGE_FIRST_PIXEL_OUT_BIT_EXT))
            allowPresentTiming = false;

        // TODO: that's the minimal check to detect scaling support
        if (surfacePresentScalingCaps.supportedPresentScaling != 0
            && surfacePresentScalingCaps.supportedPresentGravityX != 0
            && surfacePresentScalingCaps.supportedPresentGravityY != 0)
            isScalingSupported = true;

        // Caps
        const VkSurfaceCapabilitiesKHR& surfaceCaps = surfaceCaps2.surfaceCapabilities;
        VkExtent2D desiredExtent = {swapChainDesc.width, swapChainDesc.height};
        if (isScalingSupported) {
            swapChainExtent.width = std::max(surfacePresentScalingCaps.minScaledImageExtent.width, std::min(surfacePresentScalingCaps.maxScaledImageExtent.width, desiredExtent.width));
            swapChainExtent.height = std::max(surfacePresentScalingCaps.minScaledImageExtent.height, std::min(surfacePresentScalingCaps.maxScaledImageExtent.height, desiredExtent.height));
        } else if (surfaceCaps.currentExtent.width != UINT32_MAX) {
            swapChainExtent = surfaceCaps.currentExtent;
        } else {
            swapChainExtent.width = std::max(surfaceCaps.minImageExtent.width, std::min(surfaceCaps.maxImageExtent.width, desiredExtent.width));
            swapChainExtent.height = std::max(surfaceCaps.minImageExtent.height, std::min(surfaceCaps.maxImageExtent.height, desiredExtent.height));
        }

        // A minimized surface may have no drawable extent
        if (swapChainExtent.width == 0 || swapChainExtent.height == 0)
            return Result::NOT_READY;

        // Silently clamp "textureNum" to the supported range
        if (textureNum < surfaceCaps.minImageCount)
            textureNum = surfaceCaps.minImageCount;
        if (surfaceCaps.maxImageCount && textureNum > surfaceCaps.maxImageCount) // 0 - unlimited (see spec)
            textureNum = surfaceCaps.maxImageCount;

        if (textureNum != swapChainDesc.textureNum)
            NRI_REPORT_WARNING(&m_Device, "'swapChainDesc.textureNum=%u' clamped to %u", swapChainDesc.textureNum, textureNum);

        if (!(surfaceCaps.supportedTransforms & preTransform))
            preTransform = surfaceCaps.currentTransform;

        if (!(surfaceCaps.supportedCompositeAlpha & compositeAlpha)) {
            if (surfaceCaps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR)
                compositeAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
            else if (surfaceCaps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR)
                compositeAlpha = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
            else
                compositeAlpha = VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR;
        }

        // VK guarantees only COLOR_ATTACHMENT usage for swap chain images; transfer usages are optional
        swapchainImageUsageFlags |= surfaceCaps.supportedUsageFlags & (VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    }

    { // Swap chain
        VkSwapchainCreateInfoKHR swapchainInfo = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        swapchainInfo.flags = 0;
        swapchainInfo.surface = m_Surface;
        swapchainInfo.minImageCount = textureNum;
        swapchainInfo.imageFormat = surfaceFormat.surfaceFormat.format;
        swapchainInfo.imageColorSpace = surfaceFormat.surfaceFormat.colorSpace;
        swapchainInfo.imageExtent = {swapChainExtent.width, swapChainExtent.height};
        swapchainInfo.imageArrayLayers = 1;
        swapchainInfo.imageUsage = swapchainImageUsageFlags;
        swapchainInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        swapchainInfo.queueFamilyIndexCount = 1;
        swapchainInfo.pQueueFamilyIndices = &familyIndex;
        swapchainInfo.preTransform = preTransform;
        swapchainInfo.compositeAlpha = compositeAlpha;
        swapchainInfo.presentMode = presentMode;
        PNEXTCHAIN_DECLARE(swapchainInfo.pNext);

        VkSwapchainPresentScalingCreateInfoKHR scalingInfo = {VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_SCALING_CREATE_INFO_KHR};
        if (isScalingSupported) {
            scalingInfo.scalingBehavior = swapChainDesc.scaling == Scaling::STRETCH ? VK_PRESENT_SCALING_STRETCH_BIT_KHR : VK_PRESENT_SCALING_ONE_TO_ONE_BIT_KHR;
            scalingInfo.presentGravityX = GetGravity(swapChainDesc.gravityX);
            scalingInfo.presentGravityY = GetGravity(swapChainDesc.gravityY);
            PNEXTCHAIN_APPEND_STRUCT(scalingInfo);
        }

        // Mutable formats
        VkFormat mutableFormats[2];
        uint32_t mutableFormatNum = 0;
        mutableFormats[mutableFormatNum++] = surfaceFormat.surfaceFormat.format;
        switch (surfaceFormat.surfaceFormat.format) {
            case VK_FORMAT_R8G8B8A8_UNORM:
                mutableFormats[mutableFormatNum++] = VK_FORMAT_R8G8B8A8_SRGB;
                break;
            case VK_FORMAT_R8G8B8A8_SRGB:
                mutableFormats[mutableFormatNum++] = VK_FORMAT_R8G8B8A8_UNORM;
                break;
            case VK_FORMAT_B8G8R8A8_UNORM:
                mutableFormats[mutableFormatNum++] = VK_FORMAT_B8G8R8A8_SRGB;
                break;
            case VK_FORMAT_B8G8R8A8_SRGB:
                mutableFormats[mutableFormatNum++] = VK_FORMAT_B8G8R8A8_UNORM;
                break;
            default:
                break;
        }

        VkImageFormatListCreateInfo imageFormatListCreateInfo = {VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO};
        imageFormatListCreateInfo.pViewFormats = mutableFormats;
        imageFormatListCreateInfo.viewFormatCount = mutableFormatNum;

        if (m_Device.m_IsSupported.swapChainMutableFormat) {
            swapchainInfo.flags |= VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR;
            PNEXTCHAIN_APPEND_STRUCT(imageFormatListCreateInfo);
        }

        if (allowPresentId)
            swapchainInfo.flags |= VK_SWAPCHAIN_CREATE_PRESENT_ID_2_BIT_KHR;

        if (allowWaitable)
            swapchainInfo.flags |= VK_SWAPCHAIN_CREATE_PRESENT_WAIT_2_BIT_KHR;

        if (allowPresentTiming)
            swapchainInfo.flags |= VK_SWAPCHAIN_CREATE_PRESENT_TIMING_BIT_EXT;

        // Low latency mode
        VkSwapchainLatencyCreateInfoNV latencyCreateInfo = {VK_STRUCTURE_TYPE_SWAPCHAIN_LATENCY_CREATE_INFO_NV};
        latencyCreateInfo.latencyModeEnable = allowLowLatency;

        if (allowLowLatency)
            PNEXTCHAIN_APPEND_STRUCT(latencyCreateInfo);

        // Create
        VkResult vkResult = vk.CreateSwapchainKHR(m_Device, &swapchainInfo, m_Device.GetVkAllocationCallbacks(), &m_Handle);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkCreateSwapchainKHR");
    }

#ifndef _WIN32
    // HDR metadata
    bool isHdr = swapChainDesc.format == SwapChainFormat::BT709_G10_16BIT || swapChainDesc.format == SwapChainFormat::BT2020_G2084_10BIT;
    if (isHdr && swapChainDesc.hdrMetadata && vk.SetHdrMetadataEXT) {
        const HdrMetadata& hdrMetadata = *swapChainDesc.hdrMetadata;

        VkHdrMetadataEXT metadata = {VK_STRUCTURE_TYPE_HDR_METADATA_EXT};
        metadata.displayPrimaryRed = {hdrMetadata.redPrimary.x, hdrMetadata.redPrimary.y};
        metadata.displayPrimaryGreen = {hdrMetadata.greenPrimary.x, hdrMetadata.greenPrimary.y};
        metadata.displayPrimaryBlue = {hdrMetadata.bluePrimary.x, hdrMetadata.bluePrimary.y};
        metadata.whitePoint = {hdrMetadata.whitePoint.x, hdrMetadata.whitePoint.y};
        metadata.maxLuminance = hdrMetadata.maxLuminance;
        metadata.minLuminance = hdrMetadata.minLuminance;
        metadata.maxContentLightLevel = hdrMetadata.maxContentLightLevel;
        metadata.maxFrameAverageLightLevel = hdrMetadata.maxFrameAverageLightLevel;

        vk.SetHdrMetadataEXT(m_Device, 1, &m_Handle, &metadata);
    }
#endif

    // Textures
    Result result = CreateTextures(surfaceFormat.surfaceFormat.format, swapchainImageUsageFlags, (Dim_t)swapChainExtent.width, (Dim_t)swapChainExtent.height, 1);

    if (result != Result::SUCCESS)
        return result;

    if (allowPresentTiming) {
        VkResult vkResult = vk.SetSwapchainPresentTimingQueueSizeEXT(m_Device, m_Handle, PRESENT_TIMING_QUEUE_SIZE);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkSetSwapchainPresentTimingQueueSizeEXT");

        result = UpdatePresentTimingDomain();

        if (result != Result::SUCCESS)
            return result;
    }

    // Latency fence
    if (allowLowLatency) {
        FenceDesc fenceDesc = {};
        result = m_Device.CreateImplementation<FenceVK>(m_LatencyFence, fenceDesc);

        if (result != Result::SUCCESS)
            return result;
    }

    // Finalize
    m_Window = swapChainDesc.window;
    m_Flags = swapChainDesc.flags;
    m_IsPresentIdEnabled = allowPresentId;

    if (!allowLowLatency && !allowAntiLag)
        m_Flags &= ~SwapChainBits::ALLOW_LOW_LATENCY;
    if (!allowWaitable)
        m_Flags &= ~SwapChainBits::WAITABLE;

    if (presentMode != VK_PRESENT_MODE_FIFO_LATEST_READY_EXT)
        m_Flags &= ~SwapChainBits::LATEST_READY;
    if (!allowPresentTiming)
        m_Flags &= ~SwapChainBits::PRESENT_TIMING;

    return Result::SUCCESS;
}

Result SwapChainVK::Create(const SwapChainVKDesc& swapChainVKDesc) {
    m_OwnsNativeObjects = false;
    m_Handle = (VkSwapchainKHR)swapChainVKDesc.vkSwapChain;
    m_Queue = (QueueVK*)swapChainVKDesc.queue;
    m_Window.windows = swapChainVKDesc.window;
    m_Flags = swapChainVKDesc.flags;
    m_Flags &= ~SwapChainBits::PRESENT_TIMING; // preserve the caller's timing queue and clock selection

    if (!m_Device.GetDesc().features.waitableSwapChain)
        m_Flags &= ~SwapChainBits::WAITABLE;

    if (!m_Device.GetDesc().features.lowLatency)
        m_Flags &= ~SwapChainBits::ALLOW_LOW_LATENCY;

    // These flags require the creator to opt the native swap chain into present IDs
    bool allowLowLatency = (m_Flags & SwapChainBits::ALLOW_LOW_LATENCY) && !m_Device.HasAntiLag();
    m_IsPresentIdEnabled = (m_Flags & SwapChainBits::WAITABLE) || allowLowLatency;

    Result result = CreateTextures((VkFormat)swapChainVKDesc.vkFormat, swapChainVKDesc.vkImageUsageFlags, swapChainVKDesc.width, swapChainVKDesc.height, swapChainVKDesc.layerNum);

    if (result != Result::SUCCESS)
        return result;

    if (allowLowLatency) {
        FenceDesc fenceDesc = {};
        result = m_Device.CreateImplementation<FenceVK>(m_LatencyFence, fenceDesc);

        if (result != Result::SUCCESS)
            return result;
    }

    return Result::SUCCESS;
}

NRI_INLINE void SwapChainVK::SetDebugName(const char* name) {
    if (m_Surface)
        m_Device.SetDebugNameToTrivialObject(VK_OBJECT_TYPE_SURFACE_KHR, (uint64_t)m_Surface, name);

    m_Device.SetDebugNameToTrivialObject(VK_OBJECT_TYPE_SWAPCHAIN_KHR, (uint64_t)m_Handle, name);
}

NRI_INLINE Result SwapChainVK::AcquireNextTexture(FenceVK& acquireSemaphore, uint32_t& textureIndex) {
    ExclusiveScope lock(m_Queue->GetLock());

    // Acquire next image (signal)
    VkAcquireNextImageInfoKHR acquireInfo = {VK_STRUCTURE_TYPE_ACQUIRE_NEXT_IMAGE_INFO_KHR};
    acquireInfo.swapchain = m_Handle;
    acquireInfo.timeout = MsToNs(NRI_TIMEOUT_PRESENT);
    acquireInfo.semaphore = acquireSemaphore;
    acquireInfo.deviceMask = NODE_MASK;

    const auto& vk = m_Device.GetDispatchTable();
    VkResult vkResult = vk.AcquireNextImage2KHR(m_Device, &acquireInfo, &m_TextureIndex);
    if (vkResult == VK_ERROR_OUT_OF_DATE_KHR)
        return Result::OUT_OF_DATE;

    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "AcquireNextImage2KHR");

    textureIndex = m_TextureIndex;

    return Result::SUCCESS;
}

NRI_INLINE Result SwapChainVK::WaitForPresent(uint64_t presentId) {
    if (!(m_Flags & SwapChainBits::WAITABLE) || presentId == 0)
        return Result::UNSUPPORTED;

    VkPresentWait2InfoKHR waitInfo = {VK_STRUCTURE_TYPE_PRESENT_WAIT_2_INFO_KHR};
    waitInfo.presentId = presentId;
    waitInfo.timeout = MsToNs(NRI_TIMEOUT_PRESENT);

    const auto& vk = m_Device.GetDispatchTable();
    VkResult vkResult = vk.WaitForPresent2KHR(m_Device, m_Handle, &waitInfo);

    if (vkResult == VK_ERROR_OUT_OF_DATE_KHR)
        return Result::OUT_OF_DATE;

    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkWaitForPresent2KHR");

    return Result::SUCCESS;
}

NRI_INLINE Result SwapChainVK::Present(FenceVK& releaseSemaphore, uint64_t presentIdValue) {
    ExclusiveScope lock(m_Queue->GetLock());

    // Present (wait)
    VkSemaphore vkReleaseSemaphore = releaseSemaphore;

    VkPresentInfoKHR presentInfo = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = &vkReleaseSemaphore;
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = &m_Handle;
    presentInfo.pImageIndices = &m_TextureIndex;

    PNEXTCHAIN_DECLARE(presentInfo.pNext);

    // Waits and latency still need IDs when the timing queue is full
    VkPresentId2KHR presentId = {VK_STRUCTURE_TYPE_PRESENT_ID_2_KHR};
    presentId.swapchainCount = 1;
    presentId.pPresentIds = &presentIdValue;

    if (m_IsPresentIdEnabled && presentIdValue != 0)
        PNEXTCHAIN_APPEND_STRUCT(presentId);

    VkPresentTimingInfoEXT presentTimingInfo = {VK_STRUCTURE_TYPE_PRESENT_TIMING_INFO_EXT};
    presentTimingInfo.timeDomainId = m_PresentTimingDomainId;
    presentTimingInfo.presentStageQueries = VK_PRESENT_STAGE_IMAGE_FIRST_PIXEL_OUT_BIT_EXT;

    VkPresentTimingsInfoEXT presentTimingsInfo = {VK_STRUCTURE_TYPE_PRESENT_TIMINGS_INFO_EXT};
    presentTimingsInfo.swapchainCount = 1;
    presentTimingsInfo.pTimingInfos = &presentTimingInfo;

    bool isTimed = (m_Flags & SwapChainBits::PRESENT_TIMING) && presentIdValue != 0 && m_PresentTimingPendingNum < PRESENT_TIMING_QUEUE_SIZE;

    if (isTimed)
        PNEXTCHAIN_APPEND_STRUCT(presentTimingsInfo);

    if ((m_Flags & SwapChainBits::ALLOW_LOW_LATENCY) && presentIdValue != 0) {
        if (m_Device.HasAntiLag())
            UpdateAntiLag(VK_ANTI_LAG_STAGE_PRESENT_AMD, presentIdValue);
        else
            SetLatencyMarker(presentIdValue, (LatencyMarker)VK_LATENCY_MARKER_PRESENT_START_NV);
    }

    const auto& vk = m_Device.GetDispatchTable();
    VkResult vkResult = vk.QueuePresentKHR(*m_Queue, &presentInfo);

    if ((m_Flags & SwapChainBits::ALLOW_LOW_LATENCY) && presentIdValue != 0)
        SetLatencyMarker(presentIdValue, (LatencyMarker)VK_LATENCY_MARKER_PRESENT_END_NV);

    if (isTimed && vkResult >= 0)
        m_PresentTimingPendingNum++;

    if (vkResult == VK_ERROR_OUT_OF_DATE_KHR)
        return Result::OUT_OF_DATE;

    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "QueuePresentKHR");

    return Result::SUCCESS;
}

NRI_INLINE Result SwapChainVK::GetPresentTimings(PresentTiming* presentTimings, uint32_t& presentTimingNum) {
    if (!(m_Flags & SwapChainBits::PRESENT_TIMING)) {
        presentTimingNum = 0;

        return Result::UNSUPPORTED;
    }

    if (presentTimingNum == 0)
        return Result::SUCCESS;

    presentTimingNum = std::min(presentTimingNum, PRESENT_TIMING_QUEUE_SIZE);

    ExclusiveScope lock(m_Queue->GetLock());

    Scratch<VkPresentStageTimeEXT> stageTimes = NRI_ALLOCATE_SCRATCH(m_Device, VkPresentStageTimeEXT, presentTimingNum);
    Scratch<VkPastPresentationTimingEXT> pastTimings = NRI_ALLOCATE_SCRATCH(m_Device, VkPastPresentationTimingEXT, presentTimingNum);

    for (uint32_t i = 0; i < presentTimingNum; i++) {
        stageTimes[i] = {};
        pastTimings[i] = {VK_STRUCTURE_TYPE_PAST_PRESENTATION_TIMING_EXT};
        pastTimings[i].presentStageCount = 1;
        pastTimings[i].pPresentStages = &stageTimes[i];
    }

    VkPastPresentationTimingInfoEXT pastTimingInfo = {VK_STRUCTURE_TYPE_PAST_PRESENTATION_TIMING_INFO_EXT};
    pastTimingInfo.swapchain = m_Handle;

    VkPastPresentationTimingPropertiesEXT pastTimingProps = {VK_STRUCTURE_TYPE_PAST_PRESENTATION_TIMING_PROPERTIES_EXT};
    pastTimingProps.presentationTimingCount = presentTimingNum;
    pastTimingProps.pPresentationTimings = pastTimings;

    const auto& vk = m_Device.GetDispatchTable();
    VkResult vkResult = vk.GetPastPresentationTimingEXT(m_Device, &pastTimingInfo, &pastTimingProps);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkGetPastPresentationTimingEXT"); // "VK_INCOMPLETE": more are available

    presentTimingNum = pastTimingProps.presentationTimingCount;
    m_PresentTimingPendingNum -= std::min(m_PresentTimingPendingNum, presentTimingNum);

    if (presentTimingNum == 0)
        return Result::SUCCESS;

    VkSwapchainTimingPropertiesEXT timingProps = {VK_STRUCTURE_TYPE_SWAPCHAIN_TIMING_PROPERTIES_EXT};
    vkResult = vk.GetSwapchainTimingPropertiesEXT(m_Device, m_Handle, &timingProps, nullptr);

    // Refresh properties may be temporarily unavailable; preserve the collected presentation timings
    if (vkResult == VK_NOT_READY)
        timingProps = {VK_STRUCTURE_TYPE_SWAPCHAIN_TIMING_PROPERTIES_EXT};
    else {
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkGetSwapchainTimingPropertiesEXT");
    }

    if (pastTimingProps.timeDomainsCounter != m_PresentTimingDomainsCounter) {
        Result result = UpdatePresentTimingDomain();
        if (result != Result::SUCCESS)
            return result;
    }

    // Stage-local timestamps need a simultaneous CPU sample
    VkSwapchainCalibratedTimestampInfoEXT swapchainTimestampInfo = {VK_STRUCTURE_TYPE_SWAPCHAIN_CALIBRATED_TIMESTAMP_INFO_EXT};
    swapchainTimestampInfo.swapchain = m_Handle;
    swapchainTimestampInfo.presentStage = VK_PRESENT_STAGE_IMAGE_FIRST_PIXEL_OUT_BIT_EXT;

    VkCalibratedTimestampInfoKHR timestampInfos[2] = {};
    timestampInfos[0].sType = VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_KHR;
    timestampInfos[0].pNext = &swapchainTimestampInfo;
    timestampInfos[0].timeDomain = VK_TIME_DOMAIN_PRESENT_STAGE_LOCAL_EXT;
    timestampInfos[1].sType = VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_KHR;
    timestampInfos[1].timeDomain = m_Device.GetCalibratedTimestampCPUTimeDomain();

    uint64_t timestamps[2] = {};
    bool isCalibrated = false;
    for (uint32_t i = 0; i < presentTimingNum; i++) {
        const VkPastPresentationTimingEXT& pastTiming = pastTimings[i];
        uint64_t stageTime = stageTimes[i].time;

        PresentTiming& presentTiming = presentTimings[i];
        presentTiming = {};
        presentTiming.presentId = pastTiming.presentId;
        presentTiming.refreshDuration = timingProps.refreshDuration;
        presentTiming.isVariableRefresh = timingProps.refreshInterval == UINT64_MAX;

        if (stageTime == 0 || pastTiming.timeDomain != VK_TIME_DOMAIN_PRESENT_STAGE_LOCAL_EXT)
            continue;

        if (pastTiming.timeDomainId != m_PresentTimingDomainId) {
            Result result = UpdatePresentTimingDomain(pastTiming.timeDomainId);
            if (result != Result::SUCCESS)
                return result;

            if (pastTiming.timeDomainId != m_PresentTimingDomainId)
                continue;
        }

        if (!isCalibrated || swapchainTimestampInfo.timeDomainId != pastTiming.timeDomainId) {
            swapchainTimestampInfo.timeDomainId = pastTiming.timeDomainId;
            uint64_t maxDeviation = 0;
            vkResult = vk.GetCalibratedTimestampsEXT(m_Device, 2, timestampInfos, timestamps, &maxDeviation);
            NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkGetCalibratedTimestampsKHR");
            isCalibrated = true;
        }

        // A domain can disappear between the properties query and calibration
        if (timestamps[0] == 0)
            continue;

        int64_t ticksFromNow = NanosecondsToCpuTicks((int64_t)(stageTime - timestamps[0]), timestampInfos[1].timeDomain);
        presentTiming.displayTime = (uint64_t)((int64_t)timestamps[1] + ticksFromNow);
    }

    return Result::SUCCESS;
}

Result SwapChainVK::GetDisplayRefreshInfo(DisplayRefreshInfo& info) {
    info = {};
    const auto& vk = m_Device.GetDispatchTable();
    if (vk.GetSwapchainTimingPropertiesEXT) {
        VkSwapchainTimingPropertiesEXT properties = {VK_STRUCTURE_TYPE_SWAPCHAIN_TIMING_PROPERTIES_EXT};
        VkResult vkResult;
        {
            ExclusiveScope lock(m_Queue->GetLock());
            vkResult = vk.GetSwapchainTimingPropertiesEXT(m_Device, m_Handle, &properties, nullptr);
        }
        if (vkResult == VK_SUCCESS) {
            float rate = properties.refreshDuration ? (float)(1e9 / double(properties.refreshDuration)) : 0.0f;
            if (properties.refreshInterval == UINT64_MAX) {
                info.variableRefreshSupport = VariableRefreshSupport::SUPPORTED;
                info.refreshMode = DisplayRefreshMode::VARIABLE;
                info.maxRefreshRate = rate;
            } else if (rate && properties.refreshInterval) {
                info.nominalRefreshRate = rate;
                info.refreshMode = DisplayRefreshMode::FIXED;
            }
        }
    }

    DisplayRefreshInfo nativeInfo = {};
    if (QueryDisplayRefreshInfo(m_Device, m_Window, nativeInfo) == Result::SUCCESS) {
        if (!info.nominalRefreshRate)
            info.nominalRefreshRate = nativeInfo.nominalRefreshRate;
        if (info.variableRefreshSupport == VariableRefreshSupport::UNKNOWN)
            info.variableRefreshSupport = nativeInfo.variableRefreshSupport;
        if (info.refreshMode == DisplayRefreshMode::UNKNOWN)
            info.refreshMode = nativeInfo.refreshMode;
        // Keep both bounds from the same source
        if (!info.maxRefreshRate && info.refreshMode == nativeInfo.refreshMode) {
            info.minRefreshRate = nativeInfo.minRefreshRate;
            info.maxRefreshRate = nativeInfo.maxRefreshRate;
        }
    }

    // The GOOGLE extension models VRR displays as fixed-refresh displays
    if (!info.nominalRefreshRate && info.refreshMode != DisplayRefreshMode::VARIABLE && vk.GetRefreshCycleDurationGOOGLE) {
        VkRefreshCycleDurationGOOGLE duration = {};
        ExclusiveScope lock(m_Queue->GetLock());
        if (vk.GetRefreshCycleDurationGOOGLE(m_Device, m_Handle, &duration) == VK_SUCCESS && duration.refreshDuration)
            info.nominalRefreshRate = (float)(1e9 / double(duration.refreshDuration));
    }

    if (info.refreshMode == DisplayRefreshMode::FIXED) {
        info.minRefreshRate = info.nominalRefreshRate;
        info.maxRefreshRate = info.nominalRefreshRate;
    }

    return GetDisplayRefreshInfoResult(info);
}

NRI_INLINE Result SwapChainVK::SetLatencySleepMode(const LatencySleepMode& latencySleepMode) {
    if (!(m_Flags & SwapChainBits::ALLOW_LOW_LATENCY))
        return Result::UNSUPPORTED;

    if (m_Device.HasAntiLag()) {
        m_LatencySleepMode = latencySleepMode; // applied in "LatencySleep" and "Present"

        return Result::SUCCESS;
    }

    VkLatencySleepModeInfoNV sleepModeInfo = {VK_STRUCTURE_TYPE_LATENCY_SLEEP_MODE_INFO_NV};
    sleepModeInfo.lowLatencyMode = latencySleepMode.lowLatencyMode;
    sleepModeInfo.lowLatencyBoost = latencySleepMode.lowLatencyBoost;
    sleepModeInfo.minimumIntervalUs = latencySleepMode.minIntervalUs;

    const auto& vk = m_Device.GetDispatchTable();
    VkResult vkResult = vk.SetLatencySleepModeNV(m_Device, m_Handle, &sleepModeInfo);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "SetLatencySleepModeNV");

    return Result::SUCCESS;
}

NRI_INLINE Result SwapChainVK::SetLatencyMarker(uint64_t presentId, LatencyMarker latencyMarker) {
    if (!(m_Flags & SwapChainBits::ALLOW_LOW_LATENCY))
        return Result::UNSUPPORTED;

    if (m_Device.HasAntiLag())
        return Result::SUCCESS;

    VkSetLatencyMarkerInfoNV markerInfo = {VK_STRUCTURE_TYPE_SET_LATENCY_MARKER_INFO_NV};
    markerInfo.presentID = presentId;
    markerInfo.marker = (VkLatencyMarkerNV)latencyMarker;

    const auto& vk = m_Device.GetDispatchTable();
    vk.SetLatencyMarkerNV(m_Device, m_Handle, &markerInfo);

    return Result::SUCCESS;
}

NRI_INLINE Result SwapChainVK::LatencySleep(uint64_t presentId) {
    if (!(m_Flags & SwapChainBits::ALLOW_LOW_LATENCY))
        return Result::UNSUPPORTED;

    if (m_Device.HasAntiLag()) {
        UpdateAntiLag(VK_ANTI_LAG_STAGE_INPUT_AMD, presentId); // blocks, must be called without the queue lock

        return Result::SUCCESS;
    }

    VkLatencySleepInfoNV sleepInfo = {VK_STRUCTURE_TYPE_LATENCY_SLEEP_INFO_NV};
    sleepInfo.signalSemaphore = *m_LatencyFence;
    sleepInfo.value = presentId;

    VkResult vkResult;
    {
        // Serialize swapchain access with acquire/present
        ExclusiveScope lock(m_Queue->GetLock());

        const auto& vk = m_Device.GetDispatchTable();
        vkResult = vk.LatencySleepNV(m_Device, m_Handle, &sleepInfo);
    }
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "LatencySleepNV");

    m_LatencyFence->Wait(presentId); // "VK_SUCCESS" is guaranteed by "NRI_RETURN_ON_BAD_VKRESULT"

    return Result::SUCCESS;
}

NRI_INLINE Result SwapChainVK::GetLatencyReport(LatencyReport& latencyReport) {
    if (!(m_Flags & SwapChainBits::ALLOW_LOW_LATENCY))
        return Result::UNSUPPORTED;

    if (!m_Device.GetDesc().features.latencyReport) {
        latencyReport = {};

        return Result::UNSUPPORTED;
    }

    VkLatencyTimingsFrameReportNV timingsInfo[64] = {};
    for (uint32_t i = 0; i < GetCountOf(timingsInfo); i++)
        timingsInfo[i].sType = VK_STRUCTURE_TYPE_LATENCY_TIMINGS_FRAME_REPORT_NV;

    VkGetLatencyMarkerInfoNV getTimingsInfo = {VK_STRUCTURE_TYPE_GET_LATENCY_MARKER_INFO_NV};
    getTimingsInfo.pTimings = timingsInfo;
    getTimingsInfo.timingCount = GetCountOf(timingsInfo);

    {
        // Serialize swapchain access with acquire/present
        ExclusiveScope lock(m_Queue->GetLock());

        const auto& vk = m_Device.GetDispatchTable();
        vk.GetLatencyTimingsNV(m_Device, m_Handle, &getTimingsInfo);
    }

    latencyReport = {};
    if (getTimingsInfo.timingCount >= 64) {
        const uint32_t i = 63;
        latencyReport.presentId = timingsInfo[i].presentID;
        latencyReport.inputSampleTimeUs = timingsInfo[i].inputSampleTimeUs;
        latencyReport.simulationStartTimeUs = timingsInfo[i].simStartTimeUs;
        latencyReport.simulationEndTimeUs = timingsInfo[i].simEndTimeUs;
        latencyReport.renderSubmitStartTimeUs = timingsInfo[i].renderSubmitStartTimeUs;
        latencyReport.renderSubmitEndTimeUs = timingsInfo[i].renderSubmitEndTimeUs;
        latencyReport.presentStartTimeUs = timingsInfo[i].presentStartTimeUs;
        latencyReport.presentEndTimeUs = timingsInfo[i].presentEndTimeUs;
        latencyReport.driverStartTimeUs = timingsInfo[i].driverStartTimeUs;
        latencyReport.driverEndTimeUs = timingsInfo[i].driverEndTimeUs;
        latencyReport.osRenderQueueStartTimeUs = timingsInfo[i].osRenderQueueStartTimeUs;
        latencyReport.osRenderQueueEndTimeUs = timingsInfo[i].osRenderQueueEndTimeUs;
        latencyReport.gpuRenderStartTimeUs = timingsInfo[i].gpuRenderStartTimeUs;
        latencyReport.gpuRenderEndTimeUs = timingsInfo[i].gpuRenderEndTimeUs;
    }

    return Result::SUCCESS;
}

NRI_INLINE Texture* const* SwapChainVK::GetTextures(uint32_t& textureNum) const {
    textureNum = (uint32_t)m_Textures.size();

    return (Texture* const*)m_Textures.data();
}

void SwapChainVK::UpdateAntiLag(VkAntiLagStageAMD stage, uint64_t presentId) {
    LatencySleepMode latencySleepMode = m_LatencySleepMode;

    VkAntiLagPresentationInfoAMD presentationInfo = {VK_STRUCTURE_TYPE_ANTI_LAG_PRESENTATION_INFO_AMD};
    presentationInfo.stage = stage;
    presentationInfo.frameIndex = presentId;

    VkAntiLagDataAMD antiLagData = {VK_STRUCTURE_TYPE_ANTI_LAG_DATA_AMD};
    antiLagData.mode = latencySleepMode.lowLatencyMode ? VK_ANTI_LAG_MODE_ON_AMD : VK_ANTI_LAG_MODE_OFF_AMD;
    antiLagData.maxFPS = GetMaxFrameRate(latencySleepMode);
    antiLagData.pPresentationInfo = &presentationInfo;

    const auto& vk = m_Device.GetDispatchTable();
    vk.AntiLagUpdateAMD(m_Device, &antiLagData);
}

Result SwapChainVK::CreateTextures(VkFormat format, VkImageUsageFlags usage, Dim_t width, Dim_t height, Dim_t layerNum) {
    const auto& vk = m_Device.GetDispatchTable();
    uint32_t imageNum = 0;
    VkResult vkResult = vk.GetSwapchainImagesKHR(m_Device, m_Handle, &imageNum, nullptr);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkGetSwapchainImagesKHR");

    Scratch<VkImage> imageHandles = NRI_ALLOCATE_SCRATCH(m_Device, VkImage, imageNum);
    vkResult = vk.GetSwapchainImagesKHR(m_Device, m_Handle, &imageNum, imageHandles);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkGetSwapchainImagesKHR");

    m_Textures.resize(imageNum);

    for (uint32_t i = 0; i < imageNum; i++) {
        TextureVKDesc desc = {};
        desc.vkImage = (VKNonDispatchableHandle)imageHandles[i];
        desc.vkFormat = format;
        desc.vkImageType = VK_IMAGE_TYPE_2D;
        desc.vkImageUsageFlags = usage;
        desc.width = width;
        desc.height = height;
        desc.depth = 1;
        desc.mipNum = 1;
        desc.layerNum = layerNum;
        desc.sampleNum = 1;

        Result result = m_Device.CreateImplementation<TextureVK>(m_Textures[i], desc);
        if (result != Result::SUCCESS)
            return result;
    }

    return Result::SUCCESS;
}

Result SwapChainVK::UpdatePresentTimingDomain(uint64_t preferredDomainId) {
    const auto& vk = m_Device.GetDispatchTable();
    for (;;) {
        VkSwapchainTimeDomainPropertiesEXT timeDomainProps = {VK_STRUCTURE_TYPE_SWAPCHAIN_TIME_DOMAIN_PROPERTIES_EXT};
        VkResult vkResult = vk.GetSwapchainTimeDomainPropertiesEXT(m_Device, m_Handle, &timeDomainProps, nullptr);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkGetSwapchainTimeDomainPropertiesEXT");

        Scratch<VkTimeDomainKHR> timeDomains = NRI_ALLOCATE_SCRATCH(m_Device, VkTimeDomainKHR, timeDomainProps.timeDomainCount);
        Scratch<uint64_t> timeDomainIds = NRI_ALLOCATE_SCRATCH(m_Device, uint64_t, timeDomainProps.timeDomainCount);
        timeDomainProps.pTimeDomains = timeDomains;
        timeDomainProps.pTimeDomainIds = timeDomainIds;

        uint64_t timeDomainsCounter = 0;
        vkResult = vk.GetSwapchainTimeDomainPropertiesEXT(m_Device, m_Handle, &timeDomainProps, &timeDomainsCounter);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkGetSwapchainTimeDomainPropertiesEXT");

        if (vkResult == VK_INCOMPLETE)
            continue;

        // Prefer the presentation engine's current domain after a display change
        bool isFound = false;

        for (uint32_t i = 0; i < timeDomainProps.timeDomainCount; i++) {
            if (timeDomains[i] == VK_TIME_DOMAIN_PRESENT_STAGE_LOCAL_EXT && (!isFound || timeDomainIds[i] == preferredDomainId)) {
                m_PresentTimingDomainId = timeDomainIds[i];
                isFound = true;
            }
        }

        NRI_CHECK(isFound, "A present-stage-local time domain must be supported");
        m_PresentTimingDomainsCounter = timeDomainsCounter;

        return Result::SUCCESS;
    }
}
