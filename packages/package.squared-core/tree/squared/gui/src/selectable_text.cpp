module sq.gui;

import sq.app;
import std;

namespace sq::gui
{

namespace
{

[[nodiscard]] bool word_byte( char c ) noexcept
{
    const auto u = static_cast<unsigned char>( c );
    return ( u >= 'a' && u <= 'z' ) || ( u >= 'A' && u <= 'Z' ) || ( u >= '0' && u <= '9' ) ||
           u == '_' || u >= 0x80U; // a character past ASCII is a word's (é, ü)
}

/// The start of the character after the one at `at`.
[[nodiscard]] std::size_t next_char( std::string_view text, std::size_t at ) noexcept
{
    ++at;
    while( at < text.size() && ( static_cast<unsigned char>( text[at] ) & 0xC0U ) == 0x80U ) {
        ++at;
    }
    return std::min( at, text.size() );
}

} // namespace

SelectableText::SelectableText( std::string text )
    : text_( std::move( text ) )
{}

void SelectableText::set_text( std::string text )
{
    text_ = std::move( text );
    anchor_ = caret_ = 0;
    laid_width_ = -1.0F;
    invalidate_layout();
}

void SelectableText::select( std::size_t from, std::size_t to ) noexcept
{
    const auto at_char = [this]( std::size_t at ) {
        at = std::min( at, text_.size() );
        while( at > 0 && at < text_.size() &&
               ( static_cast<unsigned char>( text_[at] ) & 0xC0U ) == 0x80U ) {
            --at;
        }
        return at;
    };
    anchor_ = at_char( from );
    caret_ = at_char( to );
}

std::string_view SelectableText::selected_text() const noexcept
{
    const std::size_t from = std::min( anchor_, caret_ );
    const std::size_t to = std::max( anchor_, caret_ );
    return std::string_view( text_ ).substr( from, to - from );
}

float SelectableText::line_height( Painter &painter, const Skin &skin ) const
{
    return std::max( 1.0F,
                     painter.measure_text( "M", skin.label_style( "default" ).font.get() ).height );
}

std::vector<SelectableText::Row> SelectableText::wrap( Painter &painter, const Skin &skin,
                                                       float width ) const
{
    const FontResource *font = skin.label_style( "default" ).font.get();
    const std::string_view text = text_;
    const auto fits = [&]( std::size_t first, std::size_t last ) {
        return painter.measure_text( text.substr( first, last - first ), font ).width <= width;
    };
    std::vector<Row> rows;
    std::size_t first = 0;
    while( first < text.size() ) {
        const std::size_t end = std::min( text.find( '\n', first ), text.size() );
        // As many whole words as fit; a word wider than the row, at a character.
        std::size_t last = first;
        std::size_t at = first;
        while( at < end ) {
            std::size_t word_stop = at;
            while( word_stop < end && text[word_stop] != ' ' ) {
                ++word_stop;
            }
            std::size_t word_end = word_stop;
            while( word_end < end && text[word_end] == ' ' ) {
                ++word_end; // the spaces after a word stay on its row, unmeasured
            }
            if( fits( first, word_stop ) ) {
                last = word_end;
                at = word_end;
            } else if( last == first ) {
                // Alone and too wide: as many characters as fit, one at least.
                std::size_t cut = next_char( text, first );
                while( cut < word_stop && fits( first, next_char( text, cut ) ) ) {
                    cut = next_char( text, cut );
                }
                last = cut;
                break;
            } else {
                break;
            }
        }
        rows.push_back( { first, last } );
        first = last == end && end < text.size() ? end + 1 : last; // past a newline
    }
    if( rows.empty() || ( !text.empty() && text.back() == '\n' ) ) {
        rows.push_back( { text.size(), text.size() } );
    }
    return rows;
}

Size SelectableText::minimum_size( Painter &painter, const Skin &skin ) const
{
    return { painter.measure_text( "M", skin.label_style( "default" ).font.get() ).width,
             line_height( painter, skin ) };
}

Size SelectableText::preferred_size( Painter &painter, const Skin &skin ) const
{
    // Its longest line unwrapped; the height for a width is height_for_width's.
    const FontResource *font = skin.label_style( "default" ).font.get();
    float wide = 0.0F;
    std::size_t lines = 0;
    for( std::size_t first = 0; first <= text_.size(); ++lines ) {
        const std::size_t end = std::min( text_.find( '\n', first ), text_.size() );
        wide = std::max(
            wide,
            painter.measure_text( std::string_view( text_ ).substr( first, end - first ), font )
                .width );
        first = end + 1;
    }
    return { wide, static_cast<float>( lines ) * line_height( painter, skin ) };
}

float SelectableText::height_for_width( Painter &painter, const Skin &skin, float width ) const
{
    return static_cast<float>( wrap( painter, skin, width ).size() ) * line_height( painter, skin );
}

void SelectableText::layout( Painter &painter, const Skin &skin )
{
    if( laid_width_ != width() || rows_.empty() ) {
        rows_ = wrap( painter, skin, width() );
        laid_width_ = width();
    }
    line_h_ = line_height( painter, skin );
    if( hold_ ) {
        hold_at( offset_at( painter, skin, hold_->first, hold_->second ) );
        hold_.reset();
    }
    if( drag_ ) {
        drag_to( offset_at( painter, skin, drag_->first, drag_->second ) );
        drag_.reset();
    }
    if( copy_on_layout_ ) {
        copy_on_layout_ = false;
        copy();
    }
    if( tap_ ) {
        const std::size_t at = offset_at( painter, skin, tap_->first, tap_->second );
        tap_.reset();
        if( tapped_ != nullptr ) {
            tapped_( tapped_context_, *this, at ); // last: it may change this text
        }
    }
}

std::size_t SelectableText::offset_at( Painter &painter, const Skin &skin, float x, float y ) const
{
    const std::vector<Row> rows =
        laid_width_ == width() && !rows_.empty() ? rows_ : wrap( painter, skin, width() );
    const float line = line_height( painter, skin );
    const auto index = static_cast<std::size_t>( std::max( 0.0F, y / line ) );
    const Row row = rows[std::min( index, rows.size() - 1 )];
    const FontResource *font = skin.label_style( "default" ).font.get();
    const std::string_view text = text_;
    std::size_t at = row.first;
    while( at < row.last ) {
        const std::size_t next = next_char( text, at );
        // Past the middle of a character: after it.
        const float start =
            painter.measure_text( text.substr( row.first, at - row.first ), font ).width;
        const float end =
            painter.measure_text( text.substr( row.first, next - row.first ), font ).width;
        if( x < ( start + end ) * 0.5F ) {
            break;
        }
        at = next;
    }
    return at;
}

std::pair<std::size_t, std::size_t> SelectableText::word_at( std::size_t at ) const noexcept
{
    const std::string_view text = text_;
    if( text.empty() ) {
        return { 0, 0 };
    }
    at = std::min( at, text.size() - 1 );
    if( !word_byte( text[at] ) ) {
        return { at, next_char( text, at ) };
    }
    std::size_t from = at;
    while( from > 0 && word_byte( text[from - 1] ) ) {
        --from;
    }
    std::size_t to = at;
    while( to < text.size() && word_byte( text[to] ) ) {
        ++to;
    }
    return { from, to };
}

void SelectableText::hold_at( std::size_t at ) noexcept
{
    held_word_ = word_at( at );
    anchor_ = held_word_.first;
    caret_ = held_word_.second;
}

void SelectableText::drag_to( std::size_t at ) noexcept
{
    // A word at a time, the held word always in.
    const auto [from, to] = word_at( at );
    if( from < held_word_.first ) {
        anchor_ = held_word_.second;
        caret_ = from;
    } else {
        anchor_ = held_word_.first;
        caret_ = std::max( to, held_word_.second );
    }
}

void SelectableText::copy()
{
    const std::string_view copied = selected_text();
    if( copied.empty() ) {
        return;
    }
    if( clipboard_ != nullptr && !clipboard_->set_text( copied ) ) {
        return; // the platform refused: nothing was copied
    }
    if( copied_ != nullptr ) {
        copied_( copied_context_, *this, copied );
    }
}

void SelectableText::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    if( finger_ && !moved_ && !pressed_long_ ) {
        held_ += delta_seconds;
        if( held_ >= long_press ) {
            pressed_long_ = true;
            hold_ = std::pair{ down_x_, down_y_ };
            invalidate_layout();
        } else {
            request_frame_in( long_press - held_ ); // held still: a frame when it is a hold
        }
    }
}

