// CellView: a grid of character cells shown at a font size that follows the
// UI's zoom, pinched bigger or smaller (docs/design/cell-view.md at the
// repository's root).

module sq.code;

import std;

namespace sq::code
{

void CellView::set_glyphs( CodeGlyphs *glyphs, float pixels_per_unit ) noexcept
{
    glyphs_ = glyphs;
    if( std::isfinite( pixels_per_unit ) && pixels_per_unit > 0.0F ) {
        pixels_per_unit_ = pixels_per_unit;
    }
    prepared_ = 0;
    invalidate_layout();
}

void CellView::set_font_size( float units ) noexcept
{
    if( !std::isfinite( units ) ) {
        return;
    }
    const float size = std::clamp( units, least_font, most_font );
    if( size != font_size_ ) {
        font_size_ = size;
        invalidate_layout();
    }
}

void CellView::set_rows( CellRows rows ) noexcept
{
    rows_ = rows;
    rows_changed_ = true;
    request_frame();
}

void CellView::set_cursor( CellCursor cursor ) noexcept
{
    cursor_ = cursor;
    request_frame();
}

std::uint16_t CellView::columns_that_fit() const noexcept
{
    const float w = cell_width();
    if( w <= 0.0F ) {
        return 1;
    }
    return static_cast<std::uint16_t>( std::clamp( std::floor( width() / w ), 1.0F, 1000.0F ) );
}

std::uint16_t CellView::rows_that_fit() const noexcept
{
    const float h = cell_height();
    if( h <= 0.0F ) {
        return 1;
    }
    return static_cast<std::uint16_t>( std::clamp( std::floor( height() / h ), 1.0F, 1000.0F ) );
}

void CellView::prepare_font() noexcept
{
    const auto pixels = static_cast<std::uint16_t>(
        std::clamp( std::lround( font_size_ * pixels_per_unit_ ), 4L, 512L ) );
    if( glyphs_ != nullptr && pixels != prepared_ && glyphs_->prepare( pixels ) ) {
        prepared_ = pixels;
        const font::FontMetrics metrics = glyphs_->metrics();
        if( metrics.cell_width > 0 && metrics.cell_height > 0 ) {
            base_w_ = static_cast<float>( metrics.cell_width ) / pixels_per_unit_;
            base_h_ = static_cast<float>( metrics.cell_height ) / pixels_per_unit_;
        }
        rows_changed_ = true;
    }
}

gui::Size CellView::preferred_size( gui::Painter &, const gui::Skin & ) const
{
    return { base_w_ * 80.0F, base_h_ * 24.0F };
}

void CellView::layout( gui::Painter &painter, const gui::Skin &skin )
{
    prepare_font();
    Widget::layout( painter, skin );
}

void CellView::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    prepare_font();
    if( rows_changed_ && glyphs_ != nullptr && prepared_ != 0 ) {
        rows_changed_ = false;
        prepare_cells( *glyphs_, rows_ );
    }
}

void CellView::paint( gui::Painter &painter, const gui::Skin &skin, float x, float y ) const
{
    const gui::CodeStyle &style = skin.code_style( "default" );
    const graphics::Color ground = style.background;
    painter.fill_rectangle( { x, y, width(), height() }, ground );
    if( glyphs_ == nullptr || prepared_ == 0 ) {
        return;
    }
    CellPlace place;
    // The grid's corner on whole pixels, so every glyph lands on them.
    place.x = std::round( x * pixels_per_unit_ ) / pixels_per_unit_;
    place.y = std::round( y * pixels_per_unit_ ) / pixels_per_unit_;
    place.cell_width = cell_width();
    place.cell_height = cell_height();
    place.scale = pixels_per_unit_ / zoom_;
    place.foreground = style.text;
    place.background = ground;
    place.cursor = style.caret;
    painter.push_clip( { x, y, width(), height() } );
    paint_cells( painter, *glyphs_, rows_, place, cursor_ );
    painter.pop_clip();
}

bool CellView::pinch( const gui::PinchEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    switch( event.phase ) {
        case gui::PinchPhase::begin:
            zoom_ = 1.0F;
            return true;
        case gui::PinchPhase::change:
            // Drawn bigger or smaller from the glyphs it has: no new font
            // until the fingers lift, so it follows them every frame.
            zoom_ = std::clamp( event.scale, least_font / font_size_, most_font / font_size_ );
            request_frame();
            return true;
        case gui::PinchPhase::end: {
            const float size = std::clamp( font_size_ * zoom_, least_font, most_font );
            zoom_ = 1.0F;
            if( size != font_size_ ) {
                set_font_size( size );
                if( zoomed_ != nullptr ) {
                    zoomed_( zoomed_context_, size );
                }
            }
            invalidate_layout();
            return true;
        }
    }
    return false;
}

bool CellView::pointer_event( const gui::PointerEvent &event )
{
    if( !enabled() || scrolled_ == nullptr ) {
        return false;
    }
    switch( event.action ) {
        case gui::PointerAction::down:
            drag_pointer_ = event.pointer_id;
            drag_y_ = event.y;
            return true;
        case gui::PointerAction::move: {
            if( !drag_pointer_ || *drag_pointer_ != event.pointer_id ) {
                return false;
            }
            const float h = cell_height();
            if( h <= 0.0F ) {
                return true;
            }
            // Whole rows only; the rest waits for the finger to go on.
            const auto rows = static_cast<int>( ( event.y - drag_y_ ) / h );
            if( rows != 0 ) {
                drag_y_ += static_cast<float>( rows ) * h;
                scrolled_( scrolled_context_, rows );
                request_frame();
            }
            return true;
        }
        case gui::PointerAction::up:
        case gui::PointerAction::cancel:
            if( !drag_pointer_ || *drag_pointer_ != event.pointer_id ) {
                return false;
            }
            drag_pointer_.reset();
            return true;
    }
    return false;
}

bool CellView::keeps_drag( float dx, float dy ) const noexcept
{
    return enabled() && scrolled_ != nullptr && std::abs( dy ) >= std::abs( dx );
}

} // namespace sq::code
