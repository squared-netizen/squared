export module sq.preferences:declaration;

import std;
import sq.data;
export import :preferences_error;

export namespace sq::preferences
{

class Preferences;

/** @brief What a setting's entry shows, and what it writes to its key. */
enum class SettingType : std::uint8_t {
    toggle, ///< on or off: a check box; true or false
    number, ///< a value in a range: a slider; a number
    choice, ///< one of `choices`: a box that opens their list (gui::Choice); the choice's text
    text,   ///< a line of text: a field, written when the edit is finished; text
    action, ///< a button that calls the app (`act`); no key
};

/**
 * @brief One setting: its preferences key, its label, what it shows, and its
 * default, range and choices. Constant data, as an app declares its cards,
 * made by the factories below:
 *
 * ```cpp
 * constexpr std::array<std::string_view, 3> bells{ "off", "flash", "vibrate" };
 * constexpr std::array terminal{
 *     sq::SettingEntry::number( "terminal.scrollback", "Scrollback", 100, 100000, 100, 5000 ),
 *     sq::SettingEntry::choice( "terminal.bell", "Bell", bells, "flash" ),
 * };
 * ```
 *
 * The declaration is the one place a setting's default, range and choices
 * are said. Once declared (`Preferences::declare`, which the Settings does for
 * every card it is given), app code reads the value by its key alone, with
 * nothing restated (docs/plans/settings-cards.md, Sprint 1):
 *
 * ```cpp
 * const double width = sq::preferences::current()->get_number( "code.tab_width" );
 * ```
 *
 * sq.settings names it `sq::SettingEntry`.
 */
struct Setting final
{
        [[nodiscard]] static constexpr Setting toggle( std::string_view key, std::string_view label,
                                                       bool fallback = false ) noexcept
        {
            Setting e;
            e.key = key;
            e.label = label;
            e.type = SettingType::toggle;
            e.fallback = fallback ? 1.0 : 0.0;
            return e;
        }
        [[nodiscard]] static constexpr Setting number( std::string_view key, std::string_view label,
                                                       double least, double most, double step,
                                                       double fallback ) noexcept
        {
            Setting e;
            e.key = key;
            e.label = label;
            e.type = SettingType::number;
            e.least = least;
            e.most = most;
            e.step = step;
            e.fallback = fallback;
            return e;
        }
        [[nodiscard]] static constexpr Setting choice( std::string_view key, std::string_view label,
                                                       std::span<const std::string_view> choices,
                                                       std::string_view fallback ) noexcept
        {
            Setting e;
            e.key = key;
            e.label = label;
            e.type = SettingType::choice;
            e.choices = choices;
            e.text_fallback = fallback;
            return e;
        }
        [[nodiscard]] static constexpr Setting text( std::string_view key, std::string_view label,
                                                     std::string_view fallback = {} ) noexcept
        {
            Setting e;
            e.key = key;
            e.label = label;
            e.type = SettingType::text;
            e.text_fallback = fallback;
            return e;
        }
        [[nodiscard]] static constexpr Setting action( std::string_view label,
                                                       void ( *act )( void *context ) noexcept,
                                                       void *context = nullptr ) noexcept
        {
            Setting e;
            e.label = label;
            e.type = SettingType::action;
            e.act = act;
            e.context = context;
            return e;
        }

        /**
         * @name What search finds it by, beside its label
         *
         * Each returns a copy, so a declaration reads as one expression:
         *
         * ```cpp
         * constexpr std::array<std::string_view, 2> indent{ "indent", "spaces" };
         * constexpr auto tab_width = sq::SettingEntry::number( "code.tab_width", "Tab width", 1, 8, 1, 4 )
         *                                .described( "Columns a tab takes" )
         *                                .found_by( indent );
         * ```
         */
        ///@{
        /** @brief Its one line: shown under its row in a search, and behind its ?. */
        [[nodiscard]] constexpr Setting described( std::string_view line ) const noexcept
        {
            Setting e = *this;
            e.describe = line;
            return e;
        }
        /** @brief Words that find it though the label has none of them ("mute" for Volume). */
        [[nodiscard]] constexpr Setting
        found_by( std::span<const std::string_view> words ) const noexcept
        {
            Setting e = *this;
            e.keywords = words;
            return e;
        }
        /** @brief In its card's Advanced fold: rarely changed. */
        [[nodiscard]] constexpr Setting in_advanced() const noexcept
        {
            Setting e = *this;
            e.advanced = true;
            return e;
        }
        /** @brief Shown only while the toggle `key` is on (CleverKeys' gated settings). */
        [[nodiscard]] constexpr Setting shown_when_on( std::string_view toggle_key ) const noexcept
        {
            Setting e = *this;
            e.shown_when = toggle_key;
            return e;
        }
        ///@}

