// FontGlyphs: the app's monospace fonts in one glyph atlas and its texture.
// From sqterm's glyphs (docs/design/cell-view.md at the repository's root).

module;

#include <stdio.h>

module sq.code;

import std;

namespace sq::code
{

FontGlyphs::FontGlyphs( const files::FileSystem &files, FontFiles fonts ) noexcept
    : files_( &files )
    , paths_( std::move( fonts ) )
{}

bool FontGlyphs::prepare( std::uint16_t pixels )
{
    if( failed_ || pixels == 0 ) {
        return false;
    }
    if( !opened_ ) {
        files::MapResult regular = files_->map( files::FileType::Internal, paths_.regular );
        font::Face face;
        if( !regular.has_value() || !face.open_memory( regular->bytes() ).has_value() ||
            !fonts_.add( std::move( face ) ).has_value() ) {
            std::fprintf( stderr, "sq.code: %.*s does not open\n",
                          static_cast<int>( paths_.regular.size() ), paths_.regular.data() );
            failed_ = true;
            return false;
        }
        regular_file_ = std::move( *regular );
        if( !paths_.bold.empty() ) {
            files::MapResult bold = files_->map( files::FileType::Internal, paths_.bold );
            font::Face bold_face;
            if( bold.has_value() && bold_face.open_memory( bold->bytes() ).has_value() &&
                fonts_.set_bold( std::move( bold_face ) ).has_value() ) {
                bold_file_ = std::move( *bold ); // else bold is made by emboldening
            }
        }
        if( !paths_.symbols.empty() ) {
            files::MapResult symbols = files_->map( files::FileType::Internal, paths_.symbols );
            font::Face symbols_face;
            if( symbols.has_value() && symbols_face.open_memory( symbols->bytes() ).has_value() &&
                fonts_.add( std::move( symbols_face ) ).has_value() ) {
                symbols_file_ = std::move( *symbols );
            }
        }
        static_cast<void>( fonts_.add_system_fallbacks() );
        opened_ = true;
    }
    if( pixels != pixels_ ) {
        if( !fonts_.set_pixel_size( pixels ).has_value() ) {
            return false;
        }
        pixels_ = pixels;
        atlas_.clear(); // the old size's glyphs: the generation moves, all upload again
    }
    return true;
}

std::optional<font::AtlasGlyph> FontGlyphs::glyph( char32_t code, font::GlyphStyle style ) noexcept
{
    return atlas_.glyph( fonts_, code, style );
}

void FontGlyphs::upload() noexcept
{
    const std::span<const std::uint8_t> image = atlas_.pixels();
    const int width = atlas_.width();
    if( !texture_.has_content() || uploaded_generation_ != atlas_.generation() ) {
        const bool made = texture_.create_alpha(
            width, atlas_.height(), image.data(),
            graphics::TextureRecoveryOptions::regenerate( &FontGlyphs::regenerate, this ) );
        if( made ) {
            // Linear: a glyph lands on whole pixels, but a scale that is not a
            // whole number of pixels to a unit is filtered, not cut.
            texture_.set_filter( graphics::TextureFilter::Linear, graphics::TextureFilter::Linear );
            uploaded_generation_ = atlas_.generation();
            atlas_.clear_dirty();
        }
        return;
    }
    const font::GlyphAtlas::Rect dirty = atlas_.dirty();
    if( dirty.empty() ) {
        return;
    }
    const std::size_t first =
        ( std::size_t{ dirty.y } * static_cast<std::size_t>( width ) ) + dirty.x;
    if( texture_.update( dirty.x, dirty.y, dirty.width, dirty.height, image.data() + first,
                         width ) ) {
        atlas_.clear_dirty();
    }
}

bool FontGlyphs::regenerate( void *context, graphics::TextureRecoveryTarget &target ) noexcept
{
    const auto &self = *static_cast<const FontGlyphs *>( context );
    return target.upload_alpha( self.atlas_.width(), self.atlas_.height(),
                                self.atlas_.pixels().data() );
}

void FontGlyphs::forget_texture() noexcept
{
    texture_.invalidate();
    uploaded_generation_ = 0; // made whole again at the next upload
}

void FontGlyphs::restore( void *context, graphics::Context &graphics ) noexcept
{
    auto &self = *static_cast<FontGlyphs *>( context );
    if( self.texture_.restorable() ) {
        static_cast<void>( self.texture_.restore( graphics ) );
    }
}

} // namespace sq::code
