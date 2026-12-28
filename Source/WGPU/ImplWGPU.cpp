// © 2026 NVIDIA Corporation

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>

#include "SharedWGPU.h"

#include "BufferWGPU.h"
#include "CommandAllocatorWGPU.h"
#include "CommandBufferWGPU.h"
#include "DescriptorPoolWGPU.h"
#include "DescriptorSetWGPU.h"
#include "DescriptorWGPU.h"
#include "FenceWGPU.h"
#include "MemoryWGPU.h"
#include "PipelineCacheWGPU.h"
#include "PipelineLayoutWGPU.h"
#include "PipelineWGPU.h"
#include "QueryPoolWGPU.h"
#include "QueueWGPU.h"
#include "SwapChainWGPU.h"
#include "TextureWGPU.h"

#include "HelperInterface.h"
#include "ImguiInterface.h"
#include "LoaderInterface.h"
#include "StreamerInterface.h"
#include "UpscalerInterface.h"

using namespace nri;

#include "BufferWGPU.hpp"
#include "CommandAllocatorWGPU.hpp"
#include "CommandBufferWGPU.hpp"
#include "DescriptorPoolWGPU.hpp"
#include "DescriptorSetWGPU.hpp"
#include "DescriptorWGPU.hpp"
#include "DeviceWGPU.hpp"
#include "FenceWGPU.hpp"
#include "MemoryWGPU.hpp"
#include "PipelineCacheWGPU.hpp"
#include "PipelineLayoutWGPU.hpp"
#include "PipelineWGPU.hpp"
#include "QueryPoolWGPU.hpp"
#include "QueueWGPU.hpp"
#include "SharedWGPU.hpp"
#include "SwapChainWGPU.hpp"
#include "TextureWGPU.hpp"

Result CreateDeviceWGPU(const DeviceCreationDesc& desc, DeviceBase*& device) {
    return CreateImplementation(desc.allocationCallbacks, device, Allocate<DeviceWGPU>(desc.allocationCallbacks, desc.callbackInterface, desc.allocationCallbacks), desc);
}

//============================================================================================================================================================================================
#pragma region[  Core  ]

static const DeviceDesc& NRI_CALL GetDeviceDesc(const Device& device) {
    return ((DeviceWGPU&)device).GetDesc();
}

static const BufferDesc& NRI_CALL GetBufferDesc(const Buffer& buffer) {
    return ((BufferWGPU&)buffer).GetDesc();
}

static const TextureDesc& NRI_CALL GetTextureDesc(const Texture& texture) {
    return ((TextureWGPU&)texture).GetDesc();
}

static FormatSupportBits NRI_CALL GetFormatSupport(const Device& device, Format format) {
    return ((DeviceWGPU&)device).GetFormatSupport(format);
}

static Result NRI_CALL GetQueue(Device& device, QueueType queueType, uint32_t queueIndex, Queue*& queue) {
    return ((DeviceWGPU&)device).GetQueue(queueType, queueIndex, queue);
}

static Result NRI_CALL CreateCommandAllocator(Queue& queue, CommandAllocator*& commandAllocator) {
    DeviceWGPU& device = ((QueueWGPU&)queue).GetDevice();
    return device.CreateImplementation<CommandAllocatorWGPU>(commandAllocator, queue);
}

static Result NRI_CALL CreateCommandBuffer(CommandAllocator& commandAllocator, CommandBuffer*& commandBuffer) {
    return ((CommandAllocatorWGPU&)commandAllocator).CreateCommandBuffer(commandBuffer);
}

static Result NRI_CALL CreateFence(Device& device, const FenceDesc& fenceDesc, Fence*& fence) {
    if (fenceDesc.shared)
        return Result::UNSUPPORTED;

    return ((DeviceWGPU&)device).CreateImplementation<FenceWGPU>(fence, fenceDesc.initialValue);
}

static Result NRI_CALL CreateDescriptorPool(Device& device, const DescriptorPoolDesc& descriptorPoolDesc, DescriptorPool*& descriptorPool) {
    return ((DeviceWGPU&)device).CreateImplementation<DescriptorPoolWGPU>(descriptorPool, descriptorPoolDesc);
}

static Result NRI_CALL CreatePipelineLayout(Device& device, const PipelineLayoutDesc& pipelineLayoutDesc, PipelineLayout*& pipelineLayout) {
    return ((DeviceWGPU&)device).CreateImplementation<PipelineLayoutWGPU>(pipelineLayout, pipelineLayoutDesc);
}

static Result NRI_CALL CreateGraphicsPipeline(Device& device, const GraphicsPipelineDesc& graphicsPipelineDesc, Pipeline*& pipeline) {
    return ((DeviceWGPU&)device).CreateImplementation<PipelineWGPU>(pipeline, graphicsPipelineDesc);
}

static Result NRI_CALL CreateComputePipeline(Device& device, const ComputePipelineDesc& computePipelineDesc, Pipeline*& pipeline) {
    return ((DeviceWGPU&)device).CreateImplementation<PipelineWGPU>(pipeline, computePipelineDesc);
}

static Result NRI_CALL CreatePipelineCache(Device& device, const PipelineCacheDesc& pipelineCacheDesc, PipelineCache*& pipelineCache) {
    return ((DeviceWGPU&)device).CreateImplementation<PipelineCacheWGPU>(pipelineCache, pipelineCacheDesc);
}

static Result NRI_CALL CreateQueryPool(Device& device, const QueryPoolDesc& queryPoolDesc, QueryPool*& queryPool) {
    return ((DeviceWGPU&)device).CreateImplementation<QueryPoolWGPU>(queryPool, queryPoolDesc);
}

static Result NRI_CALL CreateSampler(Device& device, const SamplerDesc& samplerDesc, Descriptor*& sampler) {
    return ((DeviceWGPU&)device).CreateImplementation<DescriptorWGPU>(sampler, samplerDesc);
}

static Result NRI_CALL CreateBufferView(const BufferViewDesc& bufferViewDesc, Descriptor*& bufferView) {
    DeviceWGPU& device = ((BufferWGPU*)bufferViewDesc.buffer)->GetDevice();
    return device.CreateImplementation<DescriptorWGPU>(bufferView, bufferViewDesc);
}

static Result NRI_CALL CreateTextureView(const TextureViewDesc& textureViewDesc, Descriptor*& textureView) {
    DeviceWGPU& device = ((TextureWGPU*)textureViewDesc.texture)->GetDevice();
    return device.CreateImplementation<DescriptorWGPU>(textureView, textureViewDesc);
}

static void NRI_CALL DestroyCommandAllocator(CommandAllocator* commandAllocator) {
    Destroy((CommandAllocatorWGPU*)commandAllocator);
}

static void NRI_CALL DestroyCommandBuffer(CommandBuffer* commandBuffer) {
    Destroy((CommandBufferWGPU*)commandBuffer);
}

static void NRI_CALL DestroyDescriptorPool(DescriptorPool* descriptorPool) {
    Destroy((DescriptorPoolWGPU*)descriptorPool);
}

static void NRI_CALL DestroyBuffer(Buffer* buffer) {
    Destroy((BufferWGPU*)buffer);
}

static void NRI_CALL DestroyTexture(Texture* texture) {
    Destroy((TextureWGPU*)texture);
}

static void NRI_CALL DestroyDescriptor(Descriptor* descriptor) {
    Destroy((DescriptorWGPU*)descriptor);
}

