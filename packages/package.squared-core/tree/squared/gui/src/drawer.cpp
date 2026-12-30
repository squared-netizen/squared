module sq.gui;

import std;

namespace sq::gui
{

using namespace detail;

namespace
{

/// Further than this a finger moves, and it is a pull or a swipe, not a tap.
constexpr float slop = 12.0F;

[[nodiscard]] bool inside( const Rectangle &r, float x, float y ) noexcept
{
    return r.width > 0.0F && x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

} // namespace

Drawer::Drawer( Edge edge )
    : edge_( edge )
{}

std::unique_ptr<Widget> Drawer::set_content( std::unique_ptr<Widget> content )
{
    std::unique_ptr<Widget> old;
    if( content_ != nullptr ) {
        std::unique_ptr<Actor> taken = remove_actor( *content_ );
        old.reset( static_cast<Widget *>( taken.release() ) );
        content_ = nullptr;
    }
    if( content ) {
        content_ = &static_cast<Widget &>( add_actor( std::move( content ) ) );
    }
    invalidate_layout();
    return old;
}

void Drawer::open() noexcept
{
    if( !pinned_ ) {
        set_open( true );
    }
}

void Drawer::close() noexcept
{
    if( !pinned_ ) {
        set_open( false );
    }
}

void Drawer::set_open( bool open ) noexcept
{
    if( open == open_ ) {
        return;
    }
    open_ = open;
    if( changed_ != nullptr ) {
        changed_( changed_context_, *this, open );
    }
}

void Drawer::set_pinned( bool pinned ) noexcept
{
    pinned_ = pinned;
    if( pinned ) {
        set_open( true );
        progress_ = 1.0F; // beside the content at once: no slide
    }
    held_ = Held::none;
    invalidate_layout();
}

void Drawer::set_pin_from( std::optional<WidthClass> from ) noexcept
{
    pin_from_ = from;
    invalidate_layout();
}

void Drawer::set_tag_position( float along ) noexcept
{
    tag_along_ = std::isfinite( along ) ? std::clamp( along, 0.0F, 1.0F ) : 0.5F;
}

void Drawer::set_style( std::string style )
{
    style_ = std::move( style );
    invalidate_layout();
}

void Drawer::set_tag_shown( bool shown ) noexcept
{
    tag_shown_ = shown;
}

Rectangle Drawer::tag_bounds() const noexcept
{
    if( open_ || pinned_ || !tag_shown_ || progress_ > 0.0F ) {
        return {}; // gone while the drawer is out
    }
    const float y = ( height() - tag_size_.height ) * tag_along_;
    const float x = edge_ == Edge::left ? 0.0F : width() - tag_size_.width;
    return { x, y, tag_size_.width, tag_size_.height };
}

Rectangle Drawer::tag_touch_bounds() const noexcept
{
    if( tag_bounds().width <= 0.0F ) {
        return {};
    }
    return tag_area();
}

Rectangle Drawer::tag_area() const noexcept
{
    if( pinned_ || !tag_shown_ ) {
        return {};
    }
    const float y_tag = ( height() - tag_size_.height ) * tag_along_;
    const Rectangle tag{ edge_ == Edge::left ? 0.0F : width() - tag_size_.width, y_tag,
                         tag_size_.width, tag_size_.height };
    // Small to see, big to touch: at least the touch size, against the edge.
    const float w = std::max( tag.width, touch_ );
    const float h = std::max( tag.height, touch_ );
    const float x = edge_ == Edge::left ? 0.0F : width() - w;
    const float y =
        std::clamp( tag.y + ( tag.height - h ) * 0.5F, 0.0F, std::max( 0.0F, height() - h ) );
    return { x, y, w, h };
}

Rectangle Drawer::panel_bounds() const noexcept
{
    if( progress_ <= 0.0F ) {
        return {};
    }
    const float x = edge_ == Edge::left ? -panel_width_ * ( 1.0F - progress_ )
                                        : width() - ( panel_width_ * progress_ );
    return { x, 0.0F, panel_width_, height() };
}

void Drawer::place_panel() noexcept
{
    if( content_ == nullptr ) {
        return;
    }
    const Rectangle panel = panel_bounds();
    content_->set_visible( progress_ > 0.0F );
    content_->set_position( panel.width > 0.0F ? panel.x : 0.0F, 0.0F );
}

Actor *Drawer::hit( float local_x, float local_y, bool require_touchable ) noexcept
{
    if( !visible() || !contains( local_x, local_y ) ) {
        return nullptr;
    }
    const Rectangle panel = panel_bounds();
    if( inside( panel, local_x, local_y ) ) {
        if( content_ != nullptr ) {
            if( Actor *found = content_->hit( local_x - content_->x(), local_y - content_->y(),
                                              require_touchable ) ) {
                return found;
            }
        }
        return this; // the panel's own background: a swipe closes it
    }
    if( pinned_ ) {
        return nullptr; // beside the content: the rest is the content's
    }
    if( progress_ > 0.0F ) {
        return this; // the shade: a tap closes it, nothing reaches beneath
    }
    // Closed: the tag, and nothing else; every other touch passes through.
    return inside( tag_touch_bounds(), local_x, local_y ) ? this : nullptr;
}

void Drawer::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    const float target = open_ ? 1.0F : 0.0F;
    if( progress_ == target ) {
        return;
    }
    if( speed_ <= 0.0F ) {
        progress_ = target; // motion reduced: there at once
    } else {
        const float step = speed_ * static_cast<float>( std::max( 0.0, delta_seconds ) );
        progress_ = progress_ < target ? std::min( target, progress_ + step )
                                       : std::max( target, progress_ - step );
    }
    place_panel();
    if( progress_ != target ) {
        request_frame(); // sliding: the next step
    }
}

Size Drawer::preferred_size( Painter &, const Skin & ) const
{
    return {}; // it fills its parent; it asks for no room of its own
}

void Drawer::layout( Painter &painter, const Skin &skin )
{
    const DrawerStyle &style = skin.drawer_style( style_ );
    if( pin_from_ ) {
        // Room enough: beside the work; less: back behind its tag, closed.
        const bool room = layout_class_of( *this ).width >= *pin_from_;
        if( room != pinned_ ) {
            set_pinned( room );
            if( !room ) {
                set_open( false );
                progress_ = 0.0F;
            }
        }
    }
    tag_size_ = { style.tag_width, style.tag_height };
    // A thumb's, however far the window is zoomed out: the tag is the only
    // way in, and at an edge a phone's case and its rounding cover.
    touch_ = std::max( skin.minimum_touch_size, finger_dp * units_per_dp( *this ) );
    speed_ = skin.reduce_motion ? 0.0F : style.speed;
    if( content_ != nullptr ) {
        const Size wanted = content_->preferred_size( painter, skin );
        const float most = width() * std::clamp( style.share, 0.1F, 1.0F );
        panel_width_ = std::min( std::max( wanted.width, skin.minimum_touch_size * 4.0F ), most );
        content_->set_size( panel_width_, height() );
        content_->validate_layout( painter, skin );
    } else {
        panel_width_ = 0.0F;
    }
    place_panel();
}

void Drawer::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const DrawerStyle &style = skin.drawer_style( style_ );
    if( progress_ > 0.0F && !pinned_ && style.scrim.alpha > 0.0F ) {
        graphics::Color shade = style.scrim;
        shade.alpha *= progress_;
        painter.fill_rectangle( { x, y, width(), height() }, shade );
    }
    const Rectangle panel = panel_bounds();
    if( panel.width > 0.0F && style.panel ) {
        style.panel->draw( painter, { x + panel.x, y + panel.y, panel.width, panel.height } );
    }
    const Rectangle tag = tag_bounds();
    if( tag.width > 0.0F ) {
        const Rectangle at{ x + tag.x, y + tag.y, tag.width, tag.height };
        const DrawablePtr &back = held_ == Held::tag ? style.tag_pressed : style.tag;
        if( back ) {
            back->draw( painter, at );
        }
        // The arrow points the way the drawer comes out. ASCII: a skin's
        // font may have nothing past it.
        const std::string_view arrow = edge_ == Edge::left ? ">" : "<";
        const Size mark = painter.measure_text( arrow, nullptr );
        painter.draw_text( arrow, at.x + ( ( at.width - mark.width ) * 0.5F ),
                           at.y + ( ( at.height - mark.height ) * 0.5F ), nullptr, style.arrow );
    }
}

