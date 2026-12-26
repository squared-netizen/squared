module sq.gui;

import sq.app;
import std;

namespace sq::gui
{

using namespace detail;

namespace
{

/// FNV-1a over 64 bits: what a row's and the frame's drawing depend on.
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
        void mix( std::string_view text ) noexcept
        {
            for( const char c : text ) {
                value_ = ( value_ ^ static_cast<unsigned char>( c ) ) * prime;
            }
            mix( std::uint64_t{ text.size() } );
        }
        [[nodiscard]] std::uint64_t value() const noexcept { return value_ | 1U; } // never 0

    private:
        static constexpr std::uint64_t prime = 1099511628211ULL;
        std::uint64_t value_ = 14695981039346656037ULL;
};

} // namespace

// TreeModel: what a model need not answer.

void TreeModel::activated( Tree &, std::uint64_t )
{}
void TreeModel::toggled( Tree &, std::uint64_t, bool )
{}
void TreeModel::selected( Tree &, std::uint64_t )
{}
void TreeModel::held( Tree &, std::uint64_t, float, float )
{}

void TreeChildren::add( std::uint64_t id, std::string_view text, TreeItem item )
{
    add( id, text, item, {} );
}

void TreeChildren::add( std::uint64_t id, std::string_view text, TreeItem item,
                        std::string_view detail )
{
    if( tree_ == nullptr || !tree_->loading_ || id == TreeModel::root ) {
        return; // outside children(), or the root's id: not a row
    }
    tree_->append( id, text, item, depth_, detail );
    ++count_;
}

Tree::Tree( TreeModel *model )
{
    set_model( model );
}

Tree::~Tree() = default;

void Tree::set_model( TreeModel *model )
{
    if( loading_ ) {
        return;
    }
    model_ = model;
    rows_.clear();
    text_.clear();
    garbage_ = 0;
    selected_row_ = no_row;
    selected_id_ = 0;
    pressed_row_ = no_row;
    scroll_ = 0.0F;
    if( model_ != nullptr ) {
        static_cast<void>( load( 0, TreeModel::root, 0 ) );
    }
    invalidate_layout();
}

void Tree::set_style( std::string style )
{
    style_ = std::move( style );
    invalidate_layout();
}

std::uint16_t Tree::add_icon( DrawablePtr icon )
{
    if( icons_.size() >= std::numeric_limits<std::uint16_t>::max() ) {
        return 0;
    }
    icons_.push_back( std::move( icon ) );
    return static_cast<std::uint16_t>( icons_.size() );
}

void Tree::append( std::uint64_t id, std::string_view text, const TreeItem &item,
                   std::uint16_t depth, std::string_view detail )
{
    if( rows_.size() >= no_row - 1 ) {
        return;
    }
    const std::string_view kept = cut_text( text, std::numeric_limits<std::uint16_t>::max() );
    const std::string_view more = cut_text( detail, std::numeric_limits<std::uint16_t>::max() );
    Row row;
    row.id = id;
    row.depth = depth;
    row.icon = item.icon;
    row.open_icon = item.open_icon;
    if( text_.size() + kept.size() + more.size() <= std::numeric_limits<std::uint32_t>::max() ) {
        row.text = static_cast<std::uint32_t>( text_.size() );
        row.length = static_cast<std::uint16_t>( kept.size() );
        row.detail = static_cast<std::uint16_t>( more.size() );
        text_.append( kept );
        text_.append( more );
    }
    if( item.branch ) {
        row.flags |= branch_flag;
        // Opened once it is in place (load): itself, or kept open by a reload.
        if( item.open || std::binary_search( reopen_.begin(), reopen_.end(), id ) ) {
            row.flags |= open_flag;
        }
    }
    rows_.push_back( row );
}

