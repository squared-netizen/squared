module sq.gui;

import std;

namespace sq::gui
{

namespace
{

/// Room left around the screen when the camera fits it, in view units.
constexpr float fit_margin = 16.0F;

/// The pointer's arms, from its centre, and their thickness, in view units.
constexpr float pointer_arm = 12.0F;
constexpr float pointer_line = 2.0F;

} // namespace

LayoutView::LayoutView()
{
    clear_layout();
}

LayoutView::~LayoutView() = default;

void LayoutView::clear_layout()
{
    scope_ = std::make_unique<detail::ClassScope>();
    content_ = &static_cast<Table &>( scope_->add_actor( std::make_unique<Table>() ) );
    widgets_.clear();
    spaces_.clear();
    selected_ = none;
    fit_pending_ = true;
    invalidate_layout();
}

LayoutCheck LayoutView::show( const Layout &layout, const Skin &skin, const LayoutHooks &hooks )
{
    clear_layout();
    if( const LayoutCheck checked = check( layout ); !checked.ok() ) {
        return checked;
    }
    given_ = hooks;
    widgets_.assign( layout.nodes().size(), nullptr );
    LayoutHooks mine;
    mine.context = this;
    mine.made = made;
    mine.listed = listed;
    mine.space = preview_ ? Size{} : space_size; // the app's: none
    if( hooks.custom != nullptr ) {
        mine.custom = custom;
    }
    if( hooks.icon != nullptr ) {
        mine.icon = icon;
    }
    building_ = &layout;
    const LayoutCheck built = instantiate( layout, *content_, skin, mine );
    building_ = nullptr;
    return built;
}

void LayoutView::made( void *context, const Layout &layout, std::size_t node,
                       Widget &widget ) noexcept
{
    auto &view = *static_cast<LayoutView *>( context );
    // A list's rows are built later, from the row's own layout: not nodes of this one.
    if( &layout != view.building_ || node >= view.widgets_.size() ) {
        return;
    }
    view.widgets_[node] = &widget;
    if( layout.nodes()[node].type == NodeType::space ) {
        view.spaces_.push_back( node );
    }
}

std::unique_ptr<Widget> LayoutView::custom( void *context, std::string_view name )
{
    const auto &view = *static_cast<LayoutView *>( context );
    return view.given_.custom( view.given_.context, name );
}

DrawablePtr LayoutView::icon( void *context, std::string_view name )
{
    const auto &view = *static_cast<LayoutView *>( context );
    return view.given_.icon( view.given_.context, name );
}

void LayoutView::listed( void *, const Layout &, const LayoutNode &, List &list ) noexcept
{
    list.set_count( list_rows );
}

Widget *LayoutView::widget_of( std::size_t node ) const noexcept
{
    return node < widgets_.size() ? widgets_[node] : nullptr;
}

// --- the screen and the camera -----------------------------------------------

void LayoutView::set_design_size( Size size ) noexcept
{
    design_size_ = { std::max( 0.0F, size.width ), std::max( 0.0F, size.height ) };
    invalidate_layout();
}

void LayoutView::set_layout_class( std::optional<LayoutClass> classes ) noexcept
{
    if( classes == classes_ ) {
        return;
    }
    classes_ = classes;
    invalidate_layout(); // the same widgets, laid out for the class (as Ui::set_layout_class)
}

Size LayoutView::design_size() const noexcept
{
    if( design_size_.width > 0.0F && design_size_.height > 0.0F ) {
        return design_size_;
    }
    return { width(), height() };
}

void LayoutView::set_camera( Camera camera ) noexcept
{
    if( !std::isfinite( camera.x ) || !std::isfinite( camera.y ) ||
        !std::isfinite( camera.zoom ) ) {
        return;
    }
    camera.zoom = std::clamp( camera.zoom, minimum_zoom, maximum_zoom );
    camera_ = camera;
    fit_pending_ = false;
}

void LayoutView::pan( float dx, float dy ) noexcept
{
    set_camera(
        { camera_.x - ( dx / camera_.zoom ), camera_.y - ( dy / camera_.zoom ), camera_.zoom } );
}

void LayoutView::zoom_by( float factor, float x, float y ) noexcept
{
    if( !( factor > 0.0F ) ) {
        return;
    }
    // The design point under (x, y) before is under it after.
    const float design_x = camera_.x + ( x / camera_.zoom );
    const float design_y = camera_.y + ( y / camera_.zoom );
    const float zoom = std::clamp( camera_.zoom * factor, minimum_zoom, maximum_zoom );
    set_camera( { design_x - ( x / zoom ), design_y - ( y / zoom ), zoom } );
}

void LayoutView::fit() noexcept
{
    const Size screen = design_size();
    if( screen.width <= 0.0F || screen.height <= 0.0F || width() <= 0.0F || height() <= 0.0F ) {
        fit_pending_ = true;
        return;
    }
    const float room_x = std::max( 1.0F, width() - ( 2.0F * fit_margin ) );
    const float room_y = std::max( 1.0F, height() - ( 2.0F * fit_margin ) );
    const float zoom = std::clamp( std::min( room_x / screen.width, room_y / screen.height ),
                                   minimum_zoom, maximum_zoom );
    set_camera( { ( screen.width / 2.0F ) - ( width() / ( 2.0F * zoom ) ),
                  ( screen.height / 2.0F ) - ( height() / ( 2.0F * zoom ) ), zoom } );
}

// --- finding nodes -----------------------------------------------------------

std::size_t LayoutView::node_at( float x, float y ) const noexcept
{
    const float design_x = camera_.x + ( x / camera_.zoom );
    const float design_y = camera_.y + ( y / camera_.zoom );
    const Actor *at = content_->hit( design_x - content_->x(), design_y - content_->y(), false );
    for( ; at != nullptr && at != content_; at = at->parent() ) {
        const auto found = std::ranges::find( widgets_, at );
        if( found != widgets_.end() ) {
            return static_cast<std::size_t>( found - widgets_.begin() );
        }
    }
    return none;
}

Rectangle LayoutView::design_bounds_of( std::size_t node ) const noexcept
{
    const Widget *widget = widget_of( node );
    if( widget == nullptr ) {
        return {};
    }
    Rectangle at{ 0.0F, 0.0F, widget->width(), widget->height() };
    for( const Actor *actor = widget; actor != nullptr; actor = actor->parent() ) {
        at.x += actor->x();
        at.y += actor->y();
    }
    return at;
}

Rectangle LayoutView::bounds_of( std::size_t node ) const noexcept
{
    if( widget_of( node ) == nullptr ) {
        return {};
    }
    const Rectangle at = design_bounds_of( node );
    return { ( at.x - camera_.x ) * camera_.zoom, ( at.y - camera_.y ) * camera_.zoom,
             at.width * camera_.zoom, at.height * camera_.zoom };
}

// --- selecting ---------------------------------------------------------------

void LayoutView::select( std::size_t node ) noexcept
{
    selected_ = node < widgets_.size() ? node : none;
}

void LayoutView::choose( std::size_t node ) noexcept
{
    if( node == selected_ ) {
        return;
    }
    selected_ = node;
    if( on_select_ != nullptr ) {
        on_select_( on_select_context_, node );
    }
}

// --- the pointer -------------------------------------------------------------

void LayoutView::set_pointer_shown( bool shown ) noexcept
{
    pointer_shown_ = shown;
    if( shown && !pointer_placed_ ) {
        set_pointer( width() / 2.0F, height() / 2.0F );
    }
}

void LayoutView::set_pointer( float x, float y ) noexcept
{
    if( !std::isfinite( x ) || !std::isfinite( y ) ) {
        return;
    }
    pointer_x_ = std::clamp( x, 0.0F, std::max( 0.0F, width() ) );
    pointer_y_ = std::clamp( y, 0.0F, std::max( 0.0F, height() ) );
    pointer_placed_ = true;
}

void LayoutView::move_pointer( float dx, float dy ) noexcept
{
    set_pointer( pointer_x_ + dx, pointer_y_ + dy );
}

std::size_t LayoutView::select_at_pointer() noexcept
{
    choose( node_at( pointer_x_, pointer_y_ ) );
    return selected_;
}

// --- a widget ----------------------------------------------------------------

Size LayoutView::preferred_size( Painter &painter, const Skin &skin ) const
{
    if( design_size_.width > 0.0F && design_size_.height > 0.0F ) {
        return design_size_;
    }
    return content_->preferred_size( painter, skin );
}

void LayoutView::layout( Painter &painter, const Skin &skin )
{
    const Size screen = design_size();
    // Laid out for its own classes (an editor's preview), else the window's.
    const LayoutClass classes = classes_ ? *classes_ : layout_class_of( *this );
    if( classes != scope_->layout_class ) {
        scope_->layout_class = classes;
        content_->invalidate_tree();
    }
    content_->set_bounds( 0.0F, 0.0F, screen.width, screen.height );
    content_->validate_layout( painter, skin );
    if( fit_pending_ ) {
        fit();
    }
    if( pointer_placed_ ) {
        set_pointer( pointer_x_, pointer_y_ ); // kept inside, if the view shrank
    }
}

void LayoutView::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    painter.fill_rectangle( { x, y, width(), height() }, colors_.backdrop );

