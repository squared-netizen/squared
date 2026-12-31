// sq.tool's call: one request to an SDK tool's program, and its response.

export module sq.tool:call;

export import sq.data;
import sq.errors;
import std;

export namespace sq::tool
{

/** @brief Why a tool could not be asked, or its answer not read; `None` when it was. */
enum class ToolErrorCode : std::uint8_t {
    None,
    /// No pipe or process could be made: `system` is the errno.
    Spawn,
    /// The program is not there, or not one that runs (exit 127, or the spawn's ENOENT).
    NotFound,
    /// The request could not be written as JSON.
    Request,
    /// The response ran past `ToolCall::most_bytes`; the program was stopped.
    TooLarge,
    /// The program ran past `ToolCall::most_time`; it was stopped.
    TimedOut,
    /// The program's standard output is not one JSON document.
    NotJson,
    /// The output is JSON but not a response (`sq` 1, `ok`, `result` or `error`).
    NotResponse,
    /// `describe`'s output is JSON but not a description (`sq` 1, `tool`,
    /// `speaks` with 1, `commands`).
    NotDescription,
    /// The caller stopped the call (`ToolCall::stop`); the program was stopped.
    Cancelled,
};

/** @brief Fixed text for `code` (what `ToolError::what()` gives). */
[[nodiscard]] constexpr const char *describe( ToolErrorCode code ) noexcept
{
    switch( code ) {
        case ToolErrorCode::None:
            return "no error";
        case ToolErrorCode::Spawn:
            return "the tool could not be started";
        case ToolErrorCode::NotFound:
            return "no such tool, or not one that runs";
        case ToolErrorCode::Request:
            return "the request could not be written";
        case ToolErrorCode::TooLarge:
            return "the tool's response is larger than allowed";
        case ToolErrorCode::TimedOut:
            return "the tool took longer than allowed";
        case ToolErrorCode::NotJson:
            return "the tool's output is not JSON";
        case ToolErrorCode::NotResponse:
            return "the tool's output is not a response";
        case ToolErrorCode::NotDescription:
            return "the tool's output is not a description";
        case ToolErrorCode::Cancelled:
            return "the call was stopped";
    }
    return "unknown tool error";
}

/** @brief Why a call failed: sq.errors' shape. */
using ToolError = errors::Error<ToolErrorCode>;

/** @brief A `T`, or the ToolError that kept it from being had. */
template<class T>
using ToolResult = errors::Result<T, ToolErrorCode>;

/** @brief One request: which program, which command, its arguments. */
struct ToolCall
{
        /// The program: a path, or a name looked up on PATH.
        std::string program;
        /// The command, `noun.verb` as the tool names it (`recipe.plan`).
        std::string command;
        /// Its arguments: an object, or null for none.
        data::JsonValue args{};
        /**
         * @brief Where the person is, sent as the request's `context` (an
         * object, or null for none): `workspace`, `file`, `line`, `column`,
         * `selection` (`from`, `to`, `text`) and `settings` (the caller's
         * own: a plugin's, without their prefix). A tool may ignore it.
         */
        data::JsonValue context{};
        /// Asked to stop: the program is stopped and the call is Cancelled.
        std::stop_token stop{};
        /// The most response read; past it the program is stopped (TooLarge).
        std::size_t most_bytes = std::size_t{ 64 } << 20;
        /// The longest the call may take; past it the program is stopped (TimedOut).
        std::chrono::milliseconds most_time = std::chrono::minutes{ 2 };
};

/**
 * @brief A tool's answer: `ok` with `result`, or not with `code` and
 * `message` (its own words: a short stable code, a sentence for people).
 */
struct ToolResponse
{
        bool ok = false;
        data::JsonValue result{};
        std::string code{};
        std::string message{};
        /// The program's exit status (0 when ok, 1 when not, 2 an unreadable request).
        int status = 0;
        /// The tool's version, when the response says it (`version`); empty when not.
        std::string version{};
};

/** @brief What a tool's result asks the caller to do (its `kind`). */
enum class AnswerKind : std::uint8_t {
    /// Show `text`; a result with no `kind` is this, as JSON unless a string.
    text,
    /// Open `path` at `line` and `column` (1-based; 0: not said).
    open,
    /// Propose `plan` (sqedit's `replace.plan` shape) for a yes before it applies.
    edits,
    /// Show `title` and `items`; an item with a `path` opens it.
    list,
    /// Run `argv`, titled `title`, as the app runs its own (a build).
    run,
    /// The app's play window (sqIDE's test play): `action` is `start`, with
    /// `start` the start file's contents, which the app completes and
    /// writes; `stop`, which ends the game running; or `log`, which shows
    /// the last game's crash log.
    play,
};

/** @brief What a `play` answer asks of the play window. */
enum class PlayAction : std::uint8_t {
    start,
    stop,
    log,
};

/** @brief One item of a `list` answer: its label, and the place it opens, if any. */
struct AnswerItem
{
        std::string label;
        std::string path{};
        std::int64_t line = 0;
};

/** @brief A result read as an answer (`answer_of`). */
struct ToolAnswer
{
        AnswerKind kind = AnswerKind::text;
        std::string text{};
        std::string title{};
        std::string path{};
        std::int64_t line = 0;
        std::int64_t column = 0;
        data::JsonValue plan{};
        std::vector<AnswerItem> items{};
        std::vector<std::string> argv{};
        /// A `play` answer's action, and for `start` the start file's contents (an object).
        PlayAction action = PlayAction::start;
        data::JsonValue start{};
};

/**
 * @brief `result` as an answer: by its `kind` (`text`, `open`, `edits`,
 * `list`, `run`, `play`) with that kind's members, or as text when it has no kind,
 * an unknown one, or one without the members it needs (a tool written
 * before kinds still shows what it said).
 */
[[nodiscard]] ToolAnswer answer_of( const data::JsonValue &result );

/** @brief How a `health` line reads: fine, a fact, a warning, or something wrong. */
enum class HealthLevel : std::uint8_t {
    ok,
    info,
    warn,
    error,
};

/** @brief One line of a tool's `health` answer: its level, what it says, and what to do. */
struct HealthLine
{
        HealthLevel level = HealthLevel::info;
        std::string text;
        /// What to do about it; empty when there is nothing to say.
        std::string advice{};
};

/**
 * @brief A `health` result as lines: a list of `{"level": "ok" | "info" |
 * "warn" | "error", "text", "advice"}` objects (a level it does not know
 * reads as `info`); a list of strings, what is wrong as tools said it before
 * levels, as errors; any other value as one info line of its text. An empty
 * list is no lines: nothing wrong.
 */
[[nodiscard]] std::vector<HealthLine> health_of( const data::JsonValue &result );

/**
 * @brief Whether `version` (`1.2.3`, missing parts 0) is in `range`: terms
 * split by spaces, each an operator (`>=`, `>`, `<=`, `<`, `=`; none is
 * `=`) and a version, all of which must hold (`>=0.2 <0.3`). False when
 * either does not read.
 */
[[nodiscard]] bool version_in( std::string_view version, std::string_view range ) noexcept;

/**
 * @brief `call.program call`, sent `call`'s request, its response read.
 *
 * Blocks until the program exits (or is stopped): call it off the UI thread.
 * The program's standard error is discarded, as the protocol has it carry
 * only logs; its standard input is the request alone. A tool that refuses
 * (`ok` false) is a response, not a ToolError.
 */
[[nodiscard]] ToolResult<ToolResponse> call( const ToolCall &call );

/** @brief Which program to ask what it offers, and how long to give it. */
struct ToolDescribe
{
        /// The program: a path, or a name looked up on PATH.
        std::string program;
        /// The most description read; past it the program is stopped (TooLarge).
        std::size_t most_bytes = std::size_t{ 1 } << 20;
        /// The longest it may take; past it the program is stopped (TimedOut).
        std::chrono::milliseconds most_time = std::chrono::seconds{ 10 };
        /// Asked to stop (`Telegraph::work`'s token): the program is stopped, and it is Cancelled.
        std::stop_token stop{};
};

/** @brief One argument a command takes: its name, JSON type, whether it must be given. */
struct ToolArgument
{
        std::string name{};
        /// `string`, `integer`, `number`, `boolean`, `array`, `object`, as the tool says.
        std::string type{};
        bool required = false;
};

/** @brief One command a tool offers: `noun.verb`, a line for people, its arguments. */
struct ToolCommand
{
        std::string name{};
        std::string summary{};
        /// By name, as JSON keeps an object's members.
        std::vector<ToolArgument> arguments{};
};

/** @brief What `TOOL describe` says: the tool's name, version, and commands. */
struct ToolDescription
{
        std::string tool{};
        std::string version{};
        /// By name.
        std::vector<ToolCommand> commands{};

        /** @brief The command named `name`, or null. */
        [[nodiscard]] const ToolCommand *find( std::string_view name ) const noexcept;
};

/**
 * @brief `describe.program describe`, its description read.
 *
 * Blocks as call() does: call it off the UI thread. A description that does
 * not speak protocol 1 is NotDescription: none of its commands could be
 * called.
 */
[[nodiscard]] ToolResult<ToolDescription> describe_tool( const ToolDescribe &describe );

/**
 * @brief What `description` offers, as a cartridge declares it
 * (`consumers.squared.declares`, sq.declare's shape): `{"command": [...]}`,
 * each command's `id` its name, with its `summary` and its `arguments`
 * (`name`, `type`, `required`). An app keeps it at import, so it need not
 * ask the tool again at launch.
 */
[[nodiscard]] data::JsonValue declared( const ToolDescription &description );

} // namespace sq::tool