static void NRI_CALL DestroyPipelineLayout(PipelineLayout* pipelineLayout) {
    Destroy((PipelineLayoutWGPU*)pipelineLayout);
}

static void NRI_CALL DestroyPipeline(Pipeline* pipeline) {
    Destroy((PipelineWGPU*)pipeline);
}

static void NRI_CALL DestroyPipelineCache(PipelineCache* pipelineCache) {
    Destroy((PipelineCacheWGPU*)pipelineCache);
}

static Result NRI_CALL GetPipelineCacheData(PipelineCache& pipelineCache, void* dst, uint64_t& size) {
    return ((PipelineCacheWGPU&)pipelineCache).GetData(dst, size);
}

static void NRI_CALL DestroyQueryPool(QueryPool* queryPool) {
    Destroy((QueryPoolWGPU*)queryPool);
}

static void NRI_CALL DestroyFence(Fence* fence) {
    Destroy((FenceWGPU*)fence);
}

static Result NRI_CALL AllocateMemory(Device& device, const AllocateMemoryDesc& allocateMemoryDesc, Memory*& memory) {
    return ((DeviceWGPU&)device).CreateImplementation<MemoryWGPU>(memory, allocateMemoryDesc);
}

static void NRI_CALL FreeMemory(Memory* memory) {
    Destroy((MemoryWGPU*)memory);
}

static void NRI_CALL GetBufferMemoryDesc2(const Device&, const BufferDesc& bufferDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    memoryDesc = {std::max<uint64_t>(bufferDesc.size, 1), 1, (MemoryType)memoryLocation, false};
}

static void NRI_CALL GetTextureMemoryDesc2(const Device&, const TextureDesc& textureDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    uint64_t size = (uint64_t)textureDesc.width * std::max((Dim_t)1, textureDesc.height) * std::max((Dim_t)1, textureDesc.depth) * std::max((Dim_t)1, textureDesc.layerNum) * std::max((Dim_t)1, textureDesc.mipNum);

    memoryDesc = {std::max<uint64_t>(size, 1), 1, (MemoryType)memoryLocation, false};
}

static Result NRI_CALL CreateCommittedBuffer(Device& device, MemoryLocation memoryLocation, float priority, const BufferDesc& bufferDesc, Buffer*& buffer) {
    MaybeUnused(priority);

    return ((DeviceWGPU&)device).CreateImplementation<BufferWGPU>(buffer, bufferDesc, memoryLocation);
}

static Result NRI_CALL CreateCommittedTexture(Device& device, MemoryLocation memoryLocation, float priority, const TextureDesc& textureDesc, Texture*& texture) {
    MaybeUnused(memoryLocation, priority);

    return ((DeviceWGPU&)device).CreateImplementation<TextureWGPU>(texture, textureDesc);
}

static Result NRI_CALL CreatePlacedBuffer(Device& device, Memory* memory, uint64_t offset, const BufferDesc& bufferDesc, Buffer*& buffer) {
    MaybeUnused(offset);

    MemoryLocation memoryLocation = memory ? ((MemoryWGPU*)memory)->GetMemoryLocation() : MemoryLocation::DEVICE;

    return ((DeviceWGPU&)device).CreateImplementation<BufferWGPU>(buffer, bufferDesc, memoryLocation);
}

static Result NRI_CALL CreatePlacedTexture(Device& device, Memory* memory, uint64_t offset, const TextureDesc& textureDesc, Texture*& texture) {
    MaybeUnused(memory, offset);

    return ((DeviceWGPU&)device).CreateImplementation<TextureWGPU>(texture, textureDesc);
}

static Result NRI_CALL AllocateDescriptorSets(DescriptorPool& descriptorPool, const PipelineLayout& pipelineLayout, uint32_t setIndex, DescriptorSet** descriptorSets, uint32_t instanceNum, uint32_t variableDescriptorNum) {
    return ((DescriptorPoolWGPU&)descriptorPool).AllocateDescriptorSets(pipelineLayout, setIndex, descriptorSets, instanceNum, variableDescriptorNum);
}

static void AddTouchedDescriptorSet(DescriptorSetWGPU** touchedSets, uint32_t& touchedSetNum, DescriptorSetWGPU* descriptorSet) {
    for (uint32_t i = 0; i < touchedSetNum; i++) {
        if (touchedSets[i] == descriptorSet)
            return;
    }

    touchedSets[touchedSetNum++] = descriptorSet;
}

static void NRI_CALL UpdateDescriptorRanges(const UpdateDescriptorRangeDesc* updateDescriptorRangeDescs, uint32_t updateDescriptorRangeDescNum) {
    if (!updateDescriptorRangeDescNum)
        return;

    DeviceWGPU& device = ((DescriptorSetWGPU*)updateDescriptorRangeDescs[0].descriptorSet)->GetDevice();
    Scratch<DescriptorSetWGPU*> touchedSets = NRI_ALLOCATE_SCRATCH(device, DescriptorSetWGPU*, updateDescriptorRangeDescNum);
    uint32_t touchedSetNum = 0;

    for (uint32_t i = 0; i < updateDescriptorRangeDescNum; i++) {
        const UpdateDescriptorRangeDesc& desc = updateDescriptorRangeDescs[i];
        DescriptorSetWGPU* descriptorSet = (DescriptorSetWGPU*)desc.descriptorSet;
        descriptorSet->UpdateRange(desc.rangeIndex, desc.baseDescriptor, desc.descriptors, desc.descriptorNum);

        AddTouchedDescriptorSet(touchedSets, touchedSetNum, descriptorSet);
    }

    for (uint32_t i = 0; i < touchedSetNum; i++)
        touchedSets[i]->FinalizeUpdate();
}

static void NRI_CALL CopyDescriptorRanges(const CopyDescriptorRangeDesc* copyDescriptorRangeDescs, uint32_t copyDescriptorRangeDescNum) {
    if (!copyDescriptorRangeDescNum)
        return;

    DeviceWGPU& device = ((DescriptorSetWGPU*)copyDescriptorRangeDescs[0].dstDescriptorSet)->GetDevice();
    Scratch<DescriptorSetWGPU*> touchedSets = NRI_ALLOCATE_SCRATCH(device, DescriptorSetWGPU*, copyDescriptorRangeDescNum);
    uint32_t touchedSetNum = 0;

    for (uint32_t i = 0; i < copyDescriptorRangeDescNum; i++) {
        const CopyDescriptorRangeDesc& desc = copyDescriptorRangeDescs[i];
        DescriptorSetWGPU* descriptorSet = (DescriptorSetWGPU*)desc.dstDescriptorSet;
        descriptorSet->CopyRangeFrom(desc.dstRangeIndex, desc.dstBaseDescriptor, *(DescriptorSetWGPU*)desc.srcDescriptorSet, desc.srcRangeIndex, desc.srcBaseDescriptor, desc.descriptorNum);

        AddTouchedDescriptorSet(touchedSets, touchedSetNum, descriptorSet);
    }

    for (uint32_t i = 0; i < touchedSetNum; i++)
        touchedSets[i]->FinalizeUpdate();
}

static void NRI_CALL ResetDescriptorPool(DescriptorPool& descriptorPool) {
    ((DescriptorPoolWGPU&)descriptorPool).Reset();
}

