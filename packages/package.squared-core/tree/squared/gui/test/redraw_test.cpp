// Redraw: a frame draws only what changed. The Ui signs each widget's paint
// calls (Ui::sign): what it returns is the area to draw again, nothing when
// nothing changed; Ui::paint( painter, area ) draws only the widgets there.
// Hidden widgets (a tab not chosen) and widgets off the screen draw nothing
// and ask for no frames. Counts the frames an idle screen draws, and the
// allocations an idle frame makes.

#include <stdio.h>
#include <stdlib.h>

import sq.gui;

import std;

namespace
{

std::size_t allocations = 0;

} // namespace

void *operator new( std::size_t size )
{
    ++allocations;
    void *p = std::malloc( size == 0 ? 1 : size ); // NOLINT(cppcoreguidelines-no-malloc)
    if( p == nullptr ) {
        std::abort();
    }
    return p;
}
void *operator new( std::size_t size, std::align_val_t align )
{
    ++allocations;
    void *p = nullptr;
    if( ::posix_memalign( &p, static_cast<std::size_t>( align ), size == 0 ? 1 : size ) != 0 ) {
        std::abort();
    }
    return p;
}
void operator delete( void *p ) noexcept
{
    std::free( p ); // NOLINT(cppcoreguidelines-no-malloc)
}
void operator delete( void *p, std::size_t /*size*/ ) noexcept
{
    std::free( p ); // NOLINT(cppcoreguidelines-no-malloc)
}
void operator delete( void *p, std::align_val_t /*align*/ ) noexcept
{
    std::free( p ); // NOLINT(cppcoreguidelines-no-malloc)
}
void operator delete( void *p, std::size_t /*size*/, std::align_val_t /*align*/ ) noexcept
{
    std::free( p ); // NOLINT(cppcoreguidelines-no-malloc)
}

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "redraw_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );            \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;
using Color = sq::graphics::Color;

/// Text is 8 by 16 a character; the fills drawn are kept.
class Recording final : public Painter
{
    public:
        std::vector<Rectangle> fills;
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &r, Color ) override { fills.push_back( r ); }
        void stroke_rectangle( const Rectangle &, Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &, Color ) override
        {}
        void draw_text( std::string_view, float, float, Color ) override {}
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

/// A filled square. `blink` > 0: it changes colour every `blink` seconds,
/// asking for the frame when it is due, as a caret would.
class Tile final : public Widget
{
    public:
        Color color{ 0.2F, 0.4F, 0.6F, 1.0F };
        double blink = 0.0;
        bool lit = false;
        int acts = 0;

        [[nodiscard]] Size preferred_size( Painter &, const Skin & ) const override
        {
            return { width(), height() };
        }
        void paint( Painter &painter, const Skin &, float x, float y ) const override
        {
            const Color shown = lit ? Color{ 1.0F, 1.0F, 1.0F, 1.0F } : color;
            painter.fill_rectangle( { x, y, width(), height() }, shown );
        }
        void act( double delta_seconds ) override
        {
            Widget::act( delta_seconds );
            ++acts;
            if( blink <= 0.0 ) {
                return;
            }
            since_ += delta_seconds;
            if( since_ >= blink ) {
                since_ -= blink;
                lit = !lit;
            }
            request_frame_in( blink - since_ );
        }

    private:
        double since_ = 0.0;
};

/// The screen: tiles where they are put, and a tabbed pane in the lower half.
class Board final : public Widget
{
    public:
        Tile *top = nullptr;
        Tile *right = nullptr;
        Tile *off = nullptr;
        TabbedPane *pane = nullptr;
        std::array<Tile *, 2> pages{};

        Board()
        {
            top = &place( 0.0F, 0.0F, 100.0F, 100.0F );
            right = &place( 200.0F, 0.0F, 100.0F, 100.0F );
            off = &place( 500.0F, 0.0F, 100.0F, 100.0F ); // beyond the window's 400
            auto tabs = std::make_unique<TabbedPane>();
            pane = tabs.get();
            for( Tile *&page : pages ) {
                auto made = std::make_unique<Tile>();
                page = made.get();
                pane->add_tab( "Page", std::move( made ) );
            }
            Actor &added = add_actor( std::move( tabs ) );
            added.set_bounds( 0.0F, 400.0F, 400.0F, 400.0F );
        }
        [[nodiscard]] Size preferred_size( Painter &, const Skin & ) const override
        {
            return { 400.0F, 800.0F };
        }
        std::unique_ptr<Actor> take( Tile &tile ) { return remove_actor( tile ); }

    private:
        Tile &place( float x, float y, float w, float h )
        {
            Actor &added = add_actor( std::make_unique<Tile>() );
            added.set_bounds( x, y, w, h );
            return static_cast<Tile &>( added );
        }
};

