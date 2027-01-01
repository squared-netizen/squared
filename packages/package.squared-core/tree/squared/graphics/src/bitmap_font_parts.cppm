export module sq.graphics:src.bitmap_font_parts;

export import :src.bitmap_font_info;
export import :src.bitmap_font_page;
export import :src.bitmap_glyph;
import std;

export namespace sq::graphics
{

/**
 * @brief What a font made at run time is (`BitmapFont::set`): a descriptor's
 * records, as numbers.
 */
struct BitmapFontParts final
{
        BitmapFontInfo info{};
        int line_height{ 0 };
        int baseline{ 0 };
        int page_width{ 0 };
        int page_height{ 0 };
        /// Ids 0 and up, in order.
        std::vector<BitmapFontPage> pages{};
        /// In any order; each code point once.
        std::vector<BitmapGlyph> glyphs{};
};

} // namespace sq::graphics
