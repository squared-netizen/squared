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
        // the layer under it. A table inside a table layer is the layer's
        // too (a group of keys in one cell), so its empty space is as well.
        // The bottom layer's is its own, as before.
        if( found == nullptr || ( index > 0 && actor_cast<Table>( child ) != nullptr &&
                                  actor_cast<Table>( found ) != nullptr ) ) {
            continue;
        }
        return found;
    }
    return !require_touchable || touchable() ? this : nullptr; // its own box, as a Group's
}

} // namespace sq::gui
