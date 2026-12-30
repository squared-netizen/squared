module sq.gui;

import sq.app;
import std;

namespace sq::gui
{

// The helpers below were an anonymous namespace in the
// original single translation unit; they are shared now.
using namespace detail;

Ui::Ui( float width, float height, Skin skin )
    : root_( width, height )
    , skin_( std::move( skin ) )
{
    root_.set_popups( this );
    root_.set_text_input_host( this );
    // A widget taken out of the tree (a list made again, a page replaced) is
    // forgotten before it goes: never a focus or a capture left pointing at it.
    root_.set_leaving(
        []( void *context, const Actor &subtree ) noexcept {
            static_cast<Ui *>( context )->forget( subtree );
        },
        this );
}

Ui::~Ui()
{
    close_popups_from( 0 );
    root_.set_leaving( nullptr, nullptr );
    root_.set_popups( nullptr );
    root_.set_text_input_host( nullptr );
}

void Ui::text_input_changed( Widget &widget )
{
    if( &widget != focused_ || text_input_service_ == nullptr ) {
        return;
    }
    if( widget.wants_text_input() ) {
        const Rectangle at = root_bounds( widget );
        text_input_service_->start( { .area = { at.x, at.y, at.width, at.height },
                                      .purpose = widget.text_input_purpose() } );
    } else if( text_input_service_->active() ) {
        text_input_service_->stop();
    }
}

Widget &Ui::set_content( std::unique_ptr<Widget> content )
{
    if( !content ) {
        throw std::invalid_argument( "GUI content must not be null" );
    }
    close_popups_from( 0 );
    hide_tooltip();
    reset_tooltip_candidates();
    clear_focus();
    captures_.clear();
    pinch_owner_ = nullptr;
    overlays_.clear();
    root_.root().clear();
    content_ = content.get();
    static_cast<void>( root_.add_actor( std::move( content ) ) );
    place_content();
    return *content_;
}

void Ui::place_content() noexcept
{
    if( content_ == nullptr ) {
        return;
    }
    const float width = root_.root().width();
    const float height = root_.root().height();
    content_->set_bounds( safe_area_.left, safe_area_.top,
                          std::max( 0.0F, width - safe_area_.left - safe_area_.right ),
                          std::max( 0.0F, height - safe_area_.top - safe_area_.bottom ) );
}

void Ui::set_safe_area( Insets insets ) noexcept
{
    const auto clean = []( float value ) noexcept {
        return std::isfinite( value ) && value > 0.0F ? value : 0.0F;
    };
    safe_area_ = Insets{ clean( insets.left ), clean( insets.top ), clean( insets.right ),
                         clean( insets.bottom ) };
    place_content();
    if( content_ != nullptr ) {
        content_->invalidate_layout();
    }
}

PaneFrame &Ui::show_pane( std::unique_ptr<PaneFrame> pane )
{
    if( !pane ) {
        throw std::invalid_argument( "GUI pane must not be null" );
    }
    hide_tooltip();
    reset_tooltip_candidates();
    PaneFrame *reference = pane.get();
    overlays_.push_back( { reference, focused_ } );
    try {
        static_cast<void>( root_.add_actor( std::move( pane ) ) );
    } catch( ... ) {
        overlays_.pop_back();
        throw;
    }
    captures_.clear();
    if( reference->modal() ) {
        clear_focus();
        static_cast<void>( focus_next( false ) );
    }
    return *reference;
}

void Ui::close_pane( PaneFrame &pane )
{
    const auto found =
        std::find_if( overlays_.begin(), overlays_.end(),
                      [&pane]( const Overlay &overlay ) { return overlay.pane == &pane; } );
    if( found == overlays_.end() ) {
        return;
    }
    close_popups_of( pane );
    Widget *restore = found->previous_focus;
    for( Overlay &overlay : overlays_ ) {
        if( is_descendant_of( overlay.previous_focus, &pane ) ) {
            overlay.previous_focus = restore;
        }
    }
    forget( pane );
    [[maybe_unused]] auto removed = root_.root().remove_actor( pane );
    overlays_.erase( found );
    if( !focused_ && restore && restore->focusable() ) {
        set_focus( restore );
    }
    if( !focused_ && top_modal() ) {
        static_cast<void>( focus_next( false ) );
    }
}

void Ui::forget( const Actor &subtree ) noexcept
{
    // Where it was drawn is drawn again, without it. The Ui owns the tree:
    // it is told of the subtree as const only because it must not keep it.
    unpaint( const_cast<Actor &>( subtree ), pending_ );
    if( is_descendant_of( tooltip_owner_, &subtree ) ) {
        hide_tooltip();
    }
    if( is_descendant_of( hover_tooltip_owner_, &subtree ) ||
        is_descendant_of( press_tooltip_owner_, &subtree ) ||
        is_descendant_of( focus_tooltip_owner_, &subtree ) ) {
        reset_tooltip_candidates();
    }
    if( is_descendant_of( focused_, &subtree ) ) {
        clear_focus();
    }
    if( is_descendant_of( pinch_owner_, &subtree ) ) {
        pinch_owner_ = nullptr;
    }
    for( auto capture = captures_.begin(); capture != captures_.end(); ) {
        if( is_descendant_of( capture->second.widget, &subtree ) ) {
            capture = captures_.erase( capture );
        } else {
            ++capture;
        }
    }
}

// ---- popups ---------------------------------------------------------------------------------------

Widget *Ui::open( Widget &owner, std::unique_ptr<Widget> popup, Rectangle anchor, PopupPlace place,
                  Closed closed, void *context )
{
    if( !popup ) {
        return nullptr;
    }
    hide_tooltip();
    reset_tooltip_candidates();
    Widget *reference = popup.get();
    static_cast<void>( root_.add_actor( std::move( popup ) ) );
    popups_.push_back( { reference, &owner, closed, context, anchor, place, false } );
    return reference;
}

void Ui::close( Widget &popup )
{
    for( std::size_t i = 0; i < popups_.size(); ++i ) {
        if( popups_[i].widget == &popup ) {
            if( dispatching_ > 0 ) {
                // It and those above it, after the input: those open now,
                // not one opened after this by the same handler.
                for( std::size_t j = i; j < popups_.size(); ++j ) {
                    popups_[j].closing = true;
                }
            } else {
                close_popups_from( i );
            }
            return;
        }
    }
}

void Ui::hold_closes() noexcept
{
    ++dispatching_;
}

void Ui::release_closes()
{
    if( dispatching_ > 0 ) {
        --dispatching_;
    }
    close_waiting();
}

bool Ui::dispatch( InputEvent &event, Actor *target )
{
    ++dispatching_;
    const bool handled = root_.dispatch_input( event, target );
    --dispatching_;
    close_waiting();
    return handled;
}

void Ui::close_waiting()
{
    if( dispatching_ != 0 ) {
        return;
    }
    // One whose owner is in one that goes, goes with it (a list opened
    // from a sheet that closes); one opened beside them stays.
    bool any = false;
    for( std::size_t i = 0; i < popups_.size(); ++i ) {
        Popup &popup = popups_[i];
        for( std::size_t j = 0; j < i && !popup.closing; ++j ) {
            popup.closing =
                popups_[j].closing && is_descendant_of( popup.owner, popups_[j].widget );
        }
        any = any || popup.closing;
    }
    if( !any ) {
        return;
    }
    for( std::size_t i = popups_.size(); i-- > 0; ) {
        // A closed callback may have closed others: the size is read again.
        if( i < popups_.size() && popups_[i].closing ) {
            remove_popup( i ); // forgets its captures too
        }
    }
}

bool Ui::is_open( const Widget &popup ) const noexcept
{
    return std::ranges::any_of( popups_,
                                [&popup]( const Popup &p ) { return p.widget == &popup; } );
}

void Ui::close_popups_from( std::size_t first )
{
    while( popups_.size() > first ) {
        remove_popup( popups_.size() - 1 );
    }
}

void Ui::remove_popup( std::size_t index )
{
    const Popup popup = popups_[index];
    popups_.erase( popups_.begin() + static_cast<std::ptrdiff_t>( index ) );
    for( Overlay &overlay : overlays_ ) {
        if( is_descendant_of( overlay.previous_focus, popup.widget ) ) {
            overlay.previous_focus = popup.owner;
        }
    }
    forget( *popup.widget );
    [[maybe_unused]] auto removed = root_.root().remove_actor( *popup.widget );
    removed.reset();
    if( popup.closed != nullptr ) {
        popup.closed( popup.context );
    }
}

void Ui::close_popups_of( const Actor &subtree )
{
    for( std::size_t i = 0; i < popups_.size(); ++i ) {
        if( is_descendant_of( popups_[i].owner, &subtree ) ) {
            close_popups_from( i );
            return;
        }
    }
}

std::optional<std::size_t> Ui::popup_holding( const Actor *actor ) const noexcept
{
    for( std::size_t i = popups_.size(); i-- > 0; ) {
        if( is_descendant_of( actor, popups_[i].widget ) ) {
            return i;
        }
    }
    return std::nullopt;
}

Widget *Ui::key_popup() noexcept
{
    if( popups_.empty() ) {
        return nullptr;
    }
    Widget *top = popups_.back().widget;
    return top->enabled() && top->focusable() ? top : nullptr;
}

void Ui::place_popup( Popup &popup, Painter &painter )
{
    Widget &widget = *popup.widget;
    const Size wanted = widget.size_hints( painter, skin_ ).preferred;
    const float left = safe_area_.left;
    const float top = safe_area_.top;
    const float right = std::max( left, root_.root().width() - safe_area_.right );
    const float bottom = std::max( top, root_.root().height() - safe_area_.bottom );
    const Rectangle &a = popup.anchor;
    Rectangle at;
    const float below = bottom - ( a.y + a.height );
    const float above = a.y - top;
    if( popup.place == PopupPlace::below && ( wanted.height <= below || wanted.height <= above ) ) {
        at.width = std::min( std::max( a.width, wanted.width ), right - left );
        at.height = wanted.height;
        at.x = std::clamp( a.x, left, right - at.width );
        at.y = wanted.height <= below ? a.y + a.height : a.y - wanted.height;
    } else {
        // A sheet: the screen's width, at its bottom, at most most of it; as
        // tall as it is at that width, so wrapped text shows every line.
        at.width = right - left;
        at.height = std::min(
            std::max( wanted.height, widget.height_for_width( painter, skin_, at.width ) ),
            ( bottom - top ) * 0.6F );
        at.x = left;
        at.y = bottom - at.height;
    }
    if( widget.x() != at.x || widget.y() != at.y || widget.width() != at.width ||
        widget.height() != at.height ) {
        widget.set_bounds( at.x, at.y, at.width, at.height );
        widget.invalidate_layout();
    }
    widget.validate_layout( painter, skin_ );
}

void Ui::set_layout_class( LayoutClass classes )
{
    if( classes == root_.layout_class() ) {
        return;
    }
    root_.set_layout_class( classes );
    if( content_ ) {
        content_->invalidate_tree(); // the same widgets, laid out for the new classes
    }
}

void Ui::set_units_per_dp( float units )
{
    if( units == root_.units_per_dp() ) {
        return;
    }
    root_.set_units_per_dp( units );
    if( content_ ) {
        content_->invalidate_tree(); // a finger's size is another: its controls' too
    }
}

void Ui::resize( float width, float height )
{
    root_.resize( width, height );
    if( content_ ) {
        place_content();
        content_->invalidate_layout();
    }
}

void Ui::update( double delta_seconds )
{
    const double elapsed = std::isfinite( delta_seconds ) ? std::max( 0.0, delta_seconds ) : 0.0;
    // The frame asked for has come: what wants another asks again, in act().
    root_.frame_came( RootGroup::FrameClock::now() );
    root_.act( elapsed );
    update_tooltips( elapsed );
    ask_tooltip_frame();
}

void Ui::ask_tooltip_frame() noexcept
{
    // The same order update_tooltips() looks in: a press, then a hover, then the focus.
    double wait = std::numeric_limits<double>::infinity();
    if( press_tooltip_active_ && press_tooltip_owner_ ) {
        if( tooltip_owner_ != press_tooltip_owner_ ) {
            wait = tooltip_config_.long_press_delay - press_tooltip_elapsed_;
        }
    } else if( hover_tooltip_owner_ ) {
        if( tooltip_owner_ != hover_tooltip_owner_ ) {
            wait = tooltip_config_.hover_delay - hover_tooltip_elapsed_;
        }
    } else if( focus_tooltip_owner_ && tooltip_owner_ != focus_tooltip_owner_ ) {
        wait = tooltip_config_.focus_delay - focus_tooltip_elapsed_;
    }
    if( std::isfinite( wait ) ) {
        root_.ask_frame_in( wait );
    }
}

void Ui::update_tooltips( double elapsed )
{
    if( tooltip_owner_ && !tooltip_owner_allowed( tooltip_owner_ ) ) {
        hide_tooltip();
    }
    if( press_tooltip_active_ && press_tooltip_owner_ ) {
        if( !tooltip_owner_allowed( press_tooltip_owner_ ) ) {
            press_tooltip_active_ = false;
            press_tooltip_owner_ = nullptr;
        } else if( tooltip_owner_ != press_tooltip_owner_ ) {
            press_tooltip_elapsed_ += elapsed;
            if( press_tooltip_elapsed_ >= tooltip_config_.long_press_delay ) {
                show_tooltip( *press_tooltip_owner_, true );
                if( tooltip_owner_ == press_tooltip_owner_ ) {
                    const auto capture = captures_.find( press_tooltip_pointer_id_ );
                    if( capture != captures_.end() ) {
                        InputEvent cancelled;
                        cancelled.type = InputType::pointer_cancel;
                        cancelled.pointer_id = press_tooltip_pointer_id_;
                        cancelled.stage_x = tooltip_anchor_x_;
                        cancelled.stage_y = tooltip_anchor_y_;
                        static_cast<void>(
                            root_.dispatch_input( cancelled, capture->second.widget ) );
                        captures_.erase( capture );
                    }
                }
                press_tooltip_active_ = false;
            }
        }
        return;
    }
    if( hover_tooltip_owner_ ) {
        if( !tooltip_owner_allowed( hover_tooltip_owner_ ) ) {
            hover_tooltip_owner_ = nullptr;
            hover_tooltip_elapsed_ = 0.0;
        } else if( tooltip_owner_ != hover_tooltip_owner_ ) {
            hover_tooltip_elapsed_ += elapsed;
            if( hover_tooltip_elapsed_ >= tooltip_config_.hover_delay ) {
                show_tooltip( *hover_tooltip_owner_, true );
            }
        }
        return;
    }
    if( focus_tooltip_owner_ ) {
        if( !tooltip_owner_allowed( focus_tooltip_owner_ ) ||
            !is_descendant_of( focused_, focus_tooltip_owner_ ) ) {
            focus_tooltip_owner_ = nullptr;
            focus_tooltip_elapsed_ = 0.0;
        } else if( tooltip_owner_ != focus_tooltip_owner_ ) {
            focus_tooltip_elapsed_ += elapsed;
            if( focus_tooltip_elapsed_ >= tooltip_config_.focus_delay ) {
                show_tooltip( *focus_tooltip_owner_, false );
            }
        }
    }
}

void Ui::layout( Painter &painter )
{
    if( content_ ) {
        content_->validate_layout( painter, skin_ );
    }
    for( Overlay &overlay : overlays_ ) {
        PaneFrame &pane = *overlay.pane;
        if( pane.width() <= 0.0F || pane.height() <= 0.0F ) {
            const Size size = pane.size_hints( painter, skin_ ).preferred;
            pane.set_size( size.width, size.height );
            pane.invalidate_layout();
        }
        pane.validate_layout( painter, skin_ );
    }
    for( Popup &popup : popups_ ) {
        place_popup( popup, painter );
    }
    if( text_input_service_ && text_input_service_->active() && focused_ &&
        focused_->wants_text_input() ) {
        float stage_x = 0.0F;
        float stage_y = 0.0F;
        for( const Actor *current = focused_; current; current = current->parent() ) {
            stage_x += current->x();
            stage_y += current->y();
        }
        text_input_service_->update_area(
            { stage_x, stage_y, focused_->width(), focused_->height() } );
    }
    layout_tooltip( painter );
}

void Ui::paint( Painter &painter ) const
{
    const PaneFrame *modal = top_modal();
    for( std::size_t index = 0; index < root_.root().child_count(); ++index ) {
        const Actor *child = root_.root().child_at( index );
        if( child == modal ) {
            const WindowStyle &style = skin_.window_style( modal->style() );
            painter.fill_rectangle( { 0.0F, 0.0F, root_.root().width(), root_.root().height() },
                                    style.modal_overlay );
        }
        paint_tree( *child, painter, skin_, 0.0F, 0.0F );
    }
}

// ---- what changed ----------------------------------------------------------------------------------

namespace
{

[[nodiscard]] bool nothing_in( const Rectangle &area ) noexcept
{
    return !( area.width > 0.0F && area.height > 0.0F );
}

/// Both: what is in each. Empty when they do not meet.
[[nodiscard]] Rectangle overlap_of( const Rectangle &a, const Rectangle &b ) noexcept
{
    const float left = std::max( a.x, b.x );
    const float top = std::max( a.y, b.y );
    const float right = std::min( a.x + a.width, b.x + b.width );
    const float bottom = std::min( a.y + a.height, b.y + b.height );
    return { left, top, std::max( 0.0F, right - left ), std::max( 0.0F, bottom - top ) };
}

/// The smallest rectangle around both; an empty one adds nothing.
[[nodiscard]] Rectangle union_of( const Rectangle &a, const Rectangle &b ) noexcept
{
    if( nothing_in( a ) ) {
        return b;
    }
    if( nothing_in( b ) ) {
        return a;
    }
    const float left = std::min( a.x, b.x );
    const float top = std::min( a.y, b.y );
    const float right = std::max( a.x + a.width, b.x + b.width );
    const float bottom = std::max( a.y + a.height, b.y + b.height );
    return { left, top, right - left, bottom - top };
}

using Shown = std::array<std::int16_t, 4>;

/// A whole number of logical units, as Shown keeps it.
[[nodiscard]] std::int16_t whole_unit( float value ) noexcept
{
    constexpr auto lowest = static_cast<float>( std::numeric_limits<std::int16_t>::min() );
    constexpr auto highest = static_cast<float>( std::numeric_limits<std::int16_t>::max() );
    return static_cast<std::int16_t>( std::clamp( value, lowest, highest ) );
}

/// `area` grown out to whole logical units: left, top, right, bottom.
[[nodiscard]] Shown whole_units( const Rectangle &area ) noexcept
{
    return { whole_unit( std::floor( area.x ) ), whole_unit( std::floor( area.y ) ),
             whole_unit( std::ceil( area.x + area.width ) ),
             whole_unit( std::ceil( area.y + area.height ) ) };
}

[[nodiscard]] Rectangle rectangle_of( const Shown &shown ) noexcept
{
    return { static_cast<float>( shown[0] ), static_cast<float>( shown[1] ),
             static_cast<float>( shown[2] - shown[0] ), static_cast<float>( shown[3] - shown[1] ) };
}

} // namespace

/// A painter that draws nothing: each call, and what it was given, mixed
/// into a hash. Text is measured by the real painter, which layout used.
class Ui::Signer final : public Painter
{
    public:
        explicit Signer( Painter &measure ) noexcept
            : measure_( measure )
        {}

