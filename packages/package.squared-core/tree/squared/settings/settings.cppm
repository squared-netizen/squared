export module sq.settings:settings;

import std;
import sq.data;
import sq.gui;
import sq.preferences;
import sq.stage;
import sq.text;

namespace sq
{
/// The cards screen's view (settings.cpp): the Settings' friend.
class CardsView;
} // namespace sq

export namespace sq
{

/**
 * @brief The settings' declarations, which sq.preferences keeps
 * (preferences/declaration.cppm), by the names apps have used: one setting
 * (`SettingEntry`, its key, label, type, default, range and choices) and a
 * card of them (`SettingSection`, a card's title, entries and plugin).
 * Declared once, a setting is read by its key alone
 * (`Preferences::get_number( "code.tab_width" )`).
 */
using SettingType = preferences::SettingType;
using SettingEntry = preferences::Setting;
using SettingSection = preferences::SettingCard;
using SettingCard = preferences::SettingCard;

/** @brief A look the Settings offers: its cartridge id and title. */
struct LookName final
{
        std::string id;
        std::string title;
};

/**
 * @brief A plugin the person imported: its cartridge id, its title, the
 * program the app calls as an SDK tool (sq.tool: `call` to run a command), a
 * name looked up on PATH as Packages installs it, and what it declares.
 */
struct PluginName final
{
        std::string id{};
        std::string title{};
        std::string program{};
        /**
         * @brief What it adds, by kind (sq.declare's shape): its manifest's
         * `consumers.squared.declares`, or else what the app kept for it
         * (`keep_described`); null when neither, and the app asks its
         * program (`describe`) once.
         */
        data::JsonValue declares{};
        /**
         * @brief The program versions the cartridge was made for, as
         * sq.tool's `version_in` reads a range (`>=0.2 <0.3`): its
         * manifest's `consumers.squared.plugin.versions`; empty when it
         * names none, which any version meets.
         */
        std::string versions{};
        /**
         * @brief The package of the compiled library it loads into the app
         * (sq.plugin; sqgame's engine, sqtile): its manifest's
         * `consumers.squared.plugin.library`, a package name: Packages
         * installs its library as `lib/sqplugin/lib<package>.so` in the
         * prefix. Empty when it loads none.
         */
        std::string library{};
        /**
         * @brief The package of the game library it runs in the app's play
         * window (sq.plugin's `Play`: sqgame's engine, for test play), not
         * in the app: its manifest's `consumers.squared.plugin.play`, a
         * package name, installed as `lib/sqplugin/lib<package>.so` as a
         * library is. Empty when it runs none.
         */
        std::string play{};
};

/**
 * @brief A plugin as Remove left it (`Settings::forget_plugin`): what the app
 * drops with it.
 */
struct RemovedPlugin final
{
        std::string id{};
        std::string title{};
        /**
         * @brief Its library's package (PluginName::library) for the app to
         * remove (Packages); empty when it named none, or when a kept plugin
         * still names the same package.
         */
        std::string library{};
        /** @brief What it declared: its commands, so the app drops their pins. */
        data::JsonValue declares{};
};

/**
 * @brief The removed plugin that made files of a kind (its declared `file`
 * items): what opening one says (`Settings::removed_kind`).
 */
struct FileKindOwner final
{
        std::string id;
        std::string title;
};

/**
 * @brief The sections squared gives every app; an app keeps the ones it
 * wants (a game's canvas, which never zooms, leaves Zoom out).
 *
 * - **Look** (1.69.0): the look the interface is drawn in, applied at once
 *   (`ui.look`, kept by its cartridge id): one of the built-in looks
 *   (`look.dark`, `look.motif-light`, `look.motif-dark`, `look.bunker`), then the look
 *   cartridges the person imported (Import a look..., kept in the
 *   preferences' `tree/looks/<id>/`, since 2026-12-16); and Reduce motion
 *   (`ui.motion.reduce`): drawers open at once, scrolls do not fling.
 * - **Zoom**: the UI's zoom (the Stage's, kept as a pinch keeps it), Pinch
 *   to zoom (`ui.zoom.pinch`), and the range a pinch and the slider keep to,
 *   Least and Most (`ui.zoom.least`, `ui.zoom.most`).
 * - **Input**: Keyboard on start (`input.keyboard_on_start`, for the app to
 *   read at its start).
 * - **Preferences**: Reset all.
 * - **Plugins** (not in `all`: an app that runs plugins asks for it): the
 *   plugin cartridges the person imported (Import a plugin..., kept in the
 *   preferences' `tree/plugins/<id>/`), each with a Remove; one that
 *   carries a library (PluginName::library) says that its library stays in
 *   the app until the app starts again (sq.plugin never unloads one).
 */
enum class StandardSettings : std::uint8_t {
    none = 0,
    zoom = 1U << 0U,
    input = 1U << 1U,
    preferences = 1U << 2U,
    look = 1U << 3U,
    plugins = 1U << 4U,
    all = 0x0F,
};

[[nodiscard]] constexpr StandardSettings operator|( StandardSettings a,
                                                    StandardSettings b ) noexcept
{
    return static_cast<StandardSettings>( static_cast<std::uint8_t>( a ) |
                                          static_cast<std::uint8_t>( b ) );
}

[[nodiscard]] constexpr bool has( StandardSettings set, StandardSettings one ) noexcept
{
    return ( static_cast<std::uint8_t>( set ) & static_cast<std::uint8_t>( one ) ) != 0;
}

/**
 * @brief An app's settings: its preferences, shown as sections on the
 * Settings screen, each change written at once (no Save) and applied live.
 * One an app, on the UI thread, made after its preferences are open and
 * living as long as the Stage shows the screen:
 *
 * ```cpp
 * static sq::Settings settings( app.stage, preferences );
 * settings.add( { "Terminal", terminal } );
 * settings.apply();                       // at each start
 * // a drawer's item, a button: push settings
 * ```
 *
 * The screen is `SettingsScreen` (`push settings`), a custom node the
 * Settings registers (`settings_view`).
 */
class Settings final
{
    public:
        /**
         * @brief The most cards an app adds, besides squared's: a guard
         * against a runaway loop, not a design limit (cards are a list, and
         * the screen builds only the open one's rows).
         */
        static constexpr std::size_t max_sections = 64;
        /** @brief No card open (`open_card`). */
        static constexpr std::size_t no_card = static_cast<std::size_t>( -1 );

