module sq.gui;

import std;

namespace sq::gui
{

// The helpers below were an anonymous namespace in the
// original single translation unit; they are shared now.
using namespace detail;

Widget &ScrollPane::set_content( std::unique_ptr<Widget> content )
{
    if( !content ) {
        throw std::invalid_argument( "GUI content must not be null" );
    }
    clear();
    content_ = content.get();
    static_cast<void>( add_actor( std::move( content ) ) );
    invalidate_layout();
    return *content_;
}

void ScrollPane::set_scroll_y( float scroll_y ) noexcept
{
    scroll_y_ = std::max( 0.0F, scroll_y );
    clamp_scroll();
    if( content_ ) {
        content_->set_position( 0.0F, -scroll_y_ );
    }
}

Size ScrollPane::preferred_size( Painter &painter, const Skin &skin ) const
{
    return content_ ? content_->preferred_size( painter, skin ) : Size{};
}

Size ScrollPane::minimum_size( Painter &painter, const Skin &skin ) const
{
    return { content_ ? content_->minimum_size( painter, skin ).width : 0.0F, 0.0F };
}

void ScrollPane::layout( Painter &painter, const Skin &skin )
{
    if( !content_ ) {
        return;
    }
    // Its width (or the content's least, if that is wider), and as tall as
    // the content is there: a card's lines wrap, not run off the side.
    const float wide = std::max( width(), content_->minimum_size( painter, skin ).width );
    content_->set_bounds( 0.0F, -scroll_y_, wide,
                          std::max( height(), content_->height_for_width( painter, skin, wide ) ) );
    clamp_scroll();
    content_->set_position( 0.0F, -scroll_y_ );
    content_->validate_layout( painter, skin );
}

bool ScrollPane::pointer_event( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    if( event.action == PointerAction::down ) {
        watched_.reset(); // its own: no widget inside took it
        drag_pointer_ = event.pointer_id;
        last_pointer_y_ = event.y;
        return true;
    }
    if( !drag_pointer_ || *drag_pointer_ != event.pointer_id ) {
        return false;
    }
    if( event.action == PointerAction::move ) {
        set_scroll_y( scroll_y_ + last_pointer_y_ - event.y );
        last_pointer_y_ = event.y;
        return true;
    }
    drag_pointer_.reset();
    return true;
}

bool ScrollPane::intercept_pointer( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    if( event.action == PointerAction::down ) {
        watched_ = event.pointer_id;
        down_x_ = event.x;
        down_y_ = event.y;
        return false;
    }
    if( !watched_ || *watched_ != event.pointer_id ) {
        return false;
    }
    if( event.action != PointerAction::move ) {
        watched_.reset(); // lifted or cancelled: a tap, the widget's
        return false;
    }
    const float across = std::abs( event.x - down_x_ );
    const float along = std::abs( event.y - down_y_ );
    if( across <= drag_slop && along <= drag_slop ) {
        return false; // still a tap, maybe
    }
    watched_.reset();
    if( along <= across || most_scroll() <= 0.0F ) {
        return false; // across (a slider's), or nowhere to scroll: the widget's
    }
    // A scroll: from where the finger went down, so what was under it stays
    // under it. The widget it went down on is cancelled.
    drag_pointer_ = event.pointer_id;
    last_pointer_y_ = event.y;
    set_scroll_y( scroll_y_ + down_y_ - event.y );
    return true;
}

bool ScrollPane::keeps_drag() const noexcept
{
    return enabled() && most_scroll() > 0.0F;
}

float ScrollPane::most_scroll() const noexcept
{
    return content_ ? std::max( 0.0F, content_->height() - height() ) : 0.0F;
}

void ScrollPane::clamp_scroll() noexcept
{
    scroll_y_ = std::clamp( scroll_y_, 0.0F, most_scroll() );
}

} // namespace sq::gui
