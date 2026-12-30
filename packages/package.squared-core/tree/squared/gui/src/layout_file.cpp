module;

#include <stdint.h>

module sq.gui;

import sq.data;
import sq.messaging;
import std;

namespace sq::gui
{

namespace detail
{

struct FileWriting
{
        static NodeWriter add( LayoutWriter &out, NodeWriter *parent, NodeType type,
                               std::string_view text ) noexcept
        {
            const std::uint16_t into = parent == nullptr ? LayoutWriter::root : parent->index_;
            return out.add_to( into, type, text );
        }

        static void bind( NodeWriter &node, messaging::Name name, std::string_view text,
                          messaging::ValueType value, bool settable, bool row_uid ) noexcept
        {
            static_cast<void>( node.bind_name( name, text, value, settable, row_uid ) );
        }

        static NodeWriter list( LayoutWriter &out, NodeWriter *parent, messaging::Name rows,
                                std::string_view text ) noexcept
        {
            const std::uint16_t into = parent == nullptr ? LayoutWriter::root : parent->index_;
            return NodeWriter( &out, NodeWriter::none ).list_of( into, rows, text );
        }

        /// A tap's telegram whose address takes the row's uid.
        static void tap_in_row( NodeWriter &node, std::string_view line ) noexcept
        {
            node.tap( line );
            LayoutNode *n = node.node();
            if( n == nullptr || n->tap == 0 ) {
                return;
            }
            if( node.in_row() ) {
                n->row_uid = true;
            } else {
                node.writer_->refuse();
            }
        }
};

} // namespace detail

namespace
{

using data::JsonValue;
using messaging::ValueType;
using messaging::Verb;

/// One file being read: where its problems are written, and whether any were.
class Reader final
{
    public:
        Reader( std::string_view file, FileProblems &problems ) noexcept
            : file_( file )
            , problems_( problems )
        {}

        void problem( const std::string &path, std::string what )
        {
            ok_ = false;
            std::string where( file_ );
            if( !path.empty() ) {
                where += ": " + path;
            }
            problems_.push_back( { std::move( where ), std::move( what ) } );
        }

        [[nodiscard]] bool ok() const noexcept { return ok_; }