        /** @brief The keys squared's sections keep. */
        static constexpr std::string_view zoom_pinch = "ui.zoom.pinch";
        static constexpr std::string_view zoom_least = "ui.zoom.least";
        static constexpr std::string_view zoom_most = "ui.zoom.most";
        static constexpr std::string_view keyboard_on_start = "input.keyboard_on_start";
        static constexpr std::string_view look_key = "ui.look";
        static constexpr std::string_view reduce_motion_key = "ui.motion.reduce";
        /** @brief The version of the app's settings the preferences were last kept by. */
        static constexpr std::string_view version_key = "settings.version";
        /** @brief The preferences' folder imported look cartridges are kept in. */
        static constexpr std::string_view looks_folder = "looks";
        /** @brief The preferences' folder imported plugin cartridges are kept in. */
        static constexpr std::string_view plugins_folder = "plugins";
        /** @brief What a plugin that declares nothing was described as, beside its manifest. */
        static constexpr std::string_view described_file = "sq-described.json";
        /** @brief The preferences' folder each plugin's own data is kept in, one folder by id. */
        static constexpr std::string_view plugin_data_folder = "plugin-data";
        /** @brief The file kinds removed plugins made, by extension (`removed_kind`). */
        static constexpr std::string_view removed_kinds_file = "plugins-removed.json";

        /**
         * @brief The settings of `stage`'s app, kept in `preferences`, with
         * squared's `standard` sections; registers the screen's view with
         * the Stage. One at a time: a second replaces the first's view.
         */
        Settings( Stage &stage, preferences::Preferences &preferences,
                  StandardSettings standard = StandardSettings::all ) noexcept;

        /** @brief The tag of a preview's constructor. */
        struct Preview final
        {};
        static constexpr Preview preview{};

        /**
         * @brief A preview: sections shown and changed as the app's would be,
         * in `preferences` (a scratch store, not the app's), with none of
         * squared's sections. It is not `current()` and registers no screen,
         * so the app's own Settings stays the one its screen shows (a GUI
         * editor previewing another app's settings.json).
         */
        Settings( Preview, Stage &stage, preferences::Preferences &preferences ) noexcept;
        ~Settings();
        Settings( const Settings & ) = delete;
        Settings &operator=( const Settings & ) = delete;
        Settings( Settings && ) = delete;
        Settings &operator=( Settings && ) = delete;

