module sq.gui;

import sq.app;
import std;

namespace sq::gui
{

// The helpers below were an anonymous namespace in the
// original single translation unit; they are shared now.
using namespace detail;

Size Widget::minimum_size( Painter &, const Skin & ) const
{
    return {};
}

Size Widget::preferred_size( Painter &, const Skin & ) const
{
    return { width(), height() };
}

float Widget::height_for_width( Painter &painter, const Skin &skin, float ) const
{
    return preferred_size( painter, skin ).height;
}

Size Widget::maximum_size( Painter &, const Skin & ) const
{
    const float infinity = std::numeric_limits<float>::infinity();
    return { infinity, infinity };
}

SizeHints Widget::size_hints( Painter &painter, const Skin &skin ) const
{
    SizeHints hints{ minimum_size( painter, skin ), preferred_size( painter, skin ),
                     maximum_size( painter, skin ) };
    hints.preferred.width =
        clamp_dimension( hints.preferred.width, hints.minimum.width, hints.maximum.width );
    hints.preferred.height =
        clamp_dimension( hints.preferred.height, hints.minimum.height, hints.maximum.height );
    return hints;
}

void Widget::invalidate_layout() noexcept
{
    layout_valid_ = false;
    if( auto *widget = actor_cast<Widget>( parent() ) ) {
        widget->invalidate_layout();
    }
}

void Widget::invalidate_tree() noexcept
{
    invalidate_layout();
    const auto down = []( auto &self, Actor &actor ) noexcept -> void {
        auto *group = actor_cast<Group>( &actor );
        if( group == nullptr ) {
            return;
        }
        for( std::size_t index = 0; index < group->child_count(); ++index ) {
            Actor *child = group->child_at( index );
            if( auto *widget = actor_cast<Widget>( child ) ) {
                widget->layout_valid_ = false;
            }
            self( self, *child );
        }
    };
    down( down, *this );
}

void Widget::resized() noexcept
{
    layout_valid_ = false;
}

void Widget::validate_layout( Painter &painter, const Skin &skin )
{
    if( layout_valid_ ) {
        return;
    }
    layout( painter, skin );
    layout_valid_ = true;
}

void Widget::layout( Painter &painter, const Skin &skin )
{
    for( std::size_t index = 0; index < child_count(); ++index ) {
        if( auto *child = actor_cast<Widget>( child_at( index ) ) ) {
            child->validate_layout( painter, skin );
        }
    }
}

void Widget::paint( Painter &, const Skin &, float, float ) const
{}

bool Widget::pointer_event( const PointerEvent & )
{
    return false;
}

bool Widget::intercept_pointer( const PointerEvent & )
{
    return false;
}

bool Widget::keeps_drag( float, float ) const noexcept
{
    return false;
}

bool Widget::pinch( const PinchEvent & )
{
    return false;
}

bool Widget::keeps_fingers( float, float ) const
{
    return false;
}

bool Widget::key_down( app::Key, app::KeyModifiers )
{
    return false;
}

bool Widget::text_input( std::string_view )
{
    return false;
}

bool Widget::key_text( std::string_view, app::KeyModifiers )
{
    return false;
}

bool Widget::text_editing( std::string_view, int, int )
{
    return false;
}

void Widget::focus_changed( bool )
{}

bool Widget::focusable() const noexcept
{
    return false;
}
bool Widget::wants_text_input() const noexcept
{
    return false;
}
bool Widget::focus_on_touch() const noexcept
{
    return wants_text_input();
}

bool Widget::keyboard_on_focus() const noexcept
{
    return wants_text_input();
}

void Widget::request_frame_in( double seconds ) noexcept
{
    // A widget not on the screen at the last frame (a tab not chosen, a
    // panel slid off) wants nothing drawn: its frames are not asked for.
    if( !painted_ ) {
        return;
    }
    Actor *top = this;
    for( Actor *current = this; current != nullptr; current = current->parent() ) {
        if( !current->visible() ) {
            return;
        }
        top = current;
    }
    if( auto *root = actor_cast<RootGroup>( top ) ) {
        root->ask_frame_in( seconds );
    }
}

void Widget::set_tooltip( std::string text )
{
    if( text.empty() ) {
        clear_tooltip();
        return;
    }
    set_tooltip_factory( [text = std::move( text )]() {
        auto stack = std::make_unique<Stack>();
        stack->add( std::make_unique<Panel>( "tooltip" ) );
        auto margin = std::make_unique<MarginContainer>( Insets{ 8.0F, 6.0F, 8.0F, 6.0F } );
        static_cast<void>( margin->set_content( std::make_unique<Label>( text ) ) );
        stack->add( std::move( margin ) );
        return stack;
    } );
}

void Widget::set_tooltip_factory( TooltipFactory factory )
{
    tooltip_factory_ = std::move( factory );
}

void Widget::clear_tooltip() noexcept
{
    tooltip_factory_ = {};
}

void Widget::input_event( InputEvent &event )
{
    bool handled = false;
    switch( event.type ) {
        case InputType::pointer_move:
        case InputType::pointer_down:
        case InputType::pointer_up:
        case InputType::pointer_cancel: {
            PointerAction action = PointerAction::move;
            if( event.type == InputType::pointer_down ) {
                action = PointerAction::down;
            } else if( event.type == InputType::pointer_up ) {
                action = PointerAction::up;
            } else if( event.type == InputType::pointer_cancel ) {
                action = PointerAction::cancel;
            }
            handled = pointer_event(
                { action, event.pointer_id, event.local_x(), event.local_y(), event.button } );
            break;
        }
        case InputType::key_down:
            if( event.key == app::Key::unknown ) {
                return;
            }
            handled = key_down( event.key, event.modifiers );
            break;
        default:
            break;
    }
    if( handled ) {
        event.handle();
        event.stop();
    }
}

void Widget::input_capture( InputEvent &event )
{
    PointerAction action = PointerAction::move;
    switch( event.type ) {
        case InputType::pointer_move:
            break;
        case InputType::pointer_down:
            action = PointerAction::down;
            break;
        case InputType::pointer_up:
            action = PointerAction::up;
            break;
        case InputType::pointer_cancel:
            action = PointerAction::cancel;
            break;
        default:
            return;
    }
    // A drag that a widget inside keeps (one that drags itself, a scroll
    // pane along what it scrolls) stays there: this one is told the pointer
    // is not its. Nearer than the slop it is no drag yet.
    const float dx = event.stage_x - event.down_x;
    const float dy = event.stage_y - event.down_y;
    if( action == PointerAction::move &&
        ( std::abs( dx ) > touch_slop || std::abs( dy ) > touch_slop ) ) {
        for( const Actor *actor = event.target(); actor != nullptr && actor != this;
             actor = actor->parent() ) {
            const auto *widget = actor_cast<Widget>( actor );
            if( widget != nullptr && widget->keeps_drag( dx, dy ) ) {
                action = PointerAction::cancel;
                break;
            }
        }
    }
    if( intercept_pointer(
            { action, event.pointer_id, event.local_x(), event.local_y(), event.button } ) &&
        action != PointerAction::cancel ) {
        event.claim();
    }
}

void paint_tree( const Actor &actor, Painter &painter, const Skin &skin, float parent_x,
                 float parent_y )
{
    if( !actor.visible() ) {
        return;
    }
    const float x = parent_x + actor.x();
    const float y = parent_y + actor.y();
    const auto *widget = actor_cast<Widget>( &actor );
    if( widget ) {
        painter.push_clip( { x, y, widget->width(), widget->height() } );
        widget->paint( painter, skin, x, y );
    }
    if( const auto *group = actor_cast<Group>( &actor ) ) {
        for( std::size_t index = 0; index < group->child_count(); ++index ) {
            paint_tree( *group->child_at( index ), painter, skin, x, y );
        }
    }
    if( widget ) {
        painter.pop_clip();
    }
}

} // namespace sq::gui
