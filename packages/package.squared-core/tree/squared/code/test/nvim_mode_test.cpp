// NvimMode against a real `nvim --embed --clean` (skipped when there is no
// nvim on PATH): a file's lines mirrored as nvim edits them (dd, an insert,
// undo), the cursor and the caret's shape as the mode changes, visual mode's
// selection (a character of more than one byte whole), a tap moving nvim's
// cursor, a write marking the text saved, and a buffer not shown mirrored
// and marked saved through the app's set_text_for, and the command line:
// completions, a line run as typed after ':', the app's own Ex commands.

#include <stdio.h>

import sq.code;
import sq.data;
import sq.files;
import sq.gui;
import sq.app;
import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "nvim_mode_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );         \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq;

[[nodiscard]] bool nvim_on_path()
{
    const char *path = std::getenv( "PATH" );
    std::string_view rest = path != nullptr ? path : "";
    while( !rest.empty() ) {
        const std::size_t colon = std::min( rest.find( ':' ), rest.size() );
        std::error_code error;
        if( std::filesystem::exists( std::filesystem::path( rest.substr( 0, colon ) ) / "nvim",
                                     error ) ) {
            return true;
        }
        rest.remove_prefix( std::min( colon + 1, rest.size() ) );
    }
    return false;
}

/// Polls until `done`, for up to five seconds.
template<typename Done>
bool until( code::NvimMode &mode, code::CodeView &view, Done done )
{
    for( int i = 0; i < 500; ++i ) {
        mode.poll( view );
        if( done() ) {
            return true;
        }
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
    }
    return false;
}

} // namespace

