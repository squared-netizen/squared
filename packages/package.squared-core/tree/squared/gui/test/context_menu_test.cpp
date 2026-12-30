// ContextMenu: what a long press offers, as a popup that exists only while
// it is open. Checks where it opens (under the finger, over it, a sheet),
// taps that choose and taps that do not, a drag through a long menu, the
// keys (given to the menu wherever the focus is, typed text kept from what
// is under it), the items a moved highlight redraws, an idle frame's
// allocations, a menu's weight beside a sheet of Buttons, and its styles.

#include <stdio.h>
#include <stdlib.h>

import sq.app;
import sq.function;
import sq.gui;

import std;

namespace
{

std::size_t allocations = 0;
std::size_t allocated_bytes = 0;

} // namespace

void *operator new( std::size_t size )
{
    ++allocations;
    allocated_bytes += size;
    void *p = std::malloc( size == 0 ? 1 : size ); // NOLINT(cppcoreguidelines-no-malloc)
    if( p == nullptr ) {
        std::abort();
    }
    return p;
}
void *operator new( std::size_t size, std::align_val_t align )
{
    ++allocations;
    allocated_bytes += size;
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
            std::fprintf( stderr, "context_menu_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );      \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;
using Color = sq::graphics::Color;
using sq::app::Key;

/// Text is 8 by 16 a character; the words drawn are counted.
class Recording final : public Painter
{
    public:
        int texts = 0;
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &, Color ) override {}
        void stroke_rectangle( const Rectangle &, Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &, Color ) override
        {}
        void draw_text( std::string_view, float, float, Color ) override { ++texts; }
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

constexpr std::uint32_t rename_id = 1;
constexpr std::uint32_t copy_path_id = 2;
constexpr std::uint32_t delete_id = 3;

/// What the menus told: the ids chosen, and how many closed.
struct Told
{
        std::vector<std::uint32_t> chosen;
        int closed = 0;
};

void chosen( void *context, std::uint32_t id )
{
    static_cast<Told *>( context )->chosen.push_back( id );
}

void closed( void *context ) noexcept
{
    ++static_cast<Told *>( context )->closed;
}

/// What sqIDE offers on a file: a title, two items, a line, a danger.
/// Its size, in the default skin and 8 by 16 text: the title 36 high, each
/// item 48, the line 9 (189); "Rename", 24 and ":rename" its widest (128),
/// 12 each side (152), the least width 160.
std::unique_ptr<ContextMenu> file_menu( Told &told )
{
    auto menu = std::make_unique<ContextMenu>();
    menu->set_title( "main.cpp" );
    menu->add( rename_id, "Rename", ":rename", {}, 'r' );
    menu->add( copy_path_id, "Copy path" );
    menu->add_separator();
    menu->add( delete_id, "Delete", {}, MenuFlags{ .danger = true }, 'd' );
    menu->set_on_choose( sq::bind_front<&chosen>( &told ) );
    return menu;
}

/// Twenty items, "item 00" to "item 19", ids 0 to 19: taller than the window.
std::unique_ptr<ContextMenu> long_menu( Told &told )
{
    auto menu = std::make_unique<ContextMenu>();
    std::array<char, 16> name{};
    for( std::uint32_t i = 0; i < 20; ++i ) {
        const int n = std::snprintf( name.data(), name.size(), "item %02u", i );
        menu->add( i, std::string_view( name.data(), std::size_t( n ) ) );
    }
    menu->set_on_choose( sq::bind_front<&chosen>( &told ) );
    return menu;
}

[[nodiscard]] bool nothing( const Rectangle &r )
{
    return !( r.width > 0.0F && r.height > 0.0F );
}

[[nodiscard]] bool same( const Rectangle &a, const Rectangle &b )
{
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

[[nodiscard]] bool same_color( const Color &a, const Color &b )
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

/// One frame as the Stage makes it: act, lay out, sign. The area changed.
Rectangle frame( Ui &ui, Recording &painter, double delta )
{
    ui.update( delta );
    ui.layout( painter );
    return ui.sign( painter );
}

void items()
{
    Told told;
    auto menu = file_menu( told );
    CHECK( menu->item_count() == 3 && menu->title() == "main.cpp" );
    CHECK( menu->label_at( 0 ) == "Rename" && menu->hint_at( 0 ) == ":rename" );
    CHECK( menu->label_at( 2 ).empty() && menu->index_of( delete_id ) == 3 );
    CHECK( menu->index_of( 99 ) == ContextMenu::none );

    // A title set after the items: their words still theirs.
    menu->set_title( "a much longer name.cpp" );
    CHECK( menu->label_at( 1 ) == "Copy path" && menu->hint_at( 0 ) == ":rename" );
    menu->set_title( "main.cpp" );
    CHECK( menu->label_at( 3 ) == "Delete" && menu->title() == "main.cpp" );

    // Long words cut, not inside a character.
    ContextMenu cut;
    std::string words( 300, 'x' );
    words[254] = '\xC3';
    words[255] = '\xA9';
    cut.add( 1, words );
    CHECK( cut.label_at( 0 ).size() == 254 );

    // Not in a Ui, or empty: it does not open (and is freed).
    Space alone;
    CHECK( ContextMenu::open( file_menu( told ), alone, 0.0F, 0.0F ) == nullptr );
    Ui ui( 400.0F, 480.0F );
    Widget &owner = ui.set_content( std::make_unique<Space>() );
    CHECK( ContextMenu::open( std::make_unique<ContextMenu>(), owner, 0.0F, 0.0F ) == nullptr );
    CHECK( ui.count() == 0 );

    // Chosen outside a Ui: told, with no popup to close; a disabled item,
    // or one it lacks, is not chosen.
    CHECK( menu->choose( delete_id ) && told.chosen.back() == delete_id );
    CHECK( !menu->choose( 99 ) );
    CHECK( menu->set_enabled( copy_path_id, false ) && !menu->choose( copy_path_id ) );
    CHECK( menu->set_enabled( copy_path_id, true ) && menu->choose( copy_path_id ) );
    CHECK( !menu->set_enabled( 99, false ) );
    std::printf( "items: added, titled, cut, chosen\n" );
}

void placement()
{
    Recording painter;
    Ui ui( 400.0F, 480.0F );
    Widget &owner = ui.set_content( std::make_unique<Space>() );
    ui.layout( painter );
    Told told;

    // Under the finger: its top left where the finger is, as wide as its words.
    ContextMenu *menu = ContextMenu::open( file_menu( told ), owner, 100.0F, 50.0F,
                                           sq::bind_front<&closed>( &told ) );
    CHECK( menu != nullptr && ui.count() == 1 && ui.top() == menu );
    ui.layout( painter );
    CHECK( menu->x() == 100.0F && menu->y() == 50.0F );
    CHECK( menu->width() == 160.0F && menu->height() == 189.0F );
    CHECK( same( menu->item_bounds( 0 ), Rectangle{ 0.0F, 36.0F, 160.0F, 48.0F } ) );
    CHECK( same( menu->item_bounds( 2 ), Rectangle{ 0.0F, 132.0F, 160.0F, 9.0F } ) );
    CHECK( menu->item_at( 40.0F ) == 0 && menu->item_at( 100.0F ) == 1 );
    CHECK( menu->item_at( 10.0F ) == ContextMenu::none );  // the title
    CHECK( menu->item_at( 135.0F ) == ContextMenu::none ); // the line
    menu->close();
    CHECK( ui.count() == 0 && told.closed == 1 && told.chosen.empty() );

    // No room under the finger: over it.
    menu = ContextMenu::open( file_menu( told ), owner, 100.0F, 400.0F,
                              sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    CHECK( menu->y() == 211.0F );
    CHECK( ui.key_down( Key::escape ) && ui.count() == 0 && told.closed == 2 );

    // At the right edge: kept on the screen.
    menu = ContextMenu::open( file_menu( told ), owner, 350.0F, 50.0F,
                              sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    CHECK( menu->x() == 240.0F );
    menu->close();

    // Room neither side: a sheet at the foot, the window's width, at most
    // 60% of its height; a drag scrolls it, and chooses nothing.
    menu = ContextMenu::open( long_menu( told ), owner, 100.0F, 200.0F,
                              sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    CHECK( menu->x() == 0.0F && menu->width() == 400.0F );
    CHECK( menu->height() == 288.0F && menu->y() == 192.0F );
    CHECK( menu->keeps_drag( 0.0F, 10.0F ) && !menu->keeps_drag( 10.0F, 0.0F ) );
    static_cast<void>( ui.pointer( PointerAction::down, 50.0F, 300.0F ) );
    static_cast<void>( ui.pointer( PointerAction::move, 50.0F, 290.0F ) );
    static_cast<void>( ui.pointer( PointerAction::move, 50.0F, 200.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 50.0F, 200.0F ) );
    CHECK( menu->scroll_y() == 100.0F && told.chosen.empty() && ui.count() == 1 );
    // Then a tap: the item there now, scrolled.
    static_cast<void>( ui.pointer( PointerAction::down, 50.0F, 202.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 50.0F, 202.0F ) );
    CHECK( told.chosen == std::vector<std::uint32_t>{ 2 } && ui.count() == 0 );
    CHECK( told.closed == 4 );
    std::printf( "placement: under, over, kept on the screen, a sheet\n" );
}

void touch()
{
    Recording painter;
    Ui ui( 400.0F, 480.0F );
    Widget &owner = ui.set_content( std::make_unique<Space>() );
    ui.layout( painter );
    Told told;

    // A tap on Rename (the menu at 100, 50): held, then chosen and closed.
    ContextMenu *menu = ContextMenu::open( file_menu( told ), owner, 100.0F, 50.0F,
                                           sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    CHECK( ui.pointer( PointerAction::down, 120.0F, 96.0F ) );
    CHECK( ui.count() == 1 && menu->highlighted() == 0 && told.chosen.empty() );
    CHECK( ui.pointer( PointerAction::up, 122.0F, 98.0F ) );
    CHECK( told.chosen == std::vector<std::uint32_t>{ rename_id } );
    CHECK( ui.count() == 0 && told.closed == 1 );

    // A disabled item, the title, the line, a press slid off: nothing.
    menu = ContextMenu::open( file_menu( told ), owner, 100.0F, 50.0F,
                              sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    CHECK( menu->set_enabled( copy_path_id, false ) );
    static_cast<void>( ui.pointer( PointerAction::down, 120.0F, 144.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 120.0F, 144.0F ) );
    static_cast<void>( ui.pointer( PointerAction::down, 120.0F, 60.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 120.0F, 60.0F ) );
    static_cast<void>( ui.pointer( PointerAction::down, 120.0F, 186.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 120.0F, 186.0F ) );
    static_cast<void>( ui.pointer( PointerAction::down, 120.0F, 96.0F ) );
    static_cast<void>( ui.pointer( PointerAction::move, 120.0F, 150.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 120.0F, 150.0F ) );
    CHECK( told.chosen.size() == 1 && ui.count() == 1 );

    // A tap outside: closed, nothing chosen, nothing under it touched.
    static_cast<void>( ui.pointer( PointerAction::down, 10.0F, 10.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 10.0F, 10.0F ) );
    CHECK( told.chosen.size() == 1 && ui.count() == 0 && told.closed == 2 );
    std::printf( "touch: a tap chooses, a tap outside closes\n" );
}

/// A choice that opens the next step: another menu, owned by `owner`.
struct NextStep
{
        Widget *owner = nullptr;
        Told told;
};

void open_next( void *context, std::uint32_t id )
{
    auto &step = *static_cast<NextStep *>( context );
    step.told.chosen.push_back( id );
    static_cast<void>( ContextMenu::open( file_menu( step.told ), *step.owner, 10.0F, 10.0F,
                                          sq::bind_front<&closed>( &step.told ) ) );
}

void next_step()
{
    Recording painter;
    Ui ui( 400.0F, 480.0F );
    Widget &owner = ui.set_content( std::make_unique<Space>() );
    ui.layout( painter );

    // Chosen with a tap, the menu opens another (Delete asking once more):
    // the first closes after the tap, the second, opened during it, stays.
    NextStep step;
    step.owner = &owner;
    auto first = file_menu( step.told );
    first->set_on_choose( sq::bind_front<&open_next>( &step ) );
    static_cast<void>( ContextMenu::open( std::move( first ), owner, 100.0F, 50.0F,
                                          sq::bind_front<&closed>( &step.told ) ) );
    ui.layout( painter );
    static_cast<void>( ui.pointer( PointerAction::down, 120.0F, 96.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 122.0F, 98.0F ) );
    CHECK( step.told.chosen == std::vector<std::uint32_t>{ rename_id } );
    CHECK( ui.count() == 1 && step.told.closed == 1 );
    CHECK( ui.key_down( Key::escape ) && ui.count() == 0 && step.told.closed == 2 );

    // Opened for a widget in the menu that closes: it goes with it.
    NextStep inner;
    auto second = file_menu( inner.told );
    second->set_on_choose( sq::bind_front<&open_next>( &inner ) );
    inner.owner = ContextMenu::open( std::move( second ), owner, 100.0F, 50.0F,
                                     sq::bind_front<&closed>( &inner.told ) );
    ui.layout( painter );
    static_cast<void>( ui.pointer( PointerAction::down, 120.0F, 96.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 122.0F, 98.0F ) );
    CHECK( inner.told.chosen == std::vector<std::uint32_t>{ rename_id } );
    CHECK( ui.count() == 0 && inner.told.closed == 2 );
    std::printf( "next step: a popup opened as one closes stays, unless it is that one's\n" );
}

void keys()
{
    Recording painter;
    Ui ui( 400.0F, 480.0F );
    auto &field = static_cast<TextField &>( ui.set_content( std::make_unique<TextField>() ) );
    CHECK( ui.focus( field ) );
    ui.layout( painter );
    Told told;
    const auto open = [&] {
        ContextMenu *menu = ContextMenu::open( file_menu( told ), field, 100.0F, 50.0F,
                                               sq::bind_front<&closed>( &told ) );
        ui.layout( painter );
        return menu;
    };

    // Opened by a touch: nothing lit. The keys are the menu's, the focus the field's.
    ContextMenu *menu = open();
    CHECK( menu->highlighted() == ContextMenu::none );
    CHECK( ui.key_down( Key::down ) && menu->highlighted() == 0 );
    CHECK( ui.key_down( Key::down ) && menu->highlighted() == 1 );
    CHECK( ui.key_down( Key::down ) && menu->highlighted() == 3 ); // the line passed over
    CHECK( ui.key_down( Key::down ) && menu->highlighted() == 3 ); // the end: kept
    CHECK( ui.focused() == &field );
    CHECK( ui.text_input( "k" ) && menu->highlighted() == 1 );
    CHECK( ui.text_input( "g" ) && menu->highlighted() == 0 );
    CHECK( ui.text_input( "G" ) && menu->highlighted() == 3 );
    CHECK( ui.key_down( Key::tab, sq::app::KeyModifiers{ .shift = true } ) &&
           menu->highlighted() == 1 );
    // Typing goes to the menu, not the field under it.
    CHECK( ui.text_input( "x" ) && field.text().empty() );
    CHECK( ui.key_down( Key::enter ) && told.chosen.back() == copy_path_id && ui.count() == 0 );
    CHECK( ui.focused() == &field ); // the field kept the focus all along
    static_cast<void>( ui.text_input( "x" ) );
    CHECK( field.text() == "x" );

    // An item's own key; Escape; q; a d-pad's moves; Back.
    static_cast<void>( open() );
    CHECK( ui.text_input( "d" ) && told.chosen.back() == delete_id && ui.count() == 0 );
    static_cast<void>( open() );
    CHECK( ui.key_down( Key::escape ) && ui.count() == 0 );
    static_cast<void>( open() );
    CHECK( ui.text_input( "q" ) && ui.count() == 0 );
    menu = open();
    CHECK( ui.navigation( sq::app::Navigation::down ) && menu->highlighted() == 0 );
    CHECK( ui.navigation( sq::app::Navigation::activate ) && told.chosen.back() == rename_id );
    static_cast<void>( open() );
    CHECK( ui.navigation( sq::app::Navigation::cancel ) && ui.count() == 0 );

    // Enter with nothing lit lights the first; a second chooses it.
    menu = open();
    CHECK( ui.key_down( Key::enter ) && menu->highlighted() == 0 && ui.count() == 1 );
    CHECK( ui.key_down( Key::enter ) && told.chosen.back() == rename_id && ui.count() == 0 );
    CHECK( told.chosen.size() == 4 && told.closed == 7 );

    // Opened after keys moved the focus: the first item lit, for Enter.
    static_cast<void>( ui.key_down( Key::tab ) );
    menu = open();
    CHECK( menu->highlighted() == 0 );
    CHECK( ui.key_down( Key::escape ) && ui.count() == 0 );

    // A long menu: the highlight kept in view.
    menu =
        ContextMenu::open( long_menu( told ), field, 0.0F, 0.0F, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    CHECK( ui.key_down( Key::end ) && menu->highlighted() == 19 );
    CHECK( menu->scroll_y() == 672.0F ); // 20 items of 48 in 288: its foot at the sheet's
    CHECK( ui.key_down( Key::home ) && menu->highlighted() == 0 && menu->scroll_y() == 0.0F );
    CHECK( ui.key_down( Key::escape ) && ui.count() == 0 );
    std::printf( "keys: the menu's while open, the focus left where it was\n" );
}

void redraw()
{
    Recording painter;
    Ui ui( 400.0F, 480.0F );
    Widget &owner = ui.set_content( std::make_unique<Space>() );
    ui.layout( painter );
    const Rectangle window{ 0.0F, 0.0F, 400.0F, 480.0F };
    CHECK( same( ui.sign( painter ), window ) );
    CHECK( nothing( frame( ui, painter, 1.0 / 60.0 ) ) );

    // Opened: where it is, nothing else; then nothing.
    Told told;
    ContextMenu *menu = ContextMenu::open( file_menu( told ), owner, 100.0F, 50.0F,
                                           sq::bind_front<&closed>( &told ) );
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 100.0F, 50.0F, 160.0F, 189.0F } ) );
    CHECK( nothing( frame( ui, painter, 1.0 / 60.0 ) ) );

    // A key lights the first item: that item; the next, the two; past the
    // line, the two and the line between.
    static_cast<void>( ui.key_down( Key::down ) );
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 100.0F, 86.0F, 160.0F, 48.0F } ) );
    static_cast<void>( ui.key_down( Key::down ) );
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 100.0F, 86.0F, 160.0F, 96.0F } ) );
    static_cast<void>( ui.key_down( Key::down ) );
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 100.0F, 134.0F, 160.0F, 105.0F } ) );
    CHECK( nothing( frame( ui, painter, 1.0 / 60.0 ) ) );

    // A press: the item held.
    static_cast<void>( ui.pointer( PointerAction::down, 120.0F, 96.0F ) );
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 100.0F, 86.0F, 160.0F, 153.0F } ) );
    static_cast<void>( ui.pointer( PointerAction::cancel, 120.0F, 96.0F ) );
    static_cast<void>( frame( ui, painter, 1.0 / 60.0 ) );

    // Idle with the menu open: nothing drawn, nothing allocated.
    static_cast<void>( frame( ui, painter, 1.0 / 60.0 ) );
    const std::size_t before = allocations;
    int drawn = 0;
    for( int i = 0; i < 60; ++i ) {
        if( !nothing( frame( ui, painter, 1.0 / 60.0 ) ) ) {
            ++drawn;
        }
    }
    const std::size_t made = allocations - before;
    CHECK( drawn == 0 && made == 0 );
    std::printf( "idle second, menu open: %d of 60 frames drawn, %zu allocations\n", drawn, made );

    // Keys moving the highlight: nothing allocated either.
    const std::size_t moving = allocations;
    for( int i = 0; i < 20; ++i ) {
        static_cast<void>( ui.key_down( i % 2 == 0 ? Key::up : Key::down ) );
        static_cast<void>( frame( ui, painter, 1.0 / 60.0 ) );
    }
    CHECK( allocations == moving );
    std::printf( "20 key presses in the menu: %zu allocations\n", allocations - moving );

    // Closed: where it was, drawn again without it.
    menu->close();
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 100.0F, 50.0F, 160.0F, 189.0F } ) );
    CHECK( nothing( frame( ui, painter, 1.0 / 60.0 ) ) );
}

