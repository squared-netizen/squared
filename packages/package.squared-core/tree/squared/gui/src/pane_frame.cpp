module sq.gui;

import std;

namespace sq::gui
{

using namespace detail;

PaneFrame::PaneFrame( std::string_view style )
    : style_( style )
{
    auto content = std::make_unique<Table>();
    content_ = content.get();
    static_cast<void>( add_actor( std::move( content ) ) );
}

void PaneFrame::set_title( std::string title )
{
    title_ = std::move( title );
    invalidate_layout();
}

float PaneFrame::bar_height( const Skin &skin ) const noexcept
{
    return has_title_bar() ? skin.window_style( style_ ).title_height : 0.0F;
}

Rectangle PaneFrame::close_button( const Skin &skin ) const noexcept
{
    if( closed_ == nullptr ) {
        return {};
    }
    const WindowStyle &style = skin.window_style( style_ );
    const float bar = style.title_height;
    // At least a finger's: the button's own size, in a bar-high square.
    const float side = std::max( style.close_size, bar );
    return { width() - side, height() - bar, side, bar }; // at the bottom, by the thumb
}

Size PaneFrame::minimum_size( Painter &painter, const Skin &skin ) const
{
    const WindowStyle &style = skin.window_style( style_ );
    const Size table = content_->minimum_size( painter, skin );
    const Size background = style.background ? style.background->minimum_size() : Size{};
    float across = table.width + style.content_insets.left + style.content_insets.right;
    const float down =
        table.height + style.content_insets.top + style.content_insets.bottom + bar_height( skin );
    if( has_title_bar() ) {
        // The title and the button beside it.
        const float words = painter.measure_text( title_, style.title_font.get() ).width;
        across = std::max( across, words + style.content_insets.left +
                                       ( closed_ != nullptr ? style.title_height : 0.0F ) );
    }
    return { std::max( across, background.width ), std::max( down, background.height ) };
}

Size PaneFrame::preferred_size( Painter &painter, const Skin &skin ) const
{
    const WindowStyle &style = skin.window_style( style_ );
    const Size table = content_->preferred_size( painter, skin );
    const Size background = style.background ? style.background->minimum_size() : Size{};
    float across = table.width + style.content_insets.left + style.content_insets.right;
    const float down =
        table.height + style.content_insets.top + style.content_insets.bottom + bar_height( skin );
    if( has_title_bar() ) {
        const float words = painter.measure_text( title_, style.title_font.get() ).width;
        across = std::max( across, words + ( style.content_insets.left * 2.0F ) +
                                       ( closed_ != nullptr ? style.title_height : 0.0F ) );
    }
    return { std::max( across, background.width ), std::max( down, background.height ) };
}

void PaneFrame::layout( Painter &painter, const Skin &skin )
{
    const WindowStyle &style = skin.window_style( style_ );
    const float bar = bar_height( skin );
    const float across = width() - style.content_insets.left - style.content_insets.right;
    const float down = height() - bar - style.content_insets.top - style.content_insets.bottom;
    close_at_ = close_button( skin );
    content_->set_bounds( style.content_insets.left, style.content_insets.top,
                          std::max( 0.0F, across ), std::max( 0.0F, down ) );
    content_->invalidate_layout();
    content_->validate_layout( painter, skin );
}

void PaneFrame::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const WindowStyle &style = skin.window_style( style_ );
    if( style.background ) {
        style.background->draw( painter, bounds_of( *this, x, y ) );
    }
    if( !has_title_bar() ) {
        return;
    }
    // The bar is at the bottom, as every exit is: in reach of a thumb.
    const float bar = style.title_height;
    const float bar_y = y + height() - bar;
    if( style.title_background ) {
        style.title_background->draw( painter, { x, bar_y, width(), bar } );
    }
    const Rectangle close = close_button( skin );
    const float room = width() - style.content_insets.left - close.width;
    const Size words = painter.measure_text( title_, style.title_font.get() );
    painter.push_clip( { x, bar_y, std::max( 0.0F, room + style.content_insets.left ), bar } );
    painter.draw_text( title_, x + style.content_insets.left,
                       bar_y + ( ( bar - words.height ) * 0.5F ), style.title_font.get(),
                       style.title_text );
    painter.pop_clip();
    if( closed_ != nullptr ) {
        const float side = std::min( style.close_size, bar );
        const Rectangle button{ x + close.x + ( ( close.width - side ) * 0.5F ),
                                bar_y + ( ( bar - side ) * 0.5F ), side, side };
        const DrawablePtr &back = close_press_ ? style.close_pressed : style.close_normal;
        if( back ) {
            back->draw( painter, button );
        }
        const std::string_view cross = "x"; // ASCII: a skin's font may have nothing past it
        const Size mark = painter.measure_text( cross, style.title_font.get() );
        painter.draw_text( cross, button.x + ( ( button.width - mark.width ) * 0.5F ),
                           button.y + ( ( button.height - mark.height ) * 0.5F ),
                           style.title_font.get(), style.close_text );
    }
}

bool PaneFrame::pointer_event( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    // Its close button: down and up on it, told.
    if( closed_ != nullptr ) {
        const Rectangle &close = close_at_;
        const bool on = event.x >= close.x && event.x < close.x + close.width &&
                        event.y >= close.y && event.y < close.y + close.height;
        if( event.action == PointerAction::down && on ) {
            close_press_ = event.pointer_id;
            return true;
        }
        if( close_press_ && *close_press_ == event.pointer_id ) {
            if( event.action == PointerAction::up || event.action == PointerAction::cancel ) {
                close_press_.reset();
                if( event.action == PointerAction::up && on ) {
                    closed_( closed_context_ ); // after the tap: whoever closes waits for it
                }
            }
            return true;
        }
    }
    // A tap between its widgets does not fall through to the screen.
    return contains( event.x, event.y ) || modal_;
}

} // namespace sq::gui
