// sq.plugin's app side: a library loaded, and the safe-start marker.

export module sq.plugin:loader;

export import :library;
import sq.errors;
import std;

export namespace sq::plugin
{

/** @brief Why a library was not loaded; `None` when it was. */
enum class PluginErrorCode : std::uint8_t {
    None,
    /// No file at the path.
    NotFound,
    /// The system's loader refused it (`load`'s `detail` says why).
    NotALibrary,
    /// It exports no `sq_plugin_entry`, or its entry is not a squared plugin's.
    NoEntry,
    /// It was built for another interface version (`Error::at`: the library's).
    OtherInterface,
    /// Its `make()` threw (`load`'s `detail`: what).
    MakeFailed,
};

/** @brief Fixed text for `code` (what `PluginError::what()` gives). */
[[nodiscard]] constexpr const char *describe( PluginErrorCode code ) noexcept
{
    switch( code ) {
        case PluginErrorCode::None:
            return "no error";
        case PluginErrorCode::NotFound:
            return "no library at that path";
        case PluginErrorCode::NotALibrary:
            return "the system would not load the library";
        case PluginErrorCode::NoEntry:
            return "the library has no squared plugin entry";
        case PluginErrorCode::OtherInterface:
            return "the library is built for another plugin interface";
        case PluginErrorCode::MakeFailed:
            return "the library failed to start";
    }
    return "unknown plugin error";
}

/** @brief Why a load failed: sq.errors' shape. */
using PluginError = errors::Error<PluginErrorCode>;

/** @brief A `T`, or the PluginError that kept it from being had. */
template<class T>
using PluginResult = errors::Result<T, PluginErrorCode>;

/**
 * @brief Loads the library at `path` and makes its object. Resolves every
 * symbol at once and keeps the library's to itself (`RTLD_NOW |
 * RTLD_LOCAL`); a loaded library is never unloaded, since its code would
 * outlive pointers into it. `detail`, when given, gets the system loader's
 * reason or the exception's text. Not thread-safe: load on one thread.
 */
[[nodiscard]] PluginResult<Library *> load( const std::filesystem::path &path,
                                            std::string *detail = nullptr ) noexcept;

/**
 * @brief The safe-start marker: a file naming the library being loaded, kept
 * until the app has started cleanly. A start that finds it knows the last
 * one crashed while that library loaded or ran.
 */
class SafeStart final
{
    public:
        /** @brief A marker kept at `file` (the app's own folder). */
        explicit SafeStart( std::filesystem::path file )
            : file_( std::move( file ) )
        {}

        /** @brief The library named by a marker the last start left; empty when none. */
        [[nodiscard]] std::string crashed() const;

        /** @brief Names `id` before its load; false when the marker could not be written. */
        bool loading( std::string_view id ) const;

        /** @brief Clears the marker once the app has started cleanly. */
        void started() const noexcept;

    private:
        std::filesystem::path file_;
};

} // namespace sq::plugin
