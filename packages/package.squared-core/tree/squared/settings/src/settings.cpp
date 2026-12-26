// sq::Settings and the Settings screen's view (settings.cppm says what is here).

module sq.settings;

import std;
import sq.data;
import sq.dialogs;
import sq.files;
import sq.gui;
import sq.preferences;
import sq.stage;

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

        void heading( std::string_view title )
        {
            table_.row();
            table_.add( std::make_unique<gui::Label>( std::string( title ) ) )
                .column_span( 2 )
                .fill_x()
                .pad( 6.0F );
        }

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

// A setting's value, read and kept: what the screen and the app both use.

bool SettingEntry::get_bool( const preferences::Preferences *preferences ) const noexcept
{
    const bool start = fallback != 0.0;
    return preferences != nullptr ? preferences->get_bool( key, start ) : start;
}

double SettingEntry::get_number( const preferences::Preferences *preferences ) const noexcept
{
    const double kept =
        preferences != nullptr ? preferences->get_number( key, fallback ) : fallback;
    // A kept NaN would pass through clamp: it reads as the default.
    return std::isnan( kept ) ? fallback : std::clamp( kept, least, std::max( least, most ) );
}

std::string_view
SettingEntry::get_choice( const preferences::Preferences *preferences ) const noexcept
{
    const data::JsonValue *kept = preferences != nullptr ? preferences->find( key ) : nullptr;
    const std::string *text = kept != nullptr ? kept->string_if() : nullptr;
    if( text != nullptr ) {
        const auto at = std::ranges::find( choices, std::string_view( *text ) );
        if( at != choices.end() ) {
            return *at;
        }
    }
    return text_fallback;
}

std::string SettingEntry::get_text( const preferences::Preferences *preferences ) const
{
    return preferences != nullptr ? preferences->get_text( key, text_fallback )
                                  : std::string( text_fallback );
}

preferences::PreferencesResult SettingEntry::set_bool( preferences::Preferences &preferences,
                                                       bool on ) const
{
    if( on == ( fallback != 0.0 ) ) {
        return preferences.reset( key );
    }
    return preferences.set( key, data::JsonValue( on ) );
}

preferences::PreferencesResult SettingEntry::set_number( preferences::Preferences &preferences,
                                                         double value ) const
{
    if( std::isnan( value ) ) {
        return preferences.reset( key );
    }
    double kept = std::clamp( value, least, std::max( least, most ) );
    if( step >= 1.0 ) {
        kept = std::round( kept );
    }
    if( kept == fallback ) {
        return preferences.reset( key );
    }
    if( step >= 1.0 ) {
        return preferences.set( key, data::JsonValue( static_cast<std::int64_t>( kept ) ) );
    }
    return preferences.set( key, data::JsonValue( kept ) );
}

preferences::PreferencesResult SettingEntry::set_choice( preferences::Preferences &preferences,
                                                         std::size_t index ) const
{
    if( index >= choices.size() || choices[index] == text_fallback ) {
        return preferences.reset( key );
    }
    return preferences.set( key, data::JsonValue( std::string( choices[index] ) ) );
}

preferences::PreferencesResult SettingEntry::set_text( preferences::Preferences &preferences,
                                                       std::string_view text ) const
{
    if( text == text_fallback ) {
        return preferences.reset( key );
    }
    return preferences.set( key, data::JsonValue( std::string( text ) ) );
}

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
    for( const SettingSection &section : sections() ) {
        for( const SettingEntry &entry : section.entries ) {
            if( entry.type != SettingType::action && entry.key == key ) {
                return &entry;
            }
        }
    }
    return nullptr;
}

bool Settings::add( SettingSection section ) noexcept
{
    if( count_ == max_sections ) {
        return false;
    }
    for( const SettingEntry &entry : section.entries ) {
        if( entry.type != SettingType::action && !section.owns( entry.key ) ) {
            return false; // an action keeps no key
        }
    }
    sections_[count_++] = section;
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
        stage_.set_reduce_motion( preferences_.get_bool( reduce_motion_key, false ) );
    }
    if( !has( standard_, StandardSettings::zoom ) ) {
        return;
    }
    const auto least = preferences_.get_integer( zoom_least, Stage::least_zoom );
    const auto most = preferences_.get_integer( zoom_most, Stage::most_zoom );
    stage_.set_zoom_range( static_cast<int>( std::clamp<std::int64_t>( least, 0, 1000 ) ),
                           static_cast<int>( std::clamp<std::int64_t>( most, 0, 1000 ) ) );
    stage_.pinch_zoom( preferences_.get_bool( zoom_pinch, true ) );
}

