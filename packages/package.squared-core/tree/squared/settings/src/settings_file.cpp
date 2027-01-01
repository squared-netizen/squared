// sq::SettingsFile (settings_file.cppm says what is here).

module sq.settings;

import std;
import sq.data;
import sq.files;
import sq.gui;
import sq.preferences;
import sq.stage;

namespace sq
{

struct SettingsFile::Storage
{
        std::deque<std::string> texts;                     ///< labels, keys, titles
        std::deque<std::vector<std::string_view>> choices; ///< each choice entry's
        std::deque<std::vector<SettingEntry>> entries;     ///< each section's
        std::vector<SettingSection> sections;

        std::string_view keep( std::string text )
        {
            return texts.emplace_back( std::move( text ) );
        }
        /// A text kept only when there is one: most entries have no line.
        std::string_view keep_any( std::string text )
        {
            return text.empty() ? std::string_view{} : keep( std::move( text ) );
        }
};

namespace
{

[[nodiscard]] std::optional<double> number_of( const data::JsonValue *value ) noexcept
{
    if( value == nullptr ) {
        return std::nullopt;
    }
    if( const double *real = value->real_if() ) {
        return *real;
    }
    if( const std::int64_t *whole = value->signed_integer_if() ) {
        return static_cast<double>( *whole );
    }
    if( const std::uint64_t *whole = value->unsigned_integer_if() ) {
        return static_cast<double>( *whole );
    }
    return std::nullopt;
}

[[nodiscard]] std::string text_of( const data::JsonValue *value )
{
    const std::string *text = value != nullptr ? value->string_if() : nullptr;
    return text != nullptr ? *text : std::string{};
}

} // namespace

errors::Result<SettingsFile, SettingsErrorCode> SettingsFile::parse( std::string_view json )
{
    const data::JsonParseResult parsed = data::parse_json( json );
    if( !parsed.has_value() ) {
        return std::unexpected( SettingsError{ SettingsErrorCode::NotJson,
                                               static_cast<std::int32_t>( parsed.error().code ),
                                               parsed.error().at } );
    }
    // "cards" (docs/plans/settings-cards.md), or "sections", their name before.
    const data::JsonValue *sections = parsed->find( "cards" );
    if( sections == nullptr ) {
        sections = parsed->find( "sections" );
    }
    if( sections == nullptr || sections->array_if() == nullptr ) {
        return std::unexpected( SettingsError{ SettingsErrorCode::NoSections } );
    }
    auto storage = std::make_shared<Storage>();
    // Each key once in the file: two entries on one key would show two
    // values for one setting, and the app would read one of them.
    std::vector<std::string_view> keys;
    std::size_t section_number = 0;
    for( const data::JsonValue &section : *sections->array_if() ) {
        ++section_number;
        const auto where = [&]( SettingsErrorCode code, std::size_t entry ) {
            return std::unexpected(
                SettingsError{ code, 0, settings_at( section_number, entry ) } );
        };
        const data::JsonValue *list = section.find( "entries" );
        if( list == nullptr || list->array_if() == nullptr ) {
            return where( SettingsErrorCode::NoEntries, 0 );
        }
        // A plugin's section: its keys under plugin.<id>., as Settings::add keeps them.
        const SettingSection owner{ .title = {},
                                    .entries = {},
                                    .plugin =
                                        storage->keep( text_of( section.find( "plugin" ) ) ) };
        std::vector<SettingEntry> &entries = storage->entries.emplace_back();
        std::size_t entry_number = 0;
        for( const data::JsonValue &item : *list->array_if() ) {
            ++entry_number;
            const std::string type = text_of( item.find( "type" ) );
            const std::string_view key = storage->keep( text_of( item.find( "key" ) ) );
            const std::string_view label = storage->keep( text_of( item.find( "label" ) ) );
            if( key.empty() ) {
                return where( SettingsErrorCode::NoKey, entry_number );
            }
            if( std::ranges::contains( keys, key ) ) {
                return where( SettingsErrorCode::DuplicateKey, entry_number );
            }
            if( !owner.owns( key ) ) {
                return where( SettingsErrorCode::NotItsKey, entry_number );
            }
            keys.push_back( key );
            const data::JsonValue *fallback = item.find( "default" );
            if( type == "toggle" ) {
                const bool *on = fallback != nullptr ? fallback->boolean_if() : nullptr;
                entries.push_back( SettingEntry::toggle( key, label, on != nullptr && *on ) );
            } else if( type == "number" ) {
                const auto least = number_of( item.find( "least" ) );
                const auto most = number_of( item.find( "most" ) );
                if( !least || !most || *least > *most ) {
                    return where( SettingsErrorCode::NumberRange, entry_number );
                }
                const double step = number_of( item.find( "step" ) ).value_or( 1.0 );
                const double start =
                    std::clamp( number_of( fallback ).value_or( *least ), *least, *most );
                entries.push_back( SettingEntry::number( key, label, *least, *most,
                                                         step > 0.0 ? step : 1.0, start ) );
            } else if( type == "choice" ) {
                const data::JsonValue *choices = item.find( "choices" );
                if( choices == nullptr || choices->array_if() == nullptr ||
                    choices->array_if()->empty() ) {
                    return where( SettingsErrorCode::NoChoices, entry_number );
                }
                std::vector<std::string_view> &kept = storage->choices.emplace_back();
                for( const data::JsonValue &choice : *choices->array_if() ) {
                    kept.push_back( storage->keep( text_of( &choice ) ) );
                }
                std::string start = text_of( fallback );
                if( !std::ranges::contains( kept, std::string_view( start ) ) ) {
                    start = std::string( kept.front() ); // one of them, the first
                }
                entries.push_back(
                    SettingEntry::choice( key, label, kept, storage->keep( std::move( start ) ) ) );
            } else if( type == "text" ) {
                entries.push_back(
                    SettingEntry::text( key, label, storage->keep( text_of( fallback ) ) ) );
            } else {
                return where( SettingsErrorCode::UnknownType, entry_number );
            }
            // What search finds it by, its Advanced fold, and the toggle that shows it.
            SettingEntry &made = entries.back();
            made.describe = storage->keep_any( text_of( item.find( "describe" ) ) );
            made.shown_when = storage->keep_any( text_of( item.find( "shown_when" ) ) );
            const data::JsonValue *advanced = item.find( "advanced" );
            made.advanced =
                advanced != nullptr && advanced->boolean_if() != nullptr && *advanced->boolean_if();
            const data::JsonValue *words = item.find( "keywords" );
            if( words != nullptr && words->array_if() != nullptr ) {
                std::vector<std::string_view> &kept = storage->choices.emplace_back();
                for( const data::JsonValue &word : *words->array_if() ) {
                    kept.push_back( storage->keep( text_of( &word ) ) );
                }
                made.keywords = kept;
            }
        }
        storage->sections.push_back(
            { .title = storage->keep( text_of( section.find( "title" ) ) ),
              .entries = entries,
              .plugin = owner.plugin,
              .id = storage->keep_any( text_of( section.find( "id" ) ) ),
              .icon = storage->keep_any( text_of( section.find( "icon" ) ) ) } );
    }
    SettingsFile file;
    file.storage_ = std::move( storage );
    return file;
}

std::span<const SettingSection> SettingsFile::sections() const noexcept
{
    return storage_ != nullptr ? std::span<const SettingSection>( storage_->sections )
                               : std::span<const SettingSection>{};
}

namespace
{

/// Whether `section` names a key another setting already declares.
bool declares_again( const preferences::Preferences &kept, const SettingSection &section ) noexcept
{
    return std::ranges::any_of( section.entries, [&kept]( const SettingEntry &entry ) {
        const SettingEntry *there = kept.declared( entry.key );
        return entry.type != SettingType::action && there != nullptr && there != &entry;
    } );
}

} // namespace

Settings *start_settings( Stage &stage, std::string_view app_id, const SettingsStart &start )
{
    SettingsError *const file_error = start.file_error;
    // One each, for the process: the Settings keeps views into the file and
    // a reference to the preferences.
    static std::optional<preferences::Preferences> kept;
    static std::optional<Settings> settings;
    static std::optional<SettingsFile> file;
    files::FileSystem *files = stage.files();
    if( settings ) {
        // A later activity in the same process (Android ends one and starts
        // another, the process kept): its file system, not the one the
        // preferences were opened with, which went with the old activity
        // (sqIDE crashed reading through it, Dec 2026).
        if( files != nullptr && kept ) {
            kept->use_files( *files );
        }
        // The Stage's custom types went with the old activity (App::shut_down
        // clears them): without its node the Settings screen showed "no custom
        // type settings_view".
        settings->register_view();
        return &*settings;
    }
    // With no preferences there are no Settings to apply a look: a game's own
    // is set all the same (any other app's, the Stage has from the start).
    const auto without = [&]() -> Settings * {
        if( const gui::BuiltInLook *own = gui::find_built_in_look( start.game_look ) ) {
            stage.set_look( own->tokens() );
        }
        return nullptr;
    };
    if( files == nullptr ) {
        return without();
    }
    auto opened = preferences::Preferences::open( *files, app_id );
    if( !opened.has_value() ) {
        return without();
    }
    kept.emplace( std::move( *opened ) );
    preferences::set_current( &*kept ); // what app code reads its settings through
    // A later window with squared_main not run again (an app kept running,
    // as sqIDE is): its files too, not the gone window's (sqIDE crashed
    // reading through them, 2026-12-29, after leaving it and coming back).
    static_cast<void>( stage.on_files_moved(
        []( void *context, files::FileSystem &moved ) noexcept {
            static_cast<preferences::Preferences *>( context )->use_files( moved );
        },
        &*kept ) );
    settings.emplace( stage, *kept );
    if( !start.game_look.empty() ) {
        static_cast<void>( settings->set_game_look( start.game_look ) );
    }
    settings->set_version( start.version, start.migrate );
    for( const SettingSection &section : start.sections ) {
        if( !settings->add( section ) ) {
            if( file_error != nullptr ) {
                *file_error = { settings->sections().size() == Settings::max_sections
                                    ? SettingsErrorCode::TooManySections
                                : declares_again( *kept, section ) ? SettingsErrorCode::DuplicateKey
                                                                   : SettingsErrorCode::NotItsKey };
            }
            break;
        }
    }
    if( files->exists( files::FileType::Internal, settings_file_path ) ) {
        const files::FileReadResult read =
            files->read( files::FileType::Internal, settings_file_path );
        auto parsed =
            read.has_value()
                ? SettingsFile::parse( std::string_view(
                      reinterpret_cast<const char *>( read->data() ), read->size() ) )
                : errors::Result<SettingsFile, SettingsErrorCode>( std::unexpected(
                      SettingsError{ SettingsErrorCode::Unreadable, read.error().system } ) );
        if( parsed.has_value() ) {
            file.emplace( std::move( *parsed ) );
            if( !file->add_to( *settings ) && file_error != nullptr ) {
                *file_error = { SettingsErrorCode::TooManySections };
            }
        } else if( file_error != nullptr ) {
            *file_error = parsed.error();
        }
    }
    static_cast<void>( settings->migrate() ); // before anything reads them
    settings->apply();
    static_cast<void>( stage.add<SettingsScreen>() ); // by its name, so Android keeps it
    return &*settings;
}

bool SettingsFile::add_to( Settings &settings ) const noexcept
{
    for( const SettingSection &section : sections() ) {
        if( !settings.add( section ) ) {
            return false;
        }
    }
    return true;
}

} // namespace sq
