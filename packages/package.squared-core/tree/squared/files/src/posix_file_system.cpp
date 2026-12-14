module;

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

module sq.files;

import sq.errors;
import std;

namespace sq::files
{

namespace
{

/** @brief A file descriptor, closed on every path out of the scope. */
struct Descriptor
{
        int fd = -1;
        Descriptor( const Descriptor & ) = delete;
        Descriptor &operator=( const Descriptor & ) = delete;
        Descriptor( Descriptor && ) = delete;
        Descriptor &operator=( Descriptor && ) = delete;
        explicit Descriptor( int value ) noexcept
            : fd( value )
        {}
        ~Descriptor()
        {
            if( fd >= 0 ) {
                static_cast<void>( ::close( fd ) );
            }
        }
};

/** @brief A failed Result of any T, for `code` and the system's number. */
std::unexpected<FileError> fail( FileErrorCode code, int system = 0 ) noexcept
{
    return std::unexpected( FileError{ .code = code, .system = system } );
}

/** @brief Translate errno into a stable category. */
FileErrorCode code_from_errno( int value ) noexcept
{
    switch( value ) {
        case ENOENT:
            return FileErrorCode::NotFound;
        case ENOTDIR:
            return FileErrorCode::NotADirectory;
        case EISDIR:
            return FileErrorCode::IsADirectory;
        case EACCES:
        case EPERM:
            return FileErrorCode::PermissionDenied;
        case EROFS:
            return FileErrorCode::ReadOnly;
        case EEXIST:
            return FileErrorCode::AlreadyExists;
        case ENAMETOOLONG:
        case EINVAL:
            return FileErrorCode::InvalidPath;
        case EFBIG:
        case EOVERFLOW:
            return FileErrorCode::TooLarge;
        default:
            return FileErrorCode::IoFailure;
    }
}

/** @brief The failure errno describes now. */
std::unexpected<FileError> from_errno() noexcept
{
    const int value = errno;
    return fail( code_from_errno( value ), value );
}

/**
 * @brief Reject a relative path that would escape its root.
 *
 * A leading '/' or any '..' segment is refused rather than normalised.
 */
bool escapes_root( std::string_view path ) noexcept
{
    if( path.starts_with( '/' ) ) {
        return true;
    }
    for( std::size_t start = 0; start <= path.size(); ) {
        const std::size_t end = std::min( path.find( '/', start ), path.size() );
        if( path.substr( start, end - start ) == ".." ) {
            return true;
        }
        start = end + 1;
    }
    return false;
}

/** @brief stat a path; false when it does not exist or cannot be read. */
bool stat_of( const std::string &path, struct stat &status ) noexcept
{
    return !path.empty() && ::stat( path.c_str(), &status ) == 0;
}

} // namespace

PosixFileSystem::PosixFileSystem( PosixFileSystemRoots roots )
    : roots_( std::move( roots ) )
{}

std::string PosixFileSystem::resolve_platform_path( FileType type, std::string_view path ) const
{
    if( type == FileType::Absolute ) {
        return std::string{ path };
    }
    const std::string &root = type == FileType::Internal ? roots_.internal_root
                              : type == FileType::Local  ? roots_.local_root
                                                         : roots_.external_root;
    if( root.empty() || escapes_root( path ) ) {
        return {};
    }
    if( path.empty() ) {
        return root;
    }
    std::string resolved;
    resolved.reserve( root.size() + path.size() + 1 ); // one allocation, not three
    resolved.assign( root );
    if( resolved.back() != '/' ) {
        resolved.push_back( '/' );
    }
    resolved.append( path );
    return resolved; // returning append()'s reference would copy
}

namespace
{

/** @brief Resolve for an operation; writes refuse Internal on every platform. */
errors::Result<std::string, FileErrorCode> target( const PosixFileSystem &files, FileType type,
                                                   std::string_view path, bool writing )
{
    if( writing && type == FileType::Internal ) {
        return fail( FileErrorCode::ReadOnly ); // read-only on every platform
    }
    std::string resolved = files.resolve_platform_path( type, path );
    if( resolved.empty() ) {
        return fail( FileErrorCode::NotSupported );
    }
    return resolved;
}

} // namespace

bool PosixFileSystem::exists( FileType type, std::string_view path ) const noexcept
{
    struct stat status{};
    return stat_of( resolve_platform_path( type, path ), status );
}

bool PosixFileSystem::is_directory( FileType type, std::string_view path ) const noexcept
{
    struct stat status{};
    return stat_of( resolve_platform_path( type, path ), status ) && S_ISDIR( status.st_mode );
}

std::uint64_t PosixFileSystem::length( FileType type, std::string_view path ) const noexcept
{
    struct stat status{};
    if( !stat_of( resolve_platform_path( type, path ), status ) || S_ISDIR( status.st_mode ) ) {
        return 0U;
    }
    return static_cast<std::uint64_t>( status.st_size );
}

FileReadResult PosixFileSystem::read( FileType type, std::string_view path ) const
{
    const auto to = target( *this, type, path, false );
    if( !to.has_value() ) {
        return std::unexpected( to.error() );
    }
    const Descriptor file{ ::open( to->c_str(), O_RDONLY | O_CLOEXEC ) };
    struct stat status{};
    if( file.fd < 0 || ::fstat( file.fd, &status ) != 0 ) {
        return from_errno();
    }
    if( S_ISDIR( status.st_mode ) ) {
        return fail( FileErrorCode::IsADirectory, EISDIR );
    }
    std::vector<std::byte> bytes( static_cast<std::size_t>( status.st_size ) );
    std::size_t used = 0;
    while( used < bytes.size() ) {
        const ssize_t got = ::read( file.fd, bytes.data() + used, bytes.size() - used );
        if( got < 0 && errno == EINTR ) {
            continue;
        }
        if( got < 0 ) {
            return from_errno();
        }
        if( got == 0 ) {
            break; // the file shrank since fstat
        }
        used += static_cast<std::size_t>( got );
    }
    bytes.resize( used );
    return bytes;
}

namespace
{

void unmap( void * /*handle*/, const std::byte *data, std::size_t size ) noexcept
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast): munmap takes what mmap gave
    static_cast<void>( ::munmap( const_cast<std::byte *>( data ), size ) );
}

