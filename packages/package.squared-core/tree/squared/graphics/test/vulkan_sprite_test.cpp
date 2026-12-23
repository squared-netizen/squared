// SpriteBatch on the Vulkan backend, headless: drawn into the Context's own
// image and read back (docs/plans/vulkan-drawing.md, Sprint 3). CI runs it
// on Mesa's lavapipe with Khronos's validation layer; on a machine with no
// Vulkan device it says so and passes, unless SQUARED_VULKAN_DEVICE=required.
//
// What the pixels show: the clear as the frame's load op, an image the
// right way up under both camera origins, an alpha texture tinted by the
// draw colour and blended over what is there, a clip from the bottom as
// the GUI gives it, more sprites than one batch and one staging block
// hold, and the picture turned as a phone's surface asks (pre-rotation),
// sprites and cleared areas alike.

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

import sq.graphics;

import std;

using namespace sq;

// The backend's test hook (src/vulkan/context.cpp), in the global module.
extern "C++" {
namespace sq::graphics::detail
{
bool vulkan_read_frame( std::vector<std::uint8_t> &texels ) noexcept;
bool vulkan_headless_turn( int quarter_turns ) noexcept;
} // namespace sq::graphics::detail
}

namespace
{

constexpr int k_size = 64;

using Pixel = std::array<std::uint8_t, 4>;

std::vector<std::uint8_t> g_frame;

void read_frame( graphics::Context &context )
{
    assert( context.present() );
    assert( graphics::detail::vulkan_read_frame( g_frame ) );
    assert( g_frame.size() == static_cast<std::size_t>( k_size * k_size * 4 ) );
}

/// The pixel at (x, y), y from the top.
Pixel at( int x, int y )
{
    const auto i = static_cast<std::size_t>( ( y * k_size + x ) * 4 );
    return { g_frame[i], g_frame[i + 1], g_frame[i + 2], g_frame[i + 3] };
}

bool near( Pixel got, Pixel want, int slack = 2 )
{
    for( std::size_t c = 0; c < 4; ++c ) {
        if( std::abs( int{ got[c] } - int{ want[c] } ) > slack ) {
            fprintf( stderr, "pixel %d %d %d %d, wanted %d %d %d %d\n", got[0], got[1], got[2],
                     got[3], want[0], want[1], want[2], want[3] );
            return false;
        }
    }
    return true;
}

constexpr Pixel k_red = { 255, 0, 0, 255 };
constexpr Pixel k_white = { 255, 255, 255, 255 };

} // namespace

