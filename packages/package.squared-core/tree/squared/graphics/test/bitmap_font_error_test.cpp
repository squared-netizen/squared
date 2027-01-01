// What BitmapFont::load and GlyphLayout::set_text return when they fail.
//
// Both return sq::errors' Result, true when they worked. The error owns
// nothing: its text is fixed (describe( code )), and the values that used to be
// glued into it (a field name, a line, a byte offset) are numbers of their own.
// This checks each failure carries the right code, kind, line, field and byte,
// that a failure
// leaves the font or layout as it was, and that a failed layout of warm storage
// allocates nothing, which an owned message could not promise.

#include <assert.h>

import sq.dev;
import sq.graphics;

import std;

using sq::graphics::bitmap_font_field;
using sq::graphics::BitmapFont;
using sq::graphics::BitmapFontError;
using sq::graphics::BitmapFontErrorCode;
using sq::graphics::BitmapFontErrorKind;
using sq::graphics::BitmapFontResult;
using sq::graphics::GlyphLayout;

namespace
{

// Ten lines; the kerning record is line 10.
constexpr std::string_view k_font =
    "info face=\"t\" size=16 bold=0 italic=0 charset=\"\" unicode=1 stretchH=100 smooth=1 "
    "aa=1 padding=0,0,0,0 spacing=1,1\n"
    "common lineHeight=16 base=12 scaleW=64 scaleH=64 pages=1 packed=0\n"
    "page id=0 file=\"t.png\"\n"
    "chars count=4\n"
    "char id=65 x=0 y=0 width=8 height=12 xoffset=0 yoffset=2 xadvance=9 page=0 chnl=15\n"
    "char id=66 x=8 y=0 width=7 height=12 xoffset=1 yoffset=2 xadvance=8 page=0 chnl=15\n"
    "char id=32 x=0 y=0 width=0 height=0 xoffset=0 yoffset=0 xadvance=4 page=0 chnl=15\n"
    "char id=63 x=16 y=0 width=6 height=12 xoffset=0 yoffset=2 xadvance=7 page=0 chnl=15\n"
    "kernings count=1\n"
    "kerning first=65 second=66 amount=-1\n";

/// The font with the first occurrence of `from` replaced by `to`.
std::string with( std::string_view from, std::string_view to )
{
    std::string text{ k_font };
    const auto at = text.find( from );
    assert( at != std::string::npos );
    text.replace( at, from.size(), to );
    return text;
}

bool same( const char *left, const char *right )
{
    return std::strcmp( left, right ) == 0;
}

} // namespace

