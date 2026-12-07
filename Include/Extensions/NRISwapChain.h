// © 2021 NVIDIA Corporation

// Goal: presentation functionality

#pragma once

#define NRI_SWAP_CHAIN_H 1

NriNamespaceBegin

NriForwardStruct(SwapChain);

// Special "initialValue" for "CreateFence" needed to create swap chain related semaphores
static const uint64_t NriConstant(SWAPCHAIN_SEMAPHORE) = (uint64_t)(-1);

// Color space:
//  - BT.709 - LDR https://en.wikipedia.org/wiki/Rec._709
//  - BT.2020 - HDR https://en.wikipedia.org/wiki/Rec._2020
//  - https://registry.khronos.org/DataFormat/specs/1.4/dataformat.1.4.html#PRIMARY_CONVERSION
// Transfer function:
//  - G10 - linear (gamma 1.0)
//  - G22 - sRGB (gamma ~2.2)
//  - G2084 - SMPTE ST.2084 (Perceptual Quantization)
//  - https://registry.khronos.org/DataFormat/specs/1.4/dataformat.1.4.html#TRANSFER_CONVERSION
// Bits per channel:
//  - 8, 10, 16 (float)
NriEnum(SwapChainFormat, uint8_t,
    BT709_G10_16BIT,
    BT709_G22_8BIT,
    BT709_G22_10BIT,
    BT2020_G2084_10BIT
);

// https://registry.khronos.org/vulkan/specs/latest/man/html/VkPresentScalingFlagBitsKHR.html
NriEnum(Scaling, uint8_t,
    ONE_TO_ONE,                      // no scaling, 1:1 pixel mapping
    STRETCH                          // minified or magnified stretching
);

// https://registry.khronos.org/vulkan/specs/latest/man/html/VkPresentGravityFlagBitsKHR.html
NriEnum(Gravity, uint8_t,
    MIN,                             // pixels will gravitate towards the top or left side of the surface (Windows style)
    MAX,                             // VK: pixels will gravitate towards the bottom or right side of the surface
    CENTERED                         // VK: pixels will be centered in the surface
);

NriBits(SwapChainBits, uint8_t,
    NONE                = 0,
    VSYNC               = NriBit(0), // cap framerate to the monitor refresh rate (except with "LATEST_READY")
    WAITABLE            = NriBit(1), // unlock "WaitForPresent" reducing latency (requires "features.waitableSwapChain"; VK: silently ignored if unsupported by the surface)
    ALLOW_TEARING       = NriBit(2), // allow screen tearing if possible (METAL: "displaySyncEnabled = NO", may show partially rendered frames)
    ALLOW_LOW_LATENCY   = NriBit(3), // allow "NRILowLatency" functionality (requires "features.lowLatency"; VK: silently ignored if unsupported by the surface)

    // Multiple ready frames may be consumed per vblank, discarding older frames; rendering can exceed the monitor refresh rate. Silently ignored if not supported
    LATEST_READY        = NriBit(4), // VK: with "VSYNC" prefer "FIFO_LATEST_READY" (the newest ready image at VBLANK, no tearing) over "FIFO" (requires "features.latestReadySwapChain")

    // Report when presentations with a non-zero "presentId" reach the display. Silently ignored if not supported by the surface
    PRESENT_TIMING      = NriBit(5)  // unlock "GetPresentTimings" (requires "features.presentTiming")
);

NriStruct(WindowsWindow) {  // Expects "WIN32" platform macro
    void* hwnd;             //    HWND
};

NriStruct(X11Window) {      // Expects "NRI_ENABLE_XLIB_SUPPORT"
    void* dpy;              //    Display
    uint64_t window;        //    Window
};

NriStruct(WaylandWindow) {  // Expects "NRI_ENABLE_WAYLAND_SUPPORT"
    void* display;          //    wl_display
    void* surface;          //    wl_surface
};

NriStruct(MetalWindow) {    // Expects "APPLE" platform macro
    void* caMetalLayer;     //    CAMetalLayer
};

