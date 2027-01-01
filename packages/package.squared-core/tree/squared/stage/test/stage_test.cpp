// The App and its Stage (7.1), on the host: the null graphics backend, the
// default skin from test/assets, layouts written in C++, and a model. A
// window comes and squared_main runs once; taps navigate and reach the model;
// frames allocate nothing; back at the root and a quit tap leave; quitting
// stops the model after it saves, and the next start begins afresh; an
// activity made again reattaches to the running model. C++ screens (7.2), and
// panes over a screen (7.3). The skin is the compiled-in default (7.4): the
// app's bundled files are a directory that does not exist, and the embedded
// bytes are checked against the skin's files. What screens keep (7.6): a
// rotation laid out once with nothing built again; scrolls and an unfinished
// edit kept beneath the top and through a lost context; the stack written
// in the background, shown again after the process ends, forgotten by a
// quit; the model's own save given back; the Console's `screens` lines; a
// new activity that forgets the old one's keyboard; the clipboard (12.4); and
// running in the background (12.6).

#include <stdio.h>

import sq.function;
import sq.stage;
import sq.app;
import sq.assets;
import sq.dev;
import sq.files;
import sq.graphics;
import sq.gui;
import sq.memory;
import sq.messaging;

import std;

/// What lets a test point the Stage at another skin.

struct sq::detail::StageProbe final
{
        static void read_skin_from( sq::Stage &stage, sq::files::FileSystem *files ) noexcept
        {
            stage.skin_files_ = files;
        }

        /// The Stage's widgets: internal since 7.7, a test's to look at.
        [[nodiscard]] static sq::gui::Ui *ui( sq::Stage &stage ) noexcept { return stage.ui(); }

        /// The screen added by `name`, or null.
        [[nodiscard]] static const sq::detail::ScreenEntry *added( const sq::Stage &stage,
                                                                   std::string_view name ) noexcept
        {
            return stage.added( name );
        }

        /// A size or safe area changed, and the layout waits for the next event or frame.
        [[nodiscard]] static bool layout_due( const sq::Stage &stage ) noexcept
        {
            return stage.layout_due_;
        }

        /// The zoom read again at the next window, as in a new process.
        static void forget_zoom( sq::Stage &stage ) noexcept { stage.zoom_steps_ = 0; }

        /// The pixels to a unit the font was last baked at (0: never).
        [[nodiscard]] static float baked_at( const sq::Stage &stage ) noexcept
        {
            return stage.font_baked_at();
        }
};

namespace
{

/// The top screen's widgets, its panes' among them: through the probe.
[[nodiscard]] sq::gui::Ui *widgets_of( sq::App &app ) noexcept
{
    return sq::detail::StageProbe::ui( app.stage );
}

// A test fails loudly, with its line, in any build.
#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "stage_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );             \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using sq::messaging::Key;
using sq::messaging::Received;
using sq::messaging::Telegraph;

constexpr Key<bool, sq::messaging::state | sq::messaging::set> sound{ "settings.sound" };
constexpr Key<double, sq::messaging::state | sq::messaging::set> volume{ "settings.volume" };
constexpr Key<std::string_view, sq::messaging::state | sq::messaging::set> player{ "player.name" };
constexpr Key<std::int64_t, sq::messaging::state> ticks{ "counter.ticks" };
constexpr Key<std::int64_t, sq::messaging::state | sq::messaging::set> level{ "settings.level" };
// The same address as a double: a model whose key and the layout disagree.
constexpr Key<double, sq::messaging::state> level_as_number{ "settings.level" };

// A list of books: its rows, and each book's values by its uid.
using sq::messaging::with_uid;
constexpr Key<std::int64_t, sq::messaging::state, with_uid> books{ "books" };
constexpr Key<std::int64_t, sq::messaging::state> books_count{ "books.count" };
constexpr Key<std::string_view, sq::messaging::state, with_uid> book_title{ "book.title" };
constexpr Key<std::int64_t, sq::messaging::state, with_uid> book_taps{ "book.taps" };
constexpr Key<bool, sq::messaging::state | sq::messaging::set, with_uid> book_kept{ "book.kept" };
constexpr Key<void, sq::messaging::do_, with_uid> book_tap{ "book.tap" };
constexpr Key<void, sq::messaging::do_> books_reverse{ "books.reverse" };
constexpr Key<void, sq::messaging::do_> books_cut{ "books.cut" };
// What fills the cache, so what it does not keep goes.
constexpr Key<void, sq::messaging::do_> flood{ "test.flood" };
constexpr Key<std::int64_t, sq::messaging::state, with_uid> junk{ "test.junk" };
constexpr std::uint32_t book_count = 1000;

// --- the layouts, written in C++ as a screen's build() will --------------

struct Written final
{
        std::array<sq::gui::LayoutNode, 16> nodes{};
        std::array<char, 512> text{};
        std::array<float, 4> numbers{};
        sq::gui::Layout layout;
};

Written landing;
Written settings;
Written broken;
// Panes: one modal at the bottom, one on the right.
Written discard;
Written side;

/// Every layout, sorted by name, as sqgen gives them.
std::array<const sq::gui::Layout *, 4> sorted = {};

// --- C++ screens -------------------------------------------------------------

/// A custom node, with one registered maker and one not.
struct Gauges final
{
        static constexpr std::string_view name = "gauges";
        static void build( sq::gui::LayoutWriter &root )
        {
            root.add_custom( "gauge" );
            root.row();
            root.add_custom( "dial" );
            root.row();
            root.add_custom( "opener" );
            root.row();
            root.add<sq::gui::Button>( "Back" ).tap( sq::gui::Navigate::back );
        }
};

struct About final
{
        static constexpr std::string_view name = "about";
        static void build( sq::gui::LayoutWriter &root )
        {
            root.add<sq::gui::Label>( "About" );
            root.row();
            root.add<sq::gui::Button>( "Back" ).tap( sq::gui::Navigate::back );
            root.row();
            root.add<sq::gui::Button>( "Gauges" ).tap<Gauges>( sq::gui::Navigate::push );
        }
};

/// More than the scratch holds.
struct Big final
{
        static constexpr std::string_view name = "big";
        static void build( sq::gui::LayoutWriter &root )
        {
            for( int i = 0; i < 300; ++i ) {
                root.add<sq::gui::Label>( "line" );
                root.row();
            }
        }
};

/// Not a name; and the name of a layout file.
struct BadName final
{
        static constexpr std::string_view name = "Bad name";
        static void build( sq::gui::LayoutWriter & /*root*/ ) {}
};

struct Clash final
{
        static constexpr std::string_view name = "landing";
        static void build( sq::gui::LayoutWriter & /*root*/ ) {}
};

/// A pane with one bound label: its binding goes when it closes.
struct Meter final
{
        static constexpr std::string_view name = "meter";
        static constexpr sq::gui::PanePlace place = sq::gui::PanePlace::right;
        static void build( sq::gui::LayoutWriter &root )
        {
            root.add<sq::gui::Label>( "-" ).bind( volume );
            root.row();
            root.add<sq::gui::Button>( "Shut" ).tap( sq::gui::Navigate::close );
        }
};

/// Every kind of bound widget: what the model says, shown; what the user edits, sent.
struct Bound final
{
        static constexpr std::string_view name = "bound";
        static void build( sq::gui::LayoutWriter &root )
        {
            root.add<sq::gui::Label>( "no ticks yet" ).bind( ticks );
            root.row();
            root.add<sq::gui::CheckBox>( "Sound" ).bind( sound );
            root.row();
            root.add<sq::gui::Slider>().range( 0.0F, 10.0F ).fill_x().bind( volume );
            root.row();
            root.add<sq::gui::Label>( "-" ).bind( volume );
            root.row();
            root.add<sq::gui::ProgressBar>().range( 0.0F, 10.0F ).bind( volume );
            root.row();
            root.add<sq::gui::TextField>( "" ).fill_x().bind( player );
            root.row();
            root.add<sq::gui::Slider>().range( 0.0F, 10.0F ).fill_x().bind( level );
            root.row();
            root.add<sq::gui::Button>( "Meter" ).tap<Meter>( sq::gui::Navigate::open );
        }
};

/// Two choices: one bound to an integer (the item's index), one to text (the item).
struct Chosen final
{
        static constexpr std::string_view name = "chosen";
        static void build( sq::gui::LayoutWriter &root )
        {
            root.add<sq::gui::Choice>( "zero\none\ntwo\nthree\nfour" ).bind( level );
            root.row();
            root.add<sq::gui::Choice>( "ann\nbob\nzed" ).bind( player );
        }
};

/// Two number fields: one bound to an integer, one to a number.
struct Numbered final
{
        static constexpr std::string_view name = "numbered";
        static void build( sq::gui::LayoutWriter &root )
        {
            root.add<sq::gui::NumberField>().range( 0.0F, 10.0F ).step( 1.0F ).bind( level );
            root.row();
            root.add<sq::gui::NumberField>().range( 0.0F, 10.0F ).bind( volume );
        }
};

/// A list of 1,000 books: each row its title, its taps, whether it is kept,
/// and a tap. Nothing else on it is bound, so nothing but the list itself
/// lays it out again when its count comes.
struct Shelf final
{
        static constexpr std::string_view name = "shelf";
        static void build( sq::gui::LayoutWriter &root )
        {
            // The row as wide as the list, its title taking what is left, as
            // in hello's numbers.json: a row laid out at another width shows.
            sq::gui::NodeWriter row = root.add_list( books ).grow().add<sq::gui::Table>();
            row.grow_x().fill_x();
            row.add<sq::gui::Label>( "?" ).bind( book_title ).grow_x();
            row.add<sq::gui::Label>( "0" ).bind( book_taps );
            row.add<sq::gui::CheckBox>( "kept" ).bind( book_kept );
            row.add<sq::gui::Button>( "Tap" ).tap( book_tap );
            root.row();
            root.add<sq::gui::Button>( "Back" ).tap( sq::gui::Navigate::back );
        }
};

/// The same list again, in a pane: the model keeps one view of a list.
struct ShelfPane final
{
        static constexpr std::string_view name = "shelf_pane";
        static void build( sq::gui::LayoutWriter &root )
        {
            root.add_list( books ).add<sq::gui::Label>().bind( book_title );
            root.row();
            root.add<sq::gui::Button>( "Shut" ).tap( sq::gui::Navigate::close );
        }
};

/// More bound widgets than a window holds.
struct Crowded final
{
        static constexpr std::string_view name = "crowded";
        static void build( sq::gui::LayoutWriter &root )
        {
            for( std::size_t i = 0; i < sq::Stage::max_bindings + 2; ++i ) {
                root.add<sq::gui::Label>().bind( ticks );
                root.row();
            }
        }
};

/// A C++ pane: on the left, not modal, as wide as what it holds (fit).
struct Ask final
{
        static constexpr std::string_view name = "ask";
        static constexpr sq::gui::PanePlace place = sq::gui::PanePlace::left;
        static constexpr bool fit = true;
        static void build( sq::gui::LayoutWriter &root )
        {
            root.add<sq::gui::Label>( "Ask" );
            root.row();
            root.add<sq::gui::Button>( "Done" ).tap( sq::gui::Navigate::close );
        }
};

/// What a screen keeps: a text field's unfinished edit, a scroll pane's place.
struct Notes final
{
        static constexpr std::string_view name = "notes";
        static void build( sq::gui::LayoutWriter &root )
        {
            root.add<sq::gui::TextField>( "" ).fill_x().bind( player );
            root.row();
            sq::gui::NodeWriter pane = root.add<sq::gui::ScrollPane>().grow();
            sq::gui::NodeWriter lines = pane.add<sq::gui::Table>();
            for( int i = 0; i < 150; ++i ) {
                lines.add<sq::gui::Label>( "a line of notes" );
                lines.row();
            }
            root.row();
            root.add<sq::gui::TextField>( "" ).fill_x();
            root.row();
            root.add<sq::gui::Button>( "Back" ).tap( sq::gui::Navigate::back );
        }
};

/// A pane that keeps an edit of its own.
struct Draft final
{
        static constexpr std::string_view name = "draft";
        static constexpr sq::gui::PanePlace place = sq::gui::PanePlace::bottom;
        static void build( sq::gui::LayoutWriter &root )
        {
            root.add<sq::gui::TextField>( "" ).fill_x();
            root.row();
            root.add<sq::gui::Button>( "Drop" ).tap( sq::gui::Navigate::close );
        }
};

static_assert( sq::detail::screen_entry<Ask>.pane.place == sq::gui::PanePlace::left );
static_assert( sq::detail::screen_entry<About>.pane == sq::gui::PaneShape{} );
static_assert( sq::detail::screen_entry<About>.title.empty() );

/// A C++ pane with a title bar and a close button.
struct Titled final
{
        static constexpr std::string_view name = "titled";
        static constexpr std::string_view title = "Animation";
        static constexpr bool close = true;
        static void build( sq::gui::LayoutWriter &root ) { root.add<sq::gui::Label>( "Frames" ); }
};

static_assert( sq::detail::screen_entry<Titled>.pane.close );
static_assert( sq::detail::screen_entry<Titled>.title == "Animation" );

static_assert( sq::ScreenType<About> );
static_assert( !sq::ScreenType<Written> );

/// A screen with a drawer over its content: its tag kept clear of the system's gestures.
struct Tagged final
{
        static constexpr std::string_view name = "tagged";
        static void build( sq::gui::LayoutWriter &root ) { root.add_custom( "tagged" ).grow(); }
};

std::unique_ptr<sq::gui::Widget> make_tagged( sq::Stage & /*stage*/ )
{
    auto stack = std::make_unique<sq::gui::Stack>();
    stack->add( std::make_unique<sq::gui::Label>( "the work" ) );
    stack->add( std::make_unique<sq::gui::Drawer>( sq::gui::Drawer::Edge::left ) );
    return stack;
}

/// The platform's system gestures, as a test sees them: what it was told.
struct Gestures final : sq::app::SystemGestureService
{
        std::vector<sq::app::PixelRect> rects;
        int told = 0;
        void exclude_gestures( std::span<const sq::app::PixelRect> given ) noexcept override
        {
            rects.assign( given.begin(), given.end() );
            ++told;
        }
};

std::unique_ptr<sq::gui::Widget> make_gauge( sq::Stage & /*stage*/ )
{
    return std::make_unique<sq::gui::Label>( "made gauge" );
}

/// The Stage an Opener opens panes on, and what it saw while its event was delivered.
sq::Stage *opening = nullptr;
bool opener_opened = false;
std::size_t opener_saw = 0;

/// A custom widget that opens two panes from inside its event: they wait.
class Opener final : public sq::gui::Widget
{
    public:
        [[nodiscard]] sq::gui::Size preferred_size( sq::gui::Painter & /*painter*/,
                                                    const sq::gui::Skin & /*skin*/ ) const override
        {
            return { 100.0F, 60.0F };
        }

        bool pointer_event( const sq::gui::PointerEvent &event ) override
        {
            if( event.action == sq::gui::PointerAction::up && opening != nullptr ) {
                opener_opened = opening->open( side.layout ) && opening->open( side.layout );
                opener_saw = opening->panes();
            }
            return true;
        }
};

/// A custom widget that takes a pinch (a terminal's font, 12.6b): what it was told.
struct Pinches final
{
        int begins = 0;
        int changes = 0;
        int ends = 0;
        float scale = 0.0F;
        float x = 0.0F;
        int pressed = 0;
        int cancelled = 0;
        int others = 0; ///< moves and ups
        bool take = true;
        bool keep = false; ///< its left half keeps a second finger from pinching
} pinches;

class Pincher final : public sq::gui::Widget
{
    public:
        [[nodiscard]] sq::gui::Size preferred_size( sq::gui::Painter & /*painter*/,
                                                    const sq::gui::Skin & /*skin*/ ) const override
        {
            return { 400.0F, 400.0F };
        }

        bool pointer_event( const sq::gui::PointerEvent &event ) override
        {
            if( event.action == sq::gui::PointerAction::down ) {
                ++pinches.pressed;
            } else if( event.action == sq::gui::PointerAction::cancel ) {
                ++pinches.cancelled;
            } else {
                ++pinches.others;
            }
            return true;
        }

        [[nodiscard]] bool keeps_fingers( float local_x, float /*local_y*/ ) const override
        {
            return pinches.keep && local_x < 200.0F;
        }

        bool pinch( const sq::gui::PinchEvent &event ) override
        {
            pinches.scale = event.scale;
            pinches.x = event.x;
            if( event.phase == sq::gui::PinchPhase::begin ) {
                ++pinches.begins;
                return pinches.take;
            }
            ++( event.phase == sq::gui::PinchPhase::change ? pinches.changes : pinches.ends );
            return true;
        }
};

std::unique_ptr<sq::gui::Widget> make_pincher( sq::Stage & /*stage*/ )
{
    return std::make_unique<Pincher>();
}

struct Pinchy final
{
        static constexpr std::string_view name = "pinchy";
        static void build( sq::gui::LayoutWriter &root )
        {
            root.add_custom( "pincher" );
            root.row();
            root.add<sq::gui::Button>( "Back" ).tap( sq::gui::Navigate::back );
        }
};

/// The Stage it was made on: the one it opens panes on (the maker is given it).
sq::Stage *made_on = nullptr;

/// How often the surface hook ran, and with what context.
int surfaces = 0;
void *surface_context = nullptr;

void count_surface( void *context, sq::graphics::Context & /*graphics*/ ) noexcept
{
    ++surfaces;
    surface_context = context;
}

/// How often the after-frame hook ran, and with what context.
int frames = 0;
void *frame_context = nullptr;

void count_frame( void *context ) noexcept
{
    ++frames;
    frame_context = context;
}

std::unique_ptr<sq::gui::Widget> make_opener( sq::Stage &stage )
{
    made_on = &stage;
    return std::make_unique<Opener>();
}

/// A widget that, told to, navigates from its act() (a play view following
/// its model to another screen): the screen it is on must still be there
/// while the call runs. What it saw.
bool leave_in_act = false;
std::string seen_in_act;
int acts_after_leaving = 0;

class Leaver final : public sq::gui::Widget
{
    public:
        [[nodiscard]] sq::gui::Size preferred_size( sq::gui::Painter & /*painter*/,
                                                    const sq::gui::Skin & /*skin*/ ) const override
        {
            return { 100.0F, 60.0F };
        }

        void act( double delta_seconds ) override
        {
            sq::gui::Widget::act( delta_seconds );
            if( !leave_in_act || made_on == nullptr ) {
                return;
            }
            leave_in_act = false;
            static_cast<void>( made_on->push<About>() );
            seen_in_act = made_on->top_name();
            acts_ = acts_ + 1; // this widget, still alive
            acts_after_leaving = acts_;
        }

