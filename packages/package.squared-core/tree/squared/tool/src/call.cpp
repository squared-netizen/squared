// sq.tool's call: the program spawned with two pipes, the request written
// while the response is read (a tool that answers before it has read all
// of a large request cannot stall it), then its response read as JSON.

module;

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>

module sq.tool;

import std;

extern "C" char **environ;

namespace sq::tool
{

namespace
{

using data::JsonValue;

/// A file descriptor, closed when it goes.
class Fd
{
    public:
        Fd() noexcept = default;
        explicit Fd( int fd ) noexcept
            : fd_( fd )
        {}
        Fd( const Fd & ) = delete;
        Fd &operator=( const Fd & ) = delete;
        Fd( Fd &&other ) noexcept
            : fd_( std::exchange( other.fd_, -1 ) )
        {}
        Fd &operator=( Fd &&other ) noexcept
        {
            reset( std::exchange( other.fd_, -1 ) );
            return *this;
        }
        ~Fd() { reset(); }
        [[nodiscard]] int get() const noexcept { return fd_; }
        void reset( int fd = -1 ) noexcept
        {
            if( fd_ >= 0 ) {
                ::close( fd_ );
            }
            fd_ = fd;
        }

    private:
        int fd_ = -1;
};

/// SIGPIPE held back on this thread while the request is written, so a tool
/// that exits early gives EPIPE rather than ending the caller.
class HoldSigpipe
{
    public:
        HoldSigpipe() noexcept
        {
            sigset_t pipe{};
            sigemptyset( &pipe );
            sigaddset( &pipe, SIGPIPE );
            sigset_t pending{};
            had_pending_ = sigpending( &pending ) == 0 && sigismember( &pending, SIGPIPE ) == 1;
            ::pthread_sigmask( SIG_BLOCK, &pipe, &before_ );
        }
        HoldSigpipe( const HoldSigpipe & ) = delete;
        HoldSigpipe &operator=( const HoldSigpipe & ) = delete;
        ~HoldSigpipe()
        {
            // A SIGPIPE raised here is taken before the mask is put back.
            sigset_t pipe{};
            sigemptyset( &pipe );
            sigaddset( &pipe, SIGPIPE );
            sigset_t pending{};
            if( !had_pending_ && sigpending( &pending ) == 0 &&
                sigismember( &pending, SIGPIPE ) == 1 ) {
                const timespec none{};
                while( ::sigtimedwait( &pipe, nullptr, &none ) < 0 && errno == EINTR ) {
                }
            }
            ::pthread_sigmask( SIG_SETMASK, &before_, nullptr );
        }

