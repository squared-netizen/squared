module sq.gui;

import sq.app;
import std;

namespace sq::gui
{

using namespace detail;

namespace
{

/// Further than this a finger moves, and it scrolls instead of tapping.
constexpr float slop = 12.0F;
/// Held this long without moving, a finger selects the word under it.
constexpr double long_press = 0.5;

[[nodiscard]] bool continuation( char c ) noexcept
{
    return ( static_cast<unsigned char>( c ) & 0xC0U ) == 0x80U;
}

/// `column` moved back to the start of the character it is in.
[[nodiscard]] std::size_t on_boundary( std::string_view line, std::size_t column ) noexcept
{
    column = std::min( column, line.size() );
    while( column > 0 && column < line.size() && continuation( line[column] ) ) {
        --column;
    }
    return column;
}

[[nodiscard]] std::size_t previous( std::string_view line, std::size_t column ) noexcept
{
    if( column == 0 ) {
        return 0;
    }
    --column;
    while( column > 0 && continuation( line[column] ) ) {
        --column;
    }
    return column;
}

[[nodiscard]] std::size_t next( std::string_view line, std::size_t column ) noexcept
{
    if( column >= line.size() ) {
        return line.size();
    }
    ++column;
    while( column < line.size() && continuation( line[column] ) ) {
        ++column;
    }
    return column;
}

[[nodiscard]] bool word_byte( char c ) noexcept
{
    const auto u = static_cast<unsigned char>( c );
    return u >= 0x80U || std::isalnum( u ) != 0 || c == '_';
}

[[nodiscard]] std::size_t digits( std::size_t n ) noexcept
{
    std::size_t count = 1;
    while( n >= 10 ) {
        n /= 10;
        ++count;
    }
    return count;
}

} // namespace

TextArea::TextArea( std::string_view text )
    : own_( text )
{}

void TextArea::set_text( std::string_view text )
{
    model_ = nullptr;
    own_.set_text( text );
    caret_ = anchor_ = {};
    scroll_x_ = scroll_y_ = 0.0F;
    composition_.clear();
    invalidate_layout();
}

std::string TextArea::text() const
{
    if( model_ == nullptr ) {
        return own_.text();
    }
    std::string out;
    for( std::size_t i = 0; i < model_->line_count(); ++i ) {
        if( i > 0 ) {
            out += '\n';
        }
        out += model_->line( i );
    }
    return out;
}

void TextArea::set_model( const TextModel *model )
{
    model_ = model;
    seen_version_ = model == nullptr ? 0 : model->version();
    caret_ = anchor_ = {};
    scroll_x_ = scroll_y_ = 0.0F;
    composition_.clear();
    invalidate_layout();
}

const TextModel &TextArea::model() const noexcept
{
    return model_ != nullptr ? *model_ : static_cast<const TextModel &>( own_ );
}

TextBuffer *TextArea::buffer() noexcept
{
    return model_ == nullptr ? &own_ : nullptr;
}

void TextArea::set_read_only( bool read_only ) noexcept
{
    read_only_ = read_only;
    composition_.clear();
}

bool TextArea::read_only() const noexcept
{
    return read_only_ || model_ != nullptr;
}

void TextArea::set_line_numbers( bool on ) noexcept
{
    line_numbers_ = on;
    invalidate_layout();
}

TextPosition TextArea::clamp( TextPosition at ) const noexcept
{
    const TextModel &text = model();
    if( text.line_count() == 0 ) {
        return {};
    }
    at.line = std::min( at.line, text.line_count() - 1 );
    at.column = on_boundary( text.line( at.line ), at.column );
    return at;
}

void TextArea::set_caret( TextPosition at ) noexcept
{
    caret_ = anchor_ = clamp( at );
    reveal_ = true;
    invalidate_layout();
}

void TextArea::select( TextPosition from, TextPosition to ) noexcept
{
    anchor_ = clamp( from );
    caret_ = clamp( to );
    reveal_ = true;
    invalidate_layout();
}

void TextArea::select_all() noexcept
{
    const TextModel &text = model();
    const std::size_t last = text.line_count() == 0 ? 0 : text.line_count() - 1;
    select( {}, { last, text.line_count() == 0 ? 0 : text.line( last ).size() } );
}

std::string TextArea::selected_text() const
{
    const TextPosition from = std::min( anchor_, caret_ );
    const TextPosition to = std::max( anchor_, caret_ );
    if( model_ == nullptr ) {
        return own_.range( from, to );
    }
    std::string out;
    for( std::size_t i = from.line; i <= to.line && i < model_->line_count(); ++i ) {
        const std::string_view line = model_->line( i );
        const std::size_t start = i == from.line ? std::min( from.column, line.size() ) : 0;
        const std::size_t stop = i == to.line ? std::min( to.column, line.size() ) : line.size();
        if( i > from.line ) {
            out += '\n';
        }
        out += line.substr( start, stop - std::min( start, stop ) );
    }
    return out;
}

void TextArea::move_caret( TextPosition to, bool extend ) noexcept
{
    caret_ = clamp( to );
    if( !extend ) {
        anchor_ = caret_;
    }
    reveal_ = true;
    invalidate_layout();
}

void TextArea::erase_selection()
{
    if( !has_selection() ) {
        return;
    }
    const TextPosition from = std::min( anchor_, caret_ );
    own_.erase( from, std::max( anchor_, caret_ ) );
    caret_ = anchor_ = from;
}

void TextArea::changed()
{
    reveal_ = true;
    invalidate_layout();
    if( changed_ != nullptr ) {
        changed_( changed_context_, *this );
    }
}

app::ClipboardService *TextArea::clipboard() noexcept
{
    return clipboard_ != nullptr ? clipboard_ : clipboard_of( *this );
}

bool TextArea::copy()
{
    app::ClipboardService *board = clipboard();
    return has_selection() && board != nullptr && board->set_text( selected_text() );
}

bool TextArea::cut()
{
    if( read_only() || !copy() ) {
        return false;
    }
    erase_selection();
    changed();
    return true;
}

bool TextArea::paste()
{
    app::ClipboardService *board = clipboard();
    if( read_only() || board == nullptr ) {
        return false;
    }
    std::string pasted( board->text( {} ), '\0' );
    pasted.resize( board->text( pasted ) );
    std::erase( pasted, '\r' );
    if( pasted.empty() ) {
        return false;
    }
    insert( pasted );
    return true;
}

namespace
{

/// The menu's items.
enum MenuItem : std::uint8_t {
    cut_item = 1,
    copy_item,
    paste_item,
    select_all_item,
};

} // namespace

void TextArea::show_menu()
{
    auto menu = std::make_unique<ContextMenu>();
    if( !read_only() ) {
        menu->add( cut_item, "Cut" );
        menu->set_enabled( cut_item, has_selection() );
    }
    menu->add( copy_item, "Copy" );
    menu->set_enabled( copy_item, has_selection() );
    if( !read_only() ) {
        menu->add( paste_item, "Paste" );
    }
    menu->add( select_all_item, "Select all" );
    menu->set_on_choose( &TextArea::chosen, this );
    static_cast<void>( ContextMenu::open( std::move( menu ), *this, down_x_, down_y_ ) );
}

void TextArea::chosen( void *context, std::uint32_t id )
{
    auto &area = *static_cast<TextArea *>( context );
    switch( id ) {
        case cut_item:
            static_cast<void>( area.cut() );
            break;
        case copy_item:
            static_cast<void>( area.copy() );
            break;
        case paste_item:
            static_cast<void>( area.paste() );
            break;
        case select_all_item:
            area.select_all();
            break;
        default:
            break;
    }
    if( Popups *popups = popups_of( area ) ) {
        static_cast<void>( popups->focus( area ) );
    }
    area.invalidate_layout();
}

void TextArea::insert( std::string_view text )
{
    if( read_only() ) {
        return;
    }
    erase_selection();
    caret_ = anchor_ = own_.insert( caret_, text );
    changed();
}

bool TextArea::undo()
{
    if( read_only() ) {
        return false;
    }
    const std::optional<TextPosition> at = own_.undo();
    if( !at ) {
        return false;
    }
    caret_ = anchor_ = *at;
    changed();
    return true;
}

bool TextArea::redo()
{
    if( read_only() ) {
        return false;
    }
    const std::optional<TextPosition> at = own_.redo();
    if( !at ) {
        return false;
    }
    caret_ = anchor_ = *at;
    changed();
    return true;
}

void TextArea::set_scroll( float x, float y ) noexcept
{
    scroll_x_ = x;
    scroll_y_ = y;
    clamp_scroll();
}

void TextArea::clamp_scroll() noexcept
{
    const float content =
        ( static_cast<float>( model().line_count() ) * line_height_ ) + ( 2.0F * padding_ );
    scroll_y_ = std::clamp( scroll_y_, 0.0F, std::max( 0.0F, content - height() ) );
    const float view = std::max( 0.0F, width() - text_left() - padding_ );
    scroll_x_ = std::clamp( scroll_x_, 0.0F, std::max( 0.0F, widest_ - view ) );
}

void TextArea::set_style( std::string style )
{
    style_ = std::move( style );
    invalidate_layout();
}

Size TextArea::minimum_size( Painter &, const Skin &skin ) const
{
    const auto &style = skin.text_field_style( style_ );
    return { 80.0F, std::max( skin.minimum_touch_size, style.minimum_height ) };
}

Size TextArea::preferred_size( Painter &painter, const Skin &skin ) const
{
    const auto &style = skin.text_field_style( style_ );
    const float line = painter.measure_text( "M", style.font.get() ).height;
    return { 240.0F, ( 8.0F * line ) + ( 2.0F * style.horizontal_padding ) };
}

TextPosition TextArea::position_at( Painter &painter, const FontResource *font, float x,
                                    float y ) const
{
    const TextModel &text = model();
    if( text.line_count() == 0 ) {
        return {};
    }
    const float row = ( y + scroll_y_ - padding_ ) / line_height_;
    const std::size_t line =
        row <= 0.0F ? 0 : std::min( static_cast<std::size_t>( row ), text.line_count() - 1 );
    const std::string_view chars = text.line( line );
    const float along = x + scroll_x_ - text_left();
    std::size_t column = 0;
    float left = 0.0F;
    while( column < chars.size() ) {
        const std::size_t after = next( chars, column );
        const float right = painter.measure_text( chars.substr( 0, after ), font ).width;
        if( along < ( left + right ) * 0.5F ) {
            break;
        }
        column = after;
        left = right;
    }
    return { line, column };
}

void TextArea::scroll_to_caret( Painter &painter, const FontResource *font ) noexcept
{
    const float top = padding_ + ( static_cast<float>( caret_.line ) * line_height_ );
    if( top - padding_ < scroll_y_ ) {
        scroll_y_ = top - padding_;
    } else if( top + line_height_ + padding_ > scroll_y_ + height() ) {
        scroll_y_ = top + line_height_ + padding_ - height();
    }
    const std::string_view line = model().line( caret_.line );
    const float at = painter.measure_text( line.substr( 0, caret_.column ), font ).width;
    widest_ = std::max( widest_, at );
    const float view = std::max( 0.0F, width() - text_left() - padding_ );
    if( at < scroll_x_ ) {
        scroll_x_ = at;
    } else if( at > scroll_x_ + view ) {
        scroll_x_ = at - view;
    }
    clamp_scroll();
}

void TextArea::select_word() noexcept
{
    const std::string_view line = model().line( caret_.line );
    std::size_t from = caret_.column;
    std::size_t to = caret_.column;
    while( from > 0 && word_byte( line[from - 1] ) ) {
        --from;
    }
    while( to < line.size() && word_byte( line[to] ) ) {
        ++to;
    }
    anchor_ = { caret_.line, from };
    caret_ = clamp( { caret_.line, to } );
}

void TextArea::layout( Painter &painter, const Skin &skin )
{
    const auto &style = skin.text_field_style( style_ );
    const FontResource *font = style.font.get();
    const TextModel &text = model();
    seen_version_ = text.version();
    line_height_ = std::max( 1.0F, painter.measure_text( "M", font ).height );
    padding_ = style.horizontal_padding;
    gutter_ =
        line_numbers_
            ? painter.measure_text( std::string( digits( text.line_count() ), '0' ), font ).width +
                  padding_
            : 0.0F;
    caret_ = clamp( caret_ );
    anchor_ = clamp( anchor_ );

    // The widest line in view, and those near it, bound the sideways scroll.
    const auto first = static_cast<std::size_t>( std::max( 0.0F, scroll_y_ / line_height_ ) );
    const std::size_t rows = static_cast<std::size_t>( height() / line_height_ ) + 2;
    widest_ = 0.0F;
    for( std::size_t i = first; i < std::min( text.line_count(), first + rows ); ++i ) {
        widest_ = std::max( widest_, painter.measure_text( text.line( i ), font ).width );
    }

    if( tap_ ) {
        caret_ = anchor_ = position_at( painter, font, tap_->first, tap_->second );
        if( tap_word_ ) {
            select_word();
        }
        tap_.reset();
        reveal_ = true;
    }
    if( menu_on_layout_ ) {
        menu_on_layout_ = false;
        show_menu();
    }
    if( reveal_ ) {
        reveal_ = false;
        scroll_to_caret( painter, font );
    }
    clamp_scroll();
}

void TextArea::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    if( model_ != nullptr && model_->version() != seen_version_ ) {
        invalidate_layout();
    }
    if( finger_ && !moved_ && !pressed_long_ ) {
        held_ += delta_seconds;
        if( held_ >= long_press ) {
            pressed_long_ = true;
            tap_ = std::pair{ down_x_, down_y_ };
            tap_word_ = true;
            invalidate_layout();
        } else {
            request_frame_in( long_press - held_ ); // held still: a frame when it is a long press
        }
    }
}

