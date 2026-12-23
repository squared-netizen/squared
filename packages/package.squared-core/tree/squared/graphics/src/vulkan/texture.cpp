// The GPU half of Texture for the Vulkan backend (docs/plans/vulkan-drawing.md,
// Sprint 2).
//
// A texture is a VkImage with its own memory and view, and one descriptor
// set (image and sampler) that the sprite batch binds to draw it. Texture's
// handle_ is an index into the table of those here, so the public header
// is the gles backend's. Rgba8 is R8G8B8A8_UNORM; Alpha8 is R8_UNORM viewed
// as (1, 1, 1, r), white with that alpha, as the gles backend's swizzle, so
// the sprite shader's colour tints it.
//
// Pixels go up through the frame's staging memory and upload command
// buffer (src/vulkan/resources.cpp). An image replaced or destroyed waits
// for the frames that may read it. Samplers are shared, one for each pair
// of filters and wraps in use. A change of sampling makes a new set and
// retires the old, since a frame on the GPU may be reading it.
//
// The policy and bookkeeping live in src/common/texture_common.cpp, shared
// by every backend.

module;

#include <vulkan/vulkan.h>

module sq.graphics;

import :src.vulkan.device;
import std;

namespace sq::graphics
{

namespace
{

/// One texture's Vulkan objects; `image` null for a free slot.
struct Image final
{
        VkImage image{ VK_NULL_HANDLE };
        VkDeviceMemory memory{ VK_NULL_HANDLE };
        VkImageView view{ VK_NULL_HANDLE };
        VkDescriptorPool pool{ VK_NULL_HANDLE }; // the set's own
        VkDescriptorSet set{ VK_NULL_HANDLE };
        VkSampler sampler{ VK_NULL_HANDLE }; // what the set holds
        int width{ 0 };
        int height{ 0 };
        TextureFormat format{ TextureFormat::Rgba8 };
};

/// Sets a descriptor pool holds; pools are added as textures need them.
constexpr std::uint32_t k_sets_a_pool = 64;

/// Samplers: one for each minification, magnification, and horizontal and
/// vertical wrap.
constexpr std::size_t k_filters = 2;
constexpr std::size_t k_wraps = 3;
constexpr std::size_t k_samplers = k_filters * k_filters * k_wraps * k_wraps;

struct Textures final
{
        // Index 0 stays empty once there are any: handle_ 0 is "no object".
        std::vector<Image> images;
        std::vector<unsigned int> free;
        std::vector<VkDescriptorPool> pools;
        VkDescriptorSetLayout layout{ VK_NULL_HANDLE };
        std::array<VkSampler, k_samplers> samplers{};
};

Textures g_textures;

[[nodiscard]] VkDevice vk_device() noexcept
{
    return vulkan::device().device;
}

[[nodiscard]] Image *image_of( unsigned int handle ) noexcept
{
    if( handle == 0 || handle >= g_textures.images.size() ||
        g_textures.images[handle].image == VK_NULL_HANDLE ) {
        return nullptr;
    }
    return &g_textures.images[handle];
}

[[nodiscard]] VkFormat to_vk_format( TextureFormat format ) noexcept
{
    return format == TextureFormat::Alpha8 ? VK_FORMAT_R8_UNORM : VK_FORMAT_R8G8B8A8_UNORM;
}

[[nodiscard]] std::size_t bytes_a_texel( TextureFormat format ) noexcept
{
    return format == TextureFormat::Alpha8 ? 1 : 4;
}

[[nodiscard]] VkFilter to_vk_filter( TextureFilter filter ) noexcept
{
    return filter == TextureFilter::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
}

[[nodiscard]] VkSamplerAddressMode to_vk_wrap( TextureWrap wrap ) noexcept
{
    switch( wrap ) {
        case TextureWrap::ClampToEdge:
            return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        case TextureWrap::Repeat:
            return VK_SAMPLER_ADDRESS_MODE_REPEAT;
        case TextureWrap::MirroredRepeat:
            return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
    }
    return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
}

[[nodiscard]] std::size_t wrap_index( TextureWrap wrap ) noexcept
{
    switch( wrap ) {
        case TextureWrap::ClampToEdge:
            return 0;
        case TextureWrap::Repeat:
            return 1;
        case TextureWrap::MirroredRepeat:
            return 2;
    }
    return 0;
}

/// The shared sampler for these filters and wraps, made the first time.
[[nodiscard]] VkSampler sampler( TextureFilter minification, TextureFilter magnification,
                                 TextureWrap horizontal, TextureWrap vertical ) noexcept
{
    const std::size_t index = ( ( ( minification == TextureFilter::Linear ? 1U : 0U ) * k_filters +
                                  ( magnification == TextureFilter::Linear ? 1U : 0U ) ) *
                                    k_wraps +
                                wrap_index( horizontal ) ) *
                                  k_wraps +
                              wrap_index( vertical );
    VkSampler &made = g_textures.samplers[index];
    if( made != VK_NULL_HANDLE ) {
        return made;
    }
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.minFilter = to_vk_filter( minification );
    info.magFilter = to_vk_filter( magnification );
    // One level, as the gles backend makes: no mipmaps.
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = to_vk_wrap( horizontal );
    info.addressModeV = to_vk_wrap( vertical );
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.maxLod = 0.0F;
    if( vkCreateSampler( vk_device(), &info, nullptr, &made ) != VK_SUCCESS ) {
        made = VK_NULL_HANDLE;
    }
    return made;
}

/// A descriptor set of texture_layout(), from a pool with room.
[[nodiscard]] std::pair<VkDescriptorPool, VkDescriptorSet> allocate_set() noexcept
{
    VkDescriptorSetLayout layout = vulkan::texture_layout();
    if( layout == VK_NULL_HANDLE ) {
        return {};
    }
    for( VkDescriptorPool pool : g_textures.pools ) {
        VkDescriptorSetAllocateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        info.descriptorPool = pool;
        info.descriptorSetCount = 1;
        info.pSetLayouts = &layout;
        VkDescriptorSet set = VK_NULL_HANDLE;
        if( vkAllocateDescriptorSets( vk_device(), &info, &set ) == VK_SUCCESS ) {
            return { pool, set };
        }
    }
    const std::array<VkDescriptorPoolSize, 2> sizes = {
        VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, k_sets_a_pool },
        VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_SAMPLER, k_sets_a_pool }
    };
    VkDescriptorPoolCreateInfo make{};
    make.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    make.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    make.maxSets = k_sets_a_pool;
    make.poolSizeCount = static_cast<std::uint32_t>( sizes.size() );
    make.pPoolSizes = sizes.data();
    VkDescriptorPool pool = VK_NULL_HANDLE;
    if( vkCreateDescriptorPool( vk_device(), &make, nullptr, &pool ) != VK_SUCCESS ) {
        return {};
    }
    g_textures.pools.push_back( pool );
    VkDescriptorSetAllocateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    info.descriptorPool = pool;
    info.descriptorSetCount = 1;
    info.pSetLayouts = &layout;
    VkDescriptorSet set = VK_NULL_HANDLE;
    if( vkAllocateDescriptorSets( vk_device(), &info, &set ) != VK_SUCCESS ) {
        return {};
    }
    return { pool, set };
}

