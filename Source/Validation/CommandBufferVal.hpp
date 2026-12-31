// © 2021 NVIDIA Corporation

static inline bool IsAccessMaskSupported(const BufferDesc& bufferDesc, AccessBits accessMask) {
    bool isSupported = true;
    if (accessMask & AccessBits::INDEX_BUFFER)
        isSupported = isSupported && (bufferDesc.usage & BufferUsageBits::INDEX) != 0;
    if (accessMask & AccessBits::VERTEX_BUFFER)
        isSupported = isSupported && (bufferDesc.usage & BufferUsageBits::VERTEX) != 0;
    if (accessMask & AccessBits::CONSTANT_BUFFER)
        isSupported = isSupported && (bufferDesc.usage & BufferUsageBits::CONSTANT) != 0;
    if (accessMask & AccessBits::ARGUMENT_BUFFER)
        isSupported = isSupported && (bufferDesc.usage & BufferUsageBits::ARGUMENT) != 0;
    if (accessMask & AccessBits::SCRATCH_BUFFER)
        isSupported = isSupported && (bufferDesc.usage & BufferUsageBits::SCRATCH) != 0;
    if (accessMask & (AccessBits::COLOR_ATTACHMENT | AccessBits::DEPTH_STENCIL_ATTACHMENT | AccessBits::SHADING_RATE_ATTACHMENT | AccessBits::INPUT_ATTACHMENT))
        isSupported = false;
    if (accessMask & AccessBits::ACCELERATION_STRUCTURE)
        isSupported = isSupported && (bufferDesc.usage & BufferUsageBits::ACCELERATION_STRUCTURE_STORAGE) != 0;
    if (accessMask & AccessBits::MICROMAP)
        isSupported = isSupported && (bufferDesc.usage & BufferUsageBits::MICROMAP_STORAGE) != 0;
    if (accessMask & AccessBits::SHADER_BINDING_TABLE)
        isSupported = isSupported && (bufferDesc.usage & BufferUsageBits::SHADER_BINDING_TABLE) != 0;
    if (accessMask & AccessBits::SHADER_RESOURCE)
        isSupported = isSupported && (bufferDesc.usage & (BufferUsageBits::SHADER_RESOURCE | BufferUsageBits::ACCELERATION_STRUCTURE_BUILD_INPUT | BufferUsageBits::MICROMAP_BUILD_INPUT)) != 0;
    if (accessMask & AccessBits::SHADER_RESOURCE_STORAGE)
        isSupported = isSupported && (bufferDesc.usage & BufferUsageBits::SHADER_RESOURCE_STORAGE) != 0;
    if (accessMask & (AccessBits::RESOLVE_SOURCE | AccessBits::RESOLVE_DESTINATION | AccessBits::RESOLVE_ATTACHMENT_SOURCE | AccessBits::RESOLVE_ATTACHMENT_DESTINATION))
        isSupported = false;
    if (accessMask & (AccessBits::HOST_READ | AccessBits::HOST_WRITE))
        isSupported = false;

    if (accessMask & AccessBits::VIDEO_DECODE)
        isSupported = isSupported && (bufferDesc.usage & BufferUsageBits::VIDEO_DECODE) != 0;

    if (accessMask & AccessBits::VIDEO_ENCODE)
        isSupported = isSupported && (bufferDesc.usage & BufferUsageBits::VIDEO_ENCODE) != 0;

    return isSupported;
}

static inline bool IsAccessMaskSupported(const TextureDesc& textureDesc, AccessBits accessMask) {
    bool isSupported = true;
    if (accessMask & (AccessBits::INDEX_BUFFER | AccessBits::VERTEX_BUFFER | AccessBits::CONSTANT_BUFFER | AccessBits::ARGUMENT_BUFFER | AccessBits::SCRATCH_BUFFER))
        isSupported = false;
    if (accessMask & AccessBits::COLOR_ATTACHMENT)
        isSupported = isSupported && (textureDesc.usage & TextureUsageBits::COLOR_ATTACHMENT) != 0;
    if (accessMask & AccessBits::SHADING_RATE_ATTACHMENT)
        isSupported = isSupported && (textureDesc.usage & TextureUsageBits::SHADING_RATE_ATTACHMENT) != 0;
    if (accessMask & AccessBits::DEPTH_STENCIL_ATTACHMENT)
        isSupported = isSupported && (textureDesc.usage & TextureUsageBits::DEPTH_STENCIL_ATTACHMENT) != 0;
    if (accessMask & (AccessBits::RESOLVE_ATTACHMENT_SOURCE | AccessBits::RESOLVE_ATTACHMENT_DESTINATION))
        isSupported = isSupported && (textureDesc.usage & (TextureUsageBits::COLOR_ATTACHMENT | TextureUsageBits::DEPTH_STENCIL_ATTACHMENT)) != 0;
    if (accessMask & AccessBits::RESOLVE_ATTACHMENT_SOURCE)
        isSupported = isSupported && textureDesc.sampleNum > 1;
    if (accessMask & AccessBits::RESOLVE_ATTACHMENT_DESTINATION)
        isSupported = isSupported && textureDesc.sampleNum == 1;
    if (accessMask & AccessBits::ACCELERATION_STRUCTURE)
        isSupported = false;
    if (accessMask & AccessBits::MICROMAP)
        isSupported = false;
    if (accessMask & AccessBits::SHADER_BINDING_TABLE)
        isSupported = false;
    if (accessMask & AccessBits::SHADER_RESOURCE)
        isSupported = isSupported && (textureDesc.usage & TextureUsageBits::SHADER_RESOURCE) != 0;
    if (accessMask & AccessBits::INPUT_ATTACHMENT)
        isSupported = isSupported && (textureDesc.usage & TextureUsageBits::INPUT_ATTACHMENT) != 0;
    if (accessMask & (AccessBits::SHADER_RESOURCE_STORAGE | AccessBits::CLEAR_STORAGE))
        isSupported = isSupported && (textureDesc.usage & TextureUsageBits::SHADER_RESOURCE_STORAGE) != 0;
    if (accessMask & (AccessBits::HOST_READ | AccessBits::HOST_WRITE))
        isSupported = isSupported && (textureDesc.usage & TextureUsageBits::HOST_TRANSFER) != 0;

    if (accessMask & AccessBits::VIDEO_DECODE)
        isSupported = isSupported && (textureDesc.usage & TextureUsageBits::VIDEO_DECODE) != 0;

    if (accessMask & AccessBits::VIDEO_ENCODE)
        isSupported = isSupported && (textureDesc.usage & TextureUsageBits::VIDEO_ENCODE) != 0;

    return isSupported;
}

static inline bool IsTextureLayoutSupported(const TextureDesc& textureDesc, Layout layout) {
    if (layout == Layout::COLOR_ATTACHMENT)
        return (textureDesc.usage & TextureUsageBits::COLOR_ATTACHMENT) != 0;
    else if (layout == Layout::SHADING_RATE_ATTACHMENT)
        return (textureDesc.usage & TextureUsageBits::SHADING_RATE_ATTACHMENT) != 0;
    else if (layout == Layout::DEPTH_STENCIL_ATTACHMENT
        || layout == Layout::DEPTH_READONLY_STENCIL_ATTACHMENT
        || layout == Layout::DEPTH_ATTACHMENT_STENCIL_READONLY
        || layout == Layout::DEPTH_STENCIL_READONLY)
        return (textureDesc.usage & TextureUsageBits::DEPTH_STENCIL_ATTACHMENT) != 0;
    else if (layout == Layout::SHADER_RESOURCE)
        return (textureDesc.usage & TextureUsageBits::SHADER_RESOURCE) != 0;
    else if (layout == Layout::SHADER_RESOURCE_STORAGE)
        return (textureDesc.usage & TextureUsageBits::SHADER_RESOURCE_STORAGE) != 0;
    else if (layout == Layout::RESOLVE_DESTINATION)
        return textureDesc.sampleNum <= 1;
    else if (layout == Layout::RESOLVE_SOURCE)
        return textureDesc.sampleNum > 1;
    else if (layout == Layout::INPUT_ATTACHMENT)
        return (textureDesc.usage & TextureUsageBits::INPUT_ATTACHMENT) != 0;

    else if (layout == Layout::VIDEO_DECODE_DST || layout == Layout::VIDEO_DECODE_DPB)
        return (textureDesc.usage & TextureUsageBits::VIDEO_DECODE) != 0;

    else if (layout == Layout::VIDEO_ENCODE_SRC || layout == Layout::VIDEO_ENCODE_DPB)
        return (textureDesc.usage & TextureUsageBits::VIDEO_ENCODE) != 0;

    return true;
}

static inline bool IsDrawParametersEmulationEnabled(GraphicsAPI graphicsAPI, const PipelineLayoutDesc& pipelineLayoutDesc) {
    // Emulation exists only in D3D12 and METAL, other backends use native draw parameters and their indirect records stay "Draw(Indexed)Desc"
    if (graphicsAPI != GraphicsAPI::D3D12 && graphicsAPI != GraphicsAPI::METAL)
        return false;

    return (pipelineLayoutDesc.flags & PipelineLayoutBits::ENABLE_DRAW_PARAMETERS_EMULATION) != 0 && (pipelineLayoutDesc.shaderStages & StageBits::VERTEX_SHADER) != 0;
}

// Integer and stencil samples can't be averaged in any API
static inline bool IsAverageResolvable(Format format, PlaneBits planes = PlaneBits::ALL) {
    const FormatProps& formatProps = GetFormatProps(format);
    bool isIntegerColor = formatProps.isInteger && !formatProps.isDepth && !formatProps.isStencil;

    return !isIntegerColor && (!formatProps.isStencil || (planes != PlaneBits::ALL && !(planes & PlaneBits::STENCIL)));
}

static_assert((uint32_t)ResolveOp::MAX_NUM == 4 && (uint32_t)ResolveOpBits::SAMPLE_ZERO == NriBit((uint32_t)ResolveOp::SAMPLE_ZERO), "'ResolveOpBits' must be 'NriBit(ResolveOp)'");

constexpr std::array<const char*, (size_t)ResolveOp::MAX_NUM> g_ResolveOpNames = {
    "AVERAGE",
    "MIN",
    "MAX",
    "SAMPLE_ZERO",
};
NRI_VALIDATE_ARRAY_BY_PTR(g_ResolveOpNames);

static inline bool IsResolveOpSupported(ResolveOpBits resolveOps, ResolveOp resolveOp) {
    return (resolveOps & (ResolveOpBits)NriBit((uint32_t)resolveOp)) != 0;
}

static inline ResolveOpBits GetColorResolveOps(const ResolveOps& resolveOps, Format format) {
    return GetFormatProps(format).isInteger ? resolveOps.colorInteger : resolveOps.color;
}

// All planes of a format
static inline PlaneBits GetFormatPlanes(Format format) {
    if (format == Format::NV12_UNORM || format == Format::P010_UNORM || format == Format::P016_UNORM)
        return PlaneBits::PLANE_0 | PlaneBits::PLANE_1;

    const FormatProps& formatProps = GetFormatProps(format);
    if (!formatProps.isDepth && !formatProps.isStencil)
        return PlaneBits::COLOR;

    PlaneBits planes = PlaneBits::ALL; // 0
    if (formatProps.isDepth)
        planes |= PlaneBits::DEPTH;
    if (formatProps.isStencil)
        planes |= PlaneBits::STENCIL;

    return planes;
}

// Planes of a copy or resolve region ("ALL" or no region means all planes of the format)
static inline PlaneBits GetRegionPlanes(Format format, const TextureRegionDesc* region) {
    return (region && region->planes != PlaneBits::ALL) ? region->planes : GetFormatPlanes(format);
}

// Explicit planes must exist in the format ("NONE" is not allowed)
static inline bool AreRegionPlanesValid(Format format, PlaneBits planes) {
    PlaneBits formatPlanes = GetFormatPlanes(format);

    return planes != PlaneBits::NONE && (planes & formatPlanes) == (uint8_t)planes;
}

static bool ValidateBufferBarrierDesc(const DeviceVal& device, uint32_t i, const BufferBarrierDesc& bufferBarrier) {
    NRI_RETURN_ON_FAILURE(&device, bufferBarrier.buffer, false, "'barrierDesc.buffers[%u].buffer' is NULL", i);

    const BufferVal& bufferVal = *(const BufferVal*)bufferBarrier.buffer;

    NRI_RETURN_ON_FAILURE(&device, IsAccessMaskSupported(bufferVal.GetDesc(), bufferBarrier.before.access), false, "'barrierDesc.buffers[%u].before.access' is not supported by the usage mask of the buffer ('%s')", i, bufferVal.GetDebugName());
    NRI_RETURN_ON_FAILURE(&device, IsAccessMaskSupported(bufferVal.GetDesc(), bufferBarrier.after.access), false, "'barrierDesc.buffers[%u].after.access' is not supported by the usage mask of the buffer ('%s')", i, bufferVal.GetDebugName());

    return true;
}

static bool ValidateHostTextureState(const DeviceVal& device, uint32_t i, const AccessLayoutStage& state, const char* stateName) {
    constexpr AccessBits hostAccess = AccessBits::HOST_READ | AccessBits::HOST_WRITE;
    if (!(state.access & hostAccess))
        return true;

    NRI_RETURN_ON_FAILURE(&device, state.access == AccessBits::HOST_READ || state.access == AccessBits::HOST_WRITE, false, "'barrierDesc.textures[%u].%s.access' must be 'AccessBits::HOST_READ' or 'AccessBits::HOST_WRITE'", i, stateName);
    NRI_RETURN_ON_FAILURE(&device, state.layout == Layout::GENERAL, false, "'barrierDesc.textures[%u].%s.layout' must be 'Layout::GENERAL' for host access", i, stateName);
    NRI_RETURN_ON_FAILURE(&device, state.stages == StageBits::HOST, false, "'barrierDesc.textures[%u].%s.stages' must be 'StageBits::HOST' for host access", i, stateName);

    return true;
}

static inline bool ValidateResolveAttachmentState(const DeviceVal& device, uint32_t i, const TextureDesc& textureDesc, PlaneBits planes, const AccessLayoutStage& state, const char* stateName) {
    bool source = state.access & AccessBits::RESOLVE_ATTACHMENT_SOURCE;
    bool destination = state.access & AccessBits::RESOLVE_ATTACHMENT_DESTINATION;

    if (!source && !destination)
        return true;

    NRI_RETURN_ON_FAILURE(&device, textureDesc.sharingMode != SharingMode::SIMULTANEOUS, false, "'barrierDesc.textures[%u].%s' attachment resolves do not support 'SharingMode::SIMULTANEOUS'", i, stateName);
    NRI_RETURN_ON_FAILURE(&device, source != destination && !(state.access & (AccessBits::RESOLVE_SOURCE | AccessBits::RESOLVE_DESTINATION)), false, "'barrierDesc.textures[%u].%s.access' mixes incompatible resolve accesses", i, stateName);
    NRI_RETURN_ON_FAILURE(&device, state.stages == StageBits::ALL || (state.stages != StageBits::NONE && (state.stages & StageBits::RESOLVE_ATTACHMENT)), false, "'barrierDesc.textures[%u].%s.stages' must include 'RESOLVE_ATTACHMENT'", i, stateName);

    const FormatProps& formatProps = GetFormatProps(textureDesc.format);
    bool depthStencil = formatProps.isDepth || formatProps.isStencil;
    bool attachmentLayout = depthStencil
        ? (state.layout == Layout::DEPTH_STENCIL_ATTACHMENT || state.layout == Layout::DEPTH_STENCIL_READONLY
              || state.layout == Layout::DEPTH_READONLY_STENCIL_ATTACHMENT || state.layout == Layout::DEPTH_ATTACHMENT_STENCIL_READONLY)
        : state.layout == Layout::COLOR_ATTACHMENT;
    NRI_RETURN_ON_FAILURE(&device, attachmentLayout, false, "'barrierDesc.textures[%u].%s.layout' must be a color or depth-stencil attachment layout compatible with the format", i, stateName);

    if (destination && depthStencil) {
        bool depth = formatProps.isDepth && (planes == PlaneBits::ALL || (planes & PlaneBits::DEPTH));
        bool stencil = formatProps.isStencil && (planes == PlaneBits::ALL || (planes & PlaneBits::STENCIL));
        NRI_RETURN_ON_FAILURE(&device, (!depth || !IsDepthReadOnly(state.layout)) && (!stencil || !IsStencilReadOnly(state.layout)), false, "'barrierDesc.textures[%u].%s.layout' must make the attachment resolve destination planes writable", i, stateName);
    }

    return true;
}

static inline bool ValidateResolveAttachmentDesc(const DeviceVal& device, const DescriptorVal& source, const DescriptorVal& destination, PlaneBits planes) {
    NRI_RETURN_ON_FAILURE(&device, source.GetSharingMode() != SharingMode::SIMULTANEOUS && destination.GetSharingMode() != SharingMode::SIMULTANEOUS, false, "attachment resolves do not support 'SharingMode::SIMULTANEOUS'");
    NRI_RETURN_ON_FAILURE(&device, source.GetLayout() != Layout::GENERAL && source.GetLayout() != Layout::INPUT_ATTACHMENT && destination.GetLayout() != Layout::GENERAL && destination.GetLayout() != Layout::INPUT_ATTACHMENT, false, "attachment resolves require color or depth-stencil attachment view layouts");
    NRI_RETURN_ON_FAILURE(&device, source.GetSampleNum() > 1 && destination.GetSampleNum() == 1, false, "attachment resolves require a multisampled source and a single-sample destination");
    NRI_RETURN_ON_FAILURE(&device, source.GetFormat() == destination.GetFormat(), false, "attachment resolve source and destination formats must match");
    NRI_RETURN_ON_FAILURE(&device, !(planes & PlaneBits::DEPTH) || !IsDepthReadOnly(destination.GetLayout()), false, "attachment resolve destination depth must be writable");
    NRI_RETURN_ON_FAILURE(&device, !(planes & PlaneBits::STENCIL) || !IsStencilReadOnly(destination.GetLayout()), false, "attachment resolve destination stencil must be writable");

    return true;
}

