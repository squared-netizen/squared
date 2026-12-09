// MappedText: a file's lines found by its own thread, across marks, CRLF and
// a last line without '\n' too, an empty file one empty line. CodeView: the
// gutter as wide as the line count needs, only the lines in view drawn, a
// drag scrolls, let go moving it flings on and stops at the end, a tap makes
// its line current, the keys move it and the view follows.

#include <stdio.h>

import sq.code;
import sq.files;
import sq.font;
import sq.graphics;
import sq.gui;
import sq.app;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "code_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );              \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq;

/// `text` as a file, held in memory: what a mapping gives.
[[nodiscard]] files::MappedFile held( const std::string &text )
{
    return { std::as_bytes( std::span( text.data(), text.size() ) ), true, nullptr, nullptr };
}

void mapped()
{
    {
        code::MappedText none;
        CHECK( none.line_count() == 1 && none.line( 0 ).empty() && none.indexed() );
    }
    {
        const std::string text;
        code::MappedText empty( held( text ) );
        empty.wait();
        CHECK( empty.line_count() == 1 && empty.line( 0 ).empty() );
    }
    {
        const std::string text = "one\r\ntwo\nthree";
        code::MappedText small( held( text ) );
        small.wait();
        CHECK( small.line_count() == 3 && small.line( 0 ) == "one" && small.line( 1 ) == "two" );
        CHECK( small.line( 2 ) == "three" && small.line( 3 ).empty() && small.longest() == 5 );
    }
    {
        const std::string text = "a\n";
        code::MappedText ends( held( text ) );
        ends.wait();
        CHECK( ends.line_count() == 2 && ends.line( 0 ) == "a" && ends.line( 1 ).empty() );
    }
    // Many lines: each found from its mark, forwards and back, and the
    // version moved on as they were found.
    std::string text;
    for( int i = 0; i < 10'000; ++i ) {
        text += "line " + std::to_string( i ) + '\n';
    }
    code::MappedText many( held( text ) );
    many.wait();
    CHECK( many.indexed() && many.line_count() == 10'001 && many.version() > 1 );
    CHECK( many.line( 9'999 ) == "line 9999" && many.line( 64 ) == "line 64" );
    CHECK( many.line( 65 ) == "line 65" && many.line( 63 ) == "line 63" );
    CHECK( many.line( 5'000 ) == "line 5000" && many.line( 10'000 ).empty() );
    CHECK( many.longest() == 9 );
}

/// A font whose cell is 0.4 by 0.8 of its size (8 by 16 at 20 pixels):
/// every glyph a 6 x 10 box.
class Glyphs final : public code::CodeGlyphs
{
    public:
        std::uint16_t pixels = 0;
        int looked_up = 0;
        bool prepare( std::uint16_t size ) override
        {
            pixels = size;
            return true;
        }
        [[nodiscard]] font::FontMetrics metrics() const noexcept override
        {
            return { .cell_width = static_cast<std::uint16_t>( pixels * 2 / 5 ),
                     .cell_height = static_cast<std::uint16_t>( pixels * 4 / 5 ),
                     .ascender = 12,
                     .descender = -4 };
        }
        [[nodiscard]] std::optional<font::AtlasGlyph> glyph( char32_t,
                                                             font::GlyphStyle ) noexcept override
        {
            ++looked_up;
            return font::AtlasGlyph{ .width = 6, .height = 10, .left = 1, .top = 10, .advance = 8 };
        }
        [[nodiscard]] std::uint32_t generation() const noexcept override { return 0; }
        void upload() noexcept override {}
        [[nodiscard]] const graphics::Texture &texture() const noexcept override
        {
            return texture_;
        }

    private:
        graphics::Texture texture_;
};

/// Counts glyphs drawn, and the rows they were drawn at.
class Recording final : public gui::Painter
{
    public:
        int glyphs = 0;
        float lowest = 0.0F;
        [[nodiscard]] gui::Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const gui::Rectangle &, graphics::Color ) override {}
        void stroke_rectangle( const gui::Rectangle &, graphics::Color, float ) override {}
        void draw_region( const graphics::TextureRegion &, const gui::Rectangle &at,
                          graphics::Color ) override
        {
            ++glyphs;
            lowest = std::max( lowest, at.y );
        }
        void draw_text( std::string_view, float, float, graphics::Color ) override {}
        void push_clip( const gui::Rectangle & ) override {}
        void pop_clip() override {}
};

void view()
{
    std::string text;
    for( int i = 0; i < 1'000; ++i ) {
        text += "\tx = " + std::to_string( i ) + ";\n";
    }
    code::MappedText lines( held( text ) );
    lines.wait();

    Glyphs glyphs;
    Recording painter;
    gui::Ui ui( 400.0F, 320.0F );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_model( &lines );
    ui.set_content( std::move( made ) );
    ui.layout( painter );

    // Asked for the size at the window's density; cells in logical units.
    CHECK( glyphs.pixels == 20 && view.cell_width() == 4.0F && view.line_height() == 8.0F );
    // 1,001 lines: four digits, and a cell either side.
    CHECK( view.gutter_width() == 6.0F * 4.0F );

    // Only the lines in view are drawn: 42 of them (40 and two cut), lines
    // 0-41. Each `x=N;` is 3 glyphs and N's digits; then its number's
    // digits: 0-9, 40 and 11 for the numbers 1-10; 10-41, 160 and 64.
    ui.paint( painter );
    CHECK( painter.glyphs == 40 + 11 + 160 + 64 && painter.lowest < 330.0F );

    // A drag scrolls, as far as the finger went.
    static_cast<void>( ui.pointer( gui::PointerAction::down, 200.0F, 300.0F ) );
    view.act( 0.016 );
    static_cast<void>( ui.pointer( gui::PointerAction::move, 200.0F, 250.0F ) );
    view.act( 0.016 );
    static_cast<void>( ui.pointer( gui::PointerAction::move, 200.0F, 200.0F ) );
    CHECK( view.scroll_y() == 100.0F );
    // Let go moving: it flings on, slower and slower, and stops.
    view.act( 0.016 );
    static_cast<void>( ui.pointer( gui::PointerAction::up, 200.0F, 150.0F ) );
    CHECK( view.flinging() );
    float before = view.scroll_y();
    view.act( 0.016 );
    const float first_step = view.scroll_y() - before;
    CHECK( first_step > 0.0F );
    for( int i = 0; i < 600 && view.flinging(); ++i ) {
        before = view.scroll_y();
        view.act( 0.016 );
    }
    CHECK( !view.flinging() && view.scroll_y() > 200.0F );

    // A finger down stops a fling; a tap makes its line current.
    view.set_scroll( 0.0F, 0.0F );
    static_cast<void>( ui.pointer( gui::PointerAction::down, 100.0F, 20.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, 100.0F, 20.0F ) );
    CHECK( view.current_line() == 2 );

    // Page Down moves it a screen on; the view follows.
    CHECK( view.key_down( app::Key::page_down ) );
    ui.layout( painter );
    CHECK( view.current_line() == 2 + 39 && view.scroll_y() > 0.0F );

    // It scrolls no further than the last line at the top.
    view.set_scroll( 0.0F, 1.0e9F );
    CHECK( view.scroll_y() == 1'000.0F * 8.0F );

    // A pinch: the code drawn bigger as the fingers part, from the glyphs it
    // has, the line under them staying under them; at the end, the font made
    // again at the new size, and told.
    float kept = 0.0F;
    view.set_on_zoom(
        []( void *context, float size ) noexcept { *static_cast<float *>( context ) = size; },
        &kept );
    view.set_scroll( 0.0F, 80.0F );                                         // line 10 at the top
    CHECK( view.pinch( { gui::PinchPhase::begin, 1.0F, 100.0F, 40.0F } ) ); // line 15 under them
    CHECK( view.pinch( { gui::PinchPhase::change, 1.5F, 100.0F, 40.0F } ) );
    CHECK( view.zoom() == 1.5F && view.line_height() == 12.0F && glyphs.pixels == 20 );
    CHECK( ( view.scroll_y() + 40.0F ) / view.line_height() == 15.0F );
    CHECK( view.pinch( { gui::PinchPhase::change, 2.0F, 100.0F, 40.0F } ) );
    CHECK( view.pinch( { gui::PinchPhase::end, 2.0F, 100.0F, 40.0F } ) );
    ui.layout( painter );
    CHECK( kept == 20.0F && view.font_size() == 20.0F && glyphs.pixels == 40 );
    CHECK( view.zoom() == 1.0F && view.line_height() == 16.0F );
    CHECK( ( view.scroll_y() + 40.0F ) / view.line_height() == 15.0F );
    // Never past the most: a pinch far apart stops there.
    CHECK( view.pinch( { gui::PinchPhase::begin, 1.0F, 100.0F, 40.0F } ) );
    CHECK( view.pinch( { gui::PinchPhase::change, 100.0F, 100.0F, 40.0F } ) );
    CHECK( view.zoom() * view.font_size() == code::CodeView::most_font );
}

} // namespace

int main()
{
    mapped();
    view();
    std::puts( "code_test: ok" );
    return 0;
}
