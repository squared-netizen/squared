// Keys and navigation, from an app::Event to the focused widget.
//
// The platform layer and the GUI share one key, one modifier and one
// navigation type, so nothing converts them on the way. This checks that what
// a widget receives is exactly what the event carried, for every named key,
// and that focus moves and unknown input behave as before the merge.

#include <assert.h>

import sq.app;
import sq.gui;

import std;

using namespace sq;

namespace
{

// A focusable widget that records every key it is given and takes them all.
struct Recorder final : gui::Widget
{
        int downs = 0;
        app::Key last = app::Key::unknown;
        app::KeyModifiers modifiers;

        int texts = 0;
        int key_texts = 0;
        std::string text;

        bool key_down( app::Key key, app::KeyModifiers held ) override
        {
            ++downs;
            last = key;
            modifiers = held;
            return true;
        }

        bool text_input( std::string_view typed ) override
        {
            ++texts;
            text = typed;
            return true;
        }

        bool key_text( std::string_view typed, app::KeyModifiers held ) override
        {
            ++key_texts;
            text = typed;
            modifiers = held;
            return true;
        }

        [[nodiscard]] bool focusable() const noexcept override { return true; }
};

app::Event key_event( app::Key key, app::KeyModifiers modifiers = {} )
{
    app::Event event;
    event.type = app::Event::Type::KeyDown;
    event.key = key;
    event.modifiers = modifiers;
    return event;
}

app::Event text_event( std::string_view text, app::KeyModifiers modifiers = {} )
{
    app::Event event;
    event.type = app::Event::Type::TextInput;
    event.text = text;
    event.modifiers = modifiers;
    return event;
}

app::Event navigation_event( app::Navigation navigation )
{
    app::Event event;
    event.type = app::Event::Type::NavigationInput;
    event.navigation = navigation;
    return event;
}

} // namespace

