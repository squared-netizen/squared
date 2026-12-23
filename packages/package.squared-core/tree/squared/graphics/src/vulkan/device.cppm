// What the Vulkan backend's own files share, and nothing outside them:
// the device and its frames (src/vulkan/context.cpp), the uploads and what
// waits to be destroyed (src/vulkan/resources.cpp), and the images behind
// each Texture (src/vulkan/texture.cpp). docs/plans/vulkan-drawing.md,
// Sprint 2: the Context and the textures talk here, not through the
// public header.
//
// An internal partition: nothing in sq.graphics's interface imports it,
// and squared's build compiles it only when graphics is "vulkan"
// (build/squared.lua), so the other backends never see Vulkan's headers.

module;

#include <vulkan/vulkan.h>

module sq.graphics:src.vulkan.device;

import std;

namespace sq::graphics::vulkan
{

/// Frames recorded ahead of the GPU: two, the usual answer; each costs two
/// command buffers, a fence and a semaphore.
inline constexpr std::size_t k_frames_in_flight = 2;

/// A Vulkan object no longer used, destroyed once the frame that may still
/// read it has finished on the GPU (its fence). Any of them may be null.
struct Retired final
{
        VkImage image{ VK_NULL_HANDLE };
        VkImageView view{ VK_NULL_HANDLE };
        VkDeviceMemory memory{ VK_NULL_HANDLE };
        VkBuffer buffer{ VK_NULL_HANDLE };
        VkDescriptorPool pool{ VK_NULL_HANDLE }; // the set's own
        VkDescriptorSet set{ VK_NULL_HANDLE };
};

/// Host-visible memory pixels are copied through on their way to an image.
struct Staging final
{
        VkBuffer buffer{ VK_NULL_HANDLE };
        VkDeviceMemory memory{ VK_NULL_HANDLE };
        std::byte *mapped{ nullptr };
        VkDeviceSize size{ 0 };
        VkDeviceSize used{ 0 };
};

/// One frame in flight: what it records, what it waits on, and what it
/// holds until the GPU is done with it.
struct Frame final
{
        VkCommandPool pool{ VK_NULL_HANDLE };
        VkCommandBuffer commands{ VK_NULL_HANDLE }; // the frame's drawing
        VkCommandBuffer uploads{ VK_NULL_HANDLE };  // its copies, submitted first
        VkFence done{ VK_NULL_HANDLE };
        VkSemaphore acquired{ VK_NULL_HANDLE };
        /// Waited for and reset since its last submit: commands may be recorded.
        bool prepared{ false };
        /// `uploads` is begun and holds copies to submit.
        bool uploading{ false };
        std::vector<Retired> retired;
        std::vector<Staging> staging;
};

/// What lives as long as the device: across pause and resume.
struct Device final
{
        VkInstance instance{ VK_NULL_HANDLE };
        VkPhysicalDevice physical{ VK_NULL_HANDLE };
        VkDevice device{ VK_NULL_HANDLE };
        VkQueue queue{ VK_NULL_HANDLE };
        std::uint32_t family{ 0 };
        VkPhysicalDeviceMemoryProperties memory{};
        VkDeviceSize copy_alignment{ 16 };
        std::array<Frame, k_frames_in_flight> frames{};
        // Vulkan 1.3's commands: through vkGetDeviceProcAddr, since the
        // loader's stub at API 28 exports 1.1's only.
        PFN_vkCmdBeginRendering begin_rendering{ nullptr };
        PFN_vkCmdEndRendering end_rendering{ nullptr };
        PFN_vkCmdPipelineBarrier2 barrier2{ nullptr };
        PFN_vkQueueSubmit2 submit2{ nullptr };
};

// --- src/vulkan/context.cpp -------------------------------------------------

/// The device, made by Context::create; `device` is null while there is none.
[[nodiscard]] Device &device() noexcept;

/// The frame commands go into now: the open one, or the next to open. Waits
/// for its last use on the GPU first, and destroys what it held. Null with
/// no device.
[[nodiscard]] Frame *recording_frame() noexcept;

/// Where the batch draws: the open frame's command buffer, inside its
/// rendering (the frame begun if it was not), the image's format and size,
/// its turn (pre-rotation), and the screen's size, the image's turned back.
/// Null `commands` when there is nothing to draw into.
struct Target final
{
        VkCommandBuffer commands{ VK_NULL_HANDLE };
        VkFormat format{ VK_FORMAT_UNDEFINED };
        VkExtent2D extent{};
        VkSurfaceTransformFlagBitsKHR transform{ VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR };
        int screen_width{ 0 };
        int screen_height{ 0 };
};
[[nodiscard]] Target drawing_target() noexcept;

/// A rectangle of the screen (from its top left) as the image holds it,
/// clamped to the screen; empty when nothing of it is on screen.
[[nodiscard]] VkRect2D screen_to_image( int x, int y, int width, int height ) noexcept;

/// The headless frame's pixels after present(), RGBA, rows from the top.
[[nodiscard]] bool read_frame( std::vector<std::uint8_t> &texels ) noexcept;

/// Submit the recording frame's copies now and wait for the device: a
/// test's read back. False while a frame is being drawn, or with no device.
[[nodiscard]] bool submit_and_wait() noexcept;

// --- src/vulkan/resources.cpp -----------------------------------------------

/// A memory type of `allowed` with every flag of `wanted`, or none.
[[nodiscard]] std::optional<std::uint32_t> memory_type( std::uint32_t allowed,
                                                        VkMemoryPropertyFlags wanted ) noexcept;

/// The recording frame's upload command buffer, begun: copies recorded now
/// reach the GPU before the frame's own drawing. Null with no device.
[[nodiscard]] VkCommandBuffer upload_commands() noexcept;

/// Room for `bytes` in the recording frame's staging memory, aligned for a
/// copy; null `mapped` when there is none.
struct StagedBytes final
{
        VkBuffer buffer{ VK_NULL_HANDLE };
        VkDeviceSize offset{ 0 };
        std::byte *mapped{ nullptr };
};
[[nodiscard]] StagedBytes stage( VkDeviceSize bytes ) noexcept;

/// Destroy `retired` once the frame recording now has finished on the GPU.
void retire( const Retired &retired ) noexcept;

/// Destroy what `frame` held: its last use has finished (its fence), or the
/// device is idle. Staging beyond the first block is given back.
void reclaim( Frame &frame ) noexcept;

/// Everything `frame` holds destroyed and its staging given back, with the
/// device idle: before the device goes.
void release_frame_memory( Frame &frame ) noexcept;

/// An image's layout changed, in a command buffer: `from` to `to`, waiting
/// for `src_stage` and ahead of `dst_stage`.
void image_barrier( VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to,
                    VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access,
                    VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access ) noexcept;

// --- src/vulkan/sprite_batch.cpp --------------------------------------------

/// The sprite pipelines and their layout, the shared index buffer: with
/// the device idle, before it goes.
void destroy_sprite_pipelines() noexcept;

// --- src/vulkan/texture.cpp -------------------------------------------------

/// The layout of a texture's descriptor set: the image at binding 0, its
/// sampler at binding 1 (src/vulkan/shaders/sprite.hlsl). Made once a device.
[[nodiscard]] VkDescriptorSetLayout texture_layout() noexcept;

/// The descriptor set a Texture's handle draws with; null for none.
[[nodiscard]] VkDescriptorSet texture_set( unsigned int handle ) noexcept;

/// Every texture image, sampler, set and layout destroyed, with the device
/// idle: before the device goes. The Textures holding them find out by
/// their serial.
void destroy_textures() noexcept;

} // namespace sq::graphics::vulkan
