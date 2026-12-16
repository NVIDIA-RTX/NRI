// © 2021 NVIDIA Corporation

#pragma once

#include <vulkan/vulkan.h>
#ifdef __APPLE__
#    include <vulkan/vulkan_beta.h>
#endif
#undef CreateSemaphore

#include "DispatchTable.h"
#include "SharedExternal.h"
#include "VideoHelpersVK.h"

typedef uint16_t MemoryTypeIndex;

#define PNEXTCHAIN_DECLARE(next) \
    const void** _tail = (const void**)&next

#define PNEXTCHAIN_SET(next) \
    _tail = (const void**)&next

#define PNEXTCHAIN_APPEND_STRUCT(desc) \
    do { \
        *_tail = &(desc); \
        _tail = (const void**)&(desc).pNext; \
    } while (0)

#define PNEXTCHAIN_APPEND_FEATURES(condition, ext, nameLower, nameUpper) \
    VkPhysicalDevice##nameLower##Features##ext nameLower##Features = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_##nameUpper##_FEATURES_##ext}; \
    if (IsExtensionSupported(VK_##ext##_##nameUpper##_EXTENSION_NAME, desiredDeviceExts) && (condition)) \
    PNEXTCHAIN_APPEND_STRUCT(nameLower##Features)

#define PNEXTCHAIN_APPEND_PROPS(condition, ext, nameLower, nameUpper) \
    VkPhysicalDevice##nameLower##Properties##ext nameLower##Props = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_##nameUpper##_PROPERTIES_##ext}; \
    if (IsExtensionSupported(VK_##ext##_##nameUpper##_EXTENSION_NAME, desiredDeviceExts) && (condition)) \
    PNEXTCHAIN_APPEND_STRUCT(nameLower##Props)

#define APPEND_EXT(condition, ext) \
    if (IsExtensionSupported(ext, supportedExts) && (condition)) \
    desiredDeviceExts.push_back(ext)

namespace nri {

struct AccelerationStructureVK;
struct BufferVK;
struct CommandAllocatorVK;
struct CommandBufferVK;
struct DescriptorPoolVK;
struct DescriptorSetVK;
struct DescriptorVK;
struct DeviceVK;
struct FenceVK;
struct MemoryAllocatorVK;
struct MemoryVK;
struct MicromapVK;
struct PipelineCacheVK;
struct PipelineLayoutVK;
struct PipelineVK;
struct QueryPoolVK;
struct QueueVK;
struct SwapChainVK;
struct TextureVK;
struct TransferContextVK;

constexpr uint32_t INVALID_FAMILY_INDEX = uint32_t(-1);
constexpr uint32_t RENDER_PASS_UNUSED_ATTACHMENT = uint32_t(-1);
constexpr VkVideoCodecOperationFlagsKHR VIDEO_DECODE_CODEC_OPERATION_MASK = 0x0000FFFF;
constexpr VkVideoCodecOperationFlagsKHR VIDEO_ENCODE_CODEC_OPERATION_MASK = 0xFFFF0000;
constexpr VkVideoEncodeFeedbackFlagsKHR VIDEO_ENCODE_REQUIRED_FEEDBACK_FLAGS = VK_VIDEO_ENCODE_FEEDBACK_BITSTREAM_BUFFER_OFFSET_BIT_KHR | VK_VIDEO_ENCODE_FEEDBACK_BITSTREAM_BYTES_WRITTEN_BIT_KHR;
constexpr uint32_t VIDEO_ENCODE_FEEDBACK_QUERY_NUM = 64;

static inline void CloseSharedHandle(void*& exportedHandle) {
#ifdef VK_USE_PLATFORM_WIN32_KHR
    if (exportedHandle) {
        CloseHandle((HANDLE)exportedHandle);
        exportedHandle = nullptr;
    }
#else
    MaybeUnused(exportedHandle);
#endif
}

static constexpr bool IsVideoOnly(const BufferDesc& bufferDesc) {
    constexpr uint32_t videoUsageMask = (uint32_t)BufferUsageBits::VIDEO_DECODE | (uint32_t)BufferUsageBits::VIDEO_ENCODE;
    uint32_t usageMask = (uint32_t)bufferDesc.usage;

    return (usageMask & videoUsageMask) != 0 && (usageMask & ~videoUsageMask) == 0;
}

struct MemoryTypeInfo {
    MemoryTypeIndex index;
    MemoryLocation location;
    bool mustBeDedicated;
};

inline MemoryType Pack(const MemoryTypeInfo& memoryTypeInfo) {
    return *(MemoryType*)&memoryTypeInfo;
}

inline MemoryTypeInfo Unpack(const MemoryType& memoryType) {
    return *(MemoryTypeInfo*)&memoryType;
}

static_assert(sizeof(MemoryTypeInfo) == sizeof(MemoryType), "Must be equal");

inline bool IsHostVisibleMemory(MemoryLocation location) {
    return location > MemoryLocation::DEVICE;
}

inline bool IsHostMemory(MemoryLocation location) {
    return location > MemoryLocation::DEVICE_UPLOAD;
}

inline void SetRenderPassInputAttachmentIndex(Vector<uint32_t>& inputAttachmentIndices, uint32_t index) {
    while (inputAttachmentIndices.size() <= index)
        inputAttachmentIndices.push_back(RENDER_PASS_UNUSED_ATTACHMENT);

    inputAttachmentIndices[index] = index;
}

inline bool HasRenderPassInputAttachmentIndex(const Vector<uint32_t>& inputAttachmentIndices, uint32_t index) {
    return index < inputAttachmentIndices.size() && inputAttachmentIndices[index] != RENDER_PASS_UNUSED_ATTACHMENT;
}

struct VideoResourceProfileListVK {
    inline bool AppendProfile(VkVideoCodecOperationFlagsKHR codecOperations, VkVideoCodecOperationFlagBitsKHR operation, void* codecInfo, VkVideoComponentBitDepthFlagsKHR bitDepth) {
        if ((codecOperations & operation) == 0)
            return false;

        VkVideoProfileInfoKHR& profile = profiles[list.profileCount++];
        profile = {VK_STRUCTURE_TYPE_VIDEO_PROFILE_INFO_KHR};
        profile.pNext = codecInfo;
        profile.videoCodecOperation = operation;
        profile.chromaSubsampling = VK_VIDEO_CHROMA_SUBSAMPLING_420_BIT_KHR;
        profile.lumaBitDepth = bitDepth;
        profile.chromaBitDepth = bitDepth;

        return true;
    }

    inline void Fill(bool decode, bool encode, Format format, VideoCodec codec, bool av1FilmGrain, VkVideoCodecOperationFlagsKHR codecOperations) {
        list.profileCount = 0;
        list.pProfiles = profiles.data();

        VkVideoComponentBitDepthFlagsKHR bitDepth = (format == Format::P010_UNORM || format == Format::P016_UNORM) ? VK_VIDEO_COMPONENT_BIT_DEPTH_10_BIT_KHR : VK_VIDEO_COMPONENT_BIT_DEPTH_8_BIT_KHR;

        if (decode) {
            decodeH264.stdProfileIdc = STD_VIDEO_H264_PROFILE_IDC_HIGH;
            decodeH264.pictureLayout = VK_VIDEO_DECODE_H264_PICTURE_LAYOUT_PROGRESSIVE_KHR;
            decodeH265.stdProfileIdc = bitDepth == VK_VIDEO_COMPONENT_BIT_DEPTH_10_BIT_KHR ? STD_VIDEO_H265_PROFILE_IDC_MAIN_10 : STD_VIDEO_H265_PROFILE_IDC_MAIN;
            decodeAV1.stdProfile = STD_VIDEO_AV1_PROFILE_MAIN;
            decodeAV1.filmGrainSupport = av1FilmGrain ? VK_TRUE : VK_FALSE;

            decodeUsage[0] = {VK_STRUCTURE_TYPE_VIDEO_DECODE_USAGE_INFO_KHR};
            decodeUsage[0].videoUsageHints = VK_VIDEO_DECODE_USAGE_DEFAULT_KHR;
            decodeUsage[0].pNext = &decodeH264;

            decodeUsage[1] = {VK_STRUCTURE_TYPE_VIDEO_DECODE_USAGE_INFO_KHR};
            decodeUsage[1].videoUsageHints = VK_VIDEO_DECODE_USAGE_DEFAULT_KHR;
            decodeUsage[1].pNext = &decodeH265;

            decodeUsage[2] = {VK_STRUCTURE_TYPE_VIDEO_DECODE_USAGE_INFO_KHR};
            decodeUsage[2].videoUsageHints = VK_VIDEO_DECODE_USAGE_DEFAULT_KHR;
            decodeUsage[2].pNext = &decodeAV1;

            if (codec == VideoCodec::H264)
                AppendProfile(codecOperations, VK_VIDEO_CODEC_OPERATION_DECODE_H264_BIT_KHR, &decodeUsage[0], bitDepth);
            else if (codec == VideoCodec::H265)
                AppendProfile(codecOperations, VK_VIDEO_CODEC_OPERATION_DECODE_H265_BIT_KHR, &decodeUsage[1], bitDepth);
            else if (codec == VideoCodec::AV1) {
                AppendProfile(codecOperations, VK_VIDEO_CODEC_OPERATION_DECODE_AV1_BIT_KHR, &decodeUsage[2], bitDepth);
            }
        }

        if (encode) {
            encodeH264.stdProfileIdc = STD_VIDEO_H264_PROFILE_IDC_HIGH;
            encodeH265.stdProfileIdc = bitDepth == VK_VIDEO_COMPONENT_BIT_DEPTH_10_BIT_KHR ? STD_VIDEO_H265_PROFILE_IDC_MAIN_10 : STD_VIDEO_H265_PROFILE_IDC_MAIN;
            encodeAV1.stdProfile = STD_VIDEO_AV1_PROFILE_MAIN;

            encodeUsage[0] = {VK_STRUCTURE_TYPE_VIDEO_ENCODE_USAGE_INFO_KHR};
            encodeUsage[0].videoUsageHints = VK_VIDEO_ENCODE_USAGE_DEFAULT_KHR;
            encodeH264.pNext = &encodeUsage[0];

            encodeUsage[1] = {VK_STRUCTURE_TYPE_VIDEO_ENCODE_USAGE_INFO_KHR};
            encodeUsage[1].videoUsageHints = VK_VIDEO_ENCODE_USAGE_DEFAULT_KHR;
            encodeH265.pNext = &encodeUsage[1];

            encodeUsage[2] = {VK_STRUCTURE_TYPE_VIDEO_ENCODE_USAGE_INFO_KHR};
            encodeUsage[2].videoUsageHints = VK_VIDEO_ENCODE_USAGE_DEFAULT_KHR;
            encodeAV1.pNext = &encodeUsage[2];

            if (codec == VideoCodec::H264)
                AppendProfile(codecOperations, VK_VIDEO_CODEC_OPERATION_ENCODE_H264_BIT_KHR, &encodeH264, bitDepth);
            else if (codec == VideoCodec::H265)
                AppendProfile(codecOperations, VK_VIDEO_CODEC_OPERATION_ENCODE_H265_BIT_KHR, &encodeH265, bitDepth);
            else if (codec == VideoCodec::AV1) {
                AppendProfile(codecOperations, VK_VIDEO_CODEC_OPERATION_ENCODE_AV1_BIT_KHR, &encodeAV1, bitDepth);
            }
        }
    }

    VkVideoDecodeH264ProfileInfoKHR decodeH264 = {VK_STRUCTURE_TYPE_VIDEO_DECODE_H264_PROFILE_INFO_KHR};
    VkVideoDecodeH265ProfileInfoKHR decodeH265 = {VK_STRUCTURE_TYPE_VIDEO_DECODE_H265_PROFILE_INFO_KHR};
    VkVideoDecodeAV1ProfileInfoKHR decodeAV1 = {VK_STRUCTURE_TYPE_VIDEO_DECODE_AV1_PROFILE_INFO_KHR};
    std::array<VkVideoDecodeUsageInfoKHR, 3> decodeUsage = {};
    VkVideoEncodeH264ProfileInfoKHR encodeH264 = {VK_STRUCTURE_TYPE_VIDEO_ENCODE_H264_PROFILE_INFO_KHR};
    VkVideoEncodeH265ProfileInfoKHR encodeH265 = {VK_STRUCTURE_TYPE_VIDEO_ENCODE_H265_PROFILE_INFO_KHR};
    VkVideoEncodeAV1ProfileInfoKHR encodeAV1 = {VK_STRUCTURE_TYPE_VIDEO_ENCODE_AV1_PROFILE_INFO_KHR};
    std::array<VkVideoEncodeUsageInfoKHR, 3> encodeUsage = {};
    std::array<VkVideoProfileInfoKHR, 6> profiles = {};
    VkVideoProfileListInfoKHR list = {VK_STRUCTURE_TYPE_VIDEO_PROFILE_LIST_INFO_KHR};
};

// Shared handles: the one handle type of the platform
#ifdef VK_USE_PLATFORM_WIN32_KHR
constexpr VkExternalMemoryHandleTypeFlagBits SHARED_MEMORY_HANDLE_TYPE = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
constexpr VkExternalSemaphoreHandleTypeFlagBits SHARED_SEMAPHORE_HANDLE_TYPE = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
#else
constexpr VkExternalMemoryHandleTypeFlagBits SHARED_MEMORY_HANDLE_TYPE = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
constexpr VkExternalSemaphoreHandleTypeFlagBits SHARED_SEMAPHORE_HANDLE_TYPE = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
#endif

} // namespace nri

#include "DeviceVK.h"
