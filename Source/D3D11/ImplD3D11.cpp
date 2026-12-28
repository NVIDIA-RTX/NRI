// © 2021 NVIDIA Corporation

#include <algorithm>

#include "SharedD3D11.h"

#include "BufferD3D11.h"
#include "CommandAllocatorD3D11.h"
#include "CommandBufferD3D11.h"
#include "CommandBufferEmuD3D11.h"
#include "DescriptorD3D11.h"
#include "DescriptorPoolD3D11.h"
#include "DescriptorSetD3D11.h"
#include "FenceD3D11.h"
#include "MemoryD3D11.h"
#include "PipelineCacheD3D11.h"
#include "PipelineD3D11.h"
#include "PipelineLayoutD3D11.h"
#include "QueryPoolD3D11.h"
#include "QueueD3D11.h"
#include "SwapChainD3D11.h"
#include "TextureD3D11.h"

#include "HelperInterface.h"
#include "ImguiInterface.h"
#include "LoaderInterface.h"
#include "StreamerInterface.h"
#include "UpscalerInterface.h"

#include "LoaderD3D11.h"

using namespace nri;

#include "BufferD3D11.hpp"
#include "CommandAllocatorD3D11.hpp"
#include "CommandBufferD3D11.hpp"
#include "CommandBufferEmuD3D11.hpp"
#include "DescriptorD3D11.hpp"
#include "DescriptorPoolD3D11.hpp"
#include "DescriptorSetD3D11.hpp"
#include "DeviceD3D11.hpp"
#include "FenceD3D11.hpp"
#include "LoaderD3D11.hpp"
#include "MemoryD3D11.hpp"
#include "PipelineCacheD3D11.hpp"
#include "PipelineD3D11.hpp"
#include "PipelineLayoutD3D11.hpp"
#include "QueryPoolD3D11.hpp"
#include "QueueD3D11.hpp"
#include "SharedD3D11.hpp"
#include "SwapChainD3D11.hpp"
#include "TextureD3D11.hpp"

Result CreateDeviceD3D11(const DeviceCreationDesc& desc, const DeviceCreationD3D11Desc& descD3D11, DeviceBase*& device) {
    return CreateImplementation(desc.allocationCallbacks, device, Allocate<DeviceD3D11>(desc.allocationCallbacks, desc.callbackInterface, desc.allocationCallbacks), desc, descD3D11);
}

//============================================================================================================================================================================================
#pragma region[  Core  ]

static const DeviceDesc& NRI_CALL GetDeviceDesc(const Device& device) {
    return ((DeviceD3D11&)device).GetDesc();
}

static const BufferDesc& NRI_CALL GetBufferDesc(const Buffer& buffer) {
    return ((BufferD3D11&)buffer).GetDesc();
}

static const TextureDesc& NRI_CALL GetTextureDesc(const Texture& texture) {
    return ((TextureD3D11&)texture).GetDesc();
}

static FormatSupportBits NRI_CALL GetFormatSupport(const Device& device, Format format) {
    return ((DeviceD3D11&)device).GetFormatSupport(format);
}

static Result NRI_CALL GetQueue(Device& device, QueueType queueType, uint32_t queueIndex, Queue*& queue) {
    return ((DeviceD3D11&)device).GetQueue(queueType, queueIndex, queue);
}

static Result NRI_CALL CreateCommandAllocator(Queue& queue, CommandAllocator*& commandAllocator) {
    DeviceD3D11& device = ((QueueD3D11&)queue).GetDevice();
    commandAllocator = (CommandAllocator*)Allocate<CommandAllocatorD3D11>(device.GetAllocationCallbacks(), device);

    return commandAllocator ? Result::SUCCESS : Result::OUT_OF_MEMORY;
}

static Result NRI_CALL CreateCommandBuffer(CommandAllocator& commandAllocator, CommandBuffer*& commandBuffer) {
    return ((CommandAllocatorD3D11&)commandAllocator).CreateCommandBuffer(commandBuffer);
}

static Result NRI_CALL CreateFence(Device& device, const FenceDesc& fenceDesc, Fence*& fence) {
    if (fenceDesc.shared)
        return Result::UNSUPPORTED;

    return ((DeviceD3D11&)device).CreateImplementation<FenceD3D11>(fence, fenceDesc.initialValue);
}

static Result NRI_CALL CreateDescriptorPool(Device& device, const DescriptorPoolDesc& descriptorPoolDesc, DescriptorPool*& descriptorPool) {
    return ((DeviceD3D11&)device).CreateImplementation<DescriptorPoolD3D11>(descriptorPool, descriptorPoolDesc);
}

static Result NRI_CALL CreatePipelineLayout(Device& device, const PipelineLayoutDesc& pipelineLayoutDesc, PipelineLayout*& pipelineLayout) {
    return ((DeviceD3D11&)device).CreateImplementation<PipelineLayoutD3D11>(pipelineLayout, pipelineLayoutDesc);
}

static Result NRI_CALL CreateGraphicsPipeline(Device& device, const GraphicsPipelineDesc& graphicsPipelineDesc, Pipeline*& pipeline) {
    return ((DeviceD3D11&)device).CreateImplementation<PipelineD3D11>(pipeline, graphicsPipelineDesc);
}

static Result NRI_CALL CreateComputePipeline(Device& device, const ComputePipelineDesc& computePipelineDesc, Pipeline*& pipeline) {
    return ((DeviceD3D11&)device).CreateImplementation<PipelineD3D11>(pipeline, computePipelineDesc);
}

static Result NRI_CALL CreatePipelineCache(Device& device, const PipelineCacheDesc& pipelineCacheDesc, PipelineCache*& pipelineCache) {
    return ((DeviceD3D11&)device).CreateImplementation<PipelineCacheD3D11>(pipelineCache, pipelineCacheDesc);
}

static Result NRI_CALL CreateQueryPool(Device& device, const QueryPoolDesc& queryPoolDesc, QueryPool*& queryPool) {
    return ((DeviceD3D11&)device).CreateImplementation<QueryPoolD3D11>(queryPool, queryPoolDesc);
}

static Result NRI_CALL CreateSampler(Device& device, const SamplerDesc& samplerDesc, Descriptor*& sampler) {
    return ((DeviceD3D11&)device).CreateImplementation<DescriptorD3D11>(sampler, samplerDesc);
}

static Result NRI_CALL CreateBufferView(const BufferViewDesc& bufferViewDesc, Descriptor*& bufferView) {
    DeviceD3D11& device = ((BufferD3D11*)bufferViewDesc.buffer)->GetDevice();
    return device.CreateImplementation<DescriptorD3D11>(bufferView, bufferViewDesc);
}

static Result NRI_CALL CreateTextureView(const TextureViewDesc& textureViewDesc, Descriptor*& textureView) {
    DeviceD3D11& device = ((TextureD3D11*)textureViewDesc.texture)->GetDevice();
    return device.CreateImplementation<DescriptorD3D11>(textureView, textureViewDesc);
}

static void NRI_CALL DestroyCommandAllocator(CommandAllocator* commandAllocator) {
    Destroy((CommandAllocatorD3D11*)commandAllocator);
}

static void NRI_CALL DestroyCommandBuffer(CommandBuffer* commandBuffer) {
    if (!commandBuffer)
        return;

    CommandBufferBase* commandBufferBase = (CommandBufferBase*)commandBuffer;
    Destroy(commandBufferBase->GetAllocationCallbacks(), commandBufferBase);
}

