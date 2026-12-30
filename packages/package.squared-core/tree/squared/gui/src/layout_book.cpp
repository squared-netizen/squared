module sq.gui;

import sq.data;
import sq.messaging;
import std;

namespace sq::gui
{

namespace
{

namespace fs = std::filesystem;
using data::JsonValue;

void add_problem( FileProblems &problems, std::string where, std::string what )
{
    FileProblem problem;
    problem.where = std::move( where );
    problem.what = std::move( what );
    problems.push_back( std::move( problem ) );
}

[[nodiscard]] std::optional<std::string> read_file( const fs::path &path )
{
    std::ifstream in( path, std::ios::binary );
    if( !in ) {
        return std::nullopt;
    }
    return std::string( std::istreambuf_iterator<char>( in ), std::istreambuf_iterator<char>() );
}

[[nodiscard]] std::string text_of( const JsonValue *value )
{
    const std::string *s = value != nullptr ? value->string_if() : nullptr;
    return s != nullptr ? *s : std::string();
}

/// C++'s keywords, and the names the build's own files use.
constexpr std::string_view keywords[] = {
    "alignas",
    "alignof",
    "and",
    "and_eq",
    "asm",
    "auto",
    "bitand",
    "bitor",
    "bool",
    "break",
    "case",
    "catch",
    "char",
    "char8_t",
    "char16_t",
    "char32_t",
    "class",
    "compl",
    "concept",
    "const",
    "consteval",
    "constexpr",
    "constinit",
    "const_cast",
    "continue",
    "co_await",
    "co_return",
    "co_yield",
    "decltype",
    "default",
    "delete",
    "do",
    "double",
    "dynamic_cast",
    "else",
    "enum",
    "explicit",
    "export",
    "extern",
    "false",
    "float",
    "for",
    "friend",
    "goto",
    "if",
    "inline",
    "int",
    "long",
    "mutable",
    "namespace",
    "new",
    "noexcept",
    "not",
    "not_eq",
    "nullptr",
    "operator",
    "or",
    "or_eq",
    "private",
    "protected",
    "public",
    "register",
    "reinterpret_cast",
    "requires",
    "return",
    "short",
    "signed",
    "sizeof",
    "static",
    "static_assert",
    "static_cast",
    "struct",
    "switch",
    "template",
    "this",
    "thread_local",
    "throw",
    "true",
    "try",
    "typedef",
    "typeid",
    "typename",
    "union",
    "unsigned",
    "using",
    "virtual",
    "void",
    "volatile",
    "wchar_t",
    "while",
    "xor",
    "xor_eq",
    "all",
    "find",
    "names",
    "layouts",
    "sq",
};

void walk_rows( const JsonValue &rows, const std::string &path, int depth,
                std::vector<LayoutVisit> &out );

void walk_node( const JsonValue &node, const std::string &path, int depth,
                std::vector<LayoutVisit> &out )
{
    out.push_back( { path, depth, &node } );
    if( const JsonValue *rows = node.find( "rows" ) ) {
        walk_rows( *rows, path + ".rows", depth + 1, out );
    }
    if( const JsonValue *child = node.find( "node" );
        child != nullptr && child->object_if() != nullptr ) {
        walk_node( *child, path + ".node", depth + 1, out );
    }
    if( const JsonValue *row = node.find( "row" ); row != nullptr && row->object_if() != nullptr ) {
        walk_node( *row, path + ".row", depth + 1, out );
    }
    if( const JsonValue *nodes = node.find( "nodes" );
        nodes != nullptr && nodes->array_if() != nullptr ) {
        std::size_t i = 0;
        for( const JsonValue &each : *nodes->array_if() ) {
            if( each.object_if() != nullptr ) {
                walk_node( each, std::format( "{}.nodes[{}]", path, i ), depth + 1, out );
            }
            ++i;
        }
    }
}

void walk_rows( const JsonValue &rows, const std::string &path, int depth,
                std::vector<LayoutVisit> &out )
{
    const JsonValue::Array *list = rows.array_if();
    if( list == nullptr ) {
        return;
    }
    for( std::size_t r = 0; r < list->size(); ++r ) {
        const JsonValue::Array *cells = ( *list )[r].array_if();
        if( cells == nullptr ) {
            continue;
        }
        for( std::size_t c = 0; c < cells->size(); ++c ) {
            if( ( *cells )[c].object_if() != nullptr ) {
                walk_node( ( *cells )[c], std::format( "{}[{}][{}]", path, r, c ), depth, out );
            }
        }
    }
}

[[nodiscard]] std::size_t after( Layout::Nodes nodes, std::size_t at ) noexcept
{
    return at + 1 + nodes[at].inside;
}

/// What a layout file's words take: the bytes of every string (each with
/// its '\0'), the longest one, and its objects (a first guess at its nodes).
struct Room
{
        std::size_t text = 1;
        std::size_t longest = 0;
        std::size_t objects = 0;
};

void count( const JsonValue &value, Room &room ) noexcept
{
    if( const std::string *s = value.string_if() ) {
        room.text += s->size() + 1;
        room.longest = std::max( room.longest, s->size() + 1 );
    } else if( const JsonValue::Object *object = value.object_if() ) {
        ++room.objects;
        for( const auto &[key, child] : *object ) {
            count( child, room );
        }
    } else if( const JsonValue::Array *array = value.array_if() ) {
        for( const JsonValue &child : *array ) {
            count( child, room );
        }
    }
}

/// `storage` at least `size`, at most `most`.
template<typename T>
void at_least( std::vector<T> &storage, std::size_t size, std::size_t most )
{
    size = std::min( size, most );
    if( storage.size() < size ) {
        storage.resize( size );
    }
}

[[nodiscard]] bool is_space( char c ) noexcept
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

[[nodiscard]] bool is_word( char c ) noexcept
{
    return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) ||
           c == '_';
}

/// Past the spaces from `at`.
[[nodiscard]] std::size_t skip_space( std::string_view text, std::size_t at ) noexcept
{
    while( at < text.size() && is_space( text[at] ) ) {
        ++at;
    }
    return at;
}

/// `word` at `at` (after spaces): past it, or npos.
[[nodiscard]] std::size_t expect( std::string_view text, std::size_t at,
                                  std::string_view word ) noexcept
{
    at = skip_space( text, at );
    return text.substr( at ).starts_with( word ) ? at + word.size() : std::string_view::npos;
}

/// squared_main's body: from past its `{` to past the `}` that closes it;
/// nothing when `text` defines no squared_main (`squared_main(...) {`).
[[nodiscard]] std::optional<std::pair<std::size_t, std::size_t>>
main_body( std::string_view text ) noexcept
{
    constexpr std::string_view name = "squared_main";
    for( std::size_t at = text.find( name ); at != std::string_view::npos;
         at = text.find( name, at + 1 ) ) {
        std::size_t p = expect( text, at + name.size(), "(" );
        if( p == std::string_view::npos ) {
            continue;
        }
        p = text.find( ')', p );
        if( p == std::string_view::npos ) {
            return std::nullopt;
        }
        p = expect( text, p + 1, "{" );
        if( p == std::string_view::npos ) {
            continue;
        }
        std::size_t close = p;
        for( int depth = 1; close < text.size() && depth > 0; ++close ) {
            depth += text[close] == '{' ? 1 : text[close] == '}' ? -1 : 0;
        }
        return std::pair{ p, close };
    }
    return std::nullopt;
}

/// The first `.push(layouts::NAME` in `body`: NAME's place and length.
[[nodiscard]] std::optional<std::pair<std::size_t, std::size_t>>
first_push( std::string_view body ) noexcept
{
    for( std::size_t dot = body.find( '.' ); dot != std::string_view::npos;
         dot = body.find( '.', dot + 1 ) ) {
        std::size_t p = dot + 1;
        for( const std::string_view word : { "push", "(", "layouts", "::" } ) {
            p = expect( body, p, word );
            if( p == std::string_view::npos ) {
                break;
            }
        }
        if( p == std::string_view::npos ) {
            continue;
        }
        p = skip_space( body, p );
        std::size_t end = p;
        while( end < body.size() && is_word( body[end] ) ) {
            ++end;
        }
        if( end > p ) {
            return std::pair{ p, end - p };
        }
    }
    return std::nullopt;
}

/// A tap's words as its first word and the next (a layout, or a telegram's address).
[[nodiscard]] LayoutTap split_tap( std::string_view words )
{
    LayoutTap tap;
    const std::size_t space = words.find( ' ' );
    tap.verb = std::string( words.substr( 0, space ) );
    if( space != std::string_view::npos ) {
        const std::string_view rest = words.substr( space + 1 );
        tap.target = std::string( rest.substr( 0, rest.find( ' ' ) ) );
    }
    return tap;
}

} // namespace

