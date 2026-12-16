// © 2025 NVIDIA Corporation

#pragma once

#if NRI_ENABLE_IMGUI_EXTENSION

namespace nri {

struct ImguiPipeline {
    Pipeline* pipeline = nullptr;
    Format format = Format::UNKNOWN;
};

struct ImguiTexture {
    Texture* texture = nullptr;
    Descriptor* descriptor = nullptr;
    uint64_t updateTick = 0;
};

struct ImguiImpl final : public DebugNameBase {
    inline Device& GetDevice() {
        return m_Device;
    }

    inline ImguiImpl(Device& device, const CoreInterface& NRI)
        : m_Textures(((DeviceBase&)device).GetStdAllocator())
        , m_Device(device)
        , m_Pipelines(((DeviceBase&)device).GetStdAllocator())
        , m_DescriptorSets1(((DeviceBase&)device).GetStdAllocator())
        , m_iCore(NRI) {
    }

    ~ImguiImpl();

    Result Create(const ImguiDesc& imguiDesc);

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        m_iCore.SetDebugName(m_Sampler, name);
        m_iCore.SetDebugName(m_DescriptorPool, name);
        m_iCore.SetDebugName(m_PipelineLayout, name);
    }

    // NRI

    void CmdCopyData(CommandBuffer& commandBuffer, Streamer& streamer, const CopyImguiDataDesc& copyImguiDataDesc, ImguiRenderData& imguiRenderData);
    void CmdDraw(CommandBuffer& commandBuffer, const ImguiRenderData& imguiRenderData, const DrawImguiDesc& drawImguiDesc);

private:
    void CmdCopyDataInternal(CommandBuffer& commandBuffer, Streamer& streamer, const CopyImguiDataDesc& copyImguiDataDesc, ImguiRenderData& imguiRenderData);
    void CmdDrawInternal(CommandBuffer& commandBuffer, const ImguiRenderData& imguiRenderData, const DrawImguiDesc& drawImguiDesc);

private:
    StreamerInterface m_iStreamer = {};
    UnorderedMap<uint64_t, ImguiTexture> m_Textures;
    Device& m_Device;
    Lock m_Lock;
    Vector<ImguiPipeline> m_Pipelines;
    Vector<DescriptorSet*> m_DescriptorSets1;
    const CoreInterface& m_iCore;
    Descriptor* m_Sampler = nullptr;
    DescriptorPool* m_DescriptorPool = nullptr;
    PipelineLayout* m_PipelineLayout = nullptr;
    DescriptorSet* m_DescriptorSet0_sampler = nullptr;
    uint32_t m_DescriptorSetIndex = 0;
    static Lock s_TextureLock;
};

} // namespace nri

#endif
