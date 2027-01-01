module;

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

module sq.term;

import std;

namespace sq::term
{

namespace
{

/** @brief The failed `spawn`: `code`, and `errno` of the call that failed. */
std::unexpected<PtyError> fail( PtyErrorCode code, int system ) noexcept
{
    return std::unexpected( PtyError{ .code = code, .system = system } );
}

// The program's arguments and environment as C strings, and what the child
// says when it cannot run the program: all made before fork, since only
// async-signal-safe calls may follow it in a process with threads.
struct Exec
{
        std::string text;
        std::vector<char *> argv;
        std::vector<char *> envp;
        /** What execve runs; null when the program was not found on PATH. */
        const char *path = nullptr;
        const char *directory = nullptr;
        const char *failure = nullptr;
        std::size_t failure_size = 0;
};

// The PATH the program is looked up on: the given environment's, when one
// is given, else this process's; with neither, the system's directories.
std::string_view search_path( const PtyConfig &config ) noexcept
{
    if( !config.environment.empty() ) {
        for( const std::string_view variable : config.environment ) {
            if( variable.starts_with( "PATH=" ) ) {
                return variable.substr( 5 );
            }
        }
    } else if( const char *path = ::getenv( "PATH" ) ) {
        return path;
    }
    return "/system/bin:/usr/bin:/bin";
}

// The program's path: as given when it names a directory (`/bin/sh`,
// `./run.sh`), else the first executable of that name on PATH, as a shell
// finds it. Done here, before fork: execvp is not async-signal-safe on every
// C library. Empty when nothing on PATH has it.
std::string resolve( const PtyConfig &config )
{
    if( config.program.find( '/' ) != std::string_view::npos ) {
        return std::string{ config.program };
    }
    std::string candidate;
    std::string_view path = search_path( config );
    while( true ) {
        const std::size_t colon = path.find( ':' );
        const std::string_view directory = path.substr( 0, colon );
        // An empty entry is the current directory, as POSIX has it.
        candidate.assign( directory.empty() ? "." : directory );
        candidate.push_back( '/' );
        candidate.append( config.program );
        if( ::access( candidate.c_str(), X_OK ) == 0 ) {
            return candidate;
        }
        if( colon == std::string_view::npos ) {
            return {};
        }
        path.remove_prefix( colon + 1 );
    }
}

Exec prepare( const PtyConfig &config )
{
    Exec exec;
    const std::string path = resolve( config );
    std::vector<std::size_t> argv_at;
    std::vector<std::size_t> envp_at;
    const auto add = [&exec]( std::string_view text ) {
        const std::size_t at = exec.text.size();
        exec.text.append( text );
        exec.text.push_back( '\0' );
        return at;
    };
    argv_at.push_back( add( config.program ) );
    for( const std::string_view argument : config.arguments ) {
        argv_at.push_back( add( argument ) );
    }
    for( const std::string_view variable : config.environment ) {
        envp_at.push_back( add( variable ) );
    }
    const std::size_t path_at = path.empty() ? 0 : add( path );
    const std::size_t directory_at = config.directory.empty() ? 0 : add( config.directory );
    std::string failure = "pty: cannot run ";
    failure.append( config.program );
    failure.append( ": " );
    const std::size_t failure_at = add( failure );
    // The pointers last: the text no longer moves.
    char *base = exec.text.data();
    for( const std::size_t at : argv_at ) {
        exec.argv.push_back( base + at );
    }
    exec.argv.push_back( nullptr );
    if( !config.environment.empty() ) {
        for( const std::size_t at : envp_at ) {
            exec.envp.push_back( base + at );
        }
        exec.envp.push_back( nullptr );
    }
    exec.path = path.empty() ? nullptr : base + path_at;
    exec.directory = config.directory.empty() ? nullptr : base + directory_at;
    exec.failure = base + failure_at;
    exec.failure_size = failure.size();
    return exec;
}

void say( const char *text, std::size_t size ) noexcept
{
    while( size > 0 ) {
        const ssize_t written = ::write( STDERR_FILENO, text, size );
        if( written <= 0 ) {
            return;
        }
        text += written;
        size -= static_cast<std::size_t>( written );
    }
}

void say( std::string_view text ) noexcept
{
    say( text.data(), text.size() );
}

// execve, again while the program is still being written (ETXTBSY: a
// package update or an app's own repair writing it as a terminal starts;
// Jesse's sqIDE after an update, 2026-12-29), for up to 3 s. In the child,
// so async-signal-safe only: execve and nanosleep. Returns why it failed.
// `busy`, when given: no wait here, told instead (start_child).
int exec_waiting( const Exec &exec, char *const *environment, volatile bool *busy ) noexcept
{
    constexpr int tries = 30;
    for( int i = 0;; ++i ) {
        ::execve( exec.path, exec.argv.data(), environment );
        const int error = errno;
        if( error != ETXTBSY || i + 1 >= tries ) {
            return error;
        }
        if( busy != nullptr ) {
            *busy = true;
            ::_exit( 127 );
        }
        timespec pause{ .tv_sec = 0, .tv_nsec = 100'000'000 };
        while( ::nanosleep( &pause, &pause ) != 0 && errno == EINTR ) {
        }
    }
}

// Why execve failed, in words, chosen without allocating.
std::string_view reason( int error ) noexcept
{
    switch( error ) {
        case ENOENT:
            return "not found\n";
        case EACCES:
            return "permission denied (on Android 10 and later, a program in an app's own "
                   "folder runs only in an app that targets SDK 28)\n";
        case ENOEXEC:
            return "not a program this device runs\n";
        case ENOTDIR:
            return "a part of its path is not a directory\n";
        case E2BIG:
            return "its arguments and environment are too long\n";
        case ENOMEM:
            return "out of memory\n";
        case ETXTBSY:
            return "the file is being written just now (ETXTBSY): try again in a moment\n";
        case ELOOP:
            return "its path has a loop of symbolic links (ELOOP)\n";
        case EPERM:
            return "not permitted (EPERM)\n";
        case EISDIR:
            return "it is a directory (EISDIR)\n";
        case ENAMETOOLONG:
            return "its path is too long (ENAMETOOLONG)\n";
        case EIO:
            return "the device could not read it (EIO)\n";
        case EINVAL:
            return "not a program this device can load (EINVAL)\n";
        default:
            return {}; // said with its number: unknown_reason
    }
}

// What reason() has no words for: "it could not be started (errno N)".
void say_unknown( int error ) noexcept
{
    char text[64] = "it could not be started (errno ";
    std::size_t at = sizeof( "it could not be started (errno " ) - 1;
    char digits[12];
    std::size_t count = 0;
    unsigned value = error < 0 ? 0U : static_cast<unsigned>( error );
    do {
        digits[count++] = static_cast<char>( '0' + ( value % 10U ) );
        value /= 10U;
    } while( value != 0U && count < sizeof( digits ) );
    while( count > 0 ) {
        text[at++] = digits[--count];
    }
    text[at++] = ')';
    text[at++] = '\n';
    say( text, at );
}

// Why execve failed, said: in words, or with its number.
void say_reason( int error ) noexcept
{
    if( const std::string_view words = reason( error ); !words.empty() ) {
        say( words );
    } else {
        say_unknown( error );
    }
}

// A process that does `run( busy )`, which execs or exits; its id, or -1 and
// errno. vfork: the child uses our memory, and this thread alone waits, until
// it has exec'd. Nothing of the app is copied (a fork copies the page tables of
// all of it), and a lock another thread holds just then is let go of as ever: a
// forked child would wait for it for good. So the child touches its own stack,
// `busy` and the kernel, and every signal is held: no handler of ours runs in
// it. A program being written just now is waited for in a forked child, as that
// wait can be 3 s and this thread has others to serve.
template<typename Run>
[[gnu::noinline]] pid_t start_child( const Run &run ) noexcept
{
    sigset_t all{};
    sigset_t before{};
    ::sigfillset( &all );
    ::pthread_sigmask( SIG_SETMASK, &all, &before );
    volatile bool busy = false;
    // NOLINTNEXTLINE(bugprone-unsafe-functions,clang-analyzer-security.insecureAPI.vfork): the comment above
    pid_t child = ::vfork();
    if( child == 0 ) {
        run( &busy ); // NOLINT(clang-analyzer-unix.Vfork): execs or _exits, async-signal-safe
    }
    if( child > 0 && busy ) {
        while( ::waitpid( child, nullptr, 0 ) < 0 && errno == EINTR ) {
        }
        child = ::fork();
        if( child == 0 ) {
            run( nullptr );
        }
    }
    const int error = errno;
    ::pthread_sigmask( SIG_SETMASK, &before, nullptr );
    errno = error;
    return child;
}

// The child's own descriptors from 3 on closed, its signals as a new program
// expects them. Asked of the kernel and not the C library, whose memory is still
// the app's: Android's `close` looks up who owns a descriptor and its
// `sigaction` (ART's sigchain) keeps the app's crash handlers in a table of its
// own, which this would have emptied.
void start_afresh( int max_fd ) noexcept
{
    for( int fd = 3; fd < max_fd; ++fd ) {
        ::syscall( SYS_close, fd );
    }
    // The kernel's sigaction, all zero: SIG_DFL, no flags, an empty mask.
    constexpr std::size_t mask_size = 8;
    const std::array<unsigned long, 8> initial{};
    for( int signal = 1; signal <= 64; ++signal ) {
        ::syscall( SYS_rt_sigaction, signal, initial.data(), nullptr, mask_size );
    }
    sigset_t none{};
    ::sigemptyset( &none );
    ::sigprocmask( SIG_SETMASK, &none, nullptr );
}

// The child, until exec: async-signal-safe calls only (start_child).
[[noreturn, gnu::noinline]] void run_child( int slave, int max_fd, const Exec &exec,
                                            volatile bool *busy ) noexcept
{
    ::setsid();
    ::ioctl( slave, TIOCSCTTY, 0 );
    ::dup2( slave, STDIN_FILENO );
    ::dup2( slave, STDOUT_FILENO );
    ::dup2( slave, STDERR_FILENO );
    // Nothing of this process's own reaches the program: an app's binder,
    // its sockets, its files.
    start_afresh( max_fd );
    if( exec.directory != nullptr && ::chdir( exec.directory ) != 0 ) {
        say( "pty: cannot change to the directory asked for; staying where it was\n" );
    }
    char *const *environment = exec.envp.empty() ? environ : exec.envp.data();
    int error = ENOENT; // not on PATH
    if( exec.path != nullptr ) {
        error = exec_waiting( exec, environment, busy );
    }
    say( exec.failure, exec.failure_size );
    say_reason( error );
    ::_exit( 127 );
}

ProcessExit decode( int status ) noexcept
{
    if( WIFSIGNALED( status ) ) {
        return { .code = 0, .signal = WTERMSIG( status ) };
    }
    return { .code = WIFEXITED( status ) ? WEXITSTATUS( status ) : 0, .signal = 0 };
}

} // namespace

Pty::Pty( Pty &&other ) noexcept
    : master_( std::exchange( other.master_, -1 ) )
    , pid_( std::exchange( other.pid_, 0 ) )
    , status_( other.status_ )
    , exited_( other.exited_ )
    , closed_( other.closed_ )
{}

Pty &Pty::operator=( Pty &&other ) noexcept
{
    if( this != &other ) {
        hang_up();
        master_ = std::exchange( other.master_, -1 );
        pid_ = std::exchange( other.pid_, 0 );
        status_ = other.status_;
        exited_ = other.exited_;
        closed_ = other.closed_;
    }
    return *this;
}

Pty::~Pty()
{
    hang_up();
}

PtyResult Pty::spawn( const PtyConfig &config )
{
    if( pid_ > 0 && !exited_ ) {
        return fail( PtyErrorCode::already_running, 0 );
    }
    if( config.program.empty() ) {
        return fail( PtyErrorCode::no_program, 0 );
    }
    hang_up();
    const int master = ::posix_openpt( O_RDWR | O_NOCTTY | O_CLOEXEC );
    if( master < 0 ) {
        return fail( PtyErrorCode::open_master, errno );
    }
    std::array<char, 128> name{};
    if( ::grantpt( master ) != 0 || ::unlockpt( master ) != 0 ||
        ::ptsname_r( master, name.data(), name.size() ) != 0 ) {
        const int error = errno;
        ::close( master );
        return fail( PtyErrorCode::open_master, error );
    }
    const int slave = ::open( name.data(), O_RDWR | O_NOCTTY | O_CLOEXEC );
    if( slave < 0 ) {
        const int error = errno;
        ::close( master );
        return fail( PtyErrorCode::open_slave, error );
    }
    // UTF-8 input (so the line editor erases a whole character), and no
    // XON/XOFF: Ctrl-S and Ctrl-Q reach the program.
    termios modes{};
    if( ::tcgetattr( slave, &modes ) == 0 ) {
        modes.c_iflag |= IUTF8;
        modes.c_iflag &= ~static_cast<tcflag_t>( IXON | IXOFF );
        ::tcsetattr( slave, TCSANOW, &modes );
    }
    winsize size{};
    size.ws_col = std::max<std::uint16_t>( config.columns, 1 );
    size.ws_row = std::max<std::uint16_t>( config.rows, 1 );
    ::ioctl( master, TIOCSWINSZ, &size );

    const Exec exec = prepare( config );
    int max_fd = 1024;
    rlimit files{};
    if( ::getrlimit( RLIMIT_NOFILE, &files ) == 0 && files.rlim_cur != RLIM_INFINITY ) {
        max_fd = static_cast<int>( std::min<rlim_t>( files.rlim_cur, 65536 ) );
    }
    const pid_t child =
        start_child( [&]( volatile bool *busy ) { run_child( slave, max_fd, exec, busy ); } );
    if( child < 0 ) {
        const int error = errno;
        ::close( slave );
        ::close( master );
        return fail( PtyErrorCode::fork, error );
    }
    ::close( slave );
    ::fcntl( master, F_SETFL, ::fcntl( master, F_GETFL ) | O_NONBLOCK );
    master_ = master;
    pid_ = child;
    status_ = 0;
    exited_ = false;
    closed_ = false;
    return {};
}

std::size_t Pty::read( std::span<std::byte> into ) noexcept
{
    if( master_ < 0 || into.empty() ) {
        return 0;
    }
    for( ;; ) {
        const ssize_t got = ::read( master_, into.data(), into.size() );
        if( got > 0 ) {
            return static_cast<std::size_t>( got );
        }
        if( got < 0 && errno == EINTR ) {
            continue;
        }
        // EIO (Linux's answer once the other end is closed by every
        // process), or the end of the file: nothing more will come.
        if( got == 0 || errno != EAGAIN ) {
            closed_ = true;
        }
        return 0;
    }
}

std::size_t Pty::write( std::span<const std::byte> bytes, int timeout_ms ) noexcept
{
    if( master_ < 0 ) {
        return 0;
    }
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds( timeout_ms );
    std::size_t done = 0;
    while( done < bytes.size() ) {
        const ssize_t wrote = ::write( master_, bytes.data() + done, bytes.size() - done );
        if( wrote > 0 ) {
            done += static_cast<std::size_t>( wrote );
            continue;
        }
        if( wrote < 0 && errno == EINTR ) {
            continue;
        }
        if( wrote < 0 && errno != EAGAIN ) {
            break;
        }
        // Full: the program is not reading. Wait for room, until the deadline.
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now() );
        if( left.count() <= 0 ) {
            break;
        }
        pollfd waiting{ master_, POLLOUT, 0 };
        if( ::poll( &waiting, 1, static_cast<int>( left.count() ) ) <= 0 ) {
            break;
        }
    }
    return done;
}

