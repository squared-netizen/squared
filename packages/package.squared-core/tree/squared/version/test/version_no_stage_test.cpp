// sq.version, in an app whose manifest names no "stage" (sqterm's): the line
// says the version and no "?".

#include <assert.h>
#include <stdio.h>

import sq.version;

import std;

int main()
{
    assert( sq::version::stamp().stage == "?" );
    std::array<char, 160> buffer{};
    const std::string_view line = sq::version::line( 0, buffer );
    assert( line.starts_with( "version: demo 1.4.2, debug, commit 3f2a1c9, build " ) );
    std::printf( "version_no_stage_test: %.*s\n", static_cast<int>( line.size() ), line.data() );
    return 0;
}
