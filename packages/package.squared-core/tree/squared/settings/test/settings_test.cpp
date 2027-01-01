// sq::Settings without a window: the preferences squared's sections keep,
// applied to the Stage (the zoom's range, pinch to zoom); an app's sections;
// the view made from them; the one whose view the screen shows.

#include <stdio.h>

import sq.app;
import sq.data;
import sq.drive;
import sq.files;
import sq.graphics;
import sq.gui;
import sq.preferences;
import sq.settings;
import sq.stage;
import sq.tool;

import std;

/// What the App does to the Stage when an activity ends (App::shut_down).
struct sq::detail::StageProbe final
{
        static void clear( sq::Stage &stage ) noexcept { stage.clear(); }
};

namespace
{

/// Text is 8 by 16 a character: enough to lay the screen out.
class Measured final : public sq::gui::Painter
{
    public:
        [[nodiscard]] sq::gui::Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const sq::gui::Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const sq::gui::Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const sq::gui::Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view, float, float, sq::graphics::Color ) override {}
        void push_clip( const sq::gui::Rectangle & ) override {}
        void pop_clip() override {}
};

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

/// Every character 10 wide, every line 20 high: a layout with no window.
class Measuring final : public sq::gui::Painter
{
    public:
        [[nodiscard]] sq::gui::Size measure_text( std::string_view text ) override
        {
            return { static_cast<float>( text.size() ) * 10.0F, 20.0F };
        }
        void fill_rectangle( const sq::gui::Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const sq::gui::Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const sq::gui::Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view, float, float, sq::graphics::Color ) override {}
        void push_clip( const sq::gui::Rectangle & ) override {}
        void pop_clip() override {}
};

/// The first `W` in `actor`; null when none is.
template<typename W>
W *find_of( sq::gui::Actor &actor )
{
    if( auto *found = dynamic_cast<W *>( &actor ) ) {
        return found;
    }
    if( auto *group = dynamic_cast<sq::gui::Group *>( &actor ) ) {
        for( std::size_t i = 0; i < group->child_count(); ++i ) {
            if( W *found = find_of<W>( *group->child_at( i ) ) ) {
                return found;
            }
        }
    }
    return nullptr;
}

/// Where `actor` is in `root`'s units, its scroll counted.
[[nodiscard]] float y_in( const sq::gui::Actor &actor, const sq::gui::Actor &root )
{
    float y = 0.0F;
    for( const sq::gui::Actor *at = &actor; at != nullptr && at != &root; at = at->parent() ) {
        y += at->y();
    }
    return y;
}

/// The buttons' and labels' words, in the order they are laid out.
void words_of( const sq::gui::Actor &actor, std::vector<std::string> &out )
{
    if( const auto *button = dynamic_cast<const sq::gui::Button *>( &actor ) ) {
        out.push_back( button->text() );
    } else if( const auto *label = dynamic_cast<const sq::gui::Label *>( &actor ) ) {
        out.push_back( label->text() );
    } else if( const auto *card = dynamic_cast<const sq::gui::Card *>( &actor ) ) {
        // A card's title, without the dot it has while one of its settings is changed.
        std::string title = card->title();
        if( title.ends_with( "  \u2022" ) ) {
            title.resize( title.size() - std::string_view( "  \u2022" ).size() );
        }
        out.push_back( std::move( title ) );
    }
    if( const auto *group = dynamic_cast<const sq::gui::Group *>( &actor ) ) {
        for( std::size_t i = 0; i < group->child_count(); ++i ) {
            words_of( *group->child_at( i ), out );
        }
    }
}

/// The first button (a check box too) whose words are `text`; null when none is.
sq::gui::Button *button_of( sq::gui::Actor &actor, std::string_view text )
{
    if( auto *button = dynamic_cast<sq::gui::Button *>( &actor ) ) {
        if( button->text() == text ) {
            return button;
        }
    }
    if( auto *group = dynamic_cast<sq::gui::Group *>( &actor ) ) {
        for( std::size_t i = 0; i < group->child_count(); ++i ) {
            if( sq::gui::Button *found = button_of( *group->child_at( i ), text ) ) {
                return found;
            }
        }
    }
    return nullptr;
}

/// The first text field; null when none is.
sq::gui::TextField *field_of( sq::gui::Actor &actor )
{
    if( auto *field = dynamic_cast<sq::gui::TextField *>( &actor ) ) {
        return field;
    }
    if( auto *group = dynamic_cast<sq::gui::Group *>( &actor ) ) {
        for( std::size_t i = 0; i < group->child_count(); ++i ) {
            if( sq::gui::TextField *found = field_of( *group->child_at( i ) ) ) {
                return found;
            }
        }
    }
    return nullptr;
}

/// The first card whose title starts with `title`; null when none does.
sq::gui::Card *card_of( sq::gui::Actor &actor, std::string_view title )
{
    if( auto *card = dynamic_cast<sq::gui::Card *>( &actor ) ) {
        if( card->title().starts_with( title ) ) {
            return card;
        }
    }
    if( auto *group = dynamic_cast<sq::gui::Group *>( &actor ) ) {
        for( std::size_t i = 0; i < group->child_count(); ++i ) {
            if( sq::gui::Card *found = card_of( *group->child_at( i ), title ) ) {
                return found;
            }
        }
    }
    return nullptr;
}

