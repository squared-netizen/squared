// Texture against the headless backend.
//
// Recovery is the reason this test exists. Every branch of it runs once per
// context loss on a device, which is minutes apart and hard to provoke; here
// it runs in microseconds and the assertions can see state a device cannot be
// asked about.

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
// Third-party: stb fills its context as { 0 }, which -Wextra warns of.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
#include <stb_image_write.h>
#pragma clang diagnostic pop

#include <assert.h>
#include <stdio.h>

import sq.files;
import sq.graphics;

import std;

using namespace sq;

namespace
{

std::vector<unsigned char> g_encoded;

void collect( void *, void *data, int size )
{
    const auto *bytes = static_cast<const unsigned char *>( data );
    g_encoded.insert( g_encoded.end(), bytes, bytes + size );
}

int g_regenerate_calls = 0;

bool regenerate( void *, graphics::TextureRecoveryTarget &target ) noexcept
{
    ++g_regenerate_calls;
    const unsigned char pixel[4] = { 9, 8, 7, 255 };
    return target.upload_rgba( 1, 1, pixel );
}

// An alpha texture's pixels kept by its owner, as a glyph atlas keeps its image.
std::array<std::uint8_t, 4 * 3> g_alpha_owned{};
int g_alpha_regenerated = 0;

bool regenerate_alpha( void *, graphics::TextureRecoveryTarget &target ) noexcept
{
    ++g_alpha_regenerated;
    // The wrong format first: an alpha recovery still takes either upload.
    return target.upload_alpha( 4, 3, g_alpha_owned.data() ) &&
           !target.upload_rgba( 1, 1, g_alpha_owned.data() );
}

bool regenerate_lying( void *, graphics::TextureRecoveryTarget & ) noexcept
{
    return true; // claims success, uploads nothing
}

} // namespace

