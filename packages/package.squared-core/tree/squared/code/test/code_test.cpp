// MappedText: a file's lines found by its own thread, across marks, CRLF and
// a last line without '\n' too, an empty file one empty line. CodeView: the
// gutter as wide as the line count needs, only the lines in view drawn, a
// drag scrolls, let go moving it flings on and stops at the end, a tap makes
// its line current, the keys move it and the view follows.

#include <stdio.h>

import sq.code;
import sq.dev;
import sq.files;
import sq.font;
import sq.graphics;
import sq.gui;
import sq.app;
import sq.data;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "code_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );              \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq;

/// `text` as a file, held in memory: what a mapping gives.
[[nodiscard]] files::MappedFile held( const std::string &text )
{
    return { std::as_bytes( std::span( text.data(), text.size() ) ), true, nullptr, nullptr };
}

void mapped()
{
    {
        code::MappedText none;
        CHECK( none.line_count() == 1 && none.line( 0 ).empty() && none.indexed() );
    }
    {
        const std::string text;
        code::MappedText empty( held( text ) );
        empty.wait();
        CHECK( empty.line_count() == 1 && empty.line( 0 ).empty() );
    }
    {
        const std::string text = "one\r\ntwo\nthree";
        code::MappedText small( held( text ) );
        small.wait();
        CHECK( small.line_count() == 3 && small.line( 0 ) == "one" && small.line( 1 ) == "two" );
        CHECK( small.line( 2 ) == "three" && small.line( 3 ).empty() && small.longest() == 5 );
    }
    {
        const std::string text = "a\n";
        code::MappedText ends( held( text ) );
        ends.wait();
        CHECK( ends.line_count() == 2 && ends.line( 0 ) == "a" && ends.line( 1 ).empty() );
    }
    // Many lines: each found from its mark, forwards and back, and the
    // version moved on as they were found.
    std::string text;
    for( int i = 0; i < 10'000; ++i ) {
        text += "line " + std::to_string( i ) + '\n';
    }
    code::MappedText many( held( text ) );
    many.wait();
    CHECK( many.indexed() && many.line_count() == 10'001 && many.version() > 1 );
    CHECK( many.line( 9'999 ) == "line 9999" && many.line( 64 ) == "line 64" );
    CHECK( many.line( 65 ) == "line 65" && many.line( 63 ) == "line 63" );
    CHECK( many.line( 5'000 ) == "line 5000" && many.line( 10'000 ).empty() );
    CHECK( many.longest() == 9 );

    // Lines its writer knows: indexed at once, the same lines.
    code::MappedText::KnownLines known;
    for( std::size_t mark = 0; mark * code::MappedText::lines_per_mark < 10'001; ++mark ) {
        known.marks.push_back( text.find( "line " + std::to_string( mark * 64 ) + '\n' ) );
    }
    known.lines = 10'001;
    known.longest = 9;
    code::MappedText told( held( text ), known );
    CHECK( told.indexed() && told.line_count() == 10'001 && told.longest() == 9 );
    CHECK( told.line( 9'999 ) == "line 9999" && told.line( 64 ) == "line 64" );
    CHECK( told.line( 10'000 ).empty() && told.line( 5'000 ) == "line 5000" );
    // Marks that cannot be the file's: its lines found as any file's are.
    known.marks.pop_back();
    code::MappedText found( held( text ), known );
    found.wait();
    CHECK( found.line_count() == 10'001 && found.line( 9'999 ) == "line 9999" );
}

/// This process's anonymous memory (heap, stacks), from /proc; 0 where
/// there is none to read. Nor under the address sanitizer: its shadow of
/// every allocation is anonymous too (640 kB for the index's room alone), so
/// the number is not the file's. The release and debug runs measure it.
[[nodiscard]] std::size_t anonymous_bytes()
{
#if __has_feature( address_sanitizer )
    return 0;
#else
    std::ifstream status( "/proc/self/status" );
    std::string line;
    while( std::getline( status, line ) ) {
        if( line.starts_with( "RssAnon:" ) ) {
            return std::size_t{ std::stoul( line.substr( 8 ) ) } * 1024; // in kB
        }
    }
    return 0;
#endif
}

void ram()
{
    // The RAM check: a million-line file costs its lines' index, at most a
    // byte a line (it is an eighth: 8 bytes a mark, a mark per 64 lines),
    // read and edited. The file's bytes are held before counting, as a
    // mapping's are the page cache's, not the heap's.
    constexpr std::size_t lines = 1'000'000;
    std::string text;
    text.reserve( lines * 41 );
    for( std::size_t i = 0; i < lines; ++i ) {
        text += "a line of forty bytes, give or take ";
        text += std::to_string( i % 1000 );
        text += '\n';
    }
    const std::size_t before = anonymous_bytes();
    if( before == 0 ) {
        return; // nothing to measure with here
    }
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    CHECK( file->line_count() == lines + 1 );
    const std::size_t indexed = anonymous_bytes();
    CHECK( indexed < before + lines );
    // Edited: a few edits are segments, not copies of lines.
    code::EditText edit( std::move( file ) );
    static_cast<void>( edit.insert( { lines / 2, 0 }, "x\ny" ) );
    edit.erase( { 10, 0 }, { 20, 0 } );
    static_cast<void>( edit.line( lines - 5 ) );
    CHECK( anonymous_bytes() < before + lines );
}

void edited()
{
    // Edits laid over the file: lines put in and taken out, across lines too,
    // the file's own lines found as they were; undone and redone.
    std::string text;
    for( int i = 0; i < 200; ++i ) {
        text += "l" + std::to_string( i ) + "\r\n";
    }
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    CHECK( edit.ready() && edit.line_count() == 201 && !edit.modified() );
    CHECK( ( edit.insert( { 1, 1 }, "X\nY" ) == gui::TextPosition{ 2, 1 } ) );
    CHECK( edit.line( 1 ) == "lX" && edit.line( 2 ) == "Y1" && edit.line( 3 ) == "l2" );
    CHECK( edit.line_count() == 202 && edit.line( 201 ).empty() && edit.modified() );
    CHECK( edit.range( { 0, 1 }, { 2, 1 } ) == "0\nlX\nY" );
    edit.erase( { 100, 0 }, { 150, 2 } ); // l99 .. into l149 (a line down, after Y1)
    CHECK( edit.line( 100 ) == "49" && edit.line( 101 ) == "l150" && edit.line_count() == 152 );
    CHECK( edit.undo() && edit.line( 100 ) == "l99" && edit.line_count() == 202 );
    CHECK( edit.undo() && edit.line( 1 ) == "l1" && edit.line_count() == 201 && !edit.modified() );
    CHECK( edit.redo() && edit.line( 2 ) == "Y1" && edit.modified() );
    // Typing line after line keeps one typed segment, not one a line.
    gui::TextPosition at{ 0, 0 };
    for( int i = 0; i < 50; ++i ) {
        at = edit.insert( at, "a\n" );
    }
    CHECK( edit.line( 49 ) == "a" && edit.line( 50 ) == "l0" );

    // Each edit told, as a language server is: the range as it was, what came.
    struct Told
    {
            int edits = 0;
            gui::TextPosition from;
            gui::TextPosition to;
            std::string text;
    } told;
    edit.set_on_edit(
        [&told]( gui::TextPosition from, gui::TextPosition to, std::string_view text ) {
            auto &t = told;
            ++t.edits;
            t.from = from;
            t.to = to;
            t.text = text;
        } );
    static_cast<void>( edit.insert( { 0, 0 }, "Q" ) );
    CHECK( told.edits == 1 && told.text == "Q" && told.from == told.to );
    CHECK( edit.undo() && told.edits == 2 && told.text.empty() &&
           ( told.to == gui::TextPosition{ 0, 1 } ) );
    edit.set_on_edit( nullptr );

    // Saved beside, then renamed over: CRLF kept, then it is not modified.
    const std::string path = "code_test_saved.txt";
    std::string why;
    CHECK( edit.save( path, why ) && !edit.modified() );
    std::ifstream in( path, std::ios::binary );
    const std::string written( ( std::istreambuf_iterator<char>( in ) ),
                               std::istreambuf_iterator<char>() );
    CHECK( written.starts_with( "a\r\na\r\n" ) &&
           written.find( "lX\r\nY1\r\n" ) != std::string::npos );

    // An executable file stays executable; a link stays a link, its target written.
    namespace fs = std::filesystem;
    std::error_code error;
    fs::permissions( path, fs::perms::owner_all | fs::perms::group_read, error );
    CHECK( !error );
    static_cast<void>( edit.insert( { 0, 0 }, "P" ) );
    CHECK( edit.save( path, why ) );
    CHECK( fs::status( path ).permissions() == ( fs::perms::owner_all | fs::perms::group_read ) );
    const std::string link = "code_test_saved_link.txt";
    fs::remove( link, error );
    fs::create_symlink( path, link, error );
    CHECK( !error );
    static_cast<void>( edit.insert( { 0, 0 }, "L" ) );
    CHECK( edit.save( link, why ) && !edit.modified() );
    CHECK( fs::is_symlink( link ) );
    std::ifstream through( path, std::ios::binary );
    CHECK( through.get() == 'L' );
    CHECK( !fs::exists( path + ".sqsave" ) );
    // Saved, it reads from what it wrote (indexed at once), and undo keeps its steps.
    CHECK( edit.file().indexed() && edit.file().size() == fs::file_size( path ) );
    CHECK( edit.line( 0 ).starts_with( "LP" ) && edit.line_count() == edit.file().line_count() );
    CHECK( edit.undo() && edit.line( 0 ).starts_with( "P" ) && edit.modified() );
    CHECK( edit.redo() && edit.line( 0 ).starts_with( "LP" ) && !edit.modified() );
    // A file with a second hard link is written in place: both names have it.
    const std::string hard = "code_test_saved_hard.txt";
    fs::remove( hard, error );
    fs::create_hard_link( path, hard, error );
    CHECK( !error );
    static_cast<void>( edit.insert( { 0, 0 }, "H" ) );
    const std::string before = edit.range( { 0, 0 }, { edit.line_count(), 0 } );
    CHECK( edit.save( path, why ) && !edit.modified() );
    CHECK( fs::equivalent( path, hard ) && fs::hard_link_count( path ) == 2 );
    std::ifstream hard_in( hard, std::ios::binary );
    CHECK( hard_in.get() == 'H' );
    CHECK( !fs::exists( path + ".sqsave" ) );
    CHECK( edit.range( { 0, 0 }, { edit.line_count(), 0 } ) == before );
    CHECK( edit.file().size() == fs::file_size( hard ) );
    fs::remove( hard );
    // A folder that is not there: false, and why.
    CHECK( !edit.save( "code_test_no_such_folder/x.txt", why ) && !why.empty() );
    fs::remove( link, error );
    fs::remove( path );
}

/// A file cut short on the disk while open: its lines past the cut read as
/// zeros, not a crash, and the edits are not saved over it.
/** clang's, lld's and gcc's lines read as problems; the rest are not. */
void build_output()
{
    using code::build_problem;
    const auto at = build_problem( "src/main.cpp:12:5: error: use of undeclared identifier 'x'" );
    CHECK( at.has_value() );
    CHECK( at->path == "src/main.cpp" && at->line == 12 && at->column == 5 );
    CHECK( at->severity == 1 && at->message == "use of undeclared identifier 'x'" );
    // Coloured as clang colours a terminal's output.
    const auto coloured = build_problem(
        "\x1b[1msrc/a.cpp:3:1: \x1b[0m\x1b[0;1;35mwarning: \x1b[0m\x1b[1munused\x1b[0m" );
    CHECK( coloured.has_value() && coloured->path == "src/a.cpp" && coloured->line == 3 );
    CHECK( coloured->severity == 2 && coloured->message == "unused" );
    const auto fatal = build_problem( "inc/b.h:7: fatal error: 'c.h' file not found" );
    CHECK( fatal.has_value() && fatal->line == 7 && fatal->column == 0 && fatal->severity == 1 );
    CHECK( fatal->message == "'c.h' file not found" );
    const auto note = build_problem( "src/main.cpp:2:6: note: declared here" );
    CHECK( note.has_value() && note->severity == 3 );
    // A path with a ':' or a space of its own.
    const auto odd = build_problem( "my files/a:b.cpp:4:2: error: x" );
    CHECK( odd.has_value() && odd->path == "my files/a:b.cpp" && odd->line == 4 &&
           odd->column == 2 );
    // A tool's own: no file.
    const auto linker = build_problem( "ld.lld: error: undefined symbol: main" );
    CHECK( linker.has_value() && linker->path.empty() && linker->line == 0 );
    CHECK( linker->message == "undefined symbol: main" );
    // Not problems: an include chain, the code shown, words, a bare kind.
    CHECK( !build_problem( "In file included from src/main.cpp:1:" ) );
    CHECK( !build_problem( "   12 |     log(\"a.cpp:1:1: error: no\");" ) );
    CHECK( !build_problem( "the build said: error: none" ) );
    CHECK( !build_problem( "error: no input files" ) );
    CHECK( !build_problem( "" ) );
    const std::vector<code::BuildProblem> all = code::build_problems(
        "[1/2] Building\r\na.cpp:1:2: error: one\r\n    1 | x\nb.cpp:3:4: warning: two\n" );
    CHECK( all.size() == 2 && all[0].path == "a.cpp" && all[0].message == "one" );
    CHECK( all[1].path == "b.cpp" && all[1].line == 3 && all[1].column == 4 );
}

void cut_short()
{
    namespace fs = std::filesystem;
    const fs::path path = fs::absolute( "code_test_cut.txt" );
    {
        std::ofstream out( path, std::ios::binary );
        for( int i = 0; i < 2000; ++i ) {
            out << "a line of the file, number " << i << '\n';
        }
    }
    const std::string folder = path.parent_path().string();
    files::PosixFileSystem disk(
        { .internal_root = folder, .local_root = folder, .external_root = folder } );
    files::MapResult mapped = disk.map( files::FileType::Absolute, path.string() );
    CHECK( mapped.has_value() && mapped->in_place() );
    code::EditText edit( std::make_unique<code::MappedText>( std::move( *mapped ) ) );
    edit.file().wait();
    CHECK( edit.line_count() == 2001 && !edit.file().cut_short() );
    static_cast<void>( edit.insert( { 0, 0 }, "edited " ) );

    fs::resize_file( path, 100 );
    const std::string_view last = edit.line( 1999 );
    CHECK( last.find_first_not_of( '\0' ) == std::string_view::npos );
    CHECK( edit.file().cut_short() );
    std::string why;
    CHECK( !edit.save( path.string(), why ) && why.find( "cut short" ) != std::string::npos );
    CHECK( fs::file_size( path ) == 100 && !fs::exists( path.string() + ".sqsave" ) );
    fs::remove( path );
}

void replaced_all()
{
    // Several edits made as one undo step, each placed as the text was
    // before any; edits that overlap are refused, the text left as it was.
    const std::string text = "int a = a;\nreturn a;\n";
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    const std::vector<code::TextEdit> edits{
        { .from = { 1, 7 }, .to = { 1, 8 }, .text = "count" },
        { .from = { 0, 4 }, .to = { 0, 5 }, .text = "count" },
        { .from = { 0, 8 }, .to = { 0, 9 }, .text = "1" },
    };
    const std::optional<gui::TextPosition> end = edit.replace_all( edits );
    CHECK( end && edit.line( 0 ) == "int count = 1;" && edit.line( 1 ) == "return count;" );
    CHECK( edit.undo() && edit.line( 0 ) == "int a = a;" && edit.line( 1 ) == "return a;" &&
           !edit.can_undo() );
    // Lines put in and taken out, across lines.
    const std::vector<code::TextEdit> lines{
        { .from = { 0, 10 }, .to = { 1, 0 }, .text = "\n\n" },
        { .from = { 1, 9 }, .to = { 1, 9 }, .text = " // a" },
    };
    CHECK( edit.replace_all( lines ) && edit.line( 1 ).empty() &&
           edit.line( 2 ) == "return a; // a" );
    CHECK( edit.undo() && edit.line( 1 ) == "return a;" );
    const std::vector<code::TextEdit> overlapping{
        { .from = { 0, 0 }, .to = { 0, 5 }, .text = "x" },
        { .from = { 0, 4 }, .to = { 0, 6 }, .text = "y" },
    };
    CHECK( !edit.replace_all( overlapping ) && edit.line( 0 ) == "int a = a;" && !edit.can_undo() );
}

void typing_steps()
{
    // Typing on is one undo step a word at a time; Backspace on, one step;
    // a save ends the step it was in; past the most kept, the oldest go.
    const std::string text = "x\n"; // held: it outlives the mapping
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    gui::TextPosition at{ 0, 1 };
    for( const char *typed : { "a", "b", "c", " ", "d", "e" } ) {
        at = edit.insert( at, typed );
    }
    CHECK( edit.line( 0 ) == "xabc de" );
    CHECK( edit.undo() && edit.line( 0 ) == "xabc" );
    CHECK( edit.undo() && edit.line( 0 ) == "x" && !edit.modified() && !edit.can_undo() );
    CHECK( edit.redo() && edit.redo() && edit.line( 0 ) == "xabc de" );
    // Backspace three times: one step, the caret where it began.
    edit.erase( { 0, 6 }, { 0, 7 } );
    edit.erase( { 0, 5 }, { 0, 6 } );
    edit.erase( { 0, 4 }, { 0, 5 } );
    CHECK( edit.line( 0 ) == "xabc" );
    CHECK( ( edit.undo() == gui::TextPosition{ 0, 7 } ) && edit.line( 0 ) == "xabc de" );
    CHECK( edit.redo() && edit.line( 0 ) == "xabc" );
    // Saved: what is typed after it is a step of its own.
    const std::string path = "code_test_steps.txt";
    std::string why;
    CHECK( edit.save( path, why ) && !edit.modified() );
    std::filesystem::remove( path );
    static_cast<void>( edit.insert( { 0, 4 }, "!" ) );
    CHECK( edit.modified() && edit.undo() && edit.line( 0 ) == "xabc" && !edit.modified() );
    // Many lines typed, each a step: the oldest let go of, still modified
    // with every kept step undone.
    gui::TextPosition end{ 0, 4 };
    for( int i = 0; i < 5000; ++i ) {
        end = edit.insert( end, "\n" );
    }
    CHECK( edit.line_count() == 5002 );
    while( edit.can_undo() ) {
        static_cast<void>( edit.undo() );
    }
    CHECK( edit.line_count() > 2 && edit.modified() );
}

void mirrored()
{
    // Lines another editor sends: those as they were are left alone, so a
    // whole buffer sent again changes nothing, and only what changed is told.
    const std::string text = "one\ntwo\nthree\n"; // held: it outlives the mapping
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    CHECK( edit.ready() && edit.line_count() == 4 );
    struct Told
    {
            int edits = 0;
            gui::TextPosition from;
            gui::TextPosition to;
            std::string text;
    } told;
    edit.set_on_edit(
        [&told]( gui::TextPosition from, gui::TextPosition to, std::string_view text ) {
            auto &t = told;
            ++t.edits;
            t.from = from;
            t.to = to;
            t.text = text;
        } );
    edit.replace_lines( 0, 4, { "one", "two", "three", "" } );
    CHECK( told.edits == 0 && !edit.modified() && edit.line_count() == 4 );
    // One line changed in the middle of all of them: told as that line.
    edit.replace_lines( 0, 4, { "one", "TWO", "three", "" } );
    CHECK( told.edits == 1 && edit.modified() && edit.line( 1 ) == "TWO" );
    CHECK( ( told.from == gui::TextPosition{ 1, 0 } ) && ( told.to == gui::TextPosition{ 1, 3 } ) &&
           told.text == "TWO" );
    // A line put in among the same: told as a line put in.
    edit.replace_lines( 0, 4, { "one", "TWO", "new", "three", "" } );
    CHECK( told.edits == 2 && edit.line_count() == 5 && edit.line( 2 ) == "new" &&
           edit.line( 3 ) == "three" );
    CHECK( ( told.from == gui::TextPosition{ 2, 0 } ) && told.from == told.to &&
           told.text == "new\n" );
    // A line taken out from among the same.
    edit.replace_lines( 0, 5, { "one", "TWO", "three", "" } );
    CHECK( told.edits == 3 && edit.line_count() == 4 && edit.line( 2 ) == "three" );
    CHECK( ( told.from == gui::TextPosition{ 2, 0 } ) && ( told.to == gui::TextPosition{ 3, 0 } ) &&
           told.text.empty() );
    // Back as it was saved: an edit like any other, still modified.
    edit.replace_lines( 1, 1, { "two" } );
    CHECK( told.edits == 4 && edit.line( 1 ) == "two" && edit.modified() );
    edit.set_on_edit( nullptr );
}

/// The kinds `line` lexes into, one letter a byte: k keyword, t type, s
/// string, n number, c comment, p preprocessor, f function, '.' text.
[[nodiscard]] std::string kinds( code::Language language, std::string_view line,
                                 code::LexState &state )
{
    std::vector<code::TokenSpan> spans;
    code::lex_line( language, line, state, spans );
    std::string out( line.size(), '.' );
    for( const code::TokenSpan &span : spans ) {
        const char letter = "ktsncpf"[static_cast<int>( span.kind ) - 1];
        for( std::uint32_t i = span.begin; i < span.end; ++i ) {
            out[i] = letter;
        }
    }
    return out;
}

[[nodiscard]] bool same( const std::string &got, std::string_view wanted )
{
    if( got != wanted ) {
        std::fprintf( stderr, "lexed \"%s\", wanted \"%.*s\"\n", got.c_str(),
                      static_cast<int>( wanted.size() ), wanted.data() );
    }
    return got == wanted;
}

void lexed()
{
    using code::Language;
    code::LexState open{};
    CHECK( same( kinds( Language::cpp, "int f(x) { return \"a\\\"b\" + 12; } // done", open ),
                 "ttt.f......kkkkkk.ssssss...nn....ccccccc" ) );
    CHECK( !open.carried() );
    CHECK( same( kinds( Language::cpp, "#include <a> // x", open ), "pppppppppppppcccc" ) );
    // A block comment carried from line to line.
    CHECK( same( kinds( Language::cpp, "a /* b", open ), "..cccc" ) && open.carried() );
    CHECK( same( kinds( Language::cpp, "still", open ), "ccccc" ) && open.carried() );
    CHECK( same( kinds( Language::cpp, "x */ y", open ), "cccc.." ) && !open.carried() );
    CHECK( same( kinds( Language::lua, "local x = nil -- why", open ), "kkkkk.....kkk.cccccc" ) );
    CHECK( same( kinds( Language::lua, "--[[ a", open ), "cccccc" ) && open.carried() );
    CHECK( same( kinds( Language::lua, "]] end", open ), "cc.kkk" ) && !open.carried() );
    CHECK( same( kinds( Language::json, R"({"a": true, "b": 1.5})", open ),
                 ".sss..kkkk..sss..nnn." ) );
    // A shell's # is a comment at a word's start only.
    CHECK( same( kinds( Language::shell, "echo $# ${#a} # c", open ), "..............ccc" ) );
    CHECK( same( kinds( Language::shell, "#!/bin/sh", open ), "ccccccccc" ) );
    CHECK( same( kinds( Language::plain, "int x", open ), "....." ) );
    CHECK( code::language_for( "a/b/main.cppm" ) == Language::cpp );
    CHECK( code::language_for( "build.lua" ) == Language::lua );
    CHECK( code::language_for( "x.json" ) == Language::json );
    CHECK( code::language_for( "notes.txt" ) == Language::plain );
    // Comments and strings that run on: C++ raw strings, Lua's long brackets
    // at any level, Python's triple quotes, a shell's quotes.
    CHECK( same( kinds( Language::cpp, "auto s = R\"x(a)\" b", open ), "kkkk.....sssssssss" ) &&
           open.carried() );
    CHECK( same( kinds( Language::cpp, "c)y\" )\"", open ), "sssssss" ) && open.carried() );
    CHECK( same( kinds( Language::cpp, ")x\"; int", open ), "sss..ttt" ) && !open.carried() );
    CHECK( same( kinds( Language::cpp, "f(R\"(one)\");", open ), "f.ssssssss.." ) &&
           !open.carried() );
    CHECK( same( kinds( Language::lua, "x = [==[ a", open ), "....ssssss" ) && open.carried() );
    CHECK( same( kinds( Language::lua, "]] still ]=]", open ), "ssssssssssss" ) && open.carried() );
    CHECK( same( kinds( Language::lua, "]==] end", open ), "ssss.kkk" ) && !open.carried() );
    CHECK( same( kinds( Language::lua, "--[=[ a ]] b", open ), "cccccccccccc" ) && open.carried() );
    CHECK( same( kinds( Language::lua, "]=] nil", open ), "ccc.kkk" ) && !open.carried() );
    CHECK( same( kinds( Language::python, "s = \"\"\"doc", open ), "....ssssss" ) &&
           open.carried() );
    CHECK( same( kinds( Language::python, "a \" b", open ), "sssss" ) && open.carried() );
    CHECK( same( kinds( Language::python, "end\"\"\" if", open ), "ssssss.kk" ) &&
           !open.carried() );
    CHECK( same( kinds( Language::shell, "echo \"one", open ), ".....ssss" ) && open.carried() );
    CHECK( same( kinds( Language::shell, "two\\\" three\" fi", open ), "ssssssssssss.kk" ) &&
           !open.carried() );
    CHECK( same( kinds( Language::shell, "x='a'", open ), "..sss" ) && !open.carried() );
}

void language_server()
{
    using data::JsonValue;
    // Frames: as many whole ones as have come, the rest kept for later.
    const JsonValue hello( JsonValue::Object{ { "id", JsonValue( std::int64_t{ 7 } ) } } );
    std::string bytes = code::LspClient::frame( hello ) + code::LspClient::frame( hello );
    bytes += "Content-Length: 40\r\n\r\n{\"part";
    const std::vector<JsonValue> got = code::LspClient::unframe( bytes );
    CHECK( got.size() == 2 && bytes == "Content-Length: 40\r\n\r\n{\"part" );
    CHECK( code::LspClient::uri_of( "/a b/c#.cpp" ) == "file:///a%20b/c%23.cpp" );
    CHECK( code::LspClient::path_of( "file:///a%20b/c%23.cpp" ) == "/a b/c#.cpp" );

    // Answers handled: diagnostics kept by file, completions, a definition.
    code::LspClient client;
    const auto parse = []( std::string_view json ) { return *data::parse_json( json ); };
    client.handle(
        parse( R"({"method": "textDocument/publishDiagnostics", "params": {"uri": "file:///w/a.cpp",
        "diagnostics": [{"range": {"start": {"line": 2, "character": 4}, "end": {"line": 2, "character": 9}},
                         "severity": 1, "message": "unknown type"}]}})" ) );
    CHECK( client.diagnostics( "/w/a.cpp" ).size() == 1 && client.diagnostics_version() == 1 );
    CHECK( client.diagnostics( "/w/a.cpp" )[0].message == "unknown type" );
    CHECK( ( client.diagnostics( "/w/a.cpp" )[0].from == gui::TextPosition{ 2, 4 } ) );
    CHECK( client.diagnostics( "/w/b.cpp" ).empty() );
    client.handle( parse( R"({"method": "textDocument/publishDiagnostics",
        "params": {"uri": "file:///w/c.cpp", "diagnostics": []}})" ) );
    CHECK( ( client.diagnosed() == std::vector<std::string_view>{ "/w/a.cpp" } ) ); // c.cpp: clear
    // A problem's fixes sent with it (clangd's codeActionsInline), as clangd 18
    // sends them for a missing ';': its title and edit kept, and "(fix
    // available)" off the message, which the fix now says.
    client.handle( parse(
        R"js({"jsonrpc": "2.0", "method": "textDocument/publishDiagnostics", "params": {"diagnostics": [
        {"code": "expected_semi_declaration", "codeActions": [{"edit": {"changes": {"file:///tmp/probe/main.cpp":
        [{"newText": ";", "range": {"end": {"character": 13, "line": 1}, "start": {"character": 13, "line": 1}}}]}},
        "isPreferred": true, "kind": "quickfix", "title": "insert ';'"}],
        "message": "Expected ';' at end of declaration (fix available)",
        "range": {"end": {"character": 10, "line": 2}, "start": {"character": 4, "line": 2}},
        "severity": 1, "source": "clang"}], "uri": "file:///tmp/probe/main.cpp", "version": 1}})js" ) );
    {
        const auto found = client.diagnostics( "/tmp/probe/main.cpp" );
        CHECK( found.size() == 1 && found[0].message == "Expected ';' at end of declaration" );
        CHECK( found[0].fixes.size() == 1 && found[0].fixes[0].title == "insert ';'" &&
               found[0].fixes[0].preferred );
        CHECK( found[0].fixes[0].edits.size() == 1 &&
               found[0].fixes[0].edits[0].path == "/tmp/probe/main.cpp" &&
               found[0].fixes[0].edits[0].edit.text == ";" &&
               ( found[0].fixes[0].edits[0].edit.from == gui::TextPosition{ 1, 13 } ) &&
               ( found[0].fixes[0].edits[0].edit.to == gui::TextPosition{ 1, 13 } ) );
    }
    CHECK( client.diagnostics( "/w/a.cpp" )[0].fixes.empty() ); // none sent: none kept
    // Asked for (a server that keeps them for textDocument/codeAction): the
    // answer's actions with edits kept, a bare Command left out.
    const std::int64_t fixing = client.fixes_for( "/tmp/probe/main.cpp", { 2, 4 }, { 2, 10 } );
    client.handle(
        parse( std::string( R"({"id": )" ) + std::to_string( fixing ) +
               R"(, "jsonrpc": "2.0", "result": [{"diagnostics": [], "edit": {"documentChanges": [
        {"textDocument": {"uri": "file:///tmp/probe/main.cpp", "version": 1}, "edits": [{"newText": ";",
        "range": {"end": {"character": 13, "line": 1}, "start": {"character": 13, "line": 1}}}]}]},
        "kind": "quickfix", "title": "insert ';'"},
        {"title": "run it", "command": "clangd.applyTweak"}]})" ) );
    CHECK( client.fixed_id() == fixing && client.fixes().size() == 1 &&
           client.fixes()[0].title == "insert ';'" && !client.fixes()[0].preferred &&
           client.fixes()[0].edits.size() == 1 && client.fixes()[0].edits[0].edit.text == ";" );
    const std::int64_t asked = client.complete( "/w/a.cpp", { 2, 4 } );
    client.handle( parse( std::string( R"({"id": )" ) + std::to_string( asked ) +
                          R"(, "result": {"isIncomplete": false, "items": [
        {"label": " vector", "insertText": "vector", "detail": "class"},
        {"label": "vec2", "textEdit": {"newText": "vec2", "range": {}}}]}})" ) );
    CHECK( client.completed_id() == asked && client.completions().size() == 2 );
    CHECK( client.completions()[0].label == "vector" && client.completions()[1].insert == "vec2" );
    CHECK( !client.completions()[0].snippet );
    // A snippet (insertTextFormat 2), as clangd sends its loop forms.
    const std::int64_t formed = client.complete( "/w/a.cpp", { 1, 6 } );
    client.handle( parse( std::string( R"({"id": )" ) + std::to_string( formed ) +
                          R"(, "result": {"isIncomplete": false, "items": [
        {"label": " for (init-statement; condition; inc-expression) {statements}",
         "filterText": "for", "insertTextFormat": 2, "textEdit": {"newText":
         "for (${1:init-statement}; ${2:condition}; ${3:inc-expression}) {\n$0\n}", "range": {}}},
        {"label": "forward", "insertTextFormat": 1}]}})" ) );
    CHECK( client.completions().size() == 2 && client.completions()[0].snippet &&
           client.completions()[0].matched() == "for" && !client.completions()[1].snippet );
    // In the server's rank (sortText), with filterText kept only when it is
    // not the label.
    const std::int64_t ranked = client.complete( "/w/a.cpp", { 0, 3 } );
    client.handle( parse( std::string( R"({"id": )" ) + std::to_string( ranked ) +
                          R"(, "result": [
        {"label": "VecSize", "sortText": "b", "filterText": "VecSize"},
        {"label": " vector", "sortText": "a", "filterText": "vector"},
        {"label": "~Vec", "sortText": "a", "filterText": "Vec"}]})" ) );
    CHECK( client.completed_id() == ranked );
    CHECK( client.completions().size() == 3 && client.completions()[0].label == "vector" &&
           client.completions()[1].label == "~Vec" && client.completions()[2].label == "VecSize" );
    CHECK( client.completions()[0].filter.empty() && client.completions()[1].matched() == "Vec" );
    // Where completion stands: the name before the caret, and a member reached.
    static_assert( code::completion_context( "    app.st" ).word == "st" &&
                   code::completion_context( "    app.st" ).after_member &&
                   code::completion_context( "    app.st" ).wanted() );
    static_assert( code::completion_context( "    app." ).word.empty() &&
                   code::completion_context( "    app." ).wanted() &&
                   code::completion_context( "    app." ).asks() );
    static_assert( code::completion_context( "p->" ).after_member &&
                   code::completion_context( "std::" ).after_member &&
                   code::completion_context( "std::vec" ).word == "vec" );
    static_assert( !code::completion_context( "a" ).wanted() &&
                   code::completion_context( "a" ).asks() );
    static_assert( !code::completion_context( "x = " ).asks() &&
                   !code::completion_context( "" ).asks() &&
                   !code::completion_context( "1" ).after_member );
    static_assert( code::completion_context( "x - y" ).word == "y" &&
                   !code::completion_context( "x - y" ).after_member );
    static_assert( code::completion_matches( "vec", "vector" ) &&
                   code::completion_matches( "VTR", "vector" ) &&
                   code::completion_matches( "", "vector" ) &&
                   !code::completion_matches( "ec", "vector" ) &&
                   !code::completion_matches( "vex", "vector" ) );
    const std::int64_t defined = client.define( "/w/a.cpp", { 2, 4 } );
    client.handle( parse(
        std::string( R"({"id": )" ) + std::to_string( defined ) +
        R"(, "result": [{"uri": "file:///w/b.hpp", "range": {"start": {"line": 9, "character": 1}}}]})" ) );
    CHECK( client.defined_id() == defined && client.definition() &&
           client.definition()->path == "/w/b.hpp" && client.definition()->at.line == 9 );
    // A format's edits are its file's; a rename's name theirs; a hover's
    // contents as text; references where they are; an error kept as why.
    const std::int64_t formatted = client.format( "/w/a.cpp", 4, false );
    client.handle( parse(
        std::string( R"({"id": )" ) + std::to_string( formatted ) +
        R"(, "result": [{"range": {"start": {"line": 1, "character": 0}, "end": {"line": 1, "character": 2}},
        "newText": "    "}]})" ) );
    CHECK( client.edited_id() == formatted && client.edits().size() == 1 &&
           client.edits()[0].path == "/w/a.cpp" && client.edits()[0].edit.text == "    " &&
           ( client.edits()[0].edit.to == gui::TextPosition{ 1, 2 } ) && client.refused().empty() );
    const std::int64_t renamed = client.rename( "/w/a.cpp", { 2, 4 }, "count" );
    client.handle( parse(
        std::string( R"({"id": )" ) + std::to_string( renamed ) +
        R"(, "result": {"documentChanges": [{"textDocument": {"uri": "file:///w/b.hpp", "version": 1},
        "edits": [{"range": {"start": {"line": 3, "character": 4}, "end": {"line": 3, "character": 7}}, "newText": "count"},
                  {"range": {"start": {"line": 5, "character": 0}, "end": {"line": 5, "character": 3}}, "newText": "count"}]}]}})" ) );
    CHECK( client.edited_id() == renamed && client.edits().size() == 2 &&
           client.edits()[1].path == "/w/b.hpp" && client.edits()[1].edit.from.line == 5 );
    const std::int64_t refused = client.rename( "/w/a.cpp", { 0, 0 }, "x" );
    client.handle( parse( std::string( R"({"id": )" ) + std::to_string( refused ) +
                          R"(, "error": {"code": -32602, "message": "nothing to rename"}})" ) );
    CHECK( client.edited_id() == refused && client.edits().empty() &&
           client.refused() == "nothing to rename" );
    const std::int64_t hovered = client.hover( "/w/a.cpp", { 2, 4 } );
    client.handle(
        parse( std::string( R"({"id": )" ) + std::to_string( hovered ) +
               R"(, "result": {"contents": {"kind": "plaintext", "value": "int count"}}})" ) );
    CHECK( client.hovered_id() == hovered && client.hover() == "int count" );
    const std::int64_t marked = client.hover( "/w/a.cpp", { 2, 4 } );
    client.handle(
        parse( std::string( R"({"id": )" ) + std::to_string( marked ) +
               R"(, "result": {"contents": ["a", {"language": "cpp", "value": "b"}]}})" ) );
    CHECK( client.hovered_id() == marked && client.hover() == "a\n\nb" );
    const std::int64_t nothing = client.hover( "/w/a.cpp", { 0, 0 } );
    client.handle(
        parse( std::string( R"({"id": )" ) + std::to_string( nothing ) + R"(, "result": null})" ) );
    CHECK( client.hovered_id() == nothing && client.hover().empty() );
    const std::int64_t used = client.references( "/w/a.cpp", { 2, 4 } );
    client.handle( parse(
        std::string( R"({"id": )" ) + std::to_string( used ) +
        R"(, "result": [{"uri": "file:///w/a.cpp", "range": {"start": {"line": 2, "character": 4}}},
        {"uri": "file:///w/c.cpp", "range": {"start": {"line": 8, "character": 1}}}]})" ) );
    CHECK( client.referenced_id() == used && client.references().size() == 2 &&
           client.references()[1].path == "/w/c.cpp" && client.references()[1].at.line == 8 );

    // An outline: nested DocumentSymbols, each followed by what is inside it,
    // at its name (selectionRange); the file is the one asked about.
    const std::int64_t outlined = client.outline( "/w/a.cpp" );
    client.handle( parse( std::string( R"({"id": )" ) + std::to_string( outlined ) +
                          R"j(, "result": [{"name": "Box", "kind": 23, "detail": "",
          "range": {"start": {"line": 0, "character": 0}},
          "selectionRange": {"start": {"line": 0, "character": 7}},
          "children": [{"name": "size", "kind": 6, "detail": "int () const",
            "range": {"start": {"line": 2, "character": 4}},
            "selectionRange": {"start": {"line": 2, "character": 8}}}]},
          {"name": "main", "kind": 12, "detail": "int ()",
           "range": {"start": {"line": 9, "character": 0}},
           "selectionRange": {"start": {"line": 9, "character": 4}}}]})j" ) );
    CHECK( client.outlined_id() == outlined && client.outline().size() == 3 );
    CHECK( client.outline()[0].name == "Box" && client.outline()[0].depth == 0 &&
           code::symbol_kind_name( client.outline()[0].kind ) == "struct" &&
           client.outline()[0].place.at.column == 7 );
    CHECK( client.outline()[1].name == "size" && client.outline()[1].depth == 1 &&
           client.outline()[1].detail == "int () const" &&
           client.outline()[1].place.path == "/w/a.cpp" && client.outline()[1].place.at.line == 2 );
    CHECK( client.outline()[2].name == "main" && client.outline()[2].depth == 0 &&
           code::symbol_kind_name( client.outline()[2].kind ) == "function" );
    // An older server's flat SymbolInformations read too.
    const std::int64_t flat = client.outline( "/w/a.cpp" );
    client.handle( parse( std::string( R"({"id": )" ) + std::to_string( flat ) +
                          R"(, "result": [{"name": "f", "kind": 12, "containerName": "ns",
          "location": {"uri": "file:///w/a.cpp", "range": {"start": {"line": 4, "character": 5}}}}]})" ) );
    CHECK( client.outline().size() == 1 && client.outline()[0].detail == "ns" &&
           client.outline()[0].place.at.line == 4 );

    // A workspace search: SymbolInformations, or WorkspaceSymbols naming only the file.
    const std::int64_t found = client.find_symbols( "siz" );
    client.handle( parse( std::string( R"({"id": )" ) + std::to_string( found ) +
                          R"(, "result": [{"name": "size", "kind": 6, "containerName": "Box",
          "location": {"uri": "file:///w/box.hpp", "range": {"start": {"line": 3, "character": 8}}}},
          {"name": "resize", "kind": 12, "location": {"uri": "file:///w/r.cpp"}}]})" ) );
    CHECK( client.found_id() == found && client.found_symbols().size() == 2 );
    CHECK( client.found_symbols()[0].place.path == "/w/box.hpp" &&
           client.found_symbols()[0].place.at.line == 3 &&
           client.found_symbols()[0].detail == "Box" );
    CHECK( client.found_symbols()[1].place.path == "/w/r.cpp" &&
           client.found_symbols()[1].place.at.line == 0 );
    const std::int64_t none = client.find_symbols( "zzz" );
    client.handle( parse( std::string( R"({"id": )" ) + std::to_string( none ) +
                          R"(, "error": {"code": -32603, "message": "no index"}})" ) );
    CHECK( client.found_id() == none && client.found_symbols().empty() &&
           client.refused() == "no index" );
    CHECK( code::symbol_kind_name( 0 ) == "symbol" && code::symbol_kind_name( 200 ) == "symbol" );

    // A server on pipes: it answers initialize, then says what it found.
    const std::string said =
        code::LspClient::frame( parse( R"({"jsonrpc": "2.0", "id": 1, "result": {}})" ) ) +
        code::LspClient::frame(
            parse( R"({"jsonrpc": "2.0", "method": "textDocument/publishDiagnostics",
            "params": {"uri": "file:///x.cpp", "diagnostics": [{"range": {"start": {"line": 0, "character": 0},
            "end": {"line": 0, "character": 1}}, "severity": 2, "message": "w"}]}})" ) );
    code::LspClient server;
    code::LspClient::Options options;
    options.program = "sh";
    options.arguments = { "-c", R"(printf "%s" "$1"; cat > /dev/null)", "sh", said };
    CHECK( server.start( options ).has_value() );
    for( int i = 0; i < 200 && server.diagnostics( "/x.cpp" ).empty(); ++i ) {
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
        server.poll();
    }
    CHECK( server.ready() && server.diagnostics( "/x.cpp" ).size() == 1 );
    CHECK( server.diagnostics( "/x.cpp" )[0].severity == 2 );
    server.open( "/x.cpp", "cpp", "int x;" ); // sent now it is ready
    server.stop();

    // A server that stops by itself says why: how it ended and its last
    // stderr lines (clangd stopping on Jesse's phone said nothing).
    {
        code::LspClient dying;
        code::LspClient::Options dies;
        dies.program = "sh";
        dies.arguments = { "-c", "echo one >&2; echo two >&2; echo 'out of memory' >&2; exit 3" };
        CHECK( dying.start( dies ).has_value() );
        CHECK( dying.stopped_why().empty() );
        for( int i = 0; i < 300 && dying.running(); ++i ) {
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
        }
        std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) ); // its stderr read
        const std::string why = dying.stopped_why();
        CHECK( why.starts_with( "it exited with 3" ) );
        CHECK( why.find( "out of memory" ) != std::string::npos );
        dying.stop();
    }

    // A server that will not go when asked: stop_later waits for it on a
    // thread of its own, not here (stop gives it 300 ms before SIGKILL).
    auto slow = std::make_unique<code::LspClient>();
    code::LspClient::Options stubborn;
    stubborn.program = "sh";
    stubborn.arguments = { "-c", "trap '' TERM; exec sleep 2" };
    CHECK( slow->start( stubborn ).has_value() );
    const auto let_go = std::chrono::steady_clock::now();
    code::LspClient::stop_later( std::move( slow ) );
    CHECK( std::chrono::steady_clock::now() - let_go < std::chrono::milliseconds( 150 ) );
    code::LspClient::stop_later( nullptr ); // nothing to stop
    // Its thread done before the test ends: SIGKILL comes after 300 ms.
    std::this_thread::sleep_for( std::chrono::milliseconds( 800 ) );
}

