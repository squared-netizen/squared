export module sq.gui:src.skin_font_resolver;

export import :src.font_ptr;
import sq.function;
import std;

export namespace sq::gui
{

/**
 * @brief Resolve one declared bitmap-font resource without fixing an I/O API.
 *
 * The callback may return a resolved FontResource with parsed graphics
 * metrics and page regions, or a descriptor-only resource. Every texture
 * referenced by a resolved result must outlive the destination Skin.
 * @param resource_name Name declared in the libGDX font section.
 * @param descriptor_path Safe relative descriptor path from that declaration.
 * @return Immutable font resource, or empty to reject the skin.
 */
using SkinFontResolver =
    sq::FunctionRef<FontPtr( std::string_view resource_name, std::string_view descriptor_path )>;

} // namespace sq::gui
