// Popups and Choice: a widget opens a popup through popups_of; the Ui places
// it under its anchor (over it when there is no room beneath, a sheet when
// there is room neither side), keeps it above everything, closes it at a
// press outside it (which does nothing else), on Escape, with the pane its
// owner is in, and when its owner goes. A Choice opens its list as one: a
// tap chooses, a drag scrolls, the keys move and choose.

#include <stdio.h>

import sq.gui;
import sq.app;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "choice_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );            \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq::gui;

/// Text is 8 by 16 a character; the text drawn is kept.
class Recording final : public Painter
{
    public:
        std::vector<std::string> texts;

        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &, sq::graphics::Color ) override {}
        void stroke_rectangle( const Rectangle &, sq::graphics::Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &,
                          sq::graphics::Color ) override
        {}
        void draw_text( std::string_view text, float, float, sq::graphics::Color ) override
        {
            texts.emplace_back( text );
        }
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

[[nodiscard]] bool near( float a, float b )
{
    return std::fabs( a - b ) < 0.001F;
}

/// A tap as a finger makes it: never still, it moves a little between down and up.
void tap( Ui &ui, float x, float y )
{
    static_cast<void>( ui.pointer( PointerAction::down, x, y ) );
    static_cast<void>( ui.pointer( PointerAction::move, x + 1.0F, y + 1.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, x + 1.0F, y + 1.0F ) );
}

[[nodiscard]] std::vector<std::string> numbers( int count )
{
    std::vector<std::string> items;
    for( int i = 0; i < count; ++i ) {
        items.push_back( "item " + std::to_string( i ) );
    }
    return items;
}

} // namespace