void debug_adapter()
{
    const auto parse = []( std::string_view json ) { return *data::parse_json( json ); };
    // The stream's frames are LSP's: one framing for both clients.
    std::string bytes = code::JsonStream::frame( parse( R"({"seq": 1})" ) ) + "Content-Length: 9";
    CHECK( code::JsonStream::unframe( bytes ).size() == 1 && bytes == "Content-Length: 9" );

    code::DapClient client;
    CHECK( client.state() == code::DapClient::State::idle );
    // Breakpoints kept until the adapter is ready, then sent (seq 1), then
    // configurationDone (seq 2); lines 0 first here, 1 first to it.
    const std::array<std::uint32_t, 2> lines{ 4, 9 };
    client.set_breakpoints( "/w/a.cpp", lines );
    CHECK( client.breakpoints( "/w/a.cpp" ).size() == 2 &&
           !client.breakpoints( "/w/a.cpp" )[0].verified &&
           client.breakpoints( "/w/b.cpp" ).empty() );
    std::uint64_t seen = client.version();
    client.handle( parse( R"({"seq": 1, "type": "event", "event": "initialized"})" ) );
    client.handle( parse( R"({"seq": 2, "type": "response", "request_seq": 1, "success": true,
        "command": "setBreakpoints", "body": {"breakpoints": [{"verified": true, "line": 5},
        {"verified": true, "line": 11}]}})" ) );
    CHECK( client.version() != seen );
    CHECK( client.breakpoints( "/w/a.cpp" )[0].verified &&
           client.breakpoints( "/w/a.cpp" )[0].line == 4 &&
           client.breakpoints( "/w/a.cpp" )[1].line == 10 ); // moved to where code is

    // Stopped: the stack asked for (seq 3), then the innermost frame's
    // scopes (seq 4), then its locals (seq 5).
    client.handle( parse( R"({"seq": 3, "type": "event", "event": "stopped",
        "body": {"reason": "breakpoint", "threadId": 7}})" ) );
    CHECK( client.state() == code::DapClient::State::stopped &&
           client.stop_reason() == "breakpoint" && client.stopped_thread() == 7 );
    client.handle( parse( R"({"seq": 4, "type": "response", "request_seq": 3, "success": true,
        "command": "stackTrace", "body": {"stackFrames": [
        {"id": 100, "name": "main", "source": {"path": "/w/a.cpp"}, "line": 5},
        {"id": 101, "name": "__libc_start_main", "line": 0}]}})" ) );
    CHECK( client.frames().size() == 2 && client.frames()[0].path == "/w/a.cpp" &&
           client.frames()[0].line == 4 && client.frames()[1].path.empty() &&
           client.frames()[1].line == 0 && client.frame() == 0 );
    client.handle( parse( R"({"seq": 5, "type": "response", "request_seq": 4, "success": true,
        "command": "scopes", "body": {"scopes": [{"name": "Arguments", "variablesReference": 5},
        {"name": "Locals", "presentationHint": "locals", "variablesReference": 6}]}})" ) );
    client.handle( parse( R"({"seq": 6, "type": "response", "request_seq": 5, "success": true,
        "command": "variables", "body": {"variables": [
        {"name": "x", "value": "3", "type": "int", "variablesReference": 0},
        {"name": "v", "value": "size=2", "type": "std::vector<int>", "variablesReference": 9}]}})" ) );
    CHECK( client.locals().size() == 2 && client.locals()[0].name == "x" &&
           client.locals()[0].value == "3" && client.locals()[1].children == 9 );
    // A member list asked for (seq 6) and kept by its reference.
    client.expand( 9 );
    client.handle( parse( R"({"seq": 7, "type": "response", "request_seq": 6, "success": true,
        "command": "variables", "body": {"variables": [{"name": "[0]", "value": "1"},
        {"name": "[1]", "value": "2"}]}})" ) );
    CHECK( client.children( 9 ).size() == 2 && client.children( 9 )[1].value == "2" &&
           client.children( 8 ).empty() );

    // A step (seq 7): running at once, what was shown forgotten; a late
    // answer for a stop that is gone changes nothing.
    client.step_over();
    CHECK( client.state() == code::DapClient::State::running && client.frames().empty() &&
           client.locals().empty() && client.children( 9 ).empty() );
    client.handle( parse( R"({"seq": 8, "type": "response", "request_seq": 5, "success": true,
        "command": "variables", "body": {"variables": [{"name": "late"}]}})" ) );
    CHECK( client.locals().empty() );
    client.step_in(); // not stopped: nothing asked
    client.handle( parse( R"({"seq": 9, "type": "response", "request_seq": 7, "success": false,
        "command": "next", "message": "invalid thread"})" ) );
    CHECK( client.refused() == "invalid thread" );

    // Output kept, its newest part only; the end of it.
    client.handle( parse( R"({"seq": 10, "type": "event", "event": "output",
        "body": {"category": "stdout", "output": "hello\n"}})" ) );
    client.handle( parse( R"({"seq": 11, "type": "event", "event": "output",
        "body": {"category": "telemetry", "output": "{}"}})" ) );
    CHECK( client.output() == "hello\n" );
    client.handle(
        parse( R"({"seq": 12, "type": "event", "event": "exited", "body": {"exitCode": 3}})" ) );
    client.handle( parse( R"({"seq": 13, "type": "event", "event": "terminated"})" ) );
    CHECK( client.state() == code::DapClient::State::ended && client.exit_code() == 3 );
    // A reverse request is answered, refused; an unknown answer is ignored.
    client.handle( parse( R"({"seq": 14, "type": "request", "command": "runInTerminal"})" ) );
    client.handle(
        parse( R"({"seq": 15, "type": "response", "request_seq": 999, "success": true})" ) );
    code::DapClient::stop_later( nullptr ); // nothing to stop
}

