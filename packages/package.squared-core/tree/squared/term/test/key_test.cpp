// What keys send (12.3d): every named key, plain and with each modifier, in
// both cursor-key modes, against the bytes xterm sends; text with Ctrl and
// Alt; what sends nothing.

#include <stdio.h>
#include <stdlib.h>

import sq.keys;
import sq.term;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "key_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );               \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using sq::app::Key;
using sq::app::KeyModifiers;
using sq::term::key_bytes;
using sq::term::key_text_bytes;
using sq::term::mouse_bytes;
using sq::term::MouseButton;
using sq::term::MouseChange;
using sq::term::MouseTracking;
using sq::term::TerminalModes;

constexpr TerminalModes normal{};
constexpr TerminalModes application{ .application_cursor_keys = true };
constexpr KeyModifiers none{};
constexpr KeyModifiers shift{ .shift = true };
constexpr KeyModifiers alt{ .alt = true };
constexpr KeyModifiers ctrl{ .control = true };
constexpr KeyModifiers ctrl_shift{ .shift = true, .control = true };

bool sends( Key key, KeyModifiers modifiers, TerminalModes modes, std::string_view expected )
{
    const sq::term::KeyBytes got = key_bytes( key, modifiers, modes );
    if( got.view() != expected ) {
        std::fprintf( stderr, "key %d: %zu bytes, not %zu\n", static_cast<int>( key ),
                      got.view().size(), expected.size() );
        return false;
    }
    return true;
}

void cursor_keys()
{
    CHECK( sends( Key::up, none, normal, "\x1b[A" ) );
    CHECK( sends( Key::down, none, normal, "\x1b[B" ) );
    CHECK( sends( Key::right, none, normal, "\x1b[C" ) );
    CHECK( sends( Key::left, none, normal, "\x1b[D" ) );
    CHECK( sends( Key::home, none, normal, "\x1b[H" ) );
    CHECK( sends( Key::end, none, normal, "\x1b[F" ) );
    // DECCKM: SS3, as vim and less ask for.
    CHECK( sends( Key::up, none, application, "\x1bOA" ) );
    CHECK( sends( Key::left, none, application, "\x1bOD" ) );
    CHECK( sends( Key::home, none, application, "\x1bOH" ) );
    // Modifiers: CSI 1 ; m, in either mode.
    CHECK( sends( Key::up, shift, normal, "\x1b[1;2A" ) );
    CHECK( sends( Key::up, alt, normal, "\x1b[1;3A" ) );
    CHECK( sends( Key::right, ctrl, application, "\x1b[1;5C" ) );
    CHECK( sends( Key::left, ctrl_shift, normal, "\x1b[1;6D" ) );
    CHECK( sends( Key::end, KeyModifiers{ .meta = true }, normal, "\x1b[1;9F" ) );
}

void editing_keys()
{
    CHECK( sends( Key::insert, none, normal, "\x1b[2~" ) );
    CHECK( sends( Key::delete_key, none, normal, "\x1b[3~" ) );
    CHECK( sends( Key::page_up, none, normal, "\x1b[5~" ) );
    CHECK( sends( Key::page_down, none, application, "\x1b[6~" ) ); // not affected by DECCKM
    CHECK( sends( Key::page_up, shift, normal, "\x1b[5;2~" ) );
    CHECK( sends( Key::delete_key, ctrl, normal, "\x1b[3;5~" ) );
}

