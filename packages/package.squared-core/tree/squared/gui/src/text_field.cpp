module sq.gui;

import sq.app;
import std;

namespace sq::gui
{

// The helpers below were an anonymous namespace in the
// original single translation unit; they are shared now.
using namespace detail;

namespace
{

/// Letters, digits, '_' and every byte of a multi-byte character: a word's.
[[nodiscard]] bool word_byte( char c ) noexcept
{
    const auto byte = static_cast<unsigned char>( c );
    return byte >= 0x80 || std::isalnum( byte ) != 0 || c == '_';
}

/// The word at byte `at` (a lone character when it is none).
[[nodiscard]] std::pair<std::size_t, std::size_t> word_at( const std::string &text,
                                                           std::size_t at ) noexcept
{
    if( text.empty() ) {
        return { 0, 0 };
    }
    at = std::min( at, text.size() - 1 );
    if( !word_byte( text[at] ) ) {
        return { at, next_codepoint( text, at ) };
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

/// `at` kept inside `text`, on the start of a character.
[[nodiscard]] std::size_t on_character( const std::string &text, std::size_t at ) noexcept
{
    at = std::min( at, text.size() );
    while( at > 0 && at < text.size() &&
           ( static_cast<unsigned char>( text[at] ) & 0xC0U ) == 0x80U ) {
        --at;
    }
    return at;
}

} // namespace

TextField::TextField( std::string text )
    : text_( std::move( text ) )
{
    selection_.set_caret( { 0, text_.size() } );
}

void TextField::set_text( std::string_view text )
{
    text_.assign( text );
    selection_.set_caret( { 0, text_.size() } );
    invalidate_layout();
}

void TextField::set_cursor( std::size_t at ) noexcept
{
    selection_.set_caret( { 0, on_character( text_, at ) } );
}

void TextField::select( std::size_t from, std::size_t to ) noexcept
{
    selection_.select( { 0, on_character( text_, from ) }, { 0, on_character( text_, to ) } );
}

std::string_view TextField::selected_text() const noexcept
{
    const std::size_t from = std::min( selection_.from().column, text_.size() );
    const std::size_t to = std::min( selection_.to().column, text_.size() );
    return std::string_view( text_ ).substr( from, to - from );
}

app::ClipboardService *TextField::clipboard() noexcept
{
    return clipboard_ != nullptr ? clipboard_ : clipboard_of( *this );
}

bool TextField::copy()
{
    app::ClipboardService *board = clipboard();
    return has_selection() && board != nullptr && board->set_text( selected_text() );
}

bool TextField::cut()
{
    if( read_only_ || !copy() ) {
        return false;
    }
    erase_selection();
    invalidate_layout();
    return true;
}

bool TextField::paste()
{
    app::ClipboardService *board = clipboard();
    if( board == nullptr ) {
        return false;
    }
    std::string pasted( board->text( {} ), '\0' );
    pasted.resize( board->text( pasted ) );
    if( pasted_ != nullptr ) {
        pasted_( pasted_context_, *this, pasted ); // another's text: the owner puts it in
        return !pasted.empty();
    }
    if( read_only_ ) {
        return false;
    }
    // One line: a pasted line break would end the field's edit.
    std::ranges::replace( pasted, '\n', ' ' );
    std::erase( pasted, '\r' );
    if( pasted.empty() ) {
        return false;
    }
    return text_input( pasted );
}

bool TextField::erase_selection()
{
    if( !has_selection() ) {
        return false;
    }
    const std::size_t from = selection_.from().column;
    text_.erase( from, selection_.to().column - from );
    selection_.set_caret( { 0, from } );
    edited_ = true;
    return true;
}

void TextField::move_cursor( std::size_t to, bool extend ) noexcept
{
    selection_.select( extend ? selection_.anchor() : TextPosition{ 0, to }, { 0, to } );
}

void TextField::restore_edit( std::string_view text )
{
    set_text( text );
    edited_ = true;
}

void TextField::set_style( std::string style )
{
    style_ = std::move( style );
    invalidate_layout();
}

Size TextField::minimum_size( Painter &, const Skin &skin ) const
{
    const auto &style = skin.text_field_style( style_ );
    return { 80.0F, std::max( skin.minimum_touch_size, style.minimum_height ) };
}

Size TextField::preferred_size( Painter &painter, const Skin &skin ) const
{
    const auto &style = skin.text_field_style( style_ );
    const Size text_size = painter.measure_text(
        text_.empty() ? std::string_view{ "M" } : std::string_view{ text_ }, style.font.get() );
    return { std::max( 120.0F, text_size.width + 2.0F * style.horizontal_padding ),
             std::max( skin.minimum_touch_size, style.minimum_height ) };
}

void TextField::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const auto &style = skin.text_field_style( style_ );
    const DrawablePtr background = focused_ ? style.focused : style.normal;
    if( background ) {
        background->draw( painter, bounds_of( *this, x, y ) );
    }
    const float text_y =
        y + std::max( 0.0F,
                      ( height() - painter.measure_text( "M", style.font.get() ).height ) * 0.5F );
    if( has_selection() ) {
        // Behind the text, the cursor's colour faded, as TextArea draws it.
        graphics::Color selection = style.cursor;
        selection.alpha *= 0.35F;
        const std::string_view text = text_;
        const std::size_t from = selection_.from().column;
        const std::size_t to = selection_.to().column;
        const float a = painter.measure_text( text.substr( 0, from ), style.font.get() ).width;
        const float b = painter.measure_text( text.substr( 0, to ), style.font.get() ).width;
        const float line = painter.measure_text( "M", style.font.get() ).height;
        painter.fill_rectangle( { x + style.horizontal_padding + a, text_y, b - a, line },
                                selection );
    }
    painter.draw_text( text_, x + style.horizontal_padding, text_y, style.font.get(), style.text );
    if( focused_ || caret_shown_ ) {
        const Size prefix = painter.measure_text( std::string_view( text_ ).substr( 0, cursor() ),
                                                  style.font.get() );
        if( !composition_.empty() ) {
            const float composition_x = x + style.horizontal_padding + prefix.width;
            painter.draw_text( composition_, composition_x, text_y, style.font.get(),
                               style.cursor );
            const Size composition_size = painter.measure_text( composition_, style.font.get() );
            painter.fill_rectangle( { composition_x, text_y + composition_size.height - 1.0F,
                                      composition_size.width, 1.0F },
                                    style.cursor );
        }
        painter.fill_rectangle(
            { x + style.horizontal_padding + prefix.width, text_y, 1.0F, prefix.height },
            style.cursor );
    }
    selection_.paint_handles( painter, skin, x, y );
}

bool TextField::pointer_event( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    return selection_.pointer_event( event );
}

void TextField::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    selection_.act( delta_seconds );
}

bool TextField::keeps_drag( float /*dx*/, float /*dy*/ ) const noexcept
{
    return selection_.keeps_drag();
}

std::size_t TextField::offset_at( Painter &painter, const Skin &skin, float x ) const
{
    const auto &style = skin.text_field_style( style_ );
    const float at = x - style.horizontal_padding;
    // The character boundary nearest `at`: before a character when `at` is
    // in its left half, after it when in its right.
    std::size_t before = 0;
    float left = 0.0F;
    while( before < text_.size() ) {
        const std::size_t after = next_codepoint( text_, before );
        const float right =
            painter.measure_text( std::string_view( text_ ).substr( 0, after ), style.font.get() )
                .width;
        if( at < ( left + right ) * 0.5F ) {
            return before;
        }
        before = after;
        left = right;
    }
    return text_.size();
}

void TextField::layout( Painter &painter, const Skin &skin )
{
    Widget::layout( painter, skin );
    text_top_ = std::max(
        0.0F, ( height() -
                painter.measure_text( "M", skin.text_field_style( style_ ).font.get() ).height ) *
                  0.5F );
    // A tap outside the selection is the caret, where it landed: placed there already.
    if( selection_.layout( painter, skin ) && std::exchange( fresh_, false ) &&
        !edited_ ) {
        select_all(); // the tap that gave it the focus (set_select_on_focus)
    }
}

TextPosition TextField::selection_place( Painter &painter, const Skin &skin, float x,
                                         float /*y*/ ) const
{
    return { 0, offset_at( painter, skin, x ) };
}

std::pair<float, float> TextField::selection_point( Painter &painter, const Skin &skin,
                                                    TextPosition at ) const
{
    const auto &style = skin.text_field_style( style_ );
    const std::size_t stop = std::min( at.column, text_.size() );
    return { style.horizontal_padding +
                 painter
                     .measure_text( std::string_view( text_ ).substr( 0, stop ), style.font.get() )
                     .width,
             text_top_ };
}

std::pair<TextPosition, TextPosition> TextField::selection_word( TextPosition at ) const noexcept
{
    const auto [from, to] = word_at( text_, at.column );
    return { { 0, from }, { 0, to } };
}

bool TextField::selection_offers( SelectionCommand command ) const noexcept
{
    switch( command ) {
        case SelectionCommand::cut:
            return !read_only_;
        case SelectionCommand::paste:
            return !read_only_ || pasted_ != nullptr;
        default:
            return true;
    }
}

void TextField::selection_command( SelectionCommand command )
{
    switch( command ) {
        case SelectionCommand::cut:
            static_cast<void>( cut() );
            break;
        case SelectionCommand::copy:
            static_cast<void>( copy() );
            break;
        case SelectionCommand::paste:
            static_cast<void>( paste() );
            break;
        case SelectionCommand::select_all:
            break;
    }
    // The edit goes on in the field, as before the menu (a read-only one never had the focus).
    if( Popups *popups = read_only_ ? nullptr : popups_of( *this ) ) {
        static_cast<void>( popups->focus( *this ) );
    }
}

void TextField::set_on_commit( CommitCallback callback, void *context ) noexcept
{
    commit_ = callback;
    commit_context_ = context;
}

void TextField::commit()
{
    edited_ = false;
    if( commit_ != nullptr ) {
        commit_( commit_context_, *this );
    }
}

bool TextField::key_down( app::Key key, app::KeyModifiers modifiers )
{
    if( !enabled() || read_only_ ) {
        return false;
    }
    const bool extend = modifiers.shift;
    switch( key ) {
        case app::Key::enter:
            commit();
            return true;
        case app::Key::left:
            // A selection without Shift: the caret to its start.
            move_cursor( has_selection() && !extend ? selection_.from().column
                                                    : previous_codepoint( text_, cursor() ),
                         extend );
            return true;
        case app::Key::right:
            move_cursor( has_selection() && !extend ? selection_.to().column
                                                    : next_codepoint( text_, cursor() ),
                         extend );
            return true;
        case app::Key::home:
            move_cursor( 0, extend );
            return true;
        case app::Key::end:
            move_cursor( text_.size(), extend );
            return true;
        case app::Key::backspace:
            if( !erase_selection() && cursor() > 0 ) {
                const std::size_t previous = previous_codepoint( text_, cursor() );
                text_.erase( previous, cursor() - previous );
                selection_.set_caret( { 0, previous } );
                edited_ = true;
            }
            invalidate_layout();
            return true;
        case app::Key::delete_key:
            if( !erase_selection() && cursor() < text_.size() ) {
                text_.erase( cursor(), next_codepoint( text_, cursor() ) - cursor() );
                edited_ = true;
            }
            invalidate_layout();
            return true;
        default:
            return false;
    }
}

bool TextField::key_text( std::string_view text, app::KeyModifiers modifiers )
{
    if( !enabled() || !modifiers.control || modifiers.alt || modifiers.meta || text.size() != 1 ) {
        return false;
    }
    switch( text[0] | 0x20 ) {
        case 'a':
            select_all();
            return true;
        case 'c':
            static_cast<void>( copy() );
            return true;
        case 'x':
            static_cast<void>( cut() );
            invalidate_layout();
            return true;
        case 'v':
            static_cast<void>( paste() );
            return true;
        default:
            return false;
    }
}

bool TextField::text_input( std::string_view text )
{
    if( !enabled() || read_only_ || text.empty() ) {
        return false;
    }
    composition_.clear();
    erase_selection(); // typed over what is selected
    const std::size_t at = cursor();
    text_.insert( at, text );
    selection_.set_caret( { 0, at + text.size() } );
    edited_ = true;
    invalidate_layout();
    return true;
}

bool TextField::text_editing( std::string_view text, int, int )
{
    if( !enabled() ) {
        return false;
    }
    composition_.assign( text );
    return true;
}

void TextField::focus_changed( bool focused )
{
    focused_ = focused;
    fresh_ = focused && select_on_focus_;
    if( fresh_ ) {
        select_all(); // by a key, or the app: a tap says it again, in layout
    }
    if( !focused ) {
        composition_.clear();
        if( edited_ ) {
            commit(); // left with changes: they are finished
        }
    }
}

bool TextField::focusable() const noexcept
{
    // Read-only too, though a touch never focuses it (focus_on_touch): so a
    // touch to select leaves the focus, and its keyboard, where they were
    // (sqIDE's `:` line under the code; Jesse, 2026-12-23), and keys can
    // still reach it for Ctrl+A and Ctrl+C.
    return enabled();
}

} // namespace sq::gui
