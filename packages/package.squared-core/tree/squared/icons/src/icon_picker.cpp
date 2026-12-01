module sq.icons;

namespace sq::icons
{

namespace
{

constexpr float drag_slop = 10.0F;
constexpr float gap = 4.0F;

[[nodiscard]] bool inside( const gui::Rectangle &r, float x, float y ) noexcept
{
    return x >= r.x && y >= r.y && x < r.x + r.width && y < r.y + r.height;
}

} // namespace

IconPicker::IconPicker( IconFont &font )
    : font_( font )
    , sets_( icon_sets() )
{
    search();
}

void IconPicker::set_on_chosen( Chosen chosen, void *context ) noexcept
{
    on_chosen_ = chosen;
    context_ = context;
}

void IconPicker::set_query( std::string_view query )
{
    query_ = query;
    search();
}

void IconPicker::set_set( std::string_view set )
{
    set_ = set;
    search();
}

void IconPicker::search()
{
    shown_ = find_icons( query_, set_, most_shown );
    scroll_ = 0.0F;
}

void IconPicker::choose( std::string_view name )
{
    chosen_ = name;
    for( std::size_t i = 0; i < shown_.size(); ++i ) {
        if( shown_[i].name == name ) {
            const float top = cell_of( i ).y - grid_top() + scroll_;
            scroll_ = std::max( 0.0F, top - ( grid_height() * 0.5F ) + ( cell * 0.5F ) );
            break;
        }
    }
}

std::size_t IconPicker::columns() const noexcept
{
    return std::max<std::size_t>( 1,
                                  static_cast<std::size_t>( ( width() + gap ) / ( cell + gap ) ) );
}

float IconPicker::grid_height() const noexcept
{
    return std::max( 0.0F, height() - grid_top() - row );
}

gui::Rectangle IconPicker::cell_of( std::size_t i ) const noexcept
{
    const std::size_t n = columns();
    const float used = ( static_cast<float>( n ) * ( cell + gap ) ) - gap;
    const float left = std::max( 0.0F, ( width() - used ) * 0.5F );
    const std::size_t line = i / n; // whole rows
    return { left + ( static_cast<float>( i % n ) * ( cell + gap ) ),
             grid_top() + ( static_cast<float>( line ) * ( cell + gap ) ) - scroll_, cell, cell };
}

gui::Rectangle IconPicker::chip_of( std::size_t i ) const noexcept
{
    // As wide as there is room for all of them, a row.
    const float n = static_cast<float>( sets_.size() + 1 );
    const float w = std::max( 0.0F, ( width() - ( gap * ( n - 1.0F ) ) ) / n );
    return { static_cast<float>( i ) * ( w + gap ), row + gap, w, row - ( gap * 2.0F ) };
}

std::optional<std::size_t> IconPicker::cell_at( float x, float y ) const noexcept
{
    if( y < grid_top() || y >= grid_top() + grid_height() ) {
        return std::nullopt;
    }
    for( std::size_t i = 0; i < shown_.size(); ++i ) {
        if( inside( cell_of( i ), x, y ) ) {
            return i;
        }
    }
    return std::nullopt;
}

gui::Size IconPicker::preferred_size( gui::Painter &, const gui::Skin & ) const
{
    return { ( cell + gap ) * 6.0F, ( row * 3.0F ) + ( ( cell + gap ) * 5.0F ) };
}

void IconPicker::paint( gui::Painter &painter, const gui::Skin &skin, float x, float y ) const
{
    painter.fill_rectangle( { x, y, width(), height() }, skin.surface );
    // The search: what is typed, or what to type.
    painter.fill_rectangle( { x, y, width(), row - gap }, skin.control );
    const std::string said = query_.empty() ? std::string( "search icons" ) : query_ + "_";
    painter.draw_text( said, x + 12.0F, y + 12.0F, query_.empty() ? skin.muted_text : skin.text );
    const std::string count =
        std::to_string( shown_.size() ) + ( shown_.size() >= most_shown ? "+" : "" );
    painter.draw_text( count, x + width() - painter.measure_text( count ).width - 12.0F, y + 12.0F,
                       skin.muted_text );
    // The sets.
    for( std::size_t i = 0; i <= sets_.size(); ++i ) {
        const gui::Rectangle r = chip_of( i );
        const std::string_view label = i == 0 ? std::string_view( "All" ) : sets_[i - 1];
        const bool on = i == 0 ? set_.empty() : set_ == sets_[i - 1];
        painter.fill_rectangle( { x + r.x, y + r.y, r.width, r.height },
                                on ? skin.accent : skin.control );
        const gui::Size size = painter.measure_text( label );
        painter.draw_text( label, x + r.x + ( ( r.width - size.width ) * 0.5F ),
                           y + r.y + ( ( r.height - size.height ) * 0.5F ),
                           on ? skin.surface : skin.text );
    }
    // The icons, clipped to the grid.
    painter.push_clip( { x, y + grid_top(), width(), grid_height() } );
    for( std::size_t i = 0; i < shown_.size(); ++i ) {
        const gui::Rectangle r = cell_of( i );
        if( r.y + r.height < grid_top() || r.y > grid_top() + grid_height() ) {
            continue;
        }
        const bool picked = shown_[i].name == chosen_;
        painter.fill_rectangle( { x + r.x, y + r.y, r.width, r.height },
                                picked ? skin.accent : skin.control );
        // One drawable a codepoint, made the first time it is shown.
        const char32_t code = shown_[i].code;
        auto found =
            std::ranges::find( drawables_, code, &std::pair<char32_t, gui::DrawablePtr>::first );
        if( found == drawables_.end() ) {
            drawables_.emplace_back( code, font_.glyph( code, cell ) );
            found = drawables_.end() - 1;
        }
        const float inset = cell * 0.2F;
        found->second->draw( painter,
                             { x + r.x + inset, y + r.y + inset, r.width - ( inset * 2.0F ),
                               r.height - ( inset * 2.0F ) },
                             picked ? skin.surface : skin.text );
    }
    painter.pop_clip();
    // The one chosen.
    const float bottom = y + height() - row;
    painter.fill_rectangle( { x, bottom, width(), row }, skin.control );
    painter.draw_text( chosen_.empty() ? std::string( "tap an icon" ) : chosen_, x + 12.0F,
                       bottom + 12.0F, chosen_.empty() ? skin.muted_text : skin.accent );
}

bool IconPicker::pointer_event( const gui::PointerEvent &event )
{
    using gui::PointerAction;
    switch( event.action ) {
        case PointerAction::down:
            pressed_ = true;
            dragged_ = false;
            press_x_ = event.x;
            press_y_ = last_y_ = event.y;
            return true;
        case PointerAction::move:
            if( !pressed_ ) {
                return false;
            }
            if( std::abs( event.y - press_y_ ) > drag_slop ||
                std::abs( event.x - press_x_ ) > drag_slop ) {
                dragged_ = true;
            }
            if( dragged_ && press_y_ >= grid_top() ) {
                const std::size_t rows = ( shown_.size() + columns() - 1 ) / columns();
                const float most = std::max( 0.0F, ( static_cast<float>( rows ) * ( cell + gap ) ) -
                                                       grid_height() );
                scroll_ = std::clamp( scroll_ - ( event.y - last_y_ ), 0.0F, most );
            }
            last_y_ = event.y;
            return true;
        case PointerAction::up: {
            const bool tap = pressed_ && !dragged_;
            pressed_ = false;
            if( !tap ) {
                return true;
            }
            for( std::size_t i = 0; i <= sets_.size(); ++i ) {
                if( inside( chip_of( i ), event.x, event.y ) ) {
                    set_set( i == 0 ? std::string_view{} : sets_[i - 1] );
                    return true;
                }
            }
            if( const std::optional<std::size_t> i = cell_at( event.x, event.y ) ) {
                chosen_ = shown_[*i].name;
                if( on_chosen_ != nullptr ) {
                    on_chosen_( context_, chosen_ );
                }
            }
            return true;
        }
        case PointerAction::cancel:
            pressed_ = false;
            return true;
    }
    return false;
}

bool IconPicker::text_input( std::string_view text )
{
    query_ += text;
    search();
    return true;
}

bool IconPicker::key_down( app::Key key, app::KeyModifiers )
{
    if( key == app::Key::backspace && !query_.empty() ) {
        // A whole character back, not a byte of one.
        std::size_t cut = query_.size() - 1;
        while( cut > 0 && ( static_cast<unsigned char>( query_[cut] ) & 0xC0U ) == 0x80U ) {
            --cut;
        }
        query_.erase( cut );
        search();
        return true;
    }
    return false;
}

} // namespace sq::icons
