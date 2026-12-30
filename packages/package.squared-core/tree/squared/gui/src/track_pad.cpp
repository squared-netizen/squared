module sq.gui;

import std;

namespace sq::gui
{

Size TrackPad::minimum_size( Painter &, const Skin &skin ) const
{
    const float side =
        std::max( skin.touchpad_style( style_ ).minimum_size, skin.minimum_touch_size );
    return { side, side };
}

Size TrackPad::preferred_size( Painter &painter, const Skin &skin ) const
{
    return minimum_size( painter, skin );
}

void TrackPad::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const TouchpadStyle &style = skin.touchpad_style( style_ );
    if( style.background ) {
        style.background->draw( painter, { x, y, width(), height() } );
    }
    if( pointer_ && style.knob ) {
        const float knob = skin.minimum_touch_size;
        style.knob->draw(
            painter, { x + last_x_ - ( knob / 2.0F ), y + last_y_ - ( knob / 2.0F ), knob, knob } );
    }
}

bool TrackPad::pointer_event( const PointerEvent &event )
{
    if( event.action == PointerAction::down ) {
        if( pointer_ || !contains( event.x, event.y ) ) {
            return pointer_.has_value();
        }
        pointer_ = event.pointer_id;
        down_x_ = last_x_ = event.x;
        down_y_ = last_y_ = event.y;
        moved_far_ = false;
        return true;
    }
    if( !pointer_ || *pointer_ != event.pointer_id ) {
        return false;
    }
    if( event.action == PointerAction::move || event.action == PointerAction::up ) {
        float dx = event.x - last_x_;
        float dy = event.y - last_y_;
        last_x_ = event.x;
        last_y_ = event.y;
        if( !moved_far_ && std::hypot( event.x - down_x_, event.y - down_y_ ) > tap_slop ) {
            // No tap after all: all of the way it came, the slop's too.
            moved_far_ = true;
            dx = event.x - down_x_;
            dy = event.y - down_y_;
        }
        // Inside the slop it may yet be a tap, and a tap moves nothing.
        if( moved_far_ && ( dx != 0.0F || dy != 0.0F ) ) {
            moved_x_ += dx * speed_;
            moved_y_ += dy * speed_;
            if( moved_ != nullptr ) {
                moved_( moved_context_, dx * speed_, dy * speed_ );
            }
            if( changed_ != nullptr ) {
                changed_( changed_context_, *this );
            }
        }
    }
    if( event.action == PointerAction::move ) {
        return true;
    }
    pointer_.reset();
    if( event.action == PointerAction::up && !moved_far_ ) {
        taps_ = ( last_tap_ >= 0.0 && clock_ - last_tap_ <= multi_tap_seconds ) ? taps_ + 1 : 1;
        last_tap_ = clock_;
        if( tapped_ != nullptr ) {
            tapped_( tapped_context_, taps_ );
        }
    }
    return true;
}

void TrackPad::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    clock_ += delta_seconds;
}

} // namespace sq::gui