/** @brief Give back a copy read into memory; `handle` is the size it was given (the file may have read shorter). */
void unread( void *handle, const std::byte *data, std::size_t /*size*/ ) noexcept
{
    // NOLINTBEGIN(cppcoreguidelines-pro-type-const-cast,performance-no-int-to-ptr): what read_in gave
    std::allocator<std::byte>{}.deallocate( const_cast<std::byte *>( data ),
                                            reinterpret_cast<std::uintptr_t>( handle ) );
    // NOLINTEND(cppcoreguidelines-pro-type-const-cast,performance-no-int-to-ptr)
}

/**
 * @brief The file read into memory of its own, for when no guard is free
 * (MapGuard::most mappings watched already): a copy cannot be cut short.
 */
MappedFile read_in( int fd, std::size_t size, int &error ) noexcept
{
    std::byte *data = std::allocator<std::byte>{}.allocate( size );
    std::size_t used = 0;
    while( used < size ) {
        const ssize_t got = ::pread( fd, data + used, size - used, static_cast<off_t>( used ) );
        if( got < 0 && errno == EINTR ) {
            continue;
        }
        if( got < 0 ) {
            error = errno;
            std::allocator<std::byte>{}.deallocate( data, size );
            return {};
        }
        if( got == 0 ) {
            break; // the file shrank since fstat
        }
        used += static_cast<std::size_t>( got );
    }
    // NOLINTNEXTLINE(performance-no-int-to-ptr): the size given, for unread
    return MappedFile( { data, used }, false, &unread, reinterpret_cast<void *>( size ) );
}

} // namespace

MapResult map_descriptor( int descriptor )
{
    struct stat status{};
    if( descriptor < 0 || ::fstat( descriptor, &status ) != 0 ) {
        return from_errno();
    }
    if( S_ISDIR( status.st_mode ) ) {
        return fail( FileErrorCode::IsADirectory, EISDIR );
    }
    const auto size = static_cast<std::size_t>( status.st_size );
    if( size == 0 ) {
        return MappedFile( {}, true, nullptr, nullptr ); // nothing to map
    }
    void *at = ::mmap( nullptr, size, PROT_READ, MAP_PRIVATE, descriptor, 0 );
    if( at == MAP_FAILED ) {
        return from_errno();
    }
    const std::span<const std::byte> bytes( static_cast<const std::byte *>( at ), size );
    // Watched, so a file cut short under it reads zeros, not a crash
    // (MappedFile::cut_short says so).
    errors::MapGuard guard( at, size );
    if( !guard.watching() ) {
        unmap( nullptr, bytes.data(), size );
        int error = 0;
        MappedFile copy = read_in( descriptor, size, error );
        if( !copy.valid() ) {
            return fail( code_from_errno( error ), error );
        }
        return copy;
    }
    return MappedFile( bytes, true, &unmap, nullptr, std::move( guard ) );
}

MapResult PosixFileSystem::map( FileType type, std::string_view path ) const
{
    const auto to = target( *this, type, path, false );
    if( !to.has_value() ) {
        return std::unexpected( to.error() );
    }
    // The descriptor may close once mapped: the mapping keeps the file.
    const Descriptor file{ ::open( to->c_str(), O_RDONLY | O_CLOEXEC ) };
    if( file.fd < 0 ) {
        return from_errno();
    }
    return map_descriptor( file.fd );
}

