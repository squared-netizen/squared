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

    // Context: sent as the request's `context`, when there is one.
    auto told = call( { .program = echo,
                        .command = "thing.do",
                        .context = JsonValue(
                            JsonValue::Object{ { "file", JsonValue( "src/main.cpp" ) },
                                               { "line", JsonValue( std::uint64_t{ 12 } ) } } ) } );
    check( told.has_value() && told->result.find( "context" ) != nullptr &&
               told->result.find( "context" )->find( "file" ) != nullptr,
           "the request's context, as sent" );
    check( answered.has_value() && answered->result.find( "context" ) == nullptr,
           "no context: none sent" );

    // A version said in the response is kept.
    const std::string versioned = tool(
        dir, "versioned",
        "cat >/dev/null; printf '{\"sq\":1,\"ok\":true,\"version\":\"0.2.1\",\"result\":1}'" );
    auto said_version = call( { .program = versioned, .command = "x" } );
    check( said_version.has_value() && said_version->version == "0.2.1", "the tool's version" );

    // Stopped by the caller: the program is stopped, the call Cancelled, soon.
    std::stop_source stopping;
    std::thread later( [&stopping] {
        std::this_thread::sleep_for( std::chrono::milliseconds{ 200 } );
        stopping.request_stop();
    } );
    const auto stop_started = std::chrono::steady_clock::now();
    auto cancelled = call( { .program = slow, .command = "x", .stop = stopping.get_token() } );
    later.join();
    check( !cancelled.has_value() && cancelled.error().code == ToolErrorCode::Cancelled &&
               std::chrono::steady_clock::now() - stop_started < std::chrono::seconds{ 5 },
           "a call stopped: Cancelled, the tool stopped" );

    // Health: lines with levels and advice, or what is wrong as it was said.
    const auto health = []( std::string_view json ) {
        auto parsed = sq::data::parse_json( json );
        return health_of( parsed.has_value() ? *parsed : JsonValue() );
    };
    const std::vector<HealthLine> levels = health(
        R"([{"level": "ok", "text": "tiles found"},)"
        R"({"level": "warn", "text": "old map", "advice": "map.upgrade"}, {"level": "odd", "text": "x"}])" );
    check( levels.size() == 3 && levels[0].level == HealthLevel::ok &&
               levels[0].text == "tiles found" && levels[1].level == HealthLevel::warn &&
               levels[1].advice == "map.upgrade" && levels[2].level == HealthLevel::info,
           "health: levels, advice, an unknown level as info" );
    const std::vector<HealthLine> wrong = health( R"(["no tiles", "no maps"])" );
    check( wrong.size() == 2 && wrong[0].level == HealthLevel::error && wrong[1].text == "no maps",
           "health: strings, as before levels, are errors" );
    check( health( "[]" ).empty() && health( "null" ).empty(), "health: nothing wrong" );
    check( health( R"("fine")" ).size() == 1 && health( R"("fine")" )[0].text == "fine",
           "health: a string, one line" );

    // Answers: by kind, or as text.
    const auto answer = []( std::string_view json ) {
        auto parsed = sq::data::parse_json( json );
        return answer_of( parsed.has_value() ? *parsed : JsonValue() );
    };
    check( answer( R"("plain")" ).kind == AnswerKind::text &&
               answer( R"("plain")" ).text == "plain",
           "a string: text" );
    check( answer( R"({"n": 1})" ).kind == AnswerKind::text &&
               answer( R"({"n": 1})" ).text.find( "\"n\"" ) != std::string::npos,
           "no kind: its JSON as text" );
    const ToolAnswer opened = answer( R"({"kind": "open", "path": "a.cpp", "line": 3})" );
    check( opened.kind == AnswerKind::open && opened.path == "a.cpp" && opened.line == 3 &&
               opened.column == 0,
           "open" );
    check( answer( R"({"kind": "open"})" ).kind == AnswerKind::text, "open with no path: text" );
    const ToolAnswer edits = answer( R"({"kind": "edits", "plan": {"files": []}})" );
    check( edits.kind == AnswerKind::edits && edits.plan.find( "files" ) != nullptr, "edits" );
    const ToolAnswer listed = answer(
        R"({"kind": "list", "title": "Maps", "items": ["one", {"label": "two", "path": "b", "line": 2}]})" );
    check( listed.kind == AnswerKind::list && listed.title == "Maps" && listed.items.size() == 2 &&
               listed.items[1].path == "b" && listed.items[1].line == 2,
           "list" );
    const ToolAnswer ran = answer( R"({"kind": "run", "argv": ["sqgame", "--map", "town"]})" );
    check( ran.kind == AnswerKind::run && ran.argv.size() == 3, "run" );
    check( answer( R"({"kind": "run", "argv": []})" ).kind == AnswerKind::text,
           "run with nothing: text" );
    // The play window: start with its start file, stop, log; anything else as text.
    const ToolAnswer play = answer(
        R"({"kind": "play", "action": "start", "start": {"version": 1, "start": "campaign"}})" );
    check( play.kind == AnswerKind::play && play.action == PlayAction::start &&
               play.start.find( "version" ) != nullptr,
           "play start" );
    check( answer( R"({"kind": "play", "action": "stop"})" ).action == PlayAction::stop &&
               answer( R"({"kind": "play", "action": "log"})" ).kind == AnswerKind::play,
           "play stop and log" );
    check( answer( R"({"kind": "play", "action": "start"})" ).kind == AnswerKind::text &&
               answer( R"({"kind": "play", "action": "jump"})" ).kind == AnswerKind::text,
           "a play answer without what it needs reads as text" );
    check( answer( R"({"kind": "dance"})" ).kind == AnswerKind::text, "an unknown kind: text" );

    // Versions in a range.
    check( version_in( "0.2.1", ">=0.2 <0.3" ) && version_in( "0.2", ">=0.2 <0.3" ) &&
               !version_in( "0.3.0", ">=0.2 <0.3" ) && !version_in( "0.1.9", ">=0.2 <0.3" ),
           "a version in a range" );
    check( version_in( "1.0.0", "1" ) && version_in( "1.2.3", "=1.2.3" ) &&
               version_in( "2.0", ">1.9.9" ) && version_in( "1.0", "<=1" ),
           "each operator" );
    check( !version_in( "x", ">=0" ) && !version_in( "1.0", ">=y" ) && !version_in( "1.0", "" ) &&
               !version_in( "1.2.3.4", ">=1" ),
           "what does not read: false" );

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
    std::stop_source stop_describing;
    stop_describing.request_stop();
    auto describe_stopped =
        describe_tool( { .program = slow, .stop = stop_describing.get_token() } );
    check( !describe_stopped.has_value() &&
               describe_stopped.error().code == ToolErrorCode::Cancelled,
           "describe, asked to stop: Cancelled" );

    std::error_code ec;
    std::filesystem::remove_all( dir, ec );
    if( failures != 0 ) {
        std::fprintf( stderr, "%d failed\n", failures );
        return 1;
    }
    std::puts( "ok   call_test" );
    return 0;
}
