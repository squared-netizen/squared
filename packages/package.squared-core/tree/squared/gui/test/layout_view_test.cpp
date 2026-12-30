// LayoutView: a layout shown as its widgets for an editor. Every node's
// widget known, a touch selecting the node under it instead of acting (a
// button's tap sends nothing), a list's rows selecting the list, the outline
// drawn over the selected node, custom types made by the caller's hook, the
// camera (a drag pans, a pinch zooms, a phone's screen fitted), the pointer,
// and a layout that fails its check showing nothing. With it what an editor
// steers it with: ScaledPainter, Joystick (a rate, and a pad) and TrackPad;
// and SwipeKey, a game's key that is nine keys.

#include <stdio.h>

import sq.gui;
import sq.messaging;

import std;

using namespace sq::gui;
using sq::messaging::do_;
using sq::messaging::Key;
using sq::messaging::state;
using sq::messaging::with_uid;

namespace
{

// A test fails loudly, with its line, in any build.
#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "layout_view_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );       \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

inline constexpr Key<void, do_> game_start{ "game.start" };
inline constexpr Key<std::string_view, state, with_uid> item_name{ "item.name" };
inline constexpr Key<std::int64_t, state, with_uid> inventory{ "inventory" };

/// Text 8 units a character, 16 high; the outlines drawn.
class Recording final : public Painter
{
    public:
        std::vector<Rectangle> strokes;
        std::vector<float> thicknesses;
        std::vector<Rectangle> fills;
        std::vector<Rectangle> clips;
        struct Text
        {
                std::string text;
                float x;
                float y;
        };
        std::vector<Text> texts;

        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &rectangle, sq::graphics::Color ) override
        {
            fills.push_back( rectangle );
        }
        void stroke_rectangle( const Rectangle &rectangle, sq::graphics::Color,
                               float thickness ) override
        {
            strokes.push_back( rectangle );
            thicknesses.push_back( thickness );
        }
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view text, float x, float y, sq::graphics::Color ) override
        {
            texts.push_back( { std::string( text ), x, y } );
        }
        void push_clip( const Rectangle &rectangle ) override { clips.push_back( rectangle ); }
        void pop_clip() override {}
};

struct Scratch
{
        std::array<LayoutNode, 32> nodes{};
        std::array<char, 512> text{};
        std::array<float, 16> numbers{};
};

/// The middle of a rectangle.
struct Point
{
        float x;
        float y;
};
[[nodiscard]] Point middle( Rectangle at )
{
    return { at.x + ( at.width / 2.0F ), at.y + ( at.height / 2.0F ) };
}

[[nodiscard]] bool same( Rectangle a, Rectangle b )
{
    return std::fabs( a.x - b.x ) < 0.01F && std::fabs( a.y - b.y ) < 0.01F &&
           std::fabs( a.width - b.width ) < 0.01F && std::fabs( a.height - b.height ) < 0.01F;
}

struct Told
{
        int times = 0;
        std::size_t node = LayoutView::none;
};

void told( void *context, std::size_t node ) noexcept
{
    auto &seen = *static_cast<Told *>( context );
    ++seen.times;
    seen.node = node;
}

std::unique_ptr<Widget> make_dial( void *context, std::string_view name )
{
    ++*static_cast<int *>( context );
    if( name != "dial" ) {
        return nullptr;
    }
    return std::make_unique<Label>( "dial" );
}

[[nodiscard]] bool near( float a, float b )
{
    return std::fabs( a - b ) < 0.01F;
}

/// A painter wrapped, moved by (10, 20) and twice the size.
void scales_what_it_paints()
{
    Recording target;
    ScaledPainter through( target );
    through.set_transform( 10.0F, 20.0F, 2.0F );
    through.fill_rectangle( { 1.0F, 2.0F, 3.0F, 4.0F }, sq::graphics::Color::white() );
    CHECK( same( target.fills.back(), { 12.0F, 24.0F, 6.0F, 8.0F } ) );
    through.stroke_rectangle( { 0.0F, 0.0F, 5.0F, 5.0F }, sq::graphics::Color::white(), 1.5F );
    CHECK( same( target.strokes.back(), { 10.0F, 20.0F, 10.0F, 10.0F } ) &&
           near( target.thicknesses.back(), 3.0F ) );
    through.push_clip( { 5.0F, 5.0F, 1.0F, 1.0F } );
    CHECK( same( target.clips.back(), { 20.0F, 30.0F, 2.0F, 2.0F } ) );
    // Measured as laid out, unscaled; drawn where it lands (no bitmap font
    // here, so only moved).
    CHECK( near( through.measure_text( "abc" ).width, 24.0F ) );
    through.draw_text( "abc", 3.0F, 4.0F, sq::graphics::Color::white() );
    CHECK( target.texts.back().text == "abc" && near( target.texts.back().x, 16.0F ) &&
           near( target.texts.back().y, 28.0F ) );
    CHECK( through.default_font() == nullptr );
    // A scale that is no scale is ignored.
    through.set_transform( 0.0F, 0.0F, 0.0F );
    CHECK( near( through.scale(), 2.0F ) );
}

struct HeldSeen
{
        int times = 0;
        float x = 0.0F;
        float y = 0.0F;
        double seconds = 0.0;
};

void held( void *context, float x, float y, double seconds ) noexcept
{
    auto &seen = *static_cast<HeldSeen *>( context );
    ++seen.times;
    seen.x = x;
    seen.y = y;
    seen.seconds = seconds;
}

