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
    wrapped_inner_ = -1.0F;
    invalidate_layout();
}

void Card::set_lines( std::vector<std::string> lines )
{
    lines_ = std::move( lines );
    wrapped_inner_ = -1.0F;
    invalidate_layout();
}

void Card::wrap_for( Painter &painter, float inner, const FontResource *font ) const
{
    if( inner == wrapped_inner_ && font == wrapped_font_ ) {
        return;
    }
    wrapped_inner_ = inner;
    wrapped_font_ = font;
    wrapped_title_ =
        title_.empty() ? std::vector<std::string>{} : wrap_text( painter, title_, inner, font );
    wrapped_lines_.clear();
    for( const std::string &paragraph : lines_ ) {
        wrapped_lines_.push_back( wrap_text( painter, paragraph, inner, font ) );
    }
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

void Card::set_picture( DrawablePtr picture, float size )
{
    picture_ = std::move( picture );
    picture_size_ = std::max( 0.0F, size );
    invalidate_layout();
}

float Card::picture_side( const Skin &skin ) const noexcept
{
    if( !picture_ ) {
        return 0.0F;
    }
    return picture_size_ > 0.0F ? picture_size_ : skin.minimum_touch_size;
}

float Card::height_at( Painter &painter, const Skin &skin, float width ) const
{
    const CardStyle &style = skin.card_style( style_ );
    const FontResource *font = style.font.get();
    const float side = picture_side( skin );
    const float beside = side > 0.0F ? side + style.padding : 0.0F;
    const float inner = std::max( 1.0F, width - ( 2.0F * style.padding ) - beside );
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
    return std::max(
        { skin.minimum_touch_size, height + style.padding, side + ( 2.0F * style.padding ) } );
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
    const float side = picture_side( skin );
    const float beside = side > 0.0F ? side + style.padding : 0.0F;
    return { widest + ( 2.0F * style.padding ) + beside,
             height_at( painter, skin, std::numeric_limits<float>::infinity() ) };
}

float Card::height_for_width( Painter &painter, const Skin &skin, float width ) const
{
    return height_at( painter, skin, width );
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
    const float side = picture_side( skin );
    const float beside = side > 0.0F ? side + style.padding : 0.0F;
    const float inner = std::max( 1.0F, width() - ( 2.0F * style.padding ) - beside );
    const float line = painter.measure_text( "M", font ).height;
    painter.push_clip( bounds_of( *this, x, y ) );
    if( picture_ ) {
        picture_->draw( painter, { x + style.padding, y + style.padding, side, side } );
    }
    const float text_x = x + style.padding + beside;
    float at = y + style.padding;
    // Wrapped once for its width and font, not every frame.
    wrap_for( painter, inner, font );
    for( const std::string &part : wrapped_title_ ) {
        painter.draw_text( part, text_x, at, font, style.title );
        at += line;
    }
    for( const std::vector<std::string> &paragraph : wrapped_lines_ ) {
        at += style.spacing;
        for( const std::string &part : paragraph ) {
            painter.draw_text( part, text_x, at, font, style.text );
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
