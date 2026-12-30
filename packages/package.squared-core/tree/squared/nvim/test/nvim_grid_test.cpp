// NvimGrid: a replayed session's redraw events applied: the grid sized,
// lines written with their highlights (carried from cell to cell, repeated),
// a wide character's two cells, the cursor and its shape by mode, a region
// scrolled both ways, default colours, a flush; events it does not keep
// skipped quietly, ones of the wrong shape counted; the tab pages
// (ext_tabline's tabline_update); the completion menu (ext_popupmenu);
// the command line (ext_cmdline); the messages (ext_messages).

#include <stdio.h>

import std;
import sq.data;
import sq.nvim;
import sq.term;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "nvim_grid_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );         \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using sq::data::JsonValue;
using sq::nvim::CursorShape;
using sq::nvim::NvimGrid;
using A = JsonValue::Array;
using O = JsonValue::Object;

JsonValue n( std::int64_t v )
{
    return JsonValue( v );
}

/// A redraw event: its name, then each call's arguments.
JsonValue event( std::string_view name, std::initializer_list<A> calls )
{
    A out{ JsonValue( name ) };
    for( const A &c : calls ) {
        out.emplace_back( c );
    }
    return JsonValue( std::move( out ) );
}

/// A redraw's bytes, as nvim sends them, seen as the grid takes them.
struct Redraw
{
        std::string bytes;
        operator sq::data::MsgpackView() const // the temporary outlives the call
        {
            const auto seen = sq::data::view_msgpack( bytes );
            CHECK( seen.has_value() );
            return seen->value;
        }
};

Redraw batch( std::initializer_list<JsonValue> events )
{
    return { .bytes = sq::data::write_msgpack( JsonValue( A( events ) ) ).value() };
}

std::string text_of( const NvimGrid &grid, std::uint16_t row )
{
    std::string out;
    for( const sq::term::Cell &c : grid.row( row ) ) {
        if( c.flags.wide_tail ) {
            continue;
        }
        sq::term::detail::append_utf8( out, c.code );
    }
    return out;
}

