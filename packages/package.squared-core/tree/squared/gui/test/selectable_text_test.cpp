// SelectableText: wrapped at spaces to its width (a long word at a
// character), never cut; a tap says which byte it landed on; a hold selects
// the word under the finger, a drag grows it a word at a time, and lifting
// shows the menu, copying nothing; a handle moves its end a character at a
// time; a tap inside the selection grows it to the line, then all of it.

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
        sq::graphics::Color last{};
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view text, float, float, sq::graphics::Color color ) override
        {
            texts.emplace_back( text );
            last = color;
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
    // The skin's text colour; muted, its muted text colour, as a Label's.
    CHECK( painter.last.red == skin.text.red && painter.last.green == skin.text.green );
    text.set_muted( true );
    text.paint( painter, skin, 0.0F, 0.0F );
    CHECK( painter.last.red == skin.muted_text.red && painter.last.green == skin.muted_text.green );
    text.set_muted( false );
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

    // A hold selects the word; a drag down grows it word by word; lifting copies nothing.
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
    CHECK( board.held.empty() && said.empty() ); // the menu's Copy copies
    CHECK( text.selection().handles_shown() );
    CHECK( text.copy() );
    CHECK( board.held == "expected ';' after" && said == "expected ';' after" );

    // The end's handle, under "after" (row 2, x 72, its knob at y 57), drags
    // the end a character at a time: to "expre|ssion" on row 3.
    text.paint( painter, skin, 0.0F, 0.0F );
    static_cast<void>( text.pointer_event( at( PointerAction::down, 70.0F, 55.0F ) ) );
    CHECK( text.keeps_drag( 0.0F, 30.0F ) ); // on a handle: no hold needed
    static_cast<void>( text.pointer_event( at( PointerAction::move, 40.0F, 57.0F ) ) );
    static_cast<void>( text.pointer_event( at( PointerAction::up, 40.0F, 57.0F ) ) );
    text.layout( painter, skin );
    CHECK( text.selected_text() == "expected ';' after expre" );
    // The start's handle, past the end: the two swap.
    text.paint( painter, skin, 0.0F, 0.0F ); // "expected" starts at x 16 on row 1
    static_cast<void>( text.pointer_event( at( PointerAction::down, 16.0F, 41.0F ) ) );
    static_cast<void>( text.pointer_event( at( PointerAction::move, 64.0F, 57.0F ) ) );
    static_cast<void>( text.pointer_event( at( PointerAction::up, 64.0F, 57.0F ) ) );
    text.layout( painter, skin );
    CHECK( text.selected_text() == "ssi" ); // "expre" + "ssi": x 64 is byte 39

    // A tap inside the selection grows it: the line, then all of it.
    SelectableText two( "one two\nthree four" );
    two.set_bounds( 0.0F, 0.0F, 400.0F, 100.0F );
    two.layout( painter, skin );
    static_cast<void>( two.pointer_event( at( PointerAction::down, 44.0F, 4.0F ) ) );
    two.act( SelectableText::long_press );
    static_cast<void>( two.pointer_event( at( PointerAction::up, 44.0F, 4.0F ) ) );
    two.layout( painter, skin );
    CHECK( two.selected_text() == "two" );
    const auto tap = [&]( float x, float y ) {
        two.paint( painter, skin, 0.0F, 0.0F ); // where the handles are, as a frame has them
        static_cast<void>( two.pointer_event( at( PointerAction::down, x, y ) ) );
        static_cast<void>( two.pointer_event( at( PointerAction::up, x, y ) ) );
        two.layout( painter, skin );
    };
    tap( 44.0F, 4.0F );
    CHECK( two.selected_text() == "one two" );
    tap( 20.0F, 4.0F );
    CHECK( two.selected_text() == "one two\nthree four" );
    // A tap outside it clears it, and is the owner's.
    tap( 300.0F, 80.0F ); // under the text, clear of the handles
    CHECK( !two.has_selection() && !two.selection().handles_shown() );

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
