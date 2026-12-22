// The GPU half of Texture for the Vulkan backend: not drawn yet.
//
// kit.vulkan's first checkpoint (squared-pg docs/plans/kit-vulkan.md,
// Sprint 2) measures the bring-up alone: the Context clears and presents,
// and survives pause, resume and rotation. Until the sprite pipeline lands,
// this is the null backend's Texture, so everything above it builds and runs
// and draws nothing but the clears.

module sq.graphics;

import std;

namespace sq::graphics
{

namespace
{

/** @brief Next headless texture name. Zero stays reserved for "no object". */
unsigned int g_next_name = 1;

} // namespace

bool Texture::upload_rgba( int width, int height, const std::uint8_t *pixels ) noexcept
{
    if( width <= 0 || height <= 0 || pixels == nullptr ) {
        return false;
    }

    // A name made in an earlier native context means nothing in this one,
    // and may be another object's here: never reused.
    if( context_serial_ != Context::latest_serial() ) {
        handle_ = 0;
    }
    if( handle_ == 0 ) {
        handle_ = g_next_name++;
    }

    // GL unpacks rows on a four-byte boundary by default. RGBA is always
    // aligned, but this class uploads whatever a recovery callback hands it,
    // and a one-pixel solid texture is four bytes wide. Setting it to 1 costs
    // nothing and removes a whole class of surprise.

    width_ = width;
    height_ = height;
    invalidated_ = false;
    format_ = TextureFormat::Rgba8;
    context_serial_ = Context::latest_serial();
    ++content_generation_;

    apply_sampling();
    return true;
}

bool Texture::upload_alpha( int width, int height, const std::uint8_t *pixels ) noexcept
{
    if( width <= 0 || height <= 0 || pixels == nullptr ) {
        return false;
    }
    // A name made in an earlier native context means nothing in this one,
    // and may be another object's here: never reused.
    if( context_serial_ != Context::latest_serial() ) {
        handle_ = 0;
    }
    if( handle_ == 0 ) {
        handle_ = g_next_name++;
    }
    width_ = width;
    height_ = height;
    invalidated_ = false;
    format_ = TextureFormat::Alpha8;
    context_serial_ = Context::latest_serial();
    ++content_generation_;
    apply_sampling();
    return true;
}

void Texture::update_backend( int x, int y, int width, int height, const std::uint8_t *pixels,
                              int stride ) noexcept
{
    // Checked by update(); nothing to draw into.
    static_cast<void>( x );
    static_cast<void>( y );
    static_cast<void>( width );
    static_cast<void>( height );
    static_cast<void>( pixels );
    static_cast<void>( stride );
}

void Texture::apply_sampling() noexcept
{
    // Sampling state is recorded on the texture and applied by nothing.
}

void Texture::destroy_backend_object() noexcept
{
    handle_ = 0;
}

void Texture::destroy() noexcept
{
    destroy_backend_object();
    width_ = 0;
    height_ = 0;
    pixels_.clear();
    pixels_.shrink_to_fit();
    invalidated_ = false;
    ++content_generation_;
}

void Texture::set_filter( TextureFilter minification, TextureFilter magnification ) noexcept
{
    minification_ = minification;
    magnification_ = magnification;
    apply_sampling();
}

void Texture::set_wrap( TextureWrap horizontal, TextureWrap vertical ) noexcept
{
    horizontal_wrap_ = horizontal;
    vertical_wrap_ = vertical;
    apply_sampling();
}

void Texture::bind( unsigned int unit ) const noexcept
{
    static_cast<void>( unit );
}

} // namespace sq::graphics
