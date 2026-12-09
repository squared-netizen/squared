export module sq.settings:settings_file;

import std;
import :settings;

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
 * if( file ) { file->add_to( settings ); }
 * ```
 */
class SettingsFile final
{
    public:
        /**
         * @brief Read `json`; on a mistake, what and where (the section's
         * and the entry's numbers, from 1) instead.
         */
        [[nodiscard]] static std::expected<SettingsFile, std::string>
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

} // namespace sq
