// NumberField: − and + step it; a drag along the value changes it, finer
// with a second finger down; a tap types it, the number keyboard raised
// (through TextInputHost) and dropped again; the value clamped and snapped;
// told once a change, through a function and a context.

#include <stdio.h>

import sq.gui;
import sq.app;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "number_field_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );      \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

class Quiet final : public Painter
{
    public:
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view, float, float, sq::graphics::Color ) override {}
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

/// The platform's text input: what was asked of it.
class Keyboard final : public sq::app::TextInputService
{
    public:
        void start( const sq::app::TextInputRequest &request ) override
        {
            active_ = true;
            last = request;
            ++starts;
        }
        void update_area( const sq::app::TextInputArea & ) override {}
        void stop() override { active_ = false; }
        [[nodiscard]] bool active() const noexcept override { return active_; }
        sq::app::TextInputRequest last{};
        int starts = 0;

    private:
        bool active_ = false;
};

[[nodiscard]] bool near( double a, double b )
{
    return std::abs( a - b ) < 1e-9;
}

/// A tap as a finger makes it: never still, it moves a little between down and up.
void tap( Ui &ui, float x, float y )
{
    static_cast<void>( ui.pointer( PointerAction::down, x, y ) );
    static_cast<void>( ui.pointer( PointerAction::move, x + 1.0F, y + 1.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, x + 1.0F, y + 1.0F ) );
}

} // namespace