NriStruct(AndroidWindow) {  // Expects "__ANDROID__" platform macro
    void* nativeWindow;     //    ANativeWindow
};

NriStruct(Window) {
    // Only one entity must be initialized
    Nri(WindowsWindow) windows;
    Nri(X11Window) x11;
    Nri(WaylandWindow) wayland;
    Nri(MetalWindow) metal;
    Nri(AndroidWindow) android;
};

NriStruct(ChromaticityCoords) {
    float x, y; // [0; 1]
};

// HDR10 static metadata (SMPTE ST.2086 and CTA-861.3), luminance in nits (cd/m2)
// Luminance must be finite and non-negative; 0 means unknown
// Known values must satisfy minLuminance <= maxLuminance and MaxFALL <= MaxCLL
NriStruct(HdrMetadata) {
    // Mastering display
    Nri(ChromaticityCoords) redPrimary;
    Nri(ChromaticityCoords) greenPrimary;
    Nri(ChromaticityCoords) bluePrimary;
    Nri(ChromaticityCoords) whitePoint;
    float minLuminance;
    float maxLuminance;

    // Content
    float maxContentLightLevel;      // aka "MaxCLL", the brightest pixel
    float maxFrameAverageLightLevel; // aka "MaxFALL", the brightest frame average
};

// SwapChain textures will be created as "color attachment" resources
// queuedFrameNum = 0 - auto-selection between 1 (for waitable) or 2 (otherwise)
// queuedFrameNum = 2 - recommended if the GPU frame time is less than the desired frame time, but the sum of 2 frames is greater
NriStruct(SwapChainDesc) {
    Nri(Window) window;
    const NriPtr(Queue) queue;                  // GRAPHICS or COMPUTE (requires "features.presentFromCompute")
    Nri(Dim_t) width;
    Nri(Dim_t) height;
    uint8_t textureNum;                         // desired value, real value must be queried using "GetSwapChainTextures"
    Nri(SwapChainFormat) format;                // desired format, real value must be queried using "GetTextureDesc" for one of the swap chain textures (VK: "UNSUPPORTED" if the surface has no format in the color space of an HDR format)
    Nri(SwapChainBits) flags;
    NriOptional uint8_t queuedFrameNum;         // aka "max frame latency", aka "number of frames in flight" (mostly for D3D11)

    // Present scaling and positioning, silently ignored if "features.resizableSwapChain" is not supported or not supported by the implicitly choosen present mode
    NriOptional Nri(Scaling) scaling;           // VK: if scaling is not supported, "OUT_OF_DATE" error is triggered on resizing
    NriOptional Nri(Gravity) gravityX;
    NriOptional Nri(Gravity) gravityY;

    NriOptional const NriPtr(HdrMetadata) hdrMetadata; // VK only: requires "VK_EXT_hdr_metadata"; ignored on Windows and by other backends
};

// Describes color settings and capabilities of the closest display:
//  - Luminance provided in nits (cd/m2)
//  - SDR = standard dynamic range
//  - LDR = low dynamic range (in many cases LDR == SDR)
//  - HDR = high dynamic range, assumes G2084:
//      - BT709_G10_16BIT: HDR gets enabled and applied implicitly if Windows HDR is enabled
//      - BT2020_G2084_10BIT: HDR requires explicit color conversions and enabled HDR in Windows
//  - "SDR scale in HDR mode" = sdrLuminance / 80
NriStruct(DisplayDesc) {
    Nri(ChromaticityCoords) redPrimary;
    Nri(ChromaticityCoords) greenPrimary;
    Nri(ChromaticityCoords) bluePrimary;
    Nri(ChromaticityCoords) whitePoint;
    float minLuminance;
    float maxLuminance;
    float maxFullFrameLuminance;
    float sdrLuminance;
    bool isHDR;
};