void Pty::resize( std::uint16_t columns, std::uint16_t rows ) noexcept
{
    if( master_ < 0 ) {
        return;
    }
    winsize size{};
    size.ws_col = std::max<std::uint16_t>( columns, 1 );
    size.ws_row = std::max<std::uint16_t>( rows, 1 );
    ::ioctl( master_, TIOCSWINSZ, &size );
}

bool Pty::wait_readable( int timeout_ms ) const noexcept
{
    if( master_ < 0 ) {
        return false;
    }
    pollfd waiting{ master_, POLLIN, 0 };
    return ::poll( &waiting, 1, timeout_ms ) > 0;
}

std::optional<ProcessExit> Pty::poll_exit() noexcept
{
    if( exited_ ) {
        return decode( status_ );
    }
    if( pid_ <= 0 ) {
        return std::nullopt;
    }
    int status = 0;
    const pid_t reaped = ::waitpid( pid_, &status, WNOHANG );
    if( reaped == pid_ ) {
        exited_ = true;
        status_ = status;
        return decode( status );
    }
    if( reaped < 0 && errno == ECHILD ) {
        // Reaped by someone else (a SIGCHLD handler of the app's own).
        exited_ = true;
        status_ = 0;
        return decode( 0 );
    }
    return std::nullopt;
}