        /**
         * @brief Add the app's section, after the ones before it; false when
         * there are `max_sections`, or an entry's key is not the section's
         * (`SettingSection::owns`: a plugin's keys under `plugin.<id>.`, and
         * no other's there).
         */
        bool add( SettingSection section ) noexcept;

        /**
         * @brief An app's step from an older version of its settings: the
         * keys the preferences hold renamed, moved or dropped, `from` the
         * version they were kept by (0 when none was). False when it could
         * not, and the version stays.
         */
        using Migrate = bool ( * )( void *context, preferences::Preferences &preferences,
                                    std::uint32_t from ) noexcept;

        /**
         * @brief The version of the app's settings (1 and up; 0, the
         * default, keeps none) and its step from an older one. `migrate`
         * runs it. Before `apply`.
         */
        void set_version( std::uint32_t version, Migrate migrate = nullptr,
                          void *context = nullptr ) noexcept;

        /**
         * @brief Bring the preferences to the app's version: when they were
         * kept by an older one, the app's step from it, then
         * `version_key` set. A newer one's are left as they are (an older
         * app reads what it knows). With no keys kept, the version is only
         * set. At each start (`start_settings` does it) and after an import
         * (the Settings does). False when the step failed.
         */
        bool migrate() noexcept;

        /** @brief The version the preferences were kept by; 0 when none. */
        [[nodiscard]] std::uint32_t kept_version() const noexcept;

        /** @brief A plugin's settings back to their defaults: every key under `plugin.<id>.`. */
        bool reset_plugin( std::string_view id ) noexcept;

        /**
         * @brief Apply the preferences squared's sections keep to the Stage:
         * the look, the zoom's range, pinch to zoom, each for its section
         * the app keeps. At each start, and after an import (the Settings
         * does it after its own changes). Nothing is done when the
         * preferences are as they were at the last apply (their generation)
         * and the default look is the same, so an app may call it at every
         * frame to follow a change made elsewhere. The look is set only when
         * it changed since the last apply, since setting one restyles every
         * widget.
         */
        void apply() noexcept;

        /**
         * @brief The screen's custom node (`settings_view`) registered on the
         * Stage again: the App clears the Stage's custom types when an
         * activity ends, and a Settings kept for the process (start_settings)
         * outlives that. Call it at each start (start_settings does); a
         * second call while it is there does nothing.
         */
        void register_view() noexcept;

        /**
         * @brief The look an app has before the person chooses one (sqIDE's
         * is Motif light): a built-in look's id; false, and unchanged
         * (`look.dark`), when there is none by that id. Before `apply`.
         */
        bool set_default_look( std::string_view id ) noexcept;

        /**
         * @brief The look kept in `ui.look`: a built-in look, or one
         * imported, or the default when it names neither. The names sqIDE
         * kept before 1.69.0 still count: "Motif" is Motif light, "Dark" the
         * dark look.
         */
        [[nodiscard]] LookName look() const;

        /** @brief The looks offered, in the Look box's order: the built-in ones, then the imported. */
        [[nodiscard]] std::vector<LookName> looks() const;

        /**
         * @brief A look cartridge (kind `look`, its tokens in the file its
         * manifest's `consumers.squared.look` names, `look.json` when none)
         * kept in the preferences and chosen, as Import a look... does. Its
         * tokens are read over the dark look's (`gui::parse_look`); one that
         * does not read is refused and nothing is kept. A built-in look's id
         * chooses the built-in one. The id, or why not.
         */
        errors::Result<std::string, preferences::PreferencesErrorCode>
        import_look( const std::filesystem::path &cartridge );

        /**
         * @brief The plugins the person imported, by id: each kept plugin
         * cartridge whose manifest names its program for this app
         * (`consumers.squared.plugin.program`, and when it lists `apps`,
         * this app's id among them).
         */
        [[nodiscard]] std::vector<PluginName> plugins() const;

