// SelectableText: wrapped at spaces to its width (a long word at a
// character), never cut; a tap says which byte it landed on; a hold selects
// the word under the finger, a drag grows it a word at a time, and lifting
// copies it to the clipboard.

#include <stdio.h>

import sq.gui;
import sq.app;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "selectable_text_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );   \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

/// Text is 8 by 16 a character; the rows drawn are kept.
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

} // namespace

int main()
{
    Recording painter;
    const Skin skin;

    // Wrapped at spaces to 80 (ten characters a row), a long word at a character.
    SelectableText text( "main.cpp:17 expected ';' after expression and_a_very_long_name" );
    CHECK( text.height_for_width( painter, skin, 800.0F ) == 16.0F );
    text.set_bounds( 0.0F, 0.0F, 80.0F, 200.0F );
    text.layout( painter, skin );
    text.paint( painter, skin, 0.0F, 0.0F );
    CHECK( ( painter.texts == std::vector<std::string>{ "main.cpp:1", "7 expected ", "';' after ",
                                                        "expression ", "and_a_very",
                                                        "_long_name" } ) );
    CHECK( text.height_for_width( painter, skin, 80.0F ) == 6.0F * 16.0F );
    // Paragraphs keep their breaks; the text is never cut.
    SelectableText lines( "a b\n\nc" );
    CHECK( lines.height_for_width( painter, skin, 400.0F ) == 3.0F * 16.0F );

    // A tap: which byte, through the owner's callback; nothing selected.
    std::size_t tapped = 1000;
    text.set_on_tap(
        []( void *context, SelectableText &, std::size_t offset ) noexcept {
            *static_cast<std::size_t *>( context ) = offset;
        },
        &tapped );
    static_cast<void>( text.pointer_event( at( PointerAction::down, 21.0F, 4.0F ) ) );
    static_cast<void>( text.pointer_event( at( PointerAction::up, 22.0F, 5.0F ) ) );
    text.layout( painter, skin );
    CHECK( tapped == 3 && !text.has_selection() ); // "mai|n": past the middle of 'i'

    // A hold selects the word; a drag down grows it word by word; lifting copies.
    Board board;
    std::string said;
    text.set_clipboard( &board );
    text.set_on_copy(
        []( void *context, SelectableText &, std::string_view copied ) noexcept {
            *static_cast<std::string *>( context ) = copied;
        },
        &said );
    static_cast<void>( text.pointer_event( at( PointerAction::down, 30.0F, 20.0F ) ) );
    text.act( 0.2 );
    CHECK( !text.has_selection() ); // not held long enough yet
    text.act( SelectableText::long_press );
    CHECK( text.keeps_drag( 0.0F, 30.0F ) ); // the drag is the text's now
    text.layout( painter, skin );
    CHECK( text.selected_text() == "expected" );
    static_cast<void>( text.pointer_event( at( PointerAction::move, 30.0F, 40.0F ) ) );
    static_cast<void>( text.pointer_event( at( PointerAction::up, 30.0F, 40.0F ) ) );
    text.layout( painter, skin );
    CHECK( text.selected_text() == "expected ';' after" );
    CHECK( board.held == "expected ';' after" && said == "expected ';' after" );

    // A finger that moves at once is a scroll: no tap, no hold.
    tapped = 1000;
    board.held.clear();
    static_cast<void>( text.pointer_event( at( PointerAction::down, 10.0F, 10.0F ) ) );
    static_cast<void>( text.pointer_event( at( PointerAction::move, 10.0F, 40.0F ) ) );
    text.act( 1.0 );
    static_cast<void>( text.pointer_event( at( PointerAction::up, 10.0F, 40.0F ) ) );
    text.layout( painter, skin );
    CHECK( tapped == 1000 && board.held.empty() && !text.keeps_drag( 0.0F, 30.0F ) );

    // Selections stay on characters; the text changed clears them.
    SelectableText wide( "caf\xC3\xA9 ok" );
    wide.select( 4, 0 );
    CHECK( wide.selected_text() == "caf" ); // byte 4 is inside 'é': back to its start
    wide.set_text( "new" );
    CHECK( !wide.has_selection() );

    std::puts( "selectable_text: all assertions passed" );
    return 0;
}
