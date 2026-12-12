module sq.gui;

import sq.app;
import std;

namespace sq::gui
{

using namespace detail;

namespace
{

/// FNV-1a over 64 bits: what the menu's measures and drawing depend on.
class Hash final
{
    public:
        void mix( std::uint64_t value ) noexcept
        {
            for( int i = 0; i < 8; ++i ) {
                value_ = ( value_ ^ ( value & 0xFFU ) ) * prime;
                value >>= 8U;
            }
        }
        void mix( float value ) noexcept
        {
            mix( std::uint64_t{ std::bit_cast<std::uint32_t>( value ) } );
        }
        void mix( const void *pointer ) noexcept
        {
            mix( static_cast<std::uint64_t>( reinterpret_cast<std::uintptr_t>( pointer ) ) );
        }
        void mix( graphics::Color color ) noexcept
        {
            mix( color.red );
            mix( color.green );
            mix( color.blue );
            mix( color.alpha );
        }
        [[nodiscard]] std::uint64_t value() const noexcept { return value_ | 1U; } // never 0

    private:
        static constexpr std::uint64_t prime = 1099511628211ULL;
        std::uint64_t value_ = 14695981039346656037ULL;
};

/// `text` cut to at most `most` bytes, not inside a character.
[[nodiscard]] std::string_view cut_text( std::string_view text, std::size_t most ) noexcept
{
    if( text.size() <= most ) {
        return text;
    }
    std::size_t end = most;
    while( end > 0 && ( static_cast<unsigned char>( text[end] ) & 0xC0U ) == 0x80U ) {
        --end;
    }
    return text.substr( 0, end );
}

/// A key an item may answer to: an ASCII letter or digit.
[[nodiscard]] bool key_letter( char key ) noexcept
{
    return ( key >= 'a' && key <= 'z' ) || ( key >= 'A' && key <= 'Z' ) ||
           ( key >= '0' && key <= '9' );
}

} // namespace

// ---- opening ----------------------------------------------------------------------------------

ContextMenu *ContextMenu::open( std::unique_ptr<ContextMenu> menu, Widget &owner, float x, float y,
                                Popups::Closed closed, void *context )
{
    return open( std::move( menu ), owner, Rectangle{ x, y, 0.0F, 0.0F }, PopupPlace::below, closed,
                 context );
}

ContextMenu *ContextMenu::open( std::unique_ptr<ContextMenu> menu, Widget &owner, Rectangle anchor,
                                PopupPlace place, Popups::Closed closed, void *context )
{
    if( !menu || menu->items_.empty() ) {
        return nullptr;
    }
    Popups *popups = popups_of( owner );
    if( popups == nullptr ) {
        return nullptr;
    }
    const Rectangle at = root_bounds( owner );
    const Rectangle in_root{ at.x + anchor.x, at.y + anchor.y, anchor.width, anchor.height };
    ContextMenu *menu_shown = menu.get();
    if( focus_visible( owner ) ) {
        // Opened from the keyboard: the first item lit, so Enter chooses it.
        static_cast<void>( menu_shown->move_highlight( 1 ) );
    }
    if( popups->open( owner, std::move( menu ), in_root, place, closed, context ) == nullptr ) {
        return nullptr;
    }
    return menu_shown;
}

// ---- items ------------------------------------------------------------------------------------

void ContextMenu::add( std::uint32_t id, std::string_view label, std::string_view hint,
                       MenuFlags flags, char key )
{
    if( items_.size() >= std::size_t{ none } - 1 ) {
        return;
    }
    const std::string_view words = cut_text( label, max_text );
    const std::string_view aside = cut_text( hint, max_text );
    if( text_.size() + words.size() + aside.size() > std::numeric_limits<std::uint32_t>::max() ) {
        return;
    }
    Item item;
    item.id = id;
    item.text = static_cast<std::uint32_t>( text_.size() );
    item.length = static_cast<std::uint16_t>( words.size() );
    item.hint = static_cast<std::uint16_t>( aside.size() );
    item.flags = static_cast<std::uint8_t>( ( flags.disabled ? disabled_flag : 0U ) |
                                            ( flags.danger ? danger_flag : 0U ) );
    item.key = key_letter( key ) ? key : '\0';
    text_.append( words );
    text_.append( aside );
    items_.push_back( item );
    ++version_;
    invalidate_layout();
}

void ContextMenu::add_separator()
{
    if( items_.empty() || items_.size() >= std::size_t{ none } - 1 ) {
        return; // a line over nothing separates nothing
    }
    Item item;
    item.text = static_cast<std::uint32_t>( text_.size() );
    item.flags = separator_flag;
    items_.push_back( item );
    ++version_;
    invalidate_layout();
}

void ContextMenu::set_title( std::string_view title )
{
    const std::string_view kept = cut_text( title, max_text );
    const auto shift = static_cast<std::int64_t>( kept.size() ) - std::int64_t{ title_ };
    text_.replace( 0, title_, kept );
    for( Item &item : items_ ) {
        item.text = static_cast<std::uint32_t>( std::int64_t{ item.text } + shift );
    }
    title_ = static_cast<std::uint16_t>( kept.size() );
    ++version_;
    invalidate_layout();
}

bool ContextMenu::set_enabled( std::uint32_t id, bool enabled )
{
    const std::uint32_t index = index_of( id );
    if( index == none ) {
        return false;
    }
    Item &item = items_[index];
    const auto was = item.flags;
    if( enabled ) {
        item.flags &= static_cast<std::uint8_t>( ~disabled_flag );
    } else {
        item.flags |= disabled_flag;
        if( highlighted_ == index ) {
            highlighted_ = none;
        }
        if( pressed_ == index ) {
            pressed_ = none;
        }
    }
    if( item.flags != was ) {
        ++version_;
    }
    return true;
}

void ContextMenu::set_on_choose( Chosen chosen, void *context ) noexcept
{
    chosen_ = chosen;
    context_ = context;
}

void ContextMenu::set_style( std::string style )
{
    style_ = std::move( style );
    invalidate_layout();
}

std::uint32_t ContextMenu::item_count() const noexcept
{
    return static_cast<std::uint32_t>( std::ranges::count_if(
        items_, []( const Item &item ) { return ( item.flags & separator_flag ) == 0U; } ) );
}

std::uint32_t ContextMenu::index_of( std::uint32_t id ) const noexcept
{
    for( std::size_t index = 0; index < items_.size(); ++index ) {
        if( items_[index].id == id && ( items_[index].flags & separator_flag ) == 0U ) {
            return static_cast<std::uint32_t>( index );
        }
    }
    return none;
}

std::string_view ContextMenu::label_at( std::uint32_t index ) const noexcept
{
    if( index >= items_.size() ) {
        return {};
    }
    return std::string_view( text_ ).substr( items_[index].text, items_[index].length );
}

std::string_view ContextMenu::hint_at( std::uint32_t index ) const noexcept
{
    if( index >= items_.size() ) {
        return {};
    }
    const Item &item = items_[index];
    return std::string_view( text_ ).substr( std::size_t{ item.text } + item.length, item.hint );
}

std::string_view ContextMenu::title() const noexcept
{
    return std::string_view( text_ ).substr( 0, title_ );
}

std::size_t ContextMenu::memory_used() const noexcept
{
    return sizeof( ContextMenu ) + ( items_.capacity() * sizeof( Item ) ) + text_.capacity();
}

// ---- the highlight and choosing ----------------------------------------------------------------

bool ContextMenu::choosable( std::uint32_t index ) const noexcept
{
    return index < items_.size() &&
           ( items_[index].flags & ( separator_flag | disabled_flag ) ) == 0U;
}

std::uint32_t ContextMenu::lit() const noexcept
{
    if( pressed_ != none && !dragging_ ) {
        return pressed_;
    }
    return highlighted_;
}

std::uint32_t ContextMenu::highlighted() const noexcept
{
    return lit();
}

bool ContextMenu::move_highlight( std::int32_t by )
{
    if( items_.empty() || by == 0 ) {
        return false;
    }
    const auto count = static_cast<std::int64_t>( items_.size() );
    // From the item lit, or from before the first (after the last) when none is.
    std::int64_t at = by > 0 ? -1 : count;
    if( highlighted_ != none ) {
        at = static_cast<std::int64_t>( highlighted_ );
    }
    const std::int64_t step = by > 0 ? 1 : -1;
    std::int64_t left = by > 0 ? std::int64_t{ by } : -std::int64_t{ by };
    std::uint32_t reached = none;
    while( left > 0 ) {
        at += step;
        if( at < 0 || at >= count ) {
            break;
        }
        if( choosable( static_cast<std::uint32_t>( at ) ) ) {
            reached = static_cast<std::uint32_t>( at );
            --left;
        }
    }
    if( reached == none || reached == highlighted_ ) {
        return false;
    }
    highlighted_ = reached;
    if( item_height_ > 0.0F && height() > 0.0F ) {
        reveal( reached );
    } else {
        reveal_ = true; // at its first layout, once the items are measured
    }
    return true;
}

bool ContextMenu::choose_highlighted()
{
    const std::uint32_t index = lit();
    if( !choosable( index ) ) {
        return false;
    }
    return choose( items_[index].id );
}

bool ContextMenu::choose( std::uint32_t id )
{
    if( !choosable( index_of( id ) ) ) {
        return false;
    }
    // Closing may free the menu: nothing of it is touched after.
    const Chosen chosen = chosen_;
    void *const context = context_;
    close();
    if( chosen != nullptr ) {
        chosen( context, id );
    }
    return true;
}

void ContextMenu::close()
{
    Popups *popups = popups_of( *this );
    if( popups != nullptr && popups->is_open( *this ) ) {
        popups->close( *this );
    }
}

// ---- measures ---------------------------------------------------------------------------------

std::uint64_t ContextMenu::measure_key( const Painter &painter, const Skin &skin ) const
{
    const MenuStyle &style = skin.menu_style( style_ );
    Hash hash;
    hash.mix( static_cast<const void *>( &painter ) );
    hash.mix( static_cast<const void *>( &style ) );
    hash.mix( static_cast<const void *>( style.background.get() ) );
    hash.mix( static_cast<const void *>( style.font.get() ) );
    hash.mix( style.item_height );
    hash.mix( style.title_height );
    hash.mix( style.separator_height );
    hash.mix( style.padding );
    hash.mix( style.spacing );
    hash.mix( style.minimum_width );
    hash.mix( std::uint64_t{ version_ } );
    return hash.value();
}

void ContextMenu::refresh( Painter &painter, const Skin &skin ) const
{
    const std::uint64_t key = measure_key( painter, skin );
    if( key == measured_ ) {
        return; // nothing it is measured by changed: nothing measured again
    }
    measured_ = key;
    const MenuStyle &style = skin.menu_style( style_ );
    const FontResource *font = style.font.get();
    line_height_ = painter.measure_text( "M", font ).height;
    item_height_ = std::max( { style.item_height, line_height_, 1.0F } );
    title_height_ = title_ > 0 ? std::max( style.title_height, line_height_ ) : 0.0F;
    const Insets in = style.background ? style.background->content_insets() : Insets{};
    left_inset_ = in.left + style.padding;
    right_inset_ = in.right + style.padding;
    top_inset_ = in.top;
    bottom_inset_ = in.bottom;
    float widest = title_ > 0 ? painter.measure_text( title(), font ).width : 0.0F;
    float top = top_inset_ + title_height_;
    for( std::size_t index = 0; index < items_.size(); ++index ) {
        Item &item = items_[index];
        item.top = top;
        if( ( item.flags & separator_flag ) != 0U ) {
            item.hint_width = 0.0F;
            top += style.separator_height;
            continue;
        }
        const auto at = static_cast<std::uint32_t>( index );
        float width = painter.measure_text( label_at( at ), font ).width;
        item.hint_width = item.hint > 0 ? painter.measure_text( hint_at( at ), font ).width : 0.0F;
        if( item.hint > 0 ) {
            width += style.spacing + item.hint_width;
        }
        widest = std::max( widest, width );
        top += item_height_;
    }
    content_height_ = top + bottom_inset_;
    size_ = { std::max( widest + left_inset_ + right_inset_, style.minimum_width ),
              content_height_ };
}

Size ContextMenu::preferred_size( Painter &painter, const Skin &skin ) const
{
    refresh( painter, skin );
    return size_;
}

void ContextMenu::layout( Painter &painter, const Skin &skin )
{
    skin_ = &skin;
    refresh( painter, skin );
    set_scroll_y( scroll_ );
    if( reveal_ ) {
        reveal_ = false;
        if( highlighted_ != none ) {
            reveal( highlighted_ );
        }
    }
}

// ---- where things are -------------------------------------------------------------------------

float ContextMenu::view_height() const noexcept
{
    return std::max( 0.0F, height() - top_inset_ - title_height_ - bottom_inset_ );
}

float ContextMenu::most_scroll() const noexcept
{
    return std::max( 0.0F, content_height_ - height() );
}

void ContextMenu::set_scroll_y( float offset ) noexcept
{
    scroll_ = std::clamp( offset, 0.0F, most_scroll() );
}

Rectangle ContextMenu::item_bounds( std::uint32_t index ) const noexcept
{
    if( index >= items_.size() ) {
        return {};
    }
    const Item &item = items_[index];
    float tall = item_height_;
    if( ( item.flags & separator_flag ) != 0U ) {
        // A line: down to the next item's top, or the foot.
        const float next =
            index + 1 < items_.size() ? items_[index + 1].top : content_height_ - bottom_inset_;
        tall = next - item.top;
    }
    return { 0.0F, item.top - scroll_, width(), tall };
}

void ContextMenu::reveal( std::uint32_t index ) noexcept
{
    if( index >= items_.size() ) {
        return;
    }
    const float top = items_[index].top;
    const float view_top = scroll_ + top_inset_ + title_height_;
    const float view_bottom = view_top + view_height();
    if( top < view_top ) {
        set_scroll_y( top - top_inset_ - title_height_ );
    } else if( top + item_height_ > view_bottom ) {
        set_scroll_y( top + item_height_ - top_inset_ - title_height_ - view_height() );
    }
}

std::uint32_t ContextMenu::item_at( float y ) const noexcept
{
    if( items_.empty() || item_height_ <= 0.0F || y < top_inset_ + title_height_ ||
        y >= height() - bottom_inset_ ) {
        return none;
    }
    const float along = y + scroll_;
    const auto after =
        std::upper_bound( items_.begin(), items_.end(), along,
                          []( float at, const Item &item ) { return at < item.top; } );
    if( after == items_.begin() ) {
        return none;
    }
    const auto index = static_cast<std::uint32_t>( ( after - items_.begin() ) - 1 );
    if( ( items_[index].flags & separator_flag ) != 0U ||
        along >= items_[index].top + item_height_ ) {
        return none;
    }
    return index;
}

// ---- drawing ----------------------------------------------------------------------------------

void ContextMenu::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const MenuStyle &style = skin.menu_style( style_ );
    const Rectangle bounds = bounds_of( *this, x, y );
    if( style.background ) {
        style.background->draw( painter, bounds );
    }
    if( items_.empty() || item_height_ <= 0.0F ) {
        return;
    }
    const FontResource *font = style.font.get();
    const float lift = ( item_height_ - line_height_ ) * 0.5F;
    if( title_ > 0 ) {
        painter.draw_text( title(), x + left_inset_,
                           y + top_inset_ + ( ( title_height_ - line_height_ ) * 0.5F ), font,
                           style.muted_text );
    }
    const Rectangle area{ x, y + top_inset_ + title_height_, width(), view_height() };
    if( area.height <= 0.0F ) {
        return;
    }
    const float area_bottom = area.y + area.height;
    const std::uint32_t shown_lit = lit();
    const float from = scroll_ + top_inset_ + title_height_;
    const auto after =
        std::upper_bound( items_.begin(), items_.end(), from,
                          []( float at, const Item &item ) { return at < item.top; } );
    std::size_t index =
        after == items_.begin() ? 0 : static_cast<std::size_t>( ( after - items_.begin() ) - 1 );
    painter.push_clip( area );
    for( ; index < items_.size(); ++index ) {
        const Item &item = items_[index];
        const float top = y + item.top - scroll_;
        if( top >= area_bottom ) {
            break;
        }
        const auto at = static_cast<std::uint32_t>( index );
        if( ( item.flags & separator_flag ) != 0U ) {
            const Rectangle band = item_bounds( at );
            painter.fill_rectangle( { x + left_inset_, std::floor( top + ( band.height * 0.5F ) ),
                                      std::max( 0.0F, width() - left_inset_ - right_inset_ ),
                                      1.0F },
                                    style.separator );
            continue;
        }
        const bool lit_now = at == shown_lit;
        if( lit_now && style.highlighted ) {
            style.highlighted->draw( painter, { x, top, width(), item_height_ } );
        }
        const bool disabled = ( item.flags & disabled_flag ) != 0U;
        graphics::Color color = style.text;
        if( disabled ) {
            color = style.muted_text;
        } else if( ( item.flags & danger_flag ) != 0U ) {
            color = style.danger_text;
        } else if( lit_now ) {
            color = style.highlighted_text;
        }
        painter.draw_text( label_at( at ), x + left_inset_, top + lift, font, color );
        if( item.hint > 0 ) {
            painter.draw_text( hint_at( at ), x + width() - right_inset_ - item.hint_width,
                               top + lift, font, disabled ? style.muted_text : style.hint_text );
        }
    }
    painter.pop_clip();
}