static bool ValidateTextureBarrierDesc(const DeviceVal& device, uint32_t i, const TextureBarrierDesc& textureBarrier) {
    NRI_RETURN_ON_FAILURE(&device, textureBarrier.texture, false, "'barrierDesc.textures[%u].texture' is NULL", i);
    NRI_RETURN_ON_FAILURE(&device, textureBarrier.before.layout < Layout::MAX_NUM, false, "'barrierDesc.textures[%u].before.layout' is invalid", i);
    NRI_RETURN_ON_FAILURE(&device, textureBarrier.after.layout < Layout::MAX_NUM, false, "'barrierDesc.textures[%u].after.layout' is invalid", i);

    const TextureVal& textureVal = *(const TextureVal*)textureBarrier.texture;
    const TextureDesc& textureDesc = textureVal.GetDesc();

    NRI_RETURN_ON_FAILURE(&device, textureBarrier.mipOffset < textureDesc.mipNum, false, "'barrierDesc.textures[%u].mipOffset' is out of bounds for texture ('%s')", i, textureVal.GetDebugName());
    NRI_RETURN_ON_FAILURE(&device, textureBarrier.layerOffset < textureDesc.layerNum, false, "'barrierDesc.textures[%u].layerOffset' is out of bounds for texture ('%s')", i, textureVal.GetDebugName());

    Dim_t mipNum = textureBarrier.mipNum == REMAINING ? textureDesc.mipNum - textureBarrier.mipOffset : textureBarrier.mipNum;
    Dim_t layerNum = textureBarrier.layerNum == REMAINING ? textureDesc.layerNum - textureBarrier.layerOffset : textureBarrier.layerNum;
    NRI_RETURN_ON_FAILURE(&device, mipNum <= textureDesc.mipNum - textureBarrier.mipOffset, false, "'barrierDesc.textures[%u].mipNum' is out of bounds for texture ('%s')", i, textureVal.GetDebugName());
    NRI_RETURN_ON_FAILURE(&device, layerNum <= textureDesc.layerNum - textureBarrier.layerOffset, false, "'barrierDesc.textures[%u].layerNum' is out of bounds for texture ('%s')", i, textureVal.GetDebugName());
    NRI_RETURN_ON_FAILURE(&device, IsAccessMaskSupported(textureDesc, textureBarrier.before.access), false, "'barrierDesc.textures[%u].before.access' is not supported by the usage mask of the texture ('%s')", i, textureVal.GetDebugName());
    NRI_RETURN_ON_FAILURE(&device, IsAccessMaskSupported(textureDesc, textureBarrier.after.access), false, "'barrierDesc.textures[%u].after.access' is not supported by the usage mask of the texture ('%s')", i, textureVal.GetDebugName());
    NRI_RETURN_ON_FAILURE(&device, IsTextureLayoutSupported(textureDesc, textureBarrier.before.layout), false, "'barrierDesc.textures[%u].before.layout' is not supported by the usage mask of the texture ('%s')", i, textureVal.GetDebugName());
    NRI_RETURN_ON_FAILURE(&device, IsTextureLayoutSupported(textureDesc, textureBarrier.after.layout), false, "'barrierDesc.textures[%u].after.layout' is not supported by the usage mask of the texture ('%s')", i, textureVal.GetDebugName());
    if (!ValidateHostTextureState(device, i, textureBarrier.before, "before") || !ValidateHostTextureState(device, i, textureBarrier.after, "after"))
        return false;

    if (!ValidateResolveAttachmentState(device, i, textureDesc, textureBarrier.planes, textureBarrier.before, "before")
        || !ValidateResolveAttachmentState(device, i, textureDesc, textureBarrier.planes, textureBarrier.after, "after"))
        return false;

    constexpr AccessBits hostAccess = AccessBits::HOST_READ | AccessBits::HOST_WRITE;
    bool hasHostState = (textureBarrier.before.access & hostAccess) || (textureBarrier.after.access & hostAccess);
    if (hasHostState) {
        const FormatProps& formatProps = GetFormatProps(textureDesc.format);
        NRI_RETURN_ON_FAILURE(&device, device.GetFormatSupport(textureDesc.format) & FormatSupportBits::HOST_COPY, false, "texture ('%s') format does not support 'FormatSupportBits::HOST_COPY'", textureVal.GetDebugName());
        NRI_RETURN_ON_FAILURE(&device, textureDesc.sampleNum == 1, false, "texture ('%s') is multisampled", textureVal.GetDebugName());
        NRI_RETURN_ON_FAILURE(&device, !formatProps.isDepth && !formatProps.isStencil, false, "texture ('%s') must have a color format for host access", textureVal.GetDebugName());
        NRI_RETURN_ON_FAILURE(&device, textureBarrier.planes == PlaneBits::ALL || textureBarrier.planes == PlaneBits::COLOR, false, "'barrierDesc.textures[%u].planes' must be 'ALL' or 'COLOR' for host access", i);
    }

    if (textureBarrier.after.layout == Layout::PRESENT) {
        NRI_RETURN_ON_FAILURE(&device, textureBarrier.after.access == AccessBits::NONE && textureBarrier.after.stages == StageBits::NONE, false, "'barrierDesc.textures[%u].after.layout = Layout::PRESENT' for texture ('%s') expects 'AccessBits::NONE' and 'StageBits::NONE'", i, textureVal.GetDebugName());
    }

    return true;
}

static inline bool IsVideoEncodeRateControlDescValid(const VideoEncodeRateControlDesc& rateControlDesc) {
    if ((uint32_t)rateControlDesc.mode >= (uint32_t)VideoEncodeRateControlMode::MAX_NUM)
        return false;
    if (rateControlDesc.mode != VideoEncodeRateControlMode::CQP && rateControlDesc.targetBitrate == 0)
        return false;
    if (rateControlDesc.qpMax && rateControlDesc.qpMin > rateControlDesc.qpMax)
        return false;

    return true;
}

static inline bool IsVideoAV1ReferenceNameValid(VideoAV1ReferenceName name) {
    return (uint8_t)name < (uint8_t)VideoAV1ReferenceName::MAX_NUM;
}

static inline bool IsVideoFrameTypeValid(VideoFrameType frameType) {
    return (uint8_t)frameType < (uint8_t)VideoFrameType::MAX_NUM;
}

static inline bool IsVideoPictureUsageValid(const VideoPictureVal& picture, VideoPictureUsage usage) {
    if (picture.GetUsage() == usage)
        return true;

    return usage == VideoPictureUsage::DECODE_REFERENCE && picture.GetUsage() == VideoPictureUsage::DECODE_OUTPUT && !picture.IsOutputOnly();
}

static inline bool IsVideoPictureValidForSession(const VideoPictureVal& picture, VideoPictureUsage usage, const VideoSessionDesc& sessionDesc) {
    return IsVideoPictureUsageValid(picture, usage) && picture.IsCompatibleWith(sessionDesc);
}

static inline bool IsVideoDpbTextureArrayValid(const VideoPictureVal* setupPicture, const VideoReference* references, uint32_t referenceNum, const VideoCapabilities& capabilities) {
    if (!capabilities.dpbTextureArrayRequired)
        return true;

    const VideoPictureVal* firstPicture = setupPicture;
    for (uint32_t i = 0; i < referenceNum; i++) {
        const VideoPictureVal* picture = (const VideoPictureVal*)references[i].picture;
        if (!picture)
            return false;

        if (firstPicture && !firstPicture->IsSameTexture(*picture))
            return false;

        firstPicture = picture;
    }

    return !firstPicture || firstPicture->GetTextureLayerNum() >= capabilities.dpbTextureArrayMinLayerNum;
}

static inline bool HasVideoAV1ReferenceName(const VideoAV1ReferenceDesc* references, uint32_t referenceNum, VideoAV1ReferenceName name) {
    for (uint32_t i = 0; i < referenceNum; i++) {
        if (references[i].name == name)
            return true;
    }

    return false;
}

static inline bool IsVideoEncodeH264ReferenceListValid(const VideoEncodeDesc& videoEncodeDesc, VideoFrameType frameType, uint32_t& list0ReferenceNum, uint32_t& list1ReferenceNum) {
    const VideoH264EncodePictureDesc* h264PictureDesc = videoEncodeDesc.h264PictureDesc;
    if (!h264PictureDesc || h264PictureDesc->referenceNum != videoEncodeDesc.referenceNum || videoEncodeDesc.referenceNum > 16)
        return false;

    list0ReferenceNum = 0;
    list1ReferenceNum = 0;
    for (uint32_t i = 0; i < h264PictureDesc->referenceNum; i++) {
        const VideoH264EncodeReferenceDesc& reference = h264PictureDesc->references[i];
        if (!IsVideoFrameTypeValid(reference.frameType) || !video::HasReferenceSlot(videoEncodeDesc.references, videoEncodeDesc.referenceNum, reference.slot))
            return false;

        if (reference.listIndex == 0)
            list0ReferenceNum++;
        else if (reference.listIndex == 1)
            list1ReferenceNum++;
        else
            return false;
    }

    return frameType != VideoFrameType::B || (list0ReferenceNum != 0 && list1ReferenceNum != 0);
}

static inline bool IsVideoEncodeH265ReferenceListValid(const VideoEncodeDesc& videoEncodeDesc, VideoFrameType frameType, uint32_t& list0ReferenceNum, uint32_t& list1ReferenceNum) {
    if (!videoEncodeDesc.h265ReferenceDescs || videoEncodeDesc.referenceNum > 15)
        return false;

    list0ReferenceNum = 0;
    list1ReferenceNum = 0;
    for (uint32_t i = 0; i < videoEncodeDesc.referenceNum; i++) {
        const VideoH265ReferenceDesc* reference = video::FindReferenceDesc(videoEncodeDesc.h265ReferenceDescs, videoEncodeDesc.referenceNum, videoEncodeDesc.references[i].slot);
        if (!reference || !IsVideoFrameTypeValid(reference->frameType) || reference->longTerm)
            return false;

        if (reference->listIndex == 0)
            list0ReferenceNum++;
        else if (reference->listIndex == 1)
            list1ReferenceNum++;
        else
            return false;
    }

    return frameType != VideoFrameType::B || (list0ReferenceNum != 0 && list1ReferenceNum != 0);
}

static inline bool IsVideoAV1TileLayoutValid(const VideoAV1TileLayoutDesc& desc) {
    uint32_t tileNum = uint32_t(desc.columnNum) * desc.rowNum;
    if (desc.columnNum == 0 || desc.rowNum == 0 || tileNum > 64 || desc.contextUpdateTileId >= tileNum || desc.tileSizeBytesMinus1 > 3)
        return false;

    return desc.uniformSpacing || (desc.miColumnStarts && desc.miRowStarts && desc.widthInSuperblocksMinus1 && desc.heightInSuperblocksMinus1);
}

static inline bool IsVideoAV1LoopRestorationDescValid(const VideoAV1LoopRestorationDesc& desc) {
    return desc.lrUvShift <= desc.lrUnitShift;
}

static inline bool IsVideoAV1CdefDescValid(const VideoAV1CdefDesc& desc) {
    for (uint32_t i = 0; i < 8; i++) {
        if (desc.yPrimaryStrength[i] > 15 || desc.ySecondaryStrength[i] > 3 || desc.uvPrimaryStrength[i] > 15 || desc.uvSecondaryStrength[i] > 3)
            return false;
    }

    return true;
}

// AV1 "interpolation_filter" (4 = SWITCHABLE) and "TxMode"
static inline bool AreVideoAV1PictureModesValid(uint8_t interpolationFilter, uint8_t txMode) {
    return interpolationFilter <= video::av1::INTERPOLATION_FILTER_SWITCHABLE && txMode <= video::av1::TX_MODE_SELECT;
}

static inline bool IsVideoAV1InterFrameWithoutReferences(VideoFrameType frameType, uint32_t referenceNum) {
    return (frameType == VideoFrameType::P || frameType == VideoFrameType::B) && referenceNum == 0;
}

static inline bool AreVideoDecodeSliceOffsetsValid(const uint32_t* offsets, uint32_t offsetNum, uint64_t bitstreamSize) {
    constexpr uint32_t annexBStartCodeSize = 4;
    if (!offsets || !offsetNum)
        return false;

    for (uint32_t i = 0; i < offsetNum; i++) {
        if ((uint64_t)offsets[i] + annexBStartCodeSize >= bitstreamSize || (i && offsets[i] <= offsets[i - 1]))
            return false;
    }

    return true;
}

static inline bool IsVideoAV1FilmGrainDescValid(const VideoAV1FilmGrainDesc& desc) {
    return desc.numYPoints <= 14 && desc.numCbPoints <= 10 && desc.numCrPoints <= 10
        && desc.grainScalingMinus8 <= 3 && desc.arCoeffLag <= 3 && desc.arCoeffShiftMinus6 <= 3 && desc.grainScaleShift <= 3
        && desc.filmGrainParamsRefIdx < 8
        && desc.cbOffset >= 0 && desc.cbOffset <= 511 && desc.crOffset >= 0 && desc.crOffset <= 511; // "cb_offset", "cr_offset": f(9)
}

static bool IsVideoAV1DecodePictureDescValid(const VideoDecodeDesc& videoDecodeDesc) {
    const VideoAV1DecodePictureDesc& desc = *videoDecodeDesc.av1PictureDesc;
    if ((desc.flags & VideoAV1PictureBits::APPLY_GRAIN) && (!desc.filmGrain || !IsVideoAV1FilmGrainDescValid(*desc.filmGrain)))
        return false;

    if (desc.tileNum == 0 || desc.tileNum > 64 || !desc.tiles)
        return false;

    if (desc.referenceNum > video::av1::DECODE_REFERENCE_DESC_MAX_NUM || (desc.referenceNum != 0 && !desc.references))
        return false;

    if (desc.references && !HasValidVideoAV1ReferenceKeys(desc.references, desc.referenceNum))
        return false;

    if (desc.frameHeaderOffset >= videoDecodeDesc.bitstream.size)
        return false;

    if (!IsVideoFrameTypeValid(desc.frameType))
        return false;

    if (IsVideoAV1InterFrameWithoutReferences(desc.frameType, videoDecodeDesc.referenceNum))
        return false;

    // Inter frames code "ref_frame_idx" for every reference name (AV1 "uncompressed_header")
    if (desc.frameType == VideoFrameType::P || desc.frameType == VideoFrameType::B) {
        for (uint8_t name = (uint8_t)VideoAV1ReferenceName::LAST; name <= (uint8_t)VideoAV1ReferenceName::ALTREF; name++) {
            if (!HasVideoAV1ReferenceName(desc.references, desc.referenceNum, (VideoAV1ReferenceName)name))
                return false;
        }
    }

    for (uint32_t i = 0; i < desc.tileNum; i++) {
        const VideoAV1DecodeTileDesc& tile = desc.tiles[i];
        if (tile.offset >= videoDecodeDesc.bitstream.size || tile.size > videoDecodeDesc.bitstream.size - tile.offset)
            return false;
    }

    if (!IsVideoAV1ReferenceNameValid(desc.primaryReferenceName))
        return false;

    if (desc.flags & VideoAV1PictureBits::SKIP_MODE_PRESENT) {
        for (VideoAV1ReferenceName skipModeFrame : desc.skipModeFrames) {
            if (skipModeFrame == VideoAV1ReferenceName::NONE
                || !IsVideoAV1ReferenceNameValid(skipModeFrame)
                || !HasVideoAV1ReferenceName(desc.references, desc.referenceNum, skipModeFrame))
                return false;
        }
    }

    if (desc.tileLayout && !IsVideoAV1TileLayoutValid(*desc.tileLayout))
        return false;

    if (desc.loopRestoration && !IsVideoAV1LoopRestorationDescValid(*desc.loopRestoration))
        return false;

    if ((desc.cdef && !IsVideoAV1CdefDescValid(*desc.cdef)) || !AreVideoAV1PictureModesValid(desc.interpolationFilter, desc.txMode))
        return false;

    for (uint32_t i = 0; i < desc.referenceNum; i++) {
        const VideoAV1ReferenceDesc& reference = desc.references[i];
        if (!IsVideoAV1ReferenceNameValid(reference.name) || !IsVideoFrameTypeValid(reference.frameType) || reference.refFrameIndex >= 8)
            return false;

        // Also "NONE" entries: D3D12 maps every reference frame map entry to a reference picture
        if (!video::HasReferenceSlot(videoDecodeDesc.references, videoDecodeDesc.referenceNum, reference.slot))
            return false;
    }

    for (uint32_t i = 0; i < videoDecodeDesc.referenceNum; i++) {
        if (!video::FindReferenceDesc(desc.references, desc.referenceNum, videoDecodeDesc.references[i].slot))
            return false;
    }

    return desc.primaryReferenceName == VideoAV1ReferenceName::NONE || HasVideoAV1ReferenceName(desc.references, desc.referenceNum, desc.primaryReferenceName);
}

static bool IsVideoAV1EncodePictureDescValid(const VideoEncodeDesc& videoEncodeDesc) {
    const VideoAV1EncodePictureDesc& desc = *videoEncodeDesc.av1PictureDesc;
    if (desc.referenceNum > 8 || (desc.referenceNum != 0 && !desc.references))
        return false;

    if (desc.references && !HasValidVideoAV1ReferenceKeys(desc.references, desc.referenceNum))
        return false;

    if (!IsVideoAV1ReferenceNameValid(desc.primaryReferenceName))
        return false;

    if (desc.tileLayout && !IsVideoAV1TileLayoutValid(*desc.tileLayout))
        return false;

    if (desc.loopRestoration && !IsVideoAV1LoopRestorationDescValid(*desc.loopRestoration))
        return false;

    if ((desc.cdef && !IsVideoAV1CdefDescValid(*desc.cdef)) || !AreVideoAV1PictureModesValid(desc.interpolationFilter, desc.txMode))
        return false;

    if (desc.refreshFrameFlags && !videoEncodeDesc.reconstructedPicture)
        return false;

    VideoFrameType frameType = videoEncodeDesc.pictureDesc ? videoEncodeDesc.pictureDesc->frameType : VideoFrameType::IDR;
    if (!IsVideoFrameTypeValid(frameType))
        return false;

    if ((frameType == VideoFrameType::IDR || frameType == VideoFrameType::I) && videoEncodeDesc.referenceNum)
        return false;

    for (uint32_t i = 0; i < desc.referenceNum; i++) {
        const VideoAV1ReferenceDesc& reference = desc.references[i];
        if (!IsVideoAV1ReferenceNameValid(reference.name)
            || !IsVideoFrameTypeValid(reference.frameType)
            || reference.refFrameIndex >= 8
            || !video::HasReferenceSlot(videoEncodeDesc.references, videoEncodeDesc.referenceNum, reference.slot))
            return false;
    }

    for (uint32_t i = 0; i < videoEncodeDesc.referenceNum; i++) {
        const VideoAV1ReferenceDesc* reference = video::FindReferenceDesc(desc.references, desc.referenceNum, videoEncodeDesc.references[i].slot);
        if (!reference)
            return false;
    }

    return desc.primaryReferenceName == VideoAV1ReferenceName::NONE || HasVideoAV1ReferenceName(desc.references, desc.referenceNum, desc.primaryReferenceName);
}

NRI_INLINE void CommandBufferVal::SetViewports(const Viewport* viewports, uint32_t viewportNum) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");

    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    NRI_RETURN_ON_FAILURE(&m_Device, viewportNum != 0, ReturnVoid(), "'viewportNum' is 0");
    NRI_RETURN_ON_FAILURE(&m_Device, viewportNum <= deviceDesc.viewport.maxNum, ReturnVoid(), "'viewportNum' is greater than 'DeviceDesc::viewport.maxNum'");

    if (!deviceDesc.features.viewportOriginBottomLeft) {
        for (uint32_t i = 0; i < viewportNum; i++) {
            NRI_RETURN_ON_FAILURE(&m_Device, !viewports[i].originBottomLeft, ReturnVoid(), "'features.viewportOriginBottomLeft' is false");
        }
    }

    GetCoreInterfaceImpl().CmdSetViewports(*GetImpl(), viewports, viewportNum);
}

NRI_INLINE void CommandBufferVal::SetScissors(const Rect* rects, uint32_t rectNum) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, rectNum != 0, ReturnVoid(), "'rectNum' is 0");
    NRI_RETURN_ON_FAILURE(&m_Device, rectNum <= m_Device.GetDesc().viewport.maxNum, ReturnVoid(), "'rectNum' is greater than 'DeviceDesc::viewport.maxNum'");

    GetCoreInterfaceImpl().CmdSetScissors(*GetImpl(), rects, rectNum);
}

NRI_INLINE void CommandBufferVal::SetDepthBounds(float boundsMin, float boundsMax) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.features.depthBoundsTest, ReturnVoid(), "'features.depthBoundsTest' is false");

    GetCoreInterfaceImpl().CmdSetDepthBounds(*GetImpl(), boundsMin, boundsMax);
}

NRI_INLINE void CommandBufferVal::SetStencilReference(uint8_t frontRef, uint8_t backRef) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");

    GetCoreInterfaceImpl().CmdSetStencilReference(*GetImpl(), frontRef, backRef);
}

NRI_INLINE void CommandBufferVal::SetSampleLocations(const SampleLocation* locations, Sample_t locationNum, Sample_t sampleNum) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.tiers.sampleLocations != 0, ReturnVoid(), "'tiers.sampleLocations > 0' required");

    GetCoreInterfaceImpl().CmdSetSampleLocations(*GetImpl(), locations, locationNum, sampleNum);
}

NRI_INLINE void CommandBufferVal::SetBlendConstants(const Color32f& color) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");

    GetCoreInterfaceImpl().CmdSetBlendConstants(*GetImpl(), color);
}

