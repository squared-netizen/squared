// NvimMode against a real `nvim --embed --clean` (skipped when there is no
// nvim on PATH): a file's lines mirrored as nvim edits them (dd, an insert,
// undo), the cursor and the caret's shape as the mode changes, visual mode's
// selection (a character of more than one byte whole), a tap moving nvim's
// cursor, a write marking the text saved, and a buffer not shown mirrored
// and marked saved through the app's set_text_for, and the command line:
// completions, a line run as typed after ':', the app's own Ex commands;
// nvim's writes told (an undo back to the file's text is not one), a moved
// file's buffer that keeps its edits and writes the new file, and buffers
// closed: written first, one that cannot be stays, or dropped.

#include <stdio.h>

import sq.code;
import sq.data;
import sq.files;
import sq.font;
import sq.graphics;
import sq.gui;
import sq.nvim;
import sq.app;
import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "nvim_mode_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );         \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using namespace sq;

[[nodiscard]] bool nvim_on_path()
{
    const char *path = std::getenv( "PATH" );
    std::string_view rest = path != nullptr ? path : "";
    while( !rest.empty() ) {
        const std::size_t colon = std::min( rest.find( ':' ), rest.size() );
        std::error_code error;
        if( std::filesystem::exists( std::filesystem::path( rest.substr( 0, colon ) ) / "nvim",
                                     error ) ) {
            return true;
        }
        rest.remove_prefix( std::min( colon + 1, rest.size() ) );
    }
    return false;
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

/// Polls until `done`, for up to five seconds.
template<typename Done>
bool until( code::NvimMode &mode, code::CodeView &view, Done done )
{
    for( int i = 0; i < 500; ++i ) {
        mode.poll( view );
        if( done() ) {
            return true;
        }
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
    }
    return false;
}

/// Cells 4 by 8 units at a density of 2 and a size of 10 (as code_test's).
class Glyphs final : public code::CodeGlyphs
{
    public:
        std::uint16_t pixels = 0;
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

/// Draws nothing.
class Quiet final : public gui::Painter
{
    public:
        [[nodiscard]] gui::Size measure_text( std::string_view text ) override
        {
            return { 8.0F * static_cast<float>( text.size() ), 16.0F };
        }
        void fill_rectangle( const gui::Rectangle &, graphics::Color ) override {}
        void stroke_rectangle( const gui::Rectangle &, graphics::Color, float ) override {}
        void draw_region( const graphics::TextureRegion &, const gui::Rectangle &,
                          graphics::Color ) override
        {}
        void draw_text( std::string_view, float, float, graphics::Color ) override {}
        void push_clip( const gui::Rectangle & ) override {}
        void pop_clip() override {}
};

/// Whether `error`, in v:errmsg after `line` was typed, is what nvim says of
/// it anywhere: the one window has no other to leave its screen to, and a
/// help tag is found from a help buffer alone. And netrw unmaps keys it may
/// not have mapped, silenced (:sil! nunmap): nobody is shown it.
[[nodiscard]] bool expected( std::string_view line, std::string_view error )
{
    if( error.starts_with( "E31:" ) ) {
        return true;
    }
    if( line == "close" || line == "hide" || line == "pclose" ) {
        return error.starts_with( "E444:" );
    }
    return line == "tag help.txt" && error.starts_with( "E426:" );
}

/// `lua`'s answer, asked of `mode` until `done` takes it (five seconds at most).
template<typename Done>
bool asked( code::NvimMode &mode, code::CodeView &view, gui::Ui &ui, Quiet &painter,
            std::string_view lua, Done done )
{
    std::optional<std::uint32_t> id;
    for( int i = 0; i < 500; ++i ) {
        mode.poll( view );
        ui.layout( painter );
        if( !id ) {
            id = mode.evaluate( lua );
        }
        if( std::optional<data::JsonValue> value = mode.answer( *id ) ) {
            id.reset();
            if( done( *value ) ) {
                return true;
            }
        }
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
    }
    return false;
}

[[nodiscard]] std::int64_t number( const data::JsonValue &value, std::size_t at )
{
    const data::JsonValue::Array *list = value.array_if();
    if( list == nullptr || at >= list->size() ) {
        return -1;
    }
    if( const std::int64_t *n = ( *list )[at].signed_integer_if() ) {
        return *n;
    }
    if( const std::uint64_t *n = ( *list )[at].unsigned_integer_if() ) {
        return static_cast<std::int64_t>( *n );
    }
    return -1;
}

/// The view's depth as nvim's folds, and nvim's folds as the view's: j steps
/// over a closed one, za opens it with no error, a tap on a marker opens
/// it in nvim, and All lines takes them away.
void folds( const std::filesystem::path &dir, files::PosixFileSystem &fs )
{
    const std::filesystem::path file = dir / "fold.cpp";
    {
        std::ofstream out( file );
        out << "int a() {\n    return 1;\n}\nint b() {\n    if (x) {\n        y();\n    }\n}\n";
    }
    files::MapResult mapped = fs.map( files::FileType::Absolute, file.string() );
    CHECK( mapped.has_value() );
    auto lines = std::make_unique<code::MappedText>( std::move( *mapped ) );
    lines->wait();
    code::EditText text( std::move( lines ) );
    code::CodeView view;
    view.set_text( &text );
    view.set_language( code::Language::cpp );
    // Depth 0: the two bodies, each after its first line.
    view.set_depth( 0 );
    CHECK( ( view.depth_folds() == std::vector<code::CodeView::Fold>{
                                       { .head = 0, .lines = 2 }, { .head = 3, .lines = 4 } } ) );

    code::NvimMode mode;
    code::NvimMode::Options options;
    options.arguments = { "--clean", "-n" };
    options.directory = dir.string();
    options.path = file.string();
    CHECK( mode.start( options, text ).has_value() );
    view.set_key_sink( &mode );
    CHECK( until( mode, view, [&] { return mode.grid().mode() == "normal"; } ) );
    // nvim's folds, made from the depth, told back: the view hides their runs.
    CHECK( until( mode, view,
                  [&] { return view.folds_told() && view.hidden( 1 ) && view.hidden( 7 ); } ) );
    CHECK( !view.hidden( 0 ) && view.hidden( 2 ) && !view.hidden( 3 ) && view.hidden( 4 ) );
    // j from the first fold's line: the next line shown, as on screen.
    CHECK( view.text_input( "j" ) );
    CHECK( until( mode, view, [&] { return view.caret().line == 3; } ) );
    // za there: open in nvim, so in the view, and nothing said (no E490).
    const std::uint32_t said = mode.grid().messages_version();
    CHECK( view.text_input( "za" ) );
    CHECK( until( mode, view, [&] { return !view.hidden( 4 ); } ) );
    CHECK( view.hidden( 1 ) );
    CHECK( mode.grid().messages_version() == said || mode.grid().messages().empty() );
    // zc closes it again (nvim's own, told back).
    CHECK( view.text_input( "zc" ) );
    CHECK( until( mode, view, [&] { return view.hidden( 4 ); } ) );
    // A tap on the first fold's marker: opened in nvim.
    view.open_fold( 0 );
    CHECK( until( mode, view, [&] { return !view.hidden( 1 ); } ) );
    CHECK( view.hidden( 4 ) );
    // All lines: nvim's folds removed, nothing hidden.
    view.set_depth( code::CodeView::all_depths );
    CHECK( until( mode, view, [&] { return !view.hidden( 4 ) && !view.hidden( 1 ); } ) );
    // Another sink: the view's own folds again.
    view.set_key_sink( nullptr );
    CHECK( !view.folds_told() );
    mode.stop();
}

/// A swap file's changes, recovered as nvim opens the file (Android ends
/// an app's nvim with it): the view shows nvim's lines, not the file's, so
/// what is seen is what a :w writes.
void recovered( const std::filesystem::path &dir, files::PosixFileSystem &fs )
{
    const std::string swaps = ( dir / "swaps" ).string();
    std::filesystem::create_directories( swaps );
    // A file an nvim changed, kept a swap file for and was killed over.
    const auto left = [&]( const std::filesystem::path &file ) {
        {
            std::ofstream out( file );
            out << "one\ntwo\n";
        }
        const std::string killed = "nvim --headless --clean --cmd 'set directory=" + swaps +
                                   "' -c 'call setline(1, \"changed\")' -c preserve -c "
                                   "'lua (vim.uv or vim.loop).kill(vim.fn.getpid(), 9)' " +
                                   file.string() + " >/dev/null 2>&1";
        static_cast<void>( std::system( killed.c_str() ) );
        files::MapResult mapped = fs.map( files::FileType::Absolute, file.string() );
        CHECK( mapped.has_value() );
        auto lines = std::make_unique<code::MappedText>( std::move( *mapped ) );
        lines->wait();
        return std::make_unique<code::EditText>( std::move( lines ) );
    };
    const std::filesystem::path file = dir / "kept.txt";
    std::unique_ptr<code::EditText> text = left( file );
    CHECK( text->line( 0 ) == "one" ); // the file's
    code::CodeView view;
    view.set_text( text.get() );
    code::NvimMode mode;
    code::NvimMode::Options options;
    options.arguments = { "--clean", "--cmd", "set directory=" + swaps, "--cmd",
                          "autocmd SwapExists * let v:swapchoice = 'r'" };
    options.directory = dir.string();
    options.path = file.string();
    CHECK( mode.start( options, *text ).has_value() );
    view.set_key_sink( &mode );
    CHECK( until( mode, view, [&] { return text->line( 0 ) == "changed"; } ) );
    CHECK( text->line( 1 ) == "two" && text->modified() );
    CHECK( text->line_count() == 3 && text->line( 2 ).empty() ); // its last newline kept
    // One opened later (:edit), recovered the same way.
    const std::filesystem::path other = dir / "other.txt";
    std::unique_ptr<code::EditText> later = left( other );
    view.set_text( later.get() );
    mode.follow( other.string(), *later );
    mode.show( other.string() );
    CHECK( until( mode, view, [&] { return later->line( 0 ) == "changed"; } ) );
    CHECK( later->line( 1 ) == "two" && later->modified() );
    // Told by the app (nvim-sqide), not as nvim's lines in the output.
    CHECK( mode.output().find( "swap file" ) == std::string_view::npos );
    mode.stop();
}

/// nvim's screen is the view's, one window at a time: a command that opens
/// one (:split, :copen, :new, :help) has it alone, :q shows the buffer
/// before, the page keys move as far as the view shows, the view follows
/// nvim's top line, and a touch scroll moves nvim's window, its cursor
/// brought inside.
void screen( const std::filesystem::path &dir, files::PosixFileSystem &fs )
{
    const std::filesystem::path file = dir / "long.txt";
    {
        std::ofstream out( file );
        for( int i = 1; i <= 200; ++i ) {
            out << "line " << i << '\n';
        }
    }
    files::MapResult mapped = fs.map( files::FileType::Absolute, file.string() );
    CHECK( mapped.has_value() );
    auto lines = std::make_unique<code::MappedText>( std::move( *mapped ) );
    lines->wait();
    code::EditText text( std::move( lines ) );
    Glyphs glyphs;
    Quiet painter;
    // 400 by 160 units: rows of 8, so 20 rows.
    gui::Ui ui( 400.0F, 160.0F );
    auto made = std::make_unique<code::CodeView>();
    code::CodeView &view = *made;
    view.set_glyphs( &glyphs, 2.0F );
    view.set_font_size( 10.0F );
    view.set_text( &text );
    ui.set_content( std::move( made ) );
    ui.layout( painter );
    CHECK( view.rows_shown() == 20 && view.columns_shown() > 10 );

    code::NvimMode mode;
    code::NvimMode::Options options;
    options.arguments = { "--clean", "-n" };
    options.directory = dir.string();
    options.path = file.string();
    CHECK( mode.start( options, text ).has_value() );
    view.set_key_sink( &mode );
    CHECK( mode.grid().row( 0 ).empty() ); // no cells kept
    const std::int64_t columns = static_cast<std::int64_t>( view.columns_shown() );
    CHECK( asked( mode, view, ui, painter, "return { vim.o.lines, vim.o.columns }",
                  [&]( const data::JsonValue &v ) {
                      return number( v, 0 ) == 20 && number( v, 1 ) == columns;
                  } ) );

    // No splits: a window opened has the screen alone (the others hidden,
    // their buffers kept), and it is the current one; Code follows its buffer.
    const char *windows = "return { vim.fn.winnr('$'), vim.fn.winheight(0), "
                          "vim.api.nvim_get_current_buf() }";
    for( const std::string &opens :
         { std::string( "split" ), std::string( "vsplit" ), std::string( "copen" ),
           std::string( "new" ), "pedit " + file.string(), std::string( "tabnew" ) } ) {
        mode.command( opens );
        CHECK( asked( mode, view, ui, painter, windows, [&]( const data::JsonValue &v ) {
            return number( v, 0 ) == 1 && number( v, 1 ) == 20;
        } ) );
    }
    mode.command( "tabclose" );
    // :q goes back to the buffer before, nvim staying, and the buffer left
    // is told gone (its tab closes): here a :new buffer, then :help's.
    mode.command( "edit " + file.string() );
    mode.command( "new" );
    std::int64_t opened = 0;
    CHECK( asked( mode, view, ui, painter, windows, [&]( const data::JsonValue &v ) {
        opened = number( v, 2 );
        return number( v, 0 ) == 1;
    } ) );
    static_cast<void>( mode.take_gone() );
    mode.command( "quit" );
    CHECK( asked(
        mode, view, ui, painter,
        "return { vim.fn.winnr('$'), vim.api.nvim_buf_get_name(0) == '" + file.string() +
            "' and 1 or 0 }",
        []( const data::JsonValue &v ) { return number( v, 0 ) == 1 && number( v, 1 ) == 1; } ) );
    CHECK( mode.running() );
    std::vector<std::string> left;
    CHECK( until( mode, view, [&] {
        for( std::string &g : mode.take_gone() ) {
            left.push_back( std::move( g ) );
        }
        return std::ranges::find( left, "nvim://" + std::to_string( opened ) ) != left.end();
    } ) );
    // :help, where the runtime has its files: alone, and :q back again.
    mode.command( "if !empty(globpath(&rtp, 'doc/help.txt')) | help | endif" );
    CHECK( asked(
        mode, view, ui, painter,
        "return { vim.fn.empty(vim.fn.globpath(vim.o.rtp, 'doc/help.txt')), vim.fn.winnr('$'), "
        "vim.bo.buftype == 'help' and 1 or 0 }",
        []( const data::JsonValue &v ) {
            return number( v, 0 ) == 1 || ( number( v, 1 ) == 1 && number( v, 2 ) == 1 );
        } ) );
    // A tap on help (a link) brings no keyboard; back on the file, one.
    bool in_help = false;
    CHECK( asked( mode, view, ui, painter, "return { vim.bo.buftype == 'help' and 1 or 0 }",
                  [&]( const data::JsonValue &v ) {
                      in_help = number( v, 0 ) == 1;
                      return true;
                  } ) );
    if( in_help ) {
        CHECK( until( mode, view, [&] { return !mode.keyboard_on_tap(); } ) );
    }
    mode.command( "quit" );
    CHECK( asked( mode, view, ui, painter, "return { vim.bo.buftype == '' and 1 or 0 }",
                  []( const data::JsonValue &v ) { return number( v, 0 ) == 1; } ) );
    CHECK( mode.running() );
    CHECK( until( mode, view, [&] { return mode.keyboard_on_tap(); } ) );
    mode.command( "buffer " + file.string() );
    static_cast<void>( mode.switched() );
    mode.follow( file.string(), text );

    // Ctrl-F: a screen on (the view's 20 rows, less two); the view follows.
    CHECK( asked( mode, view, ui, painter, "return { vim.fn.line('w0') }",
                  []( const data::JsonValue &v ) { return number( v, 0 ) == 1; } ) );
    CHECK( mode.text( "f", { .control = true } ) );
    CHECK( asked( mode, view, ui, painter, "return { vim.fn.line('w0') }",
                  []( const data::JsonValue &v ) { return number( v, 0 ) == 19; } ) );
    CHECK( until( mode, view, [&] {
        ui.layout( painter );
        return view.top_line() == 18;
    } ) );
    // zt on line 50: it at the top, here too.
    CHECK( view.text_input( "50Gzt" ) );
    CHECK( until( mode, view, [&] {
        ui.layout( painter );
        return view.top_line() == 49 && view.caret().line == 49;
    } ) );
    // Scrolled by touch to line 100 and let go: nvim's window there, its
    // cursor brought inside it.
    view.set_scroll( 0.0F, 99.0F * view.line_height() );
    CHECK( view.top_line() == 99 );
    CHECK( asked( mode, view, ui, painter, "return { vim.fn.line('w0'), vim.fn.line('.') }",
                  []( const data::JsonValue &v ) {
                      return number( v, 0 ) == 100 && number( v, 1 ) == 100;
                  } ) );
    CHECK( until( mode, view, [&] { return view.caret().line == 99 && view.top_line() == 99; } ) );

    // Buffers with no file: each told as nvim://<number> with a title, its
    // lines sent whole once followed, its edits after; wiped, it is gone.
    const auto switched_to = [&]( std::string_view title ) {
        std::optional<code::NvimMode::Shown> to;
        CHECK( until( mode, view, [&] {
            if( std::optional<code::NvimMode::Shown> s = mode.switched() ) {
                to = std::move( s );
            }
            return to.has_value() && to->title == title;
        } ) );
        CHECK( code::NvimMode::no_file( to->path ) );
        return to->path;
    };
    static_cast<void>( mode.switched() );
    mode.command( "cexpr ['one: first', 'two: second']" );
    mode.command( "copen" );
    const std::string quickfix = switched_to( "Quickfix list" );
    code::EditText list;
    mode.follow( quickfix, list );
    CHECK( until( mode, view, [&] {
        return list.line_count() == 2 && list.line( 1 ).find( "second" ) != std::string::npos;
    } ) );
    CHECK( !list.modified() );
    mode.command( "only" );
    mode.command( "enew" );
    const std::string scratch = switched_to( "[No Name]" );
    CHECK( scratch != quickfix );
    code::EditText blank;
    mode.follow( scratch, blank );
    CHECK( view.text_input( "ihel" ) );
    // A space as a phone sends it, the key and then its text: one space.
    CHECK( !view.key_down( app::Key::space ) );
    CHECK( view.text_input( " " ) );
    CHECK( view.text_input( "lo" ) );
    CHECK( view.key_down( app::Key::escape ) );
    CHECK( until( mode, view, [&] { return blank.line( 0 ) == "hel lo"; } ) );
    CHECK( !blank.modified() );
    mode.show( file.string() );
    CHECK( until( mode, view, [&] {
        std::optional<code::NvimMode::Shown> s = mode.switched();
        return s && s->path == file.string();
    } ) );
    mode.follow( file.string(), text );
    mode.command( "bwipeout! " + scratch.substr( 7 ) );
    std::vector<std::string> gone;
    CHECK( until( mode, view, [&] {
        for( std::string &g : mode.take_gone() ) {
            gone.push_back( std::move( g ) );
        }
        return std::ranges::find( gone, scratch ) != gone.end();
    } ) );
    // A folder's listing has no file either.
    mode.command( "edit " + dir.string() );
    const std::string listing = switched_to( dir.filename().string() + "/" );
    code::EditText files;
    mode.follow( listing, files );
    CHECK( until( mode, view, [&] { return files.line_count() > 1; } ) );
    mode.show( file.string() );
    CHECK( until( mode, view, [&] {
        std::optional<code::NvimMode::Shown> s = mode.switched();
        return s && s->path == file.string();
    } ) );
    mode.follow( file.string(), text );
    // Its tab closed: the quickfix list's buffer wiped.
    CHECK( mode.close_buffers( { quickfix }, true ) != 0 );
    CHECK( until( mode, view, [&] {
        for( std::string &g : mode.take_gone() ) {
            gone.push_back( std::move( g ) );
        }
        return std::ranges::find( gone, quickfix ) != gone.end();
    } ) );
    CHECK( code::NvimMode::buffer_number( "nvim://12" ) == 12 );
    CHECK( !code::NvimMode::no_file( "nvim://" ) && !code::NvimMode::no_file( "nvim://1x" ) &&
           !code::NvimMode::no_file( file.string() ) );

    // Help links: a tap on |sq-two| follows it, Ctrl-T comes back, and
    // Ctrl-] on the link follows it too. A tap beside a link only moves
    // the cursor.
    const std::filesystem::path doc = dir / "doc";
    std::filesystem::create_directories( doc );
    {
        std::ofstream out( doc / "sqhelp.txt" );
        out << "*sqhelp.txt*\tlinks\n\n*sq-one*\nGo to |sq-two| from here.\nSee 'tabstop' too.\n";
        for( int i = 0; i < 40; ++i ) {
            out << '\n';
        }
        out << "*sq-two*\nThe second.\n";
    }
    mode.command( "set runtimepath+=" + dir.string() );
    mode.command( "helptags " + doc.string() );
    mode.command( "help sq-one" );
    mode.command( "only" );
    const char *where = "return { vim.fn.line('.'), vim.bo.buftype == 'help' and 1 or 0 }";
    CHECK( asked( mode, view, ui, painter, where, []( const data::JsonValue &v ) {
        return number( v, 0 ) == 3 && number( v, 1 ) == 1;
    } ) );
    mode.tapped( { .line = 3, .column = 1 } ); // "Go": no link
    CHECK( asked(
        mode, view, ui, painter, "return { vim.fn.line('.'), vim.fn.col('.') }",
        []( const data::JsonValue &v ) { return number( v, 0 ) == 4 && number( v, 1 ) == 2; } ) );
    mode.tapped( { .line = 3, .column = 9 } ); // inside |sq-two|
    CHECK( asked( mode, view, ui, painter, where,
                  []( const data::JsonValue &v ) { return number( v, 0 ) == 46; } ) );
    CHECK( mode.text( "t", { .control = true } ) );
    CHECK( asked( mode, view, ui, painter, where,
                  []( const data::JsonValue &v ) { return number( v, 0 ) == 4; } ) );
    CHECK( mode.text( "]", { .control = true } ) );
    CHECK( asked( mode, view, ui, painter, where,
                  []( const data::JsonValue &v ) { return number( v, 0 ) == 46; } ) );
    CHECK( mode.text( "o", { .control = true } ) );
    CHECK( asked( mode, view, ui, painter, where,
                  []( const data::JsonValue &v ) { return number( v, 0 ) == 4; } ) );
    // An 'option' is a link too, where the runtime has its help.
    mode.tapped( { .line = 4, .column = 6 } );
    CHECK( asked(
        mode, view, ui, painter,
        "return { vim.fn.empty(vim.fn.globpath(vim.o.rtp, 'doc/options.txt')),"
        " vim.fn.expand('%:t') == 'options.txt' and 1 or 0 }",
        []( const data::JsonValue &v ) { return number( v, 0 ) == 1 || number( v, 1 ) == 1; } ) );

    // A quickfix list: a tap on an entry opens it, at its line.
    const std::filesystem::path listed = dir / "listed.txt";
    {
        std::ofstream out( listed );
        out << "one\ntwo\nthree\n";
    }
    mode.command( "cexpr ['" + listed.string() + ":1:1: first', '" + listed.string() +
                  ":3:2: third'] | copen" );
    const char *in_list = "return { vim.bo.buftype == 'quickfix' and 1 or 0 }";
    CHECK( asked( mode, view, ui, painter, in_list,
                  []( const data::JsonValue &v ) { return number( v, 0 ) == 1; } ) );
    mode.tapped( { .line = 1, .column = 0 } ); // the second entry
    CHECK( asked(
        mode, view, ui, painter,
        "return { vim.fn.expand('%:t') == 'listed.txt' and 1 or 0, vim.fn.line('.') }",
        []( const data::JsonValue &v ) { return number( v, 0 ) == 1 && number( v, 1 ) == 3; } ) );
    mode.command( "cclose" );

    // Save on a buffer with no file: its path asked on the command line,
    // and the buffer written there.
    const std::filesystem::path saved = dir / "saved.txt";
    mode.command( "enew" );
    mode.command( "call setline(1, 'kept')" );
    mode.save();
    CHECK( until( mode, view, [&] { return mode.grid().cmdline().shown; } ) );
    mode.client().notify( "nvim_input", { data::JsonValue( "<C-u>" + saved.string() + "<CR>" ) } );
    CHECK( asked(
        mode, view, ui, painter,
        "return { vim.fn.filereadable(vim.fn.expand('%:p')), vim.bo.modified and 1 or 0 }",
        []( const data::JsonValue &v ) { return number( v, 0 ) == 1 && number( v, 1 ) == 0; } ) );
    {
        std::ifstream in( saved );
        std::string kept;
        std::getline( in, kept );
        CHECK( kept == "kept" );
    }

    // Ex commands of each kind, typed after ':' on Code's screen: none fails,
    // none leaves nvim at a press-Enter prompt, and one window has the room. Those needing the runtime's help files only where it has them.
    const bool docs = asked( mode, view, ui, painter,
                             "return { vim.fn.empty(vim.fn.globpath(vim.o.rtp, 'doc/help.txt')) }",
                             []( const data::JsonValue &v ) { return number( v, 0 ) == 0; } );
    const std::string f = file.string();
    std::vector<std::string> typed = { "split",
                                       "vsplit",
                                       "new",
                                       "vnew",
                                       "sview " + f,
                                       "sfind " + f,
                                       "copen",
                                       "cwindow",
                                       "cexpr ['a: b'] | copen",
                                       "lexpr ['a: b'] | lopen",
                                       "botright copen",
                                       "cclose",
                                       "topleft split",
                                       "aboveleft vsplit",
                                       "belowright split",
                                       "vertical new",
                                       "tabnew",
                                       "tabedit " + f,
                                       "tab split",
                                       "badd " + ( dir / "b.txt" ).string(),
                                       "ball",
                                       "sball",
                                       "all",
                                       "sall",
                                       "tab ball",
                                       "sbuffer 1",
                                       "sbnext",
                                       "sbprevious",
                                       "pedit " + f,
                                       "pclose",
                                       "diffsplit " + f,
                                       "Explore",
                                       "Sexplore",
                                       "Vexplore",
                                       "Hexplore",
                                       "Lexplore",
                                       "edit .",
                                       "enew",
                                       "file",
                                       "wincmd s",
                                       "wincmd v",
                                       "wincmd n",
                                       "wincmd o",
                                       "resize 5",
                                       "vertical resize 10",
                                       "close",
                                       "hide",
                                       "windo echo",
                                       "tabdo echo",
                                       "ls",
                                       "marks",
                                       "registers",
                                       "jumps",
                                       "changes",
                                       "messages",
                                       "set all",
                                       "map",
                                       "digraphs",
                                       "undolist",
                                       "scriptnames",
                                       "highlight",
                                       "autocmd",
                                       "oldfiles",
                                       "history",
                                       "command",
                                       "function",
                                       "syntax",
                                       "version",
                                       "!echo hi",
                                       "lua print('a\\nb')",
                                       "echo \"a\\nb\"",
                                       "options",
                                       "terminal" };
    if( docs ) {
        for( const char *more : { "help", "vertical help", "tab help", "help options", "help :help",
                                  "helpgrep quickfix", "tag help.txt" } ) {
            typed.emplace_back( more );
        }
    }
    // Typed keys and commands sent wait in queues of their own in nvim: a
    // question answered says that the commands before a line were run, and a
    // second line typed after it that the line itself was.
    const char *after = "return { vim.v.errmsg, vim.api.nvim_get_mode().blocking and 1 or 0, "
                        "vim.fn.winheight(0), vim.o.lines, vim.fn.winnr('$'), vim.g.sq_typed or 0 }";
    std::int64_t count = 0;
    for( const std::string &line : typed ) {
        mode.command( "silent! tabonly!" );
        mode.command( "silent! only!" );
        mode.command( "buffer " + f );
        mode.command( "let v:errmsg = ''" );
        CHECK( asked( mode, view, ui, painter, "return vim.v.errmsg",
                      []( const data::JsonValue &v ) {
                          const std::string *e = v.string_if();
                          return e != nullptr && e->empty();
                      } ) );
        mode.run( line );
        mode.run( "let g:sq_typed = " + std::to_string( ++count ) );
        std::string error;
        const bool done = asked( mode, view, ui, painter, after, [&]( const data::JsonValue &v ) {
            const data::JsonValue::Array *a = v.array_if();
            if( a == nullptr || a->empty() || number( v, 1 ) != 0 || number( v, 5 ) != count ) {
                return false;
            }
            if( const std::string *e = ( *a )[0].string_if() ) {
                error = expected( line, *e ) ? std::string() : *e;
            }
            return number( v, 4 ) == 1 && number( v, 2 ) >= number( v, 3 ) - 1;
        } );
        if( !done || !error.empty() ) {
            std::fprintf( stderr, ":%s: %s\n", line.c_str(), done ? error.c_str() : "stuck" );
        }
        CHECK( done && error.empty() );
    }
    // What takes more than a line is kept whole for the app to show, and
    // nvim's press-Enter prompt after it answered.
    const std::uint32_t before = mode.output_version();
    mode.command( "silent! only!" );
    mode.run( "ls" );
    CHECK( until( mode, view, [&] {
        return mode.output_version() != before &&
               mode.output().find( "long.txt" ) != std::string_view::npos;
    } ) );
    mode.run( "!echo hi" );
    CHECK( until( mode, view, [&] { return mode.output().ends_with( "hi" ); } ) );
    CHECK( asked( mode, view, ui, painter, "return { vim.api.nvim_get_mode().blocking and 1 or 0 }",
                  []( const data::JsonValue &v ) { return number( v, 0 ) == 0; } ) );
    mode.stop();
}

} // namespace

int main()
{
    // A completion put into its line: the part it completes replaced.
    CHECK( code::completed_line( "he", "help" ) == "help" );
    CHECK( code::completed_line( "e src/ma", "src/main.cpp" ) == "e src/main.cpp" );
    CHECK( code::completed_line( "e ", "a.txt" ) == "e a.txt" );
    CHECK( code::completed_line( "set ft=c", "cpp" ) == "set ft=cpp" );
    CHECK( code::completed_line( "set nonu", "number" ) == "set nonumber" );
    CHECK( code::completed_line( "echo &tw", "textwidth" ) == "echo &textwidth" );
    CHECK( code::completed_line( "SQP", "SqProblems" ) == "SqProblems" );
    CHECK( code::completed_line( "", "help" ) == "help" );

    if( !nvim_on_path() ) {
        std::puts( "nvim_mode_test: no nvim on PATH, skipped" );
        return 0;
    }
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "sq_nvim_mode_test";
    std::filesystem::remove_all( dir );
    std::filesystem::create_directories( dir );
    const std::filesystem::path file = dir / "a.txt";
    {
        std::ofstream out( file );
        out << "one\ntwo\nthree\n";
    }
    files::PosixFileSystem fs( { .internal_root = dir.string(),
                                 .local_root = dir.string(),
                                 .external_root = dir.string() } );
    files::MapResult mapped = fs.map( files::FileType::Absolute, file.string() );
    CHECK( mapped.has_value() );
    auto lines = std::make_unique<code::MappedText>( std::move( *mapped ) );
    lines->wait();
    code::EditText text( std::move( lines ) );
    code::CodeView view;
    view.set_text( &text );

    code::NvimMode mode;
    code::NvimMode::Options options;
    options.arguments = { "--clean", "-n" };
    options.directory = dir.string();
    options.path = file.string();
    CHECK( mode.start( options, text ).has_value() );
    view.set_key_sink( &mode );
    // Told where the cursor is, normal mode's block.
    CHECK( until( mode, view, [&] { return mode.grid().mode() == "normal"; } ) );

    // dd: the first line gone, here too.
    CHECK( view.text_input( "dd" ) );
    CHECK( until( mode, view, [&] { return text.line( 0 ) == "two"; } ) );
    CHECK( text.line_count() == 3 && text.line( 1 ) == "three" && text.modified() );
    // An insert: typed text, then Escape; the bar while inserting.
    CHECK( view.text_input( "ix" ) );
    CHECK( until( mode, view, [&] { return text.line( 0 ) == "xtwo"; } ) );
    CHECK( until( mode, view, [&] { return view.caret_shape() == code::CaretShape::bar; } ) );
    CHECK( view.key_down( app::Key::escape ) );
    CHECK( until( mode, view, [&] { return view.caret_shape() == code::CaretShape::block; } ) );
    // Visual mode: a selection from where it began to the cursor.
    CHECK( view.text_input( "vl" ) );
    CHECK(
        until( mode, view, [&] { return view.has_selection() && view.selected_text() == "xt"; } ) );
    CHECK( view.key_down( app::Key::escape ) );
    CHECK( until( mode, view, [&] { return !view.has_selection(); } ) );
    // A tap moves nvim's cursor; the view is told it.
    mode.tapped( { 1, 2 } ); // what the view does with a tap
    CHECK( until( mode, view, [&] { return view.caret() == gui::TextPosition{ 1, 2 }; } ) );
    // u: undone in nvim, mirrored here.
    CHECK( view.text_input( "u" ) );
    CHECK( until( mode, view, [&] { return text.line( 0 ) == "two"; } ) );
    // :w writes; the text is as its file.
    mode.command( "w" );
    CHECK( until( mode, view, [&] { return !text.modified(); } ) );
    std::ifstream in( file );
    const std::string written( ( std::istreambuf_iterator<char>( in ) ),
                               std::istreambuf_iterator<char>() );
    CHECK( written == "two\nthree\n" );
    // Visual mode over a character of two bytes: all of it selected.
    CHECK( view.text_input( "ggI\xC3\xA9" ) );
    CHECK( until( mode, view, [&] { return text.line( 0 ) == "\xC3\xA9two"; } ) );
    CHECK( view.key_down( app::Key::escape ) );
    CHECK( view.text_input( "0v" ) );
    CHECK( until( mode, view,
                  [&] { return view.has_selection() && view.selected_text() == "\xC3\xA9"; } ) );
    // Cut: to the clipboard, and out by nvim's own delete (one undo step).
    Clipboard clipboard;
    view.set_clipboard( &clipboard );
    CHECK( view.cut() && clipboard.held == "\xC3\xA9" );
    CHECK( until( mode, view, [&] { return text.line( 0 ) == "two" && !view.has_selection(); } ) );
    CHECK( view.text_input( "u" ) );
    CHECK( until( mode, view, [&] { return text.line( 0 ) == "\xC3\xA9two"; } ) );
    CHECK( view.text_input( "0v" ) );
    CHECK( until( mode, view, [&] { return view.has_selection(); } ) );

    CHECK( view.key_down( app::Key::escape ) );
    CHECK( until( mode, view, [&] { return !view.has_selection(); } ) );

    // Another file shown: a.txt's buffer, not shown now, still mirrored into
    // its text (the app's, found by path), and :wall marks both saved.
    const std::filesystem::path other = dir / "b.txt";
    {
        std::ofstream out( other );
        out << "bee\n";
    }
    files::MapResult other_mapped = fs.map( files::FileType::Absolute, other.string() );
    CHECK( other_mapped.has_value() );
    auto other_lines = std::make_unique<code::MappedText>( std::move( *other_mapped ) );
    other_lines->wait();
    code::EditText other_text( std::move( other_lines ) );
    struct Open
    {
            std::string path;
            code::EditText *text;
    };
    Open first{ file.string(), &text };
    mode.set_text_for(
        []( void *context, std::string_view path ) noexcept -> code::EditText * {
            const Open *open = static_cast<const Open *>( context );
            return path == open->path ? open->text : nullptr;
        },
        &first );
    mode.command( "edit " + other.string() );
    std::optional<code::NvimMode::Shown> shown;
    CHECK( until( mode, view, [&] {
        if( !shown ) {
            shown = mode.switched();
        }
        return shown.has_value();
    } ) );
    CHECK( shown->path == other.string() && shown->title == other.filename().string() );
    mode.follow( other.string(), other_text );
    view.set_text( &other_text );
    mode.command( "call setbufline(bufnr('" + file.string() + "'), 1, 'not shown')" );
    CHECK( until( mode, view, [&] { return text.line( 0 ) == "not shown"; } ) );
    CHECK( other_text.line( 0 ) == "bee" && !other_text.modified() );
    CHECK( view.text_input( "ix" ) );
    CHECK( until( mode, view, [&] { return other_text.line( 0 ) == "xbee"; } ) );
    CHECK( view.key_down( app::Key::escape ) );
    CHECK( text.modified() && other_text.modified() );
    mode.command( "wall" );
    CHECK( until( mode, view, [&] { return !text.modified() && !other_text.modified(); } ) );
    std::ifstream first_in( file );
    const std::string first_written( ( std::istreambuf_iterator<char>( first_in ) ),
                                     std::istreambuf_iterator<char>() );
    CHECK( first_written == "not shown\nthree\n" );

    // Lua asked of nvim: its answer comes once, taken; a failure is null.
    const std::uint32_t asked = mode.evaluate( "return { 'Build/run', 1 + 1 }" );
    const std::uint32_t broken = mode.evaluate( "error( 'no' )" );
    CHECK( !mode.answer( asked ).has_value() ); // not come yet
    std::optional<data::JsonValue> got;
    std::optional<data::JsonValue> failed;
    CHECK( until( mode, view, [&] {
        if( !got ) {
            got = mode.answer( asked );
        }
        if( !failed ) {
            failed = mode.answer( broken );
        }
        return got.has_value() && failed.has_value();
    } ) );
    const data::JsonValue::Array *pair = got->array_if();
    CHECK( pair != nullptr && pair->size() == 2 && ( *pair )[0].string_if() != nullptr &&
           *( *pair )[0].string_if() == "Build/run" );
    CHECK( failed->is_null() && !mode.answer( asked ).has_value() );

    // The command line: what a line completes to, as Tab would; a match put
    // in; the app's own commands run as Ex commands and told back.
    const std::uint32_t helps = mode.complete( "he" );
    const std::string partial = "e " + dir.string() + "/b.t";
    const std::uint32_t paths = mode.complete( partial );
    std::optional<data::JsonValue> help_matches;
    std::optional<data::JsonValue> path_matches;
    CHECK( until( mode, view, [&] {
        if( !help_matches ) {
            help_matches = mode.answer( helps );
        }
        if( !path_matches ) {
            path_matches = mode.answer( paths );
        }
        return help_matches.has_value() && path_matches.has_value();
    } ) );
    const data::JsonValue::Array *help_list = help_matches->array_if();
    CHECK( help_list != nullptr && !help_list->empty() &&
           ( *help_list )[0].string_if() != nullptr && *( *help_list )[0].string_if() == "help" );
    const data::JsonValue::Array *path_list = path_matches->array_if();
    CHECK( path_list != nullptr && path_list->size() == 1 );
    CHECK( code::completed_line( partial, *( *path_list )[0].string_if() ) ==
           "e " + other.string() );

    mode.define_commands(
        { { .name = "SqHello" },
          { .name = "SqBye" },
          { .name = "SqThing", .takes_args = true, .first = { "module", "file", "import" } } } );
    std::vector<code::NvimCommandRun> ran;
    const std::uint32_t mine = mode.complete( "SqH" );
    std::optional<data::JsonValue> mine_matches;
    CHECK( until( mode, view, [&] {
        if( !mine_matches ) {
            mine_matches = mode.answer( mine );
        }
        return mine_matches.has_value();
    } ) );
    const data::JsonValue::Array *mine_list = mine_matches->array_if();
    CHECK( mine_list != nullptr && mine_list->size() == 1 &&
           *( *mine_list )[0].string_if() == "SqHello" );
    // A command's first argument completes from what it was given.
    const std::uint32_t firsts = mode.complete( "SqThing MO" );
    std::optional<data::JsonValue> first_matches;
    CHECK( until( mode, view, [&] {
        if( !first_matches ) {
            first_matches = mode.answer( firsts );
        }
        return first_matches.has_value();
    } ) );
    const data::JsonValue::Array *first_list = first_matches->array_if();
    CHECK( first_list != nullptr && first_list->size() == 1 &&
           *( *first_list )[0].string_if() == "module" );
    mode.run( "SqBye" );
    mode.run( "SqHello" );
    mode.run( "SqThing module a.b  c.d" );
    CHECK( until( mode, view, [&] {
        for( code::NvimCommandRun &r : mode.take_commands() ) {
            ran.push_back( std::move( r ) );
        }
        return ran.size() >= 3;
    } ) );
    CHECK( ( ran == std::vector<code::NvimCommandRun>{
                        { .name = "SqBye" },
                        { .name = "SqHello" },
                        { .name = "SqThing", .args = "module a.b  c.d" } } ) );
    CHECK( mode.take_commands().empty() );
    // A line with '<' in it reaches nvim as typed (asked again until the
    // typed keys have run: input is not ordered with requests).
    mode.run( "let g:sq_typed = '<lt>x>'" );
    std::optional<std::uint32_t> typed;
    std::string typed_value;
    CHECK( until( mode, view, [&] {
        if( !typed ) {
            typed = mode.evaluate( "return vim.g.sq_typed or ''" );
        }
        if( std::optional<data::JsonValue> value = mode.answer( *typed ) ) {
            typed.reset();
            typed_value = value->string_if() != nullptr ? *value->string_if() : "";
        }
        return !typed_value.empty();
    } ) );
    CHECK( typed_value == "<lt>x>" );

    // Writes told, oldest first; an edit undone is no write (and the text
    // stays changed: nvim's edits are counted, not compared).
    static_cast<void>( mode.take_written() );
    CHECK( view.text_input( "x" ) );
    CHECK( until( mode, view, [&] { return other_text.line( 0 ) == "bee"; } ) );
    CHECK( view.text_input( "u" ) );
    CHECK( until( mode, view, [&] { return other_text.line( 0 ) == "xbee"; } ) );
    CHECK( other_text.modified() && mode.take_written().empty() );
    mode.command( "write" );
    std::vector<std::string> wrote;
    CHECK( until( mode, view, [&] {
        for( std::string &name : mode.take_written() ) {
            wrote.push_back( std::move( name ) );
        }
        return !wrote.empty();
    } ) );
    CHECK( ( wrote == std::vector<std::string>{ other.string() } ) );

    // Asks nvim `lua` and waits for its answer.
    const auto ask = [&]( std::string_view lua, data::JsonValue::Array arguments = {} ) {
        const std::uint32_t id = mode.evaluate( lua, std::move( arguments ) );
        std::optional<data::JsonValue> got_back;
        CHECK( until( mode, view, [&] {
            got_back = mode.answer( id );
            return got_back.has_value();
        } ) );
        return *got_back;
    };
    const auto is = []( const data::JsonValue &value, std::int64_t n ) {
        const std::int64_t *s = value.signed_integer_if();
        const std::uint64_t *u = value.unsigned_integer_if();
        return ( s != nullptr && *s == n ) ||
               ( u != nullptr && n >= 0 && *u == static_cast<std::uint64_t>( n ) );
    };

    // a.txt (not shown) edited, then moved on the disk to c.txt: its buffer
    // is c.txt's, the edit kept, and :w writes c.txt.
    mode.command( "call setbufline(bufnr('" + file.string() + "'), 1, 'moved')" );
    CHECK( until( mode, view, [&] { return text.line( 0 ) == "moved"; } ) );
    const std::filesystem::path moved = dir / "c.txt";
    std::filesystem::rename( file, moved );
    mode.rename_buffers( file.string(), moved.string() );
    const data::JsonValue renamed = ask(
        "local from, to = ...; local b = vim.fn.bufnr(to); local m = vim.bo[b].modified and 1 or 0;"
        " vim.api.nvim_buf_call(b, function() vim.cmd('write') end);"
        " return { vim.fn.bufnr(from), m }",
        { data::JsonValue( file.string() ), data::JsonValue( moved.string() ) } );
    const data::JsonValue::Array *after = renamed.array_if();
    CHECK( after != nullptr && after->size() == 2 && is( ( *after )[0], -1 ) &&
           is( ( *after )[1], 1 ) );
    std::ifstream moved_in( moved );
    const std::string moved_text( ( std::istreambuf_iterator<char>( moved_in ) ),
                                  std::istreambuf_iterator<char>() );
    CHECK( moved_text == "moved\nthree\n" );

    // Closed, saving: b.txt (shown, edited) written and gone; one in a
    // folder that is not there cannot be written and stays, told; closed
    // without saving, it goes.
    CHECK( view.text_input( "x" ) );
    CHECK( until( mode, view, [&] { return other_text.line( 0 ) == "bee"; } ) );
    const std::string nowhere = ( dir / "none" / "d.txt" ).string();
    static_cast<void>( ask( "local p = ...; local b = vim.fn.bufadd(p); vim.fn.bufload(b);"
                            " vim.api.nvim_buf_set_lines(b, 0, -1, false, { 'lost?' })",
                            { data::JsonValue( nowhere ) } ) );
    const std::uint32_t closing = mode.close_buffers( { other.string(), nowhere }, true );
    CHECK( closing != 0 );
    std::optional<data::JsonValue> stayed;
    CHECK( until( mode, view, [&] {
        stayed = mode.answer( closing );
        return stayed.has_value();
    } ) );
    const data::JsonValue::Array *left = stayed->array_if();
    CHECK( left != nullptr && left->size() == 1 && *( *left )[0].string_if() == nowhere );
    // Told as one line, after the answer: no press-Enter prompt holds nvim.
    CHECK( until( mode, view, [&] {
        return std::ranges::any_of( mode.grid().messages(), []( const nvim::NvimMessage &m ) {
            return m.text.starts_with( "Not saved: d.txt: E212" );
        } );
    } ) );
    CHECK( std::ranges::none_of( mode.grid().messages(), []( const nvim::NvimMessage &m ) {
        return m.kind == "return_prompt";
    } ) );
    std::ifstream other_in( other );
    const std::string other_written( ( std::istreambuf_iterator<char>( other_in ) ),
                                     std::istreambuf_iterator<char>() );
    CHECK( other_written == "bee\n" );
    const auto bufnr = [&]( const std::string &path ) {
        return ask( "return vim.fn.bufnr(...)", { data::JsonValue( path ) } );
    };
    CHECK( is( bufnr( other.string() ), -1 ) && !is( bufnr( nowhere ), -1 ) );
    // b.txt was shown: the file before it is now, not an empty [No Name].
    CHECK( is( ask( "return vim.api.nvim_buf_get_name(0) ~= '' and 1 or 0", {} ), 1 ) );
    CHECK( mode.close_buffers( { nowhere }, false ) == 0 );
    CHECK( is( bufnr( nowhere ), -1 ) );

    // Left alone, nvim moves nothing: an app that rebuilds its status line,
    // menu or tabs only when these versions move does no work while idle.
    CHECK( until( mode, view, [&] { return !mode.grid().cmdline().shown; } ) );
    const auto versions = [&] {
        const nvim::NvimGrid &grid = mode.grid();
        return std::array<std::uint64_t, 6>{ grid.cmdline_version(), grid.messages_version(),
                                             grid.popup_version(),   grid.tabs_version(),
                                             text.version(),         other_text.version() };
    };
    for( int settle = 0; settle < 20; ++settle ) {
        mode.poll( view );
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
    }
    static_cast<void>( mode.take_written() ); // the move's :w and the close's
    static_cast<void>( mode.take_commands() );
    const auto before = versions();
    const std::string mode_before( mode.grid().mode() );
    for( int idle = 0; idle < 50; ++idle ) {
        mode.poll( view );
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
    }
    CHECK( versions() == before && mode.grid().mode() == mode_before );
    CHECK( mode.take_written().empty() && mode.take_commands().empty() );

    mode.stop();
    screen( dir, fs );
    folds( dir, fs );
    recovered( dir, fs );
    std::filesystem::remove_all( dir );
    std::puts( "nvim_mode_test: ok" );
    return 0;
}
