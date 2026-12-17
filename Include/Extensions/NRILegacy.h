// © 2026 NVIDIA Corporation

// Goal: compatibility with superseded API workflows

#pragma once

#define NRI_LEGACY_H 1

#include "NRIRayTracing.h"

NriNamespaceBegin

// Binding resources to a memory (resources can overlap, i.e. alias)
NriStruct(BindBufferMemoryDesc) {
    NriPtr(Buffer) buffer;
    NriPtr(Memory) memory;
    uint64_t memoryOffset;
};

NriStruct(BindTextureMemoryDesc) {
    NriPtr(Texture) texture;
    NriPtr(Memory) memory;
    uint64_t memoryOffset;
};

NriStruct(BindMicromapMemoryDesc) {
    NriPtr(Micromap) micromap;
    NriPtr(Memory) memory;
    uint64_t memoryOffset;
};

NriStruct(BindAccelerationStructureMemoryDesc) {
    NriPtr(AccelerationStructure) accelerationStructure;
    NriPtr(Memory) memory;
    uint64_t memoryOffset;
};

NriStruct(ResourceGroupDesc) {
    Nri(MemoryLocation) memoryLocation;
    NriPtr(Texture) const* textures;
    uint32_t textureNum;
    NriPtr(Buffer) const* buffers;
    uint32_t bufferNum;
    NriPtr(AccelerationStructure) const* accelerationStructures;
    uint32_t accelerationStructureNum;
    NriPtr(Micromap) const* micromaps;
    uint32_t micromapNum;
    NriOptional uint64_t preferredMemorySize; // desired chunk size (but can be greater if a resource doesn't fit), 256 Mb if 0
    NriOptional float residencyPriority;      // [-1; 1]: low < 0, normal = 0, high > 0
    NriOptional bool vma;                     // memory allocation goes through VMA/D3D12MA
};

// Threadsafe: yes
NriStruct(LegacyInterface) {
    // Resources and memory (VK style)
    // - functions available on all backends (VK: doesn't require "maintenance4")
    // - create a resource (buffer, texture, acceleration structure or micromap)
    // - use "Get[Resource]MemoryDesc" to get "MemoryDesc" ("usage" and "MemoryLocation" affect returned "MemoryType")
    // - (optional) group returned "MemoryDesc"s by "MemoryType", but don't group if "mustBeDedicated = true"
    // - (optional) sort returned "MemoryDesc"s by alignment
    // - call "CoreInterface::AllocateMemory" (even if "mustBeDedicated = true")
    // - call "Bind[Resource]Memory" to bind resources to "Memory" objects
    // - (optional) "CalculateAllocationNumber" and "AllocateAndBindMemory" simplify this process
    Nri(Result)     (NRI_CALL *CreateBuffer)                        (NriRef(Device) device, const NriRef(BufferDesc) bufferDesc, NriOut NriRef(Buffer*) buffer);
    Nri(Result)     (NRI_CALL *CreateTexture)                       (NriRef(Device) device, const NriRef(TextureDesc) textureDesc, NriOut NriRef(Texture*) texture);
    Nri(Result)     (NRI_CALL *CreateAccelerationStructure)         (NriRef(Device) device, const NriRef(AccelerationStructureDesc) accelerationStructureDesc, NriOut NriRef(AccelerationStructure*) accelerationStructure);
    Nri(Result)     (NRI_CALL *CreateMicromap)                      (NriRef(Device) device, const NriRef(MicromapDesc) micromapDesc, NriOut NriRef(Micromap*) micromap);

    void            (NRI_CALL *GetBufferMemoryDesc)                 (const NriRef(Buffer) buffer, Nri(MemoryLocation) memoryLocation, NriOut NriRef(MemoryDesc) memoryDesc);
    void            (NRI_CALL *GetTextureMemoryDesc)                (const NriRef(Texture) texture, Nri(MemoryLocation) memoryLocation, NriOut NriRef(MemoryDesc) memoryDesc);
    void            (NRI_CALL *GetAccelerationStructureMemoryDesc)  (const NriRef(AccelerationStructure) accelerationStructure, Nri(MemoryLocation) memoryLocation, NriOut NriRef(MemoryDesc) memoryDesc);
    void            (NRI_CALL *GetMicromapMemoryDesc)               (const NriRef(Micromap) micromap, Nri(MemoryLocation) memoryLocation, NriOut NriRef(MemoryDesc) memoryDesc);

    Nri(Result)     (NRI_CALL *BindBufferMemory)                    (const NriPtr(BindBufferMemoryDesc) bindBufferMemoryDescs, uint32_t bindBufferMemoryDescNum);
    Nri(Result)     (NRI_CALL *BindTextureMemory)                   (const NriPtr(BindTextureMemoryDesc) bindTextureMemoryDescs, uint32_t bindTextureMemoryDescNum);
    Nri(Result)     (NRI_CALL *BindAccelerationStructureMemory)     (const NriPtr(BindAccelerationStructureMemoryDesc) bindAccelerationStructureMemoryDescs, uint32_t bindAccelerationStructureMemoryDescNum);
    Nri(Result)     (NRI_CALL *BindMicromapMemory)                  (const NriPtr(BindMicromapMemoryDesc) bindMicromapMemoryDescs, uint32_t bindMicromapMemoryDescNum);

    // Optimized memory allocation for a group of resources without bound memory
    uint32_t        (NRI_CALL *CalculateAllocationNumber)           (const NriRef(Device) device, const NriRef(ResourceGroupDesc) resourceGroupDesc);

    // Allocation failure frees allocated memory and nulls its output handles. Binding failure keeps allocations and partial bindings. Destroy grouped resources before freeing allocations
    Nri(Result)     (NRI_CALL *AllocateAndBindMemory)               (NriRef(Device) device, const NriRef(ResourceGroupDesc) resourceGroupDesc, NriOut NriPtr(Memory)* allocations); // "allocations" must have entries >= returned by "CalculateAllocationNumber"
};

NriNamespaceEnd