static void NRI_CALL DestroyDescriptorPool(DescriptorPool* descriptorPool) {
    Destroy((DescriptorPoolD3D11*)descriptorPool);
}

static void NRI_CALL DestroyBuffer(Buffer* buffer) {
    Destroy((BufferD3D11*)buffer);
}

static void NRI_CALL DestroyTexture(Texture* texture) {
    Destroy((TextureD3D11*)texture);
}

static void NRI_CALL DestroyDescriptor(Descriptor* descriptor) {
    Destroy((DescriptorD3D11*)descriptor);
}

static void NRI_CALL DestroyPipelineLayout(PipelineLayout* pipelineLayout) {
    Destroy((PipelineLayoutD3D11*)pipelineLayout);
}

static void NRI_CALL DestroyPipeline(Pipeline* pipeline) {
    Destroy((PipelineD3D11*)pipeline);
}

static void NRI_CALL DestroyPipelineCache(PipelineCache* pipelineCache) {
    Destroy((PipelineCacheD3D11*)pipelineCache);
}

static Result NRI_CALL GetPipelineCacheData(PipelineCache& pipelineCache, void* dst, uint64_t& size) {
    return ((PipelineCacheD3D11&)pipelineCache).GetData(dst, size);
}

static void NRI_CALL DestroyQueryPool(QueryPool* queryPool) {
    Destroy((QueryPoolD3D11*)queryPool);
}

static void NRI_CALL DestroyFence(Fence* fence) {
    Destroy((FenceD3D11*)fence);
}

static Result NRI_CALL AllocateMemory(Device& device, const AllocateMemoryDesc& allocateMemoryDesc, Memory*& memory) {
    return ((DeviceD3D11&)device).CreateImplementation<MemoryD3D11>(memory, allocateMemoryDesc);
}

static void NRI_CALL FreeMemory(Memory* memory) {
    Destroy((MemoryD3D11*)memory);
}

static void NRI_CALL GetBufferMemoryDesc2(const Device& device, const BufferDesc& bufferDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    ((DeviceD3D11&)device).GetMemoryDesc(bufferDesc, memoryLocation, memoryDesc);
}

static void NRI_CALL GetTextureMemoryDesc2(const Device& device, const TextureDesc& textureDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    ((DeviceD3D11&)device).GetMemoryDesc(textureDesc, memoryLocation, memoryDesc);
}

static Result NRI_CALL CreateCommittedBuffer(Device& device, MemoryLocation memoryLocation, float priority, const BufferDesc& bufferDesc, Buffer*& buffer) {
    return ((DeviceD3D11&)device).CreateCommittedBuffer(memoryLocation, priority, bufferDesc, buffer);
}

static Result NRI_CALL CreateCommittedTexture(Device& device, MemoryLocation memoryLocation, float priority, const TextureDesc& textureDesc, Texture*& texture) {
    return ((DeviceD3D11&)device).CreateCommittedTexture(memoryLocation, priority, textureDesc, texture);
}

static Result NRI_CALL CreatePlacedBuffer(Device& device, Memory* memory, uint64_t offset, const BufferDesc& bufferDesc, Buffer*& buffer) {
    return ((DeviceD3D11&)device).CreatePlacedBuffer(memory, offset, bufferDesc, buffer);
}

static Result NRI_CALL CreatePlacedTexture(Device& device, Memory* memory, uint64_t offset, const TextureDesc& textureDesc, Texture*& texture) {
    return ((DeviceD3D11&)device).CreatePlacedTexture(memory, offset, textureDesc, texture);
}

static Result NRI_CALL AllocateDescriptorSets(DescriptorPool& descriptorPool, const PipelineLayout& pipelineLayout, uint32_t setIndex, DescriptorSet** descriptorSets, uint32_t instanceNum, uint32_t variableDescriptorNum) {
    return ((DescriptorPoolD3D11&)descriptorPool).AllocateDescriptorSets(pipelineLayout, setIndex, descriptorSets, instanceNum, variableDescriptorNum);
}

static void NRI_CALL UpdateDescriptorRanges(const UpdateDescriptorRangeDesc* updateDescriptorRangeDescs, uint32_t updateDescriptorRangeDescNum) {
    DescriptorSetD3D11::UpdateDescriptorRanges(updateDescriptorRangeDescs, updateDescriptorRangeDescNum);
}

static void NRI_CALL CopyDescriptorRanges(const CopyDescriptorRangeDesc* copyDescriptorRangeDescs, uint32_t copyDescriptorRangeDescNum) {
    DescriptorSetD3D11::Copy(copyDescriptorRangeDescs, copyDescriptorRangeDescNum);
}

static void NRI_CALL ResetDescriptorPool(DescriptorPool& descriptorPool) {
    ((DescriptorPoolD3D11&)descriptorPool).Reset();
}

static void NRI_CALL GetDescriptorSetOffsets(const DescriptorSet&, uint32_t& resourceHeapOffset, uint32_t& samplerHeapOffset) {
    resourceHeapOffset = 0;
    samplerHeapOffset = 0;
}

static Result NRI_CALL BeginCommandBuffer(CommandBuffer& commandBuffer, const DescriptorPool* descriptorPool) {
    return ((CommandBufferD3D11&)commandBuffer).Begin(descriptorPool);
}

static void NRI_CALL CmdSetDescriptorPool(CommandBuffer& commandBuffer, const DescriptorPool& descriptorPool) {
    ((CommandBufferD3D11&)commandBuffer).SetDescriptorPool(descriptorPool);
}

static void NRI_CALL CmdSetPipelineLayout(CommandBuffer& commandBuffer, BindPoint bindPoint, const PipelineLayout& pipelineLayout) {
    ((CommandBufferD3D11&)commandBuffer).SetPipelineLayout(bindPoint, pipelineLayout);
}

static void NRI_CALL CmdSetDescriptorSet(CommandBuffer& commandBuffer, const SetDescriptorSetDesc& setDescriptorSetDesc) {
    ((CommandBufferD3D11&)commandBuffer).SetDescriptorSet(setDescriptorSetDesc);
}

static void NRI_CALL CmdSetRootConstants(CommandBuffer& commandBuffer, const SetRootConstantsDesc& setRootConstantsDesc) {
    ((CommandBufferD3D11&)commandBuffer).SetRootConstants(setRootConstantsDesc);
}

static void NRI_CALL CmdSetRootDescriptor(CommandBuffer& commandBuffer, const SetRootDescriptorDesc& setRootDescriptorDesc) {
    ((CommandBufferD3D11&)commandBuffer).SetRootDescriptor(setRootDescriptorDesc);
}

static void NRI_CALL CmdSetPipeline(CommandBuffer& commandBuffer, const Pipeline& pipeline) {
    ((CommandBufferD3D11&)commandBuffer).SetPipeline(pipeline);
}

static void NRI_CALL CmdBarrier(CommandBuffer& commandBuffer, const BarrierDesc& barrierDesc) {
    ((CommandBufferD3D11&)commandBuffer).Barrier(barrierDesc);
}

static void NRI_CALL CmdSetIndexBuffer(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset, IndexType indexType) {
    ((CommandBufferD3D11&)commandBuffer).SetIndexBuffer(buffer, offset, indexType);
}