std::size_t Tree::load( std::size_t at, std::uint64_t parent, std::uint16_t depth )
{
    if( model_ == nullptr ) {
        return 0;
    }
    const std::size_t before = rows_.size();
    loading_ = true;
    TreeChildren out( *this, depth );
    model_->children( *this, parent, out );
    loading_ = false;
    const std::size_t added = rows_.size() - before;
    // Added at the end: moved to just after their parent, in one pass.
    std::rotate( rows_.begin() + static_cast<std::ptrdiff_t>( at ),
                 rows_.begin() + static_cast<std::ptrdiff_t>( before ), rows_.end() );
    // Those to open at once, opened: each puts its rows after itself.
    std::size_t row = at;
    std::size_t end = at + added;
    while( row < end ) {
        if( ( rows_[row].flags & open_flag ) != 0U ) {
            rows_[row].flags &= static_cast<std::uint8_t>( ~open_flag );
            const std::size_t inside = open_at( row );
            end += inside;
            row += 1 + inside;
        } else {
            ++row;
        }
    }
    return end - at;
}

std::size_t Tree::open_at( std::size_t row )
{
    Row &shut = rows_[row];
    if( ( shut.flags & branch_flag ) == 0U || ( shut.flags & open_flag ) != 0U ||
        shut.depth >= max_depth ) {
        return 0;
    }
    shut.flags |= open_flag;
    const std::uint64_t id = shut.id;
    const auto depth = static_cast<std::uint16_t>( shut.depth + 1 );
    return load( row + 1, id, depth ); // `shut` may have moved: not used after
}

std::size_t Tree::end_of( std::size_t row ) const noexcept
{
    const std::uint16_t depth = rows_[row].depth;
    std::size_t end = row + 1;
    while( end < rows_.size() && rows_[end].depth > depth ) {
        ++end;
    }
    return end;
}

void Tree::close_at( std::size_t row )
{
    const std::size_t end = end_of( row );
    if( selected_row_ != no_row && selected_row_ > row && selected_row_ < end ) {
        // The chosen row goes: its branch is chosen instead.
        selected_row_ = static_cast<std::uint32_t>( row );
        selected_id_ = rows_[row].id;
    }
    erase_rows( row + 1, end );
    rows_[row].flags &= static_cast<std::uint8_t>( ~open_flag );
}

void Tree::erase_rows( std::size_t first, std::size_t last )
{
    for( std::size_t row = first; row < last; ++row ) {
        garbage_ += std::size_t{ rows_[row].length } + rows_[row].detail;
    }
    rows_.erase( rows_.begin() + static_cast<std::ptrdiff_t>( first ),
                 rows_.begin() + static_cast<std::ptrdiff_t>( last ) );
    if( garbage_ > 4096 && garbage_ * 2 > text_.size() ) {
        compact_text();
    }
}

void Tree::compact_text()
{
    std::string kept;
    kept.reserve( text_.size() - garbage_ );
    for( Row &row : rows_ ) {
        const auto at = static_cast<std::uint32_t>( kept.size() );
        kept.append( text_, row.text, std::size_t{ row.length } + row.detail );
        row.text = at;
    }
    text_ = std::move( kept );
    garbage_ = 0;
}

void Tree::find_selected() noexcept
{
    if( selected_row_ == no_row ) {
        return;
    }
    selected_row_ = row_of( selected_id_ );
    if( selected_row_ == no_row ) {
        selected_id_ = 0;
    }
}

void Tree::changed_rows()
{
    find_selected();
    pressed_row_ = no_row; // its index may be another row's now
    invalidate_layout();   // its preferred height, and the scroll kept inside the rows
}

void Tree::reload()
{
    reload( TreeModel::root );
}

void Tree::reload( std::uint64_t id )
{
    if( loading_ || model_ == nullptr ) {
        return;
    }
    std::size_t first = 0;
    std::size_t last = rows_.size();
    std::uint32_t row = no_row;
    if( id != TreeModel::root ) {
        row = row_of( id );
        if( row == no_row || ( rows_[row].flags & open_flag ) == 0U ) {
            return;
        }
        first = std::size_t{ row } + 1;
        last = end_of( row );
    }
    // The branches open under it, opened again as they come back.
    reopen_.clear();
    for( std::size_t r = first; r < last; ++r ) {
        if( ( rows_[r].flags & open_flag ) != 0U ) {
            reopen_.push_back( rows_[r].id );
        }
    }
    std::sort( reopen_.begin(), reopen_.end() );
    erase_rows( first, last );
    if( row == no_row ) {
        static_cast<void>( load( 0, TreeModel::root, 0 ) );
    } else {
        rows_[row].flags &= static_cast<std::uint8_t>( ~open_flag );
        static_cast<void>( open_at( row ) );
    }
    reopen_.clear();
    changed_rows(); // the chosen row found again by its id, if it came back
}