    // The layout, through the camera.
    ScaledPainter through( painter, glyphs_ );
    through.set_transform( x - ( camera_.x * camera_.zoom ), y - ( camera_.y * camera_.zoom ),
                           camera_.zoom );
    const Size screen = design_size();
    through.fill_rectangle( { 0.0F, 0.0F, screen.width, screen.height },
                            preview_ ? colors_.preview_screen : colors_.screen );
    paint_tree( *content_, through, skin, 0.0F, 0.0F );
    if( preview_ ) {
        return; // as the app shows it: nothing of the editor's
    }

    // Over it, in the view's units: as fine at any zoom. The empty cells, a
    // checkerboard (a place here, nothing in the app); then the selection.
    constexpr float square = 8.0F;
    for( const std::size_t node : spaces_ ) {
        const Rectangle at = bounds_of( node );
        painter.push_clip( { x + at.x, y + at.y, at.width, at.height } );
        const int rows = static_cast<int>( std::ceil( at.height / square ) );
        const int columns = static_cast<int>( std::ceil( at.width / square ) );
        for( int row = 0; row < rows; ++row ) {
            for( int column = 0; column < columns; ++column ) {
                const bool light = ( row + column ) % 2 == 0;
                painter.fill_rectangle( { x + at.x + ( static_cast<float>( column ) * square ),
                                          y + at.y + ( static_cast<float>( row ) * square ), square,
                                          square },
                                        light ? colors_.space : colors_.space_alt );
            }
        }
        painter.pop_clip();
    }
    if( selected_ != none ) {
        const Rectangle at = bounds_of( selected_ );
        painter.stroke_rectangle( { x + at.x, y + at.y, at.width, at.height }, colors_.outline,
                                  2.0F );
    }
    if( pointer_shown_ ) {
        const float px = x + pointer_x_;
        const float py = y + pointer_y_;
        const float half = pointer_line / 2.0F;
        painter.fill_rectangle( { px - pointer_arm, py - half, 2.0F * pointer_arm, pointer_line },
                                colors_.pointer );
        painter.fill_rectangle( { px - half, py - pointer_arm, pointer_line, 2.0F * pointer_arm },
                                colors_.pointer );
    }
}

