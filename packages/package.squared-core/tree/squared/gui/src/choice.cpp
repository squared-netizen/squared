module sq.gui;

import sq.app;
import std;

namespace sq::gui
{

using namespace detail;

namespace
{

/// The arrow at a box's end: a small triangle pointing down, in bars.
void paint_arrow( Painter &painter, float right, float middle, graphics::Color color )
{
    constexpr float width = 10.0F;
    constexpr int rows = 5;
    for( int row = 0; row < rows; ++row ) {
        const float w = width * static_cast<float>( rows - row ) / static_cast<float>( rows );
        painter.fill_rectangle( { right - ( width * 0.5F ) - ( w * 0.5F ),
                                  middle - 2.5F + static_cast<float>( row ), w, 1.0F },
                                color );
    }
}

constexpr float arrow_room = 24.0F; ///< the arrow and the gap before it

} // namespace

// ---- the open list --------------------------------------------------------------------------------

/**
 * The list a Choice opens: its items, the chosen one marked; a tap chooses,
 * a drag scrolls. A popup: the Ui places and frees it.
 */
class ChoiceList final : public Widget
{
    public:
        explicit ChoiceList( Choice &owner ) noexcept
            : owner_( owner )
        {}

        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override
        {
            const ChoiceStyle &style = skin.choice_style( owner_.style_name() );
            float widest = 0.0F;
            for( const std::string &item : owner_.items() ) {
                widest = std::max( widest, painter.measure_text( item, style.font.get() ).width );
            }
            const Insets in = style.list ? style.list->content_insets() : Insets{};
            const float shown = std::min( static_cast<float>( owner_.items().size() ),
                                          std::max( 1.0F, style.most_items ) );
            return { widest + ( style.horizontal_padding * 2.0F ) + in.left + in.right,
                     ( shown * style.item_height ) + in.top + in.bottom };
        }

        void layout( Painter &, const Skin &skin ) override
        {
            const ChoiceStyle &style = skin.choice_style( owner_.style_name() );
            item_height_ = std::max( 1.0F, style.item_height );
            insets_ = style.list ? style.list->content_insets() : Insets{};
            if( !shown_once_ ) {
                // The chosen item in sight when it opens.
                shown_once_ = true;
                if( owner_.selected() != Choice::none ) {
                    const float view = view_height();
                    scroll_ = ( static_cast<float>( owner_.selected() ) * item_height_ ) -
                              ( ( view - item_height_ ) * 0.5F );
                }
            }
            scroll_ = std::clamp( scroll_, 0.0F, most_scroll() );
        }

        void paint( Painter &painter, const Skin &skin, float x, float y ) const override
        {
            const ChoiceStyle &style = skin.choice_style( owner_.style_name() );
            if( style.list ) {
                style.list->draw( painter, { x, y, width(), height() } );
            }
            const Rectangle view{ x + insets_.left, y + insets_.top,
                                  width() - insets_.left - insets_.right, view_height() };
            painter.push_clip( view );
            const auto count = owner_.items().size();
            const auto first = static_cast<std::size_t>( std::max( 0.0F, scroll_ / item_height_ ) );
            for( std::size_t i = first; i < count; ++i ) {
                const float top = view.y + ( static_cast<float>( i ) * item_height_ ) - scroll_;
                if( top >= view.y + view.height ) {
                    break;
                }
                const Rectangle row{ view.x, top, view.width, item_height_ };
                const bool chosen = i == owner_.selected();
                if( chosen && style.selected ) {
                    style.selected->draw( painter, row );
                } else if( ( i == pressed_row_ || i == owner_.highlighted() ) &&
                           style.highlighted ) {
                    style.highlighted->draw( painter, row );
                }
                const std::string &item = owner_.items()[i];
                const Size text = painter.measure_text( item, style.font.get() );
                painter.draw_text( item, row.x + style.horizontal_padding,
                                   row.y + ( ( row.height - text.height ) * 0.5F ),
                                   style.font.get(), chosen ? style.selected_text : style.text );
            }
            painter.pop_clip();
        }

