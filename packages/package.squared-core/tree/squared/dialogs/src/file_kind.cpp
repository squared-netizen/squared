// New files and folders (file_kind.cppm).

module;

#include <errno.h>
#include <stdio.h>

module sq.dialogs;

import std;

namespace sq
{

namespace
{

/// `text` as a C++ or Lua identifier: what is no letter, digit or `_` is `_`.
[[nodiscard]] std::string identifier( std::string_view text )
{
    std::string out;
    for( const char c : text ) {
        const bool digit = c >= '0' && c <= '9';
        const bool letter = ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' );
        if( digit && out.empty() ) {
            out += '_';
        }
        out += digit || letter ? c : '_';
    }
    return out;
}

} // namespace

std::vector<FileKind> with_plain_kinds( std::vector<FileKind> kinds )
{
    kinds.push_back( { .name = "Any file" } );
    kinds.push_back( { .name = "Folder", .folder = true } );
    return kinds;
}

bool is_file_name( std::string_view name ) noexcept
{
    return !name.empty() && name != "." && name != ".." && !name.contains( '/' );
}

std::string file_kind_text( const FileKind &kind, const std::filesystem::path &path )
{
    const std::string name = path.stem().string();
    const std::array<std::pair<std::string_view, std::string>, 3> fills{
        { { "{name}", name },
          { "{id}", identifier( name ) },
          { "{folder}", identifier( path.parent_path().filename().string() ) } }
    };
    std::string out;
    std::string_view rest = kind.text;
    while( !rest.empty() ) {
        bool filled = false;
        for( const auto &[mark, with] : fills ) {
            if( rest.starts_with( mark ) ) {
                out += with;
                rest.remove_prefix( mark.size() );
                filled = true;
                break;
            }
        }
        if( !filled ) {
            out += rest.front();
            rest.remove_prefix( 1 );
        }
    }
    return out;
}

std::string make_file( const FileKind &kind, const std::filesystem::path &path )
{
    const std::string name = path.filename().string();
    std::error_code error;
    if( std::filesystem::exists( std::filesystem::symlink_status( path, error ) ) ) {
        return name + " is there already";
    }
    if( kind.folder ) {
        std::filesystem::create_directory( path, error );
        return error ? name + ": " + error.message() : std::string();
    }
    // Exclusive: a file made since the look above is not written over.
    std::FILE *file = ::fopen( path.c_str(), "wbx" );
    if( file == nullptr ) {
        const int why = errno;
        return name + ": " + std::generic_category().message( why );
    }
    const std::string text = file_kind_text( kind, path );
    const bool wrote = ::fwrite( text.data(), 1, text.size(), file ) == text.size();
    if( ::fclose( file ) != 0 || !wrote ) {
        std::filesystem::remove( path, error ); // half a file is none
        return name + ": could not be written (is the storage full?)";
    }
    return {};
}

} // namespace sq
