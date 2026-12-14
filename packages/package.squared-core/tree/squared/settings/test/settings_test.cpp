// sq::Settings without a window: the preferences squared's sections keep,
// applied to the Stage (the zoom's range, pinch to zoom); an app's sections;
// the view made from them; the one whose view the screen shows.

#include <stdio.h>

import sq.app;
import sq.data;
import sq.files;
import sq.graphics;
import sq.gui;
import sq.preferences;
import sq.settings;
import sq.stage;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "settings_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );          \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

sq::App the_app;

[[nodiscard]] bool same( sq::graphics::Color a, sq::graphics::Color b )
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

int acted = 0;
void act( void *context ) noexcept
{
    acted += *static_cast<int *>( context );
}

} // namespace

void squared_main( sq::App & /*app*/ )
{}

int main()
{
    const char *tmp = std::getenv( "TMPDIR" );
    const std::string base = std::string( tmp != nullptr ? tmp : "/tmp" ) + "/sq-settings-test-" +
                             std::to_string( std::random_device{}() );
    std::filesystem::create_directories( base + "/local" );
    sq::files::PosixFileSystem fs{ sq::files::PosixFileSystemRoots{
        .internal_root = base + "/internal", .local_root = base + "/local", .external_root = {} } };
    auto opened = sq::preferences::Preferences::open( fs, "dev.squared.test" );
    CHECK( opened.has_value() );
    sq::preferences::Preferences &preferences = *opened;
    sq::Stage &stage = the_app.stage;

    {
        sq::Settings settings( stage, preferences );
        CHECK( sq::Settings::current() == &settings );

        // Nothing kept: the dark look, squared's limits, pinch on.
        settings.apply();
        CHECK( settings.look().id == "look.dark" && stage.look().bevel == 0.0F );
        CHECK( stage.zoom_least() == sq::Stage::least_zoom &&
               stage.zoom_most() == sq::Stage::most_zoom );
        CHECK( stage.pinch_zooms() );

        // Kept: applied, as at a start.
        CHECK(
            preferences.set( sq::Settings::zoom_least, sq::data::JsonValue( std::int64_t{ 75 } ) )
                .has_value() );
        CHECK(
            preferences.set( sq::Settings::zoom_most, sq::data::JsonValue( std::int64_t{ 200 } ) )
                .has_value() );
        CHECK(
            preferences.set( sq::Settings::zoom_pinch, sq::data::JsonValue( false ) ).has_value() );
        settings.apply();
        CHECK( stage.zoom_least() == 75 && stage.zoom_most() == 200 && !stage.pinch_zooms() );

        // The look, kept by its id; sqIDE's older names still read; one
        // that names no look is the default, which an app may choose.
        CHECK( preferences.set( sq::Settings::look_key, sq::data::JsonValue( "look.motif-dark" ) )
                   .has_value() );
        settings.apply();
        CHECK( settings.look().title == "Motif dark" && stage.look().bevel > 0.0F &&
               same( stage.look().background, sq::gui::motif_dark_tokens().background ) );
        CHECK(
            preferences.set( sq::Settings::look_key, sq::data::JsonValue( "Motif" ) ).has_value() );
        CHECK( settings.look().id == "look.motif-light" );
        CHECK(
            preferences.set( sq::Settings::look_key, sq::data::JsonValue( "Dark" ) ).has_value() );
        CHECK( settings.look().id == "look.dark" );
        CHECK(
            preferences.set( sq::Settings::look_key, sq::data::JsonValue( "neon" ) ).has_value() );
        CHECK( settings.look().id == "look.dark" );
        CHECK( !settings.set_default_look( "look.neon" ) );
        CHECK( settings.set_default_look( "look.motif-light" ) );
        CHECK( settings.look().id == "look.motif-light" );
        settings.apply();
        CHECK( same( stage.look().background, sq::gui::motif_light_tokens().background ) );
        CHECK( settings.set_default_look( "look.dark" ) );
        settings.apply();
        CHECK( stage.look().bevel == 0.0F );

        // An app's sections, to the most.
        static constexpr std::array<std::string_view, 3> bells{ "off", "flash", "vibrate" };
        static int one = 1;
        static const std::array entries{
            sq::SettingEntry::choice( "terminal.bell", "Bell", bells, "flash" ),
            sq::SettingEntry::number( "terminal.scrollback", "Scrollback", 100, 100000, 100, 5000 ),
            sq::SettingEntry::text( "terminal.shell", "Shell", "zsh" ),
            sq::SettingEntry::toggle( "terminal.blink", "Blink" ),
            sq::SettingEntry::action( "Clear history", &act, &one ),
        };
        CHECK( entries[1].type == sq::SettingType::number && entries[1].most == 100000.0 );
        CHECK( entries[4].act == &act && entries[4].key.empty() );
        entries[4].act( entries[4].context );
        CHECK( acted == 1 );
        for( std::size_t i = 0; i < sq::Settings::max_sections; ++i ) {
            CHECK( settings.add( { "Terminal", entries } ) );
        }
        CHECK( !settings.add( { "One too many", entries } ) );
        CHECK( settings.sections().size() == sq::Settings::max_sections );

        // The view: made from all of it, a scroll of the sections.
        const std::unique_ptr<sq::gui::Widget> view = settings.make_view();
        CHECK( view != nullptr );
        CHECK( view->actor_interface( sq::gui::ScrollPane::actor_interface_id ) != nullptr );

        // Only what the app keeps: none of squared's, none of its own.
        sq::Settings bare( stage, preferences, sq::StandardSettings::none );
        CHECK( sq::Settings::current() == &bare );
        CHECK( bare.make_view() != nullptr );
        CHECK( preferences.set( sq::Settings::look_key, sq::data::JsonValue( "look.motif-dark" ) )
                   .has_value() );
        bare.apply(); // no Zoom or Look section: the Stage is left as it is
        CHECK( stage.zoom_least() == 75 && !stage.pinch_zooms() && stage.look().bevel == 0.0F );

        // Export and import: the preferences' own until the app sets its
        // own (null hides them); Export's name is the day's, the first not
        // in the folder.
        const auto never = []( void *, sq::preferences::Preferences &, std::string_view ) noexcept {
            return false;
        };
        bare.set_transfer( nullptr, nullptr );
        CHECK( bare.make_view() != nullptr );
        bare.set_transfer( never, never );
        CHECK( bare.make_view() != nullptr );
        const std::string name = bare.export_name( base );
        CHECK( name.starts_with( "dev.squared.test-preferences-2" ) && name.ends_with( ".sq" ) &&
               name.size() ==
                   std::string_view( "dev.squared.test-preferences-YYYY-MM-DD.sq" ).size() );
        std::ofstream( base + "/" + name ) << "x";
        CHECK( bare.export_name( base ) == name.substr( 0, name.size() - 3 ) + "-2.sq" );
        CHECK( bare.export_name( "" ) == name );
    }
    // Gone with the last one made.
    CHECK( sq::Settings::current() == nullptr );

    // Reset: squared's limits again.
    CHECK( preferences.reset_all().has_value() );
    {
        sq::Settings settings( stage, preferences,
                               sq::StandardSettings::zoom | sq::StandardSettings::input );
        settings.apply();
        CHECK( stage.zoom_least() == sq::Stage::least_zoom &&
               stage.zoom_most() == sq::Stage::most_zoom );
        CHECK( stage.pinch_zooms() );
    }

    // Sections from a file (the GUI editor's): each type, its defaults kept,
    // then added to a Settings after squared's own.
    {
        const auto file = sq::SettingsFile::parse( R"({"sections": [
            {"title": "Game", "entries": [
              {"type": "toggle", "key": "game.sound", "label": "Sound", "default": true},
              {"type": "number", "key": "game.speed", "label": "Speed",
               "least": 1, "most": 10, "step": 1, "default": 5},
              {"type": "choice", "key": "game.level", "label": "Level",
               "choices": ["easy", "hard"], "default": "hard"},
              {"type": "text", "key": "game.name", "label": "Your name"}]},
            {"title": "More", "entries": [
              {"type": "number", "key": "more.x", "label": "X", "least": 0, "most": 2,
               "default": 9},
              {"type": "choice", "key": "more.y", "label": "Y", "choices": ["a", "b"],
               "default": "z"}]}]})" );
        CHECK( file.has_value() );
        const auto sections = file->sections();
        CHECK( sections.size() == 2 && sections[0].title == "Game" );
        CHECK( sections[0].entries.size() == 4 );
        const sq::SettingEntry &sound = sections[0].entries[0];
        CHECK( sound.type == sq::SettingType::toggle && sound.key == "game.sound" &&
               sound.label == "Sound" && sound.fallback == 1.0 );
        const sq::SettingEntry &speed = sections[0].entries[1];
        CHECK( speed.type == sq::SettingType::number && speed.least == 1.0 && speed.most == 10.0 &&
               speed.step == 1.0 && speed.fallback == 5.0 );
        const sq::SettingEntry &level = sections[0].entries[2];
        CHECK( level.type == sq::SettingType::choice && level.choices.size() == 2 &&
               level.choices[1] == "hard" && level.text_fallback == "hard" );
        CHECK( sections[0].entries[3].type == sq::SettingType::text &&
               sections[0].entries[3].text_fallback.empty() );
        // A default out of range is kept in it; one not among the choices is the first.
        CHECK( sections[1].entries[0].fallback == 2.0 );
        CHECK( sections[1].entries[1].text_fallback == "a" );
        // A copy shares what the views point into.
        const sq::SettingsFile copy = *file;
        CHECK( copy.sections()[0].entries[0].key == "game.sound" );

        // A preview: the file's sections alone, and the app's Settings stays current.
        {
            sq::Settings app_settings( stage, preferences );
            sq::Settings preview( sq::Settings::preview, stage, preferences );
            CHECK( sq::Settings::current() == &app_settings );
            CHECK( preview.sections().empty() && preview.standard() == sq::StandardSettings::none );
            CHECK( file->add_to( preview ) && preview.sections().size() == 2 );
            CHECK( preview.make_view() != nullptr );
            CHECK( sq::Settings::current() == &app_settings );
        }

        sq::Settings settings( stage, preferences );
        const std::size_t before = settings.sections().size();
        CHECK( file->add_to( settings ) );
        CHECK( settings.sections().size() == before + 2 );
        CHECK( settings.sections()[before].entries[1].key == "game.speed" );
    }
    // Mistakes say where.
    {
        const auto nope = sq::SettingsFile::parse( "nope" );
        CHECK( !nope.has_value() && nope.error().code == sq::SettingsErrorCode::NotJson &&
               nope.error().system != 0 );
        const auto three = sq::SettingsFile::parse( R"({"sections": 3})" );
        CHECK( !three.has_value() && three.error().code == sq::SettingsErrorCode::NoSections );
        const auto bad = sq::SettingsFile::parse(
            R"({"sections": [{"title": "A", "entries": [
                {"type": "toggle", "key": "a.b", "label": "B"},
                {"type": "slider", "key": "a.c", "label": "C"}]}]})" );
        CHECK( !bad.has_value() && bad.error().code == sq::SettingsErrorCode::UnknownType );
        CHECK( sq::settings_place( bad.error() ).section == 1 &&
               sq::settings_place( bad.error() ).entry == 2 );
        const auto range = sq::SettingsFile::parse(
            R"({"sections": [{"entries": [{"type": "number", "key": "n", "least": 5, "most": 1}]}]})" );
        CHECK( !range.has_value() && range.error().code == sq::SettingsErrorCode::NumberRange );
        const auto keyless = sq::SettingsFile::parse(
            R"({"sections": [{"entries": [{"type": "toggle", "label": "K"}]}]})" );
        CHECK( !keyless.has_value() && keyless.error().code == sq::SettingsErrorCode::NoKey &&
               std::string_view( keyless.error().what() ).find( "key" ) != std::string_view::npos );
        const auto bare = sq::SettingsFile::parse( R"({"sections": [{}, {"title": "B"}]})" );
        CHECK( !bare.has_value() && bare.error().code == sq::SettingsErrorCode::NoEntries &&
               sq::settings_place( bare.error() ).section == 1 &&
               sq::settings_place( bare.error() ).entry == 0 );
        static_assert( sizeof( sq::SettingsError ) == 12 );
    }

    // start_settings: with no files (no window's runtime), no Settings.
    CHECK( sq::start_settings( stage, "dev.squared.test" ) == nullptr );

    std::filesystem::remove_all( base );
    std::puts( "settings_test: ok" );
    return 0;
}
