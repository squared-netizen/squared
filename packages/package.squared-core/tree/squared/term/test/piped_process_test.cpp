// PipedProcess: a program on pipes. cat gives back what is written to its
// stdin, ending when stdin does; sh writes to stderr and exits with a code;
// a program not on PATH exits 127 and says so on stderr; end() stops one
// that ignores its stdin; run_to_end reads a short one whole, and ends one
// that runs too long or writes too much.

#include <signal.h>
#include <stdio.h>

import std;
import sq.term;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "piped_process_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );     \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using sq::term::PipedProcess;
using sq::term::PtyConfig;

/// Everything the program writes until `until` holds or two seconds pass.
std::string read_while( PipedProcess &p, bool errors, auto until )
{
    std::string got;
    std::array<std::byte, 256> buffer{};
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 2 );
    while( !until( got ) && std::chrono::steady_clock::now() < deadline ) {
        static_cast<void>( p.wait_readable( 50 ) );
        const std::size_t n = errors ? p.read_errors( buffer ) : p.read( buffer );
        got.append( reinterpret_cast<const char *>( buffer.data() ), n );
    }
    return got;
}

std::optional<sq::term::ProcessExit> wait_exit( PipedProcess &p )
{
    for( int i = 0; i < 200; ++i ) {
        if( auto e = p.poll_exit() ) {
            return e;
        }
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
    }
    return std::nullopt;
}

void cat_echoes()
{
    PipedProcess p;
    PtyConfig config;
    config.program = "cat";
    CHECK( p.spawn( config ).has_value() && p.pid() > 0 );
    CHECK( p.write( std::string_view( "hello\n" ) ) == 6 );
    const std::string got =
        read_while( p, false, []( const std::string &s ) { return s.size() >= 6; } );
    CHECK( got == "hello\n" );
    p.end(); // stdin closed: cat ends by itself
    CHECK( p.poll_exit() && p.poll_exit()->code == 0 && p.poll_exit()->signal == 0 );
}

void stderr_and_exit_code()
{
    PipedProcess p;
    PtyConfig config;
    config.program = "sh";
    const std::array<std::string_view, 2> args{ "-c", "echo oops >&2; exit 3" };
    config.arguments = args;
    CHECK( p.spawn( config ).has_value() );
    const std::string err =
        read_while( p, true, []( const std::string &s ) { return s == "oops\n"; } );
    CHECK( err == "oops\n" );
    const auto ended = wait_exit( p );
    CHECK( ended && ended->code == 3 );
}

void missing_program()
{
    PipedProcess p;
    PtyConfig config;
    config.program = "no-such-program-here";
    CHECK( p.spawn( config ).has_value() );
    const std::string err =
        read_while( p, true, []( const std::string &s ) { return s.ends_with( "\n" ); } );
    CHECK( err.find( "no-such-program-here" ) != std::string::npos );
    const auto ended = wait_exit( p );
    CHECK( ended && ended->code == 127 );
}

void end_stops_one_that_will_not()
{
    PipedProcess p;
    PtyConfig config;
    config.program = "sleep";
    const std::array<std::string_view, 1> args{ "30" };
    config.arguments = args;
    CHECK( p.spawn( config ).has_value() );
    const auto started = std::chrono::steady_clock::now();
    p.end();
    CHECK( std::chrono::steady_clock::now() - started < std::chrono::seconds( 2 ) );
    CHECK( p.poll_exit() && p.poll_exit()->signal != 0 && p.closed() );
}

