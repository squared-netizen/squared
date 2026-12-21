// The Console's renderer: layout() decides where every character goes; this
// file hands its quads to sq.graphics' SpriteBatch, one 8x8 glyph from the
// font texture each, so the console draws on every graphics backend.
//
// The batch holds 128 sprites: 32 bytes a corner makes that 16 KB, the same
// memory the old GLES renderer's 512 eight-byte quads took. A full phone
// screen (about 1,900 characters) is then 15 draws rather than 4, which a
// frame does not notice; a bigger batch would cost RAM first.

module sq.console;

import sq.graphics;
import std;

namespace sq::console
{

namespace
{

namespace graphics = sq::graphics;

// Straight alpha, in Colour's order.
constexpr std::array<graphics::Color, colour_count> palette = { {
    { 0.86F, 0.88F, 0.90F, 1.00F }, // text
    { 1.00F, 0.78F, 0.30F, 1.00F }, // warning
    { 1.00F, 0.42F, 0.40F, 1.00F }, // error
    { 0.55F, 0.60F, 0.66F, 1.00F }, // dim
    { 0.04F, 0.05F, 0.07F, 0.88F }, // background
    { 0.30F, 0.55F, 0.95F, 0.85F }, // cursor
    { 0.62F, 0.78F, 1.00F, 1.00F }, // title
} };

constexpr int glyph_size = 8;

} // namespace

Renderer::~Renderer()
{
    destroy();
}

bool Renderer::create() noexcept
{
    destroy();

    // Made here and gone when create() returns: 8 KB of texels on the stack
    // rather than kept. The font is built again on context loss, by create(),
    // so the texture keeps no copy.
    std::array<std::uint8_t, atlas_bytes> texels{};
    build_atlas( texels );
    const bool made = batch_.initialize( batch_quads ) &&
                      atlas_.create_alpha( static_cast<int>( atlas_width ),
                                           static_cast<int>( atlas_height ), texels.data(),
                                           graphics::TextureRecoveryOptions::discard() );
    if( !made ) {
        destroy();
        return false;
    }
    atlas_.set_filter( graphics::TextureFilter::Nearest, graphics::TextureFilter::Nearest );
    return true;
}

void Renderer::draw( const Console &console, const Frame &frame, int width, int height ) noexcept
{
    if( !valid() || width <= 0 || height <= 0 ) {
        return;
    }
    const graphics::OrthographicCamera camera{ static_cast<float>( width ),
                                               static_cast<float>( height ),
                                               graphics::CoordinateOrigin::TopLeft };
    if( !batch_.begin( camera ) ) {
        return;
    }
    // A clipped widget may have left a scissor behind; the console is the
    // whole viewport.
    batch_.clear_clip();
    layout( console, frame, [this]( const Quad &quad ) {
        const graphics::TextureRegion glyph{ atlas_, ( quad.glyph % 16 ) * glyph_size,
                                             ( quad.glyph / 16 ) * glyph_size, glyph_size,
                                             glyph_size };
        batch_.draw( glyph, static_cast<float>( quad.x ), static_cast<float>( quad.y ),
                     static_cast<float>( quad.width ), static_cast<float>( quad.height ),
                     palette[static_cast<std::size_t>( quad.colour )] );
    } );
    batch_.end();
}

void Renderer::invalidate() noexcept
{
    // These objects belong to the lost context; deleting them would free
    // unrelated objects in the new one.
    batch_.invalidate();
    atlas_.invalidate();
}

void Renderer::destroy() noexcept
{
    batch_.destroy();
    atlas_.destroy();
}

} // namespace sq::console
