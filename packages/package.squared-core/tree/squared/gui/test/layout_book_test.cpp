// gui::LayoutBook: an app's names.json and layouts read as the build reads
// them, from a workspace made in a temporary folder: the kinds, the landing
// from squared_main, the taps and the flow's order, the build's problems
// (a file name that is no C++ name, a key two names share), the paths of a
// compiled layout's nodes, and storage sized to the layout compiled (a few
// nodes take a few, a large file grows it).

#include <stdio.h>

import sq.data;
import sq.gui;
import std;

using namespace sq::gui;
namespace fs = std::filesystem;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "layout_book_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );       \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

void write( const fs::path &path, std::string_view text )
{
    fs::create_directories( path.parent_path() );
    std::ofstream out( path, std::ios::binary | std::ios::trunc );
    out << text;
}

[[nodiscard]] bool has_problem( const FileProblems &problems, std::string_view where,
                                std::string_view what )
{
    return std::ranges::any_of( problems, [&]( const FileProblem &p ) {
        return p.where == where && p.what.find( what ) != std::string::npos;
    } );
}

constexpr std::string_view names = R"({
  "names": {
    "settings.sound": { "type": "bool", "verbs": ["state", "set"] },
    "game.start": { "verbs": ["do"] },
    "item.name": { "type": "text", "verbs": ["state"], "uid": true },
    "inventory": { "list": "item" }
  },
  "screens": ["workspace"]
})";

constexpr std::string_view landing = R"({
  "kind": "screen",
  "rows": [
    [ { "type": "label", "text": "Hello" } ],
    [ { "type": "button", "text": "Settings", "tap": "push settings" },
      { "type": "button", "text": "Play", "tap": "do game.start" } ],
    [ { "type": "button", "text": "Settings again", "tap": "push settings" } ],
    [ { "type": "table", "rows": [ [ { "type": "button", "text": "Work", "tap": "replace workspace" } ] ] } ]
  ]
})";

constexpr std::string_view settings = R"({
  "rows": [
    [ { "type": "check_box", "text": "Sound", "bind": "settings.sound" } ],
    [ { "type": "scroll", "node": { "type": "label", "text": "In a scroll" } },
      { "type": "stack", "nodes": [ { "type": "label", "text": "under" }, { "type": "label", "text": "over" } ] } ],
    [ { "type": "list", "bind": "inventory", "row": { "type": "label", "bind": "item.name" } } ],
    [ { "type": "button", "text": "Discard", "tap": "open discard" } ]
  ]
})";

constexpr std::string_view discard = R"({ "kind": "pane", "place": "bottom", "modal": true,
  "rows": [ [ { "type": "button", "text": "No", "tap": "close" } ] ] })";

constexpr std::string_view main_cpp = R"(// The app.
import sq.app;

int squared_main( sq::app::App &app )
{
    if( app.ready() ) {
        app.stage.push( layouts :: landing );
    }
    return 0;
}
)";

