export module sq.stage:app;

export import :save;
export import :stage;
import sq.app;
import sq.files;
import sq.messaging;
import sq.time;
import std;

export namespace sq
{

namespace detail
{

/** @brief A model's harness, whatever the model's type: what `App::launch` keeps. */
class ModelHolder
{
    public:
        ModelHolder() noexcept = default;
        virtual ~ModelHolder() = default;
        ModelHolder( const ModelHolder & ) = delete;
        ModelHolder &operator=( const ModelHolder & ) = delete;
        ModelHolder( ModelHolder && ) = delete;
        ModelHolder &operator=( ModelHolder && ) = delete;

        /** @brief A model on the UI thread: one turn. On its own thread: nothing. */
        virtual std::uint32_t turn() noexcept = 0;

        /** @brief Whether it runs on the UI thread: then it needs every turn. */
        [[nodiscard]] virtual bool on_ui_thread() const noexcept = 0;

        std::string_view type;      ///< the model's, as the dispatcher has it
        bool ends_with_app = false; ///< `HarnessSettings::ends_with_app`
        bool kept = false; ///< it goes on from an earlier launch, which a new one may ask for
};

/** @brief Where a model runs: the app's dispatcher, and its line there. */
struct ModelPlace final
{
        messaging::Dispatcher &dispatcher;
        messaging::detail::Lane &lane;
};

template<typename M>
class ModelOf final : public ModelHolder
{
    public:
        template<typename... Args>
        explicit ModelOf( ModelPlace at, Args &&...args ) noexcept
            : harness_( at.dispatcher, at.lane, std::forward<Args>( args )... )
        {}

        std::uint32_t turn() noexcept override { return harness_.threaded() ? 0 : harness_.turn(); }
        [[nodiscard]] bool on_ui_thread() const noexcept override { return !harness_.threaded(); }

    private:
        messaging::Harness<M> harness_;
};

/** @brief A model's harness, as the App keeps it. */
using HeldModel = std::unique_ptr<ModelHolder>;

/** @brief A model that saves, run on the UI thread: the tag first, as `Harness` takes it. */
template<typename S, typename... Rest>
[[nodiscard]] HeldModel saving_on_ui_thread( ModelPlace at, ModelFile file,
                                             messaging::OnUiThread tag, Rest &&...rest )
{
    return std::make_unique<ModelOf<S>>( at, tag, std::move( file ),
                                         std::forward<Rest>( rest )... );
}

/** @brief A model that saves (`S`, a `Saving`), made with where its save is kept. */
template<typename S, typename... Args>
[[nodiscard]] HeldModel saving_model( ModelPlace at, ModelFile file, Args &&...args )
{
    if constexpr( messaging::detail::starts_on_ui_thread<Args...> ) {
        return saving_on_ui_thread<S>( at, std::move( file ), std::forward<Args>( args )... );
    } else {
        return std::make_unique<ModelOf<S>>( at, std::move( file ), std::forward<Args>( args )... );
    }
}

} // namespace detail

/**
 * @brief What the notification says while the app keeps running in the
 * background (`App::keep_running`): a title and a line of text, each at most
 * 63 bytes of UTF-8 (longer is cut at a character).
 */
struct RunningNotice
{
        std::string_view title;
        std::string_view text;
};

/**
 * @brief What ended (`App::at_end`). squared has three lifetimes:
 *
 * - **the process**: the App, its Stage object, the registries in it (added
 *   screens, custom makers), and every namespace or function static;
 * - **a launch**: from `squared_main` to a quit, or to a new launch Android
 *   starts in the same process (a swipe from the recent apps). The stack of
 *   screens, the panes, every widget, and the model belong to it;
 * - **an activity**: one window and what the platform hands over with it,
 *   the `app::Runtime` (files, assets, graphics) and the services. Android
 *   ends and makes activities within one launch (a rotation, the app
 *   reopened); the launch's screens are kept and attached to the next.
 *
 * A static may hold process state. Anything that holds a launch's or an
 * activity's object (a widget, a pane's state, a FileSystem or a Runtime)
 * is reset at its end, by a hook given to `at_end`, or is not kept at all
 * (ask the Stage for the files each time).
 */
enum class Ending : std::uint8_t {
    activity, ///< The window and the Runtime go; the launch's screens stay.
    launch,   ///< A quit or a fresh launch: called before the Stage is emptied.
};

/**
 * @brief A reset for what a module or an app keeps beyond one launch or one
 * activity (`App::at_end`). Called on the UI thread; it may not add or drop
 * hooks.
 */
using EndHook = void ( * )( void *context, Ending ending ) noexcept;

/**
 * @brief The app: its dispatcher, the models it launches, and the Stage. One
 * for the whole process.
 *
 * The platform makes it once and keeps it while the process lives, so an
 * activity Android recreates reattaches to the same App and the model keeps
 * running. It calls `squared_main` once, when the first window is there and
 * the skin is loaded; the app pushes its first screen there and starts its
 * models with `launch`. Quitting (`quit()`, a `quit` tap) stops the models,
 * after they save, and empties the stack: the next launch in the same process starts
 * afresh. Back at the root screen sends the app to the background instead.
 *
 * It is the platform's `sq::app::Application`: an app does not call those
 * methods, the platform does.
 *
 * What it keeps: the screens, in what Android keeps for the activity (its
 * saved instance state, 7.8), shown again only when Android brings the app
 * back after ending its process; a swipe from the recent apps or a quit
 * starts it fresh. And a model's own save (`sq::Save`), in the app's private
 * files (`squared/model.state`; for a launched model a file of its own, and for
 * each part of a `Composite`, `squared/model.<its type>.state`), written on the model's thread after each
 * `background` and given back to it before its next `start`, whatever ended
 * the last run.
 */
class App final : public app::Application
{
        // First, so it is made before the Stage, which holds its UI end, and
        // destroyed after the model, which holds the other.
        messaging::Dispatcher dispatcher_;