bool Tree::expand( std::uint64_t id )
{
    const std::uint32_t row = row_of( id );
    if( loading_ || row == no_row || ( rows_[row].flags & branch_flag ) == 0U ||
        ( rows_[row].flags & open_flag ) != 0U || rows_[row].depth >= max_depth ) {
        return false;
    }
    static_cast<void>( open_at( row ) );
    changed_rows();
    if( model_ != nullptr ) {
        model_->toggled( *this, id, true );
    }
    return true;
}

bool Tree::collapse( std::uint64_t id )
{
    const std::uint32_t row = row_of( id );
    if( loading_ || row == no_row || ( rows_[row].flags & open_flag ) == 0U ) {
        return false;
    }
    close_at( row );
    changed_rows();
    if( model_ != nullptr ) {
        model_->toggled( *this, id, false );
    }
    return true;
}

bool Tree::toggle( std::uint64_t id )
{
    return is_open( id ) ? collapse( id ) : expand( id );
}

bool Tree::reveal( std::span<const std::uint64_t> path )
{
    if( path.empty() ) {
        return false;
    }
    for( std::size_t i = 0; i + 1 < path.size(); ++i ) {
        if( !is_open( path[i] ) && !expand( path[i] ) ) {
            return false;
        }
    }
    return select( path.back() );
}

bool Tree::select( std::uint64_t id )
{
    const std::uint32_t row = row_of( id );
    if( row == no_row ) {
        return false;
    }
    choose( row, false );
    return true;
}

void Tree::clear_selection() noexcept
{
    selected_row_ = no_row;
    selected_id_ = 0;
}

std::uint64_t Tree::selected() const noexcept
{
    return selected_row_ == no_row ? 0 : selected_id_;
}

void Tree::choose( std::uint32_t row, bool tell )
{
    if( row >= rows_.size() ) {
        return;
    }
    const bool other = row != selected_row_;
    selected_row_ = row;
    selected_id_ = rows_[row].id;
    if( row_height_ > 0.0F ) {
        scroll_to_row( row );
    } else {
        reveal_ = true; // at its first layout, once a row's height is known
    }
    if( tell && other && model_ != nullptr ) {
        model_->selected( *this, selected_id_ );
    }
}

bool Tree::move_selection( std::int64_t by )
{
    if( rows_.empty() ) {
        return false;
    }
    const auto last = static_cast<std::int64_t>( rows_.size() ) - 1;
    std::int64_t from = static_cast<std::int64_t>( selected_row_ );
    if( selected_row_ == no_row ) {
        from = by > 0 ? -1 : last + 1; // none chosen: from before the first, or after the last
    }
    const auto to = static_cast<std::uint32_t>( std::clamp( from + by, std::int64_t{ 0 }, last ) );
    if( to == selected_row_ ) {
        return false;
    }
    choose( to, true );
    return true;
}

void Tree::activate( std::uint32_t row )
{
    if( row >= rows_.size() ) {
        return;
    }
    const std::uint64_t id = rows_[row].id;
    if( ( rows_[row].flags & branch_flag ) != 0U ) {
        static_cast<void>( toggle( id ) );
    } else if( model_ != nullptr ) {
        model_->activated( *this, id );
    }
}

void Tree::tap( std::uint32_t row )
{
    choose( row, true );
    // The model may have changed the rows when told: the row found again.
    const std::uint32_t now = row_of( selected_id_ );
    if( now != no_row ) {
        activate( now );
    }
}

bool Tree::go_left()
{
    if( selected_row_ == no_row ) {
        return move_selection( 1 );
    }
    const Row &row = rows_[selected_row_];
    if( ( row.flags & open_flag ) != 0U ) {
        return collapse( row.id );
    }
    for( std::uint32_t r = selected_row_; r-- > 0; ) {
        if( rows_[r].depth < row.depth ) {
            choose( r, true ); // its parent
            return true;
        }
    }
    return false; // a shut row at the top level: the key is another's
}

