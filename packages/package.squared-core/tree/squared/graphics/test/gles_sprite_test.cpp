// SpriteBatch on the GLES backend, the one a phone draws with, into a buffer
// off screen and read back: what vulkan_sprite_test asks of the other
// backend. CI runs it on Mesa's llvmpipe; on a machine with no GLES 3.0 it
// says so and passes, unless SQUARED_GLES_DEVICE=required.
//
// The Context is a window's (graphics/src/gles/context.cpp), so this makes
// EGL's own context, with no surface, and clears by hand: what is tested is
// the batch's shader and vertices, and Texture's uploads.

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

import sq.graphics;

import std;

using namespace sq;

namespace
{

constexpr int k_size = 64;

using Pixel = std::array<std::uint8_t, 4>;

/// A GLES 3.0 context, current, with a k_size square to draw into.
bool make_context()
{
    const auto platform_display = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(
        eglGetProcAddress( "eglGetPlatformDisplayEXT" ) );
    EGLDisplay display =
        platform_display != nullptr
            ? platform_display( EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr )
            : EGL_NO_DISPLAY;
    if( display == EGL_NO_DISPLAY || eglInitialize( display, nullptr, nullptr ) != EGL_TRUE ||
        eglBindAPI( EGL_OPENGL_ES_API ) != EGL_TRUE ) {
        return false;
    }
    const std::array<EGLint, 5> wanted = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE,
                                           EGL_OPENGL_ES3_BIT, EGL_NONE };
    EGLConfig config = nullptr;
    EGLint count = 0;
    if( eglChooseConfig( display, wanted.data(), &config, 1, &count ) != EGL_TRUE || count == 0 ) {
        return false;
    }
    const std::array<EGLint, 3> version = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
    EGLContext context = eglCreateContext( display, config, EGL_NO_CONTEXT, version.data() );
    if( context == EGL_NO_CONTEXT ||
        eglMakeCurrent( display, EGL_NO_SURFACE, EGL_NO_SURFACE, context ) != EGL_TRUE ) {
        return false;
    }
    GLuint colour = 0;
    GLuint target = 0;
    glGenRenderbuffers( 1, &colour );
    glBindRenderbuffer( GL_RENDERBUFFER, colour );
    glRenderbufferStorage( GL_RENDERBUFFER, GL_RGBA8, k_size, k_size );
    glGenFramebuffers( 1, &target );
    glBindFramebuffer( GL_FRAMEBUFFER, target );
    glFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colour );
    glViewport( 0, 0, k_size, k_size );
    return glCheckFramebufferStatus( GL_FRAMEBUFFER ) == GL_FRAMEBUFFER_COMPLETE;
}

void clear( graphics::Color color )
{
    glClearColor( color.red, color.green, color.blue, color.alpha );
    glClear( GL_COLOR_BUFFER_BIT );
}

/// The pixel at (x, y), y from the top.
Pixel at( int x, int y )
{
    Pixel out{};
    glReadPixels( x, k_size - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out.data() );
    return out;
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
constexpr Pixel k_black = { 0, 0, 0, 255 };
constexpr graphics::Color red{ 1.0F, 0.0F, 0.0F, 1.0F };
constexpr graphics::Color black{ 0.0F, 0.0F, 0.0F, 1.0F };

} // namespace