static void NRI_CALL GetDescriptorSetOffsets(const DescriptorSet& descriptorSet, uint32_t& resourceHeapOffset, uint32_t& samplerHeapOffset) {
    ((DescriptorSetWGPU&)descriptorSet).GetOffsets(resourceHeapOffset, samplerHeapOffset);
}

static Result NRI_CALL BeginCommandBuffer(CommandBuffer& commandBuffer, const DescriptorPool* descriptorPool) {
    return ((CommandBufferWGPU&)commandBuffer).Begin(descriptorPool);
}

static void NRI_CALL CmdSetDescriptorPool(CommandBuffer&, const DescriptorPool&) {
}

static void NRI_CALL CmdSetPipelineLayout(CommandBuffer& commandBuffer, BindPoint bindPoint, const PipelineLayout& pipelineLayout) {
    ((CommandBufferWGPU&)commandBuffer).SetPipelineLayout(bindPoint, pipelineLayout);
}

static void NRI_CALL CmdSetDescriptorSet(CommandBuffer& commandBuffer, const SetDescriptorSetDesc& setDescriptorSetDesc) {
    ((CommandBufferWGPU&)commandBuffer).SetDescriptorSet(setDescriptorSetDesc);
}

static void NRI_CALL CmdSetRootConstants(CommandBuffer& commandBuffer, const SetRootConstantsDesc& setRootConstantsDesc) {
    ((CommandBufferWGPU&)commandBuffer).SetRootConstants(setRootConstantsDesc);
}

static void NRI_CALL CmdSetRootDescriptor(CommandBuffer& commandBuffer, const SetRootDescriptorDesc& setRootDescriptorDesc) {
    ((CommandBufferWGPU&)commandBuffer).SetRootDescriptor(setRootDescriptorDesc);
}

static void NRI_CALL CmdSetPipeline(CommandBuffer& commandBuffer, const Pipeline& pipeline) {
    ((CommandBufferWGPU&)commandBuffer).SetPipeline(pipeline);
}

static void NRI_CALL CmdBarrier(CommandBuffer& commandBuffer, const BarrierDesc& barrierDesc) {
    ((CommandBufferWGPU&)commandBuffer).Barrier(barrierDesc);
}

static void NRI_CALL CmdSetIndexBuffer(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset, IndexType indexType) {
    ((CommandBufferWGPU&)commandBuffer).SetIndexBuffer(buffer, offset, indexType);
}

static void NRI_CALL CmdSetVertexBuffers(CommandBuffer& commandBuffer, uint32_t baseSlot, const VertexBufferDesc* vertexBufferDescs, uint32_t vertexBufferNum) {
    ((CommandBufferWGPU&)commandBuffer).SetVertexBuffers(baseSlot, vertexBufferDescs, vertexBufferNum);
}

static void NRI_CALL CmdSetViewports(CommandBuffer& commandBuffer, const Viewport* viewports, uint32_t viewportNum) {
    ((CommandBufferWGPU&)commandBuffer).SetViewports(viewports, viewportNum);
}

static void NRI_CALL CmdSetScissors(CommandBuffer& commandBuffer, const Rect* rects, uint32_t rectNum) {
    ((CommandBufferWGPU&)commandBuffer).SetScissors(rects, rectNum);
}

static void NRI_CALL CmdSetStencilReference(CommandBuffer& commandBuffer, uint8_t frontRef, uint8_t backRef) {
    ((CommandBufferWGPU&)commandBuffer).SetStencilReference(frontRef, backRef);
}

static void NRI_CALL CmdSetDepthBounds(CommandBuffer&, float, float) {
}

static void NRI_CALL CmdSetBlendConstants(CommandBuffer& commandBuffer, const Color32f& color) {
    ((CommandBufferWGPU&)commandBuffer).SetBlendConstants(color);
}

static void NRI_CALL CmdSetSampleLocations(CommandBuffer&, const SampleLocation*, Sample_t, Sample_t) {
}

static void NRI_CALL CmdSetShadingRate(CommandBuffer&, const ShadingRateDesc&) {
}

static void NRI_CALL CmdSetDepthBias(CommandBuffer&, const DepthBiasDesc&) {
    // WebGPU sets depth bias at pipeline creation
}

static void NRI_CALL CmdBeginRendering(CommandBuffer& commandBuffer, const RenderingDesc& renderingDesc) {
    ((CommandBufferWGPU&)commandBuffer).BeginRendering(renderingDesc);
}

static void NRI_CALL CmdClearAttachments(CommandBuffer& commandBuffer, const ClearAttachmentDesc* clearAttachmentDescs, uint32_t clearAttachmentDescNum, const Rect* rects, uint32_t rectNum) {
    ((CommandBufferWGPU&)commandBuffer).ClearAttachments(clearAttachmentDescs, clearAttachmentDescNum, rects, rectNum);
}

static void NRI_CALL CmdDraw(CommandBuffer& commandBuffer, const DrawDesc& drawDesc) {
    ((CommandBufferWGPU&)commandBuffer).Draw(drawDesc);
}

static void NRI_CALL CmdDrawIndexed(CommandBuffer& commandBuffer, const DrawIndexedDesc& drawIndexedDesc) {
    ((CommandBufferWGPU&)commandBuffer).DrawIndexed(drawIndexedDesc);
}

static void NRI_CALL CmdDrawIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset) {
    ((CommandBufferWGPU&)commandBuffer).DrawIndirect(buffer, offset, drawNum, stride, countBuffer, countBufferOffset);
}

static void NRI_CALL CmdDrawIndexedIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset) {
    ((CommandBufferWGPU&)commandBuffer).DrawIndexedIndirect(buffer, offset, drawNum, stride, countBuffer, countBufferOffset);
}

static void NRI_CALL CmdEndRendering(CommandBuffer& commandBuffer) {
    ((CommandBufferWGPU&)commandBuffer).EndRendering();
}

static void NRI_CALL CmdDispatch(CommandBuffer& commandBuffer, const DispatchDesc& dispatchDesc) {
    ((CommandBufferWGPU&)commandBuffer).Dispatch(dispatchDesc);
}

static void NRI_CALL CmdDispatchIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset) {
    ((CommandBufferWGPU&)commandBuffer).DispatchIndirect(buffer, offset);
}

static void NRI_CALL CmdCopyBuffer(CommandBuffer& commandBuffer, Buffer& dstBuffer, uint64_t dstOffset, const Buffer& srcBuffer, uint64_t srcOffset, uint64_t size) {
    ((CommandBufferWGPU&)commandBuffer).CopyBuffer(dstBuffer, dstOffset, srcBuffer, srcOffset, size);
}

static void NRI_CALL CmdCopyTexture(CommandBuffer& commandBuffer, Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion) {
    ((CommandBufferWGPU&)commandBuffer).CopyTexture(dstTexture, dstRegion, srcTexture, srcRegion);
}

static void NRI_CALL CmdUploadBufferToTexture(CommandBuffer& commandBuffer, Texture& dstTexture, const TextureRegionDesc& dstRegion, const Buffer& srcBuffer, const TextureDataLayoutDesc& srcDataLayout) {
    ((CommandBufferWGPU&)commandBuffer).UploadBufferToTexture(dstTexture, dstRegion, srcBuffer, srcDataLayout);
}

