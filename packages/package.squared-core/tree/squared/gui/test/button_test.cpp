// Button: text wider than the button shrinks to fit, down to a least share,
// when asked; cut at its edge past that.

#include <stdio.h>

import sq.app;
import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "button_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );            \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

/// Every character 10 wide, every line 20 high; the text's place and the clips kept.
class Measuring final : public Painter
{
    public:
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { static_cast<float>( text.size() ) * 10.0F, 20.0F };
        }
        void fill_rectangle( const Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view, float x, float y, sq::graphics::Color ) override
        {
            ++drawn;
            text_x = x;
            text_y = y;
        }
        void push_clip( const Rectangle & ) override { ++clips; }
        void pop_clip() override { --clips; }
        int drawn = 0;
        int clips = 0;
        float text_x = 0.0F;
        float text_y = 0.0F;
};

} // namespace

int main()
{
    Measuring painter;
    Skin skin;
    ButtonStyle style = skin.button_style( "default" );
    style.horizontal_padding = 10.0F;
    style.minimum_height = 48.0F;
    style.icon_size = 0.0F;
    skin.add_button_style( "default", style );

    // 20 characters: 200 wide, 220 with its padding.
    Button button( "Steel pipe  110 AP x" );
    CHECK( !button.shrinks_text() );
    CHECK( button.minimum_size( painter, skin ).width == 220.0F );

    // Off: drawn at its size, however narrow the button.
    button.set_bounds( 0.0F, 0.0F, 170.0F, 48.0F );
    button.paint( painter, skin, 0.0F, 0.0F );
    CHECK( button.text_scale() == 1.0F && painter.drawn == 1 && painter.clips == 0 );

    // On: 150 of room for 200 of text, three quarters, centred and clipped.
    button.set_shrink_text( true );
    CHECK( button.minimum_size( painter, skin ).width ==
           20.0F + ( 200.0F * Button::least_shrink ) );
    button.paint( painter, skin, 0.0F, 0.0F );
    CHECK( std::abs( button.text_scale() - 0.75F ) < 0.001F );
    CHECK( painter.drawn == 2 && painter.clips == 0 );
    CHECK( std::abs( painter.text_x - 10.0F ) < 0.01F );

    // Narrower than the least: the least, cut at the edge.
    button.set_bounds( 0.0F, 0.0F, 60.0F, 48.0F );
    button.paint( painter, skin, 0.0F, 0.0F );
    CHECK( button.text_scale() == Button::least_shrink && painter.drawn == 3 );

    // Room enough: its size.
    button.set_bounds( 0.0F, 0.0F, 400.0F, 48.0F );
    button.paint( painter, skin, 0.0F, 0.0F );
    CHECK( button.text_scale() == 1.0F && std::abs( painter.text_x - 100.0F ) < 0.01F );

    std::printf( "button_test: all passed\n" );
    return 0;
}
