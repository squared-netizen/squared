module sq.icons;

namespace sq::icons
{

std::optional<char32_t> icon_code( std::string_view name ) noexcept
{
    const auto all = icon_names();
    const auto at = std::ranges::lower_bound( all, name, {}, &IconName::name );
    if( at == all.end() || at->name != name ) {
        return std::nullopt;
    }
    return at->code;
}

std::string_view icon_set( std::string_view name ) noexcept
{
    const std::size_t dash = name.find( '-' );
    return dash == std::string_view::npos ? std::string_view{} : name.substr( 0, dash );
}

std::vector<std::string_view> icon_sets()
{
    std::vector<std::string_view> sets;
    for( const IconName &icon : icon_names() ) {
        const std::string_view set = icon_set( icon.name );
        if( !set.empty() && std::ranges::find( sets, set ) == sets.end() ) {
            sets.push_back( set );
        }
    }
    std::ranges::sort( sets );
    return sets;
}

std::vector<IconName> find_icons( std::string_view query, std::string_view set, std::size_t most )
{
    // The words, lowered; a name is lowercase already.
    std::vector<std::string> words;
    std::string word;
    for( const char c : query ) {
        if( c == ' ' || c == '-' || c == '_' ) {
            if( !word.empty() ) {
                words.push_back( std::exchange( word, {} ) );
            }
        } else {
            word += static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
        }
    }
    if( !word.empty() ) {
        words.push_back( std::move( word ) );
    }
    std::vector<IconName> found;
    for( const IconName &icon : icon_names() ) {
        if( !set.empty() && icon_set( icon.name ) != set ) {
            continue;
        }
        const bool all = std::ranges::all_of( words, [&]( const std::string &w ) {
            return icon.name.find( w ) != std::string_view::npos;
        } );
        if( all ) {
            found.push_back( icon );
            if( found.size() >= most ) {
                break;
            }
        }
    }
    return found;
}

} // namespace sq::icons
