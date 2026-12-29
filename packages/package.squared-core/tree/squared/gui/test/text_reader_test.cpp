// TextReader: what a person could read, and where. A text clipped away is
// not there, one cut is there as the part that shows, one under an opaque
// fill is gone and one under a scrim is not; and a tree painted through it
// says its labels.

#include <stdio.h>
#include <stdlib.h>

import sq.graphics;
import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "text_reader_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );       \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq;

/// Measures ten units a byte, twenty tall; draws nothing.
class Measures final : public gui::Painter
{
    public:
        [[nodiscard]] gui::Size measure_text( std::string_view text ) override
        {
            return { static_cast<float>( text.size() ) * 10.0F, 20.0F };
        }
        [[nodiscard]] gui::Size measure_text( std::string_view text,
                                              const gui::FontResource * /*font*/ ) override
        {
            return measure_text( text );
        }
        void fill_rectangle( const gui::Rectangle & /*rectangle*/,
                             graphics::Color /*color*/ ) override
        {}
        void stroke_rectangle( const gui::Rectangle & /*rectangle*/, graphics::Color /*color*/,
                               float /*thickness*/ ) override
        {}
        void draw_region( const graphics::TextureRegion & /*region*/,
                          const gui::Rectangle & /*rectangle*/, graphics::Color /*color*/ ) override
        {}
        void draw_text( std::string_view /*text*/, float /*x*/, float /*y*/,
                        graphics::Color /*color*/ ) override
        {}
        void push_clip( const gui::Rectangle & /*rectangle*/ ) override {}
        void pop_clip() override {}
};

[[nodiscard]] bool says( const gui::TextReader &reader, std::string_view text )
{
    return std::ranges::any_of( reader.texts(), [text]( const gui::TextReader::Text &one ) {
        return one.text == text;
    } );
}

} // namespace

int main()
{
    constexpr graphics::Color ink = graphics::Color::white();
    Measures measures;
    {
        gui::TextReader reader( measures );
        reader.push_clip( { 0.0F, 0.0F, 100.0F, 100.0F } );
        reader.push_clip( { 50.0F, 0.0F, 100.0F, 100.0F } ); // nested: 50 to 100
        reader.draw_text( "cut here", 40.0F, 10.0F, ink );
        reader.draw_text( "left", 0.0F, 10.0F, ink );
        reader.pop_clip();
        reader.draw_text( "below", 0.0F, 100.0F, ink );
        reader.pop_clip();
        CHECK( reader.texts().size() == 1 );
        const gui::Rectangle &area = reader.texts().front().area;
        CHECK( area.x == 50.0F && area.width == 50.0F && area.y == 10.0F && area.height == 20.0F );
    }
    {
        gui::TextReader reader( measures );
        reader.draw_text( "under a pane", 0.0F, 0.0F, ink );
        reader.draw_text( "under a scrim", 0.0F, 200.0F, ink );
        reader.fill_rectangle( { 0.0F, 0.0F, 300.0F, 300.0F }, { 0.0F, 0.0F, 0.0F, 0.5F } );
        reader.fill_rectangle( { 0.0F, 0.0F, 300.0F, 100.0F }, { 0.0F, 0.0F, 0.0F, 1.0F } );
        reader.draw_text( "the pane's", 0.0F, 0.0F, ink );
        reader.draw_text( "clear", 0.0F, 50.0F, { 1.0F, 1.0F, 1.0F, 0.0F } );
        CHECK( !says( reader, "under a pane" ) );
        CHECK( says( reader, "under a scrim" ) && says( reader, "the pane's" ) );
        CHECK( reader.texts().size() == 2 );
    }
    std::puts( "text_reader_test: ok" );
    return 0;
}
