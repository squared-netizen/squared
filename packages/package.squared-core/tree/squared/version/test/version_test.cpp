// sq.version, in a program built without the stamp: it says so, every field
// is "?", and the build id (linked with -Wl,--build-id=sha1) is still read.

#include <assert.h>
#include <stdio.h>

import sq.version;

import std;

int main()
{
    assert( !sq::version::stamped() );
    const sq::version::Stamp s = sq::version::stamp();
    assert( s.app == "?" && s.app_version == "?" && s.stage == "?" && s.app_commit == "?" );
    assert( s.squared_version == "?" && s.squared_commit == "?" && s.sqmake == "?" &&
            s.mode == "?" );

    const std::string_view id = sq::version::build_id();
    assert( id.size() == 40 ); // sha1
    assert( id.find_first_not_of( "0123456789abcdef" ) == std::string_view::npos );
    assert( sq::version::build_id().data() == id.data() ); // read once, kept

    std::array<char, 160> buffer{};
    const std::string_view first = sq::version::line( 0, buffer );
    assert( first.starts_with( "version: not stamped" ) );
    assert( first.ends_with( id.substr( 0, 12 ) ) );
    std::array<char, 160> second_buffer{};
    assert( sq::version::line( 1, second_buffer ) == "version: squared ?, commit ?; sqmake ?" );
    assert( sq::version::line( 2, buffer ).empty() );
    assert( sq::version::line( 0, std::span<char>() ).empty() );

    // A short buffer cuts the line and keeps it terminated.
    std::array<char, 9> small{};
    assert( sq::version::line( 0, small ) == "version:" );

    std::printf( "version_test: %.*s\n", static_cast<int>( first.size() ), first.data() );
    return 0;
}