static void NRI_CALL CmdReadbackTextureToBuffer(CommandBuffer& commandBuffer, Buffer& dstBuffer, const TextureDataLayoutDesc& dstDataLayout, const Texture& srcTexture, const TextureRegionDesc& srcRegion) {
    ((CommandBufferWGPU&)commandBuffer).ReadbackTextureToBuffer(dstBuffer, dstDataLayout, srcTexture, srcRegion);
}

static void NRI_CALL CmdZeroBuffer(CommandBuffer& commandBuffer, Buffer& buffer, uint64_t offset, uint64_t size) {
    ((CommandBufferWGPU&)commandBuffer).ZeroBuffer(buffer, offset, size);
}

static void NRI_CALL CmdResolveTexture(CommandBuffer& commandBuffer, Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion, ResolveOp resolveOp) {
    ((CommandBufferWGPU&)commandBuffer).ResolveTexture(dstTexture, dstRegion, srcTexture, srcRegion, resolveOp);
}

static void NRI_CALL CmdClearStorage(CommandBuffer& commandBuffer, const ClearStorageDesc& clearStorageDesc) {
    ((CommandBufferWGPU&)commandBuffer).ClearStorage(clearStorageDesc);
}

static void NRI_CALL CmdResetQueries(CommandBuffer& commandBuffer, QueryPool& queryPool, uint32_t offset, uint32_t num) {
    ((CommandBufferWGPU&)commandBuffer).ResetQueries(queryPool, offset, num);
}

static void NRI_CALL CmdBeginQuery(CommandBuffer& commandBuffer, QueryPool& queryPool, uint32_t offset) {
    ((CommandBufferWGPU&)commandBuffer).BeginQuery(queryPool, offset);
}

static void NRI_CALL CmdEndQuery(CommandBuffer& commandBuffer, QueryPool& queryPool, uint32_t offset) {
    ((CommandBufferWGPU&)commandBuffer).EndQuery(queryPool, offset);
}

static void NRI_CALL CmdCopyQueries(CommandBuffer& commandBuffer, const QueryPool& queryPool, uint32_t offset, uint32_t num, Buffer& dstBuffer, uint64_t dstOffset) {
    ((CommandBufferWGPU&)commandBuffer).CopyQueries(queryPool, offset, num, dstBuffer, dstOffset);
}

static void NRI_CALL CmdBeginAnnotation(CommandBuffer& commandBuffer, const char* name, uint32_t bgra) {
    ((CommandBufferWGPU&)commandBuffer).BeginAnnotation(name, bgra);
}

static void NRI_CALL CmdEndAnnotation(CommandBuffer& commandBuffer) {
    ((CommandBufferWGPU&)commandBuffer).EndAnnotation();
}

static void NRI_CALL CmdAnnotation(CommandBuffer& commandBuffer, const char* name, uint32_t bgra) {
    ((CommandBufferWGPU&)commandBuffer).Annotation(name, bgra);
}

static Result NRI_CALL EndCommandBuffer(CommandBuffer& commandBuffer) {
    return ((CommandBufferWGPU&)commandBuffer).End();
}

static void NRI_CALL QueueBeginAnnotation(Queue& queue, const char* name, uint32_t bgra) {
    ((QueueWGPU&)queue).BeginAnnotation(name, bgra);
}

static void NRI_CALL QueueEndAnnotation(Queue& queue) {
    ((QueueWGPU&)queue).EndAnnotation();
}

static void NRI_CALL QueueAnnotation(Queue& queue, const char* name, uint32_t bgra) {
    ((QueueWGPU&)queue).Annotation(name, bgra);
}

static void NRI_CALL GetCalibratedTimestamps(Queue& queue, uint64_t& timestampGPU, uint64_t& timestampCPU) {
    ((QueueWGPU&)queue).GetCalibratedTimestamps(timestampGPU, timestampCPU);
}

static void NRI_CALL ResetQueries(QueryPool& queryPool, uint32_t offset, uint32_t num) {
    ((QueryPoolWGPU&)queryPool).Reset(offset, num);
}

static uint32_t NRI_CALL GetQuerySize(const QueryPool& queryPool) {
    return ((QueryPoolWGPU&)queryPool).GetQuerySize();
}

static Result NRI_CALL QueueSubmit(Queue& queue, const QueueSubmitDesc& queueSubmitDesc) {
    return ((QueueWGPU&)queue).Submit(queueSubmitDesc);
}

static Result NRI_CALL DeviceWaitIdle(Device* device) {
    return ((DeviceWGPU*)device)->WaitIdle();
}

static Result NRI_CALL QueueWaitIdle(Queue* queue) {
    return ((QueueWGPU*)queue)->WaitIdle();
}

static void NRI_CALL Wait(Fence& fence, uint64_t value) {
    ((FenceWGPU&)fence).Wait(value);
}

static uint64_t NRI_CALL GetFenceValue(Fence& fence) {
    return ((FenceWGPU&)fence).GetValue();
}

static void NRI_CALL ResetCommandAllocator(CommandAllocator& commandAllocator) {
    ((CommandAllocatorWGPU&)commandAllocator).Reset();
}

static void* NRI_CALL MapBuffer(Buffer& buffer, uint64_t offset, uint64_t size) {
    return ((BufferWGPU&)buffer).Map(offset, size);
}

static void NRI_CALL UnmapBuffer(Buffer& buffer) {
    ((BufferWGPU&)buffer).Unmap();
}

static Result NRI_CALL UploadHostMemoryToTexture(Queue& queue, const UploadHostMemoryToTextureDesc* copyDescs, uint32_t copyDescNum) {
    return ((QueueWGPU&)queue).GetDevice().UploadHostMemoryToTexture(copyDescs, copyDescNum);
}

static Result NRI_CALL ReadbackTextureToHostMemory(Queue& queue, const ReadbackTextureToHostMemoryDesc* copyDescs, uint32_t copyDescNum) {
    return ((QueueWGPU&)queue).GetDevice().ReadbackTextureToHostMemory(copyDescs, copyDescNum);
}

static uint64_t NRI_CALL GetBufferDeviceAddress(const Buffer&) {
    // WebGPU does not expose buffer device addresses
    return 0;
}

static void NRI_CALL SetDebugName(Object* object, const char* name) {
    MaybeUnused(object, name);
#if NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS
    if (object)
        ((DebugNameBase*)object)->SetDebugName(name);
#endif
}

static void* NRI_CALL GetDeviceNativeObject(const Device* device) {
    if (!device)
        return nullptr;

    return (WGPUDevice)(*(DeviceWGPU*)device);
}

static void* NRI_CALL GetQueueNativeObject(const Queue* queue) {
    if (!queue)
        return nullptr;

    return ((QueueWGPU*)queue)->GetDevice().GetQueue();
}

static void* NRI_CALL GetCommandBufferNativeObject(const CommandBuffer* commandBuffer) {
    if (!commandBuffer)
        return nullptr;

    return ((CommandBufferWGPU*)commandBuffer)->GetCommandBuffer();
}

static uint64_t NRI_CALL GetBufferNativeObject(const Buffer* buffer) {
    if (!buffer)
        return 0;

    return uint64_t((WGPUBuffer)(*(BufferWGPU*)buffer));
}

static uint64_t NRI_CALL GetTextureNativeObject(const Texture* texture) {
    if (!texture)
        return 0;

    return uint64_t((WGPUTexture)(*(TextureWGPU*)texture));
}

