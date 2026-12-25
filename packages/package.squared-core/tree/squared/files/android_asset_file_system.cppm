module;

#include <stdio.h>

export module sq.files:android_asset_file_system;

export import :file_system;
export import :posix_file_system;
export import :src.file_error;
export import :src.file_read_result;
export import :src.file_type;
import std;

export extern "C++"
{
    struct AAssetManager;
} // extern "C++"

export namespace sq::files
{

/** @brief Directories the writable file types resolve to on Android, and Internal's when not the APK. */
struct AndroidStorageRoots final
{
        /**
     * @brief Private writable storage; `ANativeActivity::internalDataPath`.
     *
     * Android calls this internal storage and libGDX calls it Local, which is
     * the same place under two names. No permission is needed, and it is
     * removed when the application is uninstalled.
     */
        std::string local_root;

        /**
     * @brief App-scoped shared storage; `ANativeActivity::externalDataPath`.
     *
     * May be empty: external storage is not always mounted, and the platform
     * reports null when it is not. An empty root makes every path under that
     * type fail with NotSupported rather than resolving somewhere unintended.
     */
        std::string external_root;

        /**
     * @brief Where Internal reads from instead of the APK's assets, when not
     * empty: a directory of the same files.
     *
     * For an App that runs inside another app's process, as a game's library
     * does in sqIDE's play window: the process's APK is the host's, so the
     * App's own assets are a directory the host names. Internal stays read
     * only.
     */
        std::string assets_root{};
};

/**
 * @brief FileSystem over an APK's assets and the app's private storage.
 *
 * The second implementation the porting layer was shaped for. `Internal`
 * reads through AAssetManager, because assets inside an APK are zip entries
 * rather than files and no POSIX call can reach them. Everything writable is
 * an ordinary directory and is delegated to PosixFileSystem.
 *
 * The asset manager is referenced, not owned, and comes from
 * `ANativeActivity::assetManager`. It must outlive this file system.
 *
 * @note Names on Android are confusing and worth stating once. Android's
 * "internal storage" is this class's Local; this class's Internal is the read
 * only asset bundle, which Android does not call storage at all.
 */
class AndroidAssetFileSystem final : public FileSystem
{
    public:
        /**
     * @brief Bind to an asset manager and the writable roots.
     * @param assets Asset manager from the activity; must outlive this.
     * @param roots Directories for Local and External.
     */
        AndroidAssetFileSystem( AAssetManager &assets, AndroidStorageRoots roots );

        [[nodiscard]] bool exists( FileType type, std::string_view path ) const noexcept override;

        [[nodiscard]] bool is_directory( FileType type,
                                         std::string_view path ) const noexcept override;

        [[nodiscard]] std::uint64_t length( FileType type,
                                            std::string_view path ) const noexcept override;

        [[nodiscard]] FileReadResult read( FileType type, std::string_view path ) const override;
        [[nodiscard]] MapResult map( FileType type, std::string_view path ) const override;

        [[nodiscard]] FileResult write( FileType type, std::string_view path,
                                        std::span<const std::byte> bytes, bool append ) override;

        /** @brief Local and External, as PosixFileSystem does; Internal refused, `ReadOnly`. */
        [[nodiscard]] FileResult write_atomically( FileType type, std::string_view path,
                                                   std::span<const std::byte> bytes ) override;

        [[nodiscard]] FileResult list( FileType type, std::string_view path,
                                       std::vector<std::string> &names ) const override;

        [[nodiscard]] FileResult make_directories( FileType type, std::string_view path ) override;

        [[nodiscard]] FileResult remove( FileType type, std::string_view path ) override;

        /**
         * @brief Local, External and Absolute as PosixFileSystem resolves
         * them; empty for Internal: a zip entry has no path.
         */
        [[nodiscard]] std::string resolve_platform_path( FileType type,
                                                         std::string_view path ) const override;

    private:
        AAssetManager *assets_;
        PosixFileSystem storage_;
        /** @brief Internal from AndroidStorageRoots::assets_root, not the APK. */
        bool assets_from_directory_ = false;
};

} // namespace sq::files