bool Tree::go_right()
{
    if( selected_row_ == no_row ) {
        return move_selection( 1 );
    }
    const Row &row = rows_[selected_row_];
    if( ( row.flags & branch_flag ) == 0U ) {
        return false; // a leaf: the key is another's
    }
    if( ( row.flags & open_flag ) == 0U ) {
        return expand( row.id );
    }
    const std::uint32_t next = selected_row_ + 1;
    if( next < rows_.size() && rows_[next].depth > row.depth ) {
        choose( next, true ); // its first child
        return true;
    }
    return false;
}

bool Tree::is_open( std::uint64_t id ) const noexcept
{
    const std::uint32_t row = row_of( id );
    return row != no_row && ( rows_[row].flags & open_flag ) != 0U;
}

std::uint32_t Tree::row_of( std::uint64_t id ) const noexcept
{
    // The row chosen is asked for most: looked at first.
    if( selected_row_ < rows_.size() && rows_[selected_row_].id == id ) {
        return selected_row_;
    }
    const auto found =
        std::find_if( rows_.begin(), rows_.end(), [id]( const Row &row ) { return row.id == id; } );
    return found == rows_.end() ? no_row : static_cast<std::uint32_t>( found - rows_.begin() );
}

std::uint64_t Tree::id_at( std::uint32_t row ) const noexcept
{
    return row < rows_.size() ? rows_[row].id : 0;
}

std::string_view Tree::text_at( std::uint32_t row ) const noexcept
{
    if( row >= rows_.size() ) {
        return {};
    }
    return std::string_view( text_ ).substr( rows_[row].text, rows_[row].length );
}

std::string_view Tree::detail_at( std::uint32_t row ) const noexcept
{
    if( row >= rows_.size() ) {
        return {};
    }
    return std::string_view( text_ ).substr( rows_[row].text + rows_[row].length,
                                             rows_[row].detail );
}

void Tree::set_detail_lines( bool on )
{
    if( detail_lines_ != on ) {
        detail_lines_ = on;
        invalidate_layout();
    }
}

std::uint16_t Tree::depth_at( std::uint32_t row ) const noexcept
{
    return row < rows_.size() ? rows_[row].depth : 0;
}

bool Tree::branch_at( std::uint32_t row ) const noexcept
{
    return row < rows_.size() && ( rows_[row].flags & branch_flag ) != 0U;
}

std::uint32_t Tree::row_at( float y ) const noexcept
{
    if( row_height_ <= 0.0F || y < 0.0F || y >= height() ) {
        return no_row;
    }
    const auto row = static_cast<std::uint64_t>( ( y + scroll_ ) / row_height_ );
    return row < rows_.size() ? static_cast<std::uint32_t>( row ) : no_row;
}

float Tree::most_scroll() const noexcept
{
    return std::max( 0.0F, ( static_cast<float>( rows_.size() ) * row_height_ ) - height() );
}

void Tree::set_scroll_y( float offset ) noexcept
{
    scroll_ = std::clamp( offset, 0.0F, most_scroll() );
}

void Tree::scroll_to_row( std::uint32_t row ) noexcept
{
    if( row >= rows_.size() || row_height_ <= 0.0F ) {
        return;
    }
    const float top = static_cast<float>( row ) * row_height_;
    if( top < scroll_ ) {
        set_scroll_y( top );
    } else if( top + row_height_ > scroll_ + height() ) {
        set_scroll_y( top + row_height_ - height() );
    }
}

void Tree::scroll_by( float delta ) noexcept
{
    const float was = scroll_;
    set_scroll_y( scroll_ + delta );
    float left = delta - ( scroll_ - was );
    if( left != 0.0F ) {
        // At its end: the panes around it scroll on, and move the tree (and
        // the finger's place in it) as far the other way.
        float across = 0.0F;
        ScrollPane::scroll_outer( *this, across, left );
        last_y_ += left;
    }
}

