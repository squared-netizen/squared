module sq.gui;

import std;

namespace sq::gui
{

// The helpers below were an anonymous namespace in the
// original single translation unit; they are shared now.
using namespace detail;

namespace
{

[[nodiscard]] bool continues( char c ) noexcept
{
    return ( static_cast<unsigned char>( c ) & 0xC0U ) == 0x80U; // inside a UTF-8 sequence
}

} // namespace

std::size_t ellipsis_fit( Painter &painter, std::string_view text, float width,
                          const FontResource *font )
{
    if( painter.measure_text( text, font ).width <= width ) {
        return text.size();
    }
    const float room = width - painter.measure_text( "…", font ).width;
    // The longest start that fits in the room left: `fits` always does (or
    // is empty), `over` never does; both end at a character.
    std::size_t fits = 0;
    std::size_t over = text.size();
    while( over - fits > 1 ) {
        std::size_t mid = fits + ( ( over - fits ) / 2 );
        while( mid > fits && continues( text[mid] ) ) {
            --mid;
        }
        if( mid == fits ) {
            mid = fits + 1;
            while( mid < over && continues( text[mid] ) ) {
                ++mid;
            }
            if( mid >= over ) {
                break; // one character between them, and it does not fit
            }
        }
        if( painter.measure_text( text.substr( 0, mid ), font ).width <= room ) {
            fits = mid;
        } else {
            over = mid;
        }
    }
    return fits;
}

Label::Label( std::string text )
    : text_( std::move( text ) )
{
    set_touchable( false );
}

void Label::set_text( std::string_view text )
{
    text_.assign( text );
    wrapped_width_ = -1.0F;
    invalidate_layout();
}

const WrappedText &Label::wrapped( Painter &painter, float width, const FontResource *font ) const
{
    if( width != wrapped_width_ || font != wrapped_font_ ) {
        wrapped_.clear();
        wrapped_.add( painter, text_, width, font );
        wrapped_width_ = width;
        wrapped_font_ = font;
    }
    return wrapped_;
}

void Label::set_style( std::string style )
{
    style_ = std::move( style );
    invalidate_layout();
}

void Label::set_overflow( TextOverflow overflow )
{
    overflow_ = overflow;
    invalidate_layout();
}

Size Label::minimum_size( Painter &painter, const Skin &skin ) const
{
    const FontResource *font = skin.label_style( style_ ).font.get();
    switch( overflow_ ) {
        case TextOverflow::wrap:
            return { painter.measure_text( "M", font ).width,
                     preferred_size( painter, skin ).height };
        case TextOverflow::ellipsis:
            return painter.measure_text( "…", font );
        case TextOverflow::none:
            break;
    }
    return {};
}

float Label::height_for_width( Painter &painter, const Skin &skin, float width ) const
{
    if( overflow_ != TextOverflow::wrap ) {
        return preferred_size( painter, skin ).height;
    }
    const FontResource *font = skin.label_style( style_ ).font.get();
    return static_cast<float>( wrapped( painter, width, font ).size() ) *
           painter.measure_text( "M", font ).height;
}

Size Label::preferred_size( Painter &painter, const Skin &skin ) const
{
    const auto &style = skin.label_style( style_ );
    return painter.measure_text( text_, style.font.get() );
}

void Label::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const auto &style = skin.label_style( style_ );
    const FontResource *font = style.font.get();
    const sq::graphics::Color color =
        muted_ ? style.muted_text.value_or( skin.muted_text ) : style.text.value_or( skin.text );
    if( overflow_ == TextOverflow::wrap ) {
        const float line = painter.measure_text( "M", font ).height;
        float at = y;
        const WrappedText &lines = wrapped( painter, width(), font );
        for( std::size_t i = 0; i < lines.size(); ++i ) {
            painter.draw_text( lines.line( i ), x, at, font, color );
            at += line;
        }
        return;
    }
    if( overflow_ == TextOverflow::ellipsis ) {
        const std::size_t shown = ellipsis_fit( painter, text_, width(), font );
        if( shown < text_.size() ) {
            const std::string_view cut = std::string_view( text_ ).substr( 0, shown );
            painter.draw_text( cut, x, y, font, color );
            painter.draw_text( "…", x + painter.measure_text( cut, font ).width, y, font, color );
            return;
        }
    }
    painter.draw_text( text_, x, y, font, color );
}

} // namespace sq::gui
