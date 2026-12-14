export module sq.code:git;

import std;

export namespace sq::code
{

/**
 * @brief What git says, read: `git status` and `git log` in forms made for
 * programs, so an app shows a repository's state without a git library.
 * The app runs git (sq.term's `run_to_end`) with these arguments and gives
 * its output here.
 */

/** @brief `git status`'s arguments: version 2 porcelain, the branch, NUL-ended records. */
inline constexpr std::array<std::string_view, 4> git_status_arguments{ "status", "--porcelain=v2",
                                                                       "--branch", "-z" };

/** @brief What became of one path. */
enum class GitChangeKind : std::uint8_t {
    changed,   ///< added, modified, deleted or its type changed
    renamed,   ///< renamed or copied: `from` is where it was
    unmerged,  ///< a merge's conflict
    untracked, ///< not in the repository
    ignored,   ///< ignored (only when asked for with --ignored)
};

/**
 * @brief One path's change. `staged` and `unstaged` are git's letters for
 * the index and the work tree: `.` none, `M` modified, `T` type changed,
 * `A` added, `D` deleted, `R` renamed, `C` copied, `U` unmerged; `?` for an
 * untracked path, `!` an ignored one.
 */
struct GitChange
{
        std::string path;
        std::string from; ///< a rename's or copy's old path; else empty
        char staged = '.';
        char unstaged = '.';
        GitChangeKind kind = GitChangeKind::changed;
};

/** @brief A repository's state: its branch, how far from its upstream, its changes. */
struct GitStatus
{
        std::string branch;   ///< empty when detached
        std::string upstream; ///< empty when it has none
        std::string commit;   ///< the HEAD commit; empty before the first
        std::uint32_t ahead = 0;
        std::uint32_t behind = 0;
        std::vector<GitChange> changes;
};

/** @brief `git status --porcelain=v2 --branch -z`'s output, read; a record it does not know is skipped. */
[[nodiscard]] GitStatus read_git_status( std::string_view output );

/** @brief `git log`'s format argument: the fields `read_git_log` reads, unit-separated, record-ended. */
inline constexpr std::string_view git_log_format = "--format=%H%x1f%h%x1f%an%x1f%at%x1f%s%x1e";

/** @brief One commit, as `git_log_format` gives it. */
struct GitCommit
{
        std::string hash;
        std::string short_hash;
        std::string author;
        std::int64_t time = 0; ///< seconds since 1970 (UTC)
        std::string subject;
};

/** @brief `git log` with `git_log_format`'s output, read, newest first as git gives it. */
[[nodiscard]] std::vector<GitCommit> read_git_log( std::string_view output );

} // namespace sq::code
