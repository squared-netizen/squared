module sq.gui;

import std;

namespace sq::gui
{

ScaledPainter::ScaledPainter( Painter &target ) noexcept
    : target_( target )
{}

ScaledPainter::ScaledPainter( Painter &target, graphics::GlyphLayout &kept ) noexcept
    : target_( target )
    , glyphs_( &kept )
{}

void ScaledPainter::set_transform( float offset_x, float offset_y, float scale ) noexcept
{
    offset_x_ = offset_x;
    offset_y_ = offset_y;
    if( scale > 0.0F && std::isfinite( scale ) ) {
        scale_ = scale;
    }
}

Rectangle ScaledPainter::map( const Rectangle &rectangle ) const noexcept
{
    return { offset_x_ + ( rectangle.x * scale_ ), offset_y_ + ( rectangle.y * scale_ ),
             rectangle.width * scale_, rectangle.height * scale_ };
}

Size ScaledPainter::measure_text( std::string_view text )
{
    return target_.measure_text( text );
}

Size ScaledPainter::measure_text( std::string_view text, const FontResource *font )
{
    return target_.measure_text( text, font != nullptr ? font : target_.default_font() );
}

const FontResource *ScaledPainter::default_font() const noexcept
{
    return target_.default_font();
}

void ScaledPainter::fill_rectangle( const Rectangle &rectangle, graphics::Color color )
{
    target_.fill_rectangle( map( rectangle ), color );
}

void ScaledPainter::stroke_rectangle( const Rectangle &rectangle, graphics::Color color,
                                      float thickness )
{
    target_.stroke_rectangle( map( rectangle ), color, thickness * scale_ );
}

void ScaledPainter::draw_region( const graphics::TextureRegion &region, const Rectangle &rectangle,
                                 graphics::Color color )
{
    target_.draw_region( region, map( rectangle ), color );
}

void ScaledPainter::draw_text( std::string_view text, float x, float y, graphics::Color color )
{
    if( const FontResource *font = target_.default_font() ) {
        draw_text( text, x, y, font, color );
        return;
    }
    const Rectangle at = map( { x, y, 0.0F, 0.0F } );
    target_.draw_text( text, at.x, at.y, color );
}

void ScaledPainter::draw_text( std::string_view text, float x, float y, const FontResource *font,
                               graphics::Color color )
{
    if( font == nullptr ) {
        font = target_.default_font(); // null is the default, drawn to scale like any other
    }
    const graphics::BitmapFont *bitmap = font != nullptr ? font->bitmap_font() : nullptr;
    if( bitmap == nullptr || !bitmap->valid() ) {
        const Rectangle at = map( { x, y, 0.0F, 0.0F } );
        target_.draw_text( text, at.x, at.y, font, color );
        return;
    }
    glyphs_->clear();
    if( !glyphs_->set_text( *bitmap, text ).has_value() ) {
        return; // an error: what the target would draw is nothing too
    }
    for( const graphics::GlyphPlacement &glyph : glyphs_->glyphs() ) {
        const graphics::TextureRegion region = font->glyph_region( glyph );
        if( region.valid() ) {
            target_.draw_region(
                region, map( { x + glyph.x, y + glyph.y, glyph.width, glyph.height } ), color );
        }
    }
}

void ScaledPainter::push_clip( const Rectangle &rectangle )
{
    target_.push_clip( map( rectangle ) );
}

void ScaledPainter::pop_clip()
{
    target_.pop_clip();
}

} // namespace sq::gui
