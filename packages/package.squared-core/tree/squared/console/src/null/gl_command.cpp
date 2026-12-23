// The Console's `gl` command where the app does not draw with OpenGL ES (the
// vulkan and null backends): it says so, so the template's Console build
// links and the command still answers. The gles backend's is in
// src/gles/gl_command.cpp; build/squared.lua takes one or the other.

module sq.console;

import std;

namespace sq::console
{

namespace
{

void gl( Console &console, const Args &, void * ) noexcept
{
    console.printf( Level::info, "gl: this build does not draw with OpenGL ES" );
}

} // namespace

Commands::AddResult add_gl_command( Console &console ) noexcept
{
    return console.add( "gl", "gl: the GL driver (none here: not a gles build)", gl );
}

} // namespace sq::console
