module sq.icons;

namespace sq::icons
{

namespace
{

/// One icon: where its glyph is drawn from, and the box it is drawn in.
class IconDrawable final : public gui::Drawable
{
    public:
        IconDrawable( IconFont &font, char32_t code, float size ) noexcept
            : font_( font )
            , code_( code )
            , size_( size )
        {}

        [[nodiscard]] gui::Size minimum_size() const noexcept override { return { size_, size_ }; }

        [[nodiscard]] gui::Insets content_insets() const noexcept override { return {}; }

        void draw( gui::Painter &painter, const gui::Rectangle &rectangle,
                   graphics::Color tint ) const override
        {
            const std::optional<graphics::TextureRegion> region = font_.region( code_ );
            if( !region || region->width() <= 0 || region->height() <= 0 ) {
                return;
            }
            // As large as the box lets it be, its shape kept, in the middle.
            const float w = static_cast<float>( region->width() );
            const float h = static_cast<float>( region->height() );
            const float scale = std::min( rectangle.width / w, rectangle.height / h );
            const float dw = w * scale;
            const float dh = h * scale;
            painter.draw_region( *region,
                                 { rectangle.x + ( ( rectangle.width - dw ) * 0.5F ),
                                   rectangle.y + ( ( rectangle.height - dh ) * 0.5F ), dw, dh },
                                 tint );
        }

    private:
        IconFont &font_;
        char32_t code_;
        float size_;
};

} // namespace

IconFont::IconFont()
    : atlas_( 1024, 1024, 1024 )
{}

IconFont::~IconFont() = default;

font::FaceError IconFont::open( std::span<const std::byte> ttf )
{
    bytes_.assign( ttf.begin(), ttf.end() );
    font::Face face;
    if( const font::FaceError e = face.open_memory( bytes_ );
        e.code != font::FaceErrorCode::none ) {
        return e;
    }
    if( const font::FaceError e = fonts_.add( std::move( face ) );
        e.code != font::FaceErrorCode::none ) {
        return e;
    }
    if( const font::FaceError e = fonts_.set_pixel_size( render_pixels );
        e.code != font::FaceErrorCode::none ) {
        return e;
    }
    atlas_.clear();
    open_ = true;
    return {};
}

gui::DrawablePtr IconFont::icon( std::string_view name, float size )
{
    const std::optional<char32_t> code = icon_code( name );
    return code ? glyph( *code, size ) : nullptr;
}

gui::DrawablePtr IconFont::glyph( char32_t code, float size )
{
    return std::make_shared<IconDrawable>( *this, code, size );
}

std::optional<graphics::TextureRegion> IconFont::region( char32_t code ) noexcept
{
    if( !open_ ) {
        return std::nullopt;
    }
    const std::optional<font::AtlasGlyph> g = atlas_.glyph( fonts_, code, {} );
    if( !g || g->width == 0 || g->height == 0 ) {
        return std::nullopt;
    }
    // The texture: made whole the first time (and when the atlas started
    // again), else only what changed sent.
    const font::GlyphAtlas::Rect dirty = atlas_.dirty();
    if( !texture_made_ || atlas_.generation() != uploaded_generation_ ) {
        texture_made_ = texture_.create_alpha(
            atlas_.width(), atlas_.height(), atlas_.pixels().data(),
            { graphics::TextureRecoveryPolicy::RetainPixels, nullptr, nullptr } );
        texture_.set_filter( graphics::TextureFilter::Linear, graphics::TextureFilter::Linear );
        uploaded_generation_ = atlas_.generation();
        atlas_.clear_dirty();
    } else if( !dirty.empty() ) {
        const std::uint8_t *first =
            atlas_.pixels().data() + ( std::size_t{ dirty.y } * atlas_.width() ) + dirty.x;
        static_cast<void>(
            texture_.update( dirty.x, dirty.y, dirty.width, dirty.height, first, atlas_.width() ) );
        atlas_.clear_dirty();
    }
    if( !texture_made_ ) {
        return std::nullopt;
    }
    return graphics::TextureRegion( texture_, g->x, g->y, g->width, g->height );
}

bool IconFont::restore( const graphics::Context &graphics ) noexcept
{
    return !texture_made_ || texture_.restore( graphics );
}

} // namespace sq::icons