/// Point `image` at `with`: a new set, the old one retired (a frame on the
/// GPU may be drawing with it). Nothing when it already holds it.
[[nodiscard]] bool write_set( Image &image, VkSampler with ) noexcept
{
    if( with == VK_NULL_HANDLE ) {
        return false;
    }
    if( image.set != VK_NULL_HANDLE && image.sampler == with ) {
        return true;
    }
    const auto [pool, set] = allocate_set();
    if( set == VK_NULL_HANDLE ) {
        return false;
    }
    VkDescriptorImageInfo picture{};
    picture.imageView = image.view;
    picture.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorImageInfo sampling{};
    sampling.sampler = with;
    std::array<VkWriteDescriptorSet, 2> writes{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = set;
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[0].pImageInfo = &picture;
    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = set;
    writes[1].dstBinding = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    writes[1].pImageInfo = &sampling;
    vkUpdateDescriptorSets( vk_device(), static_cast<std::uint32_t>( writes.size() ), writes.data(),
                            0, nullptr );
    if( image.set != VK_NULL_HANDLE ) {
        vulkan::retire( { .pool = image.pool, .set = image.set } );
    }
    image.pool = pool;
    image.set = set;
    image.sampler = with;
    return true;
}

/// The image's objects, to be destroyed once no frame reads them.
void retire_image( Image &image ) noexcept
{
    vulkan::retire( { .image = image.image,
                      .view = image.view,
                      .memory = image.memory,
                      .pool = image.pool,
                      .set = image.set } );
    image = {};
}

/// A new image of `format` and size, its memory and view; nothing on failure.
[[nodiscard]] bool make_image( Image &image, TextureFormat format, int width, int height ) noexcept
{
    VkImageCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = to_vk_format( format );
    info.extent = { static_cast<std::uint32_t>( width ), static_cast<std::uint32_t>( height ), 1 };
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    // TRANSFER_SRC: read back by the tests, and copied from by a render
    // target later (Sprint 5).
    info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                 VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    Image made;
    made.width = width;
    made.height = height;
    made.format = format;
    if( vkCreateImage( vk_device(), &info, nullptr, &made.image ) != VK_SUCCESS ) {
        return false;
    }
    VkMemoryRequirements needs{};
    vkGetImageMemoryRequirements( vk_device(), made.image, &needs );
    auto type = vulkan::memory_type( needs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT );
    if( !type ) {
        type = vulkan::memory_type( needs.memoryTypeBits, 0 );
    }
    VkMemoryAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate.allocationSize = needs.size;
    allocate.memoryTypeIndex = type.value_or( 0 );
    if( !type || vkAllocateMemory( vk_device(), &allocate, nullptr, &made.memory ) != VK_SUCCESS ||
        vkBindImageMemory( vk_device(), made.image, made.memory, 0 ) != VK_SUCCESS ) {
        if( made.memory != VK_NULL_HANDLE ) {
            vkFreeMemory( vk_device(), made.memory, nullptr );
        }
        vkDestroyImage( vk_device(), made.image, nullptr );
        return false;
    }
    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = made.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = info.format;
    if( format == TextureFormat::Alpha8 ) {
        view.components = { VK_COMPONENT_SWIZZLE_ONE, VK_COMPONENT_SWIZZLE_ONE,
                            VK_COMPONENT_SWIZZLE_ONE, VK_COMPONENT_SWIZZLE_R };
    }
    view.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    if( vkCreateImageView( vk_device(), &view, nullptr, &made.view ) != VK_SUCCESS ) {
        vkFreeMemory( vk_device(), made.memory, nullptr );
        vkDestroyImage( vk_device(), made.image, nullptr );
        return false;
    }
    image = made;
    return true;
}

/// Copy a rectangle of `pixels` (rows `stride` texels apart) into the
/// image, through staging, in the recording frame's uploads. The image is
/// in `from` (UNDEFINED for a new one, whose old texels are not wanted) and
/// is left ready to sample.
[[nodiscard]] bool copy_in( const Image &image, VkImageLayout from, int x, int y, int width,
                            int height, const std::uint8_t *pixels, int stride ) noexcept
{
    const std::size_t texel = bytes_a_texel( image.format );
    const std::size_t row = static_cast<std::size_t>( width ) * texel;
    const std::size_t bytes = row * static_cast<std::size_t>( height );
    VkCommandBuffer commands = vulkan::upload_commands();
    const vulkan::StagedBytes staged = vulkan::stage( bytes );
    if( commands == VK_NULL_HANDLE || staged.mapped == nullptr ) {
        return false;
    }
    // Packed rows in staging: the copy reads them tightly.
    const std::size_t source_row = static_cast<std::size_t>( stride ) * texel;
    for( int r = 0; r < height; ++r ) {
        std::memcpy( staged.mapped + static_cast<std::size_t>( r ) * row,
                     pixels + static_cast<std::size_t>( r ) * source_row, row );
    }

    // Waits for frames already sent that sample it (write after read), and
    // for nothing when it is new.
    vulkan::image_barrier( commands, image.image, from, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           from == VK_IMAGE_LAYOUT_UNDEFINED
                               ? VK_PIPELINE_STAGE_2_NONE
                               : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                           0, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT );
    VkBufferImageCopy copy{};
    copy.bufferOffset = staged.offset;
    copy.bufferRowLength = 0; // tightly packed
    copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    copy.imageOffset = { x, y, 0 };
    copy.imageExtent = { static_cast<std::uint32_t>( width ), static_cast<std::uint32_t>( height ),
                         1 };
    vkCmdCopyBufferToImage( commands, staged.buffer, image.image,
                            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy );
    vulkan::image_barrier( commands, image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                           VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                           VK_ACCESS_2_SHADER_SAMPLED_READ_BIT );
    return true;
}

} // namespace

