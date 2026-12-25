// Tree: rows that open and close, asked of a model only when a branch opens,
// kept as 24 bytes and their words, and drawn only where they are on the
// screen. Checks the rows a model's answers make, taps, holds, drags and
// keys, a reload that keeps what was open and chosen, the rows a change
// redraws, an idle frame's allocations, and the memory a row costs beside a
// Button a row.

#include <stdio.h>
#include <stdlib.h>

import sq.app;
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
            std::fprintf( stderr, "tree_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );              \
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

/// Folders from a map: what it was asked, and what it was told.
class Files final : public TreeModel
{
    public:
        struct Node
        {
                std::uint64_t id = 0;
                std::string name;
                bool branch = false;
                bool open = false;
        };
        std::map<std::uint64_t, std::vector<Node>> kids;
        int asked = 0;
        /// What it was told: a activated, o opened, s shut, c chosen, h held.
        std::vector<std::pair<char, std::uint64_t>> told;

        Files()
        {
            kids[root] = { { 1, "src", true }, { 2, "docs", true }, { 3, "README.md" } };
            kids[1] = { { 10, "gui", true }, { 11, "main.cpp" } };
            kids[10] = { { 100, "tree.cpp" }, { 101, "list.cpp" } };
            kids[2] = { { 20, "intro.md" } };
        }
        void children( Tree &, std::uint64_t parent, TreeChildren &out ) override
        {
            ++asked;
            const auto found = kids.find( parent );
            if( found == kids.end() ) {
                return;
            }
            for( const Node &node : found->second ) {
                out.add( node.id, node.name, TreeItem{ .branch = node.branch, .open = node.open } );
            }
        }
        void activated( Tree &, std::uint64_t id ) override { told.emplace_back( 'a', id ); }
        void toggled( Tree &, std::uint64_t id, bool open ) override
        {
            told.emplace_back( open ? 'o' : 's', id );
        }
        void selected( Tree &, std::uint64_t id ) override { told.emplace_back( 'c', id ); }
        void held( Tree &, std::uint64_t id, float, float ) override
        {
            told.emplace_back( 'h', id );
        }
        [[nodiscard]] bool last( char kind, std::uint64_t id ) const
        {
            return !told.empty() && told.back().first == kind && told.back().second == id;
        }
};

/// Every branch holds itself, opened at once: a cycle, as a link loop makes.
class Loop final : public TreeModel
{
    public:
        void children( Tree &, std::uint64_t, TreeChildren &out ) override
        {
            out.add( 7, "loop", TreeItem{ .branch = true, .open = true } );
        }
};

/// `count` rows at the top level, the fourth a branch of five.
class Many final : public TreeModel
{
    public:
        explicit Many( std::uint64_t count )
            : count_( count )
        {}
        void children( Tree &, std::uint64_t parent, TreeChildren &out ) override
        {
            std::array<char, 32> name{};
            if( parent == 1'000'000 ) {
                for( std::uint64_t i = 0; i < 5; ++i ) {
                    const int n = std::snprintf( name.data(), name.size(), "part_%05llu.cpp",
                                                 static_cast<unsigned long long>( i ) );
                    out.add( 2'000'000 + i, std::string_view( name.data(), std::size_t( n ) ) );
                }
                return;
            }
            for( std::uint64_t i = 0; i < count_; ++i ) {
                if( i == 3 ) {
                    out.add( 1'000'000, "branch", TreeItem{ .branch = true } );
                    continue;
                }
                const int n = std::snprintf( name.data(), name.size(), "file_%05llu.cpp",
                                             static_cast<unsigned long long>( i ) );
                out.add( i + 1, std::string_view( name.data(), std::size_t( n ) ) );
            }
        }

    private:
        std::uint64_t count_;
};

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

/// The rows' words, top to bottom, joined by spaces, a level's depth as dots.
std::string shown( const Tree &tree )
{
    std::string all;
    for( std::uint32_t row = 0; row < tree.row_count(); ++row ) {
        if( row > 0 ) {
            all += ' ';
        }
        all.append( tree.depth_at( row ), '.' );
        all += tree.text_at( row );
    }
    return all;
}

void rows_from_the_model()
{
    Files files;
    Tree tree( &files );

    // Only the first level is asked for; a shut branch's children are not.
    CHECK( files.asked == 1 );
    CHECK( shown( tree ) == "src docs README.md" );
    CHECK( tree.branch_at( 0 ) && !tree.branch_at( 2 ) && !tree.is_open( 1 ) );
    CHECK( tree.row_of( 3 ) == 2 && tree.id_at( 1 ) == 2 && tree.row_of( 99 ) == Tree::no_row );

    // Opened: asked once, its children after it, the model told.
    CHECK( tree.expand( 1 ) && files.asked == 2 && files.last( 'o', 1 ) );
    CHECK( shown( tree ) == "src .gui .main.cpp docs README.md" );
    CHECK( !tree.expand( 1 ) && !tree.expand( 3 ) && files.asked == 2 ); // open, a leaf
    CHECK( tree.expand( 10 ) );
    CHECK( shown( tree ) == "src .gui ..tree.cpp ..list.cpp .main.cpp docs README.md" );

    // Shut: its rows go, and the model is not asked; opened again, asked
    // again, and what was open inside it is shut (nothing of it was kept).
    const int asked = files.asked;
    CHECK( tree.collapse( 1 ) && files.asked == asked && files.last( 's', 1 ) );
    CHECK( shown( tree ) == "src docs README.md" );
    CHECK( tree.toggle( 1 ) && files.asked == asked + 1 && !tree.is_open( 10 ) );

    // Shutting a branch that holds the choice chooses the branch.
    CHECK( tree.select( 11 ) && tree.selected() == 11 );
    CHECK( tree.collapse( 1 ) && tree.selected() == 1 );
    CHECK( !files.last( 'c', 1 ) ); // select() is the caller's: the model is not told

    // reveal: the path opened, the last chosen.
    const std::array<std::uint64_t, 3> path{ 1, 10, 101 };
    CHECK( tree.reveal( path ) && tree.selected() == 101 && tree.is_open( 10 ) );
    CHECK( shown( tree ) == "src .gui ..tree.cpp ..list.cpp .main.cpp docs README.md" );

    // reload: asked again for every open branch; what was open stays open,
    // what was chosen stays chosen.
    files.kids[10].push_back( { 102, "button.cpp" } );
    const int before = files.asked;
    tree.reload();
    CHECK( files.asked == before + 3 ); // the root, src, gui
    CHECK( shown( tree ) ==
           "src .gui ..tree.cpp ..list.cpp ..button.cpp .main.cpp docs README.md" );
    CHECK( tree.selected() == 101 && tree.row_of( 101 ) == 3 );

    // One branch reloaded: only it is asked; a chosen row that went is no
    // longer chosen.
    files.kids[10].erase( files.kids[10].begin() + 1 ); // list.cpp
    tree.reload( 10 );
    CHECK( files.asked == before + 4 );
    CHECK( shown( tree ) == "src .gui ..tree.cpp ..button.cpp .main.cpp docs README.md" );
    CHECK( !tree.has_selection() && tree.selected() == 0 );

    // Opened at once: a branch the model marks open is opened as it comes.
    files.kids[TreeModel::root][1].open = true;
    tree.set_model( &files );
    CHECK( shown( tree ) == "src docs .intro.md README.md" );

    // A cycle stops at max_depth.
    Loop loop;
    tree.set_model( &loop );
    CHECK( tree.row_count() == std::uint32_t{ Tree::max_depth } + 1 );
    CHECK( tree.depth_at( Tree::max_depth ) == Tree::max_depth );
    tree.set_model( nullptr );
    CHECK( tree.row_count() == 0 );

    // Long words are kept to 65535 bytes, cut between characters.
    Files wide;
    wide.kids[TreeModel::root] = { { 5, std::string( 70'000, 'x' ) } };
    tree.set_model( &wide );
    CHECK( tree.text_at( 0 ).size() == 65'535 );
    std::printf( "model: rows asked for only as branches open\n" );
}

void touch_and_keys()
{
    Recording painter;
    Files files;
    Ui ui( 400.0F, 480.0F );
    Tree &tree = static_cast<Tree &>( ui.set_content( std::make_unique<Tree>( &files ) ) );
    ui.layout( painter );
    CHECK( tree.row_height() == 48.0F ); // the default style: the touch size
    CHECK( tree.row_at( 10.0F ) == 0 && tree.row_at( 110.0F ) == 2 );
    CHECK( tree.row_at( 200.0F ) == Tree::no_row ); // below the rows

    // A tap on a leaf: chosen and activated.
    CHECK( ui.pointer( PointerAction::down, 50.0F, 110.0F ) );
    CHECK( ui.pointer( PointerAction::up, 52.0F, 112.0F ) );
    CHECK( tree.selected() == 3 && files.last( 'a', 3 ) );

    // A tap on a branch: chosen and opened.
    static_cast<void>( ui.pointer( PointerAction::down, 50.0F, 10.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 50.0F, 10.0F ) );
    CHECK( tree.selected() == 1 && tree.is_open( 1 ) && files.last( 'o', 1 ) );

    // Held still: the model's, chosen, and no tap at the lift.
    const std::size_t was = files.told.size();
    static_cast<void>( ui.pointer( PointerAction::down, 50.0F, 60.0F ) ); // gui
    static_cast<void>( frame( ui, painter, Tree::hold_seconds + 0.1 ) );
    CHECK( files.last( 'h', 10 ) && tree.selected() == 10 );
    static_cast<void>( ui.pointer( PointerAction::up, 50.0F, 60.0F ) );
    CHECK( files.last( 'h', 10 ) && !tree.is_open( 10 ) && files.told.size() == was + 2 );

    // Moved off before the lift: no tap.
    static_cast<void>( ui.pointer( PointerAction::down, 50.0F, 10.0F ) );
    static_cast<void>( ui.pointer( PointerAction::move, 90.0F, 12.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 90.0F, 12.0F ) );
    CHECK( tree.is_open( 1 ) && tree.selected() == 10 );

    // Keys, focused: up and down, right opens and goes in, left goes out
    // and shuts; at an end the key is left for the focus to move on.
    tree.set_model( &files );
    files.told.clear();
    CHECK( ui.focus( tree ) );
    CHECK( ui.key_down( Key::down ) && tree.selected() == 1 && files.last( 'c', 1 ) );
    CHECK( !tree.key_down( Key::up ) ); // the first row
    CHECK( ui.key_down( Key::right ) && tree.is_open( 1 ) && tree.selected() == 1 );
    CHECK( ui.key_down( Key::right ) && tree.selected() == 10 );
    CHECK( ui.key_down( Key::left ) && tree.selected() == 1 ); // gui is shut: its parent
    CHECK( ui.key_down( Key::left ) && !tree.is_open( 1 ) );
    CHECK( !tree.key_down( Key::left ) ); // a shut row at the top

    // vim's: j, k, g, G.
    CHECK( ui.text_input( "j" ) && tree.selected() == 2 );
    CHECK( ui.text_input( "G" ) && tree.selected() == 3 );
    CHECK( ui.text_input( "k" ) && tree.selected() == 2 );
    CHECK( ui.text_input( "g" ) && tree.selected() == 1 );
    CHECK( !ui.text_input( "x" ) );

    // Enter activates a leaf, opens or shuts a branch; Space opens or shuts.
    CHECK( ui.key_down( Key::enter ) && tree.is_open( 1 ) );
    CHECK( ui.key_down( Key::down ) && ui.key_down( Key::down ) && tree.selected() == 11 );
    CHECK( ui.key_down( Key::enter ) && files.last( 'a', 11 ) );
    CHECK( ui.key_down( Key::up ) && ui.key_down( Key::space ) && tree.is_open( 10 ) );
    CHECK( ui.key_down( Key::space ) && !tree.is_open( 10 ) );
    CHECK( ui.key_down( Key::end ) && tree.selected() == 3 );
    CHECK( ui.key_down( Key::home ) && tree.selected() == 1 );

    // A drag scrolls, and taps nothing.
    Many many( 100 );
    tree.set_model( &many );
    files.told.clear();
    ui.layout( painter );
    static_cast<void>( ui.pointer( PointerAction::down, 50.0F, 300.0F ) );
    static_cast<void>( ui.pointer( PointerAction::move, 50.0F, 280.0F ) );
    static_cast<void>( ui.pointer( PointerAction::move, 50.0F, 100.0F ) );
    static_cast<void>( ui.pointer( PointerAction::up, 50.0F, 100.0F ) );
    CHECK( tree.scroll_y() == 200.0F && !tree.has_selection() );
    CHECK( tree.row_at( 0.0F ) == 4 ); // 200 / 48: the fifth row at the top

    // The keys scroll the choice into view.
    CHECK( ui.key_down( Key::end ) && tree.selected() == 100 );
    CHECK( tree.scroll_y() == ( 100.0F * 48.0F ) - 480.0F ); // the last row at the foot
    std::printf( "input: taps, holds, drags and keys\n" );
}

void redraw()
{
    Recording painter;
    Many many( 100 );
    Ui ui( 400.0F, 480.0F );
    Tree &tree = static_cast<Tree &>( ui.set_content( std::make_unique<Tree>( &many ) ) );
    ui.layout( painter );
    const Rectangle window{ 0.0F, 0.0F, 400.0F, 480.0F };
    CHECK( same( ui.sign( painter ), window ) );
    CHECK( nothing( frame( ui, painter, 1.0 / 60.0 ) ) );

    // Only the rows on the screen are drawn: ten of a hundred and one.
    painter.texts = 0;
    ui.paint( painter );
    CHECK( painter.texts == 11 ); // ten rows' words and the branch's mark
    std::printf( "drawn: %d words for %u rows\n", painter.texts, tree.row_count() );

    // A choice moved by a key: the two rows, nothing else. (The first key
    // shows the focus ring, which is all of it.)
    CHECK( ui.focus( tree ) );
    static_cast<void>( ui.key_down( Key::down ) );
    static_cast<void>( frame( ui, painter, 1.0 / 60.0 ) );
    static_cast<void>( ui.key_down( Key::down ) );
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 0.0F, 0.0F, 400.0F, 96.0F } ) );
    CHECK( nothing( frame( ui, painter, 1.0 / 60.0 ) ) );

    // A branch opened: it and the rows below it.
    CHECK( tree.expand( 1'000'000 ) );
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 0.0F, 144.0F, 400.0F, 336.0F } ) );
    CHECK( tree.collapse( 1'000'000 ) );
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 0.0F, 144.0F, 400.0F, 336.0F } ) );

    // A press shown, and let go by a drag: the one row.
    static_cast<void>( ui.pointer( PointerAction::down, 50.0F, 300.0F ) ); // row 6
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), Rectangle{ 0.0F, 288.0F, 400.0F, 48.0F } ) );

    // Scrolled: all of it.
    static_cast<void>( ui.pointer( PointerAction::move, 50.0F, 280.0F ) );
    static_cast<void>( ui.pointer( PointerAction::move, 50.0F, 270.0F ) );
    CHECK( same( frame( ui, painter, 1.0 / 60.0 ), window ) );
    static_cast<void>( ui.pointer( PointerAction::up, 50.0F, 270.0F ) );
    static_cast<void>( frame( ui, painter, 1.0 / 60.0 ) );

    // An idle second: nothing drawn, no frame asked for, nothing allocated.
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
    std::printf( "idle second: %d of 60 frames drawn, %zu allocations\n", drawn, made );

    // Moving the choice, and drawing it, allocates nothing either.
    const std::size_t moving = allocations;
    for( int i = 0; i < 20; ++i ) {
        static_cast<void>( tree.key_down( Key::down ) );
        static_cast<void>( frame( ui, painter, 1.0 / 60.0 ) );
    }
    CHECK( allocations == moving );
    std::printf( "20 key presses: %zu allocations\n", allocations - moving );
}

