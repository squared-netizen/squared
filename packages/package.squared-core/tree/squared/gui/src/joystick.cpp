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

void Joystick::set_directions( int count ) noexcept
{
    directions_ = count == 4 || count == 8 ? count : 0;
    direction_ = -1;
}

void Joystick::set_repeat( double delay, double interval ) noexcept
{
    repeat_delay_ = std::max( 0.0, delay );
    repeat_interval_ = std::max( 0.01, interval );
}

void Joystick::set_label( int direction, std::string text )
{
    if( direction < -1 || direction >= 8 ) {
        return;
    }
    labels_[static_cast<std::size_t>( direction ) + 1U] = std::move( text );
    request_frame();
}

const std::string &Joystick::label( int direction ) const noexcept
{
    static const std::string none;
    if( direction < -1 || direction >= 8 ) {
        return none;
    }
    return labels_[static_cast<std::size_t>( direction ) + 1U];
}

int Joystick::pointed() const noexcept
{
    if( directions_ == 0 || !outside_dead_zone() ) {
        return -1;
    }
    // Clockwise from north (screen y grows down), in [0, 2 pi).
    constexpr float tau = 6.28318530718F;
    float angle = std::atan2( knob_x_, -knob_y_ );
    if( angle < 0.0F ) {
        angle += tau;
    }
    const float slice = tau / static_cast<float>( directions_ );
    const int index = static_cast<int>( std::floor( ( angle / slice ) + 0.5F ) );
    return index % directions_;
}

bool Joystick::holds_direction() const noexcept
{
    if( directions_ == 0 || direction_ < 0 || !outside_dead_zone() ) {
        return false;
    }
    // How far the knob is from the held direction's middle, either way.
    constexpr float tau = 6.28318530718F;
    const float slice = tau / static_cast<float>( directions_ );
    float off = std::atan2( knob_x_, -knob_y_ ) - ( slice * static_cast<float>( direction_ ) );
    off = std::remainder( off, tau );
    return std::abs( off ) <= slice * ( 0.5F + direction_hold );
}

void Joystick::point() noexcept
{
    // A thumb resting on the line between two directions does not flip
    // between them: the held one keeps a margin past its edge.
    const int now = holds_direction() ? direction_ : pointed();
    if( now == direction_ ) {
        return;
    }
    direction_ = now;
    held_for_ = 0.0;
    repeating_ = false;
    if( now >= 0 ) {
        left_centre_ = true;
        if( step_ != nullptr ) {
            step_( step_context_, now, false );
        }
    }
    request_frame();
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
    if( directions_ == 0 ) {
        return;
    }
    // The labels: the centre's in the middle, each direction's out at its
    // edge, the one pointed in the skin's text colour, the rest muted.
    const FontResource *font = skin.label_style( "default" ).font.get();
    const float mid_x = x + ( width() / 2.0F );
    const float mid_y = y + ( height() / 2.0F );
    const float reach = ( std::min( width(), height() ) / 2.0F ) * 0.78F;
    constexpr float tau = 6.28318530718F;
    for( int d = -1; d < directions_; ++d ) {
        const std::string &text = label( d );
        if( text.empty() ) {
            continue;
        }
        float at_x = mid_x;
        float at_y = mid_y;
        if( d >= 0 ) {
            const float angle = tau * static_cast<float>( d ) / static_cast<float>( directions_ );
            at_x += std::sin( angle ) * reach;
            at_y -= std::cos( angle ) * reach;
        }
        const Size size = painter.measure_text( text, font );
        const bool on = d == direction_;
        painter.draw_text( text, at_x - ( size.width / 2.0F ), at_y - ( size.height / 2.0F ), font,
                           on ? skin.text : skin.muted_text );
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

void Joystick::tell() noexcept
{
    const bool out = pointer_.has_value() && outside_dead_zone();
    left_centre_ = left_centre_ || out;
    const float x = out ? knob_x_ : 0.0F;
    const float y = out ? knob_y_ : 0.0F;
    if( changed_ == nullptr || ( x == told_x_ && y == told_y_ ) ) {
        return;
    }
    told_x_ = x;
    told_y_ = y;
    changed_( changed_context_, *this, x, y );
}

bool Joystick::pointer_event( const PointerEvent &event )
{
    if( event.action == PointerAction::down ) {
        if( pointer_ || !contains( event.x, event.y ) ) {
            return pointer_.has_value();
        }
        pointer_ = event.pointer_id;
        left_centre_ = false;
        long_pressed_ = false;
        held_for_ = 0.0;
        repeating_ = false;
        direction_ = -1;
        drag_to( event.x, event.y );
        point();
        tell();
        request_frame();
        return true;
    }
    if( !pointer_ || *pointer_ != event.pointer_id ) {
        return false;
    }
    if( event.action == PointerAction::move ) {
        drag_to( event.x, event.y );
        point();
        tell();
        return true;
    }
    // Let go (or taken away): back to the centre. A let-go that never left
    // the dead zone, nor was a pad's long press, is a tap.
    const bool tapped =
        event.action == PointerAction::up && !left_centre_ && !long_pressed_;
    pointer_.reset();
    knob_x_ = 0.0F;
    knob_y_ = 0.0F;
    direction_ = -1;
    tell();
    if( tapped && tap_ != nullptr ) {
        tap_( tap_context_ );
    }
    request_frame();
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
    if( directions_ != 0 && pointer_ ) {
        request_frame(); // timing a repeat or a long press
        held_for_ += delta_seconds;
        if( direction_ < 0 ) {
            if( !left_centre_ && !long_pressed_ && held_for_ >= long_press ) {
                long_pressed_ = true;
                if( long_press_ != nullptr ) {
                    long_press_( long_press_context_ );
                }
            }
        } else if( step_ != nullptr ) {
            const double wait = repeating_ ? repeat_interval_ : repeat_delay_;
            if( held_for_ >= wait ) {
                held_for_ = 0.0;
                repeating_ = true;
                step_( step_context_, direction_, true );
            }
        }
    }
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