void function_keys()
{
    CHECK( sends( Key::f1, none, normal, "\x1bOP" ) );
    CHECK( sends( Key::f2, none, normal, "\x1bOQ" ) );
    CHECK( sends( Key::f3, none, normal, "\x1bOR" ) );
    CHECK( sends( Key::f4, none, normal, "\x1bOS" ) );
    CHECK( sends( Key::f1, shift, normal, "\x1b[1;2P" ) );
    CHECK( sends( Key::f5, none, normal, "\x1b[15~" ) );
    CHECK( sends( Key::f6, none, normal, "\x1b[17~" ) );
    CHECK( sends( Key::f7, none, normal, "\x1b[18~" ) );
    CHECK( sends( Key::f8, none, normal, "\x1b[19~" ) );
    CHECK( sends( Key::f9, none, normal, "\x1b[20~" ) );
    CHECK( sends( Key::f10, none, normal, "\x1b[21~" ) );
    CHECK( sends( Key::f11, none, normal, "\x1b[23~" ) );
    CHECK( sends( Key::f12, none, normal, "\x1b[24~" ) );
    CHECK( sends( Key::f12, ctrl, normal, "\x1b[24;5~" ) );
}

void control_keys()
{
    CHECK( sends( Key::backspace, none, normal, "\x7f" ) );
    CHECK( sends( Key::backspace, ctrl, normal, "\x08" ) );
    CHECK( sends( Key::backspace, alt, normal, "\x1b\x7f" ) );
    CHECK( sends( Key::enter, none, normal, "\r" ) );
    CHECK( sends( Key::enter, alt, normal, "\x1b\r" ) );
    CHECK( sends( Key::tab, none, normal, "\t" ) );
    CHECK( sends( Key::tab, shift, normal, "\x1b[Z" ) );
    CHECK( sends( Key::escape, none, normal, "\x1b" ) );
    CHECK( sends( Key::escape, alt, normal, "\x1b\x1b" ) );
    // A space is text; unknown keys send nothing.
    CHECK( key_bytes( Key::space, none, normal ).empty() );
    CHECK( key_bytes( Key::unknown, ctrl, normal ).empty() );
}

void text_with_modifiers()
{
    CHECK( key_text_bytes( "c", ctrl ).view() == "\x03" ); // Ctrl-C
    CHECK( key_text_bytes( "C", ctrl_shift ).view() == "\x03" );
    CHECK( key_text_bytes( "d", ctrl ).view() == "\x04" );
    CHECK( key_text_bytes( "z", ctrl ).view() == "\x1a" );
    CHECK( key_text_bytes( "[", ctrl ).view() == "\x1b" );
    CHECK( key_text_bytes( "\\", ctrl ).view() == "\x1c" );
    CHECK( key_text_bytes( "]", ctrl ).view() == "\x1d" );
    CHECK( key_text_bytes( "^", ctrl ).view() == "\x1e" );
    CHECK( key_text_bytes( "_", ctrl ).view() == "\x1f" );
    CHECK( key_text_bytes( "@", ctrl ).view() == std::string_view( "\0", 1 ) );
    CHECK( key_text_bytes( " ", ctrl ).view() == std::string_view( "\0", 1 ) );
    CHECK( key_text_bytes( "2", ctrl ).view() == std::string_view( "\0", 1 ) );
    CHECK( key_text_bytes( "3", ctrl ).view() == "\x1b" );
    CHECK( key_text_bytes( "7", ctrl ).view() == "\x1f" );
    CHECK( key_text_bytes( "8", ctrl ).view() == "\x7f" );
    CHECK( key_text_bytes( "?", ctrl ).view() == "\x7f" );
    CHECK( key_text_bytes( "/", ctrl ).view() == "\x1f" );
    // No control character: the text as it is.
    CHECK( key_text_bytes( "1", ctrl ).view() == "1" );
    CHECK( key_text_bytes( "\xc3\xa9", ctrl ).view() == "\xc3\xa9" );
    // Alt: ESC before, with Ctrl as well.
    CHECK( key_text_bytes( "b", alt ).view() == "\x1b"
                                                "b" );
    CHECK( key_text_bytes( "x", KeyModifiers{ .control = true, .alt = true } ).view() ==
           "\x1b\x18" );
    CHECK( key_text_bytes( "\xc3\xa9", alt ).view() == "\x1b\xc3\xa9" );
    // Nothing for nothing, and for text past what fits.
    CHECK( key_text_bytes( "", ctrl ).empty() );
    CHECK( key_text_bytes( "fifteen bytes!!", alt ).empty() );
    CHECK( key_text_bytes( "fourteen bytes", alt ).view().size() == 15 );
    static_assert( sizeof( sq::term::KeyBytes ) == 16 );
}

} // namespace

