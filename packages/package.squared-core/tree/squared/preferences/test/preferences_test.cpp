// sq.preferences against a real directory under $TMPDIR: made when missing,
// kept across opens, typed settings with their fallbacks, the app's own
// files, names that would leave the tree, and a cartridge of another kind.

#include <cassert>
#include <cstdio>
#include <cstdlib>

import std;
import sq.data;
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

    std::filesystem::remove_all( base );
    std::printf( "preferences: all assertions passed\n" );
    return 0;
}