int main()
{
    Ui ui( 400.0F, 800.0F );
    Quiet painter;
    Keyboard keyboard;
    ui.set_text_input_service( &keyboard );

    std::vector<double> told;
    auto content = std::make_unique<LinearLayout>();
    auto made = std::make_unique<NumberField>( 0.0, 10.0, 5.0 );
    NumberField &field = *made;
    content->add( std::move( made ) );
    ui.set_content( std::move( content ) );
    field.set_on_change(
        []( void *context, NumberField &, double v ) {
            static_cast<std::vector<double> *>( context )->push_back( v );
        },
        &told );
    ui.layout( painter );

    const Rectangle box = root_bounds( field );
    const float sw = ui.skin().number_field_style( "default" ).step_width;
    const float minus_x = box.x + ( sw * 0.5F );
    const float plus_x = box.x + box.width - ( sw * 0.5F );
    const float mid_x = box.x + ( box.width * 0.5F );
    const float mid_y = box.y + ( box.height * 0.5F );

    // Shown with as many decimals as there is no step for: 2.
    CHECK( field.text() == "5.00" );

    // − and +: by 1 with no step; told once each.
    tap( ui, plus_x, mid_y );
    tap( ui, minus_x, mid_y );
    tap( ui, minus_x, mid_y );
    CHECK( near( field.value(), 4.0 ) && told.size() == 3 );

    // A step: values snap to it from the minimum; − and + go by it; shown as it is.
    field.set_step( 0.25 );
    field.set_value( 3.1 );
    CHECK( near( field.value(), 3.0 ) && field.text() == "3.00" );
    tap( ui, plus_x, mid_y );
    CHECK( near( field.value(), 3.25 ) );
    field.set_step( 0.5 );
    CHECK( field.text() == "3.5" || field.text() == "3.0" );

    // Clamped to its range.
    field.set_step( 1.0 );
    field.set_value( 99.0 );
    CHECK( near( field.value(), 10.0 ) && field.text() == "10" );
    tap( ui, plus_x, mid_y );
    CHECK( near( field.value(), 10.0 ) );

    // A drag along the value: a step each drag_slop; no keyboard.
    field.set_value( 5.0 );
    const int starts = keyboard.starts;
    static_cast<void>( ui.pointer( PointerAction::down, mid_x, mid_y ) );
    static_cast<void>(
        ui.pointer( PointerAction::move, mid_x + ( NumberField::drag_slop * 3.5F ), mid_y ) );
    CHECK( field.dragging() && near( field.value(), 8.0 ) );
    static_cast<void>(
        ui.pointer( PointerAction::move, mid_x - ( NumberField::drag_slop * 2.5F ), mid_y ) );
    CHECK( near( field.value(), 3.0 ) );
    static_cast<void>(
        ui.pointer( PointerAction::up, mid_x - ( NumberField::drag_slop * 2.5F ), mid_y ) );
    CHECK( !field.dragging() && !field.editing() && keyboard.starts == starts );

    // A second finger down on it: the drag goes a tenth as far (drag step 1 → 0.1,
    // snapped to no step here).
    field.set_step( 0.0 );
    field.set_drag_step( 1.0 );
    field.set_value( 5.0 );
    static_cast<void>( ui.pointer( PointerAction::down, mid_x, mid_y, 0, 1 ) );
    static_cast<void>( ui.pointer( PointerAction::down, mid_x + 2.0F, mid_y, 0, 2 ) );
    static_cast<void>(
        ui.pointer( PointerAction::move, mid_x + ( NumberField::drag_slop * 5.5F ), mid_y, 0, 1 ) );
    CHECK( field.dragging() && near( field.value(), 5.5 ) );
    static_cast<void>( ui.pointer( PointerAction::up, mid_x + 2.0F, mid_y, 0, 2 ) );
    static_cast<void>(
        ui.pointer( PointerAction::up, mid_x + ( NumberField::drag_slop * 5.5F ), mid_y, 0, 1 ) );
    CHECK( !field.dragging() );

    // A tap on the value: typing, the number keyboard up.
    field.set_value( 5.0 );
    tap( ui, mid_x, mid_y );
    CHECK( field.editing() && keyboard.active() );
    CHECK( keyboard.last.purpose == sq::app::TextInputPurpose::number );
    CHECK( field.text() == "5.00" ); // nothing typed yet: the value it has
    CHECK( ui.text_input( "7,5x" ) && field.text() == "7.5" );
    CHECK( ui.key_down( sq::app::Key::enter ) );
    CHECK( !field.editing() && !keyboard.active() && near( field.value(), 7.5 ) );

    // Escape keeps what it had; what is not a number too; too much is clamped.
    tap( ui, mid_x, mid_y );
    CHECK( ui.text_input( "3" ) && ui.key_down( sq::app::Key::escape ) );
    CHECK( near( field.value(), 7.5 ) );
    tap( ui, mid_x, mid_y );
    CHECK( ui.text_input( "1-2" ) && ui.key_down( sq::app::Key::enter ) );
    CHECK( near( field.value(), 7.5 ) );
    tap( ui, mid_x, mid_y );
    CHECK( ui.text_input( "42" ) && ui.key_down( sq::app::Key::backspace ) );
    CHECK( field.text() == "4" );
    CHECK( ui.text_input( "00" ) && ui.key_down( sq::app::Key::enter ) );
    CHECK( near( field.value(), 10.0 ) );

    // Left, while typing, leaves: what was typed is taken, the keyboard goes.
    tap( ui, mid_x, mid_y );
    CHECK( ui.text_input( "2" ) );
    ui.clear_focus();
    CHECK( !field.editing() && !keyboard.active() && near( field.value(), 2.0 ) );

    // Keys, focused and not typing: Left and Right step it.
    tap( ui, plus_x, mid_y );
    CHECK( near( field.value(), 3.0 ) );
    CHECK( ui.key_down( sq::app::Key::left ) && near( field.value(), 2.0 ) );
    CHECK( ui.key_down( sq::app::Key::right ) && near( field.value(), 3.0 ) );

    // Disabled: taps do nothing.
    field.set_enabled( false );
    tap( ui, plus_x, mid_y );
    CHECK( near( field.value(), 3.0 ) );

    // The range given the other way round, and the value kept inside it.
    NumberField reversed( 10.0, -10.0, 50.0 );
    CHECK( near( reversed.minimum(), -10.0 ) && near( reversed.maximum(), 10.0 ) );
    CHECK( near( reversed.value(), 10.0 ) );

    std::puts( "number_field_test: all passed" );
    return 0;
}