bool Drawer::pointer_event( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    if( event.action == PointerAction::down ) {
        const Rectangle panel = panel_bounds();
        if( inside( panel, event.x, event.y ) ) {
            held_ = pinned_ ? Held::none : Held::panel;
        } else if( progress_ > 0.0F && !pinned_ ) {
            held_ = Held::shade;
        } else if( inside( tag_touch_bounds(), event.x, event.y ) ) {
            held_ = Held::tag;
        } else {
            held_ = Held::none;
        }
        if( held_ == Held::none ) {
            return inside( panel, event.x, event.y ); // the pinned panel's background
        }
        finger_ = event.pointer_id;
        down_x_ = event.x;
        down_y_ = event.y;
        moved_ = false;
        return true;
    }
    if( held_ == Held::none || event.pointer_id != finger_ ) {
        return false;
    }
    // Toward the panel's own side, positive: right for a left drawer.
    const float out = edge_ == Edge::left ? event.x - down_x_ : down_x_ - event.x;
    if( event.action == PointerAction::move ) {
        if( std::abs( event.x - down_x_ ) > slop || std::abs( event.y - down_y_ ) > slop ) {
            moved_ = true;
        }
        if( held_ == Held::tag && out > slop ) {
            open(); // pulled out
            held_ = Held::none;
        } else if( held_ != Held::tag && out < -( slop * 2.0F ) ) {
            close(); // swiped back toward its edge
            held_ = Held::none;
        }
        return true;
    }
    const Held was = held_;
    held_ = Held::none;
    if( event.action == PointerAction::up && !moved_ ) {
        if( was == Held::tag ) {
            open();
        } else if( was == Held::shade ) {
            close(); // a tap beside it
        }
    }
    return true;
}

} // namespace sq::gui