void a_session()
{
    NvimGrid grid;
    grid.apply( batch( {
        event( "grid_resize", { { n( 1 ), n( 10 ), n( 4 ) } } ),
        event( "default_colors_set",
               { { n( 0xEEEEEE ), n( 0x101820 ), n( 0xFF0000 ), n( 7 ), n( 0 ) } } ),
        event( "hl_attr_define",
               { { n( 1 ),
                   JsonValue( O{ { "foreground", n( 0xFF8000 ) }, { "bold", JsonValue( true ) } } ),
                   JsonValue( O{} ), JsonValue( A{} ) },
                 { n( 2 ),
                   JsonValue( O{ { "background", n( 0x203040 ) },
                                 { "undercurl", JsonValue( true ) },
                                 { "reverse", JsonValue( true ) } } ),
                   JsonValue( O{} ), JsonValue( A{} ) } } ),
        // Row 0: "hi" in highlight 1 (the second cell carries it), then three
        // spaces in 0; row 1: a wide character (its tail ""), then "x" in 2.
        event( "grid_line",
               { { n( 1 ), n( 0 ), n( 0 ),
                   JsonValue( A{ JsonValue( A{ JsonValue( "h" ), n( 1 ) } ),
                                 JsonValue( A{ JsonValue( "i" ) } ),
                                 JsonValue( A{ JsonValue( " " ), n( 0 ), n( 3 ) } ) } ),
                   JsonValue( false ) },
                 { n( 1 ), n( 1 ), n( 0 ),
                   JsonValue( A{ JsonValue( A{ JsonValue( "\xE4\xBD\xA0" ) } ),
                                 JsonValue( A{ JsonValue( "" ) } ),
                                 JsonValue( A{ JsonValue( "x" ), n( 2 ) } ) } ),
                   JsonValue( false ) } } ),
        event( "grid_cursor_goto", { { n( 1 ), n( 1 ), n( 2 ) } } ),
        event( "mode_info_set",
               { { JsonValue( true ),
                   JsonValue( A{ JsonValue( O{ { "cursor_shape", JsonValue( "block" ) },
                                               { "name", JsonValue( "normal" ) } } ),
                                 JsonValue( O{ { "cursor_shape", JsonValue( "vertical" ) },
                                               { "cell_percentage", n( 25 ) },
                                               { "name", JsonValue( "insert" ) } } ) } ) } } ),
        event( "mode_change", { { JsonValue( "insert" ), n( 1 ) } } ),
        event( "option_set", { { JsonValue( "guifont" ), JsonValue( "" ) } } ), // not kept: quiet
        event( "flush", { {} } ),
    } ) );
    CHECK( grid.columns() == 10 && grid.rows() == 4 && grid.skipped() == 0 );
    CHECK( text_of( grid, 0 ) == "hi        " &&
           text_of( grid, 1 ).starts_with( "\xE4\xBD\xA0x" ) );
    const auto row0 = grid.row( 0 );
    CHECK( row0[0].foreground == ( sq::term::Rgb{ 0xFF, 0x80, 0x00 } ) && row0[0].attributes.bold );
    CHECK( !row0[1].flags.default_foreground && row0[1].attributes.bold ); // carried
    CHECK( row0[2].flags.default_foreground && !row0[2].attributes.bold ); // highlight 0
    const auto row1 = grid.row( 1 );
    CHECK( row1[0].flags.wide && row1[1].flags.wide_tail && row1[1].code == 0 );
    CHECK( row1[2].code == U'x' && row1[2].attributes.underline && row1[2].attributes.inverse );
    CHECK( row1[2].background == ( sq::term::Rgb{ 0x20, 0x30, 0x40 } ) &&
           row1[2].flags.default_foreground );
    CHECK( grid.default_background() == ( sq::term::Rgb{ 0x10, 0x18, 0x20 } ) );
    CHECK( grid.cursor() == ( sq::term::Cursor{ 2, 1 } ) );
    CHECK( grid.mode() == "insert" && grid.cursor_shape() == CursorShape::vertical );
    CHECK( grid.cursor_percentage() == 25 );
    CHECK( grid.take_flush() && !grid.take_flush() );

    // Scrolled up a row in rows [0, 3): row 1's text moves to row 0, its version on.
    const std::uint32_t before = grid.version( 0 );
    grid.apply( batch( { event(
        "grid_scroll", { { n( 1 ), n( 0 ), n( 3 ), n( 0 ), n( 10 ), n( 1 ), n( 0 ) } } ) } ) );
    CHECK( text_of( grid, 0 ).starts_with( "\xE4\xBD\xA0x" ) && grid.version( 0 ) != before );
    // And down again: row 0 to row 1.
    grid.apply( batch( { event(
        "grid_scroll", { { n( 1 ), n( 0 ), n( 3 ), n( 0 ), n( 10 ), n( -1 ), n( 0 ) } } ) } ) );
    CHECK( text_of( grid, 1 ).starts_with( "\xE4\xBD\xA0x" ) );

    // Cleared: every cell blank, every row's version on.
    const std::uint32_t row3 = grid.version( 3 );
    grid.apply( batch( { event( "grid_clear", { { n( 1 ) } } ) } ) );
    CHECK( text_of( grid, 0 ) == "          " && grid.version( 3 ) != row3 );

    // Resized: what fits is kept.
    grid.apply( batch( {
        event( "grid_line", { { n( 1 ), n( 0 ), n( 0 ),
                                JsonValue( A{ JsonValue( A{ JsonValue( "ab" ), n( 0 ) } ) } ),
                                JsonValue( false ) } } ),
        event( "grid_resize", { { n( 1 ), n( 4 ), n( 2 ) } } ),
    } ) );
    CHECK( grid.columns() == 4 && grid.rows() == 2 && grid.row( 0 )[0].code == U'a' );
    CHECK( grid.row( 2 ).empty() );
}