        bool pointer_event( const PointerEvent &event ) override
        {
            if( event.action == PointerAction::down ) {
                pointer_ = event.pointer_id;
                start_y_ = event.y;
                start_scroll_ = scroll_;
                dragged_ = false;
                pressed_row_ = row_at( event.y );
                return true;
            }
            if( !pointer_ || *pointer_ != event.pointer_id ) {
                return false;
            }
            if( event.action == PointerAction::move ) {
                if( !dragged_ && std::abs( event.y - start_y_ ) > drag_slop ) {
                    dragged_ = true;
                    pressed_row_ = Choice::none;
                }
                if( dragged_ ) {
                    scroll_ =
                        std::clamp( start_scroll_ - ( event.y - start_y_ ), 0.0F, most_scroll() );
                }
                return true;
            }
            const std::size_t row = pressed_row_;
            pointer_.reset();
            pressed_row_ = Choice::none;
            if( event.action == PointerAction::up && !dragged_ && row != Choice::none &&
                row == row_at( event.y ) ) {
                owner_.choose( row ); // closes this list once the tap is done
            }
            return true;
        }

        /// Keep the item `index` in sight (the keys move through the list).
        void reveal( std::size_t index ) noexcept
        {
            const float top = static_cast<float>( index ) * item_height_;
            if( top < scroll_ ) {
                scroll_ = top;
            } else if( top + item_height_ > scroll_ + view_height() ) {
                scroll_ = top + item_height_ - view_height();
            }
            scroll_ = std::clamp( scroll_, 0.0F, most_scroll() );
        }

    private:
        static constexpr float drag_slop = 8.0F;

        [[nodiscard]] float view_height() const noexcept
        {
            return std::max( 0.0F, height() - insets_.top - insets_.bottom );
        }

        [[nodiscard]] float most_scroll() const noexcept
        {
            const float all = static_cast<float>( owner_.items().size() ) * item_height_;
            return std::max( 0.0F, all - view_height() );
        }

        [[nodiscard]] std::size_t row_at( float local_y ) const noexcept
        {
            const float at = local_y - insets_.top + scroll_;
            if( at < 0.0F || local_y > insets_.top + view_height() ) {
                return Choice::none;
            }
            const auto row = static_cast<std::size_t>( at / item_height_ );
            return row < owner_.items().size() ? row : Choice::none;
        }