std::uint32_t Tree::first_row() const noexcept
{
    return row_height_ > 0.0F ? static_cast<std::uint32_t>( scroll_ / row_height_ ) : 0;
}

std::uint32_t Tree::rows_on_screen() const noexcept
{
    if( row_height_ <= 0.0F || height() <= 0.0F || rows_.empty() ) {
        return 0;
    }
    const std::uint32_t first = first_row();
    if( first >= rows_.size() ) {
        return 0;
    }
    // The first may show only its lower part: one more at the foot.
    const float below = scroll_ - ( static_cast<float>( first ) * row_height_ );
    const auto fit = static_cast<std::uint32_t>( std::ceil( ( height() + below ) / row_height_ ) );
    return std::min( fit, static_cast<std::uint32_t>( rows_.size() ) - first );
}

std::size_t Tree::memory_used() const noexcept
{
    return ( rows_.capacity() * sizeof( Row ) ) + text_.capacity() +
           ( icons_.capacity() * sizeof( DrawablePtr ) ) +
           ( reopen_.capacity() * sizeof( std::uint64_t ) ) +
           ( keys_.capacity() * sizeof( std::uint64_t ) );
}

void Tree::set_preferred_rows( std::uint32_t most ) noexcept
{
    if( most != most_rows_ ) {
        most_rows_ = most;
        invalidate_layout();
    }
}

Size Tree::preferred_size( Painter &painter, const Skin &skin ) const
{
    const TreeStyle &style = skin.tree_style( style_ );
    const FontResource *font = style.font.get();
    const float line = painter.measure_text( "M", font ).height;
    const float side = style.icon_size > 0.0F ? style.icon_size : line;
    const float height =
        std::max( { style.row_height, line * ( detail_lines_ ? 2.0F : 1.0F ), side } );
    const float mark = style.expander
                           ? side
                           : std::max( painter.measure_text( style.closed_mark, font ).width,
                                       painter.measure_text( style.open_mark, font ).width );
    float widest = 0.0F;
    const std::size_t looked = std::min<std::size_t>( rows_.size(), 64 );
    for( std::size_t r = 0; r < looked; ++r ) {
        const Row &row = rows_[r];
        float width = ( static_cast<float>( row.depth ) * style.indent ) + mark + style.spacing;
        if( row.icon != 0 ) {
            width += side + style.spacing;
        }
        width += painter.measure_text( text_at( static_cast<std::uint32_t>( r ) ), font ).width;
        widest = std::max( widest, width );
    }
    const auto rows = static_cast<float>(
        std::clamp<std::size_t>( rows_.size(), 1, std::max<std::size_t>( most_rows_, 1 ) ) );
    return { widest + ( 2.0F * style.padding ), height * rows };
}

Size Tree::minimum_size( Painter &painter, const Skin &skin ) const
{
    const TreeStyle &style = skin.tree_style( style_ );
    const float line = painter.measure_text( "M", style.font.get() ).height;
    return { skin.minimum_touch_size, std::max( style.row_height, line ) };
}

void Tree::layout( Painter &painter, const Skin &skin )
{
    skin_ = &skin;
    const TreeStyle &style = skin.tree_style( style_ );
    const FontResource *font = style.font.get();
    line_height_ = painter.measure_text( "M", font ).height;
    icon_side_ = style.icon_size > 0.0F ? style.icon_size : line_height_;
    mark_width_ = style.expander ? icon_side_
                                 : std::max( painter.measure_text( style.closed_mark, font ).width,
                                             painter.measure_text( style.open_mark, font ).width );
    // Two lines when it shows details: the words, then the detail.
    row_height_ = std::max(
        { style.row_height, line_height_ * ( detail_lines_ ? 2.0F : 1.0F ), icon_side_, 1.0F } );
    set_scroll_y( scroll_ );
    if( reveal_ ) {
        reveal_ = false;
        if( selected_row_ != no_row ) {
            scroll_to_row( selected_row_ );
        }
    }
    // changed_part's record of the rows on screen, made here, not as it draws.
    keys_.reserve( static_cast<std::size_t>( std::ceil( height() / row_height_ ) ) + 2 );
}

