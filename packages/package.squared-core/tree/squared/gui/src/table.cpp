module sq.gui;

import sq.memory;
import std;

namespace sq::gui
{

// The helpers below were an anonymous namespace in the
// original single translation unit; they are shared now.
using namespace detail;

namespace
{

/// Zeroed working sizes, `count` of them, in the frame's scratch: a table
/// in a table borrows its own while its parent's are in use, and each set is
/// taken back when the scope that made it ends (GridMetrics, or a layout's
/// own scope).
[[nodiscard]] std::span<float> working_sizes( std::size_t count ) noexcept
{
    return scratch().push<float>( count );
}

/// `shortage` taken from the lines `growing` picks (those that grow, or all),
/// toward their minimums, in proportion to how far each can go; what is
/// left of it.
float shrink_lines( std::span<float> sizes, std::span<const float> minimums,
                    std::span<const float> weights, float shortage, bool growing )
{
    float room = 0.0F;
    for( std::size_t index = 0; index < sizes.size(); ++index ) {
        if( !growing || weights[index] > 0.0F ) {
            room += std::max( 0.0F, sizes[index] - minimums[index] );
        }
    }
    if( room <= 0.0F || shortage <= 0.0F ) {
        return shortage;
    }
    const float taken = std::min( shortage, room );
    for( std::size_t index = 0; index < sizes.size(); ++index ) {
        if( !growing || weights[index] > 0.0F ) {
            const float available = std::max( 0.0F, sizes[index] - minimums[index] );
            sizes[index] -= std::min( available, taken * available / room );
        }
    }
    return shortage - taken;
}

/// Lines (columns or rows) fitted to `target`: too big, the lines that grow
/// give room back first (a scrolled pane before the lines over it, so a
/// title or a row of buttons keeps its height while the pane's content
/// gets long), then all of them, each toward its minimum in proportion to
/// how far it can go; too small, grown by their weights.
void fit_lines( std::span<float> sizes, std::span<const float> minimums,
                std::span<const float> weights, float target )
{
    float used = 0.0F;
    for( float size : sizes ) {
        used += size;
    }
    if( target < used ) {
        const float left = shrink_lines( sizes, minimums, weights, used - target, true );
        static_cast<void>( shrink_lines( sizes, minimums, weights, left, false ) );
        return;
    }
    float total = 0.0F;
    for( float weight : weights ) {
        total += weight;
    }
    const float extra = target - used;
    if( extra <= 0.0F || total <= 0.0F ) {
        return;
    }
    for( std::size_t index = 0; index < sizes.size(); ++index ) {
        sizes[index] += extra * weights[index] / total;
    }
}

/// A cell's widget's width in `available`: all of it when it fills or grows,
/// else its preferred, never more than there is.
[[nodiscard]] float child_width( const CellLook &look, const SizeHints &hints, float available )
{
    return look.fill_x || look.grow_x > 0.0F
               ? clamp_dimension( available, hints.minimum.width, hints.maximum.width )
               : std::min( available, hints.preferred.width );
}

} // namespace

/// A table's sizes by column and by row, while it is measured or laid out:
/// in the frame's scratch, taken back when the metrics go.
struct Table::GridMetrics
{
        const Arena::Scope working = scratch().scope();
        std::span<float> columns{};
        std::span<float> rows{};
        float width{ 0.0F };
        float height{ 0.0F };
};

void Table::subtree_leaving( const Actor &subtree ) noexcept
{
    const auto gone = std::erase_if(
        cells_, [&subtree]( Cell &cell ) noexcept { return &cell.widget() == &subtree; } );
    if( gone > 0 ) {
        invalidate_layout();
    }
    Widget::subtree_leaving( subtree );
}

Cell &Table::add( std::unique_ptr<Widget> child )
{
    if( !child ) {
        throw std::invalid_argument( "GUI widget must not be null" );
    }
    for( const Cell &existing : cells_ ) {
        if( existing.row_ == current_row_ ) {
            current_column_ = std::max( current_column_, existing.column_ + existing.column_span_ );
        }
    }
    Widget *reference = child.get();
    static_cast<void>( add_actor( std::move( child ) ) );
    try {
        cells_.push_back( {} );
    } catch( ... ) {
        [[maybe_unused]] auto removed = remove_actor( *reference );
        throw;
    }
    Cell &cell = cells_.back();
    cell.owner_ = this;
    cell.widget_ = reference;
    cell.row_ = current_row_;
    cell.column_ = current_column_++;
    invalidate_layout();
    return cell;
}

Table &Table::row() noexcept
{
    if( current_column_ != 0 || !cells_.empty() ) {
        ++current_row_;
    }
    current_column_ = 0;
    invalidate_layout();
    return *this;
}

void Table::set_padding( float padding ) noexcept
{
    padding_ = std::max( 0.0F, padding );
    invalidate_layout();
}

void Table::set_spacing( float spacing ) noexcept
{
    spacing_ = std::max( 0.0F, spacing );
    invalidate_layout();
}

void Table::measure( Painter &painter, const Skin *skin, bool minimum, GridMetrics &result ) const
{
    const float outer = padding_ < 0.0F ? ( skin ? skin->padding : default_padding ) : padding_;
    const float gap = spacing_ < 0.0F ? ( skin ? skin->spacing : default_spacing ) : spacing_;
    std::size_t column_count = 0;
    std::size_t row_count = 0;
    for( const Cell &cell : cells_ ) {
        column_count = std::max( column_count, cell.column_ + cell.column_span_ );
        row_count = std::max( row_count, cell.row_ + 1 );
    }
    result.columns = working_sizes( column_count );
    result.rows = working_sizes( row_count );

    // Each cell as the window's width class has it (`Cell::when`): a hidden
    // one takes no room.
    const WidthClass width = layout_class_of( *this ).width;
    for( const Cell &cell : cells_ ) {
        const CellLook look = cell.look( width );
        if( look.hidden ) {
            continue;
        }
        const Size size = minimum ? cell.widget_->minimum_size( painter, *skin )
                                  : cell.widget_->preferred_size( painter, *skin );
        const float padded_width = size.width + look.padding.left + look.padding.right;
        const float padded_height = size.height + look.padding.top + look.padding.bottom;
        result.rows[cell.row_] = std::max( result.rows[cell.row_], padded_height );
        if( cell.column_span_ == 1 ) {
            result.columns[cell.column_] = std::max( result.columns[cell.column_], padded_width );
        }
    }
    for( const Cell &cell : cells_ ) {
        const CellLook look = cell.look( width );
        if( cell.column_span_ == 1 || look.hidden ) {
            continue;
        }
        const Size size = minimum ? cell.widget_->minimum_size( painter, *skin )
                                  : cell.widget_->preferred_size( painter, *skin );
        const float needed = size.width + look.padding.left + look.padding.right;
        float present = gap * static_cast<float>( cell.column_span_ - 1 );
        for( std::size_t column = cell.column_; column < cell.column_ + cell.column_span_;
             ++column ) {
            present += result.columns[column];
        }
        const float extra =
            std::max( 0.0F, needed - present ) / static_cast<float>( cell.column_span_ );
        if( extra > 0.0F ) {
            for( std::size_t column = cell.column_; column < cell.column_ + cell.column_span_;
                 ++column ) {
                result.columns[column] += extra;
            }
        }
    }
    result.width = 2.0F * outer;
    result.height = 2.0F * outer;
    for( float value : result.columns ) {
        result.width += value;
    }
    for( float value : result.rows ) {
        result.height += value;
    }
    if( !result.columns.empty() ) {
        result.width += gap * static_cast<float>( result.columns.size() - 1 );
    }
    if( !result.rows.empty() ) {
        result.height += gap * static_cast<float>( result.rows.size() - 1 );
    }
}

Size Table::minimum_size( Painter &painter, const Skin &skin ) const
{
    GridMetrics result;
    measure( painter, &skin, true, result );
    return { result.width, result.height };
}

Size Table::preferred_size( Painter &painter, const Skin &skin ) const
{
    GridMetrics result;
    measure( painter, &skin, false, result );
    return { result.width, result.height };
}

void Table::fit_width( Painter &painter, const Skin &skin, float width, GridMetrics &metrics,
                       GridMetrics &minimum ) const
{
    measure( painter, &skin, false, metrics );
    measure( painter, &skin, true, minimum );
    const float outer = padding_ < 0.0F ? skin.padding : padding_;
    const float gap = spacing_ < 0.0F ? skin.spacing : spacing_;
    const Arena::Scope working = scratch().scope();
    const std::span<float> column_grow = working_sizes( metrics.columns.size() );
    const WidthClass width_class = layout_class_of( *this ).width;
    for( const Cell &cell : cells_ ) {
        const CellLook look = cell.look( width_class );
        if( look.hidden ) {
            continue;
        }
        const float share = look.grow_x / static_cast<float>( cell.column_span_ );
        for( std::size_t column = cell.column_; column < cell.column_ + cell.column_span_;
             ++column ) {
            column_grow[column] = std::max( column_grow[column], share );
        }
    }
    const float column_gaps =
        metrics.columns.empty() ? 0.0F : gap * static_cast<float>( metrics.columns.size() - 1 );
    fit_lines( metrics.columns, minimum.columns, column_grow,
               std::max( 0.0F, width - 2.0F * outer - column_gaps ) );
    // Each row as tall as its cells at their columns' widths: what wraps is
    // taller narrower. A cell across rows is not one of them.
    std::ranges::fill( metrics.rows, 0.0F );
    for( const Cell &cell : cells_ ) {
        const CellLook look = cell.look( width_class );
        if( look.hidden ) {
            continue;
        }
        float cell_width = gap * static_cast<float>( cell.column_span_ - 1 );
        for( std::size_t column = cell.column_; column < cell.column_ + cell.column_span_;
             ++column ) {
            cell_width += metrics.columns[column];
        }
        const float available =
            std::max( 0.0F, cell_width - look.padding.left - look.padding.right );
        const float child =
            child_width( look, cell.widget_->size_hints( painter, skin ), available );
        const float tall = cell.widget_->height_for_width( painter, skin, child ) +
                           look.padding.top + look.padding.bottom;
        metrics.rows[cell.row_] = std::max( metrics.rows[cell.row_], tall );
    }
    metrics.height = 2.0F * outer;
    for( float row : metrics.rows ) {
        metrics.height += row;
    }
    if( !metrics.rows.empty() ) {
        metrics.height += gap * static_cast<float>( metrics.rows.size() - 1 );
    }
}

float Table::height_for_width( Painter &painter, const Skin &skin, float width ) const
{
    GridMetrics metrics;
    GridMetrics minimum;
    fit_width( painter, skin, width, metrics, minimum );
    return metrics.height;
}

void Table::arrange(
    Painter &painter, const Skin &skin,
    FunctionRef<void( const Cell &, const CellLook &, const Rectangle & )> place ) const
{
    GridMetrics metrics;
    GridMetrics minimum;
    fit_width( painter, skin, width(), metrics, minimum );
    const float outer = padding_ < 0.0F ? skin.padding : padding_;
    const float gap = spacing_ < 0.0F ? skin.spacing : spacing_;
    const Arena::Scope working = scratch().scope();
    const std::span<float> row_grow = working_sizes( metrics.rows.size() );
    const WidthClass width_class = layout_class_of( *this ).width;
    for( const Cell &cell : cells_ ) {
        const CellLook look = cell.look( width_class );
        if( !look.hidden ) {
            row_grow[cell.row_] = std::max( row_grow[cell.row_], look.grow_y );
        }
    }
    const float row_gaps =
        metrics.rows.empty() ? 0.0F : gap * static_cast<float>( metrics.rows.size() - 1 );
    fit_lines( metrics.rows, minimum.rows, row_grow,
               std::max( 0.0F, height() - 2.0F * outer - row_gaps ) );

    const std::span<float> column_x = working_sizes( metrics.columns.size() );
    const std::span<float> row_y = working_sizes( metrics.rows.size() );
    std::ranges::fill( column_x, outer );
    std::ranges::fill( row_y, outer );
    for( std::size_t index = 1; index < column_x.size(); ++index ) {
        column_x[index] = column_x[index - 1] + metrics.columns[index - 1] + gap;
    }
    for( std::size_t index = 1; index < row_y.size(); ++index ) {
        row_y[index] = row_y[index - 1] + metrics.rows[index - 1] + gap;
    }
    for( const Cell &cell : cells_ ) {
        const CellLook look = cell.look( width_class );
        if( look.hidden ) {
            place( cell, look, {} );
            continue;
        }
        float cell_width = 0.0F;
        for( std::size_t column = cell.column_; column < cell.column_ + cell.column_span_;
             ++column ) {
            cell_width += metrics.columns[column];
        }
        cell_width += gap * static_cast<float>( cell.column_span_ - 1 );
        const float x = column_x[cell.column_];
        place( cell, look,
               { mirrored_ ? width() - x - cell_width : x, row_y[cell.row_], cell_width,
                 metrics.rows[cell.row_] } );
    }
}

void Table::each_cell(
    Painter &painter, const Skin &skin,
    FunctionRef<void( const Widget &widget, const Rectangle &cell )> visit ) const
{
    arrange( painter, skin,
             [&visit]( const Cell &cell, const CellLook &look, const Rectangle &room ) {
                 if( !look.hidden ) {
                     visit( *cell.widget_, room );
                 }
             } );
}

void Table::layout( Painter &painter, const Skin &skin )
{
    arrange(
        painter, skin,
        [this, &painter, &skin]( const Cell &cell, const CellLook &look, const Rectangle &room ) {
            // Hidden in this class: not shown, no room; shown again in another.
            // Only a cell with looks of its own: a widget the app hid stays so.
            if( cell.classes_ ) {
                cell.widget_->set_visible( !look.hidden );
            }
            if( look.hidden ) {
                cell.widget_->set_bounds( 0.0F, 0.0F, 0.0F, 0.0F );
                return;
            }
            const float available_width =
                std::max( 0.0F, room.width - look.padding.left - look.padding.right );
            const float available_height =
                std::max( 0.0F, room.height - look.padding.top - look.padding.bottom );
            const SizeHints hints = cell.widget_->size_hints( painter, skin );
            const float child_wide = child_width( look, hints, available_width );
            const float child_height =
                look.fill_y || look.grow_y > 0.0F
                    ? clamp_dimension( available_height, hints.minimum.height,
                                       hints.maximum.height )
                    : std::min( available_height,
                                cell.widget_->height_for_width( painter, skin, child_wide ) );
            const auto offset = []( float space, float size, Alignment alignment ) {
                if( alignment == Alignment::end ) {
                    return space - size;
                }
                if( alignment == Alignment::center ) {
                    return ( space - size ) * 0.5F;
                }
                return 0.0F;
            };
            // Mirrored: the room is already where it goes; what is
            // inside it (the padding, the alignment) turns with it.
            const float x =
                look.padding.left + offset( available_width, child_wide, look.horizontal );
            cell.widget_->set_bounds( mirrored_ ? room.x + room.width - x - child_wide : room.x + x,
                                      room.y + look.padding.top +
                                          offset( available_height, child_height, look.vertical ),
                                      child_wide, child_height );
            if( auto *inner = actor_cast<Table>( cell.widget_ ) ) {
                inner->set_mirrored( mirrored_ ); // the tables inside it, as it
            }
            cell.widget_->validate_layout( painter, skin );
        } );
}

void Table::set_mirrored( bool mirrored ) noexcept
{
    if( mirrored_ != mirrored ) {
        mirrored_ = mirrored;
        invalidate_layout();
    }
}

} // namespace sq::gui
