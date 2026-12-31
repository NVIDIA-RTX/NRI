// © 2021 NVIDIA Corporation

#include <algorithm>
#include <cmath>

#include "SharedVal.h"

#if NRI_ENABLE_D3D12_SUPPORT
#    include <d3d12.h>
#endif

#include "AccelerationStructureVal.h"
#include "BufferVal.h"
#include "CommandAllocatorVal.h"
#include "CommandBufferVal.h"
#include "DescriptorHeapVal.h"
#include "DescriptorPoolVal.h"
#include "DescriptorSetVal.h"
#include "DescriptorVal.h"
#include "DeviceVal.h"
#include "FenceVal.h"
#include "MemoryVal.h"
#include "MicromapVal.h"
#include "PipelineCacheVal.h"
#include "PipelineLayoutVal.h"
#include "PipelineVal.h"
#include "QueryPoolVal.h"
#include "QueueVal.h"
#include "SwapChainVal.h"
#include "TextureVal.h"
#include "VideoPictureVal.h"
#include "VideoSessionParametersVal.h"
#include "VideoSessionVal.h"

#include "HelperInterface.h"
#include "ImguiInterface.h"
#include "LoaderInterface.h"
#include "StreamerInterface.h"
#include "UpscalerInterface.h"

#include "LoaderVal.h"

using namespace nri;

static inline bool IsVideoSessionDescValid(const VideoSessionDesc& desc) {
    return (uint8_t)desc.type < (uint8_t)VideoSessionType::MAX_NUM && desc.codec > VideoCodec::NONE && desc.codec < VideoCodec::MAX_NUM && desc.format > Format::UNKNOWN && desc.format < Format::MAX_NUM && desc.width && desc.height && desc.maxReferenceNum != UINT32_MAX
        && (!desc.av1FilmGrain || (desc.codec == VideoCodec::AV1 && desc.type == VideoSessionType::DECODE));
}

static inline bool IsVideoBufferRangeValid(uint64_t bufferSize, uint64_t offset, uint64_t requiredSize) {
    return offset <= bufferSize && requiredSize <= bufferSize - offset;
}

static inline bool IsVideoPictureCompatibleWithSession(Format pictureFormat, uint32_t pictureWidth, uint32_t pictureHeight, const VideoSessionDesc& sessionDesc) {
    if (pictureFormat != sessionDesc.format)
        return false;

    if (sessionDesc.type == VideoSessionType::DECODE)
        return pictureWidth <= sessionDesc.width && pictureHeight <= sessionDesc.height;

    return pictureWidth == sessionDesc.width && pictureHeight == sessionDesc.height;
}

static inline uint8_t GetVideoSessionBitDepth(Format format) {
    return format == Format::NV12_UNORM ? 8 : 10;
}

// "level_idc" (H.264 Table A-1, 10 times the level number), except level 1b which has no native Vulkan level
static inline bool IsVideoH264LevelIdcValid(uint8_t levelIdc) {
    constexpr std::array<uint8_t, 19> levels = {10, 11, 12, 13, 20, 21, 22, 30, 31, 32, 40, 41, 42, 50, 51, 52, 60, 61, 62};

    return std::find(levels.begin(), levels.end(), levelIdc) != levels.end();
}

static inline bool AreVideoH264LevelsValid(const VideoSessionParametersDesc& desc) {
    if (!desc.h264Parameters)
        return true;

    const VideoH264SessionParametersDesc& parameters = *desc.h264Parameters;
    for (uint32_t i = 0; i < parameters.sequenceParameterSetNum; i++) {
        if (!IsVideoH264LevelIdcValid(parameters.sequenceParameterSets[i].levelIdc))
            return false;
    }

    return true;
}

// "general_level_idc" (H.265 Table A.8, 30 times the level number)
static inline bool IsVideoH265LevelIdcValid(uint8_t generalLevelIdc) {
    constexpr std::array<uint8_t, 13> levels = {30, 60, 63, 90, 93, 120, 123, 150, 153, 156, 180, 183, 186};

    return std::find(levels.begin(), levels.end(), generalLevelIdc) != levels.end();
}

static inline bool AreVideoH265LevelsValid(const VideoSessionParametersDesc& desc) {
    if (!desc.h265Parameters)
        return true;

    const VideoH265SessionParametersDesc& parameters = *desc.h265Parameters;
    for (uint32_t i = 0; i < parameters.videoParameterSetNum; i++) {
        if (!IsVideoH265LevelIdcValid(parameters.videoParameterSets[i].profileTierLevel.generalLevelIdc))
            return false;
    }

    for (uint32_t i = 0; i < parameters.sequenceParameterSetNum; i++) {
        if (!IsVideoH265LevelIdcValid(parameters.sequenceParameterSets[i].profileTierLevel.generalLevelIdc))
            return false;
    }

    return true;
}

static inline bool IsVideoSessionParametersDescValid(const VideoSessionDesc& sessionDesc, const VideoCapabilities& capabilities, const VideoSessionParametersDesc& desc) {
    constexpr uint8_t h264HighProfileIdc = 100;
    constexpr uint8_t h265MainProfileIdc = 1;
    constexpr uint8_t h265Main10ProfileIdc = 2;
    constexpr uint8_t av1MainProfile = 0;

    VideoCodec codec = sessionDesc.codec;
    bool hasH264 = desc.h264Parameters != nullptr;
    bool hasH265 = desc.h265Parameters != nullptr;
    bool hasAV1 = desc.av1Parameters != nullptr;

    if ((uint32_t)hasH264 + (uint32_t)hasH265 + (uint32_t)hasAV1 > 1
        || (hasH264 && codec != VideoCodec::H264)
        || (hasH265 && codec != VideoCodec::H265)
        || (hasAV1 && codec != VideoCodec::AV1))
        return false;

    bool canOmitH264Parameters = sessionDesc.type == VideoSessionType::DECODE && capabilities.decodeNativeArgumentsSupported;
    if (codec == VideoCodec::H264 && !hasH264 && !canOmitH264Parameters)
        return false;

    if (hasH264) {
        const VideoH264SessionParametersDesc& parameters = *desc.h264Parameters;

        if (!parameters.sequenceParameterSetNum || !parameters.sequenceParameterSets || !parameters.pictureParameterSetNum || !parameters.pictureParameterSets)
            return false;
        if ((parameters.maxSequenceParameterSetNum && parameters.maxSequenceParameterSetNum < parameters.sequenceParameterSetNum)
            || (parameters.maxPictureParameterSetNum && parameters.maxPictureParameterSetNum < parameters.pictureParameterSetNum))
            return false;

        uint32_t sequenceParameterSetMask = 0;
        for (uint32_t i = 0; i < parameters.sequenceParameterSetNum; i++) {
            const VideoH264SequenceParameterSetDesc& sequence = parameters.sequenceParameterSets[i];
            bool isProgressive = (sequence.flags & VideoH264SequenceParameterSetBits::FRAME_MBS_ONLY) && !(sequence.flags & VideoH264SequenceParameterSetBits::MB_ADAPTIVE_FRAME_FIELD);
            if (sequence.sequenceParameterSetId >= 32
                || (sequenceParameterSetMask & (1u << sequence.sequenceParameterSetId)) != 0
                || sequence.profileIdc != h264HighProfileIdc
                || sequence.chromaFormatIdc != 1
                || sequence.bitDepthLumaMinus8 != 0
                || sequence.bitDepthChromaMinus8 != 0
                || !isProgressive
                || !video::h264::IsFrameCroppingValid(sequence))
                return false;

            sequenceParameterSetMask |= 1u << sequence.sequenceParameterSetId;
        }

        std::array<uint64_t, 4> pictureParameterSetMasks = {};
        for (uint32_t i = 0; i < parameters.pictureParameterSetNum; i++) {
            const VideoH264PictureParameterSetDesc& picture = parameters.pictureParameterSets[i];
            uint64_t pictureParameterSetBit = 1ull << (picture.pictureParameterSetId % 64);
            uint64_t& pictureParameterSetMask = pictureParameterSetMasks[picture.pictureParameterSetId / 64];
            if (picture.sequenceParameterSetId >= 32
                || (sequenceParameterSetMask & (1u << picture.sequenceParameterSetId)) == 0
                || (pictureParameterSetMask & pictureParameterSetBit) != 0)
                return false;

            pictureParameterSetMask |= pictureParameterSetBit;
        }
    }

    if (hasH265) {
        const VideoH265SessionParametersDesc& parameters = *desc.h265Parameters;

        if ((parameters.videoParameterSetNum && !parameters.videoParameterSets)
            || (parameters.sequenceParameterSetNum && !parameters.sequenceParameterSets)
            || (parameters.pictureParameterSetNum && !parameters.pictureParameterSets))
            return false;
        if ((parameters.maxVideoParameterSetNum && parameters.maxVideoParameterSetNum < parameters.videoParameterSetNum)
            || (parameters.maxSequenceParameterSetNum && parameters.maxSequenceParameterSetNum < parameters.sequenceParameterSetNum)
            || (parameters.maxPictureParameterSetNum && parameters.maxPictureParameterSetNum < parameters.pictureParameterSetNum))
            return false;

        uint8_t bitDepthMinus8 = GetVideoSessionBitDepth(sessionDesc.format) - 8;
        uint8_t profileIdc = bitDepthMinus8 ? h265Main10ProfileIdc : h265MainProfileIdc;
        uint16_t videoParameterSetMask = 0;
        for (uint32_t i = 0; i < parameters.videoParameterSetNum; i++) {
            const VideoH265VideoParameterSetDesc& video = parameters.videoParameterSets[i];
            if (video.videoParameterSetId >= 16 || (videoParameterSetMask & (1u << video.videoParameterSetId)) != 0 || video.profileTierLevel.generalProfileIdc != profileIdc)
                return false;

            videoParameterSetMask |= 1u << video.videoParameterSetId;
        }

        std::array<uint8_t, 16> sequenceParameterSetToVpsPlusOne = {};
        for (uint32_t i = 0; i < parameters.sequenceParameterSetNum; i++) {
            const VideoH265SequenceParameterSetDesc& sequence = parameters.sequenceParameterSets[i];

            if (sequence.videoParameterSetId >= 16
                || sequence.sequenceParameterSetId >= 16
                || !(videoParameterSetMask & (1u << sequence.videoParameterSetId))
                || sequenceParameterSetToVpsPlusOne[sequence.sequenceParameterSetId]
                || (sequence.numShortTermRefPicSets && !sequence.shortTermRefPicSets)
                || (sequence.numLongTermRefPicsSps && !sequence.longTermRefPicsSps)
                || sequence.profileTierLevel.generalProfileIdc != profileIdc
                || sequence.chromaFormatIdc != 1
                || sequence.bitDepthLumaMinus8 != bitDepthMinus8
                || sequence.bitDepthChromaMinus8 != bitDepthMinus8)
                return false;

            sequenceParameterSetToVpsPlusOne[sequence.sequenceParameterSetId] = sequence.videoParameterSetId + 1;
        }

        uint64_t pictureParameterSetMask = 0;
        for (uint32_t i = 0; i < parameters.pictureParameterSetNum; i++) {
            const VideoH265PictureParameterSetDesc& picture = parameters.pictureParameterSets[i];
            if (picture.pictureParameterSetId >= 64
                || picture.sequenceParameterSetId >= 16
                || picture.videoParameterSetId >= 16
                || sequenceParameterSetToVpsPlusOne[picture.sequenceParameterSetId] != picture.videoParameterSetId + 1)
                return false;

            uint64_t pictureParameterSetBit = 1ull << picture.pictureParameterSetId;
            if (pictureParameterSetMask & pictureParameterSetBit)
                return false;

            pictureParameterSetMask |= pictureParameterSetBit;
        }
    }

    if (hasAV1) {
        const VideoAV1SequenceDesc& sequence = desc.av1Parameters->sequence;
        if (sequence.seqProfile != av1MainProfile || sequence.bitDepth != GetVideoSessionBitDepth(sessionDesc.format) || sequence.subsamplingX != 1 || sequence.subsamplingY != 1)
            return false;
    }

    return true;
}

static inline bool IsVideoPictureDescValid(const VideoPictureDesc& desc, const TextureDesc& textureDesc) {
    if (!desc.texture || (uint8_t)desc.usage >= (uint8_t)VideoPictureUsage::MAX_NUM || textureDesc.type != TextureType::TEXTURE_2D)
        return false;

    TextureUsageBits requiredUsage = (desc.usage == VideoPictureUsage::DECODE_OUTPUT || desc.usage == VideoPictureUsage::DECODE_REFERENCE) ? TextureUsageBits::VIDEO_DECODE : TextureUsageBits::VIDEO_ENCODE;
    bool requiresOperationUsage = desc.usage == VideoPictureUsage::DECODE_OUTPUT || desc.usage == VideoPictureUsage::ENCODE_INPUT;
    bool isReferenceOnly = (textureDesc.usage & TextureUsageBits::VIDEO_REFERENCE_ONLY) != 0;
    bool isOutputOnly = (textureDesc.usage & TextureUsageBits::VIDEO_OUTPUT_ONLY) != 0;
    uint32_t layerNum = textureDesc.layerNum ? textureDesc.layerNum : 1;

    return (textureDesc.usage & requiredUsage) != 0
        && (!requiresOperationUsage || !isReferenceOnly)
        && (requiresOperationUsage || !isOutputOnly)
        && desc.layer < layerNum
        && (!desc.width || desc.width <= textureDesc.width)
        && (!desc.height || desc.height <= textureDesc.height);
}

static inline bool IsVideoPictureRoleCompatible(VideoPictureUsage usage, bool isOutputOnly, VideoPictureRole role) {
    if ((uint8_t)role >= (uint8_t)VideoPictureRole::MAX_NUM || (isOutputOnly && role == VideoPictureRole::DECODE_OUTPUT_AND_SETUP))
        return false;

    // A decode output picture (coincide mode) is also the DPB picture, as accepted by "CmdDecodeVideo"
    if (usage == VideoPictureUsage::DECODE_OUTPUT && !isOutputOnly && (role == VideoPictureRole::DECODE_REFERENCE || role == VideoPictureRole::DECODE_SETUP))
        return true;

    static constexpr std::array<VideoPictureUsage, (size_t)VideoPictureRole::MAX_NUM> usages = {
        VideoPictureUsage::DECODE_OUTPUT,    // DECODE_OUTPUT
        VideoPictureUsage::DECODE_REFERENCE, // DECODE_REFERENCE
        VideoPictureUsage::DECODE_REFERENCE, // DECODE_SETUP
        VideoPictureUsage::DECODE_OUTPUT,    // DECODE_OUTPUT_AND_SETUP
        VideoPictureUsage::ENCODE_INPUT,     // ENCODE_INPUT
        VideoPictureUsage::ENCODE_REFERENCE, // ENCODE_REFERENCE
        VideoPictureUsage::ENCODE_REFERENCE, // ENCODE_RECONSTRUCTED
    };
    NRI_VALIDATE_ARRAY(usages);

    return usage == usages[(size_t)role];
}

static inline bool HasUniqueVideoReferenceSlots(const VideoReference* references, uint32_t referenceNum) {
    for (uint32_t i = 0; i < referenceNum; i++) {
        for (uint32_t j = i + 1; j < referenceNum; j++) {
            if (references[i].slot == references[j].slot)
                return false;
        }
    }

    return true;
}

// Several AV1 reference names may share one "ref_frame_idx" and DPB slot, so the session capacity bounds distinct slots, not entries
static inline bool IsVideoAV1ReferenceLayoutValid(const VideoAV1ReferenceDesc* references, uint32_t referenceNum, uint32_t maxReferenceNum, uint32_t maxEntryNum) {
    if (referenceNum > maxEntryNum || (referenceNum && !references))
        return false;

    uint32_t slotNum = 0;
    for (uint32_t i = 0; i < referenceNum; i++) {
        if (references[i].slot > maxReferenceNum)
            return false;

        uint32_t j = 0;
        while (j < i && references[j].slot != references[i].slot)
            j++;

        if (j == i)
            slotNum++;
    }

    return slotNum <= maxReferenceNum;
}

static inline bool IsVideoDecodeDpbLayoutValid(const VideoDecodeDesc& desc, uint32_t maxReferenceNum) {
    if (desc.referenceNum > maxReferenceNum
        || (desc.referenceNum && !desc.references)
        || video::GetDecodeSetupSlot(desc) > maxReferenceNum
        || (desc.references && !HasUniqueVideoReferenceSlots(desc.references, desc.referenceNum)))
        return false;

    for (uint32_t i = 0; i < desc.referenceNum; i++) {
        if (desc.references[i].slot > maxReferenceNum)
            return false;
    }

    if (desc.h264PictureDesc) {
        const VideoH264DecodePictureDesc& picture = *desc.h264PictureDesc;

        if ((picture.hasReferenceSlot && picture.referenceSlot > maxReferenceNum) || picture.referenceNum > maxReferenceNum || (picture.referenceNum && !picture.references))
            return false;

        for (uint32_t i = 0; i < picture.referenceNum; i++) {
            if (picture.references[i].slot > maxReferenceNum)
                return false;
        }
    }

    if (desc.h265PictureDesc) {
        const VideoH265DecodePictureDesc& picture = *desc.h265PictureDesc;

        if (picture.referenceNum > maxReferenceNum || (picture.referenceNum && !picture.references))
            return false;

        for (uint32_t i = 0; i < picture.referenceNum; i++) {
            if (picture.references[i].slot > maxReferenceNum)
                return false;
        }
    }

    if (desc.av1PictureDesc && !IsVideoAV1ReferenceLayoutValid(desc.av1PictureDesc->references, desc.av1PictureDesc->referenceNum, maxReferenceNum, video::av1::DECODE_REFERENCE_DESC_MAX_NUM))
        return false;

    return true;
}

static inline bool IsVideoEncodeDpbLayoutValid(const VideoEncodeDesc& desc, uint32_t maxReferenceNum) {
    if (desc.referenceNum > maxReferenceNum
        || (desc.referenceNum && !desc.references)
        || (desc.reconstructedPicture && desc.reconstructedSlot > maxReferenceNum)
        || (desc.references && !HasUniqueVideoReferenceSlots(desc.references, desc.referenceNum)))
        return false;

    for (uint32_t i = 0; i < desc.referenceNum; i++) {
        if (desc.references[i].slot > maxReferenceNum)
            return false;
    }

    if (desc.h264PictureDesc) {
        const VideoH264EncodePictureDesc& picture = *desc.h264PictureDesc;

        if (picture.referenceNum > maxReferenceNum || (picture.referenceNum && !picture.references))
            return false;

        for (uint32_t i = 0; i < picture.referenceNum; i++) {
            if (picture.references[i].slot > maxReferenceNum)
                return false;
        }
    }

    if (desc.h265ReferenceDescs) {
        for (uint32_t i = 0; i < desc.referenceNum; i++) {
            if (desc.h265ReferenceDescs[i].slot > maxReferenceNum)
                return false;
        }
    }

    if (desc.av1PictureDesc && !IsVideoAV1ReferenceLayoutValid(desc.av1PictureDesc->references, desc.av1PictureDesc->referenceNum, maxReferenceNum, video::av1::REFERENCE_FRAME_NUM))
        return false;

    return true;
}

static inline bool HasValidVideoAV1ReferenceKeys(const VideoAV1ReferenceDesc* references, uint32_t referenceNum) {
    uint32_t referenceNameMask = 0;
    for (uint32_t i = 0; i < referenceNum; i++) {
        const VideoAV1ReferenceDesc& reference = references[i];
        if (reference.refFrameIndex >= 8 || (uint8_t)reference.name >= (uint8_t)VideoAV1ReferenceName::MAX_NUM)
            return false;

        for (uint32_t j = 0; j < i; j++) {
            const VideoAV1ReferenceDesc& previous = references[j];
            bool sameRefFrameIndex = reference.refFrameIndex == previous.refFrameIndex;
            bool sameSlot = reference.slot == previous.slot;

            if (!sameRefFrameIndex && !sameSlot)
                continue;

            bool savedOrderHintsMatch = (!reference.savedOrderHints && !previous.savedOrderHints)
                || (reference.savedOrderHints && previous.savedOrderHints && memcmp(reference.savedOrderHints, previous.savedOrderHints, 8) == 0);
            if ((sameRefFrameIndex && !sameSlot)
                || reference.frameType != previous.frameType
                || reference.orderHint != previous.orderHint
                || reference.frameId != previous.frameId
                || !savedOrderHintsMatch)
                return false;
        }

        if (reference.name == VideoAV1ReferenceName::NONE)
            continue;

        uint32_t referenceNameBit = 1u << (uint8_t)reference.name;
        if (referenceNameMask & referenceNameBit)
            return false;

        referenceNameMask |= referenceNameBit;
    }

    return true;
}

#include "AccelerationStructureVal.hpp"
#include "BufferVal.hpp"
#include "CommandAllocatorVal.hpp"
#include "CommandBufferVal.hpp"
#include "ConversionVal.hpp"
#include "DescriptorHeapVal.hpp"
#include "DescriptorPoolVal.hpp"
#include "DescriptorSetVal.hpp"
#include "DescriptorVal.hpp"
#include "DeviceVal.hpp"
#include "FenceVal.hpp"
#include "MemoryVal.hpp"
#include "MicromapVal.hpp"
#include "PipelineCacheVal.hpp"
#include "PipelineLayoutVal.hpp"
#include "PipelineVal.hpp"
#include "QueryPoolVal.hpp"
#include "QueueVal.hpp"
#include "SwapChainVal.hpp"
#include "TextureVal.hpp"
#include "VideoPictureVal.hpp"
#include "VideoSessionParametersVal.hpp"
#include "VideoSessionVal.hpp"