void SelectableText::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const LabelStyle &style = skin.label_style( "default" );
    const FontResource *font = style.font.get();
    const graphics::Color color = color_.value_or( style.text.value_or( skin.text ) );
    graphics::Color selection = skin.accent;
    selection.alpha *= 0.35F;
    const std::size_t from = std::min( anchor_, caret_ );
    const std::size_t to = std::max( anchor_, caret_ );
    const std::string_view text = text_;
    float top = y;
    for( const Row &row : rows_ ) {
        const std::string_view shown = text.substr( row.first, row.last - row.first );
        if( from != to && from < row.last && to > row.first ) {
            const std::size_t start = std::max( from, row.first );
            const std::size_t stop = std::min( to, row.last );
            const float a =
                painter.measure_text( text.substr( row.first, start - row.first ), font ).width;
            const float b =
                painter.measure_text( text.substr( row.first, stop - row.first ), font ).width;
            painter.fill_rectangle( { x + a, top, b - a, line_h_ }, selection );
        }
        painter.draw_text( shown, x, top, font, color );
        top += line_h_;
    }
}

bool SelectableText::pointer_event( const PointerEvent &event )
{
    switch( event.action ) {
        case PointerAction::down:
            if( finger_ || !contains( event.x, event.y ) ) {
                return false;
            }
            finger_ = event.pointer_id;
            down_x_ = event.x;
            down_y_ = event.y;
            held_ = 0.0;
            moved_ = false;
            pressed_long_ = false;
            request_frame_in( long_press );
            return true;
        case PointerAction::move:
            if( !finger_ || *finger_ != event.pointer_id ) {
                return false;
            }
            if( pressed_long_ ) {
                drag_ = std::pair{ event.x, event.y };
                invalidate_layout();
            } else if( std::abs( event.x - down_x_ ) > touch_slop ||
                       std::abs( event.y - down_y_ ) > touch_slop ) {
                moved_ = true; // a scroll, not a tap or a hold
            }
            return true;
        case PointerAction::up:
        case PointerAction::cancel: {
            if( !finger_ || *finger_ != event.pointer_id ) {
                return false;
            }
            finger_.reset();
            if( event.action == PointerAction::cancel ) {
                return true;
            }
            if( pressed_long_ ) {
                // Copied once the layout has placed the hold and the drag.
                copy_on_layout_ = true;
                invalidate_layout();
            } else if( !moved_ ) {
                clear_selection();
                tap_ = std::pair{ event.x, event.y };
                invalidate_layout();
            }
            return true;
        }
    }
    return false;
}

bool SelectableText::keeps_drag( float /*dx*/, float /*dy*/ ) const noexcept
{
    return pressed_long_;
}

} // namespace sq::gui
