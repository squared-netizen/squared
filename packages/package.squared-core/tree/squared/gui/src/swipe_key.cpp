module sq.gui;

import sq.memory;
import std;

namespace sq::gui
{

namespace
{

constexpr float tau = 6.28318530718F;

/// Where direction `d` (0 north, clockwise) sits on the key: its edge's or
/// corner's third, as a share of the width and height from the top left.
std::pair<float, float> spot_of( int d ) noexcept
{
    static constexpr std::array<std::pair<float, float>, 8> spots{ {
        { 0.5F, 1.0F / 6.0F }, // north
        { 5.0F / 6.0F, 1.0F / 6.0F },
        { 5.0F / 6.0F, 0.5F }, // east
        { 5.0F / 6.0F, 5.0F / 6.0F },
        { 0.5F, 5.0F / 6.0F }, // south
        { 1.0F / 6.0F, 5.0F / 6.0F },
        { 1.0F / 6.0F, 0.5F }, // west
        { 1.0F / 6.0F, 1.0F / 6.0F },
    } };
    return spots[static_cast<std::size_t>( d & 7 )];
}

/// How many bytes of `text` fit `room`: all of them when it fits whole,
/// else the longest start that fits with "…" after it, never inside a
/// UTF-8 character. Measures only, so painting a key makes no string.
std::size_t fitted( Painter &painter, std::string_view text, float room, const FontResource *font )
{
    if( painter.measure_text( text, font ).width <= room ) {
        return text.size();
    }
    const float left = room - painter.measure_text( "…", font ).width;
    std::size_t n = text.size();
    while( n > 0 ) {
        --n;
        while( n > 0 && ( static_cast<unsigned char>( text[n] ) & 0xC0U ) == 0x80U ) {
            --n;
        }
        if( painter.measure_text( text.substr( 0, n ), font ).width <= left ) {
            break;
        }
    }
    return n;
}

} // namespace

SwipeKey::SwipeKey( std::string centre )
{
    labels_[0] = std::move( centre );
}

void SwipeKey::set_label( int direction, std::string text )
{
    if( direction < -1 || direction >= 8 ) {
        return;
    }
    labels_[static_cast<std::size_t>( direction ) + 1U] = std::move( text );
    invalidate_layout();
}

const std::string &SwipeKey::label( int direction ) const noexcept
{
    static const std::string none;
    if( direction < -1 || direction >= 8 ) {
        return none;
    }
    return labels_[static_cast<std::size_t>( direction ) + 1U];
}

void SwipeKey::set_style( std::string style )
{
    style_ = std::move( style );
    invalidate_layout();
}

void SwipeKey::set_edge_labels( float scale ) noexcept
{
    edge_labels_ = std::clamp( scale, 0.3F, 1.0F );
}

int SwipeKey::swiped() const noexcept
{
    const float dx = at_x_ - down_x_;
    const float dy = at_y_ - down_y_;
    const float need = std::min( width(), height() ) * swipe_share;
    if( std::hypot( dx, dy ) < std::max( need, 1.0F ) ) {
        return -1;
    }
    float angle = std::atan2( dx, -dy );
    if( angle < 0.0F ) {
        angle += tau;
    }
    const bool corners =
        !label( 1 ).empty() || !label( 3 ).empty() || !label( 5 ).empty() || !label( 7 ).empty();
    const int ways = corners ? 8 : 4;
    const float turn = angle / ( tau / static_cast<float>( ways ) );
    return ( static_cast<int>( std::floor( turn + 0.5F ) ) % ways ) * ( 8 / ways );
}

int SwipeKey::pending() const noexcept
{
    if( !pointer_ ) {
        return -2;
    }
    const int d = swiped();
    if( d >= 0 ) {
        return label( d ).empty() ? -2 : d;
    }
    return showing_all_ ? -2 : -1;
}

Size SwipeKey::minimum_size( Painter &, const Skin &skin ) const
{
    const float side =
        std::max( skin.button_style( style_ ).minimum_height, skin.minimum_touch_size );
    return { side, side };
}

Size SwipeKey::preferred_size( Painter &painter, const Skin &skin ) const
{
    const FontResource *font = skin.label_style( "default" ).font.get();
    const Size centre = painter.measure_text( label( -1 ), font );
    const Size least = minimum_size( painter, skin );
    // Room for the centre in the middle third, and an edge row above and
    // below it.
    return { std::max( least.width, centre.width * 3.0F ),
             std::max( least.height, centre.height * 3.0F ) };
}

void SwipeKey::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const ButtonStyle &style = skin.button_style( style_ );
    const DrawablePtr &background = !enabled() && style.disabled ? style.disabled
                                    : pointer_                   ? style.pressed
                                                                 : style.normal;
    if( background ) {
        background->draw( painter, { x, y, width(), height() } );
    }
    const FontResource *font = skin.label_style( "default" ).font.get();
    const int chosen = pending();
    // Each direction's label in its third, scaled to fit it.
    const float cell_w = width() / 3.0F;
    const float cell_h = height() / 3.0F;
    ScaledPainter scaled( painter, glyphs_ );
    for( int d = 0; d < 8; ++d ) {
        const std::string &text = label( d );
        if( text.empty() ) {
            continue;
        }
        const Size size = painter.measure_text( text, font );
        float scale = showing_all_ ? 1.0F : edge_labels_;
        if( size.width * scale > cell_w * 0.92F && size.width > 0.0F ) {
            scale = ( cell_w * 0.92F ) / size.width;
        }
        if( size.height * scale > cell_h * 0.92F && size.height > 0.0F ) {
            scale = std::min( scale, ( cell_h * 0.92F ) / size.height );
        }
        const auto [sx, sy] = spot_of( d );
        const float cx = x + ( width() * sx );
        const float cy = y + ( height() * sy );
        scaled.set_transform( cx - ( size.width * scale / 2.0F ),
                              cy - ( size.height * scale / 2.0F ), scale );
        const bool on = chosen == d || showing_all_;
        scaled.draw_text( text, 0.0F, 0.0F, font, on ? style.text : skin.muted_text );
    }
    if( showing_all_ ) {
        return;
    }
    // The centre's, in the middle third across (the whole width when no
    // west or east label takes its side), cut to fit.
    const std::string &centre = label( -1 );
    if( centre.empty() ) {
        return;
    }
    const bool sides = !label( 2 ).empty() || !label( 6 ).empty();
    const float room = ( sides ? cell_w : width() ) * 0.94F;
    const std::string_view whole = centre;
    const std::size_t keep = fitted( painter, whole, room, font );
    const Arena::Scope working = scratch().scope(); // the cut label, until it is drawn
    std::string_view shown = whole;
    if( keep < whole.size() ) {
        // Cut in the frame's scratch, so a frame makes no string.
        shown = scratch().format( "{}…", whole.substr( 0, keep ) );
    }
    const Size size = painter.measure_text( shown, font );
    painter.draw_text( shown, x + ( ( width() - size.width ) / 2.0F ),
                       y + ( ( height() - size.height ) / 2.0F ), font,
                       chosen == -1 ? style.text : skin.muted_text );
}

