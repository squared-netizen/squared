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
    wrapped_title_.clear();
    if( !title_.empty() ) {
        wrapped_title_.add( painter, title_, inner, font );
    }
    wrapped_lines_.clear();
    paragraph_ends_.clear();
    for( const std::string &paragraph : lines_ ) {
        wrapped_lines_.add( painter, paragraph, inner, font );
        paragraph_ends_.push_back( wrapped_lines_.size() );
    }
}

void Card::set_actions( std::vector<std::string> actions )
{
    actions_ = std::move( actions );
    action_rects_.clear();
    actions_width_ = -1.0F;
    pressed_action_ = -1;
    invalidate_layout();
}

void Card::set_action_styles( std::vector<std::string> styles )
{
    action_styles_ = std::move( styles );
}

Rectangle Card::action_bounds( std::size_t index ) const noexcept
{
    if( index >= action_rects_.size() ) {
        return {};
    }
    const Rectangle &r = action_rects_[index];
    return { actions_left_ + r.x, actions_top_ + r.y, r.width, r.height };
}

float Card::place_actions( Painter &painter, const Skin &skin, float inner ) const
{
    if( actions_.empty() ) {
        return 0.0F;
    }
    const ButtonStyle &button = skin.button_style( "default" );
    const float high = std::max( skin.minimum_touch_size, button.minimum_height );
    const float gap = skin.spacing;
    if( inner != actions_width_ || action_rects_.size() != actions_.size() ) {
        actions_width_ = inner;
        action_rects_.clear();
        float x = 0.0F;
        float y = 0.0F;
        for( const std::string &label : actions_ ) {
            const float wide = std::min(
                inner, std::max( high, painter.measure_text( label, button.font.get() ).width +
                                           ( 2.0F * button.horizontal_padding ) ) );
            if( x > 0.0F && x + wide > inner ) {
                x = 0.0F;
                y += high + gap;
            }
            action_rects_.push_back( { x, y, wide, high } );
            x += wide + gap;
        }
    }
    // Kept relative to their first row; paint() places that row.
    float bottom = 0.0F;
    for( const Rectangle &r : action_rects_ ) {
        bottom = std::max( bottom, r.y + r.height );
    }
    return bottom;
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
    if( std::isfinite( inner ) && inner == wrapped_inner_ && font == wrapped_font_ ) {
        // The lines kept for this width, as paint uses.
        height += static_cast<float>( wrapped_title_.size() ) * line;
        height += ( static_cast<float>( paragraph_ends_.size() ) * style.spacing ) +
                  ( static_cast<float>( wrapped_lines_.size() ) * line );
    } else {
        // Another width (a layout trying one, the preferred size's unwrapped
        // one): the lines counted, none made, so measuring allocates nothing.
        if( !title_.empty() ) {
            height +=
                static_cast<float>( wrapped_line_count( painter, title_, inner, font ) ) * line;
        }
        for( const std::string &paragraph : lines_ ) {
            height +=
                style.spacing +
                ( static_cast<float>( wrapped_line_count( painter, paragraph, inner, font ) ) *
                  line );
        }
    }
    if( !actions_.empty() && std::isfinite( inner ) ) {
        height += style.spacing + place_actions( painter, skin, inner );
    } else if( !actions_.empty() ) {
        height += style.spacing + std::max( skin.minimum_touch_size,
                                            skin.button_style( "default" ).minimum_height );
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
    for( std::size_t i = 0; i < wrapped_title_.size(); ++i ) {
        painter.draw_text( wrapped_title_.line( i ), text_x, at, font, style.title );
        at += line;
    }
    std::size_t next = 0;
    for( const std::size_t end : paragraph_ends_ ) {
        at += style.spacing;
        for( ; next < end; ++next ) {
            painter.draw_text( wrapped_lines_.line( next ), text_x, at, font, style.text );
            at += line;
        }
    }
    if( !actions_.empty() ) {
        // The action buttons, under the lines: the skin's default
        // button, so they read as buttons on the card.
        at += style.spacing;
        static_cast<void>( place_actions( painter, skin, inner ) );
        const float base_x = text_x - x;
        const float base_y = at - y;
        for( std::size_t i = 0; i < action_rects_.size(); ++i ) {
            const ButtonStyle &button =
                skin.button_style( i < action_styles_.size() && !action_styles_[i].empty()
                                       ? std::string_view( action_styles_[i] )
                                       : std::string_view( "default" ) );
            const Rectangle &r = action_rects_[i];
            const Rectangle at_card{ base_x + r.x, base_y + r.y, r.width, r.height };
            const Rectangle on_stage{ x + at_card.x, y + at_card.y, r.width, r.height };
            const DrawablePtr &bg =
                static_cast<std::ptrdiff_t>( i ) == pressed_action_ && button.pressed
                    ? button.pressed
                    : button.normal;
            if( bg ) {
                bg->draw( painter, on_stage );
            } else {
                painter.stroke_rectangle( on_stage, skin.accent, 1.0F );
            }
            const Size text = painter.measure_text( actions_[i], button.font.get() );
            painter.draw_text( actions_[i], on_stage.x + ( ( r.width - text.width ) * 0.5F ),
                               on_stage.y + ( ( r.height - text.height ) * 0.5F ),
                               button.font.get(), button.text );
        }
        actions_left_ = base_x;
        actions_top_ = base_y;
    }
    painter.pop_clip();
}

bool Card::pointer_event( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    const bool inside = contains( event.x, event.y );
    // Which action's button is under the pointer (-1: none).
    const auto action_at = [&]() -> std::ptrdiff_t {
        for( std::size_t i = 0; i < action_rects_.size(); ++i ) {
            const Rectangle &r = action_rects_[i];
            const float ax = actions_left_ + r.x;
            const float ay = actions_top_ + r.y;
            if( event.x >= ax && event.x < ax + r.width && event.y >= ay &&
                event.y < ay + r.height ) {
                return static_cast<std::ptrdiff_t>( i );
            }
        }
        return -1;
    };
    switch( event.action ) {
        case PointerAction::down:
            pressed_action_ = inside ? action_at() : -1;
            // A card with no tap of its own (only its actions) is not
            // pressed: it would look like a button that does nothing.
            pressed_ = inside && pressed_action_ < 0 && callback_ != nullptr;
            return pressed_ || pressed_action_ >= 0;
        case PointerAction::move:
            return pressed_ || pressed_action_ >= 0;
        case PointerAction::up: {
            if( pressed_action_ >= 0 ) {
                const std::ptrdiff_t was = pressed_action_;
                pressed_action_ = -1;
                if( inside && action_at() == was && action_ != nullptr ) {
                    action_( action_context_, static_cast<std::size_t>( was ) );
                    return true;
                }
                return false;
            }
            const bool clicked = pressed_ && inside;
            pressed_ = false;
            if( clicked && callback_ ) {
                callback_();
            }
            return clicked;
        }
        case PointerAction::cancel:
            pressed_ = false;
            pressed_action_ = -1;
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