namespace
{

/** @brief Write all of `bytes` to `fd`; false, with errno, when it cannot. */
bool write_all( int fd, std::span<const std::byte> bytes ) noexcept
{
    for( std::size_t used = 0; used < bytes.size(); ) {
        const ssize_t put = ::write( fd, bytes.data() + used, bytes.size() - used );
        if( put < 0 && errno == EINTR ) {
            continue;
        }
        if( put <= 0 ) {
            return false;
        }
        used += static_cast<std::size_t>( put );
    }
    return true;
}

/** @brief Flush the directory `path` is in, so a rename in it is kept. */
void flush_directory_of( const std::string &path ) noexcept
{
    const std::size_t slash = path.rfind( '/' );
    std::array<char, 1024> directory{};
    if( slash == std::string::npos ) {
        directory[0] = '.';
    } else if( slash == 0 ) {
        directory[0] = '/';
    } else if( slash < directory.size() ) {
        std::memcpy( directory.data(), path.data(), slash );
    } else {
        return; // longer than any directory a save is kept in
    }
    // Some file systems refuse fsync on a directory: the rename is still
    // made, only not yet certain to be on storage.
    const Descriptor parent{ ::open( directory.data(), O_RDONLY | O_DIRECTORY | O_CLOEXEC ) };
    if( parent.fd >= 0 ) {
        static_cast<void>( ::fsync( parent.fd ) );
    }
}

} // namespace

FileResult PosixFileSystem::write( FileType type, std::string_view path,
                                   std::span<const std::byte> bytes, bool append )
{
    auto to = target( *this, type, path, true );
    if( !to.has_value() ) {
        return std::unexpected( to.error() );
    }
    const int mode = O_WRONLY | O_CREAT | O_CLOEXEC | ( append ? O_APPEND : O_TRUNC );
    Descriptor file{ ::open( to->c_str(), mode, 0644 ) };
    if( file.fd < 0 ) {
        return from_errno();
    }
    if( !write_all( file.fd, bytes ) ) {
        return from_errno();
    }
    // close reports a failed write back, on file systems that delay them
    const int fd = std::exchange( file.fd, -1 );
    if( ::close( fd ) != 0 ) {
        return from_errno();
    }
    return {};
}

FileResult PosixFileSystem::write_atomically( FileType type, std::string_view path,
                                              std::span<const std::byte> bytes )
{
    auto to = target( *this, type, path, true );
    if( !to.has_value() ) {
        return std::unexpected( to.error() );
    }
    const std::string written = *to + ".new";
    Descriptor file{ ::open( written.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644 ) };
    if( file.fd < 0 ) {
        return from_errno();
    }
    // On storage before the rename: a crash then leaves the old file or the
    // new one, whole.
    bool kept = write_all( file.fd, bytes ) && ::fsync( file.fd ) == 0;
    const int fd = std::exchange( file.fd, -1 );
    kept = ::close( fd ) == 0 && kept;
    if( !kept || ::rename( written.c_str(), to->c_str() ) != 0 ) {
        auto failed = from_errno();
        static_cast<void>( ::unlink( written.c_str() ) );
        return failed;
    }
    flush_directory_of( *to );
    return {};
}

FileResult PosixFileSystem::list( FileType type, std::string_view path,
                                  std::vector<std::string> &names ) const
{
    names.clear();
    const auto to = target( *this, type, path, false );
    if( !to.has_value() ) {
        return std::unexpected( to.error() );
    }
    DIR *directory = ::opendir( to->c_str() );
    if( directory == nullptr ) {
        return from_errno();
    }
    // The bundle's metadata directory is hidden at Internal's root, as the
    // Android asset backend hides it, so both list the same names.
    const bool bundle_root = type == FileType::Internal && path.empty();
    while( const dirent *entry = ::readdir( directory ) ) {
        const std::string_view name{ static_cast<const char *>( entry->d_name ) };
        if( name != "." && name != ".." && !( bundle_root && name == "SQ-INF" ) ) {
            names.emplace_back( name );
        }
    }
    static_cast<void>( ::closedir( directory ) );
    return {};
}

FileResult PosixFileSystem::make_directories( FileType type, std::string_view path )
{
    auto to = target( *this, type, path, true );
    if( !to.has_value() ) {
        return std::unexpected( to.error() );
    }
    // Each '/' in turn ends the path for one mkdir; the last one is the end.
    std::string &whole = *to;
    for( std::size_t at = 1; at <= whole.size(); ++at ) {
        if( at < whole.size() && whole[at] != '/' ) {
            continue;
        }
        const char kept = whole[at];
        whole[at] = '\0';
        const bool failed = ::mkdir( whole.c_str(), 0755 ) != 0 && errno != EEXIST;
        whole[at] = kept;
        if( failed ) {
            return from_errno();
        }
    }
    // EEXIST was accepted for every part; the whole must be a directory.
    struct stat status{};
    if( !stat_of( whole, status ) || !S_ISDIR( status.st_mode ) ) {
        return fail( FileErrorCode::NotADirectory, ENOTDIR );
    }
    return {};
}

FileResult PosixFileSystem::remove( FileType type, std::string_view path )
{
    auto to = target( *this, type, path, true );
    if( !to.has_value() ) {
        return std::unexpected( to.error() );
    }
    // C's remove() unlinks a file or removes an empty directory.
    if( std::remove( to->c_str() ) != 0 ) {
        return from_errno();
    }
    return {};
}

} // namespace sq::files