fs::path layouts_home( const fs::path &workspace )
{
    std::error_code error;
    const fs::path sq = workspace / "sq";
    return fs::is_directory( sq / "layouts", error ) ||
                   fs::is_regular_file( sq / "names.json", error )
               ? sq
               : workspace / "sq_app";
}

std::string layout_identifier( std::string_view name, std::string &why )
{
    std::string out( name );
    std::ranges::replace( out, '.', '_' );
    if( out.empty() || ( out.front() >= '0' && out.front() <= '9' ) ) {
        why = "starts with a digit: not a C++ name";
        return {};
    }
    if( out.find( "__" ) != std::string::npos || out.front() == '_' ) {
        why = "becomes " + out + ", a name C++ keeps for itself (__, or _ first)";
        return {};
    }
    if( std::ranges::find( keywords, out ) != std::ranges::end( keywords ) ) {
        why = "becomes " + out + ", a C++ keyword or a name sqgen uses";
        return {};
    }
    return out;
}

std::vector<LayoutVisit> layout_visits( const JsonValue &root )
{
    std::vector<LayoutVisit> out;
    if( const JsonValue *rows = root.find( "rows" ) ) {
        walk_rows( *rows, "rows", 0, out );
    }
    return out;
}

std::string layout_path( const Layout &layout, std::size_t node )
{
    const Layout::Nodes nodes = layout.nodes();
    if( node >= nodes.size() ) {
        return {};
    }
    std::string path;
    std::size_t first = 0;
    std::size_t end = nodes.size();
    NodeType holder = NodeType::table; // the file's own rows: a table's
    for( ;; ) {
        std::size_t row = 0;
        std::size_t column = 0;
        std::size_t index = 0;
        for( std::size_t at = first; at < end; at = after( nodes, at ), ++index ) {
            if( nodes[at].new_row && at != first ) {
                ++row;
                column = 0;
            }
            if( node >= at && node < after( nodes, at ) ) {
                std::string step;
                switch( holder ) {
                    case NodeType::scroll:
                    case NodeType::drawer:
                        step = "node";
                        break;
                    case NodeType::stack:
                    case NodeType::flow:
                    case NodeType::tabs:
                        step = std::format( "nodes[{}]", index );
                        break;
                    case NodeType::list:
                        step = "row";
                        break;
                    default:
                        step = std::format( "rows[{}][{}]", row, column );
                        break;
                }
                path += ( path.empty() ? "" : "." ) + step;
                if( at == node ) {
                    return path;
                }
                holder = nodes[at].type;
                first = at + 1;
                end = after( nodes, at );
                break;
            }
            ++column;
        }
    }
}

