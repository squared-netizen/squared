export module sq.preferences:preferences;

export import :preferences_error;
export import :declaration;
import std;
import sq.data;
import sq.files;

export namespace sq::preferences
{

/** @brief What an import does with the preferences there already. */
enum class ImportMode : std::uint8_t {
    /** @brief The cartridge's, whole: every setting and file there now is gone. */
    replace,
    /** @brief Laid over them: its settings and files win, the others stay. */
    merge,
};

/**
 * @brief An app's preferences: one squared cartridge (sqcart 3.0) of kind
 * `preferences`, exploded in the app's private storage, as every workspace
 * is while it is used.
 *
 *     <Local>/preferences/
 *       SQ-INF/manifest.json   kind "preferences", id "preferences.<app id>"
 *       tree/settings.json     the typed settings: one JSON object
 *       tree/...               anything else the app keeps, any file type
 *
 * Settings are keyed with dots by section (`ui.font.size`); only what
 * differs from a default is kept, and each change is written at once
 * (settings.json whole, atomically). `generation()` counts changes, so what
 * draws from a setting reads it again when it moves.
 *
 * On the UI thread, as the files it holds are: the model is sent what it
 * needs.
 */
class Preferences final
{
    public:
        /** @brief The cartridge's kind. */
        static constexpr std::string_view kind = "preferences";
        /** @brief The settings' schema, the cartridge's version. */
        static constexpr std::string_view schema = "1.0.0";
        /** @brief Where the settings are, under the tree. */
        static constexpr std::string_view settings_file = "settings.json";

        /**
         * @brief The app's preferences in `folder` (Local): made, empty,
         * when they are not there.
         * @param files The app's file system.
         * @param app_id The app's id (`dev.squared.sqide`): the cartridge's
         * is `preferences.` and it.
         * @param folder Where, in the app's private storage.
         */
        [[nodiscard]] static errors::Result<Preferences, PreferencesErrorCode>
        open( files::FileSystem &files, std::string_view app_id,
              std::string_view folder = "preferences" );

        /** @brief The cartridge's id: `preferences.<app id>`. */
        [[nodiscard]] const std::string &id() const noexcept { return id_; }
        /** @brief Where it is, in Local storage. */
        [[nodiscard]] const std::string &folder() const noexcept { return folder_; }
        /** @brief Counts the changes since it was opened. */
        [[nodiscard]] std::uint64_t generation() const noexcept { return generation_; }

        /**
         * @brief Reads and writes through `files` from now on.
         *
         * For preferences kept for the process (start_settings' are) when
         * the file system they were opened with is the activity's: Android
         * can end an activity and start another in the same process, with a
         * file system of its own, and the old one is gone.
         */
        void use_files( files::FileSystem &files ) noexcept { files_ = &files; }

        /** @brief A setting as it is kept, or null when it is not. */
        [[nodiscard]] const data::JsonValue *find( std::string_view key ) const noexcept;
        /** @brief A setting, or `fallback` when it is missing or of another type. */
        [[nodiscard]] bool get_bool( std::string_view key, bool fallback ) const noexcept;
        /** @brief A whole number (a real one rounded toward zero), or `fallback`. */
        [[nodiscard]] std::int64_t get_integer( std::string_view key,
                                                std::int64_t fallback ) const noexcept;
        /** @brief A number, or `fallback`. */
        [[nodiscard]] double get_number( std::string_view key, double fallback ) const noexcept;
        /** @brief A string, or `fallback`. */
        [[nodiscard]] std::string get_text( std::string_view key, std::string_view fallback ) const;
        /** @brief Every key kept, in order. */
        [[nodiscard]] std::vector<std::string> keys() const;

        /**
         * @name Declared settings, read by their key alone
         *
         * A card's settings declared once (the Settings declares every card it
         * is given), so app code asks for a value by its key, and the default,
         * range and choices come from the declaration: nothing is restated.
         *
         * ```cpp
         * const double width = kept.get_number( "code.tab_width" ); // 4 when unchanged, always 1 to 8
         * ```
         *
         * A key nobody declared, or one declared as another type, is a
         * mistake: a debug build stops on it, naming the key; a release build
         * reads the type's zero (false, 0, an empty view or text).
         */
        ///@{
        /**
         * @brief Know `card`'s settings by their keys, from now on. The card,
         * and the settings it names, live as long as these preferences read
         * them (constants, or a SettingsFile kept for the process). An action
         * keeps no key and is skipped. False, and nothing declared, when a key
         * is the card's not to keep (`SettingCard::owns`) or another setting
         * already declares it; declaring the same settings again changes
         * nothing.
         */
        bool declare( const SettingCard &card );
        /**
         * @brief `card`'s settings no longer declared: what declared them is
         * going (a Settings is, and the cards it was given may go with it).
         * Only these settings, by where they are: another declaring the same
         * key stays.
         */
        void undeclare( const SettingCard &card ) noexcept;
        /** @brief The setting declared for `key`, or null when none is. */
        [[nodiscard]] const Setting *declared( std::string_view key ) const noexcept;
        /** @brief How many settings are declared. */
        [[nodiscard]] std::size_t declared_count() const noexcept { return declared_.size(); }
        /** @brief A declared toggle's value: kept, or its default. */
        [[nodiscard]] bool get_bool( std::string_view key ) const noexcept;
        /** @brief A declared number's value: kept, or its default; within its range. */
        [[nodiscard]] double get_number( std::string_view key ) const noexcept;
        /** @brief A declared choice's value: one of its choices (a view into them). */
        [[nodiscard]] std::string_view get_choice( std::string_view key ) const noexcept;
        /** @brief A declared text's value: kept, or its default. */
        [[nodiscard]] std::string get_text( std::string_view key ) const;
        ///@}

