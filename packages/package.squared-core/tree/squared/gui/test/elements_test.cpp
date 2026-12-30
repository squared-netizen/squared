// Every element a layout can have (1.79.0): each node type has a sample here,
// so one added to NodeType without a file form, a widget or a name fails. The
// sample is read, checked, built, and found again by its path; and what the
// newer ones refuse is said.

#include <stdio.h>

import sq.gui;
import sq.messaging;
import std;

using namespace sq::gui;
namespace data = sq::data;

namespace
{

// A test fails loudly, with its line, in any build.
#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "elements_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );          \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

constexpr std::string_view names_json = R"({ "names": {
  "a.bool":   { "type": "bool",   "verbs": ["state", "set"] },
  "a.int":    { "type": "int",    "verbs": ["state", "set"] },
  "a.number": { "type": "number", "verbs": ["state", "set"] },
  "a.text":   { "type": "text",   "verbs": ["state", "set"] },
  "a.place":  { "type": "vec2",   "verbs": ["state", "set"] },
  "game.act": {                   "verbs": ["do"] },
  "item.name": { "type": "text",  "verbs": ["state"], "uid": true },
  "bag":      { "list": "item" }
} })";

struct Sample final
{
        NodeType type;
        std::string_view json;
};

constexpr std::array samples{
    Sample{ NodeType::label, R"({ "type": "label", "text": "a", "bind": "a.text" })" },
    Sample{ NodeType::button, R"({ "type": "button", "text": "Go", "tap": "do game.act" })" },
    Sample{ NodeType::check_box, R"({ "type": "check_box", "text": "On", "bind": "a.bool" })" },
    Sample{ NodeType::text_field, R"({ "type": "text_field", "bind": "a.text" })" },
    Sample{ NodeType::slider,
            R"({ "type": "slider", "min": 0, "max": 9, "bind": "a.number" })" },
    Sample{ NodeType::progress_bar, R"({ "type": "progress_bar", "bind": "a.number" })" },
    Sample{ NodeType::image, R"({ "type": "image", "text": "castle" })" },
    Sample{ NodeType::separator, R"({ "type": "separator" })" },
    Sample{ NodeType::table, R"({ "type": "table", "rows": [[{ "type": "label", "text": "a" }]] })" },
    Sample{ NodeType::scroll,
            R"({ "type": "scroll", "node": { "type": "label", "text": "a" } })" },
    Sample{ NodeType::stack,
            R"({ "type": "stack", "nodes": [{ "type": "label", "text": "a" }] })" },
    Sample{ NodeType::list, R"({ "type": "list", "bind": "bag",
                                 "row": { "type": "label", "text": "?", "bind": "item.name" } })" },
    Sample{ NodeType::custom, R"({ "type": "custom", "name": "map" })" },
    Sample{ NodeType::space, R"({ "type": "space" })" },
    Sample{ NodeType::choice,
            R"({ "type": "choice", "items": ["Easy", "Hard"], "bind": "a.int" })" },
    Sample{ NodeType::number_field,
            R"({ "type": "number_field", "min": 0, "max": 9, "bind": "a.int" })" },
    Sample{ NodeType::help, R"({ "type": "help", "text": "What it does" })" },
    Sample{ NodeType::flow, R"({ "type": "flow", "nodes": [{ "type": "label", "text": "a" },
                                                          { "type": "label", "text": "b" }] })" },
    Sample{ NodeType::tabs, R"({ "type": "tabs", "items": ["A", "B"],
                                 "nodes": [{ "type": "label", "text": "a" },
                                           { "type": "label", "text": "b" }] })" },
    Sample{ NodeType::drawer, R"({ "type": "drawer", "edge": "left",
                                   "node": { "type": "label", "text": "a" } })" },
    Sample{ NodeType::toggle, R"({ "type": "toggle", "text": "Run", "bind": "a.bool" })" },
    Sample{ NodeType::radio, R"({ "type": "radio", "items": ["Easy", "Hard"], "vertical": true,
                                  "bind": "a.text" })" },
    Sample{ NodeType::text_area, R"({ "type": "text_area", "bind": "a.text" })" },
    Sample{ NodeType::selectable_text, R"({ "type": "selectable_text", "text": "Words" })" },
    Sample{ NodeType::search_bar,
            R"({ "type": "search_bar", "text": "Find an item", "bind": "a.text" })" },
    Sample{ NodeType::card, R"({ "type": "card", "text": "Rope", "items": ["30 m", "Dry"],
                                 "tap": "do game.act" })" },
    Sample{ NodeType::swipe_key, R"({ "type": "swipe_key", "text": "Act", "tap": "do game.act",
                                      "n": "Up", "tap_n": "set a.int 1", "sw": "Out",
                                      "tap_sw": "back", "e": "Said, not sent" })" },
    Sample{ NodeType::joystick, R"({ "type": "joystick", "bind": "a.place" })" },
    Sample{ NodeType::track_pad,
            R"({ "type": "track_pad", "bind": "a.place", "tap": "do game.act" })" },
    Sample{ NodeType::tree, R"({ "type": "tree", "name": "files" })" },
};
static_assert( samples.size() == node_type_count, "a sample for each node type" );