std::optional<std::size_t> layout_parent( const Layout &layout, std::size_t node )
{
    const Layout::Nodes nodes = layout.nodes();
    if( node >= nodes.size() ) {
        return std::nullopt;
    }
    // The nearest node before it whose range holds it.
    for( std::size_t at = node; at-- > 0; ) {
        if( node < after( nodes, at ) ) {
            return at;
        }
    }
    return std::nullopt;
}

bool navigates( std::string_view verb ) noexcept
{
    return verb == "push" || verb == "replace" || verb == "open";
}

std::expected<LayoutLanding, std::string> find_landing( const fs::path &sources )
{
    std::vector<fs::path> files;
    std::error_code error;
    for( const fs::directory_entry &entry : fs::recursive_directory_iterator( sources, error ) ) {
        if( entry.path().extension() == ".cpp" ) {
            files.push_back( entry.path() );
        }
    }
    std::ranges::sort( files );
    for( const fs::path &file : files ) {
        std::optional<std::string> text = read_file( file );
        if( !text ) {
            continue;
        }
        const auto body = main_body( *text );
        if( !body ) {
            continue;
        }
        const std::string_view words =
            std::string_view( *text ).substr( body->first, body->second - body->first );
        const auto push = first_push( words );
        if( !push ) {
            return std::unexpected( std::format(
                "{}: squared_main pushes no layout (a C++ screen, or none)", file.string() ) );
        }
        LayoutLanding landing;
        landing.at = body->first + push->first;
        landing.name = std::string( words.substr( push->first, push->second ) );
        landing.line = 1 + static_cast<std::size_t>( std::ranges::count(
                               text->begin(),
                               text->begin() + static_cast<std::ptrdiff_t>( landing.at ), '\n' ) );
        landing.file = file;
        landing.text = std::move( *text );
        return landing;
    }
    return std::unexpected( std::format( "no squared_main under {}", sources.string() ) );
}

