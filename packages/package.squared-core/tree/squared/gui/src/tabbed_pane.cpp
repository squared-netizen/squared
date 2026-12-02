module sq.gui;

import std;

namespace sq::gui
{

using namespace detail;

Widget *TabbedPane::add_tab( std::string title, std::unique_ptr<Widget> page )
{
    if( !page ) {
        return nullptr;
    }
    Widget &added = static_cast<Widget &>( add_actor( std::move( page ) ) );
    tabs_.push_back( { std::move( title ), &added } );
    added.set_visible( false );
    if( selected_ == none ) {
        show( 0, false ); // the first is shown: nothing changed to tell
    }
    invalidate_layout();
    return &added;
}

std::unique_ptr<Widget> TabbedPane::remove_tab( std::size_t index )
{
    if( index >= tabs_.size() ) {
        return nullptr;
    }
    Widget *page = tabs_[index].page;
    tabs_.erase( tabs_.begin() + static_cast<std::ptrdiff_t>( index ) );
    std::unique_ptr<Actor> taken = remove_actor( *page );
    page->set_visible( true );
    press_.reset();
    pressed_tab_ = none;
    if( tabs_.empty() ) {
        selected_ = none;
        if( changed_ != nullptr ) {
            changed_( changed_context_, *this, none );
        }
    } else if( index < selected_ ) {
        --selected_; // the same page, one place along
    } else if( index == selected_ ) {
        selected_ = none;
        show( std::min( index, tabs_.size() - 1 ), true ); // its neighbour
    }
    invalidate_layout();
    return std::unique_ptr<Widget>( static_cast<Widget *>( taken.release() ) );
}

std::string_view TabbedPane::title( std::size_t index ) const noexcept
{
    return index < tabs_.size() ? std::string_view( tabs_[index].title ) : std::string_view{};
}

void TabbedPane::set_title( std::size_t index, std::string title )
{
    if( index < tabs_.size() ) {
        tabs_[index].title = std::move( title );
        invalidate_layout();
    }
}

Widget *TabbedPane::page( std::size_t index ) const noexcept
{
    return index < tabs_.size() ? tabs_[index].page : nullptr;
}

void TabbedPane::select( std::size_t index ) noexcept
{
    if( index < tabs_.size() && index != selected_ ) {
        show( index, true );
    }
}

void TabbedPane::show( std::size_t index, bool tell ) noexcept
{
    if( selected_ < tabs_.size() ) {
        tabs_[selected_].page->set_visible( false );
    }
    selected_ = index;
    tabs_[index].page->set_visible( true );
    invalidate_layout();
    if( tell && changed_ != nullptr ) {
        changed_( changed_context_, *this, index );
    }
}

void TabbedPane::set_closable( bool closable ) noexcept
{
    closable_ = closable;
}

void TabbedPane::set_style( std::string style )
{
    style_ = std::move( style );
    invalidate_layout();
}

Rectangle TabbedPane::tab_bounds( std::size_t index ) const noexcept
{
    if( index >= tabs_.size() ) {
        return {};
    }
    // Shared equally along the bottom: a tab is a tab, whatever its title.
    const auto count = static_cast<float>( tabs_.size() );
    const float each = std::max( 0.0F, ( width() - ( spacing_ * ( count - 1.0F ) ) ) / count );
    return { static_cast<float>( index ) * ( each + spacing_ ), height() - strip_, each, strip_ };
}

Rectangle TabbedPane::close_bounds( std::size_t index ) const noexcept
{
    if( !closable_ || index >= tabs_.size() ) {
        return {};
    }
    const Rectangle tab = tab_bounds( index );
    const float side = std::min( strip_, tab.width / 3.0F ); // the title keeps the rest
    return { tab.x + tab.width - side, tab.y, side, tab.height };
}

std::size_t TabbedPane::tab_at( float x, float y ) const noexcept
{
    for( std::size_t i = 0; i < tabs_.size(); ++i ) {
        const Rectangle tab = tab_bounds( i );
        if( x >= tab.x && x < tab.x + tab.width && y >= tab.y && y < tab.y + tab.height ) {
            return i;
        }
    }
    return none;
}

namespace
{

/// The strip's height: at least the touch size; none for one tab when the style hides it.
[[nodiscard]] float strip_for( const TabbedPaneStyle &style, const Skin &skin,
                               std::size_t tabs ) noexcept
{
    if( style.hide_single && tabs <= 1 ) {
        return 0.0F;
    }
    return std::max( style.tab_height, skin.minimum_touch_size );
}

} // namespace

Size TabbedPane::minimum_size( Painter &painter, const Skin &skin ) const
{
    const TabbedPaneStyle &style = skin.tabbed_pane_style( style_ );
    const float strip = strip_for( style, skin, tabs_.size() );
    Size pages{};
    for( const Tab &tab : tabs_ ) {
        const Size size = tab.page->minimum_size( painter, skin );
        pages.width = std::max( pages.width, size.width );
        pages.height = std::max( pages.height, size.height );
    }
    // Every tab at least a finger wide.
    const float tabs = static_cast<float>( tabs_.size() ) * skin.minimum_touch_size;
    return { std::max( pages.width, tabs ), pages.height + strip };
}

Size TabbedPane::preferred_size( Painter &painter, const Skin &skin ) const
{
    const TabbedPaneStyle &style = skin.tabbed_pane_style( style_ );
    const float strip = strip_for( style, skin, tabs_.size() );
    Size pages{};
    float widest = 0.0F;
    for( const Tab &tab : tabs_ ) {
        const Size size = tab.page->preferred_size( painter, skin );
        pages.width = std::max( pages.width, size.width );
        pages.height = std::max( pages.height, size.height );
        widest = std::max( widest, painter.measure_text( tab.title, style.font.get() ).width );
    }
    // Room for the widest title in every tab, and its "x".
    const float tab = widest + ( style.padding * 2.0F ) + ( closable_ ? strip : 0.0F );
    const auto count = static_cast<float>( tabs_.size() );
    const float tabs = ( count * tab ) + ( std::max( 0.0F, count - 1.0F ) * style.spacing );
    return { std::max( pages.width, tabs ), pages.height + strip };
}

void TabbedPane::layout( Painter &painter, const Skin &skin )
{
    const TabbedPaneStyle &style = skin.tabbed_pane_style( style_ );
    strip_ = std::min( height(), strip_for( style, skin, tabs_.size() ) );
    band_ = style.drawn_height > 0.0F ? std::min( style.drawn_height, strip_ ) : strip_;
    spacing_ = style.spacing;
    // Every page has the room above the strip; only the shown one is seen.
    for( const Tab &tab : tabs_ ) {
        tab.page->set_bounds( 0.0F, 0.0F, width(), std::max( 0.0F, height() - strip_ ) );
        tab.page->invalidate_layout();
        tab.page->validate_layout( painter, skin );
    }
}

void TabbedPane::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const TabbedPaneStyle &style = skin.tabbed_pane_style( style_ );
    if( strip_ <= 0.0F ) {
        return; // one tab, hidden: only its page
    }
    if( style.strip ) {
        style.strip->draw( painter, { x, y + height() - band_, width(), band_ } );
    }
    for( std::size_t i = 0; i < tabs_.size(); ++i ) {
        const Rectangle tab = tab_bounds( i );
        // Drawn in the band at the strip's foot; touched in the whole strip.
        const Rectangle at{ x + tab.x, y + height() - band_, tab.width, band_ };
        const bool shown = i == selected_;
        const bool held = pressed_tab_ == i && !pressed_close_;
        const DrawablePtr &back = held ? style.tab_pressed : shown ? style.tab_selected : style.tab;
        if( back ) {
            back->draw( painter, at );
        }
        if( shown && style.indicator.alpha > 0.0F ) {
            painter.fill_rectangle( { at.x, at.y, at.width, style.indicator_thickness },
                                    style.indicator );
        }
        const graphics::Color ink = shown ? style.selected_text : style.text;
        const Rectangle close = close_bounds( i );
        // The title, centred in what the "x" leaves, cut short at its edge.
        const float room = std::max( 0.0F, tab.width - close.width );
        const Size words = painter.measure_text( tabs_[i].title, style.font.get() );
        const float left = std::max( style.padding, ( room - words.width ) * 0.5F );
        painter.push_clip(
            { at.x, at.y, std::max( 0.0F, room - style.padding * 0.5F ), at.height } );
        painter.draw_text( tabs_[i].title, at.x + left,
                           at.y + ( ( at.height - words.height ) * 0.5F ), style.font.get(), ink );
        painter.pop_clip();
        if( close.width > 0.0F ) {
            // ASCII: a skin's font may have nothing past it.
            const Size mark = painter.measure_text( "x", style.font.get() );
            painter.draw_text( "x", x + close.x + ( ( close.width - mark.width ) * 0.5F ),
                               at.y + ( ( at.height - mark.height ) * 0.5F ), style.font.get(),
                               ink );
        }
    }
}

bool TabbedPane::pointer_event( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    if( event.action == PointerAction::down ) {
        const std::size_t tab = tab_at( event.x, event.y );
        if( tab == none ) {
            return false; // the pages' own, or nothing
        }
        const Rectangle close = close_bounds( tab );
        press_ = event.pointer_id;
        pressed_tab_ = tab;
        pressed_close_ = close.width > 0.0F && event.x >= close.x;
        return true;
    }
    if( !press_ || *press_ != event.pointer_id ) {
        return false;
    }
    if( event.action == PointerAction::move ) {
        return true; // a finger is never still: the press lasts until it lifts
    }
    const std::size_t tab = pressed_tab_;
    const bool close = pressed_close_;
    press_.reset();
    pressed_tab_ = none;
    pressed_close_ = false;
    if( event.action != PointerAction::up || tab_at( event.x, event.y ) != tab ) {
        return true; // lifted elsewhere, or cancelled: nothing
    }
    const Rectangle mark = close_bounds( tab );
    if( close && mark.width > 0.0F && event.x >= mark.x ) {
        if( closing_ != nullptr ) {
            closing_( closing_context_, *this, tab ); // may remove it: nothing after this
        }
        return true;
    }
    select( tab );
    return true;
}

} // namespace sq::gui