/// A joystick filling a 400 x 600 screen: its centre (200, 300), its knob
/// 160 across, so 120 of travel.
void joystick_is_a_rate()
{
    Ui ui( 400.0F, 600.0F );
    Recording painter;
    auto made = std::make_unique<Joystick>();
    Joystick &stick = *made;
    ui.set_content( std::move( made ) );
    ui.layout( painter );
    HeldSeen seen;
    stick.set_on_held( held, &seen );

    // Pushed all the way right: 1, told each frame for as long as it is held.
    CHECK( ui.pointer( PointerAction::down, 320.0F, 300.0F ) );
    CHECK( stick.held() && near( stick.knob_x(), 1.0F ) && near( stick.knob_y(), 0.0F ) );
    stick.act( 0.5 );
    CHECK( seen.times == 1 && near( seen.x, 1.0F ) && seen.seconds == 0.5 );
    // Further than its travel, diagonally: kept on the unit circle.
    CHECK( ui.pointer( PointerAction::move, 500.0F, 500.0F ) );
    CHECK( near( std::hypot( stick.knob_x(), stick.knob_y() ), 1.0F ) && stick.knob_y() > 0.0F );
    // In the dead zone: nothing, though held.
    CHECK( ui.pointer( PointerAction::move, 205.0F, 300.0F ) );
    CHECK( stick.knob_x() == 0.0F );
    stick.act( 0.5 );
    CHECK( seen.times == 1 );
    // Let go: back to the centre, and nothing told.
    CHECK( ui.pointer( PointerAction::move, 260.0F, 300.0F ) );
    CHECK( near( stick.knob_x(), 0.5F ) );
    CHECK( ui.pointer( PointerAction::up, 260.0F, 300.0F ) );
    CHECK( !stick.held() && stick.knob_x() == 0.0F );
    stick.act( 0.5 );
    CHECK( seen.times == 1 );

    // Motion reduced: told in steps, at once with a step's worth, then each
    // step with the time since; nothing between.
    ui.skin().reduce_motion = true;
    ui.content()->invalidate_tree(); // as the Stage does
    ui.layout( painter );
    CHECK( ui.pointer( PointerAction::down, 320.0F, 300.0F ) );
    stick.act( 0.016 );
    CHECK( seen.times == 2 && seen.seconds == Joystick::reduced_step );
    stick.act( 0.2 );
    CHECK( seen.times == 2 );
    stick.act( 0.25 );
    CHECK( seen.times == 3 && near( static_cast<float>( seen.seconds ), 0.45F ) );
    // Let go and pushed again: a step at once again.
    CHECK( ui.pointer( PointerAction::up, 320.0F, 300.0F ) );
    stick.act( 0.016 );
    CHECK( ui.pointer( PointerAction::down, 320.0F, 300.0F ) );
    stick.act( 0.016 );
    CHECK( seen.times == 4 );
    CHECK( ui.pointer( PointerAction::up, 320.0F, 300.0F ) );
    ui.skin().reduce_motion = false;
    ui.content()->invalidate_tree();
    ui.layout( painter );

    stick.set_dead_zone( 2.0F );
    CHECK( near( stick.dead_zone(), 0.95F ) );
    ui.paint( painter ); // the default skin draws a background and a knob
    CHECK( painter.fills.size() >= 2 );
}

struct PadSeen
{
        float dx = 0.0F;
        float dy = 0.0F;
        int moves = 0;
        std::vector<int> taps;
};

void pad_moved( void *context, float dx, float dy ) noexcept
{
    auto &seen = *static_cast<PadSeen *>( context );
    seen.dx += dx;
    seen.dy += dy;
    ++seen.moves;
}

void pad_tapped( void *context, int taps ) noexcept
{
    static_cast<PadSeen *>( context )->taps.push_back( taps );
}

struct StickSeen
{
        std::vector<std::pair<int, bool>> steps;
        int taps = 0;
        int long_presses = 0;
};

void stepped( void *context, int direction, bool repeat ) noexcept
{
    static_cast<StickSeen *>( context )->steps.emplace_back( direction, repeat );
}

void tapped( void *context ) noexcept
{
    ++static_cast<StickSeen *>( context )->taps;
}

void pressed_long( void *context ) noexcept
{
    ++static_cast<StickSeen *>( context )->long_presses;
}

/// The same joystick as a pad of eight: a press steps at once, a slide into
/// another direction steps again, held it repeats; a tap and a long press in
/// the dead zone.
void joystick_is_a_pad()
{
    Ui ui( 400.0F, 600.0F );
    Recording painter;
    auto made = std::make_unique<Joystick>();
    Joystick &stick = *made;
    ui.set_content( std::move( made ) );
    ui.layout( painter );
    StickSeen seen;
    stick.set_directions( 8 );
    stick.set_on_step( stepped, &seen );
    stick.set_on_tap( tapped, &seen );
    stick.set_on_long_press( pressed_long, &seen );
    stick.set_label( -1, "wait" );
    stick.set_label( 0, "N" );
    CHECK( stick.keeps_fingers( 10.0F, 10.0F ) ); // two thumbs, no pinch

    // East (2): a step at once.
    CHECK( ui.pointer( PointerAction::down, 320.0F, 300.0F ) );
    CHECK( stick.direction() == 2 && seen.steps.size() == 1 &&
           seen.steps[0] == std::pair{ 2, false } );
    // Slid to north-east (1) without lifting: another, at once.
    CHECK( ui.pointer( PointerAction::move, 300.0F, 200.0F ) );
    CHECK( stick.direction() == 1 && seen.steps.size() == 2 &&
           seen.steps[1] == std::pair{ 1, false } );
    // Held there: nothing before the delay, then a repeat each interval.
    stick.act( Joystick::default_repeat_delay - 0.05 );
    CHECK( seen.steps.size() == 2 );
    stick.act( 0.06 );
    CHECK( seen.steps.size() == 3 && seen.steps[2] == std::pair{ 1, true } );
    stick.act( Joystick::default_repeat_interval + 0.01 );
    CHECK( seen.steps.size() == 4 && seen.steps[3] == std::pair{ 1, true } );
    // Back to the centre: it stops; let go: no tap, it had stepped.
    CHECK( ui.pointer( PointerAction::move, 201.0F, 300.0F ) );
    CHECK( stick.direction() == -1 );
    stick.act( 1.0 );
    CHECK( seen.steps.size() == 4 );
    CHECK( ui.pointer( PointerAction::up, 201.0F, 300.0F ) );
    CHECK( seen.taps == 0 && seen.long_presses == 0 );
    // A tap in the dead zone.
    CHECK( ui.pointer( PointerAction::down, 200.0F, 300.0F ) );
    CHECK( ui.pointer( PointerAction::up, 200.0F, 300.0F ) );
    CHECK( seen.taps == 1 && seen.steps.size() == 4 );
    // Held there: a long press, once, and its let-go is no tap.
    CHECK( ui.pointer( PointerAction::down, 200.0F, 300.0F ) );
    stick.act( Joystick::long_press + 0.01 );
    stick.act( 1.0 );
    CHECK( seen.long_presses == 1 );
    CHECK( ui.pointer( PointerAction::up, 200.0F, 300.0F ) );
    CHECK( seen.taps == 1 );
    // A thumb on the line between east and north-east: east holds until the
    // knob is a quarter slice past its edge (25 degrees off east stays east,
    // 35 is north-east), and no step comes from the wobble.
    const std::size_t before = seen.steps.size();
    CHECK( ui.pointer( PointerAction::down, 320.0F, 300.0F ) );
    CHECK( stick.direction() == 2 && seen.steps.size() == before + 1 );
    CHECK( ui.pointer( PointerAction::move, 290.6F, 257.7F ) ); // 65 degrees from north
    CHECK( stick.direction() == 2 && seen.steps.size() == before + 1 );
    CHECK( ui.pointer( PointerAction::move, 320.0F, 300.0F ) );
    CHECK( ui.pointer( PointerAction::move, 281.9F, 242.6F ) ); // 55 degrees
    CHECK( stick.direction() == 1 && seen.steps.size() == before + 2 );
    CHECK( ui.pointer( PointerAction::up, 281.9F, 242.6F ) );
    // Its labels drawn: the centre's and north's.
    painter.texts.clear();
    ui.paint( painter );
    bool wait = false;
    bool north = false;
    for( const auto &t : painter.texts ) {
        wait = wait || t.text == "wait";
        north = north || t.text == "N";
    }
    CHECK( wait && north );
}