static uint64_t NRI_CALL GetDescriptorNativeObject(const Descriptor* descriptor) {
    if (!descriptor)
        return 0;

    DescriptorWGPU& descriptorWGPU = *(DescriptorWGPU*)descriptor;
    switch (descriptorWGPU.GetDescriptorType()) {
        case DescriptorType::SAMPLER:
            return uint64_t(descriptorWGPU.GetSampler());
        case DescriptorType::TEXTURE:
        case DescriptorType::STORAGE_TEXTURE:
        case DescriptorType::MUTABLE:
        case DescriptorType::INPUT_ATTACHMENT:
            return uint64_t(descriptorWGPU.GetTextureView());
        default:
            return uint64_t(descriptorWGPU.GetBuffer());
    }
}

static Result NRI_CALL GetBufferSharedHandle(const Buffer&, SharedHandle& sharedHandle) {
    sharedHandle = {};

    return Result::UNSUPPORTED;
}

static Result NRI_CALL GetTextureSharedHandle(const Texture&, SharedHandle& sharedHandle) {
    sharedHandle = {};

    return Result::UNSUPPORTED;
}

static Result NRI_CALL GetFenceSharedHandle(const Fence&, SharedHandle& sharedHandle) {
    sharedHandle = {};

    return Result::UNSUPPORTED;
}

Result DeviceWGPU::FillFunctionTable(CoreInterface& table) const {
    table.GetDeviceDesc = ::GetDeviceDesc;
    table.GetBufferDesc = ::GetBufferDesc;
    table.GetTextureDesc = ::GetTextureDesc;
    table.GetFormatSupport = ::GetFormatSupport;
    table.GetQuerySize = ::GetQuerySize;
    table.GetFenceValue = ::GetFenceValue;
    table.GetDescriptorSetOffsets = ::GetDescriptorSetOffsets;
    table.GetQueue = ::GetQueue;
    table.CreateCommandAllocator = ::CreateCommandAllocator;
    table.CreateCommandBuffer = ::CreateCommandBuffer;
    table.CreateDescriptorPool = ::CreateDescriptorPool;
    table.CreateBufferView = ::CreateBufferView;
    table.CreateTextureView = ::CreateTextureView;
    table.CreateSampler = ::CreateSampler;
    table.CreatePipelineLayout = ::CreatePipelineLayout;
    table.CreateGraphicsPipeline = ::CreateGraphicsPipeline;
    table.CreateComputePipeline = ::CreateComputePipeline;
    table.CreatePipelineCache = ::CreatePipelineCache;
    table.CreateQueryPool = ::CreateQueryPool;
    table.CreateFence = ::CreateFence;
    table.DestroyCommandAllocator = ::DestroyCommandAllocator;
    table.DestroyCommandBuffer = ::DestroyCommandBuffer;
    table.DestroyDescriptorPool = ::DestroyDescriptorPool;
    table.DestroyBuffer = ::DestroyBuffer;
    table.DestroyTexture = ::DestroyTexture;
    table.DestroyDescriptor = ::DestroyDescriptor;
    table.DestroyPipelineLayout = ::DestroyPipelineLayout;
    table.DestroyPipeline = ::DestroyPipeline;
    table.DestroyPipelineCache = ::DestroyPipelineCache;
    table.GetPipelineCacheData = ::GetPipelineCacheData;
    table.DestroyQueryPool = ::DestroyQueryPool;
    table.DestroyFence = ::DestroyFence;
    table.AllocateMemory = ::AllocateMemory;
    table.FreeMemory = ::FreeMemory;
    table.GetBufferMemoryDesc2 = ::GetBufferMemoryDesc2;
    table.GetTextureMemoryDesc2 = ::GetTextureMemoryDesc2;
    table.CreateCommittedBuffer = ::CreateCommittedBuffer;
    table.CreateCommittedTexture = ::CreateCommittedTexture;
    table.CreatePlacedBuffer = ::CreatePlacedBuffer;
    table.CreatePlacedTexture = ::CreatePlacedTexture;
    table.AllocateDescriptorSets = ::AllocateDescriptorSets;
    table.UpdateDescriptorRanges = ::UpdateDescriptorRanges;
    table.CopyDescriptorRanges = ::CopyDescriptorRanges;
    table.ResetDescriptorPool = ::ResetDescriptorPool;
    table.BeginCommandBuffer = ::BeginCommandBuffer;
    table.CmdSetDescriptorPool = ::CmdSetDescriptorPool;
    table.CmdSetDescriptorSet = ::CmdSetDescriptorSet;
    table.CmdSetPipelineLayout = ::CmdSetPipelineLayout;
    table.CmdSetPipeline = ::CmdSetPipeline;
    table.CmdSetRootConstants = ::CmdSetRootConstants;
    table.CmdSetRootDescriptor = ::CmdSetRootDescriptor;
    table.CmdBarrier = ::CmdBarrier;
    table.CmdSetIndexBuffer = ::CmdSetIndexBuffer;
    table.CmdSetVertexBuffers = ::CmdSetVertexBuffers;
    table.CmdSetViewports = ::CmdSetViewports;
    table.CmdSetScissors = ::CmdSetScissors;
    table.CmdSetStencilReference = ::CmdSetStencilReference;
    table.CmdSetDepthBounds = ::CmdSetDepthBounds;
    table.CmdSetBlendConstants = ::CmdSetBlendConstants;
    table.CmdSetSampleLocations = ::CmdSetSampleLocations;
    table.CmdSetShadingRate = ::CmdSetShadingRate;
    table.CmdSetDepthBias = ::CmdSetDepthBias;
    table.CmdBeginRendering = ::CmdBeginRendering;
    table.CmdClearAttachments = ::CmdClearAttachments;
    table.CmdDraw = ::CmdDraw;
    table.CmdDrawIndexed = ::CmdDrawIndexed;
    table.CmdDrawIndirect = ::CmdDrawIndirect;
    table.CmdDrawIndexedIndirect = ::CmdDrawIndexedIndirect;
    table.CmdEndRendering = ::CmdEndRendering;
    table.CmdDispatch = ::CmdDispatch;
    table.CmdDispatchIndirect = ::CmdDispatchIndirect;
    table.CmdCopyBuffer = ::CmdCopyBuffer;
    table.CmdCopyTexture = ::CmdCopyTexture;
    table.CmdUploadBufferToTexture = ::CmdUploadBufferToTexture;
    table.CmdReadbackTextureToBuffer = ::CmdReadbackTextureToBuffer;
    table.CmdZeroBuffer = ::CmdZeroBuffer;
    table.CmdResolveTexture = ::CmdResolveTexture;
    table.CmdClearStorage = ::CmdClearStorage;
    table.CmdResetQueries = ::CmdResetQueries;
    table.CmdBeginQuery = ::CmdBeginQuery;
    table.CmdEndQuery = ::CmdEndQuery;
    table.CmdCopyQueries = ::CmdCopyQueries;
    table.CmdBeginAnnotation = ::CmdBeginAnnotation;
    table.CmdEndAnnotation = ::CmdEndAnnotation;
    table.CmdAnnotation = ::CmdAnnotation;
    table.EndCommandBuffer = ::EndCommandBuffer;
    table.QueueBeginAnnotation = ::QueueBeginAnnotation;
    table.QueueEndAnnotation = ::QueueEndAnnotation;
    table.QueueAnnotation = ::QueueAnnotation;
    table.GetCalibratedTimestamps = ::GetCalibratedTimestamps;
    table.ResetQueries = ::ResetQueries;
    table.QueueSubmit = ::QueueSubmit;
    table.QueueWaitIdle = ::QueueWaitIdle;
    table.DeviceWaitIdle = ::DeviceWaitIdle;
    table.Wait = ::Wait;
    table.ResetCommandAllocator = ::ResetCommandAllocator;
    table.MapBuffer = ::MapBuffer;
    table.UnmapBuffer = ::UnmapBuffer;
    table.UploadHostMemoryToTexture = ::UploadHostMemoryToTexture;
    table.ReadbackTextureToHostMemory = ::ReadbackTextureToHostMemory;
    table.GetBufferDeviceAddress = ::GetBufferDeviceAddress;
    table.SetDebugName = ::SetDebugName;
    table.GetDeviceNativeObject = ::GetDeviceNativeObject;
    table.GetQueueNativeObject = ::GetQueueNativeObject;
    table.GetCommandBufferNativeObject = ::GetCommandBufferNativeObject;
    table.GetBufferNativeObject = ::GetBufferNativeObject;
    table.GetTextureNativeObject = ::GetTextureNativeObject;
    table.GetDescriptorNativeObject = ::GetDescriptorNativeObject;
    table.GetBufferSharedHandle = ::GetBufferSharedHandle;
    table.GetTextureSharedHandle = ::GetTextureSharedHandle;
    table.GetFenceSharedHandle = ::GetFenceSharedHandle;
    table.DestroySharedHandle = DestroySharedHandle;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Legacy  ]

