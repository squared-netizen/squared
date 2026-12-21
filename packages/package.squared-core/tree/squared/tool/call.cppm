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
};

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
};

/** @brief One argument a command takes: its name, JSON type, whether it must be given. */
struct ToolArgument
{
        std::string name;
        /// `string`, `integer`, `number`, `boolean`, `array`, `object`, as the tool says.
        std::string type;
        bool required = false;
};

/** @brief One command a tool offers: `noun.verb`, a line for people, its arguments. */
struct ToolCommand
{
        std::string name;
        std::string summary;
        /// By name, as JSON keeps an object's members.
        std::vector<ToolArgument> arguments;
};

/** @brief What `TOOL describe` says: the tool's name, version, and commands. */
struct ToolDescription
{
        std::string tool;
        std::string version;
        /// By name.
        std::vector<ToolCommand> commands;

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