void Tree::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    const TreeStyle &style = skin.tree_style( style_ );
    const Rectangle bounds = bounds_of( *this, x, y );
    if( style.background ) {
        style.background->draw( painter, bounds );
    }
    const std::uint32_t count = rows_on_screen();
    if( count == 0 ) {
        return;
    }
    const FontResource *font = style.font.get();
    const bool ring = focused_ && focus_visible( *this );
    const std::uint32_t first = first_row();
    painter.push_clip( bounds );
    for( std::uint32_t slot = 0; slot < count; ++slot ) {
        const std::uint32_t index = first + slot;
        const Row &row = rows_[index];
        const float top = y + ( static_cast<float>( index ) * row_height_ ) - scroll_;
        const Rectangle band{ x, top, width(), row_height_ };
        const bool chosen = index == selected_row_;
        if( index == pressed_row_ && !dragging_ && !held_ && style.pressed ) {
            style.pressed->draw( painter, band );
        } else if( chosen && style.selected ) {
            style.selected->draw( painter, band );
        }
        if( style.guide.alpha > 0.0F ) {
            for( std::uint16_t level = 0; level < row.depth; ++level ) {
                const float at = x + style.padding +
                                 ( static_cast<float>( level ) * style.indent ) +
                                 ( mark_width_ * 0.5F );
                painter.fill_rectangle( { std::floor( at ), top, 1.0F, row_height_ }, style.guide );
            }
        }
        float at = x + style.padding + ( static_cast<float>( row.depth ) * style.indent );
        const bool open = ( row.flags & open_flag ) != 0U;
        if( ( row.flags & branch_flag ) != 0U ) {
            const DrawablePtr &mark = open ? style.expander_open : style.expander;
            if( mark ) {
                mark->draw( painter, { at, top + ( ( row_height_ - icon_side_ ) * 0.5F ),
                                       icon_side_, icon_side_ } );
            } else {
                painter.draw_text( open ? style.open_mark : style.closed_mark, at,
                                   top + ( ( row_height_ - line_height_ ) * 0.5F ), font,
                                   style.mark );
            }
        }
        at += mark_width_ + style.spacing;
        const std::uint16_t icon = open && row.open_icon != 0 ? row.open_icon : row.icon;
        if( icon != 0 ) {
            if( icon <= icons_.size() && icons_[icon - 1] ) {
                icons_[icon - 1]->draw(
                    painter,
                    { at, top + ( ( row_height_ - icon_side_ ) * 0.5F ), icon_side_, icon_side_ } );
            }
            at += icon_side_ + style.spacing;
        }
        // A name too long for the row ends with "…", never past the edge.
        const std::string_view words = text_at( index );
        const std::string_view detail = detail_lines_ ? detail_at( index ) : std::string_view{};
        // With a detail line: the words on the upper half, the detail under them.
        const float lines = detail_lines_ ? 2.0F : 1.0F;
        const float line_top = top + ( ( row_height_ - ( line_height_ * lines ) ) * 0.5F );
        const graphics::Color ink = chosen ? style.selected_text : style.text;
        const float room = x + width() - style.padding - at;
        const auto line = [&]( std::string_view text, float at_y, graphics::Color colour ) {
            const std::size_t shown = ellipsis_fit( painter, text, room, font );
            const std::string_view cut = text.substr( 0, shown );
            painter.draw_text( cut, at, at_y, font, colour );
            if( shown < text.size() ) {
                painter.draw_text( "…", at + painter.measure_text( cut, font ).width, at_y, font,
                                   colour );
            }
        };
        line( words, line_top, ink );
        if( !detail.empty() ) {
            line( detail, line_top + line_height_, chosen ? style.selected_text : style.mark );
        }
        if( chosen && ring ) {
            painter.stroke_rectangle( band, skin.accent, 2.0F );
        }
    }
    painter.pop_clip();
}

