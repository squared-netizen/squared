// The GPU half of SpriteBatch for the Vulkan backend
// (docs/plans/vulkan-drawing.md, Sprint 3).
//
// One pipeline for the frame's format (dynamic rendering, straight alpha
// as the gles backend's glBlendFunc, no depth, nothing culled, viewport
// and scissor dynamic), made the first time it is drawn with and shared by
// every batch. The camera's matrix goes in a push constant with Vulkan's y
// (down) and the frame's turn (pre-rotation) folded in, so the vertices
// are the gles backend's. Each flush copies its vertices into the frame's
// staging memory (src/vulkan/resources.cpp), binds the texture's set and
// draws; the indices are one static buffer, shared, for the largest batch.
//
// Vertex building, the flush decisions and begin/draw/end are in
// src/common/sprite_batch_common.cpp, shared by every backend. A
// SpriteBatch's own GPU names (program_, vertex_buffer_, index_buffer_)
// are here only tokens of "made on this device": the objects are shared.

module;

#include <stddef.h>
#include <vulkan/vulkan.h>

module sq.graphics;

import :src.vulkan.device;
import sq.math;
import std;

namespace sq::graphics
{

namespace
{

constexpr std::size_t k_vertices_per_sprite = 4;
constexpr std::size_t k_indices_per_sprite = 6;

/// What every batch shares, made on the device in use.
struct Shared final
{
        VkPipelineLayout layout{ VK_NULL_HANDLE };
        VkPipeline pipeline{ VK_NULL_HANDLE };
        VkFormat format{ VK_FORMAT_UNDEFINED }; // the pipeline's
        VkBuffer indices{ VK_NULL_HANDLE };
        VkDeviceMemory index_memory{ VK_NULL_HANDLE };
        std::size_t index_sprites{ 0 }; // quads the index buffer covers
        std::uint64_t serial{ 0 };      // the Context's it was made under
};

Shared g_shared;

/// The begun batch's matrix and clip: one batch draws at a time.
std::array<float, 16> g_projection{};
bool g_clipped = false;
int g_clip_x = 0;
int g_clip_y = 0; // from the bottom, as GL's scissor and the GUI give it
int g_clip_width = 0;
int g_clip_height = 0;

[[nodiscard]] VkDevice vk_device() noexcept
{
    return vulkan::device().device;
}

/// a times b, both column-major 4 x 4.
[[nodiscard]] std::array<float, 16> multiply( const std::array<float, 16> &a,
                                              const float *b ) noexcept
{
    std::array<float, 16> out{};
    for( std::size_t column = 0; column < 4; ++column ) {
        for( std::size_t row = 0; row < 4; ++row ) {
            float sum = 0.0F;
            for( std::size_t k = 0; k < 4; ++k ) {
                sum += a[k * 4 + row] * b[column * 4 + k];
            }
            out[column * 4 + row] = sum;
        }
    }
    return out;
}

/// From GL's clip space (y up) to the image's: y down, depth 0 to 1, then
/// turned as the
/// surface is (context.cpp's to_image, in clip space: a quarter turn takes
/// the screen's (x, y) to the image's (-y, x)).
[[nodiscard]] std::array<float, 16>
to_image_space( VkSurfaceTransformFlagBitsKHR transform ) noexcept
{
    // Column-major: out[column * 4 + row]. Rows give the image's x and y
    // from the screen's x and (flipped) y.
    float xx = 1.0F;
    float xy = 0.0F;
    float yx = 0.0F;
    float yy = -1.0F; // y down
    switch( transform ) {
        case VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR:
            // image x = -screen y (down) = gl y; image y = screen x
            xx = 0.0F;
            xy = 1.0F;
            yx = 1.0F;
            yy = 0.0F;
            break;
        case VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR:
            xx = -1.0F;
            yy = 1.0F;
            break;
        case VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR:
            // image x = screen y (down) = -gl y; image y = -screen x
            xx = 0.0F;
            xy = -1.0F;
            yx = -1.0F;
            yy = 0.0F;
            break;
        default:
            break;
    }
    // Depth: GL's -1 to 1 into Vulkan's 0 to 1 (z' = z / 2 + w / 2).
    return {
        xx, yx, 0.0F, 0.0F, xy, yy, 0.0F, 0.0F, 0.0F, 0.0F, 0.5F, 0.0F, 0.0F, 0.0F, 0.5F, 1.0F
    };
}

void destroy_pipeline() noexcept
{
    if( g_shared.pipeline != VK_NULL_HANDLE ) {
        vkDestroyPipeline( vk_device(), g_shared.pipeline, nullptr );
    }
    g_shared.pipeline = VK_NULL_HANDLE;
    g_shared.format = VK_FORMAT_UNDEFINED;
}

[[nodiscard]] VkShaderModule shader( std::span<const std::uint32_t> words ) noexcept
{
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = words.size_bytes();
    info.pCode = words.data();
    VkShaderModule module = VK_NULL_HANDLE;
    if( vkCreateShaderModule( vk_device(), &info, nullptr, &module ) != VK_SUCCESS ) {
        return VK_NULL_HANDLE;
    }
    return module;
}

/// The pipeline for `format`, made again when the frame's format differs.
[[nodiscard]] bool pipeline_for( VkFormat format ) noexcept
{
    if( g_shared.pipeline != VK_NULL_HANDLE && g_shared.format == format ) {
        return true;
    }
    if( g_shared.layout == VK_NULL_HANDLE ) {
        VkDescriptorSetLayout sets = vulkan::texture_layout();
        if( sets == VK_NULL_HANDLE ) {
            return false;
        }
        VkPushConstantRange push{};
        push.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        push.size = sizeof( float ) * 16;
        VkPipelineLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        info.setLayoutCount = 1;
        info.pSetLayouts = &sets;
        info.pushConstantRangeCount = 1;
        info.pPushConstantRanges = &push;
        if( vkCreatePipelineLayout( vk_device(), &info, nullptr, &g_shared.layout ) !=
            VK_SUCCESS ) {
            g_shared.layout = VK_NULL_HANDLE;
            return false;
        }
    }
    // A pipeline for another format may still be drawn with by a frame on
    // the GPU: the device is waited for, which happens only when the
    // surface's format changes.
    if( g_shared.pipeline != VK_NULL_HANDLE ) {
        static_cast<void>( vkDeviceWaitIdle( vk_device() ) );
        destroy_pipeline();
    }

    VkShaderModule vertex = shader( detail::sprite_vertex_spirv() );
    VkShaderModule pixel = shader( detail::sprite_pixel_spirv() );
    std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertex;
    stages[0].pName = "vertex_main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = pixel;
    stages[1].pName = "pixel_main";

    VkVertexInputBindingDescription binding{};
    binding.stride = sizeof( SpriteVertex );
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    // x, y; u, v; the colour, a byte a channel read as 0 to 1.
    const std::array<VkVertexInputAttributeDescription, 3> attributes = {
        VkVertexInputAttributeDescription{ 0, 0, VK_FORMAT_R32G32_SFLOAT, 0 },
        VkVertexInputAttributeDescription{ 1, 0, VK_FORMAT_R32G32_SFLOAT,
                                           offsetof( SpriteVertex, u ) },
        VkVertexInputAttributeDescription{ 2, 0, VK_FORMAT_R8G8B8A8_UNORM,
                                           offsetof( SpriteVertex, color ) }
    };
    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    input.vertexBindingDescriptionCount = 1;
    input.pVertexBindingDescriptions = &binding;
    input.vertexAttributeDescriptionCount = static_cast<std::uint32_t>( attributes.size() );
    input.pVertexAttributeDescriptions = attributes.data();

    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;

    // Quads face either way once a TopLeft camera flips y: nothing culled.
    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0F;

    VkPipelineMultisampleStateCreateInfo multisample{};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    // Straight alpha, as glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA ):
    // the same factors for colour and alpha.
    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.colorBlendOp = VK_BLEND_OP_ADD;
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.alphaBlendOp = VK_BLEND_OP_ADD;
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                           VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blending{};
    blending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blending.attachmentCount = 1;
    blending.pAttachments = &blend;

    const std::array<VkDynamicState, 2> dynamics = { VK_DYNAMIC_STATE_VIEWPORT,
                                                     VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = static_cast<std::uint32_t>( dynamics.size() );
    dynamic.pDynamicStates = dynamics.data();

    VkPipelineRenderingCreateInfo rendering{};
    rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &format;

    VkGraphicsPipelineCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    info.pNext = &rendering;
    info.stageCount = static_cast<std::uint32_t>( stages.size() );
    info.pStages = stages.data();
    info.pVertexInputState = &input;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &multisample;
    info.pColorBlendState = &blending;
    info.pDynamicState = &dynamic;
    info.layout = g_shared.layout;
    const bool made = vertex != VK_NULL_HANDLE && pixel != VK_NULL_HANDLE &&
                      vkCreateGraphicsPipelines( vk_device(), VK_NULL_HANDLE, 1, &info, nullptr,
                                                 &g_shared.pipeline ) == VK_SUCCESS;
    if( vertex != VK_NULL_HANDLE ) {
        vkDestroyShaderModule( vk_device(), vertex, nullptr );
    }
    if( pixel != VK_NULL_HANDLE ) {
        vkDestroyShaderModule( vk_device(), pixel, nullptr );
    }
    if( !made ) {
        g_shared.pipeline = VK_NULL_HANDLE;
        return false;
    }
    g_shared.format = format;
    return true;
}

/// The index buffer covering `sprites` quads: made again, bigger, when a
/// batch needs more (the old one retired).
[[nodiscard]] bool indices_for( std::size_t sprites ) noexcept
{
    if( g_shared.indices != VK_NULL_HANDLE && g_shared.index_sprites >= sprites ) {
        return true;
    }
    const VkDeviceSize bytes = sprites * k_indices_per_sprite * sizeof( std::uint16_t );
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = bytes;
    info.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkBuffer buffer = VK_NULL_HANDLE;
    if( vkCreateBuffer( vk_device(), &info, nullptr, &buffer ) != VK_SUCCESS ) {
        return false;
    }
    VkMemoryRequirements needs{};
    vkGetBufferMemoryRequirements( vk_device(), buffer, &needs );
    // Written once by the host: a phone's memory is the GPU's too.
    const auto type =
        vulkan::memory_type( needs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT );
    VkMemoryAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate.allocationSize = needs.size;
    allocate.memoryTypeIndex = type.value_or( 0 );
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void *mapped = nullptr;
    if( !type || vkAllocateMemory( vk_device(), &allocate, nullptr, &memory ) != VK_SUCCESS ||
        vkBindBufferMemory( vk_device(), buffer, memory, 0 ) != VK_SUCCESS ||
        vkMapMemory( vk_device(), memory, 0, VK_WHOLE_SIZE, 0, &mapped ) != VK_SUCCESS ) {
        if( memory != VK_NULL_HANDLE ) {
            vkFreeMemory( vk_device(), memory, nullptr );
        }
        vkDestroyBuffer( vk_device(), buffer, nullptr );
        return false;
    }
    // Quad N is always the same six: its corners 0 1 2, 0 2 3.
    auto *out = static_cast<std::uint16_t *>( mapped );
    for( std::size_t sprite = 0; sprite < sprites; ++sprite ) {
        const auto base = static_cast<std::uint16_t>( sprite * k_vertices_per_sprite );
        const std::array<std::uint16_t, k_indices_per_sprite> quad = {
            base, static_cast<std::uint16_t>( base + 1 ), static_cast<std::uint16_t>( base + 2 ),
            base, static_cast<std::uint16_t>( base + 2 ), static_cast<std::uint16_t>( base + 3 )
        };
        std::memcpy( out + sprite * k_indices_per_sprite, quad.data(),
                     quad.size() * sizeof( std::uint16_t ) );
    }
    vkUnmapMemory( vk_device(), memory );
    if( g_shared.indices != VK_NULL_HANDLE ) {
        vulkan::retire( { .memory = g_shared.index_memory, .buffer = g_shared.indices } );
    }
    g_shared.indices = buffer;
    g_shared.index_memory = memory;
    g_shared.index_sprites = sprites;
    return true;
}

} // namespace

namespace vulkan
{

void destroy_sprite_pipelines() noexcept
{
    if( vk_device() == VK_NULL_HANDLE ) {
        g_shared = {};
        return;
    }
    destroy_pipeline();
    if( g_shared.layout != VK_NULL_HANDLE ) {
        vkDestroyPipelineLayout( vk_device(), g_shared.layout, nullptr );
    }
    if( g_shared.indices != VK_NULL_HANDLE ) {
        vkDestroyBuffer( vk_device(), g_shared.indices, nullptr );
        vkFreeMemory( vk_device(), g_shared.index_memory, nullptr );
    }
    g_shared = {};
}

} // namespace vulkan

bool SpriteBatch::allocate_gpu_objects() noexcept
{
    destroy_gpu_objects();
    if( vk_device() == VK_NULL_HANDLE || !indices_for( maximum_sprites_ ) ) {
        return false;
    }
    g_shared.serial = Context::latest_serial();
    // Tokens: the objects are shared (see the top).
    program_ = 1;
    vertex_buffer_ = 1;
    index_buffer_ = 1;
    return true;
}

bool SpriteBatch::set_projection( const OrthographicCamera &camera ) noexcept
{
    if( program_ == 0 ) {
        return false;
    }
    const vulkan::Target target = vulkan::drawing_target();
    if( target.commands == VK_NULL_HANDLE ) {
        return false;
    }
    g_projection = multiply( to_image_space( target.transform ), camera.combined().data() );
    g_clipped = false;
    return true;
}

void SpriteBatch::flush() noexcept
{
    if( sprite_count_ == 0 || active_texture_ == nullptr ) {
        vertices_.clear();
        sprite_count_ = 0;
        return;
    }
    if( program_ == 0 || vertex_buffer_ == 0 ) {
        return;
    }
    const vulkan::Target target = vulkan::drawing_target();
    VkDescriptorSet set = active_texture_->context_serial_ == Context::latest_serial()
                              ? vulkan::texture_set( active_texture_->handle_ )
                              : VK_NULL_HANDLE;
    const std::size_t bytes = vertices_.size() * sizeof( SpriteVertex );
    const vulkan::StagedBytes staged = target.commands != VK_NULL_HANDLE && set != VK_NULL_HANDLE
                                           ? vulkan::stage( bytes )
                                           : vulkan::StagedBytes{};
    if( staged.mapped == nullptr || !pipeline_for( target.format ) ||
        !indices_for( sprite_count_ ) ) {
        // Nothing to draw into, or with: what was queued is dropped, as a
        // lost GL context drops it.
        vertices_.clear();
        sprite_count_ = 0;
        return;
    }
    std::memcpy( staged.mapped, vertices_.data(), bytes );

    VkCommandBuffer commands = target.commands;
    vkCmdBindPipeline( commands, VK_PIPELINE_BIND_POINT_GRAPHICS, g_shared.pipeline );
    const VkViewport viewport{ 0.0F,
                               0.0F,
                               static_cast<float>( target.extent.width ),
                               static_cast<float>( target.extent.height ),
                               0.0F,
                               1.0F };
    vkCmdSetViewport( commands, 0, 1, &viewport );
    VkRect2D scissor{ { 0, 0 }, target.extent };
    if( g_clipped ) {
        // From the bottom (GL's way, as the GUI gives it) to the top.
        scissor =
            vulkan::screen_to_image( g_clip_x, target.screen_height - g_clip_y - g_clip_height,
                                     g_clip_width, g_clip_height );
    }
    vkCmdSetScissor( commands, 0, 1, &scissor );
    vkCmdPushConstants( commands, g_shared.layout, VK_SHADER_STAGE_VERTEX_BIT, 0,
                        static_cast<std::uint32_t>( g_projection.size() * sizeof( float ) ),
                        g_projection.data() );
    vkCmdBindDescriptorSets( commands, VK_PIPELINE_BIND_POINT_GRAPHICS, g_shared.layout, 0, 1, &set,
                             0, nullptr );
    const VkDeviceSize offset = staged.offset;
    vkCmdBindVertexBuffers( commands, 0, 1, &staged.buffer, &offset );
    vkCmdBindIndexBuffer( commands, g_shared.indices, 0, VK_INDEX_TYPE_UINT16 );
    vkCmdDrawIndexed( commands, static_cast<std::uint32_t>( sprite_count_ * k_indices_per_sprite ),
                      1, 0, 0, 0 );

    vertices_.clear();
    sprite_count_ = 0;
}

void SpriteBatch::apply_clip( int x, int y, int width, int height ) noexcept
{
    // Kept for the next flush's scissor; a negative width is "no clip".
    g_clipped = width >= 0;
    g_clip_x = x;
    g_clip_y = y;
    g_clip_width = std::max( 0, width );
    g_clip_height = std::max( 0, height );
}

void SpriteBatch::destroy_gpu_objects() noexcept
{
    // The shared objects stay for the other batches; they go with the device.
    vertex_buffer_ = 0;
    index_buffer_ = 0;
    program_ = 0;
    projection_uniform_ = -1;
    texture_uniform_ = -1;
}

void SpriteBatch::release() noexcept
{
    destroy_gpu_objects();
    discard_queue();
}

void SpriteBatch::invalidate() noexcept
{
    destroy_gpu_objects();
    invalidated_ = true;
    discard_queue();
}

void SpriteBatch::destroy() noexcept
{
    destroy_gpu_objects();
    vertices_.clear();
    vertices_.shrink_to_fit();
    maximum_sprites_ = 0;
    sprite_count_ = 0;
    active_texture_ = nullptr;
    drawing_ = false;
    invalidated_ = false;
}

bool SpriteBatch::valid() const noexcept
{
    // Made under this device: one made before a loss is not.
    return program_ != 0 && vertex_buffer_ != 0 && index_buffer_ != 0 && !invalidated_ &&
           g_shared.serial == Context::latest_serial() && g_shared.indices != VK_NULL_HANDLE;
}

} // namespace sq::graphics
