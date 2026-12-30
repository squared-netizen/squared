// msgpack: each value in its smallest encoding, read back as it was written;
// a value cut short says Truncated (a pipe's reader waits for more), two
// values back to back read one at a time; nvim's redraw shape, its handles
// (ext) as integers; bin as a String, an integer key as its text; bad bytes,
// too deep and too large refused.

#include <stdio.h>

import std;
import sq.data;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "msgpack_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );           \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using sq::data::JsonErrorCode;
using sq::data::JsonValue;

std::string bytes( std::initializer_list<unsigned> list )
{
    std::string out;
    for( unsigned b : list ) {
        out.push_back( static_cast<char>( static_cast<unsigned char>( b ) ) );
    }
    return out;
}

std::string packed( const JsonValue &value )
{
    const auto written = sq::data::write_msgpack( value );
    CHECK( written.has_value() );
    return *written;
}

/// Written, then read: the same JSON text both ways.
bool round_trips( const JsonValue &value )
{
    const std::string b = packed( value );
    const auto read = sq::data::read_msgpack( b );
    return read.has_value() && read->used == b.size() &&
           *sq::data::write_json( read->value ) == *sq::data::write_json( value );
}

using sq::data::MsgpackView;

/// A view reads what read_msgpack copies out, all the way down.
bool same( MsgpackView view, const JsonValue &value )
{
    switch( value.type() ) {
        case JsonValue::Type::SignedInteger:
            return view.integer() == *value.signed_integer_if() && !view.text() && !view.array();
        case JsonValue::Type::Boolean:
            return view.boolean() == *value.boolean_if() && !view.integer();
        case JsonValue::Type::String:
            return view.text() == *value.string_if() && !view.boolean();
        case JsonValue::Type::Array: {
            const auto items = view.array();
            const JsonValue::Array &kept = *value.array_if();
            if( !items || items->size() != kept.size() || view.is_map() ) {
                return false;
            }
            std::size_t at = 0;
            for( const MsgpackView item : *items ) {
                if( !same( item, kept[at] ) || !same( ( *items )[at], kept[at] ) ) {
                    return false;
                }
                ++at;
            }
            return at == kept.size() && !( *items )[at].array();
        }
        case JsonValue::Type::Object:
            if( value.find( "ext" ) != nullptr ) {
                return !view.integer(); // an ext that is no handle
            }
            return view.is_map() && !view.array() && !view.find( "no such key" );
        default: // null, a real, an integer past int64_t's
            return !view.integer() && !view.text() && !view.boolean() && !view.array();
    }
}

void views()
{
    // A redraw's shape: read where its bytes are.
    JsonValue::Object attributes;
    attributes.emplace( "bold", JsonValue( true ) );
    attributes.emplace( "foreground", JsonValue( std::int64_t{ 0x102030 } ) );
    const std::string b = packed( JsonValue( JsonValue::Array{
        JsonValue( "hl" ), JsonValue( std::int64_t{ -70000 } ), JsonValue( attributes ),
        JsonValue( JsonValue::Array{ JsonValue( "x" ), JsonValue( std::int64_t{ 7 } ) } ) } ) );
    const auto seen = sq::data::view_msgpack( b + "\x01" );
    CHECK( seen.has_value() && seen->used == b.size() );
    const auto parts = sq::data::view_msgpack( b )->value.array();
    CHECK( parts && parts->size() == 4 && ( *parts )[0].text() == "hl" );
    CHECK( ( *parts )[1].integer() == -70000 );
    CHECK( ( *parts )[2].find( "foreground" )->integer() == 0x102030 );
    CHECK( ( *parts )[2].find( "bold" )->boolean() == true && !( *parts )[2].find( "italic" ) );
    CHECK( ( *( *parts )[3].array() )[1].integer() == 7 );
    CHECK( !( *parts )[4].text() && !( *parts )[0].find( "bold" ) ); // past the end; no map
    CHECK( *sq::data::write_json( sq::data::view_msgpack( b )->value.value() ) ==
           *sq::data::write_json( sq::data::read_msgpack( b )->value ) );
    CHECK( !MsgpackView{}.integer() && MsgpackView{}.value().is_null() );

    // Any bytes at all: taken when read_msgpack takes them, cut short when it
    // says so, and the same value then. Built of msgpack's own heads, so
    // most are nearly right.
    std::mt19937 random( 20261230 );
    constexpr std::array<unsigned, 24> heads{ 0x00, 0x7F, 0xE0, 0xA0, 0xA3, 0x90, 0x92, 0x81,
                                              0xC0, 0xC1, 0xC3, 0xC4, 0xC7, 0xCA, 0xCB, 0xCC,
                                              0xCF, 0xD0, 0xD3, 0xD4, 0xD9, 0xDC, 0xDD, 0xDE };
    std::size_t whole = 0;
    for( int round = 0; round < 60'000; ++round ) {
        std::string any;
        for( std::size_t n = 1 + ( random() % 14 ); n > 0; --n ) {
            const unsigned byte = random() % 3 == 0 ? static_cast<unsigned>( random() % 5 )
                                                    : heads[random() % heads.size()];
            any.push_back( static_cast<char>( static_cast<unsigned char>( byte ) ) );
        }
        const auto read = sq::data::read_msgpack( any );
        const auto view = sq::data::view_msgpack( any );
        if( read.has_value() ) {
            CHECK( view.has_value() && view->used == read->used );
            CHECK( same( view->value, read->value ) );
            ++whole;
        } else if( read.error().code == JsonErrorCode::Truncated ||
                   read.error().code == JsonErrorCode::Syntax ) {
            CHECK( !view.has_value() || view->used <= any.size() );
        }
        if( view.has_value() ) {
            static_cast<void>( view->value.value() ); // read to its end, whatever it is
        }
    }
    CHECK( whole > 10'000 );
    // Nested as deep as it may be, and one more.
    sq::data::JsonParseOptions shallow;
    shallow.maximum_depth = 2;
    CHECK( sq::data::view_msgpack( bytes( { 0x91, 0x91, 0x01 } ), shallow ).has_value() );
    CHECK( sq::data::view_msgpack( bytes( { 0x91, 0x91, 0x91, 0x01 } ), shallow ).error().code ==
           JsonErrorCode::NestingTooDeep );
    sq::data::JsonParseOptions small;
    small.maximum_bytes = 3;
    CHECK( sq::data::view_msgpack( packed( JsonValue( "too long" ) ), small ).error().code ==
           JsonErrorCode::InputTooLarge );
}

} // namespace

