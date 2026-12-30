// Sheet: a small task at the screen's foot, used one way everywhere. Checks
// where it opens and what it focuses, that the main action runs on Enter in
// a field and on Ctrl+Enter, and not on Enter where Enter is the widget's
// own (a focused button), that an action is told while the sheet is open
// (its field read then) and the sheet goes after unless the action stays,
// that Close, Escape and a tap outside tell nothing, a disabled main action,
// an action that closes the sheet itself or opens the next step's, and how
// its room is shared.

#include <stdio.h>
#include <stdlib.h>

import sq.app;
import sq.function;
import sq.gui;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "sheet_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );             \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;
using Color = sq::graphics::Color;
using sq::app::Key;
using sq::app::KeyModifiers;

/// Text is 8 by 16 a character.
class Recording final : public Painter
{
    public:
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &, Color ) override {}
        void stroke_rectangle( const Rectangle &, Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &, Color ) override
        {}
        void draw_text( std::string_view, float, float, Color ) override {}
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

constexpr std::uint32_t rename_id = 1;
constexpr std::uint32_t next_id = 2;

/// What the sheets told: each action, what the field held then, and closes.
struct Told
{
        std::vector<std::uint32_t> acted;
        std::vector<std::string> read;
        int closed = 0;
        Popups *popups = nullptr; ///< set: the action closes its sheet itself
        Widget *owner = nullptr;  ///< set: the action opens the next step's sheet
        Sheet *next = nullptr;    ///< that sheet
};

void acted( void *context, Sheet &sheet, std::uint32_t id )
{
    auto &told = *static_cast<Told *>( context );
    told.acted.push_back( id );
    told.read.emplace_back( sheet.field() != nullptr ? sheet.field()->text() : "" );
    if( told.popups != nullptr ) {
        told.popups->close( sheet );
    }
    if( told.owner != nullptr ) {
        auto next = std::make_unique<Sheet>();
        next->set_title( "Next step" );
        next->add_close();
        told.next = Sheet::open( std::move( next ), *told.owner );
    }
}

void closed( void *context ) noexcept
{
    ++static_cast<Told *>( context )->closed;
}

/// "Rename to", a field holding `name`, Rename (the main one), Next (stays), Cancel.
std::unique_ptr<Sheet> rename_sheet( Told &told, std::string name = "main.cpp" )
{
    auto sheet = std::make_unique<Sheet>();
    sheet->set_title( "Rename to" );
    sheet->body().add( std::make_unique<TextField>( std::move( name ) ) ).fill_x().grow_x();
    sheet->add_action( rename_id, "Rename" );
    sheet->add_action( next_id, "Next", { .stays = true } );
    sheet->add_close( "Cancel" );
    sheet->set_on_run( sq::bind_front<&acted>( &told ) );
    return sheet;
}

/// Tap the middle of `widget`, as a finger would.
void tap( Ui &ui, const Widget &widget )
{
    const Rectangle at = root_bounds( widget );
    const float x = at.x + ( at.width / 2.0F );
    const float y = at.y + ( at.height / 2.0F );
    static_cast<void>( ui.pointer( PointerAction::down, x, y ) );
    static_cast<void>( ui.pointer( PointerAction::up, x, y ) );
}

void building()
{
    Told told;
    auto sheet = rename_sheet( told );
    CHECK( sheet->title() == "Rename to" && sheet->action_count() == 3 );
    CHECK( sheet->field() != nullptr && sheet->field()->text() == "main.cpp" );
    CHECK( sheet->action_at( 0 ) != nullptr && sheet->action_at( 0 )->text() == "Rename" );
    CHECK( sheet->action_at( 3 ) == nullptr );

    // Run outside a Ui: told, with nothing to close; one it lacks is not run.
    CHECK( sheet->run( rename_id ) && told.acted == std::vector<std::uint32_t>{ rename_id } );
    CHECK( told.read.back() == "main.cpp" );
    CHECK( sheet->run( Sheet::closes ) && told.acted.size() == 1 ); // Cancel tells nothing
    CHECK( !sheet->run( 99 ) );
    sheet->action_at( 0 )->set_enabled( false );
    CHECK( !sheet->run( rename_id ) && told.acted.size() == 1 );

    // No title: none; a title set empty after one: shown as none.
    Sheet bare;
    CHECK( bare.title().empty() && bare.field() == nullptr && bare.action_count() == 0 );
    bare.set_title( "" );
    CHECK( bare.title().empty() );

    // In no Ui: it does not open (and is freed).
    Space alone;
    CHECK( Sheet::open( rename_sheet( told ), alone ) == nullptr );
    CHECK( Sheet::open( nullptr, alone ) == nullptr );
    std::printf( "building: titled, filled, run alone\n" );
}

