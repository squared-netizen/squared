// What a skin's files can get wrong is an answer, not a throw: fonts and
// nine-patches made from values a file gave.
import std;
import sq.gui;
import sq.graphics;

using namespace sq::gui;

namespace
{

int failures = 0;

void check( bool ok, const char *what )
{
    if( !ok ) {
        std::println( "FAILED: {}", what );
        ++failures;
    }
}

template<class T>
bool is( const ResourceResult<T> &result, ResourceErrorCode code )
{
    return !result.has_value() && result.error().code == code &&
           std::string_view( result.error().what() ) == describe( code );
}

constexpr std::string_view k_font =
    "info face=\"t\" size=16 bold=0 italic=0 charset=\"\" unicode=1 stretchH=100 "
    "smooth=1 aa=1 padding=0,0,0,0 spacing=1,1\n"
    "common lineHeight=16 base=12 scaleW=64 scaleH=64 pages=1 packed=0\n"
    "page id=0 file=\"t.png\"\n"
    "chars count=1\n"
    "char id=65 x=0 y=0 width=8 height=12 xoffset=0 yoffset=2 xadvance=9 page=0 chnl=15\n";

sq::graphics::BitmapFont font()
{
    sq::graphics::BitmapFont made;
    check( made.load( k_font ).has_value(), "the test's font loads" );
    return made;
}

void fonts()
{
    using enum ResourceErrorCode;
    for( const char *bad : { "", "/etc/a.fnt", "../a.fnt", "a//b.fnt", "a\\b.fnt" } ) {
        check( is( FontResource::named( bad ), BadFontPath ), "a font's path stays in its folder" );
    }
    const auto named = FontResource::named( "fonts/a.fnt" );
    check( named.has_value() && !named->resolved() && named->descriptor_path() == "fonts/a.fnt",
           "a font by name has no metrics yet" );

    const std::vector<sq::graphics::TextureRegion> page{ sq::graphics::TextureRegion( 64, 64 ) };
    check( is( FontResource::resolved_from( "../a.fnt", font(), page ), BadFontPath ),
           "a resolved font's path is checked too" );
    check( is( FontResource::resolved_from( "a.fnt", {}, page ), FontNotLoaded ),
           "a font that did not load" );
    check( is( FontResource::resolved_from( "a.fnt", font(), {} ), WrongFontPages ),
           "a font with no picture for its page" );
    for( const float bad : { 0.0F, -1.0F, std::numeric_limits<float>::quiet_NaN(),
                             std::numeric_limits<float>::infinity() } ) {
        check( is( FontResource::resolved_from( "a.fnt", font(), page, bad ), BadFontScale ),
               "a font's scale is above 0" );
    }
    const auto resolved = FontResource::resolved_from( "a.fnt", font(), page, 0.5F );
    check( resolved.has_value() && resolved->resolved() && resolved->scale() == 0.5F &&
               resolved->pages().size() == 1,
           "a good one has its metrics, pages and scale" );
}

void nine_patches()
{
    using enum ResourceErrorCode;
    const sq::graphics::TextureRegion region( 16, 8 );
    constexpr int most = std::numeric_limits<int>::max();
    for( const NinePatchSplits bad :
         { NinePatchSplits{ -1, 0, 0, 0 }, NinePatchSplits{ 10, 0, 7, 0 },
           NinePatchSplits{ 0, 5, 0, 4 }, NinePatchSplits{ most, 0, most, 0 } } ) {
        check( is( NinePatchDrawable::make( region, bad ), SplitsPastRegion ),
               "splits past the region are refused" );
    }
    check( NinePatchDrawable::make( region, { 8, 4, 8, 4 } ).has_value(),
           "splits that meet in the middle are not" );

    Skin skin;
    check( is( skin.add_nine_patch_drawable( "bad", region, { 17, 0, 0, 0 } ), SplitsPastRegion ) &&
               !skin.drawable( "bad" ),
           "a refused nine-patch is not in the skin" );
    check( is( skin.add_nine_patch_drawable( "bad", sq::graphics::AtlasRegion{} ), NoSplits ),
           "an atlas region with no splits" );
    check( skin.add_nine_patch_drawable( "good", region, { 4, 2, 4, 2 } ).has_value() &&
               skin.drawable( "good" ),
           "a good one is" );
}

} // namespace

int main()
{
    fonts();
    nine_patches();
    if( failures == 0 ) {
        std::println( "gui resources: all checks passed" );
    }
    return failures == 0 ? 0 : 1;
}
