export module sq.stage:stage;

import sq.app;
import sq.files;
import sq.function;
import sq.graphics;
import sq.gui;
import sq.messaging;
import std;

export namespace sq
{

class App;
class Stage;

/**
 * @brief A screen written in C++: a type with a name and a build, no object.
 *
 * ```cpp
 * struct About {
 *     static constexpr std::string_view name = "about";
 *     static void build( sq::gui::LayoutWriter &root );
 * };
 * ```
 *
 * `build` writes the screen's table, as a layout file compiles to; it runs
 * each time the screen is shown. The name is what a tap navigates to
 * (`push about`); lowercase words, digits and `_`.
 *
 * The same type opens as a pane (`open<S>()`, `open about`). Two constants,
 * both optional, say how it shows then, as a pane file's `place` and `modal`:
 *
 * ```cpp
 *     static constexpr sq::gui::PanePlace place = sq::gui::PanePlace::bottom;
 *     static constexpr bool modal = true;
 * ```
 *
 * `static void closed( sq::Stage & )`, if it has one, is called once its pane
 * has closed, by a button, Back or the screen beneath going; not when only the
 * window goes, since the pane comes back with it.
 */
template<typename S>
concept ScreenType = requires( gui::LayoutWriter &root ) {
    { S::name } -> std::convertible_to<std::string_view>;
    S::build( root );
};

/**
 * @brief Makes a custom node's widget (a layout's `"type": "custom"`);
 * nullptr for none. Given the Stage: its `telegraph()` for what the widget
 * shows of the model and sends to it, and its navigation.
 */
using CustomMaker = std::unique_ptr<gui::Widget> ( * )( Stage &stage );

/**
 * @brief Called when the drawing surface is there again (`Stage::on_surface`),
 * with the graphics context: textures the app made itself are restored here
 * (`texture.restore( graphics )`), before the screen is built again.
 */
using SurfaceHook = sq::Callback<void( graphics::Context &graphics )>;

/**
 * @brief Called once, after a frame was drawn (`Stage::after_next_frame`):
 * what waits for the app to be on the screen, such as clearing a
 * safe-start marker (sq.plugin's `SafeStart::started`).
 */
using FrameHook = sq::Callback<void()>;

/**
 * @brief Asked first when Back comes and no pane is open
 * (`Stage::take_back`): true when the screen took it (a tab of its own
 * closed), false to let the stage go back.
 */
using BackHook = sq::Callback<bool()>;

/** @brief What a name a screen took is told with (`Stage::take`). */
using Asked = sq::Callback<void( const messaging::Received & )>;

/** @brief What a service a screen provides is asked with (`Stage::provide`). */
using Provides =
    sq::Callback<void( const messaging::Received &, const messaging::ServiceRequest & )>;

/**
 * @brief A name a screen or widget took (`Stage::take`), given back as this
 * goes. Empty (`if( taken )`): it was not. It goes before the Stage does, as
 * a widget's does.
 */
class Taken final
{
    public:
        Taken() noexcept = default;
        Taken( Taken &&other ) noexcept
            : stage_( std::exchange( other.stage_, nullptr ) )
            , name_( other.name_ )
            , turn_( other.turn_ )
        {}
        Taken &operator=( Taken &&other ) noexcept
        {
            if( this != &other ) {
                give_back();
                stage_ = std::exchange( other.stage_, nullptr );
                name_ = other.name_;
                turn_ = other.turn_;
            }
            return *this;
        }
        Taken( const Taken & ) = delete;
        Taken &operator=( const Taken & ) = delete;
        ~Taken() { give_back(); }

        [[nodiscard]] explicit operator bool() const noexcept { return stage_ != nullptr; }

        /** @brief Give the name back now. */
        void give_back() noexcept;

        /** @brief Taken until the launch ends, whatever happens to this: what `squared_main` takes. */
        void keep() noexcept { stage_ = nullptr; }

    private:
        friend class Stage;
        Taken( Stage &stage, messaging::Name name, std::uint32_t turn ) noexcept
            : stage_( &stage )
            , name_( name )
            , turn_( turn )
        {}