std::unique_ptr<gui::Widget> Settings::make_view()
{
    auto table = std::make_unique<gui::Table>();
    table->set_padding( padding );
    table->set_spacing( spacing );
    Rows rows( *table );

    // Back to the screen it was opened over, as the system's back does.
    auto &back = rows.across( std::make_unique<gui::Button>( "Back" ) );
    back.set_on_click( [this] { static_cast<void>( stage_.back() ); } );

    // The place it was opened from's own buttons (a game's Quit to title), first.
    for( const SettingEntry &action : actions_ ) {
        if( action.type != SettingType::action ) {
            continue;
        }
        auto &button = rows.across( std::make_unique<gui::Button>( std::string( action.label ) ) );
        button.set_on_click( [act = action.act, context = action.context] {
            if( act != nullptr ) {
                act( context );
            }
        } );
    }

    // One entry's row: the app's sections' and a plugin's declared settings alike.
    const auto entry_row = [this, &rows]( const SettingEntry &entry ) {
        switch( entry.type ) {
            case SettingType::toggle: {
                auto &box = rows.across( std::make_unique<gui::CheckBox>(
                    std::string( entry.label ), entry.get_bool( &preferences_ ) ) );
                box.set_on_change( [this, &entry]( bool on ) {
                    static_cast<void>( entry.set_bool( preferences_, on ) );
                } );
                break;
            }
            case SettingType::number: {
                const double value = entry.get_number( &preferences_ );
                auto shows =
                    std::make_unique<gui::Label>( number_text( entry.label, value, entry.step ) );
                gui::Label *text = shows.get();
                auto &slider =
                    rows.pair( std::move( shows ),
                               std::make_unique<gui::Slider>( static_cast<float>( entry.least ),
                                                              static_cast<float>( entry.most ),
                                                              static_cast<float>( value ) ) );
                slider.set_step( static_cast<float>( entry.step ) );
                slider.set_on_change( [this, &entry, text]( float now ) {
                    static_cast<void>( entry.set_number( preferences_, now ) );
                    text->set_text(
                        number_text( entry.label, entry.get_number( &preferences_ ), entry.step ) );
                } );
                break;
            }
            case SettingType::choice: {
                // What the app reads: a kept value that is no longer one of
                // the choices shows as the default, as the app takes it.
                const std::string_view now = entry.get_choice( &preferences_ );
                std::vector<std::string> items( entry.choices.begin(), entry.choices.end() );
                const auto at = std::ranges::find( entry.choices, now );
                const std::size_t index =
                    at == entry.choices.end()
                        ? gui::Choice::none
                        : static_cast<std::size_t>( at - entry.choices.begin() );
                auto &box = rows.pair( std::make_unique<gui::Label>( std::string( entry.label ) ),
                                       std::make_unique<gui::Choice>( std::move( items ), index ) );
                if( index == gui::Choice::none ) {
                    box.set_placeholder(
                        std::string( now ) ); // a default that is none of the choices
                }
                // The callback's context is void *; choice_changed only reads the entry.
                // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
                box.set_on_change( &choice_changed, const_cast<SettingEntry *>( &entry ) );
                break;
            }
            case SettingType::text: {
                auto &field = rows.pair(
                    std::make_unique<gui::Label>( std::string( entry.label ) ),
                    std::make_unique<gui::TextField>( entry.get_text( &preferences_ ) ) );
                // The callback's context is void *; text_committed only reads the entry.
                // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
                field.set_on_commit( &text_committed, const_cast<SettingEntry *>( &entry ) );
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
                break;
            }
        }
    };

    // Squared's sections: Look, Zoom and Input.
    const auto standard_rows = [&] {
        if( has( standard_, StandardSettings::look ) ) {
            rows.heading( "Look" );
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
                static_cast<void>( preferences_.set( reduce_motion_key, data::JsonValue( on ) ) );
                apply();
            } );
        }

        if( has( standard_, StandardSettings::zoom ) ) {
            rows.heading( "Zoom" );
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
                static_cast<void>( preferences_.set( zoom_pinch, data::JsonValue( on ) ) );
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
                        static_cast<void>( preferences_.set(
                            key, data::JsonValue( static_cast<std::int64_t>( percent ) ) ) );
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
        }

        if( has( standard_, StandardSettings::input ) ) {
            rows.heading( "Input" );
            auto &keyboard = rows.across( std::make_unique<gui::CheckBox>(
                "Keyboard on start", preferences_.get_bool( keyboard_on_start, false ) ) );
            keyboard.set_on_change( [this]( bool on ) {
                static_cast<void>( preferences_.set( keyboard_on_start, data::JsonValue( on ) ) );
            } );
        }
    };

    // The app's sections, each a heading and its rows.
    const auto app_rows = [&] {
        for( const SettingSection &section : sections() ) {
            rows.heading( section.title );
            for( const SettingEntry &entry : section.entries ) {
                entry_row( entry );
            }
            if( !section.plugin.empty() ) {
                // A plugin's settings reset alone, the app's and other plugins' kept.
                auto &reset = rows.across(
                    std::make_unique<gui::Button>( std::format( "Reset {}", section.title ) ) );
                reset.set_on_click( [this, id = section.plugin] {
                    static_cast<void>( reset_plugin( id ) );
                    static_cast<void>( stage_.replace<SettingsScreen>() );
                } );
            }
        }
    };

    // The app's first when it asks (a game's settings before squared's look).
    if( app_first_ ) {
        app_rows();
        standard_rows();
    } else {
        standard_rows();
        app_rows();
    }

    if( has( standard_, StandardSettings::plugins ) ) {
        rows.heading( "Plugins" );
        for( PluginName &one : plugins() ) {
            // Its declared settings first, then its Remove.
            for( const SettingEntry *entry : declared_settings( one ) ) {
                entry_row( *entry );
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
    }

    if( has( standard_, StandardSettings::preferences ) ) {
        rows.heading( "Preferences" );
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
    }

    auto pane = std::make_unique<gui::ScrollPane>();
    pane->set_content( std::move( table ) );
    return pane;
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