NRI_INLINE void CommandBufferVal::SetShadingRate(const ShadingRateDesc& shadingRateDesc) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.tiers.shadingRate, ReturnVoid(), "'tiers.shadingRate > 0' required");
    NRI_RETURN_ON_FAILURE(&m_Device, shadingRateDesc.shadingRate < ShadingRate::MAX_NUM, ReturnVoid(), "'shadingRate' is invalid");
    NRI_RETURN_ON_FAILURE(&m_Device, shadingRateDesc.primitiveCombiner < ShadingRateCombiner::MAX_NUM, ReturnVoid(), "'primitiveCombiner' is invalid");
    NRI_RETURN_ON_FAILURE(&m_Device, shadingRateDesc.attachmentCombiner < ShadingRateCombiner::MAX_NUM, ReturnVoid(), "'attachmentCombiner' is invalid");
    if (shadingRateDesc.shadingRate > ShadingRate::FRAGMENT_SIZE_2X2)
        NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.features.additionalShadingRates, ReturnVoid(), "'features.additionalShadingRates' is false");
    if (shadingRateDesc.primitiveCombiner != ShadingRateCombiner::KEEP || shadingRateDesc.attachmentCombiner != ShadingRateCombiner::KEEP)
        NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.tiers.shadingRate >= 2, ReturnVoid(), "'tiers.shadingRate >= 2' required");
    if (shadingRateDesc.primitiveCombiner == ShadingRateCombiner::SUM || shadingRateDesc.attachmentCombiner == ShadingRateCombiner::SUM)
        NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.features.sumShadingRateCombiner, ReturnVoid(), "'features.sumShadingRateCombiner' is false");

    GetCoreInterfaceImpl().CmdSetShadingRate(*GetImpl(), shadingRateDesc);
}

NRI_INLINE void CommandBufferVal::SetDepthBias(const DepthBiasDesc& depthBiasDesc) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.features.dynamicDepthBias, ReturnVoid(), "'features.dynamicDepthBias' is false");

    GetCoreInterfaceImpl().CmdSetDepthBias(*GetImpl(), depthBiasDesc);
}

NRI_INLINE void CommandBufferVal::ClearAttachments(const ClearAttachmentDesc* clearAttachmentDescs, uint32_t clearAttachmentDescNum, const Rect* rects, uint32_t rectNum) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRenderPass, ReturnVoid(), "must be called inside 'CmdBeginRendering/CmdEndRendering'");

    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    for (uint32_t i = 0; i < clearAttachmentDescNum; i++) {
        const ClearAttachmentDesc& clearAttachmentDesc = clearAttachmentDescs[i];
        bool isColor = clearAttachmentDesc.planes & PlaneBits::COLOR;
        bool isDepthStencil = clearAttachmentDesc.planes & (PlaneBits::DEPTH | PlaneBits::STENCIL);
        NRI_RETURN_ON_FAILURE(&m_Device, isColor != isDepthStencil, ReturnVoid(), "'[%u].planes' must represent a color or a depth-stencil", i);
        NRI_RETURN_ON_FAILURE(&m_Device, !rectNum || !isColor || deviceDesc.features.rectColorClears, ReturnVoid(), "'features.rectColorClears' is false");
        NRI_RETURN_ON_FAILURE(&m_Device, !rectNum || !isDepthStencil || deviceDesc.features.rectDepthStencilClears, ReturnVoid(), "'features.rectDepthStencilClears' is false");

        if (clearAttachmentDesc.planes & PlaneBits::COLOR) {
            NRI_RETURN_ON_FAILURE(&m_Device, clearAttachmentDesc.colorAttachmentIndex < deviceDesc.shaderStage.fragment.attachmentMaxNum, ReturnVoid(), "'[%u].colorAttachmentIndex=%u' is out of bounds", i, clearAttachmentDesc.colorAttachmentIndex);
            NRI_RETURN_ON_FAILURE(&m_Device, m_RenderTargets[clearAttachmentDesc.colorAttachmentIndex], ReturnVoid(), "'[%u].colorAttachmentIndex=%u' references a NULL COLOR attachment", i, clearAttachmentDesc.colorAttachmentIndex);
        }

        if (clearAttachmentDesc.planes & (PlaneBits::DEPTH | PlaneBits::STENCIL)) {
            NRI_RETURN_ON_FAILURE(&m_Device, m_DepthStencil, ReturnVoid(), "DEPTH_STENCIL attachment is NULL", i);
            NRI_RETURN_ON_FAILURE(&m_Device, clearAttachmentDesc.colorAttachmentIndex == 0, ReturnVoid(), "'[%u].planes' is not COLOR, but `colorAttachmentIndex != 0`", i);
        }
    }

    GetCoreInterfaceImpl().CmdClearAttachments(*GetImpl(), clearAttachmentDescs, clearAttachmentDescNum, rects, rectNum);
}

NRI_INLINE void CommandBufferVal::ClearStorage(const ClearStorageDesc& clearStorageDesc) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");
    NRI_RETURN_ON_FAILURE(&m_Device, clearStorageDesc.descriptor, ReturnVoid(), "'storage' is NULL");

    const DescriptorVal& descriptorVal = *(DescriptorVal*)clearStorageDesc.descriptor;
    NRI_RETURN_ON_FAILURE(&m_Device, descriptorVal.IsShaderResourceStorage(), ReturnVoid(), "'.storage' is not a 'SHADER_RESOURCE_STORAGE' descriptor");
    NRI_RETURN_ON_FAILURE(&m_Device, m_Device.GetDesc().graphicsAPI != GraphicsAPI::VK || !descriptorVal.IsPartial3DSliceView(), ReturnVoid(), "VK: 'CmdClearStorage' does not support partial 3D texture slice views");
    NRI_RETURN_ON_FAILURE(&m_Device, clearStorageDesc.setIndex < m_DescriptorSets.size(), ReturnVoid(), "'setIndex=%u' is out of bounds", clearStorageDesc.setIndex);
    NRI_RETURN_ON_FAILURE(&m_Device, m_DescriptorSets[clearStorageDesc.setIndex], ReturnVoid(), "descriptor set %u is not bound", clearStorageDesc.setIndex);

    auto clearStorageDescImpl = clearStorageDesc;
    clearStorageDescImpl.descriptor = NRI_GET_IMPL(Descriptor, clearStorageDesc.descriptor);

    GetCoreInterfaceImpl().CmdClearStorage(*GetImpl(), clearStorageDescImpl);
}

NRI_INLINE void CommandBufferVal::BeginRendering(const RenderingDesc& renderingDesc) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "'CmdBeginRendering' has already been called");

    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    if (renderingDesc.shadingRate) {
        const DescriptorVal& shadingRateVal = *(DescriptorVal*)renderingDesc.shadingRate;

        NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.tiers.shadingRate >= 2, ReturnVoid(), "'tiers.shadingRate >= 2' required");
        NRI_RETURN_ON_FAILURE(&m_Device, shadingRateVal.IsShadingRateAttachment(), ReturnVoid(), "'shadingRate' is not a 'SHADING_RATE_ATTACHMENT' descriptor");
    }
    if (renderingDesc.viewMask)
        NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.other.viewMaxNum > 1, ReturnVoid(), "'viewMask' is non-zero, but 'DeviceDesc::other.viewMaxNum <= 1'");

    ResetAttachments();

    NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.colorNum == 0 || renderingDesc.colors != nullptr, ReturnVoid(), "'colors' is NULL");
    NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.depth.loadOp < LoadOp::MAX_NUM, ReturnVoid(), "'depth.loadOp' is invalid");
    NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.depth.storeOp < StoreOp::MAX_NUM, ReturnVoid(), "'depth.storeOp' is invalid");
    NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.depth.resolveOp < ResolveOp::MAX_NUM, ReturnVoid(), "'depth.resolveOp' is invalid");
    NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.stencil.loadOp < LoadOp::MAX_NUM, ReturnVoid(), "'stencil.loadOp' is invalid");
    NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.stencil.storeOp < StoreOp::MAX_NUM, ReturnVoid(), "'stencil.storeOp' is invalid");
    NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.stencil.resolveOp < ResolveOp::MAX_NUM, ReturnVoid(), "'stencil.resolveOp' is invalid");

    Scratch<AttachmentDesc> colors = NRI_ALLOCATE_SCRATCH(m_Device, AttachmentDesc, renderingDesc.colorNum);
    for (uint32_t i = 0; i < renderingDesc.colorNum; i++) {
        NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.colors[i].loadOp < LoadOp::MAX_NUM, ReturnVoid(), "'colors[%u].loadOp' is invalid", i);
        NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.colors[i].storeOp < StoreOp::MAX_NUM, ReturnVoid(), "'colors[%u].storeOp' is invalid", i);
        NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.colors[i].resolveOp < ResolveOp::MAX_NUM, ReturnVoid(), "'colors[%u].resolveOp' is invalid", i);
        NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.colors[i].descriptor, ReturnVoid(), "'colors[%u].descriptor' is NULL", i);

        const DescriptorVal& colorVal = *(DescriptorVal*)renderingDesc.colors[i].descriptor;
        NRI_RETURN_ON_FAILURE(&m_Device, colorVal.IsColorAttachment(), ReturnVoid(), "'colors[%u].descriptor' is not a 'COLOR_ATTACHMENT' descriptor", i);
        if (renderingDesc.colors[i].resolveDst) {
            const DescriptorVal& resolveDstVal = *(DescriptorVal*)renderingDesc.colors[i].resolveDst;

            NRI_RETURN_ON_FAILURE(&m_Device, resolveDstVal.IsColorAttachment(), ReturnVoid(), "'colors[%u].resolveDst' is not a 'COLOR_ATTACHMENT' descriptor", i);
            NRI_RETURN_ON_FAILURE(&m_Device, m_Device.GetFormatSupport(resolveDstVal.GetFormat()) & FormatSupportBits::MULTISAMPLE_RESOLVE, ReturnVoid(), "'colors[%u].resolveDst' format does not support 'FormatSupportBits::MULTISAMPLE_RESOLVE'", i);

            if (!ValidateResolveAttachmentDesc(m_Device, colorVal, resolveDstVal, PlaneBits::COLOR))
                return;

            ResolveOp resolveOp = renderingDesc.colors[i].resolveOp;
            if (resolveOp == ResolveOp::AVERAGE)
                NRI_RETURN_ON_FAILURE(&m_Device, IsAverageResolvable(colorVal.GetFormat()), ReturnVoid(), "'colors[%u].resolveOp': 'ResolveOp::AVERAGE' can't be used with integer formats", i);

            NRI_RETURN_ON_FAILURE(&m_Device, IsResolveOpSupported(GetColorResolveOps(deviceDesc.resolve.attachment, colorVal.GetFormat()), resolveOp), ReturnVoid(), "'colors[%u].resolveOp': 'ResolveOp::%s' is not supported for this format (see 'resolve.attachment')", i, g_ResolveOpNames[(size_t)resolveOp]);
        }

        colors[i] = renderingDesc.colors[i];
        colors[i].descriptor = NRI_GET_IMPL(Descriptor, renderingDesc.colors[i].descriptor);
        colors[i].resolveDst = NRI_GET_IMPL(Descriptor, renderingDesc.colors[i].resolveDst);

        m_RenderTargets[i] = (DescriptorVal*)renderingDesc.colors[i].descriptor;
    }

    auto attachmentsDescImpl = renderingDesc;
    attachmentsDescImpl.colors = colors;
    attachmentsDescImpl.colorNum = renderingDesc.colorNum;
    attachmentsDescImpl.depth.descriptor = NRI_GET_IMPL(Descriptor, renderingDesc.depth.descriptor);
    attachmentsDescImpl.depth.resolveDst = NRI_GET_IMPL(Descriptor, renderingDesc.depth.resolveDst);
    attachmentsDescImpl.stencil.descriptor = NRI_GET_IMPL(Descriptor, renderingDesc.stencil.descriptor);
    attachmentsDescImpl.stencil.resolveDst = NRI_GET_IMPL(Descriptor, renderingDesc.stencil.resolveDst);
    attachmentsDescImpl.shadingRate = NRI_GET_IMPL(Descriptor, renderingDesc.shadingRate);

    if (renderingDesc.depth.descriptor) {
        const DescriptorVal& depthVal = *(DescriptorVal*)renderingDesc.depth.descriptor;
        NRI_RETURN_ON_FAILURE(&m_Device, depthVal.IsDepthStencilAttachment(), ReturnVoid(), "'depth.descriptor' is not a 'DEPTH_STENCIL_ATTACHMENT' descriptor");
    }
    if (renderingDesc.depth.resolveDst) {
        const DescriptorVal& resolveDstVal = *(DescriptorVal*)renderingDesc.depth.resolveDst;
        NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.depth.descriptor, ReturnVoid(), "'depth.resolveDst' is not NULL, but 'depth.descriptor' is NULL");
        NRI_RETURN_ON_FAILURE(&m_Device, resolveDstVal.IsDepthStencilAttachment(), ReturnVoid(), "'depth.resolveDst' is not a 'DEPTH_STENCIL_ATTACHMENT' descriptor");
        NRI_RETURN_ON_FAILURE(&m_Device, m_Device.GetFormatSupport(resolveDstVal.GetFormat()) & FormatSupportBits::MULTISAMPLE_RESOLVE, ReturnVoid(), "'depth.resolveDst' format does not support 'FormatSupportBits::MULTISAMPLE_RESOLVE'");
        // Without a separate "stencil" attachment the stencil plane is resolved with "depth.resolveOp"
        ResolveOp resolveOp = renderingDesc.depth.resolveOp;
        const DescriptorVal& depthVal = *(DescriptorVal*)renderingDesc.depth.descriptor;
        bool isStencilResolved = GetFormatProps(depthVal.GetFormat()).isStencil && !renderingDesc.stencil.descriptor;

        if (!ValidateResolveAttachmentDesc(m_Device, depthVal, resolveDstVal, isStencilResolved ? (PlaneBits::DEPTH | PlaneBits::STENCIL) : PlaneBits::DEPTH))
            return;
        if (resolveOp == ResolveOp::AVERAGE)
            NRI_RETURN_ON_FAILURE(&m_Device, !isStencilResolved, ReturnVoid(), "'depth.resolveOp': 'ResolveOp::AVERAGE' can't be used with a depth-stencil format without a separate 'stencil' attachment");

        NRI_RETURN_ON_FAILURE(&m_Device, IsResolveOpSupported(deviceDesc.resolve.attachment.depth, resolveOp), ReturnVoid(), "'depth.resolveOp': 'ResolveOp::%s' is not supported for depth (see 'resolve.attachment')", g_ResolveOpNames[(size_t)resolveOp]);

        if (isStencilResolved)
            NRI_RETURN_ON_FAILURE(&m_Device, IsResolveOpSupported(deviceDesc.resolve.attachment.stencil, resolveOp), ReturnVoid(), "'depth.resolveOp': 'ResolveOp::%s' is not supported for stencil, which is resolved with 'depth.resolveOp' (see 'resolve.attachment', or use a separate 'stencil' attachment)", g_ResolveOpNames[(size_t)resolveOp]);
    }
    if (renderingDesc.stencil.descriptor) {
        const DescriptorVal& stencilVal = *(DescriptorVal*)renderingDesc.stencil.descriptor;
        NRI_RETURN_ON_FAILURE(&m_Device, stencilVal.IsDepthStencilAttachment(), ReturnVoid(), "'stencil.descriptor' is not a 'DEPTH_STENCIL_ATTACHMENT' descriptor");
    }
    if (renderingDesc.stencil.resolveDst) {
        const DescriptorVal& resolveDstVal = *(DescriptorVal*)renderingDesc.stencil.resolveDst;
        NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.stencil.descriptor, ReturnVoid(), "'stencil.resolveDst' is not NULL, but 'stencil.descriptor' is NULL");
        NRI_RETURN_ON_FAILURE(&m_Device, resolveDstVal.IsDepthStencilAttachment(), ReturnVoid(), "'stencil.resolveDst' is not a 'DEPTH_STENCIL_ATTACHMENT' descriptor");
        NRI_RETURN_ON_FAILURE(&m_Device, m_Device.GetFormatSupport(resolveDstVal.GetFormat()) & FormatSupportBits::MULTISAMPLE_RESOLVE, ReturnVoid(), "'stencil.resolveDst' format does not support 'FormatSupportBits::MULTISAMPLE_RESOLVE'");
        if (!ValidateResolveAttachmentDesc(m_Device, *(const DescriptorVal*)renderingDesc.stencil.descriptor, resolveDstVal, PlaneBits::STENCIL))
            return;
        NRI_RETURN_ON_FAILURE(&m_Device, renderingDesc.stencil.resolveOp != ResolveOp::AVERAGE, ReturnVoid(), "'stencil.resolveOp': 'ResolveOp::AVERAGE' can't be used with stencil");
        NRI_RETURN_ON_FAILURE(&m_Device, IsResolveOpSupported(deviceDesc.resolve.attachment.stencil, renderingDesc.stencil.resolveOp), ReturnVoid(), "'stencil.resolveOp': 'ResolveOp::%s' is not supported for stencil (see 'resolve.attachment')", g_ResolveOpNames[(size_t)renderingDesc.stencil.resolveOp]);
    }

    // Depth and stencil of a depth-stencil format resolved with different ops or only one of them
    const Descriptor* depthStencilAttachment = renderingDesc.depth.descriptor ? renderingDesc.depth.descriptor : renderingDesc.stencil.descriptor;
    if (depthStencilAttachment && (renderingDesc.depth.resolveDst || renderingDesc.stencil.resolveDst)) {
        const FormatProps& formatProps = GetFormatProps(((const DescriptorVal*)depthStencilAttachment)->GetFormat());
        if (formatProps.isDepth && formatProps.isStencil) {
            bool isDepthResolved = renderingDesc.depth.descriptor && renderingDesc.depth.resolveDst;
            bool isStencilResolved = renderingDesc.stencil.descriptor ? renderingDesc.stencil.resolveDst != nullptr : isDepthResolved;

            if (isDepthResolved != isStencilResolved)
                NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.resolve.independentDepthStencilNone, ReturnVoid(), "only one of depth and stencil is resolved, but 'resolve.independentDepthStencilNone' is false");

            if (isDepthResolved && isStencilResolved && renderingDesc.stencil.descriptor && renderingDesc.depth.resolveOp != renderingDesc.stencil.resolveOp)
                NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.resolve.independentDepthStencil, ReturnVoid(), "depth and stencil are resolved with different ops, but 'resolve.independentDepthStencil' is false");
        }
    }

    Descriptor* depthStencil = renderingDesc.depth.descriptor ? renderingDesc.depth.descriptor : renderingDesc.stencil.descriptor;
    m_DepthStencil = depthStencil ? (DescriptorVal*)depthStencil : nullptr;

    m_RenderTargetNum = renderingDesc.colorNum;
    m_IsRenderPass = true;

    GetCoreInterfaceImpl().CmdBeginRendering(*GetImpl(), attachmentsDescImpl);
}

NRI_INLINE void CommandBufferVal::EndRendering() {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRenderPass, ReturnVoid(), "'CmdBeginRendering' has not been called");

    m_IsRenderPass = false;

    ResetAttachments();

    GetCoreInterfaceImpl().CmdEndRendering(*GetImpl());
}

NRI_INLINE void CommandBufferVal::SetVertexBuffers(uint32_t baseSlot, const VertexBufferDesc* vertexBufferDescs, uint32_t vertexBufferNum) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, baseSlot <= m_Device.GetDesc().shaderStage.vertex.streamMaxNum && vertexBufferNum <= (m_Device.GetDesc().shaderStage.vertex.streamMaxNum - baseSlot), ReturnVoid(), "the vertex buffer slot range exceeds 'shaderStage.vertex.streamMaxNum'");
    NRI_RETURN_ON_FAILURE(&m_Device, vertexBufferNum == 0 || vertexBufferDescs != nullptr, ReturnVoid(), "'vertexBufferDescs' is NULL");

    Scratch<VertexBufferDesc> vertexBufferDescsImpl = NRI_ALLOCATE_SCRATCH(m_Device, VertexBufferDesc, vertexBufferNum);
    for (uint32_t i = 0; i < vertexBufferNum; i++) {
        vertexBufferDescsImpl[i] = vertexBufferDescs[i];
        vertexBufferDescsImpl[i].buffer = NRI_GET_IMPL(Buffer, vertexBufferDescs[i].buffer);
    }

    GetCoreInterfaceImpl().CmdSetVertexBuffers(*GetImpl(), baseSlot, vertexBufferDescsImpl, vertexBufferNum);
}

NRI_INLINE void CommandBufferVal::SetIndexBuffer(const Buffer& buffer, uint64_t offset, IndexType indexType) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, indexType < IndexType::MAX_NUM, ReturnVoid(), "'indexType' is invalid");

    Buffer* bufferImpl = NRI_GET_IMPL(Buffer, &buffer);

    GetCoreInterfaceImpl().CmdSetIndexBuffer(*GetImpl(), *bufferImpl, offset, indexType);
}