        void restart() noexcept { value_ = basis; }

        [[nodiscard]] std::uint64_t value() const noexcept { return value_; }

        void mix( std::uint64_t word ) noexcept
        {
            value_ = ( value_ ^ word ) * prime;
            value_ ^= value_ >> 29U;
        }

        void mix( float number ) noexcept
        {
            mix( std::uint64_t{ std::bit_cast<std::uint32_t>( number ) } );
        }

        void mix( const Rectangle &area ) noexcept
        {
            mix( area.x );
            mix( area.y );
            mix( area.width );
            mix( area.height );
        }

        void mix( graphics::Color color ) noexcept
        {
            mix( color.red );
            mix( color.green );
            mix( color.blue );
            mix( color.alpha );
        }

        void mix( const void *address ) noexcept
        {
            mix( std::uint64_t{ std::bit_cast<std::uintptr_t>( address ) } );
        }

        void mix( const Shown &shown ) noexcept { mix( std::bit_cast<std::uint64_t>( shown ) ); }

        void mix( std::string_view text ) noexcept
        {
            mix( std::uint64_t{ text.size() } );
            for( std::size_t at = 0; at < text.size(); at += sizeof( std::uint64_t ) ) {
                std::uint64_t word = 0;
                std::memcpy( &word, text.data() + at,
                             std::min( sizeof( std::uint64_t ), text.size() - at ) );
                mix( word );
            }
        }

        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return measure_.measure_text( text );
        }

