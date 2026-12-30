export module sq.gui:src.font_resource;

export import :src.resource_error;
import sq.graphics;
import std;

export namespace sq::gui
{

/**
 * @brief Immutable portable bitmap-font resource selected by GUI styles.
 *
 * A descriptor-only resource records the safe asset path imported from a
 * skin. A resolved resource additionally owns parsed BMFont metrics and
 * non-owning texture-page regions. The textures referenced by those regions
 * must outlive the resource. FontResource performs no I/O and has no HoloDisk
 * or rendering-backend dependency.
 */
class FontResource final
{
    public:
        /**
     * @brief A descriptor-only resource.
     * @param descriptor_path Contained relative BMFont descriptor path.
     * @return The resource, or `BadFontPath` when the path is empty, absolute,
     * contains a backslash, or contains an empty, `.` or `..` component.
     */
        [[nodiscard]] static ResourceResult<FontResource> named( std::string descriptor_path );

        /**
     * @brief A resolved bitmap-font resource: metrics, and their pictures.
     * @param descriptor_path Contained relative descriptor identity.
     * @param font Valid parsed BMFont value transferred into the resource.
     * @param pages Page regions in BMFont page-id order; their textures must
     * outlive this resource. A region may be smaller than the page the
     * descriptor gives (see glyph_region()).
     * @param scale Uniform logical-unit scale; finite and greater than zero.
     * @return The resource, or which of those does not hold.
     */
        [[nodiscard]] static ResourceResult<FontResource>
        resolved_from( std::string descriptor_path, graphics::BitmapFont font,
                       std::vector<graphics::TextureRegion> pages, float scale = 1.0F );

        /** @brief Return the descriptor asset path owned by this resource. */
        [[nodiscard]] const std::string &descriptor_path() const noexcept
        {
            return descriptor_path_;
        }

        /** @brief Return true when parsed metrics and matching pages are present. */
        [[nodiscard]] bool resolved() const noexcept { return font_.has_value(); }

        /** @brief Return parsed metrics, or null for a descriptor-only resource. */
        [[nodiscard]] const graphics::BitmapFont *bitmap_font() const noexcept
        {
            return font_ ? &*font_ : nullptr;
        }

        /** @brief Return page regions in BMFont page-id order. */
        [[nodiscard]] std::span<const graphics::TextureRegion> pages() const noexcept
        {
            return pages_;
        }

        /**
     * @brief Derive the texture view for one placement from this font.
     * @param glyph Placement produced from this resource's BitmapFont.
     * @return Non-owning page subregion, or an empty region when unresolved
     * or when the placement does not fit its declared page.
     */
        [[nodiscard]] graphics::TextureRegion
        glyph_region( const graphics::GlyphPlacement &glyph ) const noexcept;

        /** @brief Return the uniform conversion from source pixels to GUI units. */
        [[nodiscard]] float scale() const noexcept { return scale_; }

    private:
        FontResource() = default;

        std::string descriptor_path_;
        std::optional<graphics::BitmapFont> font_;
        std::vector<graphics::TextureRegion> pages_;
        float scale_{ 1.0F };
};

} // namespace sq::gui
