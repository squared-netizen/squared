export module sq.dialogs:file_filter;

import std;

export namespace sq
{

/**
 * @brief What a search line says of files besides their names: the file
 * widget's search bar reads it, before the rest of the line (words, or
 * `match PATTERN`).
 *
 * | Typed | Finds |
 * |---|---|
 * | `ext:cpp,hpp` | files with one of these endings, any case |
 * | `type:folder`, `type:file` | only folders, only files |
 * | `size:>1M`, `size:<10k`, `size:1M` | files larger, smaller, at least that (k, M, G: 1024s) |
 * | `changed:today`, `changed:7d` | changed today; in the last 7 days (h, d, w, m, y) |
 * | `changed:>30d` | not changed in the last 30 days |
 * | `changed:2026-12-24`, `changed:>2026-12-24`, `changed:<2026-12-24` | on, after or before a day |
 *
 * All of them hold together, and with the rest of the line. Quoted text is
 * never a filter: `match '"ext:" %a+'` finds the words "ext:cpp" in a name.
 */
struct FileFilter final
{
        std::vector<std::string> extensions;                   ///< with their dot, lowercase
        std::optional<bool> folders;                           ///< only folders, or only files
        std::optional<std::uintmax_t> larger;                  ///< more bytes than this
        std::optional<std::uintmax_t> smaller;                 ///< fewer bytes than this
        std::optional<std::filesystem::file_time_type> since;  ///< changed then or later
        std::optional<std::filesystem::file_time_type> before; ///< changed earlier than this
        /// What a filter typed is not (`size: takes 10k, >1M or <1M`); nothing is found then.
        std::string problem;

        /** @brief Nothing asked: every file passes. */
        [[nodiscard]] bool empty() const noexcept;
        /** @brief Whether `entry` passes; it is looked at only for what is asked. */
        [[nodiscard]] bool matches( const std::filesystem::directory_entry &entry ) const;
};

/**
 * @brief `line`'s filters, and the rest of it, for `text::Query`. Ages and
 * `today` count from `now`, days are the phone's own.
 */
[[nodiscard]] std::pair<FileFilter, std::string>
file_filter( std::string_view line,
             std::chrono::system_clock::time_point now = std::chrono::system_clock::now() );

} // namespace sq