void Pty::hang_up() noexcept
{
    if( master_ >= 0 ) {
        ::close( master_ );
        master_ = -1;
        closed_ = true;
    }
    if( pid_ <= 0 || exited_ ) {
        return;
    }
    // SIGHUP to its process group, as a terminal closing does; a program
    // that is still there after 200 ms is killed.
    ::kill( -pid_, SIGHUP );
    for( int i = 0; i < 20; ++i ) {
        if( poll_exit() ) {
            return;
        }
        timespec pause{ 0, 10'000'000 };
        ::nanosleep( &pause, nullptr );
    }
    ::kill( -pid_, SIGKILL );
    ::kill( pid_, SIGKILL );
    int status = 0;
    while( ::waitpid( pid_, &status, 0 ) < 0 && errno == EINTR ) {
    }
    exited_ = true;
    status_ = status;
}

} // namespace sq::term

// ---- PipedProcess: a program on pipes ----------------------------------------------------------

namespace sq::term
{

namespace
{

// The child, until exec: its stdin, stdout and stderr the pipes' far ends;
// async-signal-safe calls only, as run_child.
[[noreturn, gnu::noinline]] void run_piped_child( int in, int out, int err, int max_fd,
                                                  const Exec &exec, volatile bool *busy ) noexcept
{
    ::setsid(); // its own session: SIGTERM to its group reaches what it starts
    ::dup2( in, STDIN_FILENO );
    ::dup2( out, STDOUT_FILENO );
    ::dup2( err, STDERR_FILENO );
    start_afresh( max_fd );
    if( exec.directory != nullptr && ::chdir( exec.directory ) != 0 ) {
        say( "pipes: cannot change to the directory asked for; staying where it was\n" );
    }
    char *const *environment = exec.envp.empty() ? environ : exec.envp.data();
    int error = ENOENT;
    if( exec.path != nullptr ) {
        error = exec_waiting( exec, environment, busy );
    }
    say( exec.failure, exec.failure_size );
    say_reason( error );
    ::_exit( 127 );
}

/// A pipe, both ends close-on-exec from the start (another thread may start a
/// program between two calls): [0] read, [1] write.
bool make_pipe( std::array<int, 2> &ends ) noexcept
{
    return ::pipe2( ends.data(), O_CLOEXEC ) == 0;
}

void close_fd( int &fd ) noexcept
{
    if( fd >= 0 ) {
        ::close( fd );
        fd = -1;
    }
}

/// Read what waits on a non-blocking fd; `ended` once nothing more will come.
std::size_t read_fd( int fd, std::span<std::byte> into, bool &ended ) noexcept
{
    if( fd < 0 || into.empty() ) {
        return 0;
    }
    for( ;; ) {
        const ssize_t got = ::read( fd, into.data(), into.size() );
        if( got > 0 ) {
            return static_cast<std::size_t>( got );
        }
        if( got < 0 && errno == EINTR ) {
            continue;
        }
        if( got == 0 || errno != EAGAIN ) {
            ended = true;
        }
        return 0;
    }
}

} // namespace

PipedProcess::PipedProcess( PipedProcess &&other ) noexcept
    : in_( std::exchange( other.in_, -1 ) )
    , out_( std::exchange( other.out_, -1 ) )
    , err_( std::exchange( other.err_, -1 ) )
    , pid_( std::exchange( other.pid_, 0 ) )
    , status_( other.status_ )
    , exited_( other.exited_ )
    , closed_( other.closed_ )
{}

PipedProcess &PipedProcess::operator=( PipedProcess &&other ) noexcept
{
    if( this != &other ) {
        end();
        in_ = std::exchange( other.in_, -1 );
        out_ = std::exchange( other.out_, -1 );
        err_ = std::exchange( other.err_, -1 );
        pid_ = std::exchange( other.pid_, 0 );
        status_ = other.status_;
        exited_ = other.exited_;
        closed_ = other.closed_;
    }
    return *this;
}

PipedProcess::~PipedProcess()
{
    end();
}

PtyResult PipedProcess::spawn( const PtyConfig &config )
{
    if( pid_ > 0 && !exited_ ) {
        return fail( PtyErrorCode::already_running, 0 );
    }
    if( config.program.empty() ) {
        return fail( PtyErrorCode::no_program, 0 );
    }
    end();
    std::array<int, 2> in{ -1, -1 };
    std::array<int, 2> out{ -1, -1 };
    std::array<int, 2> err{ -1, -1 };
    if( !make_pipe( in ) || !make_pipe( out ) ||
        ( !config.errors_with_output && !make_pipe( err ) ) ) {
        const int error = errno;
        for( int *fd : { &in[0], &in[1], &out[0], &out[1], &err[0], &err[1] } ) {
            close_fd( *fd );
        }
        return fail( PtyErrorCode::open_master, error );
    }
    const Exec exec = prepare( config );
    int max_fd = 1024;
    rlimit files{};
    if( ::getrlimit( RLIMIT_NOFILE, &files ) == 0 && files.rlim_cur != RLIM_INFINITY ) {
        max_fd = static_cast<int>( std::min<rlim_t>( files.rlim_cur, 65536 ) );
    }
    const int errors_to = config.errors_with_output ? out[1] : err[1];
    const pid_t child = start_child( [&]( volatile bool *busy ) {
        run_piped_child( in[0], out[1], errors_to, max_fd, exec, busy );
    } );
    if( child < 0 ) {
        const int error = errno;
        for( int *fd : { &in[0], &in[1], &out[0], &out[1], &err[0], &err[1] } ) {
            close_fd( *fd );
        }
        return fail( PtyErrorCode::fork, error );
    }
    close_fd( in[0] );
    close_fd( out[1] );
    close_fd( err[1] );
    for( const int fd : { in[1], out[0], err[0] } ) {
        if( fd >= 0 ) {
            ::fcntl( fd, F_SETFL, ::fcntl( fd, F_GETFL ) | O_NONBLOCK );
        }
    }
    in_ = in[1];
    out_ = out[0];
    err_ = err[0];
    pid_ = child;
    status_ = 0;
    exited_ = false;
    closed_ = false;
    return {};
}

std::size_t PipedProcess::read( std::span<std::byte> into ) noexcept
{
    const std::size_t got = read_fd( out_, into, closed_ );
    if( closed_ ) {
        close_fd( out_ ); // as stderr's: an ended pipe is not waited on again
    }
    return got;
}

void PipedProcess::close_input() noexcept
{
    close_fd( in_ );
}

std::size_t PipedProcess::read_errors( std::span<std::byte> into ) noexcept
{
    bool ended = false;
    const std::size_t got = read_fd( err_, into, ended );
    if( ended ) {
        close_fd( err_ );
    }
    return got;
}

std::size_t PipedProcess::write( std::span<const std::byte> bytes, int timeout_ms ) noexcept
{
    if( in_ < 0 ) {
        return 0;
    }
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds( timeout_ms );
    std::size_t done = 0;
    while( done < bytes.size() ) {
        const ssize_t wrote = ::write( in_, bytes.data() + done, bytes.size() - done );
        if( wrote > 0 ) {
            done += static_cast<std::size_t>( wrote );
            continue;
        }
        if( wrote < 0 && errno == EINTR ) {
            continue;
        }
        if( wrote < 0 && errno != EAGAIN ) {
            // EPIPE: it is gone, or reads no more (SIGPIPE is the app's to ignore).
            close_fd( in_ );
            break;
        }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now() );
        if( left.count() <= 0 ) {
            break;
        }
        pollfd waiting{ in_, POLLOUT, 0 };
        if( ::poll( &waiting, 1, static_cast<int>( left.count() ) ) <= 0 ) {
            break;
        }
    }
    return done;
}

