module sq.gui;

import sq.app;
import std;

namespace sq::gui
{

using namespace detail;

NumberField::NumberField( double minimum, double maximum, double value )
{
    set_range( minimum, maximum );
    value_ = std::clamp( value, minimum_, maximum_ );
}

void NumberField::set_range( double minimum, double maximum )
{
    minimum_ = std::min( minimum, maximum );
    maximum_ = std::max( minimum, maximum );
    set_value( value_ );
}

void NumberField::set_step( double step )
{
    step_ = std::isfinite( step ) ? std::max( 0.0, step ) : 0.0;
    set_value( value_ );
}

void NumberField::set_drag_step( double amount ) noexcept
{
    drag_step_ = std::isfinite( amount ) ? std::max( 0.0, amount ) : 0.0;
}

void NumberField::set_decimals( int decimals ) noexcept
{
    decimals_ = decimals;
}

double NumberField::fixed( double value ) const noexcept
{
    if( !std::isfinite( value ) ) {
        return value_;
    }
    double v = std::clamp( value, minimum_, maximum_ );
    if( step_ > 0.0 ) {
        v = minimum_ + ( std::round( ( v - minimum_ ) / step_ ) * step_ );
        v = std::clamp( v, minimum_, maximum_ );
    }
    return v;
}

void NumberField::set_value( double value )
{
    const double v = fixed( value );
    if( v == value_ ) {
        return;
    }
    value_ = v;
    if( callback_ != nullptr ) {
        callback_( context_, *this, value_ );
    }
}

double NumberField::one_drag() const noexcept
{
    if( drag_step_ > 0.0 ) {
        return drag_step_;
    }
    return step_ > 0.0 ? step_ : ( maximum_ - minimum_ ) / 200.0;
}

std::string NumberField::text() const
{
    if( editing_ && !typed_.empty() ) {
        return typed_;
    }
    int decimals = decimals_;
    if( decimals < 0 ) {
        decimals = 2;
        if( step_ > 0.0 ) {
            // As many as the step has: 1 → 0, 0.5 → 1, 0.25 → 2 (six at most).
            decimals = 0;
            double scaled = step_;
            while( decimals < 6 && std::abs( scaled - std::round( scaled ) ) > 1e-9 ) {
                scaled *= 10.0;
                ++decimals;
            }
        }
    }
    return std::format( "{:.{}f}", value_, decimals );
}

void NumberField::set_on_change( ChangeCallback callback, void *context ) noexcept
{
    callback_ = callback;
    context_ = context;
}

void NumberField::set_style( std::string style )
{
    style_ = std::move( style );
    invalidate_layout();
}

Size NumberField::minimum_size( Painter &, const Skin &skin ) const
{
    const NumberFieldStyle &style = skin.number_field_style( style_ );
    return { ( style.step_width * 2.0F ) + style.value_width,
             std::max( style.minimum_height, skin.minimum_touch_size ) };
}

Size NumberField::preferred_size( Painter &painter, const Skin &skin ) const
{
    const NumberFieldStyle &style = skin.number_field_style( style_ );
    // Room for the widest of its ends, so stepping does not move what is beside it.
    const auto width_of = [&]( double v ) {
        return painter.measure_text( std::format( "{:.2f}", v ), style.font.get() ).width;
    };
    const float text = std::max( width_of( minimum_ ), width_of( maximum_ ) ) + 16.0F;
    return { ( style.step_width * 2.0F ) + std::max( style.value_width, text ),
             std::max( style.minimum_height, skin.minimum_touch_size ) };
}

void NumberField::layout( Painter &painter, const Skin &skin )
{
    step_width_ = std::min( skin.number_field_style( style_ ).step_width, width() / 3.0F );
    Widget::layout( painter, skin );
}

NumberField::Part NumberField::part_at( float x, float y ) const noexcept
{
    if( !contains( x, y ) ) {
        return Part::none;
    }
    if( x < step_width_ ) {
        return Part::minus;
    }
    if( x >= width() - step_width_ ) {
        return Part::plus;
    }
    return Part::value;
}

void NumberField::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const NumberFieldStyle &style = skin.number_field_style( style_ );
    const float sw = step_width_;
    const Rectangle minus{ x, y, sw, height() };
    const Rectangle plus{ x + width() - sw, y, sw, height() };
    const Rectangle middle{ x + sw, y, std::max( 0.0F, width() - ( sw * 2.0F ) ), height() };

    const DrawablePtr &back = !enabled()                  ? style.disabled
                              : ( editing_ || dragging_ ) ? style.active
                                                          : style.normal;
    if( back ) {
        back->draw( painter, middle );
    }
    const auto step_box = [&]( const Rectangle &r, Part part, std::string_view sign ) {
        const DrawablePtr &b = pressed_ == part ? style.step_pressed : style.step;
        if( b ) {
            b->draw( painter, r );
        }
        const Size s = painter.measure_text( sign, style.font.get() );
        painter.draw_text( sign, r.x + ( ( r.width - s.width ) * 0.5F ),
                           r.y + ( ( r.height - s.height ) * 0.5F ), style.font.get(),
                           enabled() ? style.step_text : style.muted_text );
    };
    step_box( minus, Part::minus, "-" );
    step_box( plus, Part::plus, "+" );