        /**
         * @brief A plugin cartridge (kind `plugin`) kept in the preferences,
         * as Import a plugin... does: its manifest's
         * `consumers.squared.plugin` names the program to call (a name on
         * PATH, which Packages installs; no '/'), and may list the `apps` it
         * is for. One that names none, or is not for this app, is refused
         * (`WrongKind`) and nothing is kept; one kept by the same id is
         * replaced. Its id must name its settings too (a-z, 0-9, '.', '-',
         * '_'; `InvalidId`). The id, or why not.
         */
        errors::Result<std::string, preferences::PreferencesErrorCode>
        import_plugin( const std::filesystem::path &cartridge );

        /**
         * @brief What a kept plugin that declares nothing offers, as its
         * program described it (sq.tool's `declared`), kept beside its
         * cartridge so the app need not ask again at launch: plugins() gives
         * it as the plugin's `declares`. Importing the plugin again forgets
         * it. Changes nothing for a plugin whose manifest declares.
         */
        preferences::PreferencesResult keep_described( std::string_view id,
                                                       const data::JsonValue &declares );

        /**
         * @brief A plugin removed, leaving nothing of it: its cartridge (and
         * what it was described as), its settings (`reset_plugin`) and its
         * data folder (`plugin_data`). The file kinds it declared are kept by
         * extension (`removed_kind`), and the app is told what to drop
         * (`set_plugin_removed`: its pins, its library), then that the plugins
         * changed. False when none is kept by `id`.
         */
        bool forget_plugin( std::string_view id ) noexcept;

        /**
         * @brief Plugin `id`'s own folder, a Local path the file system takes
         * (`plugin-data/<id>` in the preferences' tree): the one place a
         * plugin keeps its files, named in each call's context. Made by
         * whoever writes first; Remove deletes it. Empty for an id that
         * cannot name a folder.
         */
        [[nodiscard]] std::string plugin_data( std::string_view id ) const;

        /**
         * @brief The removed plugin that made files ending `.<extension>`
         * (its declared `file` items: `{"id", "extension", "title"}`), so
         * opening one can say which plugin to import; none when no removed
         * plugin declared it, or a kept plugin declares it now. Any case, with
         * or without the dot.
         */
        [[nodiscard]] std::optional<FileKindOwner> removed_kind( std::string_view extension ) const;

        /** @brief Told on the UI thread when Remove takes a plugin, before PluginsChanged. */
        using PluginRemoved = void ( * )( void *context, const RemovedPlugin &removed ) noexcept;
        /** @brief What the app drops when a plugin is removed (its pins, its library). Null for none. */
        void set_plugin_removed( PluginRemoved removed, void *context = nullptr ) noexcept;

        /**
         * @brief A plugin's declared settings (its `setting` items: `id`,
         * `title`, `type` boolean, integer, number, text or choice,
         * `default`, `least`, `most`, `step`, `choices`) as entries, each
         * kept under `plugin.<id>.<setting>`: the Settings screen draws them
         * in the plugin's row, and the app reads them as any entry. An item
         * of another type, or a choice with none, is left out. The entries
         * stay where they are until this Settings goes.
         */
        [[nodiscard]] std::vector<const SettingEntry *>
        declared_settings( const PluginName &plugin );

        /** @brief Told on the UI thread when a plugin is imported or removed. */
        using PluginsChanged = void ( * )( void *context ) noexcept;

        /**
         * @brief What the app does when the plugins change (Import a
         * plugin..., Remove): ask each what it offers again. Null for none.
         */
        void set_plugins_changed( PluginsChanged changed, void *context = nullptr ) noexcept;

        [[nodiscard]] StandardSettings standard() const noexcept { return standard_; }
        [[nodiscard]] std::span<const SettingSection> sections() const noexcept
        {
            return sections_;
        }
        /**
         * @brief The app's entry kept under `key`, in any section it added
         * (in code or from settings.json); null when none is. How an app
         * reads a setting its settings.json declares, with the file's own
         * default: `settings.find( "game.speed" )->get_number( &prefs )`.
         */
        [[nodiscard]] const SettingEntry *find( std::string_view key ) const noexcept;
        [[nodiscard]] Stage &stage() noexcept { return stage_; }
        [[nodiscard]] preferences::Preferences &preferences() noexcept { return preferences_; }

        /** @brief The view of the screen: the sections, laid out to scroll. What the custom node makes. */
        [[nodiscard]] std::unique_ptr<gui::Widget> make_view();