        [[nodiscard]] Size measure_text( std::string_view text, const FontResource *font ) override
        {
            return measure_.measure_text( text, font );
        }

        [[nodiscard]] const FontResource *default_font() const noexcept override
        {
            return measure_.default_font();
        }

        void fill_rectangle( const Rectangle &rectangle, graphics::Color color ) override
        {
            mix( std::uint64_t{ 1 } );
            mix( rectangle );
            mix( color );
        }

        void stroke_rectangle( const Rectangle &rectangle, graphics::Color color,
                               float thickness ) override
        {
            mix( std::uint64_t{ 2 } );
            mix( rectangle );
            mix( color );
            mix( thickness );
        }

        void draw_region( const graphics::TextureRegion &region, const Rectangle &rectangle,
                          graphics::Color color ) override
        {
            mix( std::uint64_t{ 3 } );
            mix( region.valid() ? static_cast<const void *>( &region.texture() ) : nullptr );
            mix( region.u1() );
            mix( region.v1() );
            mix( region.u2() );
            mix( region.v2() );
            mix( std::uint64_t{ region.rotated_clockwise() } );
            mix( rectangle );
            mix( color );
        }

        void draw_text( std::string_view text, float x, float y, graphics::Color color ) override
        {
            mix( std::uint64_t{ 4 } );
            mix( text );
            mix( x );
            mix( y );
            mix( color );
        }