struct KeySeen
{
        std::vector<int> chosen;
};

void key_chosen( void *context, int direction ) noexcept
{
    static_cast<KeySeen *>( context )->chosen.push_back( direction );
}

/// A swipe key 300 across: a tap is the centre's, a swipe a direction's;
/// held still it shows every label and a let-go chooses nothing; its labels
/// never overlap.
void swipe_key_is_nine_keys()
{
    Ui ui( 300.0F, 300.0F );
    Recording painter;
    auto made = std::make_unique<SwipeKey>( "interact with" );
    SwipeKey &key = *made;
    ui.set_content( std::move( made ) );
    key.set_label( 0, "attack" );
    key.set_label( 2, "use" );
    key.set_label( 4, "activate" );
    key.set_label( 6, "open" );
    key.set_label( 5, "close" );
    ui.layout( painter );
    KeySeen seen;
    key.set_on_chosen( key_chosen, &seen );
    CHECK( key.keeps_fingers( 10.0F, 10.0F ) );

    // A tap.
    CHECK( ui.pointer( PointerAction::down, 150.0F, 150.0F ) );
    CHECK( key.pending() == -1 );
    CHECK( ui.pointer( PointerAction::up, 150.0F, 150.0F ) );
    CHECK( seen.chosen == std::vector<int>{ -1 } );
    // A swipe north, then one south-west.
    CHECK( ui.pointer( PointerAction::down, 150.0F, 150.0F ) );
    CHECK( ui.pointer( PointerAction::move, 150.0F, 60.0F ) );
    CHECK( key.pending() == 0 );
    CHECK( ui.pointer( PointerAction::up, 150.0F, 60.0F ) );
    CHECK( ui.pointer( PointerAction::down, 150.0F, 150.0F ) );
    CHECK( ui.pointer( PointerAction::up, 80.0F, 220.0F ) );
    CHECK( seen.chosen == ( std::vector<int>{ -1, 0, 5 } ) );
    // A swipe to a direction with no label chooses nothing.
    CHECK( ui.pointer( PointerAction::down, 150.0F, 150.0F ) );
    CHECK( ui.pointer( PointerAction::up, 220.0F, 80.0F ) );
    CHECK( seen.chosen.size() == 3 );
    // With nothing in its corners, four ways: a swipe between two is one of them.
    key.set_label( 5, "" );
    CHECK( ui.pointer( PointerAction::down, 150.0F, 150.0F ) );
    CHECK( ui.pointer( PointerAction::up, 230.0F, 80.0F ) );
    CHECK( seen.chosen.size() == 4 && seen.chosen.back() == 2 );
    seen.chosen.pop_back();
    key.set_label( 5, "close" );
    // Switched off it takes nothing.
    key.set_enabled( false );
    CHECK( !ui.pointer( PointerAction::down, 150.0F, 150.0F ) || key.pending() == -2 );
    static_cast<void>( ui.pointer( PointerAction::up, 150.0F, 150.0F ) );
    key.set_enabled( true );
    CHECK( seen.chosen.size() == 3 );
    // Held still: every label shown, and a let-go chooses nothing.
    CHECK( ui.pointer( PointerAction::down, 150.0F, 150.0F ) );
    key.act( SwipeKey::hold + 0.01 );
    CHECK( key.showing_all() && key.pending() == -2 );
    CHECK( ui.pointer( PointerAction::up, 150.0F, 150.0F ) );
    CHECK( seen.chosen.size() == 3 && !key.showing_all() );

    // Painted: the centre's label cut to the middle third ("…" at its end,
    // its "…" 3 bytes measured as 24 here), so no label's box meets another's.
    painter.texts.clear();
    ui.paint( painter );
    struct Box
    {
            float x0, y0, x1, y1;
    };
    std::vector<Box> boxes;
    for( const auto &t : painter.texts ) {
        // The edge labels are drawn at edge_scale; the centre's ends "…".
        const float scale = t.text.ends_with( "…" ) ? 1.0F : SwipeKey::edge_scale;
        const float w = 8.0F * static_cast<float>( t.text.size() ) * scale;
        boxes.push_back( { t.x, t.y, t.x + w, t.y + ( 16.0F * scale ) } );
    }
    CHECK( boxes.size() == 6 );
    bool cut = false;
    for( const auto &t : painter.texts ) {
        cut = cut || t.text.ends_with( "…" );
    }
    CHECK( cut );
    for( std::size_t i = 0; i < boxes.size(); ++i ) {
        for( std::size_t j = i + 1; j < boxes.size(); ++j ) {
            const Box &a = boxes[i];
            const Box &b = boxes[j];
            CHECK( a.x1 <= b.x0 || b.x1 <= a.x0 || a.y1 <= b.y0 || b.y1 <= a.y0 );
        }
    }
}

