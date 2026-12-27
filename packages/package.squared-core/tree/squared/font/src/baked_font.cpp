module sq.font;

import std;

namespace sq::font
{

namespace
{

constexpr std::array<CodeRange, 19> interface_ranges{ {
    { 0x20, 0x7E },     // ASCII
    { 0xA0, 0x17F },    // Latin-1, Latin Extended-A
    { 0x370, 0x3FF },   // Greek
    { 0x400, 0x45F },   // Cyrillic
    { 0x2010, 0x2027 }, // dashes, quotes, the bullet, the ellipsis
    { 0x2030, 0x203A }, // per mille, primes, guillemets
    { 0x20AC, 0x20AC }, // the euro
    { 0x2116, 0x2122 }, // the numero, the trade mark
    { 0x2190, 0x21FF }, // arrows
    { 0x2212, 0x2219 }, // minus, the bullet operator
    { 0x2260, 0x2265 }, // not equal, less or equal
    { 0x2318, 0x2318 }, // the command key
    { 0x2325, 0x2326 }, // option, erase
    { 0x23CE, 0x23CE }, // return
    { 0x2500, 0x257F }, // box drawing
    { 0x2580, 0x259F }, // block elements
    { 0x25A0, 0x25FF }, // geometric shapes
    { 0x2605, 0x2606 }, // stars
    { 0x2713, 0x2718 }, // check marks, crosses
} };

/// A glyph rendered, kept until it is placed: render's bitmap is the face's
/// until the next one.
struct Rendered
{
        char32_t code = 0;
        std::vector<std::uint8_t> coverage{};
        std::uint16_t width = 0;
        std::uint16_t height = 0;
        std::int16_t left = 0;
        std::int16_t top = 0;
        std::int16_t advance = 0;
        std::uint16_t x = 0;
        std::uint16_t y = 0;
};

/// Shelves, tallest first, a texel apart: true when all fit `width` by `height`.
bool place( std::vector<Rendered *> &order, std::uint16_t width, std::uint16_t height ) noexcept
{
    constexpr int gap = 1;
    int x = gap;
    int y = gap;
    int shelf = 0;
    for( Rendered *glyph : order ) {
        if( glyph->width == 0 || glyph->height == 0 ) {
            continue;
        }
        if( x + glyph->width + gap > width ) {
            x = gap;
            y += shelf + gap;
            shelf = 0;
        }
        if( x + glyph->width + gap > width || y + glyph->height + gap > height ) {
            return false;
        }
        glyph->x = static_cast<std::uint16_t>( x );
        glyph->y = static_cast<std::uint16_t>( y );
        x += glyph->width + gap;
        shelf = std::max<int>( shelf, glyph->height );
    }
    return true;
}

} // namespace

std::span<const CodeRange> interface_codes() noexcept
{
    return interface_ranges;
}

std::optional<BakedFont> bake( FontSet &fonts, std::span<const CodeRange> codes,
                               std::uint16_t pixels, std::string_view page_file,
                               std::uint16_t largest )
{
    if( fonts.size() == 0 || pixels == 0 || !fonts.set_pixel_size( pixels ).has_value() ) {
        return std::nullopt;
    }
    std::vector<Rendered> glyphs;
    for( const CodeRange range : codes ) {
        for( char32_t code = range.first; code <= range.last && code >= range.first; ++code ) {
            const std::optional<GlyphBitmap> bitmap = fonts.render( code, {} );
            if( !bitmap ) {
                continue;
            }
            Rendered glyph{ .code = code,
                            .width = bitmap->width,
                            .height = bitmap->height,
                            .left = bitmap->left,
                            .top = bitmap->top,
                            .advance = bitmap->advance };
            glyph.coverage.reserve( std::size_t{ glyph.width } * glyph.height );
            for( std::uint16_t row = 0; row < glyph.height; ++row ) {
                const std::span<const std::uint8_t> line = bitmap->row( row );
                glyph.coverage.insert( glyph.coverage.end(), line.begin(), line.end() );
            }
            glyphs.push_back( std::move( glyph ) );
        }
    }
    if( glyphs.empty() ) {
        return std::nullopt;
    }
    std::vector<Rendered *> order;
    order.reserve( glyphs.size() );
    for( Rendered &glyph : glyphs ) {
        order.push_back( &glyph );
    }
    std::ranges::stable_sort( order, std::ranges::greater{}, &Rendered::height );

    // The smallest page that holds them: square, or twice as wide as tall.
    std::uint16_t width = 0;
    std::uint16_t height = 0;
    for( std::uint32_t side = 64; side <= largest && width == 0; side *= 2 ) {
        for( const std::uint32_t wide : { side, side * 2 } ) {
            if( wide <= largest && place( order, static_cast<std::uint16_t>( wide ),
                                          static_cast<std::uint16_t>( side ) ) ) {
                width = static_cast<std::uint16_t>( wide );
                height = static_cast<std::uint16_t>( side );
                break;
            }
        }
    }
    if( width == 0 ) {
        return std::nullopt;
    }
    // Placed again at the size chosen: a failed larger try moved them.
    static_cast<void>( place( order, width, height ) );

    BakedFont baked;
    baked.width = width;
    baked.height = height;
    baked.glyphs = glyphs.size();
    baked.coverage.assign( std::size_t{ width } * height, 0 );
    for( const Rendered &glyph : glyphs ) {
        for( std::uint16_t row = 0; row < glyph.height; ++row ) {
            std::ranges::copy_n(
                glyph.coverage.begin() + std::ptrdiff_t{ row } * glyph.width, glyph.width,
                baked.coverage.begin() + ( std::ptrdiff_t{ glyph.y } + row ) * width + glyph.x );
        }
    }

    const FontMetrics metrics = fonts.metrics();
    const int base = metrics.ascender;
    std::string &text = baked.descriptor;
    text = std::format( "info face=\"baked\" size={} bold=0 italic=0 charset=\"\" unicode=1 "
                        "stretchH=100 smooth=1 aa=1 padding=0,0,0,0 spacing=1,1\n",
                        pixels );
    text += std::format( "common lineHeight={} base={} scaleW={} scaleH={} pages=1 packed=0\n",
                         metrics.cell_height, base, width, height );
    text += std::format( "page id=0 file=\"{}\"\n", page_file );
    text += std::format( "chars count={}\n", glyphs.size() );
    for( const Rendered &glyph : glyphs ) {
        text +=
            std::format( "char id={} x={} y={} width={} height={} xoffset={} yoffset={} "
                         "xadvance={} page=0 chnl=15\n",
                         static_cast<std::uint32_t>( glyph.code ), glyph.x, glyph.y, glyph.width,
                         glyph.height, glyph.left, base - glyph.top, glyph.advance );
    }
    return baked;
}

} // namespace sq::font
