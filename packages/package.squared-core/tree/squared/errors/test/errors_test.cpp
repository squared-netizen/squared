// sq.errors: the error shape's size and use, and the map guard against a
// real file cut short under its mapping, with other SIGBUS handlers before
// and after it.

#include <assert.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

import sq.errors;

import std;

namespace probe
{

enum class ProbeCode : std::uint8_t { None, Broken };

constexpr const char *describe( ProbeCode code ) noexcept
{
    return code == ProbeCode::None ? "nothing wrong" : "broken";
}

using ProbeError = sq::errors::Error<ProbeCode>;

sq::errors::Result<int, ProbeCode> half( int value ) noexcept
{
    if( value % 2 != 0 ) {
        return std::unexpected( ProbeError{ .code = ProbeCode::Broken, .system = 22, .at = 3 } );
    }
    return value / 2;
}

} // namespace probe

namespace
{

volatile sig_atomic_t g_before = 0; // SIGBUSes the handler before the guard got
volatile sig_atomic_t g_after = 0;  // SIGBUSes the handler after it kept

void before_guard( int /*signal*/, siginfo_t * /*info*/, void * /*context*/ )
{
    g_before = g_before + 1;
}

void after_guard( int signal, siginfo_t *info, void * /*context*/ )
{
    if( sq::errors::recover_fault( signal, info ) ) {
        return;
    }
    g_after = g_after + 1;
}

void error_shape()
{
    using probe::ProbeCode;
    using probe::ProbeError;
    static_assert( sizeof( ProbeError ) <= 12 );
    static_assert( std::is_trivially_copyable_v<ProbeError> );
    assert( ProbeError{} == ProbeError{ .code = ProbeCode::None } );
    assert( std::string_view( ProbeError{}.what() ) == "nothing wrong" );

    // A result is never read as a bool: before sq.errors `if( call() )`
    // meant "it failed", so that line must not build against a result.
    using Half = sq::errors::Result<int, ProbeCode>;
    static_assert( !std::is_constructible_v<bool, Half> );
    static_assert( !std::is_convertible_v<Half, bool> );
    static_assert( sizeof( Half ) == sizeof( std::expected<int, ProbeError> ) );

    const auto even = probe::half( 4 );
    assert( even.has_value() && *even == 2 );
    const auto odd = probe::half( 3 );
    assert( !odd.has_value() );
    assert( odd.error().code == ProbeCode::Broken && odd.error().system == 22 &&
            odd.error().at == 3 );
    assert( std::string_view( odd.error().what() ) == "broken" );
}

/** @brief A file of `size` bytes of 'x' at `path`, mapped; the descriptor stays open in `fd`. */
const char *mapped_file( const std::string &path, std::size_t size, int &fd )
{
    fd = ::open( path.c_str(), O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600 );
    assert( fd >= 0 );
    const std::string bytes( size, 'x' );
    assert( ::write( fd, bytes.data(), bytes.size() ) == static_cast<ssize_t>( bytes.size() ) );
    void *at = ::mmap( nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0 );
    assert( at != MAP_FAILED );
    return static_cast<const char *>( at );
}

std::size_t count_x( const char *data, std::size_t size )
{
    std::size_t n = 0;
    for( std::size_t i = 0; i < size; ++i ) {
        n += static_cast<std::size_t>( static_cast<const volatile char *>( data )[i] == 'x' );
    }
    return n;
}

void cut_short( const std::string &path )
{
    const auto page = static_cast<std::size_t>( ::sysconf( _SC_PAGESIZE ) );
    const std::size_t size = 3 * page;
    int fd = -1;
    const char *data = mapped_file( path, size, fd );
    sq::errors::MapGuard guard( data, size );
    assert( guard.watching() && !guard.cut_short() );

    // Read whole: the file's own bytes, nothing cut.
    assert( count_x( data, size ) == size && !guard.cut_short() );

    // Cut to one page: the other two read as zeros, and the guard says so.
    assert( ::ftruncate( fd, static_cast<off_t>( page ) ) == 0 );
    assert( count_x( data, size ) == page );
    assert( guard.cut_short() );
    // Read again: the zero pages stay, no second fault.
    assert( count_x( data, size ) == page );

    guard.reset();
    assert( !guard.watching() && !guard.cut_short() );
    ::munmap( const_cast<char *>( data ), size ); // NOLINT(cppcoreguidelines-pro-type-const-cast)
    ::close( fd );
    ::unlink( path.c_str() );
    std::printf( "map guard: a file cut to 1 of 3 pages read through\n" );
}

void full_table()
{
    static char bytes[8];
    std::vector<sq::errors::MapGuard> guards;
    guards.reserve( sq::errors::MapGuard::most + 1 );
    for( std::size_t i = 0; i < sq::errors::MapGuard::most; ++i ) {
        guards.emplace_back( bytes, sizeof( bytes ) );
        assert( guards.back().watching() );
    }
    sq::errors::MapGuard one_more( bytes, sizeof( bytes ) );
    assert( !one_more.watching() && !one_more.cut_short() );

    // Moved, a guard keeps its place; given up, the place is free again.
    sq::errors::MapGuard moved = std::move( guards.back() );
    assert( moved.watching() && !guards.back().watching() ); // NOLINT(bugprone-use-after-move)
    moved.reset();
    sq::errors::MapGuard again( bytes, sizeof( bytes ) );
    assert( again.watching() );
    std::printf( "map guard: %zu watched at once, then a full table\n",
                 sq::errors::MapGuard::most );
}

} // namespace

int main()
{
    error_shape();

    // A handler before the guard: it still gets every SIGBUS that is not a
    // watched mapping's.
    struct sigaction action = {};
    action.sa_sigaction = before_guard;
    action.sa_flags = SA_SIGINFO;
    sigemptyset( &action.sa_mask );
    struct sigaction original = {};
    assert( ::sigaction( SIGBUS, &action, &original ) == 0 );

    const char *tmpdir = std::getenv( "TMPDIR" );
    const std::string path =
        std::string{ tmpdir != nullptr ? tmpdir : "/tmp" } + "/sq_errors_test.bin";
    cut_short( path );
    assert( g_before == 0 );
    assert( ::raise( SIGBUS ) == 0 ); // sent, not a fault: handed on
    assert( g_before == 1 );

    // A crash handler after the guard (as sq.dev's, sq.console's) asks it first.
    struct sigaction guard_handler = {};
    action.sa_sigaction = after_guard;
    assert( ::sigaction( SIGBUS, &action, &guard_handler ) == 0 );
    cut_short( path );
    assert( g_after == 0 );
    assert( ::raise( SIGBUS ) == 0 );
    assert( g_after == 1 && g_before == 1 );
    assert( ::sigaction( SIGBUS, &guard_handler, nullptr ) == 0 );

    full_table();

    std::printf( "errors: all assertions passed  sizeof(Error)=%zu sizeof(MapGuard)=%zu\n",
                 sizeof( probe::ProbeError ), sizeof( sq::errors::MapGuard ) );
    return 0;
}