static void NRI_CALL CmdSetVertexBuffers(CommandBuffer& commandBuffer, uint32_t baseSlot, const VertexBufferDesc* vertexBufferDescs, uint32_t vertexBufferNum) {
    ((CommandBufferD3D11&)commandBuffer).SetVertexBuffers(baseSlot, vertexBufferDescs, vertexBufferNum);
}

static void NRI_CALL CmdSetViewports(CommandBuffer& commandBuffer, const Viewport* viewports, uint32_t viewportNum) {
    ((CommandBufferD3D11&)commandBuffer).SetViewports(viewports, viewportNum);
}

static void NRI_CALL CmdSetScissors(CommandBuffer& commandBuffer, const Rect* rects, uint32_t rectNum) {
    ((CommandBufferD3D11&)commandBuffer).SetScissors(rects, rectNum);
}

static void NRI_CALL CmdSetStencilReference(CommandBuffer& commandBuffer, uint8_t frontRef, uint8_t backRef) {
    ((CommandBufferD3D11&)commandBuffer).SetStencilReference(frontRef, backRef);
}

static void NRI_CALL CmdSetDepthBounds(CommandBuffer& commandBuffer, float boundsMin, float boundsMax) {
    ((CommandBufferD3D11&)commandBuffer).SetDepthBounds(boundsMin, boundsMax);
}

static void NRI_CALL CmdSetBlendConstants(CommandBuffer& commandBuffer, const Color32f& color) {
    ((CommandBufferD3D11&)commandBuffer).SetBlendConstants(color);
}

static void NRI_CALL CmdSetSampleLocations(CommandBuffer& commandBuffer, const SampleLocation* locations, Sample_t locationNum, Sample_t sampleNum) {
    ((CommandBufferD3D11&)commandBuffer).SetSampleLocations(locations, locationNum, sampleNum);
}

static void NRI_CALL CmdSetShadingRate(CommandBuffer&, const ShadingRateDesc&) {
}

static void NRI_CALL CmdSetDepthBias(CommandBuffer&, const DepthBiasDesc&) {
}

static void NRI_CALL CmdBeginRendering(CommandBuffer& commandBuffer, const RenderingDesc& renderingDesc) {
    ((CommandBufferD3D11&)commandBuffer).BeginRendering(renderingDesc);
}

static void NRI_CALL CmdClearAttachments(CommandBuffer& commandBuffer, const ClearAttachmentDesc* clearAttachmentDescs, uint32_t clearAttachmentDescNum, const Rect* rects, uint32_t rectNum) {
    ((CommandBufferD3D11&)commandBuffer).ClearAttachments(clearAttachmentDescs, clearAttachmentDescNum, rects, rectNum);
}

static void NRI_CALL CmdDraw(CommandBuffer& commandBuffer, const DrawDesc& drawDesc) {
    ((CommandBufferD3D11&)commandBuffer).Draw(drawDesc);
}

static void NRI_CALL CmdDrawIndexed(CommandBuffer& commandBuffer, const DrawIndexedDesc& drawIndexedDesc) {
    ((CommandBufferD3D11&)commandBuffer).DrawIndexed(drawIndexedDesc);
}

static void NRI_CALL CmdDrawIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset) {
    ((CommandBufferD3D11&)commandBuffer).DrawIndirect(buffer, offset, drawNum, stride, countBuffer, countBufferOffset);
}

static void NRI_CALL CmdDrawIndexedIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset) {
    ((CommandBufferD3D11&)commandBuffer).DrawIndexedIndirect(buffer, offset, drawNum, stride, countBuffer, countBufferOffset);
}

static void NRI_CALL CmdEndRendering(CommandBuffer& commandBuffer) {
    ((CommandBufferD3D11&)commandBuffer).EndRendering();
}

static void NRI_CALL CmdDispatch(CommandBuffer& commandBuffer, const DispatchDesc& dispatchDesc) {
    ((CommandBufferD3D11&)commandBuffer).Dispatch(dispatchDesc);
}

static void NRI_CALL CmdDispatchIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset) {
    ((CommandBufferD3D11&)commandBuffer).DispatchIndirect(buffer, offset);
}

static void NRI_CALL CmdCopyBuffer(CommandBuffer& commandBuffer, Buffer& dstBuffer, uint64_t dstOffset, const Buffer& srcBuffer, uint64_t srcOffset, uint64_t size) {
    ((CommandBufferD3D11&)commandBuffer).CopyBuffer(dstBuffer, dstOffset, srcBuffer, srcOffset, size);
}

static void NRI_CALL CmdCopyTexture(CommandBuffer& commandBuffer, Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion) {
    ((CommandBufferD3D11&)commandBuffer).CopyTexture(dstTexture, dstRegion, srcTexture, srcRegion);
}

static void NRI_CALL CmdUploadBufferToTexture(CommandBuffer& commandBuffer, Texture& dstTexture, const TextureRegionDesc& dstRegion, const Buffer& srcBuffer, const TextureDataLayoutDesc& srcDataLayout) {
    ((CommandBufferD3D11&)commandBuffer).UploadBufferToTexture(dstTexture, dstRegion, srcBuffer, srcDataLayout);
}

static void NRI_CALL CmdReadbackTextureToBuffer(CommandBuffer& commandBuffer, Buffer& dstBuffer, const TextureDataLayoutDesc& dstDataLayout, const Texture& srcTexture, const TextureRegionDesc& srcRegion) {
    ((CommandBufferD3D11&)commandBuffer).ReadbackTextureToBuffer(dstBuffer, dstDataLayout, srcTexture, srcRegion);
}

static void NRI_CALL CmdZeroBuffer(CommandBuffer& commandBuffer, Buffer& buffer, uint64_t offset, uint64_t size) {
    ((CommandBufferD3D11&)commandBuffer).ZeroBuffer(buffer, offset, size);
}

static void NRI_CALL CmdResolveTexture(CommandBuffer& commandBuffer, Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion, ResolveOp) {
    ((CommandBufferD3D11&)commandBuffer).ResolveTexture(dstTexture, dstRegion, srcTexture, srcRegion);
}

static void NRI_CALL CmdClearStorage(CommandBuffer& commandBuffer, const ClearStorageDesc& clearStorageDesc) {
    ((CommandBufferD3D11&)commandBuffer).ClearStorage(clearStorageDesc);
}

static void NRI_CALL CmdResetQueries(CommandBuffer&, QueryPool&, uint32_t, uint32_t) {
}

static void NRI_CALL CmdBeginQuery(CommandBuffer& commandBuffer, QueryPool& queryPool, uint32_t offset) {
    ((CommandBufferD3D11&)commandBuffer).BeginQuery(queryPool, offset);
}

static void NRI_CALL CmdEndQuery(CommandBuffer& commandBuffer, QueryPool& queryPool, uint32_t offset) {
    ((CommandBufferD3D11&)commandBuffer).EndQuery(queryPool, offset);
}

static void NRI_CALL CmdCopyQueries(CommandBuffer& commandBuffer, const QueryPool& queryPool, uint32_t offset, uint32_t num, Buffer& dstBuffer, uint64_t dstOffset) {
    ((CommandBufferD3D11&)commandBuffer).CopyQueries(queryPool, offset, num, dstBuffer, dstOffset);
}

