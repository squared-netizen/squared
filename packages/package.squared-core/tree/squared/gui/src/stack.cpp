module sq.gui;

import std;

namespace sq::gui
{

// The helpers below were an anonymous namespace in the
// original single translation unit; they are shared now.
using namespace detail;

Widget &Stack::add( std::unique_ptr<Widget> child )
{
    if( !child ) {
        throw std::invalid_argument( "GUI widget must not be null" );
    }
    Widget &result = static_cast<Widget &>( add_actor( std::move( child ) ) );
    invalidate_layout();
    return result;
}

Size Stack::preferred_size( Painter &painter, const Skin &skin ) const
{
    Size result{};
    for( std::size_t index = 0; index < child_count(); ++index ) {
        if( const auto *child = actor_cast<Widget>( child_at( index ) ) ) {
            const Size size = child->preferred_size( painter, skin );
            result.width = std::max( result.width, size.width );
            result.height = std::max( result.height, size.height );
        }
    }
    return result;
}

float Stack::height_for_width( Painter &painter, const Skin &skin, float width ) const
{
    float tallest = 0.0F;
    for( std::size_t index = 0; index < child_count(); ++index ) {
        if( const auto *child = actor_cast<Widget>( child_at( index ) ) ) {
            tallest = std::max( tallest, child->height_for_width( painter, skin, width ) );
        }
    }
    return tallest;
}

void Stack::layout( Painter &painter, const Skin &skin )
{
    for( std::size_t index = 0; index < child_count(); ++index ) {
        if( auto *child = actor_cast<Widget>( child_at( index ) ) ) {
            child->set_bounds( 0.0F, 0.0F, width(), height() );
            child->validate_layout( painter, skin );
        }
    }
}

namespace
{

// Whether `found`, hit in the layer `layer`, is only the layer's empty space:
// the layer is a table, and so is `found` and everything between them (a
// group of keys in one cell of a HUD table). A table inside a widget, such as
// a panel's own lines, is that widget's, and takes its taps.
[[nodiscard]] bool layer_space( const Actor &layer, const Actor &found ) noexcept
{
    for( const Actor *at = &found;; at = at->parent() ) {
        if( at == nullptr || actor_cast<Table>( at ) == nullptr ) {
            return false;
        }
        if( at == &layer ) {
            return true;
        }
    }
}

} // namespace

Actor *Stack::hit( float local_x, float local_y, bool require_touchable ) noexcept
{
    if( !visible() || !contains( local_x, local_y ) ) {
        return nullptr;
    }
    for( std::size_t index = child_count(); index-- > 0; ) {
        Actor *child = child_at( index );
        if( child == nullptr ) {
            continue;
        }
        Actor *found = child->hit( local_x - child->x(), local_y - child->y(), require_touchable );
        // Nothing there, or only a table's empty space over another layer:
        // the layer under it. The bottom layer's is its own, as before.
        if( found == nullptr || ( index > 0 && layer_space( *child, *found ) ) ) {
            continue;
        }
        return found;
    }
    return !require_touchable || touchable() ? this : nullptr; // its own box, as a Group's
}

} // namespace sq::gui
