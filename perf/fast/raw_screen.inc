// Dedicated XRGB screen only; never use this for alpha-bearing sprites.
// Little-endian memory is B,G,R,X for every unmodified CPU pixel. Copy it
// as-is, moving byte reordering and alpha fixup to the GPU sampler view.
static inline void iggle_copy_screen(uint32_t *restrict dst, const uint32_t *restrict src,
        uint32_t width, uint32_t height, uint32_t stride) {
    const size_t row_bytes = (size_t)width * sizeof(*src);
    if (stride == width) {
        memcpy(dst, src, row_bytes * height);
    } else {
        for (uint32_t y = 0; y < height; ++y)
            memcpy(dst + (size_t)y * width, src + (size_t)y * stride, row_bytes);
    }
}
static inline VkComponentMapping iggle_screen_mapping(bool rgba) {
    return (VkComponentMapping) {
        .r = rgba ? VK_COMPONENT_SWIZZLE_B : VK_COMPONENT_SWIZZLE_R,
        .g = VK_COMPONENT_SWIZZLE_G,
        .b = rgba ? VK_COMPONENT_SWIZZLE_R : VK_COMPONENT_SWIZZLE_B,
        .a = VK_COMPONENT_SWIZZLE_ONE
    };
}
