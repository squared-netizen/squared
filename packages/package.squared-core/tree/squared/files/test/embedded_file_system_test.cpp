// The embedded backend: files compiled into the program, read through the
// FileSystem interface and a handle, as the Stage reads its default skin.

#include <stdio.h>

import sq.files;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "embedded_file_system_test.cpp:%d: %s\n", __LINE__,              \
                          #__VA_ARGS__ );                                                          \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using sq::files::EmbeddedFile;
using sq::files::EmbeddedFileSystem;
using sq::files::FileErrorCode;
using sq::files::FileType;

constexpr unsigned char hello[] = { 'h', 'e', 'l', 'l', 'o' };
constexpr unsigned char zeros[] = { 0, 1, 0 };

// A file directly at the root, two in a directory, one a level deeper, an empty one.
// clang-format off
constexpr std::array<EmbeddedFile, 5> table = { {
    { "top.txt", hello },
    { "skins/a.json", hello },
    { "skins/b.bin", zeros },
    { "skins/deep/c.txt", hello },
    { "skins/empty", {} },
} };
// clang-format on

void looks_up()
{
    const EmbeddedFileSystem files( table );
    CHECK( files.files().size() == 5 );
    CHECK( files.exists( FileType::Internal, "top.txt" ) );
    CHECK( files.exists( FileType::Internal, "skins" ) );
    CHECK( files.exists( FileType::Internal, "skins/deep" ) );
    CHECK( !files.exists( FileType::Internal, "skin" ) ); // a prefix, not a directory
    CHECK( !files.exists( FileType::Internal, "skins/" ) );
    CHECK( !files.exists( FileType::Local, "top.txt" ) ); // Internal only
    CHECK( files.is_directory( FileType::Internal, "skins" ) );
    CHECK( files.is_directory( FileType::Internal, "" ) ); // the root
    CHECK( !files.is_directory( FileType::Internal, "top.txt" ) );
    CHECK( files.length( FileType::Internal, "skins/b.bin" ) == 3 );
    CHECK( files.length( FileType::Internal, "skins" ) == 0 );
    CHECK( files.length( FileType::Internal, "nothing" ) == 0 );
    CHECK( files.exists( FileType::Internal, "skins/empty" ) );
}

void reads()
{
    const EmbeddedFileSystem files( table );
    const sq::files::FileReadResult bytes = files.read( FileType::Internal, "skins/b.bin" );
    CHECK( bytes.has_value() && bytes->size() == 3 );
    CHECK( ( *bytes )[0] == std::byte{ 0 } && ( *bytes )[1] == std::byte{ 1 } );
    CHECK( files.read( FileType::Internal, "skins/empty" )->empty() );
    CHECK( files.read( FileType::Internal, "nothing" ).error().code == FileErrorCode::NotFound );
    CHECK( files.read( FileType::Internal, "skins" ).error().code == FileErrorCode::IsADirectory );
    CHECK( files.read( FileType::Local, "top.txt" ).error().code == FileErrorCode::NotSupported );
}

void lists()
{
    const EmbeddedFileSystem files( table );
    std::vector<std::string> names;
    CHECK( files.list( FileType::Internal, "skins", names ).has_value() );
    CHECK( names == std::vector<std::string>{ "a.json", "b.bin", "deep", "empty" } );
    CHECK( files.list( FileType::Internal, "", names ).has_value() );
    CHECK( names == std::vector<std::string>{ "skins", "top.txt" } ); // each once, sorted
    const FileErrorCode file = files.list( FileType::Internal, "top.txt", names ).error().code;
    CHECK( file == FileErrorCode::NotADirectory );
    CHECK( files.list( FileType::Internal, "none", names ).error().code ==
           FileErrorCode::NotFound );
    CHECK( names.empty() );
}

void refuses_writing()
{
    EmbeddedFileSystem files( table );
    const std::array<std::byte, 1> one{};
    CHECK( files.write( FileType::Internal, "x", one, false ).error().code ==
           FileErrorCode::ReadOnly );
    CHECK( files.make_directories( FileType::Internal, "d" ).error().code ==
           FileErrorCode::ReadOnly );
    CHECK( files.remove( FileType::Internal, "top.txt" ).error().code == FileErrorCode::ReadOnly );
    CHECK( files.write_atomically( FileType::Internal, "top.txt", one ).error().code ==
           FileErrorCode::ReadOnly );
    CHECK( files.exists( FileType::Internal, "top.txt" ) );
    CHECK( files.resolve_platform_path( FileType::Internal, "top.txt" ).empty() );
}

void through_a_handle()
{
    EmbeddedFileSystem files( table );
    const sq::files::FileTextResult text = files.internal( "skins/a.json" ).read_string();
    CHECK( text.has_value() && *text == "hello" );
    CHECK( files.internal( "skins/deep" ).exists() );
    CHECK( !files.local( "top.txt" ).exists() );
}

} // namespace

// Mapped: the table's own bytes, nothing copied (12.3d).
void maps()
{
    const EmbeddedFileSystem files( table );
    const sq::files::MapResult top = files.map( FileType::Internal, "top.txt" );
    CHECK( top.has_value() && top->in_place() );
    CHECK( top->bytes().data() == reinterpret_cast<const std::byte *>( hello ) );
    CHECK( top->bytes().size() == 5 );
    CHECK( files.map( FileType::Internal, "skins/empty" )->bytes().empty() );
    CHECK( files.map( FileType::Internal, "skins" ).error().code == FileErrorCode::IsADirectory );
    CHECK( files.map( FileType::Internal, "nope" ).error().code == FileErrorCode::NotFound );
    CHECK( files.map( FileType::Local, "top.txt" ).error().code == FileErrorCode::NotSupported );
}

int main()
{
    looks_up();
    maps();
    reads();
    lists();
    refuses_writing();
    through_a_handle();
    std::printf( "embedded_file_system_test: ok\n" );
    return 0;
}