JsonValue tab( std::int64_t handle, std::string_view name )
{
    return JsonValue( O{ { "tab", n( handle ) }, { "name", JsonValue( name ) } } );
}

void tabs()
{
    NvimGrid grid;
    CHECK( grid.tabs().empty() && grid.current_tab() == 0 && grid.tabs_version() == 0 );
    // [curtab, tabs, curbuf, buffers], as nvim sends it with ext_tabline.
    grid.apply( batch( { event( "tabline_update",
                                { { n( 2 ), JsonValue( A{ tab( 1, "main.cpp" ), tab( 2, "a.h" ) } ),
                                    n( 3 ), JsonValue( A{} ) } } ) } ) );
    CHECK( grid.tabs().size() == 2 && grid.current_tab() == 2 && grid.tabs_version() == 1 );
    CHECK( grid.tabs()[0].handle == 1 && grid.tabs()[0].name == "main.cpp" );
    CHECK( grid.tabs()[1].name == "a.h" );
    // The same again: no change.
    grid.apply( batch( { event( "tabline_update",
                                { { n( 2 ), JsonValue( A{ tab( 1, "main.cpp" ), tab( 2, "a.h" ) } ),
                                    n( 3 ), JsonValue( A{} ) } } ) } ) );
    CHECK( grid.tabs_version() == 1 );
    // One closed, the first current.
    grid.apply( batch(
        { event( "tabline_update", { { n( 1 ), JsonValue( A{ tab( 1, "main.cpp" ) } ) } } ) } ) );
    CHECK( grid.tabs().size() == 1 && grid.current_tab() == 1 && grid.tabs_version() == 2 );
    // A tab with no handle: the event skipped, the tabs as they were.
    grid.apply( batch(
        { event( "tabline_update", { { n( 1 ), JsonValue( A{ JsonValue( O{} ) } ) } } ) } ) );
    CHECK( grid.skipped() == 1 && grid.tabs().size() == 1 );
}

JsonValue item( std::string_view word, std::string_view kind )
{
    return JsonValue( A{ JsonValue( word ), JsonValue( kind ), JsonValue( "" ), JsonValue( "" ) } );
}

void popup()
{
    NvimGrid grid;
    CHECK( !grid.popup().shown && grid.popup_version() == 0 );
    // [items, selected, row, col, grid], as nvim sends it with ext_popupmenu.
    grid.apply( batch(
        { event( "popupmenu_show", { { JsonValue( A{ item( "hello", "w" ), item( "help", "" ) } ),
                                       n( -1 ), n( 3 ), n( 7 ), n( 1 ) } } ) } ) );
    CHECK( grid.popup().shown && grid.popup().items.size() == 2 && grid.popup().selected == -1 );
    CHECK( grid.popup().row == 3 && grid.popup().column == 7 && grid.popup_version() == 1 );
    CHECK( grid.popup().items[0].word == "hello" && grid.popup().items[0].kind == "w" );
    grid.apply( batch( { event( "popupmenu_select", { { n( 1 ) } } ) } ) );
    CHECK( grid.popup().selected == 1 && grid.popup_version() == 2 );
    grid.apply( batch( { event( "popupmenu_hide", { {} } ) } ) );
    CHECK( !grid.popup().shown && grid.popup().items.empty() && grid.popup_version() == 3 );
    // Hidden again: no change.
    grid.apply( batch( { event( "popupmenu_hide", { {} } ) } ) );
    CHECK( grid.popup_version() == 3 && grid.skipped() == 0 );
    // No items: skipped.
    grid.apply( batch( { event( "popupmenu_show", { { n( 0 ) } } ) } ) );
    CHECK( grid.skipped() == 1 && !grid.popup().shown );
}

JsonValue piece( std::string_view text )
{
    return JsonValue( A{ n( 0 ), JsonValue( text ) } );
}

