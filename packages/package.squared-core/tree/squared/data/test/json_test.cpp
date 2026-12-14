// JSON read and written through sq.errors' shape: a value or the error, the
// byte where reading stopped, and its line and column worked out when shown.

#include <stdio.h>

import sq.data;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "json_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );              \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using sq::data::JsonErrorCode;
using sq::data::JsonValue;

void reads()
{
    const sq::data::JsonParseResult read = sq::data::parse_json( R"({"a": [1, 2.5, "x"]})" );
    CHECK( read.has_value() && read->find( "a" )->array_if()->size() == 3 );
}

void says_where()
{
    const std::string_view text = "[1,\n 2,\n x]";
    const sq::data::JsonParseResult read = sq::data::parse_json( text );
    CHECK( !read.has_value() && read.error().code == JsonErrorCode::UnexpectedCharacter );
    CHECK( sq::data::is_syntax( read.error().code ) );
    CHECK( read.error().at == 9 && read.error().system != 0 );
    const sq::data::JsonPlace place = sq::data::json_place( text, read.error().at );
    CHECK( place.line == 3 && place.column == 2 );
    CHECK( std::string_view{ read.error().what() } == "a character no JSON value allows here" );
}

void tells_what()
{
    struct Case
    {
            std::string_view text;
            JsonErrorCode code;
            std::uint32_t at;
    };
    const Case cases[] = {
        { "", JsonErrorCode::EmptyInput, 0 },
        { "  ", JsonErrorCode::EmptyInput, 0 },
        { "[1] 2", JsonErrorCode::TrailingContent, 4 },
        { "[1,", JsonErrorCode::UnexpectedEnd, 3 },
        { "[1 2]", JsonErrorCode::UnexpectedCharacter, 3 },
        { R"({"a": 1,})", JsonErrorCode::TrailingComma, 7 },
        { "01", JsonErrorCode::InvalidNumber, 0 },
        { "1e400", JsonErrorCode::InvalidNumber, 0 },
        { R"("\q")", JsonErrorCode::InvalidString, 1 },
        { "[fals]", JsonErrorCode::InvalidLiteral, 1 },
    };
    for( const Case &one : cases ) {
        const sq::data::JsonParseResult read = sq::data::parse_json( one.text );
        CHECK( !read.has_value() && read.error().code == one.code && read.error().at == one.at );
        CHECK( sq::data::is_syntax( read.error().code ) && read.error().system != 0 );
    }
    CHECK( !sq::data::is_syntax( JsonErrorCode::DuplicateKey ) );
    CHECK( !sq::data::is_syntax( JsonErrorCode::None ) );
    CHECK( sq::data::is_syntax( JsonErrorCode::Syntax ) );
}

void refuses()
{
    CHECK( sq::data::parse_json( R"({"a": 1, "a": 2})" ).error().code ==
           JsonErrorCode::DuplicateKey );
    sq::data::JsonParseOptions options;
    options.reject_duplicate_keys = false;
    const sq::data::JsonParseResult last = sq::data::parse_json( R"({"a": 1, "a": 2})", options );
    CHECK( last.has_value() &&
           *sq::data::write_json( *last->find( "a" ) ) == "2" ); // the last wins
    options.maximum_bytes = 4;
    CHECK( sq::data::parse_json( "[1, 2]", options ).error().code == JsonErrorCode::InputTooLarge );
    sq::data::JsonParseOptions shallow;
    shallow.maximum_depth = 2;
    CHECK( sq::data::parse_json( "[[[1]]]", shallow ).error().code ==
           JsonErrorCode::NestingTooDeep );
}

void writes()
{
    JsonValue::Object object;
    object.insert_or_assign( "b", JsonValue( std::int64_t{ 1 } ) );
    object.insert_or_assign( "a", JsonValue( "x" ) );
    const sq::data::JsonWriteResult text = sq::data::write_json( JsonValue( object ) );
    CHECK( text.has_value() && *text == R"({"a":"x","b":1})" );
    sq::data::JsonWriteOptions canonical;
    canonical.canonical = true;
    CHECK( *sq::data::write_json( JsonValue( object ), canonical ) == R"({"a":"x","b":1})" );
    const JsonValue infinite( std::numeric_limits<double>::infinity() );
    CHECK( sq::data::write_json( infinite ).error().code == JsonErrorCode::NonFiniteNumber );
    CHECK( sq::data::write_json( infinite, canonical ).error().code ==
           JsonErrorCode::NonFiniteNumber );
}

} // namespace

int main()
{
    reads();
    says_where();
    tells_what();
    refuses();
    writes();
    std::puts( "json_test: ok" );
    return 0;
}
