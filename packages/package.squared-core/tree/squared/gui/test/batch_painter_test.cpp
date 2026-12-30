// BatchPainter against the headless backend.
//
// Two things here cannot be seen by looking at the screen: how many draw calls
// an interface costs, and whether a clip rectangle was converted into the
// right scissor. The null backend records both.

#include <assert.h>

import sq.graphics;
import sq.gui;

import std;

namespace sq::graphics::detail
{
extern std::size_t g_null_draw_calls;
extern std::size_t g_null_sprites_drawn;
extern int g_null_clip_x;
extern int g_null_clip_y;
extern int g_null_clip_width;
extern int g_null_clip_height;
} // namespace sq::graphics::detail

using namespace sq;
namespace counters = sq::graphics::detail;

namespace
{

void reset()
{
    counters::g_null_draw_calls = 0;
    counters::g_null_sprites_drawn = 0;
    counters::g_null_clip_width = -1;
}

graphics::Texture make_texture()
{
    const unsigned char pixels[4] = { 255, 255, 255, 255 };
    graphics::Texture texture;
    const bool created =
        texture.create_rgba( 1, 1, pixels, graphics::TextureRecoveryOptions::retain_pixels() );
    assert( created );
    return texture;
}

} // namespace

int main()
{
    graphics::OrthographicCamera camera{ 640.0F, 480.0F };
    camera.update();

    // One "atlas page" holding both the widget graphics and the white texel,
    // which is how a real skin is packed.
    graphics::Texture atlas_page = make_texture();
    const graphics::TextureRegion skin_region{ atlas_page };
    const graphics::TextureRegion skin_white{ atlas_page };

    graphics::SpriteBatch batch;
    assert( batch.initialize( 256 ) );

    // --- the whole point of taking white from the skin --------------------
    {
        reset();
        gui::BatchPainter painter{ batch, nullptr };
        assert( painter.set_fill_source( &skin_white ) );

        assert( batch.begin( camera ) );
        painter.draw_region( skin_region, { 0.0F, 0.0F, 10.0F, 10.0F } );
        painter.fill_rectangle( { 0.0F, 0.0F, 10.0F, 10.0F }, graphics::Color::white() );
        painter.draw_region( skin_region, { 10.0F, 0.0F, 10.0F, 10.0F } );
        painter.fill_rectangle( { 10.0F, 0.0F, 10.0F, 10.0F }, graphics::Color::white() );
        batch.end();

        // fills share the page with the graphics, so it is all one call
        assert( counters::g_null_draw_calls == 1 );
        assert( counters::g_null_sprites_drawn == 4 );
    }

    // --- and what it costs when the skin has no white region --------------
    {
        reset();
        gui::BatchPainter painter{ batch, nullptr };
        assert( painter.set_fill_source( nullptr ) ); // owns a 1x1 instead

        assert( batch.begin( camera ) );
        painter.draw_region( skin_region, { 0.0F, 0.0F, 10.0F, 10.0F } );
        painter.fill_rectangle( { 0.0F, 0.0F, 10.0F, 10.0F }, graphics::Color::white() );
        painter.draw_region( skin_region, { 10.0F, 0.0F, 10.0F, 10.0F } );
        painter.fill_rectangle( { 10.0F, 0.0F, 10.0F, 10.0F }, graphics::Color::white() );
        batch.end();

        // every fill is a texture switch: four sprites, four draw calls
        assert( counters::g_null_draw_calls == 4 );
    }

    // --- stroke is four fills ---------------------------------------------
    {
        reset();
        gui::BatchPainter painter{ batch, nullptr };
        assert( painter.set_fill_source( &skin_white ) );
        assert( batch.begin( camera ) );
        painter.stroke_rectangle( { 0.0F, 0.0F, 20.0F, 20.0F }, graphics::Color::white(), 2.0F );
        batch.end();
        assert( counters::g_null_sprites_drawn == 4 );
        assert( counters::g_null_draw_calls == 1 );
    }

    // --- the clip conversion: logical, top-left -> pixels, bottom-left -----
    {
        reset();
        gui::BatchPainter painter{ batch, nullptr };
        assert( painter.set_fill_source( &skin_white ) );
        // logical 640x480 drawn into a 1280x960 framebuffer: scale 2
        painter.set_viewport( 640.0F, 480.0F, 1280, 960 );

        assert( batch.begin( camera ) );
        // a band across the top of the screen in GUI coordinates
        painter.push_clip( { 0.0F, 0.0F, 640.0F, 48.0F } );
        assert( painter.clip_depth() == 1 );
        assert( counters::g_null_clip_x == 0 );
        assert( counters::g_null_clip_width == 1280 );
        assert( counters::g_null_clip_height == 96 );
        // the top of the GUI is the top of the framebuffer, which in scissor
        // coordinates is the far end: 960 - 0 - 96
        assert( counters::g_null_clip_y == 864 );

        painter.pop_clip();
        assert( painter.clip_depth() == 0 );
        assert( counters::g_null_clip_width == -1 ); // cleared
        batch.end();
    }

    // --- nested clips intersect, never widen ------------------------------
    {
        reset();
        gui::BatchPainter painter{ batch, nullptr };
        assert( painter.set_fill_source( &skin_white ) );
        painter.set_viewport( 640.0F, 480.0F, 640, 480 );

        assert( batch.begin( camera ) );
        painter.push_clip( { 100.0F, 100.0F, 200.0F, 200.0F } );
        // a child asking for more than its parent allowed gets the overlap
        painter.push_clip( { 0.0F, 0.0F, 640.0F, 480.0F } );
        assert( counters::g_null_clip_x == 100 );
        assert( counters::g_null_clip_width == 200 );
        assert( counters::g_null_clip_height == 200 );

        painter.pop_clip();
        assert( counters::g_null_clip_x == 100 ); // back to the parent
        painter.pop_clip();
        assert( counters::g_null_clip_width == -1 );
        batch.end();
    }

    // --- a clip change flushes what was queued under the old one ----------
    {
        reset();
        gui::BatchPainter painter{ batch, nullptr };
        assert( painter.set_fill_source( &skin_white ) );
        painter.set_viewport( 640.0F, 480.0F, 640, 480 );

        assert( batch.begin( camera ) );
        painter.fill_rectangle( { 0.0F, 0.0F, 10.0F, 10.0F }, graphics::Color::white() );
        assert( counters::g_null_draw_calls == 0 );
        painter.push_clip( { 0.0F, 0.0F, 100.0F, 100.0F } );
        // the queued fill belonged to the unclipped state and had to be drawn
        assert( counters::g_null_draw_calls == 1 );
        painter.fill_rectangle( { 0.0F, 0.0F, 10.0F, 10.0F }, graphics::Color::white() );
        painter.pop_clip();
        assert( counters::g_null_draw_calls == 2 );
        batch.end();
    }

    // --- nesting past the tracked depth does not misclip -------------------
    {
        reset();
        gui::BatchPainter painter{ batch, nullptr };
        assert( painter.set_fill_source( &skin_white ) );
        painter.set_viewport( 640.0F, 480.0F, 640, 480 );
        assert( batch.begin( camera ) );

        painter.push_clip( { 10.0F, 10.0F, 100.0F, 100.0F } );
        for( int i = 0; i < 40; ++i ) {
            painter.push_clip( { 0.0F, 0.0F, 640.0F, 480.0F } );
        }
        assert( painter.clip_depth() == 41 );
        // still the innermost tracked clip, not a wider one
        assert( counters::g_null_clip_width == 100 );
        for( int i = 0; i < 41; ++i ) {
            painter.pop_clip();
        }
        assert( painter.clip_depth() == 0 );
        assert( counters::g_null_clip_width == -1 );
        batch.end();
    }

    // --- an unbalanced pop is ignored rather than underflowing -------------
    {
        gui::BatchPainter painter{ batch, nullptr };
        painter.pop_clip();
        assert( painter.clip_depth() == 0 );
    }

    // --- text with no font draws nothing and measures to zero -------------
    {
        reset();
        gui::BatchPainter painter{ batch, nullptr };
        assert( painter.set_fill_source( &skin_white ) );
        const gui::Size size = painter.measure_text( "hello" );
        assert( size.width == 0.0F && size.height == 0.0F );

        assert( batch.begin( camera ) );
        painter.draw_text( "hello", 0.0F, 0.0F, graphics::Color::white() );
        batch.end();
        assert( counters::g_null_draw_calls == 0 );
    }

    // --- a null font is the painter's default: a style with none shows words
    {
        constexpr std::string_view k_font =
            "info face=\"t\" size=16 bold=0 italic=0 charset=\"\" unicode=1 stretchH=100 "
            "smooth=1 aa=1 padding=0,0,0,0 spacing=1,1\n"
            "common lineHeight=16 base=12 scaleW=64 scaleH=64 pages=1 packed=0\n"
            "page id=0 file=\"t.png\"\n"
            "chars count=2\n"
            "char id=65 x=0 y=0 width=8 height=12 xoffset=0 yoffset=2 xadvance=9 page=0 chnl=15\n"
            "char id=66 x=8 y=0 width=7 height=12 xoffset=1 yoffset=2 xadvance=8 page=0 chnl=15\n";
        graphics::BitmapFont bitmap;
        const bool loaded = bitmap.load( k_font ).has_value();
        assert( loaded );
        static_cast<void>( loaded );
        const std::vector<unsigned char> pixels( 64 * 64 * 4, 255 );
        graphics::Texture page;
        const bool made = page.create_rgba( 64, 64, pixels.data(),
                                            graphics::TextureRecoveryOptions::retain_pixels() );
        assert( made );
        static_cast<void>( made );
        const gui::ResourceResult<gui::FontResource> resolved = gui::FontResource::resolved_from(
            "t.fnt", std::move( bitmap ), { graphics::TextureRegion{ page } } );
        assert( resolved.has_value() );
        const gui::FontResource &font = *resolved;

        reset();
        gui::BatchPainter painter{ batch, &font };
        const gui::Size measured = painter.measure_text( "AB", nullptr );
        const gui::Size named = painter.measure_text( "AB", &font );
        assert( measured.width > 0.0F && measured.width == named.width &&
                measured.height == named.height );
        assert( batch.begin( camera ) );
        painter.draw_text( "AB", 0.0F, 0.0F, nullptr, graphics::Color::white() );
        batch.end();
        assert( counters::g_null_sprites_drawn == 2 );

        // Through a scaled painter too, drawn to its scale.
        reset();
        gui::ScaledPainter scaled( painter );
        scaled.set_transform( 0.0F, 0.0F, 2.0F );
        assert( scaled.measure_text( "AB", nullptr ).width == measured.width );
        assert( batch.begin( camera ) );
        scaled.draw_text( "AB", 0.0F, 0.0F, nullptr, graphics::Color::white() );
        batch.end();
        assert( counters::g_null_sprites_drawn == 2 );

        // With a layout kept outside it: the text is laid out there, so a
        // painter made each frame (SwipeKey's) reuses its storage.
        reset();
        graphics::GlyphLayout kept;
        {
            gui::ScaledPainter through( painter, kept );
            through.set_transform( 0.0F, 0.0F, 0.5F );
            assert( batch.begin( camera ) );
            through.draw_text( "AB", 0.0F, 0.0F, nullptr, graphics::Color::white() );
            batch.end();
        }
        assert( counters::g_null_sprites_drawn == 2 && kept.glyphs().size() == 2 );
    }

    // --- end() leaves no clip set for whatever draws next -----------------
    {
        reset();
        gui::BatchPainter painter{ batch, nullptr };
        assert( painter.set_fill_source( &skin_white ) );
        painter.set_viewport( 640.0F, 480.0F, 640, 480 );
        assert( batch.begin( camera ) );
        painter.push_clip( { 0.0F, 0.0F, 10.0F, 10.0F } );
        batch.end();
        assert( counters::g_null_clip_width == -1 );
    }

    std::printf( "batch painter: all assertions passed  sizeof(BatchPainter)=%zu\n",
                 sizeof( gui::BatchPainter ) );
    return 0;
}
