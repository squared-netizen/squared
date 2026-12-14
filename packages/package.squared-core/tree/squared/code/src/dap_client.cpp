module sq.code;

import sq.data;
import sq.term;
import std;

namespace sq::code
{

using data::JsonValue;

namespace
{

[[nodiscard]] std::int64_t number_of( const JsonValue *value, std::int64_t fallback = 0 ) noexcept
{
    if( value == nullptr ) {
        return fallback;
    }
    if( const std::int64_t *n = value->signed_integer_if() ) {
        return *n;
    }
    if( const std::uint64_t *n = value->unsigned_integer_if() ) {
        return static_cast<std::int64_t>( *n );
    }
    if( const double *n = value->real_if() ) {
        return static_cast<std::int64_t>( *n );
    }
    return fallback;
}

[[nodiscard]] std::string text_of( const JsonValue *value )
{
    const std::string *text = value != nullptr ? value->string_if() : nullptr;
    return text != nullptr ? *text : std::string();
}

/// A line the adapter gave (1 first) as the views count (0 first).
[[nodiscard]] std::uint32_t line_of( const JsonValue *value ) noexcept
{
    return static_cast<std::uint32_t>( std::clamp<std::int64_t>(
        number_of( value, 1 ) - 1, 0, std::numeric_limits<std::uint32_t>::max() ) );
}

[[nodiscard]] JsonValue strings( const std::vector<std::string> &items )
{
    JsonValue::Array out;
    out.reserve( items.size() );
    for( const std::string &item : items ) {
        out.emplace_back( item );
    }
    return JsonValue( std::move( out ) );
}

[[nodiscard]] std::vector<DapVariable> variables_of( const JsonValue *body )
{
    const JsonValue *list = body != nullptr ? body->find( "variables" ) : nullptr;
    const JsonValue::Array *items = list != nullptr ? list->array_if() : nullptr;
    std::vector<DapVariable> out;
    if( items == nullptr ) {
        return out;
    }
    out.reserve( items->size() );
    for( const JsonValue &item : *items ) {
        out.push_back( { .name = text_of( item.find( "name" ) ),
                         .value = text_of( item.find( "value" ) ),
                         .type = text_of( item.find( "type" ) ),
                         .children = number_of( item.find( "variablesReference" ) ) } );
    }
    return out;
}

} // namespace

DapClient::~DapClient()
{
    stop();
}

term::PtyResult DapClient::start( const Options &options )
{
    if( term::PtyResult started = stream_.start( { .program = options.adapter,
                                                   .arguments = options.adapter_arguments,
                                                   .directory = options.directory,
                                                   .environment = options.adapter_environment } );
        !started.has_value() ) {
        return started;
    }
    options_ = options;
    state_ = State::starting;
    configured_ = false;
    exit_code_.reset();
    output_.clear();
    refused_.clear();
    forget_stop();
    ++version_;
    // Lines and columns 1 first, as most adapters assume; paths as paths.
    request( "initialize",
             JsonValue( JsonValue::Object{ { "clientID", JsonValue( "squared" ) },
                                           { "clientName", JsonValue( "squared" ) },
                                           { "adapterID", JsonValue( "lldb-dap" ) },
                                           { "linesStartAt1", JsonValue( true ) },
                                           { "columnsStartAt1", JsonValue( true ) },
                                           { "pathFormat", JsonValue( "path" ) },
                                           { "supportsVariableType", JsonValue( true ) } } ) );
    return {};
}

void DapClient::stop() noexcept
{
    if( stream_.started() ) {
        // Asked first, so a debuggee the adapter holds does not outlive it.
        static_cast<void>( request(
            "disconnect",
            JsonValue( JsonValue::Object{ { "terminateDebuggee", JsonValue( true ) } } ) ) );
    }
    stream_.stop();
    if( state_ != State::idle ) {
        state_ = State::idle;
        ++version_;
    }
    configured_ = false;
}

void DapClient::stop_later( std::unique_ptr<DapClient> client ) noexcept
{
    if( client == nullptr ) {
        return;
    }
    std::thread( [held = std::move( client )]() mutable { held.reset(); } ).detach();
}

std::int64_t DapClient::request( std::string_view command, JsonValue arguments )
{
    const std::int64_t seq = next_seq_++;
    asked_[seq] = std::string( command );
    stream_.send( JsonValue( JsonValue::Object{ { "seq", JsonValue( seq ) },
                                                { "type", JsonValue( "request" ) },
                                                { "command", JsonValue( command ) },
                                                { "arguments", std::move( arguments ) } } ) );
    return seq;
}

void DapClient::set_breakpoints( std::string_view path, std::span<const std::uint32_t> lines )
{
    std::vector<DapBreakpoint> &kept = breakpoints_[std::string( path )];
    kept.clear();
    kept.reserve( lines.size() );
    for( const std::uint32_t line : lines ) {
        kept.push_back( { .line = line, .verified = false } );
    }
    ++version_;
    if( configured_ ) {
        send_breakpoints( std::string( path ) );
    }
}

void DapClient::send_breakpoints( const std::string &path )
{
    const auto found = breakpoints_.find( path );
    if( found == breakpoints_.end() ) {
        return;
    }
    JsonValue::Array lines;
    lines.reserve( found->second.size() );
    for( const DapBreakpoint &point : found->second ) {
        lines.emplace_back( JsonValue::Object{
            { "line", JsonValue( static_cast<std::int64_t>( point.line ) + 1 ) } } );
    }
    const std::int64_t seq =
        request( "setBreakpoints",
                 JsonValue( JsonValue::Object{
                     { "source", JsonValue( JsonValue::Object{ { "path", JsonValue( path ) } } ) },
                     { "breakpoints", JsonValue( std::move( lines ) ) } } ) );
    breakpoints_asked_[seq] = path;
}

std::span<const DapBreakpoint> DapClient::breakpoints( std::string_view path ) const
{
    const auto found = breakpoints_.find( path );
    return found != breakpoints_.end() ? std::span<const DapBreakpoint>( found->second )
                                       : std::span<const DapBreakpoint>();
}

void DapClient::forget_stop()
{
    stop_reason_.clear();
    frames_.clear();
    frame_ = 0;
    locals_reference_ = 0;
    locals_.clear();
    children_.clear();
    variables_asked_.clear();
}

void DapClient::step( std::string_view command )
{
    if( state_ != State::stopped ) {
        return;
    }
    request( command, JsonValue( JsonValue::Object{ { "threadId", JsonValue( thread_ ) } } ) );
    // Running until it says it stopped again: what was shown is not now.
    state_ = State::running;
    forget_stop();
    ++version_;
}

void DapClient::resume()
{
    step( "continue" );
}

void DapClient::step_over()
{
    step( "next" );
}

void DapClient::step_in()
{
    step( "stepIn" );
}

void DapClient::step_out()
{
    step( "stepOut" );
}

void DapClient::pause()
{
    if( state_ == State::running ) {
        request( "pause", JsonValue( JsonValue::Object{ { "threadId", JsonValue( thread_ ) } } ) );
    }
}

void DapClient::select_frame( std::size_t index )
{
    if( state_ != State::stopped || index >= frames_.size() ) {
        return;
    }
    frame_ = index;
    locals_reference_ = 0;
    locals_.clear();
    ++version_;
    request( "scopes",
             JsonValue( JsonValue::Object{ { "frameId", JsonValue( frames_[index].id ) } } ) );
}

void DapClient::expand( std::int64_t reference )
{
    if( reference <= 0 || state_ != State::stopped ) {
        return;
    }
    const std::int64_t seq = request(
        "variables",
        JsonValue( JsonValue::Object{ { "variablesReference", JsonValue( reference ) } } ) );
    variables_asked_[seq] = reference;
}

std::span<const DapVariable> DapClient::children( std::int64_t reference ) const
{
    const auto found = children_.find( reference );
    return found != children_.end() ? std::span<const DapVariable>( found->second )
                                    : std::span<const DapVariable>();
}

void DapClient::poll()
{
    for( const JsonValue &message : stream_.take() ) {
        handle( message );
    }
    if( stream_.started() && state_ != State::ended && state_ != State::idle &&
        !stream_.running() ) {
        state_ = State::ended; // the adapter went without saying
        ++version_;
    }
}

void DapClient::handle( const JsonValue &message )
{
    const std::string type = text_of( message.find( "type" ) );
    if( type == "response" ) {
        answered( message );
    } else if( type == "event" ) {
        event( message );
    } else if( type == "request" ) {
        // A reverse request (runInTerminal, startDebugging): not offered, so refused.
        const std::int64_t seq = next_seq_++;
        stream_.send( JsonValue(
            JsonValue::Object{ { "seq", JsonValue( seq ) },
                               { "type", JsonValue( "response" ) },
                               { "request_seq", JsonValue( number_of( message.find( "seq" ) ) ) },
                               { "command", JsonValue( text_of( message.find( "command" ) ) ) },
                               { "success", JsonValue( false ) },
                               { "message", JsonValue( "not supported" ) } } ) );
    }
}

void DapClient::answered( const JsonValue &message )
{
    const std::int64_t seq = number_of( message.find( "request_seq" ) );
    const auto asked = asked_.find( seq );
    if( asked == asked_.end() ) {
        return;
    }
    const std::string command = std::move( asked->second );
    asked_.erase( asked );
    const JsonValue *success = message.find( "success" );
    const bool ok =
        success != nullptr && success->boolean_if() != nullptr && *success->boolean_if();
    const JsonValue *body = message.find( "body" );
    if( !ok ) {
        refused_ = text_of( message.find( "message" ) );
        if( refused_.empty() ) {
            refused_ = command + " refused";
        }
        breakpoints_asked_.erase( seq );
        variables_asked_.erase( seq );
        if( command == "launch" ) {
            state_ = State::ended; // nothing will run
        }
        ++version_;
        return;
    }

    if( command == "initialize" ) {
        JsonValue::Object launch{ { "program", JsonValue( options_.program ) },
                                  { "args", strings( options_.arguments ) },
                                  { "env", strings( options_.environment ) },
                                  { "stopOnEntry", JsonValue( options_.stop_at_entry ) } };
        if( !options_.directory.empty() ) {
            launch.emplace( "cwd", JsonValue( options_.directory ) );
        }
        request( "launch", JsonValue( std::move( launch ) ) );
    } else if( command == "setBreakpoints" ) {
        const auto path = breakpoints_asked_.find( seq );
        if( path == breakpoints_asked_.end() ) {
            return;
        }
        const auto kept = breakpoints_.find( path->second );
        const JsonValue *list = body != nullptr ? body->find( "breakpoints" ) : nullptr;
        const JsonValue::Array *items = list != nullptr ? list->array_if() : nullptr;
        // In the order asked; a line moved to where code is, where the adapter says.
        if( kept != breakpoints_.end() && items != nullptr ) {
            for( std::size_t i = 0; i < kept->second.size() && i < items->size(); ++i ) {
                const JsonValue &item = ( *items )[i];
                const JsonValue *verified = item.find( "verified" );
                kept->second[i].verified = verified != nullptr &&
                                           verified->boolean_if() != nullptr &&
                                           *verified->boolean_if();
                if( item.find( "line" ) != nullptr ) {
                    kept->second[i].line = line_of( item.find( "line" ) );
                }
            }
        }
        breakpoints_asked_.erase( path );
        ++version_;
    } else if( command == "stackTrace" ) {
        const JsonValue *list = body != nullptr ? body->find( "stackFrames" ) : nullptr;
        const JsonValue::Array *items = list != nullptr ? list->array_if() : nullptr;
        frames_.clear();
        if( items != nullptr ) {
            frames_.reserve( items->size() );
            for( const JsonValue &item : *items ) {
                const JsonValue *source = item.find( "source" );
                frames_.push_back(
                    { .id = number_of( item.find( "id" ) ),
                      .name = text_of( item.find( "name" ) ),
                      .path = text_of( source != nullptr ? source->find( "path" ) : nullptr ),
                      .line = line_of( item.find( "line" ) ) } );
            }
        }
        ++version_;
        select_frame( 0 );
    } else if( command == "scopes" ) {
        const JsonValue *list = body != nullptr ? body->find( "scopes" ) : nullptr;
        const JsonValue::Array *items = list != nullptr ? list->array_if() : nullptr;
        if( items == nullptr || items->empty() ) {
            return;
        }
        // The locals: the scope that says so, else the first.
        const JsonValue *chosen = &items->front();
        for( const JsonValue &item : *items ) {
            if( text_of( item.find( "presentationHint" ) ) == "locals" ||
                text_of( item.find( "name" ) ) == "Locals" ) {
                chosen = &item;
                break;
            }
        }
        locals_reference_ = number_of( chosen->find( "variablesReference" ) );
        if( locals_reference_ > 0 ) {
            expand( locals_reference_ );
        }
    } else if( command == "variables" ) {
        const auto reference = variables_asked_.find( seq );
        if( reference == variables_asked_.end() ) {
            return; // asked before it ran on: not now
        }
        std::vector<DapVariable> got = variables_of( body );
        if( reference->second == locals_reference_ ) {
            locals_ = std::move( got );
        } else {
            children_[reference->second] = std::move( got );
        }
        variables_asked_.erase( reference );
        ++version_;
    }
}

void DapClient::event( const JsonValue &message )
{
    const std::string name = text_of( message.find( "event" ) );
    const JsonValue *body = message.find( "body" );
    if( name == "initialized" ) {
        configured_ = true;
        for( const auto &[path, points] : breakpoints_ ) {
            send_breakpoints( path );
        }
        request( "configurationDone", JsonValue( JsonValue::Object{} ) );
        if( state_ == State::starting ) {
            state_ = State::running;
            ++version_;
        }
    } else if( name == "stopped" ) {
        forget_stop();
        state_ = State::stopped;
        stop_reason_ = text_of( body != nullptr ? body->find( "reason" ) : nullptr );
        thread_ = number_of( body != nullptr ? body->find( "threadId" ) : nullptr, thread_ );
        ++version_;
        request( "stackTrace",
                 JsonValue( JsonValue::Object{ { "threadId", JsonValue( thread_ ) },
                                               { "levels", JsonValue( std::int64_t{ 64 } ) } } ) );
    } else if( name == "continued" ) {
        if( state_ != State::running ) {
            state_ = State::running;
            forget_stop();
            ++version_;
        }
    } else if( name == "output" ) {
        const std::string category =
            text_of( body != nullptr ? body->find( "category" ) : nullptr );
        if( category != "telemetry" ) {
            output_ += text_of( body != nullptr ? body->find( "output" ) : nullptr );
            if( output_.size() > output_kept ) {
                output_.erase( 0, output_.size() - output_kept );
            }
            ++version_;
        }
    } else if( name == "breakpoint" ) {
        // A breakpoint the adapter moved or verified later: matched by its line.
        const JsonValue *point = body != nullptr ? body->find( "breakpoint" ) : nullptr;
        const JsonValue *source = point != nullptr ? point->find( "source" ) : nullptr;
        const auto kept =
            breakpoints_.find( text_of( source != nullptr ? source->find( "path" ) : nullptr ) );
        if( kept != breakpoints_.end() && point->find( "line" ) != nullptr ) {
            const std::uint32_t line = line_of( point->find( "line" ) );
            const JsonValue *verified = point->find( "verified" );
            for( DapBreakpoint &kept_point : kept->second ) {
                if( kept_point.line == line ) {
                    kept_point.verified = verified != nullptr &&
                                          verified->boolean_if() != nullptr &&
                                          *verified->boolean_if();
                }
            }
            ++version_;
        }
    } else if( name == "exited" ) {
        exit_code_ = number_of( body != nullptr ? body->find( "exitCode" ) : nullptr );
        ++version_;
    } else if( name == "terminated" ) {
        state_ = State::ended;
        forget_stop();
        ++version_;
    }
}

} // namespace sq::code
