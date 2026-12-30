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

/// `message`'s bytes after `out`. Nothing for a part over msgpack's 32-bit lengths.
void append( std::string &out, const JsonValue &message )
{
    if( const JsonWriteResult bytes = write_msgpack( message ); bytes.has_value() ) {
        out += *bytes;
    }
}

/// One message's parts, seen: what it is, and its id or method.
struct Parts
{
        RpcMessage::Kind kind = RpcMessage::Kind::notification;
        std::uint32_t id = 0;
        std::string_view method;
        MsgpackView first;  ///< a response's error, else the params
        MsgpackView second; ///< a response's result
};

/// `value` read as msgpack-RPC, [0, id, method, params], [1, id, error,
/// result] or [2, method, params]; none when it is not.
[[nodiscard]] std::optional<Parts> parts_of( MsgpackView value ) noexcept
{
    const std::optional<MsgpackArray> array = value.array();
    if( !array || array->empty() ) {
        return std::nullopt;
    }
    auto part = array->begin();
    const std::optional<std::int64_t> type = ( *part++ ).integer();
    Parts out;
    if( type == notification_type
            ? array->size() != 3
            : ( type != request_type && type != response_type ) || array->size() != 4 ) {
        return std::nullopt;
    }
    if( type != notification_type ) {
        const std::optional<std::int64_t> id = ( *part++ ).integer();
        if( !id || *id < 0 || *id > std::numeric_limits<std::uint32_t>::max() ) {
            return std::nullopt;
        }
        out.id = static_cast<std::uint32_t>( *id );
        out.kind = type == response_type ? RpcMessage::Kind::response : RpcMessage::Kind::request;
    }
    if( type == response_type ) {
        out.first = *part++;
        out.second = *part;
        return out;
    }
    const std::optional<std::string_view> method = ( *part++ ).text();
    out.first = *part;
    if( !method || !out.first.array() ) {
        return std::nullopt;
    }
    out.method = *method;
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

JsonResult MsgpackRpc::feed( std::string_view bytes, Seen seen )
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
        const auto read = view_msgpack( std::string_view( incoming_ ).substr( at ), options );
        if( !read.has_value() ) {
            if( read.error().code != JsonErrorCode::Truncated ) {
                result = std::unexpected( read.error() );
                broken_ = true;
            } // Truncated: the rest comes with the next feed
            break;
        }
        at += read->used;
        const std::optional<Parts> parts = parts_of( read->value );
        if( !parts ) {
            result = std::unexpected( JsonError{ .code = JsonErrorCode::NotRpc } );
            broken_ = true;
            break;
        }
        if( parts->kind == RpcMessage::Kind::notification && seen &&
            seen( parts->method, parts->first ) ) {
            continue;
        }
        RpcMessage &message = messages_.emplace_back();
        message.kind = parts->kind;
        message.id = parts->id;
        if( message.kind == RpcMessage::Kind::response ) {
            message.error = parts->first.value();
            message.result = parts->second.value();
            std::erase( pending_, message.id );
        } else {
            message.method = parts->method;
            message.params = parts->first.value();
        }
    }
    incoming_.erase( 0, at );
    return result;
}

std::vector<RpcMessage> MsgpackRpc::take_messages()
{
    return std::exchange( messages_, {} );
}

} // namespace sq::data
