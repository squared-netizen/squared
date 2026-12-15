// sq.text's patterns: the parser, the compiler and the machine (pattern.cppm
// says what a pattern can say). No exceptions: the first error is kept, and
// the parser jumps to the end of its text, so every rule above it unwinds by
// its own path; every public call returns a Result.

module sq.text;

import std;

namespace sq::text
{

namespace pattern_detail
{

namespace
{

/** @brief Whether `point` is in an ASCII class named by its lower-case letter. */
[[nodiscard]] bool in_class( char letter, char32_t point ) noexcept
{
    if( point >= 128 ) {
        return false;
    }
    const auto c = static_cast<char>( point );
    const bool lower = c >= 'a' && c <= 'z';
    const bool upper = c >= 'A' && c <= 'Z';
    const bool digit = c >= '0' && c <= '9';
    switch( letter ) {
        case 's':
            return c == ' ' || ( c >= '\t' && c <= '\r' );
        case 'd':
            return digit;
        case 'a':
            return lower || upper;
        case 'w':
            return lower || upper || digit;
        case 'l':
            return lower;
        case 'u':
            return upper;
        case 'x':
            return digit || ( c >= 'a' && c <= 'f' ) || ( c >= 'A' && c <= 'F' );
        case 'c':
            return c < 0x20 || c == 0x7F;
        case 'g':
            return c > 0x20 && c < 0x7F;
        case 'p':
            return c > 0x20 && c < 0x7F && !lower && !upper && !digit;
        default:
            return false;
    }
}

} // namespace

void CharSet::add( char32_t low, char32_t high )
{
    for( char32_t c = low; c <= high && c < 128; ++c ) {
        ascii.at( c >> 6U ) |= std::uint64_t{ 1 } << ( c & 63U );
    }
    if( high >= 128 ) {
        ranges.emplace_back( std::max<char32_t>( low, 128 ), high );
    }
}

bool CharSet::has( char32_t point ) const noexcept
{
    bool in = false;
    if( point < 128 ) {
        in = ( ( ascii[point >> 6U] >> ( point & 63U ) ) & 1U ) != 0;
    } else if( point != invalid_code_point ) {
        in = std::ranges::any_of( ranges, [point]( const auto &range ) {
            return point >= range.first && point <= range.second;
        } );
    }
    if( !in ) {
        in = std::ranges::any_of( classes, [point]( const auto &cls ) {
            return in_class( cls.first, point ) != cls.second;
        } );
    }
    return in != negated;
}

namespace
{

/** @brief Adds the class %name to `set`; false when there is no such class. */
[[nodiscard]] bool add_class( CharSet &set, std::string_view name )
{
    if( name == "nl" ) {
        set.add( '\n', '\n' );
        return true;
    }
    if( name.size() != 1 ) {
        return false;
    }
    const char c = name[0];
    const char lower = static_cast<char>( c >= 'A' && c <= 'Z' ? c + 32 : c );
    if( std::string_view( "sdawluxcgp" ).find( lower ) == std::string_view::npos ) {
        return false;
    }
    set.classes.emplace_back( lower, c != lower );
    return true;
}

// --- the syntax tree -----------------------------------------------------------

enum class K : std::uint8_t {
    Empty,
    Literal,
    Any,
    Set,
    Seq,
    Choice,
    Star,
    Plus,
    Opt,
    And,
    Not,
    Capture,
    Named,
    Subst,
    Replace,
    Call,
    BackReference
};

struct Node
{
        K kind = K::Empty;
        std::vector<std::uint32_t> kids;
        std::string text;        ///< literal, name, replacement, called rule
        std::uint32_t index = 0; ///< set, or the called rule once resolved
        std::uint32_t at = 0;    ///< where it is, among every text (PatternError's `at`)
};

Node node( K kind, std::vector<std::uint32_t> kids = {}, std::string text = {},
           std::uint32_t index = 0 )
{
    Node n;
    n.kind = kind;
    n.kids = std::move( kids );
    n.text = std::move( text );
    n.index = index;
    return n;
}

struct Rule
{
        std::string name;
        std::uint32_t body = 0;
        std::uint16_t source = 0;
        bool from_pattern = false;
};

struct Tree
{
        std::vector<Node> nodes;
        std::vector<CharSet> sets;
        std::vector<Rule> rules;
        /// The first compile error, when there is one: where it is (PatternError's `at`).
        PatternErrorCode error = PatternErrorCode::None;
        std::uint32_t error_at = 0;

        void fail( PatternErrorCode code, std::uint32_t at ) noexcept
        {
            if( error == PatternErrorCode::None ) {
                error = code;
                error_at = at;
            }
        }
        [[nodiscard]] bool failed() const noexcept { return error != PatternErrorCode::None; }
        [[nodiscard]] PatternError failure() const noexcept { return { error, 0, error_at }; }
};

[[nodiscard]] std::uint32_t offset( std::size_t at ) noexcept
{
    return static_cast<std::uint32_t>(
        std::min<std::size_t>( at, std::numeric_limits<std::uint32_t>::max() ) );
}

class Parser
{
    public:
        /// `base`: where `text` starts among every text compile() was given.
        Parser( Tree &tree, std::string_view text, std::size_t base, std::uint16_t source,
                bool from_pattern )
            : tree_( tree )
            , s_( text )
            , base_( base )
            , source_( source )
            , from_pattern_( from_pattern )
        {}

