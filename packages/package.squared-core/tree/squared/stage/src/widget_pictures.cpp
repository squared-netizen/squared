module sq.stage;

import sq.graphics;
import std;

namespace sq
{

std::vector<std::string> save_widget_pictures( std::span<const WidgetPicture> pictures,
                                               const std::filesystem::path &directory )
{
    std::vector<std::string> written;
    std::error_code failed;
    std::filesystem::create_directories( directory, failed );
    for( const WidgetPicture &one : pictures ) {
        const std::vector<std::byte> png =
            graphics::encode_png( one.width, one.height, one.rgba );
        // A name is a layout's word; one with a slash is no file's.
        if( png.empty() || one.name.empty() || one.name.contains( '/' ) ) {
            continue;
        }
        std::ofstream file( directory / ( one.name + ".png" ), std::ios::binary );
        file.write( reinterpret_cast<const char *>( png.data() ),
                    static_cast<std::streamsize>( png.size() ) );
        file.close();
        if( !file ) {
            continue;
        }
        const std::filesystem::path about = directory / ( one.name + ".json" );
        if( !std::filesystem::exists( about, failed ) ) {
            std::ofstream words( about );
            words << std::format( "{{\n  \"name\": \"{}\",\n  \"width\": {},\n  \"height\": {}\n}}\n",
                                  one.name, std::lround( one.across ), std::lround( one.down ) );
        }
        written.push_back( one.name );
    }
    return written;
}

} // namespace sq
