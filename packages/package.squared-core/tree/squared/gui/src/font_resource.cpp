module sq.gui;

import sq.graphics;
import std;

namespace sq::gui
{

// The helpers below were an anonymous namespace in the
// original single translation unit; they are shared now.
using namespace detail;

ResourceResult<FontResource> FontResource::named( std::string descriptor_path )
{
    if( !valid_font_path( descriptor_path ) ) {
        return std::unexpected( ResourceError{ .code = ResourceErrorCode::BadFontPath } );
    }
    FontResource made;
    made.descriptor_path_ = std::move( descriptor_path );
    return made;
}

ResourceResult<FontResource>
FontResource::resolved_from( std::string descriptor_path, graphics::BitmapFont font,
                             std::vector<graphics::TextureRegion> pages, float scale )
{
    ResourceResult<FontResource> made = named( std::move( descriptor_path ) );
    if( !made.has_value() ) {
        return made;
    }
    if( !font.valid() ) {
        return std::unexpected( ResourceError{ .code = ResourceErrorCode::FontNotLoaded } );
    }
    if( !std::isfinite( scale ) || scale <= 0.0F ) {
        return std::unexpected( ResourceError{ .code = ResourceErrorCode::BadFontScale } );
    }
    if( pages.size() != font.pages().size() ) {
        return std::unexpected( ResourceError{ .code = ResourceErrorCode::WrongFontPages } );
    }
    // Deliberately no check that glyphs fit their page region.
    //
    // The obvious one - region at least as large as the descriptor's
    // scaleW/scaleH - rejects the normal case: a font page packed into an
    // atlas has its empty margin trimmed, so the region is smaller than the
    // nominal page. The stock libGDX skin is a 256x128 page packed as 254x77.
    //
    // The careful one - every glyph inside the region - rejects that same skin
    // too: its glyphs reach 255 pixels across a 254-pixel region, one pixel of
    // overhang that libGDX neither checks nor notices. Refusing a
    // font over one pixel would make squared unable to load the skin its own
    // widget set is designed against.
    //
    // glyph_region() clamps instead, so an overhanging glyph loses a pixel
    // rather than sampling whatever the atlas packed next to it.
    made->font_ = std::move( font );
    made->pages_ = std::move( pages );
    made->scale_ = scale;
    return made;
}

graphics::TextureRegion
FontResource::glyph_region( const graphics::GlyphPlacement &glyph ) const noexcept
{
    if( !resolved() || glyph.page >= pages_.size() ) {
        return {};
    }
    const graphics::TextureRegion &page = pages_[glyph.page];

    // Clamp to the page: a glyph may overhang its region by a pixel when the
    // page was packed into an atlas, and sampling past the edge would pull in
    // whatever the packer placed beside it.
    const int source_x = std::clamp( glyph.source_x, 0, page.width() );
    const int source_y = std::clamp( glyph.source_y, 0, page.height() );
    return page.subregion( source_x, source_y,
                           std::min( glyph.source_width, page.width() - source_x ),
                           std::min( glyph.source_height, page.height() - source_y ) );
}

} // namespace sq::gui
