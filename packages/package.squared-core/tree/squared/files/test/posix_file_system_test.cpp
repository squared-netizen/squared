// PosixFileSystem against real directories under $TMPDIR: every operation,
// its failures, and how many allocations the everyday ones make.

#include <assert.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

import sq.errors;
import sq.files;

import std;

namespace
{
std::size_t allocations = 0;
} // namespace

void *operator new( std::size_t size )
{
    ++allocations;
    void *p = std::malloc( size == 0 ? 1 : size ); // NOLINT(cppcoreguidelines-no-malloc)
    if( p == nullptr ) {
        std::abort();
    }
    return p;
}
void operator delete( void *p ) noexcept
{
    std::free( p ); // NOLINT(cppcoreguidelines-no-malloc)
}
void operator delete( void *p, std::size_t /*size*/ ) noexcept
{
    std::free( p ); // NOLINT(cppcoreguidelines-no-malloc)
}

using namespace sq::files;

namespace
{

std::vector<std::byte> bytes_of( std::size_t count, unsigned char fill )
{
    return std::vector<std::byte>( count, static_cast<std::byte>( fill ) );
}

void remove_tree( const std::string &path )
{
    const std::string command = "rm -rf '" + path + "'";
    // The tree may be gone already; what rm says does not matter. (A cast to void
    // does not quiet g++'s -Wunused-result; a named value does.)
    [[maybe_unused]] const int status = std::system( command.c_str() );
}

} // namespace

