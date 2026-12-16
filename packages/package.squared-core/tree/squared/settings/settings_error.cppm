export module sq.settings:settings_error;

export import sq.errors;
import std;

export namespace sq
{

/** @brief Why an app's settings file was left out; `None` when it was not. */
enum class SettingsErrorCode : std::uint8_t {
    None,
    /// settings.json is in the assets but did not read: `system` holds the errno.
    Unreadable,
    /// Not JSON: `system` holds the JsonErrorCode, `at` the byte.
    NotJson,
    /// No "sections" list.
    NoSections,
    /// A section has no "entries" list: `at` is its place (settings_place).
    NoEntries,
    /// An entry has no "key": `at` is its place.
    NoKey,
    /// A number entry without "least" up to "most": `at` is its place.
    NumberRange,
    /// A choice entry without "choices": `at` is its place.
    NoChoices,
    /// An entry's "type" is not toggle, number, choice or text: `at` is its place.
    UnknownType,
    /// More sections than Settings::max_sections: `at` is the first left out.
    TooManySections,
    /// A key a section before it already declared: `at` is the second one's place.
    DuplicateKey,
    /// A key that is not its section's: a plugin's not under `plugin.<id>.`, or another's there (`at` is its place).
    NotItsKey,
};

/** @brief Fixed text for `code` (what `SettingsError::what()` gives). */
[[nodiscard]] constexpr const char *describe( SettingsErrorCode code ) noexcept
{
    switch( code ) {
        case SettingsErrorCode::None:
            return "no error";
        case SettingsErrorCode::Unreadable:
            return "settings: settings.json did not read";
        case SettingsErrorCode::NotJson:
            return "settings: not JSON";
        case SettingsErrorCode::NoSections:
            return "settings: no \"sections\" list";
        case SettingsErrorCode::NoEntries:
            return "settings: a section has no \"entries\" list";
        case SettingsErrorCode::NoKey:
            return "settings: an entry has no \"key\"";
        case SettingsErrorCode::NumberRange:
            return "settings: a number needs \"least\" up to \"most\"";
        case SettingsErrorCode::NoChoices:
            return "settings: a choice needs \"choices\"";
        case SettingsErrorCode::UnknownType:
            return "settings: a type is not toggle, number, choice or text";
        case SettingsErrorCode::TooManySections:
            return "settings: more sections than Settings::max_sections";
        case SettingsErrorCode::DuplicateKey:
            return "settings: a key is declared twice";
        case SettingsErrorCode::NotItsKey:
            return "settings: a key is not its section's (a plugin's keys are under plugin.<id>.)";
    }
    return "settings: unknown error";
}

/** @brief What went wrong: sq.errors' shape (12 bytes, owns nothing). */
using SettingsError = errors::Error<SettingsErrorCode>;

/** @brief Where in the file, both from 1; `entry` 0 for the section itself. */
struct SettingsPlace
{
        std::uint32_t section = 0;
        std::uint32_t entry = 0;
};

/** @brief `at` for a place: the section in the high 16 bits, the entry in the low (each saturated). */
[[nodiscard]] constexpr std::uint32_t settings_at( std::size_t section, std::size_t entry ) noexcept
{
    constexpr std::size_t most = 0xFFFFU;
    return static_cast<std::uint32_t>( ( std::min( section, most ) << 16U ) |
                                       std::min( entry, most ) );
}

/**
 * @brief The place an error's `at` names, for showing it ("section 1,
 * entry 2"). Worked out when shown, not kept. Only the codes that say `at`
 * is a place have one; the rest give {0, 0}.
 */
[[nodiscard]] constexpr SettingsPlace settings_place( const SettingsError &error ) noexcept
{
    switch( error.code ) {
        case SettingsErrorCode::NoEntries:
        case SettingsErrorCode::NoKey:
        case SettingsErrorCode::NumberRange:
        case SettingsErrorCode::NoChoices:
        case SettingsErrorCode::UnknownType:
        case SettingsErrorCode::DuplicateKey:
        case SettingsErrorCode::NotItsKey:
            return { error.at >> 16U, error.at & 0xFFFFU };
        default:
            return {};
    }
}

} // namespace sq
