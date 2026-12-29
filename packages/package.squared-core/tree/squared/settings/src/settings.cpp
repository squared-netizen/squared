// sq::Settings and the Settings screen's view (settings.cppm says what is here).

module sq.settings;

import std;
import sq.data;
import sq.dialogs;
import sq.files;
import sq.gui;
import sq.memory;
import sq.preferences;
import sq.stage;
import sq.text;

namespace sq
{

namespace
{

/// The Settings whose view the screen shows: one an app.
Settings *the_settings = nullptr;

constexpr float padding = 16.0F;
constexpr float spacing = 10.0F;

/// What the screen's custom node makes: the current Settings' view.
std::unique_ptr<gui::Widget> make_settings_view( Stage & /*stage*/ )
{
    Settings *settings = Settings::current();
    return settings != nullptr ? settings->make_view() : nullptr;
}

/// A number as its entry shows it: whole when its step is.
std::string number_text( std::string_view label, double value, double step,
                         std::string_view unit = {} )
{
    if( step >= 1.0 ) {
        return std::format( "{}: {}{}", label, std::llround( value ), unit );
    }
    return std::format( "{}: {:.2f}{}", label, value, unit );
}

/// A text entry's field, finished: its entry's key written.
void text_committed( void *context, gui::TextField &field )
{
    Settings *settings = Settings::current();
    const auto *entry = static_cast<const SettingEntry *>( context );
    if( settings != nullptr && entry != nullptr ) {
        static_cast<void>( entry->set_text( settings->preferences(), field.text() ) );
    }
}

/// A choice entry's box, its item chosen: its entry's key written.
void choice_changed( void *context, gui::Choice & /*choice*/, std::size_t index )
{
    Settings *settings = Settings::current();
    const auto *entry = static_cast<const SettingEntry *>( context );
    if( settings != nullptr && entry != nullptr && index < entry->choices.size() ) {
        static_cast<void>( entry->set_choice( settings->preferences(), index ) );
    }
}

/// The Look section's box, a look chosen: kept by its id, and applied.
void look_changed( void *context, gui::Choice & /*choice*/, std::size_t index )
{
    auto *settings = static_cast<Settings *>( context );
    if( settings == nullptr ) {
        return;
    }
    const std::vector<LookName> looks = settings->looks();
    if( index < looks.size() ) {
        static_cast<void>(
            settings->preferences().set( Settings::look_key, data::JsonValue( looks[index].id ) ) );
        settings->apply();
    }
}

/// The view's table, a row at a time: a label and its control, or one across both.
class Rows final
{
    public:
        explicit Rows( gui::Table &table ) noexcept
            : table_( table )
        {}

        template<typename W>
        W &across( std::unique_ptr<W> widget )
        {
            W &made = *widget;
            table_.row();
            table_.add( std::move( widget ) ).column_span( 2 ).fill_x();
            return made;
        }

        template<typename W>
        W &pair( std::unique_ptr<gui::Label> label, std::unique_ptr<W> control )
        {
            W &made = *control;
            table_.row();
            table_.add( std::move( label ) ).fill_x();
            table_.add( std::move( control ) ).grow_x().fill_x();
            return made;
        }

        /** @brief A ? at the end of the row just added: its setting's one line. */
        void marker( std::string_view line )
        {
            table_.add( std::make_unique<gui::HelpMarker>( std::string( line ) ) );
        }

        /** @brief A quiet line under the row just added: its setting's one line, in a search. */
        void line_under( std::string_view line )
        {
            auto &under = across( std::make_unique<gui::Label>( std::string( line ) ) );
            under.set_overflow( gui::TextOverflow::wrap );
            under.set_muted( true );
        }

