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

void ScrollPane::set_axes( ScrollAxes axes ) noexcept
{
    if( axes != axes_ ) {
        axes_ = axes;
        invalidate_layout();
    }
}

void ScrollPane::set_scroll_x( float scroll_x ) noexcept
{
    scroll_x_ = scroll_x;
    clamp_scroll();
    place_content();
}

void ScrollPane::set_scroll_y( float scroll_y ) noexcept
{
    scroll_y_ = scroll_y;
    clamp_scroll();
    place_content();
}

Size ScrollPane::preferred_size( Painter &painter, const Skin &skin ) const
{
    return content_ ? content_->preferred_size( painter, skin ) : Size{};
}

Size ScrollPane::minimum_size( Painter &painter, const Skin &skin ) const
{
    if( !content_ ) {
        return {};
    }
    // Any size along what it scrolls; the content's least the other way.
    const Size least = content_->minimum_size( painter, skin );
    return { scrolls( ScrollAxes::horizontal ) ? 0.0F : least.width,
             scrolls( ScrollAxes::vertical ) ? 0.0F : least.height };
}

void ScrollPane::subtree_leaving( const Actor &subtree ) noexcept
{
    if( content_ == &subtree ) {
        content_ = nullptr;
        invalidate_layout();
    }
    Widget::subtree_leaving( subtree );
}

void ScrollPane::layout( Painter &painter, const Skin &skin )
{
    if( !content_ ) {
        return;
    }
    // Up and down only: its width (or the content's least, if that is
    // wider), so a card's lines wrap, not run off the side. Across too: as
    // wide as the content wants. Then as tall as the content is at that
    // width, when it scrolls up and down; else as tall as the pane.
    const float wide = std::max( width(), scrolls( ScrollAxes::horizontal )
                                              ? content_->preferred_size( painter, skin ).width
                                              : content_->minimum_size( painter, skin ).width );
    const float tall = scrolls( ScrollAxes::vertical )
                           ? std::max( height(), content_->height_for_width( painter, skin, wide ) )
                           : height();
    content_->set_bounds( -scroll_x_, -scroll_y_, wide, tall );
    clamp_scroll();
    place_content();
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
        last_pointer_x_ = event.x;
        last_pointer_y_ = event.y;
        return true;
    }
    if( !drag_pointer_ || *drag_pointer_ != event.pointer_id ) {
        return false;
    }
    if( event.action == PointerAction::move ) {
        const float dx = last_pointer_x_ - event.x;
        const float dy = last_pointer_y_ - event.y;
        last_pointer_x_ = event.x;
        last_pointer_y_ = event.y;
        scroll_by( dx, dy );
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
        watched_.reset(); // lifted, cancelled, or a widget inside's drag
        return false;
    }
    const float across = event.x - down_x_;
    const float along = event.y - down_y_;
    if( std::abs( across ) <= drag_slop && std::abs( along ) <= drag_slop ) {
        return false; // still a tap, maybe
    }
    watched_.reset();
    const bool sideways = std::abs( across ) > std::abs( along );
    if( sideways ? most_scroll_x() <= 0.0F || !scrolls( ScrollAxes::horizontal )
                 : most_scroll_y() <= 0.0F || !scrolls( ScrollAxes::vertical ) ) {
        return false; // a way it does not scroll: the widget's, or a pane's around
    }
    // A scroll: from where the finger went down, so what was under it stays
    // under it. The widget it went down on is cancelled.
    drag_pointer_ = event.pointer_id;
    last_pointer_x_ = event.x;
    last_pointer_y_ = event.y;
    scroll_by( -across, -along );
    return true;
}

bool ScrollPane::keeps_drag( float dx, float dy ) const noexcept
{
    if( !enabled() ) {
        return false;
    }
    return std::abs( dx ) > std::abs( dy )
               ? scrolls( ScrollAxes::horizontal ) && most_scroll_x() > 0.0F
               : scrolls( ScrollAxes::vertical ) && most_scroll_y() > 0.0F;
}

void ScrollPane::scroll_by( float dx, float dy ) noexcept
{
    // Only along what it scrolls: a drag up a pane that scrolls up and down
    // never moves the one around it across.
    dx = scrolls( ScrollAxes::horizontal ) ? dx : 0.0F;
    dy = scrolls( ScrollAxes::vertical ) ? dy : 0.0F;
    const float was_x = scroll_x_;
    const float was_y = scroll_y_;
    scroll_x_ += dx;
    scroll_y_ += dy;
    clamp_scroll();
    place_content();
    float left_x = dx - ( scroll_x_ - was_x );
    float left_y = dy - ( scroll_y_ - was_y );
    if( left_x == 0.0F && left_y == 0.0F ) {
        return;
    }
    // At its end: the panes around it scroll the rest, which moves this one
    // (and the finger's place in it) as far the other way.
    scroll_outer( *this, left_x, left_y );
    last_pointer_x_ += left_x;
    last_pointer_y_ += left_y;
}

void ScrollPane::scroll_outer( Actor &from, float &dx, float &dy ) noexcept
{
    float left_x = dx;
    float left_y = dy;
    dx = 0.0F;
    dy = 0.0F;
    for( Actor *actor = from.parent(); actor != nullptr; actor = actor->parent() ) {
        if( left_x == 0.0F && left_y == 0.0F ) {
            return;
        }
        auto *pane = actor_cast<ScrollPane>( actor );
        if( pane == nullptr || !pane->enabled() ) {
            continue;
        }
        const float was_x = pane->scroll_x_;
        const float was_y = pane->scroll_y_;
        pane->scroll_x_ += left_x;
        pane->scroll_y_ += left_y;
        pane->clamp_scroll();
        pane->place_content();
        left_x -= pane->scroll_x_ - was_x;
        left_y -= pane->scroll_y_ - was_y;
        dx += pane->scroll_x_ - was_x;
        dy += pane->scroll_y_ - was_y;
    }
}

bool ScrollPane::scrolls( ScrollAxes axis ) const noexcept
{
    return ( static_cast<std::uint8_t>( axes_ ) & static_cast<std::uint8_t>( axis ) ) != 0U;
}

float ScrollPane::most_scroll_x() const noexcept
{
    return content_ && scrolls( ScrollAxes::horizontal )
               ? std::max( 0.0F, content_->width() - width() )
               : 0.0F;
}

float ScrollPane::most_scroll_y() const noexcept
{
    return content_ && scrolls( ScrollAxes::vertical )
               ? std::max( 0.0F, content_->height() - height() )
               : 0.0F;
}

void ScrollPane::clamp_scroll() noexcept
{
    scroll_x_ = std::clamp( scroll_x_, 0.0F, most_scroll_x() );
    scroll_y_ = std::clamp( scroll_y_, 0.0F, most_scroll_y() );
}

void ScrollPane::place_content() noexcept
{
    if( content_ ) {
        content_->set_position( -scroll_x_, -scroll_y_ );
    }
}

} // namespace sq::gui