static void NRI_CALL CmdBeginAnnotation(CommandBuffer& commandBuffer, const char* name, uint32_t bgra) {
    MaybeUnused(commandBuffer, name, bgra);
#if NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS
    ((CommandBufferD3D11&)commandBuffer).BeginAnnotation(name, bgra);
#endif
}

static void NRI_CALL CmdEndAnnotation(CommandBuffer& commandBuffer) {
    MaybeUnused(commandBuffer);
#if NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS
    ((CommandBufferD3D11&)commandBuffer).EndAnnotation();
#endif
}

static void NRI_CALL CmdAnnotation(CommandBuffer& commandBuffer, const char* name, uint32_t bgra) {
    MaybeUnused(commandBuffer, name, bgra);
#if NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS
    ((CommandBufferD3D11&)commandBuffer).Annotation(name, bgra);
#endif
}

static Result NRI_CALL EndCommandBuffer(CommandBuffer& commandBuffer) {
    return ((CommandBufferD3D11&)commandBuffer).End();
}

static void NRI_CALL QueueBeginAnnotation(Queue&, const char*, uint32_t) {
}

static void NRI_CALL QueueEndAnnotation(Queue&) {
}

static void NRI_CALL QueueAnnotation(Queue&, const char*, uint32_t) {
}

static void NRI_CALL ResetQueries(QueryPool&, uint32_t, uint32_t) {
}

static uint32_t NRI_CALL GetQuerySize(const QueryPool& queryPool) {
    return ((QueryPoolD3D11&)queryPool).GetQuerySize();
}

static void NRI_CALL GetCalibratedTimestamps(Queue&, uint64_t& timestampGPU, uint64_t& timestampCPU) {
    timestampGPU = 0;
    timestampCPU = 0;
}

static Result NRI_CALL QueueSubmit(Queue& queue, const QueueSubmitDesc& queueSubmitDesc) {
    return ((QueueD3D11&)queue).Submit(queueSubmitDesc);
}

static Result NRI_CALL QueueWaitIdle(Queue* queue) {
    if (!queue)
        return Result::SUCCESS;

    return ((QueueD3D11*)queue)->WaitIdle();
}

static Result NRI_CALL DeviceWaitIdle(Device* device) {
    if (!device)
        return Result::SUCCESS;

    return ((DeviceD3D11*)device)->WaitIdle();
}

static void NRI_CALL Wait(Fence& fence, uint64_t value) {
    ((FenceD3D11&)fence).Wait(value);
}

static uint64_t NRI_CALL GetFenceValue(Fence& fence) {
    return ((FenceD3D11&)fence).GetFenceValue();
}

static void NRI_CALL ResetCommandAllocator(CommandAllocator& commandAllocator) {
    ((CommandAllocatorD3D11&)commandAllocator).Reset();
}

static void* NRI_CALL MapBuffer(Buffer& buffer, uint64_t offset, uint64_t) {
    return ((BufferD3D11&)buffer).Map(offset);
}

static void NRI_CALL UnmapBuffer(Buffer& buffer) {
    ((BufferD3D11&)buffer).Unmap();
}

static Result NRI_CALL UploadHostMemoryToTexture(Queue& queue, const UploadHostMemoryToTextureDesc* copyDescs, uint32_t copyDescNum) {
    QueueD3D11& queueD3D11 = (QueueD3D11&)queue;
    return queueD3D11.GetDevice().UploadHostMemoryToTexture(queueD3D11, copyDescs, copyDescNum);
}

static Result NRI_CALL ReadbackTextureToHostMemory(Queue& queue, const ReadbackTextureToHostMemoryDesc* copyDescs, uint32_t copyDescNum) {
    QueueD3D11& queueD3D11 = (QueueD3D11&)queue;
    return queueD3D11.GetDevice().ReadbackTextureToHostMemory(queueD3D11, copyDescs, copyDescNum);
}

static uint64_t NRI_CALL GetBufferDeviceAddress(const Buffer&) {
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

    return ((DeviceD3D11*)device)->GetNativeObject();
}

static void* NRI_CALL GetQueueNativeObject(const Queue*) {
    return nullptr;
}

static void* NRI_CALL GetCommandBufferNativeObject(const CommandBuffer* commandBuffer) {
    if (!commandBuffer)
        return nullptr;

    return ((CommandBufferD3D11*)commandBuffer)->GetNativeObject();
}

static uint64_t NRI_CALL GetBufferNativeObject(const Buffer* buffer) {
    if (!buffer)
        return 0;

    return uint64_t((ID3D11Buffer*)(*(BufferD3D11*)buffer));
}

static uint64_t NRI_CALL GetDescriptorNativeObject(const Descriptor* descriptor) {
    if (!descriptor)
        return 0;

    return uint64_t((ID3D11View*)(*(DescriptorD3D11*)descriptor));
}

static uint64_t NRI_CALL GetTextureNativeObject(const Texture* texture) {
    if (!texture)
        return 0;

    return uint64_t((ID3D11Resource*)(*(TextureD3D11*)texture));
}

// Command buffer emulation

static Result NRI_CALL EmuBeginCommandBuffer(CommandBuffer& commandBuffer, const DescriptorPool* descriptorPool) {
    return ((CommandBufferEmuD3D11&)commandBuffer).Begin(descriptorPool);
}

static void NRI_CALL EmuCmdSetDescriptorPool(CommandBuffer&, const DescriptorPool&) {
}

static void NRI_CALL EmuCmdSetPipelineLayout(CommandBuffer& commandBuffer, BindPoint bindPoint, const PipelineLayout& pipelineLayout) {
    ((CommandBufferEmuD3D11&)commandBuffer).SetPipelineLayout(bindPoint, pipelineLayout);
}

static void NRI_CALL EmuCmdSetDescriptorSet(CommandBuffer& commandBuffer, const SetDescriptorSetDesc& setDescriptorSetDesc) {
    ((CommandBufferEmuD3D11&)commandBuffer).SetDescriptorSet(setDescriptorSetDesc);
}

static void NRI_CALL EmuSetRootConstants(CommandBuffer& commandBuffer, const SetRootConstantsDesc& setRootConstantsDesc) {
    ((CommandBufferEmuD3D11&)commandBuffer).SetRootConstants(setRootConstantsDesc);
}

static void NRI_CALL EmuCmdSetRootDescriptor(CommandBuffer& commandBuffer, const SetRootDescriptorDesc& setRootDescriptorDesc) {
    ((CommandBufferEmuD3D11&)commandBuffer).SetRootDescriptor(setRootDescriptorDesc);
}

static void NRI_CALL EmuCmdSetPipeline(CommandBuffer& commandBuffer, const Pipeline& pipeline) {
    ((CommandBufferEmuD3D11&)commandBuffer).SetPipeline(pipeline);
}

static void NRI_CALL EmuCmdBarrier(CommandBuffer& commandBuffer, const BarrierDesc& barrierDesc) {
    ((CommandBufferEmuD3D11&)commandBuffer).Barrier(barrierDesc);
}

static void NRI_CALL EmuCmdSetIndexBuffer(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset, IndexType indexType) {
    ((CommandBufferEmuD3D11&)commandBuffer).SetIndexBuffer(buffer, offset, indexType);
}