void TextArea::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const auto &style = skin.text_field_style( style_ );
    const FontResource *font = style.font.get();
    const DrawablePtr background = focused_ ? style.focused : style.normal;
    if( background ) {
        background->draw( painter, bounds_of( *this, x, y ) );
    }
    const TextModel &text = model();
    painter.push_clip( bounds_of( *this, x, y ) );

    const auto first = static_cast<std::size_t>( std::max( 0.0F, scroll_y_ / line_height_ ) );
    const std::size_t rows = static_cast<std::size_t>( height() / line_height_ ) + 2;
    const std::size_t last = std::min( text.line_count(), first + rows );
    const float left = x + text_left() - scroll_x_;
    const TextPosition from = std::min( anchor_, caret_ );
    const TextPosition to = std::max( anchor_, caret_ );
    graphics::Color selection = style.cursor;
    selection.alpha *= 0.35F;
    graphics::Color dim = style.text;
    dim.alpha *= 0.45F;

    // The text, then the selection over it, clipped clear of the gutter.
    painter.push_clip( { x + text_left() - ( padding_ * 0.5F ), y,
                         std::max( 0.0F, width() - text_left() + ( padding_ * 0.5F ) ),
                         height() } );
    for( std::size_t i = first; i < last; ++i ) {
        const float top = y + padding_ + ( static_cast<float>( i ) * line_height_ ) - scroll_y_;
        const std::string_view line = text.line( i );
        painter.draw_text( line, left, top, font, style.text );
        if( from != to && i >= from.line && i <= to.line ) {
            const std::size_t start = i == from.line ? from.column : 0;
            const std::size_t stop = i == to.line ? to.column : line.size();
            const float a = painter.measure_text( line.substr( 0, start ), font ).width;
            float b = painter.measure_text( line.substr( 0, stop ), font ).width;
            if( i != to.line ) {
                b += line_height_ * 0.3F; // the line break, selected too
            }
            painter.fill_rectangle( { left + a, top, b - a, line_height_ }, selection );
        }
    }
    if( focused_ && !read_only() && caret_.line < text.line_count() ) {
        const float top =
            y + padding_ + ( static_cast<float>( caret_.line ) * line_height_ ) - scroll_y_;
        const std::string_view line = text.line( caret_.line );
        const float at = left + painter.measure_text( line.substr( 0, caret_.column ), font ).width;
        if( !composition_.empty() ) {
            painter.draw_text( composition_, at, top, font, style.cursor );
            const float wide = painter.measure_text( composition_, font ).width;
            painter.fill_rectangle( { at, top + line_height_ - 1.0F, wide, 1.0F }, style.cursor );
        }
        painter.fill_rectangle( { at, top, 1.0F, line_height_ }, style.cursor );
    }
    painter.pop_clip();

    if( line_numbers_ ) {
        for( std::size_t i = first; i < last; ++i ) {
            const float top = y + padding_ + ( static_cast<float>( i ) * line_height_ ) - scroll_y_;
            const std::string number = std::to_string( i + 1 );
            const float wide = painter.measure_text( number, font ).width;
            painter.draw_text( number, x + padding_ + gutter_ - padding_ - wide, top, font,
                               i == caret_.line ? style.text : dim );
        }
    }
    painter.pop_clip();
}

