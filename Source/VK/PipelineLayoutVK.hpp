// © 2021 NVIDIA Corporation

static inline VkShaderStageFlags GetSupportedShaderStageFlags(const DeviceVK& device, StageBits shaderStages, StageBits pipelineLayoutShaderStages) {
    const StageBits stages = GetEffectiveShaderStages(shaderStages, pipelineLayoutShaderStages);
    return GetShaderStageFlags(stages) & GetShaderStageFlags(device.GetSupportedShaderStages());
}

static inline SamplerDesc GetEmbeddedSamplerDesc(const SamplerDesc& samplerDesc) {
    SamplerDesc embeddedSamplerDesc = samplerDesc;
    const Color& borderColor = samplerDesc.borderColor;
    const bool isZeroColor = borderColor.ui.x == 0 && borderColor.ui.y == 0 && borderColor.ui.z == 0;
    const bool isZeroAlpha = borderColor.ui.w == 0;

    if (samplerDesc.isInteger)
        embeddedSamplerDesc.borderColor.ui = isZeroColor ? Color32ui{0, 0, 0, 1} : Color32ui{1, 1, 1, 1};
    else if (isZeroColor && isZeroAlpha)
        embeddedSamplerDesc.borderColor.f = {};
    else
        embeddedSamplerDesc.borderColor.f = isZeroColor ? Color32f{0.0f, 0.0f, 0.0f, 1.0f} : Color32f{1.0f, 1.0f, 1.0f, 1.0f};

    return embeddedSamplerDesc;
}

PipelineLayoutVK::~PipelineLayoutVK() {
    const auto& vk = m_Device.GetDispatchTable();
    const auto allocationCallbacks = m_Device.GetVkAllocationCallbacks();

    if (m_Handle)
        vk.DestroyPipelineLayout(m_Device, m_Handle, allocationCallbacks);

    for (auto handle : m_DescriptorSetLayouts)
        vk.DestroyDescriptorSetLayout(m_Device, handle, allocationCallbacks);

    for (auto handle : m_ImmutableSamplers)
        vk.DestroySampler(m_Device, handle, allocationCallbacks);
}

