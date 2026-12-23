// Internal to the squared build: the sprite batch's shaders as SPIR-V, for a
// backend that takes SPIR-V. Only the vulkan backend defines these
// (src/vulkan/shaders.cpp); another backend never calls them.

export module sq.graphics:src.detail.sprite_shaders;

import std;

export namespace sq::graphics::detail
{

/// The vertex stage: src/vulkan/shaders/sprite.hlsl's vertex_main.
[[nodiscard]] std::span<const std::uint32_t> sprite_vertex_spirv() noexcept;

/// The pixel stage: src/vulkan/shaders/sprite.hlsl's pixel_main.
[[nodiscard]] std::span<const std::uint32_t> sprite_pixel_spirv() noexcept;

} // namespace sq::graphics::detail
