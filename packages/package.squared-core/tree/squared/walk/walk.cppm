export module sq.walk:walk;

export import sq.stage;

import std;

export namespace sq::walk
{

/**
 * @brief A window with nothing on screen: the null graphics backend and the
 * host's files, for a test that runs an App as the platform would. One is an
 * activity: `open` is Android making it, `App::dispose` ending it.
 */
class Headless final
{
    public:
        struct Options final
        {
                /// The app's bundled files (a folder); none is fine, the skin is built in.
                std::string assets = "no-such-directory";
                /// Its private files (a folder); empty: none.
                std::string local;
                int pixel_width = 1080;
                int pixel_height = 2340;
        };

        explicit Headless( const Options &options );
        Headless( const Headless & ) = delete;
        Headless &operator=( const Headless & ) = delete;
        ~Headless();

        /** @brief Android makes the activity: what it kept, create, the surface, the size. */
        [[nodiscard]] bool open( App &app, std::span<const std::byte> kept = {} );
        /** @brief One frame: update, then render. */
        void frame( App &app );
        /** @brief What the App and its Stage said while this activity was open. */
        [[nodiscard]] const std::vector<std::string> &said() const noexcept { return said_; }

    private:
        struct Parts;
        static void hear( void *context, std::string_view line ) noexcept;
        std::unique_ptr<Parts> parts_;
        std::vector<std::string> said_;
};

/** @brief What a walk found. */
struct Report final
{
        /// Names visited, over every pass.
        std::size_t visited = 0;
        /// Names asked for that nothing registered, over the walk (Stage::missing_names).
        std::size_t missing = 0;
        /// Each problem, in words: a name that would not show, a custom type
        /// nothing made, a pass that ended on a different screen.
        std::vector<std::string> problems;

        [[nodiscard]] bool ok() const noexcept { return missing == 0 && problems.empty(); }
};

/**
 * @brief Walk every screen and pane the App's Stage can show (`Stage::names`),
 * three times: in a first launch; in an activity Android makes again (a
 * rotation: `dispose`, then `open` with what the App kept); and in a second
 * launch in the same process (a quit, then `open` with nothing kept, so
 * `squared_main` runs again). Each name is visited, laid out and drawn once,
 * then Back. The App ends quit.
 *
 * What it catches is what broke Settings in December 2026: a custom type or a
 * screen registered once by something kept for the process, and gone after
 * a launch. Allocates freely: a test's.
 */
[[nodiscard]] Report walk( App &app, const Headless::Options &options = {} );

} // namespace sq::walk