Result PipelineLayoutVK::Create(const PipelineLayoutDesc& pipelineLayoutDesc) {
    m_ShaderStages = GetEffectiveShaderStages(pipelineLayoutDesc.shaderStages);
    m_ShaderStages &= m_Device.GetSupportedShaderStages();

    // Binding offsets
    bool ignoreGlobalSPIRVOffsets = (pipelineLayoutDesc.flags & PipelineLayoutBits::IGNORE_GLOBAL_SPIRV_OFFSETS) != 0;

    VKBindingOffsets vkBindingOffsets = {};
    if (!ignoreGlobalSPIRVOffsets)
        vkBindingOffsets = m_Device.GetBindingOffsets();

    std::array<uint32_t, (size_t)DescriptorType::MAX_NUM> bindingOffsets = {};
    bindingOffsets[(size_t)DescriptorType::SAMPLER] = vkBindingOffsets.sRegister;
    bindingOffsets[(size_t)DescriptorType::TEXTURE] = vkBindingOffsets.tRegister;
    bindingOffsets[(size_t)DescriptorType::STORAGE_TEXTURE] = vkBindingOffsets.uRegister;
    bindingOffsets[(size_t)DescriptorType::BUFFER] = vkBindingOffsets.tRegister;
    bindingOffsets[(size_t)DescriptorType::STORAGE_BUFFER] = vkBindingOffsets.uRegister;
    bindingOffsets[(size_t)DescriptorType::CONSTANT_BUFFER] = vkBindingOffsets.bRegister;
    bindingOffsets[(size_t)DescriptorType::STRUCTURED_BUFFER] = vkBindingOffsets.tRegister;
    bindingOffsets[(size_t)DescriptorType::STORAGE_STRUCTURED_BUFFER] = vkBindingOffsets.uRegister;
    bindingOffsets[(size_t)DescriptorType::ACCELERATION_STRUCTURE] = vkBindingOffsets.tRegister;

    const PipelineLayoutBits directlyIndexed = PipelineLayoutBits::SAMPLER_HEAP_DIRECTLY_INDEXED | PipelineLayoutBits::RESOURCE_HEAP_DIRECTLY_INDEXED;
    m_IsDescriptorHeap = pipelineLayoutDesc.descriptorSetNum == 0 && (pipelineLayoutDesc.flags & directlyIndexed) != 0;
    if (m_IsDescriptorHeap) {
        m_BindingInfo.rootRegisterSpace = pipelineLayoutDesc.rootRegisterSpace;
        if (pipelineLayoutDesc.rootConstantNum)
            m_BindingInfo.rootConstants.insert(m_BindingInfo.rootConstants.end(), pipelineLayoutDesc.rootConstants, pipelineLayoutDesc.rootConstants + pipelineLayoutDesc.rootConstantNum);
        if (pipelineLayoutDesc.rootDescriptorNum)
            m_BindingInfo.rootDescriptors.insert(m_BindingInfo.rootDescriptors.end(), pipelineLayoutDesc.rootDescriptors, pipelineLayoutDesc.rootDescriptors + pipelineLayoutDesc.rootDescriptorNum);
        if (pipelineLayoutDesc.rootSamplerNum)
            m_BindingInfo.rootSamplers.insert(m_BindingInfo.rootSamplers.end(), pipelineLayoutDesc.rootSamplers, pipelineLayoutDesc.rootSamplers + pipelineLayoutDesc.rootSamplerNum);

        m_BindingInfo.pushConstants.reserve(pipelineLayoutDesc.rootConstantNum);
        m_BindingInfo.pushDescriptors.reserve(pipelineLayoutDesc.rootDescriptorNum);

        uint32_t offset = 0;
        for (uint32_t i = 0; i < pipelineLayoutDesc.rootConstantNum; i++) {
            const RootConstantDesc& rootConstantDesc = pipelineLayoutDesc.rootConstants[i];
            m_BindingInfo.pushConstants.push_back({GetSupportedShaderStageFlags(m_Device, rootConstantDesc.shaderStages, m_ShaderStages), offset});
            offset += rootConstantDesc.size;
        }

        offset = Align(offset, sizeof(uint64_t));
        for (uint32_t i = 0; i < pipelineLayoutDesc.rootDescriptorNum; i++) {
            m_BindingInfo.pushDescriptors.push_back(offset);
            offset += sizeof(uint64_t);
        }

        m_BindingInfo.rootSamplerBindingOffset = pipelineLayoutDesc.rootDescriptorNum;
        m_BindingInfo.ignoreGlobalSPIRVOffsets = ignoreGlobalSPIRVOffsets;

        return Result::SUCCESS;
    }

    // Binding info
    size_t rangeNum = 0;
    for (uint32_t i = 0; i < pipelineLayoutDesc.descriptorSetNum; i++)
        rangeNum += pipelineLayoutDesc.descriptorSets[i].rangeNum;

    m_BindingInfo.sets.insert(m_BindingInfo.sets.begin(), pipelineLayoutDesc.descriptorSets, pipelineLayoutDesc.descriptorSets + pipelineLayoutDesc.descriptorSetNum);
    m_BindingInfo.ranges.reserve(rangeNum);
    m_BindingInfo.pushConstants.reserve(pipelineLayoutDesc.rootConstantNum);
    m_BindingInfo.pushDescriptors.reserve(pipelineLayoutDesc.rootDescriptorNum + pipelineLayoutDesc.rootSamplerNum);
    m_BindingInfo.rootRegisterSpace = pipelineLayoutDesc.rootRegisterSpace;
    m_BindingInfo.rootSamplerBindingOffset = pipelineLayoutDesc.rootDescriptorNum;

    // Descriptor sets
    uint32_t setNum = 0;

    for (uint32_t i = 0; i < pipelineLayoutDesc.descriptorSetNum; i++) {
        const DescriptorSetDesc& descriptorSetDesc = pipelineLayoutDesc.descriptorSets[i];

        // Create "non-push" set layout
        VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
        Result result = CreateSetLayout(&descriptorSetLayout, descriptorSetDesc, nullptr, 0, ignoreGlobalSPIRVOffsets, false);
        if (result != Result::SUCCESS)
            return result;

        m_DescriptorSetLayouts.push_back(descriptorSetLayout);
        setNum = std::max(setNum, descriptorSetDesc.registerSpace);

        // Binding info
        m_BindingInfo.sets[i].ranges = m_BindingInfo.ranges.data() + m_BindingInfo.ranges.size();
        m_BindingInfo.ranges.insert(m_BindingInfo.ranges.end(), descriptorSetDesc.ranges, descriptorSetDesc.ranges + descriptorSetDesc.rangeNum);

        DescriptorRangeDesc* ranges = (DescriptorRangeDesc*)m_BindingInfo.sets[i].ranges;
        for (uint32_t j = 0; j < descriptorSetDesc.rangeNum; j++)
            ranges[j].baseRegisterIndex += bindingOffsets[(uint32_t)descriptorSetDesc.ranges[j].descriptorType];
    }

    // Root constants
    Scratch<VkPushConstantRange> pushConstantRanges = NRI_ALLOCATE_SCRATCH(m_Device, VkPushConstantRange, pipelineLayoutDesc.rootConstantNum);

    uint32_t offset = 0;
    for (uint32_t i = 0; i < pipelineLayoutDesc.rootConstantNum; i++) {
        const RootConstantDesc& pushConstantDesc = pipelineLayoutDesc.rootConstants[i];

        VkPushConstantRange& range = pushConstantRanges[i];
        range = {};
        range.stageFlags = GetSupportedShaderStageFlags(m_Device, pushConstantDesc.shaderStages, m_ShaderStages);
        range.offset = offset;
        range.size = pushConstantDesc.size;

        offset += pushConstantDesc.size;

        // Binding info
        m_BindingInfo.pushConstants.push_back({range.stageFlags, range.offset});
    }

    // Root descriptors & samplers
    bool hasRootSet = pipelineLayoutDesc.rootDescriptorNum || pipelineLayoutDesc.rootSamplerNum;

    if (hasRootSet) {
        Scratch<DescriptorRangeDesc> rootRanges = NRI_ALLOCATE_SCRATCH(m_Device, DescriptorRangeDesc, pipelineLayoutDesc.rootDescriptorNum);

        DescriptorSetDesc rootSet = {};
        rootSet.ranges = rootRanges;
        rootSet.registerSpace = pipelineLayoutDesc.rootRegisterSpace;
        rootSet.rangeNum = pipelineLayoutDesc.rootDescriptorNum;

        // Root descriptors
        for (uint32_t i = 0; i < pipelineLayoutDesc.rootDescriptorNum; i++) {
            const RootDescriptorDesc& rootDescriptorDesc = pipelineLayoutDesc.rootDescriptors[i];
            DescriptorRangeDesc& range = rootRanges[i];

            range = {};
            range.baseRegisterIndex = rootDescriptorDesc.registerIndex;
            range.descriptorNum = 1;
            range.descriptorType = rootDescriptorDesc.descriptorType;
            range.shaderStages = rootDescriptorDesc.shaderStages;

            // Binding info
            uint32_t registerIndex = rootDescriptorDesc.registerIndex + bindingOffsets[(uint32_t)rootDescriptorDesc.descriptorType];
            m_BindingInfo.pushDescriptors.push_back(registerIndex);
        }

        // Root samplers
        for (uint32_t i = 0; i < pipelineLayoutDesc.rootSamplerNum; i++) {
            const RootSamplerDesc& rootSamplerDesc = pipelineLayoutDesc.rootSamplers[i];

            // Binding info
            uint32_t registerIndex = rootSamplerDesc.registerIndex + bindingOffsets[(uint32_t)DescriptorType::SAMPLER];
            m_BindingInfo.pushDescriptors.push_back(registerIndex);
        }

        // Create "push" set layout
        VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
        Result result = CreateSetLayout(&descriptorSetLayout, rootSet, pipelineLayoutDesc.rootSamplers, pipelineLayoutDesc.rootSamplerNum, ignoreGlobalSPIRVOffsets, true);
        if (result != Result::SUCCESS)
            return result;

        m_DescriptorSetLayouts.push_back(descriptorSetLayout);
        setNum = std::max(setNum, pipelineLayoutDesc.rootRegisterSpace);
    }

    // Allocate temp memory for ALL "register spaces" making the entire range consecutive (thanks to VK API!)
    setNum++;
    Scratch<VkDescriptorSetLayout> descriptorSetLayouts = NRI_ALLOCATE_SCRATCH(m_Device, VkDescriptorSetLayout, setNum);

    bool hasGaps = setNum > (pipelineLayoutDesc.descriptorSetNum + (hasRootSet ? 1 : 0));
    if (hasGaps) {
        // Create a "dummy" set layout
        VkDescriptorSetLayout dummyDescriptorSetLayout = VK_NULL_HANDLE;
        Result result = CreateSetLayout(&dummyDescriptorSetLayout, {}, nullptr, 0, ignoreGlobalSPIRVOffsets, false);
        if (result != Result::SUCCESS)
            return result;

        m_DescriptorSetLayouts.push_back(dummyDescriptorSetLayout);

        for (uint32_t i = 0; i < setNum; i++)
            descriptorSetLayouts[i] = dummyDescriptorSetLayout;
    }

    // Populate descriptor set layouts in "register space" order
    for (uint32_t i = 0; i < pipelineLayoutDesc.descriptorSetNum; i++) {
        uint32_t setIndex = pipelineLayoutDesc.descriptorSets[i].registerSpace;
        descriptorSetLayouts[setIndex] = m_DescriptorSetLayouts[i];
    }

    if (hasRootSet) {
        uint32_t setIndex = pipelineLayoutDesc.rootRegisterSpace;
        descriptorSetLayouts[setIndex] = m_DescriptorSetLayouts[pipelineLayoutDesc.descriptorSetNum];
    }

    // Create pipeline layout
    VkPipelineLayoutCreateInfo pipelineLayoutCreateInfo = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pipelineLayoutCreateInfo.setLayoutCount = setNum;
    pipelineLayoutCreateInfo.pSetLayouts = descriptorSetLayouts;
    pipelineLayoutCreateInfo.pushConstantRangeCount = pipelineLayoutDesc.rootConstantNum;
    pipelineLayoutCreateInfo.pPushConstantRanges = pushConstantRanges;

    const auto& vk = m_Device.GetDispatchTable();
    VkResult vkResult = vk.CreatePipelineLayout(m_Device, &pipelineLayoutCreateInfo, m_Device.GetVkAllocationCallbacks(), &m_Handle);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkCreatePipelineLayout");

    return Result::SUCCESS;
}