    public:
        /** @brief The screens: `app.stage.push( layouts::landing )`. */
        Stage stage;

        App() noexcept;
        ~App() override;
        App( const App & ) = delete;
        App &operator=( const App & ) = delete;
        App( App && ) = delete;
        App &operator=( App && ) = delete;

        /**
         * @brief Launch the model `M` on a thread of its own, made there from
         * `args`; or on this one with `messaging::on_ui_thread` first, one
         * turn a frame. Call it for each model:
         *
         * @code
         * app.launch<Terminal>( places );
         * app.launch<sq::messaging::Composite<Workspaces, Git>>( places, places );
         * @endcode
         *
         * Models that share a thread are the parts of a `Composite`, which is
         * one model here. Moving one in or out of it changes no code that
         * talks to it: every model is reached by the names it takes and
         * hears, wherever it runs.
         *
         * It goes on when the app's window closes, for as long as squared's
         * notification shows that it does (see `keep_running`), and a later
         * `launch` of the same model then hands back the running one: `args`
         * are for a new one. A model whose `harness` says `ends_with_app`
         * ends with the window.
         *
         * False, and reported, when it cannot be: another model takes one of
         * its names (both cannot be sent the same `do`), a second one takes
         * whatever no other does, or `Dispatcher::most_models` run.
         *
         * A model with `save( sq::Save & )` keeps what it writes there: it
         * is called after each `background`, and the last save's values come
         * back to its `receive`, as `set`s, before its `start`.
         *
         * Allocates the harness, the model inside it, and its line, once; and
         * a model that saves, its last save, read here and freed once given
         * back.
         */
        template<typename M, typename... Args>
        bool launch( Args &&...args )
        {
            static constexpr auto types = detail::saved_as<M>();
            return start_model<M>( types, std::forward<Args>( args )... );
        }

        /**
         * @brief `launch`, for an app with one model: false, and reported,
         * when one runs already.
         */
        template<typename M, typename... Args>
        bool run( Args &&...args )
        {
            if( still_runs( messaging::detail::goes_by<M>().type ) ) {
                return true;
            }
            if( !models_.empty() ) {
                report_( "app: run: a model runs already; launch() starts another" );
                return false;
            }
            return start_model<M>( {}, std::forward<Args>( args )... );
        }

        /** @brief Whether a model runs. */
        [[nodiscard]] bool running() const noexcept { return !models_.empty(); }

        /**
         * @brief How many jobs (`Telegraph::work`) the workbench does at once:
         * 4, until an app says otherwise.
         */
        void workbench( std::uint32_t at_once ) noexcept { dispatcher_.workbench( at_once ); }

        /** @brief How many models run, a `Composite` counting as one. */
        [[nodiscard]] std::size_t models() const noexcept { return models_.size(); }

        /** @brief Quit: the models save and stop, and the platform closes the app. */
        void quit() noexcept { quit_ = true; }