        Stage *stage_ = nullptr;
        messaging::Name name_;
        std::uint32_t turn_ = 0; // which taking of it: the name may be another's by now
};

/**
 * @brief Where a layout's icons come from (a button's `"icon": "md-pencil"`):
 * the drawable for a name, or nullptr for one it has none of. An app with
 * sq.icons gives its IconFont's (`sq::icons::IconFont::icon`).
 */
using IconSource = sq::Callback<gui::DrawablePtr( std::string_view name )>;

namespace detail
{

/** @brief A C++ screen, as the Stage keeps it: its name, its build, how it shows as a pane. */
struct ScreenEntry final
{
        std::string_view name;
        void ( *build )( gui::LayoutWriter &root ) = nullptr;
        gui::PaneShape pane{};
        std::string_view title; ///< its pane's title bar's words; empty: none
        void ( *closed )( Stage &stage ) = nullptr;
};

/** @brief How the screen type `S` shows as a pane: its `place`, `modal`, `fit` and `close`, if it has them. */
template<typename S>
[[nodiscard]] consteval gui::PaneShape shape_of() noexcept
{
    gui::PaneShape shape;
    if constexpr( requires { S::place; } ) {
        shape.place = S::place;
    }
    if constexpr( requires { S::modal; } ) {
        shape.modal = S::modal;
    }
    if constexpr( requires { S::fit; } ) {
        shape.fit = S::fit;
    }
    if constexpr( requires { S::close; } ) {
        shape.close = S::close;
    }
    return shape;
}

/** @brief The words of the screen type `S`'s title bar: its `title`, if it has one. */
template<typename S>
[[nodiscard]] consteval std::string_view title_of() noexcept
{
    if constexpr( requires { S::title; } ) {
        return std::string_view( S::title );
    } else {
        return {};
    }
}

/** @brief What the screen type `S` is told once its pane has closed: its `closed`, if it has one. */
template<typename S>
[[nodiscard]] consteval auto closed_of() noexcept -> void ( * )( Stage & )
{
    if constexpr( requires( Stage &stage ) { S::closed( stage ); } ) {
        return &S::closed;
    } else {
        return nullptr;
    }
}

/** @brief A test's way in: defined by a test, never by the framework. The
 * global module's (extern "C++"): the test that defines it is not in sq.stage. */
extern "C++" struct StageProbe;

/** @brief The one entry of the screen type `S`. */
template<ScreenType S>
inline constexpr ScreenEntry screen_entry{ std::string_view( S::name ), &S::build, shape_of<S>(),
                                           title_of<S>(), closed_of<S>() };

} // namespace detail

/**
 * @brief The view: a stack of screens, each a layout or a C++ screen, with
 * the skin, the drawing, input, and the UI end of the Telegraph.
 *
 * Only the top screen has widgets: a screen that comes back (`back`) is
 * built again (a layout from its table, a C++ screen by its `build`). Panes
 * open over the top screen and belong to it: leaving the screen closes them.
 * A button's tap is sent as it reads: a telegram to the model, or a
 * navigation to this stack. The App owns the Stage and calls the rest; an app
 * calls `push`, `replace`, `back`, `open`, `close`, and `add` and `custom` to
 * name what its layout files reach.
 *
 * Navigation asked for while an event is being delivered (a tap), or while
 * the widgets act in a frame's update, waits until that has finished:
 * building the next screen replaces the widgets, and the tapped button, or
 * the widget acting, is one of them.
 */
class Stage final
{
    public:
        /** @brief How many screens the stack holds at most. */
        static constexpr std::size_t max_depth = 16;

        /** @brief How many C++ screens, and how many custom types, can be added. */
        static constexpr std::size_t max_added = 64;

        /** @brief How many panes can be open over a screen at once. */
        static constexpr std::size_t max_panes = 4;

        /** @brief How many bound widgets the screen and its panes have at most, together. */
        static constexpr std::size_t max_bindings = 128;

        /** @brief How many lists the screen and its panes show at once, together. */
        static constexpr std::size_t max_lists = 4;

        /** @brief How many of its item's values a list's row shows at most. */
        static constexpr std::size_t max_row_values = 8;

        /**
         * @brief What a screen or a pane keeps while its widgets are not
         * built (beneath the top, with no window, after the process ended):
         * its first `kept_scrolls` scroll panes' and lists' places, and an
         * edit not finished, up to `kept_text` bytes.
         */
        static constexpr std::size_t kept_scrolls = 4;
        static constexpr std::size_t kept_text = 128;

        /** @brief The most the saved stack takes: what the App writes it into. */
        static constexpr std::size_t saved_bytes = 8192;

        /** @brief The scratch a C++ screen writes into: nodes, bytes of text,
         *  numbers, and its nodes' extras (a tooltip, 1.35.0). */
        static constexpr std::size_t scratch_nodes = 256;
        static constexpr std::size_t scratch_text = 8192;
        static constexpr std::size_t scratch_numbers = 256;
        static constexpr std::size_t scratch_extras = 64;
        static constexpr std::size_t scratch_rules = 64;

        explicit Stage( messaging::TelegraphUi &telegraph ) noexcept;
        ~Stage();
        Stage( const Stage & ) = delete;
        Stage &operator=( const Stage & ) = delete;
        Stage( Stage && ) = delete;
        Stage &operator=( Stage && ) = delete;

        /**
         * @brief Show `layout` over the screen there is, which keeps nothing
         * but its layout, and closes its panes. False when the stack is full
         * (`max_depth`) or `layout` is a pane; the problem is reported.
         * `layout` must outlive its place on the stack: a compiled one
         * (`layouts::settings`) does.
         */
        bool push( const gui::Layout &layout ) noexcept;

        /**
         * @brief Show `layout` instead of the screen there is (or as the
         * first). False, and reported, when `layout` is a pane.
         */
        bool replace( const gui::Layout &layout ) noexcept;

        /** @brief Show the C++ screen `S` over the screen there is; as `push( layout )`. */
        template<ScreenType S>
        bool push() noexcept
        {
            return push_screen( detail::screen_entry<S> );
        }

        /** @brief Show the C++ screen `S` instead of the screen there is (or as the first). */
        template<ScreenType S>
        void replace() noexcept
        {
            change( { gui::TapKind::replace, top_pane, { nullptr, &detail::screen_entry<S> } } );
        }

        /**
         * @brief What the back button does: close the top pane if one is
         * open; else what the screen shown took Back for (`take_back`), when
         * it takes it; or else go back to the screen beneath. False at the
         * root with no pane open and nothing taken: nothing to go back to.
         */
        bool back() noexcept;

        /**
         * @brief The screen shown takes Back before the stage goes back:
         * `hook()` is asked first (once no pane is open), and true
         * means it took it, such as a tab closed in the screen. Set by the
         * screen's own widget as it is built; the stage forgets it whenever
         * the screen is built again or another is shown, and with the window
         * (kept in its Drawing). Empty for none.
         */
        void take_back( BackHook hook ) noexcept;