        Choice &owner_;
        Insets insets_{};
        float item_height_ = 44.0F;
        float scroll_ = 0.0F;
        float start_y_ = 0.0F;
        float start_scroll_ = 0.0F;
        std::optional<std::int64_t> pointer_;
        std::size_t pressed_row_ = Choice::none;
        bool dragged_ = false;
        bool shown_once_ = false;
};

// ---- the choice -----------------------------------------------------------------------------------

Choice::Choice( std::vector<std::string> items, std::size_t selected )
    : items_( std::move( items ) )
    , selected_( selected < items_.size() ? selected : none )
{}

Choice::~Choice()
{
    close();
}

void Choice::set_items( std::vector<std::string> items )
{
    close();
    items_ = std::move( items );
    if( selected_ != none && selected_ >= items_.size() ) {
        set_selected( none );
    }
    invalidate_layout();
}

void Choice::set_selected( std::size_t index )
{
    const std::size_t chosen = index < items_.size() ? index : none;
    if( chosen == selected_ ) {
        return;
    }
    selected_ = chosen;
    if( callback_ != nullptr ) {
        callback_( context_, *this, selected_ );
    }
}

std::string_view Choice::text() const noexcept
{
    return selected_ != none ? std::string_view( items_[selected_] )
                             : std::string_view( placeholder_ );
}

void Choice::set_placeholder( std::string placeholder )
{
    placeholder_ = std::move( placeholder );
    invalidate_layout();
}

void Choice::set_on_change( ChangeCallback callback, void *context ) noexcept
{
    callback_ = callback;
    context_ = context;
}

void Choice::list_closed( void *choice ) noexcept
{
    auto &self = *static_cast<Choice *>( choice );
    self.list_ = nullptr;
    self.popups_ = nullptr;
    self.highlighted_ = none;
}

void Choice::set_style( std::string style )
{
    style_ = std::move( style );
    invalidate_layout();
}

void Choice::open()
{
    if( list_ != nullptr || items_.empty() || !enabled() ) {
        return;
    }
    Popups *popups = popups_of( *this );
    if( popups == nullptr ) {
        return;
    }
    highlighted_ = selected_;
    popups_ = popups;
    list_ = popups->open( *this, std::make_unique<ChoiceList>( *this ), root_bounds( *this ),
                          PopupPlace::below, &Choice::list_closed, this );
    if( list_ == nullptr ) {
        popups_ = nullptr;
    }
}

void Choice::close()
{
    if( list_ != nullptr && popups_ != nullptr ) {
        popups_->close( *list_ ); // its closed callback forgets it
    }
}

void Choice::choose( std::size_t index )
{
    set_selected( index );
    close();
}

Size Choice::minimum_size( Painter &, const Skin &skin ) const
{
    const ChoiceStyle &style = skin.choice_style( style_ );
    return { ( style.horizontal_padding * 2.0F ) + arrow_room,
             std::max( style.minimum_height, skin.minimum_touch_size ) };
}

Size Choice::preferred_size( Painter &painter, const Skin &skin ) const
{
    const ChoiceStyle &style = skin.choice_style( style_ );
    // As wide as the widest item, so choosing does not move what is beside it.
    float widest = painter.measure_text( placeholder_, style.font.get() ).width;
    for( const std::string &item : items_ ) {
        widest = std::max( widest, painter.measure_text( item, style.font.get() ).width );
    }
    return { widest + ( style.horizontal_padding * 2.0F ) + arrow_room,
             std::max( style.minimum_height, skin.minimum_touch_size ) };
}

void Choice::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const ChoiceStyle &style = skin.choice_style( style_ );
    const Rectangle box{ x, y, width(), height() };
    const DrawablePtr &back = !enabled()                       ? style.disabled
                              : ( list_ != nullptr || press_ ) ? style.open
                                                               : style.normal;
    if( back ) {
        back->draw( painter, box );
    }
    const std::string_view shown = text();
    const Size size = painter.measure_text( shown, style.font.get() );
    const bool muted = !enabled() || selected_ == none;
    painter.push_clip( { x, y, std::max( 0.0F, width() - arrow_room ), height() } );
    painter.draw_text( shown, x + style.horizontal_padding,
                       y + ( ( height() - size.height ) * 0.5F ), style.font.get(),
                       muted ? style.muted_text : style.text );
    painter.pop_clip();
    paint_arrow( painter, x + width() - style.horizontal_padding, y + ( height() * 0.5F ),
                 style.arrow );
    if( focused_ && focus_visible( *this ) ) {
        painter.stroke_rectangle( box, skin.accent, 2.0F );
    }
}

bool Choice::pointer_event( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    if( event.action == PointerAction::down && contains( event.x, event.y ) ) {
        press_ = event.pointer_id;
        return true;
    }
    if( !press_ || *press_ != event.pointer_id ) {
        return false;
    }
    if( event.action == PointerAction::move ) {
        return true; // a finger is never still: the press lasts until it lifts
    }
    press_.reset();
    if( event.action == PointerAction::up && contains( event.x, event.y ) ) {
        // An open list closed at the press (a tap outside it), so this opens.
        open();
    }
    return true;
}

bool Choice::key_down( app::Key key, app::KeyModifiers )
{
    if( !enabled() || items_.empty() ) {
        return false;
    }
    const std::size_t last = items_.size() - 1;
    if( list_ != nullptr ) {
        switch( key ) {
            case app::Key::up:
            case app::Key::down: {
                if( highlighted_ == none ) {
                    highlighted_ = key == app::Key::down ? 0 : last;
                } else if( key == app::Key::down ) {
                    highlighted_ = std::min( last, highlighted_ + 1 );
                } else {
                    highlighted_ = highlighted_ > 0 ? highlighted_ - 1 : 0;
                }
                static_cast<ChoiceList *>( list_ )->reveal( highlighted_ );
                return true;
            }
            case app::Key::enter:
            case app::Key::space:
                if( highlighted_ != none ) {
                    choose( highlighted_ );
                } else {
                    close();
                }
                return true;
            case app::Key::escape:
                close();
                return true;
            default:
                return false;
        }
    }
    switch( key ) {
        case app::Key::enter:
        case app::Key::space:
            open();
            return true;
        default: // Up and Down move the focus, as for any widget

            return false;
    }
}

void Choice::focus_changed( bool focused )
{
    focused_ = focused;
}

bool Choice::focusable() const noexcept
{
    return enabled();
}

} // namespace sq::gui
