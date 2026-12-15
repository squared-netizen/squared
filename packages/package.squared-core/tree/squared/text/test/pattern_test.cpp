// sq.text's patterns against LPeg's documented behaviour (sqedit's tests,
// moved with the engine): literals, sets, choice, repetition, lookahead,
// captures, grammars, where an error is, and a pattern that backtracks
// without end failing cleanly instead of hanging; and how much a search
// allocates.

#include <cstdio>
#include <cstdlib>

import std;
import sq.text;

namespace
{

std::size_t allocations = 0;

} // namespace

// Counted, so a test can say how many allocations a search makes.
void *operator new( std::size_t size )
{
    ++allocations;
    void *p = std::malloc( size == 0 ? 1 : size ); // NOLINT(cppcoreguidelines-no-malloc)
    if( p == nullptr ) {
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

namespace
{

using sq::text::CaptureKind;
using sq::text::Pattern;
using sq::text::PatternCapture;
using sq::text::PatternErrorCode;
using sq::text::PatternGrammar;
using sq::text::PatternOptions;

int failures = 0;

void check( bool ok, std::string_view what )
{
    if( !ok ) {
        ++failures;
        std::fprintf( stderr, "FAIL %.*s\n", static_cast<int>( what.size() ), what.data() );
    }
}

Pattern pat( std::string_view source, std::span<const PatternGrammar> g = {},
             PatternOptions o = {} )
{
    auto p = Pattern::compile( source, g, o );
    if( !p.has_value() ) {
        std::fprintf( stderr, "does not compile: %.*s: %s\n", static_cast<int>( source.size() ),
                      source.data(), p.error().what() );
        std::exit( 1 );
    }
    return std::move( *p );
}

/// The text of the first match of `source` in `subject`, or "<none>".
std::string first( std::string_view source, std::string_view subject )
{
    auto m = pat( source ).find( subject );
    if( !m.has_value() ) {
        return std::string( "<error: " ) + m.error().what() + ">";
    }
    if( !m->has_value() ) {
        return "<none>";
    }
    return std::string( subject.substr( ( *m )->begin, ( *m )->end - ( *m )->begin ) );
}

/// Whether `source` matches at the start of `subject`, and how far.
std::optional<std::size_t> at_start( std::string_view source, std::string_view subject )
{
    auto m = pat( source ).match( subject );
    if( !m.has_value() || !m->has_value() ) {
        return std::nullopt;
    }
    return ( *m )->end;
}

std::vector<std::string> values( std::string_view source, std::string_view subject )
{
    std::vector<std::string> out;
    auto m = pat( source ).find( subject );
    if( m.has_value() && m->has_value() ) {
        for( const PatternCapture &c : ( *m )->captures ) {
            out.push_back( c.value );
        }
    }
    return out;
}

/// "text:line:column: what", the text "pattern" or a grammar's name; or "<compiled>".
std::string error_of( std::string_view source, std::span<const PatternGrammar> g = {} )
{
    auto p = Pattern::compile( source, g );
    if( p.has_value() ) {
        return "<compiled>";
    }
    const sq::text::PatternPlace place = sq::text::pattern_place( p.error(), source, g );
    const std::string name = place.text == 0 ? "pattern" : g[place.text - 1].name;
    return std::format( "{}:{}:{}: {}", name, place.line, place.column, p.error().what() );
}

PatternErrorCode code_of( std::string_view source )
{
    auto p = Pattern::compile( source );
    return p.has_value() ? PatternErrorCode::None : p.error().code;
}

} // namespace

int main()
{
    // Literals: quoted text means only itself.
    check( first( R"("id = gethostid ();")", "x = 1; id = gethostid (); y" ) ==
               "id = gethostid ();",
           "a literal with ( ) ; and spaces" );
    check( first( R"('a.b')", "axb a.b" ) == "a.b", "a dot in a literal is a dot" );
    check( first( R"("libc++: ")", "libc++: 23" ) == "libc++: ", "+ in a literal is a plus" );

    // Sets, any, classes.
    check( first( "[a-z_]+", "123 abc_d 9" ) == "abc_d", "a set with a range" );
    check( first( R"([^"]+)", R"("abc")" ) == "abc", "a negated set" );
    check( first( "%d+", "v 42 x" ) == "42", "%d" );
    check( first( "%w+", "  hello_x" ) == "hello", "%w is alphanumeric (LPeg's)" );
    check( first( "%S+", "  ab  " ) == "ab", "%S, the complement of %s" );
    check( first( "[%d_]+", "x 1_2 y" ) == "1_2", "a class inside a set" );
    check( first( ".", "é" ) == "é", ". is one code point" );
    check( at_start( "..", "é" ) == std::nullopt, "é is one character, not two" );
    check( first( "[à-ÿ]+", "voilà ça" ) == "à", "a set over code points" );
    check( at_start( ".", "\xff" ) == 1, "an invalid byte is one character" );

    // Sequence, ordered choice, possessive repetition.
    check( at_start( R"("a" / "ab")", "ab" ) == 1, "the first choice that matches wins" );
    check( at_start( R"("a"* "a")", "aaa" ) == std::nullopt, "repetition never gives back" );
    check( at_start( R"(("ab" / "a")* "c")", "abac" ) == 4, "repetition of a choice" );
    check( at_start( R"("x"?)", "y" ) == 0, "? matches nothing when it must" );
    check( at_start( R"("x"+)", "y" ) == std::nullopt, "+ needs one" );

    // Lookahead.
    check( at_start( R"(&"a" .)", "ab" ) == 1, "&p consumes nothing" );
    check( at_start( R"(!"a" .)", "ab" ) == std::nullopt, "!p fails when p matches" );
    check( first( R"((!"*/" .)* "*/")", "a /* b */ c" ) == "a /* b */", "!p in a loop" );

    // Captures.
    check( values( R"("libc++: " {.*})", "libc++: 23.1.0" ) == std::vector<std::string>{ "23.1.0" },
           "pick a field" );
    check( values( R"({%d+} "." {%d+})", "v1.25" ) == std::vector<std::string>{ "1", "25" },
           "two captures" );
    {
        auto m = pat( R"({:major: %d+ :} "." {:minor: %d+})" ).find( "v3.7" );
        const bool found = m.has_value() && m->has_value();
        check( found && ( *m )->named( "major" ) != nullptr &&
                   ( *m )->named( "major" )->value == "3" &&
                   ( *m )->named( "minor" )->value == "7" &&
                   ( *m )->named( "major" )->kind == CaptureKind::Named &&
                   ( *m )->named( "none" ) == nullptr,
               "named captures, both closing forms" );
    }
    check( values( R"({~ ("a" -> "b" / .)* ~})", "banana" ) == std::vector<std::string>{ "bbnbnb" },
           "a substitution capture" );
    check( values( R"(%d+ -> "<%0>")", "x 12" ) == std::vector<std::string>{ "<12>" },
           "a replacement with %0" );
    check( values( R"({ {"a"} "b" })", "ab" ) == std::vector<std::string>{ "ab", "a" },
           "nested captures, outer first" );
    check( pat( R"({"a"})" ).has_captures() && !pat( R"("a")" ).has_captures(), "has_captures" );

    // Grammars.
    const Pattern balanced = pat( R"peg(
        -- a balanced parenthesised group
        group <- "(" ( [^()] / group )* ")"
    )peg" );
    {
        auto m = balanced.find( "f(a(b)c) d" );
        check( m.has_value() && m->has_value() && ( *m )->begin == 1 && ( *m )->end == 8,
               "a recursive rule matches balanced text" );
    }
    check( error_of( "x <- y" ) == "pattern:1:6: no rule by this name (a grammar may define it)",
           "an undefined rule, with its place" );
    check( code_of( "a <- 'x' a <- 'y'" ) == PatternErrorCode::RuleDefinedTwice,
           "a rule defined twice" );

    // Grammars from files: a rule from one, and where its errors are.
    {
        auto strings = sq::text::load_pattern_grammar(
            "strings.peg", "-- a quoted string\nstring <- '\"' [^\"]* '\"'\n" );
        check( strings.has_value(), "a grammar loads" );
        const std::vector<PatternGrammar> g{ *strings };
        auto m =
            pat( R"('"version":' %s* {string})", g ).find( R"({"name": "x", "version": "1.2.3"})" );
        check( m.has_value() && m->has_value() && ( *m )->captures.size() == 1 &&
                   ( *m )->captures[0].value == "\"1.2.3\"",
               "a rule from a grammar" );
        check( error_of( "nothing", g ) ==
                   "pattern:1:1: no rule by this name (a grammar may define it)",
               "a rule a grammar lacks" );
        auto own = pat( R"(string <- "s" )", g ); // the pattern's own rule wins
        auto mo = own.match( "s" );
        check( mo.has_value() && mo->has_value(),
               "a pattern's rule replaces a grammar's of the same name" );

        // An error inside a grammar is placed in the grammar, past the pattern.
        const std::vector<PatternGrammar> broken{ PatternGrammar{ "first.peg", "a <- 'a'\n" },
                                                  PatternGrammar{ "second.peg",
                                                                  "b <- 'b'\nc <- d\n" } };
        check( error_of( "a b c", broken ) ==
                   "second.peg:2:6: no rule by this name (a grammar may define it)",
               "an error in the second grammar names it, line and column" );
        check( error_of( "a <- 'x'", std::vector<PatternGrammar>{ PatternGrammar{
                                         "g.peg", "a <- 'y'" } } ) == "<compiled>",
               "the pattern's rule wins over a grammar's" );
        check( error_of( "x",
                         std::vector<PatternGrammar>{ PatternGrammar{ "one.peg", "x <- 'y'" },
                                                      PatternGrammar{ "two.peg", "x <- 'z'" } } ) ==
                   "two.peg:1:1: another grammar defines this rule too",
               "two grammars defining one rule" );
    }
    {
        const std::string text = "x <- 'a\n";
        auto bad = sq::text::load_pattern_grammar( "bad.peg", text );
        const sq::text::PatternPlace place = bad.has_value()
                                                 ? sq::text::PatternPlace{}
                                                 : sq::text::pattern_place( bad.error(), text );
        check( !bad.has_value() && bad.error().code == PatternErrorCode::UnclosedQuote &&
                   place.text == 0 && place.line == 1 && place.column == 6,
               "a grammar's own error, in its own text" );
        check( !sq::text::load_pattern_grammar( "empty.peg", "  -- nothing\n" ).has_value(),
               "a grammar with no rules" );
    }

    // Errors, with where they are.
    check( error_of( R"("libc++: " {.*)" ) == "pattern:1:15: expected '}'", "an unclosed capture" );
    check( error_of( R"(sub "id = gethostid ();)" ) == "pattern:1:5: expected a closing quote",
           "an unclosed quote" );
    check( code_of( "[a-" ) == PatternErrorCode::UnclosedSet, "an unclosed set" );
    check( error_of( "%q" ) == "pattern:1:1: no such class", "an unknown class" );
    check( code_of( R"(("a"?)*)" ) == PatternErrorCode::EmptyRepetition,
           "a loop that could match nothing" );
    check( error_of( R"("a" ) )" ) == "pattern:1:5: unexpected text", "a stray parenthesis" );
    check( code_of( "[z-a]" ) == PatternErrorCode::BackwardRange, "a range backwards" );
    check( code_of( "{}" ) == PatternErrorCode::EmptyCapture, "an empty capture" );
    check( code_of( "'a' ->" ) == PatternErrorCode::ExpectedReplacement, "-> with nothing after" );
    check( code_of( "<a" ) == PatternErrorCode::ExpectedCloseAngle, "an unclosed <name" );
    check( code_of( "{~ 'a'" ) == PatternErrorCode::ExpectedCloseSubstitution,
           "an unclosed substitution" );
    check( code_of( "" ) == PatternErrorCode::None, "an empty pattern matches nothing at all" );
    check( error_of( "'é' %q" ) == "pattern:1:5: no such class", "a column counts characters" );

    // Bounded: a pattern that backtracks exponentially fails, it does not hang.
    {
        const Pattern p = pat( R"(s <- "a" s "b" / "a" s "c" / "a")" );
        const std::string text( 40, 'a' );
        auto m = p.match( text + "d", 0, { .steps = 1'000'000 } );
        check( !m.has_value() && m.error().code == PatternErrorCode::TooManySteps,
               "exponential backtracking hits the step limit" );
        auto left = pat( "r <- r 'x' / 'x'" ).match( "xxx" );
        check( !left.has_value() && left.error().code == PatternErrorCode::TooDeep,
               "left recursion hits the depth limit" );
    }

    // The whole line (-x), and searching past a pattern that may match nothing.
    check( !pat( R"("a" / "ab")", {}, { .to_end = true } ).match( "ab" ).value().has_value(),
           "to_end does not retry a committed choice, as in LPeg" );
    check( pat( R"("ab" / "a")", {}, { .to_end = true } ).match( "ab" ).value().has_value(),
           "to_end: the whole line" );
    check( !pat( R"("a")", {}, { .to_end = true } ).match( "ab" ).value().has_value(),
           "to_end: not a prefix" );
    check( first( R"(%s* "x")", "  x" ) == "  x", "a search does not skip a leading %s*" );
    check( first( R"("x")", "abcx" ) == "x", "a search skips to the first byte" );
    check( first( R"("x")", "abc" ) == "<none>", "a search that finds nothing" );

    // Literal.
    {
        auto m =
            Pattern::literal( R"(execve("/bin/sh", )" ).find( R"(r = execve("/bin/sh", argv);)" );
        check( m.has_value() && m->has_value() && ( *m )->begin == 4, "a literal pattern" );
        check( !Pattern::literal( "ab", { .to_end = true } ).match( "abc" ).value().has_value(),
               "a literal to the end" );
    }

    // UTF-8, as the patterns read it.
    check( sq::text::decode_utf8( "é", 0 ) == std::pair<char32_t, std::size_t>{ 0xE9, 2 },
           "decode_utf8: two bytes" );
    check( sq::text::decode_utf8( "\xC0\x80", 0 ).first == sq::text::invalid_code_point,
           "decode_utf8: an overlong form is not a character" );
    {
        const auto at = []( std::string_view t, std::size_t i ) {
            const sq::text::TextPlace p = sq::text::text_place( t, i );
            return std::pair{ p.line, p.column };
        };
        check( at( "ab\ncd", 0 ) == std::pair<std::size_t, std::size_t>{ 1, 1 },
               "text_place: the start is 1:1" );
        check( at( "ab\ncd", 4 ) == std::pair<std::size_t, std::size_t>{ 2, 2 },
               "text_place: after a newline, a new line" );
        check( at( "\xC3\xA9x", 2 ) == std::pair<std::size_t, std::size_t>{ 1, 2 },
               "text_place: a column counts characters, not bytes" );
        check( at( "ab", 99 ) == std::pair<std::size_t, std::size_t>{ 1, 3 },
               "text_place: past the end is the end" );
    }

    // Replacements: captures by number and name, braces and escapes.
    {
        const auto replaced = []( std::string_view pattern, std::string_view replacement,
                                  std::string_view subject ) -> std::string {
            auto p = sq::text::Pattern::compile( pattern );
            auto r = sq::text::Replacement::compile( replacement );
            if( !p.has_value() || !r.has_value() ) {
                return "<compile>";
            }
            auto m = p->find( subject, 0 );
            if( !m.has_value() || !m->has_value() ) {
                return "<no match>";
            }
            std::string out;
            if( auto e = r->expand( subject, **m, out ); !e.has_value() ) {
                return std::format( "<{}@{}>", static_cast<int>( e.error().code ), e.error().at );
            }
            return out;
        };
        check( replaced( "{%a+} '=' {%d+}", "{2}={1} ({0})", "x=42" ) == "42=x (x=42)",
               "replacement: captures by number, {0} the match" );
        check( replaced( "{:k: %a+ :} '=' {:v: %d+ :}", "{v}:{k}", "x=42" ) == "42:x",
               "replacement: captures by name" );
        check( replaced( "%a+", "{{{0}}}\\n\\t\\\\", "ab" ) == "{ab}\n\t\\",
               "replacement: braces and escapes" );
        check( replaced( "{%a+}", "{2}", "ab" ) ==
                   std::format( "<{}@0>", static_cast<int>(
                                              sq::text::PatternErrorCode::NoSuchCaptureNumber ) ),
               "replacement: a number past the captures" );
        check( replaced( "{%a+}", "x{nope}", "ab" ) ==
                   std::format( "<{}@1>",
                                static_cast<int>( sq::text::PatternErrorCode::NoSuchCaptureName ) ),
               "replacement: a name not captured" );
        const auto unclosed = sq::text::Replacement::compile( "ab{1" );
        check( !unclosed.has_value() &&
                   unclosed.error().code == sq::text::PatternErrorCode::UnclosedReplacementBrace &&
                   unclosed.error().at == 2,
               "replacement: an unclosed brace, where" );
        const auto stray = sq::text::Replacement::compile( "a}b" );
        check( !stray.has_value() &&
                   stray.error().code == sq::text::PatternErrorCode::StrayReplacementBrace &&
                   stray.error().at == 1,
               "replacement: a stray brace, where" );
        check( sq::text::Replacement::compile( "plain {{text}}" )->fixed() &&
                   !sq::text::Replacement::compile( "{1}" )->fixed(),
               "replacement: fixed when it names no capture" );
    }

    // Back references (=name, as LPeg's re): a C++ raw string closes with
    // its own delimiter, whatever it is.
    {
        const std::string_view raw =
            R"x('R"' {:d: [^(%s"\]* :} '(' (!(')' =d '"') .)* ')' =d '"')x";
        check( first( raw, R"x(s = R"lua(a)" b)lua"; t = 1;)x" ) == R"x(R"lua(a)" b)lua")x",
               "back reference: a raw string with its own delimiter" );
        check( first( raw, R"x(s = R"(a)";)x" ) == R"x(R"(a)")x",
               "back reference: an empty delimiter" );
        check( first( raw, R"x(s = R"x(a)y";)x" ) == "<none>", "back reference: the wrong close" );
        check( first( R"({:q: ['"] :} (!=q .)* =q)", R"(x 'a"b' y)" ) == R"('a"b')",
               "back reference: the quote that opened" );
        check( first( "{:d: 'a' =d :}", "aa" ) == "<none>",
               "back reference: a capture still open is not one" );
        check( error_of( "'a' =nope" ) ==
                   "pattern:1:5: " +
                       std::string( sq::text::describe( PatternErrorCode::NoSuchBackReference ) ),
               "back reference: to a name the pattern does not capture" );
        check( code_of( "'a' =" ) == PatternErrorCode::ExpectedName,
               "back reference: needs a name" );
    }

    // find skips ahead to a byte a match can start with, and finds the
    // same matches as trying every place would.
    {
        const std::string_view head = R"(('export' %s+)? ('module' / 'import') %s+ 'a')";
        check( first( head, "x module a" ) == "module a",
               "first bytes: an optional head, then a choice" );
        check( first( head, "x exports export import a" ) == "export import a",
               "first bytes: the optional head's byte too" );
        check( first( "[é] 'x'", "aéx" ) == "éx", "first bytes: a set past ASCII" );
        check( first( "[^a] 'b'", "aaéb" ) == "éb", "first bytes: a negated set" );
        check( first( "%S 'b'", "  éb" ) == "éb", "first bytes: a complemented class" );
        check( first( "&'a' .", "ba" ) == "a", "first bytes: a predicate says nothing" );
        check( first( "'a'?", "b" ).empty(), "first bytes: a pattern that can match nothing" );
        auto rules = sq::text::load_pattern_grammar(
            "kw", "kw <- 'module' / 'import'\nnest <- '(' nest? ')'" );
        check( rules.has_value(), "first bytes: the grammar loads" );
        if( rules.has_value() ) {
            const std::array g{ *rules };
            const auto found = pat( "kw ' a'", g ).find( "x import a" );
            check( found.has_value() && found->has_value() && ( *found )->begin == 2,
                   "first bytes: through a grammar's rule" );
            const auto nested = pat( "nest", g ).find( "x(())" );
            check( nested.has_value() && nested->has_value() && ( *nested )->begin == 1 &&
                       ( *nested )->end == 5,
                   "first bytes: a rule that calls itself" );
        }
    }

    // A repeated set ([set]* or [set]+) is one instruction that reads the
    // whole run, as LPeg's span: a comment's body is not a step per character.
    {
        check( first( "[a-c]*", "abcabcx" ) == "abcabc", "span: as far as the set goes" );
        check( first( "'x' [a-c]+", "x" ) == "<none>", "span: + needs one" );
        check( first( "'x' [a-c]+ 'y'", "xaby" ) == "xaby", "span: + then more" );
        check( first( "[^x]* 'x'", "éàx" ) == "éàx", "span: characters past ASCII" );
        check( first( "%s* 'a'", " \t a" ) == " \t a", "span: a class" );
        check( first( "[^%nl]*", "ab\ncd" ) == "ab", "span: stops at the first that is not in it" );
        // A choice's alternatives are passed by on their first byte, and
        // still matched as before when they may start there.
        check( first( "'ab' / 'ac' / 'x'", "zac" ) == "ac", "test: the second alternative" );
        check( first( "'ab' / 'ac' / 'x'", "zx" ) == "x", "test: the last alternative" );
        check( first( "'a'? 'q' / 'b'", "q" ) == "q",
               "test: an alternative that may take nothing" );
        check( first( "!'b' . / 'b'", "b" ) == "b", "test: a predicate first" );
        check( first( "[é] / 'x'", "é" ) == "é", "test: a set past ASCII" );
        check( first( "('a' / 'b') 'c'", "ac" ) == "ac" && first( "('a' / 'b') 'c'", "bc" ) == "bc",
               "test: either alternative, then more" );
        check( first( "'a' / 'b'", "" ) == "<none>", "test: at the end of the text" );
        const std::string run( 1'000'000, 'a' );
        const auto m = pat( "[a]* !." ).match( run, 0, { .steps = 100 } );
        check( m.has_value() && m->has_value() && ( *m )->end == run.size(),
               "span: a million characters in a few steps" );
    }

    // A search allocates once, not at every place it tries: its stacks are
    // kept between places (a refactor over a whole tree tried every byte).
    {
        std::string text;
        for( int i = 0; i < 20'000; ++i ) {
            text += "xe mi ";
        }
        text += "import a;";
        const Pattern head = pat( R"(('export' %s+)? ('module' / 'import') %s+ 'a')" );
        const std::size_t before = allocations;
        const auto m = head.find( text );
        const std::size_t made = allocations - before;
        check( m.has_value() && m->has_value() && ( *m )->begin == text.size() - 9,
               "a long search: the match at the end" );
        check( made <= 8, std::format( "a long search: {} allocations, at most 8", made ) );
    }

    // sqedit's design's patterns all parse.
    for( const std::string_view source :
         { R"("libc++: " {.*})", R"("set -euo")", R"("id = gethostid ();")",
           R"x("    if (setgid(getgid()) != 0)")x", R"("class " %w+)", R"("text")", R"('text')",
           ".", "[a-z_]", R"([^"])", "%nl", "%s", "%d", "%w", R"({~ "a" -> 'new' ~})",
           "name <- 'x' name?", R"(&"a")", R"(!"a")" } ) {
        check( Pattern::compile( source ).has_value(), std::format( "{} parses", source ) );
    }

    if( failures == 0 ) {
        std::puts( "pattern_test: ok" );
    }
    return failures == 0 ? 0 : 1;
}