bool TextArea::pointer_event( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    switch( event.action ) {
        case PointerAction::down:
            if( !contains( event.x, event.y ) ) {
                return false;
            }
            finger_ = event.pointer_id;
            down_x_ = event.x;
            down_y_ = event.y;
            down_scroll_x_ = scroll_x_;
            down_scroll_y_ = scroll_y_;
            held_ = 0.0;
            moved_ = false;
            pressed_long_ = false;
            return true;
        case PointerAction::move:
            if( finger_ != event.pointer_id ) {
                return false;
            }
            if( std::abs( event.x - down_x_ ) > slop || std::abs( event.y - down_y_ ) > slop ) {
                moved_ = true;
            }
            if( moved_ && !pressed_long_ ) {
                set_scroll( down_scroll_x_ - ( event.x - down_x_ ),
                            down_scroll_y_ - ( event.y - down_y_ ) );
            }
            return true;
        case PointerAction::up:
            if( finger_ != event.pointer_id ) {
                return false;
            }
            if( !moved_ && !pressed_long_ ) {
                tap_ = std::pair{ down_x_, down_y_ };
                tap_word_ = false;
                invalidate_layout();
            } else if( pressed_long_ ) {
                menu_on_layout_ = true; // the word is selected: the menu, once laid out
                invalidate_layout();
            }
            finger_.reset();
            return true;
        case PointerAction::cancel:
            finger_.reset();
            return false;
    }
    return false;
}

