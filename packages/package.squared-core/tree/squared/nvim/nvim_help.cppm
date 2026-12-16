export module sq.nvim:nvim_help;

import std;

export namespace sq::nvim
{

/**
 * @brief The help file that holds `tag`, as a Vim `tags` file (`helptags`'
 * output: a tag, a tab, its file, a tab, how to find it, a line each) says:
 * `editing.txt` for `:write`. Empty when it names no such tag. Exact, case
 * and all, as `:help` with a whole tag finds it.
 */
[[nodiscard]] std::string_view help_file_of( std::string_view tags, std::string_view tag ) noexcept;

/**
 * @brief `tag`'s entry in a Vim help file's text, for reading in a card: from
 * the line that defines `*tag*` to the next entry (a blank line, then a line
 * that defines another tag), a rule (`===`, `---`), or `most_lines`. Its
 * markup taken out: tag definitions, the bars around links (`|:w|` is
 * `:w`), a heading's `~`, an example's `>` and `<`; tabs expanded to 8
 * columns, so the columns line up in a fixed font; blank lines at either end
 * dropped, and one kept between paragraphs. `most_lines` counts from the
 * first line with words. Empty when the text defines no such tag.
 */
[[nodiscard]] std::string help_entry( std::string_view help, std::string_view tag,
                                      std::size_t most_lines = 40 );

} // namespace sq::nvim
