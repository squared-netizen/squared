module;

#include <stdio.h>

export module sq.files:embedded_file_system;

export import :file_system;
export import :src.file_error;
export import :src.file_read_result;
export import :src.file_type;
import std;

export namespace sq::files
{

/**
 * @brief One file compiled into the program: its path under `Internal`
 * (`skins/default/skin/uiskin.json`: no leading or trailing '/') and its
 * bytes, both in read-only data.
 */
struct EmbeddedFile final
{
        std::string_view path;
        std::span<const unsigned char> bytes;
};

/**
 * @brief A read-only FileSystem over files compiled into the program
 * (`tools/embed_files.sh` writes them): what the Stage's default skin is read
 * through, so the atlas, font and skin loaders, and a texture's reload after
 * a lost context, work as they do on bundled files.
 *
 * Only `Internal` holds anything; a directory is any path some file is under.
 * Writing is refused. Holds a view of the table, which must outlive it: a
 * generated table is a constant, so it does. A lookup is a linear scan:
 * embedded tables are a handful of files.
 */
class EmbeddedFileSystem final : public FileSystem
{
    public:
        explicit EmbeddedFileSystem( std::span<const EmbeddedFile> files ) noexcept
            : files_( files )
        {}

        [[nodiscard]] bool exists( FileType type, std::string_view path ) const noexcept override;

        [[nodiscard]] bool is_directory( FileType type,
                                         std::string_view path ) const noexcept override;

        [[nodiscard]] std::uint64_t length( FileType type,
                                            std::string_view path ) const noexcept override;

        /** @brief A copy of the file's bytes; `NotFound` for none, `NotSupported` outside `Internal`. */
        [[nodiscard]] FileReadResult read( FileType type, std::string_view path ) const override;
        [[nodiscard]] MapResult map( FileType type, std::string_view path ) const override;

        /** @brief Refused: `ReadOnly`. */
        [[nodiscard]] FileResult write( FileType type, std::string_view path,
                                        std::span<const std::byte> bytes, bool append ) override;

        /** @brief Refused: `ReadOnly`. */
        [[nodiscard]] FileResult write_atomically( FileType type, std::string_view path,
                                                   std::span<const std::byte> bytes ) override;

        /** @brief The names directly under `path`, files and directories, sorted, each once. */
        [[nodiscard]] FileResult list( FileType type, std::string_view path,
                                       std::vector<std::string> &names ) const override;

        /** @brief Refused: `ReadOnly`. */
        [[nodiscard]] FileResult make_directories( FileType type, std::string_view path ) override;

        /** @brief Refused: `ReadOnly`. */
        [[nodiscard]] FileResult remove( FileType type, std::string_view path ) override;

        /** @brief Empty: embedded files have no path of their own. */
        [[nodiscard]] std::string resolve_platform_path( FileType type,
                                                         std::string_view path ) const override;

        /** @brief The table it reads. */
        [[nodiscard]] std::span<const EmbeddedFile> files() const noexcept { return files_; }

    private:
        [[nodiscard]] const EmbeddedFile *find( FileType type,
                                                std::string_view path ) const noexcept;

        std::span<const EmbeddedFile> files_;
};

} // namespace sq::files