void memory()
{
    constexpr std::uint64_t count = 10'000;
    Many many( count );

    // A Tree of 10,000 rows.
    const std::size_t tree_start = allocated_bytes;
    auto tree = std::make_unique<Tree>( &many );
    const std::size_t tree_bytes = allocated_bytes - tree_start;
    CHECK( tree->row_count() == count );
    const double per_row = static_cast<double>( tree->memory_used() ) / double( count );
    CHECK( per_row < 80.0 ); // 24 bytes and 14 of words, and what the vectors keep to grow

    // The same rows as a Button each in a Table, as a tree built of widgets.
    const std::size_t table_start = allocated_bytes;
    auto table = std::make_unique<Table>();
    std::array<char, 32> name{};
    for( std::uint64_t i = 0; i < count; ++i ) {
        const int n = std::snprintf( name.data(), name.size(), "file_%05llu.cpp",
                                     static_cast<unsigned long long>( i ) );
        table->add( std::make_unique<Button>( std::string( name.data(), std::size_t( n ) ) ) );
        table->row();
    }
    const std::size_t table_bytes = allocated_bytes - table_start;
    CHECK( tree->memory_used() * 3 < table_bytes );
    std::printf( "memory: Tree %.1f bytes a row held, %zu allocated building %llu rows; "
                 "a Button a row: %.1f bytes a row allocated\n",
                 per_row, tree_bytes, static_cast<unsigned long long>( count ),
                 static_cast<double>( table_bytes ) / double( count ) );
}

