module sq.nvim;

import std;

namespace sq::nvim
{

using data::JsonValue;

NvimClient::~NvimClient()
{
    stop();
}

term::PtyResult NvimClient::start( const Options &options )
{
    if( reader_.joinable() ) {
        return std::unexpected( term::PtyError{ .code = term::PtyErrorCode::already_running } );
    }
    std::vector<std::string_view> arguments{ "--embed" };
    for( const std::string &a : options.arguments ) {
        arguments.emplace_back( a );
    }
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
    stopping_ = false;
    ended_ = false;
    exit_seen_.reset();
    reader_ = std::thread( [this] { read_loop(); } );
    writer_ = std::thread( [this] { write_loop(); } );
    return {};
}

std::uint32_t NvimClient::attach( std::uint16_t columns, std::uint16_t rows, UiOptions options )
{
    JsonValue::Object ui{ { "ext_linegrid", JsonValue( true ) },
                          { "rgb", JsonValue( true ) },
                          { "ext_tabline", JsonValue( options.tabline ) },
                          { "ext_popupmenu", JsonValue( options.popupmenu ) },
                          { "ext_cmdline", JsonValue( options.cmdline || options.messages ) },
                          { "ext_messages", JsonValue( options.messages ) } };
    return request( "nvim_ui_attach",
                    { JsonValue( std::int64_t{ columns } ), JsonValue( std::int64_t{ rows } ),
                      JsonValue( std::move( ui ) ) } );
}

void NvimClient::resize( std::uint16_t columns, std::uint16_t rows )
{
    notify( "nvim_ui_try_resize",
            { JsonValue( std::int64_t{ columns } ), JsonValue( std::int64_t{ rows } ) } );
}

void NvimClient::input( std::string_view keys )
{
    notify( "nvim_input", { JsonValue( keys ) } );
}

void NvimClient::select_popup_item( std::int64_t item, bool insert, bool finish )
{
    notify( "nvim_select_popupmenu_item",
            { JsonValue( item ), JsonValue( insert ), JsonValue( finish ),
              JsonValue( JsonValue::Object{} ) } );
}

void NvimClient::input_mouse( std::string_view button, std::string_view action,
                              std::string_view modifier, std::uint16_t row, std::uint16_t column )
{
    notify( "nvim_input_mouse", { JsonValue( button ), JsonValue( action ), JsonValue( modifier ),
                                  JsonValue( std::int64_t{ 0 } ), JsonValue( std::int64_t{ row } ),
                                  JsonValue( std::int64_t{ column } ) } );
}

std::uint32_t NvimClient::request( std::string_view method, JsonValue::Array params )
{
    const std::uint32_t id = rpc_.request( method, std::move( params ) );
    queue();
    return id;
}

void NvimClient::notify( std::string_view method, JsonValue::Array params )
{
    rpc_.notify( method, std::move( params ) );
    queue();
}

void NvimClient::respond( std::uint32_t id, JsonValue error, JsonValue result )
{
    rpc_.respond( id, std::move( error ), std::move( result ) );
    queue();
}

void NvimClient::queue()
{
    std::string bytes = rpc_.take_outgoing();
    if( bytes.empty() ) {
        return;
    }
    {
        const std::lock_guard lock( mutex_ );
        outbox_ += bytes;
    }
    wake_.notify_all();
}

std::vector<data::RpcMessage> NvimClient::poll()
{
    std::string bytes;
    {
        const std::lock_guard lock( mutex_ );
        bytes.swap( inbox_ );
    }
    std::vector<data::RpcMessage> out;
    if( bytes.empty() || !broken_.empty() ) {
        return out;
    }
    // The redraws go to the grid as they are read, none kept.
    const auto redraw = [this]( std::string_view method, data::MsgpackView params ) {
        if( method != "redraw" ) {
            return false;
        }
        grid_.apply( params );
        return true;
    };
    if( const data::JsonResult fed = rpc_.feed( bytes, redraw ); !fed.has_value() ) {
        broken_ = std::string( "nvim's output is not msgpack-RPC: " ) + fed.error().what();
    }
    return rpc_.take_messages();
}

bool NvimClient::running() noexcept
{
    if( !reader_.joinable() ) {
        return false;
    }
    const bool exited = process_.poll_exit().has_value();
    bool read = false;
    {
        const std::lock_guard lock( mutex_ );
        read = ended_;
    }
    if( exited == read ) {
        return !exited;
    }
    // It has exited and what it said last is still being read (one that could
    // not start is gone before the reader has looked once), or the other way
    // round: a moment more. No longer: a program it started may hold its pipes.
    const auto now = std::chrono::steady_clock::now();
    if( !exit_seen_ ) {
        exit_seen_ = now;
    }
    return now - *exit_seen_ < std::chrono::milliseconds( 200 );
}

std::optional<term::ProcessExit> NvimClient::exit_status() noexcept
{
    return process_.poll_exit();
}

std::string NvimClient::take_errors()
{
    const std::lock_guard lock( mutex_ );
    return std::exchange( errors_, {} );
}

void NvimClient::stop() noexcept
{
    {
        const std::lock_guard lock( mutex_ );
        stopping_ = true;
    }
    wake_.notify_all();
    // The threads first (the reader looks every 50 ms), then the process:
    // its pipes are not closed under a thread still polling them.
    if( writer_.joinable() ) {
        writer_.join();
    }
    if( reader_.joinable() ) {
        reader_.join();
    }
    process_.end();
}

void NvimClient::read_loop()
{
    std::array<std::byte, 16384> buffer{};
    for( ;; ) {
        {
            const std::lock_guard lock( mutex_ );
            if( stopping_ ) {
                return;
            }
        }
        static_cast<void>( process_.wait_readable( 50 ) );
        const std::size_t got = process_.read( buffer );
        const std::size_t err = got == 0 ? process_.read_errors( buffer ) : 0;
        const std::lock_guard lock( mutex_ );
        if( got > 0 ) {
            inbox_.append( reinterpret_cast<const char *>( buffer.data() ), got );
        } else if( err > 0 ) {
            errors_.append( reinterpret_cast<const char *>( buffer.data() ), err );
        }
        if( process_.closed() ) {
            // Why it ended is in its errors: all of them.
            while( const std::size_t more = process_.read_errors( buffer ) ) {
                errors_.append( reinterpret_cast<const char *>( buffer.data() ), more );
            }
            ended_ = true;
            return;
        }
    }
}

void NvimClient::write_loop()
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
                if( stopping_ || ended_ ) {
                    return; // nvim is gone, or going: what is left goes nowhere
                }
            }
            rest.remove_prefix( wrote );
        }
    }
}

} // namespace sq::nvim
