module sq.gui;

import std;

namespace sq::gui
{

Widget *Flow::add( std::unique_ptr<Widget> child )
{
    if( !child ) {
        return nullptr;
    }
    Widget &added = static_cast<Widget &>( add_actor( std::move( child ) ) );
    invalidate_layout();
    return &added;
}

void Flow::set_direction( Direction direction ) noexcept
{
    direction_ = direction;
    invalidate_layout();
}

void Flow::set_spacing( float spacing ) noexcept
{
    spacing_ = std::isfinite( spacing ) ? std::max( 0.0F, spacing ) : 0.0F;
    invalidate_layout();
}

Size Flow::minimum_size( Painter &painter, const Skin &skin ) const
{
    Size out{};
    for( std::size_t i = 0; i < child_count(); ++i ) {
        if( const auto *child = actor_cast<Widget>( child_at( i ) ) ) {
            const Size size = child->preferred_size( painter, skin );
            out.width = std::max( out.width, size.width );
            out.height = std::max( out.height, size.height );
        }
    }
    return out;
}

Size Flow::preferred_size( Painter &painter, const Skin &skin ) const
{
    const bool row = direction_ == Direction::row;
    float along = 0.0F;
    float across = 0.0F;
    std::size_t count = 0;
    for( std::size_t i = 0; i < child_count(); ++i ) {
        if( const auto *child = actor_cast<Widget>( child_at( i ) ) ) {
            const Size size = child->preferred_size( painter, skin );
            along += row ? size.width : size.height;
            across = std::max( across, row ? size.height : size.width );
            ++count;
        }
    }
    along += spacing_ * static_cast<float>( count > 0 ? count - 1 : 0 );
    return row ? Size{ along, across } : Size{ across, along };
}

void Flow::layout( Painter &painter, const Skin &skin )
{
    const bool row = direction_ == Direction::row;
    // Along a line: x for a row, y for a column; lines stack the other way.
    const float room = row ? width() : height();
    float along = 0.0F;
    float line_at = 0.0F;
    float line_size = 0.0F;
    lines_ = 0;
    for( std::size_t i = 0; i < child_count(); ++i ) {
        auto *child = actor_cast<Widget>( child_at( i ) );
        if( child == nullptr ) {
            continue;
        }
        const Size size = child->preferred_size( painter, skin );
        const float length = row ? size.width : size.height;
        const float thickness = row ? size.height : size.width;
        if( lines_ == 0 ) {
            lines_ = 1;
        } else if( along > 0.0F && along + length > room ) {
            // No room left on this line: the next one.
            line_at += line_size + spacing_;
            along = 0.0F;
            line_size = 0.0F;
            ++lines_;
        }
        if( row ) {
            child->set_bounds( along, line_at, size.width, size.height );
        } else {
            child->set_bounds( line_at, along, size.width, size.height );
        }
        child->invalidate_layout();
        child->validate_layout( painter, skin );
        along += length + spacing_;
        line_size = std::max( line_size, thickness );
    }
}

} // namespace sq::gui
