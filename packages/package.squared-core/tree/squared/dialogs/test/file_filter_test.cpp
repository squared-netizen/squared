// What a search line says of files (sq::file_filter): endings, folders or
// files, sizes and days, taken out of the line; what is quoted, or no
// filter, left in it for the words and the pattern.

#include <stdio.h>
#include <stdlib.h>

import sq.dialogs;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "file_filter_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );       \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

namespace fs = std::filesystem;
using Clock = std::chrono::system_clock;

/// Local time, as the filters read days.
Clock::time_point at( int month, int day, int hour )
{
    std::tm when{};
    when.tm_year = 126;
    when.tm_mon = month - 1;
    when.tm_mday = day;
    when.tm_hour = hour;
    when.tm_isdst = -1;
    return Clock::from_time_t( std::mktime( &when ) );
}

void write( const fs::path &file, std::size_t bytes, Clock::time_point changed )
{
    std::ofstream( file ) << std::string( bytes, 'x' );
    std::error_code error;
    fs::last_write_time( file,
                         std::chrono::time_point_cast<fs::file_time_type::duration>(
                             std::chrono::file_clock::from_sys( changed ) ),
                         error );
    CHECK( !error );
}

} // namespace

// directory_entry's error_code form throws nothing; clang-tidy follows the
// throw behind it that the other form has.
int main() // NOLINT(bugprone-exception-escape)
{
    const Clock::time_point now = at( 12, 29, 10 );
    const char *tmp = std::getenv( "TMPDIR" );
    const fs::path dir = fs::path( tmp != nullptr ? tmp : "/tmp" ) /
                         ( "sq-file-filter-test-" + std::to_string( std::random_device{}() ) );
    fs::create_directories( dir / "maps" );
    write( dir / "small.CPP", 10, at( 12, 29, 1 ) );
    write( dir / "k.hpp", 1024, at( 12, 28, 23 ) );
    write( dir / "big.sq", 5000, at( 12, 1, 12 ) );
    write( dir / "old", 0, at( 3, 1, 12 ) );
    std::error_code error;
    fs::last_write_time( dir / "maps", fs::last_write_time( dir / "small.CPP", error ), error );
    CHECK( !error );

    // The names a line's filters let through, in order.
    const auto found = [&dir, now]( std::string_view line ) {
        const sq::FileFilter filter = sq::file_filter( line, now ).first;
        std::string out;
        for( const char *name : { "small.CPP", "k.hpp", "big.sq", "old", "maps" } ) {
            std::error_code none;
            if( filter.matches( fs::directory_entry( dir / name, none ) ) ) {
                out += ( out.empty() ? "" : " " ) + std::string( name );
            }
        }
        return out;
    };
    CHECK( found( "" ) == "small.CPP k.hpp big.sq old maps" );
    CHECK( found( "ext:cpp,.HPP" ) == "small.CPP k.hpp" );
    CHECK( found( "type:folder" ) == "maps" && found( "type:file ext:sq" ) == "big.sq" );
    CHECK( found( "type:folder ext:sq" ).empty() );
    CHECK( found( "size:1k" ) == "k.hpp big.sq" && found( "size:>1K" ) == "big.sq" );
    CHECK( found( "size:<1kb" ) == "small.CPP old" &&
           found( "size:>5 size:<2k" ) == "small.CPP k.hpp" );
    CHECK( found( "changed:today" ) == "small.CPP maps" );
    CHECK( found( "changed:yesterday" ) == "k.hpp" && found( "changed:2026-12-28" ) == "k.hpp" );
    CHECK( found( "changed:12h" ) == "small.CPP k.hpp maps" );
    CHECK( found( "changed:>2w" ) == "big.sq old" && found( "changed:1y" ).ends_with( "maps" ) );
    CHECK( found( "changed:<2026-12-01" ) == "old" );
    CHECK( found( "changed:>2026-12-01 type:file" ) == "small.CPP k.hpp" );

    // What is left of the line; quoted, or with another name, it stays.
    CHECK( sq::file_filter( "tab ext:cpp  wid", now ).second == "tab  wid" );
    CHECK( sq::file_filter( "match '\"ext:\" %a+' size:1", now ).second == "match '\"ext:\" %a+'" );
    CHECK( sq::file_filter( "a:b ext", now ).second == "a:b ext" );
    CHECK( sq::file_filter( "don't ext:cpp", now ).second == "don't ext:cpp" ); // a quote open
    CHECK( sq::file_filter( "a:b", now ).first.empty() );

    // One that is none: said, and nothing found.
    for( const char *bad : { "size:", "size:12q", "size:>", "changed:soon", "changed:2026-02-31",
                             "changed:7", "ext:", "ext:,.", "type:link" } ) {
        const sq::FileFilter filter = sq::file_filter( bad, now ).first;
        CHECK( !filter.problem.empty() && !filter.empty() );
        CHECK( !filter.matches( fs::directory_entry( dir / "k.hpp", error ) ) );
    }

    fs::remove_all( dir );
    std::puts( "file_filter_test: ok" );
    return 0;
}
