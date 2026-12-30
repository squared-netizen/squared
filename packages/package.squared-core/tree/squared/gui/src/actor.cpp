module sq.gui;

import std;

namespace sq::gui
{

void Actor::act( double )
{}

Actor *Actor::hit( float local_x, float local_y, bool require_touchable ) noexcept
{
    if( !visible_ || ( require_touchable && !touchable_ ) ) {
        return nullptr;
    }
    return contains( local_x, local_y ) ? this : nullptr;
}

void Actor::set_bounds( float x, float y, float width, float height ) noexcept
{
    set_position( x, y );
    set_size( width, height );
}

void Actor::set_position( float x, float y ) noexcept
{
    x_ = x;
    y_ = y;
}

void Actor::set_size( float width, float height ) noexcept
{
    width = std::max( 0.0F, width );
    height = std::max( 0.0F, height );
    if( width == width_ && height == height_ ) {
        return;
    }
    width_ = width;
    height_ = height;
    resized();
}

InputListenerId Actor::add_input_listener( InputListener listener, bool capture )
{
    if( !listener ) {
        throw std::invalid_argument( "GUI input listener must not be empty" );
    }
    const InputListenerId id = next_listener_id_++;
    listeners_.push_back( { id, capture, std::move( listener ) } );
    return id;
}

bool Actor::remove_input_listener( InputListenerId id ) noexcept
{
    const auto found =
        std::find_if( listeners_.begin(), listeners_.end(),
                      [id]( const ListenerEntry &entry ) { return entry.id == id; } );
    if( found == listeners_.end() ) {
        return false;
    }
    listeners_.erase( found );
    return true;
}

void Actor::input_event( InputEvent & )
{}

void Actor::input_capture( InputEvent & )
{}

void Actor::notify_input( InputEvent &event, bool capture_only )
{
    if( !capture_only ) {
        input_event( event );
        if( event.stopped() ) {
            return;
        }
    } else if( event.phase() == InputPhase::capture ) {
        input_capture( event );
        if( event.stopped() ) {
            return;
        }
    }

    // By id, which only grows: a listener may add or remove listeners as it
    // is told. One added now is not told this event; one removed is not told
    // again; and nothing is copied or allocated for an event.
    const InputListenerId end = next_listener_id_;
    InputListenerId last = 0;
    for( ;; ) {
        const auto next = std::ranges::find_if( listeners_, [=]( const ListenerEntry &entry ) {
            return entry.id > last && entry.id < end && entry.capture == capture_only;
        } );
        if( next == listeners_.end() ) {
            return;
        }
        last = next->id;
        next->listener( event );
        if( event.stopped() ) {
            return;
        }
    }
}

bool Actor::contains( float local_x, float local_y ) const noexcept
{
    return local_x >= 0.0F && local_y >= 0.0F && local_x < width_ && local_y < height_;
}

} // namespace sq::gui
