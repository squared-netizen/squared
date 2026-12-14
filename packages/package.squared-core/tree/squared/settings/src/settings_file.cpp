// sq::SettingsFile (settings_file.cppm says what is here).

module sq.settings;

import std;
import sq.data;
import sq.files;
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

std::expected<SettingsFile, std::string> SettingsFile::parse( std::string_view json )
{
    const data::JsonParseResult parsed = data::parse_json( json );
    if( !parsed.has_value() ) {
        return std::unexpected( "settings: not JSON" );
    }
    const data::JsonValue *sections = parsed->find( "sections" );
    if( sections == nullptr || sections->array_if() == nullptr ) {
        return std::unexpected( std::string( "settings: no \"sections\" list" ) );
    }
    auto storage = std::make_shared<Storage>();
    std::size_t section_number = 0;
    for( const data::JsonValue &section : *sections->array_if() ) {
        ++section_number;
        const auto where = [&]( std::size_t entry ) {
            return std::format( "settings: section {}{}: ", section_number,
                                entry == 0 ? std::string() : std::format( ", entry {}", entry ) );
        };
        const data::JsonValue *list = section.find( "entries" );
        if( list == nullptr || list->array_if() == nullptr ) {
            return std::unexpected( where( 0 ) + "no \"entries\" list" );
        }
        std::vector<SettingEntry> &entries = storage->entries.emplace_back();
        std::size_t entry_number = 0;
        for( const data::JsonValue &item : *list->array_if() ) {
            ++entry_number;
            const std::string type = text_of( item.find( "type" ) );
            const std::string_view key = storage->keep( text_of( item.find( "key" ) ) );
            const std::string_view label = storage->keep( text_of( item.find( "label" ) ) );
            if( key.empty() ) {
                return std::unexpected( where( entry_number ) + "no \"key\"" );
            }
            const data::JsonValue *fallback = item.find( "default" );
            if( type == "toggle" ) {
                const bool *on = fallback != nullptr ? fallback->boolean_if() : nullptr;
                entries.push_back( SettingEntry::toggle( key, label, on != nullptr && *on ) );
            } else if( type == "number" ) {
                const auto least = number_of( item.find( "least" ) );
                const auto most = number_of( item.find( "most" ) );
                if( !least || !most || *least > *most ) {
                    return std::unexpected( where( entry_number ) +
                                            "a number needs \"least\" up to \"most\"" );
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
                    return std::unexpected( where( entry_number ) + "a choice needs \"choices\"" );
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
                return std::unexpected( where( entry_number ) + "type \"" + type +
                                        "\" is not toggle, number, choice or text" );
            }
        }
        storage->sections.push_back(
            { .title = storage->keep( text_of( section.find( "title" ) ) ), .entries = entries } );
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

Settings *start_settings( Stage &stage, std::string_view app_id, StandardSettings standard,
                          std::string *file_error )
{
    // One each, for the process: the Settings keeps views into the file and
    // a reference to the preferences.
    static std::optional<preferences::Preferences> kept;
    static std::optional<Settings> settings;
    static std::optional<SettingsFile> file;
    if( settings ) {
        return &*settings;
    }
    files::FileSystem *files = stage.files();
    if( files == nullptr ) {
        return nullptr;
    }
    auto opened = preferences::Preferences::open( *files, app_id );
    if( !opened.has_value() ) {
        return nullptr;
    }
    kept.emplace( std::move( *opened ) );
    settings.emplace( stage, *kept, standard );
    if( files->exists( files::FileType::Internal, settings_file_path ) ) {
        const files::FileReadResult read =
            files->read( files::FileType::Internal, settings_file_path );
        auto parsed = read.has_value()
                          ? SettingsFile::parse( std::string_view(
                                reinterpret_cast<const char *>( read->data() ), read->size() ) )
                          : std::expected<SettingsFile, std::string>(
                                std::unexpected( "settings: settings.json did not read" ) );
        if( parsed ) {
            file.emplace( std::move( *parsed ) );
            if( !file->add_to( *settings ) && file_error != nullptr ) {
                *file_error = "settings: more sections than Settings::max_sections";
            }
        } else if( file_error != nullptr ) {
            *file_error = parsed.error();
        }
    }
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