void placement()
{
    Recording painter;
    Ui ui( 400.0F, 480.0F );
    Widget &owner = ui.set_content( std::make_unique<Space>() );
    ui.layout( painter );
    Told told;

    Sheet *sheet = Sheet::open( rename_sheet( told ), owner, sq::bind_front<&closed>( &told ) );
    CHECK( sheet != nullptr && ui.count() == 1 && ui.top() == sheet );
    // Its field has the focus, so the keyboard is up for it.
    CHECK( ui.focused() == sheet->field() );
    ui.layout( painter );
    // At the foot, the screen's width.
    CHECK( sheet->x() == 0.0F && sheet->width() == 400.0F );
    CHECK( sheet->y() + sheet->height() == 480.0F );
    // The title, the field and the actions in order, the margins around them.
    const Rectangle field = root_bounds( *sheet->field() );
    const Rectangle rename = root_bounds( *sheet->action_at( 0 ) );
    const Rectangle cancel = root_bounds( *sheet->action_at( 2 ) );
    CHECK( field.x >= Sheet::margin && field.y > sheet->y() + Sheet::margin );
    CHECK( rename.y >= field.y + field.height + Sheet::margin );
    CHECK( rename.y + rename.height <= 480.0F - Sheet::margin + 0.5F );
    CHECK( rename.x < cancel.x && rename.y == cancel.y );
    sheet->close();
    CHECK( ui.count() == 0 && told.closed == 1 && told.acted.empty() );

    // Taller than the room it has: the body gets what is left, the actions
    // keep their height at the foot.
    auto tall = std::make_unique<Sheet>();
    tall->set_title( "Places" );
    for( int i = 0; i < 40; ++i ) {
        tall->body().add( std::make_unique<Label>( "a place" ) ).fill_x().grow_x();
        tall->body().row();
    }
    tall->add_close();
    sheet = Sheet::open( std::move( tall ), owner, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    CHECK( sheet->height() < 480.0F );
    const Rectangle close = root_bounds( *sheet->action_at( 0 ) );
    CHECK( close.y + close.height <= 480.0F - Sheet::margin + 0.5F && close.height > 0.0F );
    CHECK( ui.focused() == nullptr ); // nothing to type in: nothing focused
    CHECK( ui.key_down( Key::escape ) && ui.count() == 0 && told.closed == 2 );

    // A note: wrapped text in the body is as tall as all its lines (it once
    // got the height of one, so only its first word showed).
    auto note = std::make_unique<Sheet>();
    note->set_title( "Load a plugin library" );
    auto text = std::make_unique<Label>(
        "Loaded usr/lib/sqplugin/libsqplugin-hello.so from this app's files. It answered: "
        "hello from a library, built for plugin step 1" );
    text->set_overflow( TextOverflow::wrap );
    Label *said = text.get();
    note->body().add( std::move( text ) ).fill_x().grow_x();
    note->add_close();
    sheet = Sheet::open( std::move( note ), owner, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    // 120 characters at 8 a character in under 400: three lines and more.
    CHECK( said->height() >= 3.0F * 16.0F );
    CHECK( root_bounds( *sheet->action_at( 0 ) ).y >= root_bounds( *said ).y + said->height() );
    sheet->close();
    std::printf( "placement: at the foot, field focused, the body squeezed, wrapped text whole\n" );
}

void keys()
{
    Recording painter;
    Ui ui( 400.0F, 480.0F );
    Widget &owner = ui.set_content( std::make_unique<Space>() );
    ui.layout( painter );
    Told told;

    // Enter in the field: the main action, told what was typed, then closed.
    Sheet *sheet = Sheet::open( rename_sheet( told, "" ), owner, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    CHECK( ui.text_input( "util.cpp" ) );
    CHECK( ui.key_down( Key::enter ) );
    CHECK( told.acted == std::vector<std::uint32_t>{ rename_id } &&
           told.read.back() == "util.cpp" );
    CHECK( ui.count() == 0 && told.closed == 1 );

    // Enter on a field it opened with: the same.
    sheet = Sheet::open( rename_sheet( told ), owner, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    CHECK( ui.key_down( Key::enter ) && told.acted.size() == 2 && ui.count() == 0 );
    CHECK( told.read.back() == "main.cpp" && told.closed == 2 );

    // Escape: closed, told nothing.
    sheet = Sheet::open( rename_sheet( told ), owner, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    CHECK( ui.key_down( Key::escape ) && ui.count() == 0 && told.acted.size() == 2 );
    CHECK( told.closed == 3 );

    // The main action disabled: Enter runs nothing, and the sheet stays.
    sheet = Sheet::open( rename_sheet( told ), owner, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    sheet->action_at( 0 )->set_enabled( false );
    static_cast<void>( ui.key_down( Key::enter ) );
    CHECK( told.acted.size() == 2 && ui.count() == 1 );
    sheet->close();

    // A button in the body focused: Enter presses it, not the main action;
    // Ctrl+Enter runs the main action from anywhere in the sheet.
    int pressed = 0;
    auto with_button = rename_sheet( told );
    Button &own = static_cast<Button &>(
        with_button->body()
            .add( std::make_unique<Button>( "Pick", [&pressed] { ++pressed; } ) )
            .widget() );
    sheet = Sheet::open( std::move( with_button ), owner, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    CHECK( ui.focus( own ) );
    static_cast<void>( ui.key_down( Key::enter ) );
    CHECK( pressed == 1 && told.acted.size() == 2 && ui.count() == 1 );
    CHECK( ui.key_down( Key::enter, KeyModifiers{ .control = true } ) );
    CHECK( told.acted.size() == 3 && told.acted.back() == rename_id && ui.count() == 0 );
    std::printf( "keys: Enter in a field, Ctrl+Enter, a button's own Enter, Escape\n" );
}

void touch()
{
    Recording painter;
    Ui ui( 400.0F, 480.0F );
    Widget &owner = ui.set_content( std::make_unique<Space>() );
    ui.layout( painter );
    Told told;

    // An action that stays: told, open still.
    Sheet *sheet = Sheet::open( rename_sheet( told ), owner, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    tap( ui, *sheet->action_at( 1 ) );
    CHECK( told.acted == std::vector<std::uint32_t>{ next_id } && ui.count() == 1 );
    // A tap between its widgets stays on it.
    static_cast<void>( ui.pointer( PointerAction::down, 2.0F, 478.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 2.0F, 478.0F ) );
    CHECK( ui.count() == 1 );
    // Cancel: closed, told nothing.
    ui.layout( painter );
    tap( ui, *sheet->action_at( 2 ) );
    CHECK( told.acted.size() == 1 && ui.count() == 0 && told.closed == 1 );

    // The main action: told while open (its field read), then closed.
    sheet = Sheet::open( rename_sheet( told, "lib.cpp" ), owner, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    tap( ui, *sheet->action_at( 0 ) );
    CHECK( told.acted.back() == rename_id && told.read.back() == "lib.cpp" );
    CHECK( ui.count() == 0 && told.closed == 2 );

    // A tap outside: closed, told nothing.
    sheet = Sheet::open( rename_sheet( told ), owner, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    static_cast<void>( ui.pointer( PointerAction::down, 200.0F, 10.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 200.0F, 10.0F ) );
    CHECK( ui.count() == 0 && told.acted.size() == 2 && told.closed == 3 );
    std::printf( "touch: an action that stays, Cancel, the main one, outside\n" );
}

void freed_by_its_action()
{
    Recording painter;
    Ui ui( 400.0F, 480.0F );
    Widget &owner = ui.set_content( std::make_unique<Space>() );
    ui.layout( painter );
    Told told;
    told.popups = &ui;

    // Run outside a tap, by an action that closes the sheet itself: the
    // close waits until it has been told, and the sheet goes once.
    Sheet *sheet = Sheet::open( rename_sheet( told ), owner, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    CHECK( sheet->run( rename_id ) );
    CHECK( ui.count() == 0 && told.closed == 1 && told.acted.size() == 1 );

    // In a tap the close waits until the tap is done: closed once.
    sheet = Sheet::open( rename_sheet( told ), owner, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    tap( ui, *sheet->action_at( 0 ) );
    CHECK( ui.count() == 0 && told.closed == 2 && told.acted.size() == 2 );
    std::printf( "freed by its action: nothing touched after\n" );
}

void next_step()
{
    Recording painter;
    Told told; // before the Ui: a sheet still open says it closed as the Ui goes
    Ui ui( 400.0F, 480.0F );
    Widget &owner = ui.set_content( std::make_unique<Space>() );
    ui.layout( painter );
    told.owner = &owner;

    // The action opens the next step's sheet: this one goes, that one stays.
    Sheet *sheet = Sheet::open( rename_sheet( told ), owner, sq::bind_front<&closed>( &told ) );
    ui.layout( painter );
    CHECK( ui.key_down( Key::enter ) );
    CHECK( told.next != nullptr && ui.count() == 1 && ui.top() == told.next );
    CHECK( told.closed == 1 && told.next->title() == "Next step" );
    told.next->close();

    // The same from code, outside a tap or a key.
    sheet = Sheet::open( rename_sheet( told ), owner, sq::bind_front<&closed>( &told ) );
    told.next = nullptr;
    CHECK( sheet->run( rename_id ) );
    CHECK( told.next != nullptr && ui.count() == 1 && ui.top() == told.next );
    CHECK( told.closed == 2 );
    // An action that stays and opens one: both open, the new one on top.
    told.next->close();
    sheet = Sheet::open( rename_sheet( told ), owner, sq::bind_front<&closed>( &told ) );
    CHECK( sheet->run( next_id ) && ui.count() == 2 && ui.top() == told.next );
    std::printf( "next step: a sheet its action opens stays\n" );
}

/// Told: opens the next step's sheet through the slot it is given.
struct Slotted
{
        SheetSlot *slot = nullptr;
        Widget *owner = nullptr;
        int acted = 0;
};

void slot_acted( void *context, Sheet & /*sheet*/, std::uint32_t /*id*/ )
{
    auto &said = *static_cast<Slotted *>( context );
    ++said.acted;
    auto next = std::make_unique<Sheet>();
    next->set_title( "Next step" );
    next->add_close();
    static_cast<void>( said.slot->open( std::move( next ), *said.owner ) );
}

void slot()
{
    Recording painter;
    Ui ui( 400.0F, 480.0F );
    Widget &owner = ui.set_content( std::make_unique<Space>() );
    ui.layout( painter );
    Told told;

    {
        SheetSlot sheets;
        CHECK( sheets.get() == nullptr );
        // Held while open; forgotten once it closes, by Close or from code.
        Sheet *sheet = sheets.open( rename_sheet( told ), owner );
        CHECK( sheet != nullptr && sheets.get() == sheet && ui.count() == 1 );
        ui.layout( painter );
        tap( ui, *sheet->action_at( 2 ) ); // Cancel
        CHECK( ui.count() == 0 && sheets.get() == nullptr );
        static_cast<void>( sheets.open( rename_sheet( told ), owner ) );
        sheets.close();
        CHECK( ui.count() == 0 && sheets.get() == nullptr );
        sheets.close(); // none: nothing

        // Another closes the last: one open, the new one held.
        Sheet *first = sheets.open( rename_sheet( told ), owner );
        Sheet *second = sheets.open( rename_sheet( told, "b.cpp" ), owner );
        CHECK( first != second && ui.count() == 1 && ui.top() == second && sheets.get() == second );

        // An action, in a tap, opens the next step's sheet through the slot:
        // the slot holds that one once the first is freed after the tap.
        Slotted said{ .slot = &sheets, .owner = &owner };
        auto asks = std::make_unique<Sheet>();
        asks->add_action( rename_id, "Go" );
        asks->set_on_run( sq::bind_front<&slot_acted>( &said ) );
        Sheet *asking = sheets.open( std::move( asks ), owner );
        ui.layout( painter );
        tap( ui, *asking->action_at( 0 ) );
        CHECK( said.acted == 1 && ui.count() == 1 && sheets.get() == ui.top() );
        CHECK( sheets.get()->title() == "Next step" );

        // A slot that goes closes what it holds.
    }
    CHECK( ui.count() == 0 );
    {
        // One whose sheet went already: nothing.
        SheetSlot sheets;
        Sheet *sheet = sheets.open( rename_sheet( told ), owner );
        sheet->close();
        CHECK( ui.count() == 0 && sheets.get() == nullptr );
    }
    std::printf( "slot: one held, forgotten when freed, the next step's kept\n" );
}

} // namespace

int main()
{
    building();
    placement();
    keys();
    touch();
    freed_by_its_action();
    next_step();
    slot();
    std::printf( "sheet_test: passed\n" );
    return 0;
}
