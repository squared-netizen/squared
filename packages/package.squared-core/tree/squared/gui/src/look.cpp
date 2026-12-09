module sq.gui;

import sq.data;
import sq.graphics;
import std;

namespace sq::gui
{

namespace
{

[[nodiscard]] std::optional<std::uint8_t> hex_pair( std::string_view two ) noexcept
{
    unsigned value = 0;
    const auto [end, error] = std::from_chars( two.data(), two.data() + two.size(), value, 16 );
    if( error != std::errc{} || end != two.data() + two.size() ) {
        return std::nullopt;
    }
    return static_cast<std::uint8_t>( value );
}

/// "#rrggbb" or "#rrggbbaa".
[[nodiscard]] std::optional<graphics::Color> hex_color( std::string_view text ) noexcept
{
    if( ( text.size() != 7 && text.size() != 9 ) || text.front() != '#' ) {
        return std::nullopt;
    }
    std::array<std::uint8_t, 4> channel{ 0, 0, 0, 255 };
    for( std::size_t i = 0; ( i * 2 ) + 1 < text.size(); ++i ) {
        const auto value = hex_pair( text.substr( 1 + ( i * 2 ), 2 ) );
        if( !value ) {
            return std::nullopt;
        }
        channel.at( i ) = *value;
    }
    return graphics::Color::from_rgba8( channel[0], channel[1], channel[2], channel[3] );
}

} // namespace

Tokens motif_tokens() noexcept
{
    // Motif's greys, as its toolkits drew them: a mid grey ground, panels
    // and fields a step lighter, controls lighter again, dark text, a steel
    // blue for what is chosen; square corners, firm two-unit lines.
    Tokens t;
    t.background = graphics::Color::from_rgba8( 0x8E, 0x92, 0x97 );
    t.surface = graphics::Color::from_rgba8( 0xB4, 0xB8, 0xBC );
    t.raised = graphics::Color::from_rgba8( 0xC9, 0xCC, 0xD0 );
    t.pressed = graphics::Color::from_rgba8( 0x9A, 0x9E, 0xA4 );
    t.accent = graphics::Color::from_rgba8( 0x3D, 0x5E, 0x84 );
    t.accent_text = graphics::Color::from_rgba8( 0xFF, 0xFF, 0xFF );
    t.text = graphics::Color::from_rgba8( 0x12, 0x14, 0x17 );
    t.muted_text = graphics::Color::from_rgba8( 0x3E, 0x43, 0x49 );
    t.border = graphics::Color::from_rgba8( 0x5C, 0x61, 0x67 );
    t.danger = graphics::Color::from_rgba8( 0x9E, 0x1F, 0x1F );
    t.shade = graphics::Color::from_rgba8( 0x20, 0x22, 0x26, 0x80 );
    // Code on the light field: deep, quiet colours, each readable on it.
    t.code_keyword = graphics::Color::from_rgba8( 0x1D, 0x35, 0x8C );
    t.code_type = graphics::Color::from_rgba8( 0x5B, 0x2A, 0x86 );
    t.code_string = graphics::Color::from_rgba8( 0x17, 0x4D, 0x1B );
    t.code_number = graphics::Color::from_rgba8( 0x66, 0x30, 0x00 );
    t.code_comment = graphics::Color::from_rgba8( 0x3A, 0x3F, 0x46 );
    t.code_preprocessor = graphics::Color::from_rgba8( 0x80, 0x1A, 0x1A );
    t.code_function = graphics::Color::from_rgba8( 0x08, 0x3F, 0x57 );
    t.radius = 0.0F;
    t.stroke = 2.0F;
    t.padding = 10.0F;
    t.spacing = 6.0F;
    return t;
}

std::optional<Tokens> parse_look( std::string_view json, std::string &why, const Tokens &base )
{
    const data::JsonParseResult parsed = data::parse_json( json );
    if( !parsed ) {
        why = "not JSON";
        return std::nullopt;
    }
    Tokens t = base;
    const std::array<std::pair<std::string_view, graphics::Color *>, 11> colors{ {
        { "background", &t.background },
        { "surface", &t.surface },
        { "raised", &t.raised },
        { "pressed", &t.pressed },
        { "accent", &t.accent },
        { "accent_text", &t.accent_text },
        { "text", &t.text },
        { "muted_text", &t.muted_text },
        { "border", &t.border },
        { "danger", &t.danger },
        { "shade", &t.shade },
    } };
    const std::array<std::pair<std::string_view, graphics::Color *>, 7> code{ {
        { "keyword", &t.code_keyword },
        { "type", &t.code_type },
        { "string", &t.code_string },
        { "number", &t.code_number },
        { "comment", &t.code_comment },
        { "preprocessor", &t.code_preprocessor },
        { "function", &t.code_function },
    } };
    if( const data::JsonValue *found = parsed.value.find( "code" ) ) {
        for( const auto &[name, color] : code ) {
            const data::JsonValue *value = found->find( name );
            if( value == nullptr ) {
                continue;
            }
            const std::string *text = value->string_if();
            const std::optional<graphics::Color> made =
                text != nullptr ? hex_color( *text ) : std::nullopt;
            if( !made ) {
                why = "code." + std::string( name ) + " is not #rrggbb or #rrggbbaa";
                return std::nullopt;
            }
            *color = *made;
        }
    }
    if( const data::JsonValue *found = parsed.value.find( "colors" ) ) {
        for( const auto &[name, color] : colors ) {
            const data::JsonValue *value = found->find( name );
            if( value == nullptr ) {
                continue;
            }
            const std::string *text = value->string_if();
            const std::optional<graphics::Color> made =
                text != nullptr ? hex_color( *text ) : std::nullopt;
            if( !made ) {
                why = "colors." + std::string( name ) + " is not #rrggbb or #rrggbbaa";
                return std::nullopt;
            }
            *color = *made;
        }
    }
    // Each measure, and the most it may be.
    const std::array<std::tuple<std::string_view, float *, float>, 5> measures{ {
        { "radius", &t.radius, 64.0F },
        { "stroke", &t.stroke, 16.0F },
        { "padding", &t.padding, 64.0F },
        { "spacing", &t.spacing, 64.0F },
        { "touch", &t.touch, 128.0F },
    } };
    if( const data::JsonValue *found = parsed.value.find( "measures" ) ) {
        for( const auto &[name, measure, most] : measures ) {
            const data::JsonValue *value = found->find( name );
            if( value == nullptr ) {
                continue;
            }
            double number = -1.0;
            if( const double *real = value->real_if() ) {
                number = *real;
            } else if( const std::int64_t *whole = value->signed_integer_if() ) {
                number = static_cast<double>( *whole );
            } else if( const std::uint64_t *positive = value->unsigned_integer_if() ) {
                number = static_cast<double>( *positive );
            }
            if( !( number >= 0.0 ) || number > most ) {
                why = "measures." + std::string( name ) + " is not a number from 0 to " +
                      std::to_string( static_cast<int>( most ) );
                return std::nullopt;
            }
            *measure = static_cast<float>( number );
        }
    }
    return t;
}

} // namespace sq::gui