// VRR may be supported but inactive, or active because of another application
NriEnum(VariableRefreshSupport, uint8_t,
    UNKNOWN,
    UNSUPPORTED,
    SUPPORTED
);

// Refresh operation in the current display configuration
NriEnum(DisplayRefreshMode, uint8_t,
    UNKNOWN,
    FIXED,
    VARIABLE
);

// Rate bounds describe the current configuration
NriStruct(DisplayRefreshInfo) {
    float minRefreshRate;       // Hz, 0 - unknown
    float maxRefreshRate;       // Hz, 0 - unknown
    float nominalRefreshRate;   // Hz, configured rate (not instantaneous VRR), 0 - unknown
    Nri(VariableRefreshSupport) variableRefreshSupport;
    Nri(DisplayRefreshMode) refreshMode;
};

// "displayTime" uses the CPU clock of "GetCalibratedTimestamps": QPC ticks on Windows, uptime nanoseconds on METAL, monotonic nanoseconds on VK
NriStruct(PresentTiming) {
    uint64_t presentId;         // the non-zero "presentId" passed to "QueuePresent"
    uint64_t displayTime;       // when the first pixel of the image left for the display (0 - not displayed or timing unavailable)
    uint64_t refreshDuration;   // duration of the display refresh cycle in nanoseconds, known at the time of the query (0 - unknown)
    bool isVariableRefresh;     // the display has a variable refresh rate and "refreshDuration" is its shortest refresh cycle (false if unknown)
};

// Threadsafe: yes
NriStruct(SwapChainInterface) {
    Nri(Result)             (NRI_CALL *CreateSwapChain)         (NriRef(Device) device, const NriRef(SwapChainDesc) swapChainDesc, NriOut NriRef(SwapChain*) swapChain);
    void                    (NRI_CALL *DestroySwapChain)        (NriPtr(SwapChain) swapChain);
    NriPtr(Texture) const*  (NRI_CALL *GetSwapChainTextures)    (const NriRef(SwapChain) swapChain, NriOut NonNriRef(uint32_t) textureNum);

    // Returns "FAILURE" if swap chain's window is outside of all monitors
    Nri(Result)             (NRI_CALL *GetDisplayDesc)          (NriRef(SwapChain) swapChain, NriOut NriRef(DisplayDesc) displayDesc);

    // "acquireSemaphore" must be created with "SWAPCHAIN_SEMAPHORE" initial value (ignored in D3D and WGPU). VK/WGPU: may return "OUT_OF_DATE"
    // WGPU: "NOT_READY" means no texture was acquired; skip the frame, process window events and retry without recreating the swap chain
    Nri(Result)             (NRI_CALL *AcquireNextTexture)      (NriRef(SwapChain) swapChain, NriRef(Fence) acquireSemaphore, NriOut NonNriRef(uint32_t) textureIndex);

    // "presentId" must identify a previously queued presentation. Call once immediately before input sampling
    Nri(Result)             (NRI_CALL *WaitForPresent)          (NriRef(SwapChain) swapChain, uint64_t presentId);

    // Use a non-zero "presentId" to track a frame, or 0 for an untracked presentation
    // Non-zero "presentId" values must strictly increase across frames for each swap chain, i.e. gaps are allowed
    // "releaseSemaphore" must be created with "SWAPCHAIN_SEMAPHORE" initial value (ignored in D3D)
    Nri(Result)             (NRI_CALL *QueuePresent)            (NriRef(SwapChain) swapChain, NriRef(Fence) releaseSemaphore, uint64_t presentId);

    // Native object (IDXGISwapChain for D3D, VkSwapchainKHR for VK, CAMetalLayer* for METAL, WGPUSurface for WGPU)
    uint64_t                (NRI_CALL *GetSwapChainNativeObject)(const NriPtr(SwapChain) swapChain);

    // Returns newly available timings in presentation order without waiting
    // "presentTimingNum" - in: "presentTimings" capacity, out: number of returned timings
    // Timing storage is finite: poll regularly; presentations can be omitted when storage is full
    // D3D12: reports the most recently displayed presentation only. METAL: refresh duration and variable-refresh status are unknown
    Nri(Result)             (NRI_CALL *GetPresentTimings)       (NriRef(SwapChain) swapChain, NriPtr(PresentTiming) presentTimings, NonNriRef(uint32_t) presentTimingNum);

    // Returns "SUCCESS" if at least one field is known, or "UNSUPPORTED" if all fields are unknown.
    // macOS window queries require the main thread and a layer associated with a window.
    // X11 window queries require Xlib thread support when the display connection is shared across threads
    Nri(Result)             (NRI_CALL *GetDisplayRefreshInfo)  (NriRef(SwapChain) swapChain, NriOut NriRef(DisplayRefreshInfo) displayRefreshInfo);
};

