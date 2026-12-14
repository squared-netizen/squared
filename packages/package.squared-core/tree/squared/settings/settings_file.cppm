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
 * @brief An app's Settings, made once for the process (the UI thread): its
 * preferences opened as `app_id`'s, squared's `standard` sections, then the
 * sections of its `settings.json` (its assets', `settings_file_path`, FileType::Internal) when
 * it has one, applied, and the screen added (`push settings`). What sqgui's
 * `add settings` writes into squared_main:
 * ```cpp
 * sq::start_settings( app.stage, "com.example.game" );
 * ```
 * Null when the preferences did not open (no files: squared's defaults); a
 * second call gives the first's. `file_error` (when given) says why the
 * file's sections were left out (`None` when they were not).
 */
Settings *start_settings( Stage &stage, std::string_view app_id,
                          StandardSettings standard = StandardSettings::all,
                          SettingsError *file_error = nullptr );

} // namespace sq