void reads_a_workspace( const fs::path &workspace )
{
    const fs::path sq = workspace / "sq";
    write( sq / "names.json", names );
    write( sq / "layouts" / "landing.json", landing );
    write( sq / "layouts" / "settings.json", settings );
    write( sq / "layouts" / "discard.json", discard );
    write( sq / "src" / "main.cpp", main_cpp );

    CHECK( layouts_home( workspace ) == sq );
    const LayoutBook::Place place = LayoutBook::place_of( workspace );
    CHECK( place.names == sq / "names.json" );
    CHECK( place.layouts == sq / "layouts" );
    CHECK( place.sources == sq / "src" );

    LayoutBook book;
    book.read( place );
    CHECK( book.read_problems().empty() );
    CHECK( book.size() == 3 );
    CHECK( book.name( 0 ) == "discard" && book.kind( 0 ) == LayoutKind::pane );
    CHECK( book.name( 1 ) == "landing" && book.kind( 1 ) == LayoutKind::screen );
    CHECK( book.landing() == "landing" );
    CHECK( book.schema().has_screen( "workspace" ) );
    CHECK( book.key_identifiers().size() == book.schema().names.size() );
    CHECK( book.targets().size() == 3 );

    // Every tap, with its place; the exits, each once.
    const std::vector<LayoutTap> taps = book.taps( 1 );
    CHECK( taps.size() == 4 );
    CHECK( taps[0].verb == "push" && taps[0].target == "settings" &&
           taps[0].path == "rows[1][0].tap" );
    CHECK( taps[1].verb == "do" && taps[1].target == "game.start" );
    CHECK( taps[3].verb == "replace" && taps[3].path == "rows[3][0].rows[0][0].tap" );
    const std::vector<LayoutTap> exits = book.exits( 1 );
    CHECK( exits.size() == 2 );
    CHECK( exits[0].target == "settings" && exits[1].target == "workspace" );
    CHECK( navigates( "open" ) && !navigates( "close" ) && !navigates( "do" ) );
    CHECK( book.taps().size() == 6 );

    // The landing, then settings (its push), then discard (settings' open).
    const std::vector<std::size_t> flow = book.flow();
    CHECK( flow.size() == 3 );
    CHECK( book.name( flow[0] ) == "landing" && book.name( flow[1] ) == "settings" &&
           book.name( flow[2] ) == "discard" );

    // Paths: the file's walk and the compiled layout's say the same.
    const std::vector<LayoutVisit> visits = layout_visits( book.root( 2 ) );
    std::vector<std::string> walked;
    for( const LayoutVisit &v : visits ) {
        walked.push_back( v.path );
    }
    const std::vector<std::string> expected{
        "rows[0][0]",          "rows[1][0]", "rows[1][0].node", "rows[1][1]", "rows[1][1].nodes[0]",
        "rows[1][1].nodes[1]", "rows[2][0]", "rows[2][0].row",  "rows[3][0]"
    };
    CHECK( walked == expected );
    CHECK( visits[2].depth == 1 );
    const std::optional<Layout> compiled = book.compile( 2 );
    CHECK( compiled.has_value() );
    CHECK( book.problems().empty() );
    CHECK( compiled->nodes().size() == expected.size() );
    for( std::size_t i = 0; i < expected.size(); ++i ) {
        CHECK( layout_path( *compiled, i ) == expected[i] );
    }
    CHECK( layout_path( *compiled, 99 ).empty() );
    CHECK( !layout_parent( *compiled, 0 ).has_value() );
    CHECK( layout_parent( *compiled, 2 ) == std::optional<std::size_t>( 1 ) );
    CHECK( layout_parent( *compiled, 5 ) == std::optional<std::size_t>( 3 ) );

    // Storage sized to the layout: a few nodes, not a layout's most.
    CHECK( book.storage_nodes() < 64 );

    // Every layout, in storage of its own, outliving the book's next compile.
    const std::vector<LayoutTable> all = book.compile_all();
    CHECK( all.size() == 3 );
    CHECK( all[1].identifier == "landing" );
    CHECK( check( all[2].layout() ).ok() );
    CHECK( all[2].layout().nodes().size() == expected.size() );

    // The landing's place in the C++.
    const auto found = find_landing( sq / "src" );
    CHECK( found.has_value() );
    CHECK( found->name == "landing" && found->line == 7 );
    CHECK( found->text.substr( found->at, 7 ) == "landing" );
}

void says_the_builds_problems( const fs::path &workspace )
{
    const fs::path sq = workspace / "sq";
    write( sq / "names.json", R"({ "names": { "class": { "type": "int", "verbs": ["state"] },
                                              "a.b": { "type": "int", "verbs": ["state"] },
                                              "a_b": { "type": "int", "verbs": ["state"] } } })" );
    write( sq / "layouts" / "Page.json", landing );
    write( sq / "layouts" / "for.json", discard );
    write( sq / "layouts" / "broken.json", "{ \"rows\": [ " );
    write( sq / "layouts" / "fine.json",
           R"({ "rows": [ [ { "type": "button", "tap": "push nowhere" } ] ] })" );
    write( sq / "src" / "main.cpp", "int squared_main() { app.stage.add<Home>(); }" );

    LayoutBook book;
    book.read( LayoutBook::place_of( workspace ) );
    const FileProblems &read = book.read_problems();
    CHECK( has_problem( read, "names.json: names[\"class\"]", "a C++ keyword" ) );
    CHECK( has_problem( read, "names.json: names[\"a_b\"]", "becomes names::a_b, as a.b does" ) );
    CHECK( has_problem( read, "Page.json", "a layout's name is its file's" ) );
    CHECK( has_problem( read, "for.json", "becomes for, a C++ keyword" ) );
    CHECK( std::ranges::any_of(
        read, []( const FileProblem &p ) { return p.where.starts_with( "broken.json" ); } ) );
    CHECK( book.size() == 1 && book.name( 0 ) == "fine" );
    CHECK( book.landing().empty() );
    CHECK( !book.compile( 0 ).has_value() );
    CHECK( book.problems().size() > read.size() );
    CHECK( !find_landing( sq / "src" ).has_value() );
    CHECK( !find_landing( workspace / "nowhere" ).has_value() );

    // names.json named but not there: said apart from its problems.
    LayoutBook missing;
    missing.read( { workspace / "none.json", {}, {} } );
    CHECK( missing.names_unreadable() && missing.size() == 0 );
}

