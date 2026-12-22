// The Vulkan 1.3 backend's Context (squared-pg docs/plans/kit-vulkan.md,
// Sprint 2, its first checkpoint): instance, device, swapchain, clear and
// present, surviving pause, resume and rotation.
//
// Vulkan 1.3 only (Jesse's answer to the plan's question 4): dynamic
// rendering and synchronization2, no render passes. A phone without 1.3
// gets no Context from this backend, and create() says why in the log.
//
// Like the gles backend, the state is file-scope: Android gives a process
// one native window at a time, and the Context's members are fixed by the
// public header (window_ holds the ANativeWindow*, native_context_ points
// at the device below while there is one).
//
// Not yet (the checkpoint measures the bring-up first): buffer_age() is 0,
// so every frame is drawn whole, and set_damage() is ignored, as the gles
// backend does without its extensions (audit F1, F2).

module;

#if defined( __ANDROID__ )
#define VK_USE_PLATFORM_ANDROID_KHR 1
#endif
#include <vulkan/vulkan.h>

#if defined( __ANDROID__ )
#include <android/log.h>
#else
#include <stdio.h>
#endif

module sq.graphics;

import std;

namespace sq::graphics
{

namespace
{

/// Frames recorded ahead of the GPU: two, the usual answer; each costs a
/// command buffer, a fence and a semaphore.
constexpr std::size_t k_frames_in_flight = 2;

/// Swapchain images: Android gives three at most in practice.
constexpr std::size_t k_most_images = 8;

void say( const char *text ) noexcept
{
#if defined( __ANDROID__ )
    __android_log_print( ANDROID_LOG_INFO, "squared", "vulkan: %s", text );
#else
    fprintf( stderr, "vulkan: %s\n", text );
#endif
}

struct Frame final
{
        VkCommandPool pool{ VK_NULL_HANDLE };
        VkCommandBuffer commands{ VK_NULL_HANDLE };
        VkFence done{ VK_NULL_HANDLE };
        VkSemaphore acquired{ VK_NULL_HANDLE };
};

/// What lives as long as the device: across pause and resume.
struct Device final
{
        VkInstance instance{ VK_NULL_HANDLE };
        VkPhysicalDevice physical{ VK_NULL_HANDLE };
        VkDevice device{ VK_NULL_HANDLE };
        VkQueue queue{ VK_NULL_HANDLE };
        std::uint32_t family{ 0 };
        std::array<Frame, k_frames_in_flight> frames{};
        // Vulkan 1.3's commands: through vkGetDeviceProcAddr, since the
        // loader's stub at API 28 exports 1.1's only.
        PFN_vkCmdBeginRendering begin_rendering{ nullptr };
        PFN_vkCmdEndRendering end_rendering{ nullptr };
        PFN_vkCmdPipelineBarrier2 barrier2{ nullptr };
        PFN_vkQueueSubmit2 submit2{ nullptr };
};

/// What lives as long as the window: gone at suspend, made again at resume.
struct Surface final
{
        VkSurfaceKHR surface{ VK_NULL_HANDLE };
        VkSwapchainKHR swapchain{ VK_NULL_HANDLE };
        VkFormat format{ VK_FORMAT_UNDEFINED };
        VkExtent2D extent{}; // the images' own size
        VkSurfaceTransformFlagBitsKHR transform{ VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR };
        std::uint32_t image_count{ 0 };
        std::array<VkImage, k_most_images> images{};
        std::array<VkImageView, k_most_images> views{};
        std::array<VkSemaphore, k_most_images> rendered{}; // one per image
        bool stale{ false };                               // recreate before the next frame
};

/// The frame being recorded, between its first draw and present().
struct Open final
{
        bool open{ false };
        std::size_t frame{ 0 };   // which of frames
        std::uint32_t image{ 0 }; // which swapchain image
        bool rendering{ false };  // inside vkCmdBeginRendering
};

Device g_device;
Surface g_surface;
Open g_open;
std::size_t g_next_frame = 0;

[[nodiscard]] bool ok( VkResult result ) noexcept
{
    return result == VK_SUCCESS;
}

/// The logical (screen) rectangle as the image holds it, under the
/// surface's transform (pre-rotation: the image is the display's natural
/// orientation, and squared draws into it rotated, so the compositor need
/// not). `logical_width` and `logical_height` are the screen's.
///
/// ROTATE_90 is read as the Vulkan spec words it, "image content is rotated
/// 90 degrees clockwise": a point (x, y) of the screen lands at
/// (screen height - y, x) of the image. If a phone shows clear_area's
/// rectangles mirrored, this table is the one place to fix.
[[nodiscard]] VkRect2D to_image( int x, int y, int width, int height, int logical_width,
                                 int logical_height ) noexcept
{
    const auto rect = []( int rx, int ry, int rw, int rh ) {
        return VkRect2D{ { rx, ry },
                         { static_cast<std::uint32_t>( rw ), static_cast<std::uint32_t>( rh ) } };
    };
    switch( g_surface.transform ) {
        case VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR:
            return rect( logical_height - y - height, x, height, width );
        case VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR:
            return rect( logical_width - x - width, logical_height - y - height, width, height );
        case VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR:
            return rect( y, logical_width - x - width, height, width );
        default:
            return rect( x, y, width, height );
    }
}

[[nodiscard]] bool quarter_turn( VkSurfaceTransformFlagBitsKHR transform ) noexcept
{
    return transform == VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR ||
           transform == VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR;
}

[[nodiscard]] bool quarter_turn() noexcept
{
    return quarter_turn( g_surface.transform );
}

/// The images' size: the window's in the display's natural orientation.
/// Android reports currentExtent as the window is now, so a quarter turn is
/// swapped back (Android's own pre-rotation guide does the same).
[[nodiscard]] VkExtent2D natural_extent( const VkSurfaceCapabilitiesKHR &caps ) noexcept
{
    VkExtent2D extent = caps.currentExtent;
    if( quarter_turn( caps.currentTransform ) ) {
        std::swap( extent.width, extent.height );
    }
    return extent;
}

/// A semaphore made again: one that an acquire signalled and nothing waited
/// on cannot be used again (a frame begun, then its window lost).
void renew( VkSemaphore &semaphore ) noexcept
{
    if( semaphore != VK_NULL_HANDLE ) {
        vkDestroySemaphore( g_device.device, semaphore, nullptr );
    }
    VkSemaphoreCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    if( !ok( vkCreateSemaphore( g_device.device, &info, nullptr, &semaphore ) ) ) {
        semaphore = VK_NULL_HANDLE;
    }
}

bool make_instance() noexcept
{
    if( g_device.instance != VK_NULL_HANDLE ) {
        return true;
    }
    std::uint32_t version = VK_API_VERSION_1_0;
    // vkEnumerateInstanceVersion is 1.1's, and exported at API 28.
    if( !ok( vkEnumerateInstanceVersion( &version ) ) || version < VK_API_VERSION_1_3 ) {
        say( "this phone's Vulkan is older than 1.3; kit.vulkan needs 1.3 (use kit.opengl)" );
        return false;
    }
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "squared";
    app.pEngineName = "squared";
    app.apiVersion = VK_API_VERSION_1_3;
#if defined( __ANDROID__ )
    const std::array<const char *, 2> extensions = { VK_KHR_SURFACE_EXTENSION_NAME,
                                                     VK_KHR_ANDROID_SURFACE_EXTENSION_NAME };
#else
    const std::array<const char *, 1> extensions = { VK_KHR_SURFACE_EXTENSION_NAME };
#endif
    VkInstanceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pApplicationInfo = &app;
    info.enabledExtensionCount = static_cast<std::uint32_t>( extensions.size() );
    info.ppEnabledExtensionNames = extensions.data();
    if( !ok( vkCreateInstance( &info, nullptr, &g_device.instance ) ) ) {
        g_device.instance = VK_NULL_HANDLE;
        say( "vkCreateInstance failed" );
        return false;
    }
    return true;
}

bool make_surface( void *native_window ) noexcept
{
    if( g_surface.surface != VK_NULL_HANDLE ) {
        return true;
    }
    if( native_window == nullptr ) {
        return false;
    }
#if defined( __ANDROID__ )
    VkAndroidSurfaceCreateInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    info.window = static_cast<ANativeWindow *>( native_window );
    if( !ok(
            vkCreateAndroidSurfaceKHR( g_device.instance, &info, nullptr, &g_surface.surface ) ) ) {
        g_surface.surface = VK_NULL_HANDLE;
        say( "vkCreateAndroidSurfaceKHR failed" );
        return false;
    }
    return true;
#else
    say( "no window surface on this platform" );
    return false;
#endif
}

/// A Vulkan 1.3 device with dynamic rendering and synchronization2, and one
/// queue that draws and presents to the surface.
bool choose_device() noexcept
{
    std::array<VkPhysicalDevice, 4> devices{};
    auto count = static_cast<std::uint32_t>( devices.size() );
    const VkResult listed = vkEnumeratePhysicalDevices( g_device.instance, &count, devices.data() );
    if( listed != VK_SUCCESS && listed != VK_INCOMPLETE ) {
        return false;
    }
    for( std::uint32_t d = 0; d < count; ++d ) {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties( devices[d], &properties );
        if( properties.apiVersion < VK_API_VERSION_1_3 ) {
            continue;
        }
        VkPhysicalDeviceVulkan13Features v13{};
        v13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
        VkPhysicalDeviceFeatures2 features{};
        features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        features.pNext = &v13;
        vkGetPhysicalDeviceFeatures2( devices[d], &features );
        if( v13.dynamicRendering != VK_TRUE || v13.synchronization2 != VK_TRUE ) {
            continue;
        }
        std::array<VkQueueFamilyProperties, 16> families{};
        auto family_count = static_cast<std::uint32_t>( families.size() );
        vkGetPhysicalDeviceQueueFamilyProperties( devices[d], &family_count, families.data() );
        for( std::uint32_t f = 0; f < family_count; ++f ) {
            VkBool32 presents = VK_FALSE;
            static_cast<void>( vkGetPhysicalDeviceSurfaceSupportKHR(
                devices[d], f, g_surface.surface, &presents ) );
            if( ( families[f].queueFlags & VK_QUEUE_GRAPHICS_BIT ) != 0 && presents == VK_TRUE ) {
                g_device.physical = devices[d];
                g_device.family = f;
                return true;
            }
        }
    }
    say( "no device with Vulkan 1.3, dynamic rendering and a queue that presents" );
    return false;
}

void destroy_frames() noexcept
{
    for( Frame &frame : g_device.frames ) {
        if( frame.acquired != VK_NULL_HANDLE ) {
            vkDestroySemaphore( g_device.device, frame.acquired, nullptr );
        }
        if( frame.done != VK_NULL_HANDLE ) {
            vkDestroyFence( g_device.device, frame.done, nullptr );
        }
        if( frame.pool != VK_NULL_HANDLE ) {
            vkDestroyCommandPool( g_device.device, frame.pool, nullptr );
        }
        frame = {};
    }
}

bool make_device() noexcept
{
    if( g_device.device != VK_NULL_HANDLE ) {
        return true;
    }
    if( !choose_device() ) {
        return false;
    }
    const float priority = 1.0F;
    VkDeviceQueueCreateInfo queue{};
    queue.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue.queueFamilyIndex = g_device.family;
    queue.queueCount = 1;
    queue.pQueuePriorities = &priority;
    VkPhysicalDeviceVulkan13Features v13{};
    v13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    v13.dynamicRendering = VK_TRUE;
    v13.synchronization2 = VK_TRUE;
    const char *swapchain = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    VkDeviceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    info.pNext = &v13;
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &queue;
    info.enabledExtensionCount = 1;
    info.ppEnabledExtensionNames = &swapchain;
    if( !ok( vkCreateDevice( g_device.physical, &info, nullptr, &g_device.device ) ) ) {
        g_device.device = VK_NULL_HANDLE;
        say( "vkCreateDevice failed" );
        return false;
    }
    vkGetDeviceQueue( g_device.device, g_device.family, 0, &g_device.queue );

    const auto load = []( const char *name ) {
        return vkGetDeviceProcAddr( g_device.device, name );
    };
    g_device.begin_rendering =
        reinterpret_cast<PFN_vkCmdBeginRendering>( load( "vkCmdBeginRendering" ) );
    g_device.end_rendering = reinterpret_cast<PFN_vkCmdEndRendering>( load( "vkCmdEndRendering" ) );
    g_device.barrier2 =
        reinterpret_cast<PFN_vkCmdPipelineBarrier2>( load( "vkCmdPipelineBarrier2" ) );
    g_device.submit2 = reinterpret_cast<PFN_vkQueueSubmit2>( load( "vkQueueSubmit2" ) );

    bool made = g_device.begin_rendering != nullptr && g_device.end_rendering != nullptr &&
                g_device.barrier2 != nullptr && g_device.submit2 != nullptr;
    for( Frame &frame : g_device.frames ) {
        if( !made ) {
            break;
        }
        VkCommandPoolCreateInfo pool{};
        pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        pool.queueFamilyIndex = g_device.family;
        made = ok( vkCreateCommandPool( g_device.device, &pool, nullptr, &frame.pool ) );
        VkCommandBufferAllocateInfo buffer{};
        buffer.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        buffer.commandPool = frame.pool;
        buffer.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        buffer.commandBufferCount = 1;
        made = made && ok( vkAllocateCommandBuffers( g_device.device, &buffer, &frame.commands ) );
        VkFenceCreateInfo fence{};
        fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        made = made && ok( vkCreateFence( g_device.device, &fence, nullptr, &frame.done ) );
        VkSemaphoreCreateInfo semaphore{};
        semaphore.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        made = made &&
               ok( vkCreateSemaphore( g_device.device, &semaphore, nullptr, &frame.acquired ) );
    }
    if( !made ) {
        destroy_frames();
        vkDestroyDevice( g_device.device, nullptr );
        g_device.device = VK_NULL_HANDLE;
        say( "the device's frames could not be made" );
        return false;
    }
    return true;
}

void destroy_swapchain_images() noexcept
{
    for( std::uint32_t i = 0; i < g_surface.image_count; ++i ) {
        if( g_surface.views[i] != VK_NULL_HANDLE ) {
            vkDestroyImageView( g_device.device, g_surface.views[i], nullptr );
        }
        if( g_surface.rendered[i] != VK_NULL_HANDLE ) {
            vkDestroySemaphore( g_device.device, g_surface.rendered[i], nullptr );
        }
        g_surface.views[i] = VK_NULL_HANDLE;
        g_surface.rendered[i] = VK_NULL_HANDLE;
        g_surface.images[i] = VK_NULL_HANDLE;
    }
    g_surface.image_count = 0;
}

[[nodiscard]] VkSurfaceFormatKHR choose_format() noexcept
{
    std::array<VkSurfaceFormatKHR, 32> formats{};
    auto count = static_cast<std::uint32_t>( formats.size() );
    const VkResult listed = vkGetPhysicalDeviceSurfaceFormatsKHR(
        g_device.physical, g_surface.surface, &count, formats.data() );
    if( ( listed != VK_SUCCESS && listed != VK_INCOMPLETE ) || count == 0 ) {
        return { VK_FORMAT_UNDEFINED, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR };
    }
    // RGBA8 unorm, as the gles backend's config: the same colours on both.
    for( const VkFormat want : { VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8A8_UNORM } ) {
        for( std::uint32_t i = 0; i < count; ++i ) {
            if( formats[i].format == want ) {
                return formats[i];
            }
        }
    }
    return formats[0];
}

/// (Re)make the swapchain for the surface as it is now: its size and its
/// transform, which the images take on (pre-rotation), so the compositor
/// presents them as they are.
bool make_swapchain() noexcept
{
    VkSurfaceCapabilitiesKHR caps{};
    if( !ok( vkGetPhysicalDeviceSurfaceCapabilitiesKHR( g_device.physical, g_surface.surface,
                                                        &caps ) ) ) {
        return false;
    }
    if( caps.currentExtent.width == 0 || caps.currentExtent.height == 0 ) {
        return false; // a minimised window: nothing to draw into
    }
    const VkSurfaceFormatKHR format = choose_format();
    if( format.format == VK_FORMAT_UNDEFINED ) {
        return false;
    }

    // The smallest number of images the surface takes: RAM first.
    std::uint32_t images = std::max<std::uint32_t>( caps.minImageCount, 2 );
    if( caps.maxImageCount != 0 ) {
        images = std::min( images, caps.maxImageCount );
    }
    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    for( const VkCompositeAlphaFlagBitsKHR want :
         { VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
           VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
           VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR } ) {
        if( ( caps.supportedCompositeAlpha & want ) != 0 ) {
            alpha = want;
            break;
        }
    }

    g_surface.transform = caps.currentTransform;
    const VkExtent2D extent = natural_extent( caps );

    VkSwapchainKHR old = g_surface.swapchain;
    VkSwapchainCreateInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    info.surface = g_surface.surface;
    info.minImageCount = images;
    info.imageFormat = format.format;
    info.imageColorSpace = format.colorSpace;
    info.imageExtent = extent;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.preTransform = caps.currentTransform;
    info.compositeAlpha = alpha;
    info.presentMode = VK_PRESENT_MODE_FIFO_KHR; // always there; vsync
    info.clipped = VK_TRUE;
    info.oldSwapchain = old;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    if( !ok( vkCreateSwapchainKHR( g_device.device, &info, nullptr, &swapchain ) ) ) {
        say( "vkCreateSwapchainKHR failed" );
        return false;
    }
    destroy_swapchain_images();
    if( old != VK_NULL_HANDLE ) {
        vkDestroySwapchainKHR( g_device.device, old, nullptr );
    }
    g_surface.swapchain = swapchain;
    g_surface.format = format.format;
    g_surface.extent = extent;
    g_surface.stale = false;

    // VK_INCOMPLETE (more than k_most_images) is a failure: an image this
    // backend has no slot for could be acquired.
    std::uint32_t count = k_most_images;
    if( !ok( vkGetSwapchainImagesKHR( g_device.device, swapchain, &count,
                                      g_surface.images.data() ) ) ) {
        say( "the swapchain has more images than this backend keeps" );
        return false;
    }
    g_surface.image_count = count;
    for( std::uint32_t i = 0; i < count; ++i ) {
        VkImageViewCreateInfo view{};
        view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view.image = g_surface.images[i];
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = format.format;
        view.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        VkSemaphoreCreateInfo semaphore{};
        semaphore.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if( !ok( vkCreateImageView( g_device.device, &view, nullptr, &g_surface.views[i] ) ) ||
            !ok( vkCreateSemaphore( g_device.device, &semaphore, nullptr,
                                    &g_surface.rendered[i] ) ) ) {
            destroy_swapchain_images();
            return false;
        }
    }
    return true;
}

void destroy_surface() noexcept
{
    if( g_device.device != VK_NULL_HANDLE ) {
        static_cast<void>( vkDeviceWaitIdle( g_device.device ) );
        // A frame begun and never presented: its acquire semaphore was
        // signalled and nothing will wait on it.
        if( g_open.open ) {
            renew( g_device.frames[g_open.frame].acquired );
        }
        destroy_swapchain_images();
        if( g_surface.swapchain != VK_NULL_HANDLE ) {
            vkDestroySwapchainKHR( g_device.device, g_surface.swapchain, nullptr );
        }
    }
    if( g_surface.surface != VK_NULL_HANDLE ) {
        vkDestroySurfaceKHR( g_device.instance, g_surface.surface, nullptr );
    }
    g_surface = {};
    g_open = {};
}

void destroy_device() noexcept
{
    destroy_surface();
    if( g_device.device != VK_NULL_HANDLE ) {
        destroy_frames();
        vkDestroyDevice( g_device.device, nullptr );
    }
    if( g_device.instance != VK_NULL_HANDLE ) {
        vkDestroyInstance( g_device.instance, nullptr );
    }
    g_device = {};
}

void image_barrier( VkCommandBuffer commands, VkImageLayout from, VkImageLayout to,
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
    barrier.image = g_surface.images[g_open.image];
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    VkDependencyInfo dependency{};
    dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dependency.imageMemoryBarrierCount = 1;
    dependency.pImageMemoryBarriers = &barrier;
    g_device.barrier2( commands, &dependency );
}

/// Start the frame, on its first clear or draw: wait for this slot's last
/// use, take an image, begin recording and rendering into it.
bool begin_frame() noexcept
{
    if( g_open.open ) {
        return true;
    }
    if( g_device.device == VK_NULL_HANDLE || g_surface.swapchain == VK_NULL_HANDLE ) {
        return false;
    }
    if( g_surface.stale && !make_swapchain() ) {
        return false;
    }
    Frame &frame = g_device.frames[g_next_frame];
    static_cast<void>( vkWaitForFences( g_device.device, 1, &frame.done, VK_TRUE,
                                        std::numeric_limits<std::uint64_t>::max() ) );

    std::uint32_t image = 0;
    VkResult acquired = vkAcquireNextImageKHR( g_device.device, g_surface.swapchain,
                                               std::numeric_limits<std::uint64_t>::max(),
                                               frame.acquired, VK_NULL_HANDLE, &image );
    if( acquired == VK_ERROR_OUT_OF_DATE_KHR ) {
        if( !make_swapchain() ) {
            return false;
        }
        acquired = vkAcquireNextImageKHR( g_device.device, g_surface.swapchain,
                                          std::numeric_limits<std::uint64_t>::max(), frame.acquired,
                                          VK_NULL_HANDLE, &image );
    }
    if( acquired == VK_SUBOPTIMAL_KHR ) {
        g_surface.stale = true; // draw this one; recreate before the next
    } else if( acquired != VK_SUCCESS ) {
        return false;
    }
    // The fence is reset just before the submit, not here: a frame begun
    // and never presented must not leave it unsignalled for ever.
    static_cast<void>( vkResetCommandPool( g_device.device, frame.pool, 0 ) );

    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    static_cast<void>( vkBeginCommandBuffer( frame.commands, &begin ) );

    g_open = { true, g_next_frame, image, false };

    // buffer_age() is 0: the old contents are not wanted, so the image comes
    // from UNDEFINED and the tiler need not load it.
    image_barrier(
        frame.commands, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT );

    VkRenderingAttachmentInfo color{};
    color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color.imageView = g_surface.views[image];
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo rendering{};
    rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    rendering.renderArea = { { 0, 0 }, g_surface.extent };
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    g_device.begin_rendering( frame.commands, &rendering );
    g_open.rendering = true;
    return true;
}

void clear_rect( Color color, VkRect2D rect ) noexcept
{
    if( !begin_frame() ) {
        return;
    }
    VkClearAttachment attachment{};
    attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    attachment.colorAttachment = 0;
    attachment.clearValue.color = { { color.red, color.green, color.blue, color.alpha } };
    VkClearRect clear{};
    clear.rect = rect;
    clear.layerCount = 1;
    vkCmdClearAttachments( g_device.frames[g_open.frame].commands, 1, &attachment, 1, &clear );
}

} // namespace

Context::~Context()
{
    destroy();
}

bool Context::create( const ContextConfig &config ) noexcept
{
    if( !make_instance() || !make_surface( config.native_window ) || !make_device() ||
        !make_swapchain() ) {
        destroy_device();
        return false;
    }
    window_ = config.native_window;
    native_context_ = &g_device;
    serial_ = next_serial();
    resources_preserved_ = generation_ == 0;
    ++generation_;
    refresh_viewport();
    return true;
}

void Context::destroy() noexcept
{
    destroy_device();
    window_ = nullptr;
    native_context_ = nullptr;
    serial_ = 0;
    pixel_width_ = 0;
    pixel_height_ = 0;
    resources_preserved_ = false;
}

void Context::suspend() noexcept
{
    // The device and every object made on it live on; only the window's
    // surface and swapchain go, so resume() preserves resources.
    destroy_surface();
    pixel_width_ = 0;
    pixel_height_ = 0;
}

bool Context::resume() noexcept
{
    if( g_device.device == VK_NULL_HANDLE ) {
        // Never created, or lost: a whole bring-up, and nothing preserved.
        if( !make_instance() || !make_surface( window_ ) || !make_device() || !make_swapchain() ) {
            destroy_device();
            return false;
        }
        native_context_ = &g_device;
        serial_ = next_serial();
        resources_preserved_ = false;
        ++generation_;
        refresh_viewport();
        return true;
    }
    if( !make_surface( window_ ) || !make_swapchain() ) {
        destroy_surface();
        return false;
    }
    resources_preserved_ = true;
    ++generation_;
    refresh_viewport();
    return true;
}

void Context::set_native_window( void *native_window ) noexcept
{
    if( native_window == window_ ) {
        return;
    }
    destroy_surface();
    window_ = native_window;
}

void Context::refresh_viewport() noexcept
{
    if( g_surface.surface == VK_NULL_HANDLE || g_surface.swapchain == VK_NULL_HANDLE ) {
        return;
    }
    // Every frame (the platform layer asks): a rotation shows up here as a
    // new transform or size, and the swapchain is made again before the next
    // frame. Not while a frame is open: its image belongs to the old one.
    VkSurfaceCapabilitiesKHR caps{};
    if( !g_open.open && ok( vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
                            g_device.physical, g_surface.surface, &caps ) ) ) {
        const VkExtent2D extent = natural_extent( caps );
        const bool turned = caps.currentTransform != g_surface.transform;
        const bool resized = extent.width != 0 && ( extent.width != g_surface.extent.width ||
                                                    extent.height != g_surface.extent.height );
        if( turned || resized ) {
            static_cast<void>( vkDeviceWaitIdle( g_device.device ) );
            static_cast<void>( make_swapchain() );
        }
    }
    // The screen's size: the images' own, turned back.
    const auto width = static_cast<int>( g_surface.extent.width );
    const auto height = static_cast<int>( g_surface.extent.height );
    pixel_width_ = quarter_turn() ? height : width;
    pixel_height_ = quarter_turn() ? width : height;
}