static Result NRI_CALL CreateBuffer(Device& device, const BufferDesc& bufferDesc, Buffer*& buffer) {
    return ((DeviceWGPU&)device).CreateImplementation<BufferWGPU>(buffer, bufferDesc);
}

static Result NRI_CALL CreateTexture(Device& device, const TextureDesc& textureDesc, Texture*& texture) {
    return ((DeviceWGPU&)device).CreateImplementation<TextureWGPU>(texture, textureDesc);
}

static Result NRI_CALL CreateAccelerationStructure(Device&, const AccelerationStructureDesc&, AccelerationStructure*& accelerationStructure) {
    accelerationStructure = nullptr;

    return Result::UNSUPPORTED;
}

static Result NRI_CALL CreateMicromap(Device&, const MicromapDesc&, Micromap*& micromap) {
    micromap = nullptr;

    return Result::UNSUPPORTED;
}

static void NRI_CALL GetBufferMemoryDesc(const Buffer& buffer, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    const BufferDesc& bufferDesc = ((BufferWGPU&)buffer).GetDesc();
    memoryDesc = {std::max<uint64_t>(bufferDesc.size, 1), 1, (MemoryType)memoryLocation, false};
}

static void NRI_CALL GetTextureMemoryDesc(const Texture& texture, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    const TextureDesc& textureDesc = ((TextureWGPU&)texture).GetDesc();
    uint64_t size = (uint64_t)textureDesc.width * std::max((Dim_t)1, textureDesc.height) * std::max((Dim_t)1, textureDesc.depth) * std::max((Dim_t)1, textureDesc.layerNum) * std::max((Dim_t)1, textureDesc.mipNum);

    memoryDesc = {std::max<uint64_t>(size, 1), 1, (MemoryType)memoryLocation, false};
}

static void NRI_CALL GetAccelerationStructureMemoryDesc(const AccelerationStructure&, MemoryLocation, MemoryDesc& memoryDesc) {
    memoryDesc = {};
}

static void NRI_CALL GetMicromapMemoryDesc(const Micromap&, MemoryLocation, MemoryDesc& memoryDesc) {
    memoryDesc = {};
}

static Result NRI_CALL BindBufferMemory(const BindBufferMemoryDesc* bindBufferMemoryDescs, uint32_t bindBufferMemoryDescNum) {
    for (uint32_t i = 0; i < bindBufferMemoryDescNum; i++) {
        BufferWGPU& buffer = *(BufferWGPU*)bindBufferMemoryDescs[i].buffer;
        const MemoryWGPU& memory = *(MemoryWGPU*)bindBufferMemoryDescs[i].memory;
        Result result = buffer.SetHostVisible(memory.GetMemoryLocation());
        if (result != Result::SUCCESS)
            return result;
    }

    return Result::SUCCESS;
}

static Result NRI_CALL BindTextureMemory(const BindTextureMemoryDesc*, uint32_t) {
    return Result::SUCCESS;
}

static Result NRI_CALL BindAccelerationStructureMemory(const BindAccelerationStructureMemoryDesc*, uint32_t) {
    return Result::UNSUPPORTED;
}

static Result NRI_CALL BindMicromapMemory(const BindMicromapMemoryDesc*, uint32_t) {
    return Result::UNSUPPORTED;
}

static uint32_t NRI_CALL CalculateAllocationNumber(const Device& device, const ResourceGroupDesc& resourceGroupDesc) {
    DeviceWGPU& deviceWGPU = (DeviceWGPU&)device;
    HelperDeviceMemoryAllocator allocator(deviceWGPU.GetCoreInterface(), (Device&)device);

    return allocator.CalculateAllocationNumber(resourceGroupDesc);
}

static Result NRI_CALL AllocateAndBindMemory(Device& device, const ResourceGroupDesc& resourceGroupDesc, Memory** allocations) {
    DeviceWGPU& deviceWGPU = (DeviceWGPU&)device;
    HelperDeviceMemoryAllocator allocator(deviceWGPU.GetCoreInterface(), device);

    return allocator.AllocateAndBindMemory(resourceGroupDesc, allocations);
}

Result DeviceWGPU::FillFunctionTable(LegacyInterface& table) const {
    table.CreateBuffer = ::CreateBuffer;
    table.CreateTexture = ::CreateTexture;
    table.CreateAccelerationStructure = ::CreateAccelerationStructure;
    table.CreateMicromap = ::CreateMicromap;
    table.GetBufferMemoryDesc = ::GetBufferMemoryDesc;
    table.GetTextureMemoryDesc = ::GetTextureMemoryDesc;
    table.GetAccelerationStructureMemoryDesc = ::GetAccelerationStructureMemoryDesc;
    table.GetMicromapMemoryDesc = ::GetMicromapMemoryDesc;
    table.BindBufferMemory = ::BindBufferMemory;
    table.BindTextureMemory = ::BindTextureMemory;
    table.BindAccelerationStructureMemory = ::BindAccelerationStructureMemory;
    table.BindMicromapMemory = ::BindMicromapMemory;
    table.CalculateAllocationNumber = ::CalculateAllocationNumber;
    table.AllocateAndBindMemory = ::AllocateAndBindMemory;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Helper  ]

static Result NRI_CALL UploadData(Queue& queue, const TextureUploadDesc* textureUploadDescs, uint32_t textureUploadDescNum, const BufferUploadDesc* bufferUploadDescs, uint32_t bufferUploadDescNum) {
    QueueWGPU& queueWGPU = (QueueWGPU&)queue;
    DeviceWGPU& deviceWGPU = queueWGPU.GetDevice();
    HelperDataUpload helperDataUpload(deviceWGPU.GetCoreInterface(), (Device&)deviceWGPU, queue);

    return helperDataUpload.UploadData(textureUploadDescs, textureUploadDescNum, bufferUploadDescs, bufferUploadDescNum);
}