uint32_t PipelineLayoutVK::SetupDescriptorHeapMappings(VkShaderStageFlagBits stage, VkDescriptorSetAndBindingMappingEXT* mappings, DescriptorHeapMappingSamplerVK* samplers) const {
    const VKBindingOffsets bindingOffsets = m_BindingInfo.ignoreGlobalSPIRVOffsets ? VKBindingOffsets{} : m_Device.GetBindingOffsets();
    uint32_t mappingNum = 0;
    uint32_t samplerNum = 0;

    for (uint32_t i = 0; i < m_BindingInfo.rootConstants.size(); i++) {
        const RootConstantDesc& desc = m_BindingInfo.rootConstants[i];
        if (!(GetSupportedShaderStageFlags(m_Device, desc.shaderStages, m_ShaderStages) & stage))
            continue;

        VkDescriptorSetAndBindingMappingEXT& mapping = mappings[mappingNum++];
        mapping = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_AND_BINDING_MAPPING_EXT};
        mapping.descriptorSet = m_BindingInfo.rootRegisterSpace;
        mapping.firstBinding = desc.registerIndex + bindingOffsets.bRegister;
        mapping.bindingCount = 1;
        mapping.resourceMask = VK_SPIRV_RESOURCE_TYPE_UNIFORM_BUFFER_BIT_EXT;
        mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_PUSH_DATA_EXT;
        mapping.sourceData.pushDataOffset = m_BindingInfo.pushConstants[i].offset;
    }

    for (uint32_t i = 0; i < m_BindingInfo.rootDescriptors.size(); i++) {
        const RootDescriptorDesc& desc = m_BindingInfo.rootDescriptors[i];
        if (!(GetSupportedShaderStageFlags(m_Device, desc.shaderStages, m_ShaderStages) & stage))
            continue;

        VkDescriptorSetAndBindingMappingEXT& mapping = mappings[mappingNum++];
        mapping = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_AND_BINDING_MAPPING_EXT};
        mapping.descriptorSet = m_BindingInfo.rootRegisterSpace;
        mapping.firstBinding = desc.registerIndex;
        mapping.bindingCount = 1;
        mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_PUSH_ADDRESS_EXT;
        mapping.sourceData.pushAddressOffset = m_BindingInfo.pushDescriptors[i];

        switch (desc.descriptorType) {
            case DescriptorType::CONSTANT_BUFFER:
                mapping.firstBinding += bindingOffsets.bRegister;
                mapping.resourceMask = VK_SPIRV_RESOURCE_TYPE_UNIFORM_BUFFER_BIT_EXT;
                break;
            case DescriptorType::STORAGE_STRUCTURED_BUFFER:
                mapping.firstBinding += bindingOffsets.uRegister;
                mapping.resourceMask = VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT;
                break;
            case DescriptorType::ACCELERATION_STRUCTURE:
                mapping.firstBinding += bindingOffsets.tRegister;
                mapping.resourceMask = VK_SPIRV_RESOURCE_TYPE_ACCELERATION_STRUCTURE_BIT_EXT;
                break;
            default:
                mapping.firstBinding += bindingOffsets.tRegister;
                mapping.resourceMask = VK_SPIRV_RESOURCE_TYPE_READ_ONLY_STORAGE_BUFFER_BIT_EXT;
                break;
        }
    }

    for (const RootSamplerDesc& desc : m_BindingInfo.rootSamplers) {
        if (!(GetSupportedShaderStageFlags(m_Device, desc.shaderStages, m_ShaderStages) & stage))
            continue;

        const SamplerDesc samplerDesc = GetEmbeddedSamplerDesc(desc.desc);
        DescriptorHeapMappingSamplerVK& sampler = samplers[samplerNum];
        sampler = {};
        sampler.sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sampler.reduction.sType = VK_STRUCTURE_TYPE_SAMPLER_REDUCTION_MODE_CREATE_INFO;
        VkSamplerCustomBorderColorCreateInfoEXT borderColor = {VK_STRUCTURE_TYPE_SAMPLER_CUSTOM_BORDER_COLOR_CREATE_INFO_EXT};
        m_Device.FillCreateInfo(samplerDesc, sampler.sampler, sampler.reduction, borderColor);

        VkDescriptorSetAndBindingMappingEXT& mapping = mappings[mappingNum++];
        mapping = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_AND_BINDING_MAPPING_EXT};
        mapping.descriptorSet = m_BindingInfo.rootRegisterSpace;
        mapping.firstBinding = desc.registerIndex + bindingOffsets.sRegister;
        mapping.bindingCount = 1;
        mapping.resourceMask = VK_SPIRV_RESOURCE_TYPE_SAMPLER_BIT_EXT;
        mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
        mapping.sourceData.constantOffset.pEmbeddedSampler = &sampler.sampler;
        samplerNum++;
    }

    return mappingNum;
}

