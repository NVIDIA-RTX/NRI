// © 2026 NVIDIA Corporation

MemoryD3D11::~MemoryD3D11() {
    if (m_SparseSize)
        m_Device.FreeSparseMemory(m_SparseOffset, m_SparseSize);
}

Result MemoryD3D11::Create(const AllocateMemoryDesc& allocateMemoryDesc) {
    m_Location = (MemoryLocation)(allocateMemoryDesc.type & ~SPARSE_MEMORY_TYPE);
    m_Priority = allocateMemoryDesc.priority;

    if (allocateMemoryDesc.type & SPARSE_MEMORY_TYPE) {
        NRI_RETURN_ON_FAILURE(&m_Device, allocateMemoryDesc.size <= ((uint64_t)UINT32_MAX * SPARSE_TILE_SIZE), Result::OUT_OF_MEMORY, "The sparse allocation exceeds the D3D11 tile pool address space");

        uint64_t size = Align(allocateMemoryDesc.size, (uint64_t)SPARSE_TILE_SIZE);
        Result result = m_Device.AllocateSparseMemory(size, m_SparseOffset);

        if (result != Result::SUCCESS)
            return result;

        m_SparseSize = size;
    }

    return Result::SUCCESS;
}
