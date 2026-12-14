// NvimClient against a real `nvim --embed --clean` (skipped when there is
// no nvim on PATH): attached as a 40 by 8 UI, the grid sized; "hello" typed
// in insert mode shows on row 0, the mode and cursor follow; a request is
// answered; a tap moves the cursor; a word completed
// (ext_popupmenu); the command line shown and hidden (ext_cmdline); a message
// (ext_messages);
// tabs listed (ext_tabline); resized;
// stopped.

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

import std;
import sq.data;
import sq.nvim;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "nvim_client_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );       \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using sq::data::JsonValue;
using sq::data::RpcMessage;
using sq::nvim::NvimClient;

bool nvim_on_path()
{
    const char *path = ::getenv( "PATH" );
    std::string_view rest = path != nullptr ? path : "";
    while( !rest.empty() ) {
        const std::size_t colon = std::min( rest.find( ':' ), rest.size() );
        const std::string candidate = std::string( rest.substr( 0, colon ) ) + "/nvim";
        if( ::access( candidate.c_str(), X_OK ) == 0 ) {
            return true;
        }
        rest.remove_prefix( std::min( colon + 1, rest.size() ) );
    }
    return false;
}

std::string row_text( const sq::nvim::NvimGrid &grid, std::uint16_t row )
{
    std::string out;
    for( const sq::term::Cell &c : grid.row( row ) ) {
        out.push_back( c.code < 0x80 && c.code != 0 ? static_cast<char>( c.code ) : '?' );
    }
    return out;
}

/// Polls until `done` holds or five seconds pass; the messages that were not redraws.
std::vector<RpcMessage> poll_until( NvimClient &nvim, auto done )
{
    std::vector<RpcMessage> seen;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 5 );
    while( !done( seen ) && std::chrono::steady_clock::now() < deadline ) {
        for( RpcMessage &m : nvim.poll() ) {
            seen.push_back( std::move( m ) );
        }
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
    }
    return seen;
}