std::uint64_t Tree::frame_key( const Skin &skin ) const
{
    const TreeStyle &style = skin.tree_style( style_ );
    Hash hash;
    hash.mix( static_cast<const void *>( &style ) );
    hash.mix( static_cast<const void *>( style.background.get() ) );
    hash.mix( static_cast<const void *>( style.selected.get() ) );
    hash.mix( static_cast<const void *>( style.pressed.get() ) );
    hash.mix( static_cast<const void *>( style.expander.get() ) );
    hash.mix( static_cast<const void *>( style.expander_open.get() ) );
    hash.mix( static_cast<const void *>( style.font.get() ) );
    hash.mix( style.text );
    hash.mix( style.selected_text );
    hash.mix( style.mark );
    hash.mix( style.guide );
    hash.mix( style.indent );
    hash.mix( style.padding );
    hash.mix( style.spacing );
    hash.mix( style.closed_mark );
    hash.mix( style.open_mark );
    hash.mix( skin.accent );
    hash.mix( width() );
    hash.mix( height() );
    hash.mix( scroll_ );
    hash.mix( row_height_ );
    hash.mix( line_height_ );
    hash.mix( mark_width_ );
    hash.mix( icon_side_ );
    hash.mix( static_cast<const void *>( icons_.data() ) );
    hash.mix( std::uint64_t{ icons_.size() } );
    hash.mix( std::uint64_t{ focused_ && focus_visible( *this ) } );
    hash.mix( std::uint64_t{ detail_lines_ } );
    return hash.value();
}

std::uint64_t Tree::row_key( std::uint32_t row, std::uint32_t slot ) const noexcept
{
    const Row &shown = rows_[row];
    Hash hash;
    hash.mix( std::uint64_t{ slot } );
    hash.mix( shown.id );
    hash.mix( text_at( row ) );
    hash.mix( detail_at( row ) );
    hash.mix( std::uint64_t{ shown.depth } );
    hash.mix( std::uint64_t{ shown.icon } );
    hash.mix( std::uint64_t{ shown.open_icon } );
    hash.mix( std::uint64_t{ shown.flags } );
    hash.mix( std::uint64_t{ row == selected_row_ } );
    hash.mix( std::uint64_t{ row == pressed_row_ && !dragging_ && !held_ } );
    return hash.value();
}

std::optional<Rectangle> Tree::changed_part()
{
    if( skin_ == nullptr || row_height_ <= 0.0F ) {
        keys_.clear();
        return std::nullopt;
    }
    const std::uint64_t frame = frame_key( *skin_ );
    const bool all = frame != frame_key_;
    frame_key_ = frame;
    const std::uint32_t first = first_row();
    const std::size_t count = rows_on_screen();
    const std::size_t had = keys_.size();
    const float offset = scroll_ - ( static_cast<float>( first ) * row_height_ );
    float top = std::numeric_limits<float>::infinity();
    float bottom = -std::numeric_limits<float>::infinity();
    if( count > had ) {
        keys_.resize( count, 0 ); // within what layout reserved: no allocation
    }
    for( std::size_t slot = 0; slot < keys_.size(); ++slot ) {
        const std::uint64_t key = slot < count
                                      ? row_key( first + static_cast<std::uint32_t>( slot ),
                                                 static_cast<std::uint32_t>( slot ) )
                                      : 0; // a row no longer there
        if( keys_[slot] != key ) {
            const float at = ( static_cast<float>( slot ) * row_height_ ) - offset;
            top = std::min( top, at );
            bottom = std::max( bottom, at + row_height_ );
            keys_[slot] = key;
        }
    }
    keys_.resize( count );
    if( all || !( bottom > top ) ) {
        // What is around the rows changed, or nothing the rows draw did (what
        // changed is not theirs): all of it.
        return std::nullopt;
    }
    top = std::max( top, 0.0F );
    bottom = std::min( bottom, height() );
    return Rectangle{ 0.0F, top, width(), std::max( 0.0F, bottom - top ) };
}