        /** @brief The Settings whose view the screen shows; nullptr when none is made. */
        [[nodiscard]] static Settings *current() noexcept;

        /**
         * @brief Writes the preferences to a file, or reads them back from
         * one (preferences.md, "Export and import"); false when it failed.
         */
        using Transfer = bool ( * )( void *context, preferences::Preferences &preferences,
                                     std::string_view path ) noexcept;

        /**
         * @brief Export... and Import... in the Preferences section: each
         * opens the file dialog (sq.dialogs) where the person chooses the
         * file, then calls `export_to` or `import_from` with its path. Export
         * starts in shared storage with a name of the day
         * (`<app id>-preferences-YYYY-MM-DD.sq`, `-2` and on for another the
         * same day: none is overwritten unless the person says so); after an
         * import every setting is applied again and the screen shown again.
         * Until set, the preferences' own: `Preferences::export_to`, and
         * `import_from` replacing them whole. Null hides the button.
         */
        void set_transfer( Transfer export_to, Transfer import_from,
                           void *context = nullptr ) noexcept;

        /**
         * @brief Buttons the screen shows first, under Back, for the place it
         * is opened from: `SettingType::action` entries (others are not
         * shown), kept by the app, which outlive the screen. A game sets its
         * Quit to title before it pushes the screen from play, and clears
         * them (an empty span) when it leaves play.
         */
        void set_actions( std::span<const SettingEntry> actions ) noexcept;
        [[nodiscard]] std::span<const SettingEntry> actions() const noexcept { return actions_; }

        /**
         * @brief The app's sections before squared's Look, Zoom and Input
         * (Jesse, 2026-12-24: "when one goes to settings in the game it should
         * go first to the apps settings"), as every app's are since the cards
         * screen ("The app's first", 2026-12-23); false puts squared's first.
         */
        void set_app_first( bool first ) noexcept;
        [[nodiscard]] bool app_first() const noexcept { return app_first_; }

        /** @brief The name Export... starts with in `folder`: the day's, the first not there. */
        [[nodiscard]] std::string export_name( std::string_view folder ) const;

        /**
         * @name The cards screen (docs/plans/settings-cards.md, Sprint 2)
         *
         * The screen is a column of cards, one by purpose: the app's first,
         * then squared's Look, Zoom, Input, Plugins and Preferences. A card
         * shows its title, the names of its settings, and a dot when one of
         * them is changed. A tap opens it in place, under itself, and closes
         * the one open before: only the open card's rows exist. Back closes
         * the open card before it leaves the screen.
         */
        ///@{
        /** @brief The cards' ids, in the screen's order (an app card's `id`, or its title lowered). */
        [[nodiscard]] std::vector<std::string> card_ids() const;
        /** @brief The open card's place in `card_ids()`; `no_card` when none is. */
        [[nodiscard]] std::size_t open_card() const noexcept { return open_card_; }
        /**
         * @brief Open the card `id` (`card_ids()`), on the screen now or the
         * next time it is shown; an empty id closes the open one. False when
         * no card has that id.
         */
        bool open( std::string_view id );
        /** @brief The most settings a card shows outside its Advanced fold. */
        static constexpr std::size_t most_card_settings = 15;
        /**
         * @brief What makes the screen hard to use, a line each: an app's card
         * with more than `most_card_settings` settings outside its Advanced
         * fold. For an app's test to find empty; allocates.
         */
        [[nodiscard]] std::vector<std::string> audit() const;
        ///@}