int main()
{
    const char *tmpdir = std::getenv( "TMPDIR" );
    const std::string base =
        std::string{ tmpdir != nullptr ? tmpdir : "/tmp" } + "/sq_posix_fs_test";
    remove_tree( base );
    assert( ::mkdir( base.c_str(), 0755 ) == 0 );
    assert( ::mkdir( ( base + "/internal" ).c_str(), 0755 ) == 0 );
    assert( ::mkdir( ( base + "/internal/SQ-INF" ).c_str(), 0755 ) == 0 );
    assert( ::mkdir( ( base + "/internal/skins" ).c_str(), 0755 ) == 0 );
    assert( ::mkdir( ( base + "/local" ).c_str(), 0755 ) == 0 );

    PosixFileSystem fs{ PosixFileSystemRoots{
        .internal_root = base + "/internal", .local_root = base + "/local", .external_root = {} } };
    const auto local = FileType::Local;
    const auto kilo = bytes_of( 1000, 0x5A );
    const auto tail = bytes_of( 24, 0xA5 );
    std::vector<std::string> names;

    // --- refusals, before anything touches the disk -------------------------
    assert( fs.write( FileType::Internal, "x", kilo, false ).error().code ==
            FileErrorCode::ReadOnly );
    assert( fs.make_directories( FileType::Internal, "d" ).error().code ==
            FileErrorCode::ReadOnly );
    assert( fs.remove( FileType::Internal, "skins" ).error().code == FileErrorCode::ReadOnly );
    assert( fs.write( local, "../x", kilo, false ).error().code == FileErrorCode::NotSupported );
    assert( fs.write( local, "a/../x", kilo, false ).error().code == FileErrorCode::NotSupported );
    assert( fs.write( local, "/x", kilo, false ).error().code == FileErrorCode::NotSupported );
    assert( fs.write( FileType::External, "x", kilo, false ).error().code ==
            FileErrorCode::NotSupported );
    assert( !fs.exists( local, "../local" ) );
    assert( fs.resolve_platform_path( local, "a/.." ).empty() );
    assert( fs.resolve_platform_path( local, "..b" ) == base + "/local/..b" ); // a name, not ..
    assert( fs.resolve_platform_path( local, "" ) == base + "/local" );
    assert( fs.resolve_platform_path( local, "x/y" ) == base + "/local/x/y" );
    assert( fs.resolve_platform_path( FileType::Absolute, "/abs" ) == "/abs" );

    // --- directories, writing, reading ----------------------------------------
    assert( fs.make_directories( local, "a/b/c" ).has_value() );
    assert( fs.make_directories( local, "a/b/c" ).has_value() ); // already there: fine
    assert( fs.is_directory( local, "a/b/c" ) );
    assert( fs.write( local, "a/b/c/f.bin", kilo, false ).has_value() );
    assert( fs.write( local, "a/b/c/f.bin", tail, true ).has_value() );
    assert( fs.length( local, "a/b/c/f.bin" ) == 1024 );
    assert( fs.exists( local, "a/b/c/f.bin" ) && !fs.is_directory( local, "a/b/c/f.bin" ) );
    {
        const auto read = fs.read( local, "a/b/c/f.bin" );
        assert( read.has_value() && read->size() == 1024 );
        assert( read->front() == kilo.front() && read->back() == tail.back() );
    }
    assert( fs.write( local, "a/b/c/f.bin", tail, false ).has_value() ); // replaces
    assert( fs.length( local, "a/b/c/f.bin" ) == 24 );
    assert( fs.write( local, "empty", {}, false ).has_value() );
    assert( fs.exists( local, "empty" ) && fs.length( local, "empty" ) == 0 );
    assert( fs.read( local, "empty" ).has_value() && fs.read( local, "empty" )->empty() );

    // --- mapped in place (12.3d) -------------------------------------------------
    {
        MapResult mapped = fs.map( local, "a/b/c/f.bin" );
        assert( mapped.has_value() && mapped->valid() && mapped->in_place() );
        assert( mapped->bytes().size() == 24 && mapped->bytes().front() == tail.front() );
        MapResult none = fs.map( local, "empty" );
        assert( none.has_value() && none->valid() && none->bytes().empty() );
        assert( fs.map( local, "missing" ).error().code == FileErrorCode::NotFound );
        assert( fs.map( local, "a/b" ).error().code == FileErrorCode::IsADirectory );
        assert( fs.map( local, "../x" ).error().code == FileErrorCode::NotSupported );
        assert( fs.local( "a/b/c/f.bin" ).map()->bytes().size() == 24 );
    }

    // --- cut short while mapped: zeros, not a crash -----------------------------
    {
        const auto page = static_cast<std::size_t>( ::sysconf( _SC_PAGESIZE ) );
        const std::vector<std::byte> pages( 3 * page, std::byte{ 'x' } );
        assert( fs.write( local, "cut.bin", pages, false ).has_value() );
        MapResult mapped = fs.map( local, "cut.bin" );
        assert( mapped.has_value() && mapped->in_place() && !mapped->cut_short() );
        assert( ::truncate( ( base + "/local/cut.bin" ).c_str(), static_cast<off_t>( page ) ) ==
                0 );
        std::size_t kept = 0;
        for( const std::byte b : mapped->bytes() ) {
            kept += static_cast<std::size_t>( b == std::byte{ 'x' } );
        }
        assert( kept == page && mapped->cut_short() );
        // Mapped again: the file as it is now, nothing cut.
        MapResult again = fs.map( local, "cut.bin" );
        assert( again.has_value() && again->bytes().size() == page && !again->cut_short() );

        // Every guard taken: the next is read into memory, which cannot be cut short.
        std::vector<MapResult> held;
        held.reserve( sq::errors::MapGuard::most );
        while( held.size() + 2 < sq::errors::MapGuard::most ) {
            held.push_back( fs.map( local, "cut.bin" ) );
            assert( held.back()->in_place() );
        }
        MapResult copied = fs.map( local, "cut.bin" );
        assert( copied.has_value() && !copied->in_place() && copied->bytes().size() == page );
        assert( copied->bytes().front() == std::byte{ 'x' } );
        assert( fs.remove( local, "cut.bin" ).has_value() );
    }

    // --- failures ---------------------------------------------------------------
    assert( fs.read( local, "missing" ).error().code == FileErrorCode::NotFound );
    assert( fs.read( local, "a" ).error().code == FileErrorCode::IsADirectory );
    assert( fs.length( local, "a" ) == 0 && fs.length( local, "missing" ) == 0 );
    assert( !fs.exists( local, "missing" ) );
    assert( fs.list( local, "missing", names ).error().code == FileErrorCode::NotFound );
    assert( fs.list( local, "a/b/c/f.bin", names ).error().code == FileErrorCode::NotADirectory );
    assert( fs.make_directories( local, "a/b/c/f.bin" ).error().code ==
            FileErrorCode::NotADirectory );
    assert( fs.make_directories( local, "a/b/c/f.bin/d" ).error().code ==
            FileErrorCode::NotADirectory );
    assert( fs.write( local, "nodir/f", kilo, false ).error().code == FileErrorCode::NotFound );
    assert( fs.write( local, "a", kilo, false ).error().code == FileErrorCode::IsADirectory );
    assert( fs.remove( local, "a/b" ).error().code == FileErrorCode::IoFailure ); // not empty
    assert( fs.remove( local, "missing" ).error().code == FileErrorCode::NotFound );

    // --- writing atomically: the old file or the new, and nothing left beside it --
    assert( fs.write_atomically( FileType::Internal, "x", kilo ).error().code ==
            FileErrorCode::ReadOnly );
    assert( fs.write_atomically( local, "../x", kilo ).error().code ==
            FileErrorCode::NotSupported );
    assert( fs.write_atomically( local, "nodir/f", kilo ).error().code == FileErrorCode::NotFound );
    assert( !fs.exists( local, "nodir" ) );
    assert( fs.write_atomically( local, "a/saved", kilo ).has_value() );
    assert( fs.length( local, "a/saved" ) == 1000 && !fs.exists( local, "a/saved.new" ) );
    assert( fs.write_atomically( local, "a/saved", tail ).has_value() ); // replaces it whole
    {
        const auto read = fs.read( local, "a/saved" );
        assert( read.has_value() && read->size() == 24 && read->front() == tail.front() );
    }
    assert( !fs.exists( local, "a/saved.new" ) );
    // A directory in the way: refused, the temporary removed, nothing replaced.
    assert( fs.write_atomically( local, "a/b", tail ).error().code == FileErrorCode::IsADirectory );
    assert( fs.is_directory( local, "a/b" ) && !fs.exists( local, "a/b.new" ) );
    // Through the absolute path the platform gives: what the model's thread uses.
    {
        PosixFileSystem none{ PosixFileSystemRoots{} };
        const std::string where = fs.resolve_platform_path( local, "a/saved" );
        assert( none.write_atomically( FileType::Absolute, where, kilo ).has_value() );
        assert( fs.length( local, "a/saved" ) == 1000 );
        assert( none.resolve_platform_path( local, "a/saved" ).empty() ); // no root
    }
    assert( fs.remove( local, "a/saved" ).has_value() );

    // --- listing ------------------------------------------------------------------
    assert( fs.list( local, "a/b/c", names ).has_value() && names.size() == 1 &&
            names[0] == "f.bin" );
    assert( fs.list( local, "", names ).has_value() );
    std::sort( names.begin(), names.end() );
    assert( ( names == std::vector<std::string>{ "a", "empty" } ) );
    // SQ-INF is hidden at Internal's root, as on a device, and only there.
    assert( fs.list( FileType::Internal, "", names ).has_value() );
    assert( names.size() == 1 && names[0] == "skins" );
    assert( fs.is_directory( FileType::Internal, "SQ-INF" ) );

    // --- removing -----------------------------------------------------------------
    assert( fs.remove( local, "a/b/c/f.bin" ).has_value() && !fs.exists( local, "a/b/c/f.bin" ) );
    assert( fs.remove( local, "a/b/c" ).has_value() &&
            !fs.exists( local, "a/b/c" ) ); // empty directory

    // --- one allocation per call: the resolved path, and read's buffer ----------
    {
        const auto data = bytes_of( 4096, 0x42 );
        names.reserve( 8 );
        static_cast<void>( fs.make_directories( local, "bench" ) );
        const std::size_t before = allocations;
        assert( fs.write( local, "bench/save.bin", data, false ).has_value() );
        assert( fs.exists( local, "bench/save.bin" ) );
        assert( fs.length( local, "bench/save.bin" ) == data.size() );
        assert( fs.read( local, "bench/save.bin" )->size() == data.size() );
        assert( fs.list( local, "bench", names ).has_value() && names.size() == 1 );
        assert( fs.remove( local, "bench/save.bin" ).has_value() );
        std::printf( "posix file system: 6 calls, %zu allocations\n", allocations - before );
        assert( allocations - before == 7 ); // six paths and one read buffer
    }

    remove_tree( base );
    std::printf( "posix file system: all assertions passed  sizeof(PosixFileSystem)=%zu\n",
                 sizeof( PosixFileSystem ) );
    return 0;
}