int main()
{
    views();
    // The smallest encoding of each.
    CHECK( packed( JsonValue( nullptr ) ) == bytes( { 0xC0 } ) );
    CHECK( packed( JsonValue( true ) ) == bytes( { 0xC3 } ) );
    CHECK( packed( JsonValue( std::int64_t{ 0 } ) ) == bytes( { 0x00 } ) );
    CHECK( packed( JsonValue( std::int64_t{ 127 } ) ) == bytes( { 0x7F } ) );
    CHECK( packed( JsonValue( std::int64_t{ 200 } ) ) == bytes( { 0xCC, 0xC8 } ) );
    CHECK( packed( JsonValue( std::int64_t{ 70000 } ) ) ==
           bytes( { 0xCE, 0x00, 0x01, 0x11, 0x70 } ) );
    CHECK( packed( JsonValue( std::int64_t{ -1 } ) ) == bytes( { 0xFF } ) );
    CHECK( packed( JsonValue( std::int64_t{ -32 } ) ) == bytes( { 0xE0 } ) );
    CHECK( packed( JsonValue( std::int64_t{ -33 } ) ) == bytes( { 0xD0, 0xDF } ) );
    CHECK( packed( JsonValue( std::int64_t{ -200 } ) ) == bytes( { 0xD1, 0xFF, 0x38 } ) );
    CHECK( packed( JsonValue( 1.5 ) ) == bytes( { 0xCB, 0x3F, 0xF8, 0, 0, 0, 0, 0, 0 } ) );
    CHECK( packed( JsonValue( "a" ) ) == bytes( { 0xA1, 'a' } ) );
    CHECK( packed( JsonValue( std::string( 40, 'x' ) ) ).substr( 0, 2 ) == bytes( { 0xD9, 40 } ) );
    CHECK( packed( JsonValue( std::string( 300, 'x' ) ) ).substr( 0, 3 ) ==
           bytes( { 0xDA, 0x01, 0x2C } ) );
    CHECK( packed( JsonValue( JsonValue::Array{} ) ) == bytes( { 0x90 } ) );
    CHECK( packed( JsonValue( JsonValue::Object{} ) ) == bytes( { 0x80 } ) );
    CHECK( packed( JsonValue( JsonValue::Array( 16, JsonValue( nullptr ) ) ) ).substr( 0, 3 ) ==
           bytes( { 0xDC, 0x00, 0x10 } ) );

    // Read back as written, every type and the edges of each width.
    for( std::int64_t v :
         { std::int64_t{ 0 }, std::int64_t{ 128 }, std::int64_t{ 65535 }, std::int64_t{ 65536 },
           std::int64_t{ -129 }, std::int64_t{ -32769 }, std::numeric_limits<std::int64_t>::min(),
           std::numeric_limits<std::int64_t>::max() } ) {
        CHECK( round_trips( JsonValue( v ) ) );
    }
    CHECK( round_trips( JsonValue( std::numeric_limits<std::uint64_t>::max() ) ) );
    CHECK(
        sq::data::read_msgpack( packed( JsonValue( std::numeric_limits<std::uint64_t>::max() ) ) )
            ->value.unsigned_integer_if() != nullptr );
    CHECK( round_trips( JsonValue( -0.25 ) ) );
    CHECK( round_trips( JsonValue( std::string( 70000, 'y' ) ) ) );

    // nvim's redraw notification: [2, "redraw", [["grid_line", [grid, row, col, cells]]]].
    const auto redraw = sq::data::parse_json(
        R"([2, "redraw", [["grid_line", [1, 0, 4, [["h", 7], ["i"], [" ", 0, 3]]]], ["flush"]]])" );
    CHECK( redraw.has_value() );
    CHECK( round_trips( *redraw ) );
    const auto map =
        sq::data::parse_json( R"({"foreground": 16777215, "bold": true, "name": "Normal"})" );
    CHECK( round_trips( *map ) );

    // Cut short: Truncated, wherever it is cut; whole: all of it used.
    const std::string whole = packed( *redraw );
    for( std::size_t n = 0; n < whole.size(); ++n ) {
        const auto part = sq::data::read_msgpack( std::string_view( whole ).substr( 0, n ) );
        CHECK( !part.has_value() && part.error().code == JsonErrorCode::Truncated );
    }
    // Two back to back, as a pipe brings them: one, then the other.
    const std::string two =
        packed( JsonValue( "first" ) ) + packed( JsonValue( std::int64_t{ 2 } ) );
    const auto first = sq::data::read_msgpack( two );
    CHECK( first.has_value() && *first->value.string_if() == "first" && first->used == 6 );
    const auto second = sq::data::read_msgpack( std::string_view( two ).substr( first->used ) );
    CHECK( second.has_value() && *second->value.signed_integer_if() == 2 && second->used == 1 );

    // nvim's handles are ext with an integer inside: read as that integer.
    const auto window =
        sq::data::read_msgpack( bytes( { 0xD4, 0x01, 0x05 } ) ); // fixext 1, Window 5
    CHECK( window.has_value() && *window->value.signed_integer_if() == 5 && window->used == 3 );
    const auto big_handle =
        sq::data::read_msgpack( bytes( { 0xC7, 0x03, 0x00, 0xCD, 0x03, 0xE8 } ) );
    CHECK( big_handle.has_value() && *big_handle->value.signed_integer_if() == 1000 );
    // Any other ext: its type and bytes.
    const auto other = sq::data::read_msgpack( bytes( { 0xC7, 0x02, 0x09, 'h', 'i' } ) );
    CHECK( other.has_value() && *other->value.find( "ext" )->signed_integer_if() == 9 &&
           *other->value.find( "data" )->string_if() == "hi" );
    // bin: its bytes as a String. A map's integer key: its text.
    const auto bin = sq::data::read_msgpack( bytes( { 0xC4, 0x02, 0x00, 0xFF } ) );
    CHECK( bin.has_value() && *bin->value.string_if() == bytes( { 0x00, 0xFF } ) );
    const auto keyed = sq::data::read_msgpack( bytes( { 0x81, 0x07, 0xA1, 'x' } ) );
    CHECK( keyed.has_value() && *keyed->value.find( "7" )->string_if() == "x" );
    // float32: a Real.
    const auto single = sq::data::read_msgpack( bytes( { 0xCA, 0x3F, 0xC0, 0x00, 0x00 } ) );
    CHECK( single.has_value() && *single->value.real_if() == 1.5 );

    // Refused: a byte that begins nothing; a key that is a map; a repeated key;
    // too deep; a count far past the bytes is only cut short; too large.
    CHECK( sq::data::read_msgpack( bytes( { 0xC1 } ) ).error().code == JsonErrorCode::Syntax );
    CHECK( sq::data::read_msgpack( bytes( { 0x81, 0x80, 0xC0 } ) ).error().code ==
           JsonErrorCode::InvalidValue );
    CHECK( sq::data::read_msgpack( bytes( { 0x82, 0xA1, 'a', 0x01, 0xA1, 'a', 0x02 } ) )
               .error()
               .code == JsonErrorCode::DuplicateKey );
    sq::data::JsonParseOptions shallow;
    shallow.maximum_depth = 2;
    CHECK( sq::data::read_msgpack( bytes( { 0x91, 0x91, 0x91, 0x01 } ), shallow ).error().code ==
           JsonErrorCode::NestingTooDeep );
    CHECK( sq::data::read_msgpack( bytes( { 0x91, 0x91, 0x01 } ), shallow ).has_value() );
    CHECK( sq::data::read_msgpack( bytes( { 0xDD, 0xFF, 0xFF, 0xFF, 0xFF } ) ).error().code ==
           JsonErrorCode::Truncated );
    sq::data::JsonParseOptions small;
    small.maximum_bytes = 4;
    CHECK( sq::data::read_msgpack( packed( JsonValue( "too long" ) ), small ).error().code ==
           JsonErrorCode::InputTooLarge );

    // Where it went wrong: the byte, in 12 bytes that own nothing.
    static_assert( sizeof( sq::data::JsonError ) == 12 );
    const auto bad = sq::data::read_msgpack( bytes( { 0x92, 0x01, 0xC1 } ) );
    CHECK( !bad.has_value() && bad.error().code == JsonErrorCode::Syntax && bad.error().at == 2 );
    CHECK( std::string_view{ bad.error().what() } == "not valid JSON" );

    std::puts( "msgpack_test: ok" );
    return 0;
}