void runs_to_end()
{
    PtyConfig config;
    config.program = "sh";
    const std::array<std::string_view, 2> args{ "-c", "echo out; echo err >&2; cat; exit 4" };
    config.arguments = args;
    const auto ran = sq::term::run_to_end( config ); // cat: its stdin is closed, so it ends
    CHECK( ran.has_value() && ran->output == "out\n" && ran->errors == "err\n" );
    CHECK( ran->exit.code == 4 && !ran->cut_short );

    const std::array<std::string_view, 1> long_sleep{ "30" };
    config.program = "sleep";
    config.arguments = long_sleep;
    const auto started = std::chrono::steady_clock::now();
    const auto slept = sq::term::run_to_end( config, { .timeout_ms = 100 } );
    CHECK( slept.has_value() && slept->cut_short && slept->exit.signal != 0 );
    CHECK( std::chrono::steady_clock::now() - started < std::chrono::seconds( 2 ) );

    // Asked to stop: ended at once, not at its limit.
    std::stop_source stop;
    stop.request_stop();
    const auto from = std::chrono::steady_clock::now();
    const auto stopped = sq::term::run_to_end( config, {}, stop.get_token() );
    CHECK( stopped.has_value() && stopped->cut_short );
    CHECK( std::chrono::steady_clock::now() - from < std::chrono::seconds( 5 ) );

    const std::array<std::string_view, 2> loud{ "-c", "yes | head -c 100000" };
    config.program = "sh";
    config.arguments = loud;
    const auto cut = sq::term::run_to_end( config, { .most_bytes = 1000 } );
    CHECK( cut.has_value() && cut->cut_short && cut->output.size() < 100000 );

    config.program = "";
    CHECK( !sq::term::run_to_end( config ).has_value() );
}

// Both on one pipe, in the order written; asked to end, with no wait.
void errors_with_output()
{
    PipedProcess p;
    PtyConfig config;
    config.program = "sh";
    config.errors_with_output = true;
    const std::array<std::string_view, 2> args{ "-c", "echo 1; echo 2 >&2; echo 3; sleep 30" };
    config.arguments = args;
    CHECK( p.spawn( config ).has_value() && p.fd() >= 0 && p.errors_closed() );
    CHECK( read_while( p, false, []( const std::string &s ) { return s.size() >= 6; } ) ==
           "1\n2\n3\n" );
    p.ask_to_end();
    const auto ended = wait_exit( p );
    CHECK( ended && ended->signal == SIGTERM );
}

int handled = 0;
void on_signal( int ) noexcept
{
    ++handled;
}

// A program starts afresh: no signal of ours ignored or held, and what we do
// with them is as it was, though the child shared our memory. From several
// threads at once, each has its own output.
void starts_afresh()
{
    struct sigaction ours{};
    ours.sa_handler = on_signal;
    CHECK( ::sigaction( SIGUSR1, &ours, nullptr ) == 0 );
    ours.sa_handler = SIG_IGN;
    CHECK( ::sigaction( SIGPIPE, &ours, nullptr ) == 0 );
    PtyConfig config;
    config.program = "sh";
    const std::array<std::string_view, 2> args{
        "-c", "sed -n 's/^Sig\\(Blk\\|Ign\\|Cgt\\):\\t//p' /proc/self/status | tr -d '0\\n'"
    };
    config.arguments = args;
    const auto ran = sq::term::run_to_end( config );
    CHECK( ran.has_value() && ran->exit.code == 0 && ran->output.empty() );
    ::raise( SIGUSR1 );
    CHECK( handled == 1 );
    struct sigaction now{};
    CHECK( ::sigaction( SIGPIPE, nullptr, &now ) == 0 && now.sa_handler == SIG_IGN );

    std::atomic<int> right = 0;
    {
        std::vector<std::jthread> threads;
        for( int t = 0; t < 8; ++t ) {
            threads.emplace_back( [&right, t] {
                for( int i = 0; i < 25; ++i ) {
                    const std::string word = std::to_string( ( t * 100 ) + i );
                    const std::array<std::string_view, 1> say{ word };
                    const auto said =
                        sq::term::run_to_end( { .program = "echo", .arguments = say } );
                    right += said.has_value() && said->output == word + "\n" ? 1 : 0;
                }
            } );
        }
    }
    CHECK( right == 200 );
}

} // namespace

int main()
{
    cat_echoes();
    stderr_and_exit_code();
    missing_program();
    end_stops_one_that_will_not();
    runs_to_end();
    errors_with_output();
    starts_afresh();
    std::printf( "piped_process_test: ok (sizeof(PipedProcess) %zu)\n", sizeof( PipedProcess ) );
    return 0;
}
