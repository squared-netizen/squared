export module sq.gui:table;

export import :cell;
export import :src.rectangle;
export import :src.size;
export import :widget;
import sq.function;
import std;

export namespace sq::gui
{

class Painter;
class Skin;

/**
 * @brief Grid layout with libGDX-style rows and chainable cell constraints.
 */
class Table final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x54'41'42'4CU; // "TABL"

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /**
     * @brief Add a child widget to the current cell.
     * @param child Widget to adopt; ownership transfers to the table.
     * @return Configurable Cell describing the child's placement.
     */
        Cell &add( std::unique_ptr<Widget> child );

        /**
     * @brief Advance to the next grid row.
     * @return Reference to this table for chaining.
     */
        Table &row() noexcept;

        /**
     * @brief Set table padding.
     * @param padding Padding in logical units; non-negative.
     */
        void set_padding( float padding ) noexcept;

        /**
     * @brief Set spacing between rows and columns.
     * @param spacing Gap in logical units; non-negative.
     */
        void set_spacing( float spacing ) noexcept;

        /**
     * @brief Report the smallest size fitting every cell.
     * @note Parameters match Widget::minimum_size: an active painter and the
     * skin providing style values.
     * @return Minimum extent in logical units.
     */
        [[nodiscard]] Size minimum_size( Painter &, const Skin & ) const override;

        /**
     * @brief Report the preferred size from cell content.
     * @param painter Active painter used for measurement.
     * @param skin Skin forwarded to every cell widget.
     * @return Preferred extent in logical units.
     */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        /** @brief Its rows' heights with its columns fitted to `width`. */
        [[nodiscard]] float height_for_width( Painter &painter, const Skin &skin,
                                              float width ) const override;

        /**
     * @brief Compute cell rectangles and position every child.
     * @note Parameters match Widget::layout: an active painter and the skin
     * providing style values.
     */
        void layout( Painter &, const Skin & ) override;

        /**
         * @brief Tell `visit` each cell's room as it is laid out now: the
         * widget, and the cell it sits in (its columns and row, its padding
         * included) in the table's units. A hidden cell has none and is not
         * told. Measured again each time and kept nowhere, so a table that is
         * never asked pays nothing: an editor asks it to draw a layout's
         * cells (1.75.0).
         */
        void
        each_cell( Painter &painter, const Skin &skin,
                   FunctionRef<void( const Widget &widget, const Rectangle &cell )> visit ) const;

        /**
         * @brief Mirrored left to right: the first column on the right, a cell
         * aligned to the start at its right, and the tables inside it too (a
         * left-handed HUD, sqgame's setting).
         */
        void set_mirrored( bool mirrored ) noexcept;
        [[nodiscard]] bool mirrored() const noexcept { return mirrored_; }

    protected:
        /// A child taken out by Group::remove_actor or clear(): its place here goes too.
        void subtree_leaving( const Actor &subtree ) noexcept override;

    private:
        struct GridMetrics;
        /// Where each cell is at the table's size: `place( cell, look, room )`,
        /// a hidden one with no room.
        void arrange(
            Painter &, const Skin &,
            FunctionRef<void( const Cell &, const CellLook &, const Rectangle & )> place ) const;
        void measure( Painter &, const Skin *, bool minimum, GridMetrics &out ) const;
        /** @brief Its columns at `width` (preferred, shrunk toward their
         *  minimums or grown by their cells' grow), then each row as tall as
         *  its cells are at their columns' widths. */
        void fit_width( Painter &, const Skin &, float width, GridMetrics &metrics,
                        GridMetrics &minimum ) const;
        float padding_{ -1.0F };
        float spacing_{ -1.0F };
        std::size_t current_row_{ 0 };
        std::size_t current_column_{ 0 };
        std::deque<Cell> cells_;
        bool mirrored_{ false };
};

} // namespace sq::gui