void memory()
{
    // sqIDE's file menu as a ContextMenu.
    Told told;
    const std::size_t menu_start = allocated_bytes;
    auto menu = std::make_unique<ContextMenu>();
    menu->set_title( "main.cpp" );
    const std::array<std::string_view, 6> words{ "New file",  "New folder", "Import…",
                                                 "Copy path", "Rename",     "Delete" };
    for( std::uint32_t i = 0; i < words.size(); ++i ) {
        menu->add( i, words[i] );
    }
    const std::size_t menu_bytes = allocated_bytes - menu_start;

    // The same as sqIDE builds it today: a title Label and a Button an item in a Table.
    const std::size_t table_start = allocated_bytes;
    auto table = std::make_unique<Table>();
    table->add( std::make_unique<Label>( "main.cpp" ) );
    table->row();
    for( const std::string_view word : words ) {
        table->add( std::make_unique<Button>( std::string( word ) ) );
        table->row();
    }
    const std::size_t table_bytes = allocated_bytes - table_start;
    CHECK( menu_bytes < table_bytes );
    CHECK( menu->memory_used() < table_bytes );
    std::printf( "memory: a 6-item ContextMenu %zu bytes allocated (%zu held); "
                 "a Label and 6 Buttons in a Table %zu bytes\n",
                 menu_bytes, menu->memory_used(), table_bytes );

    // Closed, it costs nothing: the Ui frees it.
    Recording painter;
    Ui ui( 400.0F, 480.0F );
    Widget &owner = ui.set_content( std::make_unique<Space>() );
    ui.layout( painter );
    const std::size_t before = allocated_bytes;
    static_cast<void>( ContextMenu::open( file_menu( told ), owner, 10.0F, 10.0F ) );
    ui.layout( painter );
    CHECK( ui.count() == 1 && allocated_bytes > before );
    CHECK( ui.key_down( Key::escape ) && ui.count() == 0 );
}

