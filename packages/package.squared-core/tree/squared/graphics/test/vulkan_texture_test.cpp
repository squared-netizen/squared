// Texture on the Vulkan backend, headless: a device and no window
// (docs/plans/vulkan-drawing.md, Sprint 2). CI runs it on Mesa's lavapipe
// with Khronos's validation layer; on a machine with no Vulkan device it
// says so and passes, unless SQUARED_VULKAN_DEVICE=required.
//
// The texels are read back from the GPU to check what each upload put
// there: the RGBA bytes, an alpha texture's one byte a texel, a rectangle
// updated with a stride, and a texture made again at another size.

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

import sq.graphics;

import std;

using namespace sq;

// The backend's test hooks (src/vulkan/texture.cpp), in the global module.
extern "C++" {
namespace sq::graphics::detail
{
extern unsigned int g_vulkan_last_image;
bool vulkan_read_image( unsigned int handle, std::vector<std::uint8_t> &texels ) noexcept;
} // namespace sq::graphics::detail
}

namespace
{

std::vector<std::uint8_t> read( unsigned int image )
{
    std::vector<std::uint8_t> texels;
    assert( graphics::detail::vulkan_read_image( image, texels ) );
    return texels;
}

bool g_regenerated = false;
bool regenerate( void *, graphics::TextureRecoveryTarget &target ) noexcept
{
    g_regenerated = true;
    const std::array<std::uint8_t, 4> texel = { 1, 2, 3, 4 };
    return target.upload_rgba( 1, 1, texel.data() );
}

} // namespace

