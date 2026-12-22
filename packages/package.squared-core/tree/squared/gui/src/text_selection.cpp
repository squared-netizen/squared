module sq.gui;

import sq.app;
import std;

namespace sq::gui
{

void TextSelection::select( TextPosition from, TextPosition to ) noexcept
{
    anchor_ = from;
    caret_ = to;
    handles_ = false;
    step_ = Step::word;
}

void TextSelection::set_caret( TextPosition at ) noexcept
{
    select( at, at );
}

void TextSelection::select_all() noexcept
{
    anchor_ = {};
    caret_ = host_->selection_end();
    step_ = Step::all;
}

int TextSelection::handle_at( float x, float y ) const noexcept
{
    if( !handles_shown() ) {
        return 0;
    }
    // The nearer knob within reach; on the end's own row, only right at the
    // end (a knob under the last row may be outside the widget, where no
    // finger reaches, and a tap on the words is the words').
    const float row = host_->selection_row_height();
    int best = 0;
    float nearest = handle_reach;
    for( int i = 0; i < 2; ++i ) {
        const auto [kx, ky] = knobs_[static_cast<std::size_t>( i )];
        const float row_top = ky - handle_radius - row;
        const bool on_row = y >= row_top && y < ky - handle_radius;
        const float dx = std::abs( x - kx );
        const float distance = on_row ? ( dx <= handle_radius ? dx : handle_reach + 1.0F )
                                      : std::hypot( x - kx, y - ky );
        if( distance <= nearest ) {
            nearest = distance;
            best = i + 1;
        }
    }
    return best;
}

bool TextSelection::pointer_event( const PointerEvent &event )
{
    switch( event.action ) {
        case PointerAction::down: {
            if( finger_ ) {
                return false;
            }
            const int handle = handle_at( event.x, event.y );
            const bool on_owner = event.x >= 0.0F && event.y >= 0.0F && event.x < owner_->width() &&
                                  event.y < owner_->height();
            if( handle == 0 && !on_owner ) {
                return false;
            }
            finger_ = event.pointer_id;
            down_x_ = event.x;
            down_y_ = event.y;
            held_ = 0.0;
            moved_ = false;
            pressed_long_ = false;
            handle_ = handle;
            if( handle != 0 ) {
                // The other end stays: the held one is the caret from here.
                const TextPosition start = from();
                const TextPosition end = to();
                anchor_ = handle == 1 ? end : start;
                caret_ = handle == 1 ? start : end;
                return true;
            }
            owner_->request_frame_in( long_press );
            return true;
        }
        case PointerAction::move:
            if( !finger_ || *finger_ != event.pointer_id ) {
                return false;
            }
            if( handle_ != 0 || pressed_long_ ) {
                drag_ = std::pair{ event.x, event.y };
                owner_->invalidate_layout();
                return true;
            }
            if( std::abs( event.x - down_x_ ) > Widget::touch_slop ||
                std::abs( event.y - down_y_ ) > Widget::touch_slop ) {
                moved_ = true; // a scroll, not a tap or a hold
            }
            return true;
        case PointerAction::up:
        case PointerAction::cancel: {
            if( !finger_ || *finger_ != event.pointer_id ) {
                return false;
            }
            finger_.reset();
            const int handle = handle_;
            handle_ = 0;
            if( event.action == PointerAction::cancel ) {
                return true;
            }
            if( handle != 0 || pressed_long_ ) {
                menu_on_layout_ = true; // once the layout has placed the drag
                owner_->invalidate_layout();
                return true;
            }
            if( !moved_ ) {
                tap_ = std::pair{ event.x, event.y };
                owner_->invalidate_layout();
            }
            return true;
        }
    }
    return false;
}

void TextSelection::act( double delta_seconds ) noexcept
{
    if( finger_ && !moved_ && !pressed_long_ && handle_ == 0 ) {
        held_ += delta_seconds;
        if( held_ >= long_press ) {
            pressed_long_ = true;
            hold_ = std::pair{ down_x_, down_y_ };
            owner_->invalidate_layout();
        } else {
            owner_->request_frame_in( long_press - held_ ); // held still: a frame when it is a hold
        }
    }
}

void TextSelection::hold_at( TextPosition at ) noexcept
{
    held_word_ = host_->selection_word( at );
    anchor_ = held_word_.first;
    caret_ = held_word_.second;
    handles_ = true;
    step_ = Step::word;
}

void TextSelection::drag_to( TextPosition at ) noexcept
{
    // A word at a time, the held word always in.
    const auto [first, last] = host_->selection_word( at );
    if( first < held_word_.first ) {
        anchor_ = held_word_.second;
        caret_ = first;
    } else {
        anchor_ = held_word_.first;
        caret_ = std::max( last, held_word_.second );
    }
}

void TextSelection::grow() noexcept
{
    // The word, then its line, then all of it (Material's selection pattern).
    const TextPosition start = from();
    const TextPosition end = to();
    const auto [line_from, line_to] = host_->selection_line( start );
    const bool whole_line = start == line_from && end >= line_to;
    if( step_ == Step::word && !whole_line ) {
        const auto [last_from, last_to] = host_->selection_line( end );
        static_cast<void>( last_from );
        anchor_ = line_from;
        caret_ = std::max( line_to, last_to );
        step_ = Step::line;
    } else {
        select_all();
    }
    handles_ = true;
}

std::optional<TextPosition> TextSelection::layout( Painter &painter, const Skin &skin )
{
    std::optional<TextPosition> tapped;
    if( !has_selection() ) {
        handles_ = false; // typed over, or moved by a key: a new selection shows none until held
    }
    if( hold_ ) {
        hold_at( host_->selection_place( painter, skin, hold_->first, hold_->second ) );
        hold_.reset();
    }
    if( drag_ ) {
        const TextPosition at =
            host_->selection_place( painter, skin, drag_->first, drag_->second );
        drag_.reset();
        if( pressed_long_ && handle_ == 0 ) {
            drag_to( at );
        } else {
            caret_ = at; // a handle: a character at a time
            step_ = Step::word;
        }
    }
    if( tap_ ) {
        const TextPosition at = host_->selection_place( painter, skin, tap_->first, tap_->second );
        // Inside: on the selected words, not past the text's last row.
        const float top = host_->selection_point( painter, skin, at ).second;
        const bool on_text =
            tap_->second >= top && tap_->second < top + host_->selection_row_height();
        const bool inside = has_selection() && on_text && at >= from() && at <= to();
        tap_.reset();
        if( inside && handles_ ) {
            grow();
            menu_on_layout_ = true;
        } else {
            set_caret( at );
            tapped = at; // the owner's: a caret, a link
        }
    }
    if( menu_on_layout_ ) {
        menu_on_layout_ = false;
        if( has_selection() ) {
            show_menu();
        }
    }
    return tapped;
}

void TextSelection::show_menu()
{
    auto menu = std::make_unique<ContextMenu>();
    const auto id = []( SelectionCommand command ) {
        return static_cast<std::uint32_t>( command );
    };
    if( host_->selection_offers( SelectionCommand::cut ) ) {
        menu->add( id( SelectionCommand::cut ), "Cut" );
        menu->set_enabled( id( SelectionCommand::cut ), has_selection() );
    }
    menu->add( id( SelectionCommand::copy ), "Copy" );
    menu->set_enabled( id( SelectionCommand::copy ), has_selection() );
    if( host_->selection_offers( SelectionCommand::paste ) ) {
        menu->add( id( SelectionCommand::paste ), "Paste" );
    }
    menu->add( id( SelectionCommand::select_all ), "Select all" );
    menu->set_on_choose( &TextSelection::chosen, this );
    // Under the selection's end, where the finger let go.
    const auto [x, y] = knobs_[1];
    const bool placed = handles_shown();
    static_cast<void>( ContextMenu::open( std::move( menu ), *owner_, placed ? x : down_x_,
                                          placed ? y + handle_radius : down_y_ ) );
}

void TextSelection::chosen( void *context, std::uint32_t id )
{
    auto &selection = *static_cast<TextSelection *>( context );
    const auto command = static_cast<SelectionCommand>( id );
    if( command == SelectionCommand::select_all ) {
        selection.select_all();
        selection.handles_ = true;
        selection.menu_on_layout_ = true; // Copy, now all of it is selected
    }
    selection.host_->selection_command( command );
    selection.owner_->invalidate_layout();
}

void TextSelection::paint_handles( Painter &painter, const Skin &skin, float x, float y ) const
{
    if( !handles_shown() ) {
        return;
    }
    const float row = host_->selection_row_height();
    const graphics::Color color = skin.accent;
    const std::array<TextPosition, 2> ends{ from(), to() };
    for( std::size_t i = 0; i < 2; ++i ) {
        const auto [px, top] = host_->selection_point( painter, skin, ends[i] );
        const float knob_y = top + row + handle_radius;
        knobs_[i] = { px, knob_y };
        const float cx = x + px;
        const float cy = y + knob_y;
        // A stem from the row's foot, then a round knob, in slices.
        painter.fill_rectangle( { cx - 1.0F, y + top, 2.0F, row + 2.0F }, color );
        constexpr int slices = 7;
        for( int s = 0; s < slices; ++s ) {
            const float t = ( ( static_cast<float>( s ) + 0.5F ) / slices * 2.0F ) - 1.0F;
            const float half = handle_radius * std::sqrt( std::max( 0.0F, 1.0F - ( t * t ) ) );
            const float h = 2.0F * handle_radius / slices;
            painter.fill_rectangle(
                { cx - half, cy - handle_radius + ( static_cast<float>( s ) * h ), half * 2.0F, h },
                color );
        }
    }
}

} // namespace sq::gui