static Result NRI_CALL QueryVideoMemoryInfo(const Device&, MemoryLocation, VideoMemoryInfo& videoMemoryInfo) {
    videoMemoryInfo = {};

    return Result::SUCCESS;
}

Result DeviceWGPU::FillFunctionTable(HelperInterface& table) const {
    table.UploadData = ::UploadData;
    table.QueryVideoMemoryInfo = ::QueryVideoMemoryInfo;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Imgui  ]

#if NRI_ENABLE_IMGUI_EXTENSION

static Result NRI_CALL CreateImgui(Device& device, const ImguiDesc& imguiDesc, Imgui*& imgui) {
    DeviceWGPU& deviceWGPU = (DeviceWGPU&)device;

    return CreateImplementation(deviceWGPU.GetAllocationCallbacks(), imgui, Allocate<ImguiImpl>(deviceWGPU.GetAllocationCallbacks(), device, deviceWGPU.GetCoreInterface()), imguiDesc);
}

static void NRI_CALL DestroyImgui(Imgui* imgui) {
    Destroy((ImguiImpl*)imgui);
}

static void NRI_CALL CmdCopyImguiData(CommandBuffer& commandBuffer, Streamer& streamer, Imgui& imgui, const CopyImguiDataDesc& copyImguiDataDesc, ImguiRenderData& imguiRenderData) {
    ImguiImpl& imguiImpl = (ImguiImpl&)imgui;

    return imguiImpl.CmdCopyData(commandBuffer, streamer, copyImguiDataDesc, imguiRenderData);
}

static void NRI_CALL CmdDrawImgui(CommandBuffer& commandBuffer, const ImguiRenderData& imguiRenderData, const DrawImguiDesc& drawImguiDesc) {
    ImguiImpl& imguiImpl = (ImguiImpl&)*imguiRenderData.imgui;

    return imguiImpl.CmdDraw(commandBuffer, imguiRenderData, drawImguiDesc);
}

Result DeviceWGPU::FillFunctionTable(ImguiInterface& table) const {
    table.CreateImgui = ::CreateImgui;
    table.DestroyImgui = ::DestroyImgui;
    table.CmdCopyImguiData = ::CmdCopyImguiData;
    table.CmdDrawImgui = ::CmdDrawImgui;

    return Result::SUCCESS;
}

#endif

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Loader  ]

#if NRI_ENABLE_LOADER_EXTENSION

static Result NRI_CALL CreateLoader(Device& device, const LoaderDesc& loaderDesc, Loader*& loader) {
    DeviceWGPU& deviceWGPU = (DeviceWGPU&)device;

    return CreateImplementation(deviceWGPU.GetAllocationCallbacks(), loader, Allocate<LoaderImpl>(deviceWGPU.GetAllocationCallbacks(), device, deviceWGPU.GetCoreInterface()), loaderDesc);
}

static void NRI_CALL DestroyLoader(Loader* loader) {
    Destroy((LoaderImpl*)loader);
}

static Result NRI_CALL OpenLoaderFile(Device& device, const char* path, LoaderFile*& loaderFile) {
    DeviceWGPU& deviceWGPU = (DeviceWGPU&)device;

    return CreateImplementation(deviceWGPU.GetAllocationCallbacks(), loaderFile, Allocate<LoaderFileImpl>(deviceWGPU.GetAllocationCallbacks(), device), path);
}

static void NRI_CALL CloseLoaderFile(LoaderFile* loaderFile) {
    Destroy((LoaderFileImpl*)loaderFile);
}

static uint64_t NRI_CALL GetLoaderFileSize(const LoaderFile& loaderFile) {
    return ((LoaderFileImpl&)loaderFile).GetSize();
}

static void NRI_CALL GetLoaderProps(const Loader& loader, LoaderProps& loaderProps) {
    ((LoaderImpl&)loader).GetProps(loaderProps);
}

static LoaderDecompressionPath NRI_CALL GetLoaderDecompressionPath(const Loader& loader, LoaderCompression compression, LoaderDestination dstType, const TextureDesc* textureDesc) {
    return ((LoaderImpl&)loader).GetDecompressionPath(compression, dstType, textureDesc);
}

static Result NRI_CALL SubmitLoaderBatch(Loader& loader, const LoaderBatchDesc& loaderBatchDesc, LoaderBatch& loaderBatch) {
    return ((LoaderImpl&)loader).SubmitBatch(loaderBatchDesc, loaderBatch);
}

static Result NRI_CALL UpdateLoader(Loader& loader) {
    return ((LoaderImpl&)loader).Update();
}

static bool NRI_CALL DecompressLoaderRequest(Loader& loader) {
    return ((LoaderImpl&)loader).DecompressRequest();
}

static Result NRI_CALL GetLoaderBatchResult(Loader& loader, LoaderBatch loaderBatch) {
    return ((LoaderImpl&)loader).GetBatchResult(loaderBatch);
}

static void NRI_CALL GetLoaderBatchProps(const Loader& loader, LoaderBatch loaderBatch, LoaderBatchProps& loaderBatchProps) {
    ((LoaderImpl&)loader).GetBatchProps(loaderBatch, loaderBatchProps);
}

static void NRI_CALL CancelLoaderRequests(Loader& loader, uint64_t mask, uint64_t value) {
    ((LoaderImpl&)loader).Cancel(mask, value);
}

Result DeviceWGPU::FillFunctionTable(LoaderInterface& table) const {
    table.CreateLoader = ::CreateLoader;
    table.DestroyLoader = ::DestroyLoader;
    table.OpenLoaderFile = ::OpenLoaderFile;
    table.CloseLoaderFile = ::CloseLoaderFile;
    table.GetLoaderFileSize = ::GetLoaderFileSize;
    table.GetLoaderProps = ::GetLoaderProps;
    table.GetLoaderDecompressionPath = ::GetLoaderDecompressionPath;
    table.SubmitLoaderBatch = ::SubmitLoaderBatch;
    table.UpdateLoader = ::UpdateLoader;
    table.DecompressLoaderRequest = ::DecompressLoaderRequest;
    table.GetLoaderBatchResult = ::GetLoaderBatchResult;
    table.GetLoaderBatchProps = ::GetLoaderBatchProps;
    table.CancelLoaderRequests = ::CancelLoaderRequests;

    return Result::SUCCESS;
}

#endif

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  LowLatency  ]

Result DeviceWGPU::FillFunctionTable(LowLatencyInterface&) const {
    return Result::UNSUPPORTED;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  MeshShader  ]

Result DeviceWGPU::FillFunctionTable(MeshShaderInterface&) const {
    return Result::UNSUPPORTED;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  RayTracing  ]

Result DeviceWGPU::FillFunctionTable(RayTracingInterface&) const {
    return Result::UNSUPPORTED;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Streamer  ]

static Result NRI_CALL CreateStreamer(Device& device, const StreamerDesc& streamerDesc, Streamer*& streamer) {
    DeviceWGPU& deviceWGPU = (DeviceWGPU&)device;

    return CreateImplementation(deviceWGPU.GetAllocationCallbacks(), streamer, Allocate<StreamerImpl>(deviceWGPU.GetAllocationCallbacks(), device, deviceWGPU.GetCoreInterface()), streamerDesc);
}

static void NRI_CALL DestroyStreamer(Streamer* streamer) {
    Destroy((StreamerImpl*)streamer);
}