void mouse()
{
    const KeyModifiers none{};
    TerminalModes m;
    // No tracking: nothing.
    CHECK( mouse_bytes( MouseChange::press, MouseButton::left, 0, 0, none, m ).empty() );

    // 1000, the three-byte form: press at (5, 2) -> CSI M, 32+0, 32+6, 32+3; release says 3.
    m.mouse = MouseTracking::click;
    CHECK( mouse_bytes( MouseChange::press, MouseButton::left, 5, 2, none, m ).view() ==
           "\x1b[M &#" );
    CHECK( mouse_bytes( MouseChange::release, MouseButton::left, 5, 2, none, m ).view() ==
           "\x1b[M#&#" );
    // A wheel's step: a press, never a release; no motion at 1000.
    CHECK( mouse_bytes( MouseChange::press, MouseButton::wheel_up, 0, 0, none, m ).view() ==
           "\x1b[M`!!" );
    CHECK( mouse_bytes( MouseChange::release, MouseButton::wheel_up, 0, 0, none, m ).empty() );
    CHECK( mouse_bytes( MouseChange::motion, MouseButton::left, 1, 1, none, m ).empty() );
    // Past cell 223 the three bytes cannot say it.
    CHECK( mouse_bytes( MouseChange::press, MouseButton::left, 223, 0, none, m ).empty() );
    // Modifiers: Shift 4, Alt 8, Ctrl 16.
    CHECK( mouse_bytes( MouseChange::press, MouseButton::right, 0, 0,
                        KeyModifiers{ .control = true }, m )
               .view() == "\x1b[M2!!" );

    // SGR (1006): any size; the release keeps its button and ends in m.
    m.mouse_sgr = true;
    CHECK( mouse_bytes( MouseChange::press, MouseButton::left, 299, 9, none, m ).view() ==
           "\x1b[<0;300;10M" );
    CHECK( mouse_bytes( MouseChange::release, MouseButton::middle, 0, 0, none, m ).view() ==
           "\x1b[<1;1;1m" );
    CHECK( mouse_bytes( MouseChange::press, MouseButton::wheel_down, 3, 4, none, m ).view() ==
           "\x1b[<65;4;5M" );
    CHECK( mouse_bytes( MouseChange::press, MouseButton::wheel_right, 0, 0,
                        KeyModifiers{ .shift = true }, m )
               .view() == "\x1b[<71;1;1M" );

    // 1002: motion with a button held (+32); 1003: any motion (none held is 3).
    m.mouse = MouseTracking::drag;
    CHECK( mouse_bytes( MouseChange::motion, MouseButton::left, 1, 1, none, m ).view() ==
           "\x1b[<32;2;2M" );
    CHECK( mouse_bytes( MouseChange::motion, MouseButton::none, 1, 1, none, m ).empty() );
    m.mouse = MouseTracking::motion;
    CHECK( mouse_bytes( MouseChange::motion, MouseButton::none, 1, 1, none, m ).view() ==
           "\x1b[<35;2;2M" );

    // X10 (9): presses alone, no modifiers.
    m = TerminalModes{};
    m.mouse = MouseTracking::press;
    CHECK(
        mouse_bytes( MouseChange::press, MouseButton::left, 0, 0, KeyModifiers{ .shift = true }, m )
            .view() == "\x1b[M !!" );
    CHECK( mouse_bytes( MouseChange::release, MouseButton::left, 0, 0, none, m ).empty() );
}

int main()
{
    mouse();
    cursor_keys();
    editing_keys();
    function_keys();
    control_keys();
    text_with_modifiers();
    std::printf( "key_test: ok\n" );
    return 0;
}