Layout LayoutTable::layout() const noexcept
{
    return Layout( name, kind, nodes, text, numbers, pane, extras, rules );
}

LayoutBook::Place LayoutBook::place_of( const fs::path &workspace )
{
    const fs::path home = layouts_home( workspace );
    std::error_code error;
    Place place;
    if( fs::is_regular_file( home / "names.json", error ) ) {
        place.names = home / "names.json";
    }
    place.layouts = home / "layouts";
    place.sources = home / "src";
    return place;
}

void LayoutBook::read( const Place &place )
{
    place_ = place;
    files_.clear();
    landing_.clear();
    schema_ = {};
    keys_.clear();
    names_unreadable_ = false;
    targets_.clear();
    read_problems_.clear();
    if( !place.names.empty() ) {
        read_names();
    }
    if( !place.layouts.empty() ) {
        read_layouts();
    }
    if( !place.sources.empty() ) {
        if( auto found = find_landing( place.sources ) ) {
            landing_ = std::move( found->name );
        }
    }
    problems_ = read_problems_;
}

void LayoutBook::read_names()
{
    const std::string file = place_.names.filename().string();
    const std::optional<std::string> text = read_file( place_.names );
    if( !text ) {
        names_unreadable_ = true;
        return;
    }
    JsonValue root;
    if( !read_json( file, *text, root, read_problems_ ) ||
        !gui::read_names( file, root, schema_, read_problems_ ) ) {
        return;
    }
    // Each address's C++ name: one that is not a name, or that two share, is a problem.
    for( const NameEntry &entry : schema_.names ) {
        const std::string where = file + ": names[\"" + entry.name + "\"]";
        std::string why;
        const std::string id = layout_identifier( entry.name, why );
        if( id.empty() ) {
            add_problem( read_problems_, where, why );
            keys_.emplace_back();
            continue;
        }
        for( std::size_t i = 0; i < keys_.size(); ++i ) {
            if( keys_[i] == id ) {
                add_problem( read_problems_, where,
                             "becomes names::" + id + ", as " + schema_.names[i].name +
                                 " does: rename one" );
            }
        }
        keys_.push_back( id );
    }
}