    private:
        int acts_ = 0;
};

std::unique_ptr<sq::gui::Widget> make_leaver( sq::Stage &stage )
{
    made_on = &stage;
    return std::make_unique<Leaver>();
}

struct Leaving final
{
        static constexpr std::string_view name = "leaving";
        static void build( sq::gui::LayoutWriter &root ) { root.add_custom( "leaver" ); }
};

void write_layouts()
{
    sq::gui::LayoutWriter one( landing.nodes, landing.text, landing.numbers, "landing" );
    one.add<sq::gui::Label>( "Hello" );
    one.row();
    one.add<sq::gui::Button>( "Settings" ).tap( "push settings" );
    one.row();
    one.add<sq::gui::Button>( "Quiet" ).tap( sound, false );
    one.row();
    one.add<sq::gui::Button>( "Quit" ).tap( sq::gui::Navigate::quit );
    one.row();
    one.add<sq::gui::Button>( "Nowhere" ).tap( "push nowhere" );
    one.row();
    one.add<sq::gui::Button>( "Pane" ).tap( "open discard" );
    one.row();
    one.add<sq::gui::Button>( "About" ).tap<About>( sq::gui::Navigate::push );
    one.row();
    one.add<sq::gui::Button>( "Hidden" ).tap( "push hidden" );
    CHECK( one.complete() );
    landing.layout = one.layout();

    sq::gui::LayoutWriter two( settings.nodes, settings.text, settings.numbers, "settings" );
    two.add<sq::gui::Button>( "Back" ).tap( sq::gui::Navigate::back );
    two.row();
    two.add<sq::gui::Button>( "Again" ).tap( "replace landing" );
    CHECK( two.complete() );
    settings.layout = two.layout();

    using sq::gui::LayoutKind;
    sq::gui::LayoutWriter three( discard.nodes, discard.text, discard.numbers, "discard",
                                 LayoutKind::pane );
    three.set_pane( { sq::gui::PanePlace::bottom, true } );
    three.add<sq::gui::Label>( "Discard?" );
    three.row();
    three.add<sq::gui::Button>( "No" ).tap( sq::gui::Navigate::close );
    three.row();
    three.add<sq::gui::Button>( "Side" ).tap( "open side" );
    three.row();
    three.add<sq::gui::Button>( "Away" ).tap( "push settings" );
    three.row();
    three.add<sq::gui::Button>( "Ask" ).tap<Ask>( sq::gui::Navigate::open );
    CHECK( three.complete() );
    discard.layout = three.layout();

    sq::gui::LayoutWriter four( side.nodes, side.text, side.numbers, "side", LayoutKind::pane );
    four.set_pane( { sq::gui::PanePlace::right, false } );
    four.add<sq::gui::Button>( "Shut" ).tap( sq::gui::Navigate::close );
    CHECK( four.complete() );
    side.layout = four.layout();

    sorted[0] = &discard.layout;
    sorted[1] = &landing.layout;
    sorted[2] = &settings.layout;
    sorted[3] = &side.layout;
}

/// names.json's screens, as sqgen writes them: one the app never adds.
constexpr std::array<std::string_view, 3> screen_names = { "about", "gauges", "missing" };

} // namespace

// What sqgen writes for an app with layout files: this one takes the place of
// the framework's empty default.
namespace layouts
{

std::span<const sq::gui::Layout *const> all() noexcept
{
    return sorted;
}

std::span<const std::string_view> screens() noexcept
{
    return screen_names;
}

} // namespace layouts

namespace
{

// --- the model ------------------------------------------------------------

struct Counts final
{
        std::atomic<int> made{ 0 };
        std::atomic<int> received{ 0 };
        std::atomic<int> saves{ 0 };
        std::atomic<int> foregrounds{ 0 };
        std::atomic<int> low_memory{ 0 };
        std::atomic<int> saved{ 0 };
};

Counts counts;

/// The model's books: the uid at each row, and each book's values by uid (1 to 1,000).
struct Books final
{
        std::vector<std::uint32_t> order;
        std::vector<std::int64_t> taps;
        std::vector<std::uint8_t> kept;

        Books()
            : order( book_count )
            , taps( book_count + 1 )
            , kept( book_count + 1 )
        {
            for( std::uint32_t row = 0; row < book_count; ++row ) {
                order[row] = row + 1;
            }
        }

        [[nodiscard]] std::uint32_t count() const noexcept
        {
            return static_cast<std::uint32_t>( order.size() );
        }
        [[nodiscard]] std::uint32_t uid_at( std::uint32_t row ) const noexcept
        {
            return order[row];
        }

        void publish( Telegraph &telegraph, std::uint32_t uid ) noexcept
        {
            // Its title, "book 17", made with no allocation.
            std::array<char, 16> title{};
            const int written = std::snprintf( title.data(), title.size(), "book %u", uid );
            const std::string_view text( title.data(), static_cast<std::size_t>( written ) );
            static_cast<void>( telegraph.state( book_title, uid, text ) );
            static_cast<void>( telegraph.state( book_taps, uid, taps[uid] ) );
            static_cast<void>( telegraph.state( book_kept, uid, kept[uid] != 0 ) );
        }
};

struct Prefs final
{
        explicit Prefs( Counts *counted ) noexcept
            : counts_( counted )
        {
            ++counts_->made;
        }

        void start( Telegraph &telegraph ) noexcept
        {
            CHECK( telegraph.list( books, books_ ) );
            static_cast<void>( telegraph.state( sound, sound_on_ ) );
            static_cast<void>( telegraph.state( volume, volume_ ) );
            static_cast<void>( telegraph.state( player, std::string_view( name_ ) ) );
            static_cast<void>( telegraph.state( ticks, received_ ) );
            static_cast<void>( telegraph.state( level, level_ ) );
        }

        // Each set is taken and stated back; each telegram counts a tick.
        void receive( Telegraph &telegraph, const Received &received ) noexcept
        {
            ++counts_->received;
            const sq::messaging::Name to = received.telegram.address().name;
            if( to == sound.name() ) {
                sound_on_ = received.telegram.as_boolean();
                static_cast<void>( telegraph.state( sound, sound_on_ ) );
            } else if( to == volume.name() ) {
                volume_ = received.telegram.as_number();
                static_cast<void>( telegraph.state( volume, volume_ ) );
            } else if( to == player.name() ) {
                // A received text is its bytes, all of them.
                const auto *text = reinterpret_cast<const char *>( received.data.data() );
                name_.assign( text, received.data.size() );
                static_cast<void>( telegraph.state( player, std::string_view( name_ ) ) );
            } else if( to == book_tap.name() ) {
                const std::uint32_t uid = received.telegram.address().uid;
                static_cast<void>( telegraph.state( book_taps, uid, ++books_.taps[uid] ) );
            } else if( to == book_kept.name() ) {
                const std::uint32_t uid = received.telegram.address().uid;
                books_.kept[uid] = received.telegram.as_boolean() ? 1 : 0;
                static_cast<void>( telegraph.state( book_kept, uid, books_.kept[uid] != 0 ) );
            } else if( to == books_reverse.name() ) {
                std::reverse( books_.order.begin(), books_.order.end() );
                telegraph.changed( books );
            } else if( to == books_cut.name() ) {
                books_.order.resize( 3 );
                telegraph.changed( books );
            } else if( to == flood.name() ) {
                for( std::uint32_t uid = 1; uid <= 600; ++uid ) {
                    static_cast<void>( telegraph.state( junk, uid, std::int64_t{ uid } ) );
                }
            } else if( to == level.name() ) {
                level_ = received.telegram.as_integer();
                if( level_ == 0 ) {
                    static_cast<void>( telegraph.state( level_as_number, 9.5 ) ); // the wrong type
                } else {
                    static_cast<void>( telegraph.state( level, level_ ) );
                }
            }
            static_cast<void>( telegraph.state( ticks, ++received_ ) );
        }

        void background( Telegraph & /*telegraph*/ ) noexcept { ++counts_->saves; }

        void foreground( Telegraph & /*telegraph*/, std::uint64_t /*elapsed*/ ) noexcept
        {
            ++counts_->foregrounds;
        }

        void low_memory( Telegraph & /*telegraph*/ ) noexcept { ++counts_->low_memory; }

        // What it keeps: given back as sets before start, the next time.
        void save( sq::Save &save ) noexcept
        {
            save.state( sound, sound_on_ );
            save.state( volume, volume_ );
            save.state( player, std::string_view( name_ ) );
            save.state( level, level_ );
            save.state( book_kept, 7, books_.kept[7] != 0 );
            ++counts_->saved;
        }

    private:
        Counts *counts_;
        Books books_;
        std::string name_ = "ann";
        double volume_ = 5.0;
        std::int64_t received_ = 0;
        std::int64_t level_ = 3;
        bool sound_on_ = true;
};

// --- two models of one app, launched apart -------------------------------

inline constexpr sq::messaging::Key<std::int64_t, sq::messaging::state | sq::messaging::set> tally{
    "tally.count"
};
inline constexpr sq::messaging::Key<std::string_view, sq::messaging::state | sq::messaging::set>
    scribed{ "scribe.text" };

// Counts, on its own thread, and keeps the count.
struct Tally final
{
        static constexpr auto takes = sq::messaging::names_of( tally );

        void start( sq::messaging::Telegraph &t ) noexcept
        {
            static_cast<void>( t.state( tally, count_ ) );
        }
        void receive( sq::messaging::Telegraph &t, const sq::messaging::Received &r ) noexcept
        {
            count_ += r.telegram.as_integer();
            static_cast<void>( t.state( tally, count_ ) );
        }
        void save( sq::Save &save ) noexcept { save.state( tally, count_ ); }

    private:
        std::int64_t count_ = 0;
};

// Hears the count, on the UI's thread, and keeps what it wrote.
struct Scribe final
{
        static constexpr auto takes = sq::messaging::names_of( scribed );
        static constexpr auto hears = sq::messaging::names_of( tally );

        void start( sq::messaging::Telegraph &t ) noexcept
        {
            static_cast<void>( t.state( scribed, std::string_view( text_ ) ) );
        }
        void receive( sq::messaging::Telegraph &t, const sq::messaging::Received &r ) noexcept
        {
            text_ = r.telegram.verb() == sq::messaging::Verb::set
                        ? std::string( r.as_text() )
                        : "counted " + std::to_string( r.telegram.as_integer() );
            static_cast<void>( t.state( scribed, std::string_view( text_ ) ) );
        }
        void save( sq::Save &save ) noexcept { save.state( scribed, std::string_view( text_ ) ); }

    private:
        std::string text_;
};

// Ends with the app, whatever the others do.
inline constexpr sq::messaging::Key<std::int64_t, sq::messaging::state | sq::messaging::set> ends{
    "ends.count"
};
struct Ends final
{
        static constexpr auto takes = sq::messaging::names_of( ends );
        static constexpr sq::messaging::HarnessSettings harness{ .ends_with_app = true };
        Ends() { ++made; }
        ~Ends() { ++gone; }
        void receive( sq::messaging::Telegraph &t, const sq::messaging::Received &r ) noexcept
        {
            static_cast<void>( t.state( ends, r.telegram.as_integer() ) );
        }
        static inline std::atomic<int> made{ 0 };
        static inline std::atomic<int> gone{ 0 };
};

// --- squared_main, and how the test tells it what to do -------------------

enum class Start : std::uint8_t {
    inline_model,
    threaded_model,
    no_model,
    two_models,
    one_composite,
    goes_on,
    broken_layout,
};

Start start = Start::inline_model;
int mains = 0;
/// What squared_main tells the Stage: keep the screens in the background.
bool keep_screens = true;

} // namespace

void squared_main( sq::App &app )
{
    ++mains;
    switch( start ) {
        case Start::inline_model:
            CHECK( app.run<Prefs>( sq::messaging::on_ui_thread, &counts ) );
            CHECK( !app.run<Prefs>( sq::messaging::on_ui_thread, &counts ) ); // one to an app
            break;
        case Start::threaded_model:
            CHECK( app.run<Prefs>( &counts ) );
            break;
        case Start::two_models:
            CHECK( app.launch<Tally>() );
            CHECK( app.launch<Scribe>( sq::messaging::on_ui_thread ) );
            CHECK( app.models() == 2 );
            CHECK( !app.launch<Tally>() ); // another takes its names
            CHECK( !app.run<Prefs>( &counts ) );
            break;
        case Start::one_composite:
            CHECK( ( app.launch<sq::messaging::Composite<Scribe, Tally>>() ) );
            break;
        case Start::goes_on:
            CHECK( app.launch<Tally>() );
            CHECK( app.launch<Ends>() );
            break;
        case Start::no_model:
        case Start::broken_layout:
            break;
    }
    if( start == Start::broken_layout ) {
        app.stage.push( broken.layout );
        return;
    }
    CHECK( app.stage.add<About>() );
    CHECK( app.stage.add<About>() ); // again: the same screen
    CHECK( app.stage.add<Gauges>() );
    CHECK( app.stage.add<Ask>() );
    CHECK( app.stage.add<Titled>() );
    CHECK( app.stage.add<Meter>() );
    CHECK( app.stage.add<ShelfPane>() );
    CHECK( app.stage.add<Shelf>() );
    CHECK( app.stage.add<Notes>() );
    CHECK( app.stage.add<Draft>() );
    app.stage.keep_screens( keep_screens );
    CHECK( !app.stage.add<BadName>() );
    CHECK( !app.stage.add<Clash>() );
    CHECK( app.stage.custom( "gauge", make_gauge ) );
    CHECK( app.stage.custom( "tagged", make_tagged ) );
    CHECK( app.stage.add<Tagged>() );
    CHECK( app.stage.custom( "opener", make_opener ) );
    CHECK( app.stage.custom( "pincher", make_pincher ) );
    CHECK( app.stage.add<Leaving>() );
    CHECK( app.stage.custom( "leaver", make_leaver ) );
    app.stage.on_surface( sq::bind_front<&count_surface>( &surfaces ) );
    app.stage.after_next_frame( sq::bind_front<&count_frame>( &frames ) );
    app.stage.push( landing.layout );
}

namespace
{

// --- the platform, as the template's is ----------------------------------

std::vector<std::string> reports;

void collect( void * /*context*/, std::string_view line ) noexcept
{
    reports.emplace_back( line );
}

[[nodiscard]] bool reported( std::string_view part )
{
    for( const std::string &line : reports ) {
        if( line.find( part ) != std::string::npos ) {
            return true;
        }
    }
    return false;
}

constexpr int pixel_width = 1080;
constexpr int pixel_height = 2340;
// The Stage's logical size for it: the short side is 720.
constexpr float logical_width = 720.0F;
constexpr float logical_height = 1560.0F;

/// The app's bundled files at `assets`; its private files at `local`, or none.
sq::files::PosixFileSystemRoots roots_at( const std::string &assets, const std::string &local )
{
    sq::files::PosixFileSystemRoots roots;
    roots.internal_root = assets;
    roots.local_root = local;
    return roots;
}

struct Platform final
{
        explicit Platform( const std::string &assets, const std::string &local = {} )
            : files( roots_at( assets, local ) )
            , cache( files )
            , runtime{ graphics, files, cache }
        {
            sq::graphics::ContextConfig config;
            config.logical_width = pixel_width;
            config.logical_height = pixel_height;
            CHECK( graphics.create( config ) );
        }

        sq::graphics::Context graphics;
        sq::files::PosixFileSystem files;
        sq::assets::AssetManager cache;
        sq::app::Runtime runtime;

        /// What the template does when a window comes: what Android kept
        /// for the activity (nothing: a new launch), create, the surface, the size.
        void open( sq::App &app, std::span<const std::byte> saved = {} )
        {
            app.set_report( { .write = collect, .context = nullptr } );
            app.set_saved_state( saved );
            CHECK( app.create( runtime ) );
            app.surface_created( graphics );
            app.resize( pixel_width, pixel_height );
        }

