export module sq.code:line_depths;

export import :lexer;
import sq.gui;
import std;

export namespace sq::code
{

/**
 * @brief How deep each line of `text` is, for showing a file down to a depth
 * (CodeView::set_depth): `out[i]` is line i's. In C++ and JSON it is the
 * braces (and JSON's brackets) open where the line starts, those in strings,
 * comments and preprocessor lines aside, so a block's closing line is as
 * deep as its body. In every other language it is the line's indent, in
 * steps of the file's smallest indent (`tab` columns to a tab); a blank line
 * is as deep as the next line that is not, so a blank line between two
 * functions stays with the outer level. 2 bytes a line.
 */
void line_depths( Language language, const gui::TextModel &text, std::size_t tab,
                  std::vector<std::uint16_t> &out );

} // namespace sq::code