int main()
{
    graphics::Context context;
    graphics::ContextConfig config;
    config.native_window = nullptr; // headless
    config.logical_width = k_size;
    config.logical_height = k_size;
    if( !context.create( config ) ) {
        const char *want = getenv( "SQUARED_VULKAN_DEVICE" );
        if( want != nullptr && strcmp( want, "required" ) == 0 ) {
            fprintf( stderr, "vulkan_sprite_test: no Vulkan 1.3 device, and one is required\n" );
            return 1;
        }
        printf( "vulkan_sprite_test: no Vulkan 1.3 device here, skipped\n" );
        return 0;
    }
    assert( context.pixel_width() == k_size && context.pixel_height() == k_size );

    graphics::SpriteBatch batch;
    assert( batch.initialize( 2048 ) );
    assert( batch.valid() );

    // The clear alone: the frame's load op.
    context.clear( graphics::Color{ 1.0F, 0.0F, 0.0F, 1.0F } );
    read_frame( context );
    assert( near( at( 0, 0 ), k_red ) && near( at( 63, 63 ), k_red ) );

    // A 2 x 2 image, each texel its own colour, drawn 32 x 32 at (8, 8).
    const std::array<std::uint8_t, 16> quad = { 255, 0, 0,   255, 0,   255, 0,   255,   // top
                                                0,   0, 255, 255, 255, 255, 255, 255 }; // bottom
    graphics::Texture image;
    assert( image.create_rgba( 2, 2, quad.data() ) );
    const graphics::TextureRegion whole( image );
    const Pixel top_left = { 255, 0, 0, 255 };
    const Pixel top_right = { 0, 255, 0, 255 };
    const Pixel bottom_left = { 0, 0, 255, 255 };
    for( const auto origin :
         { graphics::CoordinateOrigin::TopLeft, graphics::CoordinateOrigin::BottomLeft } ) {
        graphics::OrthographicCamera camera{ static_cast<float>( k_size ),
                                             static_cast<float>( k_size ), origin };
        camera.update();
        context.clear( graphics::Color{ 0.0F, 0.0F, 0.0F, 1.0F } );
        assert( batch.begin( camera ) );
        // y is the quad's top under TopLeft, its bottom under BottomLeft:
        // the same place on screen either way.
        const float y = origin == graphics::CoordinateOrigin::TopLeft ? 8.0F : 64.0F - 8.0F - 32.0F;
        batch.draw( whole, 8.0F, y, 32.0F, 32.0F );
        batch.end();
        read_frame( context );
        assert( near( at( 12, 12 ), top_left ) );
        assert( near( at( 36, 12 ), top_right ) );
        assert( near( at( 12, 36 ), bottom_left ) );
        assert( near( at( 36, 36 ), k_white ) );
        assert( near( at( 4, 4 ), Pixel{ 0, 0, 0, 255 } ) );   // outside it
        assert( near( at( 44, 44 ), Pixel{ 0, 0, 0, 255 } ) ); // outside it
    }

    graphics::OrthographicCamera camera{ static_cast<float>( k_size ),
                                         static_cast<float>( k_size ) };
    camera.update();

    // An alpha texture, tinted blue, over red: full, none and half.
    const std::array<std::uint8_t, 3> coverage = { 255, 0, 128 };
    graphics::Texture glyph;
    assert( glyph.create_alpha( 3, 1, coverage.data(),
                                graphics::TextureRecoveryOptions::retain_pixels() ) );
    context.clear( graphics::Color{ 1.0F, 0.0F, 0.0F, 1.0F } );
    assert( batch.begin( camera ) );
    batch.draw( graphics::TextureRegion( glyph ), 0.0F, 0.0F, 48.0F, 16.0F,
                graphics::Color{ 0.0F, 0.0F, 1.0F, 1.0F } );
    batch.end();
    read_frame( context );
    assert( near( at( 8, 8 ), Pixel{ 0, 0, 255, 255 } ) );
    assert( near( at( 24, 8 ), k_red ) );
    // Straight alpha: 128/255 blue over red. Alpha is blended with the same
    // factors, as glBlendFunc does on gles: 0.5 * 0.5 + 1 * 0.5 = 0.75.
    assert( near( at( 40, 8 ), Pixel{ 127, 0, 128, 191 }, 3 ) );

    // A clip, from the bottom as the GUI gives it: x 16 to 32, y (from the
    // top) 8 to 24, so from the bottom 40 to 56.
    graphics::Texture white;
    assert( white.create_solid( graphics::Color{ 1.0F, 1.0F, 1.0F, 1.0F } ) );
    const graphics::TextureRegion fill( white );
    context.clear( graphics::Color{ 1.0F, 0.0F, 0.0F, 1.0F } );
    assert( batch.begin( camera ) );
    batch.set_clip( 16, k_size - 24, 16, 16 );
    batch.draw( fill, 0.0F, 0.0F, 64.0F, 64.0F );
    batch.clear_clip();
    batch.end();
    read_frame( context );
    assert( near( at( 20, 12 ), k_white ) && near( at( 31, 23 ), k_white ) );
    assert( near( at( 15, 12 ), k_red ) && near( at( 20, 7 ), k_red ) );
    assert( near( at( 32, 12 ), k_red ) && near( at( 20, 24 ), k_red ) );

    // An area cleared mid-frame, after drawing.
    context.clear( graphics::Color{ 0.0F, 0.0F, 0.0F, 1.0F } );
    assert( batch.begin( camera ) );
    batch.draw( fill, 0.0F, 0.0F, 64.0F, 64.0F );
    batch.end();
    context.clear_area( graphics::Color{ 1.0F, 0.0F, 0.0F, 1.0F }, 0, 0, 8, 8 );
    read_frame( context );
    assert( near( at( 2, 2 ), k_red ) && near( at( 10, 10 ), k_white ) );

    // 64 x 64 one-pixel sprites, twice: more than one batch (2048) and
    // more than one staging block a frame; then again, which the frame
    // keeps room for.
    for( int round = 0; round < 3; ++round ) {
        context.clear( graphics::Color{ 0.0F, 0.0F, 0.0F, 1.0F } );
        assert( batch.begin( camera ) );
        for( int pass = 0; pass < 2; ++pass ) {
            for( int y = 0; y < k_size; ++y ) {
                for( int x = 0; x < k_size; ++x ) {
                    const float shade = pass == 0 ? 0.5F : 1.0F;
                    batch.draw(
                        fill, static_cast<float>( x ), static_cast<float>( y ), 1.0F, 1.0F,
                        graphics::Color{ shade, 0.0F, ( x + y ) % 2 == 0 ? 1.0F : 0.0F, 1.0F } );
                }
            }
        }
        batch.end();
        assert( batch.skipped_draws() == 0 );
        read_frame( context );
        assert( near( at( 0, 0 ), Pixel{ 255, 0, 255, 255 } ) );
        assert( near( at( 1, 0 ), Pixel{ 255, 0, 0, 255 } ) );
        assert( near( at( 63, 62 ), Pixel{ 255, 0, 0, 255 } ) );
        assert( near( at( 63, 63 ), Pixel{ 255, 0, 255, 255 } ) );
    }

    // Turned as a phone's surface asks: the image holds the screen turned
    // (context.cpp's to_image), sprites and a cleared area alike. Screen
    // pixel (x, y) lands at the image's ...
    const std::array<std::function<std::pair<int, int>( int, int )>, 4> lands = {
        []( int x, int y ) { return std::pair{ x, y }; },
        []( int x, int y ) { return std::pair{ k_size - 1 - y, x }; },
        []( int x, int y ) { return std::pair{ k_size - 1 - x, k_size - 1 - y }; },
        []( int x, int y ) { return std::pair{ y, k_size - 1 - x }; }
    };
    for( int turn = 0; turn < 4; ++turn ) {
        assert( graphics::detail::vulkan_headless_turn( turn ) );
        context.clear( graphics::Color{ 0.0F, 0.0F, 0.0F, 1.0F } );
        assert( batch.begin( camera ) );
        batch.draw( whole, 8.0F, 8.0F, 32.0F, 32.0F );
        batch.end();
        context.clear_area( graphics::Color{ 1.0F, 0.0F, 0.0F, 1.0F }, 48, 4, 8, 4 );
        read_frame( context );
        const auto seen = [&]( int x, int y ) {
            const auto [ix, iy] = lands[static_cast<std::size_t>( turn )]( x, y );
            return at( ix, iy );
        };
        assert( near( seen( 12, 12 ), top_left ) );
        assert( near( seen( 36, 12 ), top_right ) );
        assert( near( seen( 12, 36 ), bottom_left ) );
        assert( near( seen( 36, 36 ), k_white ) );
        assert( near( seen( 50, 5 ), k_red ) && near( seen( 55, 7 ), k_red ) );
        assert( near( seen( 50, 9 ), Pixel{ 0, 0, 0, 255 } ) );
        assert( near( seen( 47, 5 ), Pixel{ 0, 0, 0, 255 } ) );
    }
    // A clip under a turn: only its square is drawn.
    assert( graphics::detail::vulkan_headless_turn( 1 ) );
    context.clear( graphics::Color{ 1.0F, 0.0F, 0.0F, 1.0F } );
    assert( batch.begin( camera ) );
    batch.set_clip( 16, k_size - 24, 16, 16 );
    batch.draw( fill, 0.0F, 0.0F, 64.0F, 64.0F );
    batch.end();
    read_frame( context );
    {
        const auto seen = [&]( int x, int y ) {
            const auto [ix, iy] = lands[1]( x, y );
            return at( ix, iy );
        };
        assert( near( seen( 20, 12 ), k_white ) && near( seen( 31, 23 ), k_white ) );
        assert( near( seen( 15, 12 ), k_red ) && near( seen( 20, 24 ), k_red ) );
    }
    assert( graphics::detail::vulkan_headless_turn( 0 ) );

    // The device lost and made again: the batch knows, and restores.
    context.destroy();
    assert( !batch.valid() );
    graphics::Context next;
    assert( next.create( config ) );
    assert( batch.restore( next ) && batch.valid() );
    assert( white.restore( next ) );
    next.clear( graphics::Color{ 0.0F, 0.0F, 0.0F, 1.0F } );
    assert( batch.begin( camera ) );
    batch.draw( graphics::TextureRegion( white ), 0.0F, 0.0F, 64.0F, 64.0F );
    batch.end();
    read_frame( next );
    assert( near( at( 32, 32 ), k_white ) );

    printf( "vulkan_sprite_test: ok\n" );
    return 0;
}