void track_pad_moves_and_taps()
{
    Ui ui( 400.0F, 600.0F );
    Recording painter;
    auto made = std::make_unique<TrackPad>();
    TrackPad &pad = *made;
    ui.set_content( std::move( made ) );
    ui.layout( painter );
    PadSeen seen;
    pad.set_on_move( pad_moved, &seen );
    pad.set_on_tap( pad_tapped, &seen );
    CHECK( near( pad.speed(), 1.5F ) );

    // Inside the slop: nothing moves yet. Past it: all of the way, times the speed.
    CHECK( ui.pointer( PointerAction::down, 100.0F, 100.0F ) );
    CHECK( pad.touched() );
    CHECK( ui.pointer( PointerAction::move, 105.0F, 100.0F ) );
    CHECK( seen.moves == 0 );
    CHECK( ui.pointer( PointerAction::move, 130.0F, 110.0F ) );
    CHECK( near( seen.dx, 45.0F ) && near( seen.dy, 15.0F ) );
    CHECK( ui.pointer( PointerAction::move, 120.0F, 110.0F ) );
    CHECK( near( seen.dx, 30.0F ) );
    CHECK( ui.pointer( PointerAction::up, 120.0F, 110.0F ) );
    CHECK( !pad.touched() && seen.taps.empty() ); // it moved: no tap

    // Taps: one, then a second soon after (a double), then one alone.
    const auto tap = [&] {
        CHECK( ui.pointer( PointerAction::down, 50.0F, 50.0F ) );
        CHECK( ui.pointer( PointerAction::up, 52.0F, 50.0F ) );
    };
    tap();
    pad.act( 0.1 );
    tap();
    pad.act( 1.0 );
    tap();
    CHECK( ( seen.taps == std::vector<int>{ 1, 2, 1 } ) );
}

} // namespace

/// A layout's cells by width class ("when", 1.36.0): the view's own class
/// (an editor's preview) lays the same widgets out again.
void cells_by_class()
{
    Ui ui( 400.0F, 600.0F );
    Recording painter;
    auto made = std::make_unique<LayoutView>();
    LayoutView &view = *made;
    ui.set_content( std::move( made ) );
    std::array<LayoutNode, 8> nodes{};
    std::array<char, 256> text{};
    std::array<float, 4> numbers{};
    std::array<NodeExtra, 2> extras{};
    std::array<ClassRule, 4> rules{};
    LayoutWriter writer( nodes, text, numbers, extras, rules, "classes" );
    ClassRule hide;
    hide.set = static_cast<std::uint8_t>( RuleKey::hidden );
    hide.hidden = true;
    ClassRule grow;
    grow.set = static_cast<std::uint8_t>( RuleKey::grow_x );
    grow.grow_x = true;
    writer.add<Label>( "Side" ).when( WidthClass::compact, hide );
    writer.add<Button>( "Main" ).when( WidthClass::expanded, grow );
    CHECK( writer.complete() && writer.layout().rules().size() == 2 );
    CHECK( check( writer.layout() ).ok() );
    CHECK( view.show( writer.layout(), ui.skin(), {} ).ok() );

    view.set_layout_class( LayoutClass{ WidthClass::compact, HeightClass::medium } );
    ui.layout( painter );
    CHECK( !view.widget_of( 0 )->visible() ); // hidden on a phone
    const float phone = view.bounds_of( 1 ).width;

    view.set_layout_class( LayoutClass{ WidthClass::expanded, HeightClass::medium } );
    ui.layout( painter );
    CHECK( view.widget_of( 0 )->visible() );    // shown on a big tablet
    CHECK( view.bounds_of( 1 ).width > phone ); // and the button grows there

    view.set_layout_class( std::nullopt ); // the window's: a 400-wide Ui, compact
    ui.layout( painter );
    CHECK( !view.widget_of( 0 )->visible() );

    // A rule on a node with no cell (in a stack) is refused by check.
    std::array<LayoutNode, 8> stack_nodes{};
    std::array<char, 64> stack_text{};
    std::array<ClassRule, 2> stack_rules{};
    LayoutWriter stacked( stack_nodes, stack_text, numbers, extras, stack_rules, "stacked" );
    stacked.add<Stack>().add<Label>( "In" ).when( WidthClass::expanded, hide );
    CHECK( check( stacked.layout() ).problem == LayoutProblem::bad_rules );
}

/// An empty cell: nothing in the app; here a place with room, checkered.
void spaces_have_room_and_an_outline()
{
    Ui ui( 400.0F, 600.0F );
    Recording painter;
    auto made = std::make_unique<LayoutView>();
    LayoutView &view = *made;
    ui.set_content( std::move( made ) );
    Scratch scratch;
    LayoutWriter writer( scratch.nodes, scratch.text, scratch.numbers );
    writer.add<Label>( "A" );
    writer.add<Space>();
    writer.row();
    writer.add<Space>().span( 2 );
    CHECK( writer.complete() );
    CHECK( view.show( writer.layout(), ui.skin(), {} ).ok() );
    auto *space = actor_cast<Space>( view.widget_of( 1 ) );
    CHECK( space != nullptr && actor_cast<Space>( view.widget_of( 2 ) ) != nullptr );
    CHECK( space->preferred_size( painter, ui.skin() ).width == LayoutView::space_size.width );
    ui.layout( painter );
    ui.paint( painter );
    CHECK( painter.strokes.empty() ); // nothing selected, and spaces are not outlined
    for( const std::size_t space_node : { std::size_t{ 1 }, std::size_t{ 2 } } ) {
        const Rectangle b = view.bounds_of( space_node ); // each space checkered, inside itself
        CHECK( std::ranges::any_of( painter.clips, [&]( const Rectangle &c ) {
            return c.x == b.x && c.y == b.y && c.width == b.width && c.height == b.height;
        } ) );
    }
    const Rectangle first = view.bounds_of( 1 );
    const auto inside_first = std::ranges::count_if( painter.fills, [&]( const Rectangle &r ) {
        return r.x >= first.x - 0.001F && r.y >= first.y - 0.001F && r.x < first.x + first.width &&
               r.y < first.y + first.height && r.width == 8.0F;
    } );
    CHECK( inside_first >= 4 ); // squares of 8, across and down
    // A touch on one selects it, though it takes no touch in an app.
    const Point on = middle( view.bounds_of( 1 ) );
    CHECK( view.node_at( on.x, on.y ) == 1 );

    // In an app a space asks for nothing.
    Table root;
    const Space *in_app = nullptr;
    LayoutHooks app;
    app.context = &in_app;
    app.made = []( void *context, const Layout &, std::size_t node, Widget &widget ) noexcept {
        if( node == 1 ) {
            *static_cast<const Space **>( context ) = actor_cast<Space>( &widget );
        }
    };
    CHECK( instantiate( writer.layout(), root, ui.skin(), app ).ok() );
    CHECK( in_app != nullptr );
    const Size none = in_app->preferred_size( painter, ui.skin() );
    CHECK( none.width == 0.0F && none.height == 0.0F );

    // Preview: as the app shows it. Spaces take no room; nothing but the
    // layout is drawn; a tap selects nothing.
    view.set_preview( true );
    CHECK( view.show( writer.layout(), ui.skin(), {} ).ok() );
    ui.layout( painter );
    const Size room = view.widget_of( 1 )->preferred_size( painter, ui.skin() );
    CHECK( room.width == 0.0F && room.height == 0.0F );
    painter.strokes.clear();
    painter.clips.clear();
    ui.paint( painter );
    CHECK( painter.strokes.empty() );
    const Point label = middle( view.bounds_of( 0 ) );
    static_cast<void>( ui.pointer( PointerAction::down, label.x, label.y ) );
    static_cast<void>( ui.pointer( PointerAction::up, label.x, label.y ) );
    CHECK( view.selected() == LayoutView::none );
    view.set_preview( false );
}