bool PipedProcess::wait_readable( int timeout_ms, bool or_room ) const noexcept
{
    std::array<pollfd, 3> waiting{ pollfd{ out_, POLLIN, 0 }, pollfd{ err_, POLLIN, 0 },
                                   pollfd{ or_room ? in_ : -1, POLLOUT, 0 } };
    if( out_ < 0 && err_ < 0 ) {
        return false;
    }
    return ::poll( waiting.data(), waiting.size(), timeout_ms ) > 0;
}

std::optional<ProcessExit> PipedProcess::poll_exit() noexcept
{
    if( exited_ ) {
        return decode( status_ );
    }
    if( pid_ <= 0 ) {
        return std::nullopt;
    }
    int status = 0;
    const pid_t reaped = ::waitpid( pid_, &status, WNOHANG );
    if( reaped == pid_ ) {
        exited_ = true;
        status_ = status;
        return decode( status );
    }
    if( reaped < 0 && errno == ECHILD ) {
        exited_ = true;
        status_ = 0;
        return decode( 0 );
    }
    return std::nullopt;
}

void PipedProcess::ask_to_end() noexcept
{
    if( pid_ > 0 && !exited_ ) {
        ::kill( -pid_, SIGTERM );
    }
}

void PipedProcess::end() noexcept
{
    close_fd( in_ ); // its stdin ends: a program that reads it ends too
    if( pid_ > 0 && !exited_ ) {
        for( int i = 0; i < 10 && !poll_exit(); ++i ) {
            timespec pause{ 0, 10'000'000 };
            ::nanosleep( &pause, nullptr );
        }
        if( !exited_ ) {
            ::kill( -pid_, SIGTERM );
            for( int i = 0; i < 20 && !poll_exit(); ++i ) {
                timespec pause{ 0, 10'000'000 };
                ::nanosleep( &pause, nullptr );
            }
        }
        if( !exited_ ) {
            ::kill( -pid_, SIGKILL );
            ::kill( pid_, SIGKILL );
            int status = 0;
            while( ::waitpid( pid_, &status, 0 ) < 0 && errno == EINTR ) {
            }
            exited_ = true;
            status_ = status;
        }
    }
    close_fd( out_ );
    close_fd( err_ );
    closed_ = true;
}