NRI_INLINE void CommandBufferVal::SetPipelineLayout(BindPoint bindPoint, const PipelineLayout& pipelineLayout) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, bindPoint < BindPoint::MAX_NUM, ReturnVoid(), "'bindPoint' is invalid");
    NRI_RETURN_ON_FAILURE(&m_Device, bindPoint != BindPoint::INHERIT, ReturnVoid(), "'INHERIT' is not allowed");

    PipelineLayout* pipelineLayoutImpl = NRI_GET_IMPL(PipelineLayout, &pipelineLayout);

    m_PipelineLayout = (PipelineLayoutVal*)&pipelineLayout;
    ResetDescriptorSets();
    m_DescriptorSets.resize(m_PipelineLayout->GetPipelineLayoutDesc().descriptorSetNum, nullptr);

    GetCoreInterfaceImpl().CmdSetPipelineLayout(*GetImpl(), bindPoint, *pipelineLayoutImpl);
}

NRI_INLINE void CommandBufferVal::SetPipeline(const Pipeline& pipeline) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");

    Pipeline* pipelineImpl = NRI_GET_IMPL(Pipeline, &pipeline);

    m_Pipeline = (const PipelineVal*)&pipeline;

    GetCoreInterfaceImpl().CmdSetPipeline(*GetImpl(), *pipelineImpl);
}

NRI_INLINE void CommandBufferVal::SetDescriptorPool(const DescriptorPool& descriptorPool) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");

    const DescriptorPoolVal& descriptorPoolVal = (const DescriptorPoolVal&)descriptorPool;
    NRI_RETURN_ON_FAILURE(&m_Device, !descriptorPoolVal.IsCopySource(), ReturnVoid(), "'descriptorPool' must not have 'DescriptorPoolBits::COPY_SOURCE'");

    DescriptorPool* descriptorPoolImpl = NRI_GET_IMPL(DescriptorPool, &descriptorPool);

    GetCoreInterfaceImpl().CmdSetDescriptorPool(*GetImpl(), *descriptorPoolImpl);
}

NRI_INLINE void CommandBufferVal::SetDescriptorHeap(const DescriptorHeap& descriptorHeap) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_QueueType == QueueType::GRAPHICS || m_QueueType == QueueType::COMPUTE, ReturnVoid(), "the command buffer must belong to a GRAPHICS or COMPUTE queue");

    ResetDescriptorSets();

    m_Device.GetDescriptorHeapInterfaceImpl().CmdSetDescriptorHeap(*GetImpl(), descriptorHeap);
}

NRI_INLINE void CommandBufferVal::SetDescriptorSet(const SetDescriptorSetDesc& setDescriptorSetDesc) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_PipelineLayout, ReturnVoid(), "'SetPipelineLayout' has not been called");
    NRI_RETURN_ON_FAILURE(&m_Device, setDescriptorSetDesc.descriptorSet, ReturnVoid(), "'descriptorSet' is NULL");
    NRI_RETURN_ON_FAILURE(&m_Device, setDescriptorSetDesc.bindPoint < BindPoint::MAX_NUM, ReturnVoid(), "'bindPoint' is invalid");
    NRI_RETURN_ON_FAILURE(&m_Device, setDescriptorSetDesc.setIndex < m_DescriptorSets.size(), ReturnVoid(), "'setIndex=%u' is out of bounds", setDescriptorSetDesc.setIndex);

    const DescriptorSetVal& descriptorSetVal = *(DescriptorSetVal*)setDescriptorSetDesc.descriptorSet;
    NRI_RETURN_ON_FAILURE(&m_Device, !descriptorSetVal.IsCopySource(), ReturnVoid(), "'descriptorSet' must not be allocated from a pool with 'DescriptorPoolBits::COPY_SOURCE'");

    auto descriptorSetBindingDescImpl = setDescriptorSetDesc;
    descriptorSetBindingDescImpl.descriptorSet = NRI_GET_IMPL(DescriptorSet, setDescriptorSetDesc.descriptorSet);

    GetCoreInterfaceImpl().CmdSetDescriptorSet(*GetImpl(), descriptorSetBindingDescImpl);

    m_DescriptorSets[setDescriptorSetDesc.setIndex] = (DescriptorSetVal*)setDescriptorSetDesc.descriptorSet;
}

NRI_INLINE void CommandBufferVal::SetRootConstants(const SetRootConstantsDesc& setRootConstantsDesc) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    uint64_t offset = deviceDesc.graphicsAPI == GraphicsAPI::D3D11 ? (uint32_t)setRootConstantsDesc.offset : setRootConstantsDesc.offset;

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_PipelineLayout, ReturnVoid(), "'SetPipelineLayout' has not been called");
    NRI_RETURN_ON_FAILURE(&m_Device, setRootConstantsDesc.data, ReturnVoid(), "'data' is NULL");
    NRI_RETURN_ON_FAILURE(&m_Device, setRootConstantsDesc.size != 0, ReturnVoid(), "'size' is 0");
    NRI_RETURN_ON_FAILURE(&m_Device, offset == 0 || deviceDesc.features.rootConstantsOffset, ReturnVoid(), "Non-zero 'setRootConstantsDesc.offset' is not supported");
    NRI_RETURN_ON_FAILURE(&m_Device, setRootConstantsDesc.bindPoint < BindPoint::MAX_NUM, ReturnVoid(), "'bindPoint' is invalid");

    const PipelineLayoutDesc& pipelineLayoutDesc = m_PipelineLayout->GetPipelineLayoutDesc();
    NRI_RETURN_ON_FAILURE(&m_Device, setRootConstantsDesc.rootConstantIndex < pipelineLayoutDesc.rootConstantNum, ReturnVoid(), "'rootConstantIndex=%u' is out of bounds", setRootConstantsDesc.rootConstantIndex);

    const RootConstantDesc& rootConstantDesc = pipelineLayoutDesc.rootConstants[setRootConstantsDesc.rootConstantIndex];
    NRI_RETURN_ON_FAILURE(&m_Device, offset <= rootConstantDesc.size && setRootConstantsDesc.size <= rootConstantDesc.size - offset, ReturnVoid(), "'offset=%" PRIu64 "' + 'size=%u' must be <= root constant 'size=%u'", offset, setRootConstantsDesc.size, rootConstantDesc.size);
    NRI_RETURN_ON_FAILURE(&m_Device, IsAligned(offset, 4) && IsAligned(setRootConstantsDesc.size, 4), ReturnVoid(), "'offset=%" PRIu64 "' and 'size=%u' must be 4-byte aligned", offset, setRootConstantsDesc.size);

    auto setRootConstantsDescImpl = setRootConstantsDesc;
    setRootConstantsDescImpl.offset = offset;

    GetCoreInterfaceImpl().CmdSetRootConstants(*GetImpl(), setRootConstantsDescImpl);
}

NRI_INLINE void CommandBufferVal::SetRootDescriptor(const SetRootDescriptorDesc& setRootDescriptorDesc) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_PipelineLayout, ReturnVoid(), "'SetPipelineLayout' has not been called");
    NRI_RETURN_ON_FAILURE(&m_Device, setRootDescriptorDesc.descriptor, ReturnVoid(), "'descriptor' is NULL");
    NRI_RETURN_ON_FAILURE(&m_Device, setRootDescriptorDesc.bindPoint < BindPoint::MAX_NUM, ReturnVoid(), "'bindPoint' is invalid");

    const PipelineLayoutDesc& pipelineLayoutDesc = m_PipelineLayout->GetPipelineLayoutDesc();
    NRI_RETURN_ON_FAILURE(&m_Device, setRootDescriptorDesc.rootDescriptorIndex < pipelineLayoutDesc.rootDescriptorNum, ReturnVoid(), "'rootDescriptorIndex=%u' is out of bounds", setRootDescriptorDesc.rootDescriptorIndex);

    const DescriptorVal& descriptorVal = *(DescriptorVal*)setRootDescriptorDesc.descriptor;
    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    const RootDescriptorDesc& rootDescriptorDesc = pipelineLayoutDesc.rootDescriptors[setRootDescriptorDesc.rootDescriptorIndex];

    NRI_RETURN_ON_FAILURE(&m_Device, descriptorVal.CanBeRoot(), ReturnVoid(), "'descriptor' must be a non-typed buffer or an acceleration structure");
    NRI_RETURN_ON_FAILURE(&m_Device, descriptorVal.GetType() == rootDescriptorDesc.descriptorType, ReturnVoid(), "'descriptor' type doesn't match 'rootDescriptors[%u].descriptorType'", setRootDescriptorDesc.rootDescriptorIndex);

    if (!descriptorVal.IsConstantBuffer())
        NRI_RETURN_ON_FAILURE(&m_Device, setRootDescriptorDesc.offset == 0 || deviceDesc.features.nonConstantBufferRootDescriptorOffset, ReturnVoid(), "Non-zero 'setRootDescriptorDesc.offset' for non-'CONSTANT_BUFFER' descriptors requires 'features.nonConstantBufferRootDescriptorOffset'");

    if (rootDescriptorDesc.descriptorType != DescriptorType::ACCELERATION_STRUCTURE)
        NRI_RETURN_ON_FAILURE(&m_Device, setRootDescriptorDesc.offset <= descriptorVal.GetRootDescriptorOffsetMax(), ReturnVoid(), "'offset=%" PRIu64 "' must be <= maximum root descriptor 'offset=%" PRIu64 "'", setRootDescriptorDesc.offset, descriptorVal.GetRootDescriptorOffsetMax());

    auto rootDescriptorBindingDescImpl = setRootDescriptorDesc;
    rootDescriptorBindingDescImpl.descriptor = NRI_GET_IMPL(Descriptor, setRootDescriptorDesc.descriptor);

    GetCoreInterfaceImpl().CmdSetRootDescriptor(*GetImpl(), rootDescriptorBindingDescImpl);
}

NRI_INLINE void CommandBufferVal::Draw(const DrawDesc& drawDesc) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRenderPass, ReturnVoid(), "must be called inside 'CmdBeginRendering/CmdEndRendering'");

    GetCoreInterfaceImpl().CmdDraw(*GetImpl(), drawDesc);
}

NRI_INLINE void CommandBufferVal::DrawIndexed(const DrawIndexedDesc& drawIndexedDesc) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRenderPass, ReturnVoid(), "must be called inside 'CmdBeginRendering/CmdEndRendering'");

    GetCoreInterfaceImpl().CmdDrawIndexed(*GetImpl(), drawIndexedDesc);
}

NRI_INLINE void CommandBufferVal::DrawIndirect(const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRenderPass, ReturnVoid(), "must be called inside 'CmdBeginRendering/CmdEndRendering'");
    NRI_RETURN_ON_FAILURE(&m_Device, m_PipelineLayout, ReturnVoid(), "'SetPipelineLayout' has not been called");
    NRI_RETURN_ON_FAILURE(&m_Device, !countBuffer || deviceDesc.features.drawIndirectCount, ReturnVoid(), "'countBuffer' is not supported");

    const PipelineLayoutDesc& pipelineLayoutDesc = m_PipelineLayout->GetPipelineLayoutDesc();
    bool enableDrawParametersEmulation = IsDrawParametersEmulationEnabled(deviceDesc.graphicsAPI, pipelineLayoutDesc);
    uint32_t minStride = enableDrawParametersEmulation ? sizeof(DrawBaseDesc) : sizeof(DrawDesc);
    NRI_RETURN_ON_FAILURE(&m_Device, stride >= minStride, ReturnVoid(), "'stride' is too small, expected >= %u", minStride);
    NRI_RETURN_ON_FAILURE(&m_Device, (stride % 4) == 0, ReturnVoid(), "'stride' must be 4-byte aligned");

    Buffer* bufferImpl = NRI_GET_IMPL(Buffer, &buffer);
    Buffer* countBufferImpl = NRI_GET_IMPL(Buffer, countBuffer);

    GetCoreInterfaceImpl().CmdDrawIndirect(*GetImpl(), *bufferImpl, offset, drawNum, stride, countBufferImpl, countBufferOffset);
}

NRI_INLINE void CommandBufferVal::DrawIndexedIndirect(const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRenderPass, ReturnVoid(), "must be called inside 'CmdBeginRendering/CmdEndRendering'");
    NRI_RETURN_ON_FAILURE(&m_Device, m_PipelineLayout, ReturnVoid(), "'SetPipelineLayout' has not been called");
    NRI_RETURN_ON_FAILURE(&m_Device, !countBuffer || deviceDesc.features.drawIndirectCount, ReturnVoid(), "'countBuffer' is not supported");

    const PipelineLayoutDesc& pipelineLayoutDesc = m_PipelineLayout->GetPipelineLayoutDesc();
    bool enableDrawParametersEmulation = IsDrawParametersEmulationEnabled(deviceDesc.graphicsAPI, pipelineLayoutDesc);
    uint32_t minStride = enableDrawParametersEmulation ? sizeof(DrawIndexedBaseDesc) : sizeof(DrawIndexedDesc);
    NRI_RETURN_ON_FAILURE(&m_Device, stride >= minStride, ReturnVoid(), "'stride' is too small, expected >= %u", minStride);
    NRI_RETURN_ON_FAILURE(&m_Device, (stride % 4) == 0, ReturnVoid(), "'stride' must be 4-byte aligned");

    Buffer* bufferImpl = NRI_GET_IMPL(Buffer, &buffer);
    Buffer* countBufferImpl = NRI_GET_IMPL(Buffer, countBuffer);

    GetCoreInterfaceImpl().CmdDrawIndexedIndirect(*GetImpl(), *bufferImpl, offset, drawNum, stride, countBufferImpl, countBufferOffset);
}

NRI_INLINE void CommandBufferVal::CopyBuffer(Buffer& dstBuffer, uint64_t dstOffset, const Buffer& srcBuffer, uint64_t srcOffset, uint64_t size) {
    const BufferDesc& dstDesc = ((BufferVal&)dstBuffer).GetDesc();
    const BufferDesc& srcDesc = ((BufferVal&)srcBuffer).GetDesc();

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");
    if (size == WHOLE_SIZE) {
        NRI_RETURN_ON_FAILURE(&m_Device, dstOffset == 0, ReturnVoid(), "'WHOLE_SIZE' is used but 'dstOffset' is not 0");
        NRI_RETURN_ON_FAILURE(&m_Device, srcOffset == 0, ReturnVoid(), "'WHOLE_SIZE' is used but 'srcOffset' is not 0");
        NRI_RETURN_ON_FAILURE(&m_Device, dstDesc.size == srcDesc.size, ReturnVoid(), "'WHOLE_SIZE' is used but 'dstBuffer' and 'srcBuffer' have different sizes");
    } else {
        NRI_RETURN_ON_FAILURE(&m_Device, srcOffset <= srcDesc.size && size <= (srcDesc.size - srcOffset), ReturnVoid(), "'srcOffset + size' > srcBuffer.size");
        NRI_RETURN_ON_FAILURE(&m_Device, dstOffset <= dstDesc.size && size <= (dstDesc.size - dstOffset), ReturnVoid(), "'dstOffset + size' > dstBuffer.size");
    }

    Buffer* dstBufferImpl = NRI_GET_IMPL(Buffer, &dstBuffer);
    Buffer* srcBufferImpl = NRI_GET_IMPL(Buffer, &srcBuffer);

    GetCoreInterfaceImpl().CmdCopyBuffer(*GetImpl(), *dstBufferImpl, dstOffset, *srcBufferImpl, srcOffset, size);
}

NRI_INLINE void CommandBufferVal::CopyTexture(Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");

    const TextureDesc& dstDesc = ((TextureVal&)dstTexture).GetDesc();
    const TextureDesc& srcDesc = ((TextureVal&)srcTexture).GetDesc();
    PlaneBits srcPlanes = GetRegionPlanes(srcDesc.format, srcRegion);
    PlaneBits dstPlanes = GetRegionPlanes(dstDesc.format, dstRegion);
    NRI_RETURN_ON_FAILURE(&m_Device, AreRegionPlanesValid(srcDesc.format, srcPlanes), ReturnVoid(), "'srcRegion->planes' is empty or has planes missing in the source format");
    NRI_RETURN_ON_FAILURE(&m_Device, AreRegionPlanesValid(dstDesc.format, dstPlanes), ReturnVoid(), "'dstRegion->planes' is empty or has planes missing in the destination format");

    if (dstRegion || srcRegion) {
        constexpr PlaneBits planarPlanes = PlaneBits::PLANE_0 | PlaneBits::PLANE_1;
        NRI_RETURN_ON_FAILURE(&m_Device, m_Device.GetDesc().graphicsAPI != GraphicsAPI::D3D11 || !((srcPlanes | dstPlanes) & planarPlanes), ReturnVoid(), "D3D11 multi-planar regional copies are unsupported; use whole-resource copies");
        NRI_RETURN_ON_FAILURE(&m_Device, (srcPlanes & planarPlanes) != (uint8_t)planarPlanes && (dstPlanes & planarPlanes) != (uint8_t)planarPlanes, ReturnVoid(), "regional multi-planar copies must select one plane in each region");
    }

    Texture* dstTextureImpl = NRI_GET_IMPL(Texture, &dstTexture);
    Texture* srcTextureImpl = NRI_GET_IMPL(Texture, &srcTexture);

    GetCoreInterfaceImpl().CmdCopyTexture(*GetImpl(), *dstTextureImpl, dstRegion, *srcTextureImpl, srcRegion);
}

NRI_INLINE void CommandBufferVal::UploadBufferToTexture(Texture& dstTexture, const TextureRegionDesc& dstRegion, const Buffer& srcBuffer, const TextureDataLayoutDesc& srcDataLayout) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");

    Texture* dstTextureImpl = NRI_GET_IMPL(Texture, &dstTexture);
    Buffer* srcBufferImpl = NRI_GET_IMPL(Buffer, &srcBuffer);

    GetCoreInterfaceImpl().CmdUploadBufferToTexture(*GetImpl(), *dstTextureImpl, dstRegion, *srcBufferImpl, srcDataLayout);
}

NRI_INLINE void CommandBufferVal::ReadbackTextureToBuffer(Buffer& dstBuffer, const TextureDataLayoutDesc& dstDataLayout, const Texture& srcTexture, const TextureRegionDesc& srcRegion) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");

    Buffer* dstBufferImpl = NRI_GET_IMPL(Buffer, &dstBuffer);
    Texture* srcTextureImpl = NRI_GET_IMPL(Texture, &srcTexture);

    GetCoreInterfaceImpl().CmdReadbackTextureToBuffer(*GetImpl(), *dstBufferImpl, dstDataLayout, *srcTextureImpl, srcRegion);
}

NRI_INLINE void CommandBufferVal::ZeroBuffer(Buffer& buffer, uint64_t offset, uint64_t size) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");

    const BufferDesc& bufferDesc = ((BufferVal&)buffer).GetDesc();
    if (size == WHOLE_SIZE) {
        NRI_RETURN_ON_FAILURE(&m_Device, offset == 0, ReturnVoid(), "'WHOLE_SIZE' is used but 'offset' is not 0");
    } else {
        NRI_RETURN_ON_FAILURE(&m_Device, offset <= bufferDesc.size && size <= (bufferDesc.size - offset), ReturnVoid(), "'offset + size' > buffer.size");
    }

    uint64_t resolvedSize = size == WHOLE_SIZE ? bufferDesc.size : size;
    NRI_RETURN_ON_FAILURE(&m_Device, IsAligned(offset, 4), ReturnVoid(), "'offset=%" PRIu64 "' must be 4-byte aligned", offset);
    NRI_RETURN_ON_FAILURE(&m_Device, IsAligned(resolvedSize, 4), ReturnVoid(), "'resolved size=%" PRIu64 "' must be 4-byte aligned", resolvedSize);

    Buffer* bufferImpl = NRI_GET_IMPL(Buffer, &buffer);

    GetCoreInterfaceImpl().CmdZeroBuffer(*GetImpl(), *bufferImpl, offset, size);
}