        void draw_text( std::string_view text, float x, float y, const FontResource *font,
                        graphics::Color color ) override
        {
            mix( std::uint64_t{ 5 } );
            mix( static_cast<const void *>( font ) );
            mix( text );
            mix( x );
            mix( y );
            mix( color );
        }

        void push_clip( const Rectangle &rectangle ) override
        {
            mix( std::uint64_t{ 6 } );
            mix( rectangle );
        }

        void pop_clip() override { mix( std::uint64_t{ 7 } ); }

    private:
        static constexpr std::uint64_t basis = 14695981039346656037ULL;
        static constexpr std::uint64_t prime = 1099511628211ULL;
        Painter &measure_;
        std::uint64_t value_{ basis };
};

Rectangle Ui::sign( Painter &measure )
{
    Signer signer( measure );
    const Group &root = root_.root();
    const Rectangle window{ 0.0F, 0.0F, root.width(), root.height() };
    // What the Ui draws itself: the window, and a modal pane's dimming under it.
    signer.restart();
    signer.mix( window );
    if( const PaneFrame *modal = top_modal() ) {
        for( std::size_t index = 0; index < root.child_count(); ++index ) {
            if( root.child_at( index ) == modal ) {
                signer.mix( std::uint64_t{ index } );
            }
        }
        signer.mix( skin_.window_style( modal->style() ).modal_overlay );
    }
    const bool all = repaint_all_ || signer.value() != signature_;
    signature_ = signer.value();
    repaint_all_ = false;

    Rectangle changed = std::exchange( pending_, Rectangle{} );
    Group &children = root_.root();
    for( std::size_t index = 0; index < children.child_count(); ++index ) {
        sign_tree( *children.child_at( index ), signer, skin_, 0.0F, 0.0F, window, changed );
    }
    return all ? window : overlap_of( changed, window );
}

void Ui::sign_tree( Actor &actor, Signer &signer, const Skin &skin, float parent_x, float parent_y,
                    const Rectangle &clip, Rectangle &changed )
{
    if( !actor.visible() ) {
        unpaint( actor, changed );
        return;
    }
    const float x = parent_x + actor.x();
    const float y = parent_y + actor.y();
    Rectangle inside = clip;
    if( auto *widget = actor_cast<Widget>( &actor ) ) {
        // Drawn clipped to itself and its parents (paint_tree): no further.
        inside = overlap_of( clip, { x, y, widget->width(), widget->height() } );
        if( nothing_in( inside ) ) {
            unpaint( actor, changed );
            return;
        }
        const Shown shown = whole_units( inside );
        signer.restart();
        signer.mix( shown );
        widget->paint( signer, skin, x, y );
        const std::uint64_t signature = signer.value();
        if( !widget->painted_ || widget->repaint_ || signature != widget->signature_ ) {
            // Asked whether or not it is used, so its record is of this frame.
            const std::optional<Rectangle> part = widget->changed_part();
            if( part && widget->painted_ && !widget->repaint_ && shown == widget->shown_ ) {
                // Where it was and is: only what changed in it.
                const Rectangle at{ x + part->x, y + part->y, part->width, part->height };
                changed = union_of( changed, overlap_of( rectangle_of( whole_units( at ) ),
                                                         rectangle_of( shown ) ) );
            } else {
                if( widget->painted_ ) {
                    changed = union_of( changed, rectangle_of( widget->shown_ ) );
                }
                changed = union_of( changed, rectangle_of( shown ) );
            }
        }
        widget->painted_ = true;
        widget->repaint_ = false;
        widget->signature_ = signature;
        widget->shown_ = shown;
    }
    if( auto *group = actor_cast<Group>( &actor ) ) {
        for( std::size_t index = 0; index < group->child_count(); ++index ) {
            sign_tree( *group->child_at( index ), signer, skin, x, y, inside, changed );
        }
    }
}

void Ui::unpaint( Actor &actor, Rectangle &changed ) noexcept
{
    if( auto *widget = actor_cast<Widget>( &actor ) ) {
        // Nothing inside a widget off the screen is on it: stop here.
        if( !widget->painted_ ) {
            return;
        }
        changed = union_of( changed, rectangle_of( widget->shown_ ) );
        widget->painted_ = false;
    }
    if( auto *group = actor_cast<Group>( &actor ) ) {
        for( std::size_t index = 0; index < group->child_count(); ++index ) {
            unpaint( *group->child_at( index ), changed );
        }
    }
}

void Ui::paint( Painter &painter, const Rectangle &area ) const
{
    if( nothing_in( area ) ) {
        return;
    }
    painter.push_clip( area );
    const PaneFrame *modal = top_modal();
    for( std::size_t index = 0; index < root_.root().child_count(); ++index ) {
        const Actor *child = root_.root().child_at( index );
        if( child == modal ) {
            const WindowStyle &style = skin_.window_style( modal->style() );
            painter.fill_rectangle( { 0.0F, 0.0F, root_.root().width(), root_.root().height() },
                                    style.modal_overlay );
        }
        paint_within( *child, painter, skin_, 0.0F, 0.0F, area );
    }
    painter.pop_clip();
}

