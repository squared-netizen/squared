export module sq.code:snippet;

import std;

export namespace sq::code
{

/**
 * @brief One stop of a snippet: where the caret goes, in the order its
 * number gives (1, 2, ..., then 0, the last). `begin` to `end` are bytes of
 * `Snippet::text`, the stop's text (a placeholder's, selected so typing
 * replaces it); equal for an empty stop. A number met twice is mirrored:
 * one stop for each place, the same number.
 */
struct SnippetStop
{
        std::uint32_t number{ 0 };
        std::size_t begin{ 0 };
        std::size_t end{ 0 };
};

/**
 * @brief An LSP snippet (`for (${1:init}; ${2:cond}; ${3:inc}) {\n$0\n}`,
 * as a language server sends one) read into the text it puts in and its
 * stops, in the order they are visited: by number, 0 last; a snippet with
 * no `$0` ends at its text's end.
 */
struct Snippet
{
        std::string text;
        std::vector<SnippetStop> stops;
        /** @brief Its first line: what ghost text shows of it. */
        [[nodiscard]] std::string_view first_line() const noexcept
        {
            const std::size_t end = text.find( '\n' );
            return std::string_view( text ).substr( 0, end );
        }
};

/**
 * @brief `source`, an LSP snippet, read (the LSP's snippet syntax): `$1`,
 * `${1}`, `${1:placeholder}` (nested), `${1|one,two|}` (its first choice),
 * `$NAME` and `${NAME:default}` (the default, or nothing: no variable has a
 * value here), a transform skipped, `\$`, `\}`, `\\` escaped. What is not
 * well formed is kept as text. Allocates the text and the stops only.
 */
[[nodiscard]] Snippet parse_snippet( std::string_view source );

/** @brief Where a block's opening brace goes. */
enum class BraceStyle : std::uint8_t {
    attach, ///< at the end of the line that opens it (K&R, clangd's)
    allman, ///< on a line of its own
};

/** @brief How a snippet's blocks are laid out, as the project formats code. */
struct SnippetShape
{
        BraceStyle braces{ BraceStyle::attach };
        /// One level of indent, put before a block's lines (a tab, or spaces).
        std::string indent{ "    " };
};

/**
 * @brief `source`, an LSP snippet, its blocks laid out as `shape` says: each
 * line in a block indented one level more than the block, an opening brace
 * moved to a line of its own for Allman. Its stops stay as they were, so it
 * is still a snippet; its lines are relative to where it is put in, whose
 * own indent the editor adds. Braces in a placeholder or escaped are not
 * the snippet's blocks.
 */
[[nodiscard]] std::string shape_snippet( std::string_view source, const SnippetShape &shape );

/**
 * @brief A `.clang-format`'s brace style: Allman where its
 * `BreakBeforeBraces` puts a block's brace on a line of its own (Allman,
 * GNU, Whitesmiths), or where it is based on a style that does
 * (`BasedOnStyle: Microsoft` or `GNU`); attached otherwise. A plain scan
 * of `key: value` lines, comments aside: no YAML reader.
 */
[[nodiscard]] BraceStyle brace_style_of( std::string_view clang_format ) noexcept;

/** @brief One form of a snippet file: typed `prefix`, it puts in `body`. */
struct SnippetForm
{
        std::string name;
        std::string prefix;
        std::string body; ///< an LSP snippet (parse_snippet)
        std::string description;
};

/**
 * @brief The forms of a snippet file in VS Code's format (what VS Code and
 * nvim's mini.snippets read): an object of named forms, each with a
 * `prefix` (a string, or a list: a form for each) and a `body` (a string,
 * or a list of lines), a `description` if it has one. A form without a
 * prefix or a body is left out. Empty, and `why` says, when it is not
 * JSON or not an object.
 */
[[nodiscard]] std::vector<SnippetForm> read_snippet_file( std::string_view json, std::string &why );

} // namespace sq::code
