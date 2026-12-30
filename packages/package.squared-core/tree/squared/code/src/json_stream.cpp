module sq.code;

import sq.data;
import sq.term;
import std;

namespace sq::code
{

using data::JsonValue;

JsonStream::~JsonStream()
{
    stop();
}

std::string JsonStream::frame( const JsonValue &message )
{
    const data::JsonWriteResult written = data::write_json( message );
    const std::string_view text =
        written.has_value() ? std::string_view( *written ) : std::string_view();
    return "Content-Length: " + std::to_string( text.size() ) + "\r\n\r\n" + std::string( text );
}

std::vector<JsonValue> JsonStream::unframe( std::string &bytes )
{
    std::vector<JsonValue> out;
    std::size_t at = 0;
    for( ;; ) {
        const std::size_t end = bytes.find( "\r\n\r\n", at );
        if( end == std::string::npos ) {
            break;
        }
        // The headers: Content-Length is the one that counts.
        std::size_t length = 0;
        bool found = false;
        const std::string_view headers( bytes.data() + at, end - at );
        constexpr std::string_view name = "Content-Length:";
        if( const std::size_t h = headers.find( name ); h != std::string_view::npos ) {
            std::string_view digits = headers.substr( h + name.size() );
            digits.remove_prefix( std::min( digits.find_first_not_of( ' ' ), digits.size() ) );
            found = std::from_chars( digits.data(), digits.data() + digits.size(), length ).ec ==
                    std::errc{};
        }
        const std::size_t body = end + 4;
        if( !found ) {
            at = body; // not a frame: skipped
            continue;
        }
        if( bytes.size() - body < length ) {
            break; // the rest has not come
        }
        data::JsonParseResult parsed =
            data::parse_json( std::string_view( bytes.data() + body, length ) );
        if( parsed.has_value() ) {
            out.push_back( std::move( *parsed ) );
        }
        at = body + length;
    }
    bytes.erase( 0, at );
    return out;
}

term::PtyResult JsonStream::start( const Options &options )
{
    if( reader_.joinable() ) {
        return std::unexpected( term::PtyError{ .code = term::PtyErrorCode::already_running } );
    }
    std::vector<std::string_view> arguments( options.arguments.begin(), options.arguments.end() );
    std::vector<std::string_view> environment( options.environment.begin(),
                                               options.environment.end() );
    term::PtyConfig config;
    config.program = options.program;
    config.arguments = arguments;
    config.environment = environment;
    config.directory = options.directory;
    if( term::PtyResult started = process_.spawn( config ); !started.has_value() ) {
        return started;
    }
    {
        const std::lock_guard lock( mutex_ );
        stopping_ = false;
        inbox_.clear();
        outbox_.clear();
    }
    reader_ = std::thread( [this] { read_loop(); } );
    writer_ = std::thread( [this] { write_loop(); } );
    return {};
}

bool JsonStream::running() noexcept
{
    if( !reader_.joinable() ) {
        return false;
    }
    const std::optional<term::ProcessExit> exit = process_.poll_exit();
    if( exit.has_value() ) {
        const std::lock_guard lock( mutex_ );
        ended_ = exit;
    }
    return !exit.has_value();
}

std::optional<term::ProcessExit> JsonStream::ended() noexcept
{
    const std::lock_guard lock( mutex_ );
    return ended_;
}

std::string JsonStream::errors()
{
    const std::lock_guard lock( mutex_ );
    return errors_;
}

void JsonStream::send( const JsonValue &message )
{
    const std::string bytes = frame( message );
    {
        const std::lock_guard lock( mutex_ );
        outbox_ += bytes;
    }
    wake_.notify_all();
}

std::vector<JsonValue> JsonStream::take()
{
    std::vector<JsonValue> messages;
    const std::lock_guard lock( mutex_ );
    messages.swap( inbox_ );
    return messages;
}

void JsonStream::let_go() noexcept
{
    {
        const std::lock_guard lock( mutex_ );
        stopping_ = true;
    }
    wake_.notify_all();
}

void JsonStream::stop() noexcept
{
    let_go();
    if( writer_.joinable() ) {
        writer_.join();
    }
    if( reader_.joinable() ) {
        reader_.join();
    }
    process_.end();
}

void JsonStream::read_loop()
{
    std::array<std::byte, 16384> buffer{};
    std::string pending;
    for( ;; ) {
        {
            const std::lock_guard lock( mutex_ );
            if( stopping_ ) {
                return;
            }
        }
        static_cast<void>( process_.wait_readable( 50 ) );
        const std::size_t got = process_.read( buffer );
        if( got == 0 ) {
            keep_errors( buffer );
        }
        if( got > 0 ) {
            pending.append( reinterpret_cast<const char *>( buffer.data() ), got );
            // Framed and parsed here, off the UI thread.
            std::vector<JsonValue> messages = unframe( pending );
            if( !messages.empty() ) {
                const std::lock_guard lock( mutex_ );
                for( JsonValue &m : messages ) {
                    inbox_.push_back( std::move( m ) );
                }
            }
        }
        if( process_.closed() ) {
            keep_errors( buffer ); // what it said last, as it went
            return;
        }
    }
}

void JsonStream::keep_errors( std::span<std::byte> buffer )
{
    const std::size_t got = process_.read_errors( buffer );
    if( got == 0 ) {
        return;
    }
    const std::lock_guard lock( mutex_ );
    errors_.append( reinterpret_cast<const char *>( buffer.data() ), got );
    if( errors_.size() > errors_kept ) {
        errors_.erase( 0, errors_.size() - errors_kept );
    }
}

void JsonStream::write_loop()
{
    for( ;; ) {
        std::string bytes;
        {
            std::unique_lock lock( mutex_ );
            wake_.wait( lock, [this] { return stopping_ || !outbox_.empty(); } );
            if( stopping_ && outbox_.empty() ) {
                return;
            }
            bytes.swap( outbox_ );
        }
        std::string_view rest = bytes;
        while( !rest.empty() ) {
            const std::size_t wrote = process_.write( rest, 200 );
            if( wrote == 0 ) {
                const std::lock_guard lock( mutex_ );
                if( stopping_ || process_.closed() ) {
                    return;
                }
            }
            rest.remove_prefix( wrote );
        }
    }
}

} // namespace sq::code
