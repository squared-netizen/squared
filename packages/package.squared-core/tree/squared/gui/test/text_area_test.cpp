// TextBuffer: lines edited, across lines too, undone and redone. TextArea: a
// tap puts the caret where it lands; typing, Enter, Backspace and Delete edit
// it; Shift with the arrows selects, and typing replaces what is selected; a
// long press selects a word, then the menu shows; Ctrl with a letter copies,
// cuts, pastes, selects all and undoes, through the Ui's clipboard; a drag scrolls; only the lines in view are
// drawn; a model of the app's is shown read-only. Taps move a little, as a
// finger does.

#include <stdio.h>

import sq.gui;
import sq.app;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "text_area_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );         \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;
using sq::app::Key;

/// Text is 8 by 16 a character; the words drawn are kept.
class Recording final : public Painter
{
    public:
        std::vector<std::string> texts;
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view text, float, float, sq::graphics::Color ) override
        {
            texts.emplace_back( text );
        }
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

void tap( Ui &ui, float x, float y )
{
    static_cast<void>( ui.pointer( PointerAction::down, x, y ) );
    static_cast<void>( ui.pointer( PointerAction::move, x + 1.0F, y + 1.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, x + 1.0F, y + 1.0F ) );
}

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

/// Lines of a log the app keeps.
class Log final : public TextModel
{
    public:
        std::vector<std::string> lines{ "one", "two" };
        std::uint64_t at = 1;
        [[nodiscard]] std::size_t line_count() const noexcept override { return lines.size(); }
        [[nodiscard]] std::string_view line( std::size_t i ) const noexcept override
        {
            return lines[i];
        }
        [[nodiscard]] std::uint64_t version() const noexcept override { return at; }
};

void buffer()
{
    TextBuffer text( "ab\ncd" );
    CHECK( text.line_count() == 2 && text.line( 1 ) == "cd" );
    const std::uint64_t before = text.version();
    CHECK( ( text.insert( { 0, 1 }, "X\nY" ) == TextPosition{ 1, 1 } ) );
    CHECK( text.text() == "aX\nYb\ncd" && text.version() > before );
    CHECK( text.range( { 0, 1 }, { 2, 1 } ) == "X\nYb\nc" );
    text.erase( { 0, 1 }, { 2, 1 } );
    CHECK( text.text() == "ad" );
    CHECK( ( text.undo() == TextPosition{ 2, 1 } ) && text.text() == "aX\nYb\ncd" );
    CHECK( ( text.undo() == TextPosition{ 0, 1 } ) && text.text() == "ab\ncd" );
    CHECK( !text.undo() && text.can_redo() );
    CHECK( text.redo() && text.text() == "aX\nYb\ncd" );
    text.insert( text.end(), "!" );
    CHECK( !text.can_redo() && text.text() == "aX\nYb\ncd!" );
    CHECK( ( text.clamp( { 9, 9 } ) == TextPosition{ 2, 3 } ) );
}

} // namespace