        /// A pattern: an expression (or a grammar), and nothing after it.
        std::uint32_t pattern()
        {
            const std::uint32_t e = expression();
            skip();
            if( p_ < s_.size() ) {
                fail( p_, PatternErrorCode::UnexpectedText );
            }
            return e;
        }

        /// A grammar file: definitions only.
        void definitions()
        {
            skip();
            if( p_ == s_.size() ) {
                fail( p_, PatternErrorCode::NoRules );
            }
            while( true ) {
                skip();
                if( p_ == s_.size() ) {
                    return;
                }
                if( !at_definition() ) {
                    fail( p_, PatternErrorCode::ExpectedRule );
                    return;
                }
                definition();
            }
        }

    private:
        /// Keeps the first error and goes to the end of the text, where every
        /// rule stops: the caller returns at once wherever it would read on.
        void fail( std::size_t at, PatternErrorCode code ) noexcept
        {
            tree_.fail( code, offset( base_ + at ) );
            p_ = s_.size();
        }

        std::uint32_t add( Node n, std::size_t at )
        {
            n.at = offset( base_ + at );
            tree_.nodes.push_back( std::move( n ) );
            return static_cast<std::uint32_t>( tree_.nodes.size() - 1 );
        }

        void skip()
        {
            while( p_ < s_.size() ) {
                const char c = s_[p_];
                if( c == ' ' || c == '\t' || c == '\n' || c == '\r' ) {
                    ++p_;
                } else if( s_.substr( p_, 2 ) == "--" ) {
                    while( p_ < s_.size() && s_[p_] != '\n' ) {
                        ++p_;
                    }
                } else {
                    break;
                }
            }
        }

        [[nodiscard]] static bool name_start( char c )
        {
            return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || c == '_';
        }
        [[nodiscard]] static bool name_char( char c )
        {
            return name_start( c ) || ( c >= '0' && c <= '9' );
        }

        std::string name()
        {
            if( p_ >= s_.size() || !name_start( s_[p_] ) ) {
                fail( p_, PatternErrorCode::ExpectedName );
            }
            const std::size_t from = p_;
            while( p_ < s_.size() && name_char( s_[p_] ) ) {
                ++p_;
            }
            return std::string( s_.substr( from, p_ - from ) );
        }

        /// A class's name, after its %: nl, or one letter.
        std::string class_name()
        {
            if( s_.substr( p_, 2 ) == "nl" ) {
                p_ += 2;
                return "nl";
            }
            if( p_ >= s_.size() || !name_start( s_[p_] ) || s_[p_] == '_' ) {
                fail( p_, PatternErrorCode::ExpectedClassName );
                return {};
            }
            return std::string( 1, s_[p_++] );
        }

        [[nodiscard]] bool at_definition()
        {
            const std::size_t keep = p_;
            bool yes = false;
            if( p_ < s_.size() && name_start( s_[p_] ) ) {
                while( p_ < s_.size() && name_char( s_[p_] ) ) {
                    ++p_;
                }
                skip();
                yes = s_.substr( p_, 2 ) == "<-";
            }
            p_ = keep;
            return yes;
        }

        void expect( std::string_view what, PatternErrorCode code )
        {
            skip();
            if( s_.substr( p_, what.size() ) != what ) {
                fail( p_, code );
                return;
            }
            p_ += what.size();
        }

        std::string definition()
        {
            const std::size_t at = p_;
            std::string n = name();
            expect( "<-", PatternErrorCode::ExpectedArrow );
            const std::uint32_t body = alternative();
            for( Rule &r : tree_.rules ) {
                if( r.name != n ) {
                    continue;
                }
                if( r.source == source_ ) {
                    fail( at, PatternErrorCode::RuleDefinedTwice );
                    return n;
                }
                if( from_pattern_ &&
                    !r.from_pattern ) { // the pattern's own rule wins over a grammar's
                    r = Rule{ n, body, source_, true };
                    return n;
                }
                fail( at, PatternErrorCode::RuleInAnotherGrammar );
                return n;
            }
            tree_.rules.push_back( Rule{ n, body, source_, from_pattern_ } );
            return n;
        }

        std::uint32_t expression()
        {
            skip();
            if( !at_definition() ) {
                return alternative();
            }
            const std::size_t at = p_;
            std::string start; // the first rule this grammar defines is where it starts
            while( true ) {
                skip();
                if( !at_definition() ) {
                    break;
                }
                std::string n = definition();
                if( start.empty() ) {
                    start = std::move( n );
                }
            }
            return add( node( K::Call, {}, std::move( start ) ), at );
        }

        std::uint32_t alternative()
        {
            const std::size_t at = p_;
            std::vector<std::uint32_t> kids{ sequence() };
            while( true ) {
                skip();
                if( p_ < s_.size() && s_[p_] == '/' ) {
                    ++p_;
                    kids.push_back( sequence() );
                } else {
                    break;
                }
            }
            if( kids.size() == 1 ) {
                return kids[0];
            }
            return add( node( K::Choice, std::move( kids ) ), at );
        }

        [[nodiscard]] bool sequence_ends() const
        {
            const char c = s_[p_];
            return c == ')' || c == '/' || c == '}' || s_.substr( p_, 2 ) == ":}" ||
                   s_.substr( p_, 2 ) == "~}";
        }

        std::uint32_t sequence()
        {
            skip();
            const std::size_t at = p_;
            std::vector<std::uint32_t> kids;
            while( true ) {
                skip();
                if( p_ >= s_.size() || sequence_ends() || at_definition() ) {
                    break;
                }
                kids.push_back( prefix() );
            }
            if( kids.empty() ) {
                return add( node( K::Empty ), at );
            }
            if( kids.size() == 1 ) {
                return kids[0];
            }
            return add( node( K::Seq, std::move( kids ) ), at );
        }

