// DapClient against a real lldb-dap (skipped when there is none on PATH,
// as nvim_mode_test is without nvim): dap_debuggee started, stopped at a
// breakpoint in add(), its frames and locals read, a step over and a step
// out, then on to its end and its exit code.

#include <stdio.h>

import sq.code;
import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "dap_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );               \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq;
using State = code::DapClient::State;

[[nodiscard]] bool on_path( std::string_view program )
{
    const char *path = std::getenv( "PATH" );
    std::string_view rest = path != nullptr ? path : "";
    while( !rest.empty() ) {
        const std::size_t colon = std::min( rest.find( ':' ), rest.size() );
        std::error_code error;
        if( std::filesystem::exists( std::filesystem::path( rest.substr( 0, colon ) ) / program,
                                     error ) ) {
            return true;
        }
        rest.remove_prefix( std::min( colon + 1, rest.size() ) );
    }
    return false;
}

/// Polls until `done`, for up to twenty seconds (an adapter's first start reads a lot).
template<typename Done>
bool until( code::DapClient &client, Done done )
{
    for( int i = 0; i < 2000; ++i ) {
        client.poll();
        if( done() ) {
            return true;
        }
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
    }
    return false;
}

[[nodiscard]] const code::DapVariable *local( const code::DapClient &client, std::string_view name )
{
    for( const code::DapVariable &v : client.locals() ) {
        if( v.name == name ) {
            return &v;
        }
    }
    return nullptr;
}

} // namespace

int main()
{
    if( !on_path( "lldb-dap" ) ) {
        std::puts( "dap_test: no lldb-dap on PATH, skipped" );
        return 0;
    }
    // Where to stop: the debuggee's "stop here" line, 0 first.
    const std::filesystem::path source = std::filesystem::canonical( "test/dap_debuggee.cpp" );
    std::uint32_t stop_line = 0;
    {
        std::ifstream in( source );
        std::string line;
        for( std::uint32_t n = 0; std::getline( in, line ); ++n ) {
            if( line.find( "// stop here" ) != std::string::npos ) {
                stop_line = n;
            }
        }
    }
    CHECK( stop_line != 0 );

    code::DapClient client;
    code::DapClient::Options options;
    options.program = DAP_DEBUGGEE;
    options.directory = std::filesystem::current_path().string();
    // The adapter given an environment of its own, as an app gives it one
    // (an Android app's has no TMPDIR): only what it needs.
    const char *path = std::getenv( "PATH" );
    options.adapter_environment = { std::string( "PATH=" ) + ( path != nullptr ? path : "" ),
                                    "TMPDIR=" + std::filesystem::temp_directory_path().string(),
                                    "LANG=C.UTF-8" };
    const std::array<std::uint32_t, 1> lines{ stop_line };
    client.set_breakpoints( source.string(), lines );
    CHECK( client.start( options ).has_value() );

    // At the breakpoint: add() innermost, in the debuggee's source, a and b.
    CHECK( until( client, [&] {
        return client.state() == State::stopped || client.state() == State::ended;
    } ) );
    CHECK( client.state() == State::stopped );
    CHECK( client.breakpoints( source.string() ).size() == 1 &&
           client.breakpoints( source.string() )[0].verified );
    CHECK( until( client, [&] { return !client.locals().empty(); } ) );
    CHECK( client.frames().size() >= 2 &&
           client.frames()[0].name.find( "add" ) != std::string::npos );
    CHECK( client.frames()[0].line == stop_line &&
           client.frames()[0].path.ends_with( "dap_debuggee.cpp" ) );
    CHECK( local( client, "a" ) != nullptr && local( client, "a" )->value == "3" );
    CHECK( local( client, "b" ) != nullptr && local( client, "b" )->value == "4" );

    // A step over: the next line, sum made.
    client.step_over();
    CHECK( client.state() == State::running );
    CHECK( until( client, [&] {
        return client.state() == State::stopped && local( client, "sum" ) != nullptr &&
               local( client, "sum" )->value == "7";
    } ) );
    CHECK( client.frames()[0].line == stop_line + 1 );

    // Out to main, then a frame chosen by hand: main's x.
    client.step_out();
    CHECK( until( client, [&] {
        return client.state() == State::stopped && !client.frames().empty() &&
               client.frames()[0].name.find( "main" ) != std::string::npos &&
               local( client, "x" ) != nullptr;
    } ) );
    CHECK( local( client, "x" )->value == "3" );

    // On to its end: it returns 0 when add() gave 7.
    client.resume();
    CHECK( until( client, [&] { return client.state() == State::ended; } ) );
    CHECK( client.exit_code() == 0 );
    client.stop();
    CHECK( client.state() == State::idle );
    std::puts( "dap_test: ok" );
    return 0;
}