        /**
         * @brief What the notification says while the app goes on off the
         * screen. squared shows it by itself when a model on a thread of its
         * own goes on (Android: a foreground service, so the system neither
         * freezes nor ends the process); this gives it the app's own words,
         * and asks for it when no such model runs. Again to change the text.
         *
         * It can end the models, so they go on only while it can be seen.
         * Android asks the person for it once: squared says why first, and
         * when it is off, says that work stops as the app is closed, with a
         * way to Android's settings. An app writes nothing for this.
         *
         * While it runs, a new launch (a swipe from the recent apps, then
         * the app opened again) comes back to the model that runs, rather
         * than starting afresh. Quitting stops it. Exit in the notification
         * is a quit, with or without a window: every model saves first.
         *
         * `stop_running`: nothing goes on off the screen from now, and the
         * models end with the window, until `keep_running` again.
         *
         * False when the platform cannot (a host build, or an APK without
         * squared's service), or the notification is off.
         *
         * @code
         * app.keep_running( { .title = "sqterm", .text = "1 session" } );
         * @endcode
         */
        bool keep_running( const RunningNotice &notice ) noexcept;
        void stop_running() noexcept;
        [[nodiscard]] bool keeps_running() const noexcept { return keeping_; }

        /**
         * @brief Call `hook` with `context` at the end of every launch and
         * every activity (`Ending`), for what is kept across them that
         * belongs to one (a widget, a pane's state, a FileSystem). A launch's
         * end is told before the Stage is emptied, then the activity's.
         *
         * Kept for the process, as the Stage's registries are: the same
         * hook and context again is a no-op, so `squared_main`, which runs
         * again at each launch, may give it each time. False, and reported,
         * once `max_end_hooks` are there. Allocates nothing.
         */
        bool at_end( EndHook hook, void *context ) noexcept;
        /** @brief Stop calling `hook` with `context` (a module that goes). */
        void drop_at_end( EndHook hook, void *context ) noexcept;

        /**
         * @brief End this launch as the Console's `app stop` does: the screens
         * go, and the models go on, if the notification shows; the next
         * window's `squared_main` finds them running.
         */
        void stop() noexcept;
        /** @brief End every model, the notification with them; the screens stay (the Console's `models stop`). */
        void stop_models() noexcept;
        /** @brief Exit with no window, on the one thread left: every model saves and ends. */
        void exit() noexcept { shut_down(); }
        /** @brief How many `at_end` hooks an App holds. */
        static constexpr std::size_t max_end_hooks = 8;

        /**
         * @brief Where the app's telegraphs meet, for what only the app and
         * the Console may tell it: `app.dispatcher().express( code_input )`,
         * `block`, `log`, `dump`.
         */
        [[nodiscard]] messaging::Dispatcher &dispatcher() noexcept { return dispatcher_; }

        /** @brief The UI's telegraph (the Stage's). */
        [[nodiscard]] messaging::TelegraphUi &telegraph() noexcept { return dispatcher_.ui(); }

        // sq::app::Application, for the platform.
        void set_text_input_service( app::TextInputService *service ) noexcept override;
        void set_clipboard_service( app::ClipboardService *service ) noexcept override;
        void set_system_gesture_service( app::SystemGestureService *service ) noexcept override;
        void set_background_service( app::BackgroundService *service ) noexcept override;
        void set_report( app::Report report ) noexcept override;
        [[nodiscard]] bool create( app::Runtime &runtime ) override;
        void handle_event( const app::Event &event ) override;
        void update( std::chrono::nanoseconds delta ) override;
        void render( graphics::Context &graphics ) override;
        void foreground() override;
        void background() override;
        void resume() override;
        void closing() override;
        void low_memory() override;
        void resize( int width, int height ) override;
        void safe_area_changed( const app::SafeArea &area ) override;
        void density_changed( int dots_per_inch ) override;
        void surface_created( graphics::Context &graphics ) override;
        void dispose() override;
        [[nodiscard]] bool quit_requested() const noexcept override;
        void set_saved_state( std::span<const std::byte> saved ) noexcept override;
        [[nodiscard]] std::size_t save_state( std::span<std::byte> out ) noexcept override;
        [[nodiscard]] bool take_background_request() noexcept override;
        [[nodiscard]] bool hides_bars() const noexcept override { return stage.hides_bars(); }
        [[nodiscard]] std::chrono::nanoseconds idle_wait() noexcept override;
        [[nodiscard]] int wake_fd() const noexcept override;
        void woke() noexcept override;
        [[nodiscard]] bool needs_render() noexcept override { return stage.prepare_frame(); }
        void redraw_all() noexcept override { stage.redraw_all(); }