static void NRI_CALL EmuCmdSetVertexBuffers(CommandBuffer& commandBuffer, uint32_t baseSlot, const VertexBufferDesc* vertexBufferDescs, uint32_t vertexBufferNum) {
    ((CommandBufferEmuD3D11&)commandBuffer).SetVertexBuffers(baseSlot, vertexBufferDescs, vertexBufferNum);
}

static void NRI_CALL EmuCmdSetViewports(CommandBuffer& commandBuffer, const Viewport* viewports, uint32_t viewportNum) {
    ((CommandBufferEmuD3D11&)commandBuffer).SetViewports(viewports, viewportNum);
}

static void NRI_CALL EmuCmdSetScissors(CommandBuffer& commandBuffer, const Rect* rects, uint32_t rectNum) {
    ((CommandBufferEmuD3D11&)commandBuffer).SetScissors(rects, rectNum);
}

static void NRI_CALL EmuCmdSetStencilReference(CommandBuffer& commandBuffer, uint8_t frontRef, uint8_t backRef) {
    ((CommandBufferEmuD3D11&)commandBuffer).SetStencilReference(frontRef, backRef);
}

static void NRI_CALL EmuCmdSetDepthBounds(CommandBuffer& commandBuffer, float boundsMin, float boundsMax) {
    ((CommandBufferEmuD3D11&)commandBuffer).SetDepthBounds(boundsMin, boundsMax);
}

static void NRI_CALL EmuCmdSetBlendConstants(CommandBuffer& commandBuffer, const Color32f& color) {
    ((CommandBufferEmuD3D11&)commandBuffer).SetBlendConstants(color);
}

static void NRI_CALL EmuCmdSetSampleLocations(CommandBuffer& commandBuffer, const SampleLocation* locations, Sample_t locationNum, Sample_t sampleNum) {
    ((CommandBufferEmuD3D11&)commandBuffer).SetSampleLocations(locations, locationNum, sampleNum);
}

static void NRI_CALL EmuCmdSetShadingRate(CommandBuffer&, const ShadingRateDesc&) {
}

static void NRI_CALL EmuCmdSetDepthBias(CommandBuffer&, const DepthBiasDesc&) {
}

static void NRI_CALL EmuCmdBeginRendering(CommandBuffer& commandBuffer, const RenderingDesc& renderingDesc) {
    ((CommandBufferEmuD3D11&)commandBuffer).BeginRendering(renderingDesc);
}

static void NRI_CALL EmuCmdClearAttachments(CommandBuffer& commandBuffer, const ClearAttachmentDesc* clearAttachmentDescs, uint32_t clearAttachmentDescNum, const Rect* rects, uint32_t rectNum) {
    ((CommandBufferEmuD3D11&)commandBuffer).ClearAttachments(clearAttachmentDescs, clearAttachmentDescNum, rects, rectNum);
}

static void NRI_CALL EmuCmdDraw(CommandBuffer& commandBuffer, const DrawDesc& drawDesc) {
    ((CommandBufferEmuD3D11&)commandBuffer).Draw(drawDesc);
}

static void NRI_CALL EmuCmdDrawIndexed(CommandBuffer& commandBuffer, const DrawIndexedDesc& drawIndexedDesc) {
    ((CommandBufferEmuD3D11&)commandBuffer).DrawIndexed(drawIndexedDesc);
}

static void NRI_CALL EmuCmdDrawIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset) {
    ((CommandBufferEmuD3D11&)commandBuffer).DrawIndirect(buffer, offset, drawNum, stride, countBuffer, countBufferOffset);
}

static void NRI_CALL EmuCmdDrawIndexedIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset) {
    ((CommandBufferEmuD3D11&)commandBuffer).DrawIndexedIndirect(buffer, offset, drawNum, stride, countBuffer, countBufferOffset);
}

static void NRI_CALL EmuCmdEndRendering(CommandBuffer& commandBuffer) {
    ((CommandBufferEmuD3D11&)commandBuffer).EndRendering();
}

static void NRI_CALL EmuCmdDispatch(CommandBuffer& commandBuffer, const DispatchDesc& dispatchDesc) {
    ((CommandBufferEmuD3D11&)commandBuffer).Dispatch(dispatchDesc);
}

static void NRI_CALL EmuCmdDispatchIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset) {
    ((CommandBufferEmuD3D11&)commandBuffer).DispatchIndirect(buffer, offset);
}

static void NRI_CALL EmuCmdCopyBuffer(CommandBuffer& commandBuffer, Buffer& dstBuffer, uint64_t dstOffset, const Buffer& srcBuffer, uint64_t srcOffset, uint64_t size) {
    ((CommandBufferEmuD3D11&)commandBuffer).CopyBuffer(dstBuffer, dstOffset, srcBuffer, srcOffset, size);
}

static void NRI_CALL EmuCmdCopyTexture(CommandBuffer& commandBuffer, Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion) {
    ((CommandBufferEmuD3D11&)commandBuffer).CopyTexture(dstTexture, dstRegion, srcTexture, srcRegion);
}

static void NRI_CALL EmuCmdUploadBufferToTexture(CommandBuffer& commandBuffer, Texture& dstTexture, const TextureRegionDesc& dstRegion, const Buffer& srcBuffer, const TextureDataLayoutDesc& srcDataLayout) {
    ((CommandBufferEmuD3D11&)commandBuffer).UploadBufferToTexture(dstTexture, dstRegion, srcBuffer, srcDataLayout);
}

static void NRI_CALL EmuCmdReadbackTextureToBuffer(CommandBuffer& commandBuffer, Buffer& dstBuffer, const TextureDataLayoutDesc& dstDataLayout, const Texture& srcTexture, const TextureRegionDesc& srcRegion) {
    ((CommandBufferEmuD3D11&)commandBuffer).ReadbackTextureToBuffer(dstBuffer, dstDataLayout, srcTexture, srcRegion);
}

static void NRI_CALL EmuCmdFillBuffer(CommandBuffer& commandBuffer, Buffer& buffer, uint64_t offset, uint64_t size) {
    ((CommandBufferEmuD3D11&)commandBuffer).ZeroBuffer(buffer, offset, size);
}

static void NRI_CALL EmuCmdResolveTexture(CommandBuffer& commandBuffer, Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion, ResolveOp) {
    ((CommandBufferEmuD3D11&)commandBuffer).ResolveTexture(dstTexture, dstRegion, srcTexture, srcRegion);
}

static void NRI_CALL EmuCmdClearStorage(CommandBuffer& commandBuffer, const ClearStorageDesc& clearStorageDesc) {
    ((CommandBufferEmuD3D11&)commandBuffer).ClearStorage(clearStorageDesc);
}

static void NRI_CALL EmuCmdResetQueries(CommandBuffer&, QueryPool&, uint32_t, uint32_t) {
}

static void NRI_CALL EmuCmdBeginQuery(CommandBuffer& commandBuffer, QueryPool& queryPool, uint32_t offset) {
    ((CommandBufferEmuD3D11&)commandBuffer).BeginQuery(queryPool, offset);
}

static void NRI_CALL EmuCmdEndQuery(CommandBuffer& commandBuffer, QueryPool& queryPool, uint32_t offset) {
    ((CommandBufferEmuD3D11&)commandBuffer).EndQuery(queryPool, offset);
}

static void NRI_CALL EmuCmdCopyQueries(CommandBuffer& commandBuffer, const QueryPool& queryPool, uint32_t offset, uint32_t num, Buffer& dstBuffer, uint64_t dstOffset) {
    ((CommandBufferEmuD3D11&)commandBuffer).CopyQueries(queryPool, offset, num, dstBuffer, dstOffset);
}

