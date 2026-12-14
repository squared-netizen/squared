module;

#include <stdio.h>

module sq.files;

import std;

namespace sq::files
{

namespace
{

/** @brief Return the offset just past the last separator, or zero. */
std::size_t name_offset( std::string_view path ) noexcept
{
    const std::size_t separator = path.find_last_of( '/' );
    return separator == std::string_view::npos ? 0 : separator + 1;
}

/** @brief Join two path fragments with a single separator. */
std::string join( std::string_view left, std::string_view right )
{
    if( left.empty() ) {
        return std::string{ right };
    }
    if( right.empty() ) {
        return std::string{ left };
    }

    std::string result;
    result.reserve( left.size() + right.size() + 1 );
    result.assign( left );
    if( result.back() != '/' ) {
        result.push_back( '/' );
    }
    if( right.front() == '/' ) {
        result.append( right.substr( 1 ) );
    } else {
        result.append( right );
    }
    return result;
}

/** @brief Why a handle bound to no file system fails: it names no file. */
std::unexpected<FileError> unbound() noexcept
{
    return std::unexpected( FileError{ .code = FileErrorCode::InvalidPath } );
}

} // namespace

FileHandle::FileHandle( FileSystem &system, FileType type, std::string path ) noexcept
    : system_( &system )
    , type_( type )
    , path_( std::move( path ) )
{}

std::string_view FileHandle::name() const noexcept
{
    return std::string_view{ path_ }.substr( name_offset( path_ ) );
}

std::string_view FileHandle::extension() const noexcept
{
    const std::string_view final_name = name();
    const std::size_t dot = final_name.find_last_of( '.' );
    if( dot == std::string_view::npos || dot == 0 ) {
        return {};
    }
    return final_name.substr( dot + 1 );
}

std::string_view FileHandle::name_without_extension() const noexcept
{
    const std::string_view final_name = name();
    const std::size_t dot = final_name.find_last_of( '.' );
    if( dot == std::string_view::npos || dot == 0 ) {
        return final_name;
    }
    return final_name.substr( 0, dot );
}

FileHandle FileHandle::child( std::string_view name ) const
{
    if( system_ == nullptr ) {
        return {};
    }
    return FileHandle{ *system_, type_, join( path_, name ) };
}

FileHandle FileHandle::sibling( std::string_view name ) const
{
    return parent().child( name );
}

FileHandle FileHandle::parent() const
{
    if( system_ == nullptr ) {
        return {};
    }
    const std::size_t offset = name_offset( path_ );
    if( offset == 0 ) {
        return FileHandle{ *system_, type_, std::string{} };
    }
    return FileHandle{ *system_, type_, path_.substr( 0, offset - 1 ) };
}

bool FileHandle::exists() const noexcept
{
    return system_ != nullptr && system_->exists( type_, path_ );
}

bool FileHandle::is_directory() const noexcept
{
    return system_ != nullptr && system_->is_directory( type_, path_ );
}

std::uint64_t FileHandle::length() const noexcept
{
    return system_ == nullptr ? 0U : system_->length( type_, path_ );
}

MapResult FileHandle::map() const
{
    if( system_ == nullptr ) {
        return unbound();
    }
    return system_->map( type_, path_ );
}

FileReadResult FileHandle::read_bytes() const
{
    if( system_ == nullptr ) {
        return unbound();
    }
    return system_->read( type_, path_ );
}

FileTextResult FileHandle::read_string() const
{
    const FileReadResult raw = read_bytes();
    if( !raw.has_value() ) {
        return std::unexpected( raw.error() );
    }
    std::string text( raw->size(), '\0' );
    if( !raw->empty() ) {
        std::memcpy( text.data(), raw->data(), raw->size() );
    }
    return text;
}

FileResult FileHandle::write_bytes( std::span<const std::byte> bytes, bool append ) const
{
    if( system_ == nullptr ) {
        return unbound();
    }

    // libGDX creates missing parent directories on write, and callers expect
    // it. Done here rather than in a backend so every backend inherits it.
    // Costs one directory walk per write; priority 2 over priority 3, and it
    // allocates nothing beyond the resolved path.
    const FileHandle directory = parent();
    if( !directory.path().empty() ) {
        if( FileResult made = directory.make_directories(); !made.has_value() ) {
            return made;
        }
    }

    return system_->write( type_, path_, bytes, append );
}

FileResult FileHandle::write_string( std::string_view text, bool append ) const
{
    const auto *first = reinterpret_cast<const std::byte *>( text.data() );
    return write_bytes( std::span<const std::byte>{ first, text.size() }, append );
}

FileResult FileHandle::write_atomically( std::span<const std::byte> bytes ) const
{
    if( system_ == nullptr ) {
        return unbound();
    }
    const FileHandle directory = parent();
    if( !directory.path().empty() ) {
        if( FileResult made = directory.make_directories(); !made.has_value() ) {
            return made;
        }
    }
    return system_->write_atomically( type_, path_, bytes );
}

FileResult FileHandle::write_atomically( std::string_view text ) const
{
    const auto *first = reinterpret_cast<const std::byte *>( text.data() );
    return write_atomically( std::span<const std::byte>{ first, text.size() } );
}

FileResult FileHandle::list( std::vector<FileHandle> &entries ) const
{
    entries.clear();
    if( system_ == nullptr ) {
        return unbound();
    }

    std::vector<std::string> names;
    if( FileResult listed = system_->list( type_, path_, names ); !listed.has_value() ) {
        return listed;
    }

    entries.reserve( names.size() );
    for( const std::string &entry : names ) {
        entries.emplace_back( *system_, type_, join( path_, entry ) );
    }
    return {};
}

FileResult FileHandle::make_directories() const
{
    if( system_ == nullptr ) {
        return unbound();
    }
    return system_->make_directories( type_, path_ );
}

FileResult FileHandle::remove() const
{
    if( system_ == nullptr ) {
        return unbound();
    }
    return system_->remove( type_, path_ );
}

bool FileHandle::operator==( const FileHandle &other ) const noexcept
{
    return system_ == other.system_ && type_ == other.type_ && path_ == other.path_;
}

} // namespace sq::files
