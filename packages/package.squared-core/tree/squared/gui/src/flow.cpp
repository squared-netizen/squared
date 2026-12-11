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

float Flow::room() const noexcept
{
    return direction_ == Direction::row ? width() : height();
}

Flow::Wrapped Flow::wrap( Painter &painter, const Skin &skin, float room,
                          std::vector<Spot> *spots ) const
{
    const bool row = direction_ == Direction::row;
    Wrapped out;
    float along = 0.0F;
    float line_at = 0.0F;
    float line_size = 0.0F;
    for( std::size_t i = 0; i < child_count(); ++i ) {
        const auto *child = actor_cast<Widget>( child_at( i ) );
        if( child == nullptr ) {
            continue;
        }
        Size size = child->preferred_size( painter, skin );
        if( row && size.width > room ) {
            // Longer than a line: a line long, as tall as that makes it.
            size = { room, child->height_for_width( painter, skin, room ) };
        }
        const float length = row ? size.width : size.height;
        const float thickness = row ? size.height : size.width;
        if( out.lines == 0 ) {
            out.lines = 1;
        } else if( along > 0.0F && along + length > room ) {
            // No room left on this line: the next one.
            out.along = std::max( out.along, std::max( 0.0F, along - spacing_ ) );
            line_at += line_size + spacing_;
            along = 0.0F;
            line_size = 0.0F;
            ++out.lines;
        }
        if( spots != nullptr ) {
            spots->push_back( { .child = i, .along = along, .line_at = line_at, .size = size } );
        }
        along += length + spacing_;
        line_size = std::max( line_size, thickness );
    }
    if( out.lines > 0 ) {
        out.along = std::max( out.along, std::max( 0.0F, along - spacing_ ) );
        out.across = line_at + line_size;
    }
    return out;
}

Flow::Wrapped Flow::one_line( Painter &painter, const Skin &skin ) const
{
    return wrap( painter, skin, std::numeric_limits<float>::infinity() );
}

Size Flow::minimum_size( Painter &painter, const Skin &skin ) const
{
    const bool row = direction_ == Direction::row;
    float widest = 0.0F;
    for( std::size_t i = 0; i < child_count(); ++i ) {
        if( const auto *child = actor_cast<Widget>( child_at( i ) ) ) {
            const Size size = child->preferred_size( painter, skin );
            widest = std::max( widest, row ? size.width : size.height );
        }
    }
    const float across =
        row ? preferred_size( painter, skin ).height : preferred_size( painter, skin ).width;
    return row ? Size{ widest, across } : Size{ across, widest };
}

Size Flow::preferred_size( Painter &painter, const Skin &skin ) const
{
    const Wrapped line = one_line( painter, skin );
    if( direction_ == Direction::row ) {
        return { line.along, line.across };
    }
    // A column wraps by its height: laid out, the columns that made.
    const float across = room() > 0.0F ? wrap( painter, skin, room() ).across : line.across;
    return { across, line.along };
}

float Flow::height_for_width( Painter &painter, const Skin &skin, float width ) const
{
    if( direction_ != Direction::row ) {
        return preferred_size( painter, skin ).height;
    }
    return wrap( painter, skin, width ).across;
}

void Flow::layout( Painter &painter, const Skin &skin )
{
    std::vector<Spot> spots;
    const Wrapped made = wrap( painter, skin, room(), &spots );
    lines_ = made.lines;
    // Along a line: x for a row, y for a column; lines stack the other way.
    const bool row = direction_ == Direction::row;
    for( const Spot &spot : spots ) {
        auto *child = actor_cast<Widget>( child_at( spot.child ) );
        if( row ) {
            child->set_bounds( spot.along, spot.line_at, spot.size.width, spot.size.height );
        } else {
            child->set_bounds( spot.line_at, spot.along, spot.size.width, spot.size.height );
        }
        child->validate_layout( painter, skin );
    }
    if( direction_ == Direction::column ) {
        const float asked = laid_out_ ? across_ : one_line( painter, skin ).across;
        relayout_ = made.across != asked;
        if( relayout_ ) {
            request_frame(); // laid out again at the next frame's act()
        }
        across_ = made.across;
        laid_out_ = true;
    }
}

void Flow::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    if( relayout_ ) {
        relayout_ = false;
        invalidate_layout();
    }
}

} // namespace sq::gui