    private:
        gui::Table &table_;
};

} // namespace

namespace
{

// The preferences' own export and import (sq.preferences): what Settings
// does until the app sets its own. An import replaces them whole.
bool export_preferences( void * /*context*/, preferences::Preferences &preferences,
                         std::string_view path ) noexcept
{
    return preferences.export_to( std::filesystem::path( path ) ).has_value();
}

bool import_preferences( void * /*context*/, preferences::Preferences &preferences,
                         std::string_view path ) noexcept
{
    return preferences.import_from( std::filesystem::path( path ) ).has_value();
}

} // namespace

namespace
{

// squared's own sections' settings, declared as an app's are, so app code
// reads them by key too (Preferences::get_bool( "ui.motion.reduce" )).
constexpr std::array look_entries{
    SettingEntry::toggle( Settings::reduce_motion_key, "Reduce motion", false ),
};
constexpr std::array zoom_entries{
    SettingEntry::toggle( Settings::zoom_pinch, "Pinch to zoom", true ),
    SettingEntry::number( Settings::zoom_least, "Least", Stage::least_zoom, Stage::most_zoom,
                          Stage::zoom_step, Stage::least_zoom ),
    SettingEntry::number( Settings::zoom_most, "Most", Stage::least_zoom, Stage::most_zoom,
                          Stage::zoom_step, Stage::most_zoom ),
};
constexpr std::array input_entries{
    SettingEntry::toggle( Settings::keyboard_on_start, "Keyboard on start", false ),
};

const SettingEntry &reduce_motion_entry = look_entries[0];
const SettingEntry &pinch_entry = zoom_entries[0];
const SettingEntry &least_entry = zoom_entries[1];
const SettingEntry &most_entry = zoom_entries[2];

} // namespace

Settings::Settings( Stage &stage, preferences::Preferences &preferences,
                    StandardSettings standard ) noexcept
    : stage_( stage )
    , preferences_( preferences )
    , standard_( standard )
    , export_to_( &export_preferences )
    , import_from_( &import_preferences )
    , default_look_( gui::built_in_looks().data() )
{
    the_settings = this;
    register_view();
    if( has( standard_, StandardSettings::look ) ) {
        static_cast<void>( preferences_.declare( { .title = "Look", .entries = look_entries } ) );
    }
    if( has( standard_, StandardSettings::zoom ) ) {
        static_cast<void>( preferences_.declare( { .title = "Zoom", .entries = zoom_entries } ) );
    }
    if( has( standard_, StandardSettings::input ) ) {
        static_cast<void>( preferences_.declare( { .title = "Input", .entries = input_entries } ) );
    }
}

void Settings::register_view() noexcept
{
    static_cast<void>( stage_.custom( "settings_view", &make_settings_view ) );
}

Settings::Settings( Preview, Stage &stage, preferences::Preferences &preferences ) noexcept
    : stage_( stage )
    , preferences_( preferences )
    , standard_( StandardSettings::none )
    , export_to_( nullptr )
    , import_from_( nullptr )
    , default_look_( gui::built_in_looks().data() )
{}

Settings::~Settings()
{
    // The cards it was given may go with it: the preferences forget them.
    for( const SettingSection &section : sections() ) {
        preferences_.undeclare( section );
    }
    if( standard_ != StandardSettings::none ) {
        preferences_.undeclare( { .title = {}, .entries = look_entries } );
        preferences_.undeclare( { .title = {}, .entries = zoom_entries } );
        preferences_.undeclare( { .title = {}, .entries = input_entries } );
    }
    if( the_settings == this ) {
        the_settings = nullptr;
    }
}

Settings *Settings::current() noexcept
{
    return the_settings;
}

const SettingEntry *Settings::find( std::string_view key ) const noexcept
{
    // An app's own, not squared's: those are found by key in the preferences.
    const SettingEntry *entry = preferences_.declared( key );
    for( const SettingSection &section : sections() ) {
        for( const SettingEntry &one : section.entries ) {
            if( &one == entry ) {
                return entry;
            }
        }
    }
    return nullptr;
}

bool Settings::add( SettingSection section ) noexcept
{
    if( sections_.size() == max_sections ) {
        return false;
    }
    // Declared in the preferences first: a key that is not the section's,
    // or one another setting declares, leaves the section out whole.
    if( !preferences_.declare( section ) ) {
        return false;
    }
    sections_.push_back( section );
    return true;
}

void Settings::set_version( std::uint32_t version, Migrate migrate, void *context ) noexcept
{
    version_ = version;
    migrate_ = migrate;
    migrate_context_ = context;
}

std::uint32_t Settings::kept_version() const noexcept
{
    const std::int64_t kept = preferences_.get_integer( version_key, 0 );
    return kept > 0 && kept <= std::numeric_limits<std::uint32_t>::max()
               ? static_cast<std::uint32_t>( kept )
               : 0U;
}

bool Settings::migrate() noexcept
{
    if( version_ == 0 ) {
        return true; // the app keeps none
    }
    const std::uint32_t from = kept_version();
    if( from >= version_ ) {
        return true; // this version's, or a newer one's: left as they are
    }
    // With nothing kept there is nothing to move: only the version is set.
    const bool any = !preferences_.keys().empty();
    if( any && migrate_ != nullptr && !migrate_( migrate_context_, preferences_, from ) ) {
        return false;
    }
    return preferences_.set( version_key, data::JsonValue( static_cast<std::int64_t>( version_ ) ) )
        .has_value();
}

bool Settings::reset_plugin( std::string_view id ) noexcept
{
    if( id.empty() ) {
        return false;
    }
    if( !preferences_.reset_prefix( std::format( "plugin.{}.", id ) ).has_value() ) {
        return false;
    }
    apply();
    return true;
}

bool Settings::set_default_look( std::string_view id ) noexcept
{
    const gui::BuiltInLook *found = gui::find_built_in_look( id );
    if( found == nullptr ) {
        return false;
    }
    if( found != default_look_ ) {
        default_look_ = found;
        applied_generation_.reset(); // the next apply sets it
    }
    return true;
}

LookName Settings::look() const
{
    const std::string kept = preferences_.get_text( look_key, {} );
    // sqIDE's names before 1.69.0.
    std::string_view id = kept;
    if( id == "Motif" ) {
        id = "look.motif-light";
    } else if( id == "Dark" ) {
        id = "look.dark";
    }
    if( const gui::BuiltInLook *found = gui::find_built_in_look( id ); found != nullptr ) {
        return { std::string( found->id ), std::string( found->title ) };
    }
    if( !id.empty() ) {
        for( LookName &one : looks() ) {
            if( one.id == id ) {
                return std::move( one );
            }
        }
    }
    return { std::string( default_look_->id ), std::string( default_look_->title ) };
}

std::vector<LookName> Settings::looks() const
{
    std::vector<LookName> out;
    for( const gui::BuiltInLook &one : gui::built_in_looks() ) {
        out.push_back( { std::string( one.id ), std::string( one.title ) } );
    }
    for( std::string &id : preferences_.kept( looks_folder ) ) {
        if( gui::find_built_in_look( id ) != nullptr ) {
            continue; // the built-in one stands for it
        }
        const files::FileReadResult read =
            preferences_.read( std::format( "{}/{}/manifest.json", looks_folder, id ) );
        if( !read.has_value() ) {
            continue; // not a whole one
        }
        const data::JsonParseResult manifest = data::parse_json(
            std::string_view( reinterpret_cast<const char *>( read->data() ), read->size() ) );
        const data::JsonValue *title = manifest.has_value() ? manifest->find( "title" ) : nullptr;
        std::string name =
            title != nullptr && title->string_if() != nullptr && !title->string_if()->empty()
                ? *title->string_if()
                : id;
        out.push_back( { std::move( id ), std::move( name ) } );
    }
    return out;
}

std::optional<gui::Tokens> Settings::look_tokens( std::string_view id ) const
{
    if( const gui::BuiltInLook *found = gui::find_built_in_look( id ); found != nullptr ) {
        return found->tokens();
    }
    const auto text_of = []( const std::vector<std::byte> &bytes ) {
        return std::string_view( reinterpret_cast<const char *>( bytes.data() ), bytes.size() );
    };
    const std::string folder = std::format( "{}/{}/", looks_folder, id );
    // The file its manifest names for squared, look.json when it names none.
    std::string file = "look.json";
    if( const files::FileReadResult read = preferences_.read( folder + "manifest.json" );
        read.has_value() ) {
        if( const data::JsonParseResult manifest = data::parse_json( text_of( *read ) );
            manifest.has_value() ) {
            const data::JsonValue *consumers = manifest->find( "consumers" );
            const data::JsonValue *squared =
                consumers != nullptr ? consumers->find( "squared" ) : nullptr;
            const data::JsonValue *look = squared != nullptr ? squared->find( "look" ) : nullptr;
            if( look != nullptr && look->string_if() != nullptr && !look->string_if()->empty() ) {
                file = *look->string_if();
            }
        }
    }
    const files::FileReadResult json = preferences_.read( folder + file );
    if( !json.has_value() ) {
        return std::nullopt;
    }
    std::string why;
    return gui::parse_look( text_of( *json ), why );
}

errors::Result<std::string, preferences::PreferencesErrorCode>
Settings::import_look( const std::filesystem::path &cartridge )
{
    auto kept = preferences_.keep_cartridge( cartridge, "look", looks_folder );
    if( !kept.has_value() ) {
        return kept;
    }
    std::string id = std::move( *kept );
    if( gui::find_built_in_look( id ) != nullptr ) {
        // The built-in one is that look; no copy of it is kept.
        static_cast<void>( preferences_.forget_cartridge( looks_folder, id ) );
    } else if( !look_tokens( id ).has_value() ) {
        static_cast<void>( preferences_.forget_cartridge( looks_folder, id ) );
        return std::unexpected(
            preferences::PreferencesError{ preferences::PreferencesErrorCode::WrongKind, 0, 0 } );
    }
    static_cast<void>( preferences_.set( look_key, data::JsonValue( id ) ) );
    applied_look_.clear(); // one kept again by its id is set again
    apply();
    return id;
}

std::string_view Settings::app_id() const noexcept
{
    std::string_view app = preferences_.id();
    if( app.starts_with( "preferences." ) ) {
        app.remove_prefix( std::string_view( "preferences." ).size() );
    }
    return app;
}

std::optional<PluginName> Settings::plugin( std::string_view id ) const
{
    // A plugin's settings are kept under plugin.<id>.: its id must name them.
    const SettingSection section{ .plugin = id };
    if( !section.owns( std::format( "plugin.{}.x", id ) ) ) {
        return std::nullopt;
    }
    const files::FileReadResult read =
        preferences_.read( std::format( "{}/{}/manifest.json", plugins_folder, id ) );
    if( !read.has_value() ) {
        return std::nullopt; // not a whole one
    }
    const data::JsonParseResult manifest = data::parse_json(
        std::string_view( reinterpret_cast<const char *>( read->data() ), read->size() ) );
    const data::JsonValue *consumers =
        manifest.has_value() ? manifest->find( "consumers" ) : nullptr;
    const data::JsonValue *squared = consumers != nullptr ? consumers->find( "squared" ) : nullptr;
    const data::JsonValue *plugin = squared != nullptr ? squared->find( "plugin" ) : nullptr;
    const data::JsonValue *program = plugin != nullptr ? plugin->find( "program" ) : nullptr;
    const std::string *name = program != nullptr ? program->string_if() : nullptr;
    // A name on PATH, as Packages installs it: never a path into the cartridge.
    if( name == nullptr || name->empty() || name->find( '/' ) != std::string::npos ) {
        return std::nullopt;
    }
    if( const data::JsonValue *apps = plugin->find( "apps" ); apps != nullptr ) {
        const data::JsonValue::Array *list = apps->array_if();
        if( list == nullptr || std::ranges::none_of( *list, [this]( const data::JsonValue &app ) {
                return app.string_if() != nullptr && *app.string_if() == app_id();
            } ) ) {
            return std::nullopt; // another app's
        }
    }
    const data::JsonValue *title = manifest->find( "title" );
    const data::JsonValue *versions = plugin->find( "versions" );
    const data::JsonValue *library = plugin->find( "library" );
    const data::JsonValue *play = plugin->find( "play" );
    // What it adds: its manifest's, or else what its program described once.
    data::JsonValue declares;
    if( const data::JsonValue *own = squared->find( "declares" ); own != nullptr ) {
        declares = *own;
    } else if( const files::FileReadResult described = preferences_.read(
                   std::format( "{}/{}/{}", plugins_folder, id, described_file ) );
               described.has_value() ) {
        data::JsonParseResult kept = data::parse_json( std::string_view(
            reinterpret_cast<const char *>( described->data() ), described->size() ) );
        if( kept.has_value() ) {
            declares = std::move( *kept );
        }
    }
    return PluginName{
        .id = std::string( id ),
        .title = title != nullptr && title->string_if() != nullptr && !title->string_if()->empty()
                     ? *title->string_if()
                     : std::string( id ),
        .program = *name,
        .declares = std::move( declares ),
        .versions = versions != nullptr && versions->string_if() != nullptr ? *versions->string_if()
                                                                            : std::string{},
        .library = library != nullptr && library->string_if() != nullptr ? *library->string_if()
                                                                         : std::string{},
        .play = play != nullptr && play->string_if() != nullptr ? *play->string_if() : std::string{}
    };
}

preferences::PreferencesResult Settings::keep_described( std::string_view id,
                                                         const data::JsonValue &declares )
{
    using preferences::PreferencesError;
    using preferences::PreferencesErrorCode;
    const std::optional<PluginName> one = plugin( id );
    if( !one.has_value() ) {
        return std::unexpected( PreferencesError{ PreferencesErrorCode::WrongKind, 0, 0 } );
    }
    if( !one->declares.is_null() ) {
        return {}; // its own, or one kept already
    }
    const data::JsonWriteResult text = data::write_json( declares );
    if( !text.has_value() ) {
        return std::unexpected( PreferencesError{ PreferencesErrorCode::SettingsNotJson, 0, 0 } );
    }
    return preferences_.write( std::format( "{}/{}/{}", plugins_folder, id, described_file ),
                               std::as_bytes( std::span( *text ) ) );
}

std::vector<const SettingEntry *> Settings::declared_settings( const PluginName &plugin )
{
    // Its `setting` items (sq.declare's shape): {"id", "title", "type":
    // "boolean" | "integer" | "number" | "text" | "choice", "default",
    // "least", "most", "step", "choices"}, kept under plugin.<id>.<setting>.
    std::vector<const SettingEntry *> out;
    const data::JsonValue *list = plugin.declares.find( "setting" );
    const data::JsonValue::Array *items = list != nullptr ? list->array_if() : nullptr;
    if( items == nullptr ) {
        return out;
    }
    const auto text_of = []( const data::JsonValue &item, std::string_view name ) {
        const data::JsonValue *v = item.find( name );
        return v != nullptr && v->string_if() != nullptr ? *v->string_if() : std::string();
    };
    const auto number_of = []( const data::JsonValue &item, std::string_view name,
                               double fallback ) {
        const data::JsonValue *v = item.find( name );
        if( v == nullptr ) {
            return fallback;
        }
        if( const double *d = v->real_if() ) {
            return *d;
        }
        if( const std::int64_t *i = v->signed_integer_if() ) {
            return static_cast<double>( *i );
        }
        if( const std::uint64_t *u = v->unsigned_integer_if() ) {
            return static_cast<double>( *u );
        }
        return fallback;
    };
    for( const data::JsonValue &item : *items ) {
        const std::string id = text_of( item, "id" );
        const std::string type = text_of( item, "type" );
        const std::string key = std::format( "plugin.{}.{}", plugin.id, id );
        if( id.empty() || !SettingSection{ .plugin = plugin.id }.owns( key ) ) {
            continue;
        }
        // Kept by key, so an entry a row's callback holds stays where it is.
        DeclaredSetting &kept = declared_[key];
        kept.key = key;
        kept.label = text_of( item, "title" );
        if( kept.label.empty() ) {
            kept.label = id;
        }
        const data::JsonValue *fallback = item.find( "default" );
        if( type == "boolean" ) {
            const bool *on = fallback != nullptr ? fallback->boolean_if() : nullptr;
            kept.entry = SettingEntry::toggle( kept.key, kept.label, on != nullptr && *on );
        } else if( type == "integer" || type == "number" ) {
            const bool whole = type == "integer";
            kept.entry = SettingEntry::number(
                kept.key, kept.label, number_of( item, "least", 0.0 ),
                number_of( item, "most", 100.0 ), number_of( item, "step", whole ? 1.0 : 0.1 ),
                number_of( item, "default", 0.0 ) );
        } else if( type == "choice" ) {
            kept.choices.clear();
            const data::JsonValue *choices = item.find( "choices" );
            if( const data::JsonValue::Array *names =
                    choices != nullptr ? choices->array_if() : nullptr ) {
                for( const data::JsonValue &name : *names ) {
                    if( const std::string *one = name.string_if() ) {
                        kept.choices.push_back( *one );
                    }
                }
            }
            if( kept.choices.empty() ) {
                continue;
            }
            kept.views.assign( kept.choices.begin(), kept.choices.end() );
            kept.text_fallback = text_of( item, "default" );
            kept.entry = SettingEntry::choice( kept.key, kept.label, kept.views,
                                               kept.text_fallback.empty() ? kept.views.front()
                                                                          : kept.text_fallback );
        } else if( type == "text" ) {
            kept.text_fallback = text_of( item, "default" );
            kept.entry = SettingEntry::text( kept.key, kept.label, kept.text_fallback );
        } else {
            continue; // a type this screen does not draw
        }
        out.push_back( &kept.entry );
    }
    return out;
}

std::vector<PluginName> Settings::plugins() const
{
    std::vector<PluginName> out;
    for( const std::string &id : preferences_.kept( plugins_folder ) ) {
        if( std::optional<PluginName> one = plugin( id ); one.has_value() ) {
            out.push_back( std::move( *one ) );
        }
    }
    return out;
}

errors::Result<std::string, preferences::PreferencesErrorCode>
Settings::import_plugin( const std::filesystem::path &cartridge )
{
    using preferences::PreferencesError;
    using preferences::PreferencesErrorCode;
    auto kept = preferences_.keep_cartridge( cartridge, "plugin", plugins_folder );
    if( !kept.has_value() ) {
        return kept;
    }
    std::string id = std::move( *kept );
    if( !plugin( id ).has_value() ) {
        static_cast<void>( preferences_.forget_cartridge( plugins_folder, id ) );
        const SettingSection section{ .plugin = id };
        return std::unexpected( PreferencesError{ section.owns( std::format( "plugin.{}.x", id ) )
                                                      ? PreferencesErrorCode::WrongKind
                                                      : PreferencesErrorCode::InvalidId,
                                                  0, 0 } );
    }
    // Back again: the kinds it made are no longer a removed plugin's.
    data::JsonValue kinds = removed_kinds();
    if( data::JsonValue::Object *by_kind = kinds.object_if() ) {
        const std::size_t before = by_kind->size();
        std::erase_if( *by_kind, [&id]( const auto &entry ) {
            const data::JsonValue *owner = entry.second.find( "id" );
            return owner != nullptr && owner->string_if() != nullptr && *owner->string_if() == id;
        } );
        if( by_kind->size() != before ) {
            keep_removed_kinds( kinds );
        }
    }
    if( plugins_changed_ != nullptr ) {
        plugins_changed_( plugins_context_ );
    }
    return id;
}

namespace
{

/** @brief A declared file kind's extension as kept: lower case, without its dot. */
std::string kind_key( std::string_view extension )
{
    if( extension.starts_with( '.' ) ) {
        extension.remove_prefix( 1 );
    }
    std::string out( extension );
    for( char &c : out ) {
        c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    }
    return out;
}

/** @brief The extensions of `declares`' `file` items, as kind_key keeps them. */
std::vector<std::string> declared_kinds( const data::JsonValue &declares )
{
    std::vector<std::string> out;
    const data::JsonValue *files = declares.find( "file" );
    const data::JsonValue::Array *items = files != nullptr ? files->array_if() : nullptr;
    if( items == nullptr ) {
        return out;
    }
    for( const data::JsonValue &item : *items ) {
        const data::JsonValue *extension = item.find( "extension" );
        if( extension != nullptr && extension->string_if() != nullptr ) {
            if( std::string key = kind_key( *extension->string_if() ); !key.empty() ) {
                out.push_back( std::move( key ) );
            }
        }
    }
    return out;
}

} // namespace

bool Settings::forget_plugin( std::string_view id ) noexcept
{
    const std::vector<std::string> kept = preferences_.kept( plugins_folder );
    if( std::ranges::find( kept, id ) == kept.end() ) {
        return false;
    }
    // What it was, read before its cartridge goes.
    const std::optional<PluginName> was = plugin( id );
    if( !preferences_.forget_cartridge( plugins_folder, id ).has_value() ) {
        return false;
    }
    static_cast<void>( reset_plugin( id ) );
    static_cast<void>( preferences_.forget_cartridge( plugin_data_folder, id ) );
    RemovedPlugin removed{ .id = std::string( id ),
                           .title = was.has_value() ? was->title : std::string( id ) };
    if( was.has_value() ) {
        removed.declares = was->declares;
        removed.library = was->library;
        for( const PluginName &other : plugins() ) {
            if( !removed.library.empty() && other.library == removed.library ) {
                removed.library.clear(); // another kept plugin still loads it
            }
        }
        // Its file kinds, so opening one later can name it.
        if( const std::vector<std::string> kinds = declared_kinds( was->declares );
            !kinds.empty() ) {
            data::JsonValue all = removed_kinds();
            if( data::JsonValue::Object *by_kind = all.object_if() ) {
                for( const std::string &kind : kinds ) {
                    data::JsonValue::Object owner;
                    owner.emplace( "id", data::JsonValue( removed.id ) );
                    owner.emplace( "title", data::JsonValue( removed.title ) );
                    ( *by_kind )[kind] = data::JsonValue( std::move( owner ) );
                }
                keep_removed_kinds( all );
            }
        }
    }
    if( plugin_removed_ != nullptr ) {
        plugin_removed_( removed_context_, removed );
    }
    if( plugins_changed_ != nullptr ) {
        plugins_changed_( plugins_context_ );
    }
    return true;
}

std::string Settings::plugin_data( std::string_view id ) const
{
    if( !SettingSection{ .plugin = id }.owns( std::format( "plugin.{}.x", id ) ) ) {
        return {}; // not a name a folder can have
    }
    return preferences_.path( std::format( "{}/{}", plugin_data_folder, id ) );
}

data::JsonValue Settings::removed_kinds() const
{
    if( const files::FileReadResult text = preferences_.read( removed_kinds_file );
        text.has_value() ) {
        data::JsonParseResult kept = data::parse_json(
            std::string_view( reinterpret_cast<const char *>( text->data() ), text->size() ) );
        if( kept.has_value() && kept->object_if() != nullptr ) {
            return std::move( *kept );
        }
    }
    return data::JsonValue( data::JsonValue::Object{} );
}

void Settings::keep_removed_kinds( const data::JsonValue &kinds )
{
    const data::JsonValue::Object *by_kind = kinds.object_if();
    if( by_kind != nullptr && by_kind->empty() ) {
        static_cast<void>( preferences_.remove( removed_kinds_file ) );
        return;
    }
    if( const data::JsonWriteResult text = data::write_json( kinds ); text.has_value() ) {
        static_cast<void>(
            preferences_.write( removed_kinds_file, std::as_bytes( std::span( *text ) ) ) );
    }
}

std::optional<FileKindOwner> Settings::removed_kind( std::string_view extension ) const
{
    const std::string key = kind_key( extension );
    if( key.empty() ) {
        return std::nullopt;
    }
    const data::JsonValue all = removed_kinds();
    const data::JsonValue *owner = all.find( key );
    if( owner == nullptr ) {
        return std::nullopt;
    }
    for( const PluginName &kept : plugins() ) {
        if( const std::vector<std::string> made = declared_kinds( kept.declares );
            std::ranges::find( made, key ) != made.end() ) {
            return std::nullopt; // a kept plugin makes it now
        }
    }
    const auto text_of = [owner]( std::string_view name ) {
        const data::JsonValue *v = owner->find( name );
        return v != nullptr && v->string_if() != nullptr ? *v->string_if() : std::string();
    };
    FileKindOwner out{ .id = text_of( "id" ), .title = text_of( "title" ) };
    if( out.id.empty() ) {
        return std::nullopt;
    }
    if( out.title.empty() ) {
        out.title = out.id;
    }
    return out;
}

void Settings::set_plugin_removed( PluginRemoved removed, void *context ) noexcept
{
    plugin_removed_ = removed;
    removed_context_ = context;
}

void Settings::set_plugins_changed( PluginsChanged changed, void *context ) noexcept
{
    plugins_changed_ = changed;
    plugins_context_ = context;
}

void Settings::apply() noexcept
{
    if( applied_generation_ == preferences_.generation() ) {
        return; // nothing changed since the last
    }
    applied_generation_ = preferences_.generation();
    if( has( standard_, StandardSettings::look ) ) {
        LookName chosen = look();
        if( chosen.id != applied_look_ ) {
            std::optional<gui::Tokens> tokens = look_tokens( chosen.id );
            if( !tokens.has_value() ) {
                // A kept look that no longer reads: the default instead.
                chosen.id = default_look_->id;
                tokens = default_look_->tokens();
            }
            applied_look_ = std::move( chosen.id );
            stage_.set_look( *tokens );
        }
        stage_.set_reduce_motion( reduce_motion_entry.get_bool( &preferences_ ) );
    }
    if( !has( standard_, StandardSettings::zoom ) ) {
        return;
    }
    stage_.set_zoom_range(
        static_cast<int>( std::lround( least_entry.get_number( &preferences_ ) ) ),
        static_cast<int>( std::lround( most_entry.get_number( &preferences_ ) ) ) );
    stage_.pinch_zoom( pinch_entry.get_bool( &preferences_ ) );
}

// The cards screen (docs/plans/settings-cards.md, Sprint 2): a column of
// cards, the open one's rows under it.

/**
 * @brief The Settings screen's view: Back and the place's own buttons, then a
 * card a purpose; a tap opens one in place and closes the one open before.
 * Only the open card's rows exist. A change that shows or hides rows (a
 * toggle another row is shown by), and a card's Reset, make the open card's
 * rows again at the next frame, never inside the press that asked.
 */
class CardsView final : public gui::Widget
{
    public:
        explicit CardsView( Settings &settings );
        ~CardsView() override;
        CardsView( const CardsView & ) = delete;
        CardsView &operator=( const CardsView & ) = delete;
        CardsView( CardsView && ) = delete;
        CardsView &operator=( CardsView && ) = delete;