NRI_INLINE void CommandBufferVal::ResolveTexture(Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion, ResolveOp resolveOp) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");
    NRI_RETURN_ON_FAILURE(&m_Device, resolveOp < ResolveOp::MAX_NUM, ReturnVoid(), "'resolveOp' is invalid");

    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    const TextureDesc& dstDesc = ((TextureVal&)dstTexture).GetDesc();
    const TextureDesc& srcDesc = ((TextureVal&)srcTexture).GetDesc();
    NRI_RETURN_ON_FAILURE(&m_Device, srcDesc.sampleNum > 1 && dstDesc.sampleNum == 1, ReturnVoid(), "'srcTexture' must be multisampled and 'dstTexture' must be single-sampled");
    NRI_RETURN_ON_FAILURE(&m_Device, srcDesc.format == dstDesc.format, ReturnVoid(), "'srcTexture' and 'dstTexture' formats must match");

    if (!dstRegion && !srcRegion)
        NRI_RETURN_ON_FAILURE(&m_Device, srcDesc.layerNum == dstDesc.layerNum, ReturnVoid(), "'layerNum' mismatch for a whole-texture resolve");

    NRI_RETURN_ON_FAILURE(&m_Device, m_Device.GetFormatSupport(dstDesc.format) & FormatSupportBits::MULTISAMPLE_RESOLVE, ReturnVoid(), "'dstTexture' format does not support 'FormatSupportBits::MULTISAMPLE_RESOLVE'");
    NRI_RETURN_ON_FAILURE(&m_Device, m_Device.GetFormatSupport(srcDesc.format) & FormatSupportBits::MULTISAMPLE_RESOLVE, ReturnVoid(), "'srcTexture' format does not support 'FormatSupportBits::MULTISAMPLE_RESOLVE'");

    if (!deviceDesc.features.regionResolve)
        NRI_RETURN_ON_FAILURE(&m_Device, !dstRegion && !srcRegion, ReturnVoid(), "region(s) are specified, but 'features.regionResolve' is false");
    // A missing region covers all planes
    PlaneBits srcPlanes = GetRegionPlanes(srcDesc.format, srcRegion);
    PlaneBits dstPlanes = GetRegionPlanes(dstDesc.format, dstRegion);
    NRI_RETURN_ON_FAILURE(&m_Device, AreRegionPlanesValid(srcDesc.format, srcPlanes), ReturnVoid(), "'srcRegion->planes' is empty or has planes missing in the source format");
    NRI_RETURN_ON_FAILURE(&m_Device, AreRegionPlanesValid(dstDesc.format, dstPlanes), ReturnVoid(), "'dstRegion->planes' is empty or has planes missing in the destination format");
    NRI_RETURN_ON_FAILURE(&m_Device, srcPlanes == dstPlanes, ReturnVoid(), "source and destination must resolve the same planes");

    if (resolveOp == ResolveOp::AVERAGE)
        NRI_RETURN_ON_FAILURE(&m_Device, IsAverageResolvable(srcDesc.format, srcRegion ? srcRegion->planes : PlaneBits::ALL), ReturnVoid(), "'ResolveOp::AVERAGE' can't be used with integer or stencil formats");

    const FormatProps& formatProps = GetFormatProps(srcDesc.format);
    const char* opName = g_ResolveOpNames[(size_t)resolveOp];
    if (!formatProps.isDepth && !formatProps.isStencil)
        NRI_RETURN_ON_FAILURE(&m_Device, IsResolveOpSupported(GetColorResolveOps(deviceDesc.resolve.command, srcDesc.format), resolveOp), ReturnVoid(), "'ResolveOp::%s' is not supported for this format (see 'resolve.command')", opName);

    if (srcPlanes & PlaneBits::DEPTH)
        NRI_RETURN_ON_FAILURE(&m_Device, IsResolveOpSupported(deviceDesc.resolve.command.depth, resolveOp), ReturnVoid(), "'ResolveOp::%s' is not supported for depth (see 'resolve.command')", opName);

    if (srcPlanes & PlaneBits::STENCIL)
        NRI_RETURN_ON_FAILURE(&m_Device, IsResolveOpSupported(deviceDesc.resolve.command.stencil, resolveOp), ReturnVoid(), "'ResolveOp::%s' is not supported for stencil (see 'resolve.command')", opName);

    // Only one plane of a depth-stencil format
    if (formatProps.isDepth && formatProps.isStencil && srcPlanes != (PlaneBits::DEPTH | PlaneBits::STENCIL))
        NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.resolve.independentDepthStencilNone, ReturnVoid(), "only one of depth and stencil is resolved, but 'resolve.independentDepthStencilNone' is false");

    Texture* dstTextureImpl = NRI_GET_IMPL(Texture, &dstTexture);
    Texture* srcTextureImpl = NRI_GET_IMPL(Texture, &srcTexture);

    GetCoreInterfaceImpl().CmdResolveTexture(*GetImpl(), *dstTextureImpl, dstRegion, *srcTextureImpl, srcRegion, resolveOp);
}

NRI_INLINE void CommandBufferVal::Dispatch(const DispatchDesc& dispatchDesc) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");

    GetCoreInterfaceImpl().CmdDispatch(*GetImpl(), dispatchDesc);
}

NRI_INLINE void CommandBufferVal::DispatchIndirect(const Buffer& buffer, uint64_t offset) {
    const BufferDesc& bufferDesc = ((BufferVal&)buffer).GetDesc();

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");
    NRI_RETURN_ON_FAILURE(&m_Device, offset < bufferDesc.size, ReturnVoid(), "offset is greater than the buffer size");

    Buffer* bufferImpl = NRI_GET_IMPL(Buffer, &buffer);
    GetCoreInterfaceImpl().CmdDispatchIndirect(*GetImpl(), *bufferImpl, offset);
}

NRI_INLINE void CommandBufferVal::Barrier(const BarrierDesc& barrierDesc) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");

    // Inside rendering only "Layout::INPUT_ATTACHMENT" access transitions are allowed
    if (m_IsRenderPass) {
        NRI_RETURN_ON_FAILURE(&m_Device, barrierDesc.globalNum == 0 && barrierDesc.bufferNum == 0, ReturnVoid(), "only texture barriers are allowed inside 'CmdBeginRendering/CmdEndRendering'");

        for (uint32_t i = 0; i < barrierDesc.textureNum; i++) {
            const TextureBarrierDesc& textureBarrier = barrierDesc.textures[i];
            NRI_RETURN_ON_FAILURE(&m_Device, textureBarrier.before.layout == Layout::INPUT_ATTACHMENT && textureBarrier.after.layout == Layout::INPUT_ATTACHMENT, ReturnVoid(), "'textures[%u]': only 'Layout::INPUT_ATTACHMENT' access transitions are allowed inside 'CmdBeginRendering/CmdEndRendering'", i);
        }
    }

    for (uint32_t i = 0; i < barrierDesc.bufferNum; i++) {
        if (!ValidateBufferBarrierDesc(m_Device, i, barrierDesc.buffers[i]))
            return;
    }

    for (uint32_t i = 0; i < barrierDesc.textureNum; i++) {
        if (!ValidateTextureBarrierDesc(m_Device, i, barrierDesc.textures[i]))
            return;
    }

    Scratch<BufferBarrierDesc> buffers = NRI_ALLOCATE_SCRATCH(m_Device, BufferBarrierDesc, barrierDesc.bufferNum);
    if (barrierDesc.bufferNum > 0) {
        memcpy(buffers, barrierDesc.buffers, sizeof(BufferBarrierDesc) * barrierDesc.bufferNum);

        for (uint32_t i = 0; i < barrierDesc.bufferNum; i++) {
            buffers[i].buffer = NRI_GET_IMPL(Buffer, barrierDesc.buffers[i].buffer);
            buffers[i].srcQueue = barrierDesc.buffers[i].srcQueue == EXTERNAL_QUEUE ? EXTERNAL_QUEUE : NRI_GET_IMPL(Queue, barrierDesc.buffers[i].srcQueue);
            buffers[i].dstQueue = barrierDesc.buffers[i].dstQueue == EXTERNAL_QUEUE ? EXTERNAL_QUEUE : NRI_GET_IMPL(Queue, barrierDesc.buffers[i].dstQueue);
        }
    }

    Scratch<TextureBarrierDesc> textures = NRI_ALLOCATE_SCRATCH(m_Device, TextureBarrierDesc, barrierDesc.textureNum);
    if (barrierDesc.textureNum > 0) {
        memcpy(textures, barrierDesc.textures, sizeof(TextureBarrierDesc) * barrierDesc.textureNum);

        for (uint32_t i = 0; i < barrierDesc.textureNum; i++) {
            textures[i].texture = NRI_GET_IMPL(Texture, barrierDesc.textures[i].texture);
            textures[i].srcQueue = barrierDesc.textures[i].srcQueue == EXTERNAL_QUEUE ? EXTERNAL_QUEUE : NRI_GET_IMPL(Queue, barrierDesc.textures[i].srcQueue);
            textures[i].dstQueue = barrierDesc.textures[i].dstQueue == EXTERNAL_QUEUE ? EXTERNAL_QUEUE : NRI_GET_IMPL(Queue, barrierDesc.textures[i].dstQueue);
        }
    }

    auto barrierGroupDescImpl = barrierDesc;
    barrierGroupDescImpl.buffers = buffers;
    barrierGroupDescImpl.textures = textures;

    GetCoreInterfaceImpl().CmdBarrier(*GetImpl(), barrierGroupDescImpl);
}

NRI_INLINE void CommandBufferVal::BeginQuery(QueryPool& queryPool, uint32_t offset) {
    QueryPoolVal& queryPoolVal = (QueryPoolVal&)queryPool;

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    QueryType queryType = queryPoolVal.GetQueryType();
    NRI_RETURN_ON_FAILURE(&m_Device, queryType != QueryType::TIMESTAMP && queryType != QueryType::TIMESTAMP_COPY_QUEUE, ReturnVoid(), "'BeginQuery' is not supported for timestamp queries");

    if (!queryPoolVal.IsImported())
        NRI_RETURN_ON_FAILURE(&m_Device, offset < queryPoolVal.GetQueryNum(), ReturnVoid(), "'offset=%u' is out of range", offset);

    QueryPool* queryPoolImpl = NRI_GET_IMPL(QueryPool, &queryPool);
    GetCoreInterfaceImpl().CmdBeginQuery(*GetImpl(), *queryPoolImpl, offset);
}

NRI_INLINE void CommandBufferVal::EndQuery(QueryPool& queryPool, uint32_t offset) {
    QueryPoolVal& queryPoolVal = (QueryPoolVal&)queryPool;

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");

    if (!queryPoolVal.IsImported())
        NRI_RETURN_ON_FAILURE(&m_Device, offset < queryPoolVal.GetQueryNum(), ReturnVoid(), "'offset=%u' is out of range", offset);

    QueryPool* queryPoolImpl = NRI_GET_IMPL(QueryPool, &queryPool);
    GetCoreInterfaceImpl().CmdEndQuery(*GetImpl(), *queryPoolImpl, offset);
}

NRI_INLINE void CommandBufferVal::CopyQueries(const QueryPool& queryPool, uint32_t offset, uint32_t num, Buffer& dstBuffer, uint64_t dstOffset) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");

    const QueryPoolVal& queryPoolVal = (QueryPoolVal&)queryPool;
    if (queryPoolVal.GetQueryType() == QueryType::TIMESTAMP_COPY_QUEUE) {
        bool resolveOnCopyQueue = m_Device.GetDesc().other.timestampCopyQueueResolveOnCopyQueue;
        bool validQueue = resolveOnCopyQueue ? m_QueueType == QueueType::COPY : (m_QueueType == QueueType::GRAPHICS || m_QueueType == QueueType::COMPUTE);
        NRI_RETURN_ON_FAILURE(&m_Device, validQueue, ReturnVoid(), "the command buffer queue cannot resolve 'TIMESTAMP_COPY_QUEUE' queries");
    } else if (queryPoolVal.GetQueryType() == QueryType::TIMESTAMP)
        NRI_RETURN_ON_FAILURE(&m_Device, m_QueueType == QueueType::GRAPHICS || m_QueueType == QueueType::COMPUTE, ReturnVoid(), "the command buffer must belong to a 'GRAPHICS' or 'COMPUTE' queue");

    if (!queryPoolVal.IsImported())
        NRI_RETURN_ON_FAILURE(&m_Device, offset <= queryPoolVal.GetQueryNum() && num <= (queryPoolVal.GetQueryNum() - offset), ReturnVoid(), "'offset=%u' + 'num=%u' is out of range", offset, num);

    QueryPool* queryPoolImpl = NRI_GET_IMPL(QueryPool, &queryPool);
    Buffer* dstBufferImpl = NRI_GET_IMPL(Buffer, &dstBuffer);

    GetCoreInterfaceImpl().CmdCopyQueries(*GetImpl(), *queryPoolImpl, offset, num, *dstBufferImpl, dstOffset);
}

NRI_INLINE void CommandBufferVal::ResetQueries(QueryPool& queryPool, uint32_t offset, uint32_t num) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_QueueType != QueueType::COPY, ReturnVoid(), "the command buffer must not belong to a COPY queue");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");

    QueryPoolVal& queryPoolVal = (QueryPoolVal&)queryPool;
    if (!queryPoolVal.IsImported())
        NRI_RETURN_ON_FAILURE(&m_Device, offset <= queryPoolVal.GetQueryNum() && num <= (queryPoolVal.GetQueryNum() - offset), ReturnVoid(), "'offset=%u' + 'num=%u' is out of range", offset, num);

    QueryPool* queryPoolImpl = NRI_GET_IMPL(QueryPool, &queryPool);
    GetCoreInterfaceImpl().CmdResetQueries(*GetImpl(), *queryPoolImpl, offset, num);
}

NRI_INLINE void CommandBufferVal::BeginAnnotation(const char* name, uint32_t bgra) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");

    m_AnnotationStack++;
    GetCoreInterfaceImpl().CmdBeginAnnotation(*GetImpl(), name, bgra);
}

NRI_INLINE void CommandBufferVal::EndAnnotation() {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");

    GetCoreInterfaceImpl().CmdEndAnnotation(*GetImpl());
    m_AnnotationStack--;
}

NRI_INLINE void CommandBufferVal::Annotation(const char* name, uint32_t bgra) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");

    GetCoreInterfaceImpl().CmdAnnotation(*GetImpl(), name, bgra);
}

NRI_INLINE void CommandBufferVal::BuildTopLevelAccelerationStructure(const BuildTopLevelAccelerationStructureDesc* buildTopLevelAccelerationStructureDescs, uint32_t buildTopLevelAccelerationStructureDescNum) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");

    Scratch<BuildTopLevelAccelerationStructureDesc> buildTopLevelAccelerationStructureDescsImpl = NRI_ALLOCATE_SCRATCH(m_Device, BuildTopLevelAccelerationStructureDesc, buildTopLevelAccelerationStructureDescNum);

    for (uint32_t i = 0; i < buildTopLevelAccelerationStructureDescNum; i++) {
        const BuildTopLevelAccelerationStructureDesc& in = buildTopLevelAccelerationStructureDescs[i];
        const BufferVal* instanceBufferVal = (BufferVal*)in.instanceBuffer;
        const BufferVal* scratchBufferVal = (BufferVal*)in.scratchBuffer;

        NRI_RETURN_ON_FAILURE(&m_Device, in.dst, ReturnVoid(), "'[%u].dst' is NULL", i);
        NRI_RETURN_ON_FAILURE(&m_Device, in.instanceBuffer, ReturnVoid(), "'[%u].instanceBuffer' is NULL", i);
        NRI_RETURN_ON_FAILURE(&m_Device, in.scratchBuffer, ReturnVoid(), "'[%u].scratchBuffer' is NULL", i);
        NRI_RETURN_ON_FAILURE(&m_Device, in.instanceOffset <= instanceBufferVal->GetDesc().size, ReturnVoid(), "'[%u].instanceOffset=%" PRIu64 "' is out of bounds", i, in.instanceOffset);
        NRI_RETURN_ON_FAILURE(&m_Device, in.scratchOffset <= scratchBufferVal->GetDesc().size, ReturnVoid(), "'[%u].scratchOffset=%" PRIu64 "' is out of bounds", i, in.scratchOffset);

        const AccelerationStructureVal& dstVal = *(AccelerationStructureVal*)in.dst;
        if (dstVal.GetType() != AccelerationStructureType::MAX_NUM) {
            NRI_RETURN_ON_FAILURE(&m_Device, dstVal.GetType() == AccelerationStructureType::TOP_LEVEL, ReturnVoid(), "'[%u].dst' is not a top level acceleration structure", i);
            NRI_RETURN_ON_FAILURE(&m_Device, in.instanceNum <= dstVal.GetGeometryOrInstanceNum(), ReturnVoid(), "'[%u].instanceNum=%u' exceeds 'geometryOrInstanceNum=%u' used at creation", i, in.instanceNum, dstVal.GetGeometryOrInstanceNum());

            if (in.src)
                NRI_RETURN_ON_FAILURE(&m_Device, dstVal.GetFlags() & AccelerationStructureBits::ALLOW_UPDATE, ReturnVoid(), "'[%u].src' is provided (update), but 'dst' is not created with 'ALLOW_UPDATE'", i);
        }

        if (in.src) {
            const AccelerationStructureVal& srcVal = *(AccelerationStructureVal*)in.src;
            if (srcVal.GetType() != AccelerationStructureType::MAX_NUM) {
                NRI_RETURN_ON_FAILURE(&m_Device, srcVal.GetType() == AccelerationStructureType::TOP_LEVEL, ReturnVoid(), "'[%u].src' is not a top level acceleration structure", i);
                NRI_RETURN_ON_FAILURE(&m_Device, srcVal.GetFlags() & AccelerationStructureBits::ALLOW_UPDATE, ReturnVoid(), "'[%u].src' is not created with 'ALLOW_UPDATE'", i);
            }
        }

        auto& out = buildTopLevelAccelerationStructureDescsImpl[i];
        out = in;
        out.dst = NRI_GET_IMPL(AccelerationStructure, in.dst);
        out.src = NRI_GET_IMPL(AccelerationStructure, in.src);
        out.instanceBuffer = NRI_GET_IMPL(Buffer, in.instanceBuffer);
        out.scratchBuffer = NRI_GET_IMPL(Buffer, in.scratchBuffer);
    }

    GetRayTracingInterfaceImpl().CmdBuildTopLevelAccelerationStructures(*GetImpl(), buildTopLevelAccelerationStructureDescsImpl, buildTopLevelAccelerationStructureDescNum);
}