int main()
{
    static_assert( sizeof( app::KeyModifiers ) == 1 );

    gui::Ui ui( 720.0F, 1280.0F );
    auto &layout =
        static_cast<gui::LinearLayout &>( ui.set_content( std::make_unique<gui::LinearLayout>() ) );
    auto &first = static_cast<Recorder &>( layout.add( std::make_unique<Recorder>() ) );
    auto &second = static_cast<Recorder &>( layout.add( std::make_unique<Recorder>() ) );

    // With nothing focused, Tab moves focus to the first focusable widget,
    // and keys moved it: its ring shows (a touch's focus does not).
    assert( !gui::focus_visible( first ) );
    assert( ui.event( key_event( app::Key::tab ) ) && ui.focused() == &first );
    assert( gui::focus_visible( first ) && gui::focus_visible( second ) );

    // Modifiers arrive as they were sent.
    assert( ui.event( key_event( app::Key::left, { .shift = true, .control = true } ) ) );
    assert( first.downs == 1 && first.last == app::Key::left );
    assert( first.modifiers == ( app::KeyModifiers{ .shift = true, .control = true } ) );
    assert( first.modifiers.any() && !first.modifiers.alt && !first.modifiers.meta );
    assert( !app::KeyModifiers{}.any() );

    // An unknown key reaches nobody.
    assert( !ui.event( key_event( app::Key::unknown ) ) && first.downs == 1 );

    // Every named key arrives as itself.
    constexpr app::Key keys[] = { app::Key::left,      app::Key::right,      app::Key::up,
                                  app::Key::down,      app::Key::home,       app::Key::end,
                                  app::Key::backspace, app::Key::delete_key, app::Key::enter,
                                  app::Key::space,     app::Key::tab,        app::Key::escape,
                                  app::Key::page_up,   app::Key::page_down,  app::Key::insert,
                                  app::Key::f1,        app::Key::f2,         app::Key::f3,
                                  app::Key::f4,        app::Key::f5,         app::Key::f6,
                                  app::Key::f7,        app::Key::f8,         app::Key::f9,
                                  app::Key::f10,       app::Key::f11,        app::Key::f12 };
    for( const app::Key key : keys ) {
        assert( ui.event( key_event( key ) ) && first.last == key );
    }
    assert( first.downs == 28 && second.downs == 0 );

    // Focus given by the app: to a widget Tab reaches; not to one elsewhere.
    assert( ui.focus( second ) && ui.focused() == &second );
    {
        Recorder stray;
        assert( !ui.focus( stray ) && ui.focused() == &second );
    }
    assert( ui.focus( first ) && ui.focused() == &first );

    // Text: plain, and with Shift, to text_input; with Ctrl, Alt or Meta to key_text.
    assert( ui.event( text_event( "a" ) ) && first.texts == 1 && first.text == "a" );
    assert( ui.event( text_event( "A", { .shift = true } ) ) && first.texts == 2 );
    assert( ui.event( text_event( "c", { .control = true } ) ) && first.key_texts == 1 );
    assert( first.text == "c" && first.modifiers.control );
    assert( ui.event( text_event( "x", { .alt = true } ) ) && first.key_texts == 2 );
    assert( ui.event( text_event( "q", { .meta = true } ) ) && first.key_texts == 3 );
    assert( first.texts == 2 );
    // A widget that does not take it (the default) leaves it unhandled.
    {
        gui::Ui plain( 100.0F, 100.0F );
        auto &only = static_cast<gui::LinearLayout &>(
            plain.set_content( std::make_unique<gui::LinearLayout>() ) );
        struct Field final : gui::Widget
        {
                [[nodiscard]] bool focusable() const noexcept override { return true; }
                bool text_input( std::string_view ) override { return true; }
        };
        only.add( std::make_unique<Field>() );
        assert( plain.event( key_event( app::Key::tab ) ) );
        assert( plain.event( text_event( "c" ) ) );
        assert( !plain.event( text_event( "c", { .control = true } ) ) );
    }

    // Navigation: offered to the focused widget, which ignores it here, so
    // focus moves; activate and cancel arrive as Enter and Escape.
    assert( ui.event( navigation_event( app::Navigation::next ) ) && ui.focused() == &second );
    assert( ui.event( navigation_event( app::Navigation::activate ) ) &&
            second.last == app::Key::enter );
    assert( ui.event( navigation_event( app::Navigation::cancel ) ) &&
            second.last == app::Key::escape );
    assert( ui.event( navigation_event( app::Navigation::previous ) ) && ui.focused() == &first );
    assert( !ui.event( navigation_event( app::Navigation::unknown ) ) );

    // The soft keyboard: a text widget brings it up when focused; one that
    // says keyboard_on_focus() false takes text with it away, and asks.
    {
        struct Service final : app::TextInputService
        {
                bool on = false;
                bool shown = false;
                int starts = 0;
                void start( const app::TextInputRequest &request ) override
                {
                    on = true;
                    shown = request.keyboard;
                    ++starts;
                }
                void update_area( const app::TextInputArea & ) override {}
                void stop() override { on = shown = false; }
                [[nodiscard]] bool active() const noexcept override { return on; }
                void show_keyboard( bool up ) override { shown = up; }
                [[nodiscard]] bool keyboard_shown() const noexcept override { return shown; }
        };
        struct Field final : gui::Widget
        {
                bool asks = true;
                [[nodiscard]] bool focusable() const noexcept override { return true; }
                [[nodiscard]] bool wants_text_input() const noexcept override { return true; }
                [[nodiscard]] bool keyboard_on_focus() const noexcept override { return asks; }
        };
        Service keyboard;
        gui::Ui two( 100.0F, 100.0F );
        two.set_text_input_service( &keyboard );
        auto &both = static_cast<gui::LinearLayout &>(
            two.set_content( std::make_unique<gui::LinearLayout>() ) );
        auto &field = static_cast<Field &>( both.add( std::make_unique<Field>() ) );
        auto &terminal = static_cast<Field &>( both.add( std::make_unique<Field>() ) );
        terminal.asks = false;
        assert( two.event( key_event( app::Key::tab ) ) && two.focused() == &field );
        assert( keyboard.on && keyboard.shown && two.keyboard_shown() );
        assert( two.event( key_event( app::Key::tab ) ) && two.focused() == &terminal );
        assert( keyboard.on && !keyboard.shown && !two.keyboard_shown() ); // text, no keyboard
        two.toggle_keyboard();
        assert( keyboard.on && keyboard.shown );
        two.toggle_keyboard();
        assert( keyboard.on && !keyboard.shown );
        two.show_keyboard( true );
        assert( two.keyboard_shown() );
    }

    // A focused widget taken out of the tree, or cleared away with its
    // group, is forgotten before it goes: nothing left pointing at it.
    {
        gui::Ui three( 100.0F, 100.0F );
        gui::Widget &rows = three.set_content( std::make_unique<gui::Widget>() );
        auto &kept = static_cast<Recorder &>( rows.add_actor( std::make_unique<Recorder>() ) );
        auto &going = static_cast<Recorder &>( rows.add_actor( std::make_unique<Recorder>() ) );
        assert( three.focus( going ) && three.focused() == &going );
        std::unique_ptr<gui::Actor> out = rows.remove_actor( going );
        assert( out && three.focused() == nullptr );
        out.reset();
        assert( three.focus( kept ) && three.focused() == &kept );
        auto &inner =
            static_cast<gui::Widget &>( rows.add_actor( std::make_unique<gui::Widget>() ) );
        auto &deep = static_cast<Recorder &>( inner.add_actor( std::make_unique<Recorder>() ) );
        assert( three.focus( deep ) && three.focused() == &deep );
        rows.clear(); // inner, and deep in it, destroyed
        assert( three.focused() == nullptr );
        assert( !three.event( key_event( app::Key::left ) ) );
    }

    // A tap focuses what takes text, and nothing else (touch mode, as
    // Android's): a button tapped leaves the field focused, its keyboard up;
    // keys still move the focus to it.
    {
        struct Typed final : gui::Widget
        {
                [[nodiscard]] gui::Size preferred_size( gui::Painter &,
                                                        const gui::Skin & ) const override
                {
                    return { 100.0F, 40.0F };
                }
                [[nodiscard]] bool focusable() const noexcept override { return true; }
                [[nodiscard]] bool wants_text_input() const noexcept override { return true; }
                bool pointer_event( const gui::PointerEvent & ) override { return true; }
        };
        struct Pressed final : gui::Widget
        {
                int taps = 0;
                [[nodiscard]] gui::Size preferred_size( gui::Painter &,
                                                        const gui::Skin & ) const override
                {
                    return { 100.0F, 40.0F };
                }
                [[nodiscard]] bool focusable() const noexcept override { return true; }
                bool pointer_event( const gui::PointerEvent &event ) override
                {
                    taps += event.action == gui::PointerAction::up ? 1 : 0;
                    return true;
                }
        };
        struct Quiet final : gui::Painter
        {
                [[nodiscard]] gui::Size measure_text( std::string_view ) override { return {}; }
                void fill_rectangle( const gui::Rectangle &, graphics::Color ) override {}
                void stroke_rectangle( const gui::Rectangle &, graphics::Color, float ) override {}
                void draw_region( const graphics::TextureRegion &, const gui::Rectangle &,
                                  graphics::Color ) override
                {}
                void draw_text( std::string_view, float, float, graphics::Color ) override {}
                void push_clip( const gui::Rectangle & ) override {}
                void pop_clip() override {}
        };
        Quiet painter;
        gui::Ui touch( 200.0F, 200.0F );
        auto &column = static_cast<gui::LinearLayout &>(
            touch.set_content( std::make_unique<gui::LinearLayout>() ) );
        auto &typed = static_cast<Typed &>( column.add( std::make_unique<Typed>() ) );
        auto &pressed = static_cast<Pressed &>( column.add( std::make_unique<Pressed>() ) );
        touch.layout( painter );
        const auto tap = [&touch]( const gui::Widget &widget ) {
            const gui::Rectangle at = gui::root_bounds( widget );
            const float x = at.x + ( at.width * 0.5F );
            const float y = at.y + ( at.height * 0.5F );
            static_cast<void>( touch.pointer( gui::PointerAction::down, x, y ) );
            static_cast<void>( touch.pointer( gui::PointerAction::up, x, y ) );
        };
        tap( typed );
        assert( touch.focused() == &typed );
        tap( pressed );
        assert( pressed.taps == 1 && touch.focused() == &typed ); // the field keeps it
        assert( touch.event( key_event( app::Key::tab ) ) && touch.focused() == &pressed );
    }

    std::printf( "ui keys: all assertions passed  sizeof(app::KeyModifiers)=%zu\n",
                 sizeof( app::KeyModifiers ) );
    return 0;
}