        std::uint32_t prefix()
        {
            skip();
            const std::size_t at = p_;
            if( p_ < s_.size() && ( s_[p_] == '&' || s_[p_] == '!' ) ) {
                const K k = s_[p_] == '&' ? K::And : K::Not;
                ++p_;
                const std::uint32_t kid = prefix();
                return add( node( k, { kid } ), at );
            }
            return suffix();
        }

        std::uint32_t suffix()
        {
            const std::size_t at = p_;
            std::uint32_t e = primary();
            while( true ) {
                skip();
                if( p_ >= s_.size() ) {
                    break;
                }
                const char c = s_[p_];
                if( c == '*' || c == '+' || c == '?' ) {
                    ++p_;
                    const K k = c == '*' ? K::Star : c == '+' ? K::Plus : K::Opt;
                    e = add( node( k, { e } ), at );
                } else if( s_.substr( p_, 2 ) == "->" ) {
                    p_ += 2;
                    skip();
                    if( p_ >= s_.size() || ( s_[p_] != '\'' && s_[p_] != '"' ) ) {
                        fail( p_, PatternErrorCode::ExpectedReplacement );
                        break;
                    }
                    std::string text = quoted();
                    e = add( node( K::Replace, { e }, std::move( text ) ), at );
                } else {
                    break;
                }
            }
            return e;
        }

        std::string quoted()
        {
            const char q = s_[p_];
            const std::size_t open = p_;
            const std::size_t close = s_.find( q, p_ + 1 );
            if( close == std::string_view::npos ) {
                fail( open, PatternErrorCode::UnclosedQuote );
                return {};
            }
            p_ = close + 1;
            return std::string( s_.substr( open + 1, close - open - 1 ) );
        }

        std::uint32_t class_set()
        {
            const std::size_t at = p_;
            ++p_; // %
            const std::string n = class_name();
            CharSet set;
            if( !add_class( set, n ) ) {
                fail( at, PatternErrorCode::NoSuchClass );
            }
            tree_.sets.push_back( std::move( set ) );
            return add( node( K::Set, {}, {}, static_cast<std::uint32_t>( tree_.sets.size() - 1 ) ),
                        at );
        }

        std::uint32_t braces()
        {
            const std::size_t at = p_;
            if( s_.substr( p_, 2 ) == "{:" ) {
                p_ += 2;
                skip();
                std::string n = name();
                expect( ":", PatternErrorCode::ExpectedColon );
                const std::uint32_t e = expression();
                skip();
                if( s_.substr( p_, 2 ) == ":}" ) {
                    p_ += 2;
                } else {
                    expect( "}", PatternErrorCode::ExpectedCloseBrace );
                }
                return add( node( K::Named, { e }, std::move( n ) ), at );
            }
            if( s_.substr( p_, 2 ) == "{~" ) {
                p_ += 2;
                const std::uint32_t e = expression();
                expect( "~}", PatternErrorCode::ExpectedCloseSubstitution );
                return add( node( K::Subst, { e } ), at );
            }
            ++p_;
            skip();
            if( p_ < s_.size() && s_[p_] == '}' ) {
                fail( at, PatternErrorCode::EmptyCapture );
                return add( node( K::Empty ), at );
            }
            const std::uint32_t e = expression();
            expect( "}", PatternErrorCode::ExpectedCloseBrace );
            return add( node( K::Capture, { e } ), at );
        }

        std::uint32_t primary()
        {
            skip();
            const std::size_t at = p_;
            if( p_ >= s_.size() ) {
                fail( p_, PatternErrorCode::ExpectedPattern );
                return add( node( K::Empty ), at );
            }
            const char c = s_[p_];
            switch( c ) {
                case '(': {
                    ++p_;
                    const std::uint32_t e = expression();
                    expect( ")", PatternErrorCode::ExpectedCloseParen );
                    return e;
                }
                case '"':
                case '\'': {
                    std::string text = quoted();
                    return add( node( K::Literal, {}, std::move( text ) ), at );
                }
                case '[':
                    return set_class();
                case '%':
                    return class_set();
                case '{':
                    return braces();
                case '.':
                    ++p_;
                    return add( node( K::Any ), at );
                case '=': {
                    ++p_;
                    std::string n = name();
                    if( n.empty() ) {
                        fail( p_, PatternErrorCode::ExpectedName );
                    }
                    return add( node( K::BackReference, {}, std::move( n ) ), at );
                }
                case '<': {
                    ++p_;
                    std::string n = name();
                    expect( ">", PatternErrorCode::ExpectedCloseAngle );
                    return add( node( K::Call, {}, std::move( n ) ), at );
                }
                default:
                    break;
            }
            if( name_start( c ) ) {
                std::string n = name();
                return add( node( K::Call, {}, std::move( n ) ), at );
            }
            fail( at, PatternErrorCode::UnexpectedText );
            return add( node( K::Empty ), at );
        }