        /**
         * @name Its value, read and kept
         *
         * The Settings screen reads and keeps values through these, and so
         * does the app, so the two never disagree. A null `preferences` (an
         * app whose preferences did not open) reads the default. A value
         * equal to the default is not kept: the key is reset, so settings.json
         * holds only what the person changed, and a later default reaches
         * everyone who never changed it.
         */
        ///@{
        /** @brief A toggle's: kept, or the default. */
        [[nodiscard]] bool get_bool( const Preferences *preferences ) const noexcept;
        /** @brief A number's: kept, or the default; always within `least` to `most`. */
        [[nodiscard]] double get_number( const Preferences *preferences ) const noexcept;
        /**
         * @brief A choice's: one of `choices` (a view into them, nothing
         * copied); the default when what is kept is none of them.
         */
        [[nodiscard]] std::string_view get_choice( const Preferences *preferences ) const noexcept;
        /** @brief A text's: kept, or the default. */
        [[nodiscard]] std::string get_text( const Preferences *preferences ) const;

        /** @brief Keep a toggle's value. */
        PreferencesResult set_bool( Preferences &preferences, bool on ) const;
        /**
         * @brief Keep a number's value, held within `least` to `most`; a whole
         * number when `step` is 1 or more.
         */
        PreferencesResult set_number( Preferences &preferences, double value ) const;
        /** @brief Keep a choice: `choices[index]`; one past them is the default. */
        PreferencesResult set_choice( Preferences &preferences, std::size_t index ) const;
        /** @brief Keep a text's value. */
        PreferencesResult set_text( Preferences &preferences, std::string_view text ) const;
        ///@}

        std::string_view key{};
        std::string_view label{};
        SettingType type = SettingType::toggle;
        /// A number's range and step.
        double least = 0.0;
        double most = 1.0;
        double step = 1.0;
        /// A toggle's (0 or 1) or a number's default.
        double fallback = 0.0;
        /// A choice's: the choices, and the default (one of them).
        std::span<const std::string_view> choices{};
        /// A choice's or a text's default.
        std::string_view text_fallback{};
        /// An action's: called on the UI thread with `context`.
        void ( *act )( void *context ) noexcept = nullptr;
        void *context = nullptr;
        /// Its one line, for search and its ?; empty when it has none.
        std::string_view describe{};
        /// Words search finds it by, which are not shown.
        std::span<const std::string_view> keywords{};
        /// In its card's Advanced fold.
        bool advanced = false;
        /// The toggle that shows it; empty when it always shows.
        std::string_view shown_when{};
};

/**
 * @brief A card of settings: its title and its entries, in order, and what
 * the cards screen draws it with. A plugin's card names the plugin
 * (`plugin`, its id: a-z, 0-9, '.', '-', '_'), and its keys are the
 * plugin's: each under `plugin.<id>.`, and no other card's key is. The
 * screen gives it a Reset of its own.
 *
 * sq.settings names it `sq::SettingSection`, its name before cards; the
 * first three fields stay in their order, so `{ "Terminal", terminal }`
 * still makes one.
 */
struct SettingCard final
{
        std::string_view title{};
        std::span<const Setting> entries{};
        std::string_view plugin{};
        /// Its id (`code`): what opens it from a command; its title, lowered, when empty.
        std::string_view id{};
        /// Its icon, by its name in squared's icons; a plain square when empty.
        std::string_view icon{};

        /** @brief Whether `key` is this card's to keep: under its plugin's prefix, or under none. */
        [[nodiscard]] constexpr bool owns( std::string_view key ) const noexcept
        {
            constexpr std::string_view root = "plugin.";
            if( plugin.empty() ) {
                return !key.empty() && !key.starts_with( root );
            }
            for( const char c : plugin ) {
                if( !( ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ) || c == '.' ||
                       c == '-' || c == '_' ) ) {
                    return false;
                }
            }
            return key.size() > root.size() + plugin.size() + 1 && key.starts_with( root ) &&
                   key.substr( root.size() ).starts_with( plugin ) &&
                   key[root.size() + plugin.size()] == '.';
        }
};

} // namespace sq::preferences
