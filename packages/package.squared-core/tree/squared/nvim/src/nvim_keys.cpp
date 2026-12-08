module sq.nvim;

import sq.keys;
import std;

namespace sq::nvim
{

namespace
{

/** nvim's name for a key, without its modifiers; empty for one it has none for. */
[[nodiscard]] std::string_view name_of( app::Key key ) noexcept
{
    using app::Key;
    switch( key ) {
        case Key::left:
            return "Left";
        case Key::right:
            return "Right";
        case Key::up:
            return "Up";
        case Key::down:
            return "Down";
        case Key::home:
            return "Home";
        case Key::end:
            return "End";
        case Key::backspace:
            return "BS";
        case Key::delete_key:
            return "Del";
        case Key::enter:
            return "CR";
        case Key::space:
            return "Space";
        case Key::tab:
            return "Tab";
        case Key::escape:
            return "Esc";
        case Key::page_up:
            return "PageUp";
        case Key::page_down:
            return "PageDown";
        case Key::insert:
            return "Insert";
        case Key::f1:
            return "F1";
        case Key::f2:
            return "F2";
        case Key::f3:
            return "F3";
        case Key::f4:
            return "F4";
        case Key::f5:
            return "F5";
        case Key::f6:
            return "F6";
        case Key::f7:
            return "F7";
        case Key::f8:
            return "F8";
        case Key::f9:
            return "F9";
        case Key::f10:
            return "F10";
        case Key::f11:
            return "F11";
        case Key::f12:
            return "F12";
        case Key::unknown:
            break;
    }
    return {};
}

/** `<` as `<lt>`; the rest as it is. */
void escaped( std::string &out, std::string_view text )
{
    for( const char c : text ) {
        if( c == '<' ) {
            out += "<lt>";
        } else {
            out += c;
        }
    }
}

/** The length of the UTF-8 character `text` starts with (1 for a broken one). */
[[nodiscard]] std::size_t first_length( std::string_view text ) noexcept
{
    const auto lead = static_cast<unsigned char>( text.front() );
    const std::size_t length = lead < 0x80U ? 1 : lead < 0xE0U ? 2 : lead < 0xF0U ? 3 : 4;
    return length <= text.size() ? length : 1;
}

} // namespace

std::string key_keys( app::Key key, app::KeyModifiers modifiers )
{
    const std::string_view name = name_of( key );
    if( name.empty() ) {
        return {};
    }
    std::string out = "<";
    if( modifiers.shift ) {
        out += "S-";
    }
    if( modifiers.control ) {
        out += "C-";
    }
    if( modifiers.alt ) {
        out += "M-";
    }
    if( modifiers.meta ) {
        out += "D-";
    }
    out += name;
    out += '>';
    return out;
}

std::string text_keys( std::string_view text, app::KeyModifiers modifiers )
{
    std::string out;
    const bool held = modifiers.control || modifiers.alt || modifiers.meta;
    if( !held || text.empty() || first_length( text ) != text.size() ) {
        escaped( out, text );
        return out;
    }
    out = "<";
    if( modifiers.control ) {
        out += "C-";
    }
    if( modifiers.alt ) {
        out += "M-";
    }
    if( modifiers.meta ) {
        out += "D-";
    }
    if( text == "<" ) {
        out += "lt";
    } else if( text == " " ) {
        out += "Space";
    } else {
        out += text;
    }
    out += '>';
    return out;
}

} // namespace sq::nvim