int main()
{
    static_assert( std::is_trivially_copyable_v<BitmapFontError> );
    static_assert( sizeof( BitmapFontError ) == 12 );

    // An empty error has printable text and names no field.
    constexpr BitmapFontError none;
    assert( none.code == BitmapFontErrorCode::none &&
            kind( none.code ) == BitmapFontErrorKind::none );
    assert( same( none.what(), "no error" ) && bitmap_font_field( none ).empty() );
    assert( none.at == 0 && none.system == 0 );

    BitmapFont font;
    assert( font.load( k_font ).has_value() );
    assert( font.valid() );
    const std::size_t glyphs = font.glyphs().size();

    // A missing field names the field and its line.
    {
        const BitmapFontResult loaded = font.load( with( "lineHeight=16 ", "" ) );
        assert( !loaded.has_value() && loaded.error().code == BitmapFontErrorCode::missing_field );
        assert( kind( loaded.error().code ) == BitmapFontErrorKind::missing_required );
        assert( same( loaded.error().what(), "missing required field" ) );
        assert( bitmap_font_field( loaded.error() ) == "lineHeight" && loaded.error().at == 2 );
    }

    // So does a field that is not a number.
    {
        const BitmapFontResult loaded = font.load( with( "size=16", "size=big" ) );
        assert( !loaded.has_value() && loaded.error().code == BitmapFontErrorCode::not_an_integer );
        assert( kind( loaded.error().code ) == BitmapFontErrorKind::malformed );
        assert( same( loaded.error().what(), "invalid integer field" ) );
        assert( bitmap_font_field( loaded.error() ) == "size" && loaded.error().at == 1 );
    }

    // An unknown record is found by its line; no field is involved.
    {
        const std::string text = std::string{ k_font } + "bogus a=1\n";
        const BitmapFontResult loaded = font.load( text );
        assert( !loaded.has_value() &&
                loaded.error().code == BitmapFontErrorCode::unsupported_record );
        assert( kind( loaded.error().code ) == BitmapFontErrorKind::unsupported );
        assert( same( loaded.error().what(), "unsupported BMFont record" ) );
        assert( bitmap_font_field( loaded.error() ).empty() && loaded.error().at == 11 );
    }

    // Limits that cannot be met are the caller's mistake, about no line.
    {
        sq::graphics::BitmapFontParseLimits limits;
        limits.maximum_glyphs = 0;
        const BitmapFontResult loaded = font.load( k_font, limits );
        assert( !loaded.has_value() &&
                kind( loaded.error().code ) == BitmapFontErrorKind::invalid_argument );
        assert( loaded.error().at == 0 );
    }

    // Every failure above left the font as it was.
    assert( font.valid() && font.glyphs().size() == glyphs );

    // The same font from its numbers: what a font made at run time gives
    // (font::BakedFont). In any order, each code found, and none that is not
    // there; what does not hold is refused, and leaves the font as it was.
    {
        sq::graphics::BitmapFontParts parts{ .info = font.info(),
                                             .line_height = font.line_height(),
                                             .baseline = font.baseline(),
                                             .page_width = font.page_width(),
                                             .page_height = font.page_height() };
        parts.pages.assign( font.pages().begin(), font.pages().end() );
        parts.glyphs.assign( font.glyphs().rbegin(), font.glyphs().rend() );
        BitmapFont made;
        assert( made.set( parts ).has_value() && made.valid() );
        for( char32_t code = 0; code < 200; ++code ) {
            const auto *read = font.glyph( code );
            const auto *given = made.glyph( code );
            assert( ( read != nullptr ) ==
                    ( code == 32 || code == 63 || code == 65 || code == 66 ) );
            assert( ( read != nullptr ) == ( given != nullptr ) );
            assert( given == nullptr || ( given->codepoint == code && given->x == read->x &&
                                          given->x_advance == read->x_advance ) );
        }
        assert( font.kerning( 65, 66 ) == -1 && font.kerning( 66, 65 ) == 0 );
        assert( made.kerning( 65, 66 ) == 0 );

        const auto refused = [&]( sq::graphics::BitmapFontParts wrong ) {
            const BitmapFontResult set = made.set( std::move( wrong ) );
            assert( !set.has_value() && made.glyphs().size() == glyphs );
            return set.error().code;
        };
        sq::graphics::BitmapFontParts wrong = parts;
        wrong.glyphs[1].codepoint = wrong.glyphs[2].codepoint;
        assert( refused( wrong ) == BitmapFontErrorCode::duplicate_glyph );
        wrong = parts;
        wrong.glyphs[0].x = font.page_width();
        assert( refused( wrong ) == BitmapFontErrorCode::bad_glyph );
        wrong = parts;
        wrong.glyphs[0].page = 1;
        assert( refused( wrong ) == BitmapFontErrorCode::undeclared_page );
        wrong = parts;
        wrong.glyphs.clear();
        assert( refused( wrong ) == BitmapFontErrorCode::missing_records );
        wrong = parts;
        wrong.pages[0].id = 3;
        assert( refused( wrong ) == BitmapFontErrorCode::page_ids_not_contiguous );
        wrong = parts;
        wrong.line_height = 0;
        assert( refused( wrong ) == BitmapFontErrorCode::common_metrics_not_positive );
    }

    // Every kind of descriptor failure says something.
    for( const std::string &text :
         { with( "pages=1", "pages=2" ), with( "page id=0", "page id=-1" ),
           with( "chars count=4", "chars count=0" ), with( "char id=66", "char id=65" ),
           with( "info ", "common " ), std::string{ "info face=\"t\"\n" } } ) {
        BitmapFont scratch;
        const BitmapFontResult loaded = scratch.load( text );
        assert( !loaded.has_value() && loaded.error().what()[0] != '\0' );
        assert( !same( loaded.error().what(), "unknown" ) );
        assert( !scratch.valid() );
    }

    // Every code has its own text and a kind.
    for( std::uint8_t i = 1; i <= static_cast<std::uint8_t>( BitmapFontErrorCode::invalid_utf8 );
         ++i ) {
        const auto code = static_cast<BitmapFontErrorCode>( i );
        assert( !same( sq::graphics::describe( code ), "unknown" ) );
        assert( kind( code ) != BitmapFontErrorKind::none );
    }

    // Layout: a bad byte is reported by its offset, and the first one wins.
    GlyphLayout layout;
    sq::graphics::GlyphLayoutOptions strict;
    strict.reject_invalid_utf8 = true;
    assert( layout.set_text( font, "AB", strict ).has_value() );
    {
        const BitmapFontResult laid = layout.set_text( font,
                                                       "AB\xff"
                                                       "A\xfe",
                                                       strict );
        assert( !laid.has_value() && laid.error().code == BitmapFontErrorCode::invalid_utf8 );
        assert( same( laid.error().what(), "invalid UTF-8" ) && laid.error().at == 2 );
    }
    assert( layout.glyphs().size() == 2 && layout.width() > 0.0F );

    // Failing allocates nothing.
    sq::dev::frame_begin();
    const BitmapFontResult failed = layout.set_text( font, "AB\xff", strict );
    const sq::dev::FrameAllocations used = sq::dev::frame_end();
    assert( !failed.has_value() && used.count == 0 );

    // Strict is the default. Without it the bad byte becomes the replacement
    // glyph, and nothing fails.
    assert( layout.set_text( font, "A\xff" ).error().code == BitmapFontErrorCode::invalid_utf8 );
    sq::graphics::GlyphLayoutOptions lenient;
    lenient.reject_invalid_utf8 = false;
    assert( layout.set_text( font, "A\xff", lenient ).has_value() && layout.glyphs().size() == 2 );

    std::printf( "bitmap font errors: all assertions passed  sizeof(BitmapFontError)=%zu\n",
                 sizeof( BitmapFontError ) );
    return 0;
}
