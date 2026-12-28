// sq.preferences against a real directory under $TMPDIR: made when missing,
// kept across opens, typed settings with their fallbacks, the app's own
// files, names that would leave the tree, and a cartridge of another kind.

#include <cassert>
#include <cstdio>
#include <cstdlib>

import std;
import sq.data;
import sq.drive;
import sq.files;
import sq.preferences;

using sq::files::FileType;
using sq::preferences::Preferences;
using sq::preferences::PreferencesErrorCode;

namespace
{

std::string text( const std::vector<std::byte> &bytes )
{
    return { reinterpret_cast<const char *>( bytes.data() ), bytes.size() };
}

std::span<const std::byte> bytes( std::string_view s )
{
    return std::as_bytes( std::span( s.data(), s.size() ) );
}

} // namespace

int main()
{
    const char *tmp = std::getenv( "TMPDIR" );
    const std::string base = std::string( tmp != nullptr ? tmp : "/tmp" ) +
                             "/sq-preferences-test-" + std::to_string( std::random_device{}() );
    std::filesystem::create_directories( base + "/local" );
    sq::files::PosixFileSystem fs{ sq::files::PosixFileSystemRoots{
        .internal_root = base + "/internal", .local_root = base + "/local", .external_root = {} } };

    // Made, empty, when it is not there: the manifest sqcart 3.0 reads.
    {
        auto p = Preferences::open( fs, "dev.squared.test" );
        assert( p.has_value() );
        assert( p->id() == "preferences.dev.squared.test" );
        assert( p->keys().empty() );
        const auto manifest = fs.read( FileType::Local, "preferences/SQ-INF/manifest.json" );
        assert( manifest.has_value() );
        const auto m = sq::data::parse_json( text( *manifest ) );
        assert( m.has_value() && *m->find( "kind" )->string_if() == "preferences" );
        assert( *m->find( "id" )->string_if() == "preferences.dev.squared.test" );
        assert( *m->find( "tree" )->string_if() == "tree/" );
        assert( fs.is_directory( FileType::Local, "preferences/tree" ) );

        // Typed settings, each written at once; the fallbacks when missing
        // or of another type.
        assert( p->get_integer( "ui.font.size", 14 ) == 14 );
        const std::uint64_t before = p->generation();
        assert( p->set( "ui.font.size", sq::data::JsonValue( std::int64_t{ 18 } ) ).has_value() );
        assert( p->set( "ui.zoom.pinch", sq::data::JsonValue( false ) ).has_value() );
        assert( p->set( "ui.skin", sq::data::JsonValue( "cyberpunk" ) ).has_value() );
        assert( p->set( "ui.zoom", sq::data::JsonValue( 1.25 ) ).has_value() );
        assert( p->generation() == before + 4 );
        // The same value again is no change: nothing written, the generation stays.
        assert( p->set( "ui.font.size", sq::data::JsonValue( std::int64_t{ 18 } ) ).has_value() );
        assert( p->set( "ui.skin", sq::data::JsonValue( "cyberpunk" ) ).has_value() );
        assert( p->set( "ui.zoom", sq::data::JsonValue( 1.25 ) ).has_value() );
        assert( p->generation() == before + 4 );
        // Another type of the same value is a change.
        assert( p->set( "ui.zoom.pinch", sq::data::JsonValue( "false" ) ).has_value() );
        assert( p->generation() == before + 5 );
        assert( p->set( "ui.zoom.pinch", sq::data::JsonValue( false ) ).has_value() );
        assert( p->generation() == before + 6 );
        assert( p->get_integer( "ui.font.size", 14 ) == 18 );
        assert( !p->get_bool( "ui.zoom.pinch", true ) );
        assert( p->get_text( "ui.skin", "default" ) == "cyberpunk" );
        assert( p->get_number( "ui.zoom", 1.0 ) == 1.25 );
        assert( p->get_number( "ui.font.size", 0.0 ) == 18.0 );    // a whole number as a number
        assert( p->get_integer( "ui.zoom", 0 ) == 1 );             // a real one rounded toward zero
        assert( p->get_text( "ui.font.size", "none" ) == "none" ); // another type: the fallback
        assert( p->set( "", sq::data::JsonValue( true ) ).error().code ==
                PreferencesErrorCode::InvalidKey );

        // The app's own files, any type, folders made; names kept in the tree.
        const std::array<std::byte, 4> font{ std::byte{ 0 }, std::byte{ 1 }, std::byte{ 0 },
                                             std::byte{ 0 } };
        assert( p->write( "fonts/Mine.ttf", font ).has_value() );
        assert( p->write( "theme.json", bytes( R"({"background": "#0b0719"})" ) ).has_value() );
        const auto read = p->read( "fonts/Mine.ttf" );
        assert( read.has_value() && read->size() == 4 && ( *read )[1] == std::byte{ 1 } );
        const auto top = p->list();
        assert( ( top == std::vector<std::string>{ "fonts", "settings.json", "theme.json" } ) );
        assert( ( p->list( "fonts" ) == std::vector<std::string>{ "Mine.ttf" } ) );
        for( const std::string_view bad :
             { "../escape", "/abs", "a/../b", "SQ-INF/manifest.json", "fonts//x", "", "a\\b" } ) {
            assert( p->path( bad ).empty() );
            assert( p->write( bad, font ).error().code == PreferencesErrorCode::InvalidName );
        }
        assert( p->path( "skins/mine/skin.json" ) == "preferences/tree/skins/mine/skin.json" );
        assert( p->remove( "theme.json" ).has_value() );
        assert( !p->read( "theme.json" ).has_value() );
    }

    // Kept: opened again, the settings and the files are there.
    {
        auto p = Preferences::open( fs, "dev.squared.test" );
        assert( p.has_value() );
        assert( p->get_integer( "ui.font.size", 14 ) == 18 );
        assert( ( p->keys() == std::vector<std::string>{ "ui.font.size", "ui.skin", "ui.zoom",
                                                         "ui.zoom.pinch" } ) );
        assert( p->reset( "ui.skin" ).has_value() );
        assert( p->get_text( "ui.skin", "default" ) == "default" );
        assert( p->reset( "not.there" ).has_value() ); // nothing to forget is no error
        assert( p->reset_all().has_value() );
        assert( p->keys().empty() );
        assert( p->read( "fonts/Mine.ttf" ).has_value() ); // reset_all keeps the files
    }
    {
        auto p = Preferences::open( fs, "dev.squared.test" );
        assert( p.has_value() && p->keys().empty() );
    }

    // Kept past its file system (start_settings keeps them for the process,
    // an activity's file system goes with the activity): another one given,
    // reads and writes go through it.
    {
        auto first = std::make_unique<sq::files::PosixFileSystem>(
            sq::files::PosixFileSystemRoots{ .internal_root = base + "/internal",
                                             .local_root = base + "/local",
                                             .external_root = {} } );
        auto p = Preferences::open( *first, "dev.squared.test" );
        assert( p.has_value() );
        first.reset(); // the old activity's, gone
        sq::files::PosixFileSystem second{ sq::files::PosixFileSystemRoots{
            .internal_root = base + "/internal",
            .local_root = base + "/local",
            .external_root = {} } };
        p->use_files( second );
        assert( p->set( "ui.zoom", sq::data::JsonValue( std::int64_t{ 120 } ) ).has_value() );
        assert( p->get_integer( "ui.zoom", 0 ) == 120 );
        assert( p->read( "fonts/Mine.ttf" ).has_value() );
        assert( ( p->list( "fonts" ) == std::vector<std::string>{ "Mine.ttf" } ) );
        assert( p->reset( "ui.zoom" ).has_value() );
    }

    // Another app's id, as an import keeps it: opened as it is.
    {
        assert( fs.make_directories( FileType::Local, "other/SQ-INF" ).has_value() );
        assert(
            fs.write_atomically(
                  FileType::Local, "other/SQ-INF/manifest.json",
                  bytes(
                      R"({"format":"squared-cartridge","format_version":3,"kind":"preferences",)"
                      R"("id":"preferences.dev.squared.sqterm","version":"1.0.0","tree":"tree/"})" ) )
                .has_value() );
        const auto other = Preferences::open( fs, "dev.squared.test", "other" );
        assert( other.has_value() && other->id() == "preferences.dev.squared.sqterm" &&
                other->keys().empty() );
    }

    // A cartridge of another kind, or settings that are not an object: refused.
    {
        assert( fs.make_directories( FileType::Local, "kit/SQ-INF" ).has_value() );
        assert(
            fs.write_atomically(
                  FileType::Local, "kit/SQ-INF/manifest.json",
                  bytes(
                      R"({"format":"squared-cartridge","format_version":3,"kind":"kit","id":"kit.x","version":"1.0.0"})" ) )
                .has_value() );
        const auto kit = Preferences::open( fs, "dev.squared.test", "kit" );
        assert( !kit.has_value() && kit.error().code == PreferencesErrorCode::NotPreferences );

        assert( fs.make_directories( FileType::Local, "broken/tree" ).has_value() );
        auto made = Preferences::open( fs, "dev.squared.test", "broken" );
        assert( made.has_value() );
        assert(
            fs.write_atomically( FileType::Local, "broken/tree/settings.json", bytes( "[1, 2]" ) )
                .has_value() );
        const auto broken = Preferences::open( fs, "dev.squared.test", "broken" );
        assert( !broken.has_value() &&
                broken.error().code == PreferencesErrorCode::InvalidSettings );
    }

    // Exported and imported back: one cartridge, settings and files.
    {
        const std::filesystem::path cartridge = base + "/shared/backup.sq";
        std::filesystem::create_directories( base + "/shared" );
        auto p = Preferences::open( fs, "dev.squared.test" );
        assert( p.has_value() );
        assert( p->set( "ui.skin", sq::data::JsonValue( "cyberpunk" ) ).has_value() );
        assert( p->set( "ui.zoom", sq::data::JsonValue( 1.5 ) ).has_value() );
        assert( p->write( "skins/mine.json", bytes( "{}" ) ).has_value() );
        assert( p->export_to( cartridge ).has_value() );
        assert( std::filesystem::is_regular_file( cartridge ) );
        assert( !std::filesystem::exists( base + "/shared/backup.sq.part" ) );
        // One there already: replaced, whole.
        assert( p->export_to( cartridge ).has_value() );

        // Changed after: replaced, the cartridge's settings and files come back.
        assert( p->set( "ui.skin", sq::data::JsonValue( "plain" ) ).has_value() );
        assert( p->set( "ui.font.size", sq::data::JsonValue( std::int64_t{ 20 } ) ).has_value() );
        assert( p->write( "later.txt", bytes( "later" ) ).has_value() );
        const std::uint64_t before = p->generation();
        assert( p->import_from( cartridge ).has_value() );
        assert( p->generation() > before );
        assert( p->get_text( "ui.skin", "" ) == "cyberpunk" );
        assert( p->get_number( "ui.zoom", 0.0 ) == 1.5 );
        assert( p->find( "ui.font.size" ) == nullptr );
        assert( text( *p->read( "skins/mine.json" ) ) == "{}" );
        assert( !p->read( "later.txt" ).has_value() );
        assert( !std::filesystem::exists( base + "/local/preferences.import" ) );
        assert( !std::filesystem::exists( base + "/local/preferences.old" ) );

        // Merged: its settings and files over these, the others kept.
        assert( p->set( "ui.skin", sq::data::JsonValue( "plain" ) ).has_value() );
        assert( p->set( "ui.font.size", sq::data::JsonValue( std::int64_t{ 20 } ) ).has_value() );
        assert( p->write( "later.txt", bytes( "later" ) ).has_value() );
        assert( p->import_from( cartridge, sq::preferences::ImportMode::merge ).has_value() );
        assert( p->get_text( "ui.skin", "" ) == "cyberpunk" );
        assert( p->get_integer( "ui.font.size", 0 ) == 20 );
        assert( p->read( "later.txt" ).has_value() && p->read( "skins/mine.json" ).has_value() );

        // As it reads when opened again.
        auto again = Preferences::open( fs, "dev.squared.test" );
        assert( again.has_value() && again->get_integer( "ui.font.size", 0 ) == 20 &&
                again->get_text( "ui.skin", "" ) == "cyberpunk" );

        // Another app's preferences, and what is no cartridge: refused, nothing changed.
        auto other = Preferences::open( fs, "dev.squared.other", "theirs" );
        assert( other.has_value() && other->export_to( base + "/shared/theirs.sq" ).has_value() );
        assert( p->import_from( base + "/shared/theirs.sq" ).error().code ==
                PreferencesErrorCode::AnotherApp );
        std::filesystem::path junk = base + "/shared/junk.sq";
        std::ofstream( junk ) << "not a cartridge";
        const auto refused = p->import_from( junk );
        assert( !refused.has_value() &&
                refused.error().code == PreferencesErrorCode::ExplodeFailed &&
                refused.error().system != 0 ); // sqcart's code kept
        assert( p->get_integer( "ui.font.size", 0 ) == 20 && p->read( "later.txt" ).has_value() );
        assert( !std::filesystem::exists( base + "/local/preferences.import" ) );
    }

    // A cartridge of a kind the app keeps (a look): its tree and manifest
    // under tree/<folder>/<id>/, again by the same id in place of the
    // first; another kind, or an id that cannot name a folder, refused.
    {
        auto p = Preferences::open( fs, "dev.squared.test" );
        assert( p.has_value() );
        const auto make = [&]( std::string_view kind, std::string_view id, std::string_view json,
                               std::string_view name ) {
            const std::filesystem::path folder = base + "/make/" + std::string( name );
            std::filesystem::remove_all( folder );
            std::filesystem::create_directories( folder / "SQ-INF" );
            std::filesystem::create_directories( folder / "tree" / "fonts" );
            std::ofstream( folder / "SQ-INF" / "manifest.json" ) << std::format(
                R"({{"format":"squared-cartridge","format_version":3,)"
                R"("kind":"{}","id":"{}","version":"0.1.0","tree":"tree/","title":"Mine"}})",
                kind, id );
            std::ofstream( folder / "tree" / "look.json" ) << json;
            std::ofstream( folder / "tree" / "fonts" / "a.ttf" ) << "font";
            const std::filesystem::path out = base + "/shared/" + std::string( name ) + ".sq";
            std::filesystem::create_directories( out.parent_path() );
            std::filesystem::remove( out );
            const auto packed = sq::drive::pack( folder, out );
            if( !packed.has_value() ) {
                std::fprintf( stderr, "pack: %s at %u\n",
                              std::string( packed.error().what() ).c_str(),
                              static_cast<unsigned>( packed.error().at ) );
            }
            assert( packed.has_value() );
            return out;
        };
        const std::uint64_t before = p->generation();
        const auto kept =
            p->keep_cartridge( make( "look", "look.mine", "{}", "mine" ), "look", "looks" );
        assert( kept.has_value() && *kept == "look.mine" && p->generation() > before );
        assert( text( *p->read( "looks/look.mine/look.json" ) ) == "{}" );
        assert( text( *p->read( "looks/look.mine/fonts/a.ttf" ) ) == "font" );
        const auto manifest =
            sq::data::parse_json( text( *p->read( "looks/look.mine/manifest.json" ) ) );
        assert( manifest.has_value() && *manifest->find( "kind" )->string_if() == "look" );
        assert( !std::filesystem::exists( base + "/local/preferences.keep" ) );

        // Again: the new one in its place.
        assert( p->keep_cartridge( make( "look", "look.mine", "{\"measures\":{}}", "mine2" ),
                                   "look", "looks" )
                    .has_value() );
        assert( text( *p->read( "looks/look.mine/look.json" ) ) == "{\"measures\":{}}" );
        assert( p->kept( "looks" ) == std::vector<std::string>{ "look.mine" } );

        const auto wrong =
            p->keep_cartridge( make( "plugin", "plug.one", "{}", "plug" ), "look", "looks" );
        assert( !wrong.has_value() && wrong.error().code == PreferencesErrorCode::WrongKind );
        const auto bad = p->keep_cartridge( make( "look", "../up", "{}", "bad" ), "look", "looks" );
        assert( !bad.has_value() && bad.error().code == PreferencesErrorCode::InvalidId );
        assert( !p->keep_cartridge( make( "look", "Look.Up", "{}", "upper" ), "look", "looks" )
                     .has_value() );
        assert(
            !p->keep_cartridge( make( "look", "x", "{}", "x" ), "look", "../out" ).has_value() );
        assert( p->kept( "looks" ) == std::vector<std::string>{ "look.mine" } );
        assert( !std::filesystem::exists( base + "/local/preferences.keep" ) );

        assert( p->forget_cartridge( "looks", "look.mine" ).has_value() );
        assert( p->kept( "looks" ).empty() && !p->read( "looks/look.mine/look.json" ).has_value() );
        assert( !p->forget_cartridge( "looks", ".." ).has_value() );
    }

    // Declared settings, read by their key alone: the default, range and
    // choices come from the declaration (docs/plans/settings-cards.md, Sprint 1).
    {
        using sq::preferences::Setting;
        using sq::preferences::SettingCard;
        auto p = Preferences::open( fs, "dev.squared.declared", "declared" );
        assert( p.has_value() );
        static constexpr std::array<std::string_view, 3> bells{ "off", "flash", "vibrate" };
        static constexpr std::array<std::string_view, 2> indent{ "indent", "spaces" };
        static constexpr std::array code{
            Setting::number( "code.tab_width", "Tab width", 1, 8, 1, 4 )
                .described( "Columns a tab takes" )
                .found_by( indent ),
            Setting::toggle( "code.wrap", "Wrap long lines", false ).in_advanced(),
            Setting::choice( "code.bell", "Bell", bells, "flash" ),
            Setting::text( "code.title", "Title", "sq" ).shown_when_on( "code.wrap" ),
            Setting::action( "Do it", nullptr ),
        };
        static_assert( code[0].describe == "Columns a tab takes" && code[0].keywords.size() == 2 );
        static_assert( code[1].advanced && code[3].shown_when == "code.wrap" );
        assert( p->declare( { .title = "Code", .entries = code } ) );
        assert( p->declared_count() == 4 ); // the action keeps no key
        assert( p->declared( "code.tab_width" ) == &code[0] );
        assert( p->declared( "code.nothing" ) == nullptr );

        // Nothing kept: the declared defaults.
        assert( p->get_number( "code.tab_width" ) == 4.0 );
        assert( !p->get_bool( "code.wrap" ) );
        assert( p->get_choice( "code.bell" ) == "flash" );
        assert( p->get_text( "code.title" ) == "sq" );
        // Kept: the value, held to the range, one of the choices.
        assert( p->set( "code.tab_width", sq::data::JsonValue( std::int64_t{ 99 } ) ).has_value() );
        assert( p->get_number( "code.tab_width" ) == 8.0 );
        assert( code[2].set_choice( *p, 2 ).has_value() &&
                p->get_choice( "code.bell" ) == "vibrate" );
        assert( code[1].set_bool( *p, true ).has_value() && p->get_bool( "code.wrap" ) );

        // The same declarations again change nothing; another setting on a
        // declared key, a key twice in one card, or a key not the card's, is
        // refused whole.
        assert( p->declare( { .title = "Code", .entries = code } ) && p->declared_count() == 4 );
        static constexpr std::array clash{ Setting::toggle( "other.on", "On" ),
                                           Setting::toggle( "code.wrap", "Wrap", true ) };
        assert( !p->declare( { .title = "Clash", .entries = clash } ) );
        assert( p->declared( "other.on" ) == nullptr );
        static constexpr std::array twice{ Setting::toggle( "twice.a", "A" ),
                                           Setting::toggle( "twice.a", "A again" ) };
        assert( !p->declare( { .title = "Twice", .entries = twice } ) );
        static constexpr std::array plugin_key{ Setting::toggle( "plugin.x.on", "On" ) };
        assert( !p->declare( { .title = "App", .entries = plugin_key } ) );
        assert( p->declare( { .title = "X", .entries = plugin_key, .plugin = "x" } ) );
        assert( p->get_bool( "plugin.x.on" ) == false );

        // Forgotten when what declared them goes; another card's stay.
        p->undeclare( { .title = "Code", .entries = code } );
        assert( p->declared( "code.tab_width" ) == nullptr &&
                p->declared( "plugin.x.on" ) != nullptr );

        // The app's preferences, for its code.
        assert( sq::preferences::current() == nullptr );
        sq::preferences::set_current( &*p );
        assert( sq::preferences::current() == &*p );
        sq::preferences::set_current( nullptr );
    }

    std::filesystem::remove_all( base );
    std::printf( "preferences: all assertions passed\n" );
    return 0;
}