        /** @brief Keep a setting, and write the settings. */
        PreferencesResult set( std::string_view key, data::JsonValue value );
        /** @brief Forget a setting (back to its default), and write the settings. */
        PreferencesResult reset( std::string_view key );
        /** @brief Forget every setting; the app's other files are kept. */
        PreferencesResult reset_all();
        /** @brief Forget every setting whose key starts with `prefix` (a plugin's); written once. */
        PreferencesResult reset_prefix( std::string_view prefix );

        /**
         * @brief A file of the app's, as a Local path the file system takes;
         * empty when `name` would leave the tree or names SQ-INF.
         */
        [[nodiscard]] std::string path( std::string_view name ) const;
        /** @brief A file of the app's, read whole. */
        [[nodiscard]] files::FileReadResult read( std::string_view name ) const;
        /** @brief A file of the app's, written whole (atomically), its folders made. */
        PreferencesResult write( std::string_view name, std::span<const std::byte> bytes );
        /** @brief A file of the app's, gone. */
        PreferencesResult remove( std::string_view name );
        /** @brief The names in one of the app's folders (`""`: the tree's top). */
        [[nodiscard]] std::vector<std::string> list( std::string_view folder = {} ) const;

        /**
         * @brief The preferences, settings and files, packed into one
         * cartridge at `cartridge` (a platform path: what the file dialog
         * chose), through sq.drive: written beside it and renamed over it,
         * so one there already is replaced only by a whole one.
         */
        PreferencesResult export_to( const std::filesystem::path &cartridge ) const;

        /**
         * @brief A cartridge `export_to` made (this app's: another app's, or
         * another kind, is refused) taken in. It is exploded beside the
         * folder and checked before anything here changes; then `replace`
         * swaps it in whole, `merge` lays its settings and files over these.
         * The settings are read again and `generation()` moves.
         */
        PreferencesResult import_from( const std::filesystem::path &cartridge,
                                       ImportMode mode = ImportMode::replace );

        /**
         * @brief A cartridge of the kind `wanted` (a look, a plugin) kept among the
         * app's files: exploded beside the folder, checked, and moved to
         * `tree/<folder>/<id>/`, its tree's files there with its manifest
         * as `manifest.json`, in place of one kept by that id. The id, or
         * why not: not that kind (`WrongKind`), an id that cannot name a
         * folder (`InvalidId`). `kept( folder )` lists them; `generation()`
         * moves.
         */
        [[nodiscard]] errors::Result<std::string, PreferencesErrorCode>
        keep_cartridge( const std::filesystem::path &cartridge, std::string_view wanted,
                        std::string_view folder );

        /** @brief The ids of the cartridges `keep_cartridge` kept in `folder`, sorted. */
        [[nodiscard]] std::vector<std::string> kept( std::string_view folder ) const;

        /** @brief A kept cartridge gone, its folder whole. */
        PreferencesResult forget_cartridge( std::string_view folder, std::string_view id );

    private:
        Preferences( files::FileSystem &files, std::string id, std::string folder,
                     data::JsonValue settings );
        PreferencesResult save();

        files::FileSystem *files_;
        std::string id_;
        std::string folder_;
        data::JsonValue settings_;
        std::uint64_t generation_{ 0 };
        /// The declared settings, sorted by key: found by a binary search.
        std::vector<const Setting *> declared_{};
};

/**
 * @brief The app's preferences, for code that reads its settings: the ones
 * `start_settings` opened for the process; null before it, or when they did
 * not open. On the UI thread.
 */
[[nodiscard]] Preferences *current() noexcept;
/** @brief Make `preferences` the app's (`current()`); null for none. */
void set_current( Preferences *preferences ) noexcept;

} // namespace sq::preferences
