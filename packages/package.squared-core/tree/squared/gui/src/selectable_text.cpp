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

void SelectableText::set_text( std::string_view text )
{
    text_.assign( text ); // into its own storage: no new string once it held as much
    selection_.set_caret( {} );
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
    selection_.select( { 0, at_char( from ) }, { 0, at_char( to ) } );
}

std::string_view SelectableText::selected_text() const noexcept
{
    const std::size_t from = std::min( selection_.from().column, text_.size() );
    const std::size_t to = std::min( selection_.to().column, text_.size() );
    return std::string_view( text_ ).substr( from, to - from );
}

float SelectableText::line_height( Painter &painter, const Skin &skin ) const
{
    return std::max( 1.0F,
                     painter.measure_text( "M", skin.label_style( "default" ).font.get() ).height );
}

void SelectableText::wrap( Painter &painter, const Skin &skin, float width,
                           std::vector<Row> &rows ) const
{
    const FontResource *font = skin.label_style( "default" ).font.get();
    const std::string_view text = text_;
    const auto fits = [&]( std::size_t first, std::size_t last ) {
        return painter.measure_text( text.substr( first, last - first ), font ).width <= width;
    };
    rows.clear();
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
    wrap( painter, skin, width, measured_ );
    return static_cast<float>( measured_.size() ) * line_height( painter, skin );
}

void SelectableText::layout( Painter &painter, const Skin &skin )
{
    if( laid_width_ != width() || rows_.empty() ) {
        wrap( painter, skin, width(), rows_ );
        laid_width_ = width();
    }
    line_h_ = line_height( painter, skin );
    if( const std::optional<TextPosition> tapped = selection_.layout( painter, skin ) ) {
        if( tapped_ != nullptr ) {
            tapped_( tapped_context_, *this, tapped->column ); // last: it may change this text
        }
    }
}

std::size_t SelectableText::offset_at( Painter &painter, const Skin &skin, float x, float y ) const
{
    const bool laid = laid_width_ == width() && !rows_.empty();
    if( !laid ) {
        wrap( painter, skin, width(), measured_ );
    }
    const std::vector<Row> &rows = laid ? rows_ : measured_;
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

std::size_t SelectableText::row_of( std::size_t at ) const noexcept
{
    // The first row it is inside, or ends; the last one past the text.
    for( std::size_t r = 0; r < rows_.size(); ++r ) {
        if( at < rows_[r].last ||
            ( at == rows_[r].last && ( r + 1 == rows_.size() || rows_[r + 1].first > at ) ) ) {
            return r;
        }
    }
    return rows_.empty() ? 0 : rows_.size() - 1;
}

TextPosition SelectableText::selection_place( Painter &painter, const Skin &skin, float x,
                                              float y ) const
{
    return { 0, offset_at( painter, skin, x, y ) };
}

std::pair<float, float> SelectableText::selection_point( Painter &painter, const Skin &skin,
                                                         TextPosition at ) const
{
    if( rows_.empty() ) {
        return { 0.0F, 0.0F };
    }
    const std::size_t r = row_of( at.column );
    const Row row = rows_[r];
    const std::size_t stop = std::clamp( at.column, row.first, row.last );
    const float x =
        painter
            .measure_text( std::string_view( text_ ).substr( row.first, stop - row.first ),
                           skin.label_style( "default" ).font.get() )
            .width;
    return { x, static_cast<float>( r ) * line_h_ };
}

std::pair<TextPosition, TextPosition>
SelectableText::selection_word( TextPosition at ) const noexcept
{
    const auto [from, to] = word_at( at.column );
    return { { 0, from }, { 0, to } };
}

std::pair<TextPosition, TextPosition>
SelectableText::selection_line( TextPosition at ) const noexcept
{
    // A line of the text, up to its line break: not a wrapped row.
    const std::string_view text = text_;
    const std::size_t where = std::min( at.column, text.size() );
    const std::size_t before = where == 0 ? std::string_view::npos : text.rfind( '\n', where - 1 );
    const std::size_t from = before == std::string_view::npos ? 0 : before + 1;
    const std::size_t to = std::min( text.find( '\n', where ), text.size() );
    return { { 0, from }, { 0, to } };
}

void SelectableText::selection_command( SelectionCommand command )
{
    if( command == SelectionCommand::copy ) {
        static_cast<void>( copy() );
    }
}

bool SelectableText::copy()
{
    const std::string_view copied = selected_text();
    if( copied.empty() ) {
        return false;
    }
    if( clipboard_ != nullptr && !clipboard_->set_text( copied ) ) {
        return false; // the platform refused: nothing was copied
    }
    if( copied_ != nullptr ) {
        copied_( copied_context_, *this, copied );
    }
    return true;
}

void SelectableText::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    selection_.act( delta_seconds );
}

void SelectableText::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const LabelStyle &style = skin.label_style( "default" );
    const FontResource *font = style.font.get();
    const graphics::Color color = color_.value_or(
        muted_ ? style.muted_text.value_or( skin.muted_text ) : style.text.value_or( skin.text ) );
    graphics::Color selection = skin.accent;
    selection.alpha *= 0.35F;
    const std::size_t from = selection_.from().column;
    const std::size_t to = selection_.to().column;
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
    selection_.paint_handles( painter, skin, x, y );
}

bool SelectableText::pointer_event( const PointerEvent &event )
{
    return selection_.pointer_event( event );
}

bool SelectableText::key_text( std::string_view text, app::KeyModifiers modifiers )
{
    if( !modifiers.control || modifiers.alt || modifiers.meta || text.size() != 1 ) {
        return false;
    }
    switch( text[0] | 0x20 ) {
        case 'a':
            selection_.select_all();
            invalidate_layout();
            return true;
        case 'c':
            static_cast<void>( copy() );
            return true;
        default:
            return false;
    }
}

bool SelectableText::keeps_drag( float /*dx*/, float /*dy*/ ) const noexcept
{
    return selection_.keeps_drag();
}

} // namespace sq::gui