    private:
        std::string_view file_;
        FileProblems &problems_;
        bool ok_ = true;
};

[[nodiscard]] std::string at( const std::string &path, std::size_t index )
{
    return path + "[" + std::to_string( index ) + "]";
}

[[nodiscard]] std::string field( const std::string &path, std::string_view key )
{
    std::string joined = path;
    if( !joined.empty() ) {
        joined += '.';
    }
    joined += key;
    return joined;
}

[[nodiscard]] std::optional<double> number_of( const JsonValue &value ) noexcept
{
    if( const std::int64_t *whole = value.signed_integer_if() ) {
        return static_cast<double>( *whole );
    }
    if( const std::uint64_t *whole = value.unsigned_integer_if() ) {
        return static_cast<double>( *whole );
    }
    if( const double *real = value.real_if() ) {
        return *real;
    }
    return std::nullopt;
}

/// A whole number, stored signed or not (the reader keeps a positive one unsigned).
[[nodiscard]] std::optional<std::int64_t> whole_of( const JsonValue &value ) noexcept
{
    if( const std::int64_t *signed_whole = value.signed_integer_if() ) {
        return *signed_whole;
    }
    const std::uint64_t *whole = value.unsigned_integer_if();
    if( whole != nullptr && *whole <= INT64_MAX ) {
        return static_cast<std::int64_t>( *whole );
    }
    return std::nullopt;
}

[[nodiscard]] std::string_view type_words( ValueType type ) noexcept
{
    switch( type ) {
        case ValueType::none:
            return "no value";
        case ValueType::boolean:
            return "a bool";
        case ValueType::integer:
            return "an int";
        case ValueType::number:
            return "a number";
        case ValueType::vec2:
            return "a vec2";
        case ValueType::vec3:
            return "a vec3";
        case ValueType::vec4:
            return "a vec4";
        case ValueType::text:
            return "text";
        case ValueType::uids:
            return "uids";
    }
    return "a value";
}

[[nodiscard]] std::optional<ValueType> value_type_named( std::string_view word ) noexcept
{
    constexpr std::array<std::pair<std::string_view, ValueType>, 8> types = { {
        { "bool", ValueType::boolean },
        { "int", ValueType::integer },
        { "number", ValueType::number },
        { "vec2", ValueType::vec2 },
        { "vec3", ValueType::vec3 },
        { "vec4", ValueType::vec4 },
        { "text", ValueType::text },
        { "uids", ValueType::uids },
    } };
    for( const auto &[name, type] : types ) {
        if( name == word ) {
            return type;
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<Verb> verb_named( std::string_view word ) noexcept
{
    for( const Verb verb : { Verb::set, Verb::do_, Verb::state, Verb::event } ) {
        if( messaging::verb_text( verb ) == word ) {
            return verb;
        }
    }
    return std::nullopt;
}

[[nodiscard]] messaging::Verbs verbs_of( Verb verb ) noexcept
{
    return messaging::Verbs{ static_cast<std::uint8_t>( 1U << static_cast<unsigned>( verb ) ) };
}

// ---- names.json -------------------------------------------------------------

[[nodiscard]] NameEntry entry_of( const std::string &name, ValueType type, messaging::Verbs verbs,
                                  bool uid )
{
    NameEntry entry;
    entry.name = name;
    entry.type = type;
    entry.verbs = verbs;
    entry.uid = uid;
    return entry;
}

void read_list( Reader &reader, const std::string &path, const std::string &name,
                const JsonValue::Object &fields, std::vector<NameEntry> &out )
{
    NameEntry rows = entry_of( name, ValueType::integer, messaging::state, true );
    for( const auto &[key, value] : fields ) {
        if( key == "list" ) {
            const std::string *element = value.string_if();
            if( element == nullptr || !messaging::valid_name( *element ) ) {
                reader.problem( field( path, key ), "a list names its rows' element: \"item\"" );
            } else {
                rows.list = *element;
            }
        } else if( key == "note" ) {
            if( const std::string *note = value.string_if() ) {
                rows.note = *note;
            }
        } else {
            reader.problem( field( path, key ), "not a key of a list (list, note)" );
        }
    }
    out.push_back( rows );
    NameEntry count = entry_of( name + ".count", ValueType::integer, messaging::state, false );
    count.note = "How many rows " + name + " has";
    out.push_back( std::move( count ) );
}

void read_verbs( Reader &reader, const std::string &path, const JsonValue &value, NameEntry &entry )
{
    const JsonValue::Array *words = value.array_if();
    if( words == nullptr || words->empty() ) {
        reader.problem( path, "a list of verbs: state, event, set, do" );
        return;
    }
    for( std::size_t i = 0; i < words->size(); ++i ) {
        const std::string *word = ( *words )[i].string_if();
        std::optional<Verb> verb;
        if( word != nullptr ) {
            verb = verb_named( *word );
        }
        if( !verb ) {
            reader.problem( at( path, i ), "not a verb: state, event, set or do" );
        } else if( entry.verbs.has( *verb ) ) {
            reader.problem( at( path, i ), "given twice" );
        } else {
            entry.verbs = entry.verbs | verbs_of( *verb );
        }
    }
}

void read_entry( Reader &reader, const std::string &path, const std::string &name,
                 const JsonValue::Object &fields, std::vector<NameEntry> &out )
{
    if( fields.contains( "list" ) ) {
        read_list( reader, path, name, fields, out );
        return;
    }
    NameEntry entry = entry_of( name, ValueType::none, {}, false );
    bool has_verbs = false;
    const bool typed = fields.contains( "type" );
    for( const auto &[key, value] : fields ) {
        const std::string where = field( path, key );
        if( key == "type" ) {
            const std::string *word = value.string_if();
            std::optional<ValueType> type;
            if( word != nullptr ) {
                type = value_type_named( *word );
            }
            if( !type ) {
                reader.problem( where,
                                "not a type: bool, int, number, vec2, vec3, vec4, text, uids" );
            } else {
                entry.type = *type;
            }
        } else if( key == "verbs" ) {
            has_verbs = true;
            read_verbs( reader, where, value, entry );
        } else if( key == "uid" ) {
            const bool *uid = value.boolean_if();
            if( uid == nullptr ) {
                reader.problem( where, "true or false" );
            } else {
                entry.uid = *uid;
            }
        } else if( key == "note" ) {
            if( const std::string *note = value.string_if() ) {
                entry.note = *note;
            } else {
                reader.problem( where, "words, in a string" );
            }
        } else {
            reader.problem( where, "not a key of an address (type, verbs, uid, note; or list)" );
        }
    }
    if( !has_verbs ) {
        reader.problem( path, "no verbs: say which of state, event, set and do it carries" );
    }
    const bool valued = entry.verbs.has( Verb::state ) || entry.verbs.has( Verb::set );
    if( valued && !typed ) {
        reader.problem( path, "state and set carry a value: give it a type" );
    }
    out.push_back( std::move( entry ) );
}

void read_screens( Reader &reader, const JsonValue &value, std::vector<std::string> &out )
{
    const JsonValue::Array *names = value.array_if();
    if( names == nullptr ) {
        reader.problem( "screens", "a list of the C++ screens and panes layouts may open" );
        return;
    }
    for( std::size_t i = 0; i < names->size(); ++i ) {
        const std::string *name = ( *names )[i].string_if();
        if( name == nullptr || !messaging::valid_name( *name ) ) {
            reader.problem( at( "screens", i ), "a screen's name: lowercase words" );
        } else if( std::find( out.begin(), out.end(), *name ) != out.end() ) {
            reader.problem( at( "screens", i ), *name + " given twice" );
        } else {
            out.push_back( *name );
        }
    }
}

// ---- layouts ----------------------------------------------------------------

/// Which keys a node of a type takes, beyond `type` and `note`.
[[nodiscard]] bool takes_key( NodeType type, std::string_view key ) noexcept
{
    constexpr std::array<std::string_view, 9> cell = {
        "grow", "grow_x", "grow_y", "fill", "fill_x", "fill_y", "pad", "align", "span",
    };
    if( std::find( cell.begin(), cell.end(), key ) != cell.end() || key == "tooltip" ||
        key == "when" ) {
        return true; // a tooltip: any node's (1.35.0); when: a cell's by class (1.36.0)
    }
    switch( type ) {
        case NodeType::label:
        case NodeType::check_box:
        case NodeType::text_field:
            return key == "text" || key == "bind" || key == "style";
        case NodeType::button:
            return key == "text" || key == "tap" || key == "style" || key == "icon";
        case NodeType::slider:
            return key == "bind" || key == "style" || key == "min" || key == "max" || key == "step";
        case NodeType::progress_bar:
            return key == "bind" || key == "style" || key == "min" || key == "max";
        case NodeType::image:
            return key == "text";
        case NodeType::separator:
            return key == "vertical";
        case NodeType::table:
            return key == "rows";
        case NodeType::scroll:
            return key == "node";
        case NodeType::stack:
            return key == "nodes";
        case NodeType::list:
            return key == "bind" || key == "row";
        case NodeType::custom:
            return key == "name";
        case NodeType::space:
            return false; // a cell's keys only
        case NodeType::choice:
            return key == "items" || key == "bind" || key == "style";
        case NodeType::number_field:
            return key == "bind" || key == "style" || key == "min" || key == "max" || key == "step";
        case NodeType::help:
            return key == "text" || key == "style";
        case NodeType::flow:
            return key == "nodes" || key == "vertical";
        case NodeType::tabs:
            return key == "items" || key == "nodes" || key == "style";
        case NodeType::drawer:
            return key == "node" || key == "edge" || key == "style";
        case NodeType::toggle:
            return key == "text" || key == "bind" || key == "style" || key == "icon";
        case NodeType::radio:
            return key == "items" || key == "bind" || key == "vertical";
        case NodeType::text_area:
        case NodeType::search_bar:
            return key == "text" || key == "bind" || key == "style";
        case NodeType::selectable_text:
            return key == "text" || key == "bind";
        case NodeType::card:
            return key == "text" || key == "items" || key == "tap" || key == "style" ||
                   key == "icon";
        case NodeType::swipe_key:
            return key == "text" || key == "tap" || key == "style" ||
                   std::ranges::contains( swipe_names, key ) ||
                   ( key.starts_with( "tap_" ) &&
                     std::ranges::contains( swipe_names, key.substr( 4 ) ) );
        case NodeType::joystick:
        case NodeType::track_pad:
            return key == "bind" || key == "tap" || key == "style";
        case NodeType::tree:
            return key == "name" || key == "style";
    }
    return false;
}

[[nodiscard]] std::optional<Alignment> alignment_named( const JsonValue &value ) noexcept
{
    const std::string *word = value.string_if();
    if( word == nullptr ) {
        return std::nullopt;
    }
    if( *word == "start" ) {
        return Alignment::start;
    }
    if( *word == "center" ) {
        return Alignment::center;
    }
    if( *word == "end" ) {
        return Alignment::end;
    }
    return std::nullopt;
}

/// Every node type's name, for a message.
[[nodiscard]] std::string type_list()
{
    std::string list;
    for( std::size_t i = 0; i < node_type_count; ++i ) {
        list += ( i == 0 ? "" : ", " );
        list += node_type_name( static_cast<NodeType>( i ) );
    }
    return list;
}

[[nodiscard]] bool by_name( const NameEntry &a, const NameEntry &b ) noexcept
{
    return a.name < b.name;
}

[[nodiscard]] bool name_below( const NameEntry &entry, std::string_view wanted ) noexcept
{
    return entry.name < wanted;
}

/// The dotted name a telegram's line addresses: its second word, up to a uid.
[[nodiscard]] std::string_view telegram_name( std::string_view line ) noexcept
{
    const std::size_t start = line.find( ' ' ) + 1;
    const std::size_t end = line.find_first_of( " [", start );
    return line.substr( start, end == std::string_view::npos ? end : end - start );
}

/// One layout file being read into a writer.
class LayoutReader final
{
    public:
        LayoutReader( Reader &reader, const NameSchema &schema,
                      std::span<const LayoutTarget> targets, LayoutKind kind,
                      LayoutWriter &out ) noexcept
            : reader_( reader )
            , schema_( schema )
            , targets_( targets )
            , kind_( kind )
            , out_( out )
        {}

        void rows( const std::string &path, const JsonValue &value, NodeWriter *parent )
        {
            const JsonValue::Array *rows = value.array_if();
            if( rows == nullptr ) {
                reader_.problem( path, "a list of rows, each a list of nodes" );
                return;
            }
            for( std::size_t i = 0; i < rows->size(); ++i ) {
                const JsonValue::Array *cells = ( *rows )[i].array_if();
                if( cells == nullptr || cells->empty() ) {
                    reader_.problem( at( path, i ), "a row is a list of one node or more" );
                    continue;
                }
                if( i > 0 && parent == nullptr ) {
                    out_.row();
                } else if( i > 0 ) {
                    parent->row();
                }
                for( std::size_t j = 0; j < cells->size(); ++j ) {
                    node( at( at( path, i ), j ), ( *cells )[j], parent, true );
                }
            }
        }

    private:
        /// `in_cell`: in a table's row, where a node has a cell (and a `"when"`).
        void node( const std::string &path, const JsonValue &value, NodeWriter *parent,
                   bool in_cell = false )
        {
            const JsonValue::Object *fields = value.object_if();
            const JsonValue *type_value = value.find( "type" );
            const std::string *type_word = nullptr;
            if( type_value != nullptr ) {
                type_word = type_value->string_if();
            }
            if( fields == nullptr || type_word == nullptr ) {
                reader_.problem( path, "a node is an object with a type" );
                return;
            }
            const std::optional<NodeType> type = node_type_named( *type_word );
            if( !type ) {
                reader_.problem( field( path, "type" ), "not a type: " + type_list() );
                return;
            }
            for( const auto &[key, ignored] : *fields ) {
                if( key != "type" && key != "note" && !takes_key( *type, key ) ) {
                    reader_.problem( field( path, key ),
                                     "not a key of a " + std::string( *type_word ) );
                }
            }
            if( *type == NodeType::list ) {
                list( path, value, parent );
                return;
            }
            const std::string text = words( path, value, *type );
            NodeWriter written = detail::FileWriting::add( out_, parent, *type, text );
            cell( path, value, written );
            looks( path, value, *type, written, in_cell );
            if( const JsonValue *bind = value.find( "bind" ) ) {
                this->bind( field( path, "bind" ), *bind, *type, written );
            }
            if( const JsonValue *tap = value.find( "tap" ) ) {
                this->tap( field( path, "tap" ), *tap, written );
            }
            if( *type == NodeType::swipe_key ) {
                swipes( path, value, written );
            }
            inside( path, value, *type, written );
        }

        /// A swipe key's eight ways: each one's words (`"n"`) and its line (`"tap_n"`).
        void swipes( const std::string &path, const JsonValue &value, NodeWriter &node )
        {
            for( int d = 0; d < 8; ++d ) {
                const std::string way( swipe_names[static_cast<std::size_t>( d )] );
                const JsonValue *label = value.find( way );
                const JsonValue *line = value.find( "tap_" + way );
                if( label != nullptr ) {
                    const std::string *words = label->string_if();
                    if( words == nullptr || words->empty() ) {
                        reader_.problem( field( path, way ), "words, in a string" );
                    } else {
                        node.extra( swipe_label( d ), *words );
                    }
                }
                if( line != nullptr ) {
                    if( label == nullptr ) {
                        reader_.problem( field( path, "tap_" + way ),
                                         "a swipe nobody sees: say it in \"" + way + "\"" );
                        continue;
                    }
                    bool row_uid = false;
                    if( const auto read = tap_line( field( path, "tap_" + way ), *line, row_uid ) ) {
                        if( row_uid ) {
                            reader_.problem( field( path, "tap_" + way ),
                                             "a row's uid goes with a tap, not a swipe" );
                        } else {
                            node.extra( swipe_tap( d ), *read );
                        }
                    }
                }
            }
        }

        /// The node's words: `text`, or a custom node's `name`.
        [[nodiscard]] std::string words( const std::string &path, const JsonValue &value,
                                         NodeType type )
        {
            if( type == NodeType::choice ) {
                return items( path, value, "a choice's items: \"items\": [\"Off\", \"On\"]" );
            }
            if( type == NodeType::tabs ) {
                return items( path, value,
                              "its pages' titles: \"items\": [\"Frames\", \"Layers\"]" );
            }
            if( type == NodeType::radio ) {
                return items( path, value, "its items: \"items\": [\"Easy\", \"Hard\"]" );
            }
            if( type == NodeType::card ) {
                return card_words( path, value );
            }
            const bool named = type == NodeType::custom || type == NodeType::tree;
            const std::string_view key = named ? "name" : "text";
            const JsonValue *found = value.find( key );
            if( found == nullptr ) {
                if( type == NodeType::custom ) {
                    reader_.problem( path, "a custom node names its type: \"name\": \"minimap\"" );
                } else if( type == NodeType::tree ) {
                    reader_.problem( path, "a tree names its model (Stage::tree): \"name\": "
                                           "\"files\"" );
                } else if( type == NodeType::image ) {
                    reader_.problem( path, "an image names its drawable in text" );
                } else if( type == NodeType::help ) {
                    reader_.problem( path, "a help marker's words: \"text\": \"What this does.\"" );
                }
                return {};
            }
            const std::string *text = found->string_if();
            if( text == nullptr ) {
                reader_.problem( field( path, key ), "words, in a string" );
                return {};
            }
            return *text;
        }

        /// A card's words: its title, then each of its lines (`items`, none needed).
        [[nodiscard]] std::string card_words( const std::string &path, const JsonValue &value )
        {
            const JsonValue *title = value.find( "text" );
            const std::string *words = title != nullptr ? title->string_if() : nullptr;
            if( words == nullptr || words->find( '\n' ) != std::string::npos ) {
                reader_.problem( title != nullptr ? field( path, "text" ) : path,
                                 "a card's title, on one line: \"text\": \"Rope\"" );
                return {};
            }
            if( value.find( "items" ) == nullptr ) {
                return *words;
            }
            return *words + "\n" + items( path, value, "a card's lines: \"items\": [\"30 m\"]" );
        }

        /// A choice's items, one a line: a list of one string or more.
        [[nodiscard]] std::string items( const std::string &path, const JsonValue &value,
                                         std::string_view what )
        {
            const JsonValue *found = value.find( "items" );
            const JsonValue::Array *list = found != nullptr ? found->array_if() : nullptr;
            if( list == nullptr || list->empty() ) {
                reader_.problem( found != nullptr ? field( path, "items" ) : path,
                                 std::string( what ) );
                return {};
            }
            std::string lines;
            for( std::size_t i = 0; i < list->size(); ++i ) {
                const std::string *item = ( *list )[i].string_if();
                if( item == nullptr || item->empty() || item->find( '\n' ) != std::string::npos ) {
                    reader_.problem( at( field( path, "items" ), i ),
                                     "an item: words on one line" );
                    return {};
                }
                lines += ( i == 0 ? "" : "\n" );
                lines += *item;
            }
            return lines;
        }

        void cell( const std::string &path, const JsonValue &value, NodeWriter &node )
        {
            constexpr std::array<std::string_view, 6> flags = {
                "grow", "grow_x", "grow_y", "fill", "fill_x", "fill_y",
            };
            for( std::size_t i = 0; i < flags.size(); ++i ) {
                const JsonValue *flag = value.find( flags[i] );
                if( flag == nullptr ) {
                    continue;
                }
                const bool *on = flag->boolean_if();
                if( on == nullptr ) {
                    reader_.problem( field( path, flags[i] ), "true or false" );
                } else if( *on ) {
                    set_flag( node, i );
                }
            }
            if( const JsonValue *pad = value.find( "pad" ) ) {
                const std::optional<double> space = number_of( *pad );
                if( !space || !std::isfinite( *space ) || *space < 0.0 ) {
                    reader_.problem( field( path, "pad" ), "a number, 0 or more" );
                } else {
                    node.pad( static_cast<float>( *space ) );
                }
            }
            if( const JsonValue *span = value.find( "span" ) ) {
                const std::optional<std::int64_t> columns = whole_of( *span );
                if( !columns || *columns < 1 || *columns > 255 ) {
                    reader_.problem( field( path, "span" ), "a whole number of columns, 1 to 255" );
                } else {
                    node.span( static_cast<std::uint8_t>( *columns ) );
                }
            }
            if( const JsonValue *align = value.find( "align" ) ) {
                this->align( field( path, "align" ), *align, node );
            }
        }

        static void set_flag( NodeWriter &node, std::size_t which ) noexcept
        {
            switch( which ) {
                case 0:
                    node.grow();
                    break;
                case 1:
                    node.grow_x();
                    break;
                case 2:
                    node.grow_y();
                    break;
                case 3:
                    node.fill();
                    break;
                case 4:
                    node.fill_x();
                    break;
                default:
                    node.fill_y();
                    break;
            }
        }

        void align( const std::string &path, const JsonValue &value, NodeWriter &node )
        {
            if( const auto both = alignments( path, value ) ) {
                node.align( both->first, both->second );
            }
        }

        /// An `align`: one word (across; down centred, as NodeWriter::align( x )
        /// does) or two (across, down); nothing, and the problem said, else.
        [[nodiscard]] std::optional<std::pair<Alignment, Alignment>>
        alignments( const std::string &path, const JsonValue &value )
        {
            const JsonValue::Array *both = value.array_if();
            if( both == nullptr ) {
                const std::optional<Alignment> one = alignment_named( value );
                if( !one ) {
                    reader_.problem( path, "start, center or end, or two of them: across, down" );
                    return std::nullopt;
                }
                return std::pair{ *one, Alignment::center };
            }
            std::optional<Alignment> across;
            std::optional<Alignment> down;
            if( both->size() == 2 ) {
                across = alignment_named( ( *both )[0] );
                down = alignment_named( ( *both )[1] );
            }
            if( !across || !down ) {
                reader_.problem( path, "two of start, center and end: across, then down" );
                return std::nullopt;
            }
            return std::pair{ *across, *down };
        }

        /// `"when": {"expanded": {"grow_x": true, "pad": 16}}`: the cell in a
        /// width class, the keys given (a cell's, and `hidden`), the rest its own.
        void classes( const std::string &path, const JsonValue &value, NodeWriter &node )
        {
            const JsonValue::Object *by_class = value.object_if();
            if( by_class == nullptr || by_class->empty() ) {
                reader_.problem( path,
                                 "an object: compact, medium or expanded, each a cell's keys" );
                return;
            }
            constexpr std::array<std::string_view, 3> names = { "compact", "medium", "expanded" };
            for( const auto &[name, keys] : *by_class ) {
                const auto found = std::ranges::find( names, name );
                const std::string at = field( path, name );
                if( found == names.end() ) {
                    reader_.problem( at, "a width class: compact, medium or expanded" );
                    continue;
                }
                const JsonValue::Object *set = keys.object_if();
                if( set == nullptr || set->empty() ) {
                    reader_.problem( at,
                                     "an object of a cell's keys (grow_x, pad, align, hidden)" );
                    continue;
                }
                ClassRule rule;
                const auto flag = [&]( std::string_view key, RuleKey which, auto apply ) {
                    const JsonValue *v = keys.find( key );
                    if( v == nullptr ) {
                        return;
                    }
                    const bool *on = v->boolean_if();
                    if( on == nullptr ) {
                        reader_.problem( field( at, key ), "true or false" );
                        return;
                    }
                    rule.set |= static_cast<std::uint8_t>( which );
                    apply( *on );
                };
                // grow and fill: both axes; grow_x and the rest: one.
                flag( "grow", RuleKey::grow_x, [&]( bool on ) {
                    rule.set |= static_cast<std::uint8_t>( RuleKey::grow_y );
                    rule.grow_x = on;
                    rule.grow_y = on;
                } );
                flag( "grow_x", RuleKey::grow_x, [&]( bool on ) { rule.grow_x = on; } );
                flag( "grow_y", RuleKey::grow_y, [&]( bool on ) { rule.grow_y = on; } );
                flag( "fill", RuleKey::fill_x, [&]( bool on ) {
                    rule.set |= static_cast<std::uint8_t>( RuleKey::fill_y );
                    rule.fill_x = on;
                    rule.fill_y = on;
                } );
                flag( "fill_x", RuleKey::fill_x, [&]( bool on ) { rule.fill_x = on; } );
                flag( "fill_y", RuleKey::fill_y, [&]( bool on ) { rule.fill_y = on; } );
                flag( "hidden", RuleKey::hidden, [&]( bool on ) { rule.hidden = on; } );
                if( const JsonValue *pad = keys.find( "pad" ) ) {
                    const std::optional<double> space = number_of( *pad );
                    if( !space || !std::isfinite( *space ) || *space < 0.0 ) {
                        reader_.problem( field( at, "pad" ), "a number, 0 or more" );
                    } else {
                        rule.set |= static_cast<std::uint8_t>( RuleKey::pad );
                        rule.pad = static_cast<float>( *space );
                    }
                }
                if( const JsonValue *align = keys.find( "align" ) ) {
                    if( const auto both = alignments( field( at, "align" ), *align ) ) {
                        rule.set |= static_cast<std::uint8_t>( RuleKey::align );
                        rule.align_x = both->first;
                        rule.align_y = both->second;
                    }
                }
                constexpr std::array<std::string_view, 9> known = {
                    "grow",   "grow_x", "grow_y", "fill",  "fill_x",
                    "fill_y", "hidden", "pad",    "align",
                };
                for( const auto &[key, ignored] : *set ) {
                    if( std::ranges::find( known, key ) == known.end() ) {
                        reader_.problem( field( at, key ),
                                         key == "span"
                                             ? "not by class: it would change the table's "
                                               "columns"
                                             : "not a key a class may set (a cell's, or "
                                               "hidden)" );
                    }
                }
                if( rule.set != 0 ) {
                    node.when( static_cast<WidthClass>( found - names.begin() ), rule );
                }
            }
        }

        void looks( const std::string &path, const JsonValue &value, NodeType type,
                    NodeWriter &node, bool in_cell )
        {
            if( const JsonValue *style = value.find( "style" ) ) {
                const std::string *name = style->string_if();
                if( name == nullptr || name->empty() ) {
                    reader_.problem( field( path, "style" ), "a style's name from the skin" );
                } else {
                    node.style( *name );
                }
            }
            if( const JsonValue *icon = value.find( "icon" ) ) {
                const std::string *name = icon->string_if();
                if( name == nullptr || name->empty() ) {
                    reader_.problem( field( path, "icon" ), "an icon's name (md-pencil)" );
                } else {
                    node.icon( *name );
                }
            }
            if( const JsonValue *edge = value.find( "edge" ) ) {
                const std::string *side = edge->string_if();
                if( side == nullptr || ( *side != "left" && *side != "right" ) ) {
                    reader_.problem( field( path, "edge" ), "\"left\" or \"right\"" );
                } else if( *side == "right" ) {
                    node.align( Alignment::end ); // a drawer's edge: its cell's alignment unused
                }
            }
            if( const JsonValue *vertical = value.find( "vertical" ) ) {
                const bool *on = vertical->boolean_if();
                if( on == nullptr ) {
                    reader_.problem( field( path, "vertical" ), "true or false" );
                } else if( *on ) {
                    node.vertical();
                }
            }
            if( const JsonValue *when = value.find( "when" ) ) {
                if( in_cell ) {
                    classes( field( path, "when" ), *when, node );
                } else {
                    reader_.problem( field( path, "when" ),
                                     "a table's cell's, by class: this node has no cell" );
                }
            }
            if( const JsonValue *tip = value.find( "tooltip" ) ) {
                const std::string *words = tip->string_if();
                if( words == nullptr || words->empty() ) {
                    reader_.problem( field( path, "tooltip" ), "words, in a string" );
                } else {
                    node.tooltip( *words );
                }
            }
            numbers( path, value, type, node );
        }

        void numbers( const std::string &path, const JsonValue &value, NodeType type,
                      NodeWriter &node )
        {
            const JsonValue *min = value.find( "min" );
            const JsonValue *max = value.find( "max" );
            const JsonValue *step = value.find( "step" );
            if( min == nullptr && max == nullptr && step == nullptr ) {
                return;
            }
            const std::optional<double> low = number_or( path, min, "min", 0.0 );
            const std::optional<double> high = number_or( path, max, "max", 1.0 );
            const std::optional<double> by = number_or( path, step, "step", 0.0 );
            if( !low || !high || !by ) {
                return;
            }
            if( !( *low < *high ) ) {
                reader_.problem( path, "min is not below max" );
                return;
            }
            node.range( static_cast<float>( *low ), static_cast<float>( *high ) );
            if( step != nullptr &&
                ( type == NodeType::slider || type == NodeType::number_field ) ) {
                if( *by < 0.0 ) {
                    reader_.problem( field( path, "step" ), "a step of 0 or more" );
                    return;
                }
                node.step( static_cast<float>( *by ) );
            }
        }

        /// A number given at `key`, or `otherwise` when none is; nothing when it is not one.
        [[nodiscard]] std::optional<double> number_or( const std::string &path,
                                                       const JsonValue *given, std::string_view key,
                                                       double otherwise )
        {
            if( given == nullptr ) {
                return otherwise;
            }
            const std::optional<double> number = number_of( *given );
            if( !number || !std::isfinite( *number ) ) {
                reader_.problem( field( path, key ), "a number" );
                return std::nullopt;
            }
            return number;
        }

        /// A list: the model's list it shows (`bind`), and its row, one node.
        void list( const std::string &path, const JsonValue &value, NodeWriter *parent )
        {
            if( list_ != nullptr ) {
                reader_.problem( path, "a list in a list's row: one level of list for now" );
                return;
            }
            const JsonValue *bind = value.find( "bind" );
            const std::string *name = bind != nullptr ? bind->string_if() : nullptr;
            const NameEntry *entry = name != nullptr ? schema_.find( *name ) : nullptr;
            if( name == nullptr ) {
                reader_.problem( path, "a list shows a model's list: \"bind\": \"inventory\"" );
                return;
            }
            if( entry == nullptr ) {
                reader_.problem( field( path, "bind" ), *name + " is not in names.json" );
                return;
            }
            if( entry->list.empty() ) {
                reader_.problem( field( path, "bind" ),
                                 *name + " is not a list ({ \"list\": ... })" );
                return;
            }
            const messaging::Name rows = entry_name( *entry );
            NodeWriter written = detail::FileWriting::list( out_, parent, rows, *name );
            cell( path, value, written );
            const JsonValue *row = value.find( "row" );
            if( row == nullptr ) {
                reader_.problem( path, "a list's row: \"row\": { \"type\": ... }, one node" );
                return;
            }
            list_ = entry;
            this->node( field( path, "row" ), *row, &written );
            list_ = nullptr;
        }

        [[nodiscard]] static messaging::Name entry_name( const NameEntry &entry ) noexcept
        {
            return messaging::Name::of( entry.name );
        }

        /// Whether `name`, an address taking a uid, can take the row's: inside
        /// a list's row, and one of its element's (`item.name` in a list of
        /// `item`). Said when not.
        [[nodiscard]] bool takes_row_uid( const std::string &path, const std::string &name,
                                          std::string_view what )
        {
            if( list_ == nullptr ) {
                const std::string row = " takes a uid: only a list's row " + std::string( what );
                reader_.problem( path, name + row + " one" );
                return false;
            }
            const std::string element = list_->list + ".";
            if( name.compare( 0, element.size(), element ) != 0 ) {
                reader_.problem( path, "in " + list_->name + "'s row, an address taking a uid is " +
                                           element + "<field>, not " + name );
                return false;
            }
            return true;
        }

        void bind( const std::string &path, const JsonValue &value, NodeType type,
                   NodeWriter &node )
        {
            const std::string *name = value.string_if();
            const NameEntry *entry = name != nullptr ? schema_.find( *name ) : nullptr;
            if( name == nullptr ) {
                reader_.problem( path, "an address's name, from names.json" );
                return;
            }
            if( entry == nullptr ) {
                reader_.problem( path, *name + " is not in names.json" );
                return;
            }
            if( !entry->verbs.has( Verb::state ) ) {
                reader_.problem( path, *name + " carries no state to show" );
                return;
            }
            if( entry->uid && !takes_row_uid( path, *name, "shows" ) ) {
                return;
            }
            if( !shows_type( type, entry->type ) ) {
                std::string what = "a " + std::string( node_type_name( type ) );
                what += " cannot show " + std::string( type_words( entry->type ) );
                reader_.problem( path, what + " (" + *name + ")" );
                return;
            }
            const bool settable = entry->verbs.has( Verb::set );
            const messaging::Name address = messaging::Name::of( *name );
            detail::FileWriting::bind( node, address, *name, entry->type, settable, entry->uid );
        }

        void tap( const std::string &path, const JsonValue &value, NodeWriter &node )
        {
            bool row_uid = false;
            const std::optional<std::string> line = tap_line( path, value, row_uid );
            if( !line ) {
                return;
            }
            if( row_uid ) {
                detail::FileWriting::tap_in_row( node, *line );
            } else {
                node.tap( *line );
            }
        }

        /// A tap's line, checked; nothing, and the problem said, when it is
        /// not one. `row_uid`: its telegram takes the row's.
        [[nodiscard]] std::optional<std::string>
        tap_line( const std::string &path, const JsonValue &value, bool &row_uid )
        {
            const std::string *line = value.string_if();
            const Tap read = line != nullptr ? read_tap( *line ) : Tap{ TapKind::invalid, {} };
            switch( read.kind ) {
                case TapKind::telegram:
                    if( !telegram( path, *line, row_uid ) ) {
                        return std::nullopt;
                    }
                    break;
                case TapKind::push:
                case TapKind::replace:
                case TapKind::open:
                    if( !navigates( path, read ) ) {
                        return std::nullopt;
                    }
                    break;
                case TapKind::close:
                    if( kind_ != LayoutKind::pane ) {
                        reader_.problem( path, "close closes the pane it is in: this is a screen" );
                        return std::nullopt;
                    }
                    break;
                case TapKind::back:
                case TapKind::quit:
                    break;
                case TapKind::none:
                case TapKind::invalid:
                    reader_.problem( path, "not a tap: set or do (a telegram, as the dev log "
                                           "writes it), push, replace or open <name>, back, "
                                           "close, quit" );
                    return std::nullopt;
            }
            return *line;
        }

        /// Whether a tap's telegram is one names.json allows; `row_uid` set
        /// when its address takes the row's uid.
        [[nodiscard]] bool telegram( const std::string &path, const std::string &line,
                                     bool &row_uid )
        {
            std::array<std::byte, 4096> storage{};
            messaging::TelegramData data( storage );
            const std::optional<messaging::Telegram> read = messaging::read_telegram( line, data );
            const std::string name( telegram_name( line ) );
            if( !read ) {
                reader_.problem( path, "not a telegram as the dev log writes it: " + line );
                return false;
            }
            const NameEntry *entry = schema_.find_id( read->address().name );
            if( entry == nullptr ) {
                reader_.problem( path, name + " is not in names.json" );
                return false;
            }
            const std::string verb( messaging::verb_text( read->verb() ) );
            if( !entry->verbs.has( read->verb() ) ) {
                reader_.problem( path, name + " does not carry " + verb );
                return false;
            }
            if( read->address().uid != 0 ) {
                reader_.problem( path, entry->name + ": the row gives the uid; write the "
                                                     "address without [...]" );
                return false;
            }
            if( entry->uid && !takes_row_uid( path, name, "sends" ) ) {
                return false;
            }
            row_uid = entry->uid;
            if( read->type() != entry->type ) {
                const std::string wanted( type_words( entry->type ) );
                std::string what = name + " takes " + wanted;
                if( read->type() == ValueType::none ) {
                    what += ": give it one";
                } else if( entry->type != ValueType::none ) {
                    what += ", not " + std::string( type_words( read->type() ) );
                }
                if( entry->type == ValueType::number && read->type() == ValueType::integer ) {
                    what += ": write a number with a point (7.0)";
                }
                reader_.problem( path, what );
                return false;
            }
            return true;
        }

        [[nodiscard]] bool navigates( const std::string &path, const Tap &read )
        {
            const std::string target( read.target );
            const bool to_pane = read.kind == TapKind::open;
            for( const LayoutTarget &layout : targets_ ) {
                if( layout.name != target ) {
                    continue;
                }
                if( to_pane && layout.kind != LayoutKind::pane ) {
                    reader_.problem( path, target + " is a screen: push or replace it" );
                    return false;
                }
                if( !to_pane && layout.kind != LayoutKind::screen ) {
                    reader_.problem( path, target + " is a pane: open it" );
                    return false;
                }
                return true;
            }
            if( schema_.has_screen( target ) ) {
                return true;
            }
            const std::string what = "no layout or screen is called " + target;
            reader_.problem( path, what + " (a C++ screen is listed in names.json's screens)" );
            return false;
        }

        void inside( const std::string &path, const JsonValue &value, NodeType type,
                     NodeWriter &node )
        {
            if( type == NodeType::table ) {
                if( const JsonValue *rows = value.find( "rows" ) ) {
                    this->rows( field( path, "rows" ), *rows, &node );
                }
            } else if( type == NodeType::scroll || type == NodeType::drawer ) {
                if( const JsonValue *one = value.find( "node" ) ) {
                    this->node( field( path, "node" ), *one, &node );
                }
            } else if( type == NodeType::stack || type == NodeType::flow ||
                       type == NodeType::tabs ) {
                if( const JsonValue *many = value.find( "nodes" ) ) {
                    const JsonValue::Array *list = many->array_if();
                    if( list == nullptr ) {
                        reader_.problem( field( path, "nodes" ), "a list of nodes" );
                        return;
                    }
                    for( std::size_t i = 0; i < list->size(); ++i ) {
                        this->node( at( field( path, "nodes" ), i ), ( *list )[i], &node );
                    }
                    const JsonValue *titles = value.find( "items" );
                    const JsonValue::Array *named =
                        titles != nullptr ? titles->array_if() : nullptr;
                    if( type == NodeType::tabs && named != nullptr &&
                        named->size() != list->size() ) {
                        reader_.problem( field( path, "nodes" ), "a page for each of its items" );
                    }
                }
            }
        }

        Reader &reader_;
        const NameSchema &schema_;
        std::span<const LayoutTarget> targets_;
        LayoutKind kind_;
        LayoutWriter &out_;
        /// The list whose row is being read; nullptr outside one.
        const NameEntry *list_ = nullptr;
};

} // namespace

const NameEntry *NameSchema::find( std::string_view name ) const noexcept
{
    const auto found = std::lower_bound( names.begin(), names.end(), name, name_below );
    return found != names.end() && found->name == name ? &*found : nullptr;
}

const NameEntry *NameSchema::find_id( messaging::Name name ) const noexcept
{
    for( const NameEntry &entry : names ) {
        if( messaging::Name::of( entry.name ) == name ) {
            return &entry;
        }
    }
    return nullptr;
}

bool NameSchema::has_screen( std::string_view name ) const noexcept
{
    return std::find( screens.begin(), screens.end(), name ) != screens.end();
}

bool read_json( std::string_view file, std::string_view text, data::JsonValue &out,
                FileProblems &problems )
{
    data::JsonParseResult parsed = data::parse_json( text );
    if( parsed.has_value() ) {
        out = std::move( *parsed );
        return true;
    }
    const data::JsonError &error = parsed.error();
    const data::JsonPlace place = data::json_place( text, error.at );
    FileProblem problem;
    problem.where = std::string( file ) + ":" + std::to_string( place.line );
    problem.where += ":" + std::to_string( place.column );
    problem.what = std::string( "not JSON: " ) + error.what();
    problems.push_back( std::move( problem ) );
    return false;
}

bool read_names( std::string_view file, const data::JsonValue &root, NameSchema &schema,
                 FileProblems &problems )
{
    Reader reader( file, problems );
    const JsonValue::Object *top = root.object_if();
    if( top == nullptr ) {
        reader.problem( {},
                        "not an object: names.json is { \"names\": {...}, \"screens\": [...] }" );
        return false;
    }
    std::vector<NameEntry> entries;
    for( const auto &[key, value] : *top ) {
        if( key == "names" ) {
            const JsonValue::Object *names = value.object_if();
            if( names == nullptr ) {
                reader.problem( key, "an object: each address's name, and what it carries" );
                continue;
            }
            for( const auto &[name, spec] : *names ) {
                const std::string path = "names[\"" + name + "\"]";
                const JsonValue::Object *fields = spec.object_if();
                if( !messaging::valid_name( name ) ) {
                    reader.problem( path, "not a name: lowercase words, digits and _, "
                                          "between dots" );
                } else if( fields == nullptr ) {
                    reader.problem( path, "an object: type, verbs, uid, note; or list" );
                } else {
                    read_entry( reader, path, name, *fields, entries );
                }
            }
        } else if( key == "screens" ) {
            read_screens( reader, value, schema.screens );
        } else if( key != "note" ) {
            reader.problem( key, "not a key of names.json (names, screens, note)" );
        }
    }
    std::sort( entries.begin(), entries.end(), by_name );
    for( std::size_t i = 1; i < entries.size(); ++i ) {
        if( entries[i].name == entries[i - 1].name ) {
            reader.problem( "names[\"" + entries[i].name + "\"]",
                            "declared twice (a list declares <name>.count itself)" );
        }
    }
    // Ids are 64-bit hashes: two names with one id would be one address.
    std::vector<std::pair<std::uint64_t, std::string>> ids;
    ids.reserve( entries.size() );
    for( const NameEntry &entry : entries ) {
        ids.emplace_back( messaging::Name::of( entry.name ).id, entry.name );
    }
    std::sort( ids.begin(), ids.end() );
    for( std::size_t i = 1; i < ids.size(); ++i ) {
        if( ids[i].first == ids[i - 1].first && ids[i].second != ids[i - 1].second ) {
            reader.problem( "names[\"" + ids[i].second + "\"]",
                            "hashes to the same id as " + ids[i - 1].second + ": rename one" );
        }
    }
    schema.names = std::move( entries );
    return reader.ok();
}

LayoutKind read_layout_kind( std::string_view file, const data::JsonValue &root,
                             FileProblems &problems )
{
    Reader reader( file, problems );
    if( root.object_if() == nullptr ) {
        reader.problem( {}, "not an object: a layout is { \"kind\": ..., \"rows\": [...] }" );
        return LayoutKind::screen;
    }
    const JsonValue *kind = root.find( "kind" );
    if( kind == nullptr ) {
        return LayoutKind::screen;
    }
    const std::string *word = kind->string_if();
    if( word != nullptr && *word == "screen" ) {
        return LayoutKind::screen;
    }
    if( word != nullptr && *word == "pane" ) {
        return LayoutKind::pane;
    }
    reader.problem( "kind", "screen or pane" );
    return LayoutKind::screen;
}

namespace
{

/// The keys a layout file has: `place`, `modal` and `fit` a pane's only.
[[nodiscard]] bool layout_key( std::string_view key ) noexcept
{
    constexpr std::array<std::string_view, 8> keys{ "kind",  "rows", "note",  "place",
                                                    "modal", "fit",  "title", "close" };
    return std::find( keys.begin(), keys.end(), key ) != keys.end();
}

/// A pane's `place`, `modal` and `fit`; a screen has none of them.
[[nodiscard]] PaneShape read_pane_shape( Reader &reader, const JsonValue &root, LayoutKind kind )
{
    PaneShape shape;
    const JsonValue *place = root.find( "place" );
    const JsonValue *modal = root.find( "modal" );
    const JsonValue *fit = root.find( "fit" );
    const JsonValue *close = root.find( "close" );
    if( kind != LayoutKind::pane ) {
        for( const std::string_view key : { "title", "close" } ) {
            if( root.find( key ) != nullptr ) {
                reader.problem( std::string( key ),
                                "a pane's: this is a screen (\"kind\": \"pane\")" );
            }
        }
        if( fit != nullptr ) {
            reader.problem( "fit", "a pane's: this is a screen (\"kind\": \"pane\")" );
        }
        if( place != nullptr ) {
            reader.problem( "place", "a pane's: this is a screen (\"kind\": \"pane\")" );
        }
        if( modal != nullptr ) {
            reader.problem( "modal", "a pane's: this is a screen (\"kind\": \"pane\")" );
        }
        return shape;
    }
    if( place != nullptr ) {
        const std::string *word = place->string_if();
        std::optional<PanePlace> read;
        if( word != nullptr ) {
            read = pane_place_named( *word );
        }
        if( read ) {
            shape.place = *read;
        } else {
            reader.problem( "place", "center, left, right, top or bottom" );
        }
    }
    if( modal != nullptr ) {
        const bool *read = modal->boolean_if();
        if( read != nullptr ) {
            shape.modal = *read;
        } else {
            reader.problem( "modal", "true or false" );
        }
    }
    if( fit != nullptr ) {
        const bool *read = fit->boolean_if();
        if( read != nullptr ) {
            shape.fit = *read;
        } else {
            reader.problem( "fit", "true or false" );
        }
    }
    if( close != nullptr ) {
        const bool *read = close->boolean_if();
        if( read != nullptr ) {
            shape.close = *read;
        } else {
            reader.problem( "close", "true or false" );
        }
    }
    return shape;
}

} // namespace

bool read_layout( std::string_view file, const data::JsonValue &root, const NameSchema &schema,
                  std::span<const LayoutTarget> targets, LayoutWriter &out, FileProblems &problems )
{
    const std::size_t before = problems.size();
    const LayoutKind kind = read_layout_kind( file, root, problems );
    if( problems.size() != before ) {
        return false;
    }
    Reader reader( file, problems );
    for( const auto &[key, ignored] : *root.object_if() ) {
        if( !layout_key( key ) ) {
            reader.problem( key, "not a key of a layout (kind, rows, note; a pane: place, modal, "
                                 "fit, title, close)" );
        }
    }
    out.set_pane( read_pane_shape( reader, root, kind ) );
    if( const JsonValue *title = root.find( "title" );
        title != nullptr && kind == LayoutKind::pane ) {
        const std::string *words = title->string_if();
        if( words == nullptr ) {
            reader.problem( "title", "a pane's title: words, in a string" );
        } else {
            out.set_pane_title( *words );
        }
    }
    LayoutReader layout( reader, schema, targets, kind, out );
    if( const JsonValue *rows = root.find( "rows" ) ) {
        layout.rows( "rows", *rows, nullptr );
    }
    if( reader.ok() && !out.complete() ) {
        reader.problem( {}, "more than a layout's storage holds" );
    }
    return reader.ok();
}

} // namespace sq::gui