std::uint64_t ContextMenu::frame_key( const Skin &skin ) const
{
    const MenuStyle &style = skin.menu_style( style_ );
    Hash hash;
    hash.mix( static_cast<const void *>( &style ) );
    hash.mix( static_cast<const void *>( style.background.get() ) );
    hash.mix( static_cast<const void *>( style.highlighted.get() ) );
    hash.mix( static_cast<const void *>( style.font.get() ) );
    hash.mix( style.text );
    hash.mix( style.muted_text );
    hash.mix( style.danger_text );
    hash.mix( style.hint_text );
    hash.mix( style.highlighted_text );
    hash.mix( style.separator );
    hash.mix( width() );
    hash.mix( height() );
    hash.mix( scroll_ );
    hash.mix( item_height_ );
    hash.mix( line_height_ );
    hash.mix( std::uint64_t{ version_ } );
    return hash.value();
}

std::optional<Rectangle> ContextMenu::changed_part()
{
    if( skin_ == nullptr || item_height_ <= 0.0F ) {
        return std::nullopt;
    }
    const std::uint64_t frame = frame_key( *skin_ );
    const bool all = frame != frame_key_;
    frame_key_ = frame;
    const std::uint32_t now = lit();
    const std::uint32_t was = drawn_lit_;
    drawn_lit_ = now;
    if( all || now == was ) {
        // What is around the items changed, or not the lit one: all of it.
        return std::nullopt;
    }
    float top = std::numeric_limits<float>::infinity();
    float bottom = -std::numeric_limits<float>::infinity();
    for( const std::uint32_t index : { was, now } ) {
        if( index < items_.size() ) {
            const Rectangle band = item_bounds( index );
            top = std::min( top, band.y );
            bottom = std::max( bottom, band.y + band.height );
        }
    }
    top = std::max( top, top_inset_ + title_height_ );
    bottom = std::min( bottom, height() - bottom_inset_ );
    if( !( bottom > top ) ) {
        return std::nullopt;
    }
    return Rectangle{ 0.0F, top, width(), bottom - top };
}

