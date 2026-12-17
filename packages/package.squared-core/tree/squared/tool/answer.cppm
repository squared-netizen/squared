// sq.tool's answer: what a tool's result asks its caller to show, read into
// one of six shapes, so every app shows a plugin's or a tool's answer the
// same way (docs/developer/sdk-tools.md, "What a result shows").

export module sq.tool:answer;

export import sq.data;
export import sq.text;
import :call;
import std;

export namespace sq::tool
{

/** @brief Text for people: a note, a report, a tool's output. */
struct TextShown
{
        std::string text;
};

/** @brief One file's changes: the text they were planned on, and the changes in order. */
struct FileChanges
{
        std::string path;
        /// What the file was when the changes were planned: apply none if it is not now.
        text::TextStamp stamp;
        /// Byte ranges of that text, in order, not overlapping.
        std::vector<text::TextChange> changes;
};

/** @brief A file to move, from one path to another. */
struct FileMove
{
        std::string from;
        std::string to;
};

/** @brief Changes to preview and apply: edits to files, then moves. */
struct ChangesShown
{
        std::vector<FileChanges> files;
        std::vector<FileMove> moves;
};

/**
 * @brief One problem a tool found: where, how bad, what.
 *
 * `severity` counts as sq.code's BuildProblem and LspDiagnostic do (1 error,
 * 2 warning, 3 note), so a tool's problems join a build's in one list.
 */
struct ShownProblem
{
        std::string path;
        /// 1-based; 0 when the tool gives none.
        std::uint32_t line = 0;
        /// 1-based; 0 when the tool gives none.
        std::uint32_t column = 0;
        std::uint8_t severity = 1;
        std::string message;
};

/** @brief A list of problems, each opening its file at its line. */
struct ProblemsShown
{
        std::vector<ShownProblem> problems;
};

/** @brief A file to open, at a line and column (1-based; 0 for none). */
struct OpenShown
{
        std::string path;
        std::uint32_t line = 0;
        std::uint32_t column = 0;
};

/** @brief A screen the app knows by name (a plugin's own), and what it opens on. */
struct ScreenShown
{
        std::string screen;
        data::JsonValue args{};
};

/** @brief A program to run where the user sees it (a terminal tab). */
struct RunShown
{
        std::string program;
        std::vector<std::string> args;
        /// Where it runs; empty for the caller's choice (the workspace).
        std::string folder;
};

/** @brief What a result shows: one of six shapes, switched on, never called back. */
using ToolAnswer =
    std::variant<TextShown, ChangesShown, ProblemsShown, OpenShown, ScreenShown, RunShown>;

/**
 * @brief What `result` (a ToolResponse's) asks to be shown.
 *
 * A result that is an object with `shows` is read as that shape; any other
 * result is text: a string as it is, null as "Done.", the rest as JSON
 * written out with indents. A `shows` this reader does not know, or a shape
 * missing what it needs, is NotAnswer: show the tool's result as text, or
 * say it could not be read.
 */
[[nodiscard]] ToolResult<ToolAnswer> answer_of( const data::JsonValue &result );

} // namespace sq::tool
