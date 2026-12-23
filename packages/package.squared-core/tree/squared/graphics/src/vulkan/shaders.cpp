// The vulkan backend's shaders, built into sq.graphics.
//
// squared's build (build/squared.lua) compiles src/vulkan/shaders/*.hlsl to
// SPIR-V with clang before this file, into the folder it names with
// --embed-dir; #embed takes the bytes in, and clean_spirv_or_stop takes out
// what clang 23 leaves that a phone's GPU may refuse (src/detail/
// spirv_clean.cppm), while this file compiles: a module it cannot clean
// stops the build.

module;

// #embed is C23's, and clang's in C++ too: the extension is the point.
#pragma clang diagnostic ignored "-Wc23-extensions"

module sq.graphics;

import std;

namespace sq::graphics::detail
{

namespace
{

constexpr unsigned char k_sprite_vertex_bytes[] = {
#embed "sprite.vs.spv"
};

constexpr unsigned char k_sprite_pixel_bytes[] = {
#embed "sprite.ps.spv"
};

constexpr auto k_sprite_vertex = clean_spirv_or_stop( k_sprite_vertex_bytes );
constexpr auto k_sprite_pixel = clean_spirv_or_stop( k_sprite_pixel_bytes );

} // namespace

std::span<const std::uint32_t> sprite_vertex_spirv() noexcept
{
    return k_sprite_vertex.view();
}

std::span<const std::uint32_t> sprite_pixel_spirv() noexcept
{
    return k_sprite_pixel.view();
}

} // namespace sq::graphics::detail