int main()
{
    graphics::Context context;
    graphics::ContextConfig config;
    config.native_window = nullptr; // headless
    config.logical_width = 64;
    config.logical_height = 64;
    if( !context.create( config ) ) {
        const char *want = getenv( "SQUARED_VULKAN_DEVICE" );
        if( want != nullptr && strcmp( want, "required" ) == 0 ) {
            fprintf( stderr, "vulkan_texture_test: no Vulkan 1.3 device, and one is required\n" );
            return 1;
        }
        printf( "vulkan_texture_test: no Vulkan 1.3 device here, skipped\n" );
        return 0;
    }
    assert( context.valid() );
    const graphics::TextureRecoveryOptions keep{ graphics::TextureRecoveryPolicy::RetainPixels };

    // RGBA: what went up comes back.
    std::array<std::uint8_t, 3 * 2 * 4> rgba{};
    for( std::size_t i = 0; i < rgba.size(); ++i ) {
        rgba[i] = static_cast<std::uint8_t>( i * 7 + 1 );
    }
    graphics::Texture picture;
    assert( picture.create_rgba( 3, 2, rgba.data(), keep ) );
    const unsigned int picture_image = graphics::detail::g_vulkan_last_image;
    assert( picture.valid() && picture.has_content() );
    assert( picture.width() == 3 && picture.height() == 2 );
    assert( std::ranges::equal( read( picture_image ), rgba ) );

    // Alpha: one byte a texel, kept as R8.
    std::array<std::uint8_t, 5 * 3> alpha{};
    for( std::size_t i = 0; i < alpha.size(); ++i ) {
        alpha[i] = static_cast<std::uint8_t>( 255 - i * 9 );
    }
    graphics::Texture glyphs;
    assert( glyphs.create_alpha( 5, 3, alpha.data(), keep ) );
    const unsigned int glyph_image = graphics::detail::g_vulkan_last_image;
    assert( glyph_image != picture_image );
    assert( glyphs.format() == graphics::TextureFormat::Alpha8 );
    assert( std::ranges::equal( read( glyph_image ), alpha ) );

    // A rectangle updated, its rows 4 texels apart in the source: the
    // rest stays.
    const std::array<std::uint8_t, 4 * 2> patch = { 10, 11, 0, 0, 12, 13, 0, 0 };
    assert( glyphs.update( 1, 1, 2, 2, patch.data(), 4 ) );
    auto texels = read( glyph_image );
    for( int y = 0; y < 3; ++y ) {
        for( int x = 0; x < 5; ++x ) {
            const auto at = static_cast<std::size_t>( y * 5 + x );
            const bool inside = x >= 1 && x <= 2 && y >= 1 && y <= 2;
            const std::uint8_t want =
                inside ? patch[static_cast<std::size_t>( ( y - 1 ) * 4 + ( x - 1 ) )] : alpha[at];
            assert( texels[at] == want );
        }
    }

    // Sampling changed: a new set; the texture still draws.
    picture.set_filter( graphics::TextureFilter::Linear, graphics::TextureFilter::Linear );
    picture.set_wrap( graphics::TextureWrap::Repeat, graphics::TextureWrap::MirroredRepeat );
    assert( picture.valid() );

    // Made again at another size, in the same slot; the old image waits for
    // the frames that may read it.
    std::array<std::uint8_t, 2 * 2 * 4> small{};
    small.fill( 200 );
    assert( picture.create_rgba( 2, 2, small.data(), keep ) );
    assert( graphics::detail::g_vulkan_last_image == picture_image );
    assert( std::ranges::equal( read( picture_image ), small ) );

    // Frames go round: every slot is waited for and its retired objects
    // destroyed, with copies in each.
    for( int frame = 0; frame < 6; ++frame ) {
        const std::array<std::uint8_t, 4> one = { static_cast<std::uint8_t>( frame ), 0, 0, 255 };
        assert( picture.update( frame % 2, 0, 1, 1, one.data(), 1 ) );
        assert( context.present() );
    }

    // Many textures, made and destroyed: slots are reused, and a solid one
    // is one texel.
    {
        std::vector<graphics::Texture> many( 40 );
        for( auto &texture : many ) {
            assert( texture.create_solid( graphics::Color{ 0.0F, 1.0F, 0.0F, 1.0F } ) );
        }
        assert( std::ranges::equal( read( graphics::detail::g_vulkan_last_image ),
                                    std::array<std::uint8_t, 4>{ 0, 255, 0, 255 } ) );
        assert( context.present() );
    }
    graphics::Texture reused;
    assert( reused.create_solid( graphics::Color{ 1.0F, 1.0F, 1.0F, 1.0F } ) );
    assert( graphics::detail::g_vulkan_last_image <= 42 );

    // Released and restored, as after a pause that kept the device.
    graphics::Texture recovered;
    assert( recovered.create_rgba(
        1, 1, rgba.data(),
        graphics::TextureRecoveryOptions{ graphics::TextureRecoveryPolicy::Regenerate, regenerate,
                                          nullptr } ) );
    recovered.release();
    assert( !recovered.has_content() );
    assert( recovered.restore( context ) );
    assert( g_regenerated && recovered.has_content() );
    assert( std::ranges::equal( read( graphics::detail::g_vulkan_last_image ),
                                std::array<std::uint8_t, 4>{ 1, 2, 3, 4 } ) );

    // The device goes while textures still hold slots: they let go of
    // nothing twice, and a new device's slots are not mistaken for theirs.
    assert( context.present() );
    context.destroy();
    graphics::Context next;
    assert( next.create( config ) );
    graphics::Texture fresh;
    assert( fresh.create_solid( graphics::Color{ 0.0F, 0.0F, 1.0F, 1.0F } ) );
    const unsigned int fresh_image = graphics::detail::g_vulkan_last_image;
    glyphs.destroy(); // made on the old device: must not free fresh's slot
    assert(
        std::ranges::equal( read( fresh_image ), std::array<std::uint8_t, 4>{ 0, 0, 255, 255 } ) );
    // Restored onto the new device from the pixels it kept: the last two
    // updates (frames 4 and 5) are in them.
    assert( picture.restore( next ) );
    auto kept = small;
    kept[0] = 4;
    kept[1] = 0;
    kept[2] = 0;
    kept[3] = 255;
    kept[4] = 5;
    kept[5] = 0;
    kept[6] = 0;
    kept[7] = 255;
    assert( std::ranges::equal( read( graphics::detail::g_vulkan_last_image ), kept ) );
    assert( next.present() );

    printf( "vulkan_texture_test: ok\n" );
    return 0;
}
