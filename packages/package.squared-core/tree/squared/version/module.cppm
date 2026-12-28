// sq.version: which build this is. The app's version and stage, squared's
// version, the commits each came from and the sqmake that built it, as the
// build stamped them (build/version.lua); and the build id, a hash of the
// library's own bytes that the linker writes (-Wl,--build-id=sha1).
// docs/plans/versions.md, Sprint A.

export module sq.version;

import std;

export namespace sq::version
{

/**
 * @brief What the build stamped into this library. Each field is text the
 * build wrote, never empty: "?" where it could not tell (no repository, a
 * squared with no version beside it), and every field "?" in a library
 * built without the stamp (`stamped()` is false).
 */
struct Stamp
{
        std::string_view app{ "?" };             ///< the app's name (build.lua's app.name)
        std::string_view app_version{ "?" };     ///< SQ-INF/manifest.json's "version": 1.4.2
        std::string_view stage{ "?" };           ///< its "stage": prototype ... release
        std::string_view app_commit{ "?" };      ///< the workspace's commit, in full
        std::string_view squared_version{ "?" }; ///< squared-core's package version
        std::string_view squared_commit{ "?" };  ///< the squared it was built from, in full
        std::string_view sqmake{ "?" };          ///< the sqmake that built it
        std::string_view mode{ "?" };            ///< "debug" or "release"
};

/** @brief Whether the build stamped this library (squared's build/version.lua). */
[[nodiscard]] bool stamped() noexcept;

/** @brief The stamp; every field "?" when `stamped()` is false. */
[[nodiscard]] Stamp stamp() noexcept;

/**
 * @brief The build id of the library this code is linked into, as lower-case
 * hex (40 characters for sha1), read from its ELF note once and kept; empty
 * when it was linked without one. The same bytes give the same id, any
 * change a new one, so it tells two builds apart when no number does.
 */
[[nodiscard]] std::string_view build_id() noexcept;

/** @brief How many lines `line` gives. */
inline constexpr std::size_t line_count = 2;

/**
 * @brief One of the version lines, written into `out` (128 bytes is enough
 * for any stamp a build writes; a longer line is cut). Nothing is allocated.
 *
 * ```
 * version: sqgame 0.1.0 alpha, debug, commit 3f2a1c9, build 9be41c07e1a2
 * version: squared 1.67.0, commit d6cb5e6; sqmake 0.14.0
 * ```
 *
 * A library built without the stamp says so on the first line, and still
 * gives its build id.
 *
 * @return The line, a view of `out`; empty when `index` is not below
 * `line_count` or `out` is empty.
 */
[[nodiscard]] std::string_view line( std::size_t index, std::span<char> out ) noexcept;

} // namespace sq::version
