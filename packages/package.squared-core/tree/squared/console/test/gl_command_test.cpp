// The gl command against a fake driver (test/gl_stub.cpp): four lines, an
// unknown string as ?. Built with the gles backend, like the command.

#include "gl_stub.hpp"

#include <assert.h>
#include <stdio.h>

import sq.console;

import std;

using namespace sq::console;

int main()
{
    auto console = std::make_unique<Console>();
    glstub::reset();

    // The gl command: four lines, an unknown string as ?.
    assert( add_gl_command( *console ) == Commands::AddResult::added );
    console->run( "gl" );
    auto line = console->lines().last( 4 );
    assert( std::string( ( *line ).text ) == "gl: OpenGL ES 3.0 stub; stub renderer; squared" );
    ++line;
    assert( std::string( ( *line ).text ) == "glsl: ?" );
    ++line;
    assert( std::string( ( *line ).text ) ==
            "limits: texture 4096, renderbuffer 16, viewport 4096x2048, vertex attributes 16, "
            "texture units 16 (16 in all)" );
    ++line;
    assert( std::string( ( *line ).text ) == "extensions: 42" );
    assert( glstub::state.strings_asked == 4 );

    std::printf( "gl command: all assertions passed\n" );
    return 0;
}
