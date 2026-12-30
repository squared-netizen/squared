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

Tokens motif_light_tokens() noexcept
{
    // Motif's greys, as its toolkits drew them: a mid grey ground, panels
    // and fields a step lighter, controls lighter again, dark text, a steel
    // blue for what is chosen; square corners, and a two-unit bevel that
    // raises controls and sinks fields (lit top and left, shaded bottom and
    // right, the other way when sunk).
    Tokens t;
    t.background = graphics::Color::from_rgba8( 0x8E, 0x92, 0x97 );
    t.surface = graphics::Color::from_rgba8( 0xB4, 0xB8, 0xBC );
    // Behind a screen that draws nothing of its own (Settings' rows): the
    // surface, so its dark text and its sunken boxes read as they do on a
    // panel, not on the default look's slate.
    t.screen = t.surface;
    t.raised = graphics::Color::from_rgba8( 0xC9, 0xCC, 0xD0 );
    t.pressed = graphics::Color::from_rgba8( 0x9A, 0x9E, 0xA4 );
    t.accent = graphics::Color::from_rgba8( 0x3D, 0x5E, 0x84 );
    t.accent_text = graphics::Color::from_rgba8( 0xFF, 0xFF, 0xFF );
    t.text = graphics::Color::from_rgba8( 0x12, 0x14, 0x17 );
    t.muted_text = graphics::Color::from_rgba8( 0x3E, 0x43, 0x49 );
    t.border = graphics::Color::from_rgba8( 0x5C, 0x61, 0x67 );
    t.danger = graphics::Color::from_rgba8( 0x9E, 0x1F, 0x1F );
    t.warning = graphics::Color::from_rgba8( 0x8A, 0x4A, 0x00 );
    t.shade = graphics::Color::from_rgba8( 0x20, 0x22, 0x26, 0x80 );
    t.top_shadow = graphics::Color::from_rgba8( 0xEC, 0xEE, 0xF0 );
    t.bottom_shadow = graphics::Color::from_rgba8( 0x4A, 0x4E, 0x54 );
    // Code on the light field: deep, quiet colours, each readable on it.
    t.code_keyword = graphics::Color::from_rgba8( 0x1D, 0x35, 0x8C );
    t.code_type = graphics::Color::from_rgba8( 0x5B, 0x2A, 0x86 );
    t.code_string = graphics::Color::from_rgba8( 0x17, 0x4D, 0x1B );
    t.code_number = graphics::Color::from_rgba8( 0x66, 0x30, 0x00 );
    t.code_comment = graphics::Color::from_rgba8( 0x3A, 0x3F, 0x46 );
    t.code_preprocessor = graphics::Color::from_rgba8( 0x80, 0x1A, 0x1A );
    t.code_function = graphics::Color::from_rgba8( 0x08, 0x3F, 0x57 );
    t.code_ghost = graphics::Color::from_rgba8( 0x58, 0x5E, 0x66 );
    t.radius = 0.0F;
    t.stroke = 2.0F;
    t.padding = 10.0F;
    t.spacing = 6.0F;
    t.bevel = 2.0F;
    return t;
}

