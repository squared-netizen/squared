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

/// Shelves, tallest first (`order`), a texel apart: true when all fit `width` by `height`.
bool place( std::span<BakedGlyph> glyphs, std::span<const std::uint16_t> order, std::uint16_t width,
            std::uint16_t height ) noexcept
{
    constexpr int gap = 1;
    int x = gap;
    int y = gap;
    int shelf = 0;
    for( const std::uint16_t at : order ) {
        BakedGlyph &glyph = glyphs[at];
        if( glyph.width == 0 || glyph.height == 0 ) {
            continue;
        }
        if( x + glyph.width + gap > width ) {
            x = gap;
            y += shelf + gap;
            shelf = 0;
        }
        if( x + glyph.width + gap > width || y + glyph.height + gap > height ) {
            return false;
        }
        glyph.x = static_cast<std::uint16_t>( x );
        glyph.y = static_cast<std::uint16_t>( y );
        x += glyph.width + gap;
        shelf = std::max<int>( shelf, glyph.height );
    }
    return true;
}

} // namespace

std::span<const CodeRange> interface_codes() noexcept
{
    return interface_ranges;
}

FontBaker::FontBaker( FontSet &fonts, std::span<const CodeRange> codes, std::uint16_t pixels,
                      std::uint16_t largest )
    : fonts_( fonts )
    , codes_( codes )
    , largest_( largest )
{
    if( fonts.size() == 0 || pixels == 0 || codes.empty() ||
        !fonts.set_pixel_size( pixels ).has_value() ) {
        codes_ = {}; // nothing to do, and nothing to take
        return;
    }
    baked_.pixels = pixels;
    baked_.line_height = fonts.metrics().cell_height;
    baked_.base = fonts.metrics().ascender;
    next_ = codes.front().first;
    std::size_t most = 0;
    for( const CodeRange range : codes ) {
        most += range.last >= range.first ? std::size_t{ range.last - range.first } + 1 : 0;
    }
    most = std::min<std::size_t>( most, std::numeric_limits<std::uint16_t>::max() );
    baked_.glyphs.reserve( most );
    inked_.reserve( most );
}

void FontBaker::render_next()
{
    const CodeRange range = codes_[range_];
    const char32_t code = next_;
    // The next one: in this range, or the next range's first.
    if( code >= range.last ) {
        ++range_;
        next_ = range_ < codes_.size() ? codes_[range_].first : 0;
    } else {
        ++next_;
    }
    if( code > range.last || baked_.glyphs.size() == baked_.glyphs.capacity() ) {
        return;
    }
    const std::optional<GlyphBitmap> bitmap = fonts_.render( code, {} );
    if( !bitmap ) {
        return;
    }
    inked_.push_back( static_cast<std::uint32_t>( ink_.size() ) );
    for( std::uint16_t row = 0; row < bitmap->height; ++row ) {
        ink_.append_range( bitmap->row( row ) );
    }
    baked_.glyphs.push_back( { .code = code,
                               .width = bitmap->width,
                               .height = bitmap->height,
                               .x_offset = bitmap->left,
                               .y_offset = static_cast<std::int16_t>( baked_.base - bitmap->top ),
                               .advance = bitmap->advance } );
}

bool FontBaker::step( std::chrono::nanoseconds time )
{
    const auto started = std::chrono::steady_clock::now();
    while( range_ < codes_.size() ) {
        render_next();
        if( std::chrono::steady_clock::now() - started >= time ) {
            break;
        }
    }
    return range_ >= codes_.size();
}

std::optional<BakedFont> FontBaker::take()
{
    if( range_ < codes_.size() || baked_.glyphs.empty() ) {
        return std::nullopt;
    }
    std::vector<std::uint16_t> order( baked_.glyphs.size() );
    std::iota( order.begin(), order.end(), std::uint16_t{ 0 } );
    // Of one height, in their own order: the same page every time.
    std::ranges::sort( order, [this]( std::uint16_t a, std::uint16_t b ) {
        const std::uint16_t a_height = baked_.glyphs[a].height;
        const std::uint16_t b_height = baked_.glyphs[b].height;
        return a_height != b_height ? a_height > b_height : a < b;
    } );

    // The smallest page that holds them: square, or twice as wide as tall.
    // The first that fits is where they stay.
    for( std::uint32_t side = 64; side <= largest_ && baked_.width == 0; side *= 2 ) {
        for( const std::uint32_t wide : { side, side * 2 } ) {
            if( wide <= largest_ && place( baked_.glyphs, order, static_cast<std::uint16_t>( wide ),
                                           static_cast<std::uint16_t>( side ) ) ) {
                baked_.width = static_cast<std::uint16_t>( wide );
                baked_.height = static_cast<std::uint16_t>( side );
                break;
            }
        }
    }
    if( baked_.width == 0 ) {
        baked_ = {};
        return std::nullopt;
    }
    baked_.coverage.assign( std::size_t{ baked_.width } * baked_.height, 0 );
    for( std::size_t i = 0; i < baked_.glyphs.size(); ++i ) {
        const BakedGlyph &glyph = baked_.glyphs[i];
        for( std::uint16_t row = 0; row < glyph.height; ++row ) {
            std::copy_n( ink_.data() + inked_[i] + ( std::size_t{ row } * glyph.width ),
                         glyph.width,
                         baked_.coverage.data() +
                             ( ( std::size_t{ glyph.y } + row ) * baked_.width ) + glyph.x );
        }
    }
    ink_ = {};
    inked_ = {};
    return std::exchange( baked_, {} );
}

std::optional<BakedFont> bake( FontSet &fonts, std::span<const CodeRange> codes,
                               std::uint16_t pixels, std::uint16_t largest )
{
    FontBaker baker( fonts, codes, pixels, largest );
    while( !baker.step( std::chrono::nanoseconds::max() ) ) {
    }
    return baker.take();
}

} // namespace sq::font
