// A grid of cells painted: a terminal's screen, nvim's, or a tui program's.
// Backgrounds a run of one colour at a time, then the glyphs from the atlas,
// then underlines and lines through: the painter's batch changes texture as
// little as it can. From sqterm's cell painter (2026-12-08), moved into
// squared (docs/design/cell-view.md at the repository's root).

module sq.code;

import std;

namespace sq::code
{

namespace
{

[[nodiscard]] graphics::Color color_of( term::Rgb c ) noexcept
{
    return { .red = static_cast<float>( c.r ) / 255.0F,
             .green = static_cast<float>( c.g ) / 255.0F,
             .blue = static_cast<float>( c.b ) / 255.0F,
             .alpha = 1.0F };
}

[[nodiscard]] graphics::Color mix( graphics::Color a, graphics::Color b, float t ) noexcept
{
    return { .red = a.red + ( ( b.red - a.red ) * t ),
             .green = a.green + ( ( b.green - a.green ) * t ),
             .blue = a.blue + ( ( b.blue - a.blue ) * t ),
             .alpha = 1.0F };
}

/// A cell's colours as drawn: the place's for the defaults, swapped for
/// inverse, a block cursor's cell in the cursor colour, faint halfway to the
/// background, concealed as the background.
struct Colors
{
        graphics::Color foreground;
        graphics::Color background;
        bool default_background = true;
};

[[nodiscard]] Colors colors_of( const term::Cell &cell, bool block_cursor,
                                const CellPlace &place ) noexcept
{
    Colors out{
        .foreground =
            cell.flags.default_foreground ? place.foreground : color_of( cell.foreground ),
        .background =
            cell.flags.default_background ? place.background : color_of( cell.background ),
        .default_background = cell.flags.default_background,
    };
    if( block_cursor ) {
        out.background = place.cursor;
        out.foreground = place.background;
        out.default_background = false;
    } else if( cell.attributes.inverse ) {
        std::swap( out.foreground, out.background );
        out.default_background = false;
    }
    if( cell.attributes.faint ) {
        out.foreground = mix( out.foreground, out.background, 0.5F );
    }
    if( cell.attributes.conceal ) {
        out.foreground = out.background;
    }
    return out;
}

[[nodiscard]] bool drawn( const term::Cell &cell ) noexcept
{
    return !cell.flags.wide_tail && cell.code > U' ' && !cell.attributes.conceal;
}

[[nodiscard]] font::GlyphStyle style_of( const term::Cell &cell ) noexcept
{
    return { .bold = cell.attributes.bold, .italic = cell.attributes.italic };
}

} // namespace

void prepare_cells( CodeGlyphs &glyphs, const CellRows &rows )
{
    if( rows.row == nullptr ) {
        return;
    }
    for( int pass = 0; pass < 2; ++pass ) {
        const std::uint32_t generation = glyphs.generation();
        for( std::uint16_t r = 0; r < rows.rows; ++r ) {
            for( const term::Cell &cell : rows.row( rows.source, r ) ) {
                if( drawn( cell ) ) {
                    static_cast<void>( glyphs.glyph( cell.code, style_of( cell ) ) );
                }
            }
        }
        if( glyphs.generation() == generation ) {
            break;
        }
    }
    glyphs.upload();
}

void paint_cells( gui::Painter &painter, CodeGlyphs &glyphs, const CellRows &rows,
                  const CellPlace &place, const CellCursor &cursor, CellsBetween between,
                  void *between_context )
{
    if( rows.row == nullptr || place.cell_width <= 0.0F || place.cell_height <= 0.0F ) {
        return;
    }
    const float cell_w = place.cell_width;
    const float cell_h = place.cell_height;
    const auto block_at = [&]( std::uint16_t c, std::uint16_t r ) {
        return cursor.shown && cursor.shape == CellCursor::Shape::block && c == cursor.column &&
               r == cursor.row;
    };
    const auto line_of = [&]( std::uint16_t r ) {
        std::span<const term::Cell> line = rows.row( rows.source, r );
        return line.first( std::min<std::size_t>( line.size(), rows.columns ) );
    };

    // 1. Backgrounds, a run of one colour at a time.
    for( std::uint16_t r = 0; r < rows.rows; ++r ) {
        const auto line = line_of( r );
        const float y = place.y + ( static_cast<float>( r ) * cell_h );
        std::size_t c = 0;
        while( c < line.size() ) {
            const auto column = static_cast<std::uint16_t>( c );
            const Colors first = colors_of( line[c], block_at( column, r ), place );
            std::size_t end = c + 1;
            while( end < line.size() ) {
                const Colors next =
                    colors_of( line[end], block_at( static_cast<std::uint16_t>( end ), r ), place );
                if( next.default_background != first.default_background ||
                    next.background.red != first.background.red ||
                    next.background.green != first.background.green ||
                    next.background.blue != first.background.blue ) {
                    break;
                }
                ++end;
            }
            if( !first.default_background ) {
                const float x = place.x + ( static_cast<float>( c ) * cell_w );
                painter.fill_rectangle( { x, y, static_cast<float>( end - c ) * cell_w, cell_h },
                                        first.background );
            }
            c = end;
        }
    }

    if( between != nullptr ) {
        between( between_context );
    }

    // 2. Glyphs, from the atlas.
    const font::FontMetrics metrics = glyphs.metrics();
    const graphics::Texture &texture = glyphs.texture();
    const float scale = place.scale;
    for( std::uint16_t r = 0; r < rows.rows; ++r ) {
        const auto line = line_of( r );
        const float y = place.y + ( static_cast<float>( r ) * cell_h );
        for( std::size_t c = 0; c < line.size(); ++c ) {
            const term::Cell &cell = line[c];
            if( !drawn( cell ) ) {
                continue;
            }
            const std::optional<font::AtlasGlyph> glyph =
                glyphs.glyph( cell.code, style_of( cell ) );
            if( !glyph || glyph->width == 0 || glyph->height == 0 ) {
                continue;
            }
            const graphics::TextureRegion region( texture, glyph->x, glyph->y, glyph->width,
                                                  glyph->height, false );
            const float x = place.x + ( static_cast<float>( c ) * cell_w );
            // A glyph wider than its cell (a Nerd Font icon: a whole em, the
            // cell about 0.6 of one) is drawn smaller to fit it, about the
            // same middle; the rest as they are.
            const float fit =
                static_cast<int>( glyph->advance ) > static_cast<int>( metrics.cell_width )
                    ? static_cast<float>( metrics.cell_width ) /
                          static_cast<float>( glyph->advance )
                    : 1.0F;
            const float height = static_cast<float>( glyph->height ) * fit;
            const float middle = static_cast<float>( metrics.ascender - glyph->top ) +
                                 ( static_cast<float>( glyph->height ) * 0.5F );
            const gui::Rectangle at{
                x + ( static_cast<float>( glyph->left ) * fit / scale ),
                y + ( ( middle - ( height * 0.5F ) ) / scale ),
                static_cast<float>( glyph->width ) * fit / scale,
                height / scale,
            };
            painter.draw_region(
                region, at,
                colors_of( cell, block_at( static_cast<std::uint16_t>( c ), r ), place )
                    .foreground );
        }
    }

    // 3. Underlines and lines through.
    const float thickness =
        std::max( 1.0F, static_cast<float>( metrics.underline_thickness ) ) / scale;
    // underline_position is below the baseline (positive is down): added to
    // the ascender, not taken from it (taken, the line ran through the
    // letters, like a line through).
    const float under = static_cast<float>( metrics.ascender + metrics.underline_position ) / scale;
    for( std::uint16_t r = 0; r < rows.rows; ++r ) {
        const auto line = line_of( r );
        const float y = place.y + ( static_cast<float>( r ) * cell_h );
        for( std::size_t c = 0; c < line.size(); ++c ) {
            const term::Cell &cell = line[c];
            if( !cell.attributes.underline && !cell.attributes.crossed_out ) {
                continue;
            }
            const float x = place.x + ( static_cast<float>( c ) * cell_w );
            const graphics::Color ink =
                colors_of( cell, block_at( static_cast<std::uint16_t>( c ), r ), place ).foreground;
            if( cell.attributes.underline ) {
                painter.fill_rectangle(
                    { x, y + std::min( under, cell_h - thickness ), cell_w, thickness }, ink );
            }
            if( cell.attributes.crossed_out ) {
                painter.fill_rectangle( { x, y + ( cell_h * 0.5F ), cell_w, thickness }, ink );
            }
        }
    }

    // 4. A bar cursor, over the cell (a block was drawn with the cells).
    if( cursor.shown && cursor.shape != CellCursor::Shape::block && cursor.row < rows.rows ) {
        const float share =
            static_cast<float>( std::clamp<int>( cursor.percent, 1, 100 ) ) / 100.0F;
        const float x = place.x + ( static_cast<float>( cursor.column ) * cell_w );
        const float y = place.y + ( static_cast<float>( cursor.row ) * cell_h );
        const float least = 1.0F / scale; // a pixel at the least
        if( cursor.shape == CellCursor::Shape::vertical ) {
            painter.fill_rectangle( { x, y, std::max( least, cell_w * share ), cell_h },
                                    place.cursor );
        } else {
            const float h = std::max( least, cell_h * share );
            painter.fill_rectangle( { x, y + cell_h - h, cell_w, h }, place.cursor );
        }
    }
}

} // namespace sq::code
