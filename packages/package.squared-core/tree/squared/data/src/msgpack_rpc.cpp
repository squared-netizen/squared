module sq.data;

import std;

namespace sq::data
{

namespace
{

// msgpack-RPC's message types: the first element of each message's array.
constexpr std::int64_t request_type = 0;
constexpr std::int64_t response_type = 1;
constexpr std::int64_t notification_type = 2;

/// A whole redraw batch from nvim can be large (a full screen of cells):
/// bound it well above that, and its nesting as nvim's events nest.
JsonParseOptions peer_options() noexcept
{
    JsonParseOptions options;
    options.maximum_bytes = std::size_t{ 64 } << 20U;
    options.maximum_depth = 64;
    return options;
}

[[nodiscard]] std::optional<std::int64_t> whole( const JsonValue &value ) noexcept
{
    if( const std::int64_t *s = value.signed_integer_if() ) {
        return *s;
    }
    if( const std::uint64_t *u = value.unsigned_integer_if() ) {
        if( *u <= static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() ) ) {
            return static_cast<std::int64_t>( *u );
        }
    }
    return std::nullopt;
}

/// `message`'s bytes after `out`. Nothing for a part over msgpack's 32-bit lengths.
void append( std::string &out, const JsonValue &message )
{
    if( const JsonWriteResult bytes = write_msgpack( message ); bytes.has_value() ) {
        out += *bytes;
    }
}

/// One message read as msgpack-RPC, or why it is not (fixed text, for a reader of this file).
[[nodiscard]] std::expected<RpcMessage, const char *> message_of( JsonValue value )
{
    JsonValue::Array *parts = value.array_if();
    if( parts == nullptr || parts->empty() ) {
        return std::unexpected( "a message is an array, its type first" );
    }
    const std::optional<std::int64_t> type = whole( ( *parts )[0] );
    const auto id_of = [&]( const JsonValue &v ) -> std::optional<std::uint32_t> {
        const std::optional<std::int64_t> id = whole( v );
        if( !id || *id < 0 || *id > std::numeric_limits<std::uint32_t>::max() ) {
            return std::nullopt;
        }
        return static_cast<std::uint32_t>( *id );
    };
    RpcMessage out;
    if( type == response_type && parts->size() == 4 ) {
        const std::optional<std::uint32_t> id = id_of( ( *parts )[1] );
        if( !id ) {
            return std::unexpected( "a response's id is a whole number" );
        }
        out.kind = RpcMessage::Kind::response;
        out.id = *id;
        out.error = std::move( ( *parts )[2] );
        out.result = std::move( ( *parts )[3] );
        return out;
    }
    const std::size_t method_at = type == request_type ? 2 : 1;
    const bool shaped = ( type == request_type && parts->size() == 4 ) ||
                        ( type == notification_type && parts->size() == 3 );
    if( !shaped ) {
        return std::unexpected( "a message is [0, id, method, params], [1, id, error, result] "
                                "or [2, method, params]" );
    }
    const std::string *method = ( *parts )[method_at].string_if();
    if( method == nullptr || ( *parts )[method_at + 1].array_if() == nullptr ) {
        return std::unexpected( "a method is a string, its params an array" );
    }
    if( type == request_type ) {
        const std::optional<std::uint32_t> id = id_of( ( *parts )[1] );
        if( !id ) {
            return std::unexpected( "a request's id is a whole number" );
        }
        out.kind = RpcMessage::Kind::request;
        out.id = *id;
    } else {
        out.kind = RpcMessage::Kind::notification;
    }
    out.method = *method;
    out.params = std::move( ( *parts )[method_at + 1] );
    return out;
}

} // namespace

std::uint32_t MsgpackRpc::request( std::string_view method, JsonValue::Array params )
{
    const std::uint32_t id = next_id_;
    next_id_ = next_id_ == std::numeric_limits<std::uint32_t>::max() ? 1 : next_id_ + 1;
    JsonValue::Array message{ JsonValue( request_type ),
                              JsonValue( static_cast<std::uint64_t>( id ) ), JsonValue( method ),
                              JsonValue( std::move( params ) ) };
    append( outgoing_, JsonValue( std::move( message ) ) );
    pending_.push_back( id );
    return id;
}

void MsgpackRpc::notify( std::string_view method, JsonValue::Array params )
{
    JsonValue::Array message{ JsonValue( notification_type ), JsonValue( method ),
                              JsonValue( std::move( params ) ) };
    append( outgoing_, JsonValue( std::move( message ) ) );
}

void MsgpackRpc::respond( std::uint32_t id, JsonValue error, JsonValue result )
{
    JsonValue::Array message{ JsonValue( response_type ),
                              JsonValue( static_cast<std::uint64_t>( id ) ), std::move( error ),
                              std::move( result ) };
    append( outgoing_, JsonValue( std::move( message ) ) );
}

std::string MsgpackRpc::take_outgoing()
{
    return std::exchange( outgoing_, {} );
}

JsonResult MsgpackRpc::feed( std::string_view bytes )
{
    if( broken_ ) {
        // The stream broke earlier: nothing more is read from it.
        return std::unexpected( JsonError{ .code = JsonErrorCode::NotRpc } );
    }
    incoming_.append( bytes );
    std::size_t at = 0;
    const JsonParseOptions options = peer_options();
    JsonResult result;
    while( at < incoming_.size() ) {
        MsgpackReadResult read =
            read_msgpack( std::string_view( incoming_ ).substr( at ), options );
        if( !read.has_value() ) {
            if( read.error().code != JsonErrorCode::Truncated ) {
                result = std::unexpected( read.error() );
                broken_ = true;
            } // Truncated: the rest comes with the next feed
            break;
        }
        at += read->used;
        auto message = message_of( std::move( read->value ) );
        if( !message ) {
            result = std::unexpected( JsonError{ .code = JsonErrorCode::NotRpc } );
            broken_ = true;
            break;
        }
        if( message->kind == RpcMessage::Kind::response ) {
            std::erase( pending_, message->id );
        }
        messages_.push_back( std::move( *message ) );
    }
    incoming_.erase( 0, at );
    return result;
}

std::vector<RpcMessage> MsgpackRpc::take_messages()
{
    return std::exchange( messages_, {} );
}

} // namespace sq::data
