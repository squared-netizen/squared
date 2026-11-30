module sq.term;

import sq.keys;
import std;

namespace sq::term
{

namespace
{

void put( MouseBytes &out, std::string_view text ) noexcept
{
    const std::size_t room = out.bytes.size() - out.size;
    const std::size_t n = text.size() < room ? text.size() : room;
    std::copy_n( text.data(), n, out.bytes.begin() + out.size );
    out.size = static_cast<std::uint8_t>( out.size + n );
}

void put_number( MouseBytes &out, unsigned n ) noexcept
{
    std::array<char, 6> digits{};
    const auto made = std::to_chars( digits.data(), digits.data() + digits.size(), n );
    put( out, std::string_view( digits.data(), made.ptr ) );
}

[[nodiscard]] bool is_wheel( MouseButton b ) noexcept
{
    return b == MouseButton::wheel_up || b == MouseButton::wheel_down ||
           b == MouseButton::wheel_left || b == MouseButton::wheel_right;
}

[[nodiscard]] unsigned number_of( MouseButton b ) noexcept
{
    switch( b ) {
        case MouseButton::left:
            return 0;
        case MouseButton::middle:
            return 1;
        case MouseButton::right:
            return 2;
        case MouseButton::wheel_up:
            return 64;
        case MouseButton::wheel_down:
            return 65;
        case MouseButton::wheel_left:
            return 66;
        case MouseButton::wheel_right:
            return 67;
        case MouseButton::none:
            return 3;
    }
    return 3;
}

/// Whether the program's tracking takes this event at all.
[[nodiscard]] bool wanted( MouseChange change, MouseButton button, MouseTracking tracking ) noexcept
{
    switch( tracking ) {
        case MouseTracking::none:
            return false;
        case MouseTracking::press:
            return change == MouseChange::press && button != MouseButton::none;
        case MouseTracking::click:
            return change != MouseChange::motion && button != MouseButton::none &&
                   !( change == MouseChange::release && is_wheel( button ) );
        case MouseTracking::drag:
            if( change == MouseChange::motion ) {
                return button != MouseButton::none && !is_wheel( button );
            }
            return button != MouseButton::none &&
                   !( change == MouseChange::release && is_wheel( button ) );
        case MouseTracking::motion:
            if( change == MouseChange::motion ) {
                return !is_wheel( button );
            }
            return button != MouseButton::none &&
                   !( change == MouseChange::release && is_wheel( button ) );
    }
    return false;
}

} // namespace

MouseBytes mouse_bytes( MouseChange change, MouseButton button, std::uint16_t column,
                        std::uint16_t row, app::KeyModifiers modifiers,
                        TerminalModes modes ) noexcept
{
    MouseBytes out;
    if( !wanted( change, button, modes.mouse ) ) {
        return out;
    }
    unsigned code = number_of( button );
    if( change == MouseChange::release && !modes.mouse_sgr ) {
        code = 3; // outside SGR a release does not say which button
    }
    if( change == MouseChange::motion ) {
        code += 32;
    }
    if( modes.mouse != MouseTracking::press ) { // X10 sends no modifiers
        code += ( modifiers.shift ? 4U : 0U ) + ( modifiers.alt || modifiers.meta ? 8U : 0U ) +
                ( modifiers.control ? 16U : 0U );
    }
    const unsigned x = unsigned{ column } + 1U;
    const unsigned y = unsigned{ row } + 1U;
    if( modes.mouse_sgr ) {
        put( out, "\x1b[<" );
        put_number( out, code );
        put( out, ";" );
        put_number( out, x );
        put( out, ";" );
        put_number( out, y );
        put( out, change == MouseChange::release ? "m" : "M" );
        return out;
    }
    if( x > 223 || y > 223 || code > 223 ) {
        return out; // three bytes cannot say it
    }
    put( out, "\x1b[M" );
    const std::array<char, 3> tail{ static_cast<char>( 32U + code ), static_cast<char>( 32U + x ),
                                    static_cast<char>( 32U + y ) };
    put( out, std::string_view( tail.data(), tail.size() ) );
    return out;
}

} // namespace sq::term