        /// One member of a [set]: a %class, a character or a range.
        void set_member( CharSet &set )
        {
            if( s_[p_] == '%' && p_ + 1 < s_.size() && name_start( s_[p_ + 1] ) ) {
                const std::size_t cls = p_;
                ++p_;
                const std::string n = class_name();
                if( !add_class( set, n ) ) {
                    fail( cls, PatternErrorCode::NoSuchClass );
                }
                return;
            }
            const auto [low, n] = decode_utf8( s_, p_ );
            p_ += n;
            if( p_ + 1 < s_.size() && s_[p_] == '-' && s_[p_ + 1] != ']' ) {
                const std::size_t range = p_;
                ++p_;
                const auto [high, m] = decode_utf8( s_, p_ );
                p_ += m;
                if( high < low || low == invalid_code_point || high == invalid_code_point ) {
                    fail( range, PatternErrorCode::BackwardRange );
                    return;
                }
                set.add( low, high );
            } else if( low != invalid_code_point ) {
                set.add( low, low );
            } else {
                fail( p_ - n, PatternErrorCode::NotUtf8InSet );
            }
        }

        std::uint32_t set_class()
        {
            const std::size_t at = p_;
            ++p_; // [
            CharSet set;
            if( p_ < s_.size() && s_[p_] == '^' ) {
                set.negated = true;
                ++p_;
            }
            bool first = true;
            while( true ) {
                if( p_ >= s_.size() ) {
                    fail( at, PatternErrorCode::UnclosedSet );
                    break;
                }
                if( s_[p_] == ']' && !first ) {
                    ++p_;
                    break;
                }
                first = false;
                set_member( set );
            }
            tree_.sets.push_back( std::move( set ) );
            return add( node( K::Set, {}, {}, static_cast<std::uint32_t>( tree_.sets.size() - 1 ) ),
                        at );
        }

        Tree &tree_;
        std::string_view s_;
        std::size_t p_ = 0;
        std::size_t base_;
        std::uint16_t source_;
        bool from_pattern_;
};

// --- the compiler ---------------------------------------------------------------

class Compiler
{
    public:
        explicit Compiler( Tree &tree )
            : t_( tree )
        {}

        Program run( std::uint32_t root )
        {
            resolve();
            if( t_.failed() ) {
                return {}; // a call to no rule: nothing below may follow it
            }
            nullable_.assign( t_.rules.size(), false );
            for( bool changed = true; changed; ) {
                changed = false;
                for( std::size_t i = 0; i < t_.rules.size(); ++i ) {
                    if( !nullable_[i] && nullable( t_.rules[i].body ) ) {
                        nullable_[i] = true;
                        changed = true;
                    }
                }
            }
            checked_.assign( t_.nodes.size(), false );
            check( root );
            if( t_.failed() ) {
                return {};
            }
            p_.sets = t_.sets;
            rule_starts_.assign( t_.rules.size(), RuleStarts{} );
            emit( root );
            put( { Op::End } );
            for( std::size_t i = 0; i < queue_.size(); ++i ) {
                const std::uint32_t r = queue_[i];
                address_[r] = here();
                emit( t_.rules[r].body );
                put( { Op::Return } );
            }
            for( const auto &[at, rule] : calls_ ) {
                p_.code[at].a = address_[rule];
            }
            if( !nullable( root ) ) {
                const auto first = starts( root );
                if( first && !first->all() ) {
                    p_.first_bytes = first;
                    if( first->count() == 1 ) {
                        for( std::size_t b = 0; b < 256; ++b ) {
                            if( first->test( b ) ) {
                                p_.first_byte = static_cast<unsigned char>( b );
                            }
                        }
                    }
                }
            }
            return std::move( p_ );
        }

    private:
        void fail( const Node &n, PatternErrorCode code ) noexcept { t_.fail( code, n.at ); }

        void resolve()
        {
            for( Node &n : t_.nodes ) {
                if( n.kind != K::Call ) {
                    continue;
                }
                const auto it = std::ranges::find( t_.rules, n.text, &Rule::name );
                if( it == t_.rules.end() ) {
                    fail( n, PatternErrorCode::NoSuchRule );
                    continue;
                }
                n.index = static_cast<std::uint32_t>( it - t_.rules.begin() );
            }
        }

        [[nodiscard]] bool nullable( std::uint32_t id ) const
        {
            const Node &n = t_.nodes[id];
            const auto kid_nullable = [this]( std::uint32_t k ) { return nullable( k ); };
            switch( n.kind ) {
                case K::Empty:
                    return true;
                case K::Literal:
                    return n.text.empty();
                case K::Any:
                case K::Set:
                    return false;
                case K::Seq:
                    return std::ranges::all_of( n.kids, kid_nullable );
                case K::Choice:
                    return std::ranges::any_of( n.kids, kid_nullable );
                case K::Star:
                case K::Opt:
                case K::And:
                case K::Not:
                case K::BackReference: // the capture may have matched nothing
                    return true;
                case K::Plus:
                case K::Capture:
                case K::Named:
                case K::Subst:
                case K::Replace:
                    return nullable( n.kids[0] );
                case K::Call:
                    return nullable_[n.index];
            }
            return true;
        }

        void check( std::uint32_t id )
        {
            if( checked_[id] ) {
                return;
            }
            checked_[id] = true;
            const Node &n = t_.nodes[id];
            if( ( n.kind == K::Star || n.kind == K::Plus ) && nullable( n.kids[0] ) ) {
                fail( n, PatternErrorCode::EmptyRepetition );
            }
            for( const std::uint32_t k : n.kids ) {
                check( k );
            }
            if( n.kind == K::Call ) {
                check( t_.rules[n.index].body );
            }
        }

        [[nodiscard]] std::uint32_t here() const
        {
            return static_cast<std::uint32_t>( p_.code.size() );
        }
        std::uint32_t put( Inst i )
        {
            p_.code.push_back( i );
            return here() - 1;
        }
        void patch( std::uint32_t at ) { p_.code[at].a = here(); }