Result PipelineLayoutVK::CreateSetLayout(VkDescriptorSetLayout* setLayout, const DescriptorSetDesc& descriptorSetDesc, const RootSamplerDesc* rootSamplers, uint32_t rootSamplerNum, bool ignoreGlobalSPIRVOffsets, bool isPush) {
    const DeviceDesc& deviceDesc = m_Device.GetDesc();

    // Binding offsets
    VKBindingOffsets vkBindingOffsets = {};
    if (!ignoreGlobalSPIRVOffsets)
        vkBindingOffsets = m_Device.GetBindingOffsets();

    std::array<uint32_t, (size_t)DescriptorType::MAX_NUM> bindingOffsets = {};
    bindingOffsets[(size_t)DescriptorType::SAMPLER] = vkBindingOffsets.sRegister;
    bindingOffsets[(size_t)DescriptorType::TEXTURE] = vkBindingOffsets.tRegister;
    bindingOffsets[(size_t)DescriptorType::STORAGE_TEXTURE] = vkBindingOffsets.uRegister;
    bindingOffsets[(size_t)DescriptorType::BUFFER] = vkBindingOffsets.tRegister;
    bindingOffsets[(size_t)DescriptorType::STORAGE_BUFFER] = vkBindingOffsets.uRegister;
    bindingOffsets[(size_t)DescriptorType::CONSTANT_BUFFER] = vkBindingOffsets.bRegister;
    bindingOffsets[(size_t)DescriptorType::STRUCTURED_BUFFER] = vkBindingOffsets.tRegister;
    bindingOffsets[(size_t)DescriptorType::STORAGE_STRUCTURED_BUFFER] = vkBindingOffsets.uRegister;
    bindingOffsets[(size_t)DescriptorType::ACCELERATION_STRUCTURE] = vkBindingOffsets.tRegister;

    // Count
    uint32_t bindingMaxNum = rootSamplerNum;
    for (uint32_t i = 0; i < descriptorSetDesc.rangeNum; i++) {
        const DescriptorRangeDesc& range = descriptorSetDesc.ranges[i];
        bool isArray = range.flags & (DescriptorRangeBits::ARRAY | DescriptorRangeBits::VARIABLE_SIZED_ARRAY);
        bindingMaxNum += isArray ? 1 : range.descriptorNum;
    }

    // Allocate scratch
    Scratch<VkDescriptorSetLayoutBinding> bindings = NRI_ALLOCATE_SCRATCH(m_Device, VkDescriptorSetLayoutBinding, bindingMaxNum);
    Scratch<VkDescriptorBindingFlags> bindingFlags = NRI_ALLOCATE_SCRATCH(m_Device, VkDescriptorBindingFlags, bindingMaxNum);
    Scratch<VkMutableDescriptorTypeListEXT> mutableTypeLists = NRI_ALLOCATE_SCRATCH(m_Device, VkMutableDescriptorTypeListEXT, bindingMaxNum);
    Scratch<VkSampler> immutableSamplers = NRI_ALLOCATE_SCRATCH(m_Device, VkSampler, rootSamplerNum);
    uint32_t bindingNum = 0;

    // Add ranges
    const VkDescriptorType mutableTypes[] = {
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
        VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR,
    };
    const VkMutableDescriptorTypeListEXT mutableTypeList = {deviceDesc.tiers.rayTracing ? 7u : 6u, mutableTypes};

    for (uint32_t i = 0; i < descriptorSetDesc.rangeNum; i++) {
        const DescriptorRangeDesc& range = descriptorSetDesc.ranges[i];
        uint32_t baseBindingIndex = range.baseRegisterIndex + bindingOffsets[(uint32_t)range.descriptorType];

        VkDescriptorBindingFlags flags = 0;
        if (range.flags & DescriptorRangeBits::PARTIALLY_BOUND)
            flags |= VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT;
        if (range.flags & DescriptorRangeBits::ALLOW_UPDATE_AFTER_SET)
            flags |= VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;

        uint32_t descriptorNum = 1;
        bool isArray = range.flags & (DescriptorRangeBits::ARRAY | DescriptorRangeBits::VARIABLE_SIZED_ARRAY);

        if (isArray) {
            if (range.flags & DescriptorRangeBits::VARIABLE_SIZED_ARRAY)
                flags |= VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT;
        } else
            descriptorNum = range.descriptorNum;

        for (uint32_t j = 0; j < descriptorNum; j++) {
            VkDescriptorSetLayoutBinding& binding = bindings[bindingNum];
            binding = {};
            binding.binding = baseBindingIndex + j;
            binding.descriptorCount = isArray ? range.descriptorNum : 1;
            binding.stageFlags = GetSupportedShaderStageFlags(m_Device, range.shaderStages, m_ShaderStages);

            bindingFlags[bindingNum] = flags;

            binding.descriptorType = GetDescriptorType(range.descriptorType);
            if (range.descriptorType == DescriptorType::MUTABLE)
                mutableTypeLists[bindingNum] = mutableTypeList;
            else
                mutableTypeLists[bindingNum] = {};

            bindingNum++;
        }
    }

    // Add root samplers
    for (uint32_t i = 0; i < rootSamplerNum; i++) {
        const RootSamplerDesc& rootSamplerDesc = rootSamplers[i];

        VkSamplerCreateInfo info = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        VkSamplerReductionModeCreateInfo reductionModeInfo = {VK_STRUCTURE_TYPE_SAMPLER_REDUCTION_MODE_CREATE_INFO};
        VkSamplerCustomBorderColorCreateInfoEXT borderColorInfo = {VK_STRUCTURE_TYPE_SAMPLER_CUSTOM_BORDER_COLOR_CREATE_INFO_EXT};
        m_Device.FillCreateInfo(rootSamplerDesc.desc, info, reductionModeInfo, borderColorInfo);

        const auto& vk = m_Device.GetDispatchTable();
        VkResult vkResult = vk.CreateSampler(m_Device, &info, m_Device.GetVkAllocationCallbacks(), &immutableSamplers[i]);
        NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkCreateSampler");

        m_ImmutableSamplers.push_back(immutableSamplers[i]);

        VkDescriptorSetLayoutBinding& binding = bindings[bindingNum];
        binding = {};
        binding.binding = rootSamplerDesc.registerIndex + bindingOffsets[(uint32_t)DescriptorType::SAMPLER];
        binding.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        binding.descriptorCount = 1;
        binding.stageFlags = GetSupportedShaderStageFlags(m_Device, rootSamplerDesc.shaderStages, m_ShaderStages);
        binding.pImmutableSamplers = &immutableSamplers[i];

        bindingFlags[bindingNum] = 0;
        mutableTypeLists[bindingNum] = {};

        bindingNum++;
    }

    // Create layout
    VkMutableDescriptorTypeCreateInfoEXT mutableTypeInfo = {VK_STRUCTURE_TYPE_MUTABLE_DESCRIPTOR_TYPE_CREATE_INFO_EXT};
    mutableTypeInfo.mutableDescriptorTypeListCount = bindingNum;
    mutableTypeInfo.pMutableDescriptorTypeLists = mutableTypeLists;

    VkDescriptorSetLayoutBindingFlagsCreateInfo bindingFlagsInfo = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO};
    bindingFlagsInfo.pNext = deviceDesc.features.mutableDescriptorType ? &mutableTypeInfo : nullptr;
    bindingFlagsInfo.bindingCount = bindingNum;
    bindingFlagsInfo.pBindingFlags = bindingFlags;

    VkDescriptorSetLayoutCreateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    info.pNext = &bindingFlagsInfo;
    info.bindingCount = bindingNum;
    info.pBindings = bindings;
    info.flags = HasUpdateAfterSetRanges(descriptorSetDesc) ? VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT : 0;

    if (isPush)
        info.flags |= VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT;

    const auto& vk = m_Device.GetDispatchTable();
    VkResult vkResult = vk.CreateDescriptorSetLayout(m_Device, &info, m_Device.GetVkAllocationCallbacks(), setLayout);
    NRI_RETURN_ON_BAD_VKRESULT(&m_Device, vkResult, "vkCreateDescriptorSetLayout");

    return Result::SUCCESS;
}

NRI_INLINE void PipelineLayoutVK::SetDebugName(const char* name) {
    m_Device.SetDebugNameToTrivialObject(VK_OBJECT_TYPE_PIPELINE_LAYOUT, (uint64_t)m_Handle, name);
}