int main()
{
    if( !make_context() ) {
        const char *want = getenv( "SQUARED_GLES_DEVICE" );
        if( want != nullptr && strcmp( want, "required" ) == 0 ) {
            fprintf( stderr, "gles_sprite_test: no GLES 3.0 here, and one is required\n" );
            return 1;
        }
        printf( "gles_sprite_test: no GLES 3.0 here, skipped\n" );
        return 0;
    }
    graphics::SpriteBatch batch;
    assert( batch.initialize( 2048 ) );
    assert( batch.valid() );

    // A 2 x 2 image, each texel its own colour, drawn 32 x 32 at (8, 8):
    // the right way up under both camera origins.
    const std::array<std::uint8_t, 16> quad = { 255, 0, 0,   255, 0,   255, 0,   255,   // top
                                                0,   0, 255, 255, 255, 255, 255, 255 }; // bottom
    graphics::Texture image;
    assert( image.create_rgba( 2, 2, quad.data() ) );
    const graphics::TextureRegion whole( image );
    for( const auto origin :
         { graphics::CoordinateOrigin::TopLeft, graphics::CoordinateOrigin::BottomLeft } ) {
        graphics::OrthographicCamera camera{ static_cast<float>( k_size ),
                                             static_cast<float>( k_size ), origin };
        camera.update();
        clear( black );
        assert( batch.begin( camera ) );
        const float y = origin == graphics::CoordinateOrigin::TopLeft ? 8.0F : 64.0F - 8.0F - 32.0F;
        batch.draw( whole, 8.0F, y, 32.0F, 32.0F );
        batch.end();
        assert( near( at( 12, 12 ), k_red ) );
        assert( near( at( 36, 12 ), Pixel{ 0, 255, 0, 255 } ) );
        assert( near( at( 12, 36 ), Pixel{ 0, 0, 255, 255 } ) );
        assert( near( at( 36, 36 ), k_white ) );
        assert( near( at( 4, 4 ), k_black ) && near( at( 44, 44 ), k_black ) ); // outside it
    }

    graphics::OrthographicCamera camera{ static_cast<float>( k_size ),
                                         static_cast<float>( k_size ) };
    camera.update();

    // An alpha texture, tinted blue, over red: full, none and half.
    const std::array<std::uint8_t, 3> coverage = { 255, 0, 128 };
    graphics::Texture glyph;
    assert( glyph.create_alpha( 3, 1, coverage.data(),
                                graphics::TextureRecoveryOptions::retain_pixels() ) );
    clear( red );
    assert( batch.begin( camera ) );
    batch.draw( graphics::TextureRegion( glyph ), 0.0F, 0.0F, 48.0F, 16.0F,
                graphics::Color{ 0.0F, 0.0F, 1.0F, 1.0F } );
    batch.end();
    assert( near( at( 8, 8 ), Pixel{ 0, 0, 255, 255 } ) );
    assert( near( at( 24, 8 ), k_red ) );
    assert( near( at( 40, 8 ), Pixel{ 127, 0, 128, 191 }, 3 ) );

    // Every channel of the colour, each its own value, to a byte.
    graphics::Texture white;
    assert( white.create_solid( graphics::Color::white() ) );
    const graphics::TextureRegion fill( white );
    clear( black );
    assert( batch.begin( camera ) );
    batch.draw( fill, 0.0F, 0.0F, 64.0F, 64.0F, graphics::Color{ 0.2F, 0.4F, 0.6F, 1.0F } );
    batch.end();
    assert( near( at( 32, 32 ), Pixel{ 51, 102, 153, 255 }, 1 ) );

    // A clip, from the bottom as the GUI gives it: x 16 to 32, y (from the
    // top) 8 to 24.
    clear( red );
    assert( batch.begin( camera ) );
    batch.set_clip( 16, k_size - 24, 16, 16 );
    batch.draw( fill, 0.0F, 0.0F, 64.0F, 64.0F );
    batch.clear_clip();
    batch.end();
    assert( near( at( 20, 12 ), k_white ) && near( at( 31, 23 ), k_white ) );
    assert( near( at( 15, 12 ), k_red ) && near( at( 20, 7 ), k_red ) );
    assert( near( at( 32, 12 ), k_red ) && near( at( 20, 24 ), k_red ) );

    // More sprites than a batch holds, twice over.
    clear( black );
    assert( batch.begin( camera ) );
    for( int pass = 0; pass < 2; ++pass ) {
        for( int y = 0; y < k_size; ++y ) {
            for( int x = 0; x < k_size; ++x ) {
                batch.draw( fill, static_cast<float>( x ), static_cast<float>( y ), 1.0F, 1.0F,
                            graphics::Color{ pass == 0 ? 0.5F : 1.0F, 0.0F,
                                             ( x + y ) % 2 == 0 ? 1.0F : 0.0F, 1.0F } );
            }
        }
    }
    batch.end();
    assert( batch.skipped_draws() == 0 );
    assert( near( at( 0, 0 ), Pixel{ 255, 0, 255, 255 } ) && near( at( 1, 0 ), k_red ) );
    assert( near( at( 63, 62 ), k_red ) && near( at( 63, 63 ), Pixel{ 255, 0, 255, 255 } ) );
    assert( glGetError() == GL_NO_ERROR );

    printf( "gles_sprite_test: ok (%s)\n",
            reinterpret_cast<const char *>( glGetString( GL_RENDERER ) ) );
    return 0;
}