void cmdline()
{
    NvimGrid grid;
    CHECK( !grid.cmdline().shown && grid.cmdline_version() == 0 );
    // [content, pos, firstc, prompt, indent, level], as nvim sends it with ext_cmdline.
    grid.apply( batch(
        { event( "cmdline_show", { { JsonValue( A{ piece( "e " ), piece( "main.cpp" ) } ), n( 10 ),
                                     JsonValue( ":" ), JsonValue( "" ), n( 0 ), n( 1 ) } } ) } ) );
    const auto &line = grid.cmdline();
    CHECK( line.shown && line.text == "e main.cpp" && line.cursor == 10 && line.first == ":" );
    CHECK( line.level == 1 && grid.cmdline_version() == 1 );
    grid.apply( batch( { event( "cmdline_pos", { { n( 2 ), n( 1 ) } } ) } ) );
    CHECK( grid.cmdline().cursor == 2 && grid.cmdline_version() == 2 );
    // Another level's: not this one's.
    grid.apply( batch( { event( "cmdline_pos", { { n( 5 ), n( 2 ) } } ) } ) );
    CHECK( grid.cmdline().cursor == 2 && grid.cmdline_version() == 2 );
    grid.apply( batch( { event( "cmdline_hide", { { n( 1 ) } } ) } ) );
    CHECK( !grid.cmdline().shown && grid.cmdline().text.empty() && grid.cmdline_version() == 3 );
    // A prompt (input()), past the text's end: the cursor at its end.
    grid.apply( batch(
        { event( "cmdline_show", { { JsonValue( A{ piece( "yes" ) } ), n( 9 ), JsonValue( "" ),
                                     JsonValue( "Save? " ), n( 0 ), n( 1 ) } } ) } ) );
    CHECK( grid.cmdline().prompt == "Save? " && grid.cmdline().cursor == 3 );
    // No level: skipped.
    grid.apply( batch( { event( "cmdline_show", { { JsonValue( A{} ), n( 0 ) } } ) } ) );
    CHECK( grid.skipped() == 1 && grid.cmdline().prompt == "Save? " );
}

JsonValue content( std::initializer_list<std::string_view> texts )
{
    A out;
    for( const std::string_view text : texts ) {
        out.emplace_back( A{ n( 0 ), JsonValue( text ) } );
    }
    return JsonValue( std::move( out ) );
}

void messages()
{
    NvimGrid grid;
    CHECK( grid.messages().empty() && grid.messages_version() == 0 );
    // [kind, content, replace_last], as nvim sends it with ext_messages.
    grid.apply( batch( { event( "msg_show", { { JsonValue( "echo" ), content( { "hel", "lo" } ),
                                                JsonValue( false ) } } ) } ) );
    CHECK( grid.messages().size() == 1 && grid.messages()[0].kind == "echo" );
    CHECK( grid.messages()[0].text == "hello" && grid.messages_version() == 1 );
    grid.apply( batch(
        { event( "msg_show", { { JsonValue( "emsg" ), content( { "E492: Not an editor command" } ),
                                 JsonValue( false ) } } ) } ) );
    CHECK( grid.messages().size() == 2 && grid.messages()[1].kind == "emsg" );
    // replace_last: the newest replaced.
    grid.apply( batch( { event( "msg_show", { { JsonValue( "search_count" ), content( { "[1/3]" } ),
                                                JsonValue( true ) } } ) } ) );
    CHECK( grid.messages().size() == 2 && grid.messages()[1].text == "[1/3]" );
    grid.apply( batch( { event( "msg_clear", { {} } ) } ) );
    CHECK( grid.messages().empty() && grid.messages_version() == 4 );
    // The mode, a command being typed, the ruler: set, and hidden empty.
    grid.apply( batch( { event( "msg_showmode", { { content( { "-- INSERT --" } ) } } ),
                         event( "msg_showcmd", { { content( { "2d" } ) } } ),
                         event( "msg_ruler", { { content( { "1,1" } ) } } ) } ) );
    CHECK( grid.showmode() == "-- INSERT --" && grid.showcmd() == "2d" && grid.ruler() == "1,1" );
    grid.apply( batch( { event( "msg_showmode", { { content( {} ) } } ) } ) );
    CHECK( grid.showmode().empty() && grid.messages_version() == 8 );
    // Kept to the newest 20.
    for( int i = 0; i < 25; ++i ) {
        grid.apply( batch( { event(
            "msg_show", { { JsonValue( "echo" ), content( { "m" } ), JsonValue( false ) } } ) } ) );
    }
    CHECK( grid.messages().size() == 20 );
    // No replace_last: skipped.
    grid.apply( batch( { event( "msg_show", { { JsonValue( "echo" ), content( { "x" } ) } } ) } ) );
    CHECK( grid.skipped() == 1 );
    // :messages: the history in their place, each [kind, content], the
    // newest 20 of it.
    A history;
    for( int i = 0; i < 30; ++i ) {
        history.emplace_back(
            A{ JsonValue( i == 29 ? "emsg" : "" ), content( { "h", std::to_string( i ) } ) } );
    }
    const std::uint32_t version = grid.messages_version();
    grid.apply(
        batch( { event( "msg_history_show", { { JsonValue( std::move( history ) ) } } ) } ) );
    CHECK( grid.messages().size() == 20 && grid.messages()[0].text == "h10" );
    CHECK( grid.messages().back().text == "h29" && grid.messages().back().kind == "emsg" );
    CHECK( grid.messages_version() == version + 1 && grid.skipped() == 1 );
    // A wrong entry: counted.
    grid.apply( batch( { event( "msg_history_show", { { JsonValue( A{ n( 1 ) } ) } } ) } ) );
    CHECK( grid.skipped() == 2 && grid.messages().size() == 20 ); // the shown ones kept
}

