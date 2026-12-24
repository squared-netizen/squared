
#include <arpa/inet.h>
#include <assert.h>
#include <dlfcn.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

import sq.dev;

import std;

namespace
{

// A listener on an OS-chosen loopback port, standing in for `nc -klu`.
struct Listener
{
        int fd = -1;
        std::uint16_t port = 0;

        Listener()
        {
            fd = ::socket( AF_INET, SOCK_DGRAM, 0 );
            sockaddr_in a{};
            a.sin_family = AF_INET;
            a.sin_addr.s_addr = htonl( INADDR_LOOPBACK );
            a.sin_port = 0;
            assert( ::bind( fd, reinterpret_cast<sockaddr *>( &a ), sizeof( a ) ) == 0 );
            socklen_t len = sizeof( a );
            assert( ::getsockname( fd, reinterpret_cast<sockaddr *>( &a ), &len ) == 0 );
            port = ntohs( a.sin_port );
            timeval timeout{ 2, 0 };
            ::setsockopt( fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof( timeout ) );
        }
        ~Listener() { ::close( fd ); }

        // Every datagram that arrives before the timeout, or until END.
        std::vector<std::string> collect( bool stop_at_end ) const
        {
            std::vector<std::string> lines;
            char buffer[1100];
            while( true ) {
                const ssize_t n = ::recv( fd, buffer, sizeof( buffer ), 0 );
                if( n < 0 ) {
                    break;
                }
                lines.emplace_back( buffer, static_cast<std::size_t>( n ) );
                if( stop_at_end && lines.back() == "END" ) {
                    break;
                }
                if( !stop_at_end ) {
                    break;
                }
            }
            return lines;
        }
};

volatile std::uintptr_t text_bytes = 0x796e6fU; // "ony": what a freed object's vtable slot held
volatile int after_the_call = 0;

/// A call through a function pointer that holds text, not code: the jump
/// faults where no unwind tables are (a phone's SIGBUS, Dec 24 2026).
[[gnu::noinline]] void call_through_text()
{
    using Function = void ( * )();
    // NOLINTNEXTLINE(performance-no-int-to-ptr)
    const auto bad = reinterpret_cast<Function>( static_cast<std::uintptr_t>( text_bytes ) );
    bad();
    after_the_call = after_the_call + 1; // not a tail call: it returns here
}

/// The offset of `address` in its module, as a trace line writes it.
std::uintptr_t offset_of( const void *address )
{
    Dl_info info{};
    assert( ::dladdr( address, &info ) != 0 && info.dli_fbase != nullptr );
    return reinterpret_cast<std::uintptr_t>( address ) -
           reinterpret_cast<std::uintptr_t>( info.dli_fbase );
}

} // namespace

int main()
{
    using namespace sq::dev;

    // Closed sink: sending is a no-op, not a crash.
    log_line( "nobody is listening" );

    Listener listener;

    // A line arrives intact, and a second open is refused.
    assert( open_log_sink( { .port = listener.port, .catch_crashes = false } ) ==
            LogSinkStatus::Opened );
    assert( open_log_sink( { .port = listener.port } ) == LogSinkStatus::AlreadyOpen );
    log_line( "hello from the device" );
    auto got = listener.collect( false );
    assert( got.size() == 1 && got[0] == "hello from the device" );

    // Long lines are cut, not dropped.
    log_line( std::string( 5000, 'x' ) );
    got = listener.collect( false );
    assert( got.size() == 1 && got[0].size() == 1000 );
    close_log_sink();

    // After close, nothing is sent.
    log_line( "dropped" );
    {
        timeval quick{ 0, 200000 };
        ::setsockopt( listener.fd, SOL_SOCKET, SO_RCVTIMEO, &quick, sizeof( quick ) );
        char b[16];
        assert( ::recv( listener.fd, b, sizeof( b ), 0 ) < 0 );
        timeval timeout{ 2, 0 };
        ::setsockopt( listener.fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof( timeout ) );
    }

    // A real crash in a child: the report arrives, and the child still dies
    // of the signal, so the system's own report is not suppressed.
    const pid_t child = ::fork();
    assert( child >= 0 );
    if( child == 0 ) {
        if( open_log_sink( { .port = listener.port } ) != LogSinkStatus::Opened ) {
            _exit( 90 );
        }
        log_line( "about to crash" );
        volatile int *null_pointer = nullptr;
        *null_pointer = 1;
        _exit( 91 );
    }
    const auto report = listener.collect( true );
    int status = 0;
    ::waitpid( child, &status, 0 );

    assert( WIFSIGNALED( status ) && WTERMSIG( status ) == SIGSEGV );
    assert( report.size() >= 4 );
    assert( report[0] == "about to crash" );
    assert( report[1].rfind( "CRASH SIGSEGV (11)", 0 ) == 0 );
    assert( report[2].rfind( "  #0 pc ", 0 ) == 0 );
    // The unwinder got past the handler: a trace of frame 0 alone is the
    // failure a noexcept callback caused once (crash_trace.hpp).
    assert( report.size() >= 5 && report[3].rfind( "  #1 pc ", 0 ) == 0 );
    // The handler's own frames are dropped: frame 0's address (after "#0 ")
    // is not unwound a second time below it.
    const std::string fault = report[2].substr( 5 );
    for( std::size_t i = 3; i + 1 < report.size(); ++i ) {
        assert( report[i].find( fault ) == std::string::npos );
    }
    assert( report.back() == "END" );

    // A jump to an address with no code: the unwinder can't leave it, so
    // the frames below come from the saved registers, and one of them is
    // in the function that made the call.
    const pid_t jumper = ::fork();
    assert( jumper >= 0 );
    if( jumper == 0 ) {
        if( open_log_sink( { .port = listener.port } ) != LogSinkStatus::Opened ) {
            _exit( 90 );
        }
        call_through_text();
        _exit( 91 );
    }
    const auto jumped = listener.collect( true );
    ::waitpid( jumper, &status, 0 );
    assert( WIFSIGNALED( status ) );
    assert( jumped.size() >= 4 && jumped[0].rfind( "CRASH ", 0 ) == 0 );
    assert( jumped[1] == "  #0 pc 0x796e6f" );
    const std::uintptr_t caller = offset_of( reinterpret_cast<const void *>( &call_through_text ) );
    bool found_caller = false;
    for( std::size_t i = 2; i + 1 < jumped.size(); ++i ) {
        const std::size_t at = jumped[i].find( " pc 0x" );
        if( at == std::string::npos ) {
            continue;
        }
        const std::uintptr_t pc = std::stoull( jumped[i].substr( at + 6 ), nullptr, 16 );
        found_caller = found_caller || ( pc > caller && pc < caller + 256U );
    }
    assert( found_caller );

    std::printf( "dev log: all assertions passed\n" );
    for( const auto &line : report ) {
        std::printf( "  %s\n", line.c_str() );
    }
    for( const auto &line : jumped ) {
        std::printf( "  %s\n", line.c_str() );
    }
    return 0;
}