#include "LoaderVal.hpp"

Result CreateDeviceValidation(const DeviceCreationDesc& desc, DeviceBase& impl, DeviceBase*& device) {
    DeviceVal* deviceVal = Allocate<DeviceVal>(desc.allocationCallbacks, desc.callbackInterface, desc.allocationCallbacks, impl);
    device = nullptr;
    if (!deviceVal) {
        impl.Destruct();

        return Result::OUT_OF_MEMORY;
    }

    return CreateImplementation(desc.allocationCallbacks, device, deviceVal);
}

//============================================================================================================================================================================================
#pragma region[  Core  ]

static const DeviceDesc& NRI_CALL GetDeviceDesc(const Device& device) {
    return ((DeviceVal&)device).GetDesc();
}

static const BufferDesc& NRI_CALL GetBufferDesc(const Buffer& buffer) {
    return ((BufferVal&)buffer).GetDesc();
}

static const TextureDesc& NRI_CALL GetTextureDesc(const Texture& texture) {
    return ((TextureVal&)texture).GetDesc();
}

static FormatSupportBits NRI_CALL GetFormatSupport(const Device& device, Format format) {
    return ((DeviceVal&)device).GetFormatSupport(format);
}

static Result NRI_CALL GetQueue(Device& device, QueueType queueType, uint32_t queueIndex, Queue*& queue) {
    return ((DeviceVal&)device).GetQueue(queueType, queueIndex, queue);
}

static Result NRI_CALL CreateCommandAllocator(Queue& queue, CommandAllocator*& commandAllocator) {
    return GetDeviceVal(queue).CreateCommandAllocator(queue, commandAllocator);
}

static Result NRI_CALL CreateCommandBuffer(CommandAllocator& commandAllocator, CommandBuffer*& commandBuffer) {
    return ((CommandAllocatorVal&)commandAllocator).CreateCommandBuffer(commandBuffer);
}

static Result NRI_CALL CreateFence(Device& device, const FenceDesc& fenceDesc, Fence*& fence) {
    return ((DeviceVal&)device).CreateFence(fenceDesc, fence);
}

static Result NRI_CALL CreateDescriptorPool(Device& device, const DescriptorPoolDesc& descriptorPoolDesc, DescriptorPool*& descriptorPool) {
    return ((DeviceVal&)device).CreateDescriptorPool(descriptorPoolDesc, descriptorPool);
}

static Result NRI_CALL CreatePipelineLayout(Device& device, const PipelineLayoutDesc& pipelineLayoutDesc, PipelineLayout*& pipelineLayout) {
    return ((DeviceVal&)device).CreatePipelineLayout(pipelineLayoutDesc, pipelineLayout);
}

static Result NRI_CALL CreateGraphicsPipeline(Device& device, const GraphicsPipelineDesc& graphicsPipelineDesc, Pipeline*& pipeline) {
    return ((DeviceVal&)device).CreatePipeline(graphicsPipelineDesc, pipeline);
}

static Result NRI_CALL CreateComputePipeline(Device& device, const ComputePipelineDesc& computePipelineDesc, Pipeline*& pipeline) {
    return ((DeviceVal&)device).CreatePipeline(computePipelineDesc, pipeline);
}

static Result NRI_CALL CreatePipelineCache(Device& device, const PipelineCacheDesc& pipelineCacheDesc, PipelineCache*& pipelineCache) {
    return ((DeviceVal&)device).CreatePipelineCache(pipelineCacheDesc, pipelineCache);
}

static Result NRI_CALL GetPipelineCacheData(PipelineCache& pipelineCache, void* dst, uint64_t& size) {
    return ((PipelineCacheVal&)pipelineCache).GetData(dst, size);
}

static Result NRI_CALL CreateQueryPool(Device& device, const QueryPoolDesc& queryPoolDesc, QueryPool*& queryPool) {
    return ((DeviceVal&)device).CreateQueryPool(queryPoolDesc, queryPool);
}

static Result NRI_CALL CreateSampler(Device& device, const SamplerDesc& samplerDesc, Descriptor*& sampler) {
    return ((DeviceVal&)device).CreateDescriptor(samplerDesc, sampler);
}

static Result NRI_CALL CreateBufferView(const BufferViewDesc& bufferViewDesc, Descriptor*& bufferView) {
    DeviceVal& device = GetDeviceVal(*bufferViewDesc.buffer);

    return device.CreateDescriptor(bufferViewDesc, bufferView);
}

static Result NRI_CALL CreateTextureView(const TextureViewDesc& textureViewDesc, Descriptor*& textureView) {
    DeviceVal& device = GetDeviceVal(*textureViewDesc.texture);

    return device.CreateDescriptor(textureViewDesc, textureView);
}

static void NRI_CALL DestroyCommandAllocator(CommandAllocator* commandAllocator) {
    if (commandAllocator)
        GetDeviceVal(*commandAllocator).DestroyCommandAllocator(commandAllocator);
}

static void NRI_CALL DestroyCommandBuffer(CommandBuffer* commandBuffer) {
    if (commandBuffer)
        GetDeviceVal(*commandBuffer).DestroyCommandBuffer(commandBuffer);
}

static void NRI_CALL DestroyDescriptorPool(DescriptorPool* descriptorPool) {
    if (descriptorPool)
        GetDeviceVal(*descriptorPool).DestroyDescriptorPool(descriptorPool);
}

static void NRI_CALL DestroyBuffer(Buffer* buffer) {
    if (buffer)
        GetDeviceVal(*buffer).DestroyBuffer(buffer);
}

static void NRI_CALL DestroyTexture(Texture* texture) {
    if (texture)
        GetDeviceVal(*texture).DestroyTexture(texture);
}

static void NRI_CALL DestroyDescriptor(Descriptor* descriptor) {
    if (descriptor)
        GetDeviceVal(*descriptor).DestroyDescriptor(descriptor);
}

static void NRI_CALL DestroyPipelineLayout(PipelineLayout* pipelineLayout) {
    if (pipelineLayout)
        GetDeviceVal(*pipelineLayout).DestroyPipelineLayout(pipelineLayout);
}

static void NRI_CALL DestroyPipeline(Pipeline* pipeline) {
    if (pipeline)
        GetDeviceVal(*pipeline).DestroyPipeline(pipeline);
}

static void NRI_CALL DestroyPipelineCache(PipelineCache* pipelineCache) {
    if (pipelineCache)
        GetDeviceVal(*pipelineCache).DestroyPipelineCache(pipelineCache);
}

static void NRI_CALL DestroyQueryPool(QueryPool* queryPool) {
    if (queryPool)
        GetDeviceVal(*queryPool).DestroyQueryPool(queryPool);
}

static void NRI_CALL DestroyFence(Fence* fence) {
    if (fence)
        GetDeviceVal(*fence).DestroyFence(fence);
}

static Result NRI_CALL AllocateMemory(Device& device, const AllocateMemoryDesc& allocateMemoryDesc, Memory*& memory) {
    return ((DeviceVal&)device).AllocateMemory(allocateMemoryDesc, memory);
}

static void NRI_CALL FreeMemory(Memory* memory) {
    if (memory)
        GetDeviceVal(*memory).FreeMemory(memory);
}

static void NRI_CALL GetBufferMemoryDesc2(const Device& device, const BufferDesc& bufferDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    DeviceVal& deviceVal = (DeviceVal&)device;
    deviceVal.GetCoreInterfaceImpl().GetBufferMemoryDesc2(deviceVal.GetImpl(), bufferDesc, memoryLocation, memoryDesc);
    deviceVal.RegisterMemoryType(memoryDesc.type, memoryLocation);
}

static void NRI_CALL GetTextureMemoryDesc2(const Device& device, const TextureDesc& textureDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    DeviceVal& deviceVal = (DeviceVal&)device;
    deviceVal.GetCoreInterfaceImpl().GetTextureMemoryDesc2(deviceVal.GetImpl(), textureDesc, memoryLocation, memoryDesc);
    deviceVal.RegisterMemoryType(memoryDesc.type, memoryLocation);
}

static Result NRI_CALL CreateCommittedBuffer(Device& device, MemoryLocation memoryLocation, float priority, const BufferDesc& bufferDesc, Buffer*& buffer) {
    return ((DeviceVal&)device).CreateCommittedBuffer(memoryLocation, priority, bufferDesc, buffer);
}

static Result NRI_CALL CreateCommittedTexture(Device& device, MemoryLocation memoryLocation, float priority, const TextureDesc& textureDesc, Texture*& texture) {
    return ((DeviceVal&)device).CreateCommittedTexture(memoryLocation, priority, textureDesc, texture);
}

static Result NRI_CALL CreatePlacedBuffer(Device& device, Memory* memory, uint64_t offset, const BufferDesc& bufferDesc, Buffer*& buffer) {
    return ((DeviceVal&)device).CreatePlacedBuffer(memory, offset, bufferDesc, buffer);
}

static Result NRI_CALL CreatePlacedTexture(Device& device, Memory* memory, uint64_t offset, const TextureDesc& textureDesc, Texture*& texture) {
    return ((DeviceVal&)device).CreatePlacedTexture(memory, offset, textureDesc, texture);
}

static Result NRI_CALL AllocateDescriptorSets(DescriptorPool& descriptorPool, const PipelineLayout& pipelineLayout, uint32_t setIndex, DescriptorSet** descriptorSets, uint32_t instanceNum, uint32_t variableDescriptorNum) {
    return ((DescriptorPoolVal&)descriptorPool).AllocateDescriptorSets(pipelineLayout, setIndex, descriptorSets, instanceNum, variableDescriptorNum);
}

static void NRI_CALL UpdateDescriptorRanges(const UpdateDescriptorRangeDesc* updateDescriptorRangeDescs, uint32_t updateDescriptorRangeDescNum) {
    if (!updateDescriptorRangeDescNum)
        return;

    NRI_CHECK(updateDescriptorRangeDescs && updateDescriptorRangeDescs->descriptorSet, "Invalid argument!");

    DeviceVal& deviceVal = ((DescriptorSetVal*)updateDescriptorRangeDescs->descriptorSet)->GetDevice();
    return deviceVal.UpdateDescriptorRanges(updateDescriptorRangeDescs, updateDescriptorRangeDescNum);
}

static void NRI_CALL CopyDescriptorRanges(const CopyDescriptorRangeDesc* copyDescriptorRangeDescs, uint32_t copyDescriptorRangeDescNum) {
    if (!copyDescriptorRangeDescNum)
        return;

    NRI_CHECK(copyDescriptorRangeDescs && copyDescriptorRangeDescs->dstDescriptorSet, "Invalid argument!");

    DeviceVal& deviceVal = ((DescriptorSetVal*)copyDescriptorRangeDescs->dstDescriptorSet)->GetDevice();
    return deviceVal.CopyDescriptorRanges(copyDescriptorRangeDescs, copyDescriptorRangeDescNum);
}

static void NRI_CALL GetDescriptorSetOffsets(const DescriptorSet& descriptorSet, uint32_t& resourceHeapOffset, uint32_t& samplerHeapOffset) {
    ((DescriptorSetVal&)descriptorSet).GetOffsets(resourceHeapOffset, samplerHeapOffset);
}

static void NRI_CALL ResetDescriptorPool(DescriptorPool& descriptorPool) {
    ((DescriptorPoolVal&)descriptorPool).Reset();
}

static Result NRI_CALL BeginCommandBuffer(CommandBuffer& commandBuffer, const DescriptorPool* descriptorPool) {
    return ((CommandBufferVal&)commandBuffer).Begin(descriptorPool);
}

static void NRI_CALL CmdSetDescriptorPool(CommandBuffer& commandBuffer, const DescriptorPool& descriptorPool) {
    ((CommandBufferVal&)commandBuffer).SetDescriptorPool(descriptorPool);
}

static void NRI_CALL CmdSetPipelineLayout(CommandBuffer& commandBuffer, BindPoint bindPoint, const PipelineLayout& pipelineLayout) {
    ((CommandBufferVal&)commandBuffer).SetPipelineLayout(bindPoint, pipelineLayout);
}

static void NRI_CALL CmdSetDescriptorSet(CommandBuffer& commandBuffer, const SetDescriptorSetDesc& setDescriptorSetDesc) {
    ((CommandBufferVal&)commandBuffer).SetDescriptorSet(setDescriptorSetDesc);
}

static void NRI_CALL CmdSetRootConstants(CommandBuffer& commandBuffer, const SetRootConstantsDesc& setRootConstantsDesc) {
    ((CommandBufferVal&)commandBuffer).SetRootConstants(setRootConstantsDesc);
}

static void NRI_CALL CmdSetRootDescriptor(CommandBuffer& commandBuffer, const SetRootDescriptorDesc& setRootDescriptorDesc) {
    ((CommandBufferVal&)commandBuffer).SetRootDescriptor(setRootDescriptorDesc);
}

static void NRI_CALL CmdSetPipeline(CommandBuffer& commandBuffer, const Pipeline& pipeline) {
    ((CommandBufferVal&)commandBuffer).SetPipeline(pipeline);
}

static void NRI_CALL CmdBarrier(CommandBuffer& commandBuffer, const BarrierDesc& barrierDesc) {
    ((CommandBufferVal&)commandBuffer).Barrier(barrierDesc);
}

static void NRI_CALL CmdSetIndexBuffer(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset, IndexType indexType) {
    ((CommandBufferVal&)commandBuffer).SetIndexBuffer(buffer, offset, indexType);
}

static void NRI_CALL CmdSetVertexBuffers(CommandBuffer& commandBuffer, uint32_t baseSlot, const VertexBufferDesc* vertexBufferDescs, uint32_t vertexBufferNum) {
    ((CommandBufferVal&)commandBuffer).SetVertexBuffers(baseSlot, vertexBufferDescs, vertexBufferNum);
}

static void NRI_CALL CmdSetViewports(CommandBuffer& commandBuffer, const Viewport* viewports, uint32_t viewportNum) {
    ((CommandBufferVal&)commandBuffer).SetViewports(viewports, viewportNum);
}

static void NRI_CALL CmdSetScissors(CommandBuffer& commandBuffer, const Rect* rects, uint32_t rectNum) {
    ((CommandBufferVal&)commandBuffer).SetScissors(rects, rectNum);
}

static void NRI_CALL CmdSetStencilReference(CommandBuffer& commandBuffer, uint8_t frontRef, uint8_t backRef) {
    ((CommandBufferVal&)commandBuffer).SetStencilReference(frontRef, backRef);
}

static void NRI_CALL CmdSetDepthBounds(CommandBuffer& commandBuffer, float boundsMin, float boundsMax) {
    ((CommandBufferVal&)commandBuffer).SetDepthBounds(boundsMin, boundsMax);
}

static void NRI_CALL CmdSetBlendConstants(CommandBuffer& commandBuffer, const Color32f& color) {
    ((CommandBufferVal&)commandBuffer).SetBlendConstants(color);
}

static void NRI_CALL CmdSetSampleLocations(CommandBuffer& commandBuffer, const SampleLocation* locations, Sample_t locationNum, Sample_t sampleNum) {
    ((CommandBufferVal&)commandBuffer).SetSampleLocations(locations, locationNum, sampleNum);
}

static void NRI_CALL CmdSetShadingRate(CommandBuffer& commandBuffer, const ShadingRateDesc& shadingRateDesc) {
    ((CommandBufferVal&)commandBuffer).SetShadingRate(shadingRateDesc);
}

static void NRI_CALL CmdSetDepthBias(CommandBuffer& commandBuffer, const DepthBiasDesc& depthBiasDesc) {
    ((CommandBufferVal&)commandBuffer).SetDepthBias(depthBiasDesc);
}

static void NRI_CALL CmdBeginRendering(CommandBuffer& commandBuffer, const RenderingDesc& renderingDesc) {
    ((CommandBufferVal&)commandBuffer).BeginRendering(renderingDesc);
}

static void NRI_CALL CmdClearAttachments(CommandBuffer& commandBuffer, const ClearAttachmentDesc* clearAttachmentDescs, uint32_t clearAttachmentDescNum, const Rect* rects, uint32_t rectNum) {
    ((CommandBufferVal&)commandBuffer).ClearAttachments(clearAttachmentDescs, clearAttachmentDescNum, rects, rectNum);
}

static void NRI_CALL CmdDraw(CommandBuffer& commandBuffer, const DrawDesc& drawDesc) {
    ((CommandBufferVal&)commandBuffer).Draw(drawDesc);
}

static void NRI_CALL CmdDrawIndexed(CommandBuffer& commandBuffer, const DrawIndexedDesc& drawIndexedDesc) {
    ((CommandBufferVal&)commandBuffer).DrawIndexed(drawIndexedDesc);
}

static void NRI_CALL CmdDrawIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset) {
    ((CommandBufferVal&)commandBuffer).DrawIndirect(buffer, offset, drawNum, stride, countBuffer, countBufferOffset);
}

static void NRI_CALL CmdDrawIndexedIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset) {
    ((CommandBufferVal&)commandBuffer).DrawIndexedIndirect(buffer, offset, drawNum, stride, countBuffer, countBufferOffset);
}

static void NRI_CALL CmdEndRendering(CommandBuffer& commandBuffer) {
    ((CommandBufferVal&)commandBuffer).EndRendering();
}

static void NRI_CALL CmdDispatch(CommandBuffer& commandBuffer, const DispatchDesc& dispatchDesc) {
    ((CommandBufferVal&)commandBuffer).Dispatch(dispatchDesc);
}

static void NRI_CALL CmdDispatchIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset) {
    ((CommandBufferVal&)commandBuffer).DispatchIndirect(buffer, offset);
}

static void NRI_CALL CmdCopyBuffer(CommandBuffer& commandBuffer, Buffer& dstBuffer, uint64_t dstOffset, const Buffer& srcBuffer, uint64_t srcOffset, uint64_t size) {
    ((CommandBufferVal&)commandBuffer).CopyBuffer(dstBuffer, dstOffset, srcBuffer, srcOffset, size);
}

static void NRI_CALL CmdCopyTexture(CommandBuffer& commandBuffer, Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion) {
    ((CommandBufferVal&)commandBuffer).CopyTexture(dstTexture, dstRegion, srcTexture, srcRegion);
}

static void NRI_CALL CmdUploadBufferToTexture(CommandBuffer& commandBuffer, Texture& dstTexture, const TextureRegionDesc& dstRegion, const Buffer& srcBuffer, const TextureDataLayoutDesc& srcDataLayout) {
    ((CommandBufferVal&)commandBuffer).UploadBufferToTexture(dstTexture, dstRegion, srcBuffer, srcDataLayout);
}

static void NRI_CALL CmdReadbackTextureToBuffer(CommandBuffer& commandBuffer, Buffer& dstBuffer, const TextureDataLayoutDesc& dstDataLayout, const Texture& srcTexture, const TextureRegionDesc& srcRegion) {
    ((CommandBufferVal&)commandBuffer).ReadbackTextureToBuffer(dstBuffer, dstDataLayout, srcTexture, srcRegion);
}

static void NRI_CALL CmdZeroBuffer(CommandBuffer& commandBuffer, Buffer& buffer, uint64_t offset, uint64_t size) {
    ((CommandBufferVal&)commandBuffer).ZeroBuffer(buffer, offset, size);
}

static void NRI_CALL CmdResolveTexture(CommandBuffer& commandBuffer, Texture& dstTexture, const TextureRegionDesc* dstRegion, const Texture& srcTexture, const TextureRegionDesc* srcRegion, ResolveOp resolveOp) {
    ((CommandBufferVal&)commandBuffer).ResolveTexture(dstTexture, dstRegion, srcTexture, srcRegion, resolveOp);
}

static void NRI_CALL CmdClearStorage(CommandBuffer& commandBuffer, const ClearStorageDesc& clearStorageDesc) {
    ((CommandBufferVal&)commandBuffer).ClearStorage(clearStorageDesc);
}

static void NRI_CALL CmdResetQueries(CommandBuffer& commandBuffer, QueryPool& queryPool, uint32_t offset, uint32_t num) {
    ((CommandBufferVal&)commandBuffer).ResetQueries(queryPool, offset, num);
}

static void NRI_CALL CmdBeginQuery(CommandBuffer& commandBuffer, QueryPool& queryPool, uint32_t offset) {
    ((CommandBufferVal&)commandBuffer).BeginQuery(queryPool, offset);
}

static void NRI_CALL CmdEndQuery(CommandBuffer& commandBuffer, QueryPool& queryPool, uint32_t offset) {
    ((CommandBufferVal&)commandBuffer).EndQuery(queryPool, offset);
}

static void NRI_CALL CmdCopyQueries(CommandBuffer& commandBuffer, const QueryPool& queryPool, uint32_t offset, uint32_t num, Buffer& dstBuffer, uint64_t dstOffset) {
    ((CommandBufferVal&)commandBuffer).CopyQueries(queryPool, offset, num, dstBuffer, dstOffset);
}

static void NRI_CALL CmdBeginAnnotation(CommandBuffer& commandBuffer, const char* name, uint32_t bgra) {
    ((CommandBufferVal&)commandBuffer).BeginAnnotation(name, bgra);
}