    private:
        sigset_t before_{};
        bool had_pending_ = false;
};

ToolError fail( ToolErrorCode code, int system = 0 ) noexcept
{
    return ToolError{ .code = code, .system = system };
}

bool make_pipe( Fd &read_end, Fd &write_end ) noexcept
{
    std::array<int, 2> fds{};
    if( ::pipe2( fds.data(), O_CLOEXEC ) != 0 ) {
        return false;
    }
    read_end.reset( fds[0] );
    write_end.reset( fds[1] );
    return true;
}

/// The child's exit status once it has exited, waiting until `deadline`
/// (then stopped); -1 when it ended by a signal.
int reap( pid_t child, std::chrono::steady_clock::time_point deadline, bool stop ) noexcept
{
    if( stop ) {
        ::kill( child, SIGKILL );
    }
    int status = 0;
    for( ;; ) {
        const pid_t got = ::waitpid( child, &status, stop ? 0 : WNOHANG );
        if( got == child ) {
            break;
        }
        if( got < 0 && errno != EINTR ) {
            return -1;
        }
        if( got == 0 ) {
            if( std::chrono::steady_clock::now() >= deadline ) {
                ::kill( child, SIGKILL );
                stop = true;
            } else {
                std::this_thread::sleep_for( std::chrono::milliseconds{ 2 } );
            }
        }
    }
    return WIFEXITED( status ) ? WEXITSTATUS( status ) : -1;
}

ToolResult<ToolResponse> response_of( std::string_view text, int status )
{
    auto parsed = data::parse_json( text );
    if( !parsed.has_value() ) {
        return std::unexpected(
            fail( status == 127 ? ToolErrorCode::NotFound : ToolErrorCode::NotJson ) );
    }
    const JsonValue &r = *parsed;
    const JsonValue *version = r.object_if() != nullptr ? r.find( "sq" ) : nullptr;
    const JsonValue *ok = r.object_if() != nullptr ? r.find( "ok" ) : nullptr;
    const std::uint64_t *v = version != nullptr ? version->unsigned_integer_if() : nullptr;
    const std::int64_t *sv = version != nullptr ? version->signed_integer_if() : nullptr;
    const bool *yes = ok != nullptr ? ok->boolean_if() : nullptr;
    if( ( ( v == nullptr || *v != 1 ) && ( sv == nullptr || *sv != 1 ) ) || yes == nullptr ) {
        return std::unexpected( fail( ToolErrorCode::NotResponse ) );
    }
    ToolResponse response{ .ok = *yes, .status = status };
    if( *yes ) {
        if( const JsonValue *result = r.find( "result" ); result != nullptr ) {
            response.result = *result;
        }
        return response;
    }
    const JsonValue *error = r.find( "error" );
    const JsonValue *code =
        error != nullptr && error->object_if() != nullptr ? error->find( "code" ) : nullptr;
    const JsonValue *message =
        error != nullptr && error->object_if() != nullptr ? error->find( "message" ) : nullptr;
    const std::string *code_text = code != nullptr ? code->string_if() : nullptr;
    if( code_text == nullptr ) {
        return std::unexpected( fail( ToolErrorCode::NotResponse ) );
    }
    response.code = *code_text;
    if( const std::string *m = message != nullptr ? message->string_if() : nullptr; m != nullptr ) {
        response.message = *m;
    }
    return response;
}

} // namespace

ToolResult<ToolResponse> call( const ToolCall &call )
{
    const auto deadline = std::chrono::steady_clock::now() + call.most_time;
    JsonValue::Object request{ { "sq", JsonValue( std::uint64_t{ 1 } ) },
                               { "command", JsonValue( call.command ) } };
    if( !call.args.is_null() ) {
        request.emplace( "args", call.args );
    }
    auto written = data::write_json( JsonValue( std::move( request ) ) );
    if( !written.has_value() ) {
        return std::unexpected( fail( ToolErrorCode::Request ) );
    }
    const std::string &text = *written;

    Fd in_read, in_write, out_read, out_write;
    if( !make_pipe( in_read, in_write ) || !make_pipe( out_read, out_write ) ) {
        return std::unexpected( fail( ToolErrorCode::Spawn, errno ) );
    }
    posix_spawn_file_actions_t actions{};
    posix_spawnattr_t attributes{};
    posix_spawn_file_actions_init( &actions );
    posix_spawnattr_init( &attributes );
    posix_spawn_file_actions_adddup2( &actions, in_read.get(), STDIN_FILENO );
    posix_spawn_file_actions_adddup2( &actions, out_write.get(), STDOUT_FILENO );
    posix_spawn_file_actions_addopen( &actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0 );
    // The child starts with no signal held and SIGPIPE as the default, whatever the caller holds.
    sigset_t none{};
    sigemptyset( &none );
    sigset_t pipe_signal{};
    sigemptyset( &pipe_signal );
    sigaddset( &pipe_signal, SIGPIPE );
    posix_spawnattr_setsigmask( &attributes, &none );
    posix_spawnattr_setsigdefault( &attributes, &pipe_signal );
    posix_spawnattr_setflags( &attributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF );
    std::array<char *, 3> argv{ const_cast<char *>( call.program.c_str() ),
                                const_cast<char *>( "call" ), nullptr };
    pid_t child = -1;
    const int spawned =
        ::posix_spawnp( &child, call.program.c_str(), &actions, &attributes, argv.data(), environ );
    posix_spawn_file_actions_destroy( &actions );
    posix_spawnattr_destroy( &attributes );
    if( spawned != 0 ) {
        return std::unexpected( fail( spawned == ENOENT || spawned == EACCES || spawned == ENOEXEC
                                          ? ToolErrorCode::NotFound
                                          : ToolErrorCode::Spawn,
                                      spawned ) );
    }
    in_read.reset();
    out_write.reset();
    ::fcntl( in_write.get(), F_SETFL, ::fcntl( in_write.get(), F_GETFL ) | O_NONBLOCK );
    ::fcntl( out_read.get(), F_SETFL, ::fcntl( out_read.get(), F_GETFL ) | O_NONBLOCK );

    std::string output;
    std::size_t sent = 0;
    bool stop = false;
    ToolErrorCode why = ToolErrorCode::None;
    {
        const HoldSigpipe hold;
        if( text.empty() ) {
            in_write.reset();
        }
        std::array<char, 16384> buffer{};
        while( out_read.get() >= 0 ) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - std::chrono::steady_clock::now() );
            if( left.count() <= 0 ) {
                why = ToolErrorCode::TimedOut;
                stop = true;
                break;
            }
            std::array<pollfd, 2> fds{
                { { .fd = out_read.get(), .events = POLLIN, .revents = 0 },
                  { .fd = in_write.get(), .events = POLLOUT, .revents = 0 } }
            };
            const nfds_t count = in_write.get() >= 0 ? 2 : 1;
            const int ready =
                ::poll( fds.data(), count,
                        static_cast<int>( std::min<std::int64_t>( left.count(), 1000 ) ) );
            if( ready < 0 && errno != EINTR ) {
                why = ToolErrorCode::Spawn;
                stop = true;
                break;
            }
            if( count == 2 && fds[1].revents != 0 ) {
                const ssize_t n = ::write( in_write.get(), text.data() + sent, text.size() - sent );
                if( n > 0 ) {
                    sent += static_cast<std::size_t>( n );
                }
                // All sent, or the tool stopped reading (EPIPE): its standard input ends.
                if( sent == text.size() || ( n < 0 && errno != EAGAIN && errno != EINTR ) ) {
                    in_write.reset();
                }
            }
            if( fds[0].revents != 0 ) {
                const ssize_t n = ::read( out_read.get(), buffer.data(), buffer.size() );
                if( n > 0 ) {
                    if( output.size() + static_cast<std::size_t>( n ) > call.most_bytes ) {
                        why = ToolErrorCode::TooLarge;
                        stop = true;
                        break;
                    }
                    output.append( buffer.data(), static_cast<std::size_t>( n ) );
                } else if( n == 0 || ( errno != EAGAIN && errno != EINTR ) ) {
                    out_read.reset();
                }
            }
        }
        in_write.reset();
    }
    out_read.reset();
    const int status = reap( child, deadline, stop );
    if( why != ToolErrorCode::None ) {
        return std::unexpected( fail( why ) );
    }
    if( status == 127 && output.empty() ) {
        return std::unexpected( fail( ToolErrorCode::NotFound ) );
    }
    if( status < 0 && output.empty() ) {
        return std::unexpected( fail( ToolErrorCode::NotJson ) );
    }
    return response_of( output, status );
}

} // namespace sq::tool