void styles()
{
    // The skin's own: a phone's touch-high rows, and a keyboard's smaller.
    Skin plain;
    CHECK( plain.tree_style( "default" ).row_height == plain.minimum_touch_size );
    CHECK( plain.tree_style( "dense" ).row_height < plain.minimum_touch_size );
    CHECK( &plain.tree_style( "nothing such" ) == &plain.tree_style( "default" ) );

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
    const TreeStyle &tree = skin.tree_style( "default" );
    CHECK( tree.row_height == 50.0F && tree.selected && tree.pressed );
    CHECK( same_color( tree.text, t.text ) && same_color( tree.selected_text, t.accent_text ) );
    const TreeStyle &dense = skin.tree_style( "dense" );
    CHECK( dense.row_height < 50.0F && dense.row_height >= 24.0F && dense.guide.alpha > 0.0F );

    // A style chosen by name; one the skin lacks draws as "default".
    Recording painter;
    Files files;
    Ui ui( 400.0F, 480.0F, skin );
    Tree &shown_tree = static_cast<Tree &>( ui.set_content( std::make_unique<Tree>( &files ) ) );
    shown_tree.set_style( "dense" );
    ui.layout( painter );
    CHECK( shown_tree.row_height() == dense.row_height );
    shown_tree.set_style( "nothing such" );
    ui.layout( painter );
    CHECK( shown_tree.row_height() == 50.0F );
    std::printf( "styles: default, dense, from tokens\n" );
}

} // namespace