Tokens motif_dark_tokens() noexcept
{
    // Motif's shapes on the gray of a dark browser's toolbar, #1d1b1f
    // (Jesse, 2026-12-29: "the gray i was looking for"; the darker of its
    // two), its address bar's #312f33 for what is raised. The rest follow
    // from it: fields and what is held darker, light text, a paler steel
    // blue. The ground is near black, so an edge is seen by its lit side:
    // that is 3.2 to 1 on the ground, its shade almost black.
    Tokens t = motif_light_tokens();
    t.background = graphics::Color::from_rgba8( 0x12, 0x11, 0x13 );
    t.surface = graphics::Color::from_rgba8( 0x1D, 0x1B, 0x1F );
    t.screen = t.surface;
    t.raised = graphics::Color::from_rgba8( 0x31, 0x2F, 0x33 );
    t.pressed = graphics::Color::from_rgba8( 0x15, 0x13, 0x16 );
    t.accent = graphics::Color::from_rgba8( 0x7F, 0xA3, 0xCC );
    t.accent_text = graphics::Color::from_rgba8( 0x11, 0x10, 0x14 );
    t.text = graphics::Color::from_rgba8( 0xE8, 0xE6, 0xEA );
    t.muted_text = graphics::Color::from_rgba8( 0xB0, 0xAC, 0xB4 );
    t.border = graphics::Color::from_rgba8( 0x0A, 0x09, 0x0B );
    t.danger = graphics::Color::from_rgba8( 0xFF, 0x8A, 0x8A );
    t.warning = graphics::Color::from_rgba8( 0xF0, 0xB4, 0x64 );
    t.shade = graphics::Color::from_rgba8( 0x00, 0x00, 0x00, 0xA0 );
    t.top_shadow = graphics::Color::from_rgba8( 0x6E, 0x6A, 0x72 );
    t.bottom_shadow = graphics::Color::from_rgba8( 0x05, 0x05, 0x06 );
    // Code on the dark field: pale, each readable on it.
    t.code_keyword = graphics::Color::from_rgba8( 0x9C, 0xC0, 0xF0 );
    t.code_type = graphics::Color::from_rgba8( 0xD0, 0xB4, 0xF0 );
    t.code_string = graphics::Color::from_rgba8( 0xA8, 0xD8, 0x9A );
    t.code_number = graphics::Color::from_rgba8( 0xF0, 0xBC, 0x86 );
    t.code_comment = graphics::Color::from_rgba8( 0xA6, 0xAC, 0xB4 );
    t.code_preprocessor = graphics::Color::from_rgba8( 0xF0, 0x9A, 0x9A );
    t.code_function = graphics::Color::from_rgba8( 0x86, 0xD0, 0xE0 );
    // The code itself on black, every colour above brighter for it; a
    // completion's rest a quiet grey, half a comment's contrast.
    t.code_background = graphics::Color::from_rgba8( 0x00, 0x00, 0x00 );
    t.code_ghost = graphics::Color::from_rgba8( 0x6E, 0x74, 0x7C );
    return t;
}

Tokens bunker_tokens() noexcept
{
    // CDDA's plain colours on black (docs/design/looks/bunker): flat and
    // square, a hard black ground and edges, panels one step up, light
    // grey text, a hard green for what is chosen (black on it), red for
    // danger (Jesse, 2026-12-24: "Red for danger").
    Tokens t = dark_tokens();
    t.background = graphics::Color::from_rgba8( 0x00, 0x00, 0x00 );
    t.surface = graphics::Color::from_rgba8( 0x12, 0x14, 0x17 );
    t.screen = t.surface;
    t.raised = graphics::Color::from_rgba8( 0x1E, 0x21, 0x25 );
    t.pressed = graphics::Color::from_rgba8( 0x08, 0x09, 0x0A );
    t.accent = graphics::Color::from_rgba8( 0x32, 0xC8, 0x32 );
    t.accent_text = graphics::Color::from_rgba8( 0x00, 0x00, 0x00 );
    t.text = graphics::Color::from_rgba8( 0xE0, 0xE0, 0xE0 );
    t.muted_text = graphics::Color::from_rgba8( 0x8C, 0x90, 0x96 );
    t.border = graphics::Color::from_rgba8( 0x00, 0x00, 0x00 );
    t.danger = graphics::Color::from_rgba8( 0xFF, 0x50, 0x50 );
    t.warning = graphics::Color::from_rgba8( 0xFF, 0xA0, 0x28 );
    t.shade = graphics::Color::from_rgba8( 0x00, 0x00, 0x00, 0xC0 );
    t.top_shadow = graphics::Color::from_rgba8( 0x5C, 0x62, 0x6A );
    t.bottom_shadow = graphics::Color::from_rgba8( 0x00, 0x00, 0x00 );
    // Code in CDDA's hard colours on black.
    t.code_keyword = graphics::Color::from_rgba8( 0x5A, 0x96, 0xFF );
    t.code_type = graphics::Color::from_rgba8( 0x32, 0xC8, 0xD2 );
    t.code_string = graphics::Color::from_rgba8( 0x46, 0xD2, 0x46 );
    t.code_number = graphics::Color::from_rgba8( 0xE6, 0xC8, 0x32 );
    t.code_comment = graphics::Color::from_rgba8( 0x8C, 0x90, 0x96 );
    t.code_preprocessor = graphics::Color::from_rgba8( 0xE6, 0x50, 0x50 );
    t.code_function = graphics::Color::from_rgba8( 0x82, 0xB4, 0xFF );
    t.code_background = graphics::Color::from_rgba8( 0x00, 0x00, 0x00 );
    t.code_ghost = graphics::Color::from_rgba8( 0x6A, 0x6E, 0x74 );
    t.radius = 0.0F;
    t.stroke = 2.0F;
    t.padding = 10.0F;
    t.spacing = 6.0F;
    t.touch = 48.0F;
    t.bevel = 0.0F;
    return t;
}

