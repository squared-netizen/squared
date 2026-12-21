// sq.tool's call: a tool's answer read, its refusal kept as a response, and
// what is not an answer (no program, not JSON, too large, too long) told
// apart. The tools here are small shell scripts written for the test.

#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>

import std;
import sq.tool;

namespace
{

int failures = 0;

void check( bool ok, std::string_view what )
{
    if( !ok ) {
        ++failures;
        std::fprintf( stderr, "FAIL %.*s\n", static_cast<int>( what.size() ), what.data() );
    }
}

std::string tool( const std::filesystem::path &dir, std::string_view name, std::string_view body )
{
    const auto path = dir / name;
    std::ofstream( path ) << "#!/bin/sh\n" << body << "\n";
    ::chmod( path.c_str(), 0755 );
    return path.string();
}

} // namespace

int main()
{
    using namespace sq::tool;
    using sq::data::JsonValue;
    const auto dir =
        std::filesystem::temp_directory_path() / std::format( "sq-tool-test-{}", ::getpid() );
    std::filesystem::create_directories( dir );

    // Echo: the request back as the result, so what was sent can be checked.
    const std::string echo = tool( dir, "echo",
                                   "[ \"$1\" = call ] || exit 2\n"
                                   "printf '{\"sq\":1,\"ok\":true,\"result\":'; cat; printf '}'" );
    auto answered = call(
        { .program = echo,
          .command = "thing.do",
          .args = JsonValue( JsonValue::Object{ { "n", JsonValue( std::uint64_t{ 3 } ) } } ) } );
    check( answered.has_value() && answered->ok && answered->status == 0,
           "an answer: ok, status 0" );
    if( answered.has_value() ) {
        const JsonValue *command = answered->result.find( "command" );
        const JsonValue *args = answered->result.find( "args" );
        check( command != nullptr && command->string_if() != nullptr &&
                   *command->string_if() == "thing.do",
               "the request's command, as sent" );
        check( args != nullptr && args->find( "n" ) != nullptr, "the request's args, as sent" );
    }

    // A request larger than a pipe holds, answered as it is read: no stall.
    const std::string big( std::size_t{ 3 } << 20, 'x' );
    auto large = call( { .program = echo,
                         .command = "big",
                         .args = JsonValue( JsonValue::Object{ { "s", JsonValue( big ) } } ) } );
    check( large.has_value() && large->ok && large->result.find( "args" ) != nullptr &&
               large->result.find( "args" )->find( "s" )->string_if()->size() == big.size(),
           "a 3 MiB request, and its echo, through the pipes" );

    // A tool that answers without reading its request.
    const std::string early =
        tool( dir, "early", "printf '{\"sq\":1,\"ok\":true,\"result\":null}'" );
    auto unread = call( { .program = early,
                          .command = "x",
                          .args = JsonValue( JsonValue::Object{ { "s", JsonValue( big ) } } ) } );
    check( unread.has_value() && unread->ok, "a tool that never reads its request: its answer" );

    const std::string refuses = tool(
        dir, "refuses",
        "cat >/dev/null; echo log >&2; "
        "printf '{\"sq\":1,\"ok\":false,\"error\":{\"code\":\"no_recipe\",\"message\":\"none\"}}'; "
        "exit 1" );
    auto refused = call( { .program = refuses, .command = "x" } );
    check( refused.has_value() && !refused->ok && refused->code == "no_recipe" &&
               refused->message == "none" && refused->status == 1,
           "a refusal is a response, with its code and message" );

    auto missing = call( { .program = ( dir / "nothing" ).string(), .command = "x" } );
    check( !missing.has_value() && missing.error().code == ToolErrorCode::NotFound,
           "no such program: NotFound" );
    auto missing_on_path = call( { .program = "sq-tool-test-no-such-tool", .command = "x" } );
    check( !missing_on_path.has_value() && missing_on_path.error().code == ToolErrorCode::NotFound,
           "no such program on PATH: NotFound" );

    const std::string chatty = tool( dir, "chatty", "echo hello" );
    auto not_json = call( { .program = chatty, .command = "x" } );
    check( !not_json.has_value() && not_json.error().code == ToolErrorCode::NotJson,
           "output not JSON: NotJson" );

    const std::string other = tool( dir, "other", "printf '{\"sq\":2,\"ok\":true}'" );
    auto not_response = call( { .program = other, .command = "x" } );
    check( !not_response.has_value() && not_response.error().code == ToolErrorCode::NotResponse,
           "JSON that is not a response: NotResponse" );

    const std::string flood = tool( dir, "flood", "while :; do printf 'xxxxxxxxxxxxxxxx'; done" );
    auto too_large = call( { .program = flood, .command = "x", .most_bytes = 1 << 16 } );
    check( !too_large.has_value() && too_large.error().code == ToolErrorCode::TooLarge,
           "a response past most_bytes: TooLarge, the tool stopped" );

    const std::string slow = tool( dir, "slow", "sleep 30" );
    const auto started = std::chrono::steady_clock::now();
    auto timed_out =
        call( { .program = slow, .command = "x", .most_time = std::chrono::milliseconds{ 200 } } );
    check( !timed_out.has_value() && timed_out.error().code == ToolErrorCode::TimedOut &&
               std::chrono::steady_clock::now() - started < std::chrono::seconds{ 10 },
           "a tool past most_time: TimedOut, the tool stopped" );

    // describe: what a tool offers, read from `TOOL describe`.
    const std::string describes = tool(
        dir, "describes",
        "[ \"$1\" = describe ] || exit 2\n"
        "printf '{\"sq\":1,\"tool\":\"map\",\"version\":\"0.2.0\",\"speaks\":[1],\"commands\":{'\n"
        "printf '\"map.open\":{\"summary\":\"open a map\",\"args\":{\"path\":{\"type\":\"string\","
        "\"required\":true},\"z\":{\"type\":\"integer\"}},\"result\":{\"type\":\"object\"}},'\n"
        "printf '\"game.run\":{\"summary\":\"run the game\"}}}'" );
    auto described = describe_tool( { .program = describes } );
    check( described.has_value() && described->tool == "map" && described->version == "0.2.0" &&
               described->commands.size() == 2,
           "a description: its tool, version and commands" );
    if( described.has_value() ) {
        const ToolCommand *open = described->find( "map.open" );
        check( open != nullptr && open->summary == "open a map" && open->arguments.size() == 2 &&
                   open->arguments[0].name == "path" && open->arguments[0].type == "string" &&
                   open->arguments[0].required && open->arguments[1].name == "z" &&
                   !open->arguments[1].required,
               "a command's summary and arguments, each with its type and whether required" );
        const ToolCommand *run = described->find( "game.run" );
        check( run != nullptr && run->arguments.empty(), "a command with no arguments" );
        check( described->find( "map.close" ) == nullptr, "a command not offered: null" );
        // As a cartridge declares it, kept at import: each command's id its name.
        const sq::data::JsonValue kept = declared( *described );
        const sq::data::JsonValue *commands = kept.find( "command" );
        const sq::data::JsonValue::Array *list =
            commands != nullptr ? commands->array_if() : nullptr;
        check( list != nullptr && list->size() == 2, "declared: one item per command" );
        if( list != nullptr && list->size() == 2 ) {
            const sq::data::JsonValue *id = ( *list )[0].find( "id" );
            const sq::data::JsonValue *args = ( *list )[0].find( "arguments" );
            check( id != nullptr && id->string_if() != nullptr && !id->string_if()->empty() &&
                       args != nullptr && args->array_if() != nullptr,
                   "declared: an id and arguments" );
        }
    }
    const std::string newer =
        tool( dir, "newer", "printf '{\"sq\":1,\"tool\":\"x\",\"speaks\":[2],\"commands\":{}}'" );
    auto unspoken = describe_tool( { .program = newer } );
    check( !unspoken.has_value() && unspoken.error().code == ToolErrorCode::NotDescription,
           "a description that does not speak 1: NotDescription" );
    auto answer_not_description = describe_tool( { .program = refuses } );
    check( !answer_not_description.has_value() &&
               answer_not_description.error().code == ToolErrorCode::NotDescription,
           "a response where a description should be: NotDescription" );
    auto describe_missing = describe_tool( { .program = ( dir / "nothing" ).string() } );
    check( !describe_missing.has_value() &&
               describe_missing.error().code == ToolErrorCode::NotFound,
           "describe, no such program: NotFound" );
    auto describe_slow =
        describe_tool( { .program = slow, .most_time = std::chrono::milliseconds{ 200 } } );
    check( !describe_slow.has_value() && describe_slow.error().code == ToolErrorCode::TimedOut,
           "describe past most_time: TimedOut" );

    std::error_code ec;
    std::filesystem::remove_all( dir, ec );
    if( failures != 0 ) {
        std::fprintf( stderr, "%d failed\n", failures );
        return 1;
    }
    std::puts( "ok   call_test" );
    return 0;
}