void Ui::paint_within( const Actor &actor, Painter &painter, const Skin &skin, float parent_x,
                       float parent_y, const Rectangle &area )
{
    if( !actor.visible() ) {
        return;
    }
    const auto *widget = actor_cast<Widget>( &actor );
    if( widget != nullptr &&
        ( !widget->painted_ ||
          nothing_in( overlap_of( rectangle_of( widget->shown_ ), area ) ) ) ) {
        return; // off the screen, or on it away from what changed
    }
    const float x = parent_x + actor.x();
    const float y = parent_y + actor.y();
    if( widget != nullptr ) {
        painter.push_clip( { x, y, widget->width(), widget->height() } );
        widget->paint( painter, skin, x, y );
    }
    if( const auto *group = actor_cast<Group>( &actor ) ) {
        for( std::size_t index = 0; index < group->child_count(); ++index ) {
            paint_within( *group->child_at( index ), painter, skin, x, y, area );
        }
    }
    if( widget != nullptr ) {
        painter.pop_clip();
    }
}

bool Ui::event( const app::Event &event )
{
    switch( event.type ) {
        case app::Event::Type::PointerDown:
            return pointer( PointerAction::down, event.x, event.y, 0, event.pointer_id );
        case app::Event::Type::PointerMove:
            return pointer( PointerAction::move, event.x, event.y, 0, event.pointer_id );
        case app::Event::Type::PointerUp:
            return pointer( PointerAction::up, event.x, event.y, 0, event.pointer_id );
        case app::Event::Type::Resize:
            resize( static_cast<float>( event.width ), static_cast<float>( event.height ) );
            return true;
        case app::Event::Type::TextInput:
            return text_input( event.text, event.modifiers );
        case app::Event::Type::TextEditing:
            return text_editing( event.text, event.editing_start, event.editing_length );
        case app::Event::Type::TextInputHidden:
            return text_editing( {}, 0, 0 );
        case app::Event::Type::KeyDown:
            return event.key != app::Key::unknown && key_down( event.key, event.modifiers );
        case app::Event::Type::KeyUp:
            return event.key != app::Key::unknown && key_up( event.key, event.modifiers );
        case app::Event::Type::NavigationInput:
            return navigation( event.navigation, event.input_device_id );
        default:
            return false;
    }
}

void Ui::set_text_input_service( app::TextInputService *service ) noexcept
{
    if( text_input_service_ && text_input_service_->active() ) {
        text_input_service_->stop();
    }
    text_input_service_ = service;
}

bool Ui::pointer( PointerAction action, float x, float y, int button, std::int64_t pointer_id )
{
    // A press outside the popups closes those it is outside, and does
    // nothing else (a tap on a Choice that is open closes it).
    if( action == PointerAction::down && !popups_.empty() && !captures_.contains( pointer_id ) ) {
        const std::optional<std::size_t> held = popup_holding( root_.hit( x, y, true ) );
        const std::size_t keep = held ? *held + 1 : 0;
        if( keep < popups_.size() ) {
            hide_tooltip();
            close_popups_from( keep );
            return true;
        }
    }
    tooltip_anchor_x_ = x;
    tooltip_anchor_y_ = y;
    const bool tooltip_was_visible = tooltip_widget_ != nullptr;
    if( tooltip_widget_ ) {
        hide_tooltip();
    }

    Actor *tooltip_hit = root_.hit( x, y, false );
    if( PaneFrame *modal = top_modal(); modal && !is_descendant_of( tooltip_hit, modal ) ) {
        tooltip_hit = modal;
    }
    Widget *tooltip_target = nullptr;
    for( Actor *actor = tooltip_hit; actor; actor = actor->parent() ) {
        if( auto *widget = actor_cast<Widget>( actor ) ) {
            tooltip_target = widget;
            break;
        }
    }
    Widget *candidate = tooltip_owner_for( tooltip_target );

    if( action == PointerAction::move ) {
        focus_tooltip_owner_ = nullptr;
        focus_tooltip_elapsed_ = 0.0;
        if( press_tooltip_active_ && pointer_id == press_tooltip_pointer_id_ ) {
            const float dx = x - press_start_x_;
            const float dy = y - press_start_y_;
            const float tolerance = tooltip_config_.movement_tolerance;
            if( dx * dx + dy * dy > tolerance * tolerance ) {
                press_tooltip_active_ = false;
                press_tooltip_owner_ = nullptr;
                press_tooltip_elapsed_ = 0.0;
            }
        } else if( candidate != hover_tooltip_owner_ || tooltip_was_visible ) {
            hover_tooltip_owner_ = candidate;
            hover_tooltip_elapsed_ = 0.0;
        }
    } else if( action == PointerAction::down ) {
        hover_tooltip_owner_ = nullptr;
        hover_tooltip_elapsed_ = 0.0;
        focus_tooltip_owner_ = nullptr;
        focus_tooltip_elapsed_ = 0.0;
        press_tooltip_owner_ = button == 0 ? candidate : nullptr;
        press_tooltip_elapsed_ = 0.0;
        press_tooltip_pointer_id_ = pointer_id;
        press_start_x_ = x;
        press_start_y_ = y;
        press_tooltip_active_ = press_tooltip_owner_ != nullptr;
    } else if( action == PointerAction::up || action == PointerAction::cancel ) {
        if( pointer_id == press_tooltip_pointer_id_ ) {
            press_tooltip_active_ = false;
            press_tooltip_owner_ = nullptr;
            press_tooltip_elapsed_ = 0.0;
        }
    }

    Widget *target = nullptr;
    float down_x = x;
    float down_y = y;
    const auto capture = captures_.find( pointer_id );
    if( capture != captures_.end() ) {
        target = capture->second.widget;
        if( action != PointerAction::down ) {
            down_x = capture->second.down_x;
            down_y = capture->second.down_y;
        }
    } else {
        target = widget_at( x, y );
    }

    if( !target ) {
        if( action == PointerAction::down ) {
            clear_focus();
        }
        return false;
    }
    if( action == PointerAction::down ) {
        Widget *focus = target;
        while( focus && !focus->focusable() ) {
            focus = actor_cast<Widget>( focus->parent() );
        }
        if( focus && !focus->focus_on_touch() ) {
            // A button, a card, a slider: it does what it does, and the focus
            // stays where it was (touch mode, as Android's).
        } else if( focus || !top_modal() ) {
            root_.set_focus_visible( false ); // a touch: no ring
            set_focus( focus );
        }
    }

    InputEvent routed;
    routed.type = action == PointerAction::down     ? InputType::pointer_down
                  : action == PointerAction::up     ? InputType::pointer_up
                  : action == PointerAction::cancel ? InputType::pointer_cancel
                                                    : InputType::pointer_move;
    routed.pointer_id = pointer_id;
    routed.stage_x = x;
    routed.stage_y = y;
    routed.button = button;
    routed.down_x = down_x;
    routed.down_y = down_y;
    ++dispatching_; // the handler is read after: a popup it closes waits
    const bool handled = root_.dispatch_input( routed, target );
    auto *handler = actor_cast<Widget>( routed.handled_by() );
    if( routed.claimed() && handler != nullptr && handler != target ) {
        // A widget around the target took the pointer (a scroll pane, as the
        // finger dragged along it): the rest of it is that widget's, and the
        // target lets go of it, never clicked.
        captures_[pointer_id] = { handler, down_x, down_y };
        if( press_tooltip_active_ && pointer_id == press_tooltip_pointer_id_ ) {
            press_tooltip_active_ = false;
            press_tooltip_owner_ = nullptr;
            press_tooltip_elapsed_ = 0.0;
        }
        InputEvent cancelled;
        cancelled.type = InputType::pointer_cancel;
        cancelled.pointer_id = pointer_id;
        cancelled.stage_x = x;
        cancelled.stage_y = y;
        cancelled.button = button;
        cancelled.down_x = down_x;
        cancelled.down_y = down_y;
        static_cast<void>( root_.dispatch_input( cancelled, target ) );
    }
    --dispatching_;
    if( action == PointerAction::down && handler ) {
        captures_[pointer_id] = { handler, x, y };
    }
    close_waiting();
    if( action == PointerAction::up || action == PointerAction::cancel ) {
        captures_.erase( pointer_id );
    }
    return handled;
}