bool SwipeKey::pointer_event( const PointerEvent &event )
{
    if( event.action == PointerAction::down ) {
        if( !enabled() || pointer_ || !contains( event.x, event.y ) ) {
            return pointer_.has_value();
        }
        pointer_ = event.pointer_id;
        down_x_ = at_x_ = event.x;
        down_y_ = at_y_ = event.y;
        held_for_ = 0.0;
        showing_all_ = false;
        request_frame();
        return true;
    }
    if( !pointer_ || *pointer_ != event.pointer_id ) {
        return false;
    }
    at_x_ = event.x;
    at_y_ = event.y;
    if( event.action == PointerAction::move ) {
        request_frame();
        return true;
    }
    const int choice = event.action == PointerAction::up ? pending() : -2;
    pointer_.reset();
    showing_all_ = false;
    request_frame();
    if( choice >= -1 && chosen_ != nullptr ) {
        chosen_( chosen_context_, choice );
    }
    return true;
}

void SwipeKey::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    if( !pointer_ || showing_all_ ) {
        return;
    }
    if( swiped() >= 0 ) {
        held_for_ = 0.0; // moving: not a hold
        return;
    }
    held_for_ += delta_seconds;
    request_frame();
    if( held_for_ >= hold ) {
        showing_all_ = true;
    }
}

} // namespace sq::gui
