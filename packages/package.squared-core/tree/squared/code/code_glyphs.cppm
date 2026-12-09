export module sq.code:code_glyphs;

import sq.font;
import sq.graphics;
import std;

export namespace sq::code
{

/**
 * @brief The glyphs a CodeView draws code in: a monospace font rendered into
 * one texture as glyphs are asked for (an app's, kept while windows come and
 * go: sqIDE's is JetBrains Mono, shared with its terminal).
 *
 * A view asks for its size (`prepare`), looks up every glyph it will draw,
 * `upload`s, then draws them from `texture`. When `generation` moves during
 * the look-ups the atlas started again, and they are looked up again.
 */
class CodeGlyphs
{
    public:
        virtual ~CodeGlyphs() = default;

        /** @brief Ready to draw glyphs `pixels` high; false when the font is not there. */
        virtual bool prepare( std::uint16_t pixels ) = 0;
        /** @brief The font's cell, at the prepared size, in pixels. */
        [[nodiscard]] virtual font::FontMetrics metrics() const noexcept = 0;
        /** @brief Where `code` is, rendered now if it was not; nothing when no face has it. */
        [[nodiscard]] virtual std::optional<font::AtlasGlyph>
        glyph( char32_t code, font::GlyphStyle style ) noexcept = 0;
        /** @brief Moves on when the atlas starts again. */
        [[nodiscard]] virtual std::uint32_t generation() const noexcept = 0;
        /** @brief What was rendered since the last call, into the texture. */
        virtual void upload() noexcept = 0;
        [[nodiscard]] virtual const graphics::Texture &texture() const noexcept = 0;
};

} // namespace sq::code
