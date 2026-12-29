module sq.gui;

import sq.memory;
import std;

namespace sq::gui
{

using namespace detail;

namespace
{

/**
 * @brief Each line `text` wraps to, in order, given to `take` as a view that
 * lasts until the next: the one walk wrap_text and wrapped_line_count share.
 * A line is built in the frame's scratch, in one buffer as long as the text
 * (a line, its words one space apart, is never longer than its paragraph),
 * taken back when the walk ends: wrapping allocates nothing.
 */
template<typename Take>
void each_wrapped_line( Painter &painter, std::string_view text, float width,
                        const FontResource *font, Take take )
{
    Arena &arena = scratch();
    const Arena::Scope working = arena.scope();
    const std::span<char> buffer = arena.push<char>( text.size() + 1 );
    bool any = false;
    // Paragraph by paragraph (a newline starts one), word by word.
    for( std::string_view rest = text; !rest.empty() || !any; ) {
        const std::size_t end = std::min( rest.find( '\n' ), rest.size() );
        const std::string_view paragraph = rest.substr( 0, end );
        std::size_t length = 0; // the line so far: buffer[0, length)
        std::size_t at = 0;
        while( at < paragraph.size() ) {
            const std::size_t start = paragraph.find_first_not_of( ' ', at );
            if( start == std::string_view::npos ) {
                break;
            }
            const std::size_t stop = std::min( paragraph.find( ' ', start ), paragraph.size() );
            const std::string_view word = paragraph.substr( start, stop - start );
            // The line with the word after it, written past the line's end.
            std::size_t longer = length;
            if( longer > 0 ) {
                buffer[longer++] = ' ';
            }
            std::ranges::copy( word, buffer.begin() + static_cast<std::ptrdiff_t>( longer ) );
            longer += word.size();
            if( length > 0 &&
                painter.measure_text( std::string_view( buffer.data(), longer ), font ).width >
                    width ) {
                take( std::string_view( buffer.data(), length ) );
                any = true;
                std::ranges::copy( word, buffer.begin() );
                length = word.size();
            } else {
                length = longer;
            }
            at = stop;
        }
        take( std::string_view( buffer.data(), length ) );
        any = true;
        if( end >= rest.size() ) {
            break;
        }
        rest.remove_prefix( end + 1 );
    }
}

} // namespace

std::vector<std::string> wrap_text( Painter &painter, std::string_view text, float width,
                                    const FontResource *font )
{
    std::vector<std::string> lines;
    each_wrapped_line( painter, text, width, font,
                       [&lines]( std::string_view part ) { lines.emplace_back( part ); } );
    return lines;
}

void WrappedText::add( Painter &painter, std::string_view text, float width,
                       const FontResource *font )
{
    each_wrapped_line( painter, text, width, font, [this]( std::string_view part ) {
        text_ += part;
        ends_.push_back( text_.size() );
    } );
}

std::size_t wrapped_line_count( Painter &painter, std::string_view text, float width,
                                const FontResource *font )
{
    std::size_t count = 0;
    each_wrapped_line( painter, text, width, font,
                       [&count]( std::string_view /*part*/ ) noexcept { ++count; } );
    return count;
}

namespace
{

/// The card a HelpMarker opens: its text, wrapped, on the style's card.
class HelpCard final : public Widget
{
    public:
        explicit HelpCard( const HelpMarker &owner ) noexcept
            : owner_( owner )
        {}

        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override
        {
            const HelpMarkerStyle &style = skin.help_marker_style( owner_.style() );
            const float inner = std::max( 1.0F, style.card_width - ( style.padding * 2.0F ) );
            const std::vector<std::string> lines =
                wrap_text( painter, owner_.text(), inner, style.font.get() );
            float widest = 0.0F;
            float line_height = 0.0F;
            for( const std::string &l : lines ) {
                const Size s = painter.measure_text( l.empty() ? std::string_view( " " ) : l,
                                                     style.font.get() );
                widest = std::max( widest, s.width );
                line_height = std::max( line_height, s.height );
            }
            return { widest + ( style.padding * 2.0F ),
                     ( line_height * static_cast<float>( lines.size() ) ) +
                         ( style.padding * 2.0F ) };
        }