namespace vulkan
{

VkDescriptorSetLayout texture_layout() noexcept
{
    if( g_textures.layout != VK_NULL_HANDLE || vk_device() == VK_NULL_HANDLE ) {
        return g_textures.layout;
    }
    std::array<VkDescriptorSetLayoutBinding, 2> bindings{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    info.bindingCount = static_cast<std::uint32_t>( bindings.size() );
    info.pBindings = bindings.data();
    if( vkCreateDescriptorSetLayout( vk_device(), &info, nullptr, &g_textures.layout ) !=
        VK_SUCCESS ) {
        g_textures.layout = VK_NULL_HANDLE;
    }
    return g_textures.layout;
}

VkDescriptorSet texture_set( unsigned int handle ) noexcept
{
    const Image *image = image_of( handle );
    return image != nullptr ? image->set : VK_NULL_HANDLE;
}

void destroy_textures() noexcept
{
    VkDevice device = sq::graphics::vk_device();
    if( device == VK_NULL_HANDLE ) {
        g_textures = {};
        return;
    }
    for( Image &image : g_textures.images ) {
        if( image.view != VK_NULL_HANDLE ) {
            vkDestroyImageView( device, image.view, nullptr );
        }
        if( image.image != VK_NULL_HANDLE ) {
            vkDestroyImage( device, image.image, nullptr );
        }
        if( image.memory != VK_NULL_HANDLE ) {
            vkFreeMemory( device, image.memory, nullptr );
        }
    }
    // A pool's sets go with it.
    for( VkDescriptorPool pool : g_textures.pools ) {
        vkDestroyDescriptorPool( device, pool, nullptr );
    }
    for( VkSampler sampler : g_textures.samplers ) {
        if( sampler != VK_NULL_HANDLE ) {
            vkDestroySampler( device, sampler, nullptr );
        }
    }
    if( g_textures.layout != VK_NULL_HANDLE ) {
        vkDestroyDescriptorSetLayout( device, g_textures.layout, nullptr );
    }
    g_textures = {};
}

} // namespace vulkan

namespace detail
{

// Tests only, through extern "C++" (a test declares these itself, outside
// the module): the table slot the last made image took, and an image's
// texels read back, waiting for the device. Not in the public header.
extern "C++" {
unsigned int g_vulkan_last_image = 0;

bool vulkan_read_image( unsigned int handle, std::vector<std::uint8_t> &texels ) noexcept
{
    const Image *image = image_of( handle );
    if( image == nullptr ) {
        return false;
    }
    const std::size_t bytes = static_cast<std::size_t>( image->width ) *
                              static_cast<std::size_t>( image->height ) *
                              bytes_a_texel( image->format );
    VkCommandBuffer commands = vulkan::upload_commands();
    const vulkan::StagedBytes staged = vulkan::stage( bytes );
    if( commands == VK_NULL_HANDLE || staged.mapped == nullptr ) {
        return false;
    }
    // Staging is written by the host and read by copies; here a copy writes
    // it and the host reads, once the device is idle.
    vulkan::image_barrier( commands, image->image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT,
                           VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT );
    VkBufferImageCopy copy{};
    copy.bufferOffset = staged.offset;
    copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    copy.imageExtent = { static_cast<std::uint32_t>( image->width ),
                         static_cast<std::uint32_t>( image->height ), 1 };
    vkCmdCopyImageToBuffer( commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                            staged.buffer, 1, &copy );
    vulkan::image_barrier( commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                           0, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                           VK_ACCESS_2_SHADER_SAMPLED_READ_BIT );
    VkMemoryBarrier2 to_host{};
    to_host.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    to_host.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    to_host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dependency{};
    dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &to_host;
    vulkan::device().barrier2( commands, &dependency );
    if( !vulkan::submit_and_wait() ) {
        return false;
    }
    texels.assign( reinterpret_cast<const std::uint8_t *>( staged.mapped ),
                   reinterpret_cast<const std::uint8_t *>( staged.mapped ) + bytes );
    return true;
}
} // extern "C++"

} // namespace detail

namespace
{

/// Put `pixels` in the image `handle` names, made again when its format or
/// size differs (the old one retired), or in a new slot. `serial` is the
/// device's the slot belongs to; one of an earlier device is not reused.
[[nodiscard]] bool upload_image( unsigned int &handle, std::uint64_t serial, TextureFormat format,
                                 int width, int height, const std::uint8_t *pixels ) noexcept
{
    if( width <= 0 || height <= 0 || pixels == nullptr || vk_device() == VK_NULL_HANDLE ) {
        return false;
    }
    if( serial != Context::latest_serial() ) {
        handle = 0;
    }
    Image *image = image_of( handle );
    if( image != nullptr && image->format == format && image->width == width &&
        image->height == height ) {
        return copy_in( *image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 0, width, height,
                        pixels, width );
    }
    Image made;
    if( !make_image( made, format, width, height ) ) {
        return false;
    }
    if( !copy_in( made, VK_IMAGE_LAYOUT_UNDEFINED, 0, 0, width, height, pixels, width ) ) {
        retire_image( made );
        return false;
    }
    if( image != nullptr ) {
        retire_image( *image ); // a frame on the GPU may still draw it
    } else if( !g_textures.free.empty() ) {
        handle = g_textures.free.back();
        g_textures.free.pop_back();
    } else {
        if( g_textures.images.empty() ) {
            g_textures.images.emplace_back(); // slot 0, never used
        }
        handle = static_cast<unsigned int>( g_textures.images.size() );
        g_textures.images.emplace_back();
    }
    g_textures.images[handle] = made;
    detail::g_vulkan_last_image = handle;
    return true;
}

} // namespace

bool Texture::upload_rgba( int width, int height, const std::uint8_t *pixels ) noexcept
{
    if( !upload_image( handle_, context_serial_, TextureFormat::Rgba8, width, height, pixels ) ) {
        return false;
    }
    width_ = width;
    height_ = height;
    invalidated_ = false;
    format_ = TextureFormat::Rgba8;
    context_serial_ = Context::latest_serial();
    ++content_generation_;
    apply_sampling();
    return vulkan::texture_set( handle_ ) != VK_NULL_HANDLE;
}

bool Texture::upload_alpha( int width, int height, const std::uint8_t *pixels ) noexcept
{
    if( !upload_image( handle_, context_serial_, TextureFormat::Alpha8, width, height, pixels ) ) {
        return false;
    }
    width_ = width;
    height_ = height;
    invalidated_ = false;
    format_ = TextureFormat::Alpha8;
    context_serial_ = Context::latest_serial();
    ++content_generation_;
    apply_sampling();
    return vulkan::texture_set( handle_ ) != VK_NULL_HANDLE;
}

void Texture::update_backend( int x, int y, int width, int height, const std::uint8_t *pixels,
                              int stride ) noexcept
{
    const Image *image = image_of( handle_ );
    if( image == nullptr || context_serial_ != Context::latest_serial() ) {
        return;
    }
    static_cast<void>( copy_in( *image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, x, y, width,
                                height, pixels, stride ) );
}

void Texture::apply_sampling() noexcept
{
    Image *image = image_of( handle_ );
    if( image == nullptr || context_serial_ != Context::latest_serial() ) {
        return;
    }
    static_cast<void>( write_set(
        *image, sampler( minification_, magnification_, horizontal_wrap_, vertical_wrap_ ) ) );
}

void Texture::destroy_backend_object() noexcept
{
    // Only a slot of this device: after a device was lost the table was
    // cleared, and the number may be another texture's now.
    if( context_serial_ == Context::latest_serial() ) {
        if( Image *image = image_of( handle_ ) ) {
            retire_image( *image );
            g_textures.free.push_back( handle_ );
        }
    }
    handle_ = 0;
}

void Texture::destroy() noexcept
{
    destroy_backend_object();
    width_ = 0;
    height_ = 0;
    pixels_.clear();
    pixels_.shrink_to_fit();
    invalidated_ = false;
    ++content_generation_;
}

void Texture::set_filter( TextureFilter minification, TextureFilter magnification ) noexcept
{
    minification_ = minification;
    magnification_ = magnification;
    apply_sampling();
}

void Texture::set_wrap( TextureWrap horizontal, TextureWrap vertical ) noexcept
{
    horizontal_wrap_ = horizontal;
    vertical_wrap_ = vertical;
    apply_sampling();
}

void Texture::bind( unsigned int unit ) const noexcept
{
    // Vulkan binds a texture's set in the sprite batch's commands
    // (vulkan::texture_set); there is no unit to bind it to here.
    static_cast<void>( unit );
}

} // namespace sq::graphics