static void NRI_CALL EmuCmdBeginAnnotation(CommandBuffer& commandBuffer, const char* name, uint32_t bgra) {
    MaybeUnused(commandBuffer, name, bgra);
#if NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS
    ((CommandBufferEmuD3D11&)commandBuffer).BeginAnnotation(name, bgra);
#endif
}

static void NRI_CALL EmuCmdEndAnnotation(CommandBuffer& commandBuffer) {
    MaybeUnused(commandBuffer);
#if NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS
    ((CommandBufferEmuD3D11&)commandBuffer).EndAnnotation();
#endif
}

static void NRI_CALL EmuCmdAnnotation(CommandBuffer& commandBuffer, const char* name, uint32_t bgra) {
    MaybeUnused(commandBuffer, name, bgra);
#if NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS
    ((CommandBufferEmuD3D11&)commandBuffer).Annotation(name, bgra);
#endif
}

static Result NRI_CALL EmuEndCommandBuffer(CommandBuffer& commandBuffer) {
    return ((CommandBufferEmuD3D11&)commandBuffer).End();
}

static void* NRI_CALL EmuGetCommandBufferNativeObject(const CommandBuffer* commandBuffer) {
    if (!commandBuffer)
        return nullptr;

    CommandBufferBase* commandBufferBase = (CommandBufferBase*)commandBuffer;
    return commandBufferBase->GetNativeObject();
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

Result DeviceD3D11::FillFunctionTable(CoreInterface& table) const {
    table.GetDeviceDesc = ::GetDeviceDesc;
    table.GetBufferDesc = ::GetBufferDesc;
    table.GetTextureDesc = ::GetTextureDesc;
    table.GetFormatSupport = ::GetFormatSupport;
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
    table.QueueBeginAnnotation = ::QueueBeginAnnotation;
    table.QueueEndAnnotation = ::QueueEndAnnotation;
    table.QueueAnnotation = ::QueueAnnotation;
    table.ResetQueries = ::ResetQueries;
    table.GetQuerySize = ::GetQuerySize;
    table.GetCalibratedTimestamps = ::GetCalibratedTimestamps;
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
    table.GetBufferNativeObject = ::GetBufferNativeObject;
    table.GetTextureNativeObject = ::GetTextureNativeObject;
    table.GetDescriptorNativeObject = ::GetDescriptorNativeObject;
    table.GetBufferSharedHandle = ::GetBufferSharedHandle;
    table.GetTextureSharedHandle = ::GetTextureSharedHandle;
    table.GetFenceSharedHandle = ::GetFenceSharedHandle;
    table.DestroySharedHandle = DestroySharedHandle;

    if (m_IsDeferredContextEmulated) {
        table.BeginCommandBuffer = ::EmuBeginCommandBuffer;
        table.CmdSetDescriptorPool = ::EmuCmdSetDescriptorPool;
        table.CmdSetDescriptorSet = ::EmuCmdSetDescriptorSet;
        table.CmdSetPipelineLayout = ::EmuCmdSetPipelineLayout;
        table.CmdSetPipeline = ::EmuCmdSetPipeline;
        table.CmdSetRootConstants = ::EmuSetRootConstants;
        table.CmdSetRootDescriptor = ::EmuCmdSetRootDescriptor;
        table.CmdBarrier = ::EmuCmdBarrier;
        table.CmdSetIndexBuffer = ::EmuCmdSetIndexBuffer;
        table.CmdSetVertexBuffers = ::EmuCmdSetVertexBuffers;
        table.CmdSetViewports = ::EmuCmdSetViewports;
        table.CmdSetScissors = ::EmuCmdSetScissors;
        table.CmdSetStencilReference = ::EmuCmdSetStencilReference;
        table.CmdSetDepthBounds = ::EmuCmdSetDepthBounds;
        table.CmdSetBlendConstants = ::EmuCmdSetBlendConstants;
        table.CmdSetSampleLocations = ::EmuCmdSetSampleLocations;
        table.CmdSetShadingRate = ::EmuCmdSetShadingRate;
        table.CmdSetDepthBias = ::EmuCmdSetDepthBias;
        table.CmdBeginRendering = ::EmuCmdBeginRendering;
        table.CmdClearAttachments = ::EmuCmdClearAttachments;
        table.CmdDraw = ::EmuCmdDraw;
        table.CmdDrawIndexed = ::EmuCmdDrawIndexed;
        table.CmdDrawIndirect = ::EmuCmdDrawIndirect;
        table.CmdDrawIndexedIndirect = ::EmuCmdDrawIndexedIndirect;
        table.CmdEndRendering = ::EmuCmdEndRendering;
        table.CmdDispatch = ::EmuCmdDispatch;
        table.CmdDispatchIndirect = ::EmuCmdDispatchIndirect;
        table.CmdCopyBuffer = ::EmuCmdCopyBuffer;
        table.CmdCopyTexture = ::EmuCmdCopyTexture;
        table.CmdUploadBufferToTexture = ::EmuCmdUploadBufferToTexture;
        table.CmdReadbackTextureToBuffer = ::EmuCmdReadbackTextureToBuffer;
        table.CmdZeroBuffer = ::EmuCmdFillBuffer;
        table.CmdResolveTexture = ::EmuCmdResolveTexture;
        table.CmdClearStorage = ::EmuCmdClearStorage;
        table.CmdResetQueries = ::EmuCmdResetQueries;
        table.CmdBeginQuery = ::EmuCmdBeginQuery;
        table.CmdEndQuery = ::EmuCmdEndQuery;
        table.CmdCopyQueries = ::EmuCmdCopyQueries;
        table.CmdBeginAnnotation = ::EmuCmdBeginAnnotation;
        table.CmdEndAnnotation = ::EmuCmdEndAnnotation;
        table.CmdAnnotation = ::EmuCmdAnnotation;
        table.EndCommandBuffer = ::EmuEndCommandBuffer;
        table.GetCommandBufferNativeObject = ::EmuGetCommandBufferNativeObject;
    } else {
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
        table.GetCommandBufferNativeObject = ::GetCommandBufferNativeObject;
    }

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Legacy  ]

static Result NRI_CALL CreateBuffer(Device& device, const BufferDesc& bufferDesc, Buffer*& buffer) {
    return ((DeviceD3D11&)device).CreateImplementation<BufferD3D11>(buffer, bufferDesc);
}

static Result NRI_CALL CreateTexture(Device& device, const TextureDesc& textureDesc, Texture*& texture) {
    return ((DeviceD3D11&)device).CreateImplementation<TextureD3D11>(texture, textureDesc);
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
    const BufferD3D11& bufferD3D11 = (BufferD3D11&)buffer;
    bufferD3D11.GetDevice().GetMemoryDesc(bufferD3D11.GetDesc(), memoryLocation, memoryDesc);
}

static void NRI_CALL GetTextureMemoryDesc(const Texture& texture, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    const TextureD3D11& textureD3D11 = (TextureD3D11&)texture;

    if (textureD3D11.GetDesc().usage & TextureUsageBits::SPARSE) {
        memoryDesc = {(uint64_t)textureD3D11.GetSparseTileNum() * SPARSE_TILE_SIZE, SPARSE_TILE_SIZE, (MemoryType)memoryLocation | SPARSE_MEMORY_TYPE, false};

        return;
    }

    textureD3D11.GetDevice().GetMemoryDesc(textureD3D11.GetDesc(), memoryLocation, memoryDesc);
}

static void NRI_CALL GetAccelerationStructureMemoryDesc(const AccelerationStructure&, MemoryLocation, MemoryDesc& memoryDesc) {
    memoryDesc = {};
}

static void NRI_CALL GetMicromapMemoryDesc(const Micromap&, MemoryLocation, MemoryDesc& memoryDesc) {
    memoryDesc = {};
}

static Result NRI_CALL BindBufferMemory(const BindBufferMemoryDesc* bindBufferMemoryDescs, uint32_t bindBufferMemoryDescNum) {
    return BindBufferMemoryD3D11(bindBufferMemoryDescs, bindBufferMemoryDescNum);
}

static Result NRI_CALL BindTextureMemory(const BindTextureMemoryDesc* bindTextureMemoryDescs, uint32_t bindTextureMemoryDescNum) {
    return BindTextureMemoryD3D11(bindTextureMemoryDescs, bindTextureMemoryDescNum);
}

static Result NRI_CALL BindAccelerationStructureMemory(const BindAccelerationStructureMemoryDesc*, uint32_t) {
    return Result::UNSUPPORTED;
}

static Result NRI_CALL BindMicromapMemory(const BindMicromapMemoryDesc*, uint32_t) {
    return Result::UNSUPPORTED;
}

static uint32_t NRI_CALL CalculateAllocationNumber(const Device& device, const ResourceGroupDesc& resourceGroupDesc) {
    DeviceD3D11& deviceD3D11 = (DeviceD3D11&)device;
    HelperDeviceMemoryAllocator allocator(deviceD3D11.GetCoreInterface(), (Device&)device);

    return allocator.CalculateAllocationNumber(resourceGroupDesc);
}

static Result NRI_CALL AllocateAndBindMemory(Device& device, const ResourceGroupDesc& resourceGroupDesc, Memory** allocations) {
    DeviceD3D11& deviceD3D11 = (DeviceD3D11&)device;
    HelperDeviceMemoryAllocator allocator(deviceD3D11.GetCoreInterface(), device);

    return allocator.AllocateAndBindMemory(resourceGroupDesc, allocations);
}

Result DeviceD3D11::FillFunctionTable(LegacyInterface& table) const {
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
    QueueD3D11& queueD3D11 = (QueueD3D11&)queue;
    DeviceD3D11& deviceD3D11 = queueD3D11.GetDevice();
    HelperDataUpload helperDataUpload(deviceD3D11.GetCoreInterface(), (Device&)deviceD3D11, queue);

    return helperDataUpload.UploadData(textureUploadDescs, textureUploadDescNum, bufferUploadDescs, bufferUploadDescNum);
}

static Result NRI_CALL QueryVideoMemoryInfo(const Device& device, MemoryLocation memoryLocation, VideoMemoryInfo& videoMemoryInfo) {
    uint64_t luid = ((DeviceD3D11&)device).GetDesc().adapterDesc.uid.low;

    return QueryVideoMemoryInfoDXGI(luid, memoryLocation, videoMemoryInfo);
}

Result DeviceD3D11::FillFunctionTable(HelperInterface& table) const {
    table.UploadData = ::UploadData;
    table.QueryVideoMemoryInfo = ::QueryVideoMemoryInfo;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Sparse  ]

static Result NRI_CALL CreateSparseBuffer(Device& device, const BufferDesc& bufferDesc, Buffer*& buffer) {
    BufferDesc desc = bufferDesc;
    desc.usage |= BufferUsageBits::SPARSE;

    return CreateBuffer(device, desc, buffer);
}

static Result NRI_CALL CreateSparseTexture(Device& device, const TextureDesc& textureDesc, Texture*& texture) {
    TextureDesc desc = textureDesc;
    desc.usage |= TextureUsageBits::SPARSE;

    return CreateTexture(device, desc, texture);
}

static void NRI_CALL GetSparseBufferMemoryDesc(const Buffer& buffer, MemoryDesc& memoryDesc) {
    GetBufferMemoryDesc(buffer, MemoryLocation::DEVICE, memoryDesc);
}

static void NRI_CALL GetSparseTextureMemoryDesc(const Texture& texture, MemoryDesc& memoryDesc) {
    GetTextureMemoryDesc(texture, MemoryLocation::DEVICE, memoryDesc);
}

static void NRI_CALL GetTextureSparseDesc(const Texture& texture, TextureSparseDesc& textureSparseDesc) {
    textureSparseDesc = ((TextureD3D11&)texture).GetSparseDesc();
}

static Result NRI_CALL QueueBindSparseMemory(Queue& queue, const BindSparseMemoryDesc& bindSparseMemoryDesc) {
    return ((QueueD3D11&)queue).BindSparseMemory(bindSparseMemoryDesc);
}

Result DeviceD3D11::FillFunctionTable(SparseInterface& table) const {
    if (!m_Desc.tiers.sparseResources)
        return Result::UNSUPPORTED;

    table.CreateSparseBuffer = ::CreateSparseBuffer;
    table.CreateSparseTexture = ::CreateSparseTexture;
    table.GetSparseBufferMemoryDesc = ::GetSparseBufferMemoryDesc;
    table.GetSparseTextureMemoryDesc = ::GetSparseTextureMemoryDesc;
    table.GetTextureSparseDesc = ::GetTextureSparseDesc;
    table.QueueBindSparseMemory = ::QueueBindSparseMemory;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Imgui  ]

#if NRI_ENABLE_IMGUI_EXTENSION

static Result NRI_CALL CreateImgui(Device& device, const ImguiDesc& imguiDesc, Imgui*& imgui) {
    DeviceD3D11& deviceD3D11 = (DeviceD3D11&)device;

    return CreateImplementation(deviceD3D11.GetAllocationCallbacks(), imgui, Allocate<ImguiImpl>(deviceD3D11.GetAllocationCallbacks(), device, deviceD3D11.GetCoreInterface()), imguiDesc);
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

Result DeviceD3D11::FillFunctionTable(ImguiInterface& table) const {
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
    DeviceD3D11& deviceD3D11 = (DeviceD3D11&)device;

    return CreateImplementation(deviceD3D11.GetAllocationCallbacks(), loader, Allocate<LoaderD3D11>(deviceD3D11.GetAllocationCallbacks(), deviceD3D11), loaderDesc);
}

static void NRI_CALL DestroyLoader(Loader* loader) {
    Destroy((LoaderImpl*)loader);
}

static Result NRI_CALL OpenLoaderFile(Device& device, const char* path, LoaderFile*& loaderFile) {
    DeviceD3D11& deviceD3D11 = (DeviceD3D11&)device;

    return CreateImplementation(deviceD3D11.GetAllocationCallbacks(), loaderFile, Allocate<LoaderFileImpl>(deviceD3D11.GetAllocationCallbacks(), device), path);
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

Result DeviceD3D11::FillFunctionTable(LoaderInterface& table) const {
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
#pragma region[  Low latency  ]

static Result NRI_CALL SetLatencySleepMode(SwapChain& swapChain, const LatencySleepMode& latencySleepMode) {
    return ((SwapChainD3D11&)swapChain).SetLatencySleepMode(latencySleepMode);
}

static Result NRI_CALL SetLatencyMarker(SwapChain& swapChain, uint64_t presentId, LatencyMarker latencyMarker) {
    return ((SwapChainD3D11&)swapChain).SetLatencyMarker(presentId, latencyMarker);
}

static Result NRI_CALL LatencySleep(SwapChain& swapChain, uint64_t presentId) {
    return ((SwapChainD3D11&)swapChain).LatencySleep(presentId);
}

static Result NRI_CALL GetLatencyReport(const SwapChain& swapChain, LatencyReport& latencyReport) {
    return ((SwapChainD3D11&)swapChain).GetLatencyReport(latencyReport);
}

Result DeviceD3D11::FillFunctionTable(LowLatencyInterface& table) const {
    if (!m_Desc.features.lowLatency)
        return Result::UNSUPPORTED;

    table.SetLatencySleepMode = ::SetLatencySleepMode;
    table.SetLatencyMarker = ::SetLatencyMarker;
    table.LatencySleep = ::LatencySleep;
    table.GetLatencyReport = ::GetLatencyReport;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Streamer  ]

static Result NRI_CALL CreateStreamer(Device& device, const StreamerDesc& streamerDesc, Streamer*& streamer) {
    DeviceD3D11& deviceD3D11 = (DeviceD3D11&)device;

    return CreateImplementation(deviceD3D11.GetAllocationCallbacks(), streamer, Allocate<StreamerImpl>(deviceD3D11.GetAllocationCallbacks(), device, deviceD3D11.GetCoreInterface()), streamerDesc);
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

Result DeviceD3D11::FillFunctionTable(StreamerInterface& table) const {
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
    return ((DeviceD3D11&)device).CreateImplementation<SwapChainD3D11>(swapChain, swapChainDesc);
}

static void NRI_CALL DestroySwapChain(SwapChain* swapChain) {
    Destroy((SwapChainD3D11*)swapChain);
}

static Texture* const* NRI_CALL GetSwapChainTextures(const SwapChain& swapChain, uint32_t& textureNum) {
    return ((SwapChainD3D11&)swapChain).GetTextures(textureNum);
}

static Result NRI_CALL GetDisplayRefreshInfo(SwapChain& swapChain, DisplayRefreshInfo& info) {
    return ((SwapChainD3D11&)swapChain).GetDisplayRefreshInfo(info);
}

static Result NRI_CALL GetDisplayDesc(SwapChain& swapChain, DisplayDesc& displayDesc) {
    return ((SwapChainD3D11&)swapChain).GetDisplayDesc(displayDesc);
}

static Result NRI_CALL AcquireNextTexture(SwapChain& swapChain, Fence&, uint32_t& textureIndex) {
    return ((SwapChainD3D11&)swapChain).AcquireNextTexture(textureIndex);
}

static Result NRI_CALL WaitForPresent(SwapChain& swapChain, uint64_t presentId) {
    return ((SwapChainD3D11&)swapChain).WaitForPresent(presentId);
}

static Result NRI_CALL QueuePresent(SwapChain& swapChain, Fence&, uint64_t presentId) {
    return ((SwapChainD3D11&)swapChain).Present(presentId);
}

static uint64_t NRI_CALL GetSwapChainNativeObject(const SwapChain* swapChain) {
    return swapChain ? (uint64_t)((const SwapChainD3D11*)swapChain)->GetNativeObject() : 0;
}

static Result NRI_CALL GetPresentTimings(SwapChain&, PresentTiming*, uint32_t& presentTimingNum) {
    presentTimingNum = 0;

    return Result::UNSUPPORTED;
}

Result DeviceD3D11::FillFunctionTable(SwapChainInterface& table) const {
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
    DeviceD3D11& deviceD3D11 = (DeviceD3D11&)device;

    return CreateImplementation(deviceD3D11.GetAllocationCallbacks(), upscaler, Allocate<UpscalerImpl>(deviceD3D11.GetAllocationCallbacks(), device, deviceD3D11.GetCoreInterface()), upscalerDesc);
}

static void NRI_CALL DestroyUpscaler(Upscaler* upscaler) {
    Destroy((UpscalerImpl*)upscaler);
}

static bool NRI_CALL IsUpscalerSupported(const Device& device, UpscalerType upscalerType) {
    DeviceD3D11& deviceD3D11 = (DeviceD3D11&)device;

    return IsUpscalerSupported(deviceD3D11.GetDesc(), upscalerType);
}

static void NRI_CALL GetUpscalerProps(const Upscaler& upscaler, UpscalerProps& upscalerProps) {
    UpscalerImpl& upscalerImpl = (UpscalerImpl&)upscaler;

    return upscalerImpl.GetUpscalerProps(upscalerProps);
}

static void NRI_CALL CmdDispatchUpscale(CommandBuffer& commandBuffer, Upscaler& upscaler, const DispatchUpscaleDesc& dispatchUpscalerDesc) {
    UpscalerImpl& upscalerImpl = (UpscalerImpl&)upscaler;

    upscalerImpl.CmdDispatchUpscale(commandBuffer, dispatchUpscalerDesc);
}

Result DeviceD3D11::FillFunctionTable(UpscalerInterface& table) const {
    table.CreateUpscaler = ::CreateUpscaler;
    table.DestroyUpscaler = ::DestroyUpscaler;
    table.IsUpscalerSupported = ::IsUpscalerSupported;
    table.GetUpscalerProps = ::GetUpscalerProps;
    table.CmdDispatchUpscale = ::CmdDispatchUpscale;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  WrapperD3D11  ]

static Result NRI_CALL CreateCommandBufferD3D11(Device& device, const CommandBufferD3D11Desc& commandBufferD3D11Desc, CommandBuffer*& commandBuffer) {
    DeviceD3D11& deviceD3D11 = (DeviceD3D11&)device;

    return CreateCommandBuffer(deviceD3D11, commandBufferD3D11Desc.d3d11DeviceContext, commandBuffer);
}

static Result NRI_CALL CreateBufferD3D11(Device& device, const BufferD3D11Desc& bufferD3D11Desc, Buffer*& buffer) {
    return ((DeviceD3D11&)device).CreateImplementation<BufferD3D11>(buffer, bufferD3D11Desc);
}

static Result NRI_CALL CreateTextureD3D11(Device& device, const TextureD3D11Desc& textureD3D11Desc, Texture*& texture) {
    return ((DeviceD3D11&)device).CreateImplementation<TextureD3D11>(texture, textureD3D11Desc);
}

static Result NRI_CALL CreateSwapChainD3D11(Device& device, const SwapChainD3D11Desc& swapChainD3D11Desc, SwapChain*& swapChain) {
    return ((DeviceD3D11&)device).CreateImplementation<SwapChainD3D11>(swapChain, swapChainD3D11Desc);
}

Result DeviceD3D11::FillFunctionTable(WrapperD3D11Interface& table) const {
    table.CreateCommandBufferD3D11 = ::CreateCommandBufferD3D11;
    table.CreateTextureD3D11 = ::CreateTextureD3D11;
    table.CreateBufferD3D11 = ::CreateBufferD3D11;
    table.CreateSwapChainD3D11 = ::CreateSwapChainD3D11;

    return Result::SUCCESS;
}

#pragma endregion