errors::Result<RunOutput, PtyErrorCode> run_to_end( const PtyConfig &config, RunLimits limits,
                                                    const std::stop_token &stop )
{
    PipedProcess process;
    if( PtyResult started = process.spawn( config ); !started.has_value() ) {
        return std::unexpected( started.error() );
    }
    process.close_input();
    RunOutput ran;
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds( limits.timeout_ms );
    const auto left = [&deadline] {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   deadline - std::chrono::steady_clock::now() )
            .count();
    };
    std::array<std::byte, 16384> buffer{};
    const auto drain = [&]( bool errors ) {
        std::string &into = errors ? ran.errors : ran.output;
        while( ran.output.size() + ran.errors.size() <= limits.most_bytes ) {
            const std::size_t got = errors ? process.read_errors( buffer ) : process.read( buffer );
            if( got == 0 ) {
                return;
            }
            into.append( reinterpret_cast<const char *>( buffer.data() ), got );
        }
    };
    while( !process.closed() || !process.errors_closed() ) {
        if( stop.stop_requested() || left() <= 0 ||
            ran.output.size() + ran.errors.size() > limits.most_bytes ) {
            ran.cut_short = true;
            break;
        }
        static_cast<void>(
            process.wait_readable( static_cast<int>( std::min<long long>( left(), 100 ) ) ) );
        drain( false );
        drain( true );
    }
    // Its pipes ended: it is ending. Waited for, as long as the time allows.
    while( !ran.cut_short && !process.poll_exit() ) {
        if( stop.stop_requested() || left() <= 0 ) {
            ran.cut_short = true;
            break;
        }
        timespec pause{ 0, 2'000'000 };
        ::nanosleep( &pause, nullptr );
    }
    if( ran.cut_short ) {
        process.end();
    }
    if( const std::optional<ProcessExit> exit = process.poll_exit() ) {
        ran.exit = *exit;
    }
    return ran;
}

} // namespace sq::term
