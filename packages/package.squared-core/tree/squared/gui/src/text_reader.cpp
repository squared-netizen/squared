module sq.gui;

import std;

namespace sq::gui
{

namespace
{

[[nodiscard]] Rectangle common( const Rectangle &a, const Rectangle &b ) noexcept
{
    const float left = std::max( a.x, b.x );
    const float top = std::max( a.y, b.y );
    const float right = std::min( a.x + a.width, b.x + b.width );
    const float bottom = std::min( a.y + a.height, b.y + b.height );
    return { left, top, std::max( 0.0F, right - left ), std::max( 0.0F, bottom - top ) };
}

} // namespace

Rectangle TextReader::shown( const Rectangle &rectangle ) const noexcept
{
    return clips_.empty() ? rectangle : common( rectangle, clips_.back() );
}

Size TextReader::measure_text( std::string_view text )
{
    return measures_->measure_text( text );
}

Size TextReader::measure_text( std::string_view text, const FontResource *font )
{
    return measures_->measure_text( text, font );
}

const FontResource *TextReader::default_font() const noexcept
{
    return measures_->default_font();
}

void TextReader::fill_rectangle( const Rectangle &rectangle, graphics::Color color )
{
    // All but opaque hides nothing: a scrim leaves what is under it readable.
    constexpr float opaque = 0.99F;
    if( color.alpha < opaque ) {
        return;
    }
    const Rectangle over = shown( rectangle );
    std::erase_if( texts_, [&over]( const Text &text ) {
        const float x = text.area.x + text.area.width / 2.0F;
        const float y = text.area.y + text.area.height / 2.0F;
        return x >= over.x && x < over.x + over.width && y >= over.y && y < over.y + over.height;
    } );
}

void TextReader::stroke_rectangle( const Rectangle & /*rectangle*/, graphics::Color /*color*/,
                                   float /*thickness*/ )
{}

void TextReader::draw_region( const graphics::TextureRegion & /*region*/,
                              const Rectangle & /*rectangle*/, graphics::Color /*color*/ )
{}

void TextReader::draw_text( std::string_view text, float x, float y, graphics::Color color )
{
    draw_text( text, x, y, nullptr, color );
}

void TextReader::draw_text( std::string_view text, float x, float y, const FontResource *font,
                            graphics::Color color )
{
    if( color.alpha <= 0.0F ) {
        return;
    }
    const Size size = measures_->measure_text( text, font );
    const Rectangle area = shown( { x, y, size.width, size.height } );
    if( area.width > 0.0F && area.height > 0.0F ) {
        texts_.push_back( { .text = std::string( text ), .area = area } );
    }
}

void TextReader::push_clip( const Rectangle &rectangle )
{
    clips_.push_back( shown( rectangle ) );
}

void TextReader::pop_clip()
{
    if( !clips_.empty() ) {
        clips_.pop_back();
    }
}

} // namespace sq::gui