        /**
         * @brief A screen or widget takes `key` while it is there: a model's
         * `do` or `set` of it calls `told`, on this thread, with its value
         * (or nothing, or the whole `messaging::Received` to answer it).
         * What the widget keeps gives the name back as it goes:
         *
         * ```cpp
         * flash_ = stage.take( names::code_flash, [this]( std::string_view text ) { flash( text ); } );
         * ```
         *
         * For what matters only now. What a model wants shown it states, and
         * a screen opened later has it. A parcel (`ParcelKey`) is handed over
         * whole, and one sent while no screen took its name comes at the next
         * frame. Empty when a model or another widget takes the name already.
         */
        template<typename K, typename F>
        [[nodiscard]] Taken take( const K &key, F told )
        {
            using V = typename K::value_type;
            return take_name(
                key.name(), [key, told = std::move( told )]( const messaging::Received &received ) {
                    static_cast<void>( key ); // a parcel's alone to open
                    if constexpr( messaging::is_parcel_key<K> ) {
                        if( auto value = messaging::unpack( received, key ) ) {
                            told( std::move( *value ) );
                        }
                    } else if constexpr( std::invocable<const F &, const messaging::Received &> ) {
                        told( received );
                    } else if constexpr( std::invocable<const F &> ) {
                        told();
                    } else if( const auto value = messaging::value_of<V>( received ) ) {
                        told( *value );
                    }
                } );
        }

        /**
         * @brief A screen or widget provides `service` while it is there, for
         * `kind` or (empty) for any: `told` is called with each request.
         * Answer with `telegraph().answer( received, key, value )`, now or
         * later (`received.to_answer()`). Empty when someone does already.
         */
        [[nodiscard]] Taken provide( const messaging::Service &service, std::string_view kind,
                                     Provides told );

        /**
         * @brief Open the pane `layout` over the screen shown: its file's
         * `place` and `modal` say where and how. False, and reported, when
         * `max_panes` are open or `layout` is a screen. The pane is built
         * when it opens and freed when it closes; it outlives nothing.
         */
        bool open( const gui::Layout &layout ) noexcept;

        /** @brief Open the C++ screen `S` as a pane; its `place` and `modal`, if it has them. */
        template<ScreenType S>
        bool open() noexcept
        {
            return open_screen( detail::screen_entry<S> );
        }

        /** @brief Close the top pane. False when none is open. */
        bool close() noexcept;

        /**
         * @brief Let taps reach the C++ screen `S` by its name (`push about`),
         * as names.json's `screens` lists it. In `squared_main`. False, and
         * reported, when `max_added` are already added or another has the name.
         */
        template<ScreenType S>
        bool add() noexcept
        {
            return add_screen( detail::screen_entry<S> );
        }

        /**
         * @brief Make a layout's custom node `name` with `make`. `name` must
         * outlive the Stage: a literal does. False, and reported, when
         * `max_added` are already there or `name` is.
         */
        bool custom( std::string_view name, CustomMaker make ) noexcept;

        /** @brief How many screens there are, once what waits has happened. */
        [[nodiscard]] std::size_t depth() const noexcept;

        /** @brief How many panes are open, once what waits has happened. */
        [[nodiscard]] std::size_t panes() const noexcept;

        /**
         * @brief The table of the screen shown: a layout, or what a C++
         * screen wrote (valid while it is shown, until a C++ pane is
         * written over it: they share one scratch); nullptr when there is
         * none, or it is not built (no window yet).
         */
        [[nodiscard]] const gui::Layout *top() const noexcept;

        /** @brief The name of the screen shown; empty when there is none. */
        [[nodiscard]] std::string_view top_name() const noexcept;

        /** @brief The name of the top pane; empty when none is open. */
        [[nodiscard]] std::string_view pane_name() const noexcept;

        /**
         * @brief Whether a pane called `name` is open, once what waits has
         * happened (an open counts; a close, a back over it, a push or a
         * replace end it). For an owner that keeps a pane's state for the
         * process (the file dialog) to tell whether its pane is still there:
         * a pane closed by Back, or gone with its launch, tells it nothing.
         */
        [[nodiscard]] bool pane_open( std::string_view name ) const noexcept;

        /**
         * @brief Every name `visit` can reach: the app's layouts (sqgen's
         * `layouts::all()`, screens and panes), then the C++ screens added.
         * Writes at most `out.size()`; returns how many there are.
         */
        [[nodiscard]] std::size_t names( std::span<std::string_view> out ) const noexcept;

        /**
         * @brief Show what is called `name`, as a tap's push or open does: a
         * pane layout opens over the screen shown; a screen layout or an
         * added C++ screen is pushed. False, said and counted
         * (`missing_names`) when nothing is called that. What a screen walk
         * (sq.walk) does with each name.
         */
        bool visit( std::string_view name ) noexcept;

        /** @brief Whether the C++ screen `S` is the one shown. */
        template<ScreenType S>
        [[nodiscard]] bool showing() const noexcept
        {
            return depth_ != 0 && screens_[depth_ - 1].screen == &detail::screen_entry<S>;
        }

        /**
         * @brief The app's layout called `name`, from its layout files
         * (sqgen's `layouts::all()`); nullptr when there is none.
         */
        [[nodiscard]] static const gui::Layout *find( std::string_view name ) noexcept;