        [[nodiscard]] gui::Size minimum_size( gui::Painter &painter,
                                              const gui::Skin &skin ) const override
        {
            return screen_->minimum_size( painter, skin );
        }
        [[nodiscard]] gui::Size preferred_size( gui::Painter &painter,
                                                const gui::Skin &skin ) const override
        {
            return screen_->preferred_size( painter, skin );
        }
        void layout( gui::Painter &painter, const gui::Skin &skin ) override
        {
            screen_->set_bounds( 0.0F, 0.0F, width(), height() );
            screen_->validate_layout( painter, skin );
            hold_anchor();
        }
        void act( double delta_seconds ) override;

        /** @brief The card at `at` opened, or closed when it is the open one. */
        void toggle( std::size_t at );
        /** @brief The card at `at` opened (`Settings::no_card`: the open one closed). */
        void open( std::size_t at );
        /** @brief The open card's rows made again at the next frame. */
        void soon() noexcept
        {
            again_ = true;
            request_frame();
        }
        /** @brief The search cleared: true when there was one (Back takes it). */
        bool clear_search();

    private:
        /// The open card's rows, under its card.
        void make_rows();
        /// What the search found, in place of the cards: each card with a
        /// match, open, with only its matching rows; or the cards again when
        /// the search is empty.
        void show_found();
        /// Its card's look: the dot when a setting in it is changed.
        void show_card( std::size_t at );
        /// The card tapped back where it was before the tap, by the scroll
        /// (once laid out): the card that closed above it took its rows away.
        void hold_anchor() noexcept;
        /// Where `actor` is in this view, the scroll counted.
        [[nodiscard]] float y_in_view( const gui::Actor &actor ) const noexcept;

