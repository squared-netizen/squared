module;

#include <stdio.h>

export module sq.files:posix_file_system;

export import :file_system;
export import :src.file_error;
export import :src.file_read_result;
export import :src.file_type;
import std;

export namespace sq::files
{

/** @brief Directories each FileType resolves to under a POSIX file system. */
struct PosixFileSystemRoots final
{
        /** @brief Read-only bundled assets; typically an `assets` directory. */
        std::string internal_root;

        /** @brief Private writable storage for this application. */
        std::string local_root;

        /** @brief Shared writable storage. */
        std::string external_root;
};

/**
 * @brief The file open on `descriptor` mapped read-only, watched as
 * PosixFileSystem::map's mappings are (cut short under it, its pages read
 * as zeros); read in where it cannot be watched. The descriptor may close
 * afterwards: the mapping keeps the file, even once it is unlinked.
 */
[[nodiscard]] MapResult map_descriptor( int descriptor );

/**
 * @brief FileSystem over ordinary directories.
 *
 * This is the backend for Termux and desktop Linux, and it is the one used on
 * Android for Local and External storage. Android Internal storage lives
 * inside the APK and needs the asset backend instead.
 *
 * Internal is refused for writes on every platform, so a build that works
 * against a directory in Termux behaves the same on a device where the same
 * files are read-only inside an APK.
 */
class PosixFileSystem final : public FileSystem
{
    public:
        /**
     * @brief Bind each root to a directory.
     * @param roots Directories for Internal, Local and External. An empty root
     * makes every path under that type fail with NotSupported rather than
     * resolving somewhere unintended.
     */
        explicit PosixFileSystem( PosixFileSystemRoots roots );

        [[nodiscard]] bool exists( FileType type, std::string_view path ) const noexcept override;

        [[nodiscard]] bool is_directory( FileType type,
                                         std::string_view path ) const noexcept override;

        [[nodiscard]] std::uint64_t length( FileType type,
                                            std::string_view path ) const noexcept override;

        [[nodiscard]] FileReadResult read( FileType type, std::string_view path ) const override;
        [[nodiscard]] MapResult map( FileType type, std::string_view path ) const override;

        [[nodiscard]] FileResult write( FileType type, std::string_view path,
                                        std::span<const std::byte> bytes, bool append ) override;

        /** @brief Written beside it (`.new`), flushed, renamed over it, its directory flushed. */
        [[nodiscard]] FileResult write_atomically( FileType type, std::string_view path,
                                                   std::span<const std::byte> bytes ) override;

        [[nodiscard]] FileResult list( FileType type, std::string_view path,
                                       std::vector<std::string> &names ) const override;

        [[nodiscard]] FileResult make_directories( FileType type, std::string_view path ) override;

        [[nodiscard]] FileResult remove( FileType type, std::string_view path ) override;

        /**
     * @brief Return the platform path a type and relative path resolve to.
     * @param type Root to resolve against.
     * @param path Relative path, or the whole path for FileType::Absolute.
     * @return The resolved path, or an empty string when the root is unset or
     * the relative path escapes it.
     */
        [[nodiscard]] std::string resolve_platform_path( FileType type,
                                                         std::string_view path ) const override;

    private:
        PosixFileSystemRoots roots_;
};

} // namespace sq::files