        /** @brief The UI end of the Telegraph: send, and read what the model said. */
        [[nodiscard]] messaging::TelegraphUi &telegraph() noexcept { return telegraph_; }

        /**
         * @brief The app's files (the platform's: `Internal` is what the APK
         * bundles), for a custom widget that reads its own (a font to
         * `map`); nullptr before the first window.
         */
        [[nodiscard]] files::FileSystem *files() const noexcept { return files_; }
        /// Told a later window's files (Android made the activity again, the
        /// process and its App kept): what holds the last window's, which
        /// went with it, takes these. squared_main does not run again then.
        using FilesMoved = void ( * )( void *context, files::FileSystem &files ) noexcept;
        /// At most `files_moved_most`; one already there (the same pair) is
        /// not added again. False when there is no room.
        bool on_files_moved( FilesMoved moved, void *context ) noexcept;
        static constexpr std::size_t files_moved_most = 4;

        /**
         * @brief The platform's clipboard: what a paste reads, a copy writes;
         * nullptr where the platform gives none (a host test, until it does).
         *
         * @code
         * if( sq::app::ClipboardService *clip = stage.clipboard() ) { clip->set_text( "copied" ); }
         * @endcode
         */
        [[nodiscard]] app::ClipboardService *clipboard() const noexcept { return clipboard_; }

        /**
         * @brief The soft keyboard up or away for the focused widget that
         * takes text, or the other of the two: for a widget whose
         * keyboard_on_focus() is false and that asks itself (sqterm's
         * terminal, on a two-finger tap). Nothing without a drawing or a
         * focused text widget.
         */
        void show_keyboard( bool shown );
        void toggle_keyboard();

        /** @brief Told where two fingers tapped (in logical units). */
        using TwoFingerTap = sq::Callback<void( float x, float y )>;
        /**
         * @brief Be told when two fingers tap where no widget takes the
         * pinch (down and up within 400 ms, neither pinched nor spread): an
         * app's own gesture, sqterm's and sqIDE's the soft keyboard up or
         * away. A pinch there still zooms the UI. Empty: none (1.33.0).
         */
        void set_on_two_finger_tap( TwoFingerTap tapped ) noexcept
        {
            two_finger_tap_ = std::move( tapped );
        }

        /**
         * @brief Give one of the top screen's widgets the focus, as a tap or
         * Tab would (a form's Enter moving on to its next field). False, and
         * nothing changed, for a widget Tab could not reach there, or with
         * no drawing yet.
         *
         * @code
         * if( !stage.focus( *next_field ) ) { stage.show_keyboard( false ); }
         * @endcode
         */
        bool focus( gui::Widget &widget );
        [[nodiscard]] bool keyboard_shown() noexcept;

        /**
         * @brief The window's size classes (compact, medium, expanded; in dp,
         * from the screen's density), as its widgets read them
         * (`gui::layout_class_of`). The default before a window.
         */
        [[nodiscard]] gui::LayoutClass layout_class() noexcept;

        /**
         * @brief Pixels to one logical unit (the drawable's shorter side is
         * 720 units), for a custom widget that draws pixel-exact, as a
         * terminal's glyphs are; 0 before the first window.
         */
        [[nodiscard]] float pixels_per_unit() const noexcept;

        /**
         * @brief The look the interface is drawn in: a look's tokens
         * (gui::parse_look reads a look.json; gui::built_in_looks lists
         * the compiled ones: dark, Motif light and Motif dark). Applied now when a window is up, its every style made again;
         * else when one comes. gui::default_look() until set.
         */
        void set_look( const gui::Tokens &tokens );

        /**
         * @brief Motion kept to what a finger moves (gui::Skin's
         * `reduce_motion`): drawers open at once, scrolls do not fling.
         * Now when a window is up, else when one comes.
         */
        void set_reduce_motion( bool on ) noexcept;
        [[nodiscard]] bool reduces_motion() const noexcept { return reduce_motion_; }
        [[nodiscard]] gui::Tokens look() const noexcept
        {
            return look_ != nullptr ? *look_ : gui::default_look().tokens();
        }

        /**
         * @brief Call `hook( graphics )` each time the drawing
         * surface is made (the first, and each one after Android took it
         * away), before the screen is built again: what an app's own
         * textures need to come back. One; a later call replaces it, and
         * an empty one removes it. What it refers to must outlive the Stage.
         */
        void on_surface( SurfaceHook hook ) noexcept;

        /**
         * @brief Call `hook()` once, after the next frame is drawn
         * (a frame that changed nothing on the screen does not count), then
         * forget it. One; a later call replaces it, and an empty one
         * removes it. Called from squared_main, it runs after the app's
         * first frame. What it refers to must outlive the Stage.
         */
        void after_next_frame( FrameHook hook ) noexcept;

        /**
         * @brief Where icons come from, for every layout built after this
         * (screens, panes, list rows): `source( name )`. None (the
         * default): a layout's icons are not drawn, and that is no problem.
         * What it refers to must outlive the Stage.
         */
        void set_icons( IconSource source ) noexcept;

        /** @brief The icon named `name` (`"md-folder"`), from `set_icons`' source; null when none. */
        [[nodiscard]] gui::DrawablePtr icon_named( std::string_view name ) const;

        /** @brief How many widgets on the screen and its panes show a value of the model's. */
        [[nodiscard]] std::size_t bindings() const noexcept;

        /** @brief How many lists the screen and its panes show. */
        [[nodiscard]] std::size_t lists() const noexcept;