        void frame( sq::App &app )
        {
            app.update( std::chrono::milliseconds( 16 ) );
            app.render( graphics );
        }
};

/// What Android keeps for the activity, as its save instance state asks the App.
std::vector<std::byte> kept_for_android( sq::App &app )
{
    std::vector<std::byte> out( sq::App::saved_state_bytes );
    out.resize( app.save_state( out ) );
    return out;
}

/// `text` as bytes Android kept.
std::vector<std::byte> bytes_of( std::string_view text )
{
    const auto *first = reinterpret_cast<const std::byte *>( text.data() );
    return { first, first + text.size() };
}

/// Bytes Android kept, as text.
std::string text_of( std::span<const std::byte> bytes )
{
    return { reinterpret_cast<const char *>( bytes.data() ), bytes.size() };
}

/// The button in `table` that says `text`; nullptr when there is none.
sq::gui::Button *button_in( sq::gui::Widget &table, std::string_view text )
{
    for( std::size_t i = 0; i < table.child_count(); ++i ) {
        // In the screens searched so, the buttons are the widgets that take
        // focus, text fields aside. Bound's slider takes it too: tap that by place.
        auto *widget = static_cast<sq::gui::Widget *>( table.child_at( i ) );
        const bool field = sq::gui::actor_cast<sq::gui::TextField>( widget ) != nullptr;
        if( field || !widget->focusable() ) {
            continue;
        }
        auto *found = static_cast<sq::gui::Button *>( widget );
        if( found->text() == text ) {
            return found;
        }
    }
    return nullptr;
}

/// The `index`th pane's window, the lowest first: after the screen's content.
sq::gui::PaneFrame &window( sq::App &app, std::size_t index )
{
    sq::gui::Group &root = *widgets_of( app )->content()->parent();
    CHECK( index + 1 < root.child_count() );
    return *sq::gui::actor_cast<sq::gui::PaneFrame>( root.child_at( index + 1 ) );
}

/// The button that says `text`, in a pane (the top one first) or the screen.
sq::gui::Button *button( sq::App &app, std::string_view text )
{
    sq::gui::Ui *ui = widgets_of( app );
    CHECK( ui != nullptr && ui->content() != nullptr );
    for( std::size_t i = ui->pane_count(); i > 0; --i ) {
        if( sq::gui::Button *found = button_in( window( app, i - 1 ).content_table(), text ) ) {
            return found;
        }
    }
    return button_in( *ui->content(), text );
}

/// Where `actor` is on the stage, in logical units.
void stage_position( const sq::gui::Actor &actor, float &x, float &y )
{
    x = 0.0F;
    y = 0.0F;
    for( const sq::gui::Actor *at = &actor; at != nullptr; at = at->parent() ) {
        x += at->x();
        y += at->y();
    }
}

/// Tap the stage at `x`, `y` (logical units), as a finger would: in pixels.
void tap_point( sq::App &app, float x, float y )
{
    sq::app::Event event;
    event.x = x * static_cast<float>( pixel_width ) / logical_width;
    event.y = y * static_cast<float>( pixel_height ) / logical_height;
    event.type = sq::app::Event::Type::PointerDown;
    app.handle_event( event );
    // A finger is never still: it moves a little before it lifts.
    event.x += 1.0F;
    event.y += 1.0F;
    event.type = sq::app::Event::Type::PointerMove;
    app.handle_event( event );
    event.type = sq::app::Event::Type::PointerUp;
    app.handle_event( event );
}

/// Tap the middle of `pressed`, as a finger would: in pixels.
void tap_on( sq::App &app, const sq::gui::Actor &pressed )
{
    float x = 0.0F;
    float y = 0.0F;
    stage_position( pressed, x, y );
    x += pressed.width() * 0.5F;
    y += pressed.height() * 0.5F;
    tap_point( app, x, y );
}

/// Press or release on `pressed`, at `across` (0 to 1) of its width, as a finger would.
void touch( sq::App &app, const sq::gui::Actor &pressed, float across, sq::app::Event::Type type )
{
    float x = 0.0F;
    float y = 0.0F;
    stage_position( pressed, x, y );
    x += pressed.width() * across;
    y += pressed.height() * 0.5F;
    sq::app::Event event;
    event.x = x * static_cast<float>( pixel_width ) / logical_width;
    event.y = y * static_cast<float>( pixel_height ) / logical_height;
    event.type = type;
    app.handle_event( event );
}

/// Tap the button that says `text`.
void tap( sq::App &app, std::string_view text )
{
    sq::gui::Button *pressed = button( app, text );
    CHECK( pressed != nullptr );
    tap_on( app, *pressed );
}

void press_back( sq::App &app )
{
    sq::app::Event event;
    event.type = sq::app::Event::Type::BackRequested;
    app.handle_event( event );
}

/// The app's bundled files: none at all. The Stage's skin is compiled in.
std::string assets_directory()
{
    return "no-such-directory";
}

sq::App the_app;

// --- the tests ------------------------------------------------------------

void starts_and_navigates()
{
    start = Start::inline_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    CHECK( mains == 1 );
    CHECK( counts.made == 1 );
    // The skin's font baked from its default.ttf at the window's density
    // (1080 pixels to 720 units: 1.5), its size in units the bitmap font's
    // (17), with what the bitmap font has not: the ellipsis, the middle dot.
    {
        const sq::gui::FontResource *font =
            widgets_of( app )->skin().label_style( "default" ).font.get();
        CHECK( font != nullptr && font->resolved() );
        const sq::graphics::BitmapFont &bitmap = *font->bitmap_font();
        CHECK( bitmap.info().face == "baked" && bitmap.info().size == 26 );
        CHECK( font->scale() == 17.0F / 26.0F );
        CHECK( bitmap.glyph( U'\u2026' ) != nullptr && bitmap.glyph( U'\u00B7' ) != nullptr );
    }
    CHECK( reported( "a model runs already" ) );
    CHECK( !app.stage.failed() );
    CHECK( app.stage.depth() == 1 && app.stage.top() == &landing.layout );
    CHECK( widgets_of( app )->content()->child_count() == 8 );

    // The system bars are hidden unless the app says otherwise (7.8).
    CHECK( app.hides_bars() );
    app.stage.hide_bars( false );
    CHECK( !app.hides_bars() && !app.stage.hides_bars() );
    app.stage.hide_bars( true );

    // The model's first state arrives, and a tap's telegram reaches it.
    platform.frame( app );
    CHECK( app.telegraph().value( sound ) == true );
    tap( app, "Quiet" );
    platform.frame( app );
    platform.frame( app );
    CHECK( counts.received == 1 );
    CHECK( app.telegraph().value( sound ) == false );

    // Navigation waits for the tap's delivery, then builds the next screen.
    tap( app, "Settings" );
    CHECK( app.stage.depth() == 2 && app.stage.top() == &settings.layout );
    CHECK( button( app, "Back" ) != nullptr );
    tap( app, "Again" );
    CHECK( app.stage.depth() == 2 && app.stage.top() == &landing.layout );
    tap( app, "Settings" );
    CHECK( app.stage.depth() == 3 );
    tap( app, "Back" );
    CHECK( app.stage.depth() == 2 && app.stage.top() == &landing.layout );
    press_back( app );
    CHECK( app.stage.depth() == 1 );
    CHECK( !app.quit_requested() );

    // Taps that go nowhere say so, and change nothing.
    tap( app, "Nowhere" );
    CHECK( reported( "push nowhere: no layout or added screen is called that" ) );
    CHECK( app.stage.depth() == 1 );

    // The stack holds max_depth.
    for( std::size_t i = 1; i < sq::Stage::max_depth; ++i ) {
        CHECK( app.stage.push( settings.layout ) );
    }
    CHECK( !app.stage.push( settings.layout ) );
    CHECK( reported( "the stack holds 16 screens" ) );
    while( app.stage.back() ) {
    }
    CHECK( app.stage.depth() == 1 );

    // A frame allocates nothing.
    platform.frame( app );
    for( int i = 0; i < 20; ++i ) {
        sq::dev::frame_begin();
        platform.frame( app );
        const sq::dev::FrameAllocations made = sq::dev::frame_end();
        CHECK( made.count == 0 );
    }

    // Leaving and coming back reach the model; low memory too.
    app.background();
    app.foreground();
    app.low_memory();
    platform.frame( app );
    CHECK( counts.saves == 1 && counts.foregrounds == 1 && counts.low_memory == 1 );

    // An activity made again (no quit): the model runs on, squared_main
    // does not run again, and the stack comes back with new widgets.
    // Android keeps what the App gives it for the new one.
    app.stage.push( settings.layout );
    const std::vector<std::byte> android = kept_for_android( app );
    // What holds the window's files is told the new one's, as squared_main
    // does not run again (sqIDE's preferences read through the gone one's
    // and it crashed, 2026-12-29). Once a pair, a few pairs.
    // Kept for the process, as the pair is: later tests open windows too.
    static sq::files::FileSystem *moved_to = nullptr;
    constexpr auto moved = []( void *context, sq::files::FileSystem &files ) noexcept {
        *static_cast<sq::files::FileSystem **>( context ) = &files;
    };
    CHECK( app.stage.on_files_moved( +moved, &moved_to ) );
    CHECK( app.stage.on_files_moved( +moved, &moved_to ) );
    app.dispose();
    CHECK( app.running() );
    CHECK( widgets_of( app ) == nullptr );
    Platform again( assets_directory() );
    again.open( app, android );
    CHECK( mains == 1 && counts.made == 1 );
    CHECK( moved_to == &again.files );
    CHECK( app.stage.depth() == 2 && app.stage.top() == &settings.layout );
    CHECK( button( app, "Back" ) != nullptr );
    tap( app, "Back" );

    // Back at the root sends the app to the background, as Home does: it
    // does not quit (it did until 7.8). Asked once, taken once.
    CHECK( !app.take_background_request() );
    press_back( app );
    CHECK( !app.quit_requested() && app.stage.depth() == 1 );
    CHECK( app.take_background_request() && !app.take_background_request() );

    // What an owner kept for the process registers once (start_settings'
    // Settings, a game's own): it outlives the quit.
    constexpr auto kept_maker = []( sq::Stage & ) -> std::unique_ptr<sq::gui::Widget> {
        return std::make_unique<sq::gui::Label>( "kept" );
    };
    constexpr auto other_maker = []( sq::Stage & ) -> std::unique_ptr<sq::gui::Widget> {
        return nullptr;
    };
    CHECK( app.stage.custom( "kept_once", +kept_maker ) );
    CHECK( app.stage.add<About>() );

    // A quit: the model saves and stops, and Android is given nothing to keep.
    app.quit();
    CHECK( app.quit_requested() );
    std::array<std::byte, 64> none{};
    CHECK( app.save_state( none ) == 0 );
    const int saves = counts.saves;
    app.dispose();
    CHECK( !app.running() );
    CHECK( counts.saves == saves + 1 );
    CHECK( app.stage.depth() == 0 );
    CHECK( !app.quit_requested() );
    // The screens added and the custom makers stay, for the next launch.
    CHECK( !app.stage.custom( "kept_once", +other_maker ) ); // its own maker is there
    CHECK( sq::detail::StageProbe::added( app.stage, "about" ) != nullptr );

    // The next launch in the same process starts afresh: a new model, and a
    // Telegraph that holds nothing of the last one's.
    Platform third( assets_directory() );
    third.open( app );
    CHECK( mains == 2 && counts.made == 2 );
    CHECK( !app.telegraph().value( sound ).has_value() );
    third.frame( app );
    CHECK( app.telegraph().value( sound ) == true );
    CHECK( app.stage.depth() == 1 );
    tap( app, "Quit" );
    CHECK( app.quit_requested() );
    app.dispose();
    CHECK( !app.running() );
}

void model_on_its_thread()
{
    start = Start::threaded_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    CHECK( app.running() );
    CHECK( !app.telegraph().value( sound ).has_value() );
    tap( app, "Quiet" );
    // The model answers on its thread; the frame drains it.
    bool answered = false;
    for( int i = 0; i < 400 && !answered; ++i ) {
        platform.frame( app );
        answered = app.telegraph().value( sound ) == false;
        if( !answered ) {
            std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
        }
    }
    CHECK( answered );
    app.quit();
    const int saves = counts.saves;
    app.dispose(); // joins the model's thread
    CHECK( counts.saves == saves + 1 );
}

void cpp_screens()
{
    start = Start::no_model;
    reports.clear();
    frames = 0; // each start asks for its own
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    // names.json's screens, checked at start; the refused adds said why.
    CHECK( reported( "lists the screen missing, and it is not added" ) );
    CHECK( !reported( "lists the screen about" ) && !reported( "lists the screen gauges" ) );
    CHECK( reported( "add Bad name: not a name" ) );
    CHECK( reported( "add landing: a layout file has that name" ) );

    // A typed tap reaches a C++ screen, by its name.
    tap( app, "About" );
    CHECK( app.stage.showing<About>() && app.stage.depth() == 2 );
    CHECK( app.stage.top_name() == "about" && app.stage.top()->name() == "about" );
    CHECK( widgets_of( app )->content()->child_count() == 3 );

    // A custom node made by its maker; one with none stands in, and is said.
    tap( app, "Gauges" );
    CHECK( app.stage.showing<Gauges>() && app.stage.depth() == 3 );
    sq::gui::Widget &root = *widgets_of( app )->content();
    CHECK( static_cast<sq::gui::Label *>( root.child_at( 0 ) )->text() == "made gauge" );
    CHECK( reported( "stage: gauges: " ) );
    platform.frame( app );
    for( int i = 0; i < 10; ++i ) {
        sq::dev::frame_begin();
        platform.frame( app );
        CHECK( sq::dev::frame_end().count == 0 );
    }

    // Panes opened from inside an event wait for it, and count as open. The
    // maker was given the Stage the widget is on, which has the app's files,
    // the pixel scale, and called the surface hook when the surface came.
    CHECK( made_on == &app.stage );
    CHECK( app.stage.files() != nullptr );
    CHECK( app.stage.pixels_per_unit() == 1.5F ); // 1,080 pixels across 720 units
    CHECK( surfaces >= 1 && surface_context == &surfaces );
    // The hook asked for in squared_main ran once, after the first frame.
    CHECK( frames == 1 && frame_context == &frames );
    opening = &app.stage;
    tap_on( app, *root.child_at( 2 ) );
    CHECK( opener_opened && opener_saw == 2 );
    CHECK( app.stage.panes() == 2 && widgets_of( app )->pane_count() == 2 );
    CHECK( app.stage.close() && app.stage.close() && !app.stage.close() );
    opening = nullptr;

    // Back builds the C++ screen again, then the layout beneath it.
    app.stage.after_next_frame( sq::bind_front<&count_frame>( nullptr ) );
    platform.frame( app ); // nothing changed: no frame drawn, the hook waits
    CHECK( frames == 1 );
    press_back( app );
    CHECK( app.stage.showing<About>() && button( app, "Gauges" ) != nullptr );
    platform.frame( app ); // a frame that changed something: the hook ran, and is forgotten
    CHECK( frames == 2 && frame_context == nullptr );
    tap( app, "Back" );
    CHECK( app.stage.top() == &landing.layout && app.stage.depth() == 1 );
    platform.frame( app );
    CHECK( frames == 2 );

    // A name no layout or added screen has.
    tap( app, "Hidden" );
    CHECK( reported( "push hidden: no layout or added screen is called that" ) );

    // A screen bigger than the scratch shows what fit, and says so.
    CHECK( app.stage.push<Big>() );
    CHECK( app.stage.showing<Big>() );
    CHECK( reported( "big: not all of it was written" ) );
    // The screen takes Back first: a tab of its own closed, the screen kept.
    {
        static int asked = 0;
        static bool takes = true;
        app.stage.take_back( []() {
            ++asked;
            return takes;
        } );
        const std::size_t depth = app.stage.depth();
        CHECK( app.stage.back() && asked == 1 && app.stage.depth() == depth &&
               app.stage.showing<Big>() );
        takes = false;
        CHECK( app.stage.back() && asked == 2 && app.stage.depth() == depth - 1 );
        // Forgotten with the screen: the one beneath is not asked.
        CHECK( app.stage.push<Big>() && app.stage.back() && asked == 2 );
    }
    CHECK( app.stage.push<Big>() );
    CHECK( app.stage.back() );

    // A C++ screen as the root; its Back leaves.
    app.stage.replace<About>();
    CHECK( app.stage.depth() == 1 && app.stage.showing<About>() );
    tap( app, "Back" );
    CHECK( !app.quit_requested() && app.take_background_request() );
    app.quit();
    app.dispose();

    // After the quit, squared_main adds them again; nothing is said twice.
    reports.clear();
    Platform again( assets_directory() );
    again.open( app );
    CHECK( reported( "lists the screen missing" ) && !reported( "another screen" ) );
    tap( app, "About" );
    CHECK( app.stage.showing<About>() );
    app.quit();
    app.dispose();
}

void panes()
{
    start = Start::no_model;
    reports.clear();
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    sq::gui::Ui &ui = *widgets_of( app );

    // A tap opens a pane over the screen, which stays: modal, at the bottom,
    // the width of the screen, no title bar.
    tap( app, "Pane" );
    CHECK( app.stage.panes() == 1 && app.stage.pane_name() == "discard" );
    CHECK( app.stage.depth() == 1 && app.stage.top() == &landing.layout );
    CHECK( ui.pane_count() == 1 );
    const sq::gui::PaneFrame &bottom = window( app, 0 );
    CHECK( bottom.modal() && bottom.style() == "pane" );
    // The skin's pane style (default-pane), not its window's, which has a
    // title bar painted in.
    const sq::gui::Skin &skin = widgets_of( app )->skin();
    const sq::gui::WindowStyle &framed = skin.window_style( "pane" );
    CHECK( framed.background && framed.background != skin.window_style( "default" ).background );
    // No title bar (36 tall by default): the content starts at the insets.
    CHECK( bottom.content_table().y() < 36.0F );
    CHECK( bottom.x() == 0.0F && bottom.width() == logical_width );
    CHECK( bottom.y() + bottom.height() == logical_height );
    CHECK( bottom.height() < logical_height );

    // Modal: the screen beneath takes no taps.
    tap( app, "Settings" );
    CHECK( app.stage.depth() == 1 && app.stage.panes() == 1 );

    // A pane opens another; over a modal pane it is modal too. On the
    // right: the height of the screen.
    tap( app, "Side" );
    CHECK( app.stage.panes() == 2 && app.stage.pane_name() == "side" );
    const sq::gui::PaneFrame &right = window( app, 1 );
    CHECK( right.modal() );
    CHECK( right.x() + right.width() == logical_width && right.x() > 0.0F );
    CHECK( right.y() == 0.0F && right.height() == logical_height );

    // Back closes the top pane first; a close closes the pane it is in.
    press_back( app );
    CHECK( app.stage.panes() == 1 && app.stage.pane_name() == "discard" );
    CHECK( ui.pane_count() == 1 );
    tap( app, "No" );
    CHECK( app.stage.panes() == 0 && ui.pane_count() == 0 && app.stage.depth() == 1 );
    CHECK( app.stage.pane_name().empty() );

    // Not modal: a tap outside reaches the screen. Leaving the screen closes
    // its panes, and they do not come back with it.
    CHECK( app.stage.open( side.layout ) );
    CHECK( !window( app, 0 ).modal() );
    tap( app, "Settings" );
    CHECK( app.stage.depth() == 2 && app.stage.panes() == 0 && ui.pane_count() == 0 );
    CHECK( app.stage.back() );
    CHECK( app.stage.depth() == 1 && app.stage.panes() == 0 && ui.pane_count() == 0 );

    // A C++ pane, by its type: on the left. A close in a pane that is not
    // the top one closes that one.
    CHECK( app.stage.open( side.layout ) );
    CHECK( app.stage.open<Ask>() );
    CHECK( app.stage.pane_name() == "ask" && app.stage.panes() == 2 );
    const sq::gui::PaneFrame &left = window( app, 1 );
    CHECK( left.x() == 0.0F && left.height() == logical_height && !left.modal() );
    // It fits what it holds; the side pane it is over has the screen's share.
    CHECK( left.width() < logical_width * 0.5F );
    CHECK( window( app, 0 ).width() == logical_width * 0.85F );
    tap( app, "Shut" );
    CHECK( app.stage.panes() == 1 && app.stage.pane_name() == "ask" );
    tap( app, "Done" );
    CHECK( app.stage.panes() == 0 && ui.pane_count() == 0 );

    // A titled pane: its bar says its title; the close button at the bar's
    // end, in the bottom corner, closes it.
    CHECK( app.stage.open<Titled>() );
    const sq::gui::PaneFrame &titled = window( app, 0 );
    CHECK( titled.title() == "Animation" && titled.has_title_bar() );
    float corner_x = 0.0F;
    float corner_y = 0.0F;
    stage_position( titled, corner_x, corner_y );
    tap_point( app, corner_x + titled.width() - 4.0F, corner_y + titled.height() - 4.0F );
    CHECK( app.stage.panes() == 0 && ui.pane_count() == 0 );

    // A pane's tap navigates the screen: away, and the panes go with it.
    tap( app, "Pane" );
    tap( app, "Away" );
    CHECK( app.stage.depth() == 2 && app.stage.top() == &settings.layout );
    CHECK( app.stage.panes() == 0 && ui.pane_count() == 0 );
    CHECK( app.stage.back() );

    // By name, an added C++ screen opens as a pane.
    tap( app, "Pane" );
    tap( app, "Ask" );
    CHECK( app.stage.pane_name() == "ask" && window( app, 1 ).modal() );
    while( app.stage.close() ) {
    }
    CHECK( app.stage.panes() == 0 && ui.pane_count() == 0 );

    // What is refused, and said.
    CHECK( !app.stage.open( landing.layout ) );
    CHECK( reported( "open landing: a screen: push it" ) );
    CHECK( !app.stage.push( discard.layout ) );
    CHECK( reported( "push discard: a pane: open it" ) );
    CHECK( !app.stage.replace( discard.layout ) );
    CHECK( reported( "replace discard: a pane: open it" ) );
    CHECK( !app.stage.close() );
    CHECK( app.stage.depth() == 1 && app.stage.top() == &landing.layout );

    // Four at most; a frame with them allocates nothing.
    for( std::size_t i = 0; i < sq::Stage::max_panes; ++i ) {
        CHECK( app.stage.open( side.layout ) );
    }
    CHECK( !app.stage.open( side.layout ) && !app.stage.open<Ask>() );
    CHECK( reported( "open side: 4 panes are open already" ) );
    CHECK( ui.pane_count() == 4 );
    platform.frame( app );
    for( int i = 0; i < 10; ++i ) {
        sq::dev::frame_begin();
        platform.frame( app );
        CHECK( sq::dev::frame_end().count == 0 );
    }

    // An activity made again: the screen and its panes come back, built anew.
    const std::vector<std::byte> android = kept_for_android( app );
    app.dispose();
    CHECK( widgets_of( app ) == nullptr && app.stage.panes() == 4 );
    Platform again( assets_directory() );
    again.open( app, android );
    CHECK( app.stage.panes() == 4 && widgets_of( app )->pane_count() == 4 );
    CHECK( app.stage.depth() == 1 && app.stage.top() == &landing.layout );

    // Back closes them one by one, then leaves at the root.
    for( std::size_t i = 0; i < sq::Stage::max_panes; ++i ) {
        press_back( app );
    }
    CHECK( app.stage.panes() == 0 && widgets_of( app )->pane_count() == 0 );
    CHECK( !app.quit_requested() );
    press_back( app );
    CHECK( !app.quit_requested() && app.take_background_request() );
    app.quit();
    app.dispose();
}

[[nodiscard]] bool near( float a, float b )
{
    return std::abs( a - b ) < 0.05F;
}

void bound_values()
{
    start = Start::inline_model;
    reports.clear();
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    CHECK( app.stage.push<Bound>() );
    sq::gui::Widget &root = *widgets_of( app )->content();
    auto &count = *static_cast<sq::gui::Label *>( root.child_at( 0 ) );
    auto &box = *static_cast<sq::gui::CheckBox *>( root.child_at( 1 ) );
    auto &slider = *static_cast<sq::gui::Slider *>( root.child_at( 2 ) );
    auto &shown = *static_cast<sq::gui::Label *>( root.child_at( 3 ) );
    auto &bar = *static_cast<sq::gui::ProgressBar *>( root.child_at( 4 ) );
    auto &field = *static_cast<sq::gui::TextField *>( root.child_at( 5 ) );
    auto &steps = *static_cast<sq::gui::Slider *>( root.child_at( 6 ) );
    const sq::gui::Actor &meter_button = *root.child_at( 7 );
    // Seven widgets, five addresses held in the cache (volume is shown three times).
    CHECK( app.stage.bindings() == 7 );
    CHECK( app.telegraph().cache_stats().bound == 5 );

    // Until the model says, each shows its own; then what it says.
    CHECK( count.text() == "no ticks yet" && shown.text() == "-" );
    platform.frame( app );
    CHECK( count.text() == "0" && box.checked() && near( slider.value(), 5.0F ) );
    CHECK( shown.text() == "5.0" && near( bar.value(), 5.0F ) && field.text() == "ann" );

    // A check box sends set; the model's answer shows, and is not sent back.
    tap_on( app, box );
    CHECK( !box.checked() );
    platform.frame( app );
    CHECK( app.telegraph().value( sound ) == false && !box.checked() && count.text() == "1" );
    platform.frame( app );
    CHECK( count.text() == "1" ); // nothing more was sent

    // A slider held: one set a frame, the last; what the model says
    // meanwhile waits until it is let go, and the other widgets show it.
    touch( app, slider, 0.8F, sq::app::Event::Type::PointerDown );
    touch( app, slider, 0.7F, sq::app::Event::Type::PointerMove );
    touch( app, slider, 0.8F, sq::app::Event::Type::PointerMove );
    CHECK( slider.dragging() && near( slider.value(), 8.0F ) );
    platform.frame( app ); // sends set 8, once
    CHECK( app.telegraph().set( volume, 2.0 ) == sq::messaging::SendResult::sent );
    platform.frame( app );
    CHECK( count.text() == "3" ); // the drag's one set, and the other
    CHECK( shown.text() == "2.0" && near( bar.value(), 2.0F ) && near( slider.value(), 8.0F ) );
    touch( app, slider, 0.8F, sq::app::Event::Type::PointerUp );
    CHECK( !slider.dragging() );
    platform.frame( app );
    CHECK( near( slider.value(), 2.0F ) && count.text() == "3" );

    // A text field sends when the edit is done; the model's value meanwhile
    // waits until the field is left.
    tap_on( app, field );
    CHECK( field.focused() );
    CHECK( field.text_input( "!" ) && field.text() == "ann!" );
    platform.frame( app );
    CHECK( app.telegraph().value( player ) == "ann" ); // not yet: no Done
    CHECK( field.key_down( sq::app::Key::enter ) );
    platform.frame( app );
    CHECK( app.telegraph().value( player ) == "ann!" );
    const sq::messaging::SendResult zed = app.telegraph().set( player, std::string_view( "zed" ) );
    CHECK( zed == sq::messaging::SendResult::sent );
    platform.frame( app );
    CHECK( field.text() == "ann!" );
    widgets_of( app )->clear_focus();
    platform.frame( app );
    CHECK( field.text() == "zed" && app.telegraph().value( player ) == "zed" );

    // Left with changes, without Done: the edit is finished, and sent.
    tap_on( app, field );
    CHECK( field.text_input( "?" ) );
    widgets_of( app )->clear_focus();
    platform.frame( app );
    CHECK( app.telegraph().value( player ) == "zed?" );

    // A slider bound to an integer sends a whole number, the nearest.
    CHECK( near( steps.value(), 3.0F ) );
    touch( app, steps, 0.66F, sq::app::Event::Type::PointerDown );
    touch( app, steps, 0.66F, sq::app::Event::Type::PointerUp );
    platform.frame( app );
    platform.frame( app );
    const std::int64_t sent = app.telegraph().value( level ).value_or( 0 );
    CHECK( sent > 3 && sent < 10 && near( steps.value(), static_cast<float>( sent ) ) );

    // A value of another type than the one bound is not shown: the model's
    // key and the layout disagree, and the widget keeps what it had.
    const float before = steps.value();
    CHECK( app.telegraph().set( level, std::int64_t{ 0 } ) == sq::messaging::SendResult::sent );
    platform.frame( app );
    CHECK( near( steps.value(), before ) );

    // A frame with nothing new allocates nothing.
    platform.frame( app );
    for( int i = 0; i < 10; ++i ) {
        sq::dev::frame_begin();
        platform.frame( app );
        CHECK( sq::dev::frame_end().count == 0 );
    }

    // A value shown again allocates nothing when it is no longer than the
    // last: the widget's text is reused (and these are past the short-string
    // size, which would allocate nothing anyway).
    const std::string_view longer = "a name longer than sixteen";
    const std::string_view again = "another name, as long!";
    CHECK( app.telegraph().set( player, longer ) == sq::messaging::SendResult::sent );
    platform.frame( app );
    CHECK( field.text() == longer );
    CHECK( app.telegraph().set( player, again ) == sq::messaging::SendResult::sent );
    sq::dev::frame_begin();
    platform.frame( app );
    CHECK( sq::dev::frame_end().count == 0 && field.text() == again );

    // A pane's bound widget shows the value at once; closing it unbinds it.
    tap_on( app, meter_button );
    CHECK( app.stage.bindings() == 8 );
    auto *meter = button( app, "Shut" )->parent();
    CHECK( static_cast<sq::gui::Label *>( meter->child_at( 0 ) )->text() == "2.0" );
    tap( app, "Shut" );
    CHECK( app.stage.bindings() == 7 && app.telegraph().cache_stats().bound == 5 );

    // Leaving the screen unbinds them all.
    CHECK( app.stage.back() );
    CHECK( app.stage.bindings() == 0 && app.telegraph().cache_stats().bound == 0 );

    // More than a window holds: the rest show their own text, and it is said.
    CHECK( app.stage.push<Crowded>() );
    CHECK( app.stage.bindings() == sq::Stage::max_bindings );
    CHECK( reported( "crowded: more than 128 bound values" ) );
    CHECK( app.stage.back() );
    CHECK( app.stage.bindings() == 0 );

    app.quit();
    app.dispose();
    CHECK( app.telegraph().cache_stats().bound == 0 );
}

void bound_choices()
{
    start = Start::inline_model;
    reports.clear();
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    CHECK( app.stage.push<Chosen>() );
    sq::gui::Widget &root = *widgets_of( app )->content();
    auto &index = *static_cast<sq::gui::Choice *>( root.child_at( 0 ) );
    auto &named = *static_cast<sq::gui::Choice *>( root.child_at( 1 ) );
    CHECK( index.items().size() == 5 && named.items().size() == 3 );
    CHECK( app.stage.bindings() == 2 );

    // What the model says: the item at that index; the item with that text.
    platform.frame( app );
    CHECK( index.selected() == 3 && named.text() == "ann" );

    // Chosen: an integer sends the index, text the item.
    index.set_selected( 1 );
    named.set_selected( 2 );
    platform.frame( app );
    platform.frame( app );
    CHECK( app.telegraph().value( level ).value_or( -1 ) == 1 );
    CHECK( app.telegraph().value( player ) == "zed" );
    CHECK( index.selected() == 1 && named.text() == "zed" );

    // A value that is no item: nothing chosen, and nothing sent back.
    CHECK( app.telegraph().set( player, std::string_view( "nobody" ) ) ==
           sq::messaging::SendResult::sent );
    CHECK( app.telegraph().set( level, std::int64_t{ 9 } ) == sq::messaging::SendResult::sent );
    platform.frame( app );
    platform.frame( app );
    CHECK( named.selected() == sq::gui::Choice::none && index.selected() == sq::gui::Choice::none );
    CHECK( app.telegraph().value( player ) == "nobody" );

    CHECK( app.stage.back() );
    CHECK( app.stage.bindings() == 0 );
    app.quit();
    app.dispose();
}

/// Back closes the popup on top and nothing else, however it comes: the request
/// alone, or as Android sends it, a cancel as it goes down and the request as
/// it comes up.
void back_closes_a_popup_first()
{
    start = Start::inline_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    CHECK( app.stage.push<Chosen>() );
    platform.frame( app );
    sq::gui::Ui &ui = *widgets_of( app );
    const auto opened = [&] {
        tap_on( app, *static_cast<sq::gui::Widget *>( ui.content()->child_at( 0 ) ) );
        platform.frame( app );
        return ui.count() == 1;
    };
    const auto cancel = [&] {
        sq::app::Event event;
        event.type = sq::app::Event::Type::KeyDown;
        app.handle_event( event );
        event.type = sq::app::Event::Type::NavigationInput;
        event.navigation = sq::app::Navigation::cancel;
        app.handle_event( event );
    };
    CHECK( opened() );
    press_back( app );
    CHECK( ui.count() == 0 && app.stage.depth() == 2 );
    CHECK( opened() );
    cancel();
    CHECK( ui.count() == 0 );
    press_back( app );
    CHECK( app.stage.depth() == 2 );
    // The next press, with nothing open, goes back.
    cancel();
    press_back( app );
    CHECK( app.stage.depth() == 1 );
    app.quit();
    app.dispose();
}

void bound_numbers()
{
    start = Start::inline_model;
    reports.clear();
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    CHECK( app.stage.push<Numbered>() );
    sq::gui::Widget &root = *widgets_of( app )->content();
    auto &whole = *static_cast<sq::gui::NumberField *>( root.child_at( 0 ) );
    auto &real = *static_cast<sq::gui::NumberField *>( root.child_at( 1 ) );
    CHECK( app.stage.bindings() == 2 );
    CHECK( near( static_cast<float>( whole.maximum() ), 10.0F ) && whole.step() == 1.0 );

    // What the model says, shown.
    platform.frame( app );
    CHECK( near( static_cast<float>( whole.value() ), 3.0F ) );
    CHECK( near( static_cast<float>( real.value() ), 5.0F ) );

    // Changed: an integer sends the whole number, a number the number.
    whole.set_value( 7.0 );
    real.set_value( 2.5 );
    platform.frame( app );
    platform.frame( app );
    CHECK( app.telegraph().value( level ).value_or( -1 ) == 7 );
    CHECK( near( static_cast<float>( app.telegraph().value( volume ).value_or( -1.0 ) ), 2.5F ) );

    CHECK( app.stage.back() );
    CHECK( app.stage.bindings() == 0 );
    app.quit();
    app.dispose();
}

/// The widget `which` of the row showing book row `row`: nullptr when no row table shows it.
sq::gui::Widget *in_row( sq::gui::List &list, std::uint32_t row, std::size_t which )
{
    const std::size_t slot = list.slot_showing( row );
    if( slot >= list.rows_built() ) {
        return nullptr;
    }
    auto &cells = *static_cast<sq::gui::Widget *>( list.table( slot ).child_at( 0 ) );
    return static_cast<sq::gui::Widget *>( cells.child_at( which ) );
}

[[nodiscard]] std::string title_at( sq::gui::List &list, std::uint32_t row )
{
    const sq::gui::Widget *title = in_row( list, row, 0 );
    return title != nullptr ? static_cast<const sq::gui::Label *>( title )->text() : "(none)";
}

/// Every row on screen shows the book the model has there: `book <uid>`.
[[nodiscard]] bool rows_shown( sq::gui::List &list, bool reversed )
{
    const std::uint32_t first = list.first_row();
    const std::uint32_t last = std::min( first + list.rows_on_screen(), list.count() );
    for( std::uint32_t row = first; row < last; ++row ) {
        const std::uint32_t uid = reversed ? book_count - row : row + 1;
        if( title_at( list, row ) != "book " + std::to_string( uid ) ) {
            std::fprintf( stderr, "row %u shows %s\n", row, title_at( list, row ).c_str() );
            return false;
        }
    }
    return true;
}

/// Every row on screen as wide as the list, less its cell's padding: `gap`.
/// Each row's cells laid out for the list's width as it is now.
[[nodiscard]] bool rows_as_wide_as( sq::gui::List &list, float gap )
{
    const std::uint32_t first = list.first_row();
    const std::uint32_t last = std::min( first + list.rows_on_screen(), list.count() );
    for( std::uint32_t row = first; row < last; ++row ) {
        const std::size_t slot = list.slot_showing( row );
        if( slot >= list.rows_built() ) {
            return false;
        }
        const sq::gui::Actor &cells = *list.table( slot ).child_at( 0 );
        if( std::abs( cells.width() + gap - list.width() ) > 0.5F ) {
            std::fprintf( stderr, "row %u is %.1f wide, the list %.1f less %.1f\n", row,
                          static_cast<double>( cells.width() ), static_cast<double>( list.width() ),
                          static_cast<double>( gap ) );
            return false;
        }
    }
    return true;
}

void bound_lists()
{
    start = Start::inline_model;
    reports.clear();
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    platform.frame( app );
    const std::size_t bound_before = app.telegraph().cache_stats().bound;
    CHECK( app.stage.push<Shelf>() );
    sq::gui::Widget &root = *widgets_of( app )->content();
    sq::gui::List &list = *sq::gui::actor_cast<sq::gui::List>( root.child_at( 0 ) );
    CHECK( app.stage.lists() == 1 );
    // Each row table's three values are bound; the list itself is not a value.
    CHECK( app.stage.bindings() == list.rows_built() * 3 );
    // Built when the screen was: as many rows as the screen could show and one
    // more (it may grow into more room, and a frame builds none), empty until
    // the model says. The count was in the cache already: the model's start.
    CHECK( list.rows_built() >= list.rows_on_screen() + 1 && list.rows_built() > 10 );
    CHECK( list.rows_built() ==
           static_cast<std::size_t>( std::ceil( logical_height / list.row_height() ) ) + 1 );
    CHECK( list.row_height() > 0.0F && list.count() == book_count );
    CHECK( title_at( list, 0 ).empty() );

    // The reset brings the count; the view, the rows and their books.
    for( int i = 0; i < 3; ++i ) {
        platform.frame( app );
    }
    CHECK( list.count() == book_count && app.telegraph().value( books_count ) == 1000 );
    CHECK( rows_shown( list, false ) );
    CHECK( static_cast<sq::gui::Label *>( in_row( list, 0, 1 ) )->text() == "0" );

    // A row's tap goes to its book, though the finger moved a little; a
    // row's check box sets its book's value.
    sq::gui::Widget &tapped = *in_row( list, 2, 3 );
    touch( app, tapped, 0.5F, sq::app::Event::Type::PointerDown );
    touch( app, tapped, 0.55F, sq::app::Event::Type::PointerMove );
    touch( app, tapped, 0.55F, sq::app::Event::Type::PointerUp );
    platform.frame( app );
    platform.frame( app );
    CHECK( static_cast<sq::gui::Label *>( in_row( list, 2, 1 ) )->text() == "1" );
    CHECK( app.telegraph().value( book_taps, 3 ) == 1 );
    CHECK( app.telegraph().value( book_taps, 1 ) == 0 );
    tap_on( app, *in_row( list, 4, 2 ) );
    platform.frame( app );
    platform.frame( app );
    CHECK( static_cast<sq::gui::CheckBox *>( in_row( list, 4, 2 ) )->checked() );
    CHECK( app.telegraph().value( book_kept, 5 ) == true );

    // Kept inside its rows: past the last is the last.
    list.set_scroll_y( 1.0e9F );
    const float last = static_cast<float>( book_count ) * list.row_height() - list.height();
    CHECK( list.scroll_y() == last );

    // Scrolled far: rows asked for as they come; the same tables, other books.
    const std::size_t built = list.rows_built();
    list.set_scroll_y( list.row_height() * 500.0F );
    platform.frame( app );
    // Before the model answers, a row shows nothing, and its tap has no book to go to.
    CHECK( title_at( list, 500 ).empty() );
    tap_on( app, *in_row( list, 500, 3 ) );
    CHECK( reported( "stage: tap do book.tap: its row's item has not come yet; not sent" ) );
    platform.frame( app );
    platform.frame( app );
    CHECK( list.first_row() == 500 && rows_shown( list, false ) && list.rows_built() == built );

    // A full cache lets go of what it does not keep, and keeps the rows
    // asked for: scrolled inside them, nothing is asked, and all shows.
    CHECK( app.telegraph().do_( flood ).result == sq::messaging::SendResult::sent );
    for( int i = 0; i < 3; ++i ) {
        platform.frame( app );
    }
    // A row stays in its table while it is on screen: one row moves a row.
    const std::size_t table_of_515 = list.slot_showing( 515 );
    list.set_scroll_y( list.row_height() * 510.0F );
    platform.frame( app );
    CHECK( rows_shown( list, false ) && list.slot_showing( 515 ) == table_of_515 );

    // The cache keeps the rows asked for and their books, and no more.
    const std::size_t kept = app.telegraph().cache_stats().bound;
    const std::size_t half = sq::messaging::telegraph_size::cache / 2;
    CHECK( kept > bound_before && kept - bound_before <= half + 64 );

    // A drag on a row's button scrolls the list, and taps nothing.
    const float before = list.scroll_y();
    const std::uint32_t dragged = list.first_row() + 5;
    sq::gui::Widget &button = *in_row( list, dragged, 3 );
    touch( app, button, 0.5F, sq::app::Event::Type::PointerDown );
    float x = 0.0F;
    float y = 0.0F;
    stage_position( button, x, y );
    sq::app::Event drag;
    drag.type = sq::app::Event::Type::PointerMove;
    drag.x = ( x + button.width() * 0.5F ) * static_cast<float>( pixel_width ) / logical_width;
    for( int step = 1; step <= 5; ++step ) {
        const float up = y + button.height() * 0.5F - static_cast<float>( step ) * 20.0F;
        drag.y = up * static_cast<float>( pixel_height ) / logical_height;
        app.handle_event( drag );
    }
    drag.type = sq::app::Event::Type::PointerUp;
    app.handle_event( drag );
    for( int i = 0; i < 3; ++i ) {
        platform.frame( app );
    }
    // As far as the finger went, once; the button let go, and was not tapped.
    CHECK( std::abs( list.scroll_y() - before - 100.0F ) < 1.0F );
    CHECK( !static_cast<sq::gui::Button &>( button ).pressed() );
    CHECK( app.telegraph().value( book_taps, dragged + 1 ) == 0 && rows_shown( list, false ) );

    // A drag where no widget takes the finger (a title) scrolls it as far.
    const float from = list.scroll_y();
    sq::gui::Widget &title = *in_row( list, list.first_row() + 3, 0 );
    touch( app, title, 0.5F, sq::app::Event::Type::PointerDown );
    x = 0.0F;
    y = 0.0F;
    stage_position( title, x, y );
    drag.type = sq::app::Event::Type::PointerMove;
    drag.x = ( x + title.width() * 0.5F ) * static_cast<float>( pixel_width ) / logical_width;
    const float raised = y + title.height() * 0.5F - 60.0F;
    drag.y = raised * static_cast<float>( pixel_height ) / logical_height;
    app.handle_event( drag );
    drag.type = sq::app::Event::Type::PointerUp;
    app.handle_event( drag );
    platform.frame( app );
    CHECK( std::abs( list.scroll_y() - from - 60.0F ) < 1.0F );

    // A sort: the rows on screen show the books now there.
    CHECK( app.telegraph().do_( books_reverse ).result == sq::messaging::SendResult::sent );
    for( int i = 0; i < 3; ++i ) {
        platform.frame( app );
    }
    CHECK( rows_shown( list, true ) );

    // Scrolling, once warm, allocates nothing: the rows, their texts, the asks.
    list.set_scroll_y( 0.0F );
    for( int i = 0; i < 3; ++i ) {
        platform.frame( app );
    }
    for( int step = 0; step < 40; ++step ) {
        sq::dev::frame_begin();
        list.set_scroll_y( list.row_height() * static_cast<float>( step * 7 ) );
        platform.frame( app );
        CHECK( sq::dev::frame_end().count == 0 );
    }
    platform.frame( app );
    CHECK( rows_shown( list, true ) );

    // The model keeps one view of a list: a second widget of it stays empty.
    CHECK( app.stage.open<ShelfPane>() );
    CHECK( reported( "stage: shelf_pane: books is shown already; this one stays empty" ) );
    CHECK( app.stage.lists() == 1 );
    tap( app, "Shut" );

    // Leaving the screen lets the list go, and all the cache kept for it.
    CHECK( app.stage.back() );
    CHECK( app.stage.lists() == 0 && app.stage.bindings() == 0 );
    CHECK( app.telegraph().cache_stats().bound == bound_before );

    // Again, once the cache has let it all go: a new widget, which asks for
    // all of it, from its count; the model sends it again.
    CHECK( app.telegraph().do_( flood ).result == sq::messaging::SendResult::sent );
    for( int i = 0; i < 3; ++i ) {
        platform.frame( app );
    }
    CHECK( !app.telegraph().value( books_count ).has_value() ); // its count too
    CHECK( app.stage.push<Shelf>() );
    for( int i = 0; i < 4; ++i ) {
        platform.frame( app );
    }
    sq::gui::Actor *second = widgets_of( app )->content()->child_at( 0 );
    sq::gui::List &again = *sq::gui::actor_cast<sq::gui::List>( second );
    CHECK( again.count() == book_count && rows_shown( again, true ) );
    again.set_scroll_y( again.row_height() * static_cast<float>( book_count - 10 ) );
    for( int i = 0; i < 3; ++i ) {
        platform.frame( app );
    }
    CHECK( rows_shown( again, true ) ); // book 5, kept, is on row 995 now
    CHECK( static_cast<sq::gui::CheckBox *>( in_row( again, book_count - 5, 2 ) )->checked() );

    // Cut to three: the count, the scroll back inside it, the rows past it empty.
    CHECK( app.telegraph().do_( books_cut ).result == sq::messaging::SendResult::sent );
    for( int i = 0; i < 3; ++i ) {
        platform.frame( app );
    }
    CHECK( again.count() == 3 && again.scroll_y() == 0.0F && rows_shown( again, true ) );
    CHECK( in_row( again, 3, 0 ) == nullptr && title_at( again, 2 ) == "book 998" );

    app.quit();
    app.dispose();
    CHECK( app.telegraph().cache_stats().bound == 0 );
}

// --- what screens keep (7.6) ------------------------------------------------

/// A directory of private files of its own, empty: `<TMPDIR>/sq_stage_<name>`.
std::string private_files( std::string_view name )
{
    const char *temporary = std::getenv( "TMPDIR" );
    std::string path = std::string( temporary != nullptr ? temporary : "/tmp" ) + "/sq_stage_";
    path += name;
    std::filesystem::remove_all( path );
    std::filesystem::create_directories( path );
    return path;
}

/// A file's bytes as text; empty when there is none.
std::string read_file( const std::string &path )
{
    std::ifstream in( path, std::ios::binary );
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

void write_file( const std::string &path, std::string_view text )
{
    std::ofstream out( path, std::ios::binary | std::ios::trunc );
    out << text;
}

/// The process ends while the app is in the background, and starts again:
/// a new App in the same place, as Android's next process makes one.
void new_process()
{
    std::destroy_at( &the_app );
    std::construct_at( &the_app );
}

template<typename K>
concept saves = requires( sq::Save &save, const K &key ) { save.state( key, std::int64_t{} ); };

// A save keeps what the model takes set on: a state-only key does not compile.
static_assert( saves<decltype( level )> && !saves<decltype( ticks )> );

/// The text field a pane opens with: the `index`th pane's first widget.
sq::gui::TextField *pane_field( sq::App &app, std::size_t index );
static_assert( sq::SavingModel<Prefs> && !sq::SavingModel<Books> );

sq::gui::TextField *pane_field( sq::App &app, std::size_t index )
{
    sq::gui::Actor *first = window( app, index ).content_table().child_at( 0 );
    return sq::gui::actor_cast<sq::gui::TextField>( first );
}

void rotation_lays_out_once()
{
    start = Start::inline_model;
    reports.clear();
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    CHECK( app.stage.push<Shelf>() );
    platform.frame( app );
    platform.frame( app );
    sq::gui::Widget *const content = widgets_of( app )->content();
    sq::gui::List &list = *sq::gui::actor_cast<sq::gui::List>( content->child_at( 0 ) );
    const std::size_t built = list.rows_built();
    sq::gui::Table *const first = &list.table( 0 );
    CHECK( list.width() < logical_width && list.height() > logical_width );
    // The row's cell pads it on both sides: what that leaves, the same for every row.
    const float gap = list.width() - list.table( 0 ).child_at( 0 )->width();
    CHECK( gap >= 0.0F && gap < 64.0F && rows_as_wide_as( list, gap ) );

    // The size, then the insets, as a rotation brings them: nothing is laid
    // out until the next frame, and then once, with both; nothing is built.
    app.resize( pixel_height, pixel_width );
    CHECK( sq::detail::StageProbe::layout_due( app.stage ) );
    sq::app::SafeArea notch{};
    notch.left = 90;
    app.safe_area_changed( notch );
    CHECK( sq::detail::StageProbe::layout_due( app.stage ) );
    CHECK( list.width() < logical_width ); // not yet
    platform.frame( app );
    CHECK( !sq::detail::StageProbe::layout_due( app.stage ) );
    CHECK( widgets_of( app )->content() == content && &list.table( 0 ) == first );
    CHECK( list.rows_built() == built ); // shorter: no more tables needed
    CHECK( list.width() > logical_width && list.height() < logical_width );
    // Every row on screen laid out at the new width, not only those whose
    // values changed since (hello's numbers, 2026-11-02: rows laid out before
    // a rotation kept their portrait layout, their + in mid-screen).
    CHECK( rows_as_wide_as( list, gap ) );
    float x = 0.0F;
    float y = 0.0F;
    stage_position( list, x, y );
    CHECK( x >= 59.0F ); // 90 pixels of 2,340 across 1,560 units

    // An event lays out what waits first, so a finger lands where it shows.
    app.resize( pixel_width, pixel_height );
    app.safe_area_changed( {} );
    sq::app::Event finger;
    finger.type = sq::app::Event::Type::PointerDown;
    finger.x = 1.0F;
    finger.y = 1.0F;
    app.handle_event( finger );
    CHECK( !sq::detail::StageProbe::layout_due( app.stage ) );
    finger.type = sq::app::Event::Type::PointerUp;
    app.handle_event( finger );
    press_back( app );
    CHECK( app.stage.depth() == 1 );
    app.quit();
    app.dispose();
}

void size_classes_follow_the_density()
{
    using sq::gui::HeightClass;
    using sq::gui::LayoutClass;
    using sq::gui::WidthClass;
    start = Start::inline_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    platform.frame( app );
    const sq::gui::Widget &content = *widgets_of( app )->content();
    const auto classes = [] { return the_app.stage.layout_class(); };

    // No density told: a phone's (its shorter side 400 dp): compact, upright.
    CHECK( ( classes() == LayoutClass{ WidthClass::compact, HeightClass::medium } ) );
    // A 420 dpi phone, 1080 by 2340 pixels: 411 by 891 dp.
    app.density_changed( 420 );
    CHECK( ( classes() == LayoutClass{ WidthClass::compact, HeightClass::medium } ) );
    // On its side: 891 by 411 dp; a notch of 90 pixels leaves 857 across.
    app.resize( pixel_height, pixel_width );
    sq::app::SafeArea notch{};
    notch.left = 90;
    app.safe_area_changed( notch );
    CHECK( ( classes() == LayoutClass{ WidthClass::expanded, HeightClass::compact } ) );
    // Every widget reads the same.
    CHECK( sq::gui::layout_class_of( content ) == classes() );
    // A tablet, 320 dpi, 1600 by 2560: 800 by 1280 dp upright, 1280 by 800 on its side.
    app.safe_area_changed( {} );
    app.density_changed( 320 );
    app.resize( 1600, 2560 );
    CHECK( ( classes() == LayoutClass{ WidthClass::medium, HeightClass::expanded } ) );
    app.resize( 2560, 1600 );
    CHECK( ( classes() == LayoutClass{ WidthClass::expanded, HeightClass::medium } ) );

    app.resize( pixel_width, pixel_height );
    app.density_changed( 420 );
    platform.frame( app );
    app.quit();
    app.dispose();
}

void drawer_tags_stand_clear_of_gestures()
{
    start = Start::inline_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    Gestures gestures;
    app.set_system_gesture_service( &gestures );
    platform.frame( app );
    CHECK( gestures.told == 1 && gestures.rects.empty() ); // told there are none yet

    // A screen with a drawer: its tag's touch area, in pixels, on the left edge.
    CHECK( app.stage.push<Tagged>() );
    platform.frame( app );
    CHECK( gestures.told == 2 && gestures.rects.size() == 1 );
    const sq::app::PixelRect tag = gestures.rects.at( 0 );
    const float scale = static_cast<float>( pixel_width ) / logical_width;
    // Where the drawer is (the screen's table pads its cell), at least the touch size.
    const float touch = widgets_of( app )->skin().minimum_touch_size * scale;
    CHECK( tag.left >= 0 && tag.left < 40 && tag.width >= touch - 1.0F &&
           tag.height >= touch - 1.0F );
    CHECK( tag.top > 0 && tag.top + tag.height < pixel_height );
    // Unchanged: not told again.
    platform.frame( app );
    CHECK( gestures.told == 2 );
    // Back to a screen with none: told so.
    CHECK( app.stage.back() );
    platform.frame( app );
    CHECK( gestures.told == 3 && gestures.rects.empty() );

    app.set_system_gesture_service( nullptr );
    app.quit();
    app.dispose();
}

void kept_beneath_the_top()
{
    start = Start::inline_model;
    reports.clear();
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    platform.frame( app );
    CHECK( app.stage.push<Notes>() );
    platform.frame( app );
    sq::gui::Widget *root = widgets_of( app )->content();
    auto *scroll = sq::gui::actor_cast<sq::gui::ScrollPane>( root->child_at( 1 ) );
    auto *note = sq::gui::actor_cast<sq::gui::TextField>( root->child_at( 2 ) );
    CHECK( scroll != nullptr && note != nullptr );
    CHECK( sq::gui::actor_cast<sq::gui::TextField>( root->child_at( 0 ) )->text() == "ann" );
    scroll->set_scroll_y( 300.0F );
    CHECK( scroll->scroll_y() == 300.0F );
    tap_on( app, *note );
    CHECK( note->focused() && note->text_input( "half a thought" ) && note->edited() );

    // Pushed over, then back: built again, as it was, the edit unfinished.
    CHECK( app.stage.push<About>() );
    CHECK( app.stage.back() );
    root = widgets_of( app )->content();
    scroll = sq::gui::actor_cast<sq::gui::ScrollPane>( root->child_at( 1 ) );
    note = sq::gui::actor_cast<sq::gui::TextField>( root->child_at( 2 ) );
    CHECK( scroll->scroll_y() == 300.0F );
    CHECK( note->text() == "half a thought" && note->edited() && !note->focused() );

    // A bound field's edit is the user's while it waits: the model's value
    // does not take its place until it is finished.
    auto *name = sq::gui::actor_cast<sq::gui::TextField>( root->child_at( 0 ) );
    tap_on( app, *name );
    CHECK( name->text_input( "e" ) );
    CHECK( app.stage.push<About>() && app.stage.back() );
    root = widgets_of( app )->content();
    name = sq::gui::actor_cast<sq::gui::TextField>( root->child_at( 0 ) );
    note = sq::gui::actor_cast<sq::gui::TextField>( root->child_at( 2 ) );
    CHECK( name->text() == "anne" && name->edited() );
    CHECK( !note->edited() && note->text().empty() ); // one edit is kept: the first
    const sq::messaging::SendResult bob = app.telegraph().set( player, std::string_view( "bob" ) );
    CHECK( bob == sq::messaging::SendResult::sent );
    platform.frame( app );
    platform.frame( app );
    CHECK( name->text() == "anne" );
    tap_on( app, *name );
    CHECK( name->key_down( sq::app::Key::enter ) ); // finished: sent
    platform.frame( app );
    platform.frame( app );
    CHECK( app.telegraph().value( player ) == "anne" && !name->edited() );

    // Over 128 bytes, the first 128 kept, cut where a character starts.
    tap_on( app, *note );
    std::string long_note( 127, 'a' );
    long_note += "\xC3\xA9 and more"; // é across byte 128
    CHECK( note->text_input( long_note ) );
    CHECK( app.stage.push<About>() && app.stage.back() );
    note = sq::gui::actor_cast<sq::gui::TextField>( widgets_of( app )->content()->child_at( 2 ) );
    CHECK( note->text() == std::string( 127, 'a' ) && note->edited() );

    // A lost context builds the screen again (its new widgets may well be
    // where the old ones were in memory): it keeps where it was.
    root = widgets_of( app )->content();
    scroll = sq::gui::actor_cast<sq::gui::ScrollPane>( root->child_at( 1 ) );
    scroll->set_scroll_y( 120.0F );
    platform.graphics.destroy();
    sq::graphics::ContextConfig config;
    config.logical_width = pixel_width;
    config.logical_height = pixel_height;
    CHECK( platform.graphics.create( config ) && !platform.graphics.resources_preserved() );
    app.surface_created( platform.graphics );
    root = widgets_of( app )->content();
    scroll = sq::gui::actor_cast<sq::gui::ScrollPane>( root->child_at( 1 ) );
    note = sq::gui::actor_cast<sq::gui::TextField>( root->child_at( 2 ) );
    CHECK( scroll->scroll_y() == 120.0F && note->edited() );

    // The activity made again (no quit): the screen and its pane are built
    // anew, as they were.
    CHECK( app.stage.open<Draft>() );
    auto *draft = pane_field( app, 0 );
    tap_on( app, *draft );
    CHECK( draft->text_input( "pane" ) );
    const std::vector<std::byte> android = kept_for_android( app );
    app.dispose();
    Platform again( assets_directory() );
    again.open( app, android );
    root = widgets_of( app )->content();
    CHECK( sq::gui::actor_cast<sq::gui::ScrollPane>( root->child_at( 1 ) )->scroll_y() == 120.0F );
    CHECK( sq::gui::actor_cast<sq::gui::TextField>( root->child_at( 2 ) )->edited() );
    draft = pane_field( app, 0 );
    CHECK( draft->text() == "pane" && draft->edited() );
    tap( app, "Drop" );

    // A list's place: put back once its rows reach it.
    CHECK( app.stage.push<Shelf>() );
    for( int i = 0; i < 3; ++i ) {
        platform.frame( app );
    }
    auto *list = sq::gui::actor_cast<sq::gui::List>( widgets_of( app )->content()->child_at( 0 ) );
    list->set_scroll_y( list->row_height() * 300.0F );
    const float far = list->scroll_y();
    CHECK( app.stage.push<About>() && app.stage.back() );
    list = sq::gui::actor_cast<sq::gui::List>( widgets_of( app )->content()->child_at( 0 ) );
    for( int i = 0; i < 3; ++i ) {
        platform.frame( app );
    }
    CHECK( list->scroll_y() == far && list->first_row() == 300 );
    CHECK( title_at( *list, 300 ) == "book 301" );
    // Back, and the screen beneath forgets what the one left kept.
    CHECK( app.stage.back() );
    CHECK( app.stage.push<Shelf>() );
    list = sq::gui::actor_cast<sq::gui::List>( widgets_of( app )->content()->child_at( 0 ) );
    platform.frame( app );
    CHECK( list->scroll_y() == 0.0F );

    // The Console's `screens`: the stack, and what each keeps.
    reports.clear();
    app.stage.describe( { .write = collect, .context = nullptr } );
    CHECK( reported( "screens: 3, panes: 0; kept in the background" ) );
    CHECK( reported( "  1 landing" ) && reported( "  3 shelf  scroll 0" ) );
    CHECK( reported( "  2 notes  scroll 120  edit in text field 1, 127 bytes" ) );
    CHECK( reported( "bound: " ) );

    // The Console's `screens read`: the words on screen, in pixels.
    reports.clear();
    app.stage.read( { .write = collect, .context = nullptr } );
    CHECK( reports.size() > 2 && reports.front() == "1080 2340" );
    CHECK( std::ranges::any_of( reports, []( const std::string &line ) {
        return line.ends_with( " Back" ); // the bar's button, under the list
    } ) );
    // The rows scrolled past, the screens under this one and the closed
    // panes are not there to read.
    CHECK( std::ranges::none_of(
        reports, []( const std::string &line ) { return line.ends_with( " book 40" ); } ) );
    CHECK( app.stage.texts().size() == reports.size() - 1 );

    // Low memory: the frame's scratch (the tables' working sizes among it)
    // gives its pages back at the next frame, and the frame still lays out.
    static_cast<void>( sq::scratch().push<std::byte>( 4 * sq::Arena::step ) );
    CHECK( sq::scratch().committed() >= 4 * sq::Arena::step );
    const int heard = counts.low_memory;
    app.low_memory();
    platform.frame( app );
    CHECK( counts.low_memory == heard + 1 );
    CHECK( sq::scratch().committed() <= 2 * sq::Arena::step );
    list->set_scroll_y( 400.0F );
    platform.frame( app );
    CHECK( sq::scratch().peak() > 0 ); // the tables laid out in it, then gave it back
    CHECK( sq::scratch().used() == 0 );
    app.quit();
    app.dispose();
}

void kept_after_the_process()
{
    start = Start::inline_model;
    reports.clear();
    const std::string local = private_files( "keep" );
    const std::string screens = local + "/squared/screens"; // 7.6's; no longer written
    const std::string model = local + "/squared/model.state";
    std::filesystem::create_directories( local + "/squared" );
    write_file( screens, "squared screens 1\nscreen notes 0 - -\n" ); // left by 7.7
    Platform platform( assets_directory(), local );
    sq::App &app = the_app;
    platform.open( app );
    CHECK( std::filesystem::is_directory( local + "/squared" ) );
    CHECK( !std::filesystem::exists( screens ) && app.stage.depth() == 1 ); // removed, not shown
    platform.frame( app );
    tap( app, "Quiet" ); // the model's sound off
    const sq::messaging::SendResult zed = app.telegraph().set( player, std::string_view( "zed" ) );
    CHECK( zed == sq::messaging::SendResult::sent );
    CHECK( app.stage.push<Notes>() );
    platform.frame( app );
    sq::gui::Widget *root = widgets_of( app )->content();
    sq::gui::actor_cast<sq::gui::ScrollPane>( root->child_at( 1 ) )->set_scroll_y( 300.0F );
    auto *note = sq::gui::actor_cast<sq::gui::TextField>( root->child_at( 2 ) );
    tap_on( app, *note );
    CHECK( note->text_input( "hi \"you\"" ) );
    CHECK( app.stage.push<Shelf>() );
    for( int i = 0; i < 3; ++i ) {
        platform.frame( app );
    }
    auto *list = sq::gui::actor_cast<sq::gui::List>( widgets_of( app )->content()->child_at( 0 ) );
    list->set_scroll_y( list->row_height() * 200.0F );
    for( int i = 0; i < 3; ++i ) {
        platform.frame( app );
    }
    tap_on( app, *in_row( *list, 200, 2 ) ); // book 201 kept: not saved, 7 is
    CHECK( app.stage.open( side.layout ) );
    CHECK( app.stage.open<Draft>() );
    tap_on( app, *pane_field( app, 1 ) );
    CHECK( pane_field( app, 1 )->text_input( "\xC3\xA9" ) );
    platform.frame( app );

    // To the background: the model saves; Android is given the stack, whole.
    const int saved = counts.saved;
    app.background();
    CHECK( counts.saved == saved + 1 ); // on this thread: at once
    const std::vector<std::byte> android = kept_for_android( app );
    const std::string written = text_of( android );
    const long offset = std::lround( list->scroll_y() );
    const std::string expected = "squared app 1\n"
                                 "squared screens 1\n"
                                 "screen landing 0 - -\n"
                                 "screen notes 1 300 1 x68692022796f7522\n"
                                 "screen shelf 1 " +
                                 std::to_string( offset ) +
                                 " - -\n"
                                 "pane side 0 - -\n"
                                 "pane draft 0 0 xc3a9\n";
    std::printf( "%s", written.c_str() );
    CHECK( written == expected );
    CHECK( !std::filesystem::exists( screens ) );
    const std::string kept = read_file( model );
    CHECK( kept.find( "set settings.sound false\n" ) != std::string::npos );
    CHECK( kept.find( "set player.name \"zed\"\n" ) != std::string::npos );
    CHECK( kept.find( "set book[7].kept false\n" ) != std::string::npos );
    app.foreground();

    // Android ends the process in the background; the next start shows the
    // stack again, and the model has its values back before it starts: the
    // sets, and nothing else a hand put in the file.
    app.background();
    new_process();
    write_file( model, read_file( model ) + "state settings.volume 9.5\nnot a line\n" );
    reports.clear();
    const int made = counts.made;
    Platform after( assets_directory(), local );
    after.open( app, android );
    CHECK( counts.made == made + 1 );
    CHECK( app.stage.depth() == 3 && app.stage.top_name() == "shelf" );
    CHECK( app.stage.panes() == 2 && app.stage.pane_name() == "draft" );
    auto *draft = pane_field( app, 1 );
    CHECK( draft->text() == "\xC3\xA9" && draft->edited() );
    tap( app, "Drop" );
    after.frame( app );
    CHECK( app.telegraph().value( sound ) == false );
    CHECK( app.telegraph().value( player ) == "zed" && app.telegraph().value( volume ) == 5.0 );
    for( int i = 0; i < 3; ++i ) {
        after.frame( app );
    }
    list = sq::gui::actor_cast<sq::gui::List>( widgets_of( app )->content()->child_at( 0 ) );
    CHECK( std::lround( list->scroll_y() ) == offset && list->first_row() == 200 );
    tap( app, "Shut" );
    press_back( app );
    root = widgets_of( app )->content();
    CHECK( app.stage.top_name() == "notes" );
    CHECK( sq::gui::actor_cast<sq::gui::ScrollPane>( root->child_at( 1 ) )->scroll_y() == 300.0F );
    note = sq::gui::actor_cast<sq::gui::TextField>( root->child_at( 2 ) );
    CHECK( note->text() == "hi \"you\"" && note->edited() );

    // A save the model's thread cannot write is said when the app comes back.
    std::filesystem::remove( model );
    std::filesystem::create_directory( model ); // a directory in the way
    reports.clear();
    app.background();
    app.foreground();
    CHECK( reported( "the model's save could not be written" ) );
    std::filesystem::remove( model );

    // A quit: Android is given nothing, so the next launch is fresh; the
    // model's save stays.
    app.quit();
    CHECK( kept_for_android( app ).empty() );
    app.dispose();
    CHECK( std::filesystem::exists( model ) );

    // What Android kept that cannot be shown is said; the stack is squared_main's.
    reports.clear();
    Platform bad( assets_directory(), local );
    bad.open( app, bytes_of( "squared app 1\nsquared screens 1\nscreen landing 0 - -\n"
                             "screen nowhere 0 - -\n" ) );
    CHECK( reported( "the screens kept were not shown again: line 3: no layout or added screen" ) );
    CHECK( app.stage.depth() == 1 );
    const auto refused = [&local]( std::string_view wrong, std::string_view said ) {
        new_process();
        reports.clear();
        Platform again( assets_directory(), local );
        again.open( app, bytes_of( wrong ) );
        CHECK( reported( said ) && app.stage.depth() == 1 );
    };
    constexpr std::string_view not_shown = "the screens kept were not shown again";
    refused( "squared app 1\nsquared screens 2\nscreen landing 0 - -\n", not_shown );
    refused( "squared app 1\nsquared screens 1\npane side 0 - -\n", not_shown );
    refused( "squared app 1\nsquared screens 1\nscreen side 0 - -\n", not_shown );
    refused( "squared app 1\nsquared screens 1\nscreen notes 5 1 2 3 4 5 - -\n", not_shown );
    refused( "squared app 1\nsquared screens 1\nscreen notes 0 1 xa\n", not_shown );
    refused( "squared app 1\nsquared screens 1\nscreen notes 0 - - more\n", not_shown );
    refused( "squared app 1\nsquared screens 1\nscreen landing 0 - -\npane side 0 - -\n"
             "screen notes 0 - -\n",
             not_shown );
    refused( "squared app 1\nsquared screens 1\nscreen notes 1 -5 - -\n", not_shown );
    refused( "squared screens 1\nscreen landing 0 - -\n", "what Android kept is not this app's" );

    // An app that keeps none: what Android kept is not shown, and it is given
    // the first line alone (which still tells a kept activity from a new launch).
    keep_screens = false;
    new_process();
    Platform off( assets_directory(), local );
    off.open( app, bytes_of( "squared app 1\nsquared screens 1\nscreen landing 0 - -\n"
                             "screen notes 0 - -\n" ) );
    CHECK( app.stage.depth() == 1 );
    CHECK( app.stage.push<Notes>() );
    app.background();
    CHECK( text_of( kept_for_android( app ) ) == "squared app 1\n" );
    keep_screens = true;

    // A screen pushed by its layout alone, not found by its name: nothing kept.
    app.stage.keep_screens( true );
    app.foreground();
    Written loose;
    sq::gui::LayoutWriter writer( loose.nodes, loose.text, loose.numbers, "loose" );
    writer.add<sq::gui::Label>( "not in layouts::all()" );
    loose.layout = writer.layout();
    CHECK( app.stage.push( loose.layout ) );
    reports.clear();
    app.background();
    CHECK( text_of( kept_for_android( app ) ) == "squared app 1\n" );
    CHECK( reported( "the screens are not kept: loose is not found by its name" ) );
    app.quit();
    app.dispose();
    std::filesystem::remove_all( local );
}

/// A keyboard that lives as long as one activity, as the template's does.
struct Keyboard final : sq::app::TextInputService
{
        bool alive = true;
        int asked = 0;
        void start( const sq::app::TextInputRequest & /*request*/ ) override
        {
            CHECK( alive );
            ++asked;
        }
        void update_area( const sq::app::TextInputArea & /*area*/ ) override { CHECK( alive ); }
        void stop() override { CHECK( alive ); }
        [[nodiscard]] bool active() const noexcept override
        {
            CHECK( alive );
            return asked > 0;
        }
};

struct Clipboard final : sq::app::ClipboardService
{
        std::string held;
        [[nodiscard]] std::size_t text( std::span<char> out ) override
        {
            std::copy_n( held.begin(), std::min( out.size(), held.size() ), out.begin() );
            return held.size();
        }
        bool set_text( std::string_view utf8 ) override
        {
            held = utf8;
            return true;
        }
};

/// The platform's clipboard reaches the Stage (12.4), and goes with the
/// activity that gave it: a custom widget must not reach a dead one.
// Frames until the app's value of `key` is `value`.
template<typename K, typename V>
bool comes_to_be( Platform &platform, sq::App &app, const K &key, const V &value )
{
    for( int i = 0; i < 1000; ++i ) {
        platform.frame( app );
        if( app.telegraph().value( key ) == value ) {
            return true;
        }
        std::this_thread::sleep_for( std::chrono::milliseconds( 2 ) );
    }
    return false;
}

void several_models()
{
    using namespace std::string_view_literals;
    start = Start::two_models;
    reports.clear();
    const std::string local = private_files( "models" );
    std::filesystem::create_directories( local + "/squared" );
    // What the app kept when it ran one model: each takes its own values.
    write_file( local + "/squared/model.state", "set tally.count 40\nset scribe.text \"old\"\n" );
    Platform platform( assets_directory(), local );
    sq::App &app = the_app;
    platform.open( app );
    const auto said = [&]( std::string_view words ) {
        return std::ranges::any_of(
            reports, [&]( const std::string &line ) { return line.contains( words ); } );
    };
    CHECK( said( "Tally: another model takes one of its names" ) && said( "Scribe" ) );
    CHECK( said( "a model runs already; launch() starts another" ) );
    CHECK( comes_to_be( platform, app, tally, 40 ) );
    CHECK( app.idle_wait() == std::chrono::nanoseconds::zero() ); // Scribe's turns are here

    CHECK( app.telegraph().set( tally, std::int64_t{ 2 } ) == sq::messaging::SendResult::sent );
    CHECK( comes_to_be( platform, app, scribed, "counted 42"sv ) ); // it heard Tally
    app.quit();
    app.dispose(); // both save
    CHECK( app.models() == 0 );
    std::vector<std::string> files;
    for( const auto &entry : std::filesystem::directory_iterator( local + "/squared" ) ) {
        files.push_back( entry.path().filename().string() );
        std::printf( "  kept: %s\n", files.back().c_str() );
    }
    CHECK( files.size() == 3 ); // one each, beside the old one

    // The next launch, from their own.
    platform.open( app );
    CHECK( comes_to_be( platform, app, scribed, "counted 42"sv ) );
    CHECK( comes_to_be( platform, app, tally, 42 ) ); // Tally's thread may start after Scribe
    app.quit();
    app.dispose();

    // The two in one Composite: each part still has what it kept, and the
    // same files, though the model is another.
    start = Start::one_composite;
    platform.open( app );
    CHECK( comes_to_be( platform, app, tally, 42 ) );
    CHECK( app.telegraph().value( scribed ) == "counted 42"sv && app.models() == 1 );
    CHECK( app.telegraph().set( tally, std::int64_t{ 1 } ) == sq::messaging::SendResult::sent );
    CHECK( comes_to_be( platform, app, scribed, "counted 43"sv ) );
    app.quit();
    app.dispose();
    const auto directory = std::filesystem::directory_iterator( local + "/squared" );
    CHECK( std::distance( begin( directory ), end( directory ) ) == 3 );
}

// A widget takes a name while it is there, and a screen's part of an app
// provides a service; a model talks to both and knows neither.
inline constexpr sq::messaging::Key<std::string_view, sq::messaging::do_> flash{ "code.flash" };
inline constexpr sq::messaging::Service page{ "test.page" };
inline constexpr sq::messaging::Key<std::string_view, sq::messaging::event> paged{ "test.paged" };
std::string flashed;

// A parcel: what no text says, here something that can only be moved.
struct Plan
{
        std::unique_ptr<std::string> text;
};
inline constexpr sq::messaging::ParcelKey<Plan> planned{ "code.planned" };
std::string plans;

class Flasher final : public sq::gui::Widget
{
    public:
        explicit Flasher( sq::Stage &stage )
            : flash_( stage.take( flash, [&stage]( std::string_view text ) {
                flashed = text;
                if( text == "leave" ) {
                    CHECK( stage.back() ); // its own screen: it goes after the call
                }
                flashed += '.';
            } ) )
        {
            CHECK( flash_ );
            CHECK( !stage.take( flash, [] {} ) ); // it has it
            plan_ = stage.take( planned, []( Plan plan ) { plans += *plan.text + '.'; } );
            CHECK( plan_ );
        }

        [[nodiscard]] sq::gui::Size preferred_size( sq::gui::Painter & /*painter*/,
                                                    const sq::gui::Skin & /*skin*/ ) const override
        {
            return { 100.0F, 60.0F };
        }

    private:
        sq::Taken flash_;
        sq::Taken plan_;
};

struct Flashing final
{
        static constexpr std::string_view name = "flashing";
        static void build( sq::gui::LayoutWriter &root ) { root.add_custom( "flasher" ); }
};

// Sends `flash`, or asks for a page: what the screen asks it with `tally`.
struct Asker final
{
        static constexpr auto takes = sq::messaging::names_of( tally );

        void receive( sq::messaging::Telegraph &t, const sq::messaging::Received &r )
        {
            if( r.answer ) {
                static_cast<void>( t.state( scribed, r.as_text() ) );
                return;
            }
            switch( r.telegram.as_integer() ) {
                case 1:
                    result = t.do_( flash, std::string_view( "hello" ) ).result;
                    break;
                case 2:
                    result = t.do_( flash, std::string_view( "leave" ) ).result;
                    break;
                case 4:
                    result = t.send( planned, Plan{ std::make_unique<std::string>( "plan" ) } );
                    break;
                default:
                    result = t.request( page, ".md", "/a" ).result;
            }
        }
        static inline sq::messaging::SendResult result = sq::messaging::SendResult::sent;
};

void names_of_screens_and_services()
{
    using sq::messaging::SendResult;
    using namespace std::string_view_literals;
    start = Start::no_model;
    reports.clear();
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    CHECK( app.stage.add<Flashing>() );
    CHECK( app.stage.custom( "flasher", []( sq::Stage &stage ) -> std::unique_ptr<sq::gui::Widget> {
        return std::make_unique<Flasher>( stage );
    } ) );
    CHECK( app.launch<Asker>( sq::messaging::on_ui_thread ) );
    const auto ask = [&]( std::int64_t what ) {
        CHECK( app.telegraph().set( tally, what ) == SendResult::sent );
        for( int i = 0; i < 4; ++i ) {
            platform.frame( app );
        }
        return Asker::result;
    };
    platform.frame( app );
    CHECK( ask( 1 ) == SendResult::nobody ); // no such widget yet
    // A parcel waits for the widget: twice while it is not there, then at once.
    CHECK( ask( 4 ) == SendResult::pending && ask( 4 ) == SendResult::pending && plans.empty() );
    CHECK( app.stage.push<Flashing>() );
    platform.frame( app );
    platform.frame( app );
    CHECK( plans == "plan.plan." );
    CHECK( ask( 4 ) == SendResult::sent && plans == "plan.plan.plan." );
    CHECK( ask( 1 ) == SendResult::sent && flashed == "hello." );
    CHECK( ask( 2 ) == SendResult::sent && flashed == "leave." );
    CHECK( app.stage.top_name() == "landing" );
    CHECK( ask( 1 ) == SendResult::nobody ); // it went, and gave the name back

    // A service no one provides, asked for because of a tap: a pane says so.
    CHECK( ask( 3 ) == SendResult::nobody );
    CHECK( app.stage.panes() == 1 && app.stage.pane_open( "nobody_does" ) );
    CHECK( ask( 3 ) == SendResult::nobody && app.stage.panes() == 1 ); // one is enough
    CHECK( app.stage.back() );
    platform.frame( app );

    // Provided, and answered a frame later.
    std::optional<sq::messaging::Received> asked;
    {
        sq::Taken taken =
            app.stage.provide( page, ".md",
                               [&]( const sq::messaging::Received &received,
                                    const sq::messaging::ServiceRequest &request ) {
                                   CHECK( request.kind == ".md" && request.what == "/a" );
                                   asked = received.to_answer();
                               } );
        CHECK( taken );
        CHECK( ask( 3 ) == SendResult::sent && asked );
        CHECK( app.telegraph().answer( *asked, paged, "page one"sv ) == SendResult::sent );
        CHECK( comes_to_be( platform, app, scribed, "page one"sv ) );
        taken.keep();
    }
    CHECK( ask( 3 ) == SendResult::sent ); // kept
    CHECK( app.dispatcher().providers().size() == 1 );
    app.quit();
    app.dispose();
    CHECK( app.dispatcher().providers().empty() ); // for its launch
}

void the_clipboard_comes_and_goes()
{
    start = Start::no_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    CHECK( app.stage.clipboard() == nullptr );
    Clipboard clipboard;
    app.set_clipboard_service( &clipboard );
    CHECK( app.stage.clipboard() == &clipboard );
    CHECK( app.stage.clipboard()->set_text( "copied" ) && clipboard.held == "copied" );
    std::array<char, 8> out{};
    CHECK( app.stage.clipboard()->text( out ) == 6 );
    app.quit();
    app.dispose();
    CHECK( app.stage.clipboard() == nullptr );
}

void a_new_activity_forgets_the_old_one()
{
    // Quit, then opened again from the recent apps: the process lives on, the
    // activity that handed over its keyboard is gone. (The phone's SIGSEGV at
    // 0x28, pkg57: the Ui asked the old keyboard whether it was active.)
    start = Start::inline_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    Keyboard keyboard;
    app.set_text_input_service( &keyboard );
    CHECK( app.stage.push<Notes>() );
    tap_on( app, *widgets_of( app )->content()->child_at( 2 ) );
    CHECK( keyboard.asked == 1 );
    // Tapped again, focused already and the keyboard "active": asked again,
    // since it may have been put away (back) without the service knowing.
    tap_on( app, *widgets_of( app )->content()->child_at( 2 ) );
    CHECK( keyboard.asked == 2 );
    platform.frame( app );
    app.quit();
    app.dispose();
    keyboard.alive = false;
    reports.clear();
    Platform again( assets_directory() );
    again.open( app );
    again.frame( app );
    CHECK( app.stage.push<Notes>() );
    tap_on( app, *widgets_of( app )->content()->child_at( 2 ) );
    again.frame( app );
    // And the old activity's report is not called either: nothing was set.
    app.quit();
    app.dispose();
}

void back_tap_at_the_root_goes_to_the_background()
{
    start = Start::no_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    app.stage.replace( settings.layout ); // a root with a Back button
    CHECK( app.stage.depth() == 1 && app.stage.top() == &settings.layout );
    tap( app, "Back" );
    CHECK( app.stage.depth() == 1 );
    CHECK( !app.quit_requested() && app.take_background_request() );
    CHECK( !app.take_background_request() );
    app.quit();
    CHECK( app.quit_requested() );
    app.dispose();
    CHECK( !app.quit_requested() && app.stage.depth() == 0 );
}

struct Background final : sq::app::BackgroundService
{
        bool declared = true;
        bool running = false;
        int asked = 0;
        int stopped = 0;
        std::string title;
        std::string text;
        sq::app::NotificationState state = sq::app::NotificationState::on;
        int questions = 0;
        int settings = 0;
        [[nodiscard]] bool available() const noexcept override { return declared; }
        [[nodiscard]] sq::app::NotificationState notification() noexcept override { return state; }
        void ask_for_notification() noexcept override { ++questions; }
        void open_notification_settings() noexcept override { ++settings; }
        [[nodiscard]] std::string_view app_name() const noexcept override { return "Demo"; }
        bool keep_running( std::string_view t, std::string_view x ) override
        {
            ++asked;
            title = t;
            text = x;
            running = declared;
            return declared;
        }
        void stop_running() override
        {
            ++stopped;
            running = false;
        }
};

/// Running in the background (12.6): only with a service the app declared;
/// while it runs, a new launch (a swipe from the recent apps) comes back to
/// the running model instead of starting afresh; Exit in the notification
/// (QuitRequested) quits, and quitting stops it.
void keeps_running_in_the_background()
{
    start = Start::inline_model;
    // No service (a host build): nothing to keep running.
    {
        Platform platform( assets_directory() );
        sq::App &app = the_app;
        app.set_background_service( nullptr );
        platform.open( app );
        CHECK( !app.keep_running( { .title = "t", .text = "x" } ) && !app.keeps_running() );
        app.quit();
        app.dispose();
    }
    // A service the app did not declare: refused, nothing asked of it.
    Background background;
    background.declared = false;
    {
        Platform platform( assets_directory() );
        sq::App &app = the_app;
        app.set_background_service( &background );
        platform.open( app );
        CHECK( !app.keep_running( { .title = "t", .text = "x" } ) && background.asked == 0 );
        app.quit();
        app.dispose();
    }
    background.declared = true;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    app.set_background_service( &background );
    platform.open( app );
    const int mains_before = mains;
    const int made = counts.made;
    CHECK( app.keep_running( { .title = "demo", .text = "1 session" } ) );
    CHECK( background.running && background.title == "demo" && background.text == "1 session" );
    CHECK( app.keep_running( { .title = "demo", .text = "2 sessions" } ) );
    CHECK( background.text == "2 sessions" && app.keeps_running() );
    app.background();
    app.dispose(); // not a quit: the activity goes, the process stays

    // Swiped away and opened again: Android kept nothing, but the app keeps
    // running in the background: the same model, its screens as they were.
    Platform again( assets_directory() );
    app.set_background_service( &background );
    again.open( app );
    CHECK( mains == mains_before && counts.made == made );
    CHECK( background.running && background.stopped == 0 );

    // Stopped by the app: the next new launch starts afresh, as before 12.6.
    app.stop_running();
    CHECK( !background.running && background.stopped == 1 && !app.keeps_running() );
    app.dispose();
    Platform third( assets_directory() );
    third.open( app );
    CHECK( mains == mains_before + 1 && counts.made == made + 1 );

    // Exit in the notification: the platform sends QuitRequested; a quit
    // stops the service with the model.
    CHECK( app.keep_running( { .title = "demo", .text = "1 session" } ) );
    sq::app::Event exit;
    exit.type = sq::app::Event::Type::QuitRequested;
    app.handle_event( exit );
    CHECK( app.quit_requested() );
    app.dispose();
    CHECK( !background.running && background.stopped == 2 && !app.keeps_running() );
    app.set_background_service( nullptr );
}

/// Models go on by themselves, with squared's notification and no word of the
/// app's: through a closed window, and the Console's `app stop`.
void models_go_on()
{
    using State = sq::app::NotificationState;
    start = Start::goes_on;
    reports.clear();
    const std::string local = private_files( "goes_on" );
    Background background;
    sq::App &app = the_app;
    app.set_background_service( &background );
    const int made = Ends::made;
    const int gone = Ends::gone;
    const int mains_before = mains;
    {
        Platform platform( assets_directory(), local );
        platform.open( app );
        CHECK( app.models() == 2 && app.keeps_running() );
        CHECK( background.asked == 1 && background.title == "Demo" &&
               background.text == "Working in the background" );
        CHECK( app.telegraph().set( tally, std::int64_t{ 5 } ) == sq::messaging::SendResult::sent );
        CHECK( comes_to_be( platform, app, tally, 5 ) );
        app.background();
        app.closing(); // swiped from the recent apps
        app.dispose();
    }
    CHECK( app.models() == 1 && Ends::gone == gone + 1 && background.running );
    {
        // Opened again: squared_main runs, and its launch hands back Tally,
        // which still has its count; the other is a new one.
        app.set_background_service( &background );
        Platform platform( assets_directory(), local );
        platform.open( app );
        CHECK( mains == mains_before + 2 && app.models() == 2 );
        platform.frame( app );
        CHECK( app.telegraph().value( tally ) == 5 ); // known at once, and not from a save
        CHECK( app.telegraph().set( tally, std::int64_t{ 1 } ) == sq::messaging::SendResult::sent );
        CHECK( comes_to_be( platform, app, tally, 6 ) );
        CHECK( app.telegraph().set( ends, std::int64_t{ 1 } ) == sq::messaging::SendResult::sent );
        CHECK( comes_to_be( platform, app, ends, 1 ) ); // its thread has made it by now
        CHECK( Ends::made == made + 2 );

        // The Console's `app stop` and `app start`.
        app.stop();
        CHECK( app.models() == 1 && app.stage.depth() == 0 && background.running );
        platform.open( app );
        CHECK( mains == mains_before + 3 && app.models() == 2 );
        platform.frame( app );
        CHECK( app.telegraph().value( tally ) == 6 );
        CHECK( std::ranges::none_of( reports, []( const std::string &line ) {
            return line.starts_with( "app: launch" );
        } ) );

        // `models stop`: they save and end, and so does the notification.
        app.stop_models();
        CHECK( app.models() == 0 && !background.running && !app.keeps_running() );
        CHECK( app.stage.depth() == 1 );
        app.quit();
        app.dispose();
    }
    CHECK( Ends::made == Ends::gone + made - gone );

    // Exit with no window: what was not saved yet is, before they end.
    {
        app.set_background_service( &background );
        Platform platform( assets_directory(), local );
        platform.open( app );
        CHECK( comes_to_be( platform, app, tally, 6 ) ); // what `models stop` kept
        app.background();
        app.closing();
        app.dispose();
        app.exit();
        CHECK( app.models() == 0 && !background.running );
        CHECK( std::filesystem::exists( local + "/squared/notification.told" ) == false );
    }

    // Android has not asked yet: squared says why first, and the models go on
    // once the answer is yes.
    background.state = State::not_asked;
    {
        app.set_background_service( &background );
        Platform platform( assets_directory(), local );
        platform.open( app );
        CHECK( !app.keeps_running() && !background.running && background.questions == 0 );
        platform.frame( app );
        platform.frame( app );
        CHECK( app.stage.panes() == 1 && app.stage.pane_open( "squared_notification_ask" ) );
        tap( app, "Continue" );
        platform.frame( app );
        CHECK( background.questions == 1 && app.stage.panes() == 0 );
        background.state = State::on;
        app.resume(); // Android's question went away
        CHECK( app.keeps_running() && background.running );
        app.quit();
        app.dispose();
    }

    // Said no: told once what that means, and nothing goes on unseen.
    background.state = State::off;
    background.asked = 0;
    for( const int opening_number : { 1, 2 } ) {
        app.set_background_service( &background );
        Platform platform( assets_directory(), local );
        platform.open( app );
        platform.frame( app );
        platform.frame( app );
        CHECK( app.models() == 2 && !app.keeps_running() );
        CHECK( app.stage.panes() == ( opening_number == 1 ? 1U : 0U ) );
        if( opening_number == 1 ) {
            tap( app, "Open settings" );
            platform.frame( app );
            CHECK( background.settings == 1 && app.stage.panes() == 0 );
        }
        app.background();
        app.closing();
        CHECK( app.models() == 0 ); // with the window
        app.dispose();
    }
    CHECK( background.asked == 0 );

    // Turned on again in the settings: they go on, and a later no is told again.
    {
        app.set_background_service( &background );
        Platform platform( assets_directory(), local );
        platform.open( app );
        background.state = State::on;
        app.resume();
        CHECK( app.keeps_running() && background.running );
        background.state = State::off;
        app.resume();
        CHECK( !app.keeps_running() && !background.running );
        platform.frame( app );
        CHECK( app.stage.pane_open( "squared_notification_off" ) );
        // The app says that nothing goes on: no notification, no word of it.
        app.stop_running();
        background.state = State::on;
        app.resume();
        CHECK( !app.keeps_running() );
        app.quit();
        app.dispose();
    }
    app.set_background_service( nullptr );
}

/// Swiped away in the recent apps while the process lives on: the next
/// activity comes with nothing Android kept, a new launch, and starts fresh,
/// as after a quit. One Android made again keeps the run.
/// A finger, in pixels.
void finger( sq::App &app, sq::app::Event::Type type, std::int64_t id, float x, float y )
{
    sq::app::Event event;
    event.type = type;
    event.pointer_id = id;
    event.x = x;
    event.y = y;
    app.handle_event( event );
}

void a_pinch_zooms_the_ui()
{
    using Type = sq::app::Event::Type;
    const auto near = []( float a, float b ) { return std::abs( a - b ) < 0.01F; };
    start = Start::inline_model;
    reports.clear();
    const std::string local = private_files( "zoom" );
    const std::string kept = local + "/squared/zoom";
    std::filesystem::create_directories( local + "/squared" );
    write_file( kept, "150\n" ); // the last run's
    sq::detail::StageProbe::forget_zoom( the_app.stage );
    Platform platform( assets_directory(), local );
    sq::App &app = the_app;
    platform.open( app );
    platform.frame( app );
    CHECK( app.stage.zoom() == 150 && app.stage.pinch_zooms() );
    CHECK( app.stage.pixels_per_unit() == 1080.0F / 480.0F ); // the short side is 480 units

    // Two fingers 400 pixels apart; a little nearer or further is not a zoom
    // (the slop is 27 pixels of 1,080).
    finger( app, Type::PointerDown, 1, 300.0F, 1000.0F );
    finger( app, Type::PointerDown, 2, 700.0F, 1000.0F );
    finger( app, Type::PointerMove, 2, 720.0F, 1000.0F );
    platform.frame( app );
    CHECK( app.stage.zoom() == 150 && !sq::detail::StageProbe::layout_due( app.stage ) );
    // Past the slop: the scale counts from 460 pixels. 1.2 times that is 180%.
    finger( app, Type::PointerMove, 2, 760.0F, 1000.0F );
    CHECK( app.stage.zoom() == 150 );
    finger( app, Type::PointerMove, 2, 852.0F, 1000.0F );
    CHECK( app.stage.zoom() == 180 && sq::detail::StageProbe::layout_due( app.stage ) );
    CHECK( app.stage.pixels_per_unit() == 1080.0F / 400.0F );
    platform.frame( app ); // laid out once
    CHECK( !sq::detail::StageProbe::layout_due( app.stage ) );
    finger( app, Type::PointerMove, 1, 296.0F, 1000.0F ); // 1.21: still the 180 step
    CHECK( app.stage.zoom() == 180 && !sq::detail::StageProbe::layout_due( app.stage ) );
    CHECK( !std::filesystem::exists( kept ) || read_file( kept ) == "150\n" ); // kept as they lift
    finger( app, Type::PointerUp, 1, 296.0F, 1000.0F );
    CHECK( read_file( kept ) == "180\n" );
    // The finger left drags nothing, and zooms nothing.
    finger( app, Type::PointerMove, 2, 1000.0F, 1000.0F );
    CHECK( app.stage.zoom() == 180 );
    finger( app, Type::PointerUp, 2, 1000.0F, 1000.0F );

    // Two fingers down and up again, never pinched, where no widget takes
    // it: the app's tap (1.33.0), told where; the zoom as it was. A pinch
    // is no tap.
    struct Tapped
    {
            int count = 0;
            float x = 0.0F;
    } tapped;
    app.stage.set_on_two_finger_tap( [&tapped]( float x, float ) {
        auto &t = tapped;
        ++t.count;
        t.x = x;
    } );
    finger( app, Type::PointerDown, 1, 300.0F, 1000.0F );
    finger( app, Type::PointerDown, 2, 700.0F, 1000.0F );
    finger( app, Type::PointerUp, 1, 300.0F, 1000.0F );
    finger( app, Type::PointerUp, 2, 700.0F, 1000.0F );
    CHECK( tapped.count == 1 && near( tapped.x, 500.0F * 400.0F / 1080.0F ) );
    CHECK( app.stage.zoom() == 180 );
    finger( app, Type::PointerDown, 1, 300.0F, 1000.0F );
    finger( app, Type::PointerDown, 2, 700.0F, 1000.0F );
    finger( app, Type::PointerMove, 2, 800.0F, 1000.0F ); // past the slop: zooming
    finger( app, Type::PointerMove, 2, 900.0F, 1000.0F );
    finger( app, Type::PointerUp, 1, 300.0F, 1000.0F );
    finger( app, Type::PointerUp, 2, 900.0F, 1000.0F );
    CHECK( tapped.count == 1 && app.stage.zoom() != 180 );
    app.stage.set_on_two_finger_tap( nullptr );

    // Set by the app: to the range, to a step, kept.
    app.stage.set_zoom( 103 );
    CHECK( app.stage.zoom() == 105 && read_file( kept ) == "105\n" );
    app.stage.set_zoom( 1000 );
    CHECK( app.stage.zoom() == sq::Stage::most_zoom );
    app.stage.set_zoom( 0 );
    CHECK( app.stage.zoom() == 50 );
    app.stage.set_zoom( 100 );
    CHECK( app.stage.zoom() == 100 && read_file( kept ) == "100\n" );

    // The range (Settings' Least and Most): the wrong way round is swapped,
    // each kept within the hard limits; set_zoom and a pinch keep to it; a
    // zoom outside a new range is brought in and kept.
    app.stage.set_zoom_range( 200, 80 );
    CHECK( app.stage.zoom_least() == 80 && app.stage.zoom_most() == 200 &&
           app.stage.zoom() == 100 );
    app.stage.set_zoom( 250 );
    CHECK( app.stage.zoom() == 200 && read_file( kept ) == "200\n" );
    app.stage.set_zoom_range( 10, 1000 );
    CHECK( app.stage.zoom_least() == sq::Stage::least_zoom &&
           app.stage.zoom_most() == sq::Stage::most_zoom );
    app.stage.set_zoom_range( 101, 148 ); // to the nearest step
    CHECK( app.stage.zoom_least() == 100 && app.stage.zoom_most() == 150 );
    CHECK( app.stage.zoom() == 150 && read_file( kept ) == "150\n" );
    app.stage.set_zoom( 100 );
    app.stage.set_zoom_range( 100, 120 );
    platform.frame( app );
    // The font is baked at the window's pixels to a unit, and again at a new
    // zoom, so text stays sharp with no restart; not while a pinch moves.
    // Some glyphs a frame: the app does not sleep until it is done.
    const auto bake = [&] {
        int frames = 0;
        while(
            !near( sq::detail::StageProbe::baked_at( app.stage ), app.stage.pixels_per_unit() ) ) {
            CHECK( app.idle_wait() == std::chrono::nanoseconds::zero() );
            platform.frame( app );
            CHECK( ++frames < 1000 );
        }
        return frames;
    };
    static_cast<void>( bake() ); // the zooms above
    const float at_100 = sq::detail::StageProbe::baked_at( app.stage );
    CHECK( at_100 > 0.0F && near( at_100, app.stage.pixels_per_unit() ) );
    finger( app, Type::PointerDown, 1, 300.0F, 1000.0F );
    finger( app, Type::PointerDown, 2, 700.0F, 1000.0F );
    finger( app, Type::PointerMove, 2, 760.0F, 1000.0F );  // past the slop: from 460
    finger( app, Type::PointerMove, 2, 1220.0F, 1000.0F ); // twice: 200%, kept to 120
    CHECK( app.stage.zoom() == 120 );
    platform.frame( app );
    CHECK( sq::detail::StageProbe::baked_at( app.stage ) == at_100 );
    finger( app, Type::PointerUp, 2, 1220.0F, 1000.0F );
    finger( app, Type::PointerUp, 1, 300.0F, 1000.0F );
    CHECK( read_file( kept ) == "120\n" );
    // No frame waits for all of it (sqterm stopped for 1.5 s, 2027-01-01).
    platform.frame( app );
    CHECK( sq::detail::StageProbe::baked_at( app.stage ) == at_100 );
    CHECK( bake() > 0 );
    CHECK( near( sq::detail::StageProbe::baked_at( app.stage ), at_100 * 1.2F ) );
    app.stage.set_zoom_range( sq::Stage::least_zoom, sq::Stage::most_zoom );
    // A new size while one is being baked: the last one is what is made.
    app.stage.set_zoom( 150 );
    platform.frame( app );
    app.stage.set_zoom( 100 );
    platform.frame( app );
    CHECK( bake() > 0 && near( sq::detail::StageProbe::baked_at( app.stage ), at_100 ) );
    // Back at the size it has before that is done: nothing left to do.
    app.stage.set_zoom( 150 );
    platform.frame( app );
    app.stage.set_zoom( 100 );
    platform.frame( app );
    CHECK( bake() == 0 );

    // A widget that takes the pinch gets it, and the UI is not zoomed. Its
    // first finger's press is cancelled: nothing under it is clicked.
    CHECK( app.stage.push<Pinchy>() );
    platform.frame( app );
    sq::gui::Widget *root = widgets_of( app )->content();
    sq::gui::Actor *pincher = root->child_at( 0 );
    float x = 0.0F;
    float y = 0.0F;
    stage_position( *pincher, x, y );
    const float ppu = app.stage.pixels_per_unit();
    const float left = ( x + 100.0F ) * ppu;
    const float middle = ( y + 200.0F ) * ppu;
    pinches = {};
    finger( app, Type::PointerDown, 7, left, middle );
    CHECK( pinches.pressed == 1 );
    finger( app, Type::PointerDown, 8, left + 200.0F * ppu, middle );
    CHECK( pinches.cancelled == 1 && pinches.begins == 1 && near( pinches.x, 200.0F ) );
    finger( app, Type::PointerMove, 8, left + 300.0F * ppu, middle ); // past the slop
    finger( app, Type::PointerMove, 8, left + 600.0F * ppu, middle ); // twice as far
    CHECK( pinches.changes == 1 && near( pinches.scale, 2.0F ) && app.stage.zoom() == 100 );
    finger( app, Type::PointerUp, 8, -1.0e6F, -1.0e6F ); // as the Console releases it
    CHECK( pinches.ends == 1 && near( pinches.scale, 2.0F ) && near( pinches.x, 400.0F ) );
    // The finger left reaches nothing until it is up.
    finger( app, Type::PointerMove, 7, left + 50.0F, middle );
    finger( app, Type::PointerUp, 7, left + 50.0F, middle );
    CHECK( pinches.pressed == 1 && pinches.others == 0 && read_file( kept ) == "100\n" );

    // The app paused mid-pinch (the fingers' ups may never come): the pinch
    // ends, and the next finger is a touch again, not a pinch's second.
    pinches = {};
    finger( app, Type::PointerDown, 7, left, middle );
    finger( app, Type::PointerDown, 8, left + 200.0F * ppu, middle );
    CHECK( pinches.begins == 1 );
    sq::app::Event pause;
    pause.type = Type::Pause;
    app.handle_event( pause );
    CHECK( pinches.ends == 1 );
    finger( app, Type::PointerDown, 9, left, middle );
    finger( app, Type::PointerUp, 9, left, middle );
    CHECK( pinches.pressed == 2 && pinches.begins == 1 && pinches.others == 1 );

    // A first finger on what keeps its fingers (two pads at once): the
    // second is a press of its own, no pinch, nothing cancelled.
    pinches = {};
    pinches.keep = true;
    finger( app, Type::PointerDown, 7, left, middle );
    finger( app, Type::PointerDown, 8, left + 200.0F * ppu, middle );
    CHECK( pinches.pressed == 2 && pinches.begins == 0 && pinches.cancelled == 0 );
    finger( app, Type::PointerMove, 8, left + 250.0F * ppu, middle );
    finger( app, Type::PointerUp, 8, left + 250.0F * ppu, middle );
    finger( app, Type::PointerUp, 7, left, middle );
    CHECK( pinches.others == 3 && pinches.begins == 0 && app.stage.zoom() == 100 );
    // The first finger where it does not keep them (its right half): a pinch.
    pinches = {};
    pinches.keep = true;
    finger( app, Type::PointerDown, 7, left + 250.0F * ppu, middle );
    finger( app, Type::PointerDown, 8, left + 280.0F * ppu, middle );
    CHECK( pinches.begins == 1 && pinches.cancelled == 1 );
    finger( app, Type::PointerUp, 8, left + 280.0F * ppu, middle );
    finger( app, Type::PointerUp, 7, left + 250.0F * ppu, middle );

    // One that leaves it: the UI zooms, as over anything else.
    pinches = {};
    pinches.take = false;
    finger( app, Type::PointerDown, 7, left, middle );
    finger( app, Type::PointerDown, 8, left + 200.0F * ppu, middle );
    finger( app, Type::PointerMove, 8, left + 300.0F * ppu, middle );
    finger( app, Type::PointerMove, 8, left + 600.0F * ppu, middle );
    CHECK( pinches.begins == 1 && pinches.changes == 0 && app.stage.zoom() == 200 );
    finger( app, Type::PointerUp, 8, left + 600.0F * ppu, middle );
    finger( app, Type::PointerUp, 7, left, middle );
    CHECK( read_file( kept ) == "200\n" );
    app.stage.set_zoom( 100 );
    platform.frame( app );

    // Off (a game's canvas): both fingers are touches, and nothing zooms.
    app.stage.pinch_zoom( false );
    pinches = {};
    pinches.take = false;
    finger( app, Type::PointerDown, 7, left, middle );
    finger( app, Type::PointerDown, 8, left + 200.0F * ppu, middle );
    finger( app, Type::PointerMove, 8, left + 600.0F * ppu, middle );
    CHECK( pinches.pressed == 2 && pinches.begins == 0 && app.stage.zoom() == 100 );
    finger( app, Type::PointerUp, 8, left + 600.0F * ppu, middle );
    finger( app, Type::PointerUp, 7, left, middle );
    app.stage.pinch_zoom( true );

    // Turned off mid-pinch (Settings changed it while two fingers were
    // down): the pinch ends with the zoom it reached, kept, and its fingers
    // reach nothing until they are lifted; then a finger is a touch.
    pinches = {};
    pinches.take = false;
    finger( app, Type::PointerDown, 7, left, middle );
    finger( app, Type::PointerDown, 8, left + 200.0F * ppu, middle );
    finger( app, Type::PointerMove, 8, left + 300.0F * ppu, middle ); // past the slop: from 300
    finger( app, Type::PointerMove, 8, left + 450.0F * ppu, middle ); // 1.5 times: 150%
    CHECK( app.stage.zoom() == 150 && pinches.pressed == 1 && pinches.cancelled == 1 );
    app.stage.pinch_zoom( false );
    CHECK( !app.stage.pinch_zooms() && read_file( kept ) == "150\n" );
    finger( app, Type::PointerMove, 8, left + 600.0F * ppu, middle );
    finger( app, Type::PointerUp, 8, left + 600.0F * ppu, middle );
    finger( app, Type::PointerUp, 7, left, middle );
    CHECK( app.stage.zoom() == 150 && pinches.pressed == 1 && pinches.others == 0 );
    app.stage.set_zoom( 100 );
    platform.frame( app );
    finger( app, Type::PointerDown, 9, left, middle );
    finger( app, Type::PointerUp, 9, left, middle );
    CHECK( pinches.pressed == 2 );
    app.stage.pinch_zoom( true );

    // Two fingers that land and lift, and the Back button under the first is
    // not tapped; a tap after is.
    sq::gui::Button *back = button( app, "Back" );
    CHECK( back != nullptr );
    stage_position( *back, x, y );
    const float bx = ( x + back->width() * 0.5F ) * ppu;
    const float by = ( y + back->height() * 0.5F ) * ppu;
    finger( app, Type::PointerDown, 3, bx, by );
    finger( app, Type::PointerDown, 4, bx + 300.0F, by - 600.0F );
    finger( app, Type::PointerUp, 3, bx, by );
    finger( app, Type::PointerUp, 4, bx + 300.0F, by - 600.0F );
    CHECK( app.stage.showing<Pinchy>() );
    finger( app, Type::PointerDown, 3, bx, by );
    finger( app, Type::PointerUp, 3, bx, by );
    CHECK( !app.stage.showing<Pinchy>() );

    // A window made again (a new activity) keeps the zoom; a new process reads it.
    app.stage.set_zoom( 125 );
    app.dispose();
    sq::detail::StageProbe::forget_zoom( app.stage );
    Platform again( assets_directory(), local );
    again.open( app );
    CHECK( app.stage.zoom() == 125 );
    app.stage.set_zoom( 100 );
    app.quit();
    app.dispose();
    std::filesystem::remove_all( local );
}

/// What at_end's hook saw, in order.
std::vector<sq::Ending> endings;
void note_end( void *context, sq::Ending ending ) noexcept
{
    static_cast<void>( context );
    endings.push_back( ending );
}
void other_end( void * /*context*/, sq::Ending /*ending*/ ) noexcept
{}

/// Three lifetimes (app.cppm, Ending): an activity's end and a launch's are
/// told; a pane closed by Back is no longer open; a name nothing registered
/// is counted.
void ends_are_told()
{
    start = Start::inline_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    endings.clear();
    int context = 0;
    CHECK( app.at_end( &note_end, &context ) );
    CHECK( app.at_end( &note_end, &context ) ); // squared_main again: a no-op
    CHECK( app.at_end( &other_end, nullptr ) );

    // A pane is open until Back closes it, before and after the frame.
    CHECK( !app.stage.pane_open( "ask" ) );
    CHECK( app.stage.open<Ask>() );
    CHECK( app.stage.pane_open( "ask" ) && !app.stage.pane_open( "titled" ) );
    platform.frame( app );
    CHECK( app.stage.pane_open( "ask" ) );
    press_back( app );
    CHECK( !app.stage.pane_open( "ask" ) );
    platform.frame( app );
    CHECK( !app.stage.pane_open( "ask" ) && app.stage.panes() == 0 );

    // A tap to a name nothing registered is counted, as well as said.
    const std::size_t missing = app.stage.missing_names();
    tap( app, "Nowhere" );
    CHECK( app.stage.missing_names() == missing + 1 );

    // An activity ends (a rotation): only the activity is told.
    const std::vector<std::byte> kept = kept_for_android( app );
    app.dispose();
    CHECK( endings.size() == 1 && endings[0] == sq::Ending::activity );
    Platform again( assets_directory() );
    again.open( app, kept );

    // A quit: the launch, while its screens are there, then the activity.
    endings.clear();
    app.quit();
    app.dispose();
    CHECK( endings.size() == 2 && endings[0] == sq::Ending::launch &&
           endings[1] == sq::Ending::activity );

    // Kept for the process: the next launch tells it again, until dropped.
    Platform third( assets_directory() );
    third.open( app );
    endings.clear();
    app.drop_at_end( &note_end, &context );
    app.quit();
    app.dispose();
    CHECK( endings.empty() );
    app.drop_at_end( &other_end, nullptr );
}

void a_swipe_starts_fresh()
{
    start = Start::inline_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    const int mains_before = mains;
    const int made = counts.made;
    platform.frame( app );
    CHECK( app.stage.push( settings.layout ) );
    const int saves = counts.saves;
    app.background(); // the model saves as the app leaves the screen
    CHECK( counts.saves == saves + 1 );
    const std::vector<std::byte> kept = kept_for_android( app );
    CHECK( text_of( kept ).starts_with( "squared app 1\nsquared screens 1\nscreen landing" ) );
    app.dispose(); // not a quit: the activity goes, the process and the model stay
    CHECK( app.running() );

    // A new launch: nothing kept. squared_main again, a new model, the first screen.
    Platform again( assets_directory() );
    again.open( app );
    CHECK( mains == mains_before + 1 && counts.made == made + 1 );
    CHECK( app.stage.depth() == 1 && app.stage.top() == &landing.layout );
    CHECK( counts.saves == saves + 1 ); // the old model stopped with nothing more to save

    // An activity Android made again: the same run, the same stack.
    CHECK( app.stage.push( settings.layout ) );
    const std::vector<std::byte> again_kept = kept_for_android( app );
    app.dispose();
    Platform third( assets_directory() );
    third.open( app, again_kept );
    CHECK( mains == mains_before + 1 && counts.made == made + 1 );
    CHECK( app.stage.depth() == 2 );

    // With no screens kept, the first line alone still keeps the run.
    app.stage.keep_screens( false );
    const std::vector<std::byte> header = kept_for_android( app );
    CHECK( text_of( header ) == "squared app 1\n" );
    app.dispose();
    Platform fourth( assets_directory() );
    fourth.open( app, header );
    CHECK( counts.made == made + 1 && app.stage.depth() == 2 );
    app.stage.keep_screens( true );
    app.quit();
    app.dispose();
}

/// Showing a list, and values that grow as they come, allocate when a
/// screen is built, never in a frame (7.8: hello's two sites, pkg58's run).
void frames_after_a_build_allocate_nothing()
{
    start = Start::inline_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    const auto frames = [&]( int count ) {
        for( int i = 0; i < count; ++i ) {
            sq::dev::frame_begin();
            platform.frame( app );
            const sq::dev::FrameAllocations made = sq::dev::frame_end();
            CHECK( made.count == 0 );
        }
    };
    // A list in a pane, then on a screen: sized when built, not in a frame.
    CHECK( app.stage.open<ShelfPane>() );
    frames( 30 );
    sq::gui::Actor *in_pane = window( app, 0 ).content_table().child_at( 0 );
    sq::gui::List &pane_list = *sq::gui::actor_cast<sq::gui::List>( in_pane );
    const std::size_t first = pane_list.slot_showing( 0 ); // its row is the label itself
    CHECK( first < pane_list.rows_built() );
    const sq::gui::Actor *cell = pane_list.table( first ).child_at( 0 );
    const auto *title = static_cast<const sq::gui::Label *>( cell );
    CHECK( title != nullptr && title->text() == "book 1" );
    CHECK( app.stage.close() );
    CHECK( app.stage.push<Shelf>() ); // a list of 1,000 books
    frames( 30 );
    // A value that comes longer than any text this window has laid out (14
    // characters, within a string's own room): the painter has room for it.
    CHECK( app.stage.back() );
    CHECK( app.stage.push<Bound>() );
    frames( 3 );
    const std::string_view longer = "abcdefghijklmn";
    CHECK( app.telegraph().set( player, longer ) == sq::messaging::SendResult::sent );
    frames( 5 );
    CHECK( app.telegraph().value( player ) == longer );
    app.quit();
    app.dispose();
}

void no_skin_draws_red()
{
    start = Start::no_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    reports.clear();
    // A skin that is not there: an embedded file system with nothing in it.
    sq::files::EmbeddedFileSystem nothing( {} );
    sq::detail::StageProbe::read_skin_from( app.stage, &nothing );
    platform.open( app );
    CHECK( app.stage.failed() );
    CHECK( reported( "stage: the skin did not load: skins/default/skin/uiskin.atlas" ) );
    CHECK( widgets_of( app ) == nullptr );
    CHECK( app.stage.depth() == 1 ); // the stack is kept: a window with the skin builds it
    platform.frame( app );
    press_back( app );
    CHECK( !app.quit_requested() );
    app.quit();
    app.dispose();
    sq::detail::StageProbe::read_skin_from( app.stage, nullptr );
}

/// Reduce motion: asked before a window, the window's skin has it; asked
/// after, it changes at once.
void reduced_motion_reaches_the_skin()
{
    start = Start::no_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    app.stage.set_reduce_motion( true );
    platform.open( app );
    CHECK( app.stage.reduces_motion() && widgets_of( app ) != nullptr &&
           widgets_of( app )->skin().reduce_motion );
    app.stage.set_reduce_motion( false );
    CHECK( !widgets_of( app )->skin().reduce_motion );
    app.quit();
    app.dispose();
}

/// The compiled-in skin is its files, byte for byte, and all of them.
void the_skin_is_its_files()
{
    const std::span<const sq::files::EmbeddedFile> table = sq::detail::default_skin();
    CHECK( table.size() == 5 );
    constexpr std::string_view under = "skins/default/skin/";
    for( const sq::files::EmbeddedFile &file : table ) {
        CHECK( file.path.starts_with( under ) );
        const std::string name( file.path.substr( under.size() ) );
        std::ifstream in( std::string( STAGE_SKIN_DIR ) + "/" + name, std::ios::binary );
        CHECK( in.good() );
        std::ostringstream read;
        read << in.rdbuf();
        const std::string bytes = read.str();
        CHECK( bytes.size() == file.bytes.size() );
        for( std::size_t i = 0; i < bytes.size(); ++i ) {
            CHECK( static_cast<unsigned char>( bytes[i] ) == file.bytes[i] );
        }
    }
    for( const char *name : { "default.fnt", "uiskin.atlas", "uiskin.json", "uiskin.png" } ) {
        CHECK( std::ifstream( std::string( STAGE_SKIN_DIR ) + "/" + name ).good() );
    }
}

void a_bad_layout_is_said()
{
    // A tap that is not one, hand-made: check() refuses it, nothing builds.
    broken.nodes[0] = sq::gui::LayoutNode{ .tap = 1, .type = sq::gui::NodeType::button };
    broken.text = { '\0', 'j', 'u', 'm', 'p', '\0' };
    broken.layout = sq::gui::Layout( "broken", sq::gui::LayoutKind::screen,
                                     std::span( broken.nodes ).first( 1 ),
                                     std::string_view( broken.text.data(), 6 ) );
    start = Start::broken_layout;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    reports.clear();
    platform.open( app );
    CHECK( reported( "stage: broken: " ) );
    CHECK( widgets_of( app )->content()->child_count() == 0 );
    platform.frame( app );
    app.quit();
    app.dispose();
}

} // namespace

/// A still screen draws nothing and the loop may sleep until something
/// happens; a change draws, then one frame more; a model on the UI thread
/// keeps the frames coming, since it runs in them.
/// Navigation a widget asks for in its act() waits for the end of the
/// frame's update, as one asked for in a tap does: going at once freed the
/// screen, the widget acting with it (sqgame's play view, Dec 24 2026, under
/// AddressSanitizer).
void navigation_from_act_waits()
{
    start = Start::no_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    platform.frame( app );
    CHECK( app.stage.push<Leaving>() );
    platform.frame( app );
    CHECK( app.stage.top_name() == "leaving" );
    leave_in_act = true;
    platform.frame( app );
    CHECK( seen_in_act == "leaving" ); // still there while it acted
    CHECK( acts_after_leaving == 1 );
    CHECK( app.stage.top_name() == "about" ); // then gone, after the update
    platform.frame( app );
    std::printf( "stage_test: a navigation from act() waits for the update's end\n" );
}

void an_idle_screen_sleeps()
{
    using std::chrono::nanoseconds;
    start = Start::no_model;
    Platform platform( assets_directory() );
    sq::App &app = the_app;
    platform.open( app );
    // As the template's frame: update, then render only what needs it.
    const auto drawn = [&] {
        app.update( std::chrono::milliseconds( 16 ) );
        const bool needed = app.needs_render();
        if( needed ) {
            app.render( platform.graphics );
        }
        return needed;
    };
    CHECK( drawn() );
    int settling = 0;
    while( drawn() && settling < 10 ) {
        ++settling;
    }
    CHECK( settling < 10 );
    // An idle second: before, all 60 frames were drawn and swapped.
    int frames = 0;
    for( int i = 0; i < 60; ++i ) {
        frames += drawn() ? 1 : 0;
    }
    CHECK( frames == 0 );
    std::printf( "stage_test: an idle second draws %d of 60 frames\n", frames );
    CHECK( app.idle_wait() == nanoseconds::max() );
    app.woke();
    // Drawn over (a console, a new surface): all of it once; one more frame
    // follows a frame that drew, and draws nothing new.
    app.redraw_all();
    CHECK( drawn() );
    CHECK( app.idle_wait() == nanoseconds::zero() );
    CHECK( !drawn() );
    CHECK( app.idle_wait() == nanoseconds::max() );
    app.woke();
    app.quit();
    app.dispose();

    start = Start::inline_model;
    Platform inline_platform( assets_directory() );
    inline_platform.open( app );
    for( int i = 0; i < 5; ++i ) {
        inline_platform.frame( app );
    }
    CHECK( app.idle_wait() == nanoseconds::zero() );
    app.quit();
    app.dispose();
}

int main()
{
    the_skin_is_its_files();
    write_layouts();
    starts_and_navigates();
    model_on_its_thread();
    cpp_screens();
    panes();
    bound_values();
    bound_choices();
    back_closes_a_popup_first();
    bound_numbers();
    bound_lists();
    rotation_lays_out_once();
    size_classes_follow_the_density();
    drawer_tags_stand_clear_of_gestures();
    kept_beneath_the_top();
    kept_after_the_process();
    several_models();
    names_of_screens_and_services();
    the_clipboard_comes_and_goes();
    a_new_activity_forgets_the_old_one();
    back_tap_at_the_root_goes_to_the_background();
    a_swipe_starts_fresh();
    ends_are_told();
    keeps_running_in_the_background();
    models_go_on();
    a_pinch_zooms_the_ui();
    frames_after_a_build_allocate_nothing();
    navigation_from_act_waits();
    an_idle_screen_sleeps();
    reduced_motion_reaches_the_skin();
    no_skin_draws_red();
    a_bad_layout_is_said();
    std::printf( "stage_test: ok (%zu lines reported; sizeof(App) %zu)\n", reports.size(),
                 sizeof( sq::App ) );
    return 0;
}
