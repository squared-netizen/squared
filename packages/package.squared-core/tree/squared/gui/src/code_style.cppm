export module sq.gui:src.code_style;

import sq.graphics;

export namespace sq::gui
{

/**
 * @brief The colours code is shown in (sq.code's CodeView): its ground, its
 * text, the gutter's line numbers, the band behind the current line, the
 * indent guides, a selection and the caret. A look gives them all
 * (`apply_tokens`); none is ever hard-coded in a widget (1.56.0).
 */
struct CodeStyle
{
        /** @brief Behind the code. */
        graphics::Color background{ graphics::Color::from_rgba8( 30, 33, 40 ) };
        /** @brief The code's text. */
        graphics::Color text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief Behind the line numbers. */
        graphics::Color gutter{ graphics::Color::from_rgba8( 30, 33, 40 ) };
        /** @brief The line numbers. */
        graphics::Color line_number{ graphics::Color::from_rgba8( 110, 116, 132 ) };
        /** @brief The current line's number. */
        graphics::Color current_number{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief The band behind the current line. */
        graphics::Color current_line{ graphics::Color::from_rgba8( 255, 255, 255, 14 ) };
        /** @brief The thin rules at each indent level. */
        graphics::Color indent_guide{ graphics::Color::from_rgba8( 255, 255, 255, 22 ) };
        /** @brief Behind what is selected. */
        graphics::Color selection{ graphics::Color::from_rgba8( 74, 144, 226, 90 ) };
        /** @brief The caret. */
        graphics::Color caret{ graphics::Color::from_rgba8( 74, 144, 226 ) };
        /** @brief Syntax (1.61.0): a language's words, types, strings, numbers, comments,
         *  preprocessor lines, names called. */
        graphics::Color keyword{ graphics::Color::from_rgba8( 198, 120, 221 ) };
        graphics::Color type{ graphics::Color::from_rgba8( 86, 182, 194 ) };
        graphics::Color string{ graphics::Color::from_rgba8( 152, 195, 121 ) };
        graphics::Color number{ graphics::Color::from_rgba8( 209, 154, 102 ) };
        graphics::Color comment{ graphics::Color::from_rgba8( 127, 132, 142 ) };
        graphics::Color preprocessor{ graphics::Color::from_rgba8( 224, 108, 117 ) };
        graphics::Color function{ graphics::Color::from_rgba8( 97, 175, 239 ) };
        /** @brief A completion's rest after the caret (CodeView's ghost text):
         *  fainter than a comment, still readable on the ground. */
        graphics::Color ghost{ graphics::Color::from_rgba8( 127, 132, 142, 153 ) };
        /** @brief A language server's problems: errors, warnings, the rest (1.62.0). */
        graphics::Color error{ graphics::Color::from_rgba8( 224, 80, 80 ) };
        graphics::Color warning{ graphics::Color::from_rgba8( 229, 192, 123 ) };
        graphics::Color note{ graphics::Color::from_rgba8( 97, 175, 239 ) };
        /** @brief A debugger's marks: behind a breakpoint's line number, and the
         *  band behind the line it stopped at. */
        graphics::Color breakpoint{ graphics::Color::from_rgba8( 224, 80, 80 ) };
        graphics::Color execution_line{ graphics::Color::from_rgba8( 229, 192, 123, 40 ) };
};

} // namespace sq::gui