        /** @brief The skin could not be loaded: the Stage draws dark red. */
        [[nodiscard]] bool failed() const noexcept { return failed_; }

        /**
         * @brief How many times a name was asked for that nothing registered
         * (a layout's custom type, a screen a tap or the kept screens name),
         * since the process started; 255 at most. Each is also said. A
         * screen walk (sq.walk) and an app's tests check it stays 0: a
         * missing name otherwise shows only as a line of text on screen.
         */
        [[nodiscard]] std::size_t missing_names() const noexcept { return missing_; }

        /**
         * @brief Whether the stack is kept for Android, to be shown again,
         * panes, scrolls and an unfinished edit with it, when Android brings
         * the app back after ending its process: on, unless an app says
         * otherwise in `squared_main`. A swipe from the recent apps or a quit
         * starts the app fresh either way.
         */
        void keep_screens( bool keep ) noexcept { keep_screens_ = keep; }
        [[nodiscard]] bool keeps_screens() const noexcept { return keep_screens_; }

        /**
         * @brief Whether the system bars (status and navigation) are hidden:
         * on by default. A swipe from the edge shows them for a moment. A tool
         * that wants them, such as an editor, turns this off; it takes effect
         * at the next frame.
         */
        void hide_bars( bool hide ) noexcept { hide_bars_ = hide; }
        [[nodiscard]] bool hides_bars() const noexcept { return hide_bars_; }
        /**
         * @brief The UI's zoom, in percent: the least and the most it can be
         * (the hard limits `set_zoom_range` keeps within), and its steps.
         */
        static constexpr int least_zoom = 50;
        static constexpr int most_zoom = 300;
        static constexpr int zoom_step = 5;
        /**
         * @brief How big the UI is, in percent: at 100 the drawable's
         * shorter side is 720 units; at 200, 360 (everything twice as big).
         * A two-finger pinch changes it in every squared app, laid out once
         * a step; it is kept in the app's private files (`squared/zoom`)
         * for the next launch. A widget may take the pinch instead
         * (`gui::Widget::pinch`): a terminal's font.
         */
        [[nodiscard]] int zoom() const noexcept;
        /**
         * @brief Set the zoom (a settings screen's): brought into the range,
         * to the nearest step, laid out at the next frame, and kept as a
         * pinch's is.
         * @code
         * app.stage.set_zoom( 150 );
         * @endcode
         */
        void set_zoom( int percent ) noexcept;
        /**
         * @brief The range a pinch and `set_zoom` keep to (a settings
         * screen's Least and Most): each brought within `least_zoom` and
         * `most_zoom`, to the nearest step, the two swapped if the wrong way
         * round. The zoom, if now outside it, is brought in and kept. Not
         * kept itself: the app sets it again at each start (from its
         * preferences).
         * @code
         * app.stage.set_zoom_range( 75, 200 );
         * @endcode
         */
        void set_zoom_range( int least, int most ) noexcept;
        [[nodiscard]] int zoom_least() const noexcept { return least_steps_ * zoom_step; }
        [[nodiscard]] int zoom_most() const noexcept { return most_steps_ * zoom_step; }
        /**
         * @brief Whether a pinch zooms the UI: on by default. Off, both
         * fingers reach the widgets as touches, as a game's canvas wants, and
         * no widget is offered a pinch. At any time: turned off during a
         * pinch, that pinch ends (the zoom it reached is kept, a widget that
         * had it is told it ended) and its fingers reach nothing until they
         * are lifted.
         */
        void pinch_zoom( bool on ) noexcept;
        [[nodiscard]] bool pinch_zooms() const noexcept { return !no_pinch_; }

        /**
         * @brief The stack, a line a screen from the root, then the panes over
         * the top, each with what it keeps: what the Console's `screens` shows.
         */
        void describe( app::Report out ) noexcept;

        /**
         * @brief What a person could read on the screen now, and where, in
         * the window's pixels: each text the widgets would draw, but those
         * clipped away or under an opaque fill (gui::TextReader). For a test
         * to look and to tap by; it paints every widget and allocates, so
         * never in a frame.
         */
        [[nodiscard]] std::vector<gui::TextReader::Text> texts();

        /**
         * @brief `texts` in lines: "WIDTH HEIGHT" first, then "X Y WIDTH
         * HEIGHT TEXT" each, in whole pixels, a long text cut. What the
         * Console's `screens read` shows and a device's test taps by.
         */
        void read( app::Report out );

    private:
        friend class App;
        friend struct detail::StageProbe;

        /**
         * @brief What a screen or a pane keeps of its widgets while they are
         * not built: its first scrolls, in the layout's order (a list's rows
         * not counted), and which text field had an edit not finished, with
         * its text.
         */
        struct Kept final
        {
                /// `field` when there is no edit kept.
                static constexpr std::uint8_t no_field = 0xFF;

                std::array<float, kept_scrolls> scroll{};
                std::array<char, kept_text> text{};
                std::uint8_t scrolls = 0;
                std::uint8_t field = no_field;
                std::uint8_t text_length = 0;
        };

        /** @brief A screen on the stack: a layout, or a C++ screen. */
        struct Shown final
        {
                const gui::Layout *layout = nullptr;
                const detail::ScreenEntry *screen = nullptr;
        };

        /** @brief `Change::pane` for the top pane, whichever it is. */
        static constexpr std::uint8_t top_pane = 0xFF;