void grows_for_a_large_layout( const fs::path &workspace )
{
    // The older shape: sq_app/layouts.
    std::string rows = "{ \"rows\": [";
    for( int i = 0; i < 600; ++i ) {
        rows += std::format( "{}[ {{ \"type\": \"label\", \"text\": \"Line number {} of a long "
                             "screen\", \"tooltip\": \"The {}th\" }} ]",
                             i == 0 ? "" : ",", i, i );
    }
    rows += "] }";
    write( workspace / "sq_app" / "layouts" / "lines.json", rows );
    CHECK( layouts_home( workspace ) == workspace / "sq_app" );
    LayoutBook book;
    book.read( LayoutBook::place_of( workspace ) );
    CHECK( book.size() == 1 );
    const std::optional<Layout> long_one = book.compile( 0 );
    CHECK( long_one.has_value() );
    CHECK( long_one->nodes().size() == 600 );
    CHECK( book.storage_nodes() >= 600 && book.storage_nodes() < 2000 );
    CHECK( layout_path( *long_one, 599 ) == "rows[599][0]" );
}

/// An editor's text in place of the file's: compiled at once, the other
/// files not read again; one that is no layout changes nothing.
void takes_an_editors_text( const fs::path &workspace )
{
    const fs::path layouts = workspace / "sq" / "layouts";
    write( layouts / "home.json",
           R"({ "rows": [ [ { "type": "button", "tap": "push other" } ] ] })" );
    write( layouts / "other.json", R"({ "rows": [ [ { "type": "label", "text": "B" } ] ] })" );
    LayoutBook book;
    book.read( LayoutBook::place_of( workspace ) );
    const std::size_t home = *book.index_of( "home" );
    const std::size_t other = *book.index_of( "other" );
    fs::remove( layouts / "home.json" ); // only the text given is read
    CHECK( book.replace( home, R"({ "rows": [ [ { "type": "label", "text": "New" } ] ] })" ) );
    const std::optional<Layout> now = book.compile( home );
    CHECK( now.has_value() && now->text( now->nodes()[0].text ) == "New" );

    CHECK( !book.replace( home, "{ \"rows\": [" ) );
    CHECK( has_problem( book.problems(), "home.json", "" ) ||
           std::ranges::any_of( book.problems(), []( const FileProblem &p ) {
               return p.where.starts_with( "home.json" );
           } ) );
    CHECK( book.compile( home ).has_value() ); // still the one before
    CHECK( !book.replace( home, R"({ "kind": "window", "rows": [] })" ) );
    CHECK( !book.replace( 99, "{}" ) );

    // Its kind with it: a pane now, so a push to it is wrong.
    CHECK(
        book.replace( home, R"({ "rows": [ [ { "type": "button", "tap": "push other" } ] ] })" ) );
    CHECK( book.compile( home ).has_value() );
    CHECK( book.replace( other, R"({ "kind": "pane", "rows": [ [ { "type": "label" } ] ] })" ) );
    CHECK( book.kind( other ) == sq::gui::LayoutKind::pane );
    CHECK( !book.compile( home ).has_value() );
}

} // namespace

int main()
{
    const fs::path base =
        fs::temp_directory_path() / std::format( "layout_book_test.{}", std::random_device{}() );
    reads_a_workspace( base / "good" );
    says_the_builds_problems( base / "bad" );
    grows_for_a_large_layout( base / "old" );
    takes_an_editors_text( base / "edited" );
    fs::remove_all( base );
    std::puts( "layout_book_test: ok" );
    return 0;
}
