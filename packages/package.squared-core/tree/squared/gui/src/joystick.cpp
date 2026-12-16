module sq.gui;

import std;

namespace sq::gui
{

namespace
{

/// The knob's side, a share of the pad's shorter side.
constexpr float knob_share = 0.4F;

} // namespace

void Joystick::set_dead_zone( float fraction ) noexcept
{
    dead_zone_ = std::clamp( fraction, 0.0F, 0.95F );
}

bool Joystick::outside_dead_zone() const noexcept
{
    return std::hypot( knob_x_, knob_y_ ) > dead_zone_;
}

float Joystick::knob_x() const noexcept
{
    return outside_dead_zone() ? knob_x_ : 0.0F;
}

float Joystick::knob_y() const noexcept
{
    return outside_dead_zone() ? knob_y_ : 0.0F;
}

float Joystick::travel() const noexcept
{
    const float side = std::min( width(), height() );
    return std::max( 1.0F, side * ( 1.0F - knob_share ) / 2.0F );
}

Size Joystick::minimum_size( Painter &, const Skin &skin ) const
{
    const float side =
        std::max( skin.touchpad_style( style_ ).minimum_size, skin.minimum_touch_size );
    return { side, side };
}

Size Joystick::preferred_size( Painter &painter, const Skin &skin ) const
{
    return minimum_size( painter, skin );
}

void Joystick::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const TouchpadStyle &style = skin.touchpad_style( style_ );
    if( style.background ) {
        style.background->draw( painter, { x, y, width(), height() } );
    }
    const float knob = std::min( width(), height() ) * knob_share;
    const float centre_x = x + ( width() / 2.0F ) + ( knob_x_ * travel() );
    const float centre_y = y + ( height() / 2.0F ) + ( knob_y_ * travel() );
    if( style.knob ) {
        style.knob->draw( painter,
                          { centre_x - ( knob / 2.0F ), centre_y - ( knob / 2.0F ), knob, knob } );
    }
}

void Joystick::drag_to( float x, float y ) noexcept
{
    float right = ( x - ( width() / 2.0F ) ) / travel();
    float down = ( y - ( height() / 2.0F ) ) / travel();
    // Kept inside the unit circle: diagonally, no faster than straight.
    if( const float length = std::hypot( right, down ); length > 1.0F ) {
        right /= length;
        down /= length;
    }
    knob_x_ = right;
    knob_y_ = down;
}

bool Joystick::pointer_event( const PointerEvent &event )
{
    if( event.action == PointerAction::down ) {
        if( pointer_ || !contains( event.x, event.y ) ) {
            return pointer_.has_value();
        }
        pointer_ = event.pointer_id;
        drag_to( event.x, event.y );
        return true;
    }
    if( !pointer_ || *pointer_ != event.pointer_id ) {
        return false;
    }
    if( event.action == PointerAction::move ) {
        drag_to( event.x, event.y );
        return true;
    }
    // Let go (or taken away): back to the centre.
    pointer_.reset();
    knob_x_ = 0.0F;
    knob_y_ = 0.0F;
    return true;
}

void Joystick::layout( Painter &painter, const Skin &skin )
{
    Widget::layout( painter, skin );
    steps_ = skin.reduce_motion;
}

void Joystick::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    if( !pointer_ || held_ == nullptr || !outside_dead_zone() ) {
        stepped_ = false;
        since_step_ = 0.0;
        return;
    }
    request_frame(); // held over: told each frame, or counted toward a step
    if( !steps_ ) {
        held_( held_context_, knob_x_, knob_y_, delta_seconds );
        return;
    }
    since_step_ += delta_seconds;
    if( !stepped_ ) {
        held_( held_context_, knob_x_, knob_y_, reduced_step ); // at once, a step's worth
    } else if( since_step_ >= reduced_step ) {
        held_( held_context_, knob_x_, knob_y_, since_step_ );
    } else {
        return;
    }
    stepped_ = true;
    since_step_ = 0.0;
}

} // namespace sq::gui
