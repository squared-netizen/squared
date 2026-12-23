// TextSelection: SelectableText, TextField and TextArea select the same way
// (Jesse, 2026-12-22: "In a consistent manner across apps"). The same
// fingers on the same words give the same selection in all three: a hold
// selects the word and shows the handles, copying nothing; a tap inside
// grows it to the line, then all of it; a tap outside clears it.

#include <stdio.h>

import sq.gui;
import sq.app;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "text_selection_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );    \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

/// Text is 8 by 16 a character.
class Measuring final : public Painter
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

/// The same script on any of the three: `left` and `top` are where its first
/// character is drawn; `selected` reads its selection.
template<typename Text, typename Selected>
void script( Text &text, float left, float top, Selected selected, Board &board )
{
    Measuring painter;
    const Skin skin;
    text.layout( painter, skin );
    const auto x_of = [left]( float character ) { return left + ( character * 8.0F ) + 4.0F; };
    const float y = top + 8.0F;
    const auto tap = [&]( float x ) {
        text.paint( painter, skin, 0.0F, 0.0F ); // where the handles are, as a frame has them
        static_cast<void>( text.pointer_event( at( PointerAction::down, x, y ) ) );
        static_cast<void>( text.pointer_event( at( PointerAction::up, x, y ) ) );
        text.layout( painter, skin );
    };

    // "alpha beta gamma": a hold on "beta" selects it, with handles; nothing copied.
    static_cast<void>( text.pointer_event( at( PointerAction::down, x_of( 7.0F ), y ) ) );
    text.act( TextSelection::long_press );
    CHECK( text.keeps_drag( 0.0F, 30.0F ) );
    static_cast<void>( text.pointer_event( at( PointerAction::up, x_of( 7.0F ), y ) ) );
    text.layout( painter, skin );
    CHECK( selected() == "beta" );
    CHECK( text.selection().handles_shown() );
    CHECK( board.held.empty() );

    // A tap inside: its line (here all of it); again: all of it.
    tap( x_of( 7.0F ) );
    CHECK( selected() == "alpha beta gamma" );
    tap( x_of( 2.0F ) );
    CHECK( selected() == "alpha beta gamma" );

    // A tap outside, after a new hold: cleared, the handles gone.
    static_cast<void>( text.pointer_event( at( PointerAction::down, x_of( 1.0F ), y ) ) );
    text.act( TextSelection::long_press );
    static_cast<void>( text.pointer_event( at( PointerAction::up, x_of( 1.0F ), y ) ) );
    text.layout( painter, skin );
    CHECK( selected() == "alpha" );
    tap( x_of( 13.0F ) );
    CHECK( selected().empty() && !text.selection().handles_shown() );
}

} // namespace

int main()
{
    const Skin skin;
    const float pad = skin.text_field_style( "default" ).horizontal_padding;

    Board board;
    SelectableText shown( "alpha beta gamma" );
    shown.set_clipboard( &board );
    shown.set_bounds( 0.0F, 0.0F, 400.0F, 100.0F );
    script( shown, 0.0F, 0.0F, [&] { return std::string( shown.selected_text() ); }, board );

    TextField field( "alpha beta gamma" );
    field.set_clipboard( &board );
    field.set_bounds( 0.0F, 0.0F, 400.0F, 16.0F );
    script( field, pad, 0.0F, [&] { return std::string( field.selected_text() ); }, board );

    TextArea area( "alpha beta gamma" );
    area.set_clipboard( &board );
    area.set_read_only( true );
    area.set_bounds( 0.0F, 0.0F, 400.0F, 100.0F );
    script( area, pad, pad, [&] { return area.selected_text(); }, board );

    // A touch on text that only reads leaves the focus where it was (the
    // keyboard stays up); keys can still bring the focus to it.
    TextField line( ":files" );
    line.set_read_only( true );
    CHECK( shown.focusable() && !shown.focus_on_touch() );
    CHECK( line.focusable() && !line.focus_on_touch() );
    CHECK( shown.key_text( "a", { .control = true } ) );
    CHECK( shown.selected_text() == "alpha beta gamma" );
    shown.clear_selection();

    // Copy, from the menu or a key, is the only copy.
    CHECK( shown.copy() == false ); // nothing selected now
    shown.select( 6, 10 );
    CHECK( shown.copy() && board.held == "beta" );

    std::puts( "text_selection: all assertions passed" );
    return 0;
}
