// Button: text wider than the button shrinks to fit, down to a least share,
// when asked; cut at its edge past that. And what is told of a press: a tap
// that destroys its own button, listeners added and removed as they are told.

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

PointerEvent pointer( PointerAction action )
{
    PointerEvent event;
    event.action = action;
    event.x = 5.0F;
    event.y = 5.0F;
    return event;
}

/// A tap that rebuilds what holds the button, as a screen's often does.
void tap_destroys_its_button()
{
    auto holder = std::make_unique<LinearLayout>();
    std::string opened;
    auto made = std::make_unique<Button>( "Open" );
    made->set_bounds( 0.0F, 0.0F, 80.0F, 48.0F );
    made->set_on_click( [&holder, &opened, path = std::string( "a/path/longer/than/a/pointer" )] {
        holder.reset(); // the button with it
        opened = path;
    } );
    auto &button = static_cast<Button &>( holder->add( std::move( made ) ) );
    CHECK( button.pointer_event( pointer( PointerAction::down ) ) );
    CHECK( button.pointer_event( pointer( PointerAction::up ) ) );
    CHECK( holder == nullptr && opened == "a/path/longer/than/a/pointer" );
}

/// One listener takes the next away and adds another: the one gone is not
/// told, the new one not until the next event.
void listeners_change_as_they_are_told()
{
    Ui ui( 100.0F, 100.0F );
    auto made = std::make_unique<Button>( "Go" );
    Button &button = *made;
    std::string told;
    InputListenerId second = 0;
    bool first_time = true;
    static_cast<void>( button.add_input_listener(
        [&]( InputEvent & ) {
            told += 'a';
            if( std::exchange( first_time, false ) ) {
                CHECK( button.remove_input_listener( second ) );
                static_cast<void>(
                    button.add_input_listener( [&told]( InputEvent & ) { told += 'c'; }, true ) );
            }
        },
        true ) );
    second = button.add_input_listener( [&told]( InputEvent & ) { told += 'b'; }, true );
    ui.set_content( std::move( made ) );
    Measuring painter;
    ui.layout( painter );
    static_cast<void>( ui.pointer( PointerAction::down, 5.0F, 5.0F ) );
    CHECK( told == "a" );
    static_cast<void>( ui.pointer( PointerAction::up, 5.0F, 5.0F ) );
    CHECK( told == "aac" );
}

} // namespace

int main()
{
    tap_destroys_its_button();
    listeners_change_as_they_are_told();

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
