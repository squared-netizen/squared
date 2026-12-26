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

/** @brief A model's runner, whatever the model's type: what `App::run` keeps. */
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
};

template<typename M>
class ModelOf final : public ModelHolder
{
    public:
        template<typename... Args>
        explicit ModelOf( messaging::TelegraphLine &line, Args &&...args ) noexcept
            : runner_( line, std::forward<Args>( args )... )
        {}

        std::uint32_t turn() noexcept override { return runner_.threaded() ? 0 : runner_.turn(); }
        [[nodiscard]] bool on_ui_thread() const noexcept override { return !runner_.threaded(); }

    private:
        messaging::ModelRunner<M> runner_;
};

/** @brief The model's runner, as the App keeps it. */
using HeldModel = std::unique_ptr<ModelHolder>;

/** @brief A model that saves, run on the UI thread: the tag first, as `ModelRunner` takes it. */
template<typename S, typename... Rest>
[[nodiscard]] HeldModel saving_on_ui_thread( messaging::TelegraphLine &line, ModelFile file,
                                             messaging::OnUiThread tag, Rest &&...rest )
{
    return std::make_unique<ModelOf<S>>( line, tag, std::move( file ),
                                         std::forward<Rest>( rest )... );
}

/** @brief A model that saves (`S`, a `Saving`), made with where its save is kept. */
template<typename S, typename... Args>
[[nodiscard]] HeldModel saving_model( messaging::TelegraphLine &line, ModelFile file,
                                      Args &&...args )
{
    if constexpr( messaging::detail::starts_on_ui_thread<Args...> ) {
        return saving_on_ui_thread<S>( line, std::move( file ), std::forward<Args>( args )... );
    } else {
        return std::make_unique<ModelOf<S>>( line, std::move( file ),
                                             std::forward<Args>( args )... );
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
 * @brief The app: the Telegraph, the model at its far end, and the Stage at
 * its near one. One for the whole process.
 *
 * The platform makes it once and keeps it while the process lives, so an
 * activity Android recreates reattaches to the same App and the model keeps
 * running. It calls `squared_main` once, when the first window is there and
 * the skin is loaded; the app pushes its first screen there and starts its
 * model with `run`. Quitting (`quit()`, a `quit` tap) stops the model, after
 * it saves, and empties the stack: the next launch in the same process starts
 * afresh. Back at the root screen sends the app to the background instead.
 *
 * It is the platform's `sq::app::Application`: an app does not call those
 * methods, the platform does.
 *
 * What it keeps: the screens, in what Android keeps for the activity (its
 * saved instance state, 7.8), shown again only when Android brings the app
 * back after ending its process; a swipe from the recent apps or a quit
 * starts it fresh. And a model's own save (`sq::Save`), in the app's private
 * files (`squared/model.state`), written on the model's thread after each
 * `background` and given back to it before its next `start`, whatever ended
 * the last run.
 */
class App final : public app::Application
{
        // First, so it is made before the Stage, which holds its UI end, and
        // destroyed after the model, which holds the other.
        messaging::TelegraphLine line_;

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
         * @brief Start the model `M` at the far end of the Telegraph, made
         * from `args` on its own thread (named "model"), or on this one with
         * `messaging::on_ui_thread` first, one turn a frame. One model to an
         * app: false, and reported, for a second.
         *
         * A model with `save( sq::Save & )` keeps what it writes there: it
         * is called after each `background`, and the last save's values come
         * back to its `receive`, as `set`s, before its `start`.
         *
         * Allocates the runner, the model inside it, once; and a model that
         * saves, its last save, read here and freed once given back.
         */
        template<typename M, typename... Args>
        bool run( Args &&...args )
        {
            if( model_ != nullptr ) {
                report_( "app: run: a model runs already; an app has one" );
                return false;
            }
            if constexpr( SavingModel<M> ) {
                using Saved = detail::Saving<M>;
                model_ = detail::saving_model<Saved>( line_, model_file(),
                                                      std::forward<Args>( args )... );
            } else {
                using Held = detail::ModelOf<M>;
                model_ = std::make_unique<Held>( line_, std::forward<Args>( args )... );
            }
            return true;
        }

        /** @brief Whether a model runs. */
        [[nodiscard]] bool running() const noexcept { return model_ != nullptr; }

        /** @brief Quit: the model saves and stops, and the platform closes the app. */
        void quit() noexcept { quit_ = true; }

        /**
         * @brief Keep running while the app is off the screen, with a
         * notification saying so (Android: a foreground service, so the
         * system neither freezes nor ends the process): for a model whose
         * work goes on, a shell, a download. Again to change the text.
         *
         * While it runs, a new launch (a swipe from the recent apps, then
         * the app opened again) comes back to the model that runs, rather
         * than starting afresh. Quitting stops it, and so does
         * `stop_running`. Exit in the notification is a quit.
         *
         * False when the platform cannot (a host build), or the app has not
         * declared it (Android: dev.squared.ModelService in the manifest;
         * see the template's README). Nothing is allocated.
         *
         * @code
         * app.keep_running( { .title = "sqterm", .text = "1 session" } );
         * @endcode
         */
        bool keep_running( const RunningNotice &notice ) noexcept;
        void stop_running() noexcept;
        [[nodiscard]] bool keeps_running() const noexcept { return keeping_; }

        /** @brief The UI end of the Telegraph (the Stage's). */
        [[nodiscard]] messaging::TelegraphUi &telegraph() noexcept { return line_.ui(); }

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
        void shut_down() noexcept;
        void find_saves( files::FileSystem &files );
        [[nodiscard]] detail::ModelFile model_file();
        void restore_screens( std::string_view saved );

        detail::HeldModel model_;
        app::Report report_{};
        time::TimePoint left_at_{};
        /// What the platform kept for the activity being made: until create() returns.
        std::span<const std::byte> saved_{};
        /// Where the model's save is kept: the platform's path, found when
        /// the process first starts; empty: not kept.
        std::string model_path_;
        /// The model's thread could not write its save: said when the app comes back.
        std::atomic<bool> save_failed_{ false };
        bool started_ = false;
        /// The platform's, for the process (outlives each activity).
        app::BackgroundService *background_ = nullptr;
        bool quit_ = false;
        bool keeping_ = false;
        bool visible_ = true;
        bool to_background_ = false;
};

// The Telegraph line (88,576 bytes at the default knobs, which size it), then
// the Stage (4,152 bytes, 2,960 of them what screens and panes keep), the
// model's runner, the path, the saved state's view, and the App's own few
// bytes, rounded to the line's 64: 92,864 since 12.4 (the Stage's clipboard
// pointer crossed a 64-byte step); 92,928 since 1.21.0 (the system gestures
// and the drawer tags kept clear of them crossed the next); 1,536 more since
// the Stage holds 64 added screens and 64 custom types, not 16 each.
static_assert( sizeof( App ) <= sizeof( messaging::TelegraphLine ) + 5888 );

} // namespace sq

/**
 * @brief The app's own start: written by the app, called once by the App when
 * the first window is up. Push the first screen, and start the model:
 *
 *     void squared_main( sq::App &app ) { app.run<Prefs>(); app.stage.push( layouts::landing ); }
 */
export extern "C++" void squared_main( sq::App &app );