        /** @brief A navigation waiting for an event's delivery to finish. */
        struct Change final
        {
                gui::TapKind kind = gui::TapKind::none;
                /// The pane a `close` closes: its slot, or `top_pane`.
                std::uint8_t pane = top_pane;
                Shown shown;
        };

        /**
         * @brief A slot a pane opens in: what it shows, and its window while
         * built. A slot keeps its address while the pane is open, so its
         * buttons' taps say which pane they are in (`close`).
         */
        struct Pane final
        {
                Stage *stage = nullptr;
                Shown shown;
                gui::PaneFrame *frame = nullptr;
                /// 0: free; else its place among the open panes, 1 the lowest.
                std::uint8_t order = 0;
                gui::PanePlace place = gui::PanePlace::center;
                /// Sized to what it holds (PaneShape::fit); else the screen's share.
                bool fit = false;
                /// What it keeps while it is not built.
                Kept kept;
        };

        /** @brief The screens and panes there will be, once what waits has happened. */
        struct Counts final
        {
                std::size_t depth = 0;
                std::size_t panes = 0;
        };

        /** @brief A custom node's type, and what makes it. */
        struct Custom final
        {
                std::string_view name;
                CustomMaker make = nullptr;
        };

        /// A widget showing a value of the model's: where, what it is, and
        /// an edit waiting to be sent. A free slot has no widget; slots keep
        /// their place, so a pane's closing leaves the others where they are.
        struct Binding final
        {
                messaging::Address address;
                gui::Widget *widget = nullptr;
                /// A slider's value, waiting for the frame to send it.
                float pending = 0.0F;
                gui::NodeType type = gui::NodeType::label;
                messaging::ValueType value = messaging::ValueType::none;
                /// The screen (`screen_owner`) or a pane's slot; in a list's
                /// row, the row's table (`gui::List::table`): the list says whose.
                std::uint8_t owner = 0;
                bool sends_set : 1 = false;
                /// `pending` is to be sent.
                bool sending : 1 = false;
                /// A value came while the widget was held: shown on release.
                bool stale : 1 = false;
                /// In a list's row: `list` is which, `owner` the row's table.
                bool in_row : 1 = false;
                /// Its address's uid is the item's the row shows; 0 while none.
                bool row_uid : 1 = false;
                std::uint8_t list : 2 = 0;
        };

        /** @brief A list shown, bound to a model's list: what of it the cache keeps. */
        struct ListBinding;

        /** @brief What the window has: the skin's pieces, the batch, the camera, the widgets. */
        struct Drawing;

        /// The top screen's widgets, its panes' among them; nullptr while the
        /// skin is not loaded (no window yet, or it failed). Internal since 7.7.
        [[nodiscard]] gui::Ui *ui() noexcept;

        // What the App calls.
        void attach( app::Runtime &runtime );
        void detach() noexcept;
        void clear() noexcept;
        [[nodiscard]] bool event( const app::Event &event );
        void update( std::chrono::nanoseconds delta ) noexcept;
        /// Lay out and find what changed: false when this frame draws
        /// nothing (render() may then be skipped, and the swap with it).
        [[nodiscard]] bool prepare_frame() noexcept;
        /// Draws what prepare_frame() found changed, and what the buffer
        /// lacks from the frames before (its age); prepares first if not yet.
        void render( graphics::Context &graphics ) noexcept;
        /// How long the loop may wait before the next frame: 0 for at once,
        /// max for until an event or the model wakes it.
        [[nodiscard]] std::chrono::nanoseconds idle_wait() noexcept;
        /// The next frame is drawn whole: something drew over the window.
        void redraw_all() noexcept;
        void resize( int pixel_width, int pixel_height ) noexcept;
        void set_safe_area( const app::SafeArea &area ) noexcept;
        /**
         * @brief The screen's density, in dots an inch (Android's
         * `AConfiguration_getDensity`): what the window's size classes are
         * measured with (dp, a 160th of an inch). Before one is given, a
         * phone's is assumed (a shorter side of 400 dp).
         */
        void set_density( int dots_per_inch ) noexcept;
        void surface_created( graphics::Context &graphics ) noexcept;
        void set_report( app::Report report ) noexcept { report_ = report; }
        void set_text_input_service( app::TextInputService *service ) noexcept;
        void set_clipboard( app::ClipboardService *service ) noexcept;
        /// The platform's system gestures: each drawer tag's touch area is
        /// kept clear of them (the back gesture's edges), told at each layout.
        void set_system_gestures( app::SystemGestureService *service ) noexcept;
        void exclude_gestures() noexcept;
        [[nodiscard]] bool leave_requested() const noexcept { return leave_; }
        [[nodiscard]] bool take_background_request() noexcept
        {
            const bool asked = background_; // a bit-field: no std::exchange
            background_ = false;
            return asked;
        }
        void check_screens() noexcept;
        void low_memory() noexcept;
        [[nodiscard]] std::size_t save( std::span<char> out ) noexcept;
        bool restore( std::string_view saved ) noexcept;
        void settle() noexcept;
        // The pinch (12.6b): recognised from the platform's pointer events.
        [[nodiscard]] bool pinched( const app::Event &event ) noexcept;
        void end_pinch() noexcept;
        void bake_font_again() noexcept;
        /// The font's new size is not the last one yet: a finger is changing it.
        [[nodiscard]] bool font_waits() const noexcept;
        /// The pixels to a unit the font was last baked at (0: never); a test's.
        [[nodiscard]] float font_baked_at() const noexcept;
        void zoom_to( int step ) noexcept;
        void read_zoom() noexcept;
        void keep_zoom() noexcept;

