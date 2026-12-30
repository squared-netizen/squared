module sq.gui;

import std;

namespace sq::gui
{

DrawablePtr resolve_atlas_drawable( const graphics::TextureAtlas &atlas,
                                    std::string_view resource_name )
{
    const auto *region = atlas.find_region( std::string( resource_name ) );
    if( !region ) {
        return {};
    }
    const auto &splits = region->splits();
    if( !splits ) {
        return std::make_shared<RegionDrawable>( region->region() );
    }
    const auto &split = *splits;
    std::optional<Insets> insets;
    if( const auto &pads = region->pads() ) {
        const auto &pad = *pads;
        insets = Insets{ static_cast<float>( pad[0] ), static_cast<float>( pad[2] ),
                         static_cast<float>( pad[1] ), static_cast<float>( pad[3] ) };
    }
    // Splits past their own region (a damaged atlas) resolve to nothing, as a
    // name it does not have does: the skin's loader says which.
    return NinePatchDrawable::make(
               region->region(), NinePatchSplits{ split[0], split[2], split[1], split[3] }, insets )
        .value_or( DrawablePtr{} );
}

} // namespace sq::gui
