export module sq.code:cell_grid;

export import :code_glyphs;
import sq.graphics;
import sq.gui;
import sq.term;
import std;

export namespace sq::code
{

/**
 * @brief A grid of cells to paint: a tui program's Screen, a terminal's
 * screen, nvim's grid. The rows through a function, so the painter takes any
 * of them without copying.
 */
struct CellRows
{
        std::uint16_t columns = 0;
        std::uint16_t rows = 0;
        const void *source = nullptr;
        std::span<const term::Cell> ( *row )( const void *source, std::uint16_t row ) = nullptr;
};

/**
 * @brief The cursor as drawn: a block shows its cell inverted (the cursor
 * colour behind, the background's in front); a bar is drawn over the cell, at
 * its left (vertical, insert mode) or its foot (horizontal), `percent` of it.
 */
struct CellCursor
{
        enum class Shape : std::uint8_t { block, vertical, horizontal };
        bool shown = false;
        std::uint16_t column = 0;
        std::uint16_t row = 0;
        Shape shape = Shape::block;
        std::uint8_t percent = 100;
};

/**
 * @brief Where and how: the grid's corner, a cell's size in logical units,
 * the pixels a unit is, the colours of a cell without its own and of the
 * cursor.
 */
struct CellPlace
{
        float x = 0.0F;
        float y = 0.0F;
        float cell_width = 0.0F;
        float cell_height = 0.0F;
        float scale = 1.0F;
        graphics::Color foreground{};
        graphics::Color background{};
        graphics::Color cursor{};
};

/**
 * @brief Every glyph the grid shows put in the atlas, and uploaded: before a
 * frame is painted, again once if the atlas started over. `glyphs` prepared.
 */
void prepare_cells( CodeGlyphs &glyphs, const CellRows &rows );

/**
 * @brief The cells painted: backgrounds a run of one colour at a time, then
 * `between` (a selection, over the backgrounds and under the glyphs), then the
 * glyphs from the atlas, then underlines and lines through, then a bar cursor.
 * From sqterm's cell painter (2026-12-08), so its terminal, sqIDE's editor and
 * a game's console paint alike.
 */
/// Painted over the backgrounds and under the glyphs (a selection).
using CellsBetween = void ( * )( void *context ) noexcept;

void paint_cells( gui::Painter &painter, CodeGlyphs &glyphs, const CellRows &rows,
                  const CellPlace &place, const CellCursor &cursor, CellsBetween between = nullptr,
                  void *between_context = nullptr );

} // namespace sq::code