int main()
{
    buffer();

    Recording painter;
    Ui ui( 400.0F, 800.0F );
    auto made = std::make_unique<TextArea>( "hello\nworld\nthird" );
    TextArea &area = *made;
    int changes = 0;
    area.set_on_change(
        []( void *context, TextArea & ) noexcept { ++*static_cast<int *>( context ); }, &changes );
    ui.set_content( std::move( made ) );
    ui.layout( painter );
    const Rectangle at = root_bounds( area );
    const float pad = ui.skin().text_field_style( "default" ).horizontal_padding;
    // Where line `line`, column `column` is, a little into the character.
    const auto spot = [&]( float line, float column ) {
        return std::pair{ at.x + pad + ( column * 8.0F ) + 1.0F,
                          at.y + pad + ( line * 16.0F ) + 8.0F };
    };

    // A tap puts the caret there (measured at the next layout), and focuses it.
    const auto [x, y] = spot( 1.0F, 2.0F );
    tap( ui, x, y );
    ui.layout( painter );
    CHECK( ( area.caret() == TextPosition{ 1, 2 } ) && !area.has_selection() );

    // Typing goes in at the caret, and tells.
    CHECK( ui.text_input( "XY" ) && area.text() == "hello\nwoXYrld\nthird" && changes == 1 );
    CHECK( ( area.caret() == TextPosition{ 1, 4 } ) );
    // Enter breaks the line; Backspace at its start joins it again.
    CHECK( ui.key_down( Key::enter ) && area.text() == "hello\nwoXY\nrld\nthird" );
    CHECK( ( area.caret() == TextPosition{ 2, 0 } ) );
    CHECK( ui.key_down( Key::backspace ) && area.text() == "hello\nwoXYrld\nthird" );
    // Delete at a line's end joins the next.
    CHECK( ui.key_down( Key::end ) && ui.key_down( Key::delete_key ) );
    CHECK( area.text() == "hello\nwoXYrldthird" && changes == 4 );
    // Undo, a step at a time.
    CHECK( area.undo() && area.text() == "hello\nwoXYrld\nthird" );

    // Shift with the arrows selects; typing replaces what is selected.
    area.set_caret( { 0, 0 } );
    sq::app::KeyModifiers shift{};
    shift.shift = true;
    CHECK( ui.key_down( Key::right, shift ) && ui.key_down( Key::right, shift ) );
    CHECK( area.has_selection() && area.selected_text() == "he" );
    CHECK( ui.text_input( "J" ) && area.text().starts_with( "Jllo\n" ) );
    // An arrow without Shift drops the selection, at its edge.
    CHECK( ui.key_down( Key::down, shift ) && area.selected_text() == "llo\nw" );
    CHECK( ui.key_down( Key::left ) && !area.has_selection() );
    CHECK( ( area.caret() == TextPosition{ 0, 1 } ) );
    area.select_all();
    CHECK( area.selected_text() == area.text() );

    // A long press selects the word under it.
    const auto [wx, wy] = spot( 2.0F, 2.0F );
    static_cast<void>( ui.pointer( PointerAction::down, wx, wy ) );
    ui.update( 0.6 );
    ui.layout( painter );
    static_cast<void>( ui.pointer( PointerAction::up, wx, wy ) );
    CHECK( area.selected_text() == "third" );
    // Lifted: the menu (Cut, Copy, Paste, Select all), once laid out.
    CHECK( ui.count() == 0 );
    ui.layout( painter );
    CHECK( ui.count() == 1 );
    CHECK( ui.key_down( Key::escape ) && ui.count() == 0 );

    // The clipboard: the Ui's, Ctrl with a letter as the menu's items.
    Board board;
    ui.set_clipboard_service( &board );
    sq::app::KeyModifiers control{};
    control.control = true;
    CHECK( area.copy() && board.held == "third" );
    CHECK( area.key_text( "x", control ) && board.held == "third" &&
           !area.text().contains( "third" ) );
    CHECK( area.key_text( "z", control ) && area.text().contains( "third" ) ); // undone
    area.set_caret( { 0, 0 } );
    board.held = "one\r\ntwo\n";
    CHECK( area.key_text( "V", control ) && area.text().starts_with( "one\ntwo\nJllo" ) );
    CHECK( area.key_text( "a", control ) && area.selected_text() == area.text() );
    // Read-only: Copy still works, Cut and Paste do nothing.
    area.set_read_only( true );
    board.held = "kept";
    CHECK( !area.cut() && !area.paste() && board.held == "kept" );
    CHECK( area.copy() && board.held == area.text() );
    area.set_read_only( false );

    // Many lines: only those in view are drawn; a drag scrolls, the caret stays.
    std::string many;
    for( int i = 0; i < 200; ++i ) {
        many += "line " + std::to_string( i ) + "\n";
    }
    area.set_text( many );
    area.set_line_numbers( true );
    ui.layout( painter );
    painter.texts.clear();
    ui.paint( painter );
    CHECK( painter.texts.size() < 200 );
    CHECK( std::ranges::find( painter.texts, std::string( "line 0" ) ) != painter.texts.end() );
    CHECK( std::ranges::find( painter.texts, std::string( "1" ) ) != painter.texts.end() );
    const TextPosition caret = area.caret();
    static_cast<void>( ui.pointer( PointerAction::down, 200.0F, 600.0F ) );
    static_cast<void>( ui.pointer( PointerAction::move, 200.0F, 400.0F ) );
    static_cast<void>( ui.pointer( PointerAction::move, 200.0F, 200.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 200.0F, 200.0F ) );
    ui.layout( painter );
    CHECK( area.scroll_y() == 400.0F && area.caret() == caret );
    painter.texts.clear();
    ui.paint( painter );
    CHECK( std::ranges::find( painter.texts, std::string( "line 0" ) ) == painter.texts.end() );
    // The caret moved off screen comes back into view.
    CHECK( ui.key_down( Key::page_down ) );
    ui.layout( painter );
    CHECK( area.scroll_y() > 0.0F );
    area.set_caret( { 0, 0 } );
    ui.layout( painter );
    CHECK( area.scroll_y() == 0.0F );

    // A model of the app's: shown, read-only; the keys still move the caret.
    Log log;
    area.set_model( &log );
    ui.layout( painter );
    CHECK( area.read_only() && area.buffer() == nullptr && area.text() == "one\ntwo" );
    CHECK( !ui.text_input( "x" ) && !ui.key_down( Key::enter ) && area.text() == "one\ntwo" );
    CHECK( ui.key_down( Key::down ) && ( area.caret() == TextPosition{ 1, 0 } ) );
    log.lines.emplace_back( "three" );
    ++log.at;
    ui.update( 0.016 );
    CHECK( !area.layout_valid() );
    area.select( { 1, 1 }, { 2, 2 } );
    CHECK( area.selected_text() == "wo\nth" );
    // Its own buffer again, editable.
    area.set_text( "back" );
    CHECK( !area.read_only() && area.buffer() != nullptr && area.text() == "back" );

    std::puts( "text_area_test: ok" );
    return 0;
}
