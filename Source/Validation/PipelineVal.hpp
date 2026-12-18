// © 2021 NVIDIA Corporation

PipelineVal::PipelineVal(DeviceVal& device, Pipeline* pipeline)
    : ObjectVal(device, pipeline) {
}

PipelineVal::PipelineVal(DeviceVal& device, Pipeline* pipeline, const GraphicsPipelineDesc& graphicsPipelineDesc)
    : ObjectVal(device, pipeline)
    , m_PipelineLayout(graphicsPipelineDesc.pipelineLayout) {
}

PipelineVal::PipelineVal(DeviceVal& device, Pipeline* pipeline, const ComputePipelineDesc& computePipelineDesc)
    : ObjectVal(device, pipeline)
    , m_PipelineLayout(computePipelineDesc.pipelineLayout) {
}

PipelineVal::PipelineVal(DeviceVal& device, Pipeline* pipeline, const RayTracingPipelineDesc& rayTracingPipelineDesc)
    : ObjectVal(device, pipeline)
    , m_PipelineLayout(rayTracingPipelineDesc.pipelineLayout)
    , m_ShaderGroupNum(rayTracingPipelineDesc.shaderGroupNum)
    , m_ShaderRecordSize(rayTracingPipelineDesc.shaderRecord.size) {
}

NRI_INLINE Result PipelineVal::WriteShaderBindingTable(const ShaderBindingTableDesc& desc, uint64_t dstSize, void* dst) const {
    ShaderBindingTableLayout layout = {};
    Result result = m_Device.GetShaderBindingTableLayout(desc, layout);
    if (result != Result::SUCCESS)
        return result;

    NRI_RETURN_ON_FAILURE(&m_Device, !m_ShaderGroupNum || desc.recordDataSize == m_ShaderRecordSize, Result::INVALID_ARGUMENT, "'recordDataSize' differs from the pipeline's 'shaderRecord.size'");
    NRI_RETURN_ON_FAILURE(&m_Device, dst && dstSize >= layout.size && layout.size <= SIZE_MAX, Result::INVALID_ARGUMENT, "'dst' is NULL or too small");

    const ShaderTableDesc tables[] = {{&desc.raygen, 1}, desc.miss, desc.hit, desc.callable};
    for (const ShaderTableDesc& table : tables) {
        NRI_RETURN_ON_FAILURE(&m_Device, !table.recordNum || table.records, Result::INVALID_ARGUMENT, "'records' is NULL");

        for (uint32_t i = 0; i < table.recordNum; i++)
            NRI_RETURN_ON_FAILURE(&m_Device, !m_ShaderGroupNum || table.records[i].shaderGroupIndex < m_ShaderGroupNum, Result::INVALID_ARGUMENT, "'shaderGroupIndex' exceeds the pipeline's shader group count");
    }

    return GetRayTracingInterfaceImpl().WriteShaderBindingTable(*GetImpl(), desc, dstSize, dst);
}

NRI_INLINE Result PipelineVal::WriteShaderGroupIdentifiers(uint32_t baseShaderGroupIndex, uint32_t shaderGroupNum, uint32_t dstStride, void* dst) {
    uint32_t identifierSize = m_Device.GetDesc().shaderStage.rayTracing.shaderGroupIdentifierSize;

    NRI_RETURN_ON_FAILURE(&m_Device, shaderGroupNum != 0, Result::INVALID_ARGUMENT, "'shaderGroupNum' is 0");
    NRI_RETURN_ON_FAILURE(&m_Device, (m_ShaderGroupNum == 0 || (uint64_t)baseShaderGroupIndex + shaderGroupNum <= m_ShaderGroupNum), Result::INVALID_ARGUMENT, "'baseShaderGroupIndex + shaderGroupNum' > the pipeline's 'shaderGroupNum=%u'", m_ShaderGroupNum);
    NRI_RETURN_ON_FAILURE(&m_Device, dst != nullptr, Result::INVALID_ARGUMENT, "'dst' is NULL");
    NRI_RETURN_ON_FAILURE(&m_Device, dstStride >= identifierSize, Result::INVALID_ARGUMENT, "'dstStride' is less than 'shaderStage.rayTracing.shaderGroupIdentifierSize'");

    return GetRayTracingInterfaceImpl().WriteShaderGroupIdentifiers(*GetImpl(), baseShaderGroupIndex, shaderGroupNum, dstStride, dst);
}