/// The platform's clipboard, held here.
class Clipboard final : public app::ClipboardService
{
    public:
        std::string held;
        [[nodiscard]] std::size_t text( std::span<char> out ) override
        {
            const std::size_t n = std::min( out.size(), held.size() );
            std::copy_n( held.data(), n, out.data() );
            return held.size();
        }
        bool set_text( std::string_view utf8 ) override
        {
            held = utf8;
            return true;
        }
};

/// A font whose cell is 0.4 by 0.8 of its size (8 by 16 at 20 pixels):
/// every glyph a 6 x 10 box.
class Glyphs final : public code::CodeGlyphs
{
    public:
        std::uint16_t pixels = 0;
        int looked_up = 0;
        bool prepare( std::uint16_t size ) override
        {
            pixels = size;
            return true;
        }
        [[nodiscard]] font::FontMetrics metrics() const noexcept override
        {
            return { .cell_width = static_cast<std::uint16_t>( pixels * 2 / 5 ),
                     .cell_height = static_cast<std::uint16_t>( pixels * 4 / 5 ),
                     .ascender = 12,
                     .descender = -4 };
        }
        [[nodiscard]] std::optional<font::AtlasGlyph> glyph( char32_t,
                                                             font::GlyphStyle ) noexcept override
        {
            ++looked_up;
            return font::AtlasGlyph{ .width = 6, .height = 10, .left = 1, .top = 10, .advance = 8 };
        }
        [[nodiscard]] std::uint32_t generation() const noexcept override { return 0; }
        void upload() noexcept override {}
        [[nodiscard]] const graphics::Texture &texture() const noexcept override
        {
            return texture_;
        }