    private:
        friend class CardsView;
        /// One card on the screen: an app's section, by its place, or one of squared's.
        struct CardRef final
        {
                enum class Kind : std::uint8_t {
                    app,
                    look,
                    zoom,
                    input,
                    plugins,
                    preferences,
                };
                Kind kind = Kind::app;
                std::size_t section = 0;
        };
        [[nodiscard]] std::vector<CardRef> cards() const;
        [[nodiscard]] std::string card_id( CardRef card ) const;
        [[nodiscard]] std::string card_title( CardRef card ) const;
        /// Its icon from the app's icons (`Stage::set_icons`): the one the card
        /// names, a plain square when it names none; null when the app has none.
        [[nodiscard]] gui::DrawablePtr card_icon( CardRef card ) const;
        /// The names of its settings, cut short: the line under its title.
        [[nodiscard]] std::string card_line( CardRef card ) const;
        /// Whether one of its settings differs from its default.
        [[nodiscard]] bool card_changed( CardRef card ) const;
        /// How many of its rows are in its Advanced fold (`SettingEntry::advanced`).
        [[nodiscard]] std::size_t card_advanced( CardRef card ) const;
        /// Whether it has a Reset of its own (an app's card, or Look, Zoom or Input).
        [[nodiscard]] bool card_resets( CardRef card ) const;
        /// Its settings back to their defaults; the others kept.
        void reset_card( CardRef card );
        /// Its rows, added to `table`: those in its Advanced fold, or the
        /// rest; in a search (`query` not empty), every one that matches
        /// (squared's search bar's query: words, or sqedit's match), with its
        /// line under it. How many widgets were added: none when nothing matched.
        std::size_t card_rows( CardRef card, gui::Table &table, bool advanced,
                               const text::Query &query );
        /// What a search finds in a card, with no row made: added to `found`,
        /// the entries of an app's card in the order card_rows shows them (a
        /// match its toggle hides leads to the toggle), or `card_mark` for
        /// one of squared's whose title or line matches. False when none.
        /// The Settings screen compares what it finds at each key typed with
        /// what it last showed, and makes the rows again only when it differs.
        bool card_found( CardRef card, const text::Query &query, const void *card_mark,
                         std::vector<const void *> &found ) const;
        /// Back, asked first while the screen is shown: closes the open card.
        static bool back_taken( void *context ) noexcept;

        /// A plugin's declared setting as the screen draws it: its strings
        /// kept here, beside the entry that names them.
        struct DeclaredSetting
        {
                std::string key;
                std::string label;
                std::string text_fallback;
                std::vector<std::string> choices;
                std::vector<std::string_view> views;
                SettingEntry entry;
        };
        std::map<std::string, DeclaredSetting, std::less<>> declared_;

        static void exported( void *context, std::string_view path ) noexcept;
        static void look_picked( void *context, std::string_view path ) noexcept;
        void look_dialog();
        static void plugin_picked( void *context, std::string_view path ) noexcept;
        void plugin_dialog();
        /// The plugin kept as `id`, when it is one for this app.
        [[nodiscard]] std::optional<PluginName> plugin( std::string_view id ) const;
        /// The app's id: the preferences', without "preferences.".
        [[nodiscard]] std::string_view app_id() const noexcept;
        /// The tokens of the look `id` (built in or kept), or none when it does not read.
        [[nodiscard]] std::optional<gui::Tokens> look_tokens( std::string_view id ) const;
        static void imported( void *context, std::string_view path ) noexcept;
        void transfer_dialog( bool exporting );

        Stage &stage_;
        preferences::Preferences &preferences_;
        StandardSettings standard_;
        std::vector<SettingSection> sections_{};
        std::span<const SettingEntry> actions_;
        bool app_first_ = true;
        /// The open card, by its place in `cards()`: kept while the screen is built again.
        std::size_t open_card_ = no_card;
        /// The screen's view while it is shown; null when it is not.
        CardsView *view_ = nullptr;
        Transfer export_to_ = nullptr;
        Transfer import_from_ = nullptr;
        PluginsChanged plugins_changed_ = nullptr;
        void *plugins_context_ = nullptr;
        PluginRemoved plugin_removed_ = nullptr;
        void *removed_context_ = nullptr;
        /// The removed plugins' file kinds, by extension (removed_kinds_file); an empty object when none.
        [[nodiscard]] data::JsonValue removed_kinds() const;
        void keep_removed_kinds( const data::JsonValue &kinds );
        void *transfer_context_ = nullptr;
        const gui::BuiltInLook *default_look_ = nullptr;
        std::uint32_t version_ = 0;
        Migrate migrate_ = nullptr;
        void *migrate_context_ = nullptr;
        /// The id of the look the last apply set; empty before one.
        std::string applied_look_;
        /// The preferences' generation at the last apply; none before one
        /// (and after a new default look).
        std::optional<std::uint64_t> applied_generation_;
};

/**
 * @brief The Settings screen (`push settings`, a drawer's Settings): the
 * view the app's `Settings` makes, filling the screen.
 */
struct SettingsScreen final
{
        static constexpr std::string_view name = "settings";
        static void build( gui::LayoutWriter &root );
};

} // namespace sq