int main()
{
    // A completion put into its line: the part it completes replaced.
    CHECK( code::completed_line( "he", "help" ) == "help" );
    CHECK( code::completed_line( "e src/ma", "src/main.cpp" ) == "e src/main.cpp" );
    CHECK( code::completed_line( "e ", "a.txt" ) == "e a.txt" );
    CHECK( code::completed_line( "set ft=c", "cpp" ) == "set ft=cpp" );
    CHECK( code::completed_line( "set nonu", "number" ) == "set nonumber" );
    CHECK( code::completed_line( "echo &tw", "textwidth" ) == "echo &textwidth" );
    CHECK( code::completed_line( "SQP", "SqProblems" ) == "SqProblems" );
    CHECK( code::completed_line( "", "help" ) == "help" );

    if( !nvim_on_path() ) {
        std::puts( "nvim_mode_test: no nvim on PATH, skipped" );
        return 0;
    }
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "sq_nvim_mode_test";
    std::filesystem::remove_all( dir );
    std::filesystem::create_directories( dir );
    const std::filesystem::path file = dir / "a.txt";
    {
        std::ofstream out( file );
        out << "one\ntwo\nthree\n";
    }
    files::PosixFileSystem fs( { .internal_root = dir.string(),
                                 .local_root = dir.string(),
                                 .external_root = dir.string() } );
    files::MapResult mapped = fs.map( files::FileType::Absolute, file.string() );
    CHECK( mapped.has_value() );
    auto lines = std::make_unique<code::MappedText>( std::move( *mapped ) );
    lines->wait();
    code::EditText text( std::move( lines ) );
    code::CodeView view;
    view.set_text( &text );

    code::NvimMode mode;
    code::NvimMode::Options options;
    options.arguments = { "--clean", "-n" };
    options.directory = dir.string();
    options.path = file.string();
    CHECK( mode.start( options, text ).has_value() );
    view.set_key_sink( &mode );
    // Told where the cursor is, normal mode's block.
    CHECK( until( mode, view, [&] { return mode.grid().mode() == "normal"; } ) );

    // dd: the first line gone, here too.
    CHECK( view.text_input( "dd" ) );
    CHECK( until( mode, view, [&] { return text.line( 0 ) == "two"; } ) );
    CHECK( text.line_count() == 3 && text.line( 1 ) == "three" && text.modified() );
    // An insert: typed text, then Escape; the bar while inserting.
    CHECK( view.text_input( "ix" ) );
    CHECK( until( mode, view, [&] { return text.line( 0 ) == "xtwo"; } ) );
    CHECK( until( mode, view, [&] { return view.caret_shape() == code::CaretShape::bar; } ) );
    CHECK( view.key_down( app::Key::escape ) );
    CHECK( until( mode, view, [&] { return view.caret_shape() == code::CaretShape::block; } ) );
    // Visual mode: a selection from where it began to the cursor.
    CHECK( view.text_input( "vl" ) );
    CHECK(
        until( mode, view, [&] { return view.has_selection() && view.selected_text() == "xt"; } ) );
    CHECK( view.key_down( app::Key::escape ) );
    CHECK( until( mode, view, [&] { return !view.has_selection(); } ) );
    // A tap moves nvim's cursor; the view is told it.
    mode.tapped( { 1, 2 } ); // what the view does with a tap
    CHECK( until( mode, view, [&] { return view.caret() == gui::TextPosition{ 1, 2 }; } ) );
    // u: undone in nvim, mirrored here.
    CHECK( view.text_input( "u" ) );
    CHECK( until( mode, view, [&] { return text.line( 0 ) == "two"; } ) );
    // :w writes; the text is as its file.
    mode.command( "w" );
    CHECK( until( mode, view, [&] { return !text.modified(); } ) );
    std::ifstream in( file );
    const std::string written( ( std::istreambuf_iterator<char>( in ) ),
                               std::istreambuf_iterator<char>() );
    CHECK( written == "two\nthree\n" );
    // Visual mode over a character of two bytes: all of it selected.
    CHECK( view.text_input( "ggI\xC3\xA9" ) );
    CHECK( until( mode, view, [&] { return text.line( 0 ) == "\xC3\xA9two"; } ) );
    CHECK( view.key_down( app::Key::escape ) );
    CHECK( view.text_input( "0v" ) );
    CHECK( until( mode, view,
                  [&] { return view.has_selection() && view.selected_text() == "\xC3\xA9"; } ) );

    CHECK( view.key_down( app::Key::escape ) );
    CHECK( until( mode, view, [&] { return !view.has_selection(); } ) );

    // Another file shown: a.txt's buffer, not shown now, still mirrored into
    // its text (the app's, found by path), and :wall marks both saved.
    const std::filesystem::path other = dir / "b.txt";
    {
        std::ofstream out( other );
        out << "bee\n";
    }
    files::MapResult other_mapped = fs.map( files::FileType::Absolute, other.string() );
    CHECK( other_mapped.has_value() );
    auto other_lines = std::make_unique<code::MappedText>( std::move( *other_mapped ) );
    other_lines->wait();
    code::EditText other_text( std::move( other_lines ) );
    struct Open
    {
            std::string path;
            code::EditText *text;
    };
    Open first{ file.string(), &text };
    mode.set_text_for(
        []( void *context, std::string_view path ) noexcept -> code::EditText * {
            const Open *open = static_cast<const Open *>( context );
            return path == open->path ? open->text : nullptr;
        },
        &first );
    mode.command( "edit " + other.string() );
    std::optional<std::string> shown;
    CHECK( until( mode, view, [&] {
        if( !shown ) {
            shown = mode.switched();
        }
        return shown.has_value();
    } ) );
    CHECK( *shown == other.string() );
    mode.follow( other.string(), other_text );
    view.set_text( &other_text );
    mode.command( "call setbufline(bufnr('" + file.string() + "'), 1, 'not shown')" );
    CHECK( until( mode, view, [&] { return text.line( 0 ) == "not shown"; } ) );
    CHECK( other_text.line( 0 ) == "bee" && !other_text.modified() );
    CHECK( view.text_input( "ix" ) );
    CHECK( until( mode, view, [&] { return other_text.line( 0 ) == "xbee"; } ) );
    CHECK( view.key_down( app::Key::escape ) );
    CHECK( text.modified() && other_text.modified() );
    mode.command( "wall" );
    CHECK( until( mode, view, [&] { return !text.modified() && !other_text.modified(); } ) );
    std::ifstream first_in( file );
    const std::string first_written( ( std::istreambuf_iterator<char>( first_in ) ),
                                     std::istreambuf_iterator<char>() );
    CHECK( first_written == "not shown\nthree\n" );

    // Lua asked of nvim: its answer comes once, taken; a failure is null.
    const std::uint32_t asked = mode.evaluate( "return { 'Build/run', 1 + 1 }" );
    const std::uint32_t broken = mode.evaluate( "error( 'no' )" );
    CHECK( !mode.answer( asked ).has_value() ); // not come yet
    std::optional<data::JsonValue> got;
    std::optional<data::JsonValue> failed;
    CHECK( until( mode, view, [&] {
        if( !got ) {
            got = mode.answer( asked );
        }
        if( !failed ) {
            failed = mode.answer( broken );
        }
        return got.has_value() && failed.has_value();
    } ) );
    const data::JsonValue::Array *pair = got->array_if();
    CHECK( pair != nullptr && pair->size() == 2 && ( *pair )[0].string_if() != nullptr &&
           *( *pair )[0].string_if() == "Build/run" );
    CHECK( failed->is_null() && !mode.answer( asked ).has_value() );

    // The command line: what a line completes to, as Tab would; a match put
    // in; the app's own commands run as Ex commands and told back.
    const std::uint32_t helps = mode.complete( "he" );
    const std::string partial = "e " + dir.string() + "/b.t";
    const std::uint32_t paths = mode.complete( partial );
    std::optional<data::JsonValue> help_matches;
    std::optional<data::JsonValue> path_matches;
    CHECK( until( mode, view, [&] {
        if( !help_matches ) {
            help_matches = mode.answer( helps );
        }
        if( !path_matches ) {
            path_matches = mode.answer( paths );
        }
        return help_matches.has_value() && path_matches.has_value();
    } ) );
    const data::JsonValue::Array *help_list = help_matches->array_if();
    CHECK( help_list != nullptr && !help_list->empty() &&
           ( *help_list )[0].string_if() != nullptr && *( *help_list )[0].string_if() == "help" );
    const data::JsonValue::Array *path_list = path_matches->array_if();
    CHECK( path_list != nullptr && path_list->size() == 1 );
    CHECK( code::completed_line( partial, *( *path_list )[0].string_if() ) ==
           "e " + other.string() );

    mode.define_commands( { "SqHello", "SqBye" } );
    std::vector<std::string> ran;
    const std::uint32_t mine = mode.complete( "SqH" );
    std::optional<data::JsonValue> mine_matches;
    CHECK( until( mode, view, [&] {
        if( !mine_matches ) {
            mine_matches = mode.answer( mine );
        }
        return mine_matches.has_value();
    } ) );
    const data::JsonValue::Array *mine_list = mine_matches->array_if();
    CHECK( mine_list != nullptr && mine_list->size() == 1 &&
           *( *mine_list )[0].string_if() == "SqHello" );
    mode.run( "SqBye" );
    mode.run( "SqHello" );
    CHECK( until( mode, view, [&] {
        for( std::string &name : mode.take_commands() ) {
            ran.push_back( std::move( name ) );
        }
        return ran.size() >= 2;
    } ) );
    CHECK( ( ran == std::vector<std::string>{ "SqBye", "SqHello" } ) );
    CHECK( mode.take_commands().empty() );
    // A line with '<' in it reaches nvim as typed (asked again until the
    // typed keys have run: input is not ordered with requests).
    mode.run( "let g:sq_typed = '<lt>x>'" );
    std::optional<std::uint32_t> typed;
    std::string typed_value;
    CHECK( until( mode, view, [&] {
        if( !typed ) {
            typed = mode.evaluate( "return vim.g.sq_typed or ''" );
        }
        if( std::optional<data::JsonValue> value = mode.answer( *typed ) ) {
            typed.reset();
            typed_value = value->string_if() != nullptr ? *value->string_if() : "";
        }
        return !typed_value.empty();
    } ) );
    CHECK( typed_value == "<lt>x>" );

    mode.stop();
    std::filesystem::remove_all( dir );
    std::puts( "nvim_mode_test: ok" );
    return 0;
}