    private:
        graphics::Texture texture_;
};

/// Counts glyphs drawn, and the rows they were drawn at.
class Recording final : public gui::Painter
{
    public:
        int glyphs = 0;
        float lowest = 0.0F;
        [[nodiscard]] gui::Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        std::vector<graphics::Color> fills;
        std::vector<gui::Rectangle> fill_rects;
        void fill_rectangle( const gui::Rectangle &at, graphics::Color colour ) override
        {
            fills.push_back( colour );
            fill_rects.push_back( at );
        }
        void stroke_rectangle( const gui::Rectangle &, graphics::Color, float ) override {}
        std::vector<graphics::Color> colours;
        void draw_region( const graphics::TextureRegion &, const gui::Rectangle &at,
                          graphics::Color colour ) override
        {
            colours.push_back( colour );
            ++glyphs;
            lowest = std::max( lowest, at.y );
        }
        void draw_text( std::string_view, float, float, graphics::Color ) override {}
        void push_clip( const gui::Rectangle & ) override {}
        void pop_clip() override {}
};

void typed_line_ends()
{
    // Text typed with "\r\n" (or a '\r' alone) in it, as a keyboard's paste
    // comes: one line break each, no '\r' kept.
    const std::string text = "one\n";
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    code::CodeView view;
    view.set_text( &edit );
    view.set_caret( { 0, 3 } );
    CHECK( view.text_input( " a\r\nb\rc\r\n" ) );
    CHECK( edit.line_count() == 5 && edit.line( 0 ) == "one a" && edit.line( 1 ) == "b" &&
           edit.line( 2 ) == "c" && edit.line( 3 ).empty() && edit.line( 4 ).empty() );
    CHECK( ( view.caret() == gui::TextPosition{ 3, 0 } ) );
    // Enter as a keyboard may send it: a new line, as "\n" is.
    CHECK( view.text_input( "\r\n" ) && edit.line_count() == 6 );
}

void words_and_indent()
{
    // Ctrl+Left/Right stop at words' ends; Ctrl+Backspace takes a word back;
    // Tab and Shift+Tab move the selected lines in and out, one undo step each.
    const std::string text = "int  main(void) {\n\treturn 0;\n}\n";
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    code::CodeView view;
    view.set_text( &edit );
    const app::KeyModifiers control{ .control = true };
    const app::KeyModifiers shift{ .shift = true };
    view.set_caret( { 0, 0 } );
    CHECK( view.key_down( app::Key::right, control ) &&
           ( view.caret() == gui::TextPosition{ 0, 3 } ) );
    CHECK( view.key_down( app::Key::right, control ) &&
           ( view.caret() == gui::TextPosition{ 0, 9 } ) );
    CHECK( view.key_down( app::Key::right, control ) &&
           ( view.caret() == gui::TextPosition{ 0, 10 } ) );
    CHECK( view.key_down( app::Key::left, control ) &&
           ( view.caret() == gui::TextPosition{ 0, 9 } ) );
    CHECK( view.key_down( app::Key::left, control ) &&
           ( view.caret() == gui::TextPosition{ 0, 5 } ) );
    view.set_caret( { 1, 0 } );
    CHECK( view.key_down( app::Key::left, control ) &&
           ( view.caret() == gui::TextPosition{ 0, 17 } ) );
    CHECK( view.key_down( app::Key::backspace, control ) && edit.line( 0 ) == "int  main(void) " );
    CHECK( view.key_down( app::Key::end, control ) &&
           ( view.caret() == gui::TextPosition{ 3, 0 } ) );

    // Lines 0 to 2 selected (to line 3's start: line 3 left out).
    view.select( { 0, 2 }, { 3, 0 } );
    CHECK( view.key_down( app::Key::tab ) );
    CHECK( edit.line( 0 ) == "    int  main(void) " && edit.line( 1 ) == "    \treturn 0;" &&
           edit.line( 2 ) == "    }" && edit.line( 3 ).empty() );
    CHECK( view.has_selection() );
    CHECK( view.key_down( app::Key::tab, shift ) );
    CHECK( edit.line( 0 ) == "int  main(void) " && edit.line( 1 ) == "\treturn 0;" &&
           edit.line( 2 ) == "}" );
    // One undo puts the indent back, the next takes it out again.
    CHECK( view.undo() && edit.line( 1 ) == "    \treturn 0;" );
    CHECK( view.undo() && edit.line( 1 ) == "\treturn 0;" );
    // Shift+Tab with nothing selected: the caret's line, a tab out.
    view.set_caret( { 1, 3 } );
    CHECK( view.key_down( app::Key::tab, shift ) && edit.line( 1 ) == "return 0;" &&
           ( view.caret() == gui::TextPosition{ 1, 2 } ) );
    // Nothing left to take out: nothing changes.
    CHECK( view.key_down( app::Key::tab, shift ) && edit.line( 1 ) == "return 0;" );
}

void auto_close()
{
    // An opener typed puts its closer after it; typing the closer steps over
    // it, Backspace between the pair takes both; a selection is wrapped.
    const std::string text = "\n";
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    code::CodeView view;
    view.set_text( &edit );
    view.set_caret( { 0, 0 } );
    CHECK( view.text_input( "(" ) && view.text_input( "(" ) && edit.line( 0 ) == "(())" );
    CHECK( ( view.caret() == gui::TextPosition{ 0, 2 } ) );
    CHECK( view.text_input( "a" ) && edit.line( 0 ) == "((a))" );
    CHECK( view.text_input( ")" ) && view.text_input( ")" ) && edit.line( 0 ) == "((a))" );
    CHECK( ( view.caret() == gui::TextPosition{ 0, 5 } ) );
    CHECK( view.text_input( "[" ) && edit.line( 0 ) == "((a))[]" );
    CHECK( view.key_down( app::Key::backspace ) && edit.line( 0 ) == "((a))" );
    // A quote after a word stays one quote (don't); a moved caret forgets.
    CHECK( view.text_input( "d" ) && view.text_input( "'" ) && edit.line( 0 ) == "((a))d'" );
    view.set_caret( { 0, 2 } );
    CHECK( view.text_input( ")" ) && edit.line( 0 ) == "(()a))d'" );
    // Before a word: no closer.
    view.set_caret( { 0, 3 } );
    CHECK( view.text_input( "(" ) && edit.line( 0 ) == "(()(a))d'" );
    view.set_auto_close( false );
    view.set_caret( { 0, 9 } );
    CHECK( view.text_input( "{" ) && edit.line( 0 ) == "(()(a))d'{" );

    const std::string words = "ab cd\n";
    auto second = std::make_unique<code::MappedText>( held( words ) );
    second->wait();
    code::EditText other( std::move( second ) );
    code::CodeView wrap;
    wrap.set_text( &other );
    wrap.select( { 0, 0 }, { 0, 2 } );
    CHECK( wrap.text_input( "\"" ) && other.line( 0 ) == "\"ab\" cd" );
    CHECK( wrap.selected_text() == "ab" );
    CHECK( wrap.undo() && other.line( 0 ) == "ab cd" );
}

