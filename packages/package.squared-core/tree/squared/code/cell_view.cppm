export module sq.code:cell_view;

export import :cell_grid;
export import :code_glyphs;
import sq.graphics;
import sq.gui;
import std;

export namespace sq::code
{

/**
 * @brief A grid of character cells, shown: a tui program's Screen (sq.tui), a
 * terminal's screen, nvim's grid, given as `CellRows` (the app keeps them).
 * Drawn with the app's monospace glyphs (`CodeGlyphs`, a `FontGlyphs`) at
 * `font_size` logical units, so its text follows the UI's zoom and the
 * window's density as every widget's does; a pinch scales it, smoothly while
 * the fingers move, the font made at the new size when they lift
 * (`set_on_zoom` tells the app the size to keep). `columns_that_fit` and
 * `rows_that_fit` say how large a screen the app should draw for it.
 * Colours a cell leaves to the default, and the cursor, are the look's code
 * style's. Every glyph it will draw is put in the atlas in `act`, before the
 * frame is painted (docs/design/cell-view.md at the repository's root).
 *
 * A finger dragged up or down it scrolls, when the app asks to be told
 * (`set_on_scroll`): it reports whole rows as the finger passes them, and the
 * app, which keeps the lines, draws its screen from further back. A console
 * or a terminal's scrollback reads its older lines that way.
 */
class CellView final : public gui::Widget
{
    public:
        static constexpr gui::ActorInterfaceId actor_interface_id = 0x43'45'4C'56U; // "CELV"
        /** @brief The least and most a pinch makes `font_size`, in logical units. */
        static constexpr float least_font = 6.0F;
        static constexpr float most_font = 72.0F;

        /// The size changed by a pinch: the new `font_size`, to keep.
        using Zoomed = void ( * )( void *context, float font_size ) noexcept;
        /// A drag passed `rows` rows: positive when the finger went down
        /// (toward older lines, as a list scrolls back), negative up.
        using Scrolled = void ( * )( void *context, int rows ) noexcept;

        [[nodiscard]] void *actor_interface( gui::ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }
        [[nodiscard]] const void *
        actor_interface( gui::ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /** @brief The glyphs (the app's, kept) and the pixels a logical unit is. */
        void set_glyphs( CodeGlyphs *glyphs, float pixels_per_unit ) noexcept;
        void set_font_size( float units ) noexcept;
        [[nodiscard]] float font_size() const noexcept { return font_size_; }
        void set_on_zoom( Zoomed zoomed, void *context ) noexcept
        {
            zoomed_ = zoomed;
            zoomed_context_ = context;
        }
        /** @brief Report drags up and down it in rows; nullptr: a drag is not its own. */
        void set_on_scroll( Scrolled scrolled, void *context ) noexcept
        {
            scrolled_ = scrolled;
            scrolled_context_ = context;
        }
        /** @brief A pinch under way: how much bigger it draws than `font_size`. */
        [[nodiscard]] float zoom() const noexcept { return zoom_; }

        /** @brief The cells to show (the app's, read when painted); and that they changed. */
        void set_rows( CellRows rows ) noexcept;
        void set_cursor( CellCursor cursor ) noexcept;

        /** @brief A cell's size in logical units, at the prepared font and the zoom. */
        [[nodiscard]] float cell_width() const noexcept { return base_w_ * zoom_; }
        [[nodiscard]] float cell_height() const noexcept { return base_h_ * zoom_; }
        /** @brief How many columns and rows its size holds (1 at least). */
        [[nodiscard]] std::uint16_t columns_that_fit() const noexcept;
        [[nodiscard]] std::uint16_t rows_that_fit() const noexcept;

        [[nodiscard]] gui::Size preferred_size( gui::Painter &painter,
                                                const gui::Skin &skin ) const override;
        void layout( gui::Painter &painter, const gui::Skin &skin ) override;
        void act( double delta_seconds ) override;
        void paint( gui::Painter &painter, const gui::Skin &skin, float x, float y ) const override;
        bool pinch( const gui::PinchEvent &event ) override;
        /** @brief A drag up or down, reported in rows (`set_on_scroll`). */
        bool pointer_event( const gui::PointerEvent &event ) override;
        /** @brief Drags up and down are its own while it reports them. */
        [[nodiscard]] bool keeps_drag( float dx, float dy ) const noexcept override;

    private:
        /** @brief The font at `font_size` prepared, and the cell measured from it. */
        void prepare_font() noexcept;

        CodeGlyphs *glyphs_ = nullptr;
        float pixels_per_unit_ = 1.0F;
        float font_size_ = 14.0F;
        std::uint16_t prepared_ = 0;
        float base_w_ = 8.0F;
        float base_h_ = 16.0F;
        float zoom_ = 1.0F;
        CellRows rows_{};
        CellCursor cursor_{};
        bool rows_changed_ = false;
        Zoomed zoomed_ = nullptr;
        void *zoomed_context_ = nullptr;
        Scrolled scrolled_ = nullptr;
        void *scrolled_context_ = nullptr;
        std::optional<std::int64_t> drag_pointer_;
        /// Where the finger was when the last whole row was reported.
        float drag_y_ = 0.0F;
};

} // namespace sq::code