/// Where `word` is first in `words`; its size when it is not there.
std::size_t place_of( const std::vector<std::string> &words, std::string_view word )
{
    return static_cast<std::size_t>( std::ranges::find( words, word ) - words.begin() );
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
        // squared's own sections' settings are declared too: read by key.
        CHECK( preferences.get_bool( "ui.zoom.pinch" ) &&
               !preferences.get_bool( "ui.motion.reduce" ) );
        CHECK( preferences.get_number( "ui.zoom.least" ) == sq::Stage::least_zoom );

        // Its screen's node is on the Stage (another maker of the name is
        // refused), and still after the App cleared the Stage at a quit;
        // registering it again changes nothing.
        constexpr auto other = []( sq::Stage & ) -> std::unique_ptr<sq::gui::Widget> {
            return nullptr;
        };
        CHECK( !stage.custom( "settings_view", +other ) );
        sq::detail::StageProbe::clear( stage );
        CHECK( !stage.custom( "settings_view", +other ) );
        settings.register_view();
        CHECK( !stage.custom( "settings_view", +other ) );

        // Nothing kept: the look every app starts in, which the Stage has
        // before any Settings too; squared's limits, pinch on.
        CHECK( same( stage.look().background, sq::gui::default_look().tokens().background ) );
        settings.apply();
        CHECK( sq::gui::default_look().id == "look.motif-light" );
        CHECK( settings.look().id == "look.motif-light" && stage.look().bevel > 0.0F &&
               same( stage.look().background, sq::gui::motif_light_tokens().background ) );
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

        // Reduce motion: off at first, the Stage's once kept.
        CHECK( !stage.reduces_motion() );
        CHECK( preferences.set( sq::Settings::reduce_motion_key, sq::data::JsonValue( true ) )
                   .has_value() );
        settings.apply();
        CHECK( stage.reduces_motion() );
        CHECK( preferences.set( sq::Settings::reduce_motion_key, sq::data::JsonValue( false ) )
                   .has_value() );
        settings.apply();
        CHECK( !stage.reduces_motion() );

        // The look, kept by its id; sqIDE's older names still read; one
        // that names no look is the default, which only a game has its own of.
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
        CHECK( settings.look().id == "look.motif-light" );
        CHECK( !settings.set_game_look( "look.neon" ) );
        CHECK( settings.set_game_look( "look.bunker" ) );
        CHECK( settings.look().id == "look.bunker" );
        settings.apply();
        CHECK( same( stage.look().accent, sq::gui::bunker_tokens().accent ) );
        // What the person picked stays picked, whatever the app starts in.
        CHECK( preferences.set( sq::Settings::look_key, sq::data::JsonValue( "look.motif-dark" ) )
                   .has_value() );
        settings.apply();
        CHECK( settings.look().id == "look.motif-dark" &&
               same( stage.look().background, sq::gui::motif_dark_tokens().background ) );
        CHECK( preferences.reset( sq::Settings::look_key ).has_value() );
        settings.apply();
        CHECK( settings.look().id == "look.bunker" && stage.look().bevel == 0.0F );

        // Applied again with nothing changed: nothing done, so an app may
        // call it at every frame. A change to the preferences, or a new
        // default look, is applied.
        stage.set_zoom_range( 60, 120 );
        settings.apply();
        CHECK( stage.zoom_least() == 60 && stage.zoom_most() == 120 );
        CHECK(
            preferences.set( sq::Settings::zoom_most, sq::data::JsonValue( std::int64_t{ 210 } ) )
                .has_value() );
        settings.apply();
        CHECK( stage.zoom_least() == 75 && stage.zoom_most() == 210 );
        stage.set_zoom_range( 60, 120 );
        CHECK( settings.set_game_look( "look.bunker" ) ); // the same one: still nothing to do
        settings.apply();
        CHECK( stage.zoom_most() == 120 );
        CHECK( settings.set_game_look( "look.motif-light" ) );
        settings.apply();
        CHECK( stage.zoom_most() == 210 && stage.look().bevel > 0.0F );

        // A look cartridge imported: kept, offered after the built-in three,
        // chosen and applied; its tokens over the dark look's. One whose
        // look.json does not read is refused; a built-in look's id chooses
        // the built-in one.
        const auto look_cartridge = [&]( std::string_view id, std::string_view look_json ) {
            const std::filesystem::path folder = base + "/make/" + std::string( id );
            std::filesystem::remove_all( folder );
            std::filesystem::create_directories( folder / "SQ-INF" );
            std::filesystem::create_directories( folder / "tree" );
            std::ofstream( folder / "SQ-INF" / "manifest.json" ) << std::format(
                R"({{"format":"squared-cartridge","format_version":3,"kind":"look",)"
                R"("id":"{}","version":"0.1.0","tree":"tree/","title":"Neon",)"
                R"("consumers":{{"squared":{{"look":"neon.json"}}}}}})",
                id );
            std::ofstream( folder / "tree" / "neon.json" ) << look_json;
            const std::filesystem::path out = base + "/shared/" + std::string( id ) + ".sq";
            std::filesystem::create_directories( out.parent_path() );
            std::filesystem::remove( out );
            CHECK( sq::drive::pack( folder, out ).has_value() );
            return out;
        };
        const auto neon = settings.import_look( look_cartridge(
            "look.neon", R"({"colors":{"background":"#ff00ff"},"measures":{"bevel":3}})" ) );
        CHECK( neon.has_value() && *neon == "look.neon" );
        CHECK( settings.look().id == "look.neon" && settings.look().title == "Neon" );
        CHECK( stage.look().bevel == 3.0F && stage.look().background.red == 1.0F &&
               stage.look().background.green == 0.0F &&
               same( stage.look().text, sq::gui::Tokens{}.text ) );
        const std::vector<sq::LookName> offered = settings.looks();
        CHECK( offered.size() == 5 && offered[0].id == "look.motif-light" &&
               offered[3].id == "look.bunker" && offered[4].id == "look.neon" &&
               offered[4].title == "Neon" );
        const auto broken = settings.import_look( look_cartridge( "look.broken", "not json" ) );
        CHECK( !broken.has_value() && settings.look().id == "look.neon" &&
               settings.looks().size() == 5 );
        CHECK( settings.import_look( look_cartridge( "look.motif-dark", "{}" ) ).has_value() );
        CHECK( settings.look().id == "look.motif-dark" && settings.looks().size() == 5 &&
               same( stage.look().background, sq::gui::motif_dark_tokens().background ) );
        // Chosen again from the box's list; gone from the preferences, the default.
        CHECK( preferences.set( sq::Settings::look_key, sq::data::JsonValue( "look.neon" ) )
                   .has_value() );
        settings.apply();
        CHECK( stage.look().bevel == 3.0F );
        CHECK(
            preferences.forget_cartridge( sq::Settings::looks_folder, "look.neon" ).has_value() );
        settings.apply();
        CHECK( settings.look().id == "look.motif-light" && stage.look().bevel == 2.0F );

        // A plugin cartridge imported: kept, listed with its program, told
        // to the app; forgotten with its settings. One that names no
        // program, a path for one, or only other apps, is refused and not
        // kept.
        const auto plugin_cartridge = [&]( std::string_view id, std::string_view plugin ) {
            const std::filesystem::path folder = base + "/make/" + std::string( id );
            std::filesystem::remove_all( folder );
            std::filesystem::create_directories( folder / "SQ-INF" );
            std::filesystem::create_directories( folder / "tree" );
            std::ofstream( folder / "SQ-INF" / "manifest.json" ) << std::format(
                R"({{"format":"squared-cartridge","format_version":3,"kind":"plugin",)"
                R"("id":"{}","version":"0.1.0","tree":"tree/","title":"Game",)"
                R"("consumers":{{"squared":{{"plugin":{}}}}}}})",
                id, plugin );
            std::ofstream( folder / "tree" / "tiles.json" ) << "{}";
            const std::filesystem::path out = base + "/shared/" + std::string( id ) + ".sq";
            std::filesystem::create_directories( out.parent_path() );
            std::filesystem::remove( out );
            CHECK( sq::drive::pack( folder, out ).has_value() );
            return out;
        };
        static int told = 0;
        settings.set_plugins_changed( []() { ++told; } );
        CHECK( settings.plugins().empty() );
        const auto game =
            settings.import_plugin( plugin_cartridge( "plugin.game", R"({"program":"sqgame"})" ) );
        CHECK( game.has_value() && *game == "plugin.game" && told == 1 );
        std::vector<sq::PluginName> plugins = settings.plugins();
        CHECK( plugins.size() == 1 && plugins[0].id == "plugin.game" &&
               plugins[0].title == "Game" && plugins[0].program == "sqgame" );
        CHECK( preferences.read( "plugins/plugin.game/tiles.json" ).has_value() );
        // One that declares nothing: what its program described kept for it,
        // so the app need not ask again.
        CHECK( plugins[0].declares.is_null() );
        auto described = sq::data::parse_json( R"({"command":[{"id":"map.open"}]})" );
        CHECK( described.has_value() &&
               settings.keep_described( "plugin.game", *described ).has_value() );
        plugins = settings.plugins();
        CHECK( plugins.size() == 1 && plugins[0].declares.find( "command" ) != nullptr );
        CHECK( !settings.keep_described( "plugin.none", *described ).has_value() );
        // One that declares: its manifest's, and nothing kept over it.
        CHECK(
            settings
                .import_plugin( plugin_cartridge(
                    "plugin.mine",
                    R"({"program":"mine","apps":["dev.squared.test"],"versions":">=0.2 <0.3","library":"sqtile",)"
                    R"("play":"sqgame-play"},)"
                    R"("declares":{"setting":[{"id":"speed","type":"integer","default":3,"most":10},)"
                    R"({"id":"odd","type":"colour"}]})" ) )
                .has_value() &&
            settings.plugins().size() == 2 && told == 2 );
        CHECK( settings.keep_described( "plugin.mine", *described ).has_value() );
        plugins = settings.plugins();
        CHECK( plugins.size() == 2 && plugins[1].id == "plugin.mine" &&
               plugins[1].declares.find( "setting" ) != nullptr &&
               plugins[1].declares.find( "command" ) == nullptr );
        // The program versions it was made for, and none named: any.
        CHECK( plugins[1].versions == ">=0.2 <0.3" && plugins[0].versions.empty() );
        // The library it loads, by package; none named: none.
        CHECK( plugins[1].library == "sqtile" && plugins[0].library.empty() );
        // The game library it runs in the play window, by package; none named: none.
        CHECK( plugins[1].play == "sqgame-play" && plugins[0].play.empty() );
        // Its declared settings as entries, under plugin.<id>.: one of a
        // type the screen does not draw left out.
        const std::vector<const sq::SettingEntry *> declared =
            settings.declared_settings( plugins[1] );
        CHECK( declared.size() == 1 && declared[0]->key == "plugin.plugin.mine.speed" &&
               declared[0]->type == sq::SettingType::number && declared[0]->most == 10.0 &&
               declared[0]->get_number( &preferences ) == 3.0 );
        CHECK( settings.declared_settings( plugins[0] ).empty() );
        const auto elsewhere = settings.import_plugin(
            plugin_cartridge( "plugin.other", R"({"program":"other","apps":["dev.other"]})" ) );
        CHECK( !elsewhere.has_value() &&
               elsewhere.error().code == sq::preferences::PreferencesErrorCode::WrongKind );
        const auto pathed =
            settings.import_plugin( plugin_cartridge( "plugin.path", R"({"program":"bin/run"})" ) );
        CHECK( !pathed.has_value() && settings.plugins().size() == 2 && told == 2 );
        CHECK( preferences.kept( sq::Settings::plugins_folder ).size() == 2 );
        const auto look_not_plugin = settings.import_plugin( look_cartridge( "look.again", "{}" ) );
        CHECK( !look_not_plugin.has_value() &&
               look_not_plugin.error().code == sq::preferences::PreferencesErrorCode::WrongKind );
        CHECK(
            preferences.set( "plugin.plugin.game.speed", sq::data::JsonValue( 3.0 ) ).has_value() );
        // Remove leaves nothing: its data folder goes too, and the app is
        // told what it declared and which library to remove.
        const std::string data = settings.plugin_data( "plugin.game" );
        CHECK( data == preferences.path( "plugin-data/plugin.game" ) );
        CHECK( settings.plugin_data( "Bad Id" ).empty() );
        const std::array<std::byte, 2> saved{ std::byte{ 'o' }, std::byte{ 'k' } };
        CHECK( preferences.write( "plugin-data/plugin.game/save.json", saved ).has_value() );
        static std::vector<sq::RemovedPlugin> removed;
        settings.set_plugin_removed(
            []( const sq::RemovedPlugin &one ) { removed.push_back( one ); } );
        CHECK( settings.forget_plugin( "plugin.game" ) && told == 3 );
        CHECK( preferences.find( "plugin.plugin.game.speed" ) == nullptr );
        CHECK( !preferences.read( "plugin-data/plugin.game/save.json" ).has_value() );
        CHECK( removed.size() == 1 && removed[0].id == "plugin.game" &&
               removed[0].title == "Game" && removed[0].library.empty() &&
               removed[0].declares.find( "command" ) != nullptr );
        plugins = settings.plugins();
        CHECK( plugins.size() == 1 && plugins[0].id == "plugin.mine" );
        CHECK( !settings.forget_plugin( "plugin.none" ) && told == 3 && removed.size() == 1 );
        CHECK( settings.forget_plugin( "plugin.mine" ) && settings.plugins().empty() );
        CHECK( removed.size() == 2 && removed[1].library == "sqtile" );

        // The file kinds a removed plugin declared name it, until it, or
        // another that makes them, is kept again; a library two plugins load
        // is not offered for removal while one stays.
        const auto maps = [&]( std::string_view id ) {
            return plugin_cartridge(
                id, R"({"program":"maps","library":"sqtile"},)"
                    R"("declares":{"file":[{"id":"map","extension":".SQMap","title":"Map"}]})" );
        };
        CHECK( settings.import_plugin( maps( "plugin.maps" ) ).has_value() );
        CHECK( settings.import_plugin( maps( "plugin.maps2" ) ).has_value() );
        CHECK( !settings.removed_kind( "sqmap" ).has_value() );
        CHECK( settings.forget_plugin( "plugin.maps" ) && removed.back().library.empty() );
        CHECK( !settings.removed_kind( "sqmap" ).has_value() ); // plugin.maps2 makes it
        CHECK( settings.forget_plugin( "plugin.maps2" ) && removed.back().library == "sqtile" );
        const std::optional<sq::FileKindOwner> owner = settings.removed_kind( ".SQMAP" );
        CHECK( owner.has_value() && owner->id == "plugin.maps2" && owner->title == "Game" );
        CHECK( !settings.removed_kind( "txt" ).has_value() && !settings.removed_kind( "" ) );
        CHECK( settings.import_plugin( maps( "plugin.maps2" ) ).has_value() );
        CHECK( !settings.removed_kind( "sqmap" ).has_value() );
        CHECK( settings.forget_plugin( "plugin.maps2" ) );
        settings.set_plugin_removed( nullptr );
        settings.set_plugins_changed( nullptr );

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

        // The view: made from all of it, the search bar pinned over a scroll
        // of the sections.
        const std::unique_ptr<sq::gui::Widget> view = settings.make_view();
        CHECK( view != nullptr && view->child_count() == 1 );
        {
            const auto *screen = dynamic_cast<const sq::gui::Group *>( view->child_at( 0 ) );
            CHECK( screen != nullptr && screen->child_count() == 2 );
            CHECK( screen->child_at( 0 )->actor_interface(
                       sq::gui::SearchBar::actor_interface_id ) != nullptr );
            CHECK( screen->child_at( 1 )->actor_interface(
                       sq::gui::ScrollPane::actor_interface_id ) != nullptr );
        }

        // The place it was opened from's buttons first, under Back; the app's
        // sections before squared's.
        {
            std::vector<std::string> words;
            words_of( *view, words );
            // The app's cards first, as every app's are now.
            CHECK( place_of( words, "Terminal" ) < place_of( words, "Look" ) );
            static int two = 2;
            static const std::array quit{
                sq::SettingEntry::action( "Quit to title", &act, &two ),
                sq::SettingEntry::toggle( "terminal.no", "Not an action" ),
            };
            settings.set_actions( quit );
            CHECK( settings.actions().size() == 2 );
            const std::unique_ptr<sq::gui::Widget> first = settings.make_view();
            words.clear();
            words_of( *first, words );
            // Back, the search bar's clear and its quiet line, then the place's buttons.
            CHECK( words.size() > 4 && words[0] == "Back" && words[1] == "\u2715" &&
                   words[3] == "Quit to title" );
            CHECK( place_of( words, "Not an action" ) == words.size() );
            CHECK( place_of( words, "Terminal" ) < place_of( words, "Look" ) );
            settings.set_actions( {} );
            const std::unique_ptr<sq::gui::Widget> again = settings.make_view();
            words.clear();
            words_of( *again, words );
            CHECK( place_of( words, "Quit to title" ) == words.size() );
            CHECK( place_of( words, "Terminal" ) < place_of( words, "Look" ) );
        }

        // Every app has squared's cards, the same ones in the same order
        // after its own, whatever it adds: none to leave out, to order or to
        // change. Plugins is there only where plugins run (2027-01-01:
        // sqterm had no Look card, and the player one nothing read).
        {
            static constexpr std::array own{ sq::SettingEntry::toggle( "own.a", "A" ) };
            using Ids = std::vector<std::string>;
            sq::Settings plain( stage, preferences );
            CHECK( ( plain.card_ids() == Ids{ "look", "zoom", "preferences" } ) );
            CHECK( plain.add( { .title = "Own", .entries = own } ) );
            CHECK( ( plain.card_ids() == Ids{ "own", "look", "zoom", "preferences" } ) );
            plain.set_plugins_changed( [] {} );
            CHECK( ( plain.card_ids() == Ids{ "own", "look", "zoom", "plugins", "preferences" } ) );
            // A preview shows another app's own cards alone.
            sq::Settings other( sq::Settings::preview, stage, preferences );
            CHECK( other.card_ids().empty() );
        }

        // One more, for what follows.
        sq::Settings bare( stage, preferences );
        CHECK( sq::Settings::current() == &bare );
        CHECK( bare.make_view() != nullptr );

        // Export and import: the preferences' own until the app sets its
        // own (null hides them); Export's name is the day's, the first not
        // in the folder.
        const auto never = []( sq::preferences::Preferences &, std::string_view ) noexcept {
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
        sq::Settings settings( stage, preferences );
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
            CHECK( preview.sections().empty() && preview.card_ids().empty() );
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
        const auto twice = sq::SettingsFile::parse(
            R"({"sections": [{"entries": [{"type": "toggle", "key": "a.b"}]},
                             {"entries": [{"type": "text", "key": "c"}, {"type": "toggle", "key": "a.b"}]}]})" );
        CHECK( !twice.has_value() && twice.error().code == sq::SettingsErrorCode::DuplicateKey &&
               sq::settings_place( twice.error() ).section == 2 &&
               sq::settings_place( twice.error() ).entry == 2 );
    }

    // A setting's value, read and kept through its entry: one default, one
    // range, one list of choices, for the screen and the app alike.
    {
        constexpr auto vim = sq::SettingEntry::toggle( "t.vim", "Vim", true );
        constexpr auto width = sq::SettingEntry::number( "t.width", "Width", 1.0, 8.0, 1.0, 4.0 );
        constexpr auto scale = sq::SettingEntry::number( "t.scale", "Scale", 0.5, 2.0, 0.1, 1.0 );
        static constexpr std::array<std::string_view, 3> bells{ "off", "flash", "vibrate" };
        constexpr auto bell = sq::SettingEntry::choice( "t.bell", "Bell", bells, "flash" );
        constexpr auto title = sq::SettingEntry::text( "t.title", "Title", "sq" );

        // No preferences (they did not open): every default.
        CHECK( vim.get_bool( nullptr ) && width.get_number( nullptr ) == 4.0 &&
               bell.get_choice( nullptr ) == "flash" && title.get_text( nullptr ) == "sq" );

        // Nothing kept: the defaults.
        CHECK( vim.get_bool( &preferences ) && width.get_number( &preferences ) == 4.0 &&
               bell.get_choice( &preferences ) == "flash" &&
               title.get_text( &preferences ) == "sq" );

        // Kept and read back; a whole step keeps a whole number.
        CHECK( vim.set_bool( preferences, false ).has_value() && !vim.get_bool( &preferences ) );
        CHECK( width.set_number( preferences, 6.4 ).has_value() &&
               width.get_number( &preferences ) == 6.0 &&
               preferences.find( "t.width" )->signed_integer_if() != nullptr );
        CHECK( scale.set_number( preferences, 1.25 ).has_value() &&
               scale.get_number( &preferences ) == 1.25 );
        CHECK( bell.set_choice( preferences, 2 ).has_value() &&
               bell.get_choice( &preferences ) == "vibrate" &&
               bell.get_choice( &preferences ).data() == bells[2].data() ); // a view, not a copy
        CHECK( title.set_text( preferences, "mine" ).has_value() &&
               title.get_text( &preferences ) == "mine" );

        // Held to the range, as written and as read.
        CHECK( width.set_number( preferences, 99.0 ).has_value() &&
               width.get_number( &preferences ) == 8.0 );
        CHECK(
            preferences.set( "t.width", sq::data::JsonValue( std::int64_t{ -3 } ) ).has_value() &&
            width.get_number( &preferences ) == 1.0 );
        CHECK( width.set_number( preferences, std::nan( "" ) ).has_value() &&
               width.get_number( &preferences ) == 4.0 );

        // A kept choice that is none of the choices reads as the default.
        CHECK(
            preferences.set( "t.bell", sq::data::JsonValue( std::string( "loud" ) ) ).has_value() &&
            bell.get_choice( &preferences ) == "flash" );
        // A kept value of another type reads as the default.
        CHECK(
            preferences.set( "t.vim", sq::data::JsonValue( std::string( "yes" ) ) ).has_value() &&
            vim.get_bool( &preferences ) );

        // The default is never kept: the key goes, so settings.json holds
        // only what the person changed.
        CHECK( vim.set_bool( preferences, true ).has_value() &&
               preferences.find( "t.vim" ) == nullptr );
        CHECK( width.set_number( preferences, 4.2 ).has_value() &&
               preferences.find( "t.width" ) == nullptr );
        CHECK( bell.set_choice( preferences, 1 ).has_value() &&
               preferences.find( "t.bell" ) == nullptr );
        CHECK( bell.set_choice( preferences, 9 ).has_value() &&
               preferences.find( "t.bell" ) == nullptr );
        CHECK( title.set_text( preferences, "sq" ).has_value() &&
               preferences.find( "t.title" ) == nullptr );
        CHECK( scale.set_number( preferences, 1.0 ).has_value() &&
               preferences.find( "t.scale" ) == nullptr );

        // Settings::find: an app's entry by its key, in code or from a file.
        static constexpr std::array entries{ vim, width };
        sq::Settings mine( sq::Settings::preview, stage, preferences );
        CHECK( mine.add( { .title = "T", .entries = entries } ) );
        const auto file = sq::SettingsFile::parse(
            R"({"sections": [{"title": "G", "entries": [
                {"type": "number", "key": "g.speed", "least": 1, "most": 10, "default": 5}]}]})" );
        CHECK( file.has_value() && file->add_to( mine ) );
        CHECK( mine.find( "t.width" ) == &entries[1] );
        CHECK( mine.find( "g.speed" ) != nullptr &&
               mine.find( "g.speed" )->get_number( &preferences ) == 5.0 );
        CHECK( mine.find( "nope" ) == nullptr );

        // Declared as they are added, so code reads them by key alone.
        CHECK( preferences.get_number( "g.speed" ) == 5.0 );
        CHECK( preferences.declared( "t.width" ) == &entries[1] );
        // A second declaration of a key is refused, the section left out.
        static constexpr std::array again{ sq::SettingEntry::toggle( "t.width", "Width" ) };
        CHECK( !mine.add( { .title = "Again", .entries = again } ) );
        CHECK( mine.sections().size() == 2 );

        // A file's cards: "cards" (or "sections"), each with its id and icon,
        // each entry with its line, its search words, its fold and its switch.
        const auto cards = sq::SettingsFile::parse(
            R"({"cards": [{"id": "look", "title": "Look", "icon": "eye", "entries": [
                {"type": "toggle", "key": "l.dim", "label": "Dim", "describe": "Darker at night",
                 "keywords": ["night", "dark"], "advanced": true, "shown_when": "l.on"}]}]})" );
        CHECK( cards.has_value() && cards->sections().size() == 1 );
        const sq::SettingCard &card = cards->sections()[0];
        CHECK( card.id == "look" && card.icon == "eye" );
        const sq::SettingEntry &dim = card.entries[0];
        CHECK( dim.describe == "Darker at night" && dim.keywords.size() == 2 &&
               dim.keywords[1] == "dark" && dim.advanced && dim.shown_when == "l.on" );
        CHECK( file->sections()[0].id.empty() && file->sections()[0].entries[0].describe.empty() );
    }
    // The Settings went, and with it what it declared.
    CHECK( preferences.declared( "t.width" ) == nullptr );

    // A plugin's section: its keys under plugin.<id>., no other section's
    // there; reset alone. The app's version: its step from an older one.
    {
        CHECK( preferences.reset_all().has_value() );
        static constexpr std::array game{
            sq::SettingEntry::number( "plugin.sqgame.speed", "Speed", 1, 10, 1, 5 ),
            sq::SettingEntry::toggle( "plugin.sqgame.sound", "Sound", true ),
        };
        static constexpr std::array stray{ sq::SettingEntry::toggle( "plugin.sqgame.x", "X" ) };
        static constexpr std::array app{ sq::SettingEntry::toggle( "app.dark", "Dark" ) };
        constexpr sq::SettingSection game_section{ .title = "Game",
                                                   .entries = game,
                                                   .plugin = "sqgame" };
        static_assert( game_section.owns( "plugin.sqgame.speed" ) &&
                       !game_section.owns( "plugin.sqgamex.speed" ) &&
                       !game_section.owns( "plugin.sqgame." ) && !game_section.owns( "app.x" ) );
        static_assert( !sq::SettingSection{ .title = {}, .entries = {}, .plugin = "Bad Id" }.owns(
            "plugin.Bad Id.x" ) );
        sq::Settings mine( sq::Settings::preview, stage, preferences );
        CHECK( mine.add( game_section ) );
        CHECK( !mine.add( { .title = "Stray", .entries = stray } ) ); // the plugin's key
        CHECK( !mine.add( { .title = "Other", .entries = app, .plugin = "other" } ) );
        CHECK( mine.add( { .title = "App", .entries = app } ) );
        CHECK( mine.sections().size() == 2 );
        CHECK( game[0].set_number( preferences, 8.0 ).has_value() &&
               game[1].set_bool( preferences, false ).has_value() &&
               app[0].set_bool( preferences, true ).has_value() );
        CHECK( mine.reset_plugin( "sqgame" ) );
        CHECK( game[0].get_number( &preferences ) == 5.0 && game[1].get_bool( &preferences ) &&
               app[0].get_bool( &preferences ) );
        CHECK( mine.make_view() != nullptr );

        const auto file = sq::SettingsFile::parse(
            R"({"sections": [{"title": "Game", "plugin": "sqgame", "entries": [
                {"type": "toggle", "key": "plugin.sqgame.music"}]}]})" );
        CHECK( file.has_value() && file->sections().front().plugin == "sqgame" );
        const auto taken = sq::SettingsFile::parse(
            R"({"sections": [{"title": "App", "entries": [
                {"type": "toggle", "key": "app.a"}, {"type": "toggle", "key": "plugin.sqgame.a"}]}]})" );
        CHECK( !taken.has_value() && taken.error().code == sq::SettingsErrorCode::NotItsKey &&
               sq::settings_place( taken.error() ).section == 1 &&
               sq::settings_place( taken.error() ).entry == 2 );

        // Versions: none kept is 0; an app with none keeps none.
        CHECK( mine.kept_version() == 0 && mine.migrate() && mine.kept_version() == 0 );
        int steps = 0;
        std::uint32_t seen = 99;
        bool refuses = true;
        const sq::Settings::Migrate rename = [&]( sq::preferences::Preferences &p,
                                                  std::uint32_t from ) {
            ++steps;
            seen = from;
            if( refuses ) {
                return false; // the step could not
            }
            if( from < 2 ) { // version 2 renamed app.dark to app.theme.dark
                if( const auto *old = p.find( "app.dark" ); old != nullptr ) {
                    const bool on = old->boolean_if() != nullptr && *old->boolean_if();
                    static_cast<void>( p.set( "app.theme.dark", sq::data::JsonValue( on ) ) );
                    static_cast<void>( p.reset( "app.dark" ) );
                }
            }
            return true;
        };
        mine.set_version( 2, rename );
        CHECK( !mine.migrate() && steps == 1 && seen == 0 && mine.kept_version() == 0 );
        refuses = false;
        mine.set_version( 2, rename );
        CHECK( mine.migrate() && steps == 2 && mine.kept_version() == 2 );
        CHECK( preferences.find( "app.dark" ) == nullptr &&
               preferences.get_bool( "app.theme.dark", false ) );
        CHECK( mine.migrate() && steps == 2 ); // this version's: nothing to do
        mine.set_version( 1, rename );         // an older app: a newer one's left as they are
        CHECK( mine.migrate() && steps == 2 && mine.kept_version() == 2 );
        // With nothing kept, only the version is set.
        CHECK( preferences.reset_all().has_value() );
        mine.set_version( 3, rename );
        CHECK( mine.migrate() && steps == 2 && mine.kept_version() == 3 );
        CHECK( preferences.reset_all().has_value() );
    }

    // start_settings: with no files (no window's runtime), no Settings.
    CHECK( sq::start_settings( stage, "dev.squared.test" ) == nullptr );
    static constexpr std::array<sq::SettingSection, 0> none{};
    CHECK( sq::start_settings( stage, "dev.squared.test",
                               { .sections = none, .game_look = "look.bunker" } ) == nullptr );
    CHECK( same( stage.look().accent,
                 sq::gui::bunker_tokens().accent ) ); // a game's look all the same

    // Plugin health: facts, then the tool's lines, as one text.
    {
        sq::PluginHealth fine{ .id = "plugin.maps",
                               .title = "Maps",
                               .program = "maps",
                               .version = "0.2.4",
                               .versions = ">=0.2 <0.3",
                               .library = "sqtile",
                               .library_state = sq::LibraryState::loaded,
                               .answered = true };
        const std::string ok = sq::health_text( fine );
        CHECK( ok.find( "Program: maps 0.2.4." ) != std::string::npos &&
               ok.find( "Library: sqtile, loaded." ) != std::string::npos &&
               ok.find( "Key: not signed." ) != std::string::npos &&
               ok.find( "OK: it found nothing wrong." ) != std::string::npos );
        fine.version = "0.3.0";
        fine.library_state = sq::LibraryState::off;
        fine.library_note = "The last start stopped while it loaded.";
        fine.lines = { { .level = sq::tool::HealthLevel::warn,
                         .text = "old map",
                         .advice = "Run :MapsUpgrade." } };
        const std::string warned = sq::health_text( fine );
        CHECK( warned.find( "made for >=0.2 <0.3" ) != std::string::npos &&
               warned.find( "Warning: its library, sqtile, is off." ) != std::string::npos &&
               warned.find( "  The last start stopped" ) != std::string::npos &&
               warned.find( "Warning: old map\n  Run :MapsUpgrade." ) != std::string::npos &&
               warned.find( "nothing wrong" ) == std::string::npos );
        const sq::PluginHealth missing{
            .id = "plugin.x", .title = "X", .program = "x", .program_found = false
        };
        CHECK(
            sq::health_text( missing ).starts_with( "Error: its program, x, is not installed." ) );
        const sq::PluginHealth asking{ .id = "plugin.y", .title = "Y", .program = "y" };
        CHECK( sq::health_text( asking ).find( "Asking..." ) != std::string::npos );
        const std::array all{ fine, missing };
        CHECK( sq::make_health_view( all ) != nullptr &&
               sq::make_health_view( std::span<const sq::PluginHealth>() ) != nullptr );
    }

    // The cards screen (settings cards Sprint 2): a card a purpose, the
    // app's first; a tap opens one in place, under itself, and closes the
    // one open before; only the open card's rows exist; Back closes it.
    {
        CHECK( preferences.reset_all().has_value() );
        static constexpr std::array<std::string_view, 2> words_for_dim{ "night", "darker" };
        static constexpr std::array code{
            sq::SettingEntry::number( "card.tab", "Tab width", 1, 8, 1, 4 ),
            sq::SettingEntry::toggle( "card.wrap", "Wrap", false ),
            sq::SettingEntry::number( "card.wrap_at", "Wrap at", 40, 200, 10, 80 )
                .shown_when_on( "card.wrap" ),
            sq::SettingEntry::toggle( "card.a", "Rare A" ).in_advanced(),
            sq::SettingEntry::toggle( "card.b", "Rare B" ).in_advanced(),
            sq::SettingEntry::toggle( "card.c", "Rare C" ).in_advanced().found_by( words_for_dim ),
        };
        static constexpr std::array two{ sq::SettingEntry::toggle( "two.x", "Small one" ) };
        sq::Settings cards( stage, preferences );
        CHECK( cards.add( { .title = "Code", .entries = code, .plugin = {}, .id = "code" } ) );
        CHECK( cards.add( { .title = "Other Things", .entries = two } ) );
        CHECK( ( cards.card_ids() == std::vector<std::string>{ "code", "other-things", "look",
                                                               "zoom", "preferences" } ) );
        CHECK( cards.open_card() == sq::Settings::no_card );

        // Each card's icon from the app's icons: the one it names, squared's
        // own for its cards, and a plain square for a card that names none
        // or one the icons have not. An app with no icons draws none.
        {
            static std::vector<std::string> asked;
            static const sq::gui::DrawablePtr drawn =
                std::make_shared<sq::gui::ColorDrawable>( sq::graphics::Color::white() );
            asked.clear();
            const auto pictures = []( sq::gui::Widget &screen ) {
                std::size_t count = 0;
                const auto visit = [&count]( const auto &self, sq::gui::Actor &actor ) -> void {
                    if( const auto *card = sq::gui::actor_cast<sq::gui::Card>( &actor ) ) {
                        count += card->picture() != nullptr ? 1U : 0U;
                    }
                    if( auto *group = dynamic_cast<sq::gui::Group *>( &actor ) ) {
                        for( std::size_t i = 0; i < group->child_count(); ++i ) {
                            self( self, *group->child_at( i ) );
                        }
                    }
                };
                visit( visit, screen );
                return count;
            };
            CHECK( pictures( *cards.make_view() ) == 0 );
            stage.set_icons( []( std::string_view name ) {
                asked.emplace_back( name );
                return name == "md-odd" ? nullptr : drawn;
            } );
            static constexpr std::array one{ sq::SettingEntry::toggle( "odd.x", "Odd one" ) };
            sq::Settings iconed( stage, preferences );
            CHECK(
                iconed.add( { .title = "Odd", .entries = one, .id = "odd", .icon = "md-odd" } ) );
            CHECK( pictures( *iconed.make_view() ) == 4 );
            CHECK( asked.size() == 5 && asked[0] == "md-odd" &&
                   asked[1] == "md-square_rounded_outline" && asked[2] == "md-palette_outline" );
            stage.set_icons( nullptr );
        }

        // A card that shows too much says so.
        {
            static constexpr auto many = [] {
                std::array<sq::SettingEntry, 17> all{};
                constexpr std::array<std::string_view, 17> keys{ "m.a", "m.b", "m.c", "m.d", "m.e",
                                                                 "m.f", "m.g", "m.h", "m.i", "m.j",
                                                                 "m.k", "m.l", "m.m", "m.n", "m.o",
                                                                 "m.p", "m.q" };
                for( std::size_t i = 0; i < all.size(); ++i ) {
                    all[i] = sq::SettingEntry::toggle( keys[i], keys[i] );
                }
                all[0] = all[0].in_advanced();
                return all;
            }();
            CHECK( cards.audit().empty() );
            sq::Settings full( stage, preferences );
            CHECK( full.add( { .title = "Many", .entries = many } ) );
            CHECK( ( full.audit() == std::vector<std::string>{
                                         "Many: 16 settings outside Advanced; 15 is the most" } ) );
        }

        const std::unique_ptr<sq::gui::Widget> view = cards.make_view();
        std::vector<std::string> words;
        words_of( *view, words );
        // Every card's title, and none of their rows: nothing is open.
        CHECK( place_of( words, "Code" ) < place_of( words, "Other Things" ) &&
               place_of( words, "Other Things" ) < place_of( words, "Look" ) &&
               place_of( words, "Look" ) < place_of( words, "Preferences" ) );
        CHECK( place_of( words, "Tab width: 4" ) == words.size() &&
               place_of( words, "Reset all" ) == words.size() );
        // Its line names its settings, the first few.
        sq::gui::Card *code_card = card_of( *view, "Code" );
        CHECK( code_card != nullptr && code_card->lines().size() == 1 &&
               code_card->lines()[0] == "Tab width, Wrap, Wrap at, Rare A, \u2026" );
        CHECK( code_card->title() == "Code" ); // nothing changed: no dot

        // A tap opens it: its rows under it, the gated one hidden while its
        // toggle is off, three rare ones folded under Advanced, and its Reset.
        CHECK( code_card->key_down( sq::app::Key::enter ) );
        CHECK( cards.open_card() == 0 );
        words.clear();
        words_of( *view, words );
        CHECK( place_of( words, "Tab width: 4" ) < words.size() &&
               place_of( words, "Wrap" ) < words.size() &&
               place_of( words, "Wrap at: 80" ) == words.size() &&
               place_of( words, "Rare A" ) == words.size() &&
               place_of( words, "\u25B8 Advanced (3)" ) < words.size() &&
               place_of( words, "Reset Code" ) < words.size() );
        CHECK( place_of( words, "Code" ) < place_of( words, "Tab width: 4" ) &&
               place_of( words, "Reset Code" ) < place_of( words, "Other Things" ) );

        // The fold opens beside its button.
        sq::gui::Button *fold = button_of( *view, "\u25B8 Advanced (3)" );
        CHECK( fold != nullptr && fold->key_down( sq::app::Key::enter ) );
        words.clear();
        words_of( *view, words );
        CHECK( place_of( words, "\u25BE Advanced (3)" ) < place_of( words, "Rare A" ) &&
               place_of( words, "Rare C" ) < place_of( words, "Reset Code" ) );

        // The gate on: its row shows once the view acts (never inside the press).
        sq::gui::Button *wrap = button_of( *view, "Wrap" );
        CHECK( wrap != nullptr && wrap->key_down( sq::app::Key::enter ) );
        CHECK( preferences.get_bool( "card.wrap" ) );
        view->act( 0.0 );
        words.clear();
        words_of( *view, words );
        CHECK( place_of( words, "Wrap at: 80" ) < words.size() );
        CHECK( card_of( *view, "Code" )->title() == "Code  \u2022" ); // changed: the dot

        // Another card opened: the first one's rows gone, and the card
        // tapped stays where it was on the screen though the rows above it
        // went (search-and-files.md, Sprint 3).
        {
            Measured painter;
            sq::gui::Skin skin;
            view->set_bounds( 0.0F, 0.0F, 400.0F, 160.0F );
            view->validate_layout( painter, skin );
            auto *screen = static_cast<sq::gui::Group *>( view->child_at( 0 ) );
            auto *pane = static_cast<sq::gui::ScrollPane *>( screen->child_at( 1 ) );
            const sq::gui::Card *other = card_of( *view, "Other Things" );
            pane->set_scroll_y( pane->scroll_y() + sq::gui::root_bounds( *other ).y -
                                sq::gui::root_bounds( *pane ).y );
            const float before = sq::gui::root_bounds( *other ).y;
            CHECK( card_of( *view, "Other Things" )->key_down( sq::app::Key::enter ) );
            view->validate_layout( painter, skin );
            CHECK( std::abs( sq::gui::root_bounds( *other ).y - before ) < 0.5F );
        }
        CHECK( cards.open_card() == 1 );
        words.clear();
        words_of( *view, words );
        CHECK( place_of( words, "Tab width: 4" ) == words.size() &&
               place_of( words, "Small one" ) < words.size() );
        // Tapped again, it closes.
        CHECK( card_of( *view, "Other Things" )->key_down( sq::app::Key::enter ) );
        CHECK( cards.open_card() == sq::Settings::no_card );

        // Opened by its id (a command could), and closed again.
        CHECK( cards.open( "code" ) && cards.open_card() == 0 );
        CHECK( !cards.open( "nothing" ) && cards.open_card() == 0 );
        // (Back asks Settings::back_taken first, which closes it; the host's
        // Stage has no window here, so Back itself is not asked.)
        CHECK( cards.open( "" ) && cards.open_card() == sq::Settings::no_card );

        // A card's Reset: its settings back to their defaults, the others kept.
        CHECK( two[0].set_bool( preferences, true ).has_value() );
        CHECK( cards.open( "code" ) );
        sq::gui::Button *reset = button_of( *view, "Reset Code" );
        CHECK( reset != nullptr && reset->key_down( sq::app::Key::enter ) );
        CHECK( !preferences.get_bool( "card.wrap" ) && preferences.get_bool( "two.x" ) );
        view->act( 0.0 );
        CHECK( card_of( *view, "Code" )->title() == "Code" &&
               card_of( *view, "Other Things" )->title() == "Other Things  \u2022" );

        // A search (Sprint 3): only the cards with a match, open, with only
        // their matching rows; a setting's line under its row; a match its
        // toggle hides leads to the toggle; Advanced's rows found too.
        sq::gui::TextField *search = field_of( *view );
        CHECK( search != nullptr && search->text().empty() );
        search->set_text( "tab" );
        view->act( 0.0 );
        words.clear();
        words_of( *view, words );
        CHECK( place_of( words, "Code" ) < place_of( words, "Tab width: 4" ) &&
               place_of( words, "Wrap" ) == words.size() &&
               place_of( words, "Other Things" ) == words.size() &&
               place_of( words, "Look" ) == words.size() );
        // A key that finds the same leaves the rows as they are: the same card.
        const sq::gui::Card *found_code = card_of( *view, "Code" );
        CHECK( found_code != nullptr );
        search->set_text( "TAB" );
        view->act( 0.0 );
        CHECK( card_of( *view, "Code" ) == found_code );
        search->set_text( "wrap at" ); // hidden while Wrap is off: Wrap shows
        view->act( 0.0 );
        words.clear();
        words_of( *view, words );
        CHECK( place_of( words, "Wrap" ) < words.size() &&
               place_of( words, "Wrap at: 80" ) == words.size() );
        search->set_text( "darker" ); // a word it is found by; in Advanced
        view->act( 0.0 );
        words.clear();
        words_of( *view, words );
        CHECK( place_of( words, "Rare C" ) < words.size() &&
               place_of( words, "Rare A" ) == words.size() );
        search->set_text( "pinch" ); // squared's own cards, by their rows' names
        view->act( 0.0 );
        words.clear();
        words_of( *view, words );
        CHECK( place_of( words, "Zoom" ) < place_of( words, "Pinch to zoom" ) &&
               place_of( words, "Code" ) == words.size() );
        search->set_text( "nothing like it" );
        view->act( 0.0 );
        words.clear();
        words_of( *view, words );
        CHECK( place_of( words, "nothing matches" ) < words.size() &&
               place_of( words, "Code" ) == words.size() );
        // sqedit's match, as every search bar reads it.
        search->set_text( "match '\"Tab\" %s'" );
        view->act( 0.0 );
        words.clear();
        words_of( *view, words );
        CHECK( place_of( words, "Tab width: 4" ) < words.size() &&
               place_of( words, "1 found" ) < words.size() );
        // A found card tapped: the search clears and that card opens, whole.
        search->set_text( "small" );
        view->act( 0.0 );
        CHECK( card_of( *view, "Other Things" )->key_down( sq::app::Key::enter ) );
        view->act( 0.0 );
        CHECK( search->text().empty() && cards.open_card() == 1 );
        words.clear();
        words_of( *view, words );
        CHECK( place_of( words, "Code" ) < place_of( words, "Small one" ) &&
               place_of( words, "Look" ) < words.size() );
        CHECK( cards.open( "code" ) );

        // The open card stays open when the screen is made again.
        const std::unique_ptr<sq::gui::Widget> again = cards.make_view();
        words.clear();
        words_of( *again, words );
        CHECK( place_of( words, "Tab width: 4" ) < words.size() );
        CHECK( cards.open( "" ) && cards.open_card() == sq::Settings::no_card );

        // A card tapped stays where the finger is (Jesse, Dec 28: "the cards
        // move after I press one"): the card closing above it takes its rows
        // away from above, and the view scrolls up by as much.
        {
            Measuring painter;
            const sq::gui::Skin skin;
            const std::unique_ptr<sq::gui::Widget> laid = cards.make_view();
            laid->set_bounds( 0.0F, 0.0F, 600.0F, 300.0F );
            laid->validate_layout( painter, skin );
            CHECK( card_of( *laid, "Code" )->key_down( sq::app::Key::enter ) );
            laid->validate_layout( painter, skin );
            sq::gui::Card *other = card_of( *laid, "Other Things" );
            auto *pane = find_of<sq::gui::ScrollPane>( *laid );
            CHECK( other != nullptr && pane != nullptr );
            // Scrolled down past Code's rows, Other Things in view.
            pane->set_scroll_y( 1.0e6F ); // clamped: as far as it goes
            CHECK( pane->scroll_y() > 0.0F );
            laid->validate_layout( painter, skin );
            const float before = y_in( *other, *laid );
            CHECK( other->key_down( sq::app::Key::enter ) );
            laid->act( 0.0 );
            laid->validate_layout( painter, skin );
            CHECK( cards.open_card() == 1 );
            const float after = y_in( *card_of( *laid, "Other Things" ), *laid );
            if( std::abs( after - before ) > 0.5F ) {
                std::fprintf( stderr, "Other Things moved from %g to %g\n",
                              static_cast<double>( before ), static_cast<double>( after ) );
            }
            CHECK( std::abs( after - before ) <= 0.5F );
        }
        CHECK( cards.open( "" ) );
    }

    std::filesystem::remove_all( base );
    std::puts( "settings_test: ok" );
    return 0;
}