/// The selected node dragged: told as it goes, where it is let go; a drag
/// that starts anywhere else pans.
void an_overlay_is_see_through()
{
    // A stack whose top layer is a custom type nothing makes (a game's overlay
    // over its HUD): that layer shows only its name and outline and takes no
    // touch, so a node of the layer under it is picked where it is.
    Ui ui( 400.0F, 600.0F );
    Recording painter;
    auto made = std::make_unique<LayoutView>();
    LayoutView &view = *made;
    ui.set_content( std::move( made ) );
    Scratch scratch;
    LayoutWriter writer( scratch.nodes, scratch.text, scratch.numbers );
    NodeWriter stack = writer.add<Stack>().grow();
    stack.add_custom( "map" );
    stack.add<Label>( "HUD" );
    stack.add_custom( "over" );
    CHECK( writer.complete() );
    CHECK( !view.show( writer.layout(), ui.skin(), {} ).ok() ); // no makers: built short, shown
    ui.layout( painter );
    // Nodes: 0 the stack, 1 map, 2 the label, 3 over.
    CHECK( view.widget_of( 3 ) != nullptr && view.widget_of( 2 ) != nullptr );
    const Rectangle hud = view.bounds_of( 2 );
    const Point at = middle( hud );
    CHECK( view.node_at( at.x, at.y ) == 2 );
    // The bottom layer's stand-in is a box of its own, as before.
    CHECK( actor_cast<Stack>( view.widget_of( 1 ) ) != nullptr );
    painter.texts.clear();
    ui.paint( painter );
    CHECK( std::ranges::any_of( painter.texts, []( const Recording::Text &t ) {
        return t.text == "over (custom, over)";
    } ) );
}

void the_selected_node_is_grabbed()
{
    Ui ui( 400.0F, 600.0F );
    Recording painter;
    auto made = std::make_unique<LayoutView>();
    LayoutView &view = *made;
    ui.set_content( std::move( made ) );
    Scratch scratch;
    LayoutWriter writer( scratch.nodes, scratch.text, scratch.numbers );
    writer.add<Label>( "Drag me" );
    writer.add<Space>();
    CHECK( writer.complete() );
    CHECK( view.show( writer.layout(), ui.skin(), {} ).ok() );
    ui.layout( painter );

    struct Seen
    {
            std::vector<LayoutView::GrabPhase> phases;
            std::size_t node = LayoutView::none;
            float x = 0.0F;
    } seen;
    view.set_on_grab(
        []( void *context, LayoutView::GrabPhase phase, std::size_t node, float x,
            float ) noexcept {
            auto &s = *static_cast<Seen *>( context );
            s.phases.push_back( phase );
            s.node = node;
            s.x = x;
        },
        &seen );

    // Not selected yet: a drag on it pans.
    const Point at = middle( view.bounds_of( 0 ) );
    const LayoutView::Camera before = view.camera();
    static_cast<void>( ui.pointer( PointerAction::down, at.x, at.y ) );
    static_cast<void>( ui.pointer( PointerAction::move, at.x + 40.0F, at.y ) );
    static_cast<void>( ui.pointer( PointerAction::up, at.x + 40.0F, at.y ) );
    CHECK( seen.phases.empty() && view.camera().x != before.x );

    // Selected: the same drag grabs it.
    view.fit();
    ui.layout( painter );
    view.select( 0 );
    const Point now = middle( view.bounds_of( 0 ) );
    const LayoutView::Camera still = view.camera();
    static_cast<void>( ui.pointer( PointerAction::down, now.x, now.y ) );
    static_cast<void>( ui.pointer( PointerAction::move, now.x + 3.0F, now.y ) ); // within the slop
    CHECK( seen.phases.empty() );
    static_cast<void>( ui.pointer( PointerAction::move, now.x + 60.0F, now.y ) );
    CHECK( view.grabbing() );
    static_cast<void>( ui.pointer( PointerAction::up, now.x + 60.0F, now.y ) );
    CHECK( !view.grabbing() );
    CHECK( seen.phases.size() == 3 && seen.phases[0] == LayoutView::GrabPhase::begin &&
           seen.phases[1] == LayoutView::GrabPhase::move &&
           seen.phases[2] == LayoutView::GrabPhase::drop );
    CHECK( seen.node == 0 && seen.x == now.x + 60.0F );
    CHECK( view.camera().x == still.x && view.camera().y == still.y ); // not panned

    // A table selected: a drag over what it holds grabs the table, not it.
    {
        Scratch nested;
        LayoutWriter outer( nested.nodes, nested.text, nested.numbers );
        outer.add<Table>().add<Label>( "Inside" );
        CHECK( outer.complete() );
        CHECK( view.show( outer.layout(), ui.skin(), {} ).ok() );
        ui.layout( painter );
        view.fit();
        ui.layout( painter );
        view.select( 0 );
        seen.phases.clear();
        const Point inside = middle( view.bounds_of( 1 ) );
        CHECK( view.node_at( inside.x, inside.y ) == 1 );
        static_cast<void>( ui.pointer( PointerAction::down, inside.x, inside.y ) );
        static_cast<void>( ui.pointer( PointerAction::move, inside.x + 60.0F, inside.y ) );
        static_cast<void>( ui.pointer( PointerAction::up, inside.x + 60.0F, inside.y ) );
        CHECK( !seen.phases.empty() && seen.node == 0 );
    }

    // In preview nothing is grabbed.
    seen.phases.clear();
    view.set_preview( true );
    CHECK( view.show( writer.layout(), ui.skin(), {} ).ok() );
    ui.layout( painter );
    view.select( 0 );
    const Point p = middle( view.bounds_of( 0 ) );
    static_cast<void>( ui.pointer( PointerAction::down, p.x, p.y ) );
    static_cast<void>( ui.pointer( PointerAction::move, p.x + 60.0F, p.y ) );
    static_cast<void>( ui.pointer( PointerAction::up, p.x + 60.0F, p.y ) );
    CHECK( seen.phases.empty() );
}