        // What screens and panes keep while they are not built.
        void keep_shown() noexcept;
        void put_back() noexcept;
        [[nodiscard]] std::string_view name_of_shown( Shown shown ) const noexcept;

        // The stack.
        bool push_screen( const detail::ScreenEntry &screen ) noexcept;
        bool open_screen( const detail::ScreenEntry &screen ) noexcept;
        bool add_screen( const detail::ScreenEntry &screen ) noexcept;
        [[nodiscard]] Shown resolve( std::string_view name ) const noexcept;
        [[nodiscard]] const detail::ScreenEntry *added( std::string_view name ) const noexcept;
        [[nodiscard]] Counts after() const noexcept;
        void change( Change change ) noexcept;
        void apply( Change change ) noexcept;
        void flush() noexcept;
        void show_top() noexcept;
        void write( const detail::ScreenEntry &screen, gui::LayoutKind kind ) noexcept;
        [[nodiscard]] bool built( const gui::Layout &layout, gui::LayoutCheck check ) noexcept;
        void lay_out() noexcept;
        /// The window's size classes, from its pixels, the safe area and the density, to the Ui.
        void classify() noexcept;

        // Panes.
        void open_pane( Shown shown ) noexcept;
        void build_pane( Pane &pane ) noexcept;
        void close_pane( Pane &pane ) noexcept;
        void drop_panes() noexcept;
        void place_panes() noexcept;
        [[nodiscard]] Pane *top_pane_slot() noexcept;
        [[nodiscard]] const Pane *top_pane_slot() const noexcept;

        // Bound widgets.
        static void bound( void *context, const gui::Layout &layout, const gui::LayoutNode &node,
                           gui::Widget &widget ) noexcept;
        static void bound_in_pane( void *context, const gui::Layout &layout,
                                   const gui::LayoutNode &node, gui::Widget &widget ) noexcept;
        static void bound_in_row( void *context, const gui::Layout &layout,
                                  const gui::LayoutNode &node, gui::Widget &widget ) noexcept;
        void committed( gui::TextField &field ) noexcept;
        [[nodiscard]] Binding *bind( std::uint8_t owner, const gui::Layout &layout,
                                     const gui::LayoutNode &node, gui::Widget &widget,
                                     messaging::Address address ) noexcept;
        void unbind( Binding &binding ) noexcept;
        void unbind_all() noexcept;
        void unbind_owner( std::uint8_t owner ) noexcept;
        void changed( const messaging::Received &received ) noexcept;
        [[nodiscard]] Taken take_name( messaging::Name name, Asked told );
        friend class Taken;
        [[nodiscard]] Taken took( messaging::Name name, Asked told );
        void give_back( messaging::Name name, std::uint32_t turn ) noexcept;
        void asked( const messaging::Received &received ) noexcept;
        void say_missing() noexcept;
        void show( Binding &binding, const messaging::Telegram &telegram,
                   std::span<const std::byte> data ) noexcept;
        void blank( Binding &binding ) noexcept;
        [[nodiscard]] static bool held( const Binding &binding ) noexcept;
        [[nodiscard]] Binding *binding_of( const gui::Widget &widget ) noexcept;
        void set( const messaging::Telegram &telegram, std::span<const std::byte> data ) noexcept;
        void edited( gui::Widget &widget, bool on ) noexcept;
        void edited( gui::Widget &widget, float value ) noexcept;
        void edited( gui::TextField &field ) noexcept;
        /// A Choice's item chosen: its index, or its text, as bound.
        void chosen( gui::Choice &choice, std::size_t index ) noexcept;
        /// A NumberField's value changed: sent as a slider's is.
        void numbered( gui::NumberField &field, double value ) noexcept;
        /// `set` the binding's address to `text`.
        void send_text( Binding &binding, std::string_view text ) noexcept;
        void send_edits() noexcept;

        // Lists.
        static void listed( void *context, const gui::Layout &layout, const gui::LayoutNode &node,
                            gui::List &list ) noexcept;
        static void listed_in_pane( void *context, const gui::Layout &layout,
                                    const gui::LayoutNode &node, gui::List &list ) noexcept;
        static void row_shown( ListBinding *binding, gui::List &list, std::size_t slot,
                               std::uint32_t index ) noexcept;
        [[nodiscard]] static ListBinding &list_of_row( void *context ) noexcept;
        void add_list( std::uint8_t owner, const gui::Layout &layout, const gui::LayoutNode &node,
                       gui::List &list ) noexcept;
        void drop_list( ListBinding &shown ) noexcept;
        void drop_lists( std::uint8_t owner, bool every ) noexcept;
        [[nodiscard]] std::uint32_t uid_at( const ListBinding &shown,
                                            std::uint32_t index ) const noexcept;
        void show_row( ListBinding &shown, std::size_t slot ) noexcept;
        void keep_item( ListBinding &shown, std::uint32_t uid, bool keep ) noexcept;
        void list_state( const messaging::Received &received ) noexcept;
        void size_lists() noexcept;
        void ask_views() noexcept;
        void ask_view( ListBinding &shown ) noexcept;