// ---- touch ------------------------------------------------------------------------------------

bool ContextMenu::pointer_event( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    switch( event.action ) {
        case PointerAction::down: {
            pointer_ = event.pointer_id;
            down_y_ = event.y;
            last_y_ = event.y;
            dragging_ = false;
            const std::uint32_t index = item_at( event.y );
            pressed_ = choosable( index ) ? index : none;
            return true; // on the title or a gap too: the menu's, not what is under it
        }
        case PointerAction::move: {
            if( !pointer_ || *pointer_ != event.pointer_id ) {
                return false;
            }
            if( !dragging_ ) {
                if( std::abs( event.y - down_y_ ) <= touch_slop ) {
                    return true; // still a tap
                }
                pressed_ = none; // moved: no tap
                if( most_scroll() <= 0.0F ) {
                    return true;
                }
                dragging_ = true;
            }
            set_scroll_y( scroll_ + ( last_y_ - event.y ) );
            last_y_ = event.y;
            return true;
        }
        case PointerAction::up: {
            if( !pointer_ || *pointer_ != event.pointer_id ) {
                return false;
            }
            const std::uint32_t index = pressed_;
            const bool tapped = !dragging_ && index != none && event.x >= 0.0F &&
                                event.x < width() && item_at( event.y ) == index;
            pointer_.reset();
            pressed_ = none;
            dragging_ = false;
            if( tapped ) {
                static_cast<void>( choose( items_[index].id ) ); // may free the menu
            }
            return true;
        }
        case PointerAction::cancel:
            pointer_.reset();
            pressed_ = none;
            dragging_ = false;
            return false;
    }
    return false;
}