bool Ui::pinch( const PinchEvent &event )
{
    const auto offer = [&event]( Widget &widget ) {
        float x = 0.0F;
        float y = 0.0F;
        stage_position( widget, x, y );
        PinchEvent local = event;
        local.x -= x;
        local.y -= y;
        return widget.pinch( local );
    };
    if( event.phase == PinchPhase::begin ) {
        pinch_owner_ = nullptr;
        hide_tooltip();
        for( Widget *widget = widget_at( event.x, event.y ); widget != nullptr;
             widget = actor_cast<Widget>( widget->parent() ) ) {
            if( widget->enabled() && offer( *widget ) ) {
                pinch_owner_ = widget;
                return true;
            }
        }
        return false;
    }
    Widget *owner = pinch_owner_;
    if( event.phase == PinchPhase::end ) {
        pinch_owner_ = nullptr;
    }
    if( owner == nullptr ) {
        return false;
    }
    static_cast<void>( offer( *owner ) );
    return true;
}

bool Ui::keeps_fingers( float x, float y ) noexcept
{
    for( Widget *widget = widget_at( x, y ); widget != nullptr;
         widget = actor_cast<Widget>( widget->parent() ) ) {
        float wx = 0.0F;
        float wy = 0.0F;
        stage_position( *widget, wx, wy );
        if( widget->enabled() && widget->keeps_fingers( x - wx, y - wy ) ) {
            return true;
        }
    }
    return false;
}

bool Ui::key_down( app::Key key, app::KeyModifiers modifiers )
{
    hide_tooltip();
    focus_tooltip_owner_ = nullptr;
    focus_tooltip_elapsed_ = 0.0;
    InputEvent routed;
    routed.type = InputType::key_down;
    routed.key = key;
    routed.modifiers = modifiers;
    if( Widget *popup = key_popup() ) {
        // A popup that takes keys has them all while it is open: none
        // reaches the focused widget under it, or moves the focus.
        if( !dispatch( routed, popup ) && key == app::Key::escape && !popups_.empty() ) {
            close_popups_from( popups_.size() - 1 );
        }
        return true;
    }
    bool handled = focused_ && dispatch( routed, focused_ );
    if( !handled && key == app::Key::escape && !popups_.empty() ) {
        close_popups_from( popups_.size() - 1 ); // Escape, Back: the top one
        handled = true;
    }
    if( !handled && key == app::Key::tab ) {
        handled = focus_next( modifiers.shift );
    }
    if( !handled && ( key == app::Key::left || key == app::Key::right || key == app::Key::up ||
                      key == app::Key::down ) ) {
        handled = focus_direction( key );
    }
    return handled;
}

bool Ui::key_up( app::Key key, app::KeyModifiers modifiers )
{
    if( !focused_ ) {
        return false;
    }
    InputEvent routed;
    routed.type = InputType::key_up;
    routed.key = key;
    routed.modifiers = modifiers;
    return root_.dispatch_input( routed, focused_ );
}

bool Ui::navigation( app::Navigation navigation_value, std::int32_t input_device_id )
{
    hide_tooltip();
    focus_tooltip_owner_ = nullptr;
    focus_tooltip_elapsed_ = 0.0;
    using app::Navigation;
    InputEvent routed;
    routed.type = InputType::navigation;
    routed.input_device_id = input_device_id;
    if( navigation_value == Navigation::unknown ) {
        return false;
    }
    routed.navigation = navigation_value;
    if( key_popup() != nullptr ) {
        // A popup that takes keys: a d-pad's or a remote's moves are its keys.
        switch( navigation_value ) {
            case Navigation::left:
                return key_down( app::Key::left );
            case Navigation::right:
                return key_down( app::Key::right );
            case Navigation::up:
                return key_down( app::Key::up );
            case Navigation::down:
                return key_down( app::Key::down );
            case Navigation::next:
                return key_down( app::Key::tab );
            case Navigation::previous:
                return key_down( app::Key::tab, app::KeyModifiers{ .shift = true } );
            case Navigation::activate:
                return key_down( app::Key::enter );
            case Navigation::cancel:
                return key_down( app::Key::escape );
            case Navigation::unknown:
            default:
                return true;
        }
    }
    if( focused_ && root_.dispatch_input( routed, focused_ ) ) {
        return true;
    }

    switch( navigation_value ) {
        case Navigation::left:
            return focus_direction( app::Key::left );
        case Navigation::right:
            return focus_direction( app::Key::right );
        case Navigation::up:
            return focus_direction( app::Key::up );
        case Navigation::down:
            return focus_direction( app::Key::down );
        case Navigation::next:
            return focus_next( false );
        case Navigation::previous:
            return focus_next( true );
        case Navigation::activate:
            return key_down( app::Key::enter );
        case Navigation::cancel:
            return key_down( app::Key::escape );
        case Navigation::unknown:
        default:
            return false;
    }
}

bool Ui::text_input( std::string_view text, app::KeyModifiers modifiers )
{
    hide_tooltip();
    focus_tooltip_owner_ = nullptr;
    focus_tooltip_elapsed_ = 0.0;
    if( Widget *popup = key_popup() ) {
        // Typed letters are its too (j, k, an item's own key); a close it
        // asks for waits until it has answered, as a tap's does.
        ++dispatching_;
        if( modifiers.control || modifiers.alt || modifiers.meta ) {
            static_cast<void>( popup->key_text( text, modifiers ) );
        } else {
            static_cast<void>( popup->text_input( text ) );
        }
        --dispatching_;
        close_waiting();
        return true;
    }
    if( focused_ == nullptr ) {
        return false;
    }
    if( modifiers.control || modifiers.alt || modifiers.meta ) {
        return focused_->key_text( text, modifiers );
    }
    return focused_->text_input( text );
}