        std::uint32_t string( std::string s )
        {
            p_.strings.push_back( std::move( s ) );
            return static_cast<std::uint32_t>( p_.strings.size() - 1 );
        }

        void capture( std::uint32_t id, CaptureKind kind, std::uint32_t str )
        {
            p_.captures = true;
            put( { Op::Open, static_cast<std::uint8_t>( kind ), str } );
            emit( id );
            put( { Op::Close } );
        }

        void emit_choice( const Node &n )
        {
            std::vector<std::uint32_t> commits;
            for( std::size_t i = 0; i + 1 < n.kids.size(); ++i ) {
                // An alternative that must take a byte, and can say which it
                // starts with, is passed by at any other byte without a choice
                // pushed and popped: most places a search tries fail this way.
                std::optional<std::size_t> test;
                if( !nullable( n.kids[i] ) ) {
                    if( const auto first = starts( n.kids[i] ); first && !first->all() ) {
                        test = p_.tests.size();
                        p_.tests.push_back( { *first, 0 } );
                        put( { Op::Test, 0, static_cast<std::uint32_t>( *test ) } );
                    }
                }
                const std::uint32_t choice = put( { Op::Choice } );
                emit( n.kids[i] );
                commits.push_back( put( { Op::Commit } ) );
                patch( choice );
                if( test ) {
                    p_.tests[*test].next = here();
                }
            }
            emit( n.kids.back() );
            for( const std::uint32_t c : commits ) {
                patch( c );
            }
        }

        void emit_repeat( const Node &n )
        {
            if( n.kind == K::Plus ) {
                emit( n.kids[0] );
            }
            if( t_.nodes[n.kids[0]].kind == K::Set ) {
                // One instruction for the whole run, not a choice and a commit per character.
                put( { Op::Span, 0, t_.nodes[n.kids[0]].index } );
                return;
            }
            const std::uint32_t choice = put( { Op::Choice } );
            const std::uint32_t body = here();
            emit( n.kids[0] );
            put( { Op::PartialCommit, 0, body } );
            patch( choice );
        }

        void emit_optional( const Node &n )
        {
            const std::uint32_t choice = put( { Op::Choice } );
            emit( n.kids[0] );
            const std::uint32_t commit = put( { Op::Commit } );
            patch( choice );
            patch( commit );
        }

        void emit_and( const Node &n )
        {
            const std::uint32_t choice = put( { Op::Choice } );
            emit( n.kids[0] );
            const std::uint32_t back = put( { Op::BackCommit } );
            patch( choice );
            put( { Op::Fail } );
            patch( back );
        }

        void emit_not( const Node &n )
        {
            const std::uint32_t choice = put( { Op::Choice } );
            emit( n.kids[0] );
            put( { Op::FailTwice } );
            patch( choice );
        }

        void emit_call( const Node &n )
        {
            if( !address_.contains( n.index ) ) {
                address_[n.index] = 0;
                queue_.push_back( n.index );
            }
            calls_.emplace_back( put( { Op::Call } ), n.index );
        }

        void emit( std::uint32_t id )
        {
            const Node &n = t_.nodes[id];
            switch( n.kind ) {
                case K::Empty:
                    break;
                case K::Literal:
                    for( const char c : n.text ) {
                        put( { Op::Byte, 0, static_cast<unsigned char>( c ) } );
                    }
                    break;
                case K::Any:
                    put( { Op::Any } );
                    break;
                case K::Set:
                    put( { Op::Set, 0, n.index } );
                    break;
                case K::Seq:
                    for( const std::uint32_t k : n.kids ) {
                        emit( k );
                    }
                    break;
                case K::Choice:
                    emit_choice( n );
                    break;
                case K::Plus:
                case K::Star:
                    emit_repeat( n );
                    break;
                case K::Opt:
                    emit_optional( n );
                    break;
                case K::And:
                    emit_and( n );
                    break;
                case K::Not:
                    emit_not( n );
                    break;
                case K::Capture:
                    capture( n.kids[0], CaptureKind::Simple, 0 );
                    break;
                case K::Named:
                    capture( n.kids[0], CaptureKind::Named, string( n.text ) );
                    break;
                case K::BackReference:
                    if( std::ranges::none_of( t_.nodes, [&]( const Node &k ) {
                            return k.kind == K::Named && k.text == n.text;
                        } ) ) {
                        fail( n, PatternErrorCode::NoSuchBackReference );
                    }
                    put( { Op::BackReference, 0, string( n.text ) } );
                    break;
                case K::Subst:
                    capture( n.kids[0], CaptureKind::Substitution, 0 );
                    break;
                case K::Replace:
                    capture( n.kids[0], CaptureKind::Replacement, string( n.text ) );
                    break;
                case K::Call:
                    emit_call( n );
                    break;
            }
        }

        using Bytes = std::bitset<256>;

        /// The bytes a set's character can start with: its ASCII members,
        /// and every byte from 0x80 when it may take a character past ASCII.
        [[nodiscard]] Bytes set_starts( const CharSet &set ) const
        {
            Bytes b;
            for( char32_t c = 0; c < 128; ++c ) {
                if( set.has( c ) ) {
                    b.set( c );
                }
            }
            const bool wide =
                set.negated || !set.ranges.empty() ||
                std::ranges::any_of( set.classes, []( const auto &c ) { return c.second; } );
            if( wide ) {
                for( std::size_t c = 128; c < 256; ++c ) {
                    b.set( c );
                }
            }
            return b;
        }