Tokens motif_tokens() noexcept
{
    return motif_light_tokens();
}

namespace
{

constexpr std::array<BuiltInLook, 4> built_in{ {
    { "look.dark", "Dark", &dark_tokens },
    { "look.motif-light", "Motif light", &motif_light_tokens },
    { "look.motif-dark", "Motif dark", &motif_dark_tokens },
    { "look.bunker", "Bunker", &bunker_tokens },
} };

} // namespace

std::span<const BuiltInLook> built_in_looks() noexcept
{
    return built_in;
}

const BuiltInLook *find_built_in_look( std::string_view id ) noexcept
{
    const auto at = std::ranges::find( built_in, id, &BuiltInLook::id );
    return at != built_in.end() ? &*at : nullptr;
}

std::optional<Tokens> parse_look( std::string_view json, std::string &why, const Tokens &base )
{
    const data::JsonParseResult parsed = data::parse_json( json );
    if( !parsed.has_value() ) {
        why = "not JSON";
        return std::nullopt;
    }
    Tokens t = base;
    const std::array<std::pair<std::string_view, graphics::Color *>, 15> colors{ {
        { "background", &t.background },
        { "screen", &t.screen },
        { "surface", &t.surface },
        { "raised", &t.raised },
        { "pressed", &t.pressed },
        { "accent", &t.accent },
        { "accent_text", &t.accent_text },
        { "text", &t.text },
        { "muted_text", &t.muted_text },
        { "border", &t.border },
        { "danger", &t.danger },
        { "warning", &t.warning },
        { "shade", &t.shade },
        { "top_shadow", &t.top_shadow },
        { "bottom_shadow", &t.bottom_shadow },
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
    const std::array<std::pair<std::string_view, std::optional<graphics::Color> *>, 2> code_maybe{ {
        { "background", &t.code_background },
        { "ghost", &t.code_ghost },
    } };
    if( const data::JsonValue *found = parsed->find( "code" ) ) {
        for( const auto &[name, color] : code_maybe ) {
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
            *color = made;
        }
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
    if( const data::JsonValue *found = parsed->find( "colors" ) ) {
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
    const std::array<std::tuple<std::string_view, float *, float>, 6> measures{ {
        { "radius", &t.radius, 64.0F },
        { "stroke", &t.stroke, 16.0F },
        { "padding", &t.padding, 64.0F },
        { "spacing", &t.spacing, 64.0F },
        { "touch", &t.touch, 128.0F },
        { "bevel", &t.bevel, 8.0F },
    } };
    if( const data::JsonValue *found = parsed->find( "measures" ) ) {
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