/// Held first (`set_hold_to_grab`): a drag that starts on the selected node
/// pans; one that was held still moves it; a hold let go is a press; two
/// taps open.
void a_node_is_held_before_it_is_dragged()
{
    Ui ui( 400.0F, 600.0F );
    Recording painter;
    auto made = std::make_unique<LayoutView>();
    LayoutView &view = *made;
    ui.set_content( std::move( made ) );
    Scratch scratch;
    LayoutWriter writer( scratch.nodes, scratch.text, scratch.numbers );
    writer.add<Label>( "Drag me" );
    writer.row();
    writer.add<Label>( "Not me" );
    CHECK( writer.complete() );
    CHECK( view.show( writer.layout(), ui.skin(), {} ).ok() );
    ui.layout( painter );
    view.set_hold_to_grab( true );

    struct Seen
    {
            std::vector<LayoutView::GrabPhase> phases;
            std::vector<std::size_t> presses;
            std::vector<std::size_t> opens;
    } seen;
    view.set_on_grab(
        []( void *context, LayoutView::GrabPhase phase, std::size_t, float, float ) noexcept {
            static_cast<Seen *>( context )->phases.push_back( phase );
        },
        &seen );
    view.set_on_press(
        []( void *context, std::size_t node, float, float ) noexcept {
            static_cast<Seen *>( context )->presses.push_back( node );
        },
        &seen );
    view.set_on_open(
        []( void *context, std::size_t node, float, float ) noexcept {
            static_cast<Seen *>( context )->opens.push_back( node );
        },
        &seen );
    const auto touch = [&]( PointerAction action, Point at ) {
        static_cast<void>( ui.pointer( action, at.x, at.y ) );
    };

    // Selected, and dragged at once: the camera pans, nothing is moved.
    view.select( 0 );
    Point at = middle( view.bounds_of( 0 ) );
    const float was = view.camera().x;
    touch( PointerAction::down, at );
    touch( PointerAction::move, { at.x + 60.0F, at.y } );
    view.act( 1.0 ); // a pan held still is no hold
    touch( PointerAction::move, { at.x + 70.0F, at.y } );
    touch( PointerAction::up, { at.x + 70.0F, at.y } );
    CHECK( seen.phases.empty() && seen.presses.empty() && view.camera().x != was );

    // Held still, then dragged: grabbed, moved, dropped; the camera stays.
    view.fit();
    ui.layout( painter );
    at = middle( view.bounds_of( 1 ) ); // not the one selected: the hold selects it
    const LayoutView::Camera still = view.camera();
    touch( PointerAction::down, at );
    view.act( LayoutView::hold_seconds * 0.5 );
    CHECK( !view.holding() );
    view.act( LayoutView::hold_seconds );
    CHECK( view.holding() && view.selected() == 1 );
    touch( PointerAction::move, { at.x + 60.0F, at.y } );
    touch( PointerAction::up, { at.x + 60.0F, at.y } );
    CHECK( seen.phases.size() == 3 && seen.phases[0] == LayoutView::GrabPhase::begin &&
           seen.phases[2] == LayoutView::GrabPhase::drop );
    CHECK( seen.presses.empty() && view.camera().x == still.x );

    // Held and let go: a press, not a tap.
    seen.phases.clear();
    touch( PointerAction::down, at );
    view.act( LayoutView::hold_seconds + 0.01 );
    touch( PointerAction::up, at );
    CHECK( seen.presses == std::vector<std::size_t>{ 1 } && seen.phases.empty() &&
           seen.opens.empty() );

    // Two taps soon after each other open it; two far apart do not, nor on two nodes.
    const auto tap = [&]( Point where ) {
        touch( PointerAction::down, where );
        touch( PointerAction::up, where );
    };
    tap( at );
    view.act( 0.1 );
    tap( at );
    CHECK( seen.opens == std::vector<std::size_t>{ 1 } );
    tap( at ); // a third is a first again
    view.act( 1.0 );
    tap( at );
    view.act( 0.1 );
    tap( middle( view.bounds_of( 0 ) ) );
    CHECK( seen.opens.size() == 1 );
}

/// The cells themselves: wider than what sits in them, a span over two, one
/// inside another table; a blueprint outlines each.
void cells_are_told_and_outlined()
{
    Ui ui( 400.0F, 600.0F );
    Recording painter;
    auto made = std::make_unique<LayoutView>();
    LayoutView &view = *made;
    ui.set_content( std::move( made ) );
    Scratch scratch;
    LayoutWriter writer( scratch.nodes, scratch.text, scratch.numbers );
    writer.add<Label>( "A" );                          // 0: narrower than its column
    writer.add<Label>( "A much longer one" ).grow_x(); // 1
    writer.row();
    writer.add<Label>( "Wide" ).span( 2 ); // 2: under both
    writer.row();
    writer.add<Label>( "Longer than A" );   // 3: its column's width
    writer.add<Table>().add<Label>( "In" ); // 4, 5
    CHECK( writer.complete() );
    CHECK( view.show( writer.layout(), ui.skin(), {} ).ok() );
    ui.layout( painter );
    std::array<Rectangle, 6> cells{};
    int told_cells = 0;
    view.each_cell( painter, ui.skin(), [&]( std::size_t node, const Rectangle &cell ) {
        cells[node] = cell;
        ++told_cells;
    } );
    CHECK( told_cells == 6 );
    for( std::size_t n = 0; n < cells.size(); ++n ) { // each node inside its cell
        const Rectangle at = view.bounds_of( n );
        CHECK( at.x >= cells[n].x - 0.01F && at.y >= cells[n].y - 0.01F &&
               at.x + at.width <= cells[n].x + cells[n].width + 0.01F &&
               at.y + at.height <= cells[n].y + cells[n].height + 0.01F );
    }
    CHECK( cells[0].width > view.bounds_of( 0 ).width );
    CHECK( near( cells[0].width, cells[3].width ) && near( cells[0].x, cells[3].x ) );
    CHECK( near( cells[2].x, cells[0].x ) &&
           near( cells[2].x + cells[2].width, cells[1].x + cells[1].width ) );

    painter.strokes.clear();
    ui.paint( painter );
    CHECK( painter.strokes.empty() );
    view.set_blueprint( true );
    ui.paint( painter );
    CHECK( painter.strokes.size() == 6 && same( painter.strokes[0], cells[0] ) );
}