NameSchema schema_of_test()
{
    NameSchema schema;
    FileProblems problems;
    data::JsonValue root;
    CHECK( read_json( "names.json", names_json, root, problems ) );
    CHECK( read_names( "names.json", root, schema, problems ) );
    return schema;
}

struct Scratch final
{
        std::array<LayoutNode, 32> nodes{};
        std::array<char, 1024> text{};
        std::array<float, 64> numbers{};
        std::array<NodeExtra, 32> extras{};
        std::array<ClassRule, 4> rules{};
};

std::vector<std::string> problems_of( std::string_view node, Scratch &scratch, Layout &made )
{
    static const NameSchema schema = schema_of_test();
    const std::string json = std::format( R"({{ "kind": "screen", "rows": [[{}]] }})", node );
    FileProblems problems;
    data::JsonValue root;
    CHECK( read_json( "t.json", json, root, problems ) );
    LayoutWriter out( scratch.nodes, scratch.text, scratch.numbers, scratch.extras, scratch.rules,
                      "t", LayoutKind::screen );
    if( read_layout( "t.json", root, schema, {}, out, problems ) ) {
        made = out.layout();
    }
    std::vector<std::string> lines;
    for( const FileProblem &p : problems ) {
        lines.push_back( p.where + ": " + p.what );
    }
    return lines;
}

struct Built final
{
        std::vector<std::string> sent;
        std::string asked;
        Widget *made = nullptr;
};

class NoFiles final : public TreeModel
{
    public:
        void children( Tree & /*tree*/, std::uint64_t parent, TreeChildren &out ) override
        {
            if( parent == root ) {
                out.add( 1, "one" );
            }
        }
};

NoFiles no_files;

LayoutHooks hooks_of( Built &built )
{
    LayoutHooks hooks;
    hooks.context = &built;
    hooks.tapped = []( void *context, std::string_view line ) noexcept {
        static_cast<Built *>( context )->sent.emplace_back( line );
    };
    hooks.custom = []( void *, std::string_view ) -> std::unique_ptr<Widget> {
        return std::make_unique<Separator>();
    };
    hooks.tree = []( void *context, std::string_view name ) -> TreeModel * {
        static_cast<Built *>( context )->asked = name;
        return name == "files" ? &no_files : nullptr;
    };
    return hooks;
}

void every_type_is_read_checked_and_built()
{
    const Skin skin;
    for( std::size_t i = 0; i < samples.size(); ++i ) {
        const Sample &one = samples[i];
        CHECK( static_cast<std::size_t>( one.type ) == i ); // in the enum's order, none missing
        CHECK( one.json.find( std::format( "\"{}\"", node_type_name( one.type ) ) ) !=
               std::string_view::npos );
        Scratch scratch;
        Layout layout;
        const std::vector<std::string> problems = problems_of( one.json, scratch, layout );
        for( const std::string &line : problems ) {
            std::fprintf( stderr, "%.*s: %s\n", static_cast<int>( node_type_name( one.type ).size() ), node_type_name( one.type ).data(), line.c_str() );
        }
        CHECK( problems.empty() );
        CHECK( layout.nodes()[0].type == one.type );
        CHECK( check( layout ).ok() );
        Table root;
        Built built;
        const LayoutCheck made = instantiate( layout, root, skin, hooks_of( built ) );
        if( !made.ok() ) {
            const std::string_view why = problem_text( made.problem );
            std::fprintf( stderr, "%.*s\n", static_cast<int>( why.size() ), why.data() );
        }
        // An image's picture is the skin's: this one has none.
        CHECK( made.ok() || one.type == NodeType::image );
        CHECK( root.child_count() == 1 );
        // What is inside a holder has a path a file's walk gives too.
        data::JsonValue file;
        FileProblems ignored;
        CHECK( read_json( "t.json", std::format( R"({{ "rows": [[{}]] }})", one.json ), file,
                          ignored ) );
        const std::vector<LayoutVisit> visits = layout_visits( file );
        CHECK( visits.size() == layout.nodes().size() );
        for( std::size_t at = 0; at < visits.size(); ++at ) {
            CHECK( layout_path( layout, at ) == visits[at].path );
        }
    }
}

