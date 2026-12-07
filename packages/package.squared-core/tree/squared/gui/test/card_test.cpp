// Card: a title over quieter lines, wrapped to its width, tapped as a whole.

#include <stdio.h>

import sq.app;
import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "card_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );              \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

/// Every character 10 wide, every line 20 high.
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
        void draw_text( std::string_view, float, float, sq::graphics::Color ) override { ++drawn; }
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
        int drawn = 0;
};

PointerEvent at( PointerAction action, float x, float y )
{
    PointerEvent event;
    event.action = action;
    event.x = x;
    event.y = y;
    return event;
}

} // namespace

int main()
{
    Measuring painter;
    Skin skin;
    CardStyle style;
    style.padding = 10.0F;
    style.spacing = 4.0F;
    skin.add_card_style( "default", style );
    skin.minimum_touch_size = 48.0F;

    int taps = 0;
    Card card( "Kit", [&taps] { ++taps; } );
    card.set_lines( { "template.kit 0.2.0", "a kit" } );

    // Not laid out: each on one line. 18 characters, the widest: 180 + 20.
    const Size one = card.preferred_size( painter, skin );
    CHECK( one.width == 200.0F );
    CHECK( one.height == 10.0F + 20.0F + ( 4.0F + 20.0F ) * 2.0F + 10.0F );

    // 120 wide: "template.kit 0.2.0" wraps to two lines (100 inside).
    card.set_bounds( 0.0F, 0.0F, 120.0F, one.height );
    card.validate_layout( painter, skin );
    const Size wrapped = card.preferred_size( painter, skin );
    CHECK( wrapped.height == one.height + 20.0F );
    CHECK( card.minimum_size( painter, skin ).height == wrapped.height );
    // It asked for less than it wrapped to: laid out again next frame, once.
    card.act( 0.0 );
    CHECK( !card.layout_valid() );
    card.validate_layout( painter, skin );
    card.act( 0.0 );
    CHECK( card.layout_valid() );

    card.paint( painter, skin, 0.0F, 0.0F );
    CHECK( painter.drawn == 4 ); // the title, two lines of the first, the second

    // A tap on it: once; one that leaves it: none; held, pressed.
    CHECK( card.pointer_event( at( PointerAction::down, 5.0F, 5.0F ) ) && card.pressed() );
    CHECK( card.pointer_event( at( PointerAction::up, 6.0F, 6.0F ) ) && taps == 1 );
    CHECK( !card.pressed() );
    CHECK( card.pointer_event( at( PointerAction::down, 5.0F, 5.0F ) ) );
    CHECK( !card.pointer_event( at( PointerAction::up, 500.0F, 6.0F ) ) && taps == 1 );

    // Enter and Space, while focused, as a tap; other keys not.
    CHECK( card.focusable() );
    CHECK( card.key_down( sq::app::Key::enter ) && taps == 2 );
    CHECK( card.key_down( sq::app::Key::space ) && taps == 3 );
    CHECK( !card.key_down( sq::app::Key::left ) && taps == 3 );

    // Too short for the touch size: it asks for that at least.
    Card empty;
    CHECK( empty.preferred_size( painter, skin ).height == 48.0F );

    std::printf( "card_test: all passed  sizeof(Card)=%zu\n", sizeof( Card ) );
    return 0;
}
