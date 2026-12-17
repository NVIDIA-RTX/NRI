// © 2026 NVIDIA Corporation

#pragma once

#include "InternalShadersMetal.h"

namespace nri {

struct DeviceMetal final : public DeviceBase {
    inline MTL::Device* GetNativeObject() const {
        return m_Device;
    }

    inline MTL4::Compiler* GetCompiler() const {
        return m_Compiler;
    }

    inline InternalShadersMetal& GetInternalShaders() {
        return m_InternalShaders;
    }

    // Static data: "uint16_t" draw uniforms ("kIRArgumentBufferUniformsBindPoint") for index types 0-2 (not indexed, 16-bit, 32-bit)
    // at a 16 bytes stride, the first 16 bytes are zeros
    inline MTL::GPUAddress GetConstantsAddress(uint32_t index = 0) const {
        return m_ConstantsAddress + index * 16;
    }

    inline MTL::ResidencySet* GetResidencySet() const {
        return m_Residency;
    }

    inline const CoreInterface& GetCoreInterface() const {
        return m_Core;
    }

    template <typename Implementation, typename Interface, typename... Args>
    [[nodiscard]] inline Result CreateImplementation(Interface*& entity, Args&&... args) {
        return nri::CreateImplementation(GetAllocationCallbacks(), entity, Allocate<Implementation>(GetAllocationCallbacks(), *this), std::forward<Args>(args)...);
    }

    DeviceMetal(const CallbackInterface& callbacks, const AllocationCallbacks& allocationCallbacks);
    ~DeviceMetal();

    void AddResidency(MTL::Allocation* allocation);
    void RemoveResidency(MTL::Allocation* allocation);
    void CommitResidency(); // no-op if the residency set hasn't changed
    bool IsNativeAverageResolveSupported(Format format) const; // otherwise "AVERAGE" is resolved by a shader
    void AddQueueResidencySet(MTL::ResidencySet* residencySet);
    void RemoveQueueResidencySet(MTL::ResidencySet* residencySet);
    Result Create(const DeviceCreationDesc& desc, const DeviceCreationMetalDesc& metalDesc);
    Result WaitIdle();
    Result BindBufferMemory(const BindBufferMemoryDesc* bindBufferMemoryDescs, uint32_t bindBufferMemoryDescNum);
    Result BindTextureMemory(const BindTextureMemoryDesc* bindTextureMemoryDescs, uint32_t bindTextureMemoryDescNum);
    Result BindAccelerationStructureMemory(const BindAccelerationStructureMemoryDesc* bindAccelerationStructureMemoryDescs, uint32_t bindAccelerationStructureMemoryDescNum);

#if NRI_ENABLE_METAL_SHADER_CONVERTER
    MTL::GPUAddress GetTessellatorTables();
#endif

    // DeviceBase

    inline const DeviceDesc& GetDesc() const override {
        return m_Desc;
    }

    void Destruct() override;
    Result FillFunctionTable(CoreInterface& table) const override;
    Result FillFunctionTable(LegacyInterface& table) const override;
    Result FillFunctionTable(HelperInterface& table) const override;
    Result FillFunctionTable(StreamerInterface& table) const override;
    Result FillFunctionTable(SwapChainInterface& table) const override;
    Result FillFunctionTable(MeshShaderInterface& table) const override;
    Result FillFunctionTable(RayTracingInterface& table) const override;
    Result FillFunctionTable(DescriptorHeapInterface& table) const override;
    Result FillFunctionTable(UpscalerInterface& table) const override;
    Result FillFunctionTable(WrapperMetalInterface& table) const override;

#if NRI_ENABLE_IMGUI_EXTENSION
    Result FillFunctionTable(ImguiInterface& table) const override;
#endif

    // NRI

    bool IsUpscalerSupported(UpscalerType upscalerType) const;
    void GetMemoryDesc2(const BufferDesc& bufferDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc);
    void GetMemoryDesc2(const TextureDesc& textureDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc);
    void GetMemoryDesc2(const AccelerationStructureDesc& accelerationStructureDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc);
    Result GetQueue(QueueType type, uint32_t index, Queue*& queue);
    Result CreatePlacedBuffer(Memory* memory, uint64_t offset, const BufferDesc& bufferDesc, Buffer*& buffer);
    Result CreatePlacedTexture(Memory* memory, uint64_t offset, const TextureDesc& textureDesc, Texture*& texture);
    Result CreatePlacedAccelerationStructure(Memory* memory, uint64_t offset, const AccelerationStructureDesc& accelerationStructureDesc, AccelerationStructure*& accelerationStructure);
    Result QueryVideoMemoryInfo(MemoryLocation memoryLocation, VideoMemoryInfo& videoMemoryInfo) const;
    FormatSupportBits GetFormatSupport(Format format) const;

private:
    void FillDesc(const AdapterDesc& adapterDesc);

private:
    DeviceDesc m_Desc = {};
    MTL::Device* m_Device = nullptr;
    MTL::ResidencySet* m_Residency = nullptr;
    MTL4::Compiler* m_Compiler = nullptr;
    QueueMetal* m_Queues[QUEUE_TYPE_NUM][QUEUE_NUM_PER_TYPE] = {};
    MTL::Buffer* m_Constants = nullptr;
    MTL::GPUAddress m_ConstantsAddress = 0;
    std::mutex m_ResidencyLock;
    UnorderedMap<MTL::Allocation*, uint32_t> m_ResidencyReferences;
    std::atomic_bool m_IsResidencyDirty = false; // written under "m_ResidencyLock"

#if NRI_ENABLE_METAL_SHADER_CONVERTER
    std::mutex m_TessellatorTablesLock;
    MTL::Buffer* m_TessellatorTables = nullptr;                    // written under "m_TessellatorTablesLock"
    std::atomic<MTL::GPUAddress> m_TessellatorTablesAddress = {0}; // lock-free fast path for draws
#endif

    CoreInterface m_Core = {};
    InternalShadersMetal m_InternalShaders;
};

} // namespace nri