bool ContextMenu::keeps_drag( float dx, float dy ) const noexcept
{
    return enabled() && std::abs( dy ) >= std::abs( dx ) && most_scroll() > 0.0F;
}

// ---- keys -------------------------------------------------------------------------------------

bool ContextMenu::key_down( app::Key key, app::KeyModifiers modifiers )
{
    if( !enabled() ) {
        return false;
    }
    const auto all = static_cast<std::int32_t>(
        std::min<std::size_t>( items_.size(), std::numeric_limits<std::int32_t>::max() ) );
    const std::int32_t page = std::max(
        1, static_cast<std::int32_t>( item_height_ > 0.0F ? view_height() / item_height_ : 1.0F ) -
               1 );
    switch( key ) {
        // The menu has the keys while it is open: the ends of the list keep
        // them too, so they move nothing under it.
        case app::Key::up:
            static_cast<void>( move_highlight( -1 ) );
            return true;
        case app::Key::down:
            static_cast<void>( move_highlight( 1 ) );
            return true;
        case app::Key::tab:
            static_cast<void>( move_highlight( modifiers.shift ? -1 : 1 ) );
            return true;
        case app::Key::page_up:
            static_cast<void>( move_highlight( -page ) );
            return true;
        case app::Key::page_down:
            static_cast<void>( move_highlight( page ) );
            return true;
        case app::Key::home:
            static_cast<void>( move_highlight( -all ) );
            return true;
        case app::Key::end:
            static_cast<void>( move_highlight( all ) );
            return true;
        case app::Key::enter:
        case app::Key::space:
        case app::Key::right:
            if( lit() == none ) {
                static_cast<void>( move_highlight( 1 ) ); // nothing lit yet: the first
                return true;
            }
            static_cast<void>( choose_highlighted() ); // may free the menu
            return true;
        case app::Key::escape:
        case app::Key::left:
            close(); // may free the menu
            return true;
        default:
            return false;
    }
}

bool ContextMenu::text_input( std::string_view text )
{
    if( !enabled() || text.size() != 1 ) {
        return false;
    }
    const char typed = text.front();
    // An item's own key first: it may be one the list moves by.
    for( const Item &item : items_ ) {
        if( item.key == typed && key_letter( typed ) &&
            ( item.flags & ( separator_flag | disabled_flag ) ) == 0U ) {
            return choose( item.id ); // may free the menu
        }
    }
    switch( typed ) {
        case 'j':
            return key_down( app::Key::down );
        case 'k':
            return key_down( app::Key::up );
        case 'g':
            return key_down( app::Key::home );
        case 'G':
            return key_down( app::Key::end );
        case 'l':
            return key_down( app::Key::enter );
        case 'h':
        case 'q':
            return key_down( app::Key::escape );
        default:
            return false;
    }
}

bool ContextMenu::focusable() const noexcept
{
    return enabled() && !items_.empty();
}

} // namespace sq::gui
