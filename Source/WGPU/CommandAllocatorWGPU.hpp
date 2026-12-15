// © 2026 NVIDIA Corporation

Result CommandAllocatorWGPU::Create(const Queue& queue) {
    // WebGPU command encoders manage their own storage
    MaybeUnused(queue);

    return Result::SUCCESS;
}

Result CommandAllocatorWGPU::CreateCommandBuffer(CommandBuffer*& commandBuffer) {
    return m_Device.CreateImplementation<CommandBufferWGPU>(commandBuffer, (CommandAllocator&)*this);
}

void CommandAllocatorWGPU::Reset() {
    // Command buffers release their own resources
}