int main()
{
    Ui ui( 400.0F, 800.0F );
    Recording painter;
    const float item = ui.skin().choice_style( "default" ).item_height;

    int taps = 0;
    std::vector<std::size_t> told;
    auto content = std::make_unique<LinearLayout>();
    auto &choice = static_cast<Choice &>( content->add(
        std::make_unique<Choice>( std::vector<std::string>{ "Off", "On", "Auto" } ) ) );
    auto &button = static_cast<Button &>(
        content->add( std::make_unique<Button>( "Behind", [&taps] { ++taps; } ) ) );
    choice.set_on_change(
        []( void *context, Choice &, std::size_t i ) {
            static_cast<std::vector<std::size_t> *>( context )->push_back( i );
        },
        &told );
    ui.set_content( std::move( content ) );
    ui.layout( painter );

    // Closed: the value, chosen at the start (item 0).
    CHECK( choice.selected() == 0 && choice.text() == "Off" && !choice.is_open() );
    CHECK( popups_of( choice ) == &ui );
    Choice alone( { "a" } ); // in no Ui: no popups, and open does nothing
    CHECK( popups_of( alone ) == nullptr );
    alone.open();
    CHECK( !alone.is_open() );

    // A tap opens the list under it, as wide as it at least.
    const Rectangle box = root_bounds( choice );
    tap( ui, box.x + 5.0F, box.y + 5.0F );
    CHECK( choice.is_open() && ui.count() == 1 );
    ui.layout( painter );
    const Actor *list = ui.top();
    CHECK( near( list->y(), box.y + box.height ) && near( list->x(), box.x ) );
    CHECK( list->width() >= box.width - 0.001F );
    CHECK( near( list->height(), 3.0F * item ) ); // the default list has no insets

    // Painted over the content: its items.
    painter.texts.clear();
    ui.paint( painter );
    CHECK( std::ranges::count( painter.texts, std::string( "Auto" ) ) == 1 );

    // A tap on an item chooses it and closes the list.
    tap( ui, list->x() + 5.0F, list->y() + ( 2.5F * item ) );
    CHECK( choice.selected() == 2 && choice.text() == "Auto" && !choice.is_open() );
    CHECK( ui.count() == 0 && told == std::vector<std::size_t>{ 2 } );

    // A press outside closes it and does nothing else: the button is not tapped.
    tap( ui, box.x + 5.0F, box.y + 5.0F );
    CHECK( choice.is_open() );
    const Rectangle behind = root_bounds( button );
    const float bx = behind.x + ( behind.width * 0.5F );
    const float by = behind.y + ( behind.height * 0.5F );
    tap( ui, 399.0F, 799.0F ); // far from the list
    CHECK( !choice.is_open() && taps == 0 );
    tap( ui, bx, by ); // closed: taps reach the screen again
    CHECK( taps == 1 );

    // A tap on the open Choice closes it (the press is outside the list).
    tap( ui, box.x + 5.0F, box.y + 5.0F );
    CHECK( choice.is_open() );
    tap( ui, box.x + 5.0F, box.y + 5.0F );
    CHECK( !choice.is_open() );

    // Keys (focused by the keys, as a tap opens it but leaves the focus,
    // touch mode; Escape closes): Enter opens; Up, Enter chooses; Space
    // opens; Escape closes.
    tap( ui, box.x + 5.0F, box.y + 5.0F );
    CHECK( choice.is_open() && ui.key_down( sq::app::Key::escape ) && !choice.is_open() );
    CHECK( ui.focus( choice ) );
    CHECK( ui.key_down( sq::app::Key::enter ) && choice.is_open() );
    CHECK( choice.highlighted() == 2 );
    CHECK( ui.key_down( sq::app::Key::up ) && choice.highlighted() == 1 );
    CHECK( ui.key_down( sq::app::Key::enter ) && !choice.is_open() && choice.selected() == 1 );
    CHECK( ui.key_down( sq::app::Key::space ) && choice.is_open() );
    CHECK( ui.key_down( sq::app::Key::escape ) && !choice.is_open() );
    CHECK( choice.selected() == 1 );

    // set_selected: told; one out of range is nothing; set_items keeps the
    // chosen while it is still an item.
    told.clear();
    choice.set_selected( 0 );
    choice.set_selected( 9 );
    CHECK( choice.selected() == Choice::none &&
           told == std::vector<std::size_t>{ 0, Choice::none } );
    choice.set_placeholder( "Pick one" );
    CHECK( choice.text() == "Pick one" );
    choice.set_selected( 1 );
    choice.set_items( { "x", "y", "z", "w" } );
    CHECK( choice.selected() == 1 && choice.text() == "y" );
    choice.set_items( { "x" } );
    CHECK( choice.selected() == Choice::none );

    // Many items: the list shows `most_items` and scrolls; a drag does not choose.
    choice.set_items( numbers( 30 ) );
    choice.set_selected( 0 );
    tap( ui, box.x + 5.0F, box.y + 5.0F );
    ui.layout( painter );
    list = ui.top();
    const float most = ui.skin().choice_style( "default" ).most_items;
    CHECK( near( list->height(), most * item ) );
    const float lx = list->x() + 5.0F;
    const float ly = list->y() + list->height() - 5.0F;
    static_cast<void>( ui.pointer( PointerAction::down, lx, ly ) );
    static_cast<void>( ui.pointer( PointerAction::move, lx, ly - 100.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, lx, ly - 100.0F ) );
    CHECK( choice.is_open() && choice.selected() == 0 ); // scrolled, nothing chosen
    painter.texts.clear();
    ui.paint( painter );
    CHECK( std::ranges::count( painter.texts, std::string( "item 0" ) ) == 1 ); // the box shows it
    CHECK( std::ranges::count( painter.texts, std::string( "item 9" ) ) ==
           1 ); // the list, scrolled
    // A tap on the first row shown chooses what scrolled there.
    tap( ui, lx, list->y() + ( item * 0.5F ) );
    CHECK( !choice.is_open() && choice.selected() > 0 );

    // No room beneath: over the anchor. Room neither side: a sheet.
    Ui small( 400.0F, 300.0F );
    auto lower = std::make_unique<LinearLayout>();
    lower->add( std::make_unique<Space>( Size{ 10.0F, 200.0F } ) );
    auto &low = static_cast<Choice &>(
        lower->add( std::make_unique<Choice>( std::vector<std::string>{ "a", "b", "c" } ) ) );
    small.set_content( std::move( lower ) );
    small.layout( painter );
    const Rectangle low_box = root_bounds( low );
    low.open();
    small.layout( painter );
    const Actor *above = small.top();
    CHECK( near( above->y() + above->height(), low_box.y ) );
    low.close();
    low.set_items( numbers( 30 ) );
    low.open();
    small.layout( painter );
    const Actor *sheet = small.top();
    CHECK( near( sheet->x(), 0.0F ) && near( sheet->width(), 400.0F ) );
    CHECK( near( sheet->y() + sheet->height(), 300.0F ) );

    // A popup goes with its owner's pane, and when its owner goes.
    auto pane_made = std::make_unique<PaneFrame>();
    auto pane_choice = std::make_unique<Choice>( std::vector<std::string>{ "p", "q" } );
    Choice &in_pane = *pane_choice;
    pane_made->content_table().add( std::move( pane_choice ) );
    PaneFrame &pane = small.show_pane( std::move( pane_made ) );
    small.layout( painter );
    in_pane.open();
    CHECK( small.count() == 2 ); // low's sheet, and this
    small.close_pane( pane );
    CHECK( small.count() == 1 && low.is_open() );
    small.set_content( std::make_unique<LinearLayout>() ); // low goes: its list too
    CHECK( small.count() == 0 );

    // A Ui that goes first closes its popups; their owners are told.
    {
        auto ui2 = std::make_unique<Ui>( 400.0F, 800.0F );
        auto &c = static_cast<Choice &>(
            ui2->set_content( std::make_unique<Choice>( std::vector<std::string>{ "a", "b" } ) ) );
        c.open();
        CHECK( c.is_open() );
        ui2.reset();
    }

    // The token skin draws a choice too.
    CHECK( ui.skin().choice_style( "nowhere" ).item_height > 0.0F );

    std::puts( "choice_test: all passed" );
    return 0;
}
