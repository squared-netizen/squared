// sq.settings' plugin health: what each plugin's health is, as one view
// every squared app shows the same way (plugin Sprint 6b, Jesse 2026-12-23:
// "A temporary tab"; docs/plans/plugin-removal-health.md).

export module sq.settings:plugin_health;

import std;
import sq.gui;
import sq.tool;

export namespace sq
{

/** @brief Where a plugin's library stands in the app. */
enum class LibraryState : std::uint8_t {
    /// It loads none.
    none,
    /// Loaded, and running in the app.
    loaded,
    /// Turned off (safe start, or by hand).
    off,
    /// Named but not loaded: not installed, or refused (`PluginHealth::library_note` says why).
    not_loaded,
};

/**
 * @brief One plugin's health, as the app gathered it: what it is, whether
 * its program and library work, and what its tool's own `health` said.
 */
struct PluginHealth final
{
        std::string id;
        std::string title;
        /// The program it calls; empty when it names none.
        std::string program{};
        /// Whether its program was found when asked (false: not installed).
        bool program_found = true;
        /// The program's version, as its answer said it; empty when unknown.
        std::string version{};
        /// The versions its cartridge was made for (`>=0.2 <0.3`); empty: any.
        std::string versions{};
        /// Its library's package; empty when it loads none.
        std::string library{};
        LibraryState library_state = LibraryState::none;
        /// Why its library is not loaded, or is off; empty when nothing to say.
        std::string library_note{};
        /// The key that signed it and its repo; empty: not signed (plugin Sprint 7).
        std::string key{};
        std::string repo{};
        /// Whether its program's `health` answer came (false: still asking).
        bool answered = false;
        /// Why its `health` call failed, when it did; its lines are empty then.
        std::string failure{};
        /// What its tool said, in order.
        std::vector<tool::HealthLine> lines{};
};

/**
 * @brief `health` as text: its facts (version and whether it is one the
 * cartridge was made for, program, library, key) then its tool's lines, each
 * opening with its level (OK, Note, Warning, Error) and its advice under it.
 */
[[nodiscard]] std::string health_text( const PluginHealth &health );

/**
 * @brief The plugins' health as one view: each plugin's title, then its text
 * (health_text) as one block to read, select and copy. "No plugins." for
 * none. The app puts it where it shows views (sqIDE: a tab of its own).
 */
[[nodiscard]] std::unique_ptr<gui::Widget> make_health_view( std::span<const PluginHealth> all );

} // namespace sq
