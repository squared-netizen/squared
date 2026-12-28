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
 *
 * `warning`, when given, gets a sentence when the library loaded but was
 * built from another squared than this app (sq.version's stamps, both
 * sides' commits and build ids), and is left empty otherwise; a library from
 * before squared 1.68.0 says nothing of its squared, and is named so. The
 * library loads either way (docs/plans/versions.md: "Load with a warning");
 * one built for another interface is still refused (`OtherInterface`).
 */
[[nodiscard]] PluginResult<Library *> load( const std::filesystem::path &path,
                                            std::string *detail = nullptr,
                                            std::string *warning = nullptr ) noexcept;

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

/**
 * @brief Which plugins are off, kept in a file of the app's own: by id, one
 * a line, or every one (a `*` line, `:SqPluginsOff`). An off plugin adds no
 * commands and loads no library; the app reads it as it starts. Written as
 * it changes; a file that is not there is none off.
 */
class PluginSwitches final
{
    public:
        /** @brief The switches kept at `file`, read now. */
        explicit PluginSwitches( std::filesystem::path file );

        /** @brief Whether every plugin is off. */
        [[nodiscard]] bool all_off() const noexcept { return all_off_; }
        /** @brief Every plugin off, or back as each one is; false when it could not be kept. */
        bool set_all_off( bool off );
        /** @brief Whether plugin `id` is off: every one is, or it is. */
        [[nodiscard]] bool off( std::string_view id ) const noexcept;
        /** @brief Plugin `id` off (a crash while its library loaded); false when it could not be kept. */
        bool turn_off( std::string_view id );
        /** @brief Plugin `id` back on; false when it was not off by itself. */
        bool turn_on( std::string_view id );
        /** @brief The plugins off by themselves, in the order they were turned off. */
        [[nodiscard]] const std::vector<std::string> &ids() const noexcept { return ids_; }

    private:
        bool keep() const;

        std::filesystem::path file_;
        std::vector<std::string> ids_;
        bool all_off_ = false;
};

/**
 * @brief How many starts in a row ended before the app had started cleanly:
 * a count kept in a file of the app's own, one more at each start, back to
 * none once a start is clean. Two or more: the app offers to start with
 * every plugin off.
 */
class StartStreak final
{
    public:
        /**
         * @brief The count kept at `file`: the starts before this one that
         * did not end cleanly, read now, and this start counted (it is
         * unfinished until started()).
         */
        explicit StartStreak( std::filesystem::path file );

        /** @brief The starts in a row before this one that did not start cleanly. */
        [[nodiscard]] int failed() const noexcept { return failed_; }
        /** @brief This start was clean: the count is none again. */
        void started() const noexcept;

    private:
        std::filesystem::path file_;
        int failed_ = 0;
};

} // namespace sq::plugin
