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

    std::error_code ec;
    std::filesystem::remove_all( dir, ec );
    if( failures != 0 ) {
        std::fprintf( stderr, "%d failed\n", failures );
        return 1;
    }
    std::puts( "ok   call_test" );
    return 0;
}
