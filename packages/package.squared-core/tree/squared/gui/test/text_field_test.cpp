// TextField: a tap puts the caret where it lands; a hold selects the word
// under the finger, a drag grows it, and lifting shows the menu (Cut, Copy,
// Paste, Select all); Shift with the keys selects; Ctrl+A, C, X and V; typing
// and deleting replace what is selected; the clipboard is the Ui's unless the
// field is given one.

#include <stdio.h>

import sq.gui;
import sq.app;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "text_field_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );        \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;
using sq::app::Key;
using sq::app::KeyModifiers;

/// Text is 8 by 16 a character.
class Recording final : public Painter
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

class Board final : public sq::app::ClipboardService
{
    public:
        std::string held;
        [[nodiscard]] std::size_t text( std::span<char> out ) override
        {
            std::ranges::copy( held.substr( 0, out.size() ), out.begin() );
            return held.size();
        }
        bool set_text( std::string_view utf8 ) override
        {
            held = utf8;
            return true;
        }
};

PointerEvent at( PointerAction action, float x, float y )
{
    return { .action = action, .pointer_id = 1, .x = x, .y = y, .button = 0 };
}

KeyModifiers shift()
{
    KeyModifiers held;
    held.shift = true;
    return held;
}

KeyModifiers control()
{
    KeyModifiers held;
    held.control = true;
    return held;
}

void keys()
{
    Board board;
    TextField field( "echo hello" );
    field.set_clipboard( &board );
    // Shift with Home selects back to the start; Ctrl+C copies.
    CHECK( field.key_down( Key::home, shift() ) );
    CHECK( field.selected_text() == "echo hello" );
    CHECK( field.key_text( "c", control() ) && board.held == "echo hello" );
    // Left without Shift: to the selection's start, nothing selected.
    CHECK( field.key_down( Key::left ) && field.cursor() == 0 && !field.has_selection() );
    // Shift+Right four times: "echo"; typing replaces it.
    for( int i = 0; i < 4; ++i ) {
        CHECK( field.key_down( Key::right, shift() ) );
    }
    CHECK( field.selected_text() == "echo" );
    CHECK( field.text_input( "print" ) && field.text() == "print hello" && field.edited() );
    // Ctrl+A then Ctrl+X: all of it on the clipboard, the field empty.
    CHECK( field.key_text( "a", control() ) && field.selected_text() == "print hello" );
    CHECK( field.key_text( "X", control() ) && field.text().empty() &&
           board.held == "print hello" );
    // Ctrl+V: a pasted line break would end the edit, so it is a space.
    board.held = "one\ntwo";
    CHECK( field.key_text( "v", control() ) && field.text() == "one two" && field.cursor() == 7 );
    // Backspace over a selection takes the selection only.
    field.select( 3, 7 );
    CHECK( field.key_down( Key::backspace ) && field.text() == "one" && field.cursor() == 3 );
    // Nothing selected: Copy and Cut do nothing.
    board.held = "kept";
    CHECK( !field.copy() && !field.cut() && board.held == "kept" );
    // Selections stay on characters.
    field.set_text( "caf\xC3\xA9" );
    field.select( 0, 4 );
    CHECK( field.selected_text() == "caf" );
}