/// An upright phone's screen in a view wider than tall: as wide as the view;
/// and a node brought into it with no more than it needs.
void a_tall_screen_fits_across()
{
    Ui ui( 400.0F, 300.0F );
    Recording painter;
    auto made = std::make_unique<LayoutView>();
    LayoutView &view = *made;
    ui.set_content( std::move( made ) );
    view.set_design_size( { 360.0F, 760.0F } );
    Scratch scratch;
    LayoutWriter writer( scratch.nodes, scratch.text, scratch.numbers );
    writer.add<Label>( "Top" );
    writer.row();
    writer.add<Space>().grow();
    writer.row();
    writer.add<Label>( "Foot" );
    CHECK( writer.complete() );
    CHECK( view.show( writer.layout(), ui.skin(), {} ).ok() );
    ui.layout( painter );
    const float whole = view.camera().zoom;
    view.fit_width();
    CHECK( view.camera().zoom > 2.0F * whole );
    CHECK( view.bounds_of( 0 ).y > 0.0F && view.bounds_of( 0 ).y < 60.0F );
    CHECK( view.bounds_of( 2 ).y > 300.0F ); // below the view
    const LayoutView::Camera before = view.camera();
    view.reveal( 0 );
    CHECK( view.camera().y == before.y ); // in view: nothing moves
    view.reveal( 2 );
    CHECK( view.bounds_of( 2 ).y + view.bounds_of( 2 ).height <= 300.0F );
    CHECK( view.camera().x == before.x && view.camera().zoom == before.zoom );

    // A screen wider than tall is the whole of it either way.
    view.set_design_size( { 760.0F, 360.0F } );
    ui.layout( painter );
    view.fit();
    const float sideways = view.camera().zoom;
    view.fit_width();
    CHECK( near( view.camera().zoom, sideways ) );
}

