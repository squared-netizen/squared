export module sq.icons:names;

import std;

export namespace sq::icons
{

/** @brief An icon's name ("md-pencil": its set, a dash, its own) and its codepoint. */
struct IconName final
{
        std::string_view name;
        char32_t code = 0;
};

/**
 * @brief Every icon, sorted by name: Nerd Fonts' (glyphnames.json of the
 * version `nerd_fonts_version` says), 10,764 in 3.4.0, in sets: md (Material
 * Design), fa (Font Awesome), cod (Codicons), dev (Devicons), oct
 * (Octicons), weather, seti, linux and a few more.
 */
[[nodiscard]] std::span<const IconName> icon_names() noexcept;

/** @brief The Nerd Fonts release the names are of: the font must be that one's. */
[[nodiscard]] std::string_view nerd_fonts_version() noexcept;

/** @brief The codepoint of the icon `name`; nothing for a name that is not one. */
[[nodiscard]] std::optional<char32_t> icon_code( std::string_view name ) noexcept;

/** @brief An icon name's set: "md" of "md-pencil"; empty for a name with no dash. */
[[nodiscard]] std::string_view icon_set( std::string_view name ) noexcept;

/** @brief The sets, each once, sorted: what a picker offers to narrow by. */
[[nodiscard]] std::vector<std::string_view> icon_sets();

/**
 * @brief The icons `query` finds, as every squared search bar reads a line
 * (sq::text::Query): each word starting a word of the name ("arrow left"
 * finds md-arrow_left and fa-arrow_left), or sqedit's `match PATTERN`; in
 * `set` when one is given, at most `most`, in name order.
 */
[[nodiscard]] std::vector<IconName> find_icons( std::string_view query, std::string_view set = {},
                                                std::size_t most = 200 );

} // namespace sq::icons