        Settings &settings_;
        /// The search bar over the cards' scroll pane, which holds the rest.
        gui::LinearLayout *screen_ = nullptr;
        gui::ScrollPane *pane_ = nullptr;
        std::vector<Settings::CardRef> cards_;
        /// Each card's place: its Card, then its rows while it is open.
        std::vector<gui::LinearLayout *> slots_;
        std::vector<gui::Card *> shown_;
        /// The open card's rows; null when none is open.
        gui::Widget *rows_ = nullptr;
        /// The open card's Advanced fold: where its rows go, and whether they show.
        gui::LinearLayout *fold_ = nullptr;
        bool fold_open_ = false;
        bool again_ = false;
        /// The card just tapped (`Settings::no_card`: none), and where it was
        /// in this view then: it stays there, under the finger and the eye
        /// (Jesse, Dec 28: "the cards move after I press one").
        std::size_t anchor_ = Settings::no_card;
        float anchor_y_ = 0.0F;
        /// The search bar (squared's one: words, or sqedit's match), pinned
        /// above the scroll pane, and what it held when the cards were last shown.
        gui::SearchBar *search_ = nullptr;
        text::Query query_;
        /// The column under the header, the cards' box in it, and what a
        /// search found in its place; the box is kept here while it is out.
        gui::LinearLayout *column_ = nullptr;
        gui::LinearLayout *cards_box_ = nullptr;
        std::unique_ptr<gui::Actor> parked_;
        gui::Widget *found_ = nullptr;
        /// What the shown search found (Settings::card_found, every card),
        /// and what the newest one finds: kept, so a key that finds the
        /// same leaves the rows as they are; their room is reused.
        std::vector<const void *> found_key_;
        std::vector<const void *> finding_;
};

CardsView::CardsView( Settings &settings )
    : settings_( settings )
    , cards_( settings.cards() )
{
    auto column = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
    column->set_spacing( spacing );
    column_ = column.get();

    // Back and squared's search bar, pinned above the cards: it never
    // scrolls away. Back goes to the screen it was opened over, as the
    // system's back does: the search clears first, then the open card closes
    // (Settings::back_taken).
    auto screen = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
    screen->set_padding( padding );
    screen->set_spacing( spacing );
    screen_ = screen.get();
    auto search = std::make_unique<gui::SearchBar>();
    search_ = search.get();
    auto back = std::make_unique<gui::Button>( "Back" );
    back->set_on_click( [this] { static_cast<void>( settings_.stage().back() ); } );
    search->set_leading( std::move( back ) );
    search->set_hint( "search settings: words, or match 'PEG'" );
    static_cast<void>( screen->add( std::move( search ) ) );
    column->set_padding( 0.0F );

    // The place it was opened from's own buttons (a game's Quit to title), first.
    for( const SettingEntry &action : settings.actions() ) {
        if( action.type != SettingType::action ) {
            continue;
        }
        auto &button = static_cast<gui::Button &>(
            column->add( std::make_unique<gui::Button>( std::string( action.label ) ) ) );
        button.set_on_click( [act = action.act, context = action.context] {
            if( act != nullptr ) {
                act( context );
            }
        } );
    }

    auto box = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
    box->set_padding( 0.0F );
    box->set_spacing( spacing );
    cards_box_ = box.get();
    slots_.reserve( cards_.size() );
    shown_.reserve( cards_.size() );
    for( std::size_t at = 0; at < cards_.size(); ++at ) {
        auto slot = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
        slot->set_padding( 0.0F );
        slot->set_spacing( spacing );
        auto card = std::make_unique<gui::Card>( settings.card_title( cards_[at] ),
                                                 [this, at] { toggle( at ); } );
        card->set_picture( settings.card_icon( cards_[at] ) );
        shown_.push_back( card.get() );
        static_cast<void>( slot->add( std::move( card ) ) );
        slots_.push_back( slot.get() );
        static_cast<void>( box->add( std::move( slot ) ) );
        show_card( at );
    }
    static_cast<void>( column->add( std::move( box ) ) );

    auto pane = std::make_unique<gui::ScrollPane>();
    pane->set_content( std::move( column ) );
    pane_ = pane.get();
    static_cast<void>( screen->add( std::move( pane ), 1.0F ) );
    static_cast<void>( add_actor( std::move( screen ) ) );

    settings_.view_ = this;
    settings_.stage().take_back( &Settings::back_taken, &settings_ );
    if( settings_.open_card_ >= cards_.size() ) {
        settings_.open_card_ = Settings::no_card;
    }
    make_rows();
}

CardsView::~CardsView()
{
    if( settings_.view_ == this ) {
        settings_.view_ = nullptr;
    }
}

void CardsView::act( double delta_seconds )
{
    gui::Widget::act( delta_seconds );
    // The search bar reads its line at each frame (in Widget::act above): a
    // compare, nothing allocated, until what it holds changes.
    if( search_->query().line() != query_.line() ) {
        query_ = search_->query();
        again_ = false;
        // What it finds, noted with no row made: the rows made again only
        // when that differs from what they show (Jesse's log, Dec 29: each
        // key typed made every row again, 61 allocations and 44 ms).
        finding_.clear();
        if( !query_.empty() ) {
            for( std::size_t at = 0; at < cards_.size(); ++at ) {
                static_cast<void>(
                    settings_.card_found( cards_[at], query_, &cards_[at], finding_ ) );
            }
        }
        if( found_ != nullptr && !query_.empty() && finding_ == found_key_ ) {
            return;
        }
        show_found();
        return;
    }
    if( again_ ) {
        again_ = false;
        if( query_.empty() ) {
            make_rows();
        } else {
            show_found();
        }
    }
}

bool CardsView::clear_search()
{
    return search_->clear_search(); // shown at the next frame, never inside the press
}

void CardsView::show_found()
{
    if( found_ != nullptr ) {
        static_cast<void>( column_->remove_actor( *found_ ) );
        found_ = nullptr;
    }
    found_key_.clear();
    if( query_.empty() ) {
        if( parked_ != nullptr ) {
            static_cast<void>( column_->add(
                std::unique_ptr<gui::Widget>( static_cast<gui::Widget *>( parked_.release() ) ) ) );
        }
        make_rows();
        return;
    }
    if( parked_ == nullptr ) {
        parked_ = column_->remove_actor( *cards_box_ );
    }
    auto found = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
    found->set_padding( 0.0F );
    found->set_spacing( spacing );
    std::size_t cards_found = 0;
    for( std::size_t at = 0; at < cards_.size(); ++at ) {
        auto table = std::make_unique<gui::Table>();
        table->set_spacing( spacing );
        if( settings_.card_rows( cards_[at], *table, false, query_ ) == 0 ) {
            continue;
        }
        ++cards_found;
        // Tapped, the search clears and the card opens, whole.
        auto card = std::make_unique<gui::Card>( settings_.card_title( cards_[at] ), [this, at] {
            settings_.open_card_ = at;
            static_cast<void>( clear_search() );
        } );
        card->set_picture( settings_.card_icon( cards_[at] ) );
        static_cast<void>( found->add( std::move( card ) ) );
        static_cast<void>( found->add( std::move( table ) ) );
    }
    search_->set_found( cards_found ); // "nothing matches" when none
    found_ = &column_->add( std::move( found ) );
    found_key_.clear();
    for( std::size_t at = 0; at < cards_.size(); ++at ) {
        static_cast<void>( settings_.card_found( cards_[at], query_, &cards_[at], found_key_ ) );
    }
}

void CardsView::toggle( std::size_t at )
{
    open( at == settings_.open_card_ ? Settings::no_card : at );
}

void CardsView::open( std::size_t at )
{
    // The card tapped stays where it is: held at the next layout.
    anchor_ = Settings::no_card;
    if( at < shown_.size() && found_ == nullptr ) {
        anchor_ = at;
        anchor_y_ = y_in_view( *shown_[at] );
    }
    settings_.open_card_ = at < cards_.size() ? at : Settings::no_card;
    fold_open_ = false;
    make_rows();
    invalidate_layout();
}

float CardsView::y_in_view( const gui::Actor &actor ) const noexcept
{
    float y = 0.0F;
    for( const gui::Actor *at = &actor; at != nullptr && at != this; at = at->parent() ) {
        y += at->y();
    }
    return y;
}

void CardsView::hold_anchor() noexcept
{
    const std::size_t at = anchor_;
    anchor_ = Settings::no_card;
    if( at >= shown_.size() || found_ != nullptr ) {
        return;
    }
    // y grows down: a card risen by `drift` comes back as the content moves
    // down. Near the top there may be less scroll than it rose; then it
    // comes back as far as the scroll goes.
    const float drift = y_in_view( *shown_[at] ) - anchor_y_;
    if( std::abs( drift ) > 0.5F ) {
        pane_->set_scroll_y( pane_->scroll_y() + drift );
    }
}

void CardsView::show_card( std::size_t at )
{
    const Settings::CardRef card = cards_[at];
    std::string title = settings_.card_title( card );
    if( settings_.card_changed( card ) ) {
        title += "  \u2022"; // a dot: something in it is changed
    }
    shown_[at]->set_title( std::move( title ) );
    shown_[at]->set_lines( { settings_.card_line( card ) } );
}

void CardsView::make_rows()
{
    // The rows that were: gone with their slot's child, and every card's dot
    // brought up to date (a Reset, or a change in the open card).
    if( rows_ != nullptr ) {
        for( gui::LinearLayout *slot : slots_ ) {
            std::unique_ptr<gui::Actor> gone = slot->remove_actor( *rows_ );
            if( gone != nullptr ) {
                break;
            }
        }
        rows_ = nullptr;
        fold_ = nullptr;
    }
    for( std::size_t at = 0; at < cards_.size(); ++at ) {
        show_card( at );
    }
    const std::size_t at = settings_.open_card_;
    if( at >= cards_.size() ) {
        return;
    }
    const Settings::CardRef card = cards_[at];
    auto rows = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
    rows->set_padding( 0.0F );
    rows->set_spacing( spacing );

    // The Advanced fold only when it holds three or more (Android's rule):
    // fewer are shown with the rest.
    const std::size_t advanced = settings_.card_advanced( card );
    const bool folds = advanced >= 3;
    auto table = std::make_unique<gui::Table>();
    table->set_spacing( spacing );
    static_cast<void>( settings_.card_rows( card, *table, false, {} ) );
    if( !folds && advanced > 0 ) {
        static_cast<void>( settings_.card_rows( card, *table, true, {} ) );
    }
    static_cast<void>( rows->add( std::move( table ) ) );

    if( folds ) {
        auto &fold_button = static_cast<gui::Button &>( rows->add( std::make_unique<gui::Button>(
            std::format( "{} Advanced ({})", fold_open_ ? "\u25BE" : "\u25B8", advanced ) ) ) );
        auto fold = std::make_unique<gui::LinearLayout>( gui::Direction::vertical );
        fold->set_padding( 0.0F );
        fold_ = fold.get();
        static_cast<void>( rows->add( std::move( fold ) ) );
        fold_button.set_on_click( [this, card, &fold_button, advanced] {
            // Its rows made or dropped beside the button, never the button itself.
            fold_open_ = !fold_open_;
            fold_button.set_text(
                std::format( "{} Advanced ({})", fold_open_ ? "\u25BE" : "\u25B8", advanced ) );
            fold_->clear();
            if( fold_open_ ) {
                auto more = std::make_unique<gui::Table>();
                more->set_spacing( spacing );
                static_cast<void>( settings_.card_rows( card, *more, true, {} ) );
                static_cast<void>( fold_->add( std::move( more ) ) );
            }
        } );
        if( fold_open_ ) {
            auto more = std::make_unique<gui::Table>();
            more->set_spacing( spacing );
            static_cast<void>( settings_.card_rows( card, *more, true, {} ) );
            static_cast<void>( fold_->add( std::move( more ) ) );
        }
    }

    if( settings_.card_resets( card ) ) {
        auto &reset = static_cast<gui::Button &>( rows->add( std::make_unique<gui::Button>(
            std::format( "Reset {}", settings_.card_title( card ) ) ) ) );
        reset.set_on_click( [this, card] {
            settings_.reset_card( card );
            soon(); // its rows show the defaults, made after this press
        } );
    }
    rows_ = &slots_[at]->add( std::move( rows ) );
}

std::unique_ptr<gui::Widget> Settings::make_view()
{
    return std::make_unique<CardsView>( *this );
}

bool Settings::back_taken( void *context ) noexcept
{
    auto *settings = static_cast<Settings *>( context );
    if( settings == nullptr || settings->view_ == nullptr ) {
        return false;
    }
    if( settings->view_->clear_search() ) {
        return true; // the search first
    }
    if( settings->open_card_ == no_card ) {
        return false;
    }
    settings->view_->open( no_card );
    return true;
}

std::vector<Settings::CardRef> Settings::cards() const
{
    std::vector<CardRef> out;
    out.reserve( sections_.size() + 5 );
    const auto app = [&] {
        for( std::size_t at = 0; at < sections_.size(); ++at ) {
            out.push_back( { .kind = CardRef::Kind::app, .section = at } );
        }
    };
    const auto standard = [&] {
        if( has( standard_, StandardSettings::look ) ) {
            out.push_back( { .kind = CardRef::Kind::look, .section = 0 } );
        }
        if( has( standard_, StandardSettings::zoom ) ) {
            out.push_back( { .kind = CardRef::Kind::zoom, .section = 0 } );
        }
        if( has( standard_, StandardSettings::input ) ) {
            out.push_back( { .kind = CardRef::Kind::input, .section = 0 } );
        }
    };
    // The app's first ("The app's first", 2026-12-23), unless it asks otherwise.
    if( app_first_ ) {
        app();
        standard();
    } else {
        standard();
        app();
    }
    if( has( standard_, StandardSettings::plugins ) ) {
        out.push_back( { .kind = CardRef::Kind::plugins, .section = 0 } );
    }
    if( has( standard_, StandardSettings::preferences ) ) {
        out.push_back( { .kind = CardRef::Kind::preferences, .section = 0 } );
    }
    return out;
}

std::string Settings::card_id( CardRef card ) const
{
    switch( card.kind ) {
        case CardRef::Kind::look:
            return "look";
        case CardRef::Kind::zoom:
            return "zoom";
        case CardRef::Kind::input:
            return "input";
        case CardRef::Kind::plugins:
            return "plugins";
        case CardRef::Kind::preferences:
            return "preferences";
        case CardRef::Kind::app:
            break;
    }
    const SettingSection &section = sections_[card.section];
    if( !section.id.empty() ) {
        return std::string( section.id );
    }
    std::string id( section.title );
    for( char &c : id ) {
        c = c == ' ' ? '-' : static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    }
    return id;
}

std::vector<std::string> Settings::card_ids() const
{
    std::vector<std::string> out;
    for( const CardRef card : cards() ) {
        out.push_back( card_id( card ) );
    }
    return out;
}

bool Settings::open( std::string_view id )
{
    std::size_t at = no_card;
    if( !id.empty() ) {
        const std::vector<std::string> ids = card_ids();
        const auto found = std::ranges::find( ids, id );
        if( found == ids.end() ) {
            return false;
        }
        at = static_cast<std::size_t>( found - ids.begin() );
    }
    if( view_ != nullptr ) {
        view_->open( at );
    } else {
        open_card_ = at;
    }
    return true;
}

std::string Settings::card_title( CardRef card ) const
{
    switch( card.kind ) {
        case CardRef::Kind::look:
            return "Look";
        case CardRef::Kind::zoom:
            return "Zoom";
        case CardRef::Kind::input:
            return "Input";
        case CardRef::Kind::plugins:
            return "Plugins";
        case CardRef::Kind::preferences:
            return "Preferences";
        case CardRef::Kind::app:
            break;
    }
    return std::string( sections_[card.section].title );
}

gui::DrawablePtr Settings::card_icon( CardRef card ) const
{
    constexpr std::string_view plain = "md-square_rounded_outline";
    std::string_view name;
    switch( card.kind ) {
        case CardRef::Kind::look:
            name = "md-palette_outline";
            break;
        case CardRef::Kind::zoom:
            name = "md-magnify_plus_outline";
            break;
        case CardRef::Kind::input:
            name = "md-keyboard_outline";
            break;
        case CardRef::Kind::plugins:
            name = "md-puzzle_outline";
            break;
        case CardRef::Kind::preferences:
            name = "md-tune";
            break;
        case CardRef::Kind::app:
            name = sections_[card.section].icon;
            break;
    }
    gui::DrawablePtr icon = name.empty() ? nullptr : stage_.icon_named( name );
    return icon != nullptr ? icon : stage_.icon_named( plain );
}

std::vector<std::string> Settings::audit() const
{
    std::vector<std::string> out;
    for( const SettingSection &section : sections_ ) {
        const auto shown = static_cast<std::size_t>(
            std::ranges::count( section.entries, false, &SettingEntry::advanced ) );
        if( shown > most_card_settings ) {
            out.push_back( std::format( "{}: {} settings outside Advanced; {} is the most",
                                        section.title, shown, most_card_settings ) );
        }
    }
    return out;
}

std::string Settings::card_line( CardRef card ) const
{
    std::vector<std::string_view> names;
    std::vector<std::string> titles; // the plugins', which are made here
    switch( card.kind ) {
        case CardRef::Kind::look:
            names = { "Look", "Import a look", "Reduce motion" };
            break;
        case CardRef::Kind::zoom:
            names = { "Zoom", "Pinch to zoom", "Least", "Most" };
            break;
        case CardRef::Kind::input:
            names = { "Keyboard on start" };
            break;
        case CardRef::Kind::plugins:
            for( const PluginName &one : plugins() ) {
                titles.push_back( one.title );
            }
            names.assign( titles.begin(), titles.end() );
            names.emplace_back( "Import a plugin" );
            break;
        case CardRef::Kind::preferences:
            names = { "Export", "Import", "Reset all" };
            break;
        case CardRef::Kind::app:
            for( const SettingEntry &entry : sections_[card.section].entries ) {
                names.push_back( entry.label );
            }
            break;
    }
    // The first few, then "…": what is behind the card at a glance.
    constexpr std::size_t shown = 4;
    std::string line;
    for( std::size_t at = 0; at < names.size() && at < shown; ++at ) {
        line += at == 0 ? "" : ", ";
        line += names[at];
    }
    if( names.size() > shown ) {
        line += ", \u2026";
    }
    return line;
}

bool Settings::card_changed( CardRef card ) const
{
    const auto kept = [this]( std::string_view key ) {
        return preferences_.find( key ) != nullptr;
    };
    switch( card.kind ) {
        case CardRef::Kind::look:
            return kept( look_key ) || kept( reduce_motion_key );
        case CardRef::Kind::zoom:
            return kept( zoom_pinch ) || kept( zoom_least ) || kept( zoom_most );
        case CardRef::Kind::input:
            return kept( keyboard_on_start );
        case CardRef::Kind::plugins:
        case CardRef::Kind::preferences:
            return false;
        case CardRef::Kind::app:
            break;
    }
    return std::ranges::any_of( sections_[card.section].entries, [&]( const SettingEntry &entry ) {
        return entry.type != SettingType::action && kept( entry.key );
    } );
}

std::size_t Settings::card_advanced( CardRef card ) const
{
    if( card.kind != CardRef::Kind::app ) {
        return 0;
    }
    return static_cast<std::size_t>(
        std::ranges::count_if( sections_[card.section].entries,
                               []( const SettingEntry &entry ) { return entry.advanced; } ) );
}

bool Settings::card_resets( CardRef card ) const
{
    switch( card.kind ) {
        case CardRef::Kind::look:
        case CardRef::Kind::zoom:
        case CardRef::Kind::input:
            return true;
        case CardRef::Kind::plugins:
        case CardRef::Kind::preferences:
            return false;
        case CardRef::Kind::app:
            break;
    }
    return std::ranges::any_of( sections_[card.section].entries, []( const SettingEntry &entry ) {
        return entry.type != SettingType::action;
    } );
}

void Settings::reset_card( CardRef card )
{
    std::vector<std::string_view> keys;
    switch( card.kind ) {
        case CardRef::Kind::look:
            keys = { look_key, reduce_motion_key };
            break;
        case CardRef::Kind::zoom:
            keys = { zoom_pinch, zoom_least, zoom_most };
            break;
        case CardRef::Kind::input:
            keys = { keyboard_on_start };
            break;
        case CardRef::Kind::plugins:
        case CardRef::Kind::preferences:
            return;
        case CardRef::Kind::app: {
            const SettingSection &section = sections_[card.section];
            if( !section.plugin.empty() ) {
                static_cast<void>( reset_plugin( section.plugin ) );
                return;
            }
            for( const SettingEntry &entry : section.entries ) {
                if( entry.type != SettingType::action ) {
                    keys.push_back( entry.key );
                }
            }
            break;
        }
    }
    for( const std::string_view key : keys ) {
        static_cast<void>( preferences_.reset( key ) );
    }
    apply();
}

namespace
{

/// An app card's entries as its rows show them, each given to `show` (a
/// toggle may come more than once: `show` keeps it once): those in its
/// Advanced fold or the rest; in a search, the matches, and for a match its
/// toggle hides, the toggle. Settings::card_rows makes rows of them and
/// Settings::card_found only notes them.
template<typename Show>
void each_shown( const preferences::Preferences &kept, const SettingSection &section, bool advanced,
                 const text::Query &query, const Show &show )
{
    const bool searching = !query.empty();
    for( const SettingEntry &entry : section.entries ) {
        // In a search, its Advanced fold opens: every match shows.
        if( !searching && entry.advanced != advanced ) {
            continue;
        }
        if( searching ) {
            // The texts it is found by, in the frame's scratch: a search runs
            // at each key typed.
            const Arena::Scope working = scratch().scope();
            const std::span<std::string_view> texts =
                scratch().push<std::string_view>( 3 + entry.keywords.size() );
            texts[0] = entry.label;
            texts[1] = section.title;
            texts[2] = entry.describe;
            std::ranges::copy( entry.keywords, texts.begin() + 3 );
            if( !query.matches( texts ) ) {
                continue;
            }
        }
        // Shown only while its toggle is on (CleverKeys' gated settings): a
        // match hidden so leads to its toggle.
        if( !entry.shown_when.empty() ) {
            const SettingEntry *gate = kept.declared( entry.shown_when );
            if( gate != nullptr && gate->type == SettingType::toggle && !gate->get_bool( &kept ) ) {
                if( searching ) {
                    show( *gate );
                }
                continue;
            }
        }
        show( entry );
    }
}

/// One entry's row: an app's card's and a plugin's declared settings alike.
/// A toggle that `gates` other rows (their `shown_when`) has the open card
/// made again once it changes.
void entry_row( Settings &settings, Rows &rows, const SettingEntry &entry, CardsView *gates,
                bool searching )
{
    preferences::Preferences &kept = settings.preferences();
    // Its one line: under its row in a search, behind its ? otherwise
    // ("In search and behind ?", 2026-12-23).
    const auto described = [&rows, &entry, searching] {
        if( entry.describe.empty() ) {
            return;
        }
        if( searching ) {
            rows.line_under( entry.describe );
        } else {
            rows.marker( entry.describe );
        }
    };
    switch( entry.type ) {
        case SettingType::toggle: {
            auto &box = rows.across( std::make_unique<gui::CheckBox>( std::string( entry.label ),
                                                                      entry.get_bool( &kept ) ) );
            box.set_on_change( [&kept, &entry, gates]( bool on ) {
                static_cast<void>( entry.set_bool( kept, on ) );
                if( gates != nullptr ) {
                    gates->soon();
                }
            } );
            described();
            break;
        }
        case SettingType::number: {
            const double value = entry.get_number( &kept );
            auto shows =
                std::make_unique<gui::Label>( number_text( entry.label, value, entry.step ) );
            gui::Label *text = shows.get();
            auto &slider =
                rows.pair( std::move( shows ),
                           std::make_unique<gui::Slider>( static_cast<float>( entry.least ),
                                                          static_cast<float>( entry.most ),
                                                          static_cast<float>( value ) ) );
            slider.set_step( static_cast<float>( entry.step ) );
            slider.set_on_change( [&kept, &entry, text]( float now ) {
                static_cast<void>( entry.set_number( kept, now ) );
                text->set_text( number_text( entry.label, entry.get_number( &kept ), entry.step ) );
            } );
            described();
            break;
        }
        case SettingType::choice: {
            // What the app reads: a kept value that is no longer one of the
            // choices shows as the default, as the app takes it.
            const std::string_view now = entry.get_choice( &kept );
            std::vector<std::string> items( entry.choices.begin(), entry.choices.end() );
            const auto at = std::ranges::find( entry.choices, now );
            const std::size_t index = at == entry.choices.end()
                                          ? gui::Choice::none
                                          : static_cast<std::size_t>( at - entry.choices.begin() );
            auto &box = rows.pair( std::make_unique<gui::Label>( std::string( entry.label ) ),
                                   std::make_unique<gui::Choice>( std::move( items ), index ) );
            if( index == gui::Choice::none ) {
                box.set_placeholder( std::string( now ) ); // a default that is none of the choices
            }
            // The callback's context is void *; choice_changed only reads the entry.
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
            box.set_on_change( &choice_changed, const_cast<SettingEntry *>( &entry ) );
            described();
            break;
        }
        case SettingType::text: {
            auto &field = rows.pair( std::make_unique<gui::Label>( std::string( entry.label ) ),
                                     std::make_unique<gui::TextField>( entry.get_text( &kept ) ) );
            // The callback's context is void *; text_committed only reads the entry.
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
            field.set_on_commit( &text_committed, const_cast<SettingEntry *>( &entry ) );
            described();
            break;
        }
        case SettingType::action: {
            auto &button =
                rows.across( std::make_unique<gui::Button>( std::string( entry.label ) ) );
            button.set_on_click( [act = entry.act, context = entry.context] {
                if( act != nullptr ) {
                    act( context );
                }
            } );
            described();
            break;
        }
    }
}

} // namespace

bool Settings::card_found( CardRef card, const text::Query &query, const void *card_mark,
                           std::vector<const void *> &found ) const
{
    if( card.kind != CardRef::Kind::app ) {
        const std::string title = card_title( card );
        const std::string line = card_line( card );
        const std::array<std::string_view, 2> texts{ title, line };
        if( !query.matches( texts ) ) {
            return false;
        }
        found.push_back( card_mark );
        return true;
    }
    const std::size_t before = found.size();
    each_shown(
        preferences_, sections_[card.section], false, query,
        [&found, before]( const SettingEntry &entry ) {
            if( !std::ranges::contains( found.begin() + static_cast<std::ptrdiff_t>( before ),
                                        found.end(), &entry ) ) {
                found.push_back( &entry );
            }
        } );
    return found.size() != before;
}

std::size_t Settings::card_rows( CardRef card, gui::Table &table, bool advanced,
                                 const text::Query &query )
{
    Rows rows( table );
    const bool searching = !query.empty();
    // squared's own cards are small: in a search, all of a card's rows show
    // when its title or the name of one of its rows matches, none otherwise.
    if( searching && card.kind != CardRef::Kind::app ) {
        const std::string title = card_title( card );
        const std::string line = card_line( card );
        const std::array<std::string_view, 2> texts{ title, line };
        if( !query.matches( texts ) ) {
            return 0;
        }
        return card_rows( card, table, false, {} );
    }
    const std::size_t before = table.child_count();
    switch( card.kind ) {
        case CardRef::Kind::app: {
            const SettingSection &section = sections_[card.section];
            // What leads to an entry hidden by its toggle: the toggle, once.
            std::vector<const SettingEntry *> shown;
            each_shown( preferences_, section, advanced, query, [&]( const SettingEntry &entry ) {
                if( std::ranges::contains( shown, &entry ) ) {
                    return;
                }
                shown.push_back( &entry );
                const bool gates =
                    entry.type == SettingType::toggle &&
                    std::ranges::any_of( section.entries, [&entry]( const SettingEntry &other ) {
                        return other.shown_when == entry.key;
                    } );
                entry_row( *this, rows, entry, gates ? view_ : nullptr, searching );
            } );
            break;
        }
        case CardRef::Kind::look: {
            const std::vector<LookName> looks = this->looks();
            const std::string chosen = look().id;
            std::vector<std::string> titles;
            titles.reserve( looks.size() );
            std::size_t at = 0;
            for( const LookName &one : looks ) {
                if( one.id == chosen ) {
                    at = titles.size();
                }
                titles.push_back( one.title );
            }
            auto &box = rows.pair( std::make_unique<gui::Label>( "Look" ),
                                   std::make_unique<gui::Choice>( std::move( titles ), at ) );
            box.set_on_change( &look_changed, this );
            auto &take = rows.across( std::make_unique<gui::Button>( "Import a look..." ) );
            take.set_on_click( [this] { look_dialog(); } );
            auto &still = rows.across(
                std::make_unique<gui::CheckBox>( "Reduce motion", stage_.reduces_motion() ) );
            still.set_on_change( [this]( bool on ) {
                static_cast<void>( reduce_motion_entry.set_bool( preferences_, on ) );
                apply();
            } );
            break;
        }
        case CardRef::Kind::zoom: {
            // The zoom is the Stage's (kept as a pinch keeps it); the rest are
            // the preferences', applied as they change.
            auto zoom_text =
                std::make_unique<gui::Label>( number_text( "Zoom", stage_.zoom(), 1.0, "%" ) );
            gui::Label *zoom_label = zoom_text.get();
            auto &zoom =
                rows.pair( std::move( zoom_text ),
                           std::make_unique<gui::Slider>( static_cast<float>( stage_.zoom_least() ),
                                                          static_cast<float>( stage_.zoom_most() ),
                                                          static_cast<float>( stage_.zoom() ) ) );
            zoom.set_step( static_cast<float>( Stage::zoom_step ) );
            zoom.set_on_change( [this, zoom_label]( float value ) {
                stage_.set_zoom( static_cast<int>( std::lround( value ) ) );
                zoom_label->set_text( number_text( "Zoom", stage_.zoom(), 1.0, "%" ) );
            } );

            auto &pinch = rows.across(
                std::make_unique<gui::CheckBox>( "Pinch to zoom", stage_.pinch_zooms() ) );
            pinch.set_on_change( [this]( bool on ) {
                static_cast<void>( pinch_entry.set_bool( preferences_, on ) );
                apply();
            } );

            // Least and Most: the range; the zoom's slider keeps to it.
            const auto range_row = [this, &rows, &zoom, zoom_label](
                                       std::string_view label, std::string_view key, bool least ) {
                const int now = least ? stage_.zoom_least() : stage_.zoom_most();
                auto shows = std::make_unique<gui::Label>( number_text( label, now, 1.0, "%" ) );
                gui::Label *text = shows.get();
                auto &slider = rows.pair(
                    std::move( shows ),
                    std::make_unique<gui::Slider>( static_cast<float>( Stage::least_zoom ),
                                                   static_cast<float>( Stage::most_zoom ),
                                                   static_cast<float>( now ) ) );
                slider.set_step( static_cast<float>( Stage::zoom_step ) );
                gui::Slider *shown = &zoom;
                slider.set_on_change(
                    [this, label, key, least, text, shown, zoom_label]( float value ) {
                        // Never past the other end: least at most the most, and the other way.
                        int percent = static_cast<int>( std::lround( value ) );
                        percent = least ? std::min( percent, stage_.zoom_most() )
                                        : std::max( percent, stage_.zoom_least() );
                        const SettingEntry *entry = preferences_.declared( key );
                        if( entry != nullptr ) {
                            static_cast<void>( entry->set_number( preferences_, percent ) );
                        }
                        apply();
                        text->set_text( number_text( label, percent, 1.0, "%" ) );
                        shown->set_range( static_cast<float>( stage_.zoom_least() ),
                                          static_cast<float>( stage_.zoom_most() ) );
                        shown->set_value( static_cast<float>( stage_.zoom() ) );
                        zoom_label->set_text( number_text( "Zoom", stage_.zoom(), 1.0, "%" ) );
                    } );
            };
            range_row( "Least", zoom_least, true );
            range_row( "Most", zoom_most, false );
            break;
        }
        case CardRef::Kind::input: {
            auto &box = rows.across(
                std::make_unique<gui::CheckBox>( std::string( input_entries[0].label ),
                                                 input_entries[0].get_bool( &preferences_ ) ) );
            box.set_on_change( [this]( bool on ) {
                static_cast<void>( input_entries[0].set_bool( preferences_, on ) );
            } );
            break;
        }
        case CardRef::Kind::plugins: {
            for( PluginName &one : plugins() ) {
                // Its declared settings first, then its Remove.
                for( const SettingEntry *entry : declared_settings( one ) ) {
                    entry_row( *this, rows, *entry, nullptr, false );
                }
                const bool carries_library = !one.library.empty();
                auto &remove = rows.pair( std::make_unique<gui::Label>( std::move( one.title ) ),
                                          std::make_unique<gui::Button>( "Remove" ) );
                remove.set_on_click( [this, id = std::move( one.id )] {
                    static_cast<void>( forget_plugin( id ) );
                    static_cast<void>( stage_.replace<SettingsScreen>() );
                } );
                if( carries_library ) {
                    // A loaded library is never unloaded (sq.plugin): said before the Remove is pressed.
                    auto &note = rows.across( std::make_unique<gui::Label>(
                        "Its library stays in the app until the app starts again." ) );
                    note.set_overflow( gui::TextOverflow::wrap );
                    note.set_muted( true );
                }
            }
            auto &take = rows.across( std::make_unique<gui::Button>( "Import a plugin..." ) );
            take.set_on_click( [this] { plugin_dialog(); } );
            break;
        }
        case CardRef::Kind::preferences: {
            if( export_to_ != nullptr ) {
                auto &out = rows.across( std::make_unique<gui::Button>( "Export..." ) );
                out.set_on_click( [this] { transfer_dialog( true ); } );
            }
            if( import_from_ != nullptr ) {
                auto &in = rows.across( std::make_unique<gui::Button>( "Import..." ) );
                in.set_on_click( [this] { transfer_dialog( false ); } );
            }
            auto &reset = rows.across( std::make_unique<gui::Button>( "Reset all" ) );
            reset.set_on_click( [this] {
                static_cast<void>( preferences_.reset_all() );
                static_cast<void>( migrate() ); // the defaults are this version's
                apply();
                // Shown again from the defaults.
                static_cast<void>( stage_.replace<SettingsScreen>() );
            } );
            break;
        }
    }
    return table.child_count() - before;
}

void Settings::set_actions( std::span<const SettingEntry> actions ) noexcept
{
    actions_ = actions;
}

void Settings::set_app_first( bool first ) noexcept
{
    app_first_ = first;
}

void Settings::set_transfer( Transfer export_to, Transfer import_from, void *context ) noexcept
{
    export_to_ = export_to;
    import_from_ = import_from;
    transfer_context_ = context;
}

std::string Settings::export_name( std::string_view folder ) const
{
    const std::string_view app = app_id();
    const std::chrono::year_month_day day{ std::chrono::floor<std::chrono::days>(
        std::chrono::system_clock::now() ) };
    const std::string stem = std::format( "{}-preferences-{:%Y-%m-%d}", app, day );
    for( int n = 1;; ++n ) {
        std::string name = n == 1 ? stem + ".sq" : std::format( "{}-{}.sq", stem, n );
        std::error_code ec;
        if( folder.empty() ||
            !std::filesystem::exists( std::filesystem::path( folder ) / name, ec ) ) {
            return name;
        }
    }
}

void Settings::transfer_dialog( bool exporting )
{
    FileDialogOptions options;
    options.mode = exporting ? FileDialogMode::save : FileDialogMode::open;
    options.title = exporting ? "Export preferences" : "Import preferences";
    options.extensions = { ".sq" };
    // Shared storage, where they travel from (as sqterm's packages do), when there is one.
    options.folder = FileDialog::shared_folder( stage_ );
    if( exporting ) {
        options.name = export_name( options.folder );
    }
    options.chosen = exporting ? &Settings::exported : &Settings::imported;
    options.context = this;
    static_cast<void>( FileDialog::show( stage_, std::move( options ) ) );
}

void Settings::look_dialog()
{
    FileDialogOptions options;
    options.mode = FileDialogMode::open;
    options.title = "Import a look";
    options.extensions = { ".sq" };
    options.folder = FileDialog::shared_folder( stage_ );
    options.chosen = &Settings::look_picked;
    options.context = this;
    static_cast<void>( FileDialog::show( stage_, std::move( options ) ) );
}

void Settings::look_picked( void *context, std::string_view path ) noexcept
{
    auto *settings = static_cast<Settings *>( context );
    if( settings == nullptr || path.empty() ) {
        return; // cancelled
    }
    if( settings->import_look( std::filesystem::path( path ) ).has_value() ) {
        // Shown again, the new look in the box and chosen.
        static_cast<void>( settings->stage_.replace<SettingsScreen>() );
    }
}

void Settings::plugin_dialog()
{
    FileDialogOptions options;
    options.mode = FileDialogMode::open;
    options.title = "Import a plugin";
    options.extensions = { ".sq" };
    options.folder = FileDialog::shared_folder( stage_ );
    options.chosen = &Settings::plugin_picked;
    options.context = this;
    static_cast<void>( FileDialog::show( stage_, std::move( options ) ) );
}

void Settings::plugin_picked( void *context, std::string_view path ) noexcept
{
    auto *settings = static_cast<Settings *>( context );
    if( settings == nullptr || path.empty() ) {
        return; // cancelled
    }
    if( settings->import_plugin( std::filesystem::path( path ) ).has_value() ) {
        // Shown again, the new plugin listed.
        static_cast<void>( settings->stage_.replace<SettingsScreen>() );
    }
}

void Settings::exported( void *context, std::string_view path ) noexcept
{
    auto *settings = static_cast<Settings *>( context );
    if( settings == nullptr || path.empty() || settings->export_to_ == nullptr ) {
        return; // cancelled
    }
    static_cast<void>(
        settings->export_to_( settings->transfer_context_, settings->preferences_, path ) );
}

void Settings::imported( void *context, std::string_view path ) noexcept
{
    auto *settings = static_cast<Settings *>( context );
    if( settings == nullptr || path.empty() || settings->import_from_ == nullptr ) {
        return; // cancelled
    }
    if( settings->import_from_( settings->transfer_context_, settings->preferences_, path ) ) {
        static_cast<void>( settings->migrate() ); // kept by an older version, perhaps
        settings->apply();                        // every setting again
        static_cast<void>( settings->stage_.replace<SettingsScreen>() );
    }
}

void SettingsScreen::build( gui::LayoutWriter &root )
{
    root.add_custom( "settings_view" ).grow();
}

} // namespace sq
