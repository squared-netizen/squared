export module sq.settings:settings_file;

import std;
import sq.stage;
import :settings;
export import :settings_error;

export namespace sq
{

/**
 * @brief An app's settings sections read from JSON (its
 * `sq_app/assets/settings.json`, which the GUI editor edits), kept for
 * `Settings::add`. It owns what its sections' views point into:
 * ```json
 * {"sections": [
 *   {"title": "Game", "entries": [
 *     {"type": "toggle", "key": "game.sound", "label": "Sound", "default": true},
 *     {"type": "number", "key": "game.speed", "label": "Speed",
 *      "least": 1, "most": 10, "step": 1, "default": 5},
 *     {"type": "choice", "key": "game.level", "label": "Level",
 *      "choices": ["easy", "hard"], "default": "easy"},
 *     {"type": "text", "key": "game.name", "label": "Your name", "default": ""}
 *   ]}
 * ]}
 * ```
 * An action calls the app's code, so it is not in a file: the app adds a
 * section of its own for those.
 * ```cpp
 * static const auto file = sq::SettingsFile::parse( text );  // the asset's text
 * if( file.has_value() ) { file->add_to( settings ); }
 * ```
 */
class SettingsFile final
{
    public:
        /**
         * @brief Read `json`; on a mistake, what and where instead
         * (settings_place gives the section's and the entry's numbers).
         */
        [[nodiscard]] static errors::Result<SettingsFile, SettingsErrorCode>
        parse( std::string_view json );

        /** @brief The sections, in the file's order. */
        [[nodiscard]] std::span<const SettingSection> sections() const noexcept;

        /**
         * @brief Add every section to `settings`, after the ones before; false
         * when one did not fit (`Settings::max_sections`). The Settings keeps
         * views into this file: keep it as long (a `static`, as the Settings).
         */
        bool add_to( Settings &settings ) const noexcept;

    private:
        struct Storage;
        SettingsFile() = default;
        std::shared_ptr<const Storage> storage_; ///< stays put as the file is copied or moved
};

/** @brief Where an app's settings file is, in its assets (FileType::Internal). */
inline constexpr std::string_view settings_file_path = "settings.json";

/**
 * @brief How an app's Settings start (start_settings): which of squared's
 * sections it keeps, the look it has before the person chooses one, and its
 * own sections, declared in code.
 */
struct SettingsStart final
{
        StandardSettings standard = StandardSettings::all;
        /// A built-in look's id (sqIDE's "look.motif-light"); empty, or one
        /// that names no look: squared's default (`look.dark`).
        std::string_view default_look{};
        /// The app's own sections, shown before its settings.json's; they,
        /// and the entries they name, live as long as the process (constants).
        std::span<const SettingSection> sections{};
        /// When given: why sections were left out (`TooManySections` past
        /// `Settings::max_sections` in all, or the file's error); `None`
        /// when none were.
        SettingsError *file_error = nullptr;
        /// The version of the app's settings (`Settings::set_version`), and
        /// its step from an older one, run before the first apply.
        std::uint32_t version = 0;
        Settings::Migrate migrate = nullptr;
        void *migrate_context = nullptr;
};

/**
 * @brief An app's Settings, made once for the process (the UI thread): its
 * preferences opened as `app_id`'s, squared's `start.standard` sections, its
 * default look, its sections in code, then the sections of its
 * `settings.json` (its assets', `settings_file_path`, FileType::Internal)
 * when it has one, applied, and the screen added (`push settings`). Every
 * app starts its Settings here, the same way. What sqgui's `add settings`
 * writes into squared_main:
 * ```cpp
 * sq::start_settings( app.stage, "com.example.game" );
 * sq::start_settings( app.stage, "dev.squared.sqterm",
 *                     { .standard = sq::StandardSettings::zoom, .sections = terminal } );
 * ```
 * Null when the preferences did not open (no files: squared's defaults); a
 * second call gives the first's. The app's preferences are then
 * `Settings::current()->preferences()`.
 */
Settings *start_settings( Stage &stage, std::string_view app_id, const SettingsStart &start );
/** @brief As above, with only squared's `standard` sections and `file_error`. */
Settings *start_settings( Stage &stage, std::string_view app_id,
                          StandardSettings standard = StandardSettings::all,
                          SettingsError *file_error = nullptr );

} // namespace sq