int main()
{
    cells_by_class();
    a_node_is_held_before_it_is_dragged();
    cells_are_told_and_outlined();
    a_tall_screen_fits_across();
    Ui ui( 400.0F, 600.0F );
    Recording painter;
    auto made = std::make_unique<LayoutView>();
    LayoutView &view = *made;
    ui.set_content( std::move( made ) );

    // Nodes: 0 Title, 1 Start (taps game.start), 2 table, 3 Inside,
    // 4 list, 5 its row's table, 6 the row's label, 7 dial.
    Scratch scratch;
    LayoutWriter writer( scratch.nodes, scratch.text, scratch.numbers );
    writer.add<Label>( "Title" );
    writer.add<Button>( "Start" ).tap( game_start );
    writer.row();
    writer.add<Table>().add<Label>( "Inside" );
    writer.row();
    NodeWriter row = writer.add_list( inventory ).grow().span( 2 ).add<Table>();
    row.add<Label>( "-" ).bind( item_name );
    writer.row();
    writer.add_custom( "dial" );
    CHECK( writer.complete() );

    int customs = 0;
    LayoutHooks hooks;
    hooks.custom = make_dial;
    hooks.context = &customs;
    CHECK( view.show( writer.layout(), ui.skin(), hooks ).ok() );
    scratch = {}; // the layout need not outlive show
    CHECK( customs == 1 );
    CHECK( view.node_count() == 8 );
    // Every node has its widget, but a list's row: built for each row shown.
    CHECK( static_cast<Label *>( view.widget_of( 0 ) )->text() == "Title" );
    CHECK( static_cast<Button *>( view.widget_of( 1 ) )->text() == "Start" );
    CHECK( actor_cast<Table>( view.widget_of( 2 ) ) != nullptr );
    CHECK( static_cast<Label *>( view.widget_of( 3 ) )->text() == "Inside" );
    CHECK( actor_cast<List>( view.widget_of( 4 ) ) != nullptr );
    CHECK( view.widget_of( 5 ) == nullptr && view.widget_of( 6 ) == nullptr ); // a row's
    CHECK( static_cast<Label *>( view.widget_of( 7 ) )->text() == "dial" );
    CHECK( view.widget_of( 8 ) == nullptr );
    CHECK( view.selected() == LayoutView::none );

    ui.layout( painter );
    ui.paint( painter );
    CHECK( painter.strokes.empty() ); // nothing selected, nothing outlined
    auto &list = *actor_cast<List>( view.widget_of( 4 ) );
    CHECK( list.count() == LayoutView::list_rows && list.rows_built() > 0 );

    // A touch on the button selects it, and taps nothing.
    Told seen;
    view.set_on_select( told, &seen );
    const Rectangle start = view.bounds_of( 1 );
    CHECK( start.width > 0.0F && start.height > 0.0F );
    const Point on_start = middle( start );
    CHECK( view.node_at( on_start.x, on_start.y ) == 1 );
    CHECK( ui.pointer( PointerAction::down, on_start.x, on_start.y ) );
    CHECK( ui.pointer( PointerAction::up, on_start.x, on_start.y ) );
    CHECK( view.selected() == 1 && seen.times == 1 && seen.node == 1 );

    // Its outline, over everything.
    painter.strokes.clear();
    ui.paint( painter );
    CHECK( painter.strokes.size() == 1 && same( painter.strokes.back(), start ) );

    // The deepest node: the label inside the table, not the table.
    const Point inside = middle( view.bounds_of( 3 ) );
    CHECK( view.node_at( inside.x, inside.y ) == 3 );
    // A row of the list is the list's: rows are no nodes.
    const Rectangle listed = view.bounds_of( 4 );
    CHECK( view.node_at( listed.x + 2.0F, listed.y + 2.0F ) == 4 );
    // Nothing there: none, and the selection goes.
    CHECK( view.node_at( 399.0F, 599.0F ) == LayoutView::none );
    CHECK( ui.pointer( PointerAction::down, 399.0F, 599.0F ) );
    CHECK( ui.pointer( PointerAction::up, 399.0F, 599.0F ) );
    CHECK( view.selected() == LayoutView::none && seen.times == 2 );
    painter.strokes.clear();
    ui.paint( painter );
    CHECK( painter.strokes.empty() );

    // A drag pans, and selects nothing.
    const LayoutView::Camera before = view.camera();
    CHECK( ui.pointer( PointerAction::down, 200.0F, 300.0F ) );
    CHECK( ui.pointer( PointerAction::move, 240.0F, 290.0F ) );
    CHECK( ui.pointer( PointerAction::up, 240.0F, 290.0F ) );
    CHECK( near( view.camera().x, before.x - ( 40.0F / before.zoom ) ) &&
           near( view.camera().y, before.y + ( 10.0F / before.zoom ) ) );
    CHECK( seen.times == 2 );

    // Zoomed around a point: what is under it stays under it.
    const Point on = middle( view.bounds_of( 1 ) );
    view.zoom_by( 2.0F, on.x, on.y );
    CHECK( near( view.camera().zoom, before.zoom * 2.0F ) );
    CHECK( view.node_at( on.x, on.y ) == 1 );
    const Rectangle bigger = view.bounds_of( 1 );
    CHECK( near( bigger.width, start.width * 2.0F ) );
    view.zoom_by( 1000.0F, 0.0F, 0.0F );
    CHECK( near( view.camera().zoom, LayoutView::maximum_zoom ) );

    // A pinch zooms by how far the fingers moved apart; the finger that began
    // it selects nothing as it lifts.
    view.set_camera( { 0.0F, 0.0F, 1.0F } );
    CHECK( ui.pointer( PointerAction::down, 10.0F, 10.0F ) );
    CHECK( ui.pinch( { PinchPhase::begin, 1.0F, 100.0F, 100.0F } ) );
    CHECK( ui.pinch( { PinchPhase::change, 1.5F, 100.0F, 100.0F } ) );
    CHECK( ui.pinch( { PinchPhase::change, 3.0F, 100.0F, 100.0F } ) );
    CHECK( ui.pinch( { PinchPhase::end, 3.0F, 100.0F, 100.0F } ) );
    CHECK( near( view.camera().zoom, 3.0F ) );
    CHECK( near( view.camera().x, 100.0F - ( 100.0F / 3.0F ) ) );
    static_cast<void>( ui.pointer( PointerAction::up, 10.0F, 10.0F ) );
    CHECK( seen.times == 2 );

    // A phone's screen, fitted: as large as fits, centred.
    view.set_design_size( { 360.0F, 800.0F } );
    view.fit();
    ui.layout( painter );
    CHECK( near( view.design_size().width, 360.0F ) );
    const float fitted = std::min( 368.0F / 360.0F, 568.0F / 800.0F );
    CHECK( near( view.camera().zoom, fitted ) );
    CHECK( near( ( 180.0F - view.camera().x ) * fitted, 200.0F ) &&
           near( ( 400.0F - view.camera().y ) * fitted, 300.0F ) );
    // Laid out on it: the widgets' design bounds are in its units.
    const Rectangle title = view.design_bounds_of( 0 );
    CHECK( title.x >= 0.0F && title.x + title.width <= 360.0F );
    const Rectangle seen_title = view.bounds_of( 0 );
    CHECK( near( seen_title.width, title.width * fitted ) );

    // Painted through the camera: the screen, then the widgets, scaled.
    painter.fills.clear();
    ui.paint( painter );
    CHECK( painter.fills.size() >= 2 );
    CHECK( same( painter.fills[0], { 0.0F, 0.0F, 400.0F, 600.0F } ) ); // the backdrop
    CHECK( same( painter.fills[1],
                 { ( 0.0F - view.camera().x ) * fitted, ( 0.0F - view.camera().y ) * fitted,
                   360.0F * fitted, 800.0F * fitted } ) );

    // The pointer: at the centre when first shown, kept inside, and what it
    // points at selected on asking.
    view.set_pointer_shown( true );
    CHECK( view.pointer_shown() && near( view.pointer_x(), 200.0F ) &&
           near( view.pointer_y(), 300.0F ) );
    view.move_pointer( -1000.0F, 5.0F );
    CHECK( near( view.pointer_x(), 0.0F ) && near( view.pointer_y(), 305.0F ) );
    const Point aim = middle( view.bounds_of( 1 ) );
    view.set_pointer( aim.x, aim.y );
    CHECK( view.select_at_pointer() == 1 && seen.times == 3 && seen.node == 1 );
    CHECK( view.select_at_pointer() == 1 && seen.times == 3 ); // no change, not told
    painter.fills.clear();
    painter.strokes.clear();
    ui.paint( painter );
    CHECK( painter.strokes.size() == 1 );
    // Its two arms, last, at the pointer.
    CHECK( painter.fills.size() >= 2 && near( middle( painter.fills.back() ).x, aim.x ) &&
           near( middle( painter.fills.back() ).y, aim.y ) );
    view.set_pointer_shown( false );
    view.set_pointer( std::numeric_limits<float>::infinity(), 0.0F ); // not a place: ignored
    CHECK( near( view.pointer_x(), aim.x ) );

    // Selected from outside: the hook is not told.
    view.select( 7 );
    CHECK( view.selected() == 7 && seen.times == 3 );
    view.select( 99 );
    CHECK( view.selected() == LayoutView::none );

    // A layout that fails its check shows nothing.
    const LayoutNode bad[] = { { .inside = 1, .type = NodeType::label },
                               { .type = NodeType::label } };
    const LayoutCheck refused =
        view.show( Layout( "bad", LayoutKind::screen, bad, {} ), ui.skin() );
    CHECK( refused.problem == LayoutProblem::bad_text ||
           refused.problem == LayoutProblem::not_a_container );
    CHECK( view.node_count() == 0 && view.node_at( 10.0F, 10.0F ) == LayoutView::none );

    scales_what_it_paints();
    joystick_is_a_rate();
    joystick_is_a_pad();
    swipe_key_is_nine_keys();
    track_pad_moves_and_taps();
    spaces_have_room_and_an_outline();
    an_overlay_is_see_through();
    the_selected_node_is_grabbed();

    std::printf( "layout_view: all assertions passed\n" );
    return 0;
}
