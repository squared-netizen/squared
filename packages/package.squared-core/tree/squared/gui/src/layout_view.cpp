module sq.gui;

import std;

namespace sq::gui
{

/// The selected node's outline, drawn over the layout: the view's last child,
/// since a widget paints before its children.
class LayoutView::Outline final : public Widget
{
    public:
        explicit Outline( const LayoutView &view ) noexcept
            : view_( view )
        {
            set_touchable( false );
        }

        void paint( Painter &painter, const Skin &, float stage_x, float stage_y ) const override
        {
            if( view_.selected_ == none ) {
                return;
            }
            const Rectangle at = view_.bounds_of( view_.selected_ );
            constexpr float thickness = 2.0F;
            painter.stroke_rectangle( { stage_x + at.x, stage_y + at.y, at.width, at.height },
                                      view_.outline_, thickness );
        }

    private:
        const LayoutView &view_;
};

LayoutView::LayoutView()
{
    clear_layout();
}

LayoutView::~LayoutView() = default;

void LayoutView::clear_layout()
{
    Group::clear();
    content_ = &static_cast<Table &>( add_actor( std::make_unique<Table>() ) );
    add_actor( std::make_unique<Outline>( *this ) );
    widgets_.clear();
    selected_ = none;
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
    if( hooks.custom != nullptr ) {
        mine.custom = custom;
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
}

std::unique_ptr<Widget> LayoutView::custom( void *context, std::string_view name )
{
    const auto &view = *static_cast<LayoutView *>( context );
    return view.given_.custom( view.given_.context, name );
}

void LayoutView::listed( void *, const Layout &, const LayoutNode &, List &list ) noexcept
{
    list.set_count( list_rows );
}

Widget *LayoutView::widget_of( std::size_t node ) const noexcept
{
    return node < widgets_.size() ? widgets_[node] : nullptr;
}

std::size_t LayoutView::node_at( float local_x, float local_y ) const noexcept
{
    if( content_ == nullptr ) {
        return none;
    }
    const Actor *at = content_->hit( local_x - content_->x(), local_y - content_->y(), false );
    for( ; at != nullptr && at != content_; at = at->parent() ) {
        const auto found = std::ranges::find( widgets_, at );
        if( found != widgets_.end() ) {
            return static_cast<std::size_t>( found - widgets_.begin() );
        }
    }
    return none;
}

Rectangle LayoutView::bounds_of( std::size_t node ) const noexcept
{
    const Widget *widget = widget_of( node );
    if( widget == nullptr ) {
        return {};
    }
    Rectangle at{ 0.0F, 0.0F, widget->width(), widget->height() };
    for( const Actor *actor = widget; actor != nullptr && actor != this; actor = actor->parent() ) {
        at.x += actor->x();
        at.y += actor->y();
    }
    return at;
}

void LayoutView::select( std::size_t node ) noexcept
{
    selected_ = node < widgets_.size() ? node : none;
}

Size LayoutView::preferred_size( Painter &painter, const Skin &skin ) const
{
    return content_->preferred_size( painter, skin );
}

void LayoutView::layout( Painter &painter, const Skin &skin )
{
    for( std::size_t index = 0; index < child_count(); ++index ) {
        if( auto *child = actor_cast<Widget>( child_at( index ) ) ) {
            child->set_bounds( 0.0F, 0.0F, width(), height() );
            child->invalidate_layout();
            child->validate_layout( painter, skin );
        }
    }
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
    if( event.action != PointerAction::down ) {
        return event.action == PointerAction::up || event.action == PointerAction::move;
    }
    const std::size_t node = node_at( event.x, event.y );
    if( node != selected_ ) {
        selected_ = node;
        if( on_select_ != nullptr ) {
            on_select_( on_select_context_, node );
        }
    }
    return true;
}

} // namespace sq::gui
