module sq.gui;

import sq.app;
import std;

namespace sq::gui
{

using namespace detail;

Card::Card( std::string title, Callback callback )
    : title_( std::move( title ) )
    , callback_( std::move( callback ) )
{}

void Card::set_title( std::string title )
{
    title_ = std::move( title );
    invalidate_layout();
}

void Card::set_lines( std::vector<std::string> lines )
{
    lines_ = std::move( lines );
    invalidate_layout();
}

void Card::set_on_click( Callback callback )
{
    callback_ = std::move( callback );
}

void Card::set_style( std::string style )
{
    style_ = std::move( style );
    invalidate_layout();
}

float Card::height_at( Painter &painter, const Skin &skin, float width ) const
{
    const CardStyle &style = skin.card_style( style_ );
    const FontResource *font = style.font.get();
    const float inner = std::max( 1.0F, width - ( 2.0F * style.padding ) );
    const float line = painter.measure_text( "M", font ).height;
    float height = style.padding;
    if( !title_.empty() ) {
        height += static_cast<float>( wrap_text( painter, title_, inner, font ).size() ) * line;
    }
    for( const std::string &paragraph : lines_ ) {
        height +=
            style.spacing +
            ( static_cast<float>( wrap_text( painter, paragraph, inner, font ).size() ) * line );
    }
    return std::max( skin.minimum_touch_size, height + style.padding );
}

Size Card::minimum_size( Painter &painter, const Skin &skin ) const
{
    return { skin.minimum_touch_size, preferred_size( painter, skin ).height };
}

Size Card::preferred_size( Painter &painter, const Skin &skin ) const
{
    const CardStyle &style = skin.card_style( style_ );
    const FontResource *font = style.font.get();
    float widest = painter.measure_text( title_, font ).width;
    for( const std::string &paragraph : lines_ ) {
        widest = std::max( widest, painter.measure_text( paragraph, font ).width );
    }
    const float one_line = widest + ( 2.0F * style.padding );
    // Not laid out yet: each paragraph on one line, until its width is known.
    const float height = width() > 0.0F
                             ? height_at( painter, skin, width() )
                             : height_at( painter, skin, std::numeric_limits<float>::infinity() );
    return { one_line, height };
}

void Card::layout( Painter &painter, const Skin &skin )
{
    // Wrapped to another height than it asked for (one line each, or what the
    // last layout made): its parent lays it out again, next frame (from here,
    // the parent's own layout would undo it).
    const float made = height_at( painter, skin, width() );
    const float asked =
        laid_out_ ? height_ : height_at( painter, skin, std::numeric_limits<float>::infinity() );
    relayout_ = made != asked;
    height_ = made;
    laid_out_ = true;
}

void Card::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    if( relayout_ ) {
        relayout_ = false;
        invalidate_layout();
    }
}

void Card::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const CardStyle &style = skin.card_style( style_ );
    const FontResource *font = style.font.get();
    const DrawablePtr background = pressed_ && style.pressed ? style.pressed : style.normal;
    if( background ) {
        background->draw( painter, bounds_of( *this, x, y ) );
    }
    if( focused_ && focus_visible( *this ) ) {
        painter.stroke_rectangle( bounds_of( *this, x, y ), skin.accent, 2.0F );
    }
    const float inner = std::max( 1.0F, width() - ( 2.0F * style.padding ) );
    const float line = painter.measure_text( "M", font ).height;
    painter.push_clip( bounds_of( *this, x, y ) );
    float at = y + style.padding;
    if( !title_.empty() ) {
        for( const std::string &part : wrap_text( painter, title_, inner, font ) ) {
            painter.draw_text( part, x + style.padding, at, font, style.title );
            at += line;
        }
    }
    for( const std::string &paragraph : lines_ ) {
        at += style.spacing;
        for( const std::string &part : wrap_text( painter, paragraph, inner, font ) ) {
            painter.draw_text( part, x + style.padding, at, font, style.text );
            at += line;
        }
    }
    painter.pop_clip();
}

bool Card::pointer_event( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    const bool inside = contains( event.x, event.y );
    switch( event.action ) {
        case PointerAction::down:
            pressed_ = inside;
            return pressed_;
        case PointerAction::move:
            return pressed_;
        case PointerAction::up: {
            const bool clicked = pressed_ && inside;
            pressed_ = false;
            if( clicked && callback_ ) {
                callback_();
            }
            return clicked;
        }
        case PointerAction::cancel:
            pressed_ = false;
            return false;
    }
    return false;
}

bool Card::key_down( app::Key key, app::KeyModifiers )
{
    if( !enabled() || ( key != app::Key::enter && key != app::Key::space ) ) {
        return false;
    }
    if( callback_ ) {
        callback_();
    }
    return true;
}

bool Card::focusable() const noexcept
{
    return enabled();
}

void Card::focus_changed( bool focused )
{
    focused_ = focused;
}

} // namespace sq::gui
