// sq.plugin: a library loaded through its entry, and each way a load is
// refused: no file, not a library, no entry, another interface version, a
// make() that threw. And the safe-start marker kept and cleared.

#include <cstdio>

import std;
import sq.plugin;

namespace
{

int failures = 0;

void check( bool ok, std::string_view what )
{
    if( !ok ) {
        ++failures;
        std::fprintf( stderr, "FAIL %.*s\n", static_cast<int>( what.size() ), what.data() );
    }
}

using sq::plugin::PluginErrorCode;

void loads()
{
    std::string detail;
    const auto loaded = sq::plugin::load( HELLO_PLUGIN, &detail );
    check( loaded.has_value(), "the hello library loads" );
    if( !loaded.has_value() ) {
        std::fprintf( stderr, "  %s: %s\n", loaded.error().what(), detail.c_str() );
        return;
    }
    sq::plugin::Library *library = *loaded;
    check( library->id() == "hello", "its id" );
    const auto *greeting = static_cast<const char *>( library->query( "test.greeting", 1 ) );
    check( greeting != nullptr && std::string_view( greeting ) == "hello from a plugin library",
           "a later interface through query" );
    check( library->query( "test.greeting", 2 ) == nullptr, "a version it does not give" );
    // The play window's interface (squared.play 1): a struct of C functions.
    const auto *play = static_cast<const sq::plugin::Play *>(
        library->query( sq::plugin::play_interface, sq::plugin::play_version ) );
    check( play != nullptr && play->on_create != nullptr, "the play interface" );
    if( play != nullptr && play->on_create != nullptr ) {
        int calls = 0;
        play->on_create( &calls, nullptr, 0 );
        check( calls == 1, "the play interface's on_create runs in the library" );
    }
    check( library->query( sq::plugin::play_interface, sq::plugin::play_version + 1 ) == nullptr,
           "a play version it does not give" );
    // Which squared each side was built from (sq.version): this test says it
    // was built from squared 0000000 (build.lua stamps it so); the library
    // was stamped from this repository's own commit, so where the repository's
    // .git is here, the two differ and the load warns, naming both.
    {
        std::string warning;
        const auto with_warning = sq::plugin::load( HELLO_PLUGIN, nullptr, &warning );
        check( with_warning.has_value() && *with_warning == library,
               "loaded with a warning asked for" );
        std::error_code error;
        if( std::filesystem::exists( "../../../../../.git/HEAD", error ) ) {
            check( warning.starts_with( "the library was built from squared " ) &&
                       warning.find( "this app from squared 0000000" ) != std::string::npos,
                   "another squared: the warning names both" );
        } else {
            check( warning.empty(), "no repository: the library cannot tell, and nothing is said" );
        }
        std::printf( "loader: it said: %s\n", warning.empty() ? "(none)" : warning.c_str() );
    }
    // Loaded twice: the same object, as the library stays loaded.
    const auto again = sq::plugin::load( HELLO_PLUGIN );
    check( again.has_value() && *again == library, "loaded again: the same object" );
}

void refuses()
{
    const auto none = sq::plugin::load( "no/such/library.so" );
    check( !none.has_value() && none.error().code == PluginErrorCode::NotFound, "no file" );

    std::string detail;
    const auto text = sq::plugin::load( NOT_A_LIBRARY, &detail );
    check( !text.has_value() && text.error().code == PluginErrorCode::NotALibrary &&
               !detail.empty(),
           "not a library, with the loader's reason" );

    const auto no_entry = sq::plugin::load( NO_ENTRY_PLUGIN );
    check( !no_entry.has_value() && no_entry.error().code == PluginErrorCode::NoEntry, "no entry" );

    const auto other = sq::plugin::load( OTHER_INTERFACE_PLUGIN );
    check( !other.has_value() && other.error().code == PluginErrorCode::OtherInterface &&
               other.error().at == 2,
           "another interface version, which it names" );

    detail.clear();
    const auto threw = sq::plugin::load( THROWER_PLUGIN, &detail );
    check( !threw.has_value() && threw.error().code == PluginErrorCode::MakeFailed &&
               detail == "no tiles to draw",
           "a make() that threw, with its text" );
}

void safe_start()
{
    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / "sq-plugin-safe-start";
    std::filesystem::remove( file );
    const sq::plugin::SafeStart marker( file );
    check( marker.crashed().empty(), "no marker: no crash" );
    check( marker.loading( "sqtile" ), "the marker written" );
    // The next start, after a crash: the marker names the library.
    check( sq::plugin::SafeStart( file ).crashed() == "sqtile", "a crash names its library" );
    marker.started();
    check( marker.crashed().empty() && !std::filesystem::exists( file ),
           "cleared after a clean start" );
}

void switches()
{
    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / "sq-plugin-switches";
    std::filesystem::remove( file );
    sq::plugin::PluginSwitches none( file );
    check( !none.all_off() && !none.off( "plugin.maps" ) && none.ids().empty(), "none off" );
    check( none.turn_off( "plugin.maps" ) && none.turn_off( "plugin.maps" ) &&
               none.ids().size() == 1 && none.off( "plugin.maps" ) && !none.off( "plugin.x" ),
           "one off, once" );
    check( none.set_all_off( true ) && none.off( "plugin.x" ), "every one off" );
    const sq::plugin::PluginSwitches read( file );
    check( read.all_off() && read.ids().size() == 1 && read.ids()[0] == "plugin.maps",
           "kept for the next start" );
    check( none.set_all_off( false ) && !none.off( "plugin.x" ) && none.off( "plugin.maps" ),
           "back on, the one off by itself still off" );
    check( !none.turn_on( "plugin.x" ) && none.turn_on( "plugin.maps" ) &&
               !std::filesystem::exists( file ),
           "none off: no file" );
}

void streak()
{
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "sq-plugin-starts";
    std::filesystem::remove( file );
    check( sq::plugin::StartStreak( file ).failed() == 0, "a first start" );
    // That start never started cleanly; nor did the next.
    check( sq::plugin::StartStreak( file ).failed() == 1, "one unclean start before" );
    const sq::plugin::StartStreak third( file );
    check( third.failed() == 2, "two in a row" );
    third.started();
    check( sq::plugin::StartStreak( file ).failed() == 0, "a clean start ends the streak" );
    std::filesystem::remove( file );
}

} // namespace

int main()
{
    loads();
    refuses();
    safe_start();
    switches();
    streak();
    if( failures != 0 ) {
        std::fprintf( stderr, "loader_test: %d failure(s)\n", failures );
        return 1;
    }
    std::puts( "loader_test: ok" );
    return 0;
}
