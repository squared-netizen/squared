// sq.plugin's app side (loader.cppm).

module;

#include <dlfcn.h>

module sq.plugin;

import sq.version;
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

/// The warning `load` gives when the library's squared is not this app's.
void compare_squared( void *handle, std::string *warning )
{
    if( warning == nullptr ) {
        return;
    }
    warning->clear();
    using Text = const char *( * )() noexcept;
    const auto commit_of = reinterpret_cast<Text>( ::dlsym( handle, "sq_plugin_squared_commit" ) );
    const auto build_of = reinterpret_cast<Text>( ::dlsym( handle, "sq_plugin_build_id" ) );
    const std::string_view mine = sq::version::stamp().squared_commit;
    if( commit_of == nullptr ) {
        *warning = "the library is from before squared 1.68.0: which squared it was built from is "
                   "not known";
        return;
    }
    const char *theirs_text = commit_of();
    const std::string_view theirs = theirs_text != nullptr ? theirs_text : "?";
    if( theirs == "?" || mine == "?" || theirs == mine ) {
        return; // the same squared, or one side cannot tell
    }
    const char *build_text = build_of != nullptr ? build_of() : nullptr;
    const std::string_view build = build_text != nullptr ? build_text : "";
    *warning = std::format(
        "the library was built from squared {} (build {}), this app from squared {} (build {}): "
        "build both from the same squared",
        theirs.substr( 0, 7 ), build.empty() ? "none" : build.substr( 0, 12 ), mine.substr( 0, 7 ),
        sq::version::build_id().empty() ? "none" : sq::version::build_id().substr( 0, 12 ) );
}

} // namespace

PluginResult<Library *> load( const std::filesystem::path &path, std::string *detail,
                              std::string *warning ) noexcept
{
    if( warning != nullptr ) {
        warning->clear();
    }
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
    compare_squared( handle, warning );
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

PluginSwitches::PluginSwitches( std::filesystem::path file )
    : file_( std::move( file ) )
{
    std::ifstream in( file_ );
    for( std::string line; std::getline( in, line ); ) {
        if( line == "*" ) {
            all_off_ = true;
        } else if( !line.empty() && std::ranges::find( ids_, line ) == ids_.end() ) {
            ids_.push_back( std::move( line ) );
        }
    }
}

bool PluginSwitches::set_all_off( bool off )
{
    all_off_ = off;
    return keep();
}

bool PluginSwitches::off( std::string_view id ) const noexcept
{
    return all_off_ || std::ranges::find( ids_, id ) != ids_.end();
}

bool PluginSwitches::turn_off( std::string_view id )
{
    if( id.empty() || std::ranges::find( ids_, id ) != ids_.end() ) {
        return !id.empty();
    }
    ids_.emplace_back( id );
    return keep();
}

bool PluginSwitches::turn_on( std::string_view id )
{
    const auto at = std::ranges::find( ids_, id );
    if( at == ids_.end() ) {
        return false;
    }
    ids_.erase( at );
    return keep();
}

bool PluginSwitches::keep() const
{
    std::error_code error;
    if( !all_off_ && ids_.empty() ) {
        std::filesystem::remove( file_, error );
        return !std::filesystem::exists( file_, error );
    }
    std::ofstream out( file_, std::ios::trunc );
    if( all_off_ ) {
        out << "*\n";
    }
    for( const std::string &id : ids_ ) {
        out << id << '\n';
    }
    out.flush();
    return static_cast<bool>( out );
}

StartStreak::StartStreak( std::filesystem::path file )
    : file_( std::move( file ) )
{
    {
        std::ifstream in( file_ );
        in >> failed_;
        if( !in || failed_ < 0 ) {
            failed_ = 0;
        }
    }
    std::ofstream out( file_, std::ios::trunc );
    out << failed_ + 1 << '\n'; // this start, until it is clean
}

void StartStreak::started() const noexcept
{
    std::error_code error;
    std::filesystem::remove( file_, error );
}

} // namespace sq::plugin