void Context::clear( Color color ) noexcept
{
    clear_rect( color, { { 0, 0 }, g_surface.extent } );
}

void Context::clear_area( Color color, int x, int y, int width, int height ) noexcept
{
    if( width <= 0 || height <= 0 ) {
        return;
    }
    // Inside the screen: vkCmdClearAttachments must stay inside the render area.
    const int left = std::clamp( x, 0, pixel_width_ );
    const int top = std::clamp( y, 0, pixel_height_ );
    const int right = std::clamp( x + width, 0, pixel_width_ );
    const int bottom = std::clamp( y + height, 0, pixel_height_ );
    if( right <= left || bottom <= top ) {
        return;
    }
    clear_rect( color,
                to_image( left, top, right - left, bottom - top, pixel_width_, pixel_height_ ) );
}

int Context::buffer_age() const noexcept
{
    return 0;
}

void Context::set_damage( int x, int y, int width, int height ) noexcept
{
    static_cast<void>( x );
    static_cast<void>( y );
    static_cast<void>( width );
    static_cast<void>( height );
}

bool Context::present() noexcept
{
    if( g_surface.swapchain == VK_NULL_HANDLE ) {
        return false;
    }
    // Nothing drawn this frame: nothing to show, and the screen keeps the
    // last picture (the platform layer presents only after drawing).
    if( !g_open.open ) {
        return true;
    }
    Frame &frame = g_device.frames[g_open.frame];
    if( g_open.rendering ) {
        g_device.end_rendering( frame.commands );
        g_open.rendering = false;
    }
    image_barrier( frame.commands, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                   VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                   VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_NONE, 0 );
    static_cast<void>( vkEndCommandBuffer( frame.commands ) );

    VkSemaphoreSubmitInfo wait{};
    wait.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    wait.semaphore = frame.acquired;
    wait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphoreSubmitInfo signal{};
    signal.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    signal.semaphore = g_surface.rendered[g_open.image];
    signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkCommandBufferSubmitInfo commands{};
    commands.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    commands.commandBuffer = frame.commands;
    VkSubmitInfo2 submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submit.waitSemaphoreInfoCount = 1;
    submit.pWaitSemaphoreInfos = &wait;
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &commands;
    submit.signalSemaphoreInfoCount = 1;
    submit.pSignalSemaphoreInfos = &signal;
    static_cast<void>( vkResetFences( g_device.device, 1, &frame.done ) );
    const VkResult submitted = g_device.submit2( g_device.queue, 1, &submit, frame.done );

    VkPresentInfoKHR present{};
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &g_surface.rendered[g_open.image];
    present.swapchainCount = 1;
    present.pSwapchains = &g_surface.swapchain;
    present.pImageIndices = &g_open.image;
    const VkResult presented = vkQueuePresentKHR( g_device.queue, &present );

    g_open = {};
    g_next_frame = ( g_next_frame + 1 ) % k_frames_in_flight;
    if( submitted == VK_ERROR_DEVICE_LOST ) {
        // The device is gone with every object on it: the next resume()
        // makes a new one, and resources_preserved() says they were lost.
        say( "the device was lost" );
        destroy_device();
        native_context_ = nullptr;
        return false;
    }
    if( presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR ) {
        g_surface.stale = true; // a rotation or resize: made again next frame
        return true;
    }
    if( presented == VK_ERROR_SURFACE_LOST_KHR ) {
        destroy_surface();
        return false;
    }
    return presented == VK_SUCCESS;
}

bool Context::valid() const noexcept
{
    return native_context_ != nullptr && g_surface.swapchain != VK_NULL_HANDLE;
}

int Context::pixel_width() const noexcept
{
    return pixel_width_;
}

int Context::pixel_height() const noexcept
{
    return pixel_height_;
}

std::uint64_t Context::generation() const noexcept
{
    return generation_;
}

bool Context::resources_preserved() const noexcept
{
    return resources_preserved_;
}

} // namespace sq::graphics