void wrong_shapes_are_counted()
{
    NvimGrid grid;
    grid.apply( Redraw{ .bytes = sq::data::write_msgpack( JsonValue( "not a batch" ) ).value() } );
    grid.apply( batch( {
        n( 3 ),                                                                 // not an event
        event( "grid_resize", { { n( 1 ), n( 0 ), n( 4 ) } } ),                 // no columns
        event( "grid_line", { { n( 1 ), n( 9 ), n( 0 ), JsonValue( A{} ) } } ), // past the rows
    } ) );
    CHECK( grid.skipped() == 4 && grid.columns() == 0 && grid.row( 0 ).empty() );
}

void without_cells()
{
    // Cells not kept (an app that draws the text itself): the size, the
    // cursor and the mode still kept, lines and scrolls only checked.
    NvimGrid grid;
    grid.keep_cells( false );
    grid.apply( batch( {
        event( "grid_resize", { { n( 1 ), n( 80 ), n( 40 ) } } ),
        event( "grid_line", { { n( 1 ), n( 0 ), n( 0 ),
                                JsonValue( A{ JsonValue( A{ JsonValue( "h" ), n( 0 ) } ) } ),
                                JsonValue( false ) } } ),
        event( "grid_scroll", { { n( 1 ), n( 0 ), n( 40 ), n( 0 ), n( 80 ), n( 1 ), n( 0 ) } } ),
        event( "grid_clear", { { n( 1 ) } } ),
        event( "grid_cursor_goto", { { n( 1 ), n( 3 ), n( 5 ) } } ),
        event( "mode_change", { { JsonValue( "insert" ), n( 0 ) } } ),
        event( "grid_line", { { n( 1 ), n( 99 ), n( 0 ), JsonValue( A{} ) } } ), // past the rows
    } ) );
    CHECK( !grid.keeps_cells() && grid.columns() == 80 && grid.rows() == 40 );
    CHECK( grid.row( 0 ).empty() && grid.version( 0 ) == 0 && grid.skipped() == 1 );
    CHECK( grid.cursor().row == 3 && grid.cursor().column == 5 && grid.mode() == "insert" );
}

} // namespace

int main()
{
    a_session();
    tabs();
    popup();
    cmdline();
    messages();
    wrong_shapes_are_counted();
    without_cells();
    std::printf( "nvim_grid_test: ok (sizeof(NvimGrid) %zu)\n", sizeof( NvimGrid ) );
    return 0;
}