bool Tree::pointer_event( const PointerEvent &event )
{
    if( !enabled() ) {
        return false;
    }
    switch( event.action ) {
        case PointerAction::down:
            pointer_ = event.pointer_id;
            down_x_ = event.x;
            down_y_ = event.y;
            last_y_ = event.y;
            dragging_ = false;
            held_ = false;
            held_for_ = 0.0;
            pressed_row_ = row_at( event.y );
            if( pressed_row_ != no_row ) {
                request_frame_in( hold_seconds ); // held: told without another touch
            }
            return true;
        case PointerAction::move: {
            if( !pointer_ || *pointer_ != event.pointer_id ) {
                return false;
            }
            if( !dragging_ ) {
                const float across = std::abs( event.x - down_x_ );
                const float along = std::abs( event.y - down_y_ );
                if( across <= touch_slop && along <= touch_slop ) {
                    return true; // still a tap, or a hold
                }
                pressed_row_ = no_row; // moved: neither
                if( along <= across || most_scroll() <= 0.0F ) {
                    return true; // across, or nowhere to scroll: nothing
                }
                dragging_ = true;
            }
            const float delta = last_y_ - event.y;
            last_y_ = event.y;
            scroll_by( delta );
            return true;
        }
        case PointerAction::up: {
            if( !pointer_ || *pointer_ != event.pointer_id ) {
                return false;
            }
            const std::uint32_t row = pressed_row_;
            const bool tapped = !dragging_ && !held_ && row != no_row && row_at( event.y ) == row;
            pointer_.reset();
            pressed_row_ = no_row;
            dragging_ = false;
            if( tapped ) {
                tap( row );
            }
            return true;
        }
        case PointerAction::cancel:
            pointer_.reset();
            pressed_row_ = no_row;
            dragging_ = false;
            return false;
    }
    return false;
}

bool Tree::keeps_drag( float dx, float dy ) const noexcept
{
    return enabled() && std::abs( dy ) >= std::abs( dx ) && most_scroll() > 0.0F;
}

void Tree::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    if( !pointer_ || pressed_row_ == no_row || dragging_ || held_ ) {
        return;
    }
    held_for_ += delta_seconds;
    if( held_for_ < hold_seconds ) {
        request_frame_in( hold_seconds - held_for_ );
        return;
    }
    // Held still: the model's, and no tap at its lift.
    held_ = true;
    const std::uint32_t row = pressed_row_;
    pressed_row_ = no_row;
    choose( row, true );
    if( model_ != nullptr && row_of( selected_id_ ) != no_row ) {
        model_->held( *this, selected_id_, down_x_, down_y_ );
    }
}

bool Tree::key_down( app::Key key, app::KeyModifiers )
{
    if( !enabled() ) {
        return false;
    }
    const auto page =
        static_cast<std::int64_t>( std::max<std::uint32_t>( rows_on_screen(), 2 ) - 1 );
    switch( key ) {
        // Up and down at the ends, left and right where they do nothing:
        // not used, so the focus may move on.
        case app::Key::up:
            return move_selection( -1 );
        case app::Key::down:
            return move_selection( 1 );
        case app::Key::page_up:
            static_cast<void>( move_selection( -page ) );
            return true;
        case app::Key::page_down:
            static_cast<void>( move_selection( page ) );
            return true;
        case app::Key::home:
            static_cast<void>( move_selection( -static_cast<std::int64_t>( rows_.size() ) ) );
            return true;
        case app::Key::end:
            static_cast<void>( move_selection( static_cast<std::int64_t>( rows_.size() ) ) );
            return true;
        case app::Key::left:
            return go_left();
        case app::Key::right:
            return go_right();
        case app::Key::enter:
            activate( selected_row_ );
            return true;
        case app::Key::space:
            if( selected_row_ != no_row && branch_at( selected_row_ ) ) {
                static_cast<void>( toggle( selected_id_ ) );
            }
            return true;
        default:
            return false;
    }
}

bool Tree::text_input( std::string_view text )
{
    if( !enabled() || text.size() != 1 ) {
        return false;
    }
    switch( text.front() ) {
        case 'j':
            return key_down( app::Key::down );
        case 'k':
            return key_down( app::Key::up );
        case 'h':
            return key_down( app::Key::left );
        case 'l':
            return key_down( app::Key::right );
        case 'g':
            return key_down( app::Key::home );
        case 'G':
            return key_down( app::Key::end );
        default:
            return false;
    }
}

bool Tree::focusable() const noexcept
{
    return enabled();
}

void Tree::focus_changed( bool focused )
{
    focused_ = focused;
}

} // namespace sq::gui