[[nodiscard]] bool nothing( const Rectangle &r )
{
    return !( r.width > 0.0F && r.height > 0.0F );
}

[[nodiscard]] bool same( const Rectangle &a, const Rectangle &b )
{
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

[[nodiscard]] bool within( const Rectangle &inner, const Rectangle &outer )
{
    return inner.x >= outer.x && inner.y >= outer.y &&
           inner.x + inner.width <= outer.x + outer.width &&
           inner.y + inner.height <= outer.y + outer.height;
}

[[nodiscard]] bool asked_for_frame( const Ui &ui )
{
    return ui.frame_due() != std::chrono::steady_clock::time_point::max();
}

/// One frame as the Stage makes it: act, lay out, sign. The area changed.
Rectangle frame( Ui &ui, Recording &painter, double delta )
{
    ui.update( delta );
    ui.layout( painter );
    return ui.sign( painter );
}

/// The game pad's widgets, painted every frame while a thumb is on them:
/// a SwipeKey whose centre label is cut to fit, beside a Joystick pad.
/// Once warm, painting them allocates nothing.
void pad_paints_without_allocating()
{
    Recording painter;
    Ui ui( 600.0F, 300.0F );
    auto row = std::make_unique<LinearLayout>( Direction::horizontal );
    auto key = std::make_unique<SwipeKey>( "interact with the nearest thing" );
    key->set_label( 2, "east" );
    key->set_label( 6, "west" );
    key->set_label( 0, "north" );
    row->add( std::move( key ), 1.0F );
    auto stick = std::make_unique<Joystick>();
    stick->set_directions( 8 );
    stick->set_label( -1, "wait" );
    stick->set_label( 0, "N" );
    row->add( std::move( stick ), 1.0F );
    ui.set_content( std::move( row ) );
    ui.layout( painter );
    CHECK( ui.pointer( PointerAction::down, 150.0F, 150.0F ) );
    for( int i = 0; i < 3; ++i ) {
        static_cast<void>( frame( ui, painter, 1.0 / 60.0 ) );
        ui.paint( painter );
    }
    painter.fills.clear();
    painter.fills.reserve( 4096 );
    const std::size_t before = allocations;
    for( int i = 0; i < 60; ++i ) {
        painter.fills.clear();
        ui.paint( painter );
    }
    const std::size_t made = allocations - before;
    std::printf( "pad painted: %zu allocations in 60 frames\n", made );
    CHECK( made == 0 );
}

/// A card painted frame after frame allocates nothing: its
/// wrapped lines are kept until its text or width changes (a
/// game's wielded item card stands on screen all game).
void card_paints_without_allocating()
{
    Recording painter;
    Ui ui( 300.0F, 300.0F );
    auto card = std::make_unique<Card>( "steel pipe, a long and heavy one" );
    card->set_lines(
        { "Hits for 6, 110 AP, and the rest of a long line that wraps", "SDC 12/12" } );
    Card &kept = *card;
    ui.set_content( std::move( card ) );
    ui.layout( painter );
    for( int i = 0; i < 3; ++i ) {
        ui.paint( painter );
    }
    painter.fills.clear();
    painter.fills.reserve( 4096 );
    const std::size_t before = allocations;
    for( int i = 0; i < 60; ++i ) {
        painter.fills.clear();
        // Measured as a layout each turn measures it, and painted.
        static_cast<void>( kept.height_for_width( painter, ui.skin(), kept.width() ) );
        ui.paint( painter );
    }
    const std::size_t made = allocations - before;
    std::printf( "card measured and painted: %zu allocations in 60 frames\n", made );
    CHECK( made == 0 );
    // New lines are wrapped again.
    kept.set_lines( { "Hits for 8" } );
    ui.layout( painter );
    ui.paint( painter );
    CHECK( kept.lines().size() == 1 );
}

/// A wrapped label and a selectable text, painted frame after frame and
/// laid out again with the same text, allocate nothing; a selectable text's
/// new text of no more rows wraps into the rows it kept (a game's log, a new
/// line each turn).
void wrapped_text_paints_without_allocating()
{
    Recording painter;
    Ui ui( 300.0F, 300.0F );
    auto box = std::make_unique<LinearLayout>( Direction::vertical );
    auto label = std::make_unique<Label>( "Aim with the pad, then tap an attack in the list" );
    label->set_overflow( TextOverflow::wrap );
    Label &hint = *label;
    box->add( std::move( label ) );
    auto log = std::make_unique<SelectableText>();
    log->set_text( "The feral hound bites you.\nYou take 2 damage." );
    SelectableText &lines = *log;
    box->add( std::move( log ) );
    ui.set_content( std::move( box ) );
    ui.layout( painter );
    for( int i = 0; i < 3; ++i ) {
        ui.paint( painter );
    }
    painter.fills.clear();
    painter.fills.reserve( 4096 );
    std::size_t before = allocations;
    for( int i = 0; i < 60; ++i ) {
        painter.fills.clear();
        static_cast<void>( hint.height_for_width( painter, ui.skin(), hint.width() ) );
        ui.paint( painter );
    }
    std::size_t made = allocations - before;
    std::printf( "wrapped label and log painted: %zu allocations in 60 frames\n", made );
    CHECK( made == 0 );
    // A new log text, as long: laid out into the rows it kept.
    std::string next;
    next.reserve( 128 );
    next.assign( "The feral hound misses you.\nYou take 3 damage." );
    lines.set_text( next ); // the copy is the caller's
    ui.layout( painter );
    before = allocations;
    lines.set_text( std::string_view( "The feral hound bites you.\nYou take 4 damage." ) );
    const std::size_t after_set = allocations;
    ui.layout( painter );
    const std::size_t laid = allocations - after_set;
    ui.paint( painter );
    made = allocations - after_set;
    std::fprintf( stderr, "layout %zu, then paint %zu\n", laid, made - laid );
    std::printf( "a log's new text laid out: %zu allocations (set_text %zu)\n", made,
                 after_set - before );
    CHECK( made == 0 );
}

/// A widget of one size: 50 by 40.
class Block final : public Widget
{
    public:
        [[nodiscard]] Size preferred_size( Painter &, const Skin & ) const override
        {
            return { 50.0F, 40.0F };
        }
        [[nodiscard]] Size minimum_size( Painter &, const Skin & ) const override
        {
            return { 50.0F, 40.0F };
        }
};

/// A child taken out of a container with Group::remove_actor, as a game
/// rebuilding a list does, leaves the container's own list of its children
/// too (found Dec 24: sqgame's look pane crashed laying out cards it had
/// freed). The container lays out what is left.
void taken_out_children_leave_their_containers()
{
    Recording painter;
    Skin skin;
    {
        LinearLayout list;
        list.set_padding( 0.0F );
        list.set_spacing( 0.0F );
        Widget &first = list.add( std::make_unique<Block>() );
        Widget &middle = list.add( std::make_unique<Block>() );
        list.add( std::make_unique<Block>() );
        CHECK( list.preferred_size( painter, skin ).height == 120.0F );
        CHECK( list.remove_actor( middle ) != nullptr );
        CHECK( list.preferred_size( painter, skin ).height == 80.0F );
        list.set_bounds( 0.0F, 0.0F, 50.0F, 80.0F );
        list.validate_layout( painter, skin );
        list.clear();
        CHECK( list.preferred_size( painter, skin ).height == 0.0F );
        static_cast<void>( first );
    }
    {
        Table table;
        table.set_padding( 0.0F );
        table.set_spacing( 0.0F );
        table.add( std::make_unique<Block>() );
        Widget &second = table.add( std::make_unique<Block>() ).widget();
        CHECK( table.preferred_size( painter, skin ).width == 100.0F );
        CHECK( table.remove_actor( second ) != nullptr );
        CHECK( table.preferred_size( painter, skin ).width == 50.0F );
        table.set_bounds( 0.0F, 0.0F, 50.0F, 40.0F );
        table.validate_layout( painter, skin );
    }
    {
        ScrollPane scroll;
        Widget &inside = scroll.set_content( std::make_unique<Block>() );
        CHECK( scroll.remove_actor( inside ) != nullptr );
        CHECK( scroll.preferred_size( painter, skin ).height == 0.0F );
        scroll.set_bounds( 0.0F, 0.0F, 100.0F, 100.0F );
        scroll.validate_layout( painter, skin );
    }
    {
        MarginContainer margin( Insets{ 4.0F, 4.0F, 4.0F, 4.0F } );
        Widget &inside = margin.set_content( std::make_unique<Block>() );
        CHECK( margin.remove_actor( inside ) != nullptr );
        margin.set_bounds( 0.0F, 0.0F, 100.0F, 100.0F );
        margin.validate_layout( painter, skin );
    }
    std::printf( "taken out children: their containers lay out what is left\n" );
}

} // namespace