NRI_INLINE void CommandBufferVal::BuildBottomLevelAccelerationStructure(const BuildBottomLevelAccelerationStructureDesc* buildBottomLevelAccelerationStructureDescs, uint32_t buildBottomLevelAccelerationStructureDescNum) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");

    uint32_t geometryTotalNum = 0;
    uint32_t micromapTotalNum = 0;

    for (uint32_t i = 0; i < buildBottomLevelAccelerationStructureDescNum; i++) {
        const BuildBottomLevelAccelerationStructureDesc& desc = buildBottomLevelAccelerationStructureDescs[i];

        NRI_RETURN_ON_FAILURE(&m_Device, desc.geometries, ReturnVoid(), "'[%u].geometries' is NULL", i);

        for (uint32_t j = 0; j < desc.geometryNum; j++) {
            const BottomLevelGeometryDesc& geometry = desc.geometries[j];
            NRI_RETURN_ON_FAILURE(&m_Device, geometry.type < BottomLevelGeometryType::MAX_NUM, ReturnVoid(), "'[%u].geometries[%u].type' is invalid", i, j);

            if (geometry.type == BottomLevelGeometryType::TRIANGLES) {
                NRI_RETURN_ON_FAILURE(&m_Device, geometry.triangles.vertexBuffer != HAS_BUFFER, ReturnVoid(), "'[%u].geometries[%u].triangles.vertexBuffer' is HAS_BUFFER (only allowed in 'AccelerationStructureDesc')", i, j);
                NRI_RETURN_ON_FAILURE(&m_Device, geometry.triangles.indexBuffer != HAS_BUFFER, ReturnVoid(), "'[%u].geometries[%u].triangles.indexBuffer' is HAS_BUFFER (only allowed in 'AccelerationStructureDesc')", i, j);
                NRI_RETURN_ON_FAILURE(&m_Device, geometry.triangles.transformBuffer != HAS_BUFFER, ReturnVoid(), "'[%u].geometries[%u].triangles.transformBuffer' is HAS_BUFFER (only allowed in 'AccelerationStructureDesc')", i, j);
                NRI_RETURN_ON_FAILURE(&m_Device, geometry.triangles.vertexFormat < Format::MAX_NUM, ReturnVoid(), "'[%u].geometries[%u].triangles.vertexFormat' is invalid", i, j);
                NRI_RETURN_ON_FAILURE(&m_Device, geometry.triangles.indexType < IndexType::MAX_NUM, ReturnVoid(), "'[%u].geometries[%u].triangles.indexType' is invalid", i, j);

                if (geometry.triangles.micromap) {
                    NRI_RETURN_ON_FAILURE(&m_Device, geometry.triangles.micromap->indexBuffer != HAS_BUFFER, ReturnVoid(), "'[%u].geometries[%u].triangles.micromap->indexBuffer' is HAS_BUFFER (only allowed in 'AccelerationStructureDesc')", i, j);
                    NRI_RETURN_ON_FAILURE(&m_Device, m_Device.GetDesc().tiers.rayTracing >= 3, ReturnVoid(), "'[%u].geometries[%u].triangles.micromap' requires 'tiers.rayTracing >= 3'", i, j);
                    NRI_RETURN_ON_FAILURE(&m_Device, geometry.triangles.micromap->indexType < IndexType::MAX_NUM, ReturnVoid(), "'[%u].geometries[%u].triangles.micromap->indexType' is invalid", i, j);
                }
            } else
                NRI_RETURN_ON_FAILURE(&m_Device, geometry.aabbs.buffer != HAS_BUFFER, ReturnVoid(), "'[%u].geometries[%u].aabbs.buffer' is HAS_BUFFER (only allowed in 'AccelerationStructureDesc')", i, j);

            if (geometry.type == BottomLevelGeometryType::TRIANGLES && geometry.triangles.micromap)
                micromapTotalNum++;
        }

        geometryTotalNum += desc.geometryNum;
    }

    Scratch<BuildBottomLevelAccelerationStructureDesc> buildBottomLevelAccelerationStructureDescsImpl = NRI_ALLOCATE_SCRATCH(m_Device, BuildBottomLevelAccelerationStructureDesc, buildBottomLevelAccelerationStructureDescNum);
    Scratch<BottomLevelGeometryDesc> geometriesImplScratch = NRI_ALLOCATE_SCRATCH(m_Device, BottomLevelGeometryDesc, geometryTotalNum);
    Scratch<BottomLevelTrianglesMicromapDesc> micromapsImplScratch = NRI_ALLOCATE_SCRATCH(m_Device, BottomLevelTrianglesMicromapDesc, micromapTotalNum);
    BottomLevelGeometryDesc* geometriesImpl = geometriesImplScratch;
    BottomLevelTrianglesMicromapDesc* micromapsImpl = micromapsImplScratch;
    for (uint32_t i = 0; i < buildBottomLevelAccelerationStructureDescNum; i++) {
        const BuildBottomLevelAccelerationStructureDesc& in = buildBottomLevelAccelerationStructureDescs[i];
        const BufferVal* scratchBufferVal = (BufferVal*)in.scratchBuffer;

        NRI_RETURN_ON_FAILURE(&m_Device, in.dst, ReturnVoid(), "'[%u].dst' is NULL", i);
        NRI_RETURN_ON_FAILURE(&m_Device, in.scratchBuffer, ReturnVoid(), "'[%u].scratchBuffer' is NULL", i);
        NRI_RETURN_ON_FAILURE(&m_Device, in.geometries, ReturnVoid(), "'[%u].geometries' is NULL", i);
        NRI_RETURN_ON_FAILURE(&m_Device, in.scratchOffset <= scratchBufferVal->GetDesc().size, ReturnVoid(), "'[%u].scratchOffset=%" PRIu64 "' is out of bounds", i, in.scratchOffset);

        const AccelerationStructureVal& dstVal = *(AccelerationStructureVal*)in.dst;
        if (dstVal.GetType() != AccelerationStructureType::MAX_NUM) {
            NRI_RETURN_ON_FAILURE(&m_Device, dstVal.GetType() == AccelerationStructureType::BOTTOM_LEVEL, ReturnVoid(), "'[%u].dst' is not a bottom level acceleration structure", i);

            if (in.src)
                NRI_RETURN_ON_FAILURE(&m_Device, dstVal.GetFlags() & AccelerationStructureBits::ALLOW_UPDATE, ReturnVoid(), "'[%u].src' is provided (update), but 'dst' is not created with 'ALLOW_UPDATE'", i);
        }

        if (in.src) {
            const AccelerationStructureVal& srcVal = *(AccelerationStructureVal*)in.src;
            if (srcVal.GetType() != AccelerationStructureType::MAX_NUM) {
                NRI_RETURN_ON_FAILURE(&m_Device, srcVal.GetType() == AccelerationStructureType::BOTTOM_LEVEL, ReturnVoid(), "'[%u].src' is not a bottom level acceleration structure", i);
                NRI_RETURN_ON_FAILURE(&m_Device, srcVal.GetFlags() & AccelerationStructureBits::ALLOW_UPDATE, ReturnVoid(), "'[%u].src' is not created with 'ALLOW_UPDATE'", i);
            }
        }

        auto& out = buildBottomLevelAccelerationStructureDescsImpl[i];
        out = in;
        out.dst = NRI_GET_IMPL(AccelerationStructure, in.dst);
        out.src = NRI_GET_IMPL(AccelerationStructure, in.src);
        out.geometries = geometriesImpl;
        out.scratchBuffer = NRI_GET_IMPL(Buffer, in.scratchBuffer);

        ConvertBottomLevelGeometries(in.geometries, in.geometryNum, geometriesImpl, micromapsImpl);
    }

    GetRayTracingInterfaceImpl().CmdBuildBottomLevelAccelerationStructures(*GetImpl(), buildBottomLevelAccelerationStructureDescsImpl, buildBottomLevelAccelerationStructureDescNum);
}

NRI_INLINE void CommandBufferVal::BuildMicromaps(const BuildMicromapDesc* buildMicromapDescs, uint32_t buildMicromapDescNum) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");

    Scratch<BuildMicromapDesc> buildMicromapDescsImpl = NRI_ALLOCATE_SCRATCH(m_Device, BuildMicromapDesc, buildMicromapDescNum);

    for (uint32_t i = 0; i < buildMicromapDescNum; i++) {
        const BuildMicromapDesc& in = buildMicromapDescs[i];
        const BufferVal* dataBufferVal = (BufferVal*)in.dataBuffer;
        const BufferVal* triangleBufferVal = (BufferVal*)in.triangleBuffer;
        const BufferVal* scratchBufferVal = (BufferVal*)in.scratchBuffer;

        NRI_RETURN_ON_FAILURE(&m_Device, in.dst, ReturnVoid(), "'[%u].dst' is NULL", i);
        NRI_RETURN_ON_FAILURE(&m_Device, in.dataBuffer, ReturnVoid(), "'[%u].dataBuffer' is NULL", i);
        NRI_RETURN_ON_FAILURE(&m_Device, in.triangleBuffer, ReturnVoid(), "'[%u].triangleBuffer' is NULL", i);
        NRI_RETURN_ON_FAILURE(&m_Device, in.scratchBuffer, ReturnVoid(), "'[%u].scratchBuffer' is NULL", i);
        NRI_RETURN_ON_FAILURE(&m_Device, in.dataOffset <= dataBufferVal->GetDesc().size, ReturnVoid(), "'[%u].dataOffset=%" PRIu64 "' is out of bounds", i, in.dataOffset);
        NRI_RETURN_ON_FAILURE(&m_Device, in.triangleOffset <= triangleBufferVal->GetDesc().size, ReturnVoid(), "'[%u].triangleOffset=%" PRIu64 "' is out of bounds", i, in.triangleOffset);
        NRI_RETURN_ON_FAILURE(&m_Device, in.scratchOffset <= scratchBufferVal->GetDesc().size, ReturnVoid(), "'[%u].scratchOffset=%" PRIu64 "' is out of bounds", i, in.scratchOffset);

        auto& out = buildMicromapDescsImpl[i];
        out = in;
        out.dst = NRI_GET_IMPL(Micromap, in.dst);
        out.dataBuffer = NRI_GET_IMPL(Buffer, in.dataBuffer);
        out.triangleBuffer = NRI_GET_IMPL(Buffer, in.triangleBuffer);
        out.scratchBuffer = NRI_GET_IMPL(Buffer, in.scratchBuffer);
    }

    GetRayTracingInterfaceImpl().CmdBuildMicromaps(*GetImpl(), buildMicromapDescsImpl, buildMicromapDescNum);
}

NRI_INLINE void CommandBufferVal::CopyAccelerationStructure(AccelerationStructure& dst, const AccelerationStructure& src, CopyMode copyMode) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");
    NRI_RETURN_ON_FAILURE(&m_Device, copyMode < CopyMode::MAX_NUM, ReturnVoid(), "'copyMode' is invalid");

    AccelerationStructure& dstImpl = *NRI_GET_IMPL(AccelerationStructure, &dst);
    AccelerationStructure& srcImpl = *NRI_GET_IMPL(AccelerationStructure, &src);

    GetRayTracingInterfaceImpl().CmdCopyAccelerationStructure(*GetImpl(), dstImpl, srcImpl, copyMode);
}

NRI_INLINE void CommandBufferVal::CopyMicromap(Micromap& dst, const Micromap& src, CopyMode copyMode) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");
    NRI_RETURN_ON_FAILURE(&m_Device, copyMode < CopyMode::MAX_NUM, ReturnVoid(), "'copyMode' is invalid");

    Micromap& dstImpl = *NRI_GET_IMPL(Micromap, &dst);
    Micromap& srcImpl = *NRI_GET_IMPL(Micromap, &src);

    GetRayTracingInterfaceImpl().CmdCopyMicromap(*GetImpl(), dstImpl, srcImpl, copyMode);
}

NRI_INLINE void CommandBufferVal::WriteAccelerationStructureSizes(const AccelerationStructure* const* accelerationStructures, uint32_t accelerationStructureNum, QueryPool& queryPool, uint32_t queryPoolOffset) {
    const QueryPoolVal& queryPoolVal = (QueryPoolVal&)queryPool;
    bool isTypeValid = queryPoolVal.GetQueryType() == QueryType::ACCELERATION_STRUCTURE_SIZE || queryPoolVal.GetQueryType() == QueryType::ACCELERATION_STRUCTURE_COMPACTED_SIZE;

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");
    NRI_RETURN_ON_FAILURE(&m_Device, isTypeValid, ReturnVoid(), "'queryPool' query type must be 'ACCELERATION_STRUCTURE_SIZE' or 'ACCELERATION_STRUCTURE_COMPACTED_SIZE'");
    NRI_RETURN_ON_FAILURE(&m_Device, accelerationStructureNum == 0 || accelerationStructures, ReturnVoid(), "'accelerationStructures' is NULL");

    if (!queryPoolVal.IsImported())
        NRI_RETURN_ON_FAILURE(&m_Device, queryPoolOffset <= queryPoolVal.GetQueryNum() && accelerationStructureNum <= queryPoolVal.GetQueryNum() - queryPoolOffset, ReturnVoid(), "'queryPoolOffset=%u' + 'accelerationStructureNum=%u' must be <= query pool 'queryNum=%u'", queryPoolOffset, accelerationStructureNum, queryPoolVal.GetQueryNum());

    Scratch<AccelerationStructure*> accelerationStructuresImpl = NRI_ALLOCATE_SCRATCH(m_Device, AccelerationStructure*, accelerationStructureNum);
    for (uint32_t i = 0; i < accelerationStructureNum; i++) {
        NRI_RETURN_ON_FAILURE(&m_Device, accelerationStructures[i], ReturnVoid(), "'accelerationStructures[%u]' is NULL", i);

        accelerationStructuresImpl[i] = NRI_GET_IMPL(AccelerationStructure, accelerationStructures[i]);
    }

    QueryPool& queryPoolImpl = *NRI_GET_IMPL(QueryPool, &queryPool);

    GetRayTracingInterfaceImpl().CmdWriteAccelerationStructureSizes(*GetImpl(), accelerationStructuresImpl, accelerationStructureNum, queryPoolImpl, queryPoolOffset);
}

NRI_INLINE void CommandBufferVal::WriteMicromapSizes(const Micromap* const* micromaps, uint32_t micromapNum, QueryPool& queryPool, uint32_t queryPoolOffset) {
    const QueryPoolVal& queryPoolVal = (QueryPoolVal&)queryPool;
    bool isTypeValid = queryPoolVal.GetQueryType() == QueryType::MICROMAP_COMPACTED_SIZE;

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");
    NRI_RETURN_ON_FAILURE(&m_Device, isTypeValid, ReturnVoid(), "'queryPool' query type must be 'MICROMAP_COMPACTED_SIZE'");
    NRI_RETURN_ON_FAILURE(&m_Device, micromapNum == 0 || micromaps, ReturnVoid(), "'micromaps' is NULL");

    if (!queryPoolVal.IsImported())
        NRI_RETURN_ON_FAILURE(&m_Device, queryPoolOffset <= queryPoolVal.GetQueryNum() && micromapNum <= queryPoolVal.GetQueryNum() - queryPoolOffset, ReturnVoid(), "'queryPoolOffset=%u' + 'micromapNum=%u' must be <= query pool 'queryNum=%u'", queryPoolOffset, micromapNum, queryPoolVal.GetQueryNum());

    Scratch<Micromap*> micromapsImpl = NRI_ALLOCATE_SCRATCH(m_Device, Micromap*, micromapNum);
    for (uint32_t i = 0; i < micromapNum; i++) {
        NRI_RETURN_ON_FAILURE(&m_Device, micromaps[i], ReturnVoid(), "'micromaps[%u]' is NULL", i);

        micromapsImpl[i] = NRI_GET_IMPL(Micromap, micromaps[i]);
    }

    QueryPool& queryPoolImpl = *NRI_GET_IMPL(QueryPool, &queryPool);

    GetRayTracingInterfaceImpl().CmdWriteMicromapSizes(*GetImpl(), micromapsImpl, micromapNum, queryPoolImpl, queryPoolOffset);
}

NRI_INLINE void CommandBufferVal::DispatchRays(const DispatchRaysDesc& dispatchRaysDesc) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    uint64_t align = deviceDesc.memoryAlignment.shaderBindingTableOffset;

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");
    NRI_RETURN_ON_FAILURE(&m_Device, dispatchRaysDesc.raygenShaderRecord.buffer, ReturnVoid(), "'raygenShaderRecord.buffer' is NULL");
    NRI_RETURN_ON_FAILURE(&m_Device, dispatchRaysDesc.raygenShaderRecord.size != 0, ReturnVoid(), "'raygenShaderRecord.size' is 0");
    NRI_RETURN_ON_FAILURE(&m_Device, dispatchRaysDesc.raygenShaderRecord.offset % align == 0, ReturnVoid(), "'raygenShaderRecord.offset' is misaligned");
    NRI_RETURN_ON_FAILURE(&m_Device, dispatchRaysDesc.missShaderBindingTable.offset % align == 0, ReturnVoid(), "'missShaderBindingTable.offset' is misaligned");
    NRI_RETURN_ON_FAILURE(&m_Device, dispatchRaysDesc.hitShaderBindingTable.offset % align == 0, ReturnVoid(), "'hitShaderBindingTable.offset' is misaligned");
    NRI_RETURN_ON_FAILURE(&m_Device, dispatchRaysDesc.callableShaderBindingTable.offset % align == 0, ReturnVoid(), "'callableShaderBindingTable.offset' is misaligned");

    uint64_t recordSize = deviceDesc.shaderStage.rayTracing.shaderGroupIdentifierSize + (uint64_t)(m_Pipeline ? m_Pipeline->GetShaderRecordSize() : 0);
    NRI_RETURN_ON_FAILURE(&m_Device, dispatchRaysDesc.raygenShaderRecord.size >= recordSize, ReturnVoid(), "'raygenShaderRecord.size' does not include the shader identifier and record data");
    const StridedBufferRegion tables[] = {dispatchRaysDesc.missShaderBindingTable, dispatchRaysDesc.hitShaderBindingTable, dispatchRaysDesc.callableShaderBindingTable};
    for (uint32_t i = 0; i < GetCountOf(tables); i++) {
        const StridedBufferRegion& table = tables[i];
        if (!table.size)
            continue;
        NRI_RETURN_ON_FAILURE(&m_Device, table.buffer, ReturnVoid(), "'shaderBindingTable[%u].buffer' is NULL", i);
        NRI_RETURN_ON_FAILURE(&m_Device, table.size >= recordSize, ReturnVoid(), "'shaderBindingTable[%u].size' does not include the shader identifier and record data", i);
        NRI_RETURN_ON_FAILURE(&m_Device, !table.stride || (table.stride >= recordSize && table.stride <= deviceDesc.shaderStage.rayTracing.shaderBindingTableMaxStride), ReturnVoid(), "'shaderBindingTable[%u].stride' is invalid", i);
        NRI_RETURN_ON_FAILURE(&m_Device, table.stride % deviceDesc.memoryAlignment.shaderRecord == 0, ReturnVoid(), "'shaderBindingTable[%u].stride' is misaligned", i);
    }

    auto dispatchRaysDescImpl = dispatchRaysDesc;
    dispatchRaysDescImpl.raygenShaderRecord.buffer = NRI_GET_IMPL(Buffer, dispatchRaysDesc.raygenShaderRecord.buffer);
    dispatchRaysDescImpl.missShaderBindingTable.buffer = NRI_GET_IMPL(Buffer, dispatchRaysDesc.missShaderBindingTable.buffer);
    dispatchRaysDescImpl.hitShaderBindingTable.buffer = NRI_GET_IMPL(Buffer, dispatchRaysDesc.hitShaderBindingTable.buffer);
    dispatchRaysDescImpl.callableShaderBindingTable.buffer = NRI_GET_IMPL(Buffer, dispatchRaysDesc.callableShaderBindingTable.buffer);

    GetRayTracingInterfaceImpl().CmdDispatchRays(*GetImpl(), dispatchRaysDescImpl);
}

NRI_INLINE void CommandBufferVal::DispatchRaysIndirect(const Buffer& buffer, uint64_t offset) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    const BufferDesc& bufferDesc = ((BufferVal&)buffer).GetDesc();

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRenderPass, ReturnVoid(), "must be called outside of 'CmdBeginRendering/CmdEndRendering'");
    NRI_RETURN_ON_FAILURE(&m_Device, offset < bufferDesc.size, ReturnVoid(), "offset is greater than the buffer size");
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.tiers.rayTracing >= 2, ReturnVoid(), "'tiers.rayTracing' must be >= 2");

    Buffer* bufferImpl = NRI_GET_IMPL(Buffer, &buffer);

    GetRayTracingInterfaceImpl().CmdDispatchRaysIndirect(*GetImpl(), *bufferImpl, offset);
}

NRI_INLINE void CommandBufferVal::DrawMeshTasks(const DrawMeshTasksDesc& drawMeshTasksDesc) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRenderPass, ReturnVoid(), "must be called inside 'CmdBeginRendering/CmdEndRendering'");
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.features.meshShader, ReturnVoid(), "'features.meshShader' is false");

    GetMeshShaderInterfaceImpl().CmdDrawMeshTasks(*GetImpl(), drawMeshTasksDesc);
}

NRI_INLINE void CommandBufferVal::DrawMeshTasksIndirect(const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();
    const BufferDesc& bufferDesc = ((BufferVal&)buffer).GetDesc();

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRenderPass, ReturnVoid(), "must be called inside 'CmdBeginRendering/CmdEndRendering'");
    NRI_RETURN_ON_FAILURE(&m_Device, deviceDesc.features.meshShader, ReturnVoid(), "'features.meshShader' is false");
    NRI_RETURN_ON_FAILURE(&m_Device, !countBuffer || deviceDesc.features.drawIndirectCount, ReturnVoid(), "'countBuffer' is not supported");
    NRI_RETURN_ON_FAILURE(&m_Device, offset < bufferDesc.size, ReturnVoid(), "'offset' is greater than the buffer size");

    Buffer* bufferImpl = NRI_GET_IMPL(Buffer, &buffer);
    Buffer* countBufferImpl = NRI_GET_IMPL(Buffer, countBuffer);

    GetMeshShaderInterfaceImpl().CmdDrawMeshTasksIndirect(*GetImpl(), *bufferImpl, offset, drawNum, stride, countBufferImpl, countBufferOffset);
}

