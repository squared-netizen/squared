// msgpack-RPC: requests numbered and written as nvim reads them; a replayed
// session's bytes fed whole, in pieces and a byte at a time, read into the
// same responses, notifications and requests; what is not msgpack-RPC
// breaks the stream.

#include <stdio.h>

import std;
import sq.data;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "msgpack_rpc_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );       \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using sq::data::JsonValue;
using sq::data::MsgpackRpc;
using sq::data::RpcMessage;

std::string packed( JsonValue value )
{
    const auto written = sq::data::write_msgpack( value );
    CHECK( written.has_value() );
    return *written;
}

JsonValue whole( std::int64_t n )
{
    return JsonValue( n );
}

/// A whole number as read: msgpack keeps a positive one unsigned.
std::int64_t number( const JsonValue &v )
{
    if( const std::int64_t *s = v.signed_integer_if() ) {
        return *s;
    }
    const std::uint64_t *u = v.unsigned_integer_if();
    CHECK( u != nullptr );
    return static_cast<std::int64_t>( *u );
}

/// What nvim sends back in a short session: the answer to request 1, a
/// redraw, a request of its own, then the answer to request 2, an error.
std::string session()
{
    using A = JsonValue::Array;
    std::string out;
    out += packed( JsonValue( A{ whole( 1 ), whole( 1 ), JsonValue(), JsonValue( "ok" ) } ) );
    out += packed( JsonValue(
        A{ whole( 2 ), JsonValue( "redraw" ),
           JsonValue( A{ JsonValue( A{ JsonValue( "grid_resize" ),
                                       JsonValue( A{ whole( 1 ), whole( 80 ), whole( 24 ) } ) } ),
                         JsonValue( A{ JsonValue( "flush" ), JsonValue( A{} ) } ) } ) } ) );
    out += packed( JsonValue( A{ whole( 0 ), whole( 7 ), JsonValue( "sqide_ask" ),
                                 JsonValue( A{ JsonValue( "x" ) } ) } ) );
    out += packed( JsonValue( A{ whole( 1 ), whole( 2 ),
                                 JsonValue( A{ whole( 0 ), JsonValue( "no such buffer" ) } ),
                                 JsonValue() } ) );
    return out;
}

void check_session( const std::vector<RpcMessage> &read )
{
    CHECK( read.size() == 4 );
    CHECK( read[0].kind == RpcMessage::Kind::response && read[0].id == 1 );
    CHECK( read[0].error.is_null() && *read[0].result.string_if() == "ok" );
    CHECK( read[1].kind == RpcMessage::Kind::notification && read[1].method == "redraw" );
    const JsonValue::Array &events = *read[1].params.array_if();
    CHECK( events.size() == 2 && *( *events[0].array_if() )[0].string_if() == "grid_resize" );
    CHECK( read[2].kind == RpcMessage::Kind::request && read[2].id == 7 );
    CHECK( read[2].method == "sqide_ask" && read[2].params.array_if()->size() == 1 );
    CHECK( read[3].kind == RpcMessage::Kind::response && read[3].id == 2 );
    CHECK( !read[3].error.is_null() && read[3].result.is_null() );
}

void requests_are_numbered_and_written()
{
    MsgpackRpc rpc;
    const std::uint32_t first = rpc.request( "nvim_ui_attach", { whole( 80 ), whole( 24 ) } );
    const std::uint32_t second = rpc.request( "nvim_input", { JsonValue( "ihello<Esc>" ) } );
    rpc.notify( "nvim_ui_try_resize", { whole( 100 ), whole( 30 ) } );
    CHECK( first == 1 && second == 2 && rpc.pending() == 2 );
    const std::string out = rpc.take_outgoing();
    CHECK( rpc.take_outgoing().empty() ); // taken
    // As nvim reads them: three messages, back to back.
    std::string_view rest = out;
    std::vector<JsonValue> sent;
    while( !rest.empty() ) {
        auto read = sq::data::read_msgpack( rest );
        CHECK( read.has_value() );
        sent.push_back( std::move( read->value ) );
        rest.remove_prefix( read->used );
    }
    CHECK( sent.size() == 3 );
    const JsonValue::Array &a = *sent[0].array_if();
    CHECK( a.size() == 4 && *a[2].string_if() == "nvim_ui_attach" && a[3].array_if()->size() == 2 );
    const JsonValue::Array &n = *sent[2].array_if();
    CHECK( n.size() == 3 && *n[1].string_if() == "nvim_ui_try_resize" );

    // The answers come; the requests are pending no more.
    CHECK( rpc.feed( session() ).has_value() );
    check_session( rpc.take_messages() );
    CHECK( rpc.pending() == 0 && rpc.take_messages().empty() );
}