void LayoutView::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    content_->act( delta_seconds );
}

Actor *LayoutView::hit( float local_x, float local_y, bool require_touchable ) noexcept
{
    if( !visible() || !contains( local_x, local_y ) || ( require_touchable && !touchable() ) ) {
        return nullptr;
    }
    return this;
}

bool LayoutView::pointer_event( const PointerEvent &event )
{
    if( event.action == PointerAction::down ) {
        if( finger_ ) {
            return true; // a second finger: the pinch is the Stage's to see
        }
        finger_ = event.pointer_id;
        finger_down_x_ = finger_x_ = event.x;
        finger_down_y_ = finger_y_ = event.y;
        panning_ = false;
        grabbing_ = false;
        // Down anywhere on the selected node, over what it holds too (an
        // editor's handles on a table's edge): a drag moves it, not the camera.
        if( !preview_ && on_grab_ != nullptr && selected_ != none ) {
            const Rectangle at = bounds_of( selected_ );
            on_selected_ = event.x >= at.x && event.x < at.x + at.width && event.y >= at.y &&
                           event.y < at.y + at.height;
        } else {
            on_selected_ = false;
        }
        return true;
    }
    if( !finger_ || *finger_ != event.pointer_id ) {
        return false;
    }
    if( event.action == PointerAction::move ) {
        const bool moved =
            std::hypot( event.x - finger_down_x_, event.y - finger_down_y_ ) > tap_slop;
        if( moved && on_selected_ && !grabbing_ ) {
            grabbing_ = true;
            on_grab_( on_grab_context_, GrabPhase::begin, selected_, event.x, event.y );
        } else if( moved && !on_selected_ ) {
            panning_ = true;
        }
        if( grabbing_ ) {
            on_grab_( on_grab_context_, GrabPhase::move, selected_, event.x, event.y );
        } else if( panning_ ) {
            pan( event.x - finger_x_, event.y - finger_y_ );
        }
        finger_x_ = event.x;
        finger_y_ = event.y;
        return true;
    }
    finger_.reset();
    if( grabbing_ ) {
        grabbing_ = false;
        on_grab_( on_grab_context_,
                  event.action == PointerAction::up ? GrabPhase::drop : GrabPhase::cancel,
                  selected_, event.x, event.y );
        return true;
    }
    if( event.action == PointerAction::up && !panning_ && !preview_ ) {
        choose( node_at( event.x, event.y ) );
    }
    return true;
}

bool LayoutView::pinch( const PinchEvent &event )
{
    if( event.phase == PinchPhase::begin ) {
        pinch_scale_ = 1.0F;
        finger_.reset(); // the first finger's up selects nothing
        if( grabbing_ ) {
            grabbing_ = false;
            on_grab_( on_grab_context_, GrabPhase::cancel, selected_, finger_x_, finger_y_ );
        }
        return true;
    }
    if( event.scale > 0.0F && pinch_scale_ > 0.0F ) {
        zoom_by( event.scale / pinch_scale_, event.x, event.y );
        pinch_scale_ = event.scale;
    }
    return true;
}

} // namespace sq::gui
