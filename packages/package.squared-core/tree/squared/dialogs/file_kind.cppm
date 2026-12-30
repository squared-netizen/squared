export module sq.dialogs:file_kind;

import std;

export namespace sq
{

/**
 * @brief A kind of file an app makes: what New offers (FileDialogMode::create,
 * FilesViewOptions::kinds). Data, so a plugin's or an app's kinds are a list:
 *
 * ```cpp
 * std::vector<sq::FileKind> kinds{
 *     { .name = "Module interface", .extension = ".cppm",
 *       .text = "export module {id};\n\nimport std;\n" },
 *     { .name = "Markdown", .extension = ".md", .text = "# {name}\n" },
 * };
 * ```
 *
 * Any file and Folder are always offered after an app's own.
 */
struct FileKind final
{
        /// What the choice says (`Module interface`).
        std::string name;
        /// Its ending (`.cppm`), added to a name typed without it; empty: any.
        std::string extension{};
        /// Its first lines. `{name}` is the name typed, without the ending;
        /// `{id}` the same as an identifier (`my-game` is `my_game`);
        /// `{folder}` the folder it goes in, as an identifier.
        std::string text{};
        /// A folder, not a file.
        bool folder = false;
};

/** @brief `kinds`, then Any file and Folder: what New offers. */
[[nodiscard]] std::vector<FileKind> with_plain_kinds( std::vector<FileKind> kinds );

/** @brief Whether `name` can name a file or folder here: not empty, no `/`, not `.` or `..`. */
[[nodiscard]] bool is_file_name( std::string_view name ) noexcept;

/** @brief The first lines a new file of `kind` at `path` has. */
[[nodiscard]] std::string file_kind_text( const FileKind &kind, const std::filesystem::path &path );

/**
 * @brief Make `path`, a new file of `kind` (its first lines in it) or a
 * folder. Never replaces: what is there already is an error.
 * @return Why it was not made, for a person; empty when it was.
 */
[[nodiscard]] std::string make_file( const FileKind &kind, const std::filesystem::path &path );

} // namespace sq