        void layout( Painter &painter, const Skin &skin ) override
        {
            const HelpMarkerStyle &style = skin.help_marker_style( owner_.style() );
            lines_ =
                wrap_text( painter, owner_.text(),
                           std::max( 1.0F, width() - ( style.padding * 2.0F ) ), style.font.get() );
        }

        void paint( Painter &painter, const Skin &skin, float x, float y ) const override
        {
            const HelpMarkerStyle &style = skin.help_marker_style( owner_.style() );
            if( style.card ) {
                style.card->draw( painter, { x, y, width(), height() } );
            }
            float line_y = y + style.padding;
            painter.push_clip( { x, y, width(), height() } );
            for( const std::string &l : lines_ ) {
                const Size s = painter.measure_text( l.empty() ? std::string_view( " " ) : l,
                                                     style.font.get() );
                painter.draw_text( l, x + style.padding, line_y, style.font.get(),
                                   style.card_text );
                line_y += s.height;
            }
            painter.pop_clip();
        }

        /// A tap on the card stays on it (the Ui closes it at one outside).
        bool pointer_event( const PointerEvent &event ) override
        {
            return contains( event.x, event.y );
        }

    private:
        const HelpMarker &owner_;
        std::vector<std::string> lines_;
};

} // namespace

HelpMarker::HelpMarker( std::string text )
    : text_( std::move( text ) )
{}

HelpMarker::~HelpMarker()
{
    close();
}

void HelpMarker::set_text( std::string text )
{
    text_ = std::move( text );
    if( card_ != nullptr ) {
        card_->invalidate_layout();
    }
}

void HelpMarker::set_style( std::string style )
{
    style_ = std::move( style );
    invalidate_layout();
}

void HelpMarker::card_closed( void *marker ) noexcept
{
    auto &self = *static_cast<HelpMarker *>( marker );
    self.card_ = nullptr;
    self.popups_ = nullptr;
}

void HelpMarker::open()
{
    if( card_ != nullptr || text_.empty() ) {
        return;
    }
    Popups *popups = popups_of( *this );
    if( popups == nullptr ) {
        return;
    }
    // Anchored to the "?" (a square in the middle of it), not to the cell
    // it may be stretched across: the card is as wide as its words.
    const Rectangle all = root_bounds( *this );
    const float side = std::min( all.width, all.height );
    const Rectangle dot{ all.x + ( ( all.width - side ) * 0.5F ), all.y, side, all.height };
    popups_ = popups;
    card_ = popups->open( *this, std::make_unique<HelpCard>( *this ), dot, PopupPlace::below,
                          &HelpMarker::card_closed, this );
    if( card_ == nullptr ) {
        popups_ = nullptr;
    }
}

void HelpMarker::close()
{
    if( card_ != nullptr && popups_ != nullptr ) {
        popups_->close( *card_ );
    }
}

Size HelpMarker::minimum_size( Painter &, const Skin &skin ) const
{
    const float side = std::max( skin.help_marker_style( style_ ).size, skin.minimum_touch_size );
    return { side, side };
}

Size HelpMarker::preferred_size( Painter &painter, const Skin &skin ) const
{
    return minimum_size( painter, skin );
}

void HelpMarker::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const HelpMarkerStyle &style = skin.help_marker_style( style_ );
    const float side = std::min( { style.size, width(), height() } );
    const Rectangle dot{ x + ( ( width() - side ) * 0.5F ), y + ( ( height() - side ) * 0.5F ),
                         side, side };
    const DrawablePtr &back = card_ != nullptr || press_ ? style.marker_open : style.marker;
    if( back ) {
        back->draw( painter, dot );
    }
    const Size s = painter.measure_text( "?", style.font.get() );
    painter.draw_text( "?", dot.x + ( ( dot.width - s.width ) * 0.5F ),
                       dot.y + ( ( dot.height - s.height ) * 0.5F ), style.font.get(),
                       style.marker_text );
}

bool HelpMarker::pointer_event( const PointerEvent &event )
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
        open(); // an open card closed at the press, a tap outside it
    }
    return true;
}

} // namespace sq::gui