void pieces_read_as_whole()
{
    const std::string bytes = session();
    // A byte at a time: nothing is read until a message is whole.
    MsgpackRpc one;
    std::vector<RpcMessage> read;
    for( const char b : bytes ) {
        CHECK( one.feed( std::string_view( &b, 1 ) ).has_value() );
        for( RpcMessage &m : one.take_messages() ) {
            read.push_back( std::move( m ) );
        }
    }
    check_session( read );
    // In uneven pieces, as a pipe gives them.
    MsgpackRpc some;
    for( std::size_t at = 0, step = 3; at < bytes.size(); at += step, step = step * 2 + 1 ) {
        CHECK( some.feed( std::string_view( bytes ).substr( at, step ) ).has_value() );
    }
    check_session( some.take_messages() );

    // Each notification shown first: those taken there make no message.
    MsgpackRpc watched;
    std::size_t shown = 0;
    const auto take = [&shown]( std::string_view method, sq::data::MsgpackView params ) {
        CHECK( !method.empty() && params.array() );
        ++shown;
        return true;
    };
    CHECK( watched.feed( bytes, take ).has_value() );
    const std::vector<RpcMessage> left = watched.take_messages();
    CHECK( shown > 0 && left.size() + shown == read.size() );
    CHECK( std::ranges::none_of(
        left, []( const RpcMessage &m ) { return m.kind == RpcMessage::Kind::notification; } ) );
}

void answers_the_peer()
{
    MsgpackRpc rpc;
    rpc.respond( 7, JsonValue(), JsonValue( "done" ) );
    auto read = sq::data::read_msgpack( rpc.take_outgoing() );
    CHECK( read.has_value() );
    const JsonValue::Array &r = *read->value.array_if();
    CHECK( r.size() == 4 && number( r[0] ) == 1 && number( r[1] ) == 7 );
    CHECK( r[2].is_null() && *r[3].string_if() == "done" );
}

void what_is_not_rpc_breaks_the_stream()
{
    using A = JsonValue::Array;
    const auto broken_by = []( std::string bytes ) {
        MsgpackRpc rpc;
        const sq::data::JsonResult fed = rpc.feed( bytes );
        return !fed.has_value() && rpc.broken() && rpc.take_messages().empty() &&
               !rpc.feed(
                       packed( JsonValue( A{ whole( 2 ), JsonValue( "x" ), JsonValue( A{} ) } ) ) )
                    .has_value();
    };
    CHECK( broken_by( packed( JsonValue( "not an array" ) ) ) );
    CHECK(
        broken_by( packed( JsonValue( A{ whole( 9 ), JsonValue( "x" ), JsonValue( A{} ) } ) ) ) );
    CHECK( broken_by( packed( JsonValue( A{ whole( 2 ), whole( 3 ), JsonValue( A{} ) } ) ) ) );
    CHECK( broken_by(
        packed( JsonValue( A{ whole( 1 ), whole( -1 ), JsonValue(), JsonValue() } ) ) ) );
    CHECK( broken_by( std::string( 1, static_cast<char>( 0xC1 ) ) ) ); // never used in msgpack
    // A good message before the bad one is still read.
    MsgpackRpc rpc;
    std::string bytes = packed( JsonValue( A{ whole( 2 ), JsonValue( "ok" ), JsonValue( A{} ) } ) );
    bytes += packed( JsonValue( "bad" ) );
    const sq::data::JsonResult fed = rpc.feed( bytes );
    CHECK( !fed.has_value() && fed.error().code == sq::data::JsonErrorCode::NotRpc );
    CHECK( rpc.take_messages().size() == 1 );
}

} // namespace

int main()
{
    requests_are_numbered_and_written();
    pieces_read_as_whole();
    answers_the_peer();
    what_is_not_rpc_breaks_the_stream();
    std::printf( "msgpack_rpc_test: ok (sizeof(MsgpackRpc) %zu, sizeof(RpcMessage) %zu)\n",
                 sizeof( MsgpackRpc ), sizeof( RpcMessage ) );
    return 0;
}
