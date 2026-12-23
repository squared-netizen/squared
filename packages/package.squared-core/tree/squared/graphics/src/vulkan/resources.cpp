// The Vulkan backend's uploads, and what waits to be destroyed
// (docs/plans/vulkan-drawing.md, Sprint 2).
//
// The frame's staging memory carries the sprite batch's vertices too: one
// stream a frame, written by the host and read once by the GPU.
//
// Copies into images go into the recording frame's upload command buffer,
// which present() submits just ahead of the frame's own: so every draw of
// that frame sees the new texels. Right for squared, whose atlases only
// add, and whose made-again textures are new images. Their bytes go through
// the frame's staging memory, host-visible, kept from frame to frame: one
// block, grown by another when a frame needs more, the extra given back
// when the frame comes round again.
//
// An object replaced or destroyed may still be read by a frame on the GPU,
// so it waits in the recording frame's list until that frame's fence says
// it finished.

module;

#include <vulkan/vulkan.h>

module sq.graphics;

import :src.vulkan.device;
import std;

namespace sq::graphics::vulkan
{

namespace
{

/// The first staging block of a frame: enough for a 256 x 256 RGBA atlas
/// page, or 2048 sprites' vertices, kept while the device lives (RAM
/// first: no bigger by default).
constexpr VkDeviceSize k_first_staging = VkDeviceSize{ 256 } * 256 * 4;

/// Most a frame keeps between uses: a frame that needed more than one
/// block keeps one block as big as all it used, up to this; past it (an
/// atlas made once) it goes back to the first size.
constexpr VkDeviceSize k_most_kept_staging = VkDeviceSize{ 1024 } * 1024;

[[nodiscard]] VkDeviceSize round_up( VkDeviceSize value, VkDeviceSize to ) noexcept
{
    return ( value + to - 1 ) / to * to;
}

void destroy_staging( Staging &staging ) noexcept
{
    VkDevice device = vulkan::device().device;
    if( staging.buffer != VK_NULL_HANDLE ) {
        vkDestroyBuffer( device, staging.buffer, nullptr );
    }
    if( staging.memory != VK_NULL_HANDLE ) {
        vkFreeMemory( device, staging.memory, nullptr ); // unmaps it too
    }
    staging = {};
}

[[nodiscard]] bool make_staging( Staging &staging, VkDeviceSize size ) noexcept
{
    VkDevice device = vulkan::device().device;
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = size;
    // Pixels up into images, the sprite batch's vertices, and a test's read
    // back down (TRANSFER_DST).
    info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                 VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if( vkCreateBuffer( device, &info, nullptr, &staging.buffer ) != VK_SUCCESS ) {
        staging = {};
        return false;
    }
    VkMemoryRequirements needs{};
    vkGetBufferMemoryRequirements( device, staging.buffer, &needs );
    const auto type = memory_type( needs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT );
    VkMemoryAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate.allocationSize = needs.size;
    allocate.memoryTypeIndex = type.value_or( 0 );
    void *mapped = nullptr;
    if( !type || vkAllocateMemory( device, &allocate, nullptr, &staging.memory ) != VK_SUCCESS ||
        vkBindBufferMemory( device, staging.buffer, staging.memory, 0 ) != VK_SUCCESS ||
        vkMapMemory( device, staging.memory, 0, VK_WHOLE_SIZE, 0, &mapped ) != VK_SUCCESS ) {
        destroy_staging( staging );
        return false;
    }
    staging.mapped = static_cast<std::byte *>( mapped );
    staging.size = size;
    staging.used = 0;
    return true;
}

void destroy( const Retired &retired ) noexcept
{
    VkDevice device = vulkan::device().device;
    if( retired.set != VK_NULL_HANDLE && retired.pool != VK_NULL_HANDLE ) {
        static_cast<void>( vkFreeDescriptorSets( device, retired.pool, 1, &retired.set ) );
    }
    if( retired.view != VK_NULL_HANDLE ) {
        vkDestroyImageView( device, retired.view, nullptr );
    }
    if( retired.image != VK_NULL_HANDLE ) {
        vkDestroyImage( device, retired.image, nullptr );
    }
    if( retired.buffer != VK_NULL_HANDLE ) {
        vkDestroyBuffer( device, retired.buffer, nullptr );
    }
    if( retired.memory != VK_NULL_HANDLE ) {
        vkFreeMemory( device, retired.memory, nullptr );
    }
}

} // namespace

std::optional<std::uint32_t> memory_type( std::uint32_t allowed,
                                          VkMemoryPropertyFlags wanted ) noexcept
{
    const VkPhysicalDeviceMemoryProperties &memory = vulkan::device().memory;
    for( std::uint32_t i = 0; i < memory.memoryTypeCount; ++i ) {
        if( ( allowed & ( 1U << i ) ) != 0 &&
            ( memory.memoryTypes[i].propertyFlags & wanted ) == wanted ) {
            return i;
        }
    }
    return std::nullopt;
}

VkCommandBuffer upload_commands() noexcept
{
    Frame *frame = recording_frame();
    if( frame == nullptr ) {
        return VK_NULL_HANDLE;
    }
    if( !frame->uploading ) {
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if( vkBeginCommandBuffer( frame->uploads, &begin ) != VK_SUCCESS ) {
            return VK_NULL_HANDLE;
        }
        frame->uploading = true;
    }
    return frame->uploads;
}

StagedBytes stage( VkDeviceSize bytes ) noexcept
{
    Frame *frame = recording_frame();
    if( frame == nullptr || bytes == 0 ) {
        return {};
    }
    const VkDeviceSize alignment = vulkan::device().copy_alignment;
    if( !frame->staging.empty() ) {
        Staging &last = frame->staging.back();
        const VkDeviceSize offset = round_up( last.used, alignment );
        if( offset + bytes <= last.size ) {
            last.used = offset + bytes;
            return { last.buffer, offset, last.mapped + offset };
        }
    }
    // A new block: the first of its size, or twice the last, and at least
    // what is asked.
    const VkDeviceSize grown =
        frame->staging.empty() ? k_first_staging : frame->staging.back().size * 2;
    Staging staging;
    if( !make_staging( staging, std::max( grown, round_up( bytes, alignment ) ) ) ) {
        return {};
    }
    staging.used = bytes;
    frame->staging.push_back( staging );
    return { staging.buffer, 0, staging.mapped };
}

void retire( const Retired &retired ) noexcept
{
    Frame *frame = recording_frame();
    if( frame == nullptr ) {
        // No device: nothing it named still exists.
        return;
    }
    frame->retired.push_back( retired );
}

void reclaim( Frame &frame ) noexcept
{
    for( const Retired &retired : frame.retired ) {
        destroy( retired );
    }
    frame.retired.clear();
    if( frame.staging.size() > 1 ) {
        // One frame needed more than a block: the next likely does too, so
        // one block holds it all, unless that was a one-off past the most
        // kept.
        VkDeviceSize total = 0;
        for( Staging &staging : frame.staging ) {
            total += staging.size;
            destroy_staging( staging );
        }
        frame.staging.clear();
        Staging staging;
        if( make_staging( staging, total <= k_most_kept_staging ? total : k_first_staging ) ) {
            frame.staging.push_back( staging );
        }
    }
    if( !frame.staging.empty() ) {
        frame.staging.front().used = 0;
    }
}

void release_frame_memory( Frame &frame ) noexcept
{
    reclaim( frame );
    for( Staging &staging : frame.staging ) {
        destroy_staging( staging );
    }
    frame.staging.clear();
    frame.staging.shrink_to_fit();
    frame.retired.shrink_to_fit();
}

void image_barrier( VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to,
                    VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access,
                    VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access ) noexcept
{
    VkImageMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier.srcStageMask = src_stage;
    barrier.srcAccessMask = src_access;
    barrier.dstStageMask = dst_stage;
    barrier.dstAccessMask = dst_access;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    VkDependencyInfo dependency{};
    dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dependency.imageMemoryBarrierCount = 1;
    dependency.pImageMemoryBarriers = &barrier;
    vulkan::device().barrier2( commands, &dependency );
}

} // namespace sq::graphics::vulkan