NRI_INLINE void CommandBufferVal::DecodeVideo(const VideoDecodeDesc& videoDecodeDesc) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_QueueType == QueueType::VIDEO_DECODE, ReturnVoid(), "the command buffer must belong to a VIDEO_DECODE queue");
    NRI_RETURN_ON_FAILURE(&m_Device, videoDecodeDesc.session && videoDecodeDesc.parameters && videoDecodeDesc.bitstream.size && videoDecodeDesc.dstPicture, ReturnVoid(), "'session', 'parameters', 'bitstream.size' and 'dstPicture' must be valid");

    VideoSessionVal& sessionVal = *(VideoSessionVal*)videoDecodeDesc.session;
    VideoSessionParametersVal& parametersVal = *(VideoSessionParametersVal*)videoDecodeDesc.parameters;
    VideoPictureVal& dstPictureVal = *(VideoPictureVal*)videoDecodeDesc.dstPicture;
    const VideoCapabilities& capabilities = sessionVal.GetCapabilities();
    bool useBitstreamBuffer = videoDecodeDesc.bitstream.buffer && (capabilities.decodeBitstreamSourceMask & VideoDecodeBitstreamSourceBits::BUFFER);
    bool useBitstreamHost = videoDecodeDesc.bitstream.data && (capabilities.decodeBitstreamSourceMask & VideoDecodeBitstreamSourceBits::HOST);

    NRI_RETURN_ON_FAILURE(&m_Device, sessionVal.GetDesc().type == VideoSessionType::DECODE, ReturnVoid(), "'session' must be a decode session");
    NRI_RETURN_ON_FAILURE(&m_Device, useBitstreamBuffer || useBitstreamHost, ReturnVoid(), "'bitstream' must provide a source supported by the video session");
    NRI_RETURN_ON_FAILURE(&m_Device, IsAligned(videoDecodeDesc.bitstream.size, capabilities.bitstreamSizeAlignment) && videoDecodeDesc.bitstream.size <= capabilities.bitstreamSizeMax, ReturnVoid(), "'bitstream.size' must satisfy the video session limits");

    if (useBitstreamBuffer) {
        BufferVal& bitstreamVal = *(BufferVal*)videoDecodeDesc.bitstream.buffer;
        const BufferDesc& bitstreamDesc = bitstreamVal.GetDesc();
        NRI_RETURN_ON_FAILURE(&m_Device, (bitstreamDesc.usage & BufferUsageBits::VIDEO_DECODE) != 0 && videoDecodeDesc.bitstream.offset < bitstreamDesc.size && videoDecodeDesc.bitstream.size <= bitstreamDesc.size - videoDecodeDesc.bitstream.offset && IsAligned(videoDecodeDesc.bitstream.offset, capabilities.bitstreamOffsetAlignment), ReturnVoid(), "'bitstream.buffer' must be an aligned VIDEO_DECODE buffer range");
    }

    NRI_RETURN_ON_FAILURE(&m_Device, &parametersVal.GetSession() == &sessionVal, ReturnVoid(), "'parameters' must belong to 'session'");
    NRI_RETURN_ON_FAILURE(&m_Device, IsVideoPictureValidForSession(dstPictureVal, VideoPictureUsage::DECODE_OUTPUT, sessionVal.GetDesc()), ReturnVoid(), "'dstPicture' must have DECODE_OUTPUT usage and match the session format, codec and coded extent");

    bool isDpbAndOutputDistinct = false;

    if (videoDecodeDesc.setupPicture) {
        VideoPictureVal& setupPictureVal = *(VideoPictureVal*)videoDecodeDesc.setupPicture;

        NRI_RETURN_ON_FAILURE(&m_Device, IsVideoPictureValidForSession(setupPictureVal, VideoPictureUsage::DECODE_REFERENCE, sessionVal.GetDesc()), ReturnVoid(), "'setupPicture' must have decode reference usage and match the session format, codec and coded extent");

        isDpbAndOutputDistinct = !setupPictureVal.IsSameSubresource(dstPictureVal);
        NRI_RETURN_ON_FAILURE(&m_Device, !isDpbAndOutputDistinct || setupPictureVal.IsSameExtent(dstPictureVal), ReturnVoid(), "a distinct 'setupPicture' must have the same picture and texture extents as 'dstPicture'");

        // Distinct support covers the session extent (D3D12 converts between the whole textures)
        const VideoSessionDesc& sessionDesc = sessionVal.GetDesc();
        NRI_RETURN_ON_FAILURE(&m_Device, !isDpbAndOutputDistinct || (setupPictureVal.HasTextureExtent(sessionDesc.width, sessionDesc.height) && dstPictureVal.HasTextureExtent(sessionDesc.width, sessionDesc.height)), ReturnVoid(), "distinct 'dstPicture' and 'setupPicture' textures must have the session extent");
    }

    // VK: applying film grain requires a distinct setup picture, even if distinct mode isn't advertised for the session
    bool isFilmGrainApplied = videoDecodeDesc.av1PictureDesc && (videoDecodeDesc.av1PictureDesc->flags & VideoAV1PictureBits::APPLY_GRAIN);
    NRI_RETURN_ON_FAILURE(&m_Device, !isFilmGrainApplied || sessionVal.GetDesc().av1FilmGrain, ReturnVoid(), "'APPLY_GRAIN' requires a session with 'av1FilmGrain'");
    NRI_RETURN_ON_FAILURE(&m_Device, !isFilmGrainApplied || !sessionVal.GetDesc().maxReferenceNum || isDpbAndOutputDistinct, ReturnVoid(), "'APPLY_GRAIN' requires a distinct 'setupPicture' (the reference must be the picture without film grain)");
    NRI_RETURN_ON_FAILURE(&m_Device, isDpbAndOutputDistinct ? (capabilities.decodeDpbAndOutputDistinct || isFilmGrainApplied) : capabilities.decodeDpbAndOutputCoincide, ReturnVoid(), "the video session does not support the requested decode output and DPB setup mode");
    NRI_RETURN_ON_FAILURE(&m_Device, videoDecodeDesc.setupPicture || !sessionVal.GetDesc().maxReferenceNum || !dstPictureVal.IsOutputOnly(), ReturnVoid(), "'dstPicture' uses a 'VIDEO_OUTPUT_ONLY' texture and can't be the DPB setup picture; provide a distinct 'setupPicture'");

    if (videoDecodeDesc.argumentNum > 10) {
        NRI_REPORT_ERROR(&m_Device, "'argumentNum' must be <= 10");
        return;
    }

    if (videoDecodeDesc.referenceNum != 0 && !videoDecodeDesc.references) {
        NRI_REPORT_ERROR(&m_Device, "'references' is NULL");
        return;
    }

    NRI_RETURN_ON_FAILURE(&m_Device, IsVideoDecodeDpbLayoutValid(videoDecodeDesc, sessionVal.GetDesc().maxReferenceNum), ReturnVoid(), "'references' exceed the session capacity or contain duplicate slots");

    uint32_t setupSlot = video::GetDecodeSetupSlot(videoDecodeDesc);
    for (uint32_t i = 0; i < videoDecodeDesc.referenceNum; i++) {
        NRI_RETURN_ON_FAILURE(&m_Device, setupSlot != videoDecodeDesc.references[i].slot, ReturnVoid(), "the decode setup slot must not match 'references[%u].slot'", i);
        NRI_RETURN_ON_FAILURE(&m_Device, videoDecodeDesc.references[i].picture, ReturnVoid(), "'references[%u].picture' is NULL", i);

        VideoPictureVal& pictureVal = *(VideoPictureVal*)videoDecodeDesc.references[i].picture;
        NRI_RETURN_ON_FAILURE(&m_Device, IsVideoPictureValidForSession(pictureVal, VideoPictureUsage::DECODE_REFERENCE, sessionVal.GetDesc()), ReturnVoid(), "'references[%u].picture' must have decode reference usage and match the session format, codec and coded extent", i);
        NRI_RETURN_ON_FAILURE(&m_Device, !capabilities.decodeReferenceOnlyRequired || pictureVal.IsReferenceOnly(), ReturnVoid(), "the video session requires 'references[%u].picture' to use a 'VIDEO_REFERENCE_ONLY' texture", i);
    }

    NRI_RETURN_ON_FAILURE(&m_Device, !capabilities.decodeReferenceOnlyRequired || !videoDecodeDesc.setupPicture || ((VideoPictureVal*)videoDecodeDesc.setupPicture)->IsReferenceOnly(), ReturnVoid(), "the video session requires 'setupPicture' to use a 'VIDEO_REFERENCE_ONLY' texture");

    const VideoPictureVal* effectiveSetupPictureVal = videoDecodeDesc.setupPicture ? (const VideoPictureVal*)videoDecodeDesc.setupPicture : &dstPictureVal;
    NRI_RETURN_ON_FAILURE(&m_Device, IsVideoDpbTextureArrayValid(effectiveSetupPictureVal, videoDecodeDesc.references, videoDecodeDesc.referenceNum, capabilities), ReturnVoid(), "the session requires all decode DPB pictures to use a texture array with at least 'VideoCapabilities::dpbTextureArrayMinLayerNum' layers");

    if (videoDecodeDesc.argumentNum != 0 && !videoDecodeDesc.arguments) {
        NRI_REPORT_ERROR(&m_Device, "'arguments' is NULL");
        return;
    }

    uint32_t neutralPictureDescNum = (videoDecodeDesc.h264PictureDesc ? 1u : 0u) + (videoDecodeDesc.h265PictureDesc ? 1u : 0u) + (videoDecodeDesc.av1PictureDesc ? 1u : 0u);
    if (videoDecodeDesc.argumentNum) {
        NRI_RETURN_ON_FAILURE(&m_Device, capabilities.decodeNativeArgumentsSupported && neutralPictureDescNum == 0, ReturnVoid(), "native decode arguments are unsupported or mixed with a neutral picture description");

        for (uint32_t i = 0; i < videoDecodeDesc.argumentNum; i++)
            NRI_RETURN_ON_FAILURE(&m_Device, videoDecodeDesc.arguments[i].data && videoDecodeDesc.arguments[i].size && videoDecodeDesc.arguments[i].type <= VideoDecodeArgumentType::SLICE_CONTROL, ReturnVoid(), "'arguments[%u]' has invalid data, size, or type", i);
    } else {
        bool isMatchingNeutralPictureDesc = neutralPictureDescNum == 1
            && ((sessionVal.GetDesc().codec == VideoCodec::H264 && videoDecodeDesc.h264PictureDesc)
                || (sessionVal.GetDesc().codec == VideoCodec::H265 && videoDecodeDesc.h265PictureDesc)
                || (sessionVal.GetDesc().codec == VideoCodec::AV1 && videoDecodeDesc.av1PictureDesc));
        NRI_RETURN_ON_FAILURE(&m_Device, isMatchingNeutralPictureDesc, ReturnVoid(), "exactly one neutral picture description matching the session codec is required when native arguments are omitted");
    }

    NRI_RETURN_ON_FAILURE(&m_Device, sessionVal.GetDesc().codec != VideoCodec::H264 || !videoDecodeDesc.h264PictureDesc || parametersVal.IsH264ParameterSetValid(videoDecodeDesc.h264PictureDesc->sequenceParameterSetId, videoDecodeDesc.h264PictureDesc->pictureParameterSetId), ReturnVoid(), "'h264PictureDesc' must select a matching SPS/PPS pair from 'parameters'");
    NRI_RETURN_ON_FAILURE(&m_Device, sessionVal.GetDesc().codec != VideoCodec::H265 || !videoDecodeDesc.h265PictureDesc || parametersVal.IsH265ParameterSetValid(videoDecodeDesc.h265PictureDesc->videoParameterSetId, videoDecodeDesc.h265PictureDesc->sequenceParameterSetId, videoDecodeDesc.h265PictureDesc->pictureParameterSetId), ReturnVoid(), "'h265PictureDesc' must select a matching VPS/SPS/PPS chain from 'parameters'");

    if (videoDecodeDesc.h264PictureDesc) {
        const VideoH264DecodePictureDesc& desc = *videoDecodeDesc.h264PictureDesc;
        NRI_RETURN_ON_FAILURE(&m_Device, desc.referenceNum <= 16 && desc.referenceNum == videoDecodeDesc.referenceNum && (!desc.referenceNum || desc.references), ReturnVoid(), "'h264PictureDesc->references' must describe all decode references");

        for (uint32_t i = 0; i < videoDecodeDesc.referenceNum; i++)
            NRI_RETURN_ON_FAILURE(&m_Device, video::FindReferenceDesc(desc.references, desc.referenceNum, videoDecodeDesc.references[i].slot), ReturnVoid(), "'h264PictureDesc->references' must include slot %u", videoDecodeDesc.references[i].slot);
    }

    if (videoDecodeDesc.h265PictureDesc) {
        const VideoH265DecodePictureDesc& desc = *videoDecodeDesc.h265PictureDesc;
        NRI_RETURN_ON_FAILURE(&m_Device, desc.referenceNum == videoDecodeDesc.referenceNum && (!desc.referenceNum || desc.references), ReturnVoid(), "'h265PictureDesc->references' must describe all decode references");

        uint32_t beforeNum = 0;
        uint32_t afterNum = 0;
        uint32_t longTermNum = 0;
        for (uint32_t i = 0; i < videoDecodeDesc.referenceNum; i++) {
            NRI_RETURN_ON_FAILURE(&m_Device, video::FindReferenceDesc(desc.references, desc.referenceNum, videoDecodeDesc.references[i].slot), ReturnVoid(), "'h265PictureDesc->references' must include slot %u", videoDecodeDesc.references[i].slot);

            const VideoH265ReferenceDesc& reference = desc.references[i];
            if (reference.longTerm)
                longTermNum++;
            else if (reference.pictureOrderCount < desc.pictureOrderCount)
                beforeNum++;
            else if (reference.pictureOrderCount > desc.pictureOrderCount)
                afterNum++;
            else {
                NRI_REPORT_ERROR(&m_Device, "short-term H.265 references must not have the current picture order count");
                return;
            }
        }

        NRI_RETURN_ON_FAILURE(&m_Device, beforeNum <= 8 && afterNum <= 8 && longTermNum <= 8, ReturnVoid(), "H.265 reference picture sets must contain at most 8 entries each");
    }

    constexpr VideoH264DecodePictureBits h264FieldPictureBits = VideoH264DecodePictureBits::FIELD_PICTURE | VideoH264DecodePictureBits::BOTTOM_FIELD | VideoH264DecodePictureBits::COMPLEMENTARY_FIELD_PAIR;
    if (videoDecodeDesc.h264PictureDesc && (videoDecodeDesc.h264PictureDesc->flags & h264FieldPictureBits)) {
        NRI_REPORT_ERROR(&m_Device, "H.264 field-picture decode is not supported by the fixed progressive session profile");
        return;
    }

    if (videoDecodeDesc.h264PictureDesc && !AreVideoDecodeSliceOffsetsValid(videoDecodeDesc.h264PictureDesc->sliceOffsets, videoDecodeDesc.h264PictureDesc->sliceOffsetNum, videoDecodeDesc.bitstream.size)) {
        NRI_REPORT_ERROR(&m_Device, "'h264PictureDesc->sliceOffsets' is invalid");
        return;
    }

    if (videoDecodeDesc.h265PictureDesc && !AreVideoDecodeSliceOffsetsValid(videoDecodeDesc.h265PictureDesc->sliceSegmentOffsets, videoDecodeDesc.h265PictureDesc->sliceSegmentOffsetNum, videoDecodeDesc.bitstream.size)) {
        NRI_REPORT_ERROR(&m_Device, "'h265PictureDesc->sliceSegmentOffsets' is invalid");
        return;
    }

    if (videoDecodeDesc.av1PictureDesc && !IsVideoAV1DecodePictureDescValid(videoDecodeDesc)) {
        NRI_REPORT_ERROR(&m_Device, "'av1PictureDesc' is invalid");
        return;
    }

    VideoDecodeDesc videoDecodeDescImpl = videoDecodeDesc;
    videoDecodeDescImpl.session = videoDecodeDesc.session ? ((VideoSessionVal*)videoDecodeDesc.session)->GetImpl() : nullptr;
    videoDecodeDescImpl.parameters = videoDecodeDesc.parameters ? ((VideoSessionParametersVal*)videoDecodeDesc.parameters)->GetImpl() : nullptr;
    videoDecodeDescImpl.bitstream.buffer = useBitstreamBuffer ? NRI_GET_IMPL(Buffer, videoDecodeDesc.bitstream.buffer) : nullptr;
    videoDecodeDescImpl.bitstream.data = useBitstreamHost ? videoDecodeDesc.bitstream.data : nullptr;
    videoDecodeDescImpl.dstPicture = videoDecodeDesc.dstPicture ? ((VideoPictureVal*)videoDecodeDesc.dstPicture)->GetImpl() : nullptr;
    videoDecodeDescImpl.setupPicture = videoDecodeDesc.setupPicture ? ((VideoPictureVal*)videoDecodeDesc.setupPicture)->GetImpl() : nullptr;

    Scratch<VideoReference> references = NRI_ALLOCATE_SCRATCH(m_Device, VideoReference, videoDecodeDesc.references ? videoDecodeDesc.referenceNum : 0);
    if (videoDecodeDesc.references) {
        for (uint32_t i = 0; i < videoDecodeDesc.referenceNum; i++) {
            references[i] = videoDecodeDesc.references[i];
            references[i].picture = references[i].picture ? ((VideoPictureVal*)references[i].picture)->GetImpl() : nullptr;
        }

        videoDecodeDescImpl.references = references;
    }

    GetVideoInterfaceImpl().CmdDecodeVideo(*GetImpl(), videoDecodeDescImpl);
}