        /// The bytes a match of `id` that takes any text can start with;
        /// nothing when it cannot say (a predicate, any character, a rule
        /// that calls itself before it takes a byte).
        [[nodiscard]] std::optional<Bytes> starts( std::uint32_t id )
        {
            const Node &n = t_.nodes[id];
            switch( n.kind ) {
                case K::Empty:
                    return Bytes{};
                case K::Literal: {
                    Bytes b;
                    if( !n.text.empty() ) {
                        b.set( static_cast<unsigned char>( n.text[0] ) );
                    }
                    return b;
                }
                case K::Any:
                case K::And:
                case K::Not:
                case K::BackReference:
                    return std::nullopt;
                case K::Set:
                    return set_starts( p_.sets[n.index] );
                case K::Seq: {
                    Bytes b;
                    for( const std::uint32_t k : n.kids ) {
                        const auto kb = starts( k );
                        if( !kb ) {
                            return std::nullopt;
                        }
                        b |= *kb;
                        if( !nullable( k ) ) {
                            break;
                        }
                    }
                    return b;
                }
                case K::Choice: {
                    Bytes b;
                    for( const std::uint32_t k : n.kids ) {
                        const auto kb = starts( k );
                        if( !kb ) {
                            return std::nullopt;
                        }
                        b |= *kb;
                    }
                    return b;
                }
                case K::Star:
                case K::Plus:
                case K::Opt:
                case K::Capture:
                case K::Named:
                case K::Subst:
                case K::Replace:
                    return starts( n.kids[0] );
                case K::Call: {
                    RuleStarts &r = rule_starts_[n.index];
                    if( r.state == RuleStarts::Busy ) {
                        return std::nullopt;
                    }
                    if( r.state == RuleStarts::Unknown ) {
                        r.state = RuleStarts::Busy;
                        r.bytes = starts( t_.rules[n.index].body );
                        r.state = RuleStarts::Known;
                    }
                    return r.bytes;
                }
            }
            return std::nullopt;
        }

        /// starts() of one rule: worked out once, and a rule that reaches
        /// itself again before it takes a byte says nothing.
        struct RuleStarts
        {
                enum State : std::uint8_t { Unknown, Busy, Known };
                State state = Unknown;
                std::optional<Bytes> bytes;
        };

