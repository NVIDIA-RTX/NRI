// © 2026 NVIDIA Corporation

Result MemoryWGPU::Create(const AllocateMemoryDesc& allocateMemoryDesc) {
    // WebGPU allocates resource memory internally
    m_Desc = allocateMemoryDesc;

    return Result::SUCCESS;
}