/*
Typical usage example, valid if the number of swap chain images >= queued frames:

// Creation:
    // Create swap chain
        SwapChainDesc swapChainDesc = {};
        swapChainDesc.textureNum = QUEUED_FRAME_NUM + 1; // assuming no correction after swap chain creation for simplicity
        ...

    // Create in-flight data
        struct SwapChainTexture {
            Fence* acquireSemaphore;
            Fence* releaseSemaphore;
            ...
        } swapChainTextures[16] = {};

        Fence* frameFence;
        FenceDesc fenceDesc = {};
        NRI.CreateFence(device, fenceDesc, frameFence);

        // Use "GetSwapChainTextures" to populate
        for (uint32_t i = 0; i < swapChainDesc.textureNum; i++) {
            fenceDesc.initialValue = SWAPCHAIN_SEMAPHORE;
            NRI.CreateFence(device, fenceDesc, swapChainTextures[i].swapChainAcquireSemaphore);
            NRI.CreateFence(device, fenceDesc, swapChainTextures[i].swapChainReleaseSemaphore);
            ...
        }

// Rendering:
    // Wait for the tail of enqueued frames
        NRI.Wait(frameFence, frameIndex >= QUEUED_FRAME_NUM ? 1 + frameIndex - QUEUED_FRAME_NUM : 0);

    // Acquire a swap chain texture
        uint32_t recycledSemaphoreIndex = frameIndex % swapChainDesc.textureNum;
        Fence* acquireSemaphore = swapChainTextures[recycledSemaphoreIndex].acquireSemaphore;

        uint32_t currentSwapChainTextureIndex = 0;
        NRI.AcquireNextTexture(swapChain, *acquireSemaphore, currentSwapChainTextureIndex);

    // Record command buffers
        ... // use swap chain texture with index "currentSwapChainTextureIndex"

    // Submit
        Fence* releaseSemaphore = swapChainTextures[currentSwapChainTextureIndex].releaseSemaphore;

        FenceSubmitDesc frameFence = {};
        frameFence.fence = m_FrameFence;
        frameFence.value = 1 + frameIndex;

        FenceSubmitDesc textureAcquiredFence = {};
        textureAcquiredFence.fence = acquireSemaphore;
        textureAcquiredFence.stages = COLOR_ATTACHMENT; // COPY, ALL

        FenceSubmitDesc renderingFinishedFence = {};
        renderingFinishedFence.fence = releaseSemaphore;

        FenceSubmitDesc signalFences[] = {renderingFinishedFence, frameFence};

        QueueSubmitDesc queueSubmitDesc = {};
        queueSubmitDesc.waitFences = &textureAcquiredFence;
        queueSubmitDesc.waitFenceNum = 1;
        queueSubmitDesc.commandBuffers = ...;
        queueSubmitDesc.commandBufferNum = ...;
        queueSubmitDesc.signalFences = signalFences;
        queueSubmitDesc.signalFenceNum = 2;

        NRI.QueueSubmit(queue, queueSubmitDesc);

    // Present
        NRI.QueuePresent(swapChain, *releaseSemaphore, 1 + frameIndex);
*/

NriNamespaceEnd