int main()
{
    // Not /tmp: Termux has no writable /tmp, and this test runs on device as
    // often as on a host. TMPDIR is set there; a relative directory is the
    // fallback, and PosixFileSystem creates the root on first write either way.
    const char *tmpdir = std::getenv( "TMPDIR" );
    const std::string base = std::string{ tmpdir != nullptr ? tmpdir : "." } + "/sq_texture_test";
    files::PosixFileSystem fs{ files::PosixFileSystemRoots{
        .internal_root = base, .local_root = base, .external_root = {} } };

    // a 2x2 RGBA png written to the filesystem under test
    unsigned char source[2 * 2 * 4];
    for( int i = 0; i < 4; ++i ) {
        source[i * 4 + 0] = static_cast<unsigned char>( i * 60 );
        source[i * 4 + 1] = 1;
        source[i * 4 + 2] = 2;
        source[i * 4 + 3] = 255;
    }
    assert( stbi_write_png_to_func( collect, nullptr, 2, 2, 4, source, 2 * 4 ) );
    files::FileHandle image = fs.local( "art/hero.png" );
    assert( image.write_bytes( std::as_bytes( std::span{ g_encoded } ) ).has_value() );

    // --- load, and the generation moves ----------------------------------
    {
        graphics::Texture texture;
        const std::uint32_t before = texture.content_generation();
        assert( texture.load( image ) );
        assert( texture.valid() && texture.has_content() );
        assert( texture.width() == 2 && texture.height() == 2 );
        assert( texture.content_generation() != before );
        assert( texture.recovery_policy() == graphics::TextureRecoveryPolicy::ReloadFromAsset );
        assert( texture.restorable() );
        // ReloadFromAsset keeps no pixels: that is the whole point of it
        assert( texture.retained_recovery_bytes() == 0 );
    }

    // --- invalidate must not lose the recipe, and must move the generation
    {
        graphics::Texture texture;
        assert( texture.load( image ) );
        const std::uint32_t before = texture.content_generation();

        texture.invalidate();
        assert( !texture.valid() );
        assert( !texture.has_content() );
        assert( texture.content_generation() != before );
        assert( texture.restorable() ); // the handle is still there

        assert( texture.restore( false ) );
        assert( texture.has_content() );
        assert( texture.width() == 2 && texture.height() == 2 );
    }

    // --- context_preserved skips the work --------------------------------
    {
        graphics::Texture texture;
        assert( texture.load( image ) );
        const std::uint32_t before = texture.content_generation();
        assert( texture.restore( true ) );
        assert( texture.content_generation() == before ); // nothing happened
    }

    // --- RetainPixels costs bytes and needs no file ----------------------
    {
        graphics::Texture texture;
        assert( texture.create_rgba( 2, 2, source,
                                     graphics::TextureRecoveryOptions::retain_pixels() ) );
        assert( texture.retained_recovery_bytes() >= 2 * 2 * 4 );
        assert( texture.restorable() );

        texture.invalidate();
        assert( texture.restore( false ) );
        assert( texture.has_content() && texture.width() == 2 );
    }

    // --- create-from-memory refuses ReloadFromAsset ----------------------
    {
        graphics::Texture texture;
        graphics::TextureRecoveryOptions options; // defaults to reload
        assert( options.policy == graphics::TextureRecoveryPolicy::ReloadFromAsset );
        assert( !texture.create_rgba( 2, 2, source, options ) );
        assert( !texture.valid() );

        // and Regenerate without a callback is refused too
        graphics::TextureRecoveryOptions broken;
        broken.policy = graphics::TextureRecoveryPolicy::Regenerate;
        broken.callback = nullptr;
        assert( !texture.create_rgba( 2, 2, source, broken ) );
    }

    // --- the no-argument create paths pick a policy that works -----------
    {
        graphics::Texture texture;
        assert( texture.create_rgba( 2, 2, source ) );
        assert( texture.recovery_policy() == graphics::TextureRecoveryPolicy::RetainPixels );
        assert( texture.restorable() );

        graphics::Texture solid;
        assert( solid.create_solid(
            graphics::Color{ .red = 1.0F, .green = 0.5F, .blue = 0.0F, .alpha = 1.0F } ) );
        assert( solid.width() == 1 && solid.height() == 1 );
        assert( solid.restorable() );
    }

    // --- Regenerate runs the callback ------------------------------------
    {
        g_regenerate_calls = 0;
        graphics::Texture texture;
        assert( texture.create_rgba( 2, 2, source,
                                     graphics::TextureRecoveryOptions::regenerate( regenerate ) ) );
        assert( g_regenerate_calls == 0 ); // not called at creation
        assert( texture.retained_recovery_bytes() == 0 );

        texture.invalidate();
        assert( texture.restore( false ) );
        assert( g_regenerate_calls == 1 );
        assert( texture.width() == 1 ); // the callback's own size

        // a callback that claims success without uploading is a failure
        graphics::Texture liar;
        assert( liar.create_rgba(
            2, 2, source, graphics::TextureRecoveryOptions::regenerate( regenerate_lying ) ) );
        liar.invalidate();
        assert( !liar.restore( false ) );
    }

    // --- Discard: the signal that stops a crash after a phone call -------
    {
        graphics::Texture texture;
        assert( texture.create_rgba( 2, 2, source, graphics::TextureRecoveryOptions::discard() ) );
        const std::uint32_t built_against = texture.content_generation();
        assert( !texture.restorable() );

        texture.invalidate();
        assert( !texture.restore( false ) );
        assert( !texture.has_content() );
        assert( texture.width() == 0 && texture.height() == 0 );
        // a region built against built_against can now tell it is stale
        assert( texture.content_generation() != built_against );
    }

    // --- a missing file fails rather than half-loading --------------------
    {
        graphics::Texture texture;
        assert( !texture.load( fs.local( "art/missing.png" ) ) );
        assert( !texture.valid() );

        graphics::Texture unbound;
        assert( !unbound.load( files::FileHandle{} ) );
    }

    // --- move does not double-free or duplicate the recipe ----------------
    {
        graphics::Texture first;
        assert( first.load( image ) );
        graphics::Texture second = std::move( first );
        assert( second.has_content() && second.restorable() );
        assert( !first.valid() && !first.restorable() );
    }

    // --- restore(context) asks the context, so polarity cannot be wrong ---
    {
        graphics::Context context;
        graphics::ContextConfig config;
        config.logical_width = 320;
        config.logical_height = 240;
        assert( context.create( config ) );

        // A first context has lost nothing, so a restore through it is a
        // no-op rather than a reload. This is what stopped every application
        // reloading its assets before its first frame.
        assert( context.resources_preserved() );

        graphics::Texture texture;
        assert( texture.load( image ) );
        const std::uint32_t before = texture.content_generation();
        assert( texture.restore( context ) );
        assert( texture.content_generation() == before );

        // A texture that outlives its Context: a static, kept while Android
        // makes a new activity and the new activity a new Context. That
        // Context is a first one too, and says nothing was lost, but its
        // native context is not the one the texture was made in: the texture
        // uploads again (its old name meant nothing there: black squares).
        const std::uint64_t made_in = context.serial();
        assert( made_in != 0 && made_in == graphics::Context::latest_serial() );
        context.destroy();
        assert( context.serial() == 0 );
        graphics::Context next;
        assert( next.create( config ) && next.resources_preserved() );
        assert( next.serial() != made_in && next.serial() == graphics::Context::latest_serial() );
        const std::uint32_t outlived = texture.content_generation();
        assert( texture.restore( next ) && texture.has_content() );
        assert( texture.content_generation() != outlived );
        // Made again in this one: a restore through it is a no-op again.
        const std::uint32_t again = texture.content_generation();
        assert( texture.restore( next ) );
        assert( texture.content_generation() == again );
        // A texture made in it is good in it.
        graphics::Texture fresh;
        assert( fresh.load( image ) );
        const std::uint32_t fresh_before = fresh.content_generation();
        assert( fresh.restore( next ) && fresh.content_generation() == fresh_before );
    }

    // Leave nothing behind, including the root this test created.
    // --- a region survives a restore that puts the same pixels back -------
    {
        graphics::Texture texture;
        assert( texture.load( image ) );
        graphics::TextureRegion whole{ texture };
        assert( whole.valid() && !whole.stale() );
        assert( whole.width() == 2 && whole.height() == 2 );

        texture.invalidate();
        // the texture is gone, and the region knows without being told
        assert( !whole.valid() );
        assert( whole.stale() );

        assert( texture.restore( false ) );
        // still stale: the content came back, but it is a different upload,
        // and a region cannot know the layout matches
        assert( whole.stale() );
        assert( !whole.valid() );

        // refresh() is the caller saying it does match
        assert( whole.refresh() );
        assert( whole.valid() && !whole.stale() );
    }

    // --- Discard leaves every region into it invalid, forever -------------
    {
        graphics::Texture texture;
        assert( texture.create_rgba( 2, 2, source, graphics::TextureRecoveryOptions::discard() ) );
        graphics::TextureRegion region{ texture, 0, 0, 1, 1 };
        assert( region.valid() );

        texture.invalidate();
        assert( !texture.restore( false ) );
        assert( !region.valid() );
        assert( region.stale() );
        // and refresh cannot rescue it, because there is nothing to bind to
        assert( !region.refresh() );
    }

    // --- a subregion inherits the generation ------------------------------
    {
        graphics::Texture texture;
        assert( texture.create_rgba( 2, 2, source,
                                     graphics::TextureRecoveryOptions::retain_pixels() ) );
        graphics::TextureRegion whole{ texture };
        graphics::TextureRegion half = whole.subregion( 0, 0, 1, 2 );
        assert( half.valid() );
        assert( half.width() == 1 && half.height() == 2 );

        texture.invalidate();
        assert( !half.valid() && half.stale() );
    }

    // --- an unbacked region is invalid but never stale --------------------
    {
        graphics::TextureRegion logical{ 16, 16 };
        assert( !logical.valid() );
        assert( !logical.stale() ); // it never had a texture to lose
        assert( logical.width() == 16 );

        graphics::TextureRegion empty;
        assert( !empty.valid() && !empty.stale() );
    }

    // --- rotated storage swaps the extents, not the logical size ----------
    {
        graphics::Texture texture;
        assert( texture.create_rgba( 2, 2, source,
                                     graphics::TextureRecoveryOptions::retain_pixels() ) );
        graphics::TextureRegion upright{ texture, 0, 0, 2, 1, false };
        graphics::TextureRegion turned{ texture, 0, 0, 2, 1, true };
        assert( upright.width() == turned.width() );
        assert( upright.height() == turned.height() );
        assert( !upright.rotated_clockwise() && turned.rotated_clockwise() );
        // storage extents differ even though the logical size does not
        assert( upright.u2() != turned.u2() );
    }

    // --- alpha textures (12.3d): one byte a texel, updated in place --------
    {
        graphics::Texture texture;
        assert( texture.format() == graphics::TextureFormat::Rgba8 );
        const std::array<std::uint8_t, 4 * 3> zeros{};
        // ReloadFromAsset is refused, as for RGBA from memory.
        assert( !texture.create_alpha( 4, 3, zeros.data(), graphics::TextureRecoveryOptions{} ) );
        assert( !texture.create_alpha( 0, 3, zeros.data(),
                                       graphics::TextureRecoveryOptions::retain_pixels() ) );
        assert( !texture.update( 0, 0, 1, 1, zeros.data(), 1 ) ); // no content yet
        assert( texture.create_alpha( 4, 3, zeros.data(),
                                      graphics::TextureRecoveryOptions::retain_pixels() ) );
        assert( texture.format() == graphics::TextureFormat::Alpha8 );
        assert( graphics::texel_bytes( texture.format() ) == 1 );
        assert( texture.retained_recovery_bytes() >= 12 );
        graphics::TextureRegion region{ texture, 1, 1, 2, 2, false };
        const std::uint32_t generation = texture.content_generation();

        // A 2 x 2 patch, from a buffer 3 texels wide.
        const std::array<std::uint8_t, 6> patch{ 10, 11, 99, 20, 21, 99 };
        assert( texture.update( 1, 1, 2, 2, patch.data(), 3 ) );
        assert( texture.content_generation() == generation ); // regions stay valid
        assert( region.valid() );
        // Refused: outside, a stride under the width, null pixels, empty.
        assert( !texture.update( 3, 0, 2, 1, patch.data(), 3 ) );
        assert( !texture.update( 0, 2, 1, 2, patch.data(), 3 ) );
        assert( !texture.update( -1, 0, 1, 1, patch.data(), 3 ) );
        assert( !texture.update( 0, 0, 2, 1, patch.data(), 1 ) );
        assert( !texture.update( 0, 0, 1, 1, nullptr, 1 ) );
        assert( !texture.update( 0, 0, 0, 1, patch.data(), 1 ) );

        // The retained copy followed the update: lost and restored, still Alpha8.
        texture.invalidate();
        assert( texture.restore( false ) );
        assert( texture.format() == graphics::TextureFormat::Alpha8 );
        assert( texture.width() == 4 && texture.height() == 3 );

        // Moved: the format goes with it.
        graphics::Texture moved{ std::move( texture ) };
        assert( moved.format() == graphics::TextureFormat::Alpha8 );
        // NOLINTNEXTLINE(bugprone-use-after-move): a moved-from texture is empty, by contract
        assert( texture.format() == graphics::TextureFormat::Rgba8 );

        // Regenerated by its owner, who keeps the pixels: nothing kept here.
        graphics::Texture atlas;
        assert( atlas.create_alpha(
            4, 3, g_alpha_owned.data(),
            graphics::TextureRecoveryOptions::regenerate( &regenerate_alpha ) ) );
        assert( atlas.retained_recovery_bytes() == 0 );
        assert( atlas.update( 0, 0, 4, 3, g_alpha_owned.data(), 4 ) );
        atlas.invalidate();
        assert( atlas.restore( false ) );
        assert( g_alpha_regenerated == 1 );
        assert( atlas.format() == graphics::TextureFormat::Alpha8 );

        // RGBA after alpha on the same object: the format follows the upload.
        assert(
            atlas.create_rgba( 1, 1, source, graphics::TextureRecoveryOptions::retain_pixels() ) );
        assert( atlas.format() == graphics::TextureFormat::Rgba8 );
        // An RGBA update: 4 bytes a texel.
        assert( atlas.update( 0, 0, 1, 1, source, 1 ) );
    }

    assert( image.remove().has_value() );
    assert( fs.local( "art" ).remove().has_value() );
    assert( fs.local( "" ).remove().has_value() );

    std::printf( "texture: all assertions passed  sizeof(Texture)=%zu "
                 "TextureRegion=%zu AtlasRegion=%zu\n",
                 sizeof( graphics::Texture ), sizeof( graphics::TextureRegion ),
                 sizeof( graphics::AtlasRegion ) );
    return 0;
}