void a_swipe_keeps_each_way()
{
    Scratch scratch;
    Layout layout;
    const Sample &key = samples[static_cast<std::size_t>( NodeType::swipe_key )];
    CHECK( problems_of( key.json, scratch, layout ).empty() );
    CHECK( layout.extra( 0, swipe_label( 0 ) ) == "Up" );
    CHECK( layout.extra( 0, swipe_tap( 0 ) ) == "set a.int 1" );
    CHECK( layout.extra( 0, swipe_label( 5 ) ) == "Out" );
    CHECK( layout.extra( 0, swipe_tap( 2 ) ).empty() );
    Table root;
    Built built;
    const Skin skin;
    CHECK( instantiate( layout, root, skin, hooks_of( built ) ).ok() );
    const SwipeKey *made = actor_cast<SwipeKey>( root.child_at( 0 ) );
    CHECK( made != nullptr && made->label( -1 ) == "Act" && made->label( 0 ) == "Up" &&
           made->label( 5 ) == "Out" && made->label( 1 ).empty() );
}

void what_is_wrong_is_said()
{
    const auto one = []( std::string_view json ) {
        Scratch scratch;
        Layout layout;
        const std::vector<std::string> lines = problems_of( json, scratch, layout );
        CHECK( lines.size() == 1 );
        return lines.front();
    };
    CHECK( one( R"({ "type": "swipe_key", "text": "Act", "tap_n": "back" })" )
               .starts_with( "t.json: rows[0][0].tap_n: a swipe nobody sees" ) );
    CHECK( one( R"({ "type": "swipe_key", "text": "Act", "n": "Up", "tap_n": "do no.such" })" )
               .starts_with( "t.json: rows[0][0].tap_n" ) );
    CHECK( one( R"({ "type": "radio" })" ).find( "its items" ) != std::string::npos );
    CHECK( one( R"({ "type": "card", "items": ["a"] })" ).find( "title" ) != std::string::npos );
    CHECK( one( R"({ "type": "tree" })" ).find( "Stage::tree" ) != std::string::npos );
    CHECK( one( R"({ "type": "joystick", "bind": "a.text" })" ).find( ".bind" ) !=
           std::string::npos );
    CHECK( one( R"({ "type": "toggle", "text": "a", "tap": "back" })" ).find( "tap" ) !=
           std::string::npos );

    // A tree nobody gave a model is empty, and says so.
    Scratch scratch;
    Layout layout;
    CHECK( problems_of( R"({ "type": "tree", "name": "lost" })", scratch, layout ).empty() );
    Table root;
    Built built;
    const Skin skin;
    const LayoutCheck made = instantiate( layout, root, skin, hooks_of( built ) );
    CHECK( !made.ok() && made.problem == LayoutProblem::unknown_tree && built.asked == "lost" );
    CHECK( root.child_count() == 1 );
}

void a_radio_group_keeps_one()
{
    struct Told final
    {
            int times = 0;
            std::size_t last = RadioGroup::none;
    } told;
    RadioGroup group( { "a", "b", "c" } );
    CHECK( group.selected() == RadioGroup::none && !group.across() );
    group.set_on_change(
        []( void *context, RadioGroup &, std::size_t index ) {
            auto &t = *static_cast<Told *>( context );
            ++t.times;
            t.last = index;
        },
        &told );
    group.set_selected( 1 );
    group.set_selected( 1 );
    CHECK( told.times == 1 && told.last == 1 );
    group.set_selected( 9 );
    CHECK( told.times == 2 && group.selected() == RadioGroup::none );
    group.set_selected( 2 );
    group.set_items( { "a", "b" } );
    CHECK( group.selected() == RadioGroup::none && group.items().size() == 2 );
    group.set_across( true );
    CHECK( group.across() );
}

} // namespace

int main()
{
    every_type_is_read_checked_and_built();
    a_swipe_keeps_each_way();
    what_is_wrong_is_said();
    a_radio_group_keeps_one();
    std::printf( "elements: all assertions passed\n" );
    return 0;
}
