// sq.tool's call and describe: the program spawned with two pipes, the
// request written while the response is read (a tool that answers before it
// has read all of a large request cannot stall it), then its response, or
// its description, read as JSON.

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

/// The protocol's version in a message's `sq`: 1, or not.
bool speaks_one( const JsonValue *version ) noexcept
{
    const std::uint64_t *v = version != nullptr ? version->unsigned_integer_if() : nullptr;
    const std::int64_t *sv = version != nullptr ? version->signed_integer_if() : nullptr;
    return ( v != nullptr && *v == 1 ) || ( sv != nullptr && *sv == 1 );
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
    const bool *yes = ok != nullptr ? ok->boolean_if() : nullptr;
    if( !speaks_one( version ) || yes == nullptr ) {
        return std::unexpected( fail( ToolErrorCode::NotResponse ) );
    }
    ToolResponse response{ .ok = *yes, .status = status };
    if( const JsonValue *said = r.find( "version" );
        said != nullptr && said->string_if() != nullptr ) {
        response.version = *said->string_if();
    }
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

/// What one run of a program gave: its standard output and exit status.
struct Ran
{
        std::string output;
        int status = 0;
};

/// `program verb`, sent `input` on its standard input while its output is
/// read (a program that answers before it has read all of a large input
/// cannot stall it), until it exits or is stopped: past `most_bytes`
/// (TooLarge) or `deadline` (TimedOut).
ToolResult<Ran> run( const std::string &program, const char *verb, std::string_view input,
                     std::size_t most_bytes, std::chrono::steady_clock::time_point deadline,
                     const std::stop_token &stopped = {} )
{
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
    std::array<char *, 3> argv{ const_cast<char *>( program.c_str() ), const_cast<char *>( verb ),
                                nullptr };
    pid_t child = -1;
    const int spawned =
        ::posix_spawnp( &child, program.c_str(), &actions, &attributes, argv.data(), environ );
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
        if( input.empty() ) {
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
            if( stopped.stop_requested() ) {
                why = ToolErrorCode::Cancelled;
                stop = true;
                break;
            }
            std::array<pollfd, 2> fds{
                { { .fd = out_read.get(), .events = POLLIN, .revents = 0 },
                  { .fd = in_write.get(), .events = POLLOUT, .revents = 0 } }
            };
            const nfds_t count = in_write.get() >= 0 ? 2 : 1;
            const int ready = ::poll( fds.data(), count,
                                      // A call that can be stopped looks every tenth of a second.
                                      static_cast<int>( std::min<std::int64_t>(
                                          left.count(), stopped.stop_possible() ? 100 : 1000 ) ) );
            if( ready < 0 && errno != EINTR ) {
                why = ToolErrorCode::Spawn;
                stop = true;
                break;
            }
            if( count == 2 && fds[1].revents != 0 ) {
                const ssize_t n =
                    ::write( in_write.get(), input.data() + sent, input.size() - sent );
                if( n > 0 ) {
                    sent += static_cast<std::size_t>( n );
                }
                // All sent, or the tool stopped reading (EPIPE): its standard input ends.
                if( sent == input.size() || ( n < 0 && errno != EAGAIN && errno != EINTR ) ) {
                    in_write.reset();
                }
            }
            if( fds[0].revents != 0 ) {
                const ssize_t n = ::read( out_read.get(), buffer.data(), buffer.size() );
                if( n > 0 ) {
                    if( output.size() + static_cast<std::size_t>( n ) > most_bytes ) {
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
    return Ran{ .output = std::move( output ), .status = status };
}

/// The string member `key` of `object`, or empty.
std::string text_of( const JsonValue &object, std::string_view key )
{
    const JsonValue *member = object.find( key );
    const std::string *text = member != nullptr ? member->string_if() : nullptr;
    return text != nullptr ? *text : std::string{};
}

ToolResult<ToolDescription> description_of( std::string_view text, int status )
{
    auto parsed = data::parse_json( text );
    if( !parsed.has_value() ) {
        return std::unexpected(
            fail( status == 127 ? ToolErrorCode::NotFound : ToolErrorCode::NotJson ) );
    }
    const JsonValue &d = *parsed;
    const auto not_description = [] {
        return std::unexpected( fail( ToolErrorCode::NotDescription ) );
    };
    if( d.object_if() == nullptr || !speaks_one( d.find( "sq" ) ) ) {
        return not_description();
    }
    const JsonValue *speaks = d.find( "speaks" );
    const JsonValue::Array *versions = speaks != nullptr ? speaks->array_if() : nullptr;
    if( versions == nullptr ||
        std::ranges::none_of( *versions, []( const JsonValue &v ) { return speaks_one( &v ); } ) ) {
        return not_description();
    }
    const JsonValue *commands = d.find( "commands" );
    const JsonValue::Object *named = commands != nullptr ? commands->object_if() : nullptr;
    ToolDescription description{ .tool = text_of( d, "tool" ), .version = text_of( d, "version" ) };
    if( description.tool.empty() || named == nullptr ) {
        return not_description();
    }
    description.commands.reserve( named->size() );
    for( const auto &[name, command] : *named ) {
        if( command.object_if() == nullptr ) {
            return not_description();
        }
        ToolCommand &c = description.commands.emplace_back(
            ToolCommand{ .name = name, .summary = text_of( command, "summary" ) } );
        const JsonValue *args = command.find( "args" );
        if( args == nullptr || args->is_null() ) {
            continue;
        }
        if( args->object_if() == nullptr ) {
            return not_description();
        }
        c.arguments.reserve( args->object_if()->size() );
        for( const auto &[arg_name, arg] : *args->object_if() ) {
            const JsonValue *required =
                arg.object_if() != nullptr ? arg.find( "required" ) : nullptr;
            const bool *must = required != nullptr ? required->boolean_if() : nullptr;
            c.arguments.push_back(
                { .name = arg_name,
                  .type = arg.object_if() != nullptr ? text_of( arg, "type" ) : std::string{},
                  .required = must != nullptr && *must } );
        }
    }
    return description;
}

} // namespace

const ToolCommand *ToolDescription::find( std::string_view name ) const noexcept
{
    const auto at = std::ranges::lower_bound( commands, name, std::less<>{}, &ToolCommand::name );
    return at != commands.end() && at->name == name ? &*at : nullptr;
}

ToolResult<ToolDescription> describe_tool( const ToolDescribe &describe )
{
    auto ran = run( describe.program, "describe", {}, describe.most_bytes,
                    std::chrono::steady_clock::now() + describe.most_time, describe.stop );
    if( !ran.has_value() ) {
        return std::unexpected( ran.error() );
    }
    return description_of( ran->output, ran->status );
}

ToolResult<ToolResponse> call( const ToolCall &call )
{
    const auto deadline = std::chrono::steady_clock::now() + call.most_time;
    JsonValue::Object request{ { "sq", JsonValue( std::uint64_t{ 1 } ) },
                               { "command", JsonValue( call.command ) } };
    if( !call.args.is_null() ) {
        request.emplace( "args", call.args );
    }
    if( !call.context.is_null() ) {
        request.emplace( "context", call.context );
    }
    auto written = data::write_json( JsonValue( std::move( request ) ) );
    if( !written.has_value() ) {
        return std::unexpected( fail( ToolErrorCode::Request ) );
    }
    auto ran = run( call.program, "call", *written, call.most_bytes, deadline, call.stop );
    if( !ran.has_value() ) {
        return std::unexpected( ran.error() );
    }
    return response_of( ran->output, ran->status );
}

JsonValue declared( const ToolDescription &description )
{
    JsonValue::Array commands;
    commands.reserve( description.commands.size() );
    for( const ToolCommand &c : description.commands ) {
        JsonValue::Array arguments;
        arguments.reserve( c.arguments.size() );
        for( const ToolArgument &a : c.arguments ) {
            arguments.emplace_back( JsonValue::Object{ { "name", JsonValue( a.name ) },
                                                       { "type", JsonValue( a.type ) },
                                                       { "required", JsonValue( a.required ) } } );
        }
        commands.emplace_back(
            JsonValue::Object{ { "id", JsonValue( c.name ) },
                               { "summary", JsonValue( c.summary ) },
                               { "arguments", JsonValue( std::move( arguments ) ) } } );
    }
    return JsonValue( JsonValue::Object{ { "command", JsonValue( std::move( commands ) ) } } );
}

namespace
{

/// The string `name` of `object`; empty when it is none.
std::string text_member( const JsonValue &object, std::string_view name )
{
    const JsonValue *value = object.find( name );
    const std::string *text = value != nullptr ? value->string_if() : nullptr;
    return text != nullptr ? *text : std::string();
}

/// The whole number `name` of `object`; 0 when it is none.
std::int64_t number_member( const JsonValue &object, std::string_view name ) noexcept
{
    const JsonValue *value = object.find( name );
    if( value == nullptr ) {
        return 0;
    }
    if( const std::int64_t *n = value->signed_integer_if() ) {
        return *n;
    }
    if( const std::uint64_t *n = value->unsigned_integer_if() ) {
        return static_cast<std::int64_t>( std::min<std::uint64_t>(
            *n, static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() ) ) );
    }
    return 0;
}

/// `result` shown as it is: a string as itself, anything else as JSON.
ToolAnswer as_text( const JsonValue &result )
{
    if( const std::string *text = result.string_if() ) {
        return { .text = *text };
    }
    const auto written = data::write_json( result, { .pretty = true } );
    return { .text = written.has_value() ? *written : std::string() };
}

/// `text` as a version's three numbers, missing ones 0; none when it does not read.
std::optional<std::array<std::uint64_t, 3>> version_of( std::string_view text ) noexcept
{
    std::array<std::uint64_t, 3> parts{};
    for( std::size_t i = 0; i < parts.size() && !text.empty(); ++i ) {
        const auto [end, error] =
            std::from_chars( text.data(), text.data() + text.size(), parts[i] );
        if( error != std::errc{} ) {
            return std::nullopt;
        }
        text.remove_prefix( static_cast<std::size_t>( end - text.data() ) );
        if( !text.empty() ) {
            if( text.front() != '.' || i + 1 == parts.size() ) {
                return std::nullopt;
            }
            text.remove_prefix( 1 );
        }
    }
    return text.empty() ? std::optional( parts ) : std::nullopt;
}

} // namespace

std::vector<HealthLine> health_of( const JsonValue &result )
{
    std::vector<HealthLine> out;
    const JsonValue::Array *items = result.array_if();
    if( items == nullptr ) {
        if( !result.is_null() ) {
            out.push_back( { .level = HealthLevel::info, .text = as_text( result ).text } );
        }
        return out;
    }
    for( const JsonValue &item : *items ) {
        if( const std::string *wrong = item.string_if() ) {
            out.push_back( { .level = HealthLevel::error, .text = *wrong } ); // before levels
            continue;
        }
        if( item.object_if() == nullptr ) {
            out.push_back( { .level = HealthLevel::info, .text = as_text( item ).text } );
            continue;
        }
        const std::string level = text_member( item, "level" );
        out.push_back( { .level = level == "ok"      ? HealthLevel::ok
                                  : level == "warn"  ? HealthLevel::warn
                                  : level == "error" ? HealthLevel::error
                                                     : HealthLevel::info,
                         .text = text_member( item, "text" ),
                         .advice = text_member( item, "advice" ) } );
    }
    return out;
}

ToolAnswer answer_of( const JsonValue &result )
{
    if( result.object_if() == nullptr ) {
        return as_text( result );
    }
    const std::string kind = text_member( result, "kind" );
    if( kind == "text" && result.find( "text" ) != nullptr ) {
        return as_text( *result.find( "text" ) );
    }
    if( kind == "open" && !text_member( result, "path" ).empty() ) {
        return { .kind = AnswerKind::open,
                 .path = text_member( result, "path" ),
                 .line = number_member( result, "line" ),
                 .column = number_member( result, "column" ) };
    }
    if( kind == "edits" && result.find( "plan" ) != nullptr ) {
        return { .kind = AnswerKind::edits,
                 .title = text_member( result, "title" ),
                 .plan = *result.find( "plan" ) };
    }
    if( const JsonValue *items = result.find( "items" );
        kind == "list" && items != nullptr && items->array_if() != nullptr ) {
        ToolAnswer answer{ .kind = AnswerKind::list, .title = text_member( result, "title" ) };
        for( const JsonValue &item : *items->array_if() ) {
            if( const std::string *label = item.string_if() ) {
                answer.items.push_back( { .label = *label } );
            } else if( item.object_if() != nullptr ) {
                answer.items.push_back( { .label = text_member( item, "label" ),
                                          .path = text_member( item, "path" ),
                                          .line = number_member( item, "line" ) } );
            }
        }
        return answer;
    }
    if( const JsonValue *argv = result.find( "argv" ); kind == "run" && argv != nullptr &&
                                                       argv->array_if() != nullptr &&
                                                       !argv->array_if()->empty() ) {
        ToolAnswer answer{ .kind = AnswerKind::run, .title = text_member( result, "title" ) };
        for( const JsonValue &word : *argv->array_if() ) {
            const std::string *text = word.string_if();
            if( text == nullptr ) {
                return as_text( result );
            }
            answer.argv.push_back( *text );
        }
        return answer;
    }
    if( kind == "play" ) {
        const std::string action = text_member( result, "action" );
        const JsonValue *start = result.find( "start" );
        if( action == "start" && start != nullptr && start->object_if() != nullptr ) {
            return { .kind = AnswerKind::play,
                     .title = text_member( result, "title" ),
                     .action = PlayAction::start,
                     .start = *start };
        }
        if( action == "stop" || action == "log" ) {
            return { .kind = AnswerKind::play,
                     .title = text_member( result, "title" ),
                     .action = action == "stop" ? PlayAction::stop : PlayAction::log };
        }
    }
    return as_text( result );
}

bool version_in( std::string_view version, std::string_view range ) noexcept
{
    const auto have = version_of( version );
    if( !have ) {
        return false;
    }
    bool any = false;
    while( !range.empty() ) {
        const std::size_t start = range.find_first_not_of( ' ' );
        if( start == std::string_view::npos ) {
            break;
        }
        range.remove_prefix( start );
        const std::size_t end = std::min( range.find( ' ' ), range.size() );
        std::string_view term = range.substr( 0, end );
        range.remove_prefix( end );
        std::string_view op = "=";
        for( const std::string_view o : { ">=", "<=", ">", "<", "=" } ) {
            if( term.starts_with( o ) ) {
                op = o;
                term.remove_prefix( o.size() );
                break;
            }
        }
        const auto want = version_of( term );
        if( !want ) {
            return false;
        }
        const auto order = *have <=> *want;
        const bool holds = op == ">="   ? order >= 0
                           : op == "<=" ? order <= 0
                           : op == ">"  ? order > 0
                           : op == "<"  ? order < 0
                                        : order == 0;
        if( !holds ) {
            return false;
        }
        any = true;
    }
    return any;
}

} // namespace sq::tool
