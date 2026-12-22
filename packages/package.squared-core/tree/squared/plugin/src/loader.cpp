// sq.plugin's app side (loader.cppm).

module;

#include <dlfcn.h>

module sq.plugin;

import std;

namespace sq::plugin
{

namespace
{

PluginError fail( PluginErrorCode code, std::uint32_t at = 0 ) noexcept
{
    return PluginError{ .code = code, .system = 0, .at = at };
}

void tell( std::string *detail, const char *text )
{
    if( detail != nullptr && text != nullptr ) {
        *detail = text;
    }
}

} // namespace

PluginResult<Library *> load( const std::filesystem::path &path, std::string *detail ) noexcept
{
    std::error_code error;
    if( !std::filesystem::is_regular_file( path, error ) ) {
        return std::unexpected( fail( PluginErrorCode::NotFound ) );
    }
    void *handle = ::dlopen( path.c_str(), RTLD_NOW | RTLD_LOCAL );
    if( handle == nullptr ) {
        tell( detail, ::dlerror() );
        return std::unexpected( fail( PluginErrorCode::NotALibrary ) );
    }
    // entry_name is a string literal's view: its data() ends in a zero.
    using EntryFunction = const Entry *( * )() noexcept;
    const auto entry = reinterpret_cast<EntryFunction>( ::dlsym( handle, entry_name.data() ) );
    const Entry *given = entry != nullptr ? entry() : nullptr;
    if( given == nullptr || given->magic != entry_magic ) {
        return std::unexpected( fail( PluginErrorCode::NoEntry ) );
    }
    if( given->interface != interface_version ) {
        return std::unexpected( fail( PluginErrorCode::OtherInterface, given->interface ) );
    }
    if( given->library == nullptr ) {
        tell( detail, given->failure );
        return std::unexpected( fail( PluginErrorCode::MakeFailed ) );
    }
    return static_cast<Library *>( given->library );
}

std::string SafeStart::crashed() const
{
    std::ifstream in( file_ );
    std::string id;
    std::getline( in, id );
    return id;
}

bool SafeStart::loading( std::string_view id ) const
{
    std::ofstream out( file_, std::ios::trunc );
    out << id << '\n';
    out.flush();
    return static_cast<bool>( out );
}

void SafeStart::started() const noexcept
{
    std::error_code error;
    std::filesystem::remove( file_, error );
}

} // namespace sq::plugin
