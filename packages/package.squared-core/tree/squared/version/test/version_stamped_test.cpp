// sq.version, in a program stamped as a template stamps an app: the source
// build/version.lua writes (build.lua writes this test's with fixed fields)
// read back field for field, and the two lines it makes.

#include <assert.h>
#include <stdio.h>

import sq.version;

import std;

int main()
{
    assert( sq::version::stamped() );
    const sq::version::Stamp s = sq::version::stamp();
    assert( s.app == "demo" );
    assert( s.app_version == "1.4.2" );
    assert( s.stage == "alpha" );
    assert( s.app_commit == "3f2a1c9d0e1f2a3b4c5d6e7f8091a2b3c4d5e6f7" );
    assert( s.squared_version == "1.67.0" );
    assert( s.squared_commit == "d6cb5e68252a2ee0278a52d54aecbc48ee58ac71" );
    assert( s.sqmake == "?" ); // the source's empty text reads as "?"
    assert( s.mode == "debug" );

    const std::string_view id = sq::version::build_id();
    assert( id.size() == 40 );

    std::array<char, 160> buffer{};
    const std::string_view first = sq::version::line( 0, buffer );
    std::array<char, 13> short_id{};
    std::snprintf( short_id.data(), short_id.size(), "%.*s", 12, id.data() );
    std::array<char, 160> expected{};
    std::snprintf( expected.data(), expected.size(),
                   "version: demo 1.4.2 alpha, debug, commit 3f2a1c9, build %s", short_id.data() );
    assert( first == std::string_view( expected.data() ) );
    std::array<char, 160> second{};
    assert( sq::version::line( 1, second ) == "version: squared 1.67.0, commit d6cb5e6; sqmake ?" );

    std::printf( "version_stamped_test: %.*s\n", static_cast<int>( first.size() ), first.data() );
    return 0;
}
