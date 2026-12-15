// key_keys and text_keys: named keys with each modifier, typed text with
// `<` escaped, one character held with Ctrl, Alt or Meta, and text that
// stays text with them.

#include <stdio.h>

import std;
import sq.keys;
import sq.nvim;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "nvim_keys_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );         \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using sq::app::Key;
using sq::app::KeyModifiers;
using sq::nvim::key_keys;
using sq::nvim::text_keys;

KeyModifiers mods( bool shift, bool control, bool alt, bool meta = false )
{
    KeyModifiers m;
    m.shift = shift;
    m.control = control;
    m.alt = alt;
    m.meta = meta;
    return m;
}

void named()
{
    CHECK( key_keys( Key::escape, {} ) == "<Esc>" );
    CHECK( key_keys( Key::enter, {} ) == "<CR>" );
    CHECK( key_keys( Key::backspace, {} ) == "<BS>" );
    CHECK( key_keys( Key::delete_key, {} ) == "<Del>" );
    CHECK( key_keys( Key::space, {} ) == "<Space>" );
    CHECK( key_keys( Key::page_down, {} ) == "<PageDown>" );
    CHECK( key_keys( Key::f12, {} ) == "<F12>" );
    CHECK( key_keys( Key::tab, mods( true, false, false ) ) == "<S-Tab>" );
    CHECK( key_keys( Key::left, mods( false, true, false ) ) == "<C-Left>" );
    CHECK( key_keys( Key::backspace, mods( false, false, true ) ) == "<M-BS>" );
    CHECK( key_keys( Key::up, mods( true, true, true, true ) ) == "<S-C-M-D-Up>" );
    CHECK( key_keys( Key::unknown, {} ).empty() );
}

void typed()
{
    CHECK( text_keys( "hello" ) == "hello" );
    CHECK( text_keys( "a<b" ) == "a<lt>b" );
    CHECK( text_keys( "<" ) == "<lt>" );
    CHECK( text_keys( "A", mods( true, false, false ) ) == "A" );
    CHECK( text_keys( "é" ) == "é" );
    CHECK( text_keys( "" ).empty() );
}

void held()
{
    CHECK( text_keys( "w", mods( false, true, false ) ) == "<C-w>" );
    CHECK( text_keys( "x", mods( false, false, true ) ) == "<M-x>" );
    CHECK( text_keys( "s", mods( false, false, false, true ) ) == "<D-s>" );
    CHECK( text_keys( "a", mods( false, true, true ) ) == "<C-M-a>" );
    CHECK( text_keys( "<", mods( false, true, false ) ) == "<C-lt>" );
    CHECK( text_keys( " ", mods( false, true, false ) ) == "<C-Space>" );
    CHECK( text_keys( "é", mods( false, true, false ) ) == "<C-é>" );
    CHECK( text_keys( "ab<", mods( false, true, false ) ) == "ab<lt>" );
    // Help links and the jump lists, by the key row's Ctrl.
    CHECK( text_keys( "]", mods( false, true, false ) ) == "<C-]>" );
    CHECK( text_keys( "t", mods( false, true, false ) ) == "<C-t>" );
    CHECK( text_keys( "o", mods( false, true, false ) ) == "<C-o>" );
    CHECK( text_keys( "i", mods( false, true, false ) ) == "<C-i>" );
}

} // namespace

int main()
{
    named();
    typed();
    held();
    std::puts( "nvim_keys_test: ok" );
    return 0;
}