static void NRI_CALL CmdEndAnnotation(CommandBuffer& commandBuffer) {
    ((CommandBufferVal&)commandBuffer).EndAnnotation();
}

static void NRI_CALL CmdAnnotation(CommandBuffer& commandBuffer, const char* name, uint32_t bgra) {
    ((CommandBufferVal&)commandBuffer).Annotation(name, bgra);
}

static Result NRI_CALL EndCommandBuffer(CommandBuffer& commandBuffer) {
    return ((CommandBufferVal&)commandBuffer).End();
}

static void NRI_CALL QueueBeginAnnotation(Queue& queue, const char* name, uint32_t bgra) {
    ((QueueVal&)queue).BeginAnnotation(name, bgra);
}

static void NRI_CALL QueueEndAnnotation(Queue& queue) {
    ((QueueVal&)queue).EndAnnotation();
}

static void NRI_CALL QueueAnnotation(Queue& queue, const char* name, uint32_t bgra) {
    ((QueueVal&)queue).Annotation(name, bgra);
}

static void NRI_CALL ResetQueries(QueryPool& queryPool, uint32_t offset, uint32_t num) {
    ((QueryPoolVal&)queryPool).ResetQueries(offset, num);
}

static uint32_t NRI_CALL GetQuerySize(const QueryPool& queryPool) {
    return ((QueryPoolVal&)queryPool).GetQuerySize();
}

static void NRI_CALL GetCalibratedTimestamps(Queue& queue, uint64_t& timestampGPU, uint64_t& timestampCPU) {
    ((QueueVal&)queue).GetCalibratedTimestamps(timestampGPU, timestampCPU);
}

static Result NRI_CALL QueueSubmit(Queue& queue, const QueueSubmitDesc& queueSubmitDesc) {
    return ((QueueVal&)queue).Submit(queueSubmitDesc);
}

static Result NRI_CALL QueueWaitIdle(Queue* queue) {
    if (!queue)
        return Result::SUCCESS;

    return ((QueueVal*)queue)->WaitIdle();
}

static Result NRI_CALL DeviceWaitIdle(Device* device) {
    if (!device)
        return Result::SUCCESS;

    return ((DeviceVal*)device)->WaitIdle();
}

static void NRI_CALL Wait(Fence& fence, uint64_t value) {
    ((FenceVal&)fence).Wait(value);
}

static uint64_t NRI_CALL GetFenceValue(Fence& fence) {
    return ((FenceVal&)fence).GetFenceValue();
}

static void NRI_CALL ResetCommandAllocator(CommandAllocator& commandAllocator) {
    ((CommandAllocatorVal&)commandAllocator).Reset();
}

static void* NRI_CALL MapBuffer(Buffer& buffer, uint64_t offset, uint64_t size) {
    return ((BufferVal&)buffer).Map(offset, size);
}

static void NRI_CALL UnmapBuffer(Buffer& buffer) {
    ((BufferVal&)buffer).Unmap();
}

static bool ValidateHostTextureCopyDesc(DeviceVal& device, uint32_t i, const TextureVal& texture, const TextureRegionDesc& region, uint32_t rowPitch, uint32_t slicePitch, const char* name) {
    const TextureDesc& textureDesc = texture.GetDesc();
    const FormatProps& formatProps = GetFormatProps(textureDesc.format);

    NRI_RETURN_ON_FAILURE(&device, texture.IsBoundToMemory(), false, "'%s[%u].texture' is not bound to memory", name, i);
    NRI_RETURN_ON_FAILURE(&device, textureDesc.usage & TextureUsageBits::HOST_TRANSFER, false, "'%s[%u].texture' was not created with 'TextureUsageBits::HOST_TRANSFER'", name, i);
    NRI_RETURN_ON_FAILURE(&device, device.GetFormatSupport(textureDesc.format) & FormatSupportBits::HOST_COPY, false, "'%s[%u].texture' format does not support 'FormatSupportBits::HOST_COPY'", name, i);
    NRI_RETURN_ON_FAILURE(&device, textureDesc.sampleNum == 1, false, "'%s[%u].texture' is multisampled", name, i);
    NRI_RETURN_ON_FAILURE(&device, !formatProps.isDepth && !formatProps.isStencil, false, "'%s[%u].texture' must have a color format", name, i);
    NRI_RETURN_ON_FAILURE(&device, region.planes == PlaneBits::ALL || region.planes == PlaneBits::COLOR, false, "'%s[%u].region.planes' must be 'ALL' or 'COLOR'", name, i);
    NRI_RETURN_ON_FAILURE(&device, region.mipOffset < textureDesc.mipNum, false, "'%s[%u].region.mipOffset' is out of bounds", name, i);
    NRI_RETURN_ON_FAILURE(&device, region.layerOffset < textureDesc.layerNum, false, "'%s[%u].region.layerOffset' is out of bounds", name, i);

    uint32_t mipWidth = std::max((uint32_t)textureDesc.width >> region.mipOffset, 1u);
    uint32_t mipHeight = std::max((uint32_t)textureDesc.height >> region.mipOffset, 1u);
    uint32_t mipDepth = std::max((uint32_t)textureDesc.depth >> region.mipOffset, 1u);
    uint32_t width = region.width == WHOLE_SIZE ? mipWidth : region.width;
    uint32_t height = region.height == WHOLE_SIZE ? mipHeight : region.height;
    uint32_t depth = region.depth == WHOLE_SIZE ? mipDepth : region.depth;

    NRI_RETURN_ON_FAILURE(&device, width && height && depth, false, "'%s[%u].region' has a zero extent", name, i);
    NRI_RETURN_ON_FAILURE(&device, (uint32_t)region.x + width <= mipWidth, false, "'%s[%u].region' exceeds the mip width", name, i);
    NRI_RETURN_ON_FAILURE(&device, (uint32_t)region.y + height <= mipHeight, false, "'%s[%u].region' exceeds the mip height", name, i);
    NRI_RETURN_ON_FAILURE(&device, (uint32_t)region.z + depth <= mipDepth, false, "'%s[%u].region' exceeds the mip depth", name, i);

    if (formatProps.isCompressed) {
        NRI_RETURN_ON_FAILURE(&device, region.x % formatProps.blockWidth == 0, false, "'%s[%u].region.x' is not block aligned", name, i);
        NRI_RETURN_ON_FAILURE(&device, region.y % formatProps.blockHeight == 0, false, "'%s[%u].region.y' is not block aligned", name, i);
        NRI_RETURN_ON_FAILURE(&device, width % formatProps.blockWidth == 0 || (uint32_t)region.x + width == mipWidth, false, "'%s[%u].region.width' is not block aligned and does not reach the mip edge", name, i);
        NRI_RETURN_ON_FAILURE(&device, height % formatProps.blockHeight == 0 || (uint32_t)region.y + height == mipHeight, false, "'%s[%u].region.height' is not block aligned and does not reach the mip edge", name, i);
    }

    uint32_t rowNum = (height + formatProps.blockHeight - 1) / formatProps.blockHeight;
    uint32_t rowSize = ((width + formatProps.blockWidth - 1) / formatProps.blockWidth) * formatProps.stride;
    uint32_t effectiveRowPitch = rowPitch ? rowPitch : rowSize;
    uint64_t tightSlicePitch = uint64_t(effectiveRowPitch) * rowNum;
    uint64_t effectiveSlicePitch = slicePitch ? slicePitch : tightSlicePitch;

    NRI_RETURN_ON_FAILURE(&device, effectiveRowPitch >= rowSize, false, "'%s[%u].rowPitch' is too small", name, i);
    NRI_RETURN_ON_FAILURE(&device, effectiveRowPitch % formatProps.stride == 0, false, "'%s[%u].rowPitch' is not texel-block aligned", name, i);
    NRI_RETURN_ON_FAILURE(&device, tightSlicePitch <= uint32_t(-1), false, "'%s[%u]' requires a slice pitch greater than 4 GiB", name, i);
    NRI_RETURN_ON_FAILURE(&device, effectiveSlicePitch >= tightSlicePitch, false, "'%s[%u].slicePitch' is too small", name, i);
    NRI_RETURN_ON_FAILURE(&device, effectiveSlicePitch % effectiveRowPitch == 0, false, "'%s[%u].slicePitch' is not row aligned", name, i);

    return true;
}

static Result NRI_CALL UploadHostMemoryToTexture(Queue& queue, const UploadHostMemoryToTextureDesc* copyDescs, uint32_t copyDescNum) {
    QueueVal& queueVal = (QueueVal&)queue;
    DeviceVal& deviceVal = queueVal.GetDevice();

    NRI_RETURN_ON_FAILURE(&deviceVal, !copyDescNum || copyDescs, Result::INVALID_ARGUMENT, "'copyDescs' is NULL");

    Scratch<UploadHostMemoryToTextureDesc> copyDescsImpl = NRI_ALLOCATE_SCRATCH(deviceVal, UploadHostMemoryToTextureDesc, copyDescNum);
    for (uint32_t i = 0; i < copyDescNum; i++) {
        const UploadHostMemoryToTextureDesc& copyDesc = copyDescs[i];
        NRI_RETURN_ON_FAILURE(&deviceVal, copyDesc.srcData, Result::INVALID_ARGUMENT, "'copyDescs[%u].srcData' is NULL", i);
        NRI_RETURN_ON_FAILURE(&deviceVal, copyDesc.dstTexture, Result::INVALID_ARGUMENT, "'copyDescs[%u].dstTexture' is NULL", i);

        const TextureVal& texture = *(TextureVal*)copyDesc.dstTexture;
        if (!ValidateHostTextureCopyDesc(deviceVal, i, texture, copyDesc.dstRegion, copyDesc.srcRowPitch, copyDesc.srcSlicePitch, "copyDescs"))
            return Result::INVALID_ARGUMENT;

        copyDescsImpl[i] = copyDesc;
        copyDescsImpl[i].dstTexture = texture.GetImpl();
    }

    return deviceVal.GetCoreInterfaceImpl().UploadHostMemoryToTexture(*queueVal.GetImpl(), copyDescsImpl, copyDescNum);
}

static Result NRI_CALL ReadbackTextureToHostMemory(Queue& queue, const ReadbackTextureToHostMemoryDesc* copyDescs, uint32_t copyDescNum) {
    QueueVal& queueVal = (QueueVal&)queue;
    DeviceVal& deviceVal = queueVal.GetDevice();

    NRI_RETURN_ON_FAILURE(&deviceVal, !copyDescNum || copyDescs, Result::INVALID_ARGUMENT, "'copyDescs' is NULL");

    Scratch<ReadbackTextureToHostMemoryDesc> copyDescsImpl = NRI_ALLOCATE_SCRATCH(deviceVal, ReadbackTextureToHostMemoryDesc, copyDescNum);
    for (uint32_t i = 0; i < copyDescNum; i++) {
        const ReadbackTextureToHostMemoryDesc& copyDesc = copyDescs[i];
        NRI_RETURN_ON_FAILURE(&deviceVal, copyDesc.srcTexture, Result::INVALID_ARGUMENT, "'copyDescs[%u].srcTexture' is NULL", i);
        NRI_RETURN_ON_FAILURE(&deviceVal, copyDesc.dstData, Result::INVALID_ARGUMENT, "'copyDescs[%u].dstData' is NULL", i);

        const TextureVal& texture = *(TextureVal*)copyDesc.srcTexture;
        if (!ValidateHostTextureCopyDesc(deviceVal, i, texture, copyDesc.srcRegion, copyDesc.dstRowPitch, copyDesc.dstSlicePitch, "copyDescs"))
            return Result::INVALID_ARGUMENT;

        copyDescsImpl[i] = copyDesc;
        copyDescsImpl[i].srcTexture = texture.GetImpl();
    }

    return deviceVal.GetCoreInterfaceImpl().ReadbackTextureToHostMemory(*queueVal.GetImpl(), copyDescsImpl, copyDescNum);
}

static uint64_t NRI_CALL GetBufferDeviceAddress(const Buffer& buffer) {
    return ((BufferVal&)buffer).GetDeviceAddress();
}

static void NRI_CALL SetDebugName(Object* object, const char* name) {
    if (object) {
        NRI_CHECK(((uint64_t*)object)[1] == NRI_OBJECT_SIGNATURE, "Invalid NRI object!");
        ((DebugNameBaseVal*)object)->SetDebugName(name);
    }
}

static void* NRI_CALL GetDeviceNativeObject(const Device* device) {
    if (!device)
        return nullptr;

    return ((DeviceVal*)device)->GetNativeObject();
}

static void* NRI_CALL GetQueueNativeObject(const Queue* queue) {
    if (!queue)
        return nullptr;

    return ((QueueVal*)queue)->GetNativeObject();
}

static void* NRI_CALL GetCommandBufferNativeObject(const CommandBuffer* commandBuffer) {
    if (!commandBuffer)
        return nullptr;

    return ((CommandBufferVal*)commandBuffer)->GetNativeObject();
}

static uint64_t NRI_CALL GetBufferNativeObject(const Buffer* buffer) {
    if (!buffer)
        return 0;

    return ((BufferVal*)buffer)->GetNativeObject();
}

static uint64_t NRI_CALL GetTextureNativeObject(const Texture* texture) {
    if (!texture)
        return 0;

    return ((TextureVal*)texture)->GetNativeObject();
}

static uint64_t NRI_CALL GetDescriptorNativeObject(const Descriptor* descriptor) {
    if (!descriptor)
        return 0;

    return ((DescriptorVal*)descriptor)->GetNativeObject();
}

static Result NRI_CALL GetBufferSharedHandle(const Buffer& buffer, SharedHandle& sharedHandle) {
    const BufferVal& bufferVal = (const BufferVal&)buffer;
    sharedHandle = {};

    NRI_RETURN_ON_FAILURE(&bufferVal.GetDevice(), bufferVal.GetDesc().shared, Result::INVALID_ARGUMENT, "'shared' is false");

    return bufferVal.GetDevice().GetCoreInterfaceImpl().GetBufferSharedHandle(*bufferVal.GetImpl(), sharedHandle);
}

static Result NRI_CALL GetTextureSharedHandle(const Texture& texture, SharedHandle& sharedHandle) {
    const TextureVal& textureVal = (const TextureVal&)texture;
    sharedHandle = {};

    NRI_RETURN_ON_FAILURE(&textureVal.GetDevice(), textureVal.GetDesc().shared, Result::INVALID_ARGUMENT, "'shared' is false");

    return textureVal.GetDevice().GetCoreInterfaceImpl().GetTextureSharedHandle(*textureVal.GetImpl(), sharedHandle);
}

static Result NRI_CALL GetFenceSharedHandle(const Fence& fence, SharedHandle& sharedHandle) {
    const FenceVal& fenceVal = (const FenceVal&)fence;
    sharedHandle = {};

    NRI_RETURN_ON_FAILURE(&fenceVal.GetDevice(), fenceVal.IsShared(), Result::INVALID_ARGUMENT, "'shared' is false");

    return fenceVal.GetDevice().GetCoreInterfaceImpl().GetFenceSharedHandle(*fenceVal.GetImpl(), sharedHandle);
}