void styles()
{
    // The skin's own: a phone's touch-high items, and a keyboard's smaller.
    Skin plain;
    CHECK( plain.menu_style( "default" ).item_height == plain.minimum_touch_size );
    CHECK( plain.menu_style( "dense" ).item_height < plain.minimum_touch_size );
    CHECK( &plain.menu_style( "nothing such" ) == &plain.menu_style( "default" ) );
    CHECK( plain.menu_style( "default" ).background && plain.menu_style( "default" ).highlighted );

    // Made from a look's tokens.
    Tokens t = dark_tokens();
    t.touch = 50.0F;
    const TokenArt art = make_token_art( t );
    const auto region = [&]( const TokenArt::Piece &p ) {
        return sq::graphics::TextureRegion( p.width, p.height );
    };
    const TokenRegions regions{
        region( art.white ),       region( art.round_fill ),   region( art.round_line ),
        region( art.circle_fill ), region( art.circle_line ),  art.corner,
        region( art.bevel_top ),   region( art.bevel_bottom ), art.bevel
    };
    Skin skin;
    apply_tokens( skin, t, regions );
    const MenuStyle &menu = skin.menu_style( "default" );
    CHECK( menu.item_height == 50.0F && menu.background && menu.highlighted );
    CHECK( same_color( menu.text, t.text ) && same_color( menu.danger_text, t.danger ) );
    CHECK( same_color( menu.muted_text, t.muted_text ) );
    const MenuStyle &dense = skin.menu_style( "dense" );
    CHECK( dense.item_height < 50.0F && dense.item_height >= 24.0F );

    // A style chosen by name; one the skin lacks draws as "default".
    Recording painter;
    Ui ui( 400.0F, 480.0F, skin );
    Widget &owner = ui.set_content( std::make_unique<Space>() );
    ui.layout( painter );
    Told told;
    auto made = file_menu( told );
    made->set_style( "dense" );
    ContextMenu *shown = ContextMenu::open( std::move( made ), owner, 10.0F, 10.0F );
    ui.layout( painter );
    CHECK( shown->item_bounds( 1 ).height == dense.item_height );
    shown->set_style( "nothing such" );
    ui.layout( painter );
    CHECK( shown->item_bounds( 1 ).height == 50.0F );
    std::printf( "styles: default, dense, from tokens\n" );
}

} // namespace

int main()
{
    items();
    placement();
    touch();
    next_step();
    keys();
    redraw();
    memory();
    styles();
    std::printf( "context_menu_test: passed\n" );
    return 0;
}