bool Ui::text_editing( std::string_view text, int start, int length )
{
    hide_tooltip();
    focus_tooltip_owner_ = nullptr;
    focus_tooltip_elapsed_ = 0.0;
    return focused_ && focused_->text_editing( text, start, length );
}

void Ui::clear_focus()
{
    set_focus( nullptr );
}

bool Ui::focus( Widget &widget )
{
    const std::vector<Widget *> candidates = focusable_widgets();
    if( std::find( candidates.begin(), candidates.end(), &widget ) == candidates.end() ) {
        return false;
    }
    set_focus( &widget );
    return true;
}

void Ui::set_tooltip_config( TooltipConfig config )
{
    const bool valid = std::isfinite( config.hover_delay ) && config.hover_delay >= 0.0 &&
                       std::isfinite( config.long_press_delay ) && config.long_press_delay >= 0.0 &&
                       std::isfinite( config.focus_delay ) && config.focus_delay >= 0.0 &&
                       std::isfinite( config.movement_tolerance ) &&
                       config.movement_tolerance >= 0.0F &&
                       std::isfinite( config.viewport_margin ) && config.viewport_margin >= 0.0F &&
                       std::isfinite( config.owner_gap ) && config.owner_gap >= 0.0F &&
                       std::isfinite( config.pointer_offset ) && config.pointer_offset >= 0.0F;
    if( !valid ) {
        throw std::invalid_argument(
            "Tooltip configuration values must be finite and non-negative" );
    }
    tooltip_config_ = config;
    hide_tooltip();
    reset_tooltip_candidates();
}

Widget *Ui::widget_at( float x, float y ) noexcept
{
    Actor *actor = root_.hit( x, y, true );
    if( PaneFrame *modal = top_modal();
        modal && !is_descendant_of( actor, modal ) && !popup_holding( actor ) ) {
        return modal;
    }
    while( actor ) {
        if( auto *widget = actor_cast<Widget>( actor ) ) {
            return widget;
        }
        actor = actor->parent();
    }
    return nullptr;
}

void Ui::paint_tree( const Actor &actor, Painter &painter, const Skin &skin, float parent_x,
                     float parent_y )
{
    gui::paint_tree( actor, painter, skin, parent_x, parent_y );
}

void Ui::set_focus( Widget *widget )
{
    if( PaneFrame *modal = top_modal(); modal && widget && !is_descendant_of( widget, modal ) ) {
        widget = nullptr;
    }
    if( focused_ == widget ) {
        // Asked again even when active: the person may have put the keyboard
        // away (back, or its own button), which the service is not told of,
        // and tapping the field again is how they ask for it back.
        if( text_input_service_ && focused_ && focused_->wants_text_input() &&
            focused_->keyboard_on_focus() ) {
            float stage_x = 0.0F;
            float stage_y = 0.0F;
            for( const Actor *current = focused_; current; current = current->parent() ) {
                stage_x += current->x();
                stage_y += current->y();
            }
            text_input_service_->start(
                { .area = { stage_x, stage_y, focused_->width(), focused_->height() },
                  .purpose = focused_->text_input_purpose() } );
        }
        return;
    }
    if( tooltip_widget_ && !tooltip_pointer_anchor_ ) {
        hide_tooltip();
    }
    focus_tooltip_owner_ = nullptr;
    focus_tooltip_elapsed_ = 0.0;
    if( focused_ ) {
        focused_->focus_changed( false );
    }
    focused_ = widget;
    if( focused_ ) {
        focused_->focus_changed( true );
    }
    if( !text_input_service_ ) {
        return;
    }
    if( focused_ && focused_->wants_text_input() ) {
        float stage_x = 0.0F;
        float stage_y = 0.0F;
        for( const Actor *current = focused_; current; current = current->parent() ) {
            stage_x += current->x();
            stage_y += current->y();
        }
        text_input_service_->start(
            { .area = { stage_x, stage_y, focused_->width(), focused_->height() },
              .purpose = focused_->text_input_purpose(),
              .keyboard = focused_->keyboard_on_focus() } );
    } else if( text_input_service_->active() ) {
        text_input_service_->stop();
    }
}

void Ui::show_keyboard( bool shown )
{
    if( text_input_service_ && focused_ && focused_->wants_text_input() ) {
        text_input_service_->show_keyboard( shown );
    }
}

void Ui::toggle_keyboard()
{
    show_keyboard( !keyboard_shown() );
}

bool Ui::keyboard_shown() const noexcept
{
    return text_input_service_ && text_input_service_->active() &&
           text_input_service_->keyboard_shown();
}

bool Ui::focus_next( bool reverse )
{
    const std::vector<Widget *> candidates = focusable_widgets();
    if( candidates.empty() ) {
        clear_focus();
        return false;
    }
    const auto current = std::find( candidates.begin(), candidates.end(), focused_ );
    std::size_t index = 0;
    if( current != candidates.end() ) {
        const auto position =
            static_cast<std::size_t>( std::distance( candidates.begin(), current ) );
        index = reverse ? ( position + candidates.size() - 1 ) % candidates.size()
                        : ( position + 1 ) % candidates.size();
    } else if( reverse ) {
        index = candidates.size() - 1;
    }
    root_.set_focus_visible( true ); // keys: the ring shows where focus went
    set_focus( candidates[index] );
    arm_focus_tooltip( candidates[index] );
    return true;
}

bool Ui::focus_direction( app::Key direction )
{
    if( !focused_ ) {
        return focus_next( false );
    }
    const std::vector<Widget *> candidates = focusable_widgets();
    float current_x = 0.0F;
    float current_y = 0.0F;
    stage_position( *focused_, current_x, current_y );
    current_x += focused_->width() * 0.5F;
    current_y += focused_->height() * 0.5F;

    Widget *best = nullptr;
    float best_score = std::numeric_limits<float>::max();
    for( Widget *candidate : candidates ) {
        if( candidate == focused_ ) {
            continue;
        }
        float candidate_x = 0.0F;
        float candidate_y = 0.0F;
        stage_position( *candidate, candidate_x, candidate_y );
        candidate_x += candidate->width() * 0.5F;
        candidate_y += candidate->height() * 0.5F;
        const float dx = candidate_x - current_x;
        const float dy = candidate_y - current_y;
        float primary = 0.0F;
        float perpendicular = 0.0F;
        bool eligible = false;
        if( direction == app::Key::left && dx < 0.0F ) {
            primary = -dx;
            perpendicular = std::abs( dy );
            eligible = true;
        } else if( direction == app::Key::right && dx > 0.0F ) {
            primary = dx;
            perpendicular = std::abs( dy );
            eligible = true;
        } else if( direction == app::Key::up && dy < 0.0F ) {
            primary = -dy;
            perpendicular = std::abs( dx );
            eligible = true;
        } else if( direction == app::Key::down && dy > 0.0F ) {
            primary = dy;
            perpendicular = std::abs( dx );
            eligible = true;
        }
        if( !eligible ) {
            continue;
        }
        const float score = primary + perpendicular * 2.0F;
        if( score < best_score ) {
            best = candidate;
            best_score = score;
        }
    }
    if( !best ) {
        return false;
    }
    root_.set_focus_visible( true );
    set_focus( best );
    arm_focus_tooltip( best );
    return true;
}