void indent_tabs()
{
    // With tabs on: Tab, an indent and a new line's level are tabs; a set
    // tab width is the view's.
    const std::string text = "a {\nb\n";
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    code::CodeView view;
    view.set_text( &edit );
    view.set_tab_width( 2 );
    view.set_indent_tabs( true );
    CHECK( view.tab_width() == 2 && view.indent_tabs() );
    view.set_caret( { 1, 0 } );
    CHECK( view.key_down( app::Key::tab ) && edit.line( 1 ) == "\tb" );
    view.set_caret( { 0, 3 } );
    CHECK( view.text_input( "\n" ) && edit.line( 1 ) == "\t" &&
           ( view.caret() == gui::TextPosition{ 1, 1 } ) );
    view.select( { 0, 0 }, { 2, 2 } );
    CHECK( view.key_down( app::Key::tab ) && edit.line( 0 ) == "\ta {" &&
           edit.line( 2 ) == "\t\tb" );
    view.set_indent_tabs( false );
    view.set_caret( { 3, 0 } );
    CHECK( view.key_down( app::Key::tab ) && edit.line( 3 ) == "  " );
}

void wrapped()
{
    // Wrap: a long line taken over rows the view's width; a tap, the caret's
    // point and Up and Down by rows; no scrolling across; off: as it was.
    const std::string text = "short\n" + std::string( 250, 'a' ) + "\nend";
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    Glyphs glyphs;
    Recording painter;
    gui::Ui ui( 400.0F, 320.0F );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_text( &edit );
    view.set_wrap( true );
    ui.set_content( std::move( made ) );
    ui.layout( painter );
    // Cells 4 by 8; a gutter of 3 digits and a cell either side (20); 95
    // cells across, a row 94 of them (one left for the caret): the long
    // line is 3 rows, 5 in all.
    CHECK( view.wrap() && view.cell_width() == 4.0F && view.gutter_width() == 20.0F );
    view.set_caret( { 1, 100 } );
    const auto [cx, cy] = view.caret_point();
    CHECK( cx == 20.0F + ( 6.0F * 4.0F ) && cy == 3.0F * 8.0F );
    CHECK( view.key_down( app::Key::down ) &&
           ( view.caret() == gui::TextPosition{ 1, 94 + 94 + 6 } ) );
    CHECK( view.key_down( app::Key::down ) && ( view.caret() == gui::TextPosition{ 2, 3 } ) );
    CHECK( view.key_down( app::Key::up ) && ( view.caret() == gui::TextPosition{ 1, 194 } ) );
    static_cast<void>( ui.pointer( gui::PointerAction::down, 60.0F, 28.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, 60.0F, 28.0F ) );
    CHECK( ( view.caret() == gui::TextPosition{ 1, 188 + 10 } ) );
    ui.paint( painter );
    view.set_scroll( 100.0F, 1.0e9F );
    CHECK( view.scroll_x() == 0.0F && view.scroll_y() == 4.0F * 8.0F );
    view.set_wrap( false );
    ui.layout( painter );
    view.set_scroll( 0.0F, 1.0e9F );
    CHECK( !view.wrap() && view.scroll_y() == 2.0F * 8.0F );

    // Unwrapped, a line going on past the view has a mark in the edge's
    // cell (Vim's extends and precedes): the long line at the right; once
    // scrolled across, every line with text off to the left at the left.
    const auto marked = [&]( float x, float row_top ) {
        return std::ranges::any_of( painter.fill_rects, [&]( const gui::Rectangle &r ) {
            return r.x == x && r.y == row_top && r.width == 4.0F && r.height == 8.0F;
        } );
    };
    view.set_scroll( 0.0F, 0.0F );
    painter.fill_rects.clear();
    ui.paint( painter );
    CHECK( marked( 396.0F, 8.0F ) );  // the long line, past the right edge
    CHECK( !marked( 396.0F, 0.0F ) ); // "short" fits
    CHECK( !marked( 20.0F, 8.0F ) );  // nothing off to the left yet
    view.set_scroll( 100.0F, 0.0F );
    painter.fill_rects.clear();
    ui.paint( painter );
    CHECK( marked( 20.0F, 0.0F ) && marked( 20.0F, 8.0F ) );
    CHECK( marked( 396.0F, 8.0F ) ); // and still more to the right
}