static StreamerCopyBatch NRI_CALL BeginStreamerCopyBatch(Streamer& streamer) {
    return ((StreamerImpl&)streamer).BeginCopyBatch();
}

static Buffer* NRI_CALL GetStreamerConstantBuffer(Streamer& streamer) {
    return ((StreamerImpl&)streamer).GetConstantBuffer();
}

static uint64_t NRI_CALL StreamConstantData(Streamer& streamer, const void* data, uint32_t dataSize) {
    return ((StreamerImpl&)streamer).StreamConstantData(data, dataSize);
}

static void* NRI_CALL StreamHostData(Streamer& streamer, const void* data, uint64_t dataSize, uint32_t placementAlignment) {
    return ((StreamerImpl&)streamer).StreamHostData(data, dataSize, placementAlignment);
}

static BufferOffset NRI_CALL StreamBufferData(Streamer& streamer, const StreamBufferDataDesc& streamBufferDataDesc) {
    return ((StreamerImpl&)streamer).StreamBufferData(streamBufferDataDesc);
}

static BufferOffset NRI_CALL StreamTextureData(Streamer& streamer, const StreamTextureDataDesc& streamTextureDataDesc) {
    return ((StreamerImpl&)streamer).StreamTextureData(streamTextureDataDesc);
}

static void NRI_CALL EndStreamerFrame(Streamer& streamer) {
    ((StreamerImpl&)streamer).EndFrame();
}

static void NRI_CALL CmdCopyStreamedData(CommandBuffer& commandBuffer, Streamer& streamer, StreamerCopyBatch copyBatch) {
    ((StreamerImpl&)streamer).CmdCopyStreamedData(commandBuffer, copyBatch);
}

Result DeviceWGPU::FillFunctionTable(StreamerInterface& table) const {
    table.CreateStreamer = ::CreateStreamer;
    table.DestroyStreamer = ::DestroyStreamer;
    table.BeginStreamerCopyBatch = ::BeginStreamerCopyBatch;
    table.GetStreamerConstantBuffer = ::GetStreamerConstantBuffer;
    table.StreamBufferData = ::StreamBufferData;
    table.StreamTextureData = ::StreamTextureData;
    table.StreamConstantData = ::StreamConstantData;
    table.StreamHostData = ::StreamHostData;
    table.EndStreamerFrame = ::EndStreamerFrame;
    table.CmdCopyStreamedData = ::CmdCopyStreamedData;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  SwapChain  ]

static Result NRI_CALL CreateSwapChain(Device& device, const SwapChainDesc& swapChainDesc, SwapChain*& swapChain) {
    return ((DeviceWGPU&)device).CreateImplementation<SwapChainWGPU>(swapChain, swapChainDesc);
}

static void NRI_CALL DestroySwapChain(SwapChain* swapChain) {
    Destroy((SwapChainWGPU*)swapChain);
}

static uint64_t NRI_CALL GetSwapChainNativeObject(const SwapChain* swapChain) {
    return swapChain ? (uint64_t)((const SwapChainWGPU*)swapChain)->GetNativeObject() : 0;
}

static Texture* const* NRI_CALL GetSwapChainTextures(const SwapChain& swapChain, uint32_t& textureNum) {
    return ((SwapChainWGPU&)swapChain).GetTextures(textureNum);
}

static Result NRI_CALL GetDisplayRefreshInfo(SwapChain& swapChain, DisplayRefreshInfo& info) {
    return ((SwapChainWGPU&)swapChain).GetDisplayRefreshInfo(info);
}

static Result NRI_CALL GetDisplayDesc(SwapChain& swapChain, DisplayDesc& displayDesc) {
    return ((SwapChainWGPU&)swapChain).GetDisplayDesc(displayDesc);
}

static Result NRI_CALL AcquireNextTexture(SwapChain& swapChain, Fence&, uint32_t& textureIndex) {
    return ((SwapChainWGPU&)swapChain).AcquireNextTexture(textureIndex);
}

static Result NRI_CALL WaitForPresent(SwapChain& swapChain, uint64_t) {
    return ((SwapChainWGPU&)swapChain).WaitForPresent();
}

static Result NRI_CALL QueuePresent(SwapChain& swapChain, Fence&, uint64_t) {
    return ((SwapChainWGPU&)swapChain).Present();
}

static Result NRI_CALL GetPresentTimings(SwapChain&, PresentTiming*, uint32_t& presentTimingNum) {
    presentTimingNum = 0;

    return Result::UNSUPPORTED;
}

Result DeviceWGPU::FillFunctionTable(SwapChainInterface& table) const {
    if (!m_Desc.features.swapChain)
        return Result::UNSUPPORTED;

    table.CreateSwapChain = ::CreateSwapChain;
    table.DestroySwapChain = ::DestroySwapChain;
    table.GetSwapChainTextures = ::GetSwapChainTextures;
    table.GetDisplayDesc = ::GetDisplayDesc;
    table.GetDisplayRefreshInfo = ::GetDisplayRefreshInfo;
    table.AcquireNextTexture = ::AcquireNextTexture;
    table.WaitForPresent = ::WaitForPresent;
    table.QueuePresent = ::QueuePresent;
    table.GetSwapChainNativeObject = ::GetSwapChainNativeObject;
    table.GetPresentTimings = ::GetPresentTimings;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Upscaler  ]

static Result NRI_CALL CreateUpscaler(Device& device, const UpscalerDesc& upscalerDesc, Upscaler*& upscaler) {
    DeviceWGPU& deviceWGPU = (DeviceWGPU&)device;

    return CreateImplementation(deviceWGPU.GetAllocationCallbacks(), upscaler, Allocate<UpscalerImpl>(deviceWGPU.GetAllocationCallbacks(), device, deviceWGPU.GetCoreInterface()), upscalerDesc);
}

static void NRI_CALL DestroyUpscaler(Upscaler* upscaler) {
    Destroy((UpscalerImpl*)upscaler);
}

static bool NRI_CALL IsUpscalerSupported(const Device& device, UpscalerType upscalerType) {
    DeviceWGPU& deviceWGPU = (DeviceWGPU&)device;

    return IsUpscalerSupported(deviceWGPU.GetDesc(), upscalerType);
}

static void NRI_CALL GetUpscalerProps(const Upscaler& upscaler, UpscalerProps& upscalerProps) {
    UpscalerImpl& upscalerImpl = (UpscalerImpl&)upscaler;

    return upscalerImpl.GetUpscalerProps(upscalerProps);
}

static void NRI_CALL CmdDispatchUpscale(CommandBuffer& commandBuffer, Upscaler& upscaler, const DispatchUpscaleDesc& dispatchUpscalerDesc) {
    UpscalerImpl& upscalerImpl = (UpscalerImpl&)upscaler;

    upscalerImpl.CmdDispatchUpscale(commandBuffer, dispatchUpscalerDesc);
}

Result DeviceWGPU::FillFunctionTable(UpscalerInterface& table) const {
    table.CreateUpscaler = ::CreateUpscaler;
    table.DestroyUpscaler = ::DestroyUpscaler;
    table.IsUpscalerSupported = ::IsUpscalerSupported;
    table.GetUpscalerProps = ::GetUpscalerProps;
    table.CmdDispatchUpscale = ::CmdDispatchUpscale;

    return Result::SUCCESS;
}

#pragma endregion