/// Text 8 a byte; every word drawn kept.
class Words final : public Painter
{
    public:
        std::vector<std::string> drawn;
        [[nodiscard]] Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const Rectangle &, Color ) override {}
        void stroke_rectangle( const Rectangle &, Color, float ) override {}
        void draw_region( const sq::graphics::TextureRegion &, const Rectangle &, Color ) override
        {}
        void draw_text( std::string_view text, float, float, Color ) override
        {
            drawn.emplace_back( text );
        }
        void push_clip( const Rectangle & ) override {}
        void pop_clip() override {}
};

/// One leaf, its name `name`.
class One final : public TreeModel
{
    public:
        explicit One( std::string name )
            : name_( std::move( name ) )
        {}
        void children( Tree &, std::uint64_t parent, TreeChildren &out ) override
        {
            if( parent == root ) {
                out.add( 1, name_ );
            }
        }

    private:
        std::string name_;
};

/// A name wider than its row ends with "…" at a whole character, never past the edge.
void long_names()
{
    Words painter;
    One model( "SqRefactorModuleRename" ); // 22 bytes: 176 units
    Ui ui( 120.0F, 480.0F );
    Tree &tree = static_cast<Tree &>( ui.set_content( std::make_unique<Tree>( &model ) ) );
    ui.layout( painter );
    ui.paint( painter );
    CHECK( painter.drawn.size() == 2 && painter.drawn[1] == "…" );
    const std::string &cut = painter.drawn[0];
    CHECK( !cut.empty() && std::string_view( "SqRefactorModuleRename" ).starts_with( cut ) );
    CHECK( 8.0F * static_cast<float>( cut.size() + 3 ) <= tree.width() ); // "…" is 3 bytes here

    // Wide enough: the whole name, no "…".
    One short_name( "SqBuild" );
    tree.set_model( &short_name );
    ui.layout( painter );
    painter.drawn.clear();
    ui.paint( painter );
    CHECK( painter.drawn == std::vector<std::string>{ "SqBuild" } );

    // The fit itself: whole UTF-8 characters, as many as fit with "…".
    CHECK( ellipsis_fit( painter, "abcdef", 48.0F, nullptr ) == 6 ); // fits whole
    CHECK( ellipsis_fit( painter, "abcdef", 40.0F, nullptr ) == 2 ); // 2 and "…" (24) in 40
    CHECK( ellipsis_fit( painter, "caf\xC3\xA9 au lait", 56.0F, nullptr ) == 3 ); // never half of é
    CHECK( ellipsis_fit( painter, "abcdef", 4.0F, nullptr ) == 0 );               // "…" alone

    // A list that grows down and then scrolls: as high as all its rows.
    Many twenty( 20 );
    Tree grows( &twenty );
    const Skin skin;
    const float eight = grows.preferred_size( painter, skin ).height;
    grows.set_preferred_rows( std::numeric_limits<std::uint32_t>::max() );
    CHECK( grows.most_preferred_rows() == std::numeric_limits<std::uint32_t>::max() );
    CHECK( grows.preferred_size( painter, skin ).height == eight / 8.0F * 20.0F );
    CHECK( grows.minimum_size( painter, skin ).height == eight / 8.0F ); // still one row at least
}