        Tree &t_;
        Program p_;
        std::vector<bool> nullable_;
        std::vector<bool> checked_;
        std::map<std::uint32_t, std::uint32_t> address_;
        std::vector<std::uint32_t> queue_;
        std::vector<std::pair<std::uint32_t, std::uint32_t>> calls_;
        std::vector<RuleStarts> rule_starts_;
};

std::uint32_t to_end( Tree &tree, std::uint32_t root )
{
    tree.nodes.push_back( node( K::Any ) );
    tree.nodes.push_back( node( K::Not, { static_cast<std::uint32_t>( tree.nodes.size() - 1 ) } ) );
    tree.nodes.push_back(
        node( K::Seq, { root, static_cast<std::uint32_t>( tree.nodes.size() - 1 ) } ) );
    return static_cast<std::uint32_t>( tree.nodes.size() - 1 );
}

// --- the machine's captures -------------------------------------------------------

struct Mark
{
        bool open;
        CaptureKind kind;
        std::uint32_t str;
        std::size_t pos;
};

struct Built
{
        CaptureKind kind;
        std::uint32_t str;
        std::size_t begin;
        std::size_t end;
        std::vector<std::size_t> kids;
};

/// A replacement's text, with %0 its match and %% a %.
std::string replaced( const std::string &t, std::string_view matched )
{
    std::string out;
    for( std::size_t k = 0; k < t.size(); ++k ) {
        if( t[k] == '%' && k + 1 < t.size() && ( t[k + 1] == '0' || t[k + 1] == '%' ) ) {
            if( t[k + 1] == '0' ) {
                out += matched;
            } else {
                out += '%';
            }
            ++k;
        } else {
            out += t[k];
        }
    }
    return out;
}

std::string value( const Program &program, std::string_view s, const std::vector<Built> &all,
                   std::size_t i )
{
    const Built &b = all[i];
    switch( b.kind ) {
        case CaptureKind::Simple:
        case CaptureKind::Named:
            return std::string( s.substr( b.begin, b.end - b.begin ) );
        case CaptureKind::Replacement:
            return replaced( program.strings[b.str], s.substr( b.begin, b.end - b.begin ) );
        case CaptureKind::Substitution: {
            std::string out;
            std::size_t at = b.begin;
            for( const std::size_t k : b.kids ) {
                out += s.substr( at, all[k].begin - at );
                out += value( program, s, all, k );
                at = all[k].end;
            }
            out += s.substr( at, b.end - at );
            return out;
        }
    }
    return {};
}

void flatten( const Program &program, std::string_view s, const std::vector<Built> &all,
              std::size_t i, std::vector<PatternCapture> &out )
{
    const Built &b = all[i];
    out.push_back( PatternCapture{
        b.kind, b.kind == CaptureKind::Named ? program.strings[b.str] : std::string(), b.begin,
        b.end, value( program, s, all, i ) } );
    if( b.kind == CaptureKind::Simple || b.kind == CaptureKind::Named ) {
        for( const std::size_t k : b.kids ) {
            flatten( program, s, all, k, out );
        }
    }
}

PatternMatch build( const Program &program, std::string_view s, std::size_t begin, std::size_t end,
                    const std::vector<Mark> &marks )
{
    PatternMatch m{ begin, end, {} };
    if( marks.empty() ) {
        return m;
    }
    std::vector<Built> all;
    std::vector<std::size_t> open;
    std::vector<std::size_t> top;
    for( const Mark &k : marks ) {
        if( k.open ) {
            all.push_back( Built{ k.kind, k.str, k.pos, k.pos, {} } );
            ( open.empty() ? top : all[open.back()].kids ).push_back( all.size() - 1 );
            open.push_back( all.size() - 1 );
        } else {
            all[open.back()].end = k.pos;
            open.pop_back();
        }
    }
    for( const std::size_t i : top ) {
        flatten( program, s, all, i, m.captures );
    }
    return m;
}

struct Entry
{
        std::uint32_t next; ///< where to go: the alternative, or the return address
        bool call;
        std::size_t pos;
        std::size_t captures;
};

/// [begin, end) of the last closed named capture `name` among `marks`, for
/// a back reference; nothing when there is none (the reference fails). A
/// capture still open around the reference is not closed, so not counted.
std::optional<std::pair<std::size_t, std::size_t>>
captured( const Program &program, const std::vector<Mark> &marks, std::string_view name )
{
    for( std::size_t j = marks.size(); j-- > 0; ) {
        const Mark &open = marks[j];
        if( !open.open || open.kind != CaptureKind::Named || program.strings[open.str] != name ) {
            continue;
        }
        std::size_t depth = 0;
        for( std::size_t k = j + 1; k < marks.size(); ++k ) {
            if( marks[k].open ) {
                ++depth;
            } else if( depth == 0 ) {
                return std::pair{ open.pos, marks[k].pos };
            } else {
                --depth;
            }
        }
    }
    return std::nullopt;
}

/// The machine's two stacks, kept by a search between the places it tries.
struct Stacks
{
        std::vector<Entry> stack;
        std::vector<Mark> marks;
};

// The machine: one instruction a step, one switch. Split up, each case would
// need the whole state passed to it; it reads best as the paper writes it.
// Its two stacks are the caller's, emptied here, so a search that runs it at
// many places keeps their room instead of allocating it at each one.
// NOLINTNEXTLINE(readability-function-cognitive-complexity): the parsing machine's one dispatch loop
PatternResult<std::optional<PatternMatch>> machine( const Program &program, std::string_view s,
                                                    std::size_t at, std::uint64_t &steps,
                                                    std::size_t depth, Stacks &stacks )
{
    auto &stack = stacks.stack;
    auto &marks = stacks.marks;
    stack.clear();
    marks.clear();
    std::uint32_t pc = 0;
    std::size_t pos = at;
    const auto &code = program.code;
    const auto error = [at]( PatternErrorCode why ) {
        return std::unexpected( PatternError{ why, 0, offset( at ) } );
    };
    while( true ) {
        if( steps-- == 0 ) {
            return error( PatternErrorCode::TooManySteps );
        }
        const Inst &in = code[pc];
        bool failed = false;
        switch( in.op ) {
            case Op::End:
                return build( program, s, at, pos, marks );
            case Op::Byte:
                failed = pos >= s.size() || static_cast<unsigned char>( s[pos] ) != in.a;
                if( !failed ) {
                    ++pos;
                    ++pc;
                }
                break;
            case Op::Any:
                failed = pos >= s.size();
                if( !failed ) {
                    pos += decode_utf8( s, pos ).second;
                    ++pc;
                }
                break;
            case Op::Set: {
                failed = pos >= s.size();
                if( !failed ) {
                    const auto [cp, n] = decode_utf8( s, pos );
                    failed = !program.sets[in.a].has( cp );
                    if( !failed ) {
                        pos += n;
                        ++pc;
                    }
                }
                break;
            }
            case Op::Test: {
                const Test &t = program.tests[in.a];
                pc = pos < s.size() && t.bytes.test( static_cast<unsigned char>( s[pos] ) )
                         ? pc + 1
                         : t.next;
                break;
            }
            case Op::Span: {
                const CharSet &set = program.sets[in.a];
                while( pos < s.size() ) {
                    const auto byte = static_cast<unsigned char>( s[pos] );
                    if( byte < 0x80U ) { // most text: no decoding
                        if( !set.has( byte ) ) {
                            break;
                        }
                        ++pos;
                        continue;
                    }
                    const auto [cp, n] = decode_utf8( s, pos );
                    if( !set.has( cp ) ) {
                        break;
                    }
                    pos += n;
                }
                ++pc;
                break;
            }
            case Op::Choice:
                if( stack.size() >= depth ) {
                    return error( PatternErrorCode::TooDeep );
                }
                stack.push_back( { in.a, false, pos, marks.size() } );
                ++pc;
                break;
            case Op::Commit:
                stack.pop_back();
                pc = in.a;
                break;
            case Op::PartialCommit:
                stack.back().pos = pos;
                stack.back().captures = marks.size();
                pc = in.a;
                break;
            case Op::BackCommit:
                pos = stack.back().pos;
                marks.resize( stack.back().captures );
                stack.pop_back();
                pc = in.a;
                break;
            case Op::FailTwice:
                stack.pop_back();
                failed = true;
                break;
            case Op::Fail:
                failed = true;
                break;
            case Op::Call:
                if( stack.size() >= depth ) {
                    return error( PatternErrorCode::TooDeep );
                }
                stack.push_back( { pc + 1, true, 0, 0 } );
                pc = in.a;
                break;
            case Op::Return:
                pc = stack.back().next;
                stack.pop_back();
                break;
            case Op::Jump:
                pc = in.a;
                break;
            case Op::Open:
                marks.push_back( { true, static_cast<CaptureKind>( in.kind ), in.a, pos } );
                ++pc;
                break;
            case Op::Close:
                marks.push_back( { false, CaptureKind::Simple, 0, pos } );
                ++pc;
                break;
            case Op::BackReference: {
                const auto text = captured( program, marks, program.strings[in.a] );
                failed = !text || s.substr( pos ).substr( 0, text->second - text->first ) !=
                                      s.substr( text->first, text->second - text->first );
                if( !failed ) {
                    pos += text->second - text->first;
                    ++pc;
                }
                break;
            }
        }
        if( !failed ) {
            continue;
        }
        while( !stack.empty() && stack.back().call ) {
            stack.pop_back();
        }
        if( stack.empty() ) {
            return std::optional<PatternMatch>{};
        }
        pc = stack.back().next;
        pos = stack.back().pos;
        marks.resize( stack.back().captures );
        stack.pop_back();
    }
}

} // namespace

} // namespace pattern_detail

using namespace pattern_detail;

const PatternCapture *PatternMatch::named( std::string_view name ) const noexcept
{
    const auto it = std::ranges::find_if( captures, [name]( const PatternCapture &c ) {
        return c.kind == CaptureKind::Named && c.name == name;
    } );
    return it == captures.end() ? nullptr : &*it;
}

PatternPlace pattern_place( const PatternError &error, std::string_view pattern,
                            std::span<const PatternGrammar> grammars ) noexcept
{
    std::size_t base = 0;
    std::string_view text = pattern;
    std::size_t index = 0;
    for( std::size_t i = 0; i <= grammars.size(); ++i ) {
        text = i == 0 ? pattern : std::string_view( grammars[i - 1].text );
        index = i;
        if( error.at <= base + text.size() ) {
            break;
        }
        base += text.size() + 1;
    }
    const std::size_t at =
        std::min<std::size_t>( error.at - std::min<std::size_t>( base, error.at ), text.size() );
    const TextPlace place = text_place( text, at );
    return { index, place.line, place.column };
}

PatternResult<PatternGrammar> load_pattern_grammar( std::string name, std::string text )
{
    Tree tree;
    Parser( tree, text, 0, 0, false ).definitions();
    if( tree.failed() ) {
        return std::unexpected( tree.failure() );
    }
    return PatternGrammar{ std::move( name ), std::move( text ) };
}

PatternResult<Pattern> Pattern::compile( std::string_view source,
                                         std::span<const PatternGrammar> grammars,
                                         PatternOptions options )
{
    Tree tree;
    std::size_t base = source.size() + 1;
    for( std::size_t i = 0; i < grammars.size() && !tree.failed(); ++i ) {
        Parser( tree, grammars[i].text, base, static_cast<std::uint16_t>( i + 1 ), false )
            .definitions();
        base += grammars[i].text.size() + 1;
    }
    if( tree.failed() ) {
        return std::unexpected( tree.failure() );
    }
    std::uint32_t root = Parser( tree, source, 0, 0, true ).pattern();
    if( tree.failed() ) {
        return std::unexpected( tree.failure() );
    }
    if( options.to_end ) {
        root = to_end( tree, root );
    }
    Program program = Compiler( tree ).run( root );
    if( tree.failed() ) {
        return std::unexpected( tree.failure() );
    }
    return Pattern( std::move( program ) );
}

Pattern Pattern::literal( std::string_view text, PatternOptions options )
{
    Tree tree;
    tree.nodes.push_back( node( K::Literal, {}, std::string( text ) ) );
    std::uint32_t root = 0;
    if( options.to_end ) {
        root = to_end( tree, root );
    }
    return Pattern( Compiler( tree ).run( root ) );
}

PatternResult<std::optional<PatternMatch>> Pattern::match( std::string_view subject, std::size_t at,
                                                           PatternLimits limits ) const
{
    std::uint64_t steps = limits.steps;
    return run( subject, at, steps, limits.depth );
}

PatternResult<std::optional<PatternMatch>>
Pattern::find( std::string_view subject, std::size_t from, PatternLimits limits ) const
{
    std::uint64_t steps = limits.steps;
    pattern_detail::Stacks stacks;
    for( std::size_t at = from; at <= subject.size(); ) {
        if( program_.first_byte ) {
            at = subject.find( static_cast<char>( *program_.first_byte ), at );
            if( at == std::string_view::npos ) {
                return std::optional<PatternMatch>{};
            }
        } else if( program_.first_bytes ) {
            const auto &first = *program_.first_bytes;
            while( at < subject.size() &&
                   !first.test( static_cast<unsigned char>( subject[at] ) ) ) {
                ++at;
            }
            if( at == subject.size() ) {
                return std::optional<PatternMatch>{}; // a match takes a byte, and none is left
            }
        }
        auto m = pattern_detail::machine( program_, subject, at, steps, limits.depth, stacks );
        if( !m.has_value() || m->has_value() ) {
            return m;
        }
        if( at == subject.size() ) {
            break;
        }
        at += decode_utf8( subject, at ).second;
    }
    return std::optional<PatternMatch>{};
}

PatternResult<std::optional<PatternMatch>> Pattern::run( std::string_view subject, std::size_t at,
                                                         std::uint64_t &steps,
                                                         std::size_t depth ) const
{
    pattern_detail::Stacks stacks;
    return pattern_detail::machine( program_, subject, at, steps, depth, stacks );
}

} // namespace sq::text