    // Typing: what is typed, or the value it had, muted, until something is.
    const bool placeholder = editing_ && typed_.empty();
    const std::string shown = text();
    const Size size = painter.measure_text( shown, style.font.get() );
    const float tx = middle.x + ( ( middle.width - size.width ) * 0.5F );
    const float ty = middle.y + ( ( middle.height - size.height ) * 0.5F );
    painter.push_clip( middle );
    painter.draw_text( shown, tx, ty, style.font.get(),
                       !enabled() || placeholder ? style.muted_text : style.text );
    if( editing_ ) {
        const float caret = placeholder ? tx : tx + size.width;
        painter.fill_rectangle( { caret + 1.0F, ty, 2.0F, size.height }, style.cursor );
    }
    painter.pop_clip();
    if( focused_ && !editing_ && focus_visible( *this ) ) {
        painter.stroke_rectangle( { x, y, width(), height() }, skin.accent, 2.0F );
    }
}

bool NumberField::keeps_drag( float dx, float dy ) const noexcept
{
    return pressed_ == Part::value && std::abs( dx ) > std::abs( dy );
}

bool NumberField::pointer_event( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    if( event.action == PointerAction::down ) {
        if( !contains( event.x, event.y ) ) {
            return false;
        }
        if( finger_ && *finger_ != event.pointer_id ) {
            // A second finger: a drag goes finer, from here.
            second_finger_ = event.pointer_id;
            drag_from_ = value_;
            down_x_ = last_x_;
            return true;
        }
        finger_ = event.pointer_id;
        pressed_ = part_at( event.x, event.y );
        down_x_ = event.x;
        last_x_ = event.x;
        drag_from_ = value_;
        dragging_ = false;
        return true;
    }
    if( second_finger_ && *second_finger_ == event.pointer_id ) {
        if( event.action != PointerAction::move ) {
            second_finger_.reset();
            drag_from_ = value_;
            down_x_ = last_x_;
        }
        return true;
    }
    if( !finger_ || *finger_ != event.pointer_id ) {
        return false;
    }
    last_x_ = event.x;
    if( event.action == PointerAction::move ) {
        const float moved = event.x - down_x_;
        if( pressed_ == Part::value && !dragging_ && std::abs( moved ) > drag_slop ) {
            dragging_ = true;
            if( editing_ ) {
                finish_editing( true );
            }
        }
        if( dragging_ ) {
            const double fine = second_finger_ ? 0.1 : 1.0;
            const double steps = std::trunc( static_cast<double>( moved ) / drag_slop );
            set_value( drag_from_ + ( steps * one_drag() * fine ) );
        }
        return true;
    }
    const Part pressed = pressed_;
    const bool dragged = dragging_;
    finger_.reset();
    second_finger_.reset();
    pressed_ = Part::none;
    dragging_ = false;
    if( event.action != PointerAction::up || part_at( event.x, event.y ) != pressed ) {
        return true;
    }
    if( pressed == Part::minus ) {
        set_value( value_ - one_step() );
    } else if( pressed == Part::plus ) {
        set_value( value_ + one_step() );
    } else if( pressed == Part::value && !dragged && !editing_ ) {
        start_editing();
    }
    return true;
}

void NumberField::start_editing()
{
    editing_ = true;
    typed_.clear();
    if( TextInputHost *host = text_input_host_of( *this ) ) {
        host->text_input_changed( *this );
    }
}

void NumberField::finish_editing( bool keep )
{
    if( !editing_ ) {
        return;
    }
    if( keep && !typed_.empty() ) {
        char *end = nullptr;
        const double typed = std::strtod( typed_.c_str(), &end );
        if( end != nullptr && *end == '\0' && std::isfinite( typed ) ) {
            set_value( typed );
        }
    }
    editing_ = false;
    typed_.clear();
    if( TextInputHost *host = text_input_host_of( *this ) ) {
        host->text_input_changed( *this );
    }
}

bool NumberField::text_input( std::string_view text )
{
    if( !editing_ ) {
        return false;
    }
    for( const char c : text ) {
        if( ( c >= '0' && c <= '9' ) || c == '.' || c == '-' || c == '+' || c == 'e' ) {
            typed_ += c;
        } else if( c == ',' ) {
            typed_ += '.'; // a decimal comma
        }
    }
    return true;
}

bool NumberField::key_down( app::Key key, app::KeyModifiers )
{
    if( !enabled() ) {
        return false;
    }
    if( editing_ ) {
        switch( key ) {
            case app::Key::backspace:
                if( !typed_.empty() ) {
                    typed_.pop_back();
                }
                return true;
            case app::Key::enter:
                finish_editing( true );
                return true;
            case app::Key::escape:
                finish_editing( false );
                return true;
            default:
                return key != app::Key::tab; // the keys are the typing's; Tab moves on
        }
    }
    switch( key ) {
        case app::Key::left:
            set_value( value_ - one_step() );
            return true;
        case app::Key::right:
            set_value( value_ + one_step() );
            return true;
        case app::Key::enter:
            start_editing();
            return true;
        default:
            return false;
    }
}

void NumberField::focus_changed( bool focused )
{
    focused_ = focused;
    if( !focused ) {
        finish_editing( true );
    }
}

bool NumberField::focusable() const noexcept
{
    return enabled();
}

} // namespace sq::gui