void a_session()
{
    NvimClient nvim;
    NvimClient::Options options;
    options.arguments = { "--clean", "-n" };
    CHECK( nvim.start( options ).has_value() && nvim.running() );
    const std::uint32_t attached = nvim.attach(
        40, 8, { .tabline = true, .popupmenu = true, .cmdline = true, .messages = true } );
    const auto answered = [attached]( const std::vector<RpcMessage> &seen ) {
        return std::ranges::any_of( seen, [attached]( const RpcMessage &m ) {
            return m.kind == RpcMessage::Kind::response && m.id == attached;
        } );
    };
    auto seen = poll_until( nvim, answered );
    CHECK( answered( seen ) );
    poll_until( nvim, [&]( auto & ) { return nvim.grid().columns() == 40; } );
    CHECK( nvim.grid().columns() == 40 && nvim.grid().rows() == 8 );

    nvim.input( "ihello" );
    poll_until( nvim, [&]( auto & ) { return row_text( nvim.grid(), 0 ).starts_with( "hello" ); } );
    CHECK( row_text( nvim.grid(), 0 ).starts_with( "hello" ) );
    poll_until( nvim, [&]( auto & ) { return nvim.grid().mode() == "insert"; } );
    CHECK( nvim.grid().mode() == "insert" && nvim.grid().cursor().column == 5 );
    CHECK( nvim.grid().cursor_shape() == sq::nvim::CursorShape::vertical );

    nvim.input( "<Esc>" );
    poll_until( nvim, [&]( auto & ) { return nvim.grid().mode() == "normal"; } );
    CHECK( nvim.grid().cursor_shape() == sq::nvim::CursorShape::block );

    // A tap: the cursor to its cell (nvim's 'mouse' is on by default).
    nvim.input_mouse( "left", "press", "", 0, 1 );
    nvim.input_mouse( "left", "release", "", 0, 1 );
    poll_until( nvim, [&]( auto & ) { return nvim.grid().cursor().column == 1; } );
    CHECK( nvim.grid().cursor().column == 1 && nvim.grid().cursor().row == 0 );

    // A request answered: the buffer's first line.
    const std::uint32_t line = nvim.request(
        "nvim_buf_get_lines", { JsonValue( std::int64_t{ 0 } ), JsonValue( std::int64_t{ 0 } ),
                                JsonValue( std::int64_t{ 1 } ), JsonValue( false ) } );
    seen = poll_until( nvim, [line]( const std::vector<RpcMessage> &s ) {
        return std::ranges::any_of( s, [line]( const RpcMessage &m ) { return m.id == line; } );
    } );
    const auto found = std::ranges::find_if( seen, [line]( const RpcMessage &m ) {
        return m.kind == RpcMessage::Kind::response && m.id == line;
    } );
    CHECK( found != seen.end() && found->error.is_null() );
    CHECK( *( *found->result.array_if() )[0].string_if() == "hello" );

    // Completion (ext_popupmenu): "hel" and Ctrl-N offer "hello" and "help"
    // (two: one alone shows no menu), one chosen.
    nvim.input( "ohelp<CR>hel<C-n>" );
    poll_until( nvim, [&]( auto & ) { return nvim.grid().popup().shown; } );
    const auto &items = nvim.grid().popup().items;
    CHECK( nvim.grid().popup().shown && items.size() == 2 );
    CHECK( std::ranges::any_of( items, []( const auto &i ) { return i.word == "hello"; } ) );
    nvim.select_popup_item( 0, true, true );
    poll_until( nvim, [&]( auto & ) { return !nvim.grid().popup().shown; } );
    CHECK( !nvim.grid().popup().shown );
    nvim.input( "<Esc>" );

    // The command line (ext_cmdline): ":ec" shows as it is typed, Esc hides it.
    nvim.input( ":ec" );
    poll_until( nvim, [&]( auto & ) { return nvim.grid().cmdline().text == "ec"; } );
    CHECK( nvim.grid().cmdline().shown && nvim.grid().cmdline().first == ":" );
    CHECK( nvim.grid().cmdline().text == "ec" && nvim.grid().cmdline().cursor == 2 );
    nvim.input( "<Esc>" );
    poll_until( nvim, [&]( auto & ) { return !nvim.grid().cmdline().shown; } );
    CHECK( !nvim.grid().cmdline().shown );

    // A message (ext_messages): :echo's, then cleared by the next command.
    nvim.input( ":echo 'hi there'<CR>" );
    poll_until( nvim, [&]( auto & ) { return !nvim.grid().messages().empty(); } );
    CHECK( !nvim.grid().messages().empty() &&
           nvim.grid().messages().back().text.find( "hi there" ) != std::string::npos );

    // Tabs (ext_tabline): a second one, then the first again.
    nvim.input( ":tabnew<CR>" );
    poll_until( nvim, [&]( auto & ) { return nvim.grid().tabs().size() == 2; } );
    CHECK( nvim.grid().tabs().size() == 2 &&
           nvim.grid().current_tab() == nvim.grid().tabs()[1].handle );
    nvim.input( ":1tabnext<CR>" );
    poll_until(
        nvim, [&]( auto & ) { return nvim.grid().current_tab() == nvim.grid().tabs()[0].handle; } );
    CHECK( nvim.grid().current_tab() == nvim.grid().tabs()[0].handle );

    nvim.resize( 30, 6 );
    poll_until( nvim, [&]( auto & ) { return nvim.grid().columns() == 30; } );
    CHECK( nvim.grid().columns() == 30 && nvim.grid().rows() == 6 );
    CHECK( nvim.broken().empty() );

    nvim.stop();
    CHECK( !nvim.running() && nvim.exit_status() );
}

void not_there()
{
    NvimClient nvim;
    NvimClient::Options options;
    options.program = "no-such-nvim-here";
    CHECK( nvim.start( options ).has_value() ); // started: the child says why, and exits 127
    for( int i = 0; i < 200 && nvim.running(); ++i ) {
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
    }
    CHECK( !nvim.running() && nvim.exit_status() && nvim.exit_status()->code == 127 );
    CHECK( nvim.take_errors().find( "no-such-nvim-here" ) != std::string::npos );
}

} // namespace

int main()
{
    not_there();
    if( !nvim_on_path() ) {
        std::printf( "nvim_client_test: ok (no nvim on PATH: the session skipped)\n" );
        return 0;
    }
    a_session();
    std::printf( "nvim_client_test: ok (a session with nvim --embed)\n" );
    return 0;
}
