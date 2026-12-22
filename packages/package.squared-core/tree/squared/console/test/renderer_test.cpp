// The Console renderer against the headless graphics backend, which counts
// what a SpriteBatch would have drawn: what create() makes, how a frame is
// batched, context loss, and that a draw allocates nothing. Whether a real
// driver draws the right picture is the device check's job.

#include <assert.h>
#include <stdio.h>

import sq.console;
import sq.dev;

import std;

namespace sq::graphics::detail
{
extern std::size_t g_null_draw_calls;
extern std::size_t g_null_sprites_drawn;
extern int g_null_clip_width;
extern float g_null_first_quad_uv[8];
} // namespace sq::graphics::detail

using namespace sq::console;
namespace counters = sq::graphics::detail;

namespace
{

void reset_draws() noexcept
{
    counters::g_null_draw_calls = 0;
    counters::g_null_sprites_drawn = 0;
}

} // namespace

int main()
{
    auto console = std::make_unique<Console>();
    auto renderer = std::make_unique<Renderer>();

    // Nothing happens before create().
    reset_draws();
    const Frame frame{ .x = 10, .y = 20, .width = 1060, .height = 2360, .cell = 24 };
    renderer->draw( *console, frame, 1080, 2400 );
    assert( counters::g_null_draw_calls == 0 && !renderer->valid() );

    assert( renderer->create() && renderer->valid() );

    // A full screen: more than one batch, every quad drawn once.
    for( int i = 0; i < 400; ++i ) {
        console->printf( Level::info, "%04d the quick brown fox jumps over the lazy dog", i );
    }
    std::size_t quads = 0;
    layout( *console, frame, [&]( const Quad & ) { ++quads; } );
    assert( quads > 2 * Renderer::batch_quads );

    reset_draws();
    counters::g_null_clip_width = 100; // as a clipped widget might leave it
    sq::dev::frame_begin();
    renderer->draw( *console, frame, 1080, 2400 );
    const sq::dev::FrameAllocations used = sq::dev::frame_end();
    assert( used.count == 0 );
    assert( counters::g_null_sprites_drawn == quads );
    assert( counters::g_null_draw_calls ==
            ( quads + Renderer::batch_quads - 1 ) / Renderer::batch_quads );
    assert( counters::g_null_clip_width < 0 ); // the clip is cleared

    // An empty console draws in one batch, and its first quad is the
    // background: the solid glyph, column 15 and row 7 of the 128 x 64 font.
    console->run( "clear" );
    reset_draws();
    renderer->draw( *console, frame, 1080, 2400 );
    assert( counters::g_null_draw_calls == 1 );
    const float u = static_cast<float>( ( solid_glyph % 16 ) * 8 ) / 128.0F;
    const float v = static_cast<float>( ( solid_glyph / 16 ) * 8 ) / 64.0F;
    bool corner_found = false;
    for( std::size_t corner = 0; corner < 4; ++corner ) {
        corner_found = corner_found || ( counters::g_null_first_quad_uv[corner * 2] == u &&
                                         counters::g_null_first_quad_uv[corner * 2 + 1] == v );
    }
    assert( corner_found );

    // A zero viewport draws nothing.
    reset_draws();
    renderer->draw( *console, frame, 0, 2400 );
    assert( counters::g_null_draw_calls == 0 );

    // Context loss: forget; nothing draws; then build again.
    renderer->invalidate();
    assert( !renderer->valid() );
    reset_draws();
    renderer->draw( *console, frame, 1080, 2400 );
    assert( counters::g_null_draw_calls == 0 );
    assert( renderer->create() && renderer->valid() );

    renderer->destroy();
    assert( !renderer->valid() );

    std::printf( "renderer: all assertions passed  sizeof(Renderer)=%zu  %zu quads in %zu draws\n",
                 sizeof( Renderer ), quads,
                 ( quads + Renderer::batch_quads - 1 ) / Renderer::batch_quads );
    return 0;
}
