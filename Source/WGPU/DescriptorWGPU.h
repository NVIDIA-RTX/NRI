// © 2026 NVIDIA Corporation

#pragma once

namespace nri {

// Descriptor sets snapshot native bindings because bind groups can be created after descriptor handles are destroyed
struct DescriptorBindingWGPU {
    inline DescriptorType GetDescriptorType() const {
        return m_DescriptorType;
    }

    inline WGPUSampler GetSampler() const {
        return m_Sampler;
    }

    inline WGPUBuffer GetBuffer() const {
        return m_Buffer;
    }

    inline uint64_t GetOffset() const {
        return m_Offset;
    }

    inline uint64_t GetSize() const {
        return m_Size;
    }

    inline Format GetBufferFormat() const {
        return m_BufferFormat;
    }

    inline const TextureWGPU* GetTexture() const {
        return m_Texture;
    }

    inline const TextureViewDesc& GetTextureViewDesc() const {
        return m_TextureViewDesc;
    }

    DescriptorBindingWGPU() = default;
    DescriptorBindingWGPU(const DescriptorBindingWGPU& other);
    ~DescriptorBindingWGPU();

    Format GetFormat() const;
    WGPUTextureView GetTextureView();
    const TextureDesc* GetTextureDesc() const;
    DescriptorBindingWGPU& operator=(const DescriptorBindingWGPU& other);

private:
    void ReleaseTextureView();

private:
    friend struct DescriptorWGPU;

private:
    TextureViewDesc m_TextureViewDesc = {};
    TextureWGPU* m_Texture = nullptr;
    WGPUSampler m_Sampler = nullptr;
    WGPUBuffer m_Buffer = nullptr;
    WGPUTextureView m_TextureView = nullptr;
    uint64_t m_TextureVersion = 0;
    uint64_t m_Offset = 0;
    uint64_t m_Size = WGPU_WHOLE_SIZE;
    Format m_BufferFormat = Format::UNKNOWN;
    DescriptorType m_DescriptorType = DescriptorType::MAX_NUM;
};

struct DescriptorWGPU final : public DebugNameBase, public DescriptorBindingWGPU {
    inline DeviceWGPU& GetDevice() const {
        return m_Device;
    }

    inline DescriptorWGPU(DeviceWGPU& device)
        : m_Device(device) {
    }

    Result Create(const SamplerDesc& samplerDesc);
    Result Create(const BufferViewDesc& bufferViewDesc);
    Result Create(const TextureViewDesc& textureViewDesc);

    // DebugNameBase

    inline void SetDebugName(const char* name) NRI_DEBUG_NAME_OVERRIDE {
        MaybeUnused(name);
    }

private:
    DeviceWGPU& m_Device;
};

} // namespace nri