NRI_INLINE void CommandBufferVal::EncodeVideo(const VideoEncodeDesc& videoEncodeDesc) {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, m_QueueType == QueueType::VIDEO_ENCODE, ReturnVoid(), "the command buffer must belong to a VIDEO_ENCODE queue");

    if (videoEncodeDesc.rateControlDesc && !IsVideoEncodeRateControlDescValid(*videoEncodeDesc.rateControlDesc)) {
        NRI_REPORT_ERROR(&m_Device, "'rateControlDesc' is invalid");
        return;
    }

    if ((videoEncodeDesc.flags & VideoEncodeBits::FORCE_KEY_FRAME) && videoEncodeDesc.referenceNum) {
        NRI_REPORT_ERROR(&m_Device, "'FORCE_KEY_FRAME' requires 'referenceNum' to be 0");
        return;
    }

    if (!videoEncodeDesc.session || !videoEncodeDesc.parameters || !videoEncodeDesc.srcPicture || !videoEncodeDesc.dstBitstream.buffer || !videoEncodeDesc.dstBitstream.size) {
        NRI_REPORT_ERROR(&m_Device, "'session', 'parameters', 'srcPicture', 'dstBitstream.buffer' and 'dstBitstream.size' must be valid");
        return;
    }

    VideoSessionVal& sessionVal = *(VideoSessionVal*)videoEncodeDesc.session;
    VideoSessionParametersVal& parametersVal = *(VideoSessionParametersVal*)videoEncodeDesc.parameters;
    VideoPictureVal& srcPictureVal = *(VideoPictureVal*)videoEncodeDesc.srcPicture;
    BufferVal& dstBitstreamVal = *(BufferVal*)videoEncodeDesc.dstBitstream.buffer;
    BufferVal* metadataVal = (BufferVal*)videoEncodeDesc.metadata;

    NRI_RETURN_ON_FAILURE(&m_Device, sessionVal.GetDesc().type == VideoSessionType::ENCODE, ReturnVoid(), "'session' must be an encode session");

    const BufferDesc& dstBitstreamDesc = dstBitstreamVal.GetDesc();
    const VideoCapabilities& capabilities = sessionVal.GetCapabilities();
    bool isDstBitstreamRangeValid = (dstBitstreamDesc.usage & BufferUsageBits::VIDEO_ENCODE) != 0
        && videoEncodeDesc.dstBitstream.offset < dstBitstreamDesc.size
        && videoEncodeDesc.dstBitstream.size <= dstBitstreamDesc.size - videoEncodeDesc.dstBitstream.offset
        && (capabilities.encodeBitstreamRangeSizeSupported || videoEncodeDesc.dstBitstream.size == dstBitstreamDesc.size - videoEncodeDesc.dstBitstream.offset)
        && videoEncodeDesc.bitstreamMetadataSize <= videoEncodeDesc.dstBitstream.size
        && videoEncodeDesc.dstBitstream.size <= capabilities.bitstreamSizeMax
        && IsAligned(videoEncodeDesc.dstBitstream.offset, capabilities.bitstreamOffsetAlignment)
        && IsAligned(videoEncodeDesc.dstBitstream.size, capabilities.bitstreamSizeAlignment);
    NRI_RETURN_ON_FAILURE(&m_Device, isDstBitstreamRangeValid, ReturnVoid(), "'dstBitstream' must be an aligned VIDEO_ENCODE buffer range containing 'bitstreamMetadataSize' and within 'bitstreamSizeMax'; this session may require the range to extend to the end of the buffer");
    NRI_RETURN_ON_FAILURE(&m_Device, !capabilities.metadataSize || metadataVal, ReturnVoid(), "'metadata' is required by the video session");

    if (metadataVal) {
        const BufferDesc& metadataDesc = metadataVal->GetDesc();
        NRI_RETURN_ON_FAILURE(&m_Device, (metadataDesc.usage & BufferUsageBits::VIDEO_ENCODE) != 0 && IsAligned(videoEncodeDesc.metadataOffset, capabilities.metadataOffsetAlignment) && IsVideoBufferRangeValid(metadataDesc.size, videoEncodeDesc.metadataOffset, capabilities.metadataSize), ReturnVoid(), "'metadata' must be an aligned VIDEO_ENCODE buffer range with the session-required size");
    }

    NRI_RETURN_ON_FAILURE(&m_Device, &parametersVal.GetSession() == &sessionVal, ReturnVoid(), "'parameters' must belong to 'session'");
    NRI_RETURN_ON_FAILURE(&m_Device, !videoEncodeDesc.h264PictureDesc || sessionVal.GetDesc().codec == VideoCodec::H264, ReturnVoid(), "'h264PictureDesc' requires an H.264 session");
    NRI_RETURN_ON_FAILURE(&m_Device, !videoEncodeDesc.h265ReferenceDescs || sessionVal.GetDesc().codec == VideoCodec::H265, ReturnVoid(), "'h265ReferenceDescs' require an H.265 session");
    NRI_RETURN_ON_FAILURE(&m_Device, !videoEncodeDesc.h265PictureDesc || sessionVal.GetDesc().codec == VideoCodec::H265, ReturnVoid(), "'h265PictureDesc' requires an H.265 session");

    if (sessionVal.GetDesc().codec == VideoCodec::H265) {
        VideoH265EncodePictureDesc h265PictureDesc = videoEncodeDesc.h265PictureDesc ? *videoEncodeDesc.h265PictureDesc : VideoH265EncodePictureDesc{};
        bool isParameterSetValid = parametersVal.HasH265Parameters()
            ? parametersVal.IsH265ParameterSetValid(h265PictureDesc.videoParameterSetId, h265PictureDesc.sequenceParameterSetId, h265PictureDesc.pictureParameterSetId)
            : (h265PictureDesc.videoParameterSetId == 0 && h265PictureDesc.sequenceParameterSetId == 0 && h265PictureDesc.pictureParameterSetId == 0);
        NRI_RETURN_ON_FAILURE(&m_Device, isParameterSetValid, ReturnVoid(), "'h265PictureDesc' must select a matching VPS/SPS/PPS chain from 'parameters' (all ids must be 0 for internal default parameters)");
    }
    NRI_RETURN_ON_FAILURE(&m_Device, !videoEncodeDesc.av1PictureDesc || sessionVal.GetDesc().codec == VideoCodec::AV1, ReturnVoid(), "'av1PictureDesc' requires an AV1 session");
    uint8_t h264SequenceParameterSetId = videoEncodeDesc.h264PictureDesc ? videoEncodeDesc.h264PictureDesc->sequenceParameterSetId : 0;
    uint8_t h264PictureParameterSetId = videoEncodeDesc.h264PictureDesc ? videoEncodeDesc.h264PictureDesc->pictureParameterSetId : 0;
    NRI_RETURN_ON_FAILURE(&m_Device, sessionVal.GetDesc().codec != VideoCodec::H264 || parametersVal.IsH264ParameterSetValid(h264SequenceParameterSetId, h264PictureParameterSetId), ReturnVoid(), "'h264PictureDesc' must select a matching SPS/PPS pair from 'parameters'");
    NRI_RETURN_ON_FAILURE(&m_Device, IsVideoPictureValidForSession(srcPictureVal, VideoPictureUsage::ENCODE_INPUT, sessionVal.GetDesc()), ReturnVoid(), "'srcPicture' must have ENCODE_INPUT usage and match the session format, codec and coded extent");

    if (videoEncodeDesc.reconstructedPicture) {
        VideoPictureVal& reconstructedPictureVal = *(VideoPictureVal*)videoEncodeDesc.reconstructedPicture;

        NRI_RETURN_ON_FAILURE(&m_Device, IsVideoPictureValidForSession(reconstructedPictureVal, VideoPictureUsage::ENCODE_REFERENCE, sessionVal.GetDesc()), ReturnVoid(), "'reconstructedPicture' must have ENCODE_REFERENCE usage and match the session format, codec and coded extent");
    }

    if (videoEncodeDesc.resolvedMetadata) {
        BufferVal& resolvedMetadataVal = *(BufferVal*)videoEncodeDesc.resolvedMetadata;

        NRI_RETURN_ON_FAILURE(&m_Device, capabilities.encodeFeedbackSupported && (resolvedMetadataVal.GetDesc().usage & BufferUsageBits::VIDEO_ENCODE) != 0 && sessionVal.IsResolvedMetadataRangeValid(resolvedMetadataVal, videoEncodeDesc.resolvedMetadataOffset), ReturnVoid(), "encode feedback must be supported and 'resolvedMetadata' must be an aligned VIDEO_ENCODE buffer range");
    }

    if (videoEncodeDesc.bitstreamMetadataSize > UINT32_MAX) {
        NRI_REPORT_ERROR(&m_Device, "'bitstreamMetadataSize' exceeds the video encode metadata range");
        return;
    }

    if (videoEncodeDesc.referenceNum != 0 && !videoEncodeDesc.references) {
        NRI_REPORT_ERROR(&m_Device, "'references' is NULL");
        return;
    }

    NRI_RETURN_ON_FAILURE(&m_Device, IsVideoEncodeDpbLayoutValid(videoEncodeDesc, sessionVal.GetDesc().maxReferenceNum), ReturnVoid(), "'references' exceed the session capacity or contain duplicate slots");

    for (uint32_t i = 0; i < videoEncodeDesc.referenceNum; i++) {
        NRI_RETURN_ON_FAILURE(&m_Device, !videoEncodeDesc.reconstructedPicture || videoEncodeDesc.reconstructedSlot != videoEncodeDesc.references[i].slot, ReturnVoid(), "'reconstructedSlot' must not match 'references[%u].slot'", i);
        NRI_RETURN_ON_FAILURE(&m_Device, videoEncodeDesc.references[i].picture, ReturnVoid(), "'references[%u].picture' is NULL", i);

        VideoPictureVal& pictureVal = *(VideoPictureVal*)videoEncodeDesc.references[i].picture;
        NRI_RETURN_ON_FAILURE(&m_Device, IsVideoPictureValidForSession(pictureVal, VideoPictureUsage::ENCODE_REFERENCE, sessionVal.GetDesc()), ReturnVoid(), "'references[%u].picture' must have ENCODE_REFERENCE usage and match the session format, codec and coded extent", i);
    }

    NRI_RETURN_ON_FAILURE(&m_Device, IsVideoDpbTextureArrayValid((const VideoPictureVal*)videoEncodeDesc.reconstructedPicture, videoEncodeDesc.references, videoEncodeDesc.referenceNum, capabilities), ReturnVoid(), "the session requires all encode DPB pictures to use a texture array with at least 'VideoCapabilities::dpbTextureArrayMinLayerNum' layers");

    if (videoEncodeDesc.h264PictureDesc && videoEncodeDesc.h264PictureDesc->referenceNum != 0 && !videoEncodeDesc.h264PictureDesc->references) {
        NRI_REPORT_ERROR(&m_Device, "'h264PictureDesc->references' is NULL");
        return;
    }

    if (videoEncodeDesc.av1PictureDesc && videoEncodeDesc.av1PictureDesc->referenceNum != 0 && !videoEncodeDesc.av1PictureDesc->references) {
        NRI_REPORT_ERROR(&m_Device, "'av1PictureDesc->references' is NULL");
        return;
    }

    if (videoEncodeDesc.av1PictureDesc && (videoEncodeDesc.av1PictureDesc->referenceNum != 0) != (videoEncodeDesc.referenceNum != 0)) {
        NRI_REPORT_ERROR(&m_Device, "'av1PictureDesc->referenceNum' must match whether 'references' are provided");
        return;
    }

    VideoFrameType frameType = videoEncodeDesc.pictureDesc ? videoEncodeDesc.pictureDesc->frameType : VideoFrameType::IDR;

    if (videoEncodeDesc.flags & VideoEncodeBits::FORCE_KEY_FRAME)
        frameType = VideoFrameType::IDR;

    if (!IsVideoFrameTypeValid(frameType)) {
        NRI_REPORT_ERROR(&m_Device, "'pictureDesc->frameType' is invalid");
        return;
    }

    if (sessionVal.GetDesc().codec == VideoCodec::AV1 && IsVideoAV1InterFrameWithoutReferences(frameType, videoEncodeDesc.referenceNum)) {
        NRI_REPORT_ERROR(&m_Device, "AV1 P and B frames require at least one reference");
        return;
    }

    if ((sessionVal.GetDesc().codec == VideoCodec::H264 || sessionVal.GetDesc().codec == VideoCodec::H265) && frameType == VideoFrameType::B && videoEncodeDesc.referenceNum == 0) {
        NRI_REPORT_ERROR(&m_Device, "H.264 and H.265 B frames require at least one List0 and one List1 reference");
        return;
    }

    uint32_t list0ReferenceNum = 0;
    uint32_t list1ReferenceNum = 0;
    if (sessionVal.GetDesc().codec == VideoCodec::H264
        && videoEncodeDesc.referenceNum
        && !IsVideoEncodeH264ReferenceListValid(videoEncodeDesc, frameType, list0ReferenceNum, list1ReferenceNum)) {
        NRI_REPORT_ERROR(&m_Device, "'h264PictureDesc->references' must describe every H.264 reference and B frames require List0 and List1 references");
        return;
    }

    if (sessionVal.GetDesc().codec == VideoCodec::H265
        && videoEncodeDesc.referenceNum
        && !IsVideoEncodeH265ReferenceListValid(videoEncodeDesc, frameType, list0ReferenceNum, list1ReferenceNum)) {
        NRI_REPORT_ERROR(&m_Device, "'h265ReferenceDescs' must describe every H.265 reference with short-term references only (long-term encode references are unsupported) and B frames require List0 and List1 references");
        return;
    }

    if (!capabilities.encodeReferenceCountOverrideSupported
        && (sessionVal.GetDesc().codec == VideoCodec::H264 || sessionVal.GetDesc().codec == VideoCodec::H265)
        && (frameType == VideoFrameType::P || frameType == VideoFrameType::B)) {
        uint8_t ppsId = sessionVal.GetDesc().codec == VideoCodec::H264 ? h264PictureParameterSetId : (videoEncodeDesc.h265PictureDesc ? videoEncodeDesc.h265PictureDesc->pictureParameterSetId : 0);
        NRI_RETURN_ON_FAILURE(&m_Device, parametersVal.AreEncodeReferenceCountsValid(ppsId, list0ReferenceNum, list1ReferenceNum, frameType == VideoFrameType::B), ReturnVoid(), "'encodeReferenceCountOverrideSupported' is false: active reference counts must match the selected PPS defaults");
    }

    // Without "lists_modification_present_flag" only the initial lists can be signaled (internal default parameters signal it)
    uint8_t h265PpsId = videoEncodeDesc.h265PictureDesc ? videoEncodeDesc.h265PictureDesc->pictureParameterSetId : 0;
    int32_t pictureOrderCount = videoEncodeDesc.pictureDesc ? videoEncodeDesc.pictureDesc->pictureOrderCount : 0;
    if (sessionVal.GetDesc().codec == VideoCodec::H265
        && videoEncodeDesc.referenceNum > 1
        && parametersVal.HasH265Parameters()
        && !parametersVal.IsH265ListsModificationPresent(h265PpsId)) {
        video::h265::EncodeReferenceLists lists = {};
        video::h265::EncodeInitialLists initialLists = {};
        bool isInitial = video::h265::BuildEncodeReferenceLists(videoEncodeDesc.references, videoEncodeDesc.h265ReferenceDescs, videoEncodeDesc.referenceNum, frameType, pictureOrderCount, false, lists)
            && video::h265::BuildEncodeInitialLists(videoEncodeDesc.references, videoEncodeDesc.h265ReferenceDescs, videoEncodeDesc.referenceNum, pictureOrderCount, lists, initialLists)
            && video::h265::AreEncodeListsInitial(lists, initialLists);
        NRI_RETURN_ON_FAILURE(&m_Device, isInitial, ReturnVoid(), "the PPS has no 'LISTS_MODIFICATION_PRESENT': H.265 List0/List1 must be in the initial reference picture list order (preceding pictures by descending, following pictures by ascending picture order count)");
    }

    if (videoEncodeDesc.av1PictureDesc && !IsVideoAV1EncodePictureDescValid(videoEncodeDesc)) {
        NRI_REPORT_ERROR(&m_Device, "'av1PictureDesc' is invalid");
        return;
    }

    // The setup slot is always written (VUID-vkCmdEncodeVideoKHR-pEncodeInfo-08377), also for non-reference pictures (B frames, AV1 "refreshFrameFlags = 0")
    NRI_RETURN_ON_FAILURE(&m_Device, !sessionVal.GetDesc().maxReferenceNum || videoEncodeDesc.reconstructedPicture, ReturnVoid(), "'reconstructedPicture' is required in sessions with DPB slots ('maxReferenceNum' > 0), also for non-reference pictures");

    VideoEncodeDesc videoEncodeDescImpl = videoEncodeDesc;
    videoEncodeDescImpl.session = videoEncodeDesc.session ? ((VideoSessionVal*)videoEncodeDesc.session)->GetImpl() : nullptr;
    videoEncodeDescImpl.parameters = videoEncodeDesc.parameters ? ((VideoSessionParametersVal*)videoEncodeDesc.parameters)->GetImpl() : nullptr;
    videoEncodeDescImpl.srcPicture = videoEncodeDesc.srcPicture ? ((VideoPictureVal*)videoEncodeDesc.srcPicture)->GetImpl() : nullptr;
    videoEncodeDescImpl.dstBitstream.buffer = NRI_GET_IMPL(Buffer, videoEncodeDesc.dstBitstream.buffer);
    videoEncodeDescImpl.reconstructedPicture = videoEncodeDesc.reconstructedPicture ? ((VideoPictureVal*)videoEncodeDesc.reconstructedPicture)->GetImpl() : nullptr;
    videoEncodeDescImpl.metadata = NRI_GET_IMPL(Buffer, videoEncodeDesc.metadata);
    videoEncodeDescImpl.resolvedMetadata = NRI_GET_IMPL(Buffer, videoEncodeDesc.resolvedMetadata);

    Scratch<VideoReference> references = NRI_ALLOCATE_SCRATCH(m_Device, VideoReference, videoEncodeDesc.references ? videoEncodeDesc.referenceNum : 0);
    if (videoEncodeDesc.references) {
        for (uint32_t i = 0; i < videoEncodeDesc.referenceNum; i++) {
            references[i] = videoEncodeDesc.references[i];
            references[i].picture = references[i].picture ? ((VideoPictureVal*)references[i].picture)->GetImpl() : nullptr;
        }

        videoEncodeDescImpl.references = references;
    }

    GetVideoInterfaceImpl().CmdEncodeVideo(*GetImpl(), videoEncodeDescImpl);
}

NRI_INLINE void CommandBufferVal::ResolveVideoEncodeFeedback(VideoSession& videoSession, Buffer& resolvedMetadata, uint64_t resolvedMetadataOffset) {
    VideoSessionVal& videoSessionVal = (VideoSessionVal&)videoSession;
    BufferVal& resolvedMetadataVal = (BufferVal&)resolvedMetadata;

    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, ReturnVoid(), "the command buffer must be in the recording state");
    NRI_RETURN_ON_FAILURE(&m_Device, videoSessionVal.GetDesc().type == VideoSessionType::ENCODE, ReturnVoid(), "'videoSession' must be an encode session");
    NRI_RETURN_ON_FAILURE(&m_Device, videoSessionVal.GetCapabilities().encodeFeedbackSupported, ReturnVoid(), "encode feedback is unsupported by the video session");
    NRI_RETURN_ON_FAILURE(&m_Device, !videoSessionVal.GetCapabilities().encodeFeedbackResolveRequired || m_QueueType == videoSessionVal.GetCapabilities().resolvedMetadataQueueType, ReturnVoid(), "the command buffer queue does not match 'VideoCapabilities::resolvedMetadataQueueType'");
    NRI_RETURN_ON_FAILURE(&m_Device, (resolvedMetadataVal.GetDesc().usage & BufferUsageBits::VIDEO_ENCODE) != 0, ReturnVoid(), "'resolvedMetadata' must have VIDEO_ENCODE usage");
    NRI_RETURN_ON_FAILURE(&m_Device, videoSessionVal.IsResolvedMetadataRangeValid(resolvedMetadataVal, resolvedMetadataOffset), ReturnVoid(), "'resolvedMetadata' must be an aligned buffer range with the session-required size");

    GetVideoInterfaceImpl().CmdResolveVideoEncodeFeedback(*GetImpl(), *videoSessionVal.GetImpl(), *resolvedMetadataVal.GetImpl(), resolvedMetadataOffset);
}

NRI_INLINE Result CommandBufferVal::Begin(const DescriptorPool* descriptorPool) {
    NRI_RETURN_ON_FAILURE(&m_Device, !m_IsRecordingStarted, Result::FAILURE, "already in the recording state");

    if (descriptorPool) {
        const DescriptorPoolVal& descriptorPoolVal = *(DescriptorPoolVal*)descriptorPool;
        NRI_RETURN_ON_FAILURE(&m_Device, !descriptorPoolVal.IsCopySource(), Result::INVALID_ARGUMENT, "'descriptorPool' must not have 'DescriptorPoolBits::COPY_SOURCE'");
    }

    DescriptorPool* descriptorPoolImpl = NRI_GET_IMPL(DescriptorPool, descriptorPool);
    Result result = GetCoreInterfaceImpl().BeginCommandBuffer(*GetImpl(), descriptorPoolImpl);
    if (result == Result::SUCCESS)
        m_IsRecordingStarted = true;

    m_PipelineLayout = nullptr;
    m_Pipeline = nullptr;

    ResetDescriptorSets();
    ResetAttachments();

    return result;
}

NRI_INLINE Result CommandBufferVal::End() {
    NRI_RETURN_ON_FAILURE(&m_Device, m_IsRecordingStarted, Result::FAILURE, "not in the recording state");

    if (m_AnnotationStack > 0)
        NRI_REPORT_ERROR(&m_Device, "'CmdBeginAnnotation' is called more times than 'CmdEndAnnotation'");
    else if (m_AnnotationStack < 0)
        NRI_REPORT_ERROR(&m_Device, "'CmdEndAnnotation' is called more times than 'CmdBeginAnnotation'");

    Result result = GetCoreInterfaceImpl().EndCommandBuffer(*GetImpl());
    m_IsRecordingStarted = m_IsWrapped;

    return result;
}
