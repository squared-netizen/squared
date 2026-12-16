export module sq.preferences:preferences_error;

export import sq.errors;
import std;

export namespace sq::preferences
{

/**
 * @brief Why a preferences call failed; `None` when it did not. Where the
 * system gave a number, `system` holds it (errno, or std::error_code's
 * value); where sqcart refused, `system` holds its `cart::Code` and `at`
 * its `at`; where JSON did, `system` holds the JsonErrorCode and `at` the
 * byte.
 */
enum class PreferencesErrorCode : std::uint8_t {
    None,
    /// A folder of the preferences could not be made: errno.
    MakeFolderFailed,
    /// The manifest could not be written: errno.
    ManifestWriteFailed,
    /// The manifest could not be read: errno.
    ManifestReadFailed,
    /// The folder, or the cartridge imported, is not a preferences cartridge.
    NotPreferences,
    /// settings.json could not be read: errno.
    SettingsReadFailed,
    /// settings.json is not one JSON object: the JsonErrorCode and byte (0, 0 when it is JSON but not an object).
    InvalidSettings,
    /// The settings could not be written as JSON: the JsonErrorCode.
    SettingsNotJson,
    /// settings.json could not be written: errno.
    SettingsWriteFailed,
    /// A setting's key is empty.
    InvalidKey,
    /// A file's name escapes the tree, or names SQ-INF.
    InvalidName,
    /// One of the app's files could not be written: errno.
    FileWriteFailed,
    /// One of the app's files could not be removed: errno.
    FileRemoveFailed,
    /// The preferences' folder has no path on this platform.
    NoPlatformPath,
    /// The export could not be packed: sqcart's code and `at`.
    PackFailed,
    /// The export could not be renamed over the cartridge: the error_code's value.
    RenameFailed,
    /// The import's staging folder could not be cleared.
    StagingNotCleared,
    /// The cartridge imported could not be read: sqcart's code and `at`.
    ExplodeFailed,
    /// The cartridge imported is another app's preferences.
    AnotherApp,
    /// The folder now there could not be moved aside, or the old one cleared: the error_code's value.
    MoveAsideFailed,
    /// The imported folder could not be moved in (the old one is put back): the error_code's value.
    MoveInFailed,
    /// A merge's files could not be copied in: the error_code's value.
    CopyInFailed,
    /// The cartridge kept is not of the kind asked for, or has no manifest.
    WrongKind,
    /// The cartridge kept has no id fit to name a folder (a-z, 0-9, '.', '-', '_').
    InvalidId,
};

/** @brief Fixed text for `code` (what `PreferencesError::what()` gives). */
[[nodiscard]] constexpr const char *describe( PreferencesErrorCode code ) noexcept
{
    switch( code ) {
        case PreferencesErrorCode::None:
            return "no error";
        case PreferencesErrorCode::MakeFolderFailed:
            return "preferences: a folder could not be made";
        case PreferencesErrorCode::ManifestWriteFailed:
            return "preferences: the manifest could not be written";
        case PreferencesErrorCode::ManifestReadFailed:
            return "preferences: the manifest could not be read";
        case PreferencesErrorCode::NotPreferences:
            return "preferences: not a preferences cartridge";
        case PreferencesErrorCode::SettingsReadFailed:
            return "preferences: settings.json could not be read";
        case PreferencesErrorCode::InvalidSettings:
            return "preferences: settings.json is not one JSON object";
        case PreferencesErrorCode::SettingsNotJson:
            return "preferences: the settings could not be written as JSON";
        case PreferencesErrorCode::SettingsWriteFailed:
            return "preferences: settings.json could not be written";
        case PreferencesErrorCode::InvalidKey:
            return "preferences: a setting's key is empty";
        case PreferencesErrorCode::InvalidName:
            return "preferences: not a name in the preferences' tree";
        case PreferencesErrorCode::FileWriteFailed:
            return "preferences: a file could not be written";
        case PreferencesErrorCode::FileRemoveFailed:
            return "preferences: a file could not be removed";
        case PreferencesErrorCode::NoPlatformPath:
            return "preferences: the folder has no path on this platform";
        case PreferencesErrorCode::PackFailed:
            return "preferences: the export could not be packed";
        case PreferencesErrorCode::RenameFailed:
            return "preferences: the export could not replace the cartridge";
        case PreferencesErrorCode::StagingNotCleared:
            return "preferences: the import's staging folder could not be cleared";
        case PreferencesErrorCode::ExplodeFailed:
            return "preferences: the cartridge could not be read";
        case PreferencesErrorCode::AnotherApp:
            return "preferences: the cartridge is another app's preferences";
        case PreferencesErrorCode::MoveAsideFailed:
            return "preferences: the preferences there could not be moved aside";
        case PreferencesErrorCode::MoveInFailed:
            return "preferences: the imported preferences could not be moved in";
        case PreferencesErrorCode::CopyInFailed:
            return "preferences: the imported files could not be copied in";
        case PreferencesErrorCode::WrongKind:
            return "preferences: the cartridge is not of the kind asked for";
        case PreferencesErrorCode::InvalidId:
            return "preferences: the cartridge's id cannot name a folder";
    }
    return "preferences: unknown error";
}

/** @brief What went wrong: sq.errors' shape (12 bytes, owns nothing). */
using PreferencesError = errors::Error<PreferencesErrorCode>;

/** @brief Done, or the PreferencesError that says why not. */
using PreferencesResult = errors::Result<void, PreferencesErrorCode>;

} // namespace sq::preferences
