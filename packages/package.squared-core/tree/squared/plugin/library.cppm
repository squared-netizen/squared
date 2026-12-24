// sq.plugin's library side: the interface a library gives, and the one entry
// squared writes for it.

export module sq.plugin:library;

import std;

export namespace sq::plugin
{

/**
 * @brief What a library's entry gives back. Its layout never changes, in any
 * interface version: an app of one version reads a library of another
 * through it, to say which versions differ. Outside the versioned namespace
 * for that reason.
 */
struct Entry final
{
        /// `entry_magic`: this is a squared plugin library's entry.
        std::uint32_t magic;
        /// The interface version the library was built for (`interface_version`).
        std::uint32_t interface;
        /// The library, or null when its `make()` threw.
        void *library;
        /// Why `make()` threw (its exception's `what()`), or null.
        const char *failure;
};

/** @brief `Entry::magic`: "sqpl", read as a little-endian number. */
inline constexpr std::uint32_t entry_magic = 0x6c707173u;

/** @brief The C name of the one function a library exports. */
inline constexpr std::string_view entry_name = "sq_plugin_entry";

/**
 * @brief Version 1 of the interface. A change that breaks a library moves to
 * `v2`, so an old library's version reads 1 and the app refuses it by name.
 */
inline namespace v1
{

/** @brief The interface version this squared builds and loads. */
inline constexpr std::uint32_t interface_version = 1;

/**
 * @brief What a library gives the app: one object, made once, alive until
 * the app exits. Pure virtual `noexcept` functions and no data, so its
 * layout is the same in every build by clang; a new function is only ever
 * added at the end.
 */
class Library
{
    public:
        /** @brief The library's id, as its cartridge names it (`sqtile`). */
        [[nodiscard]] virtual std::string_view id() const noexcept = 0;

        /**
         * @brief A later interface the library gives (Sprint 4's screens), by
         * its id and version; null when it gives none of that version.
         */
        [[nodiscard]] virtual void *query( std::string_view interface_id,
                                           std::uint32_t version ) noexcept = 0;

    protected:
        Library() = default;
        Library( const Library & ) = default;
        Library &operator=( const Library & ) = default;
        Library( Library && ) = default;
        Library &operator=( Library && ) = default;
        /// Never deleted through this type: a library's object lives until the app exits.
        ~Library() = default;
};

/**
 * @brief The entry squared writes into a library (build/squared.lua's
 * `plugin_library`): calls the author's `make` once, keeping what it throws
 * as text, so no exception leaves the library.
 */
[[nodiscard]] const Entry *entry_for( Library &( *make )() ) noexcept;

/**
 * @brief The id of the interface a game's library gives a play window
 * (`query( play_interface, play_version )`): sqIDE's test play, where a
 * game runs in a window and a process of its own inside sqIDE's app.
 */
inline constexpr std::string_view play_interface = "squared.play";
/** @brief The version of `Play` this squared builds and loads. */
inline constexpr std::uint32_t play_version = 1;

/**
 * @brief What `query( play_interface, play_version )` answers: a plain struct
 * of C function pointers, so nothing of either side's libc++ or squared
 * crosses. The play window's host (sqIDE's libsqplay) loads the library and
 * hands it the activity Android made, as Android hands an app's own library;
 * from there the library's own squared runs it.
 */
struct Play final
{
        /**
         * @brief Run the activity: `activity` is Android's `ANativeActivity *`
         * (void here, so this module names no Android type), and `saved` and
         * `size` its saved state, as ANativeActivity_onCreate takes them. On
         * Android's UI thread.
         */
        void ( *on_create )( void *activity, const void *saved, std::size_t size ) noexcept;
};

} // namespace v1

} // namespace sq::plugin