        // Taps and custom nodes.
        static void tapped( void *context, std::string_view line ) noexcept;
        static void tapped_in_pane( void *context, std::string_view line ) noexcept;
        /// A pane's title bar's "×": that pane closed, as a `close` tap does.
        static void closed_by_button( Pane *closed ) noexcept;
        static void tapped_in_row( void *context, std::string_view line ) noexcept;
        static void tapped_row_uid( void *context, std::string_view line ) noexcept;
        static std::unique_ptr<gui::Widget> made( void *context, std::string_view name );
        /** @brief A name asked for, never registered: counted (missing_names). */
        void missed() noexcept;
        static std::unique_ptr<gui::Widget> made_in_pane( void *context, std::string_view name );
        static std::unique_ptr<gui::Widget> made_in_row( void *context, std::string_view name );
        static gui::DrawablePtr icon( void *context, std::string_view name );
        static gui::DrawablePtr icon_in_pane( void *context, std::string_view name );
        static gui::DrawablePtr icon_in_row( void *context, std::string_view name );
        void tap( std::string_view line ) noexcept;
        void send( std::string_view line, std::uint32_t uid = 0 ) noexcept;

        void say( const char *format, ... ) noexcept __attribute__( ( format( printf, 2, 3 ) ) );

        messaging::TelegraphUi &telegraph_;
        app::Report report_{};
        app::TextInputService *text_input_ = nullptr;
        app::ClipboardService *clipboard_ = nullptr;
        app::SystemGestureService *gestures_ = nullptr;
        /// The drawer tags last kept clear of the system gestures, in pixels.
        std::array<app::PixelRect, 4> excluded_{};
        std::uint8_t excluded_count_ = 0;
        TwoFingerTap two_finger_tap_;
        /// Where the skin is read from; nullptr: the compiled-in default. A test's.
        files::FileSystem *skin_files_ = nullptr;
        /// The platform's files, from the window's runtime (files()).
        files::FileSystem *files_ = nullptr;
        std::array<std::pair<FilesMoved, void *>, files_moved_most> files_moved_{};
        SurfaceHook surface_hook_;
        FrameHook frame_hook_;
        IconSource icon_source_;
        /// The names screens and widgets took, made with the first: before
        /// the drawing, whose widgets give theirs back as they go.
        struct Takes;
        std::unique_ptr<Takes> takes_;
        std::unique_ptr<Drawing> drawing_;
        std::unique_ptr<gui::Tokens> look_;
        std::array<Shown, max_depth> screens_{};
        std::array<Change, 4> pending_{};
        std::array<const detail::ScreenEntry *, max_added> added_{};
        std::array<Custom, max_added> customs_{};
        std::array<Pane, max_panes> panes_{};
        /// What each screen on the stack keeps, at its depth.
        std::array<Kept, max_depth> kept_{};
        app::SafeArea safe_area_{};
        int pixel_width_ = 0;
        int pixel_height_ = 0;
        float logical_width_ = 0.0F;
        float logical_height_ = 0.0F;
        std::uint8_t depth_ = 0;
        std::uint8_t pending_count_ = 0;
        std::uint8_t added_count_ = 0;
        std::uint8_t custom_count_ = 0;
        std::uint8_t pane_count_ = 0;
        /// missing_names(): asked for, never registered.
        std::uint8_t missing_ = 0;
        /// The screen's density, dots an inch (`set_density`); 0: not told.
        std::uint16_t density_ = 0;
        bool dispatching_ = false;
        bool applying_ = false;
        bool bindings_full_ = false;
        bool failed_ = false;
        bool broken_ : 1 = false;
        bool leave_ : 1 = false;
        bool background_ : 1 = false;
        /// Back, as it went down, closed a popup: as it comes up it does nothing.
        bool back_closed_ : 1 = false;
        bool keep_screens_ : 1 = true;
        bool hide_bars_ : 1 = true;
        /// The size or the safe area changed: laid out once, at the next event or frame.
        bool layout_due_ : 1 = false;
        /// `set_reduce_motion`, for the next window too (in the flags' spare bit).
        bool reduce_motion_ : 1 = false;
        /// The zoom in steps (`zoom_step` percent); 0 until the kept one is read.
        std::uint8_t zoom_steps_ : 7 = 0;
        /// `pinch_zoom( false )`.
        std::uint8_t no_pinch_ : 1 = 0;
        /// `set_zoom_range`, in steps: what a pinch and `set_zoom` keep to.
        std::uint8_t least_steps_ : 6 = least_zoom / zoom_step;
        std::uint8_t most_steps_ : 6 = most_zoom / zoom_step;
};

// 16 screens and 4 waiting changes, as pointers; 64 added screens and 64
// custom types, as a pointer and a name each (16 was too few: the sqgame
// player registers more, and Settings went missing); 4 pane slots of 192 bytes; 16
// screens' and 4 panes' kept scrolls and edits (148 bytes each); the files
// and the surface hook (12.3d, 24); the clipboard (12.4, 8); the zoom and
// whether a pinch makes it, in the last byte of padding (12.6b); where icons
// come from and its context (16); the system gestures and the drawer tags
// kept clear of them (1.21.0, 48: a pointer, four 8-byte rects, a count); the
// two-finger tap's hook and its context (1.33.0, 16); the look set, kept for
// the next window (1.59.0, 8: made only when one is set); reduce motion in
// the flags' spare bit; who is told a later window's files (Dec 2026, 64: four
// hooks and their contexts); the names screens took (1.85.0, 8). The bindings, and
// the fingers a pinch follows, are the window's, in its Drawing (with what
// the screen shown takes Back for, plugin Sprint 6b).
static_assert( sizeof( Stage ) == 5800 );

} // namespace sq