void depths()
{
    // How deep each line is: C++ by braces (not those in strings or
    // comments), a block's closing line as deep as its body; elsewhere by
    // indent, in the file's smallest step, a blank line as the next.
    const std::string cpp = "int f() {\n    a;\n    if( x ) {\n        b; // }\n    }\n}\n\n"
                            "int g() {\n    \"{\";\n}\n";
    auto file = std::make_unique<code::MappedText>( held( cpp ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    std::vector<std::uint16_t> found;
    code::line_depths( code::Language::cpp, edit, 4, found );
    CHECK( ( found == std::vector<std::uint16_t>{ 0, 1, 1, 2, 2, 1, 0, 0, 1, 1, 0 } ) );
    {
        const std::string indented = "a:\n  b\n    c\n\n  d\ne\n";
        auto plain = std::make_unique<code::MappedText>( held( indented ) );
        plain->wait();
        code::EditText lines( std::move( plain ) );
        code::line_depths( code::Language::plain, lines, 4, found );
        CHECK( ( found == std::vector<std::uint16_t>{ 0, 1, 2, 1, 1, 0, 0 } ) );
    }

    // Shown to depth 0: each body folded after its first line; Down and Up
    // over what is shown; a tap past the head's "⋯ n" opens it; the caret
    // moved into a fold opens it; every depth again shows all.
    Glyphs glyphs;
    Recording painter;
    gui::Ui ui( 400.0F, 320.0F );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_text( &edit );
    view.set_language( code::Language::cpp );
    ui.set_content( std::move( made ) );
    ui.layout( painter );
    CHECK( view.depth() == code::CodeView::all_depths && !view.hidden( 3 ) );
    view.set_depth( 0 );
    ui.layout( painter );
    ui.paint( painter );
    CHECK( view.hidden( 1 ) && view.hidden( 5 ) && !view.hidden( 6 ) && !view.hidden( 7 ) &&
           view.hidden( 8 ) && view.hidden( 9 ) && !view.hidden( 10 ) && !view.hidden( 0 ) );
    view.set_caret( { 0, 0 } );
    CHECK( view.key_down( app::Key::down ) && view.caret().line == 6 );
    CHECK( view.key_down( app::Key::down ) && view.caret().line == 7 );
    CHECK( view.key_down( app::Key::down ) && view.caret().line == 10 );
    CHECK( view.key_down( app::Key::up ) && view.caret().line == 7 );
    // Row 1 is line 6 (the blank line): a tap there is not on a fold.
    static_cast<void>( ui.pointer( gui::PointerAction::down, 60.0F, 12.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, 60.0F, 12.0F ) );
    CHECK( view.caret().line == 6 && view.hidden( 3 ) );
    // "int f() {" is 9 cells; its mark from the 10th: a tap there opens it.
    static_cast<void>( ui.pointer( gui::PointerAction::down, 20.0F + 46.0F, 4.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, 20.0F + 46.0F, 4.0F ) );
    ui.layout( painter );
    CHECK( !view.hidden( 3 ) && view.caret().line == 6 && view.hidden( 9 ) );
    view.set_caret( { 9, 0 } );
    ui.layout( painter );
    CHECK( !view.hidden( 9 ) );
    ui.paint( painter );
    // Wrapped as well: the same lines hidden.
    view.set_depth( 1 );
    view.set_wrap( true );
    view.set_caret( { 0, 0 } );
    ui.layout( painter );
    CHECK( view.hidden( 3 ) && view.hidden( 4 ) && !view.hidden( 5 ) && !view.hidden( 2 ) );
    ui.paint( painter );
    view.set_depth( code::CodeView::all_depths );
    ui.layout( painter );
    CHECK( !view.hidden( 3 ) && !view.hidden( 9 ) );

    // A key sink's folds (nvim's): those hidden and no others, the caret
    // left in one; a tap on its marker the sink's to open; the depth's runs
    // given for the sink to make its own; another sink, the view's again.
    view.set_wrap( false );
    struct Folder final : code::KeySink
    {
            std::vector<std::size_t> opened;
            bool key( app::Key, app::KeyModifiers ) override { return true; }
            bool text( std::string_view, app::KeyModifiers ) override { return true; }
            void tapped( gui::TextPosition ) override {}
            bool cut() override { return false; }
            void selected( gui::TextPosition, gui::TextPosition ) override {}
            bool fold_opened( std::size_t head ) override
            {
                opened.push_back( head );
                return true;
            }
    } folder;
    view.set_depth( 0 );
    CHECK( ( view.depth_folds() == std::vector<code::CodeView::Fold>{
                                       { .head = 0, .lines = 5 }, { .head = 7, .lines = 2 } } ) );
    view.set_key_sink( &folder );
    view.tell_folds( { { .head = 7, .lines = 2 }, { .head = 9, .lines = 40 } } );
    view.show_cursor( { 8, 0 }, std::nullopt );
    ui.layout( painter );
    CHECK( view.folds_told() && !view.hidden( 1 ) && view.hidden( 8 ) && view.hidden( 9 ) &&
           !view.hidden( 10 ) );
    view.open_fold( 7 );
    CHECK( ( folder.opened == std::vector<std::size_t>{ 7 } ) && view.hidden( 8 ) );
    view.tell_folds( {} );
    CHECK( !view.hidden( 8 ) );
    view.set_key_sink( nullptr );
    CHECK( !view.folds_told() && view.hidden( 1 ) );
    view.set_depth( code::CodeView::all_depths );
}

void wide_characters()
{
    // A wide character (CJK, most emoji) two cells, as the terminal draws it;
    // a combining mark none, and not drawn: the caret's point, a tap's
    // character and the glyphs drawn by those widths.
    const std::string text = "a\xE4\xB8\xAD"
                             "b\ne\xCC\x81"
                             "x";
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    Glyphs glyphs;
    Recording painter;
    gui::Ui ui( 400.0F, 320.0F );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_text( &edit );
    ui.set_content( std::move( made ) );
    ui.layout( painter );
    // Cells 4 by 8; a gutter of 3 digits and a cell either side (20).
    CHECK( view.cell_width() == 4.0F && view.gutter_width() == 20.0F );
    view.set_caret( { 0, 5 } );
    CHECK( view.caret_point().first == 20.0F + ( 4.0F * 4.0F ) );
    view.set_caret( { 1, 3 } );
    const auto [mx, my] = view.caret_point();
    CHECK( mx == 20.0F + 4.0F && my == 2.0F * 8.0F ); // the bottom of its line
    // A tap at column 2, the wide character's second half: after it.
    static_cast<void>( ui.pointer( gui::PointerAction::down, 28.0F, 4.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, 28.0F, 4.0F ) );
    CHECK( ( view.caret() == gui::TextPosition{ 0, 4 } ) );
    // a, the wide one, b, e, x; and the numbers 1 and 2.
    ui.paint( painter );
    CHECK( painter.glyphs == 5 + 2 );
    // Ghost text: drawn after the caret, faint, two glyphs more; and none
    // while text is composed there.
    CHECK( ui.focused() == &view );
    view.set_ghost( "ok" );
    painter.glyphs = 0;
    painter.colours.clear();
    ui.paint( painter );
    const graphics::Color ghost = ui.skin().code_style( "default" ).ghost;
    CHECK( painter.glyphs == 5 + 2 + 2 );
    CHECK( std::ranges::count_if( painter.colours, [&]( graphics::Color c ) {
               return c.red == ghost.red && c.green == ghost.green && c.alpha == ghost.alpha;
           } ) == 2 );
    CHECK( view.ghost() == "ok" );
    // Alt+L takes it: the owner told, the key not typed.
    int taken = 0;
    view.set_on_ghost_taken( [&taken]( code::CodeView & ) { ++taken; } );
    CHECK( view.key_text( "l", { .alt = true } ) && taken == 1 );
    CHECK( !view.key_text( "k", { .alt = true } ) && taken == 1 );
    CHECK( !view.key_text( "l", { .control = true, .alt = true } ) && taken == 1 );
    view.set_ghost( {} );
    CHECK( !view.key_text( "l", { .alt = true } ) && taken == 1 ); // no ghost: not taken
    painter.glyphs = 0;
    ui.paint( painter );
    CHECK( painter.glyphs == 5 + 2 );
}

void view()
{
    std::string text;
    for( int i = 0; i < 1'000; ++i ) {
        text += "\tx = " + std::to_string( i ) + ";\n";
    }
    code::MappedText lines( held( text ) );
    lines.wait();

    Glyphs glyphs;
    Recording painter;
    gui::Ui ui( 400.0F, 320.0F );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_model( &lines );
    ui.set_content( std::move( made ) );
    ui.layout( painter );

    // Asked for the size at the window's density; cells in logical units.
    CHECK( glyphs.pixels == 20 && view.cell_width() == 4.0F && view.line_height() == 8.0F );
    // 1,001 lines: four digits, and a cell either side.
    CHECK( view.gutter_width() == 6.0F * 4.0F );

    // Only the lines in view are drawn: 42 of them (40 and two cut), lines
    // 0-41. Each `x=N;` is 3 glyphs and N's digits; then its number's
    // digits: 0-9, 40 and 11 for the numbers 1-10; 10-41, 160 and 64.
    ui.paint( painter );
    CHECK( painter.glyphs == 40 + 11 + 160 + 64 && painter.lowest < 330.0F );

    // A drag scrolls, as far as the finger went.
    static_cast<void>( ui.pointer( gui::PointerAction::down, 200.0F, 300.0F ) );
    view.act( 0.016 );
    static_cast<void>( ui.pointer( gui::PointerAction::move, 200.0F, 250.0F ) );
    view.act( 0.016 );
    static_cast<void>( ui.pointer( gui::PointerAction::move, 200.0F, 200.0F ) );
    CHECK( view.scroll_y() == 100.0F );
    // Let go moving: it flings on, slower and slower, and stops.
    view.act( 0.016 );
    static_cast<void>( ui.pointer( gui::PointerAction::up, 200.0F, 150.0F ) );
    CHECK( view.flinging() );
    float before = view.scroll_y();
    view.act( 0.016 );
    const float first_step = view.scroll_y() - before;
    CHECK( first_step > 0.0F );
    for( int i = 0; i < 600 && view.flinging(); ++i ) {
        before = view.scroll_y();
        view.act( 0.016 );
    }
    CHECK( !view.flinging() && view.scroll_y() > 200.0F );

    // Motion reduced: let go moving, it stops where the finger left it.
    ui.skin().reduce_motion = true;
    view.invalidate_tree();
    ui.layout( painter );
    view.set_scroll( 0.0F, 0.0F );
    static_cast<void>( ui.pointer( gui::PointerAction::down, 200.0F, 300.0F ) );
    view.act( 0.016 );
    static_cast<void>( ui.pointer( gui::PointerAction::move, 200.0F, 250.0F ) );
    view.act( 0.016 );
    static_cast<void>( ui.pointer( gui::PointerAction::move, 200.0F, 200.0F ) );
    view.act( 0.016 );
    static_cast<void>( ui.pointer( gui::PointerAction::up, 200.0F, 150.0F ) );
    CHECK( !view.flinging() && view.scroll_y() == 100.0F ); // where the last move left it
    ui.skin().reduce_motion = false;
    view.invalidate_tree();
    ui.layout( painter );

    // A finger down stops a fling; a tap makes its line current.
    view.set_scroll( 0.0F, 0.0F );
    static_cast<void>( ui.pointer( gui::PointerAction::down, 100.0F, 20.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, 100.0F, 20.0F ) );
    CHECK( view.current_line() == 2 );

    // Page Down moves it a screen on; the view follows.
    CHECK( view.key_down( app::Key::page_down ) );
    ui.layout( painter );
    CHECK( view.current_line() == 2 + 39 && view.scroll_y() > 0.0F );

    // It scrolls no further than the last line at the top.
    view.set_scroll( 0.0F, 1.0e9F );
    CHECK( view.scroll_y() == 1'000.0F * 8.0F );

    // Editing: a tap puts the caret at the nearest character's edge; typing
    // goes in; Enter keeps the indent (one more after a '{', the '}' put on
    // a line of its own); Backspace joins lines; Ctrl+Z undoes.
    std::string source = "int main() {}\n\treturn;\n";
    auto mapped = std::make_unique<code::MappedText>( held( source ) );
    mapped->wait();
    code::EditText editing( std::move( mapped ) );
    int changes = 0;
    view.set_text( &editing );
    view.set_on_change( [&changes]( code::CodeView & ) { ++changes; } );
    ui.layout( painter );
    CHECK( view.editable() && view.wants_text_input() );
    const float gutter = view.gutter_width();
    static_cast<void>( ui.pointer( gui::PointerAction::down, gutter + ( 12.4F * 4.0F ), 4.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, gutter + ( 12.4F * 4.0F ), 4.0F ) );
    CHECK( ( view.caret() == gui::TextPosition{ 0, 12 } ) );
    CHECK( view.text_input( "x" ) && editing.line( 0 ) == "int main() {x}" && changes == 1 );
    CHECK( view.key_down( app::Key::backspace ) && editing.line( 0 ) == "int main() {}" );
    CHECK( view.key_down( app::Key::enter ) );
    CHECK( editing.line( 0 ) == "int main() {" && editing.line( 1 ) == "    " &&
           editing.line( 2 ) == "}" );
    CHECK( ( view.caret() == gui::TextPosition{ 1, 4 } ) );
    // Enter between the braces is one undo step, the '}''s line too.
    CHECK( view.undo() && editing.line( 0 ) == "int main() {}" &&
           editing.line( 1 ) == "\treturn;" );
    CHECK( view.redo() && editing.line( 1 ) == "    " && editing.line( 2 ) == "}" );
    // On a tab-indented line, Enter indents with a tab.
    view.set_caret( { 3, 8 } );
    CHECK( view.key_down( app::Key::enter ) && editing.line( 4 ) == "\t" );
    // Android sends Enter as a key and again as a navigation: one new
    // line, not two; and a d-pad's down keeps the focus here.
    {
        const std::size_t before = editing.line_count();
        view.set_caret( { 3, 8 } );
        CHECK( ui.key_down( app::Key::enter ) );
        CHECK( ui.navigation( app::Navigation::activate ) );
        CHECK( editing.line_count() == before + 1 );
        CHECK( view.undo() && editing.line_count() == before );
        CHECK( ui.navigation( app::Navigation::down ) && ui.focused() == &view );
        view.set_caret( { 4, 1 } );
    }
    // Up keeps its column across a tab (column 4 is just past it).
    CHECK( view.key_down( app::Key::up ) && ( view.caret() == gui::TextPosition{ 3, 1 } ) );
    CHECK( view.key_down( app::Key::home ) && ( view.caret() == gui::TextPosition{ 3, 0 } ) );
    CHECK( view.key_down( app::Key::backspace ) && editing.line( 2 ) == "}\treturn;" );
    CHECK( view.key_text( "z", { .control = true } ) && editing.line( 3 ) == "\treturn;" );
    int saves = 0;
    view.set_on_save( [&saves]( code::CodeView & ) { ++saves; } );
    CHECK( view.key_text( "s", { .control = true } ) && saves == 1 );
    // Selection: held still, a finger selects the word under it and the bar
    // comes up; Shift with an arrow grows it; typing replaces it; Copy,
    // Cut and Paste go through the clipboard; a handle dragged moves its end.
    Clipboard clipboard;
    view.set_clipboard( &clipboard );
    view.set_caret( { 0, 0 } ); // "int main() {"
    view.set_scroll( 0.0F, 0.0F );
    ui.layout( painter );
    const float word_x = view.gutter_width() + ( 5.5F * 4.0F ); // in "main"
    static_cast<void>( ui.pointer( gui::PointerAction::down, word_x, 4.0F ) );
    view.act( 0.3 );
    CHECK( !view.has_selection() );
    view.act( 0.3 );
    CHECK( view.has_selection() && view.selected_text() == "main" );
    static_cast<void>( ui.pointer( gui::PointerAction::up, word_x, 4.0F ) );
    ui.layout( painter );
    CHECK( view.bar_shown() );
    CHECK( view.copy() && clipboard.held == "main" && !view.bar_shown() );
    CHECK( view.key_down( app::Key::right, { .shift = true } ) && view.selected_text() == "main(" );
    CHECK( view.key_down( app::Key::left ) && !view.has_selection() &&
           ( view.caret() == gui::TextPosition{ 0, 4 } ) );
    view.select( { 0, 4 }, { 0, 8 } );
    CHECK( view.text_input( "f" ) && editing.line( 0 ) == "int f() {" );
    // Typed over, and typed on: one undo step puts the word back.
    CHECK( view.text_input( "g" ) && editing.line( 0 ) == "int fg() {" );
    CHECK( view.undo() && editing.line( 0 ) == "int main() {" );
    CHECK( view.redo() && editing.line( 0 ) == "int fg() {" );
    CHECK( view.key_down( app::Key::backspace ) && editing.line( 0 ) == "int f() {" );
    view.select( { 0, 0 }, { 0, 4 } );
    CHECK( view.cut() && clipboard.held == "int " && editing.line( 0 ) == "f() {" );
    view.set_caret( { 0, 1 } );
    clipboard.held = "x\r\ny";
    CHECK( view.paste() && editing.line( 0 ) == "fx" && editing.line( 1 ) == "y() {" );
    CHECK( view.key_text( "z", { .control = true } ) && editing.line( 0 ) == "f() {" );
    // A handle dragged: the caret's end, under the selection's last character.
    view.select( { 0, 0 }, { 0, 1 } );
    ui.layout( painter );
    const float handle_x = view.gutter_width() + ( 1.0F * 4.0F );
    static_cast<void>( ui.pointer( gui::PointerAction::down, handle_x, 9.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::move, handle_x + ( 2.0F * 4.0F ), 9.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, handle_x + ( 2.0F * 4.0F ), 9.0F ) );
    CHECK( view.selected_text() == "f()" );
    view.select_all();
    CHECK( view.anchor() == gui::TextPosition{} && view.caret().line == editing.line_count() - 1 );

    // Colours: lexed as C++, "f" (a name called) drawn in the function colour.
    view.set_language( code::Language::cpp );
    view.set_scroll( 0.0F, 0.0F );
    ui.layout( painter );
    painter.colours.clear();
    ui.paint( painter );
    const gui::CodeStyle &style = ui.skin().code_style( "default" );
    const auto drawn = [&]( graphics::Color c ) {
        return std::ranges::any_of( painter.colours, [&]( graphics::Color d ) {
            return d.red == c.red && d.green == c.green && d.blue == c.blue;
        } );
    };
    CHECK( drawn( style.function ) && drawn( style.text ) && !drawn( style.string ) );

    // A language server's problem: marked in the gutter and underlined in its
    // colour; a tap on the mark says which line.
    const code::LspDiagnostic problem{
        .from = { 1, 0 }, .to = { 1, 2 }, .severity = 1, .message = "bad", .fixes = {}
    };
    view.set_caret( { 0, 0 } ); // nothing selected: no bar over the lines
    view.set_diagnostics( std::span( &problem, 1 ) );
    std::size_t tapped = 99;
    view.set_on_diagnostic( [&tapped]( code::CodeView &, std::size_t line ) { tapped = line; } );
    painter.colours.clear();
    ui.layout( painter );
    ui.paint( painter );
    static_cast<void>( ui.pointer( gui::PointerAction::down, 2.0F, 12.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, 2.0F, 12.0F ) );
    CHECK( tapped == 1 );
    // A problem with a fix: a plus beside its mark, two more fills of its colour.
    const auto errors_filled = [&] {
        return std::ranges::count_if( painter.fills, [&]( graphics::Color d ) {
            return d.red == style.error.red && d.green == style.error.green &&
                   d.blue == style.error.blue;
        } );
    };
    painter.fills.clear();
    ui.paint( painter );
    const auto without = errors_filled();
    code::LspDiagnostic fixable = problem;
    fixable.fixes.push_back( { .title = "insert ';'", .edits = {}, .preferred = true } );
    view.set_diagnostics( std::span( &fixable, 1 ) );
    ui.layout( painter );
    painter.fills.clear();
    ui.paint( painter );
    CHECK( errors_filled() == without + 2 );
    view.set_diagnostics( std::span( &problem, 1 ) );

    // A debugger's marks: breakpoints kept sorted, once each, drawn on their
    // colour; the stopped line's band drawn; a gutter tap off a problem's
    // line says its line, on one still goes to the problem.
    const std::array<std::uint32_t, 3> marks{ 2, 0, 2 };
    view.set_breakpoints( marks );
    CHECK( view.breakpoints().size() == 2 && view.breakpoints()[0] == 0 &&
           view.breakpoints()[1] == 2 );
    view.set_execution_line( 2 );
    painter.colours.clear();
    painter.fills.clear();
    ui.layout( painter );
    ui.paint( painter );
    const auto filled = [&]( graphics::Color c ) {
        return std::ranges::any_of( painter.fills, [&]( graphics::Color d ) {
            return d.red == c.red && d.green == c.green && d.blue == c.blue && d.alpha == c.alpha;
        } );
    };
    CHECK( filled( style.breakpoint ) && filled( style.execution_line ) );
    CHECK( drawn( style.background ) ); // a marked line's number, on the mark
    std::size_t gutter_line = 99;
    view.set_on_gutter(
        [&gutter_line]( code::CodeView &, std::size_t line ) { gutter_line = line; } );
    tapped = 99;
    static_cast<void>( ui.pointer( gui::PointerAction::down, 2.0F, 20.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, 2.0F, 20.0F ) );
    CHECK( gutter_line == 2 && tapped == 99 );
    static_cast<void>( ui.pointer( gui::PointerAction::down, 2.0F, 12.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, 2.0F, 12.0F ) );
    CHECK( tapped == 1 && gutter_line == 2 );
    view.set_breakpoints( {} );
    view.set_execution_line( code::CodeView::no_line );
    view.set_on_gutter( nullptr );

    view.set_model( &lines );
    CHECK( !view.editable() && !view.text_input( "q" ) );
    ui.layout( painter );

    // A pinch: the code drawn bigger as the fingers part, from the glyphs it
    // has, the line under them staying under them; at the end, the font made
    // again at the new size, and told.
    float kept = 0.0F;
    view.set_on_zoom( [&kept]( float size ) { kept = size; } );
    view.set_scroll( 0.0F, 80.0F );                                         // line 10 at the top
    CHECK( view.pinch( { gui::PinchPhase::begin, 1.0F, 100.0F, 40.0F } ) ); // line 15 under them
    CHECK( view.pinch( { gui::PinchPhase::change, 1.5F, 100.0F, 40.0F } ) );
    CHECK( view.zoom() == 1.5F && view.line_height() == 12.0F && glyphs.pixels == 20 );
    CHECK( ( view.scroll_y() + 40.0F ) / view.line_height() == 15.0F );
    CHECK( view.pinch( { gui::PinchPhase::change, 2.0F, 100.0F, 40.0F } ) );
    CHECK( view.pinch( { gui::PinchPhase::end, 2.0F, 100.0F, 40.0F } ) );
    ui.layout( painter );
    CHECK( kept == 20.0F && view.font_size() == 20.0F && glyphs.pixels == 40 );
    CHECK( view.zoom() == 1.0F && view.line_height() == 16.0F );
    CHECK( ( view.scroll_y() + 40.0F ) / view.line_height() == 15.0F );
    // Never past the most: a pinch far apart stops there.
    CHECK( view.pinch( { gui::PinchPhase::begin, 1.0F, 100.0F, 40.0F } ) );
    CHECK( view.pinch( { gui::PinchPhase::change, 100.0F, 100.0F, 40.0F } ) );
    CHECK( view.zoom() * view.font_size() == code::CodeView::most_font );
}

} // namespace

void idle()
{
    // The idle check: the Code screen with nothing changing draws nothing
    // and asks for no frame, so the loop sleeps. A C++ file, lexed, with a
    // problem marked and the caret placed by a tap, wrapped and not.
    std::string text;
    for( int i = 0; i < 2'000; ++i ) {
        text += "int f" + std::to_string( i ) +
                "( int x ) { return x * 2; } // a comment long enough to wrap in a view 400 wide, "
                "at four a cell\n";
    }
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    Glyphs glyphs;
    Recording painter;
    gui::Ui ui( 400.0F, 320.0F );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_text( &edit );
    view.set_language( code::Language::cpp );
    const code::LspDiagnostic problem{
        .from = { 3, 0 }, .to = { 3, 3 }, .severity = 2, .message = "w", .fixes = {}
    };
    view.set_diagnostics( std::span( &problem, 1 ) );
    ui.set_content( std::move( made ) );
    ui.layout( painter );
    static_cast<void>( ui.sign( painter ) );
    static_cast<void>( ui.pointer( gui::PointerAction::down, 60.0F, 28.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, 60.0F, 28.0F ) );

    // One frame as the Stage makes it; true when it drew anything.
    const auto drawn = [&] {
        ui.update( 1.0 / 60.0 );
        ui.layout( painter );
        const gui::Rectangle changed = ui.sign( painter );
        return changed.width > 0.0F && changed.height > 0.0F;
    };
    const auto asks = [&] {
        return ui.frame_due() != std::chrono::steady_clock::time_point::max();
    };
    // Settled within a few frames (a tap's long-press timer runs out), then
    // a still second: no frame drawn, none asked for.
    const auto still_second = [&] {
        for( int i = 0; i < 60 && ( drawn() || asks() ); ++i ) {
        }
        int frames = 0;
        for( int i = 0; i < 60; ++i ) {
            frames += drawn() ? 1 : 0;
        }
        return frames == 0 && !asks();
    };
    CHECK( still_second() );
    view.set_wrap( true );
    CHECK( drawn() );
    CHECK( still_second() );
    // A key typed: drawn, then still again.
    CHECK( view.text_input( "q" ) );
    CHECK( drawn() );
    CHECK( still_second() );
}

void sink_selection()
{
    // With a key sink (Vim keys) the selection is the editor's: a finger on
    // where a handle would be does not move it (no handles are drawn).
    const std::string text = "abcdefgh\nijkl\n";
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    struct Sink final : code::KeySink
    {
            int taps = 0;
            bool key( app::Key, app::KeyModifiers ) override { return true; }
            bool text( std::string_view, app::KeyModifiers ) override { return true; }
            void tapped( gui::TextPosition ) override { ++taps; }
            bool cut() override
            {
                ++cuts;
                return true;
            }
            void selected( gui::TextPosition from, gui::TextPosition to ) override
            {
                ++selections;
                said = { from, to };
            }
            int cuts = 0;
            int selections = 0;
            std::pair<gui::TextPosition, gui::TextPosition> said{};
    } sink;

    Glyphs glyphs;
    gui::Ui ui( 400.0F, 320.0F );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_text( &edit );
    view.set_key_sink( &sink );
    ui.set_content( std::move( made ) );
    Recording painter;
    ui.layout( painter );
    view.show_cursor( { 0, 4 }, gui::TextPosition{ 0, 0 } );
    ui.layout( painter );
    const float x = view.gutter_width() + ( 4.0F * 4.0F );
    const float y = 8.0F + 4.0F; // under the line, where the caret's handle would be
    static_cast<void>( ui.pointer( gui::PointerAction::down, x, y ) );
    static_cast<void>( ui.pointer( gui::PointerAction::move, x + 30.0F, y + 20.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, x + 30.0F, y + 20.0F ) );
    CHECK( ( view.caret() == gui::TextPosition{ 0, 4 } ) &&
           ( view.anchor() == gui::TextPosition{ 0, 0 } ) && sink.taps == 0 );

    // Cut: the selection to the clipboard, and out of the text by the
    // editor's own delete, not the view's.
    Clipboard clipboard;
    view.set_clipboard( &clipboard );
    CHECK( view.cut() && clipboard.held == "abcd" && sink.cuts == 1 &&
           edit.line( 0 ) == "abcdefgh" );

    // A long press selects with a sink too (help, where no keyboard comes):
    // the word, made the editor's when the finger lets go, the bar over it.
    // The editor's cursor told back keeps it; one with no selection (on its
    // way to visual mode) hides the bar until the selection comes back.
    view.show_cursor( { 1, 0 }, std::nullopt );
    ui.layout( painter );
    const float word_x = view.gutter_width() + ( 2.5F * 4.0F );
    static_cast<void>( ui.pointer( gui::PointerAction::down, word_x, 4.0F ) );
    view.act( 0.6 );
    CHECK( view.selected_text() == "abcdefgh" && sink.selections == 0 );
    static_cast<void>( ui.pointer( gui::PointerAction::up, word_x, 4.0F ) );
    ui.layout( painter );
    CHECK( sink.selections == 1 && ( sink.said.first == gui::TextPosition{ 0, 0 } ) &&
           ( sink.said.second == gui::TextPosition{ 0, 8 } ) && view.bar_shown() &&
           sink.taps == 0 );
    view.show_cursor( { 0, 0 }, std::nullopt );
    CHECK( !view.bar_shown() );
    view.show_cursor( { 0, 8 }, gui::TextPosition{ 0, 0 } );
    CHECK( view.bar_shown() && view.selected_text() == "abcdefgh" );
    // Copy: to the clipboard, and the editor's selection ends at its start.
    CHECK( view.copy() && clipboard.held == "abcdefgh" && sink.selections == 2 &&
           ( sink.said.first == gui::TextPosition{ 0, 0 } ) &&
           ( sink.said.second == gui::TextPosition{ 0, 0 } ) );
    // Select all, then a tap: the selection ends there, no link followed.
    view.select_all();
    CHECK( sink.selections == 3 && ( sink.said.second == gui::TextPosition{ 2, 0 } ) );
    view.show_cursor( { 2, 0 }, gui::TextPosition{ 0, 0 } );
    ui.layout( painter );
    const float away_x = view.gutter_width() + 80.0F; // clear of both handles
    static_cast<void>( ui.pointer( gui::PointerAction::down, away_x, 14.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, away_x, 14.0F ) );
    CHECK( sink.selections == 4 && sink.said.first == sink.said.second && sink.taps == 0 &&
           !view.bar_shown() );
    // Not a touch selection any more: the next tap is the editor's.
    static_cast<void>( ui.pointer( gui::PointerAction::down, away_x, 14.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, away_x, 14.0F ) );
    CHECK( sink.taps == 1 && sink.selections == 4 );
}

void keyboard_on_tap()
{
    // The soft keyboard: a finger down (the start of a scroll) brings none, a
    // scroll none, a tap on the text one; a sink that types nothing there (a
    // help page's link, a list's entry) none, its tap still the sink's.
    struct Service final : app::TextInputService
    {
            bool on = false;
            bool shown = false;
            void start( const app::TextInputRequest &request ) override
            {
                on = true;
                shown = request.keyboard;
            }
            void update_area( const app::TextInputArea & ) override {}
            void stop() override { on = shown = false; }
            [[nodiscard]] bool active() const noexcept override { return on; }
            void show_keyboard( bool up ) override { shown = up; }
            [[nodiscard]] bool keyboard_shown() const noexcept override { return shown; }
    };
    struct Sink final : code::KeySink
    {
            int taps = 0;
            bool typed = false;
            bool key( app::Key, app::KeyModifiers ) override { return true; }
            bool text( std::string_view, app::KeyModifiers ) override { return true; }
            void tapped( gui::TextPosition ) override { ++taps; }
            [[nodiscard]] bool keyboard_on_tap() const noexcept override { return typed; }
            bool cut() override { return false; }
            void selected( gui::TextPosition, gui::TextPosition ) override {}
    };
    std::string text;
    for( int i = 0; i < 200; ++i ) {
        text += "line " + std::to_string( i ) + "\n";
    }
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    Glyphs glyphs;
    Service keyboard;
    gui::Ui ui( 400.0F, 320.0F );
    ui.set_text_input_service( &keyboard );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_text( &edit );
    ui.set_content( std::move( made ) );
    Recording painter;
    ui.layout( painter );
    const float x = view.gutter_width() + 20.0F;
    static_cast<void>( ui.pointer( gui::PointerAction::down, x, 200.0F ) );
    CHECK( keyboard.on && !keyboard.shown ); // text taken, no keyboard yet
    static_cast<void>( ui.pointer( gui::PointerAction::move, x, 100.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, x, 100.0F ) );
    CHECK( !keyboard.shown && view.scroll_y() > 0.0F ); // a scroll: none
    static_cast<void>( ui.pointer( gui::PointerAction::down, x, 50.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, x, 50.0F ) );
    CHECK( keyboard.shown ); // a tap: up

    keyboard.shown = false; // put away (back)
    Sink sink;
    view.set_key_sink( &sink );
    static_cast<void>( ui.pointer( gui::PointerAction::down, x, 50.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, x, 50.0F ) );
    CHECK( !keyboard.shown && sink.taps == 1 ); // a link: followed, no keyboard
    sink.typed = true;
    static_cast<void>( ui.pointer( gui::PointerAction::down, x, 50.0F ) );
    static_cast<void>( ui.pointer( gui::PointerAction::up, x, 50.0F ) );
    CHECK( keyboard.shown && sink.taps == 2 );
}

void revealed()
{
    // The caret brought into view across as well as down: on a long line,
    // with a few cells beside it; back at the line's start, scrolled back.
    const std::string text = std::string( 300, 'a' ) + "\nb\n";
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );

    Glyphs glyphs;
    gui::Ui ui( 400.0F, 320.0F );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_text( &edit );
    ui.set_content( std::move( made ) );
    Recording painter;
    ui.layout( painter );
    const float text_width = view.width() - view.gutter_width();
    const auto in_view = [&]( std::size_t column ) {
        const float at = ( static_cast<float>( column ) * 4.0F ) - view.scroll_x();
        return at >= 0.0F && at + 4.0F <= text_width;
    };
    CHECK( view.scroll_x() == 0.0F && !in_view( 250 ) );

    view.set_caret( { 0, 250 } );
    ui.layout( painter );
    CHECK( view.scroll_x() > 0.0F && in_view( 250 ) && in_view( 254 ) );
    CHECK( view.key_down( app::Key::end ) );
    ui.layout( painter );
    CHECK( ( view.caret() == gui::TextPosition{ 0, 300 } ) && in_view( 300 ) );
    CHECK( view.key_down( app::Key::home ) );
    ui.layout( painter );
    CHECK( view.scroll_x() == 0.0F );
    // Down onto a short line: back to its start.
    view.set_caret( { 0, 280 } );
    ui.layout( painter );
    view.set_caret( { 1, 1 } );
    ui.layout( painter );
    CHECK( view.scroll_x() == 0.0F && in_view( 1 ) );
}

/// A paint's glyph colours, to compare.
std::vector<std::array<float, 4>> colours_of( const Recording &painter )
{
    std::vector<std::array<float, 4>> out;
    for( const graphics::Color &c : painter.colours ) {
        out.push_back( { c.red, c.green, c.blue, c.alpha } );
    }
    return out;
}

/// What a new view of `text`, scrolled to `y`, paints: lexed from nothing.
std::vector<std::array<float, 4>> fresh_colours( const code::EditText &text, float y )
{
    Glyphs glyphs;
    gui::Ui ui( 400.0F, 320.0F );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_model( &text );
    view.set_language( code::Language::cpp );
    ui.set_content( std::move( made ) );
    Recording painter;
    ui.layout( painter );
    view.set_scroll( 0.0F, y );
    ui.paint( painter );
    return colours_of( painter );
}

void far_comment()
{
    // A comment opened far above the view (past the 200 lines once lexed
    // for it): the lines in view drawn in it, as they are near the top.
    std::string text = "/*\n";
    for( int i = 0; i < 1'000; ++i ) {
        text += "x = 1;\n";
    }
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );

    Glyphs glyphs;
    gui::Ui ui( 400.0F, 320.0F );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_model( &edit );
    view.set_language( code::Language::cpp );
    ui.set_content( std::move( made ) );
    Recording sizing;
    ui.layout( sizing );
    // The colours drawn with the view scrolled to `y`, each once.
    const auto colours_at = [&]( float y ) {
        view.set_scroll( 0.0F, y );
        Recording painter;
        ui.paint( painter );
        const auto all = colours_of( painter );
        return std::set<std::array<float, 4>>( all.begin(), all.end() );
    };
    const auto near = colours_at( 80.0F );   // lines 10 to 50: the comment and the numbers
    CHECK( colours_at( 7'000.0F ) == near ); // lines 875 to 915

    // Typed in, in view: still in the comment; the lines above it as they were.
    const std::uint64_t before = edit.version();
    static_cast<void>( edit.insert( { 900, 0 }, "y" ) );
    CHECK( edit.unchanged_lines( before ) == 900 );
    CHECK( edit.unchanged_lines( edit.version() ) == edit.line_count() );
    CHECK( colours_at( 7'000.0F ) == near );

    // Closed above the view: code again.
    static_cast<void>( edit.insert( { 500, 0 }, "*/" ) );
    CHECK( colours_at( 7'000.0F ) != near );
    CHECK( colours_at( 80.0F ) == near );
}

void lexed_view()
{
    // The lines in view lexed once and kept: their colours as a new view's
    // after an edit above them, after a scroll down (only the new lines
    // lexed), and after the edit is undone.
    std::string text;
    for( int i = 0; i < 300; ++i ) {
        text += "x = 1;\n";
    }
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );

    Glyphs glyphs;
    gui::Ui ui( 400.0F, 320.0F );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_model( &edit );
    view.set_language( code::Language::cpp );
    ui.set_content( std::move( made ) );
    Recording sizing;
    ui.layout( sizing );
    const auto painted = [&] {
        Recording painter;
        ui.paint( painter );
        return colours_of( painter );
    };

    const auto plain = painted();
    CHECK( !plain.empty() && plain == fresh_colours( edit, 0.0F ) );
    CHECK( painted() == plain );

    // A comment opened at the top: what follows it changes colour.
    static_cast<void>( edit.insert( { 0, 0 }, "/*" ) );
    const auto opened = painted();
    CHECK( opened != plain && opened == fresh_colours( edit, 0.0F ) );
    for( const float y : { 80.0F, 88.0F, 600.0F, 300.0F } ) {
        view.set_scroll( 0.0F, y );
        CHECK( painted() == fresh_colours( edit, y ) );
    }
    // Closed again further down: the lines after it back to code.
    static_cast<void>( edit.insert( { 60, 0 }, "*/" ) );
    view.set_scroll( 0.0F, 400.0F );
    CHECK( painted() == fresh_colours( edit, 400.0F ) );
    view.set_scroll( 0.0F, 440.0F );
    CHECK( painted() == fresh_colours( edit, 440.0F ) );

    // Undone: the text's colours back.
    static_cast<void>( edit.undo() );
    static_cast<void>( edit.undo() );
    view.set_scroll( 0.0F, 0.0F );
    CHECK( painted() == plain );
}

/// What a finger scrolling and a letter typed allocate: nothing, once the
/// lines were shown and the line typed in (sqIDE's Code made up to 22
/// allocations a frame as it scrolled, 8 a letter; 2026-12-30).
void quiet()
{
    std::string text;
    for( int i = 0; i < 400; ++i ) {
        text += std::format( "const int value_{} = compute( {}, \"text\" ); // a note\n", i, i );
    }
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    Glyphs glyphs;
    gui::Ui ui( 400.0F, 320.0F );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_text( &edit );
    view.set_language( code::Language::cpp );
    ui.set_content( std::move( made ) );
    Recording painter;
    ui.layout( painter );
    const auto drawn = [&] {
        painter.fills.clear();
        painter.fill_rects.clear();
        painter.colours.clear();
        ui.update( 0.016 );
        ui.paint( painter );
    };
    const auto scrolled = [&] {
        for( const float step : { -9.0F, 9.0F } ) {
            float y = step < 0.0F ? 300.0F : 20.0F;
            static_cast<void>( ui.pointer( gui::PointerAction::down, 100.0F, y ) );
            for( int i = 0; i < 30; ++i ) {
                y += step;
                static_cast<void>( ui.pointer( gui::PointerAction::move, 100.0F, y ) );
                drawn();
            }
            static_cast<void>( ui.pointer( gui::PointerAction::up, 100.0F, y ) );
        }
    };
    const auto typed = [&] {
        for( int i = 0; i < 20; ++i ) {
            CHECK( view.text_input( "e" ) );
            drawn();
        }
        for( int i = 0; i < 20; ++i ) {
            CHECK( view.key_down( app::Key::backspace ) );
            drawn();
        }
    };
    const auto allocations = [&]( const auto &act ) {
        act();
        act();
        dev::frame_begin();
        act();
        return dev::frame_end().count;
    };
    CHECK( allocations( scrolled ) == 0 );
    view.set_caret( { 12, 5 } );
    // Forty keys: at most the undo steps' own room, grown.
    CHECK( allocations( typed ) <= 1 );
    CHECK( edit.line( 12 ).starts_with( "const int value_12 =" ) );
}

/// A diff and git's porcelain read: whole lines in colours every look has; a
/// branch, its upstream, each kind of change; commits.
void git_read()
{
    using code::Language;
    using std::string_view_literals::operator""sv;
    code::LexState open{};
    CHECK( code::language_for( "fix.patch" ) == Language::diff );
    CHECK( same( kinds( Language::diff, "--- a/x", open ), "ttttttt" ) );
    CHECK( same( kinds( Language::diff, "@@ -1 +1 @@ f", open ), "kkkkkkkkkkk.." ) );
    CHECK( same( kinds( Language::diff, "-old", open ), "pppp" ) );
    CHECK( same( kinds( Language::diff, "+new", open ), "ssss" ) );
    CHECK( same( kinds( Language::diff, " same", open ), "....." ) );
    CHECK( same( kinds( Language::diff, "\\ No", open ), "cccc" ) && !open.carried() );

    // A grammar: the rule a line defines, literals, sets, classes, captures, comments.
    CHECK( code::language_for( "grammars/cpp.peg" ) == Language::peg );
    CHECK( same( kinds( Language::peg, "name <- 'a' [^b] %s -- x", open ),
                 "ffff.kk.sss.nnnn.tt.cccc" ) );
    CHECK( same( kinds( Language::peg, "{:d: [^(]* :} =d", open ), "tttt.nnnn..tt.kk" ) );
    CHECK(
        same( kinds( Language::peg, "s <- []a] / [--x] rule", open ), "f.kk.nnnn...nnnnn....." ) );
    CHECK( same( kinds( Language::peg, "  / '\\' . -- not an escape", open ),
                 "....sss...cccccccccccccccc" ) &&
           !open.carried() );

    const std::string_view status =
        "# branch.oid 1234abcd\0# branch.head main\0# branch.upstream origin/main\0"
        "# branch.ab +2 -1\0"
        "1 .M N... 100644 100644 100644 aaa bbb src/a file.cpp\0"
        "2 R. N... 100644 100644 100644 aaa bbb R100 new.cpp\0old.cpp\0"
        "u UU N... 100644 100644 100644 100644 aaa bbb ccc both.cpp\0"
        "? notes.txt\0"
        "x unknown\0"sv;
    const code::GitStatus read = code::read_git_status( status );
    CHECK( read.branch == "main" && read.upstream == "origin/main" && read.commit == "1234abcd" );
    CHECK( read.ahead == 2 && read.behind == 1 && read.changes.size() == 4 );
    CHECK( read.changes[0].path == "src/a file.cpp" && read.changes[0].staged == '.' &&
           read.changes[0].unstaged == 'M' &&
           read.changes[0].kind == code::GitChangeKind::changed );
    CHECK( read.changes[1].path == "new.cpp" && read.changes[1].from == "old.cpp" &&
           read.changes[1].staged == 'R' && read.changes[1].kind == code::GitChangeKind::renamed );
    CHECK( read.changes[2].path == "both.cpp" &&
           read.changes[2].kind == code::GitChangeKind::unmerged );
    CHECK( read.changes[3].path == "notes.txt" &&
           read.changes[3].kind == code::GitChangeKind::untracked );
    const code::GitStatus fresh =
        code::read_git_status( "# branch.oid (initial)\0# branch.head (detached)\0"sv );
    CHECK( fresh.commit.empty() && fresh.branch.empty() && fresh.changes.empty() );
    CHECK( code::read_git_status( "" ).changes.empty() );

    const std::vector<code::GitCommit> log = code::read_git_log( "abc123\x1f"
                                                                 "abc\x1f"
                                                                 "Jo Doe\x1f"
                                                                 "1700000000\x1f"
                                                                 "Fix: the save\x1e\n"
                                                                 "def456\x1f"
                                                                 "def\x1f"
                                                                 "Al\x1f"
                                                                 "1600000000\x1f"
                                                                 "First\x1e\n" );
    CHECK( log.size() == 2 && log[0].hash == "abc123" && log[0].short_hash == "abc" );
    CHECK( log[0].author == "Jo Doe" && log[0].time == 1700000000 &&
           log[0].subject == "Fix: the save" );
    CHECK( log[1].subject == "First" && code::read_git_log( "" ).empty() );
}

void snippets()
{
    // clangd's for loop: its text, and its stops in Jesse's order (counter,
    // condition, increment, then the block).
    const code::Snippet loop = code::parse_snippet(
        "for (${1:init-statement}; ${2:condition}; ${3:inc-expression}) {\n$0\n}" );
    CHECK( loop.text == "for (init-statement; condition; inc-expression) {\n\n}" );
    CHECK( loop.stops.size() == 4 &&
           loop.first_line() == "for (init-statement; condition; inc-expression) {" );
    const auto stop_text = [&]( const code::Snippet &s, std::size_t k ) {
        return std::string_view( s.text ).substr( s.stops[k].begin,
                                                  s.stops[k].end - s.stops[k].begin );
    };
    CHECK( loop.stops[0].number == 1 && stop_text( loop, 0 ) == "init-statement" );
    CHECK( loop.stops[1].number == 2 && stop_text( loop, 1 ) == "condition" );
    CHECK( loop.stops[2].number == 3 && stop_text( loop, 2 ) == "inc-expression" );
    CHECK( loop.stops[3].number == 0 && loop.stops[3].begin == loop.text.find( "\n" ) + 1 );
    // A call's arguments; no $0: it ends at the text's end.
    const code::Snippet call =
        code::parse_snippet( "std::for_each(${1:IIter}, ${2:IIter}, ${3:Funct})" );
    CHECK( call.text == "std::for_each(IIter, IIter, Funct)" && call.stops.size() == 4 &&
           call.stops[3].number == 0 && call.stops[3].begin == call.text.size() );
    // Nested placeholders, mirrors (in the text's order), choices, variables,
    // escapes, and what is not well formed kept as text.
    const code::Snippet nested =
        code::parse_snippet( "${1:a ${2:b}} $1 ${3|x,y|} $TM_FILENAME${V:d} \\$ \\} $ ${9" );
    CHECK( nested.text == "a b  x d $ } $ ${9" );
    CHECK( nested.stops.size() == 5 && nested.stops[0].number == 1 && nested.stops[1].number == 1 &&
           stop_text( nested, 0 ) == "a b" && nested.stops[1].begin == 4 &&
           nested.stops[2].number == 2 && stop_text( nested, 2 ) == "b" &&
           nested.stops[3].number == 3 && stop_text( nested, 3 ) == "x" );
    // Shaped: a block's lines indented a level, its brace on its own line for
    // Allman; placeholders, escapes and stops untouched.
    const std::string_view raw = "for (${1:i}; ${2:c}; ${3:n}) {\n$0\n}";
    CHECK( code::shape_snippet( raw, {} ) == "for (${1:i}; ${2:c}; ${3:n}) {\n    $0\n}" );
    CHECK( code::shape_snippet( raw, { .braces = code::BraceStyle::allman, .indent = "\t" } ) ==
           "for (${1:i}; ${2:c}; ${3:n})\n{\n\t$0\n}" );
    CHECK( code::shape_snippet( "if (${1:x}) {\n  while (${2:y}) {\n$0\n  }\n}",
                                { .braces = code::BraceStyle::allman, .indent = "  " } ) ==
           "if (${1:x})\n{\n  while (${2:y})\n  {\n    $0\n  }\n}" );
    CHECK( code::shape_snippet( "${1:{statements\\}} \\{", {} ) == "${1:{statements\\}} \\{" );
    CHECK( code::parse_snippet( code::shape_snippet( raw, {} ) ).stops.size() == 4 );
    // A project's brace style, from its .clang-format.
    CHECK( code::brace_style_of( "BasedOnStyle: LLVM\nBreakBeforeBraces: Allman  # mine\n" ) ==
           code::BraceStyle::allman );
    CHECK( code::brace_style_of( "BreakBeforeBraces: Attach\nBasedOnStyle: GNU\n" ) ==
           code::BraceStyle::attach );
    CHECK( code::brace_style_of( "BasedOnStyle: 'Microsoft'\n" ) == code::BraceStyle::allman );
    CHECK( code::brace_style_of( "BraceWrapping:\n  BreakBeforeBraces: Allman\n" ) ==
           code::BraceStyle::attach ); // nested: another key's
    CHECK( code::brace_style_of( "" ) == code::BraceStyle::attach );
    // A VS Code snippet file: a form for each prefix, a body's lines joined.
    std::string why;
    const std::vector<code::SnippetForm> forms = code::read_snippet_file(
        R"({"For loop": {"prefix": ["fori", "fo"], "body": ["for (int ${1:i} = 0; $1 < ${2:n}; ++$1) {", "\t$0", "}"],
            "description": "an index loop"},
            "Main": {"prefix": "main", "body": "int main() {\n\t$0\n}"},
            "No prefix": {"body": "x"}, "No body": {"prefix": "y"}})",
        why );
    CHECK( forms.size() == 3 && why.empty() );
    CHECK( forms[0].name == "For loop" && forms[0].prefix == "fori" && forms[1].prefix == "fo" &&
           forms[0].body == "for (int ${1:i} = 0; $1 < ${2:n}; ++$1) {\n\t$0\n}" &&
           forms[0].description == "an index loop" );
    CHECK( forms[2].prefix == "main" && forms[2].description.empty() );
    CHECK( code::read_snippet_file( "[1]", why ).empty() && !why.empty() );
    CHECK( code::read_snippet_file( "{", why ).empty() && why == "not JSON" );
}

void snippet_stops()
{
    // Marks: kept through edits before them; a start stays and an end
    // moves on when text goes in exactly at them.
    {
        const std::string text = "abc\ndef\n";
        auto file = std::make_unique<code::MappedText>( held( text ) );
        file->wait();
        code::EditText edit( std::move( file ) );
        const std::size_t start = edit.add_mark( { 1, 1 } );
        const std::size_t end = edit.add_mark( { 1, 1 }, true );
        const std::size_t later = edit.add_mark( { 1, 2 } );
        static_cast<void>( edit.insert( { 1, 1 }, "XY" ) );
        CHECK( ( edit.mark( start ) == gui::TextPosition{ 1, 1 } ) &&
               ( edit.mark( end ) == gui::TextPosition{ 1, 3 } ) &&
               ( edit.mark( later ) == gui::TextPosition{ 1, 4 } ) );
        static_cast<void>( edit.insert( { 0, 0 }, "a\nb" ) ); // a line more above
        CHECK( ( edit.mark( later ) == gui::TextPosition{ 2, 4 } ) );
        edit.erase( { 2, 0 }, { 2, 3 } ); // around `end`: taken to the edit's start
        CHECK( ( edit.mark( end ) == gui::TextPosition{ 2, 0 } ) &&
               ( edit.mark( later ) == gui::TextPosition{ 2, 1 } ) );
        edit.clear_marks();
        CHECK( ( edit.mark( later ) == gui::TextPosition{} ) );
    }
    // A form put in without a key sink: clangd's for loop, its stops visited
    // with Alt+l and Alt+h, typing filling each, the block last.
    const std::string text = "int main() {\n    fo\n}\n";
    auto file = std::make_unique<code::MappedText>( held( text ) );
    file->wait();
    code::EditText edit( std::move( file ) );
    code::CodeView view;
    view.set_text( &edit );
    view.set_caret( { 1, 6 } );
    const code::Snippet loop = code::parse_snippet( code::shape_snippet(
        "for (${1:init-statement}; ${2:condition}; ${3:inc-expression}) {\n$0\n}", {} ) );
    CHECK( view.put_snippet( loop, 2 ) && view.snippet_active() );
    CHECK( edit.line( 1 ) == "    for (init-statement; condition; inc-expression) {" &&
           edit.line( 2 ) == "        " && edit.line( 3 ) == "    }" );
    CHECK( view.selected_text() == "init-statement" );
    CHECK( view.text_input( "i = 0" ) && view.key_text( "l", { .alt = true } ) );
    CHECK( view.selected_text() == "condition" );
    CHECK( view.text_input( "i < n" ) && view.key_text( "l", { .alt = true } ) );
    CHECK( view.selected_text() == "inc-expression" );
    CHECK( view.text_input( "++i" ) && view.key_text( "h", { .alt = true } ) );
    CHECK( view.selected_text() == "i < n" ); // back: the stop as it was filled
    CHECK( view.key_text( "l", { .alt = true } ) && view.selected_text() == "++i" );
    CHECK( view.key_text( "l", { .alt = true } ) && !view.snippet_active() ); // the block: done
    CHECK( ( view.caret() == gui::TextPosition{ 2, 8 } ) && !view.has_selection() );
    CHECK( view.text_input( "go;" ) );
    CHECK( edit.line( 1 ) == "    for (i = 0; i < n; ++i) {" && edit.line( 2 ) == "        go;" &&
           edit.line( 3 ) == "    }" );
    // Alt+l with no form open: not taken (a key sink, or nothing, has it).
    CHECK( !view.key_text( "l", { .alt = true } ) );
    // Escape leaves a form where it is.
    view.set_caret( { 2, 11 } );
    CHECK( view.put_snippet( code::parse_snippet( "f(${1:a}, ${2:b})" ), 0 ) &&
           view.selected_text() == "a" );
    CHECK( view.key_down( app::Key::escape ) && !view.snippet_active() );
    CHECK( edit.line( 2 ) == "        go;f(a, b)" );
}

int main()
{
    snippets();
    snippet_stops();
    mapped();
    ram();
    edited();
    mirrored();
    typing_steps();
    lexed();
    language_server();
    debug_adapter();
    replaced_all();
    typed_line_ends();
    words_and_indent();
    auto_close();
    indent_tabs();
    wrapped();
    depths();
    wide_characters();
    view();
    idle();
    sink_selection();
    keyboard_on_tap();
    revealed();
    lexed_view();
    far_comment();
    quiet();
    cut_short();
    build_output();
    git_read();
    std::puts( "code_test: ok" );
    return 0;
}