void LayoutBook::read_layouts()
{
    std::vector<fs::path> paths;
    std::error_code error;
    for( const fs::directory_entry &entry : fs::directory_iterator( place_.layouts, error ) ) {
        if( entry.is_regular_file() && entry.path().extension() == ".json" ) {
            paths.push_back( entry.path() );
        }
    }
    std::ranges::sort( paths );
    // Every file as far as its kind, so each knows the others it may go to.
    for( const fs::path &path : paths ) {
        const std::string file = path.filename().string();
        File one;
        one.name = path.stem().string();
        std::string why;
        one.identifier = layout_identifier( one.name, why );
        if( !messaging::valid_name( one.name ) || one.identifier.empty() ) {
            std::string what = "a layout's name is its file's: lowercase words, digits and _";
            if( !why.empty() ) {
                what += "; it " + why;
            }
            add_problem( read_problems_, file, what );
            continue;
        }
        for( const File &other : files_ ) {
            if( other.identifier == one.identifier ) {
                add_problem( read_problems_, file,
                             "becomes layouts::" + one.identifier + ", as " + other.name +
                                 ".json does" );
            }
        }
        const std::optional<std::string> text = read_file( path );
        if( !text ) {
            add_problem( read_problems_, file, "could not be read" );
            continue;
        }
        if( !read_json( file, *text, one.root, read_problems_ ) ) {
            continue;
        }
        const std::size_t before = read_problems_.size();
        one.kind = read_layout_kind( file, one.root, read_problems_ );
        if( read_problems_.size() != before ) {
            continue;
        }
        targets_.push_back( { one.name, one.kind } );
        files_.push_back( std::move( one ) );
    }
}

bool LayoutBook::replace( std::size_t i, std::string_view text )
{
    problems_ = read_problems_;
    if( i >= files_.size() ) {
        return false;
    }
    File &file = files_[i];
    const std::string name = file.name + ".json";
    const std::size_t before = problems_.size();
    JsonValue root;
    if( !read_json( name, text, root, problems_ ) ) {
        return false;
    }
    const LayoutKind kind = read_layout_kind( name, root, problems_ );
    if( problems_.size() != before ) {
        return false;
    }
    file.root = std::move( root );
    file.kind = kind;
    for( LayoutTarget &target : targets_ ) {
        if( target.name == file.name ) {
            target.kind = kind;
        }
    }
    return true;
}

std::optional<std::size_t> LayoutBook::index_of( std::string_view name ) const noexcept
{
    for( std::size_t i = 0; i < files_.size(); ++i ) {
        if( files_[i].name == name ) {
            return i;
        }
    }
    return std::nullopt;
}

std::vector<LayoutTap> LayoutBook::taps( std::size_t i ) const
{
    std::vector<LayoutTap> out;
    if( i >= files_.size() ) {
        return out;
    }
    for( const LayoutVisit &visit : layout_visits( files_[i].root ) ) {
        const auto take = [&]( const std::string &key ) {
            const std::string tap = text_of( visit.node->find( key ) );
            if( tap.empty() ) {
                return;
            }
            LayoutTap one = split_tap( tap );
            one.from = files_[i].name;
            one.path = visit.path + "." + key;
            out.push_back( std::move( one ) );
        };
        take( "tap" );
        if( text_of( visit.node->find( "type" ) ) == node_type_name( NodeType::swipe_key ) ) {
            for( const std::string_view way : swipe_names ) {
                take( "tap_" + std::string( way ) );
            }
        }
    }
    return out;
}

std::vector<LayoutTap> LayoutBook::taps() const
{
    std::vector<LayoutTap> out;
    for( std::size_t i = 0; i < files_.size(); ++i ) {
        std::ranges::move( taps( i ), std::back_inserter( out ) );
    }
    return out;
}

std::vector<LayoutTap> LayoutBook::exits( std::size_t i ) const
{
    std::vector<LayoutTap> out;
    for( LayoutTap &tap : taps( i ) ) {
        if( !navigates( tap.verb ) || std::ranges::any_of( out, [&]( const LayoutTap &o ) {
                return o.verb == tap.verb && o.target == tap.target;
            } ) ) {
            continue;
        }
        out.push_back( std::move( tap ) );
    }
    return out;
}

std::vector<std::size_t> LayoutBook::flow() const
{
    std::vector<std::size_t> order;
    std::vector<bool> seen( files_.size(), false );
    if( const auto first = index_of( landing_ ) ) {
        order.push_back( *first );
        seen[*first] = true;
    }
    for( std::size_t at = 0; at < order.size(); ++at ) {
        for( const LayoutTap &e : exits( order[at] ) ) {
            if( const auto next = index_of( e.target ); next && !seen[*next] ) {
                seen[*next] = true;
                order.push_back( *next );
            }
        }
    }
    for( std::size_t i = 0; i < files_.size(); ++i ) {
        if( !seen[i] ) {
            order.push_back( i );
        }
    }
    return order;
}