/// A pocket and its fill: words and a detail (1.67.0).
class Pockets final : public TreeModel
{
    public:
        void children( Tree &, std::uint64_t parent, TreeChildren &out ) override
        {
            if( parent == root ) {
                out.add( 1, "left pocket", TreeItem{ .branch = true, .open = true },
                         "1 item, 0.4 of 0.6 L" );
                out.add( 2, "right pocket", {}, "" );
            } else if( parent == 1 ) {
                out.add( 10, "phone", {}, "0.2 kg" );
            }
        }
};

/// Rows with a detail: its words kept beside the row's, drawn on a second
/// line only when the tree shows detail lines, and let go with the row.
void details()
{
    Words painter;
    Pockets model;
    Ui ui( 480.0F, 480.0F );
    Tree &tree = static_cast<Tree &>( ui.set_content( std::make_unique<Tree>( &model ) ) );
    CHECK( tree.row_count() == 3 );
    CHECK( tree.text_at( 0 ) == "left pocket" && tree.detail_at( 0 ) == "1 item, 0.4 of 0.6 L" );
    CHECK( tree.text_at( 1 ) == "phone" && tree.detail_at( 1 ) == "0.2 kg" );
    CHECK( tree.detail_at( 2 ).empty() && tree.detail_at( 99 ).empty() );

    // Off: one line a row, no detail drawn.
    ui.layout( painter );
    const float one = tree.row_height();
    ui.paint( painter );
    CHECK( std::ranges::find( painter.drawn, "0.2 kg" ) == painter.drawn.end() );

    // On: two lines a row, the detail under the words.
    tree.set_detail_lines( true );
    CHECK( tree.detail_lines() );
    ui.layout( painter );
    CHECK( tree.row_height() >= 2.0F * 16.0F && tree.row_height() >= one );
    painter.drawn.clear();
    ui.paint( painter );
    CHECK( std::ranges::find( painter.drawn, "0.2 kg" ) != painter.drawn.end() );
    CHECK( std::ranges::find( painter.drawn, "1 item, 0.4 of 0.6 L" ) != painter.drawn.end() );

    // Shut and opened again: the detail comes back with the row.
    CHECK( tree.collapse( 1 ) && tree.row_count() == 2 );
    CHECK( tree.expand( 1 ) && tree.detail_at( 1 ) == "0.2 kg" );
}

int main()
{
    details();
    long_names();
    rows_from_the_model();
    touch_and_keys();
    redraw();
    memory();
    styles();
    std::printf( "tree_test: passed\n" );
    return 0;
}
