export module sq.gui:label;

export import :src.size;
export import :widget;
import std;

export namespace sq::gui
{

class FontResource;
class Painter;
class Skin;

/**
 * @brief How many bytes of `text` to show before "…" when it is wider than
 * `width` in `font`: whole UTF-8 characters, as many as fit with "…" after
 * them (0: "…" alone); `text.size()`, and no "…", when all of it fits. What
 * Label's ellipsis and Tree's rows draw, so a long name never runs past its
 * box. Measures about log2 of the text's length times; allocates nothing.
 */
[[nodiscard]] std::size_t ellipsis_fit( Painter &painter, std::string_view text, float width,
                                        const FontResource *font );

/** @brief What a label does with text wider than it is. */
enum class TextOverflow : std::uint8_t {
    none,     ///< One line, cut at the edge (the default).
    wrap,     ///< Lines broken between words; as tall as they are at its width.
    ellipsis, ///< One line, ended with "…" where it would not fit.
};

/** @brief Read-only text widget. */
class Label final : public Widget
{
    public:
        /**
     * @brief Construct a label.
     * @param text Initial text content.
     */
        explicit Label( std::string text = {} );

        /**
     * @brief Replace the label text, copied into the label's own: no
     * allocation when it is no longer than a text the label held.
     * @param text New text content.
     */
        void set_text( std::string_view text );

        /**
     * @brief Read the current text.
     * @return Reference to the stored text.
     */
        [[nodiscard]] const std::string &text() const noexcept { return text_; }

        /**
     * @brief Select a named LabelStyle from the active Skin.
     * @param style Style name; an unknown name falls back to `default`.
     */
        void set_style( std::string style );

        /** @brief Return the selected label-style name. */
        [[nodiscard]] const std::string &style() const noexcept { return style_; }

        /**
     * @brief Control the muted visual style.
     * @param muted true renders with the muted text color.
     */
        void set_muted( bool muted ) noexcept { muted_ = muted; }

        /**
     * @brief Choose what text wider than the label does.
     * @param overflow `wrap` breaks lines (height_for_width), `ellipsis` ends
     * the line with "…".
     */
        void set_overflow( TextOverflow overflow );

        /** @brief Return what text wider than the label does. */
        [[nodiscard]] TextOverflow overflow() const noexcept { return overflow_; }

        /**
     * @brief Report the least size: a wrapped label's one character wide and
     * as tall as its preferred; an ellipsis's "…"; else nothing.
     */
        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;

        /**
     * @brief Report the height at a width: a wrapped label's lines there.
     */
        [[nodiscard]] float height_for_width( Painter &painter, const Skin &skin,
                                              float width ) const override;

        /**
     * @brief Report the measured text size.
     * @param painter Active painter used for measurement.
     * @param skin Skin providing the selected label style and font.
     * @return Preferred extent in logical units.
     */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;

        /**
     * @brief Paint the label text.
     * @note Parameters match the Widget::paint signature: the active painter,
     * the skin providing text colors, and the stage-space origin.
     */
        void paint( Painter &, const Skin &, float, float ) const override;

    private:
        /// Its wrapped lines at `width` in `font`: kept while the
        /// text, the width and the font stay, so a wrapped label
        /// painted frame after frame allocates nothing.
        const std::vector<std::string> &wrapped( Painter &painter, float width,
                                                 const FontResource *font ) const;

        std::string text_;
        std::string style_{ "default" };
        bool muted_{ false };
        TextOverflow overflow_{ TextOverflow::none };
        mutable std::vector<std::string> wrapped_;
        mutable float wrapped_width_{ -1.0F };
        mutable const FontResource *wrapped_font_{ nullptr };
};

} // namespace sq::gui
