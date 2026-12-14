// The asset manager: loading once and caching, every failure it reports in
// sq.errors' shape, dependencies recorded and dropped, and its limits.

#include <stdio.h>

import sq.assets;
import sq.files;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "asset_manager_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );     \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using sq::assets::AssetErrorCode;
using sq::assets::AssetLoadContext;
using sq::assets::AssetLoadResult;
using sq::assets::AssetManager;
using sq::assets::AssetManagerOptions;
using sq::files::EmbeddedFile;
using sq::files::EmbeddedFileSystem;

constexpr unsigned char hello[] = { 'h', 'e', 'l', 'l', 'o' };
constexpr unsigned char note[] = { 'a', '.', 't', 'x', 't' };

// clang-format off
constexpr std::array<EmbeddedFile, 2> table = { {
    { "a.txt", hello },
    { "skin.txt", note }, // names the text it depends on
} };
// clang-format on

struct Text
{
        std::string value;
};

struct Skin
{
        sq::assets::AssetHandle<Text> text;
};

int g_text_loads = 0;

AssetLoadResult<Text> load_text( AssetLoadContext &context, std::string_view path )
{
    ++g_text_loads;
    sq::assets::AssetReadResult bytes = context.read_bytes( path );
    if( !bytes.has_value() ) {
        return std::unexpected( bytes.error() );
    }
    std::string value( bytes->size(), '\0' );
    std::memcpy( value.data(), bytes->data(), bytes->size() );
    return std::make_shared<const Text>( Text{ std::move( value ) } );
}

AssetLoadResult<Skin> load_skin( AssetLoadContext &context, std::string_view path )
{
    AssetLoadResult<Text> name = context.load<Text>( path );
    if( !name.has_value() ) {
        return std::unexpected( name.error() );
    }
    AssetLoadResult<Text> text = context.load<Text>( ( *name )->value );
    if( !text.has_value() ) {
        return std::unexpected( text.error() );
    }
    return std::make_shared<const Skin>( Skin{ std::move( *text ) } );
}

void the_shape()
{
    static_assert( sizeof( sq::assets::AssetError ) == 12 );
    const sq::assets::AssetError error{ .code = AssetErrorCode::CacheFull };
    CHECK( std::string_view{ error.what() } == "the cache is at its configured maximum" );
    CHECK( std::string_view{ sq::assets::AssetError{}.what() } == "no error" );
}

void registers()
{
    EmbeddedFileSystem files( table );
    AssetManager manager( files );
    CHECK( manager.register_loader<Text>( load_text ).has_value() );
    const sq::assets::AssetResult again = manager.register_loader<Text>( load_text );
    CHECK( !again.has_value() && again.error().code == AssetErrorCode::LoaderAlreadyRegistered );
    const sq::assets::AssetResult empty = manager.register_loader<Skin>( {} );
    CHECK( !empty.has_value() && empty.error().code == AssetErrorCode::InvalidArgument );
    CHECK( manager.load<Skin>( "skin.txt" ).error().code == AssetErrorCode::NoLoader );
}

void loads_once()
{
    EmbeddedFileSystem files( table );
    AssetManager manager( files );
    CHECK( manager.register_loader<Text>( load_text ).has_value() );
    g_text_loads = 0;
    const AssetLoadResult<Text> first = manager.load<Text>( "a.txt" );
    CHECK( first.has_value() && ( *first )->value == "hello" );
    const AssetLoadResult<Text> second = manager.load<Text>( "a.txt" );
    CHECK( second.has_value() && *second == *first && g_text_loads == 1 );
    const AssetLoadResult<Text> fresh = manager.reload<Text>( "a.txt" );
    CHECK( fresh.has_value() && *fresh != *first &&
           g_text_loads == 2 ); // the old handle still holds
    CHECK( ( *first )->value == "hello" );
    CHECK( manager.load<Text>( "" ).error().code == AssetErrorCode::InvalidArgument );
}

void source_failures()
{
    EmbeddedFileSystem files( table );
    AssetManager manager( files, AssetManagerOptions{ .maximum_asset_bytes = 4 } );
    CHECK( manager.register_loader<Text>( load_text ).has_value() );
    CHECK( manager.load<Text>( "none.txt" ).error().code == AssetErrorCode::SourceMissing );
    CHECK( manager.load<Text>( "a.txt" ).error().code == AssetErrorCode::SourceTooLarge );
    CHECK( !manager.contains<Text>( "a.txt" ) && manager.cached_count() == 0 );
}

void a_loader_with_nothing()
{
    EmbeddedFileSystem files( table );
    AssetManager manager( files );
    CHECK( manager
               .register_loader<Text>( []( AssetLoadContext &, std::string_view )
                                           -> AssetLoadResult<Text> { return nullptr; } )
               .has_value() );
    CHECK( manager.load<Text>( "a.txt" ).error().code == AssetErrorCode::LoaderFailed );
}

void dependencies()
{
    EmbeddedFileSystem files( table );
    AssetManager manager( files );
    CHECK( manager.register_loader<Text>( load_text ).has_value() );
    CHECK( manager.register_loader<Skin>( load_skin ).has_value() );
    const AssetLoadResult<Skin> skin = manager.load<Skin>( "skin.txt" );
    CHECK( skin.has_value() && ( *skin )->text->value == "hello" );
    CHECK( manager.contains<Text>( "a.txt" ) && manager.contains<Text>( "skin.txt" ) );
    CHECK( manager.cached_count() == 3 );
    CHECK( manager.unload<Skin>( "skin.txt" ).has_value() ); // drops what it pulled in
    CHECK( manager.cached_count() == 0 );
    CHECK( ( *skin )->text->value == "hello" ); // still held through the handle
    CHECK( manager.unload<Skin>( "skin.txt" ).error().code == AssetErrorCode::NotLoaded );
}

struct Chain
{
        int length = 0;
};

AssetLoadResult<Chain> load_chain( AssetLoadContext &context, std::string_view path )
{
    if( path == "loop" ) {
        return context.load<Chain>( "loop" ); // itself
    }
    if( path.size() >= 8 ) {
        return std::make_shared<const Chain>( Chain{ 1 } );
    }
    AssetLoadResult<Chain> next = context.load<Chain>( std::string{ path } + "x" );
    if( !next.has_value() ) {
        return std::unexpected( next.error() );
    }
    return std::make_shared<const Chain>( Chain{ ( *next )->length + 1 } );
}

void limits()
{
    EmbeddedFileSystem files( table );
    AssetManager manager(
        files, AssetManagerOptions{ .maximum_cached_assets = 4, .maximum_dependency_depth = 3 } );
    CHECK( manager.register_loader<Chain>( load_chain ).has_value() );
    CHECK( manager.load<Chain>( "loop" ).error().code == AssetErrorCode::DependencyCycle );
    CHECK( manager.load<Chain>( "x" ).error().code == AssetErrorCode::DependencyTooDeep );
    CHECK( ( *manager.load<Chain>( "xxxxxx" ) )->length == 3 );
    CHECK( manager.cached_count() == 3 );
    CHECK( manager.load<Chain>( "yyyyyyyy" ).has_value() ); // the fourth
    CHECK( manager.load<Chain>( "zzzzzzzz" ).error().code == AssetErrorCode::CacheFull );
    manager.clear();
    CHECK( manager.cached_count() == 0 && manager.load<Chain>( "zzzzzzzz" ).has_value() );
}

} // namespace

int main()
{
    the_shape();
    registers();
    loads_once();
    source_failures();
    a_loader_with_nothing();
    dependencies();
    limits();
    std::puts( "asset_manager_test: ok" );
    return 0;
}
