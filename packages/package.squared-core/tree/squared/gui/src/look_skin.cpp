module sq.gui;

import sq.graphics;
import std;

namespace sq::gui
{

LookSkin::LookSkin( const Skin &window, const Tokens &tokens )
    : skin_( window )
    , tokens_( tokens )
{
    const TokenArt art = make_token_art( tokens );
    auto made = std::make_unique<graphics::Texture>();
    if( !made->create_rgba(
            art.width, art.height, art.pixels.data(),
            { graphics::TextureRecoveryPolicy::RetainPixels, nullptr, nullptr } ) ) {
        return;
    }
    made->set_filter( graphics::TextureFilter::Linear, graphics::TextureFilter::Linear );
    apply_tokens( skin_, tokens, token_regions( *made, art ) );
    art_ = std::move( made );
}

void LookSkin::restore( graphics::Context &graphics )
{
    if( art_ != nullptr ) {
        static_cast<void>( art_->restore( graphics ) );
    }
}

} // namespace sq::gui
