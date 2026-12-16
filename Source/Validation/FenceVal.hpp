// © 2021 NVIDIA Corporation

NRI_INLINE void FenceVal::Wait(uint64_t value) {
    GetCoreInterfaceImpl().Wait(*GetImpl(), value);
}

NRI_INLINE uint64_t FenceVal::GetFenceValue() const {
    return GetCoreInterfaceImpl().GetFenceValue(*GetImpl());
}
