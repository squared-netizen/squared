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

/// The menu's items.
enum MenuItem : std::uint8_t {
    cut_item = 1,
    copy_item,
    paste_item,
    select_all_item,
};

} // namespace

TextField::TextField( std::string text )
    : text_( std::move( text ) )
{
    cursor_ = text_.size();
    anchor_ = cursor_;
}

void TextField::set_text( std::string_view text )
{
    text_.assign( text );
    cursor_ = text_.size();
    anchor_ = cursor_;
    invalidate_layout();
}

void TextField::set_cursor( std::size_t at ) noexcept
{
    cursor_ = on_character( text_, at );
    anchor_ = cursor_;
}

void TextField::select( std::size_t from, std::size_t to ) noexcept
{
    anchor_ = on_character( text_, from );
    cursor_ = on_character( text_, to );
}

std::string_view TextField::selected_text() const noexcept
{
    const std::size_t from = std::min( anchor_, cursor_ );
    const std::size_t to = std::max( anchor_, cursor_ );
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
    const std::size_t from = std::min( anchor_, cursor_ );
    text_.erase( from, std::max( anchor_, cursor_ ) - from );
    cursor_ = from;
    anchor_ = from;
    edited_ = true;
    return true;
}

void TextField::move_cursor( std::size_t to, bool extend ) noexcept
{
    cursor_ = to;
    if( !extend ) {
        anchor_ = to;
    }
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
        const std::size_t from = std::min( anchor_, cursor_ );
        const std::size_t to = std::max( anchor_, cursor_ );
        const float a = painter.measure_text( text.substr( 0, from ), style.font.get() ).width;
        const float b = painter.measure_text( text.substr( 0, to ), style.font.get() ).width;
        const float line = painter.measure_text( "M", style.font.get() ).height;
        painter.fill_rectangle( { x + style.horizontal_padding + a, text_y, b - a, line },
                                selection );
    }
    painter.draw_text( text_, x + style.horizontal_padding, text_y, style.font.get(), style.text );
    if( focused_ || caret_shown_ ) {
        const Size prefix = painter.measure_text( std::string_view( text_ ).substr( 0, cursor_ ),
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
}

bool TextField::pointer_event( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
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
                drag_x_ = event.x;
                invalidate_layout();
            } else if( std::abs( event.x - down_x_ ) > touch_slop ||
                       std::abs( event.y - down_y_ ) > touch_slop ) {
                moved_ = true; // a scroll, not a tap or a hold
            }
            return true;
        case PointerAction::up:
        case PointerAction::cancel:
            if( !finger_ || *finger_ != event.pointer_id ) {
                return false;
            }
            finger_.reset();
            if( event.action == PointerAction::cancel ) {
                return true;
            }
            if( pressed_long_ ) {
                menu_on_layout_ = true; // once the hold and the drag are placed
            } else if( !moved_ ) {
                tap_x_ = event.x; // the caret where it landed
            }
            invalidate_layout();
            return true;
    }
    return false;
}

void TextField::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    if( finger_ && !moved_ && !pressed_long_ ) {
        held_ += delta_seconds;
        if( held_ >= long_press ) {
            pressed_long_ = true;
            hold_x_ = down_x_;
            invalidate_layout();
        } else {
            request_frame_in( long_press - held_ ); // held still: a frame when it is a hold
        }
    }
}

bool TextField::keeps_drag( float /*dx*/, float /*dy*/ ) const noexcept
{
    return pressed_long_;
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
    if( tap_x_ ) {
        set_cursor( offset_at( painter, skin, *tap_x_ ) );
        tap_x_.reset();
    }
    if( hold_x_ ) {
        held_word_ = word_at( text_, offset_at( painter, skin, *hold_x_ ) );
        select( held_word_.first, held_word_.second );
        hold_x_.reset();
    }
    if( drag_x_ ) {
        // A word kept in: the selection grows from it either way.
        const std::size_t to = offset_at( painter, skin, *drag_x_ );
        if( to < held_word_.first ) {
            select( held_word_.second, to );
        } else {
            select( held_word_.first, std::max( to, held_word_.second ) );
        }
        drag_x_.reset();
    }
    if( menu_on_layout_ ) {
        menu_on_layout_ = false;
        show_menu();
    }
}

void TextField::show_menu()
{
    auto menu = std::make_unique<ContextMenu>();
    if( !read_only_ ) {
        menu->add( cut_item, "Cut" );
        menu->set_enabled( cut_item, has_selection() );
    }
    menu->add( copy_item, "Copy" );
    menu->set_enabled( copy_item, has_selection() );
    if( !read_only_ || pasted_ != nullptr ) {
        menu->add( paste_item, "Paste" );
    }
    menu->add( select_all_item, "Select all" );
    menu->set_on_choose( &TextField::chosen, this );
    static_cast<void>( ContextMenu::open( std::move( menu ), *this, down_x_, height() ) );
}

void TextField::chosen( void *context, std::uint32_t id )
{
    auto &field = *static_cast<TextField *>( context );
    switch( id ) {
        case cut_item:
            static_cast<void>( field.cut() );
            break;
        case copy_item:
            static_cast<void>( field.copy() );
            break;
        case paste_item:
            static_cast<void>( field.paste() );
            break;
        case select_all_item:
            field.select_all();
            break;
        default:
            break;
    }
    // The edit goes on in the field, as before the menu (a read-only one never had the focus).
    if( Popups *popups = field.read_only_ ? nullptr : popups_of( field ) ) {
        static_cast<void>( popups->focus( field ) );
    }
    field.invalidate_layout();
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
            move_cursor( has_selection() && !extend ? std::min( anchor_, cursor_ )
                                                    : previous_codepoint( text_, cursor_ ),
                         extend );
            return true;
        case app::Key::right:
            move_cursor( has_selection() && !extend ? std::max( anchor_, cursor_ )
                                                    : next_codepoint( text_, cursor_ ),
                         extend );
            return true;
        case app::Key::home:
            move_cursor( 0, extend );
            return true;
        case app::Key::end:
            move_cursor( text_.size(), extend );
            return true;
        case app::Key::backspace:
            if( !erase_selection() && cursor_ > 0 ) {
                const std::size_t previous = previous_codepoint( text_, cursor_ );
                text_.erase( previous, cursor_ - previous );
                cursor_ = previous;
                anchor_ = previous;
                edited_ = true;
            }
            invalidate_layout();
            return true;
        case app::Key::delete_key:
            if( !erase_selection() && cursor_ < text_.size() ) {
                text_.erase( cursor_, next_codepoint( text_, cursor_ ) - cursor_ );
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
    text_.insert( cursor_, text );
    cursor_ += text.size();
    anchor_ = cursor_;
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
    if( !focused ) {
        composition_.clear();
        if( edited_ ) {
            commit(); // left with changes: they are finished
        }
    }
}

bool TextField::focusable() const noexcept
{
    return enabled() && !read_only_;
}

} // namespace sq::gui