    private:
        struct EndAt
        {
                EndHook hook = nullptr;
                void *context = nullptr;
        };
        void tell_end( Ending ending ) noexcept;
        void shut_down() noexcept;
        void end_launch() noexcept;
        void end_with_app() noexcept;
        void forget_launch() noexcept;
        [[nodiscard]] bool still_runs( std::string_view type ) noexcept;
        void settle_notification() noexcept;
        void say_notification();
        void answered( std::int64_t what ) noexcept;
        void find_saves( files::FileSystem &files );
        // The saves of a launched model, by `detail::saved_as`; none: run()'s one.
        [[nodiscard]] detail::ModelFile model_file( std::span<const std::string_view> types );
        // Room at the dispatcher for a model of these names, or why not, said.
        [[nodiscard]] messaging::detail::Lane *
        place_for( const messaging::ModelNames &names, const messaging::HarnessSettings &settings );
        void turn_models() noexcept;
        void end_models() noexcept;

        // `types`: what its saves are kept by (model_file).
        template<typename M, typename... Args>
        bool start_model( std::span<const std::string_view> types, Args &&...args )
        {
            static constexpr messaging::ModelNames names = messaging::detail::goes_by<M>();
            if( still_runs( names.type ) ) {
                return true;
            }
            messaging::detail::Lane *lane = place_for( names, messaging::detail::settings_of<M>() );
            if( lane == nullptr ) {
                return false;
            }
            const detail::ModelPlace at{ dispatcher_, *lane };
            if constexpr( SavingModel<M> ) {
                models_.push_back( detail::saving_model<detail::Saving<M>>(
                    at, model_file( types ), std::forward<Args>( args )... ) );
            } else {
                models_.push_back(
                    std::make_unique<detail::ModelOf<M>>( at, std::forward<Args>( args )... ) );
            }
            models_.back()->type = names.type;
            models_.back()->ends_with_app = messaging::detail::settings_of<M>().ends_with_app;
            settle_notification();
            return true;
        }
        void restore_screens( std::string_view saved );

        /// The models, in the order they were launched.
        std::vector<detail::HeldModel> models_;
        app::Report report_{};
        time::TimePoint left_at_{};
        /// What the platform kept for the activity being made: until create() returns.
        std::span<const std::byte> saved_{};
        /// Where the models' saves are kept: the platform's path of the one
        /// model's, found when the process first starts; empty: not kept.
        std::string model_path_;
        /// A model's thread could not write its save: said when the app comes back.
        std::atomic<bool> save_failed_{ false };
        /// at_end's hooks, for the process.
        std::array<EndAt, max_end_hooks> ends_{};
        std::uint8_t end_count_ = 0;
        bool started_ = false;
        /// The platform's, for the process (outlives each activity).
        app::BackgroundService *background_ = nullptr;
        /// What the app gave the notification; empty: squared's own words.
        std::string notice_title_;
        std::string notice_text_;
        /// The notification's panes, and where it is kept that one was said.
        Taken notice_answer_;
        /// Whether the app goes on off the screen: when a model does, when the
        /// app said so (keep_running), or not at all (stop_running).
        enum class Keep : std::uint8_t { by_models, asked, declined };
        Keep keep_ = Keep::by_models;
        /// A pane to show: why it asks, or that it is off; once there is a screen.
        enum class Say : std::uint8_t { nothing, why, off };
        Say say_ = Say::nothing;
        bool starting_ = false; ///< squared_main runs
        bool asking_ = false;   ///< Android's question is up
        bool quit_ = false;
        bool keeping_ = false;
        bool visible_ = true;
        bool to_background_ = false;
};

// The dispatcher (29,440 bytes at the default knobs, which size it: the UI's
// cache of latest values, most of it), then the Stage (4,152 bytes when it
// was first counted, 2,960 of them what screens and panes keep; its 64 added
// screens and 64 custom types since), the models' list, the path, the saved
// state's view, at_end's eight hooks, and the App's own few bytes. Each
// model's line is made as it is launched (messaging's detail::Lane).
static_assert( sizeof( App ) <= sizeof( messaging::Dispatcher ) + 6144 );

} // namespace sq

/**
 * @brief The app's own start: written by the app, called once by the App when
 * the first window is up. Push the first screen, and launch the models:
 *
 *     void squared_main( sq::App &app ) { app.launch<Prefs>(); app.stage.push( layouts::landing ); }
 */
export extern "C++" void squared_main( sq::App &app );