void touch()
{
    Recording painter;
    Board board;
    Ui ui( 400.0F, 480.0F );
    ui.set_clipboard_service( &board );
    Widget &content = ui.set_content( std::make_unique<TextField>( "cd build && sqmake" ) );
    auto &field = static_cast<TextField &>( content );
    ui.layout( painter );
    const float pad = Skin().text_field_style( "default" ).horizontal_padding;

    // A tap puts the caret where it lands: past the middle of 'b', so after it (byte 4).
    static_cast<void>( field.pointer_event( at( PointerAction::down, pad + 29.0F, 10.0F ) ) );
    static_cast<void>( field.pointer_event( at( PointerAction::up, pad + 29.0F, 10.0F ) ) );
    ui.layout( painter );
    CHECK( field.cursor() == 4 && !field.has_selection() );

    // A hold selects the word under it; nothing shows until it is a hold.
    static_cast<void>( field.pointer_event( at( PointerAction::down, pad + 36.0F, 10.0F ) ) );
    field.act( 0.2 );
    ui.layout( painter );
    CHECK( !field.has_selection() );
    field.act( TextField::long_press );
    CHECK( field.keeps_drag( 30.0F, 0.0F ) ); // a drag now grows the selection
    ui.layout( painter );
    CHECK( field.selected_text() == "build" );
    // A drag to the end grows it; lifting shows the menu.
    static_cast<void>( field.pointer_event( at( PointerAction::move, pad + 140.0F, 10.0F ) ) );
    static_cast<void>( field.pointer_event( at( PointerAction::up, pad + 140.0F, 10.0F ) ) );
    CHECK( ui.count() == 0 );
    ui.layout( painter );
    CHECK( field.selected_text() == "build && sqmake" );
    CHECK( ui.count() == 1 ); // the menu, open over the field
    // Its Copy, through the Ui's clipboard (the field was given none).
    CHECK( field.copy() && board.held == "build && sqmake" );

    // A finger that moves at once is a scroll: no caret moved, no hold.
    field.set_cursor( 0 );
    static_cast<void>( field.pointer_event( at( PointerAction::down, pad + 10.0F, 10.0F ) ) );
    static_cast<void>( field.pointer_event( at( PointerAction::move, pad + 10.0F, 60.0F ) ) );
    field.act( 1.0 );
    static_cast<void>( field.pointer_event( at( PointerAction::up, pad + 10.0F, 60.0F ) ) );
    ui.layout( painter );
    CHECK( field.cursor() == 0 && !field.has_selection() && !field.keeps_drag( 0.0F, 30.0F ) );
}

void read_only()
{
    Board board;
    TextField line( ":edit main.cpp" );
    line.set_clipboard( &board );
    line.set_read_only( true );
    line.set_caret_shown( true );
    // No focus from a touch (the keyboard stays where it was), no typing, no
    // cutting; selecting and copying still work, and keys can reach it.
    CHECK( line.focusable() && !line.focus_on_touch() && !line.wants_text_input() );
    CHECK( !line.text_input( "x" ) && !line.key_down( Key::backspace ) &&
           line.text() == ":edit main.cpp" );
    line.select( 1, 5 );
    CHECK( !line.cut() && line.copy() && board.held == "edit" && line.text() == ":edit main.cpp" );
    // Paste: nothing, until an owner takes it (sqIDE sends it to nvim).
    board.held = "lib.cpp";
    CHECK( !line.paste() && line.text() == ":edit main.cpp" );
    std::string given;
    line.set_on_paste(
        []( void *context, TextField &, std::string_view text ) {
            *static_cast<std::string *>( context ) = text;
        },
        &given );
    CHECK( line.paste() && given == "lib.cpp" && line.text() == ":edit main.cpp" );
}

/// set_select_on_focus: the tap that gives the focus chooses all of it, the
/// next places the caret; one after typing places it too.
void select_on_focus()
{
    Recording painter;
    Ui ui( 400.0F, 480.0F );
    auto &field =
        static_cast<TextField &>( ui.set_content( std::make_unique<TextField>( "Button" ) ) );
    field.set_select_on_focus( true );
    ui.layout( painter );
    const float x = Skin().text_field_style( "default" ).horizontal_padding + 22.0F;
    const auto tap = [&] {
        static_cast<void>( ui.pointer( PointerAction::down, x, 10.0F ) );
        ui.layout( painter );
        static_cast<void>( ui.pointer( PointerAction::up, x, 10.0F ) );
        ui.layout( painter );
    };
    tap();
    CHECK( field.focused() && field.selected_text() == "Button" );
    tap();
    CHECK( !field.has_selection() && field.cursor() > 0 && field.cursor() < 6 );
    ui.clear_focus();
    static_cast<void>( ui.focus( field ) );
    CHECK( field.selected_text() == "Button" ); // by the app, or Tab
    CHECK( field.text_input( "Roll" ) && field.text() == "Roll" );
    tap();
    CHECK( !field.has_selection() && field.text() == "Roll" );
}

} // namespace

int main()
{
    keys();
    touch();
    read_only();
    select_on_focus();
    std::puts( "text_field_test: passed" );
    return 0;
}