Result DeviceVal::FillFunctionTable(CoreInterface& table) const {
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
#pragma region[  DescriptorHeap  ]

static Result NRI_CALL CreateDescriptorHeap(Device& device, const DescriptorHeapDesc& descriptorHeapDesc, DescriptorHeap*& descriptorHeap) {
    DeviceVal& deviceVal = (DeviceVal&)device;
    const DeviceDesc& deviceDesc = deviceVal.GetDesc();

    NRI_RETURN_ON_FAILURE(&deviceVal, deviceDesc.features.descriptorHeap, Result::UNSUPPORTED, "'features.descriptorHeap' is false");
    NRI_RETURN_ON_FAILURE(&deviceVal, descriptorHeapDesc.resourceDescriptorNum || descriptorHeapDesc.samplerDescriptorNum, Result::INVALID_ARGUMENT, "both descriptor capacities are 0");
    NRI_RETURN_ON_FAILURE(&deviceVal, descriptorHeapDesc.resourceDescriptorNum <= deviceDesc.descriptorHeap.resourceMaxNum, Result::INVALID_ARGUMENT, "'resourceDescriptorNum' exceeds 'descriptorHeap.resourceMaxNum'");
    NRI_RETURN_ON_FAILURE(&deviceVal, descriptorHeapDesc.samplerDescriptorNum <= deviceDesc.descriptorHeap.samplerMaxNum, Result::INVALID_ARGUMENT, "'samplerDescriptorNum' exceeds 'descriptorHeap.samplerMaxNum'");

    descriptorHeap = nullptr;
    DescriptorHeap* descriptorHeapImpl = nullptr;
    Result result = deviceVal.GetDescriptorHeapInterfaceImpl().CreateDescriptorHeap(deviceVal.GetImpl(), descriptorHeapDesc, descriptorHeapImpl);
    if (result != Result::SUCCESS)
        return result;

    return deviceVal.WrapImplementation<DescriptorHeapVal>(descriptorHeap, descriptorHeapImpl, deviceVal.GetDescriptorHeapInterfaceImpl().DestroyDescriptorHeap, descriptorHeapDesc);
}

static void NRI_CALL DestroyDescriptorHeap(DescriptorHeap* descriptorHeap) {
    if (!descriptorHeap)
        return;

    DescriptorHeapVal& descriptorHeapVal = *(DescriptorHeapVal*)descriptorHeap;
    descriptorHeapVal.GetDevice().GetDescriptorHeapInterfaceImpl().DestroyDescriptorHeap(descriptorHeapVal.GetImpl());
    Destroy(&descriptorHeapVal);
}

static Result NRI_CALL WriteResourceDescriptors(DescriptorHeap& descriptorHeap, const WriteResourceDescriptorsDesc* writeDescs, uint32_t writeDescNum) {
    return ((DescriptorHeapVal&)descriptorHeap).WriteResourceDescriptors(writeDescs, writeDescNum);
}

static Result NRI_CALL WriteSamplerDescriptors(DescriptorHeap& descriptorHeap, const WriteSamplerDescriptorsDesc* writeDescs, uint32_t writeDescNum) {
    return ((DescriptorHeapVal&)descriptorHeap).WriteSamplerDescriptors(writeDescs, writeDescNum);
}

static void NRI_CALL CmdSetDescriptorHeap(CommandBuffer& commandBuffer, const DescriptorHeap& descriptorHeap) {
    CommandBufferVal& commandBufferVal = (CommandBufferVal&)commandBuffer;
    const DescriptorHeapVal& descriptorHeapVal = (const DescriptorHeapVal&)descriptorHeap;

    commandBufferVal.SetDescriptorHeap(*descriptorHeapVal.GetImpl());
}

Result DeviceVal::FillFunctionTable(DescriptorHeapInterface& table) const {
    if (!m_IsExtSupported.descriptorHeap)
        return Result::UNSUPPORTED;

    table.CreateDescriptorHeap = ::CreateDescriptorHeap;
    table.DestroyDescriptorHeap = ::DestroyDescriptorHeap;
    table.WriteResourceDescriptors = ::WriteResourceDescriptors;
    table.WriteSamplerDescriptors = ::WriteSamplerDescriptors;
    table.CmdSetDescriptorHeap = ::CmdSetDescriptorHeap;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Legacy  ]

static Result NRI_CALL CreateBuffer(Device& device, const BufferDesc& bufferDesc, Buffer*& buffer) {
    NRI_RETURN_ON_FAILURE((DeviceVal*)&device, !(bufferDesc.usage & BufferUsageBits::SPARSE), Result::INVALID_ARGUMENT, "'SPARSE' resources must be created with 'CreateSparseBuffer'");

    return ((DeviceVal&)device).CreateBuffer(bufferDesc, buffer);
}

static Result NRI_CALL CreateTexture(Device& device, const TextureDesc& textureDesc, Texture*& texture) {
    NRI_RETURN_ON_FAILURE((DeviceVal*)&device, !(textureDesc.usage & TextureUsageBits::SPARSE), Result::INVALID_ARGUMENT, "'SPARSE' resources must be created with 'CreateSparseTexture'");

    return ((DeviceVal&)device).CreateTexture(textureDesc, texture);
}

static Result NRI_CALL CreateAccelerationStructure(Device& device, const AccelerationStructureDesc& accelerationStructureDesc, AccelerationStructure*& accelerationStructure) {
    return ((DeviceVal&)device).CreateAccelerationStructure(accelerationStructureDesc, accelerationStructure);
}

static Result NRI_CALL CreateMicromap(Device& device, const MicromapDesc& micromapDesc, Micromap*& micromap) {
    return ((DeviceVal&)device).CreateMicromap(micromapDesc, micromap);
}

static void NRI_CALL GetBufferMemoryDesc(const Buffer& buffer, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    const BufferVal& bufferVal = (BufferVal&)buffer;
    DeviceVal& deviceVal = bufferVal.GetDevice();

    deviceVal.GetLegacyInterfaceImpl().GetBufferMemoryDesc(*bufferVal.GetImpl(), memoryLocation, memoryDesc);
    deviceVal.RegisterMemoryType(memoryDesc.type, memoryLocation);
}

static void NRI_CALL GetTextureMemoryDesc(const Texture& texture, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    const TextureVal& bufferVal = (TextureVal&)texture;
    DeviceVal& deviceVal = bufferVal.GetDevice();

    deviceVal.GetLegacyInterfaceImpl().GetTextureMemoryDesc(*bufferVal.GetImpl(), memoryLocation, memoryDesc);
    deviceVal.RegisterMemoryType(memoryDesc.type, memoryLocation);
}

static void NRI_CALL GetAccelerationStructureMemoryDesc(const AccelerationStructure& accelerationStructure, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    const AccelerationStructureVal& accelerationStructureVal = (AccelerationStructureVal&)accelerationStructure;
    DeviceVal& deviceVal = (DeviceVal&)accelerationStructureVal.GetDevice();

    deviceVal.GetLegacyInterfaceImpl().GetAccelerationStructureMemoryDesc(*accelerationStructureVal.GetImpl(), memoryLocation, memoryDesc);
    deviceVal.RegisterMemoryType(memoryDesc.type, memoryLocation);
}

static void NRI_CALL GetMicromapMemoryDesc(const Micromap& micromap, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    const MicromapVal& micromapVal = (MicromapVal&)micromap;
    DeviceVal& deviceVal = (DeviceVal&)micromapVal.GetDevice();

    deviceVal.GetLegacyInterfaceImpl().GetMicromapMemoryDesc(*micromapVal.GetImpl(), memoryLocation, memoryDesc);
    deviceVal.RegisterMemoryType(memoryDesc.type, memoryLocation);
}

static Result NRI_CALL BindBufferMemory(const BindBufferMemoryDesc* bindBufferMemoryDescs, uint32_t bindBufferMemoryDescNum) {
    if (!bindBufferMemoryDescNum)
        return Result::SUCCESS;

    if (!bindBufferMemoryDescs)
        return Result::INVALID_ARGUMENT;

    DeviceVal& deviceVal = ((BufferVal*)bindBufferMemoryDescs->buffer)->GetDevice();
    return deviceVal.BindBufferMemory(bindBufferMemoryDescs, bindBufferMemoryDescNum);
}

static Result NRI_CALL BindTextureMemory(const BindTextureMemoryDesc* bindTextureMemoryDescs, uint32_t bindTextureMemoryDescNum) {
    if (!bindTextureMemoryDescNum)
        return Result::SUCCESS;

    if (!bindTextureMemoryDescs)
        return Result::INVALID_ARGUMENT;

    DeviceVal& deviceVal = ((TextureVal*)bindTextureMemoryDescs->texture)->GetDevice();
    return deviceVal.BindTextureMemory(bindTextureMemoryDescs, bindTextureMemoryDescNum);
}

static Result NRI_CALL BindAccelerationStructureMemory(const BindAccelerationStructureMemoryDesc* bindAccelerationStructureMemoryDescs, uint32_t bindAccelerationStructureMemoryDescNum) {
    if (!bindAccelerationStructureMemoryDescNum)
        return Result::SUCCESS;

    if (!bindAccelerationStructureMemoryDescs)
        return Result::INVALID_ARGUMENT;

    DeviceVal& deviceVal = ((AccelerationStructureVal*)bindAccelerationStructureMemoryDescs->accelerationStructure)->GetDevice();
    return deviceVal.BindAccelerationStructureMemory(bindAccelerationStructureMemoryDescs, bindAccelerationStructureMemoryDescNum);
}

static Result NRI_CALL BindMicromapMemory(const BindMicromapMemoryDesc* bindMicromapMemoryDescs, uint32_t bindMicromapMemoryDescNum) {
    if (!bindMicromapMemoryDescNum)
        return Result::SUCCESS;

    if (!bindMicromapMemoryDescs)
        return Result::INVALID_ARGUMENT;

    DeviceVal& deviceVal = ((MicromapVal*)bindMicromapMemoryDescs->micromap)->GetDevice();
    return deviceVal.BindMicromapMemory(bindMicromapMemoryDescs, bindMicromapMemoryDescNum);
}

static inline bool ValidateResourceGroupDesc(DeviceVal& deviceVal, const ResourceGroupDesc& resourceGroupDesc) {
    NRI_RETURN_ON_FAILURE(&deviceVal, resourceGroupDesc.memoryLocation < MemoryLocation::MAX_NUM, false, "'memoryLocation' is invalid");
    NRI_RETURN_ON_FAILURE(&deviceVal, resourceGroupDesc.bufferNum == 0 || resourceGroupDesc.buffers != nullptr, false, "'buffers' is NULL");
    NRI_RETURN_ON_FAILURE(&deviceVal, resourceGroupDesc.textureNum == 0 || resourceGroupDesc.textures != nullptr, false, "'textures' is NULL");

    NRI_RETURN_ON_FAILURE(&deviceVal, resourceGroupDesc.accelerationStructureNum == 0 || resourceGroupDesc.accelerationStructures != nullptr, false, "'accelerationStructures' is NULL");
    NRI_RETURN_ON_FAILURE(&deviceVal, resourceGroupDesc.micromapNum == 0 || resourceGroupDesc.micromaps != nullptr, false, "'micromaps' is NULL");
    NRI_RETURN_ON_FAILURE(&deviceVal, resourceGroupDesc.accelerationStructureNum == 0 || deviceVal.GetDesc().tiers.rayTracing >= 1, false, "'accelerationStructures' requires 'tiers.rayTracing >= 1'");
    NRI_RETURN_ON_FAILURE(&deviceVal, resourceGroupDesc.micromapNum == 0 || deviceVal.GetDesc().tiers.rayTracing >= 3, false, "'micromaps' requires 'tiers.rayTracing >= 3'");

    for (uint32_t i = 0; i < resourceGroupDesc.bufferNum; i++) {
        NRI_RETURN_ON_FAILURE(&deviceVal, resourceGroupDesc.buffers[i] != nullptr, false, "'buffers[%u]' is NULL", i);
        NRI_RETURN_ON_FAILURE(&deviceVal, !(((BufferVal*)resourceGroupDesc.buffers[i])->GetDesc().usage & BufferUsageBits::SPARSE), false, "'buffers[%u]' is sparse (see 'QueueBindSparseMemory')", i);
    }

    for (uint32_t i = 0; i < resourceGroupDesc.textureNum; i++) {
        NRI_RETURN_ON_FAILURE(&deviceVal, resourceGroupDesc.textures[i] != nullptr, false, "'textures[%u]' is NULL", i);
        NRI_RETURN_ON_FAILURE(&deviceVal, !(((TextureVal*)resourceGroupDesc.textures[i])->GetDesc().usage & TextureUsageBits::SPARSE), false, "'textures[%u]' is sparse (see 'QueueBindSparseMemory')", i);
    }

    for (uint32_t i = 0; i < resourceGroupDesc.accelerationStructureNum; i++) {
        NRI_RETURN_ON_FAILURE(&deviceVal, resourceGroupDesc.accelerationStructures[i] != nullptr, false, "'accelerationStructures[%u]' is NULL", i);
        NRI_RETURN_ON_FAILURE(&deviceVal, !((AccelerationStructureVal*)resourceGroupDesc.accelerationStructures[i])->IsBoundToMemory(), false, "'accelerationStructures[%u]' is already bound to memory", i);
    }

    for (uint32_t i = 0; i < resourceGroupDesc.micromapNum; i++) {
        NRI_RETURN_ON_FAILURE(&deviceVal, resourceGroupDesc.micromaps[i] != nullptr, false, "'micromaps[%u]' is NULL", i);
        NRI_RETURN_ON_FAILURE(&deviceVal, !((MicromapVal*)resourceGroupDesc.micromaps[i])->IsBoundToMemory(), false, "'micromaps[%u]' is already bound to memory", i);
    }

    return true;
}

static uint32_t NRI_CALL CalculateAllocationNumber(const Device& device, const ResourceGroupDesc& resourceGroupDesc) {
    DeviceVal& deviceVal = (DeviceVal&)device;

    if (!ValidateResourceGroupDesc(deviceVal, resourceGroupDesc))
        return 0;

    HelperDeviceMemoryAllocator allocator(deviceVal.GetCoreInterface(), (Device&)device);

    return allocator.CalculateAllocationNumber(resourceGroupDesc);
}

static Result NRI_CALL AllocateAndBindMemory(Device& device, const ResourceGroupDesc& resourceGroupDesc, Memory** allocations) {
    DeviceVal& deviceVal = (DeviceVal&)device;

    NRI_RETURN_ON_FAILURE(&deviceVal, allocations != nullptr, Result::INVALID_ARGUMENT, "'allocations' is NULL");

    if (!ValidateResourceGroupDesc(deviceVal, resourceGroupDesc))
        return Result::INVALID_ARGUMENT;

    HelperDeviceMemoryAllocator allocator(deviceVal.GetCoreInterface(), device);

    return allocator.AllocateAndBindMemory(resourceGroupDesc, allocations);
}

Result DeviceVal::FillFunctionTable(LegacyInterface& table) const {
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

static inline bool ValidateTextureUploadPlane(DeviceVal& device, const TextureDesc& textureDesc, PlaneBits planes) {
    const DeviceDesc& deviceDesc = device.GetDesc();
    const FormatProps& formatProps = GetFormatProps(textureDesc.format);
    bool isPlanar = textureDesc.format == Format::NV12_UNORM || textureDesc.format == Format::P010_UNORM || textureDesc.format == Format::P016_UNORM;
    bool isDepthStencil = formatProps.isDepth && formatProps.isStencil;
    NRI_RETURN_ON_FAILURE(&device, !isPlanar || planes == PlaneBits::PLANE_0 || planes == PlaneBits::PLANE_1, false, "multi-planar uploads require one plane");
    NRI_RETURN_ON_FAILURE(&device, !isDepthStencil || planes == PlaneBits::DEPTH || planes == PlaneBits::STENCIL, false, "combined depth/stencil uploads require one aspect");

    bool isUnsupportedD3D11 = isPlanar || isDepthStencil || (textureDesc.usage & TextureUsageBits::DEPTH_STENCIL_ATTACHMENT);
    NRI_RETURN_ON_FAILURE(&device, deviceDesc.graphicsAPI != GraphicsAPI::D3D11 || !isUnsupportedD3D11, false, "D3D11 doesn't support uploads to individual planes or depth-stencil attachments");
    bool isDepthAspect = formatProps.isDepth && planes != PlaneBits::STENCIL;
    NRI_RETURN_ON_FAILURE(&device, deviceDesc.graphicsAPI != GraphicsAPI::WGPU || !isDepthAspect || textureDesc.format == Format::D16_UNORM, false, "WGPU depth uploads require 'D16_UNORM'");

    return true;
}

static bool ValidateTextureUploadDesc(DeviceVal& device, uint32_t i, const TextureUploadDesc& textureUploadDesc) {
    NRI_RETURN_ON_FAILURE(&device, textureUploadDesc.texture != nullptr, false, "'textureUploadDescs[%u].texture' is NULL", i);

    const TextureVal& textureVal = *(TextureVal*)textureUploadDesc.texture;
    const TextureDesc& textureDesc = textureVal.GetDesc();

    NRI_RETURN_ON_FAILURE(&device, textureVal.IsBoundToMemory(), false, "'textureUploadDescs[%u].texture' is not bound to memory", i);
    NRI_RETURN_ON_FAILURE(&device, textureUploadDesc.after.layout < Layout::MAX_NUM, false, "'textureUploadDescs[%u].after.layout' is invalid", i);

    if (!textureUploadDesc.subresources)
        return true;

    if (!ValidateTextureUploadPlane(device, textureDesc, textureUploadDesc.planes))
        return false;

    const DeviceDesc& deviceDesc = device.GetDesc();
    uint32_t rowAlignment = GetTextureUploadRowAlignment(deviceDesc, textureDesc.format, textureUploadDesc.planes);
    uint32_t offsetAlignment = GetTextureUploadOffsetAlignment(deviceDesc, textureDesc.format, textureUploadDesc.planes);
    uint32_t subresourceNum = (uint32_t)textureDesc.layerNum * (uint32_t)textureDesc.mipNum;
    for (uint32_t j = 0; j < subresourceNum; j++) {
        const TextureSubresourceUploadDesc& subresource = textureUploadDesc.subresources[j];

        NRI_RETURN_ON_FAILURE(&device, subresource.slices != nullptr, false, "'textureUploadDescs[%u].subresources[%u].slices' is NULL", i, j);
        NRI_RETURN_ON_FAILURE(&device, subresource.sliceNum != 0, false, "'textureUploadDescs[%u].subresources[%u].sliceNum' is 0", i, j);
        NRI_RETURN_ON_FAILURE(&device, subresource.rowPitch != 0, false, "'textureUploadDescs[%u].subresources[%u].rowPitch' is 0", i, j);
        NRI_RETURN_ON_FAILURE(&device, subresource.slicePitch != 0, false, "'textureUploadDescs[%u].subresources[%u].slicePitch' is 0", i, j);

        uint64_t alignedRowPitch = AlignAny(uint64_t(subresource.rowPitch), rowAlignment);
        uint64_t alignedSlicePitch = AlignAny((subresource.slicePitch / subresource.rowPitch) * alignedRowPitch, offsetAlignment);
        NRI_RETURN_ON_FAILURE(&device, alignedRowPitch <= UINT32_MAX && alignedSlicePitch <= UINT32_MAX, false, "'textureUploadDescs[%u].subresources[%u]' staging pitches exceed UINT32_MAX", i, j);
    }

    return true;
}

static bool ValidateBufferUploadDesc(DeviceVal& device, uint32_t i, const BufferUploadDesc& bufferUploadDesc) {
    NRI_RETURN_ON_FAILURE(&device, bufferUploadDesc.buffer != nullptr, false, "'bufferUploadDescs[%u].buffer' is NULL", i);

    const BufferVal& bufferVal = *(BufferVal*)bufferUploadDesc.buffer;

    NRI_RETURN_ON_FAILURE(&device, bufferVal.IsBoundToMemory(), false, "'bufferUploadDescs[%u].buffer' is not bound to memory", i);

    return true;
}

static Result NRI_CALL UploadData(Queue& queue, const TextureUploadDesc* textureUploadDescs, uint32_t textureUploadDescNum, const BufferUploadDesc* bufferUploadDescs, uint32_t bufferUploadDescNum) {
    QueueVal& queueVal = (QueueVal&)queue;
    DeviceVal& deviceVal = queueVal.GetDevice();

    NRI_RETURN_ON_FAILURE(&deviceVal, textureUploadDescNum == 0 || textureUploadDescs != nullptr, Result::INVALID_ARGUMENT, "'textureUploadDescs' is NULL");
    NRI_RETURN_ON_FAILURE(&deviceVal, bufferUploadDescNum == 0 || bufferUploadDescs != nullptr, Result::INVALID_ARGUMENT, "'bufferUploadDescs' is NULL");

    for (uint32_t i = 0; i < textureUploadDescNum; i++) {
        if (!ValidateTextureUploadDesc(deviceVal, i, textureUploadDescs[i]))
            return Result::INVALID_ARGUMENT;
    }

    for (uint32_t i = 0; i < bufferUploadDescNum; i++) {
        if (!ValidateBufferUploadDesc(deviceVal, i, bufferUploadDescs[i]))
            return Result::INVALID_ARGUMENT;
    }

    HelperDataUpload helperDataUpload(deviceVal.GetCoreInterface(), (Device&)deviceVal, queue);

    return helperDataUpload.UploadData(textureUploadDescs, textureUploadDescNum, bufferUploadDescs, bufferUploadDescNum);
}

static Result NRI_CALL QueryVideoMemoryInfo(const Device& device, MemoryLocation memoryLocation, VideoMemoryInfo& videoMemoryInfo) {
    DeviceVal& deviceVal = (DeviceVal&)device;

    return deviceVal.GetHelperInterfaceImpl().QueryVideoMemoryInfo(deviceVal.GetImpl(), memoryLocation, videoMemoryInfo);
}

Result DeviceVal::FillFunctionTable(HelperInterface& table) const {
    table.UploadData = ::UploadData;
    table.QueryVideoMemoryInfo = ::QueryVideoMemoryInfo;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Imgui  ]

#if NRI_ENABLE_IMGUI_EXTENSION

static inline bool ValidateCopyImguiDataDesc(DeviceVal& deviceVal, const CopyImguiDataDesc& copyImguiDataDesc) {
    NRI_RETURN_ON_FAILURE(&deviceVal, !copyImguiDataDesc.drawListNum || copyImguiDataDesc.drawLists, false, "'drawLists' is NULL");
    NRI_RETURN_ON_FAILURE(&deviceVal, !copyImguiDataDesc.textureNum || copyImguiDataDesc.textures, false, "'textures' is NULL");

    for (uint32_t i = 0; i < copyImguiDataDesc.drawListNum; i++)
        NRI_RETURN_ON_FAILURE(&deviceVal, copyImguiDataDesc.drawLists[i], false, "'drawLists[%u]' is NULL", i);

    for (uint32_t i = 0; i < copyImguiDataDesc.textureNum; i++)
        NRI_RETURN_ON_FAILURE(&deviceVal, copyImguiDataDesc.textures[i], false, "'textures[%u]' is NULL", i);

    return true;
}

static inline bool ValidateDrawImguiDesc(DeviceVal& deviceVal, const DrawImguiDesc& drawImguiDesc) {
    NRI_RETURN_ON_FAILURE(&deviceVal, drawImguiDesc.displaySize.w && drawImguiDesc.displaySize.h, false, "'displaySize' is invalid");
    NRI_RETURN_ON_FAILURE(&deviceVal, drawImguiDesc.hdrScale >= 0.0f, false, "'hdrScale' is negative or NaN");
    NRI_RETURN_ON_FAILURE(&deviceVal, drawImguiDesc.attachmentFormat > Format::UNKNOWN && drawImguiDesc.attachmentFormat < Format::MAX_NUM, false, "'attachmentFormat' is invalid");

    return true;
}

struct ImguiVal final : public ObjectVal {
    inline ImguiImpl* GetImpl() const {
        return (ImguiImpl*)m_Impl;
    }

    inline ImguiVal(DeviceVal& device, ImguiImpl* impl)
        : ObjectVal(device, impl) {
    }
};

static Result NRI_CALL CreateImgui(Device& device, const ImguiDesc& imguiDesc, Imgui*& imgui) {
    DeviceVal& deviceVal = (DeviceVal&)device;

    imgui = nullptr;
    ImguiImpl* impl = nullptr;
    Result result = CreateImplementation(deviceVal.GetAllocationCallbacks(), impl, Allocate<ImguiImpl>(deviceVal.GetAllocationCallbacks(), device, deviceVal.GetCoreInterface()), imguiDesc);
    if (result != Result::SUCCESS)
        return result;

    return deviceVal.WrapImplementation<ImguiVal>(imgui, impl, [](ImguiImpl* object) { Destroy(object); });
}

static void NRI_CALL DestroyImgui(Imgui* imgui) {
    if (!imgui)
        return;

    ImguiVal* imguiVal = (ImguiVal*)imgui;
    ImguiImpl* imguiImpl = imguiVal->GetImpl();

    Destroy(imguiImpl);
    Destroy(imguiVal);
}

static void NRI_CALL CmdCopyImguiData(CommandBuffer& commandBuffer, Streamer& streamer, Imgui& imgui, const CopyImguiDataDesc& copyImguiDataDesc, ImguiRenderData& imguiRenderData) {
    imguiRenderData = {};

    DeviceVal& deviceVal = GetDeviceVal(imgui);
    ImguiVal& imguiVal = (ImguiVal&)imgui;
    ImguiImpl* imguiImpl = imguiVal.GetImpl();

    if (!ValidateCopyImguiDataDesc(deviceVal, copyImguiDataDesc))
        return;

    imguiImpl->CmdCopyData(commandBuffer, streamer, copyImguiDataDesc, imguiRenderData);
    imguiRenderData.imgui = &imgui;
}

static void NRI_CALL CmdDrawImgui(CommandBuffer& commandBuffer, const ImguiRenderData& imguiRenderData, const DrawImguiDesc& drawImguiDesc) {
    DeviceVal& deviceVal = GetDeviceVal(commandBuffer);

    NRI_RETURN_ON_FAILURE(&deviceVal, imguiRenderData.imgui, ReturnVoid(), "'imguiRenderData.imgui' is NULL");

    ImguiVal& imguiVal = (ImguiVal&)*imguiRenderData.imgui;
    NRI_RETURN_ON_FAILURE(&deviceVal, !imguiRenderData.drawCmdNum || imguiRenderData.drawCommands, ReturnVoid(), "'imguiRenderData.drawCommands' is NULL");
    NRI_RETURN_ON_FAILURE(&deviceVal, !imguiRenderData.drawCmdNum || imguiRenderData.vertices.buffer, ReturnVoid(), "'imguiRenderData.vertices.buffer' is NULL");

    if (imguiRenderData.vertices.buffer) {
        BufferVal& bufferVal = (BufferVal&)*imguiRenderData.vertices.buffer;
        const BufferDesc& bufferDesc = bufferVal.GetDesc();
        NRI_RETURN_ON_FAILURE(&deviceVal, imguiRenderData.vertices.offset <= imguiRenderData.indexBufferOffset, ReturnVoid(), "'imguiRenderData.vertices.offset' is invalid");
        NRI_RETURN_ON_FAILURE(&deviceVal, imguiRenderData.indexBufferOffset <= bufferDesc.size, ReturnVoid(), "'imguiRenderData.indexBufferOffset' is out of bounds");
    }

    if (imguiRenderData.drawCmdNum && !ValidateDrawImguiDesc(deviceVal, drawImguiDesc))
        return;

    ImguiImpl* imguiImpl = imguiVal.GetImpl();

    return imguiImpl->CmdDraw(commandBuffer, imguiRenderData, drawImguiDesc);
}

Result DeviceVal::FillFunctionTable(ImguiInterface& table) const {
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
    DeviceVal& deviceVal = (DeviceVal&)device;
    const LoaderInterface& iLoaderImpl = deviceVal.GetLoaderInterfaceImpl();

    loader = nullptr;

    bool isQueueNeeded = deviceVal.GetDesc().graphicsAPI != GraphicsAPI::D3D12;
    NRI_RETURN_ON_FAILURE(&deviceVal, !isQueueNeeded || loaderDesc.queue, Result::INVALID_ARGUMENT, "'queue' is NULL");
    NRI_RETURN_ON_FAILURE(&deviceVal, !loaderDesc.queue || ((QueueVal*)loaderDesc.queue)->GetType() == QueueType::GRAPHICS || ((QueueVal*)loaderDesc.queue)->GetType() == QueueType::COMPUTE, Result::INVALID_ARGUMENT, "'queue' must be 'GRAPHICS' or 'COMPUTE'");
    NRI_RETURN_ON_FAILURE(&deviceVal, loaderDesc.source < LoaderSource::MAX_NUM, Result::INVALID_ARGUMENT, "'source' is invalid");
    NRI_RETURN_ON_FAILURE(&deviceVal, loaderDesc.priority < LoaderPriority::MAX_NUM, Result::INVALID_ARGUMENT, "'priority' is invalid");
    NRI_RETURN_ON_FAILURE(&deviceVal, loaderDesc.decompression < LoaderDecompression::MAX_NUM, Result::INVALID_ARGUMENT, "'decompression' is invalid");
    NRI_RETURN_ON_FAILURE(&deviceVal, loaderDesc.queuedRequestMaxNum >= 1 && loaderDesc.queuedRequestMaxNum <= LOADER_REQUEST_MAX_NUM, Result::INVALID_ARGUMENT, "'queuedRequestMaxNum=%u' must be in range [1; %u]", loaderDesc.queuedRequestMaxNum, LOADER_REQUEST_MAX_NUM);

    auto loaderDescImpl = loaderDesc;
    loaderDescImpl.queue = NRI_GET_IMPL(Queue, loaderDesc.queue);

    Loader* loaderImpl = nullptr;
    Result result = iLoaderImpl.CreateLoader(deviceVal.GetImpl(), loaderDescImpl, loaderImpl);
    if (result != Result::SUCCESS)
        return result;

    return deviceVal.WrapImplementation<LoaderVal>(loader, loaderImpl, iLoaderImpl.DestroyLoader, loaderDesc);
}

static void NRI_CALL DestroyLoader(Loader* loader) {
    if (!loader)
        return;

    LoaderVal* loaderVal = (LoaderVal*)loader;
    loaderVal->GetDevice().GetLoaderInterfaceImpl().DestroyLoader(loaderVal->GetImpl());

    Destroy(loaderVal);
}

static Result NRI_CALL OpenLoaderFile(Device& device, const char* path, LoaderFile*& loaderFile) {
    DeviceVal& deviceVal = (DeviceVal&)device;
    const LoaderInterface& iLoaderImpl = deviceVal.GetLoaderInterfaceImpl();

    loaderFile = nullptr;

    NRI_RETURN_ON_FAILURE(&deviceVal, path, Result::INVALID_ARGUMENT, "'path' is NULL");

    LoaderFile* loaderFileImpl = nullptr;
    Result result = iLoaderImpl.OpenLoaderFile(deviceVal.GetImpl(), path, loaderFileImpl);
    if (result != Result::SUCCESS)
        return result;

    return deviceVal.WrapImplementation<LoaderFileVal>(loaderFile, loaderFileImpl, iLoaderImpl.CloseLoaderFile);
}

static void NRI_CALL CloseLoaderFile(LoaderFile* loaderFile) {
    if (!loaderFile)
        return;

    LoaderFileVal* loaderFileVal = (LoaderFileVal*)loaderFile;
    loaderFileVal->GetDevice().GetLoaderInterfaceImpl().CloseLoaderFile(loaderFileVal->GetImpl());

    Destroy(loaderFileVal);
}

static uint64_t NRI_CALL GetLoaderFileSize(const LoaderFile& loaderFile) {
    return ((LoaderFileVal&)loaderFile).GetSize();
}

static void NRI_CALL GetLoaderProps(const Loader& loader, LoaderProps& loaderProps) {
    ((LoaderVal&)loader).GetProps(loaderProps);
}

static LoaderDecompressionPath NRI_CALL GetLoaderDecompressionPath(const Loader& loader, LoaderCompression compression, LoaderDestination dstType, const TextureDesc* textureDesc) {
    return ((LoaderVal&)loader).GetDecompressionPath(compression, dstType, textureDesc);
}

static Result NRI_CALL SubmitLoaderBatch(Loader& loader, const LoaderBatchDesc& loaderBatchDesc, LoaderBatch& loaderBatch) {
    return ((LoaderVal&)loader).SubmitBatch(loaderBatchDesc, loaderBatch);
}

static Result NRI_CALL UpdateLoader(Loader& loader) {
    return ((LoaderVal&)loader).Update();
}

static bool NRI_CALL DecompressLoaderRequest(Loader& loader) {
    return ((LoaderVal&)loader).DecompressRequest();
}

static Result NRI_CALL GetLoaderBatchResult(Loader& loader, LoaderBatch loaderBatch) {
    return ((LoaderVal&)loader).GetBatchResult(loaderBatch);
}

static void NRI_CALL GetLoaderBatchProps(Loader& loader, LoaderBatch loaderBatch, LoaderBatchProps& loaderBatchProps) {
    ((LoaderVal&)loader).GetBatchProps(loaderBatch, loaderBatchProps);
}

static void NRI_CALL CancelLoaderRequests(Loader& loader, uint64_t mask, uint64_t value) {
    ((LoaderVal&)loader).Cancel(mask, value);
}

Result DeviceVal::FillFunctionTable(LoaderInterface& table) const {
    if (!m_IsExtSupported.loader)
        return Result::UNSUPPORTED;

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
    return ((SwapChainVal&)swapChain).SetLatencySleepMode(latencySleepMode);
}

static Result NRI_CALL SetLatencyMarker(SwapChain& swapChain, uint64_t presentId, LatencyMarker latencyMarker) {
    return ((SwapChainVal&)swapChain).SetLatencyMarker(presentId, latencyMarker);
}

static Result NRI_CALL LatencySleep(SwapChain& swapChain, uint64_t presentId) {
    return ((SwapChainVal&)swapChain).LatencySleep(presentId);
}

static Result NRI_CALL GetLatencyReport(const SwapChain& swapChain, LatencyReport& latencyReport) {
    return ((SwapChainVal&)swapChain).GetLatencyReport(latencyReport);
}

Result DeviceVal::FillFunctionTable(LowLatencyInterface& table) const {
    if (!m_IsExtSupported.lowLatency)
        return Result::UNSUPPORTED;

    table.SetLatencySleepMode = ::SetLatencySleepMode;
    table.SetLatencyMarker = ::SetLatencyMarker;
    table.LatencySleep = ::LatencySleep;
    table.GetLatencyReport = ::GetLatencyReport;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  MeshShader  ]

static void NRI_CALL CmdDrawMeshTasks(CommandBuffer& commandBuffer, const DrawMeshTasksDesc& drawMeshTasksDesc) {
    ((CommandBufferVal&)commandBuffer).DrawMeshTasks(drawMeshTasksDesc);
}

static void NRI_CALL CmdDrawMeshTasksIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset, uint32_t drawNum, uint32_t stride, const Buffer* countBuffer, uint64_t countBufferOffset) {
    ((CommandBufferVal&)commandBuffer).DrawMeshTasksIndirect(buffer, offset, drawNum, stride, countBuffer, countBufferOffset);
}

Result DeviceVal::FillFunctionTable(MeshShaderInterface& table) const {
    if (!m_IsExtSupported.meshShader)
        return Result::UNSUPPORTED;

    table.CmdDrawMeshTasks = ::CmdDrawMeshTasks;
    table.CmdDrawMeshTasksIndirect = ::CmdDrawMeshTasksIndirect;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Sparse  ]

static Result NRI_CALL CreateSparseBuffer(Device& device, const BufferDesc& bufferDesc, Buffer*& buffer) {
    BufferDesc desc = bufferDesc;
    desc.usage |= BufferUsageBits::SPARSE;

    return ((DeviceVal&)device).CreateBuffer(desc, buffer);
}

static Result NRI_CALL CreateSparseTexture(Device& device, const TextureDesc& textureDesc, Texture*& texture) {
    TextureDesc desc = textureDesc;
    desc.usage |= TextureUsageBits::SPARSE;

    return ((DeviceVal&)device).CreateTexture(desc, texture);
}

static void NRI_CALL GetSparseBufferMemoryDesc(const Buffer& buffer, MemoryDesc& memoryDesc) {
    const BufferVal& bufferVal = (BufferVal&)buffer;
    DeviceVal& deviceVal = bufferVal.GetDevice();

    memoryDesc = {};
    NRI_RETURN_ON_FAILURE(&deviceVal, bufferVal.GetDesc().usage & BufferUsageBits::SPARSE, ReturnVoid(), "'buffer' is not 'SPARSE'");

    deviceVal.GetSparseInterfaceImpl().GetSparseBufferMemoryDesc(*bufferVal.GetImpl(), memoryDesc);
    deviceVal.RegisterMemoryType(memoryDesc.type, MemoryLocation::DEVICE);
}

static void NRI_CALL GetSparseTextureMemoryDesc(const Texture& texture, MemoryDesc& memoryDesc) {
    const TextureVal& textureVal = (TextureVal&)texture;
    DeviceVal& deviceVal = textureVal.GetDevice();

    memoryDesc = {};
    NRI_RETURN_ON_FAILURE(&deviceVal, textureVal.GetDesc().usage & TextureUsageBits::SPARSE, ReturnVoid(), "'texture' is not 'SPARSE'");

    deviceVal.GetSparseInterfaceImpl().GetSparseTextureMemoryDesc(*textureVal.GetImpl(), memoryDesc);
    deviceVal.RegisterMemoryType(memoryDesc.type, MemoryLocation::DEVICE);
}

static void NRI_CALL GetTextureSparseDesc(const Texture& texture, TextureSparseDesc& textureSparseDesc) {
    const TextureVal& textureVal = (TextureVal&)texture;

    textureSparseDesc = {};
    NRI_RETURN_ON_FAILURE(&textureVal.GetDevice(), textureVal.GetDesc().usage & TextureUsageBits::SPARSE, ReturnVoid(), "'texture' is not 'SPARSE'");

    textureVal.GetSparseInterfaceImpl().GetTextureSparseDesc(*textureVal.GetImpl(), textureSparseDesc);
}

static Result NRI_CALL QueueBindSparseMemory(Queue& queue, const BindSparseMemoryDesc& bindSparseMemoryDesc) {
    return ((QueueVal&)queue).BindSparseMemory(bindSparseMemoryDesc);
}

Result DeviceVal::FillFunctionTable(SparseInterface& table) const {
    if (!m_IsExtSupported.sparse)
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
#pragma region[  RayTracing  ]

static Result NRI_CALL CreateRayTracingPipeline(Device& device, const RayTracingPipelineDesc& pipelineDesc, Pipeline*& pipeline) {
    return ((DeviceVal&)device).CreatePipeline(pipelineDesc, pipeline);
}

static Result NRI_CALL CreateAccelerationStructureDescriptor(const AccelerationStructure& accelerationStructure, Descriptor*& descriptor) {
    return ((AccelerationStructureVal&)accelerationStructure).CreateDescriptor(descriptor);
}

static uint64_t NRI_CALL GetAccelerationStructureHandle(const AccelerationStructure& accelerationStructure) {
    return ((AccelerationStructureVal&)accelerationStructure).GetHandle();
}

static uint64_t NRI_CALL GetAccelerationStructureUpdateScratchBufferSize(const AccelerationStructure& accelerationStructure) {
    return ((AccelerationStructureVal&)accelerationStructure).GetUpdateScratchBufferSize();
}

static uint64_t NRI_CALL GetAccelerationStructureBuildScratchBufferSize(const AccelerationStructure& accelerationStructure) {
    return ((AccelerationStructureVal&)accelerationStructure).GetBuildScratchBufferSize();
}

static uint64_t NRI_CALL GetMicromapBuildScratchBufferSize(const Micromap& micromap) {
    return ((MicromapVal&)micromap).GetBuildScratchBufferSize();
}

static Buffer* NRI_CALL GetAccelerationStructureBuffer(const AccelerationStructure& accelerationStructure) {
    return ((AccelerationStructureVal&)accelerationStructure).GetBuffer();
}

static Buffer* NRI_CALL GetMicromapBuffer(const Micromap& micromap) {
    return ((MicromapVal&)micromap).GetBuffer();
}

static void NRI_CALL DestroyAccelerationStructure(AccelerationStructure* accelerationStructure) {
    if (accelerationStructure)
        GetDeviceVal(*accelerationStructure).DestroyAccelerationStructure(accelerationStructure);
}

static void NRI_CALL DestroyMicromap(Micromap* micromap) {
    if (micromap)
        GetDeviceVal(*micromap).DestroyMicromap(micromap);
}

static void NRI_CALL GetAccelerationStructureMemoryDesc2(const Device& device, const AccelerationStructureDesc& accelerationStructureDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    DeviceVal& deviceVal = (DeviceVal&)device;

    // Allocate scratch
    uint32_t geometryNum = 0;
    uint32_t micromapNum = 0;

    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL) {
        geometryNum = accelerationStructureDesc.geometryOrInstanceNum;

        NRI_RETURN_ON_FAILURE(&deviceVal, geometryNum == 0 || accelerationStructureDesc.geometries, ReturnVoid(), "'geometries' is NULL");

        for (uint32_t i = 0; i < geometryNum; i++) {
            const BottomLevelGeometryDesc& geometryDesc = accelerationStructureDesc.geometries[i];
            NRI_RETURN_ON_FAILURE(&deviceVal, geometryDesc.type < BottomLevelGeometryType::MAX_NUM, ReturnVoid(), "'geometries[%u].type' is invalid", i);
            if (geometryDesc.type == BottomLevelGeometryType::TRIANGLES) {
                NRI_RETURN_ON_FAILURE(&deviceVal, geometryDesc.triangles.vertexFormat < Format::MAX_NUM, ReturnVoid(), "'geometries[%u].triangles.vertexFormat' is invalid", i);
                NRI_RETURN_ON_FAILURE(&deviceVal, geometryDesc.triangles.indexType < IndexType::MAX_NUM, ReturnVoid(), "'geometries[%u].triangles.indexType' is invalid", i);
                if (geometryDesc.triangles.micromap)
                    NRI_RETURN_ON_FAILURE(&deviceVal, geometryDesc.triangles.micromap->indexType < IndexType::MAX_NUM, ReturnVoid(), "'geometries[%u].triangles.micromap->indexType' is invalid", i);
            }

            if (geometryDesc.type == BottomLevelGeometryType::TRIANGLES && geometryDesc.triangles.micromap)
                micromapNum++;
        }
    }

    Scratch<BottomLevelGeometryDesc> geometriesImplScratch = NRI_ALLOCATE_SCRATCH(deviceVal, BottomLevelGeometryDesc, geometryNum);
    Scratch<BottomLevelTrianglesMicromapDesc> micromapsImplScratch = NRI_ALLOCATE_SCRATCH(deviceVal, BottomLevelTrianglesMicromapDesc, micromapNum);
    BottomLevelGeometryDesc* geometriesImpl = geometriesImplScratch;
    BottomLevelTrianglesMicromapDesc* micromapsImpl = micromapsImplScratch;

    // Convert
    auto accelerationStructureDescImpl = accelerationStructureDesc;

    if (accelerationStructureDesc.type == AccelerationStructureType::BOTTOM_LEVEL) {
        accelerationStructureDescImpl.geometries = geometriesImplScratch;
        ConvertBottomLevelGeometries(accelerationStructureDesc.geometries, geometryNum, geometriesImpl, micromapsImpl);
    }

    // Call
    deviceVal.GetRayTracingInterfaceImpl().GetAccelerationStructureMemoryDesc2(deviceVal.GetImpl(), accelerationStructureDescImpl, memoryLocation, memoryDesc);
    deviceVal.RegisterMemoryType(memoryDesc.type, memoryLocation);
}

static void NRI_CALL GetMicromapMemoryDesc2(const Device& device, const MicromapDesc& micromapDesc, MemoryLocation memoryLocation, MemoryDesc& memoryDesc) {
    DeviceVal& deviceVal = (DeviceVal&)device;

    deviceVal.GetRayTracingInterfaceImpl().GetMicromapMemoryDesc2(deviceVal.GetImpl(), micromapDesc, memoryLocation, memoryDesc);
    deviceVal.RegisterMemoryType(memoryDesc.type, memoryLocation);
}

static Result NRI_CALL CreateCommittedAccelerationStructure(Device& device, MemoryLocation memoryLocation, float priority, const AccelerationStructureDesc& accelerationStructureDesc, AccelerationStructure*& accelerationStructure) {
    return ((DeviceVal&)device).CreateCommittedAccelerationStructure(memoryLocation, priority, accelerationStructureDesc, accelerationStructure);
}

static Result NRI_CALL CreateCommittedMicromap(Device& device, MemoryLocation memoryLocation, float priority, const MicromapDesc& micromapDesc, Micromap*& micromap) {
    return ((DeviceVal&)device).CreateCommittedMicromap(memoryLocation, priority, micromapDesc, micromap);
}

static Result NRI_CALL CreatePlacedAccelerationStructure(Device& device, Memory* memory, uint64_t offset, const AccelerationStructureDesc& accelerationStructureDesc, AccelerationStructure*& accelerationStructure) {
    return ((DeviceVal&)device).CreatePlacedAccelerationStructure(memory, offset, accelerationStructureDesc, accelerationStructure);
}

static Result NRI_CALL CreatePlacedMicromap(Device& device, Memory* memory, uint64_t offset, const MicromapDesc& micromapDesc, Micromap*& micromap) {
    return ((DeviceVal&)device).CreatePlacedMicromap(memory, offset, micromapDesc, micromap);
}

static Result NRI_CALL GetShaderBindingTableLayout(const Device& device, const ShaderBindingTableDesc& desc, ShaderBindingTableLayout& layout) {
    return ((const DeviceVal&)device).GetShaderBindingTableLayout(desc, layout);
}

static Result NRI_CALL WriteShaderBindingTable(const Pipeline& pipeline, const ShaderBindingTableDesc& desc, uint64_t dstSize, void* dst) {
    return ((const PipelineVal&)pipeline).WriteShaderBindingTable(desc, dstSize, dst);
}

static Result NRI_CALL WriteShaderGroupIdentifiers(const Pipeline& pipeline, uint32_t baseShaderGroupIndex, uint32_t shaderGroupNum, uint32_t dstStride, void* dst) {
    return ((PipelineVal&)pipeline).WriteShaderGroupIdentifiers(baseShaderGroupIndex, shaderGroupNum, dstStride, dst);
}

static void NRI_CALL CmdBuildTopLevelAccelerationStructures(CommandBuffer& commandBuffer, const BuildTopLevelAccelerationStructureDesc* buildTopLevelAccelerationStructureDescs, uint32_t buildTopLevelAccelerationStructureDescNum) {
    ((CommandBufferVal&)commandBuffer).BuildTopLevelAccelerationStructure(buildTopLevelAccelerationStructureDescs, buildTopLevelAccelerationStructureDescNum);
}

static void NRI_CALL CmdBuildBottomLevelAccelerationStructures(CommandBuffer& commandBuffer, const BuildBottomLevelAccelerationStructureDesc* buildBottomLevelAccelerationStructureDescs, uint32_t buildBottomLevelAccelerationStructureDescNum) {
    ((CommandBufferVal&)commandBuffer).BuildBottomLevelAccelerationStructure(buildBottomLevelAccelerationStructureDescs, buildBottomLevelAccelerationStructureDescNum);
}

static void NRI_CALL CmdBuildMicromaps(CommandBuffer& commandBuffer, const BuildMicromapDesc* buildMicromapDescs, uint32_t buildMicromapDescNum) {
    ((CommandBufferVal&)commandBuffer).BuildMicromaps(buildMicromapDescs, buildMicromapDescNum);
}

static void NRI_CALL CmdDispatchRays(CommandBuffer& commandBuffer, const DispatchRaysDesc& dispatchRaysDesc) {
    ((CommandBufferVal&)commandBuffer).DispatchRays(dispatchRaysDesc);
}

static void NRI_CALL CmdDispatchRaysIndirect(CommandBuffer& commandBuffer, const Buffer& buffer, uint64_t offset) {
    ((CommandBufferVal&)commandBuffer).DispatchRaysIndirect(buffer, offset);
}

static void NRI_CALL CmdWriteAccelerationStructureSizes(CommandBuffer& commandBuffer, const AccelerationStructure* const* accelerationStructures, uint32_t accelerationStructureNum, QueryPool& queryPool, uint32_t queryPoolOffset) {
    ((CommandBufferVal&)commandBuffer).WriteAccelerationStructureSizes(accelerationStructures, accelerationStructureNum, queryPool, queryPoolOffset);
}

static void NRI_CALL CmdWriteMicromapSizes(CommandBuffer& commandBuffer, const Micromap* const* micromaps, uint32_t micromapNum, QueryPool& queryPool, uint32_t queryPoolOffset) {
    ((CommandBufferVal&)commandBuffer).WriteMicromapSizes(micromaps, micromapNum, queryPool, queryPoolOffset);
}

static void NRI_CALL CmdCopyAccelerationStructure(CommandBuffer& commandBuffer, AccelerationStructure& dst, const AccelerationStructure& src, CopyMode copyMode) {
    ((CommandBufferVal&)commandBuffer).CopyAccelerationStructure(dst, src, copyMode);
}

static void NRI_CALL CmdCopyMicromap(CommandBuffer& commandBuffer, Micromap& dst, const Micromap& src, CopyMode copyMode) {
    ((CommandBufferVal&)commandBuffer).CopyMicromap(dst, src, copyMode);
}

static uint64_t NRI_CALL GetAccelerationStructureNativeObject(const AccelerationStructure* accelerationStructure) {
    if (!accelerationStructure)
        return 0;

    return ((AccelerationStructureVal*)accelerationStructure)->GetNativeObject();
}

static uint64_t NRI_CALL GetMicromapNativeObject(const Micromap* micromap) {
    if (!micromap)
        return 0;

    return ((MicromapVal*)micromap)->GetNativeObject();
}

Result DeviceVal::FillFunctionTable(RayTracingInterface& table) const {
    if (!m_IsExtSupported.rayTracing)
        return Result::UNSUPPORTED;

    table.CreateAccelerationStructureDescriptor = ::CreateAccelerationStructureDescriptor;
    table.CreateRayTracingPipeline = ::CreateRayTracingPipeline;
    table.GetAccelerationStructureHandle = ::GetAccelerationStructureHandle;
    table.GetAccelerationStructureUpdateScratchBufferSize = ::GetAccelerationStructureUpdateScratchBufferSize;
    table.GetAccelerationStructureBuildScratchBufferSize = ::GetAccelerationStructureBuildScratchBufferSize;
    table.GetAccelerationStructureBuffer = ::GetAccelerationStructureBuffer;
    table.GetMicromapBuildScratchBufferSize = ::GetMicromapBuildScratchBufferSize;
    table.GetMicromapBuffer = ::GetMicromapBuffer;
    table.DestroyAccelerationStructure = ::DestroyAccelerationStructure;
    table.DestroyMicromap = ::DestroyMicromap;
    table.GetAccelerationStructureMemoryDesc2 = ::GetAccelerationStructureMemoryDesc2;
    table.GetMicromapMemoryDesc2 = ::GetMicromapMemoryDesc2;
    table.CreateCommittedAccelerationStructure = ::CreateCommittedAccelerationStructure;
    table.CreateCommittedMicromap = ::CreateCommittedMicromap;
    table.CreatePlacedAccelerationStructure = ::CreatePlacedAccelerationStructure;
    table.CreatePlacedMicromap = ::CreatePlacedMicromap;
    table.GetShaderBindingTableLayout = ::GetShaderBindingTableLayout;
    table.WriteShaderBindingTable = ::WriteShaderBindingTable;
    table.WriteShaderGroupIdentifiers = ::WriteShaderGroupIdentifiers;
    table.CmdBuildTopLevelAccelerationStructures = ::CmdBuildTopLevelAccelerationStructures;
    table.CmdBuildBottomLevelAccelerationStructures = ::CmdBuildBottomLevelAccelerationStructures;
    table.CmdBuildMicromaps = ::CmdBuildMicromaps;
    table.CmdDispatchRays = ::CmdDispatchRays;
    table.CmdDispatchRaysIndirect = ::CmdDispatchRaysIndirect;
    table.CmdWriteAccelerationStructureSizes = ::CmdWriteAccelerationStructureSizes;
    table.CmdWriteMicromapSizes = ::CmdWriteMicromapSizes;
    table.CmdCopyAccelerationStructure = ::CmdCopyAccelerationStructure;
    table.CmdCopyMicromap = ::CmdCopyMicromap;
    table.GetAccelerationStructureNativeObject = ::GetAccelerationStructureNativeObject;
    table.GetMicromapNativeObject = ::GetMicromapNativeObject;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Video  ]

static Result NRI_CALL GetVideoCapabilities(const Device& device, const VideoSessionDesc& videoSessionDesc, VideoCapabilities& videoCapabilities) {
    const DeviceVal& deviceVal = (const DeviceVal&)device;
    NRI_RETURN_ON_FAILURE(&deviceVal, IsVideoSessionDescValid(videoSessionDesc), Result::INVALID_ARGUMENT, "'videoSessionDesc' is invalid");

    return deviceVal.GetVideoInterfaceImpl().GetVideoCapabilities(deviceVal.GetImpl(), videoSessionDesc, videoCapabilities);
}

static Result NRI_CALL GetVideoAV1Capabilities(const Device& device, const VideoSessionDesc& videoSessionDesc, VideoAV1Capabilities& videoAV1Capabilities) {
    const DeviceVal& deviceVal = (const DeviceVal&)device;
    NRI_RETURN_ON_FAILURE(&deviceVal, IsVideoSessionDescValid(videoSessionDesc) && videoSessionDesc.codec == VideoCodec::AV1, Result::INVALID_ARGUMENT, "'videoSessionDesc' must describe a valid AV1 session");

    return deviceVal.GetVideoInterfaceImpl().GetVideoAV1Capabilities(deviceVal.GetImpl(), videoSessionDesc, videoAV1Capabilities);
}

static Result NRI_CALL CreateVideoSession(Device& device, const VideoSessionDesc& videoSessionDesc, VideoSession*& videoSession) {
    DeviceVal& deviceVal = (DeviceVal&)device;
    videoSession = nullptr;

    NRI_RETURN_ON_FAILURE(&deviceVal, IsVideoSessionDescValid(videoSessionDesc), Result::INVALID_ARGUMENT, "'videoSessionDesc' is invalid");

    VideoCapabilities videoCapabilities = {};
    Result result = deviceVal.GetVideoInterfaceImpl().GetVideoCapabilities(deviceVal.GetImpl(), videoSessionDesc, videoCapabilities);

    if (result != Result::SUCCESS)
        return result;

    NRI_RETURN_ON_FAILURE(&deviceVal, videoSessionDesc.maxReferenceNum <= videoCapabilities.maxReferenceNum, Result::UNSUPPORTED, "'maxReferenceNum' exceeds the backend capability");

    VideoSession* videoSessionImpl = nullptr;
    result = deviceVal.GetVideoInterfaceImpl().CreateVideoSession(deviceVal.GetImpl(), videoSessionDesc, videoSessionImpl);

    if (result != Result::SUCCESS)
        return result;

    return deviceVal.WrapImplementation<VideoSessionVal>(videoSession, videoSessionImpl, deviceVal.GetVideoInterfaceImpl().DestroyVideoSession, videoSessionDesc, videoCapabilities);
}

static void NRI_CALL DestroyVideoSession(VideoSession* videoSession) {
    if (!videoSession)
        return;

    VideoSessionVal& videoSessionVal = *(VideoSessionVal*)videoSession;
    videoSessionVal.GetVideoInterfaceImpl().DestroyVideoSession(videoSessionVal.GetImpl());
    Destroy(&videoSessionVal);
}

static void NRI_CALL ResetVideoSession(VideoSession& videoSession) {
    VideoSessionVal& videoSessionVal = (VideoSessionVal&)videoSession;
    videoSessionVal.GetVideoInterfaceImpl().ResetVideoSession(*videoSessionVal.GetImpl());
}

static Result NRI_CALL CreateVideoSessionParameters(Device& device, const VideoSessionParametersDesc& videoSessionParametersDesc, VideoSessionParameters*& videoSessionParameters) {
    DeviceVal& deviceVal = (DeviceVal&)device;
    videoSessionParameters = nullptr;

    NRI_RETURN_ON_FAILURE(&deviceVal, videoSessionParametersDesc.session, Result::INVALID_ARGUMENT, "'session' is NULL");

    VideoSessionVal& sessionVal = *(VideoSessionVal*)videoSessionParametersDesc.session;

    NRI_RETURN_ON_FAILURE(&deviceVal, IsVideoSessionParametersDescValid(sessionVal.GetDesc(), sessionVal.GetCapabilities(), videoSessionParametersDesc), Result::INVALID_ARGUMENT, "'videoSessionParametersDesc' is invalid for the fixed session profile, format or picture layout");
    NRI_RETURN_ON_FAILURE(&deviceVal, AreVideoH264LevelsValid(videoSessionParametersDesc), Result::INVALID_ARGUMENT, "H.264 'levelIdc' must be 10 times a level of H.264 Table A-1 (10, 11, 12, 13, 20, 21, 22, 30, 31, 32, 40, 41, 42, 50, 51, 52, 60, 61 or 62)");
    NRI_RETURN_ON_FAILURE(&deviceVal, AreVideoH265LevelsValid(videoSessionParametersDesc), Result::INVALID_ARGUMENT, "H.265 'generalLevelIdc' must be 30 times a level of H.265 Table A.8 (30, 60, 63, 90, 93, 120, 123, 150, 153, 156, 180, 183 or 186)");

    VideoSessionParametersDesc descImpl = videoSessionParametersDesc;
    descImpl.session = sessionVal.GetImpl();

    VideoSessionParameters* impl = nullptr;
    Result result = deviceVal.GetVideoInterfaceImpl().CreateVideoSessionParameters(deviceVal.GetImpl(), descImpl, impl);
    if (result != Result::SUCCESS)
        return result;

    return deviceVal.WrapImplementation<VideoSessionParametersVal>(videoSessionParameters, impl, deviceVal.GetVideoInterfaceImpl().DestroyVideoSessionParameters, sessionVal, videoSessionParametersDesc);
}

static void NRI_CALL DestroyVideoSessionParameters(VideoSessionParameters* videoSessionParameters) {
    if (!videoSessionParameters)
        return;

    VideoSessionParametersVal& videoSessionParametersVal = *(VideoSessionParametersVal*)videoSessionParameters;
    videoSessionParametersVal.GetVideoInterfaceImpl().DestroyVideoSessionParameters(videoSessionParametersVal.GetImpl());
    Destroy(&videoSessionParametersVal);
}

static Result NRI_CALL CreateVideoPicture(Device& device, const VideoPictureDesc& videoPictureDesc, VideoPicture*& videoPicture) {
    DeviceVal& deviceVal = (DeviceVal&)device;
    videoPicture = nullptr;

    NRI_RETURN_ON_FAILURE(&deviceVal, videoPictureDesc.texture, Result::INVALID_ARGUMENT, "'texture' is NULL");

    TextureVal& textureVal = *(TextureVal*)videoPictureDesc.texture;
    NRI_RETURN_ON_FAILURE(&deviceVal, IsVideoPictureDescValid(videoPictureDesc, textureVal.GetDesc()), Result::INVALID_ARGUMENT, "'videoPictureDesc' is invalid");

    VideoPictureDesc descImpl = videoPictureDesc;
    descImpl.texture = textureVal.GetImpl();

    VideoPicture* impl = nullptr;
    Result result = deviceVal.GetVideoInterfaceImpl().CreateVideoPicture(deviceVal.GetImpl(), descImpl, impl);
    if (result != Result::SUCCESS)
        return result;

    return deviceVal.WrapImplementation<VideoPictureVal>(videoPicture, impl, deviceVal.GetVideoInterfaceImpl().DestroyVideoPicture, videoPictureDesc, textureVal.GetDesc());
}

static void NRI_CALL DestroyVideoPicture(VideoPicture* videoPicture) {
    if (!videoPicture)
        return;

    VideoPictureVal& videoPictureVal = *(VideoPictureVal*)videoPicture;
    videoPictureVal.GetVideoInterfaceImpl().DestroyVideoPicture(videoPictureVal.GetImpl());
    Destroy(&videoPictureVal);
}

static Result NRI_CALL GetVideoPictureState(const VideoPicture& videoPicture, VideoPictureRole role, VideoPictureState& state) {
    const VideoPictureVal& videoPictureVal = (const VideoPictureVal&)videoPicture;
    NRI_RETURN_ON_FAILURE(&videoPictureVal.GetDevice(), IsVideoPictureRoleCompatible(videoPictureVal.GetUsage(), videoPictureVal.IsOutputOnly(), role), Result::INVALID_ARGUMENT, "'role' is incompatible with 'videoPicture' usage");

    return videoPictureVal.GetDevice().GetVideoInterfaceImpl().GetVideoPictureState(*videoPictureVal.GetImpl(), role, state);
}

static Result NRI_CALL WriteVideoAnnexBParameterSets(VideoAnnexBParameterSetsDesc& annexBParameterSetsDesc) {
    if (annexBParameterSetsDesc.codec == VideoCodec::H264) {
        if (!annexBParameterSetsDesc.h264Sps || !annexBParameterSetsDesc.h264Pps || !video::h264::IsFrameCroppingValid(*annexBParameterSetsDesc.h264Sps))
            return Result::INVALID_ARGUMENT;

        if (!IsVideoH264LevelIdcValid(annexBParameterSetsDesc.h264Sps->levelIdc))
            return Result::INVALID_ARGUMENT;
    } else if (annexBParameterSetsDesc.codec == VideoCodec::H265) {
        if (!annexBParameterSetsDesc.h265Vps || !annexBParameterSetsDesc.h265Sps || !annexBParameterSetsDesc.h265Pps)
            return Result::INVALID_ARGUMENT;

        if (!IsVideoH265LevelIdcValid(annexBParameterSetsDesc.h265Vps->profileTierLevel.generalLevelIdc) || !IsVideoH265LevelIdcValid(annexBParameterSetsDesc.h265Sps->profileTierLevel.generalLevelIdc))
            return Result::INVALID_ARGUMENT;
    } else
        return Result::UNSUPPORTED;

    return video::WriteAnnexBParameterSets(annexBParameterSetsDesc);
}

static Result NRI_CALL WriteVideoAnnexBEndOfStream(VideoAnnexBEndOfStreamDesc& annexBEndOfStreamDesc) {
    if (annexBEndOfStreamDesc.codec != VideoCodec::H264 && annexBEndOfStreamDesc.codec != VideoCodec::H265)
        return Result::UNSUPPORTED;

    return video::WriteAnnexBEndOfStream(annexBEndOfStreamDesc);
}

static Result NRI_CALL WriteVideoAV1ObuHeaders(VideoAV1ObuHeadersDesc& av1ObuHeadersDesc) {
    return video::WriteAV1ObuHeaders(av1ObuHeadersDesc);
}

static void NRI_CALL CmdDecodeVideo(CommandBuffer& commandBuffer, const VideoDecodeDesc& videoDecodeDesc) {
    ((CommandBufferVal&)commandBuffer).DecodeVideo(videoDecodeDesc);
}

static void NRI_CALL CmdEncodeVideo(CommandBuffer& commandBuffer, const VideoEncodeDesc& videoEncodeDesc) {
    ((CommandBufferVal&)commandBuffer).EncodeVideo(videoEncodeDesc);
}

static void NRI_CALL CmdResolveVideoEncodeFeedback(CommandBuffer& commandBuffer, VideoSession& videoSession, Buffer& resolvedMetadata, uint64_t resolvedMetadataOffset) {
    ((CommandBufferVal&)commandBuffer).ResolveVideoEncodeFeedback(videoSession, resolvedMetadata, resolvedMetadataOffset);
}

static Result NRI_CALL GetVideoEncodeFeedback(VideoSession& videoSession, Buffer& resolvedMetadataReadback, uint64_t resolvedMetadataOffset, VideoEncodeFeedback& feedback) {
    VideoSessionVal& videoSessionVal = (VideoSessionVal&)videoSession;
    BufferVal& resolvedMetadataReadbackVal = (BufferVal&)resolvedMetadataReadback;
    NRI_RETURN_ON_FAILURE(&videoSessionVal.GetDevice(), videoSessionVal.GetDesc().type == VideoSessionType::ENCODE && videoSessionVal.GetCapabilities().encodeFeedbackSupported && videoSessionVal.IsResolvedMetadataRangeValid(resolvedMetadataReadbackVal, resolvedMetadataOffset), Result::INVALID_ARGUMENT, "encode feedback must be supported and 'resolvedMetadataReadback' must be a valid buffer range");
    NRI_RETURN_ON_FAILURE(&videoSessionVal.GetDevice(), resolvedMetadataReadbackVal.IsHostVisible(), Result::INVALID_ARGUMENT, "'resolvedMetadataReadback' must be bound to CPU-visible memory");

    return videoSessionVal.GetDevice().GetVideoInterfaceImpl().GetVideoEncodeFeedback(*videoSessionVal.GetImpl(), *resolvedMetadataReadbackVal.GetImpl(), resolvedMetadataOffset, feedback);
}

static Result NRI_CALL GetVideoAV1EncodeDecodeInfo(VideoSession& videoSession, Buffer& resolvedMetadataReadback, uint64_t resolvedMetadataOffset,
    const VideoAV1EncodeDecodeInfoDesc& desc, VideoAV1EncodeDecodeInfo& info) {
    VideoSessionVal& videoSessionVal = (VideoSessionVal&)videoSession;
    BufferVal& resolvedMetadataReadbackVal = (BufferVal&)resolvedMetadataReadback;
    NRI_RETURN_ON_FAILURE(&videoSessionVal.GetDevice(), desc.feedback && desc.sequence, Result::INVALID_ARGUMENT, "'feedback' and 'sequence' must be valid");

    bool hasPayloadHeader = desc.encodedPayloadHeader && desc.encodedPayloadHeaderSize;
    NRI_RETURN_ON_FAILURE(&videoSessionVal.GetDevice(), hasPayloadHeader || (desc.pictureDesc && desc.av1PictureDesc), Result::INVALID_ARGUMENT, "'pictureDesc' and 'av1PictureDesc' are required if 'encodedPayloadHeader' is not provided");
    NRI_RETURN_ON_FAILURE(&videoSessionVal.GetDevice(), hasPayloadHeader || resolvedMetadataReadbackVal.IsHostVisible(), Result::INVALID_ARGUMENT, "'resolvedMetadataReadback' must be bound to CPU-visible memory");
    NRI_RETURN_ON_FAILURE(&videoSessionVal.GetDevice(), (desc.references == nullptr) == (desc.referenceNum == 0) && desc.referenceNum <= 8, Result::INVALID_ARGUMENT, "'references' and 'referenceNum' are inconsistent");
    NRI_RETURN_ON_FAILURE(&videoSessionVal.GetDevice(), !desc.references || HasValidVideoAV1ReferenceKeys(desc.references, desc.referenceNum), Result::INVALID_ARGUMENT, "'references' contain inconsistent AV1 identities");
    NRI_RETURN_ON_FAILURE(&videoSessionVal.GetDevice(), videoSessionVal.GetDesc().type == VideoSessionType::ENCODE && videoSessionVal.GetDesc().codec == VideoCodec::AV1 && videoSessionVal.GetCapabilities().encodeFeedbackSupported && videoSessionVal.IsResolvedMetadataRangeValid(resolvedMetadataReadbackVal, resolvedMetadataOffset), Result::INVALID_ARGUMENT, "encode feedback must be supported and 'resolvedMetadataReadback' must be a valid buffer range");

    return videoSessionVal.GetDevice().GetVideoInterfaceImpl().GetVideoAV1EncodeDecodeInfo(*videoSessionVal.GetImpl(), *resolvedMetadataReadbackVal.GetImpl(), resolvedMetadataOffset, desc, info);
}

Result DeviceVal::FillFunctionTable(VideoInterface& table) const {
    if (!m_IsExtSupported.video)
        return Result::UNSUPPORTED;

    table.GetVideoCapabilities = ::GetVideoCapabilities;
    table.GetVideoAV1Capabilities = ::GetVideoAV1Capabilities;
    table.CreateVideoSession = ::CreateVideoSession;
    table.DestroyVideoSession = ::DestroyVideoSession;
    table.ResetVideoSession = ::ResetVideoSession;
    table.CreateVideoSessionParameters = ::CreateVideoSessionParameters;
    table.DestroyVideoSessionParameters = ::DestroyVideoSessionParameters;
    table.CreateVideoPicture = ::CreateVideoPicture;
    table.DestroyVideoPicture = ::DestroyVideoPicture;
    table.GetVideoPictureState = ::GetVideoPictureState;
    table.WriteVideoAnnexBParameterSets = ::WriteVideoAnnexBParameterSets;
    table.WriteVideoAnnexBEndOfStream = ::WriteVideoAnnexBEndOfStream;
    table.WriteVideoAV1ObuHeaders = ::WriteVideoAV1ObuHeaders;
    table.CmdDecodeVideo = ::CmdDecodeVideo;
    table.CmdEncodeVideo = ::CmdEncodeVideo;
    table.CmdResolveVideoEncodeFeedback = ::CmdResolveVideoEncodeFeedback;
    table.GetVideoEncodeFeedback = ::GetVideoEncodeFeedback;
    table.GetVideoAV1EncodeDecodeInfo = ::GetVideoAV1EncodeDecodeInfo;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Streamer  ]

struct StreamerVal final : public ObjectVal {
    inline StreamerImpl* GetImpl() const {
        return (StreamerImpl*)m_Impl;
    }

    inline StreamerVal(DeviceVal& device, StreamerImpl* impl, const StreamerDesc& desc)
        : ObjectVal(device, impl)
        , m_Desc(desc)
        , m_CopyBatches(device.GetStdAllocator()) {
    }

    StreamerDesc m_Desc = {}; // .natvis
    Vector<StreamerCopyBatch> m_CopyBatches;
    Lock m_Lock;
};

static inline size_t FindStreamerCopyBatch(const Vector<StreamerCopyBatch>& copyBatches, StreamerCopyBatch copyBatch) {
    for (size_t i = 0; i < copyBatches.size(); i++) {
        if (copyBatches[i] == copyBatch)
            return i;
    }

    return SIZE_MAX;
}

static Result NRI_CALL CreateStreamer(Device& device, const StreamerDesc& streamerDesc, Streamer*& streamer) {
    DeviceVal& deviceVal = (DeviceVal&)device;

    NRI_RETURN_ON_FAILURE(&deviceVal, streamerDesc.constantBufferMemoryLocation < MemoryLocation::MAX_NUM, Result::INVALID_ARGUMENT, "'constantBufferMemoryLocation' is invalid");
    NRI_RETURN_ON_FAILURE(&deviceVal, streamerDesc.dynamicBufferMemoryLocation < MemoryLocation::MAX_NUM, Result::INVALID_ARGUMENT, "'dynamicBufferMemoryLocation' is invalid");
    NRI_RETURN_ON_FAILURE(&deviceVal, streamerDesc.hostDataCapacity <= SIZE_MAX, Result::INVALID_ARGUMENT, "'hostDataCapacity' exceeds the HOST address space");
    NRI_RETURN_ON_FAILURE(&deviceVal, streamerDesc.queuedFrameNum < UINT32_MAX, Result::INVALID_ARGUMENT, "'queuedFrameNum' is too large");

    // "constantBufferMemoryLocation" is optional: no constant buffer is created without "constantBufferSize"
    bool isUpload = streamerDesc.constantBufferMemoryLocation == MemoryLocation::HOST_UPLOAD || streamerDesc.constantBufferMemoryLocation == MemoryLocation::DEVICE_UPLOAD;
    NRI_RETURN_ON_FAILURE(&deviceVal, isUpload || !streamerDesc.constantBufferSize, Result::INVALID_ARGUMENT, "'constantBufferMemoryLocation' must be an UPLOAD heap");

    isUpload = streamerDesc.dynamicBufferMemoryLocation == MemoryLocation::HOST_UPLOAD || streamerDesc.dynamicBufferMemoryLocation == MemoryLocation::DEVICE_UPLOAD;
    NRI_RETURN_ON_FAILURE(&deviceVal, isUpload, Result::INVALID_ARGUMENT, "'dynamicBufferMemoryLocation' must be an UPLOAD heap");

    streamer = nullptr;
    StreamerImpl* impl = nullptr;
    Result result = CreateImplementation(deviceVal.GetAllocationCallbacks(), impl, Allocate<StreamerImpl>(deviceVal.GetAllocationCallbacks(), device, deviceVal.GetCoreInterface()), streamerDesc);
    if (result != Result::SUCCESS)
        return result;

    return deviceVal.WrapImplementation<StreamerVal>(streamer, impl, [](StreamerImpl* object) { Destroy(object); }, streamerDesc);
}

static void NRI_CALL DestroyStreamer(Streamer* streamer) {
    if (!streamer)
        return;

    StreamerVal* streamerVal = (StreamerVal*)streamer;
    StreamerImpl* streamerImpl = streamerVal->GetImpl();

    Destroy(streamerImpl);
    Destroy(streamerVal);
}

static StreamerCopyBatch NRI_CALL BeginStreamerCopyBatch(Streamer& streamer) {
    StreamerVal& streamerVal = (StreamerVal&)streamer;
    StreamerImpl* streamerImpl = streamerVal.GetImpl();
    ExclusiveScope lock(streamerVal.m_Lock);

    StreamerCopyBatch copyBatch = streamerImpl->BeginCopyBatch();
    streamerVal.m_CopyBatches.push_back(copyBatch);

    return copyBatch;
}

static Buffer* NRI_CALL GetStreamerConstantBuffer(Streamer& streamer) {
    StreamerVal& streamerVal = (StreamerVal&)streamer;
    StreamerImpl* streamerImpl = streamerVal.GetImpl();

    return streamerImpl->GetConstantBuffer();
}

static uint64_t NRI_CALL StreamConstantData(Streamer& streamer, const void* data, uint32_t dataSize) {
    DeviceVal& deviceVal = GetDeviceVal(streamer);
    StreamerVal& streamerVal = (StreamerVal&)streamer;
    StreamerImpl* streamerImpl = streamerVal.GetImpl();

    NRI_RETURN_ON_FAILURE(&deviceVal, dataSize, 0, "'dataSize' is 0");
    NRI_RETURN_ON_FAILURE(&deviceVal, data, 0, "'data' is NULL");
    NRI_RETURN_ON_FAILURE(&deviceVal, dataSize <= streamerVal.m_Desc.constantBufferSize, 0, "'dataSize' exceeds 'constantBufferSize'");

    return streamerImpl->StreamConstantData(data, dataSize);
}

static void* NRI_CALL StreamHostData(Streamer& streamer, const void* data, uint64_t dataSize, uint32_t placementAlignment) {
    DeviceVal& deviceVal = GetDeviceVal(streamer);
    StreamerVal& streamerVal = (StreamerVal&)streamer;
    StreamerImpl* streamerImpl = streamerVal.GetImpl();

    NRI_RETURN_ON_FAILURE(&deviceVal, dataSize, nullptr, "'dataSize' is 0");
    NRI_RETURN_ON_FAILURE(&deviceVal, data, nullptr, "'data' is NULL");
    NRI_RETURN_ON_FAILURE(&deviceVal, !placementAlignment || !(placementAlignment & (placementAlignment - 1)), nullptr, "'placementAlignment' must be 0 or a power of 2");
    NRI_RETURN_ON_FAILURE(&deviceVal, streamerVal.m_Desc.hostDataCapacity, nullptr, "'streamerDesc.hostDataCapacity' is 0");

    void* hostData = streamerImpl->StreamHostData(data, dataSize, placementAlignment);
    NRI_RETURN_ON_FAILURE(&deviceVal, hostData, nullptr, "'streamerDesc.hostDataCapacity' is insufficient");

    return hostData;
}

static BufferOffset NRI_CALL StreamBufferData(Streamer& streamer, const StreamBufferDataDesc& streamBufferDataDesc) {
    DeviceVal& deviceVal = GetDeviceVal(streamer);
    StreamerVal& streamerVal = (StreamerVal&)streamer;
    StreamerImpl* streamerImpl = streamerVal.GetImpl();

    NRI_RETURN_ON_FAILURE(&deviceVal, streamBufferDataDesc.dataChunkNum, {}, "'streamBufferDataDesc.dataChunkNum' must be > 0");
    NRI_RETURN_ON_FAILURE(&deviceVal, streamBufferDataDesc.dataChunks, {}, "'streamBufferDataDesc.dataChunks' is NULL");

    ExclusiveScope lock(streamerVal.m_Lock);

    if (streamBufferDataDesc.copyBatch || streamBufferDataDesc.dstBuffer)
        NRI_RETURN_ON_FAILURE(&deviceVal, FindStreamerCopyBatch(streamerVal.m_CopyBatches, streamBufferDataDesc.copyBatch) != SIZE_MAX, {}, "'streamBufferDataDesc.copyBatch' is invalid or inactive");

    return streamerImpl->StreamBufferData(streamBufferDataDesc);
}

static BufferOffset NRI_CALL StreamTextureData(Streamer& streamer, const StreamTextureDataDesc& streamTextureDataDesc) {
    DeviceVal& deviceVal = GetDeviceVal(streamer);
    StreamerVal& streamerVal = (StreamerVal&)streamer;
    StreamerImpl* streamerImpl = streamerVal.GetImpl();

    NRI_RETURN_ON_FAILURE(&deviceVal, streamTextureDataDesc.dstTexture, {}, "'streamTextureDataDesc.dstTexture' is NULL");
    NRI_RETURN_ON_FAILURE(&deviceVal, streamTextureDataDesc.data, {}, "'streamTextureDataDesc.data' is NULL");

    ExclusiveScope lock(streamerVal.m_Lock);

    NRI_RETURN_ON_FAILURE(&deviceVal, FindStreamerCopyBatch(streamerVal.m_CopyBatches, streamTextureDataDesc.copyBatch) != SIZE_MAX, {}, "'streamTextureDataDesc.copyBatch' is invalid or inactive");

    const TextureDesc& textureDesc = ((const TextureVal*)streamTextureDataDesc.dstTexture)->GetDesc();
    const TextureRegionDesc& region = streamTextureDataDesc.dstRegion;
    NRI_RETURN_ON_FAILURE(&deviceVal, region.mipOffset < textureDesc.mipNum, {}, "'dstRegion.mipOffset' is out of bounds");

    const DeviceDesc& deviceDesc = deviceVal.GetDesc();
    if (!ValidateTextureUploadPlane(deviceVal, textureDesc, region.planes))
        return {};

    uint64_t rowPitch = 0;
    uint32_t rowNum = 0;
    GetTextureRegionRowLayout(deviceDesc.graphicsAPI, textureDesc, region, rowPitch, rowNum);

    uint32_t rowAlignment = GetTextureUploadRowAlignment(deviceDesc, textureDesc.format, region.planes);
    uint32_t offsetAlignment = GetTextureUploadOffsetAlignment(deviceDesc, textureDesc.format, region.planes);

    uint64_t alignedRowPitch = AlignAny(rowPitch, rowAlignment);
    uint64_t alignedSlicePitch = AlignAny(alignedRowPitch * rowNum, offsetAlignment);
    NRI_RETURN_ON_FAILURE(&deviceVal, alignedRowPitch <= UINT32_MAX && alignedSlicePitch <= UINT32_MAX, {}, "single-slice staging pitch exceeds UINT32_MAX; split the upload into smaller regions");

    return streamerImpl->StreamTextureData(streamTextureDataDesc);
}

static void NRI_CALL EndStreamerFrame(Streamer& streamer) {
    StreamerVal& streamerVal = (StreamerVal&)streamer;
    StreamerImpl* streamerImpl = streamerVal.GetImpl();
    ExclusiveScope lock(streamerVal.m_Lock);

    streamerImpl->EndFrame();
    streamerVal.m_CopyBatches.clear();
}

static void NRI_CALL CmdCopyStreamedData(CommandBuffer& commandBuffer, Streamer& streamer, StreamerCopyBatch copyBatch) {
    DeviceVal& deviceVal = GetDeviceVal(streamer);
    StreamerVal& streamerVal = (StreamerVal&)streamer;
    StreamerImpl* streamerImpl = streamerVal.GetImpl();
    ExclusiveScope lock(streamerVal.m_Lock);

    size_t copyBatchIndex = FindStreamerCopyBatch(streamerVal.m_CopyBatches, copyBatch);
    NRI_RETURN_ON_FAILURE(&deviceVal, copyBatchIndex != SIZE_MAX, ReturnVoid(), "'copyBatch' is invalid or inactive");

    streamerImpl->CmdCopyStreamedData(commandBuffer, copyBatch);
    streamerVal.m_CopyBatches[copyBatchIndex] = streamerVal.m_CopyBatches.back();
    streamerVal.m_CopyBatches.pop_back();
}

Result DeviceVal::FillFunctionTable(StreamerInterface& table) const {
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
    return ((DeviceVal&)device).CreateSwapChain(swapChainDesc, swapChain);
}

static void NRI_CALL DestroySwapChain(SwapChain* swapChain) {
    if (swapChain)
        GetDeviceVal(*swapChain).DestroySwapChain(swapChain);
}

static uint64_t NRI_CALL GetSwapChainNativeObject(const SwapChain* swapChain) {
    return swapChain ? (uint64_t)((const SwapChainVal*)swapChain)->GetNativeObject() : 0;
}

static Texture* const* NRI_CALL GetSwapChainTextures(const SwapChain& swapChain, uint32_t& textureNum) {
    return ((SwapChainVal&)swapChain).GetTextures(textureNum);
}

static Result NRI_CALL GetDisplayDesc(SwapChain& swapChain, DisplayDesc& displayDesc) {
    return ((SwapChainVal&)swapChain).GetDisplayDesc(displayDesc);
}

static Result NRI_CALL GetDisplayRefreshInfo(SwapChain& swapChain, DisplayRefreshInfo& displayRefreshInfo) {
    return ((SwapChainVal&)swapChain).GetDisplayRefreshInfo(displayRefreshInfo);
}

static Result NRI_CALL AcquireNextTexture(SwapChain& swapChain, Fence& acquireSemaphore, uint32_t& textureIndex) {
    return ((SwapChainVal&)swapChain).AcquireNextTexture(acquireSemaphore, textureIndex);
}

static Result NRI_CALL WaitForPresent(SwapChain& swapChain, uint64_t presentId) {
    return ((SwapChainVal&)swapChain).WaitForPresent(presentId);
}

static Result NRI_CALL QueuePresent(SwapChain& swapChain, Fence& releaseSemaphore, uint64_t presentId) {
    return ((SwapChainVal&)swapChain).Present(releaseSemaphore, presentId);
}

static Result NRI_CALL GetPresentTimings(SwapChain& swapChain, PresentTiming* presentTimings, uint32_t& presentTimingNum) {
    return ((SwapChainVal&)swapChain).GetPresentTimings(presentTimings, presentTimingNum);
}

Result DeviceVal::FillFunctionTable(SwapChainInterface& table) const {
    if (!m_IsExtSupported.swapChain)
        return Result::UNSUPPORTED;

    table.CreateSwapChain = ::CreateSwapChain;
    table.DestroySwapChain = ::DestroySwapChain;
    table.GetSwapChainTextures = ::GetSwapChainTextures;
    table.GetDisplayDesc = ::GetDisplayDesc;
    table.AcquireNextTexture = ::AcquireNextTexture;
    table.WaitForPresent = ::WaitForPresent;
    table.QueuePresent = ::QueuePresent;
    table.GetSwapChainNativeObject = ::GetSwapChainNativeObject;
    table.GetPresentTimings = ::GetPresentTimings;
    table.GetDisplayRefreshInfo = ::GetDisplayRefreshInfo;

    return Result::SUCCESS;
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  Upscaler  ]

struct UpscalerVal final : public ObjectVal {
    inline UpscalerImpl* GetImpl() const {
        return (UpscalerImpl*)m_Impl;
    }

    inline const Dim2_t& GetMetalFxInputSize() const {
        return m_MetalFxInputSize;
    }

    inline void SetMetalFxInputSize(const Dim2_t& size) {
        m_MetalFxInputSize = size;
    }

    inline UpscalerVal(DeviceVal& device, UpscalerImpl* impl, const UpscalerDesc& desc)
        : ObjectVal(device, impl)
        , m_Desc(desc) {
    }

    UpscalerDesc m_Desc = {}; // .natvis

private:
    Dim2_t m_MetalFxInputSize = {}; // MetalFX scalers are created for the "input" size of the first dispatch
};

static inline bool ValidateUpscalerResource(DeviceVal& deviceVal, const UpscalerResource& resource, const char* name, DescriptorType descriptorType) {
    NRI_RETURN_ON_FAILURE(&deviceVal, resource.texture != nullptr, false, "'%s.texture' is NULL", name);
    NRI_RETURN_ON_FAILURE(&deviceVal, resource.descriptor != nullptr, false, "'%s.descriptor' is NULL", name);

    const DescriptorVal& descriptorVal = *(DescriptorVal*)resource.descriptor;
    NRI_RETURN_ON_FAILURE(&deviceVal, descriptorVal.GetType() == descriptorType, false, "'%s.descriptor' has invalid type", name);

    return true;
}

static bool ValidateOptionalUpscalerResource(DeviceVal& deviceVal, const UpscalerResource& resource, const char* name, bool isRequired) {
    if (!isRequired && !resource.texture && !resource.descriptor)
        return true;

    return ValidateUpscalerResource(deviceVal, resource, name, DescriptorType::TEXTURE);
}

static Result NRI_CALL CreateUpscaler(Device& device, const UpscalerDesc& upscalerDesc, Upscaler*& upscaler) {
    DeviceVal& deviceVal = (DeviceVal&)device;

    NRI_RETURN_ON_FAILURE(&deviceVal, upscalerDesc.type < UpscalerType::MAX_NUM, Result::INVALID_ARGUMENT, "'type' is invalid");
    NRI_RETURN_ON_FAILURE(&deviceVal, upscalerDesc.mode < UpscalerMode::MAX_NUM, Result::INVALID_ARGUMENT, "'mode' is invalid");
    NRI_RETURN_ON_FAILURE(&deviceVal, upscalerDesc.upscaleResolution.w != 0 && upscalerDesc.upscaleResolution.h != 0, Result::INVALID_ARGUMENT, "'upscaleResolution' is invalid");
    NRI_RETURN_ON_FAILURE(&deviceVal, IsUpscalerSupported(deviceVal.GetDesc(), upscalerDesc.type), Result::UNSUPPORTED, "'type' is not supported");

    if (upscalerDesc.type == UpscalerType::NIS && !deviceVal.GetDesc().shaderFeatures.storageWriteWithoutFormat)
        NRI_RETURN_ON_FAILURE(&deviceVal, upscalerDesc.outputFormat > Format::UNKNOWN && upscalerDesc.outputFormat < Format::MAX_NUM, Result::INVALID_ARGUMENT, "'outputFormat' is invalid");

    if (upscalerDesc.type == UpscalerType::METALFX_TEMPORAL || upscalerDesc.type == UpscalerType::METALFX_DENOISER)
        NRI_RETURN_ON_FAILURE(&deviceVal, !(upscalerDesc.flags & (UpscalerBits::DEPTH_LINEAR | UpscalerBits::MV_JITTERED)), Result::UNSUPPORTED, "'DEPTH_LINEAR' and 'MV_JITTERED' are unsupported by MetalFX");

    if (upscalerDesc.type == UpscalerType::METALFX_DENOISER)
        NRI_RETURN_ON_FAILURE(&deviceVal, !(upscalerDesc.flags & UpscalerBits::MV_UPSCALED), Result::UNSUPPORTED, "'MV_UPSCALED' is unsupported by 'METALFX_DENOISER'");

    upscaler = nullptr;
    UpscalerImpl* impl = nullptr;
    Result result = CreateImplementation(deviceVal.GetAllocationCallbacks(), impl, Allocate<UpscalerImpl>(deviceVal.GetAllocationCallbacks(), device, deviceVal.GetCoreInterface()), upscalerDesc);
    if (result != Result::SUCCESS)
        return result;

    return deviceVal.WrapImplementation<UpscalerVal>(upscaler, impl, [](UpscalerImpl* object) { Destroy(object); }, upscalerDesc);
}

static void NRI_CALL DestroyUpscaler(Upscaler* upscaler) {
    if (!upscaler)
        return;

    UpscalerVal* upscalerVal = (UpscalerVal*)upscaler;
    UpscalerImpl* upscalerImpl = upscalerVal->GetImpl();

    Destroy(upscalerImpl);
    Destroy(upscalerVal);
}

static bool NRI_CALL IsUpscalerSupported(const Device& device, UpscalerType upscalerType) {
    DeviceVal& deviceVal = (DeviceVal&)device;
    NRI_RETURN_ON_FAILURE(&deviceVal, upscalerType < UpscalerType::MAX_NUM, false, "'upscalerType' is invalid");

    return IsUpscalerSupported(deviceVal.GetDesc(), upscalerType);
}

static void NRI_CALL GetUpscalerProps(const Upscaler& upscaler, UpscalerProps& upscalerProps) {
    UpscalerVal& upscalerVal = (UpscalerVal&)upscaler;
    UpscalerImpl* upscalerImpl = upscalerVal.GetImpl();

    return upscalerImpl->GetUpscalerProps(upscalerProps);
}

static void NRI_CALL CmdDispatchUpscale(CommandBuffer& commandBuffer, Upscaler& upscaler, const DispatchUpscaleDesc& dispatchUpscaleDesc) {
    UpscalerVal& upscalerVal = (UpscalerVal&)upscaler;
    UpscalerImpl* upscalerImpl = upscalerVal.GetImpl();
    DeviceVal& deviceVal = upscalerVal.GetDevice();

    UpscalerProps upscalerProps = {};
    upscalerImpl->GetUpscalerProps(upscalerProps);

    NRI_RETURN_ON_FAILURE(&deviceVal, dispatchUpscaleDesc.currentResolution.w >= upscalerProps.renderResolutionMin.w && dispatchUpscaleDesc.currentResolution.h >= upscalerProps.renderResolutionMin.h, ReturnVoid(), "'currentResolution' is below the minimum render resolution");
    NRI_RETURN_ON_FAILURE(&deviceVal, dispatchUpscaleDesc.currentResolution.w <= upscalerProps.renderResolution.w && dispatchUpscaleDesc.currentResolution.h <= upscalerProps.renderResolution.h, ReturnVoid(), "'currentResolution' is above the maximum render resolution");
    NRI_RETURN_ON_FAILURE(&deviceVal, dispatchUpscaleDesc.cameraJitter.x >= -0.5f && dispatchUpscaleDesc.cameraJitter.x <= 0.5f, ReturnVoid(), "'cameraJitter.x' is out of range");
    NRI_RETURN_ON_FAILURE(&deviceVal, dispatchUpscaleDesc.cameraJitter.y >= -0.5f && dispatchUpscaleDesc.cameraJitter.y <= 0.5f, ReturnVoid(), "'cameraJitter.y' is out of range");
    NRI_RETURN_ON_FAILURE(&deviceVal, dispatchUpscaleDesc.preExposure >= 0.0f, ReturnVoid(), "'preExposure' must be >= 0");
    if (!ValidateUpscalerResource(deviceVal, dispatchUpscaleDesc.output, "output", DescriptorType::STORAGE_TEXTURE))
        return;
    if (!ValidateUpscalerResource(deviceVal, dispatchUpscaleDesc.input, "input", DescriptorType::TEXTURE))
        return;

    // MetalFX encodes directly into the native command buffer, bypassing command validation
    bool isMetalFx = upscalerVal.m_Desc.type == UpscalerType::METALFX_SPATIAL
        || upscalerVal.m_Desc.type == UpscalerType::METALFX_TEMPORAL
        || upscalerVal.m_Desc.type == UpscalerType::METALFX_DENOISER;

    if (isMetalFx) {
        const TextureDesc& outputDesc = ((TextureVal*)dispatchUpscaleDesc.output.texture)->GetDesc();
        const TextureDesc& inputDesc = ((TextureVal*)dispatchUpscaleDesc.input.texture)->GetDesc();
        const Dim2_t& inputSize = upscalerVal.GetMetalFxInputSize();

        NRI_RETURN_ON_FAILURE(&deviceVal, ((CommandBufferVal&)commandBuffer).CanDispatch(), ReturnVoid(), "MetalFX requires an open graphics or compute command buffer outside of rendering");
        NRI_RETURN_ON_FAILURE(&deviceVal, outputDesc.usage & TextureUsageBits::COLOR_ATTACHMENT, ReturnVoid(), "'output.texture' requires 'COLOR_ATTACHMENT' usage for MetalFX");
        NRI_RETURN_ON_FAILURE(&deviceVal, inputSize.w == 0 || (inputDesc.width == inputSize.w && inputDesc.height == inputSize.h), ReturnVoid(), "'input.texture' size must not change for MetalFX");
    }

    if (upscalerVal.m_Desc.type == UpscalerType::NIS) {
        const DescriptorVal& outputDescriptorVal = *(DescriptorVal*)dispatchUpscaleDesc.output.descriptor;
        NRI_RETURN_ON_FAILURE(&deviceVal, deviceVal.GetDesc().shaderFeatures.storageWriteWithoutFormat || outputDescriptorVal.GetFormat() == upscalerVal.m_Desc.outputFormat, ReturnVoid(), "'output.descriptor' format does not match 'UpscalerDesc::outputFormat'");
        NRI_RETURN_ON_FAILURE(&deviceVal, dispatchUpscaleDesc.settings.nis.sharpness >= 0.0f && dispatchUpscaleDesc.settings.nis.sharpness <= 1.0f, ReturnVoid(), "'settings.nis.sharpness' is out of range");
    } else if (upscalerVal.m_Desc.type == UpscalerType::DLRR || upscalerVal.m_Desc.type == UpscalerType::METALFX_DENOISER) {
        const DenoiserGuides& guides = dispatchUpscaleDesc.guides.denoiser;

        if (!ValidateUpscalerResource(deviceVal, guides.mv, "guides.denoiser.mv", DescriptorType::TEXTURE))
            return;
        if (!ValidateUpscalerResource(deviceVal, guides.depth, "guides.denoiser.depth", DescriptorType::TEXTURE))
            return;
        if (!ValidateUpscalerResource(deviceVal, guides.normalRoughness, "guides.denoiser.normalRoughness", DescriptorType::TEXTURE))
            return;
        if (!ValidateUpscalerResource(deviceVal, guides.diffuseAlbedo, "guides.denoiser.diffuseAlbedo", DescriptorType::TEXTURE))
            return;
        if (!ValidateUpscalerResource(deviceVal, guides.specularAlbedo, "guides.denoiser.specularAlbedo", DescriptorType::TEXTURE))
            return;
        if (!ValidateUpscalerResource(deviceVal, guides.specularMvOrHitT, "guides.denoiser.specularMvOrHitT", DescriptorType::TEXTURE))
            return;
        if (!ValidateOptionalUpscalerResource(deviceVal, guides.exposure, "guides.denoiser.exposure", (upscalerVal.m_Desc.flags & UpscalerBits::USE_EXPOSURE) != 0))
            return;
        if (!ValidateOptionalUpscalerResource(deviceVal, guides.reactive, "guides.denoiser.reactive", (upscalerVal.m_Desc.flags & UpscalerBits::USE_REACTIVE) != 0))
            return;
        if (!ValidateOptionalUpscalerResource(deviceVal, guides.sss, "guides.denoiser.sss", false))
            return;
        if (!ValidateOptionalUpscalerResource(deviceVal, guides.preTransparency, "guides.denoiser.preTransparency", false))
            return;

        if (upscalerVal.m_Desc.type == UpscalerType::METALFX_DENOISER) {
            NRI_RETURN_ON_FAILURE(&deviceVal, !guides.sss.texture, ReturnVoid(), "'guides.denoiser.sss' is unsupported by 'METALFX_DENOISER'");
            NRI_RETURN_ON_FAILURE(&deviceVal, !guides.preTransparency.texture, ReturnVoid(), "'guides.denoiser.preTransparency' is unsupported by 'METALFX_DENOISER'");
            NRI_RETURN_ON_FAILURE(&deviceVal, !(dispatchUpscaleDesc.flags & DispatchUpscaleBits::USE_SPECULAR_MOTION), ReturnVoid(), "'USE_SPECULAR_MOTION' is unsupported by 'METALFX_DENOISER'");
        }
    } else if (upscalerVal.m_Desc.type != UpscalerType::METALFX_SPATIAL) {
        const UpscalerGuides& guides = dispatchUpscaleDesc.guides.upscaler;

        if (!ValidateUpscalerResource(deviceVal, guides.mv, "guides.upscaler.mv", DescriptorType::TEXTURE))
            return;
        if (!ValidateUpscalerResource(deviceVal, guides.depth, "guides.upscaler.depth", DescriptorType::TEXTURE))
            return;
        if (!ValidateOptionalUpscalerResource(deviceVal, guides.exposure, "guides.upscaler.exposure", (upscalerVal.m_Desc.flags & UpscalerBits::USE_EXPOSURE) != 0))
            return;
        if (!ValidateOptionalUpscalerResource(deviceVal, guides.reactive, "guides.upscaler.reactive", (upscalerVal.m_Desc.flags & UpscalerBits::USE_REACTIVE) != 0))
            return;

        if (upscalerVal.m_Desc.type == UpscalerType::FSR) {
            NRI_RETURN_ON_FAILURE(&deviceVal, dispatchUpscaleDesc.settings.fsr.zNear > 0.0f, ReturnVoid(), "'settings.fsr.zNear' must be > 0");
            NRI_RETURN_ON_FAILURE(&deviceVal, (upscalerVal.m_Desc.flags & UpscalerBits::DEPTH_INFINITE) || dispatchUpscaleDesc.settings.fsr.zFar > dispatchUpscaleDesc.settings.fsr.zNear, ReturnVoid(), "'settings.fsr.zFar' must be greater than 'settings.fsr.zNear'");
            NRI_RETURN_ON_FAILURE(&deviceVal, dispatchUpscaleDesc.settings.fsr.verticalFov > 0.0f && dispatchUpscaleDesc.settings.fsr.verticalFov < 3.14159265f, ReturnVoid(), "'settings.fsr.verticalFov' is out of range");
            NRI_RETURN_ON_FAILURE(&deviceVal, dispatchUpscaleDesc.settings.fsr.frameTime >= 0.0f, ReturnVoid(), "'settings.fsr.frameTime' must be >= 0");
            NRI_RETURN_ON_FAILURE(&deviceVal, dispatchUpscaleDesc.settings.fsr.viewSpaceToMetersFactor > 0.0f, ReturnVoid(), "'settings.fsr.viewSpaceToMetersFactor' must be > 0");
            NRI_RETURN_ON_FAILURE(&deviceVal, dispatchUpscaleDesc.settings.fsr.sharpness >= 0.0f && dispatchUpscaleDesc.settings.fsr.sharpness <= 1.0f, ReturnVoid(), "'settings.fsr.sharpness' is out of range");
        }
    }

    if (isMetalFx && upscalerVal.GetMetalFxInputSize().w == 0) {
        const TextureDesc& inputDesc = ((TextureVal*)dispatchUpscaleDesc.input.texture)->GetDesc();
        upscalerVal.SetMetalFxInputSize({inputDesc.width, inputDesc.height});
    }

    upscalerImpl->CmdDispatchUpscale(commandBuffer, dispatchUpscaleDesc);
}

Result DeviceVal::FillFunctionTable(UpscalerInterface& table) const {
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

#if NRI_ENABLE_D3D11_SUPPORT

static Result NRI_CALL CreateCommandBufferD3D11(Device& device, const CommandBufferD3D11Desc& commandBufferD3D11Desc, CommandBuffer*& commandBuffer) {
    return ((DeviceVal&)device).CreateCommandBuffer(commandBufferD3D11Desc, commandBuffer);
}

static Result NRI_CALL CreateBufferD3D11(Device& device, const BufferD3D11Desc& bufferD3D11Desc, Buffer*& buffer) {
    return ((DeviceVal&)device).CreateBuffer(bufferD3D11Desc, buffer);
}

static Result NRI_CALL CreateSwapChainD3D11(Device& device, const SwapChainD3D11Desc& swapChainD3D11Desc, SwapChain*& swapChain) {
    return ((DeviceVal&)device).CreateSwapChain(swapChainD3D11Desc, swapChain);
}

static Result NRI_CALL CreateTextureD3D11(Device& device, const TextureD3D11Desc& textureD3D11Desc, Texture*& texture) {
    return ((DeviceVal&)device).CreateTexture(textureD3D11Desc, texture);
}

#endif

Result DeviceVal::FillFunctionTable(WrapperD3D11Interface& table) const {
#if NRI_ENABLE_D3D11_SUPPORT
    if (!m_IsExtSupported.wrapperD3D11)
        return Result::UNSUPPORTED;

    table.CreateCommandBufferD3D11 = ::CreateCommandBufferD3D11;
    table.CreateTextureD3D11 = ::CreateTextureD3D11;
    table.CreateSwapChainD3D11 = ::CreateSwapChainD3D11;
    table.CreateBufferD3D11 = ::CreateBufferD3D11;

    return Result::SUCCESS;
#else
    MaybeUnused(table);

    return Result::UNSUPPORTED;
#endif
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  WrapperD3D12  ]

#if NRI_ENABLE_D3D12_SUPPORT

static Result NRI_CALL CreateCommandBufferD3D12(Device& device, const CommandBufferD3D12Desc& commandBufferD3D12Desc, CommandBuffer*& commandBuffer) {
    return ((DeviceVal&)device).CreateCommandBuffer(commandBufferD3D12Desc, commandBuffer);
}

static Result NRI_CALL CreateDescriptorPoolD3D12(Device& device, const DescriptorPoolD3D12Desc& descriptorPoolD3D12Desc, DescriptorPool*& descriptorPool) {
    return ((DeviceVal&)device).CreateDescriptorPool(descriptorPoolD3D12Desc, descriptorPool);
}

static Result NRI_CALL CreateBufferD3D12(Device& device, const BufferD3D12Desc& bufferD3D12Desc, Buffer*& buffer) {
    return ((DeviceVal&)device).CreateBuffer(bufferD3D12Desc, buffer);
}

static Result NRI_CALL CreateSwapChainD3D12(Device& device, const SwapChainD3D12Desc& swapChainD3D12Desc, SwapChain*& swapChain) {
    return ((DeviceVal&)device).CreateSwapChain(swapChainD3D12Desc, swapChain);
}

static Result NRI_CALL CreateTextureD3D12(Device& device, const TextureD3D12Desc& textureD3D12Desc, Texture*& texture) {
    return ((DeviceVal&)device).CreateTexture(textureD3D12Desc, texture);
}

static Result NRI_CALL CreateMemoryD3D12(Device& device, const MemoryD3D12Desc& memoryD3D12Desc, Memory*& memory) {
    return ((DeviceVal&)device).CreateMemory(memoryD3D12Desc, memory);
}

static Result NRI_CALL CreateFenceD3D12(Device& device, const FenceD3D12Desc& fenceD3D12Desc, Fence*& fence) {
    return ((DeviceVal&)device).CreateFence(fenceD3D12Desc, fence);
}

static Result NRI_CALL CreateAccelerationStructureD3D12(Device& device, const AccelerationStructureD3D12Desc& accelerationStructureD3D12Desc, AccelerationStructure*& accelerationStructure) {
    return ((DeviceVal&)device).CreateAccelerationStructure(accelerationStructureD3D12Desc, accelerationStructure);
}

#endif

Result DeviceVal::FillFunctionTable(WrapperD3D12Interface& table) const {
#if NRI_ENABLE_D3D12_SUPPORT
    if (!m_IsExtSupported.wrapperD3D12)
        return Result::UNSUPPORTED;

    table.CreateCommandBufferD3D12 = ::CreateCommandBufferD3D12;
    table.CreateDescriptorPoolD3D12 = ::CreateDescriptorPoolD3D12;
    table.CreateBufferD3D12 = ::CreateBufferD3D12;
    table.CreateTextureD3D12 = ::CreateTextureD3D12;
    table.CreateSwapChainD3D12 = ::CreateSwapChainD3D12;
    table.CreateMemoryD3D12 = ::CreateMemoryD3D12;
    table.CreateFenceD3D12 = ::CreateFenceD3D12;
    table.CreateAccelerationStructureD3D12 = ::CreateAccelerationStructureD3D12;

    return Result::SUCCESS;
#else
    MaybeUnused(table);

    return Result::UNSUPPORTED;
#endif
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  WrapperMetal  ]

#if NRI_ENABLE_METAL_SUPPORT

static Result NRI_CALL CreateBufferMetal(Device& device, const BufferMetalDesc& desc, Buffer*& buffer) {
    return ((DeviceVal&)device).CreateBuffer(desc, buffer);
}

static Result NRI_CALL CreateTextureMetal(Device& device, const TextureMetalDesc& desc, Texture*& texture) {
    return ((DeviceVal&)device).CreateTexture(desc, texture);
}

static Result NRI_CALL CreateFenceMetal(Device& device, const FenceMetalDesc& desc, Fence*& fence) {
    return ((DeviceVal&)device).CreateFence(desc, fence);
}

static Result NRI_CALL GetRootSignatureMetal(const PipelineLayout& pipelineLayout, char* json, uint64_t& size) {
    return GetDeviceVal(pipelineLayout).GetRootSignature(pipelineLayout, json, size);
}

#endif

Result DeviceVal::FillFunctionTable(WrapperMetalInterface& table) const {
#if NRI_ENABLE_METAL_SUPPORT
    if (!m_IsExtSupported.wrapperMetal)
        return Result::UNSUPPORTED;

    table.CreateBufferMetal = ::CreateBufferMetal;
    table.CreateTextureMetal = ::CreateTextureMetal;
    table.CreateFenceMetal = ::CreateFenceMetal;
    table.GetRootSignatureMetal = ::GetRootSignatureMetal;

    return Result::SUCCESS;
#else
    MaybeUnused(table);

    return Result::UNSUPPORTED;
#endif
}

#pragma endregion

//============================================================================================================================================================================================
#pragma region[  WrapperVK  ]

#if NRI_ENABLE_VK_SUPPORT

static Result NRI_CALL CreateCommandAllocatorVK(Device& device, const CommandAllocatorVKDesc& commandAllocatorVKDesc, CommandAllocator*& commandAllocator) {
    return ((DeviceVal&)device).CreateCommandAllocator(commandAllocatorVKDesc, commandAllocator);
}

static Result NRI_CALL CreateCommandBufferVK(Device& device, const CommandBufferVKDesc& commandBufferVKDesc, CommandBuffer*& commandBuffer) {
    return ((DeviceVal&)device).CreateCommandBuffer(commandBufferVKDesc, commandBuffer);
}

static Result NRI_CALL CreateDescriptorPoolVK(Device& device, const DescriptorPoolVKDesc& descriptorPoolVKDesc, DescriptorPool*& descriptorPool) {
    return ((DeviceVal&)device).CreateDescriptorPool(descriptorPoolVKDesc, descriptorPool);
}

static Result NRI_CALL CreateBufferVK(Device& device, const BufferVKDesc& bufferVKDesc, Buffer*& buffer) {
    return ((DeviceVal&)device).CreateBuffer(bufferVKDesc, buffer);
}

static Result NRI_CALL CreateSwapChainVK(Device& device, const SwapChainVKDesc& swapChainVKDesc, SwapChain*& swapChain) {
    return ((DeviceVal&)device).CreateSwapChain(swapChainVKDesc, swapChain);
}

static Result NRI_CALL CreateTextureVK(Device& device, const TextureVKDesc& textureVKDesc, Texture*& texture) {
    return ((DeviceVal&)device).CreateTexture(textureVKDesc, texture);
}

static Result NRI_CALL CreateMemoryVK(Device& device, const MemoryVKDesc& memoryVKDesc, Memory*& memory) {
    return ((DeviceVal&)device).CreateMemory(memoryVKDesc, memory);
}

static Result NRI_CALL CreatePipelineVK(Device& device, const PipelineVKDesc& pipelineVKDesc, Pipeline*& pipeline) {
    return ((DeviceVal&)device).CreatePipeline(pipelineVKDesc, pipeline);
}

static Result NRI_CALL CreateQueryPoolVK(Device& device, const QueryPoolVKDesc& queryPoolVKDesc, QueryPool*& queryPool) {
    return ((DeviceVal&)device).CreateQueryPool(queryPoolVKDesc, queryPool);
}

static Result NRI_CALL CreateFenceVK(Device& device, const FenceVKDesc& fenceVKDesc, Fence*& fence) {
    return ((DeviceVal&)device).CreateFence(fenceVKDesc, fence);
}

static Result NRI_CALL CreateAccelerationStructureVK(Device& device, const AccelerationStructureVKDesc& accelerationStructureVKDesc, AccelerationStructure*& accelerationStructure) {
    return ((DeviceVal&)device).CreateAccelerationStructure(accelerationStructureVKDesc, accelerationStructure);
}

static VKHandle NRI_CALL GetPhysicalDeviceVK(const Device& device) {
    return ((DeviceVal&)device).GetWrapperVKInterfaceImpl().GetPhysicalDeviceVK(((DeviceVal&)device).GetImpl());
}

static uint32_t NRI_CALL GetQueueFamilyIndexVK(const Queue& queue) {
    const QueueVal& queueVal = (QueueVal&)queue;
    return queueVal.GetWrapperVKInterfaceImpl().GetQueueFamilyIndexVK(*queueVal.GetImpl());
}

static VKHandle NRI_CALL GetInstanceVK(const Device& device) {
    return ((DeviceVal&)device).GetWrapperVKInterfaceImpl().GetInstanceVK(((DeviceVal&)device).GetImpl());
}

static void* NRI_CALL GetInstanceProcAddrVK(const Device& device) {
    return ((DeviceVal&)device).GetWrapperVKInterfaceImpl().GetInstanceProcAddrVK(((DeviceVal&)device).GetImpl());
}

static void* NRI_CALL GetDeviceProcAddrVK(const Device& device) {
    return ((DeviceVal&)device).GetWrapperVKInterfaceImpl().GetDeviceProcAddrVK(((DeviceVal&)device).GetImpl());
}

#endif

Result DeviceVal::FillFunctionTable(WrapperVKInterface& table) const {
#if NRI_ENABLE_VK_SUPPORT
    if (!m_IsExtSupported.wrapperVK)
        return Result::UNSUPPORTED;

    table.CreateCommandAllocatorVK = ::CreateCommandAllocatorVK;
    table.CreateCommandBufferVK = ::CreateCommandBufferVK;
    table.CreateDescriptorPoolVK = ::CreateDescriptorPoolVK;
    table.CreateBufferVK = ::CreateBufferVK;
    table.CreateTextureVK = ::CreateTextureVK;
    table.CreateSwapChainVK = ::CreateSwapChainVK;
    table.CreateMemoryVK = ::CreateMemoryVK;
    table.CreatePipelineVK = ::CreatePipelineVK;
    table.CreateQueryPoolVK = ::CreateQueryPoolVK;
    table.CreateFenceVK = ::CreateFenceVK;
    table.CreateAccelerationStructureVK = ::CreateAccelerationStructureVK;
    table.GetPhysicalDeviceVK = ::GetPhysicalDeviceVK;
    table.GetQueueFamilyIndexVK = ::GetQueueFamilyIndexVK;
    table.GetInstanceVK = ::GetInstanceVK;
    table.GetDeviceProcAddrVK = ::GetDeviceProcAddrVK;
    table.GetInstanceProcAddrVK = ::GetInstanceProcAddrVK;

    return Result::SUCCESS;
#else
    MaybeUnused(table);

    return Result::UNSUPPORTED;
#endif
}

#pragma endregion