std::vector<Widget *> Ui::focusable_widgets()
{
    std::vector<Widget *> result;
    Actor *scope = top_modal();
    if( !scope ) {
        scope = &root_.root();
    }
    collect_focusable( *scope, result );
    return result;
}

void Ui::collect_focusable( Actor &actor, std::vector<Widget *> &result )
{
    if( !actor.visible() ) {
        return;
    }
    if( auto *widget = actor_cast<Widget>( &actor ); widget && widget->focusable() ) {
        result.push_back( widget );
    }
    if( auto *group = actor_cast<Group>( &actor ) ) {
        for( std::size_t index = 0; index < group->child_count(); ++index ) {
            collect_focusable( *group->child_at( index ), result );
        }
    }
}

void Ui::stage_position( const Actor &actor, float &x, float &y ) noexcept
{
    x = 0.0F;
    y = 0.0F;
    for( const Actor *current = &actor; current; current = current->parent() ) {
        x += current->x();
        y += current->y();
    }
}

Widget *Ui::tooltip_owner_for( Widget *target ) const noexcept
{
    for( Widget *current = target; current; current = actor_cast<Widget>( current->parent() ) ) {
        if( current->has_tooltip() && tooltip_owner_allowed( current ) ) {
            return current;
        }
    }
    return nullptr;
}

bool Ui::tooltip_owner_allowed( const Widget *owner ) const noexcept
{
    if( !owner || !owner->has_tooltip() || !is_descendant_of( owner, &root_.root() ) ) {
        return false;
    }
    for( const Actor *current = owner; current; current = current->parent() ) {
        if( !current->visible() ) {
            return false;
        }
    }
    const PaneFrame *modal = top_modal();
    return !modal || is_descendant_of( owner, modal );
}

void Ui::arm_focus_tooltip( Widget *owner ) noexcept
{
    focus_tooltip_owner_ = tooltip_owner_for( owner );
    focus_tooltip_elapsed_ = 0.0;
    hover_tooltip_owner_ = nullptr;
    hover_tooltip_elapsed_ = 0.0;
}

void Ui::show_tooltip( Widget &owner, bool pointer_anchor )
{
    if( !tooltip_owner_allowed( &owner ) || tooltip_owner_ == &owner ) {
        return;
    }
    std::unique_ptr<Widget> tooltip = owner.tooltip_factory_();
    if( !tooltip ) {
        return;
    }
    if( tooltip->parent() ) {
        throw std::invalid_argument( "Tooltip factory returned a parented widget" );
    }
    make_subtree_untouchable( *tooltip );
    hide_tooltip();
    tooltip_widget_ = tooltip.get();
    tooltip_owner_ = &owner;
    tooltip_pointer_anchor_ = pointer_anchor;
    try {
        static_cast<void>( root_.add_actor( std::move( tooltip ) ) );
    } catch( ... ) {
        tooltip_widget_ = nullptr;
        tooltip_owner_ = nullptr;
        throw;
    }
}

void Ui::hide_tooltip() noexcept
{
    if( tooltip_widget_ && tooltip_widget_->parent() == &root_.root() ) {
        [[maybe_unused]] auto removed = root_.root().remove_actor( *tooltip_widget_ );
    }
    tooltip_widget_ = nullptr;
    tooltip_owner_ = nullptr;
}

void Ui::reset_tooltip_candidates() noexcept
{
    hover_tooltip_owner_ = nullptr;
    hover_tooltip_elapsed_ = 0.0;
    press_tooltip_owner_ = nullptr;
    press_tooltip_elapsed_ = 0.0;
    press_tooltip_active_ = false;
    focus_tooltip_owner_ = nullptr;
    focus_tooltip_elapsed_ = 0.0;
}

void Ui::layout_tooltip( Painter &painter )
{
    if( !tooltip_widget_ || !tooltip_owner_ ) {
        return;
    }
    if( !tooltip_owner_allowed( tooltip_owner_ ) ) {
        hide_tooltip();
        return;
    }

    const float viewport_width = root_.root().width();
    const float viewport_height = root_.root().height();
    const float margin =
        std::min( tooltip_config_.viewport_margin,
                  std::max( 0.0F, std::min( viewport_width, viewport_height ) * 0.5F ) );
    const Size preferred = tooltip_widget_->size_hints( painter, skin_ ).preferred;
    const float width =
        std::min( preferred.width, std::max( 0.0F, viewport_width - 2.0F * margin ) );
    const float height =
        std::min( preferred.height, std::max( 0.0F, viewport_height - 2.0F * margin ) );

    float anchor_left = tooltip_anchor_x_;
    float anchor_top = tooltip_anchor_y_;
    float x = 0.0F;
    float y = 0.0F;
    float gap = tooltip_config_.pointer_offset;
    if( tooltip_pointer_anchor_ ) {
        x = tooltip_anchor_x_ + gap;
        y = tooltip_anchor_y_ + gap;
    } else {
        stage_position( *tooltip_owner_, anchor_left, anchor_top );
        const float anchor_bottom = anchor_top + tooltip_owner_->height();
        gap = tooltip_config_.owner_gap;
        x = anchor_left + ( tooltip_owner_->width() - width ) * 0.5F;
        y = anchor_bottom + gap;
    }
    if( y + height > viewport_height - margin ) {
        y = anchor_top - gap - height;
    }
    const float maximum_x = std::max( margin, viewport_width - margin - width );
    const float maximum_y = std::max( margin, viewport_height - margin - height );
    x = std::clamp( x, margin, maximum_x );
    y = std::clamp( y, margin, maximum_y );

    tooltip_widget_->set_bounds( x, y, width, height );
    tooltip_widget_->validate_layout( painter, skin_ );
}

void Ui::make_subtree_untouchable( Actor &actor ) noexcept
{
    actor.set_touchable( false );
    if( auto *group = actor_cast<Group>( &actor ) ) {
        for( std::size_t index = 0; index < group->child_count(); ++index ) {
            make_subtree_untouchable( *group->child_at( index ) );
        }
    }
}

PaneFrame *Ui::top_modal() noexcept
{
    for( auto found = overlays_.rbegin(); found != overlays_.rend(); ++found ) {
        if( found->pane->modal() ) {
            return found->pane;
        }
    }
    return nullptr;
}

const PaneFrame *Ui::top_modal() const noexcept
{
    for( auto found = overlays_.rbegin(); found != overlays_.rend(); ++found ) {
        if( found->pane->modal() ) {
            return found->pane;
        }
    }
    return nullptr;
}

bool Ui::is_descendant_of( const Actor *actor, const Actor *ancestor ) noexcept
{
    for( const Actor *current = actor; current; current = current->parent() ) {
        if( current == ancestor ) {
            return true;
        }
    }
    return false;
}

} // namespace sq::gui