int main()
{
    Recording painter;
    Ui ui( 400.0F, 800.0F );
    Board &board = static_cast<Board &>( ui.set_content( std::make_unique<Board>() ) );
    ui.layout( painter );

    // The first frame draws all of it; the next, with nothing changed, nothing.
    const Rectangle window{ 0.0F, 0.0F, 400.0F, 800.0F };
    CHECK( same( ui.sign( painter ), window ) );
    CHECK( nothing( frame( ui, painter, 1.0 / 60.0 ) ) );
    CHECK( !asked_for_frame( ui ) ); // a still screen asks for no frame: it sleeps

    // One tile changed: only it is drawn again.
    board.top->color = Color{ 0.9F, 0.1F, 0.1F, 1.0F };
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 0.0F, 0.0F, 100.0F, 100.0F } ) );
    CHECK( nothing( frame( ui, painter, 1.0 / 60.0 ) ) );

    // repaint(): drawn again though it draws the same.
    board.right->repaint();
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 200.0F, 0.0F, 100.0F, 100.0F } ) );

    // Moved: where it was and where it is.
    board.right->set_position( 250.0F, 0.0F );
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 200.0F, 0.0F, 150.0F, 100.0F } ) );

    // Drawing only the area: the tiles there, not the others.
    painter.fills.clear();
    ui.paint( painter, Rectangle{ 0.0F, 0.0F, 100.0F, 100.0F } );
    CHECK( painter.fills.size() == 1 &&
           same( painter.fills[0], Rectangle{ 0.0F, 0.0F, 100.0F, 100.0F } ) );

    // Off the screen: never drawn, and its frames are not asked for.
    CHECK( nothing( frame( ui, painter, 0.0 ) ) );
    board.off->request_frame();
    CHECK( !asked_for_frame( ui ) );
    board.off->color = Color{ 0.0F, 1.0F, 0.0F, 1.0F };
    CHECK( nothing( frame( ui, painter, 1.0 / 60.0 ) ) );

    // A tab not chosen: hidden, so neither drawn nor asking for frames.
    Tile &hidden = *board.pages[1];
    CHECK( !hidden.visible() );
    hidden.request_frame();
    CHECK( !asked_for_frame( ui ) );
    hidden.color = Color{ 0.0F, 0.0F, 1.0F, 1.0F };
    CHECK( nothing( frame( ui, painter, 1.0 / 60.0 ) ) );

    // A shown widget's request is kept until its frame.
    board.top->request_frame();
    CHECK( asked_for_frame( ui ) );
    static_cast<void>( frame( ui, painter, 1.0 / 60.0 ) );
    CHECK( !asked_for_frame( ui ) );

    // Choosing the other tab draws the pane again, and nothing above it.
    const Rectangle lower{ 0.0F, 400.0F, 400.0F, 400.0F };
    board.pane->select( 1 );
    const Rectangle switched = frame( ui, painter, 1.0 / 60.0 );
    CHECK( !nothing( switched ) && within( switched, lower ) );
    CHECK( nothing( frame( ui, painter, 1.0 / 60.0 ) ) );

    // Taken off the screen: where it was is drawn again.
    std::unique_ptr<Actor> taken = board.take( *board.top );
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 0.0F, 0.0F, 100.0F, 100.0F } ) );
    taken.reset();

    // An idle second: before this change every one of its 60 frames was
    // drawn; now none is, and the loop is asked for none.
    int drawn = 0;
    for( int i = 0; i < 60; ++i ) {
        if( !nothing( frame( ui, painter, 1.0 / 60.0 ) ) ) {
            ++drawn;
        }
    }
    CHECK( drawn == 0 && !asked_for_frame( ui ) );
    std::printf( "idle second: %d of 60 frames drawn\n", drawn );

    // A caret-like blink, every half second: two frames drawn a second, and
    // between them a frame asked for when the next is due. (A 64th of a
    // second, so the half second is exact.)
    Tile &blinking = *board.right;
    blinking.blink = 0.5;
    drawn = 0;
    for( int i = 0; i < 64; ++i ) {
        if( !nothing( frame( ui, painter, 1.0 / 64.0 ) ) ) {
            ++drawn;
        }
        CHECK( asked_for_frame( ui ) );
    }
    CHECK( drawn == 2 );
    std::printf( "blinking second: %d of 64 frames drawn\n", drawn );
    blinking.blink = 0.0;
    static_cast<void>( frame( ui, painter, 1.0 / 60.0 ) );

    // An idle frame allocates nothing.
    static_cast<void>( frame( ui, painter, 1.0 / 60.0 ) );
    const std::size_t before = allocations;
    for( int i = 0; i < 60; ++i ) {
        static_cast<void>( frame( ui, painter, 1.0 / 60.0 ) );
    }
    const std::size_t made = allocations - before;
    CHECK( made == 0 );
    std::printf( "idle frames: %zu allocations in 60\n", made );

    // A resize draws all of it.
    ui.resize( 300.0F, 800.0F );
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 0.0F, 0.0F, 300.0F, 800.0F } ) );

    pad_paints_without_allocating();
    card_paints_without_allocating();
    wrapped_text_paints_without_allocating();
    taken_out_children_leave_their_containers();

    std::printf( "redraw_test: passed\n" );
    return 0;
}