bool TextArea::key_down( app::Key key, app::KeyModifiers modifiers )
{
    if( !enabled() ) {
        return false;
    }
    const TextModel &text = model();
    if( text.line_count() == 0 ) {
        return false;
    }
    const bool extend = modifiers.shift;
    const std::string_view line = text.line( caret_.line );
    const std::size_t last = text.line_count() - 1;
    const auto page = static_cast<std::size_t>( std::max( 1.0F, height() / line_height_ ) - 1.0F );
    switch( key ) {
        case app::Key::left:
            if( has_selection() && !extend ) {
                move_caret( std::min( anchor_, caret_ ), false );
            } else if( caret_.column > 0 ) {
                move_caret( { caret_.line, previous( line, caret_.column ) }, extend );
            } else if( caret_.line > 0 ) {
                move_caret( { caret_.line - 1, text.line( caret_.line - 1 ).size() }, extend );
            }
            return true;
        case app::Key::right:
            if( has_selection() && !extend ) {
                move_caret( std::max( anchor_, caret_ ), false );
            } else if( caret_.column < line.size() ) {
                move_caret( { caret_.line, next( line, caret_.column ) }, extend );
            } else if( caret_.line < last ) {
                move_caret( { caret_.line + 1, 0 }, extend );
            }
            return true;
        case app::Key::up:
            move_caret( caret_.line == 0 ? TextPosition{}
                                         : TextPosition{ caret_.line - 1, caret_.column },
                        extend );
            return true;
        case app::Key::down:
            move_caret( caret_.line == last ? TextPosition{ last, text.line( last ).size() }
                                            : TextPosition{ caret_.line + 1, caret_.column },
                        extend );
            return true;
        case app::Key::page_up:
            move_caret( { caret_.line - std::min( caret_.line, page ), caret_.column }, extend );
            return true;
        case app::Key::page_down:
            move_caret( { std::min( last, caret_.line + page ), caret_.column }, extend );
            return true;
        case app::Key::home:
            move_caret( { caret_.line, 0 }, extend );
            return true;
        case app::Key::end:
            move_caret( { caret_.line, line.size() }, extend );
            return true;
        case app::Key::enter:
            if( read_only() ) {
                return false;
            }
            insert( "\n" );
            return true;
        case app::Key::backspace:
            if( read_only() ) {
                return false;
            }
            if( has_selection() ) {
                erase_selection();
            } else if( caret_.column > 0 ) {
                const TextPosition from{ caret_.line, previous( line, caret_.column ) };
                own_.erase( from, caret_ );
                caret_ = anchor_ = from;
            } else if( caret_.line > 0 ) {
                const TextPosition from{ caret_.line - 1, text.line( caret_.line - 1 ).size() };
                own_.erase( from, caret_ );
                caret_ = anchor_ = from;
            } else {
                return true;
            }
            changed();
            return true;
        case app::Key::delete_key:
            if( read_only() ) {
                return false;
            }
            if( has_selection() ) {
                erase_selection();
            } else if( caret_.column < line.size() ) {
                own_.erase( caret_, { caret_.line, next( line, caret_.column ) } );
            } else if( caret_.line < last ) {
                own_.erase( caret_, { caret_.line + 1, 0 } );
            } else {
                return true;
            }
            changed();
            return true;
        default:
            return false;
    }
}

bool TextArea::key_text( std::string_view text, app::KeyModifiers modifiers )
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
            return true;
        case 'v':
            static_cast<void>( paste() );
            return true;
        case 'z':
            static_cast<void>( modifiers.shift ? redo() : undo() );
            return true;
        case 'y':
            static_cast<void>( redo() );
            return true;
        default:
            return false;
    }
}

bool TextArea::text_input( std::string_view text )
{
    if( !enabled() || read_only() || text.empty() ) {
        return false;
    }
    composition_.clear();
    insert( text );
    return true;
}

bool TextArea::text_editing( std::string_view text, int, int )
{
    if( !enabled() || read_only() ) {
        return false;
    }
    composition_.assign( text );
    return true;
}

void TextArea::focus_changed( bool focused )
{
    focused_ = focused;
    if( !focused ) {
        composition_.clear();
    }
}

bool TextArea::focusable() const noexcept
{
    return enabled();
}

} // namespace sq::gui
