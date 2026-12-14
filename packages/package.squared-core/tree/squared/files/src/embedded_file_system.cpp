module;

#include <stdio.h>

module sq.files;

import std;

namespace sq::files
{

namespace
{

std::unexpected<FileError> fail( FileErrorCode code ) noexcept
{
    return std::unexpected( FileError{ .code = code } );
}

/// The part of `file` after the directory `directory`; empty when it is not under it.
[[nodiscard]] std::string_view under( std::string_view file, std::string_view directory ) noexcept
{
    if( directory.empty() ) {
        return file;
    }
    if( file.size() <= directory.size() + 1 || !file.starts_with( directory ) ) {
        return {};
    }
    if( file[directory.size()] != '/' ) {
        return {};
    }
    return file.substr( directory.size() + 1 );
}

} // namespace

const EmbeddedFile *EmbeddedFileSystem::find( FileType type, std::string_view path ) const noexcept
{
    if( type != FileType::Internal ) {
        return nullptr;
    }
    for( const EmbeddedFile &file : files_ ) {
        if( file.path == path ) {
            return &file;
        }
    }
    return nullptr;
}

bool EmbeddedFileSystem::exists( FileType type, std::string_view path ) const noexcept
{
    return find( type, path ) != nullptr || is_directory( type, path );
}

bool EmbeddedFileSystem::is_directory( FileType type, std::string_view path ) const noexcept
{
    if( type != FileType::Internal ) {
        return false;
    }
    for( const EmbeddedFile &file : files_ ) {
        if( !under( file.path, path ).empty() ) {
            return true;
        }
    }
    return false;
}

std::uint64_t EmbeddedFileSystem::length( FileType type, std::string_view path ) const noexcept
{
    const EmbeddedFile *file = find( type, path );
    return file != nullptr ? file->bytes.size() : 0;
}

MapResult EmbeddedFileSystem::map( FileType type, std::string_view path ) const
{
    if( type != FileType::Internal ) {
        return fail( FileErrorCode::NotSupported );
    }
    const EmbeddedFile *file = find( type, path );
    if( file == nullptr ) {
        if( is_directory( type, path ) ) {
            return fail( FileErrorCode::IsADirectory );
        }
        return fail( FileErrorCode::NotFound );
    }
    // Already in the program's own read-only pages: nothing to give back.
    const std::span<const std::byte> bytes = std::as_bytes( file->bytes );
    return MappedFile( bytes, true, nullptr, nullptr );
}

FileReadResult EmbeddedFileSystem::read( FileType type, std::string_view path ) const
{
    if( type != FileType::Internal ) {
        return fail( FileErrorCode::NotSupported ); // bundled files only
    }
    const EmbeddedFile *file = find( type, path );
    if( file == nullptr ) {
        return fail( is_directory( type, path ) ? FileErrorCode::IsADirectory
                                                : FileErrorCode::NotFound );
    }
    const std::span<const std::byte> bytes = std::as_bytes( file->bytes );
    return std::vector<std::byte>( bytes.begin(), bytes.end() );
}

FileResult EmbeddedFileSystem::write( FileType /*type*/, std::string_view /*path*/,
                                      std::span<const std::byte> /*bytes*/, bool /*append*/ )
{
    return fail( FileErrorCode::ReadOnly );
}

FileResult EmbeddedFileSystem::write_atomically( FileType /*type*/, std::string_view /*path*/,
                                                 std::span<const std::byte> /*bytes*/ )
{
    return fail( FileErrorCode::ReadOnly );
}

std::string EmbeddedFileSystem::resolve_platform_path( FileType /*type*/,
                                                       std::string_view /*path*/ ) const
{
    return {};
}

FileResult EmbeddedFileSystem::list( FileType type, std::string_view path,
                                     std::vector<std::string> &names ) const
{
    names.clear();
    if( type != FileType::Internal ) {
        return fail( FileErrorCode::NotSupported );
    }
    if( find( type, path ) != nullptr ) {
        return fail( FileErrorCode::NotADirectory );
    }
    for( const EmbeddedFile &file : files_ ) {
        const std::string_view rest = under( file.path, path );
        if( !rest.empty() ) {
            names.emplace_back( rest.substr( 0, rest.find( '/' ) ) );
        }
    }
    if( names.empty() && !path.empty() ) {
        return fail( FileErrorCode::NotFound );
    }
    std::sort( names.begin(), names.end() );
    names.erase( std::unique( names.begin(), names.end() ), names.end() );
    return {};
}

FileResult EmbeddedFileSystem::make_directories( FileType /*type*/, std::string_view /*path*/ )
{
    return fail( FileErrorCode::ReadOnly );
}

FileResult EmbeddedFileSystem::remove( FileType /*type*/, std::string_view /*path*/ )
{
    return fail( FileErrorCode::ReadOnly );
}

} // namespace sq::files
