module sq.gui;

import std;

namespace sq::gui
{

// The helpers below were an anonymous namespace in the
// original single translation unit; they are shared now.
using namespace detail;

Label::Label( std::string text )
    : text_( std::move( text ) )
{
    set_touchable( false );
}

void Label::set_text( std::string_view text )
{
    text_.assign( text );
    invalidate_layout();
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
    return static_cast<float>( wrap_text( painter, text_, width, font ).size() ) *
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
        for( const std::string &part : wrap_text( painter, text_, width(), font ) ) {
            painter.draw_text( part, x, at, font, color );
            at += line;
        }
        return;
    }
    if( overflow_ == TextOverflow::ellipsis &&
        painter.measure_text( text_, font ).width > width() ) {
        // Whole characters off the end (not into a UTF-8 sequence) until the
        // rest and "…" fit.
        std::string cut = text_;
        std::string shown = "…";
        while( !cut.empty() ) {
            while( !cut.empty() && ( static_cast<unsigned char>( cut.back() ) & 0xC0U ) == 0x80U ) {
                cut.pop_back(); // a UTF-8 sequence's continuation bytes
            }
            if( !cut.empty() ) {
                cut.pop_back(); // and its first
            }
            shown = cut + "…";
            if( painter.measure_text( shown, font ).width <= width() ) {
                break;
            }
        }
        painter.draw_text( shown, x, y, font, color );
        return;
    }
    painter.draw_text( text_, x, y, font, color );
}

} // namespace sq::gui