std::optional<Layout> LayoutBook::write( std::size_t i, FileProblems &problems )
{
    const File &file = files_[i];
    const std::string name = file.name + ".json";
    // Room for what the file says, counted first; what ran out grows.
    Room room;
    count( file.root, room );
    constexpr std::size_t most = 65535; // offsets are 16 bits
    const std::size_t nodes = room.objects + 1;
    at_least( nodes_, nodes, most - 2 );
    at_least( text_, room.text, most );
    at_least( numbers_, 3 * nodes, most );
    at_least( extras_, nodes, most );
    at_least( rules_, 3 * nodes, most );
    for( ;; ) {
        LayoutWriter writer( nodes_, text_, numbers_, extras_, rules_, file.name, file.kind );
        const std::size_t before = problems.size();
        const bool read = read_layout( name, file.root, schema_, targets_, writer, problems );
        const Layout written = writer.layout();
        if( !writer.complete() && problems.size() == before + 1 ) {
            // Out of room, or something went where it cannot: grow what is
            // full (everything when nothing is) and try again, while it can.
            const bool full_nodes = written.nodes().size() == nodes_.size();
            const bool full_text = text_.size() - written.text().size() <= room.longest;
            const bool full_numbers = written.numbers().size() + 3 > numbers_.size();
            const bool full_extras = written.extras().size() == extras_.size();
            const bool full_rules = written.rules().size() == rules_.size();
            const bool any = full_nodes || full_text || full_numbers || full_extras || full_rules;
            const std::array<std::size_t, 5> sizes{ nodes_.size(), text_.size(), numbers_.size(),
                                                    extras_.size(), rules_.size() };
            if( full_nodes || !any ) {
                at_least( nodes_, 2 * nodes_.size(), most - 2 );
            }
            if( full_text || !any ) {
                at_least( text_, 2 * text_.size(), most );
            }
            if( full_numbers || !any ) {
                at_least( numbers_, 2 * numbers_.size(), most );
            }
            if( full_extras || !any ) {
                at_least( extras_, 2 * extras_.size(), most );
            }
            if( full_rules || !any ) {
                at_least( rules_, 2 * rules_.size(), most );
            }
            if( sizes != std::array{ nodes_.size(), text_.size(), numbers_.size(), extras_.size(),
                                     rules_.size() } ) {
                problems.resize( before );
                continue;
            }
        }
        if( !read ) {
            return std::nullopt;
        }
        if( const LayoutCheck checked = check( written ); !checked.ok() ) {
            add_problem( problems, name,
                         "sqgen wrote a table that does not check (a bug): " +
                             std::string( problem_text( checked.problem ) ) );
            return std::nullopt;
        }
        return written;
    }
}

std::optional<Layout> LayoutBook::compile( std::size_t i )
{
    problems_ = read_problems_;
    if( i >= files_.size() ) {
        return std::nullopt;
    }
    return write( i, problems_ );
}

std::vector<LayoutTable> LayoutBook::compile_all()
{
    problems_ = read_problems_;
    std::vector<LayoutTable> out;
    for( std::size_t i = 0; i < files_.size(); ++i ) {
        const std::optional<Layout> written = write( i, problems_ );
        if( !written ) {
            continue;
        }
        LayoutTable table;
        table.name = files_[i].name;
        table.identifier = files_[i].identifier;
        table.kind = files_[i].kind;
        table.pane = written->pane();
        table.nodes.assign( written->nodes().begin(), written->nodes().end() );
        table.text.assign( written->text() );
        table.numbers.assign( written->numbers().begin(), written->numbers().end() );
        table.extras.assign( written->extras().begin(), written->extras().end() );
        table.rules.assign( written->rules().begin(), written->rules().end() );
        out.push_back( std::move( table ) );
    }
    return out;
}

} // namespace sq::gui
