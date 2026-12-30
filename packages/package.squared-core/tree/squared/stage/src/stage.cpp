module;

#include <stdarg.h>
#include <stdint.h>

module sq.stage;

import sq.app;
import sq.files;
import sq.font;
import sq.graphics;
import sq.gui;
import sq.memory;
import sq.messaging;
import std;

namespace sq
{

namespace
{

/// Where the default skin is, in the files compiled into the stage library.
constexpr std::string_view skin_directory = "skins/default/skin";

/// The default skin's files, compiled in: one table in read-only data, read
/// through a file system so a texture can reload from it after a lost context.
[[nodiscard]] files::EmbeddedFileSystem &default_skin_files() noexcept
{
    static files::EmbeddedFileSystem files( detail::default_skin() );
    return files;
}

/// The logical length of the drawable's shorter side: a widget is the same
/// size on every screen, and one logical unit is square either way up.
constexpr float logical_short_side = 720.0F;

/// Where the zoom is kept, in the app's private files (the App makes the
/// directory), and 100 percent in its steps.
constexpr std::string_view zoom_file = "squared/zoom";
constexpr int unzoomed_steps = 100 / Stage::zoom_step;

/// How far the fingers' distance changes before a pinch zooms, as a share of
/// the drawable's shorter side: two fingers that land and lift do nothing.
constexpr float pinch_slop = 0.025F;

/// A failure (the skin did not load, a layout did not build). The background
/// is the look's (gui::Tokens::screen).
constexpr graphics::Color dark_red{ .red = 0.55F, .green = 0.05F, .blue = 0.05F, .alpha = 1.0F };

[[nodiscard]] bool is_pointer( app::Event::Type type ) noexcept
{
    using Type = app::Event::Type;
    return type == Type::PointerDown || type == Type::PointerMove || type == Type::PointerUp;
}

/// Built short: a custom type or a drawable missing. The rest still shows.
[[nodiscard]] bool builds_short( gui::LayoutProblem problem ) noexcept
{
    using Problem = gui::LayoutProblem;
    return problem == Problem::unknown_custom || problem == Problem::unknown_drawable;
}

/// "default.png" to "default": how an atlas names a packed page.
[[nodiscard]] std::string region_name_of( std::string_view file )
{
    const std::size_t dot = file.rfind( '.' );
    return std::string( dot == std::string_view::npos ? file : file.substr( 0, dot ) );
}

[[nodiscard]] bool named_below( const gui::Layout *layout, std::string_view name ) noexcept
{
    return layout->name() < name;
}

/// `Binding::owner` for the screen: a pane's is its slot.
constexpr std::uint8_t screen_owner = 0xFF;

/// The telegram's text, for a label or a text field: text as it is (a view
/// into `data`), any other value as the text form writes it (`42`, `2.0`,
/// `(1.5 2)`), into `scratch`.
[[nodiscard]] std::string_view text_of( const messaging::Telegram &telegram,
                                        std::span<const std::byte> data,
                                        std::span<char> scratch ) noexcept
{
    if( telegram.type() == messaging::ValueType::text ) {
        const messaging::DataRef where = telegram.as_data();
        if( where.offset > data.size() || where.length > data.size() - where.offset ) {
            return {};
        }
        const auto *bytes = reinterpret_cast<const char *>( data.data() ) + where.offset;
        return { bytes, where.length };
    }
    const std::size_t length = messaging::write_value( telegram, data, scratch );
    return { scratch.data(), length };
}

/// A count or a uid from an integer: 0 to `UINT32_MAX`.
[[nodiscard]] std::uint32_t rows_of( std::int64_t value ) noexcept
{
    return static_cast<std::uint32_t>( std::clamp<std::int64_t>( value, 0, UINT32_MAX ) );
}

/// A number to show on a slider or a progress bar: an integer or a double.
[[nodiscard]] float number_of( const messaging::Telegram &telegram ) noexcept
{
    if( telegram.type() == messaging::ValueType::integer ) {
        return static_cast<float>( telegram.as_integer() );
    }
    return static_cast<float>( telegram.as_number() );
}

/// A layout's name, for a line: "(unnamed)" for a C++ one without.
[[nodiscard]] std::string_view name_of( const gui::Layout &layout ) noexcept
{
    return layout.name().empty() ? std::string_view( "(unnamed)" ) : layout.name();
}

/// Visit, in the layout's order, the widgets a screen keeps the state of:
/// each list, scroll pane and text field. A list's rows are its own, and
/// change as it scrolls: not visited.
template<typename Visitor>
void walk( gui::Actor &actor, Visitor &visitor ) noexcept
{
    if( auto *list = gui::actor_cast<gui::List>( &actor ) ) {
        visitor.list( *list );
        return;
    }
    if( auto *field = gui::actor_cast<gui::TextField>( &actor ) ) {
        visitor.field( *field );
        return;
    }
    if( auto *pane = gui::actor_cast<gui::ScrollPane>( &actor ) ) {
        visitor.pane( *pane );
    }
    auto *group = gui::actor_cast<gui::Group>( &actor );
    if( group == nullptr ) {
        return;
    }
    for( std::size_t i = 0; i < group->child_count(); ++i ) {
        walk( *group->child_at( i ), visitor );
    }
}

/// What a screen's widgets are, into its `Kept` (`K`): the first scrolls,
/// and the first text field with an edit not finished.
template<typename K>
struct Keeping final
{
        K &kept;
        std::size_t fields = 0;

        void scroll( float offset ) noexcept
        {
            if( kept.scrolls < kept.scroll.size() ) {
                kept.scroll[kept.scrolls++] = offset;
            }
        }
        void list( gui::List &list ) noexcept { scroll( list.scroll_y() ); }
        void pane( gui::ScrollPane &pane ) noexcept { scroll( pane.scroll_y() ); }
        void field( gui::TextField &field ) noexcept
        {
            const std::size_t at = fields++;
            if( kept.field != K::no_field || !field.edited() || at >= K::no_field ) {
                return;
            }
            const std::string_view text = field.text();
            std::size_t length = std::min( text.size(), kept.text.size() );
            // Cut where a character starts, never inside one.
            while( length > 0 && length < text.size() &&
                   ( static_cast<unsigned char>( text[length] ) & 0xC0U ) == 0x80U ) {
                --length;
            }
            const char *from = text.data(); // not text.data() in the call: length is cut
            std::copy_n( from, length, kept.text.data() );
            kept.text_length = static_cast<std::uint8_t>( length );
            kept.field = static_cast<std::uint8_t>( at );
        }
};

/// What was kept, put back into a screen built again: the same widgets, in
/// the same order.
template<typename K>
struct Putting final
{
        const K &kept;
        std::size_t scrolls = 0;
        std::size_t fields = 0;

        [[nodiscard]] std::optional<float> next() noexcept
        {
            const std::size_t at = scrolls++;
            return at < kept.scrolls ? std::optional<float>( kept.scroll[at] ) : std::nullopt;
        }
        void list( gui::List &list ) noexcept
        {
            // Its rows come from the model again: as far as they reach meanwhile.
            if( const std::optional<float> offset = next(); offset && *offset > 0.0F ) {
                list.restore_scroll( *offset );
            }
        }
        void pane( gui::ScrollPane &pane ) noexcept
        {
            if( const std::optional<float> offset = next() ) {
                pane.set_scroll_y( *offset );
            }
        }
        void field( gui::TextField &field ) noexcept
        {
            const std::size_t at = fields++;
            if( kept.field != K::no_field && at == kept.field ) {
                field.restore_edit( { kept.text.data(), kept.text_length } );
            }
        }
};

/// Lines into fixed storage: what the saved stack and `describe` write.
class LineWriter final
{
    public:
        explicit LineWriter( std::span<char> out ) noexcept
            : out_( out )
        {}

        void text( std::string_view text ) noexcept
        {
            if( full_ || text.size() > out_.size() - used_ ) {
                full_ = true;
                return;
            }
            std::copy( text.begin(), text.end(),
                       out_.begin() + static_cast<std::ptrdiff_t>( used_ ) );
            used_ += text.size();
        }

        void number( std::int64_t value ) noexcept
        {
            std::array<char, 24> digits{};
            const std::to_chars_result end =
                std::to_chars( digits.data(), digits.data() + digits.size(), value );
            text( { digits.data(), static_cast<std::size_t>( end.ptr - digits.data() ) } );
        }

        /// Each byte as two lowercase hex digits.
        void hex( std::string_view bytes ) noexcept
        {
            constexpr std::string_view digits = "0123456789abcdef";
            for( const char byte : bytes ) {
                const auto value = static_cast<unsigned char>( byte );
                const std::array<char, 2> pair{ digits[value >> 4U], digits[value & 0x0FU] };
                text( { pair.data(), pair.size() } );
            }
        }

        [[nodiscard]] std::string_view written() const noexcept { return { out_.data(), used_ }; }
        [[nodiscard]] bool full() const noexcept { return full_; }

    private:
        std::span<char> out_;
        std::size_t used_ = 0;
        bool full_ = false;
};

/// The first word of `line`, taken off it: up to a space, or the end.
[[nodiscard]] std::string_view take_word( std::string_view &line ) noexcept
{
    const std::size_t space = line.find( ' ' );
    const std::string_view word = line.substr( 0, space );
    line = space == std::string_view::npos ? std::string_view{} : line.substr( space + 1 );
    return word;
}

/// A whole number from `lowest` to `highest`; nothing when the word is not one.
[[nodiscard]] std::optional<std::int64_t> whole( std::string_view word, std::int64_t lowest,
                                                 std::int64_t highest ) noexcept
{
    std::int64_t value = 0;
    const char *begin = word.data();
    const char *end = begin + word.size();
    const std::from_chars_result read = std::from_chars( begin, end, value );
    if( word.empty() || read.ec != std::errc{} || read.ptr != end || value < lowest ||
        value > highest ) {
        return std::nullopt;
    }
    return value;
}

[[nodiscard]] int hex_digit( char digit ) noexcept
{
    if( digit >= '0' && digit <= '9' ) {
        return digit - '0';
    }
    if( digit >= 'a' && digit <= 'f' ) {
        return digit - 'a' + 10;
    }
    return -1;
}

/// The first line of a saved stack: what it is, and which form.
constexpr std::string_view saved_header = "squared screens 1";

/// A box in pixels, from the window's top left.
struct PixelBox final
{
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
};

[[nodiscard]] bool nothing_in( const PixelBox &box ) noexcept
{
    return box.width <= 0 || box.height <= 0;
}

[[nodiscard]] PixelBox union_of( const PixelBox &a, const PixelBox &b ) noexcept
{
    if( nothing_in( a ) ) {
        return b;
    }
    if( nothing_in( b ) ) {
        return a;
    }
    const int left = std::min( a.x, b.x );
    const int top = std::min( a.y, b.y );
    const int right = std::max( a.x + a.width, b.x + b.width );
    const int bottom = std::max( a.y + a.height, b.y + b.height );
    return { left, top, right - left, bottom - top };
}

} // namespace

/// A list shown, bound to a model's list: the widget, the list's names, and
/// what of it the cache keeps. The rows asked for (`asked`, the screen and a
/// screen each side) and their items' values stay in the cache, since the
/// model sends an item's values once, when it comes into the view.
struct Stage::ListBinding final
{
        Stage *stage = nullptr;
        gui::List *list = nullptr;
        messaging::Name rows{};
        messaging::Name count{};
        /// Which rows to ask for; sized when the list first has a height.
        messaging::ListWindow window{ 1 };
        /// The rows last asked for, kept in the cache.
        messaging::RowSpan asked{};
        /// The item kept for each row asked for, at the row modulo its size; 0: none yet.
        std::vector<std::uint32_t> kept;
        /// What a row shows of its item: `item.name`, `item.count`, ...
        std::array<messaging::Name, max_row_values> values{};
        std::uint8_t value_count = 0;
        /// The screen (`screen_owner`) or a pane's slot.
        std::uint8_t owner = 0;
        /// The reset, or the last view, found the Telegraph full: again next frame.
        bool reset_unsent = false;
        bool view_unsent = false;
        /// Said once that the cache keeps fewer rows than the list shows.
        bool told_short = false;
};

/// What a window has. Made whole or not at all: the members are made in
/// order, the skin loaded into the widgets' own before the painter, which
/// needs its font, is made; `loaded` says whether it all came.
struct Stage::Drawing final
{
        Drawing( files::FileSystem &files, float pixels_per_unit, const gui::Tokens &tokens,
                 std::string &why );

        /// The skin's styles drawn from `tokens` (gui::apply_tokens), the art
        /// made again for their radius and stroke: false, with `why`, when
        /// the art's texture cannot be made.
        [[nodiscard]] bool restyle( const gui::Tokens &tokens, std::string &why );

        graphics::TextureAtlas atlas;
        /// The look's art (gui::make_token_art), its pixels kept for a lost
        /// context: the token skin's shapes, drawn tinted.
        std::unique_ptr<graphics::Texture> look;
        /// Looks drawn before (set_look): kept, as a drawable not made again
        /// may still draw from one, until the window goes.
        std::vector<std::unique_ptr<graphics::Texture>> earlier_looks;
        /// The font's page when it is baked from the skin's default.ttf (at
        /// the window's density); else the font's page is in the atlas.
        std::unique_ptr<graphics::Texture> glyphs;
        /// The styles' and the painter's font: theirs to read (gui::FontPtr),
        /// ours to bake again in place.
        std::shared_ptr<gui::FontResource> font;
        graphics::SpriteBatch batch;
        gui::Ui ui{ logical_short_side, logical_short_side };
        /// What the screen shown takes Back for (Stage::take_back), and its context.
        BackHook back_hook = nullptr;
        void *back_context = nullptr;
        /// Who asked for the widgets' pictures (Stage::picture_widgets), and its context.
        PicturesHook pictures = nullptr;
        void *pictures_context = nullptr;
        /// The pixels to a unit the font was baked at (0: the atlas's font,
        /// never baked again). Before `loaded`, whose making sets it.
        float baked_at = 0.0F;
        bool loaded;
        graphics::OrthographicCamera camera{ logical_short_side, logical_short_side };
        gui::BatchPainter painter{ batch, font.get() };

        /// The fingers down, in pixels, and the pinch two of them make (12.6b).
        struct Pinch final
        {
                struct Finger final
                {
                        std::int64_t id = 0;
                        float x = 0.0F;
                        float y = 0.0F;
                };
                std::array<Finger, 4> down{};
                std::int64_t first = 0;
                std::int64_t second = 0;
                /// The fingers' distance, in pixels, as the pinch began, then as it started to zoom.
                float span = 0.0F;
                float scale = 1.0F;
                /// Their middle, in logical units: what a widget that has the pinch is told.
                float middle_x = 0.0F;
                float middle_y = 0.0F;
                std::uint8_t count = 0;
                /// The zoom, in steps, as the pinch began.
                std::uint8_t start_steps = 0;
                /// Two fingers down: their pointer events are the pinch's.
                bool pinching = false;
                /// They moved past the slop: the scale counts.
                bool zooming = false;
                /// A widget took it (`gui::Widget::pinch`): the UI is not zoomed.
                bool claimed = false;
                /// It ended with fingers down: theirs reach nothing until all are up.
                bool swallowing = false;
                /// When the second finger came down: a tap is quick.
                std::chrono::steady_clock::time_point began{};
        } pinch;

        /// What the frames drew, so a frame draws only what changed and what
        /// the buffer it draws into lacks (graphics::Context::buffer_age).
        struct Redraw final
        {
                /// What changed in each of the last frames drawn, newest first.
                std::array<PixelBox, 3> drawn{};
                /// What prepare_frame() found changed, in logical units.
                gui::Rectangle area{};
                /// The context and size the last frame was drawn for.
                std::uint64_t generation = 0;
                int pixel_width = 0;
                int pixel_height = 0;
                /// How many of `drawn` are known.
                std::uint8_t history = 0;
                /// prepare_frame() ran for this frame.
                bool prepared = false;
                /// The last frame drew something: one more follows it.
                bool drew = false;
                /// The next frame is drawn whole.
                bool whole = true;
        } redraw;

        /// What a C++ screen writes into, and the table it wrote. Last, so
        /// the window's size is the rest plus exactly this.
        struct Scratch final
        {
                std::array<gui::LayoutNode, scratch_nodes> nodes{};
                std::array<char, scratch_text> text{};
                std::array<float, scratch_numbers> numbers{};
                std::array<gui::NodeExtra, scratch_extras> extras{};
                std::array<gui::ClassRule, scratch_rules> rules{};
                gui::Layout written;
        } scratch;

        /// The bound widgets of the screen and its panes, and their lists.
        /// After the scratch, so the window's size is the rest plus these.
        std::array<Binding, max_bindings> bindings{};
        std::array<ListBinding, max_lists> lists{};

    private:
        /// Load the skin from `files` into the widgets': false, with `why`, when it cannot be.
        [[nodiscard]] bool load( files::FileSystem &files, float pixels_per_unit,
                                 const gui::Tokens &tokens, std::string &why );
        [[nodiscard]] bool load_font( files::FileSystem &files, std::string &why );
        [[nodiscard]] bool bake_font( files::FileSystem &files, float pixels_per_unit );

    public:
        /**
         * The font baked again at `pixels_per_unit` (a new zoom or window
         * size), in place: the styles and the painter keep pointing at the
         * same FontResource, and the old page goes. False, the font as it
         * was, when it was never baked or the bake fails.
         */
        [[nodiscard]] bool bake_again( files::FileSystem &files, float pixels_per_unit );
};

Stage::Drawing::Drawing( files::FileSystem &files, float pixels_per_unit, const gui::Tokens &tokens,
                         std::string &why )
    : loaded( load( files, pixels_per_unit, tokens, why ) )
{
    // Fills from the skin's white region share the atlas page with every
    // widget: no texture switch, so no extra draw call.
    const graphics::AtlasRegion *white = atlas.find_region( "white" );
    if( loaded && !painter.set_fill_source( white != nullptr ? &white->region() : nullptr ) ) {
        why = "the skin has no white region to fill with";
        loaded = false;
    }
}

bool Stage::Drawing::bake_font( files::FileSystem &files, float pixels_per_unit )
{
    // The skin's default.fnt names its size (BMFont's info size): the same
    // font from default.ttf, at that size in this window's pixels, then
    // drawn at 1/pixels_per_unit, takes the room the bitmap font did, sharp,
    // with what the bitmap font has not (accents, dashes, the ellipsis,
    // arrows, check marks), and the system's fonts for what it has not.
    const std::string directory( skin_directory );
    const files::FileTextResult fnt = files.internal( directory + "/default.fnt" ).read_string();
    const files::FileReadResult ttf = files.internal( directory + "/default.ttf" ).read_bytes();
    if( !fnt.has_value() || !ttf.has_value() || !std::isfinite( pixels_per_unit ) ||
        pixels_per_unit <= 0.0F ) {
        return false;
    }
    graphics::BitmapFont sized;
    if( !sized.load( *fnt ).has_value() || sized.info().size <= 0 ) {
        return false;
    }
    const float wanted = static_cast<float>( sized.info().size ) * pixels_per_unit;
    const auto pixels = static_cast<std::uint16_t>( std::clamp( std::lround( wanted ), 6L, 256L ) );
    font::Face face;
    if( !face.open_memory( *ttf ).has_value() ) {
        return false;
    }
    font::FontSet fonts;
    if( !fonts.add( std::move( face ) ).has_value() ) {
        return false;
    }
    static_cast<void>( fonts.add_system_fallbacks() );
    std::optional<font::BakedFont> baked =
        font::bake( fonts, font::interface_codes(), pixels, "default.ttf" );
    graphics::BitmapFont bitmap;
    if( !baked || !bitmap.load( baked->descriptor ).has_value() ) {
        return false;
    }
    auto page = std::make_unique<graphics::Texture>();
    if( !page->create_alpha(
            baked->width, baked->height, baked->coverage.data(),
            { graphics::TextureRecoveryPolicy::RetainPixels, nullptr, nullptr } ) ) {
        return false;
    }
    page->set_filter( graphics::TextureFilter::Linear, graphics::TextureFilter::Linear );
    std::vector<graphics::TextureRegion> pages{ graphics::TextureRegion( *page ) };
    auto resource = std::make_shared<gui::FontResource>(
        "default.fnt", std::move( bitmap ), std::move( pages ),
        static_cast<float>( sized.info().size ) / static_cast<float>( pixels ) );
    if( !resource->resolved() ) {
        return false;
    }
    glyphs = std::move( page );
    if( font != nullptr && baked_at > 0.0F ) {
        *font = std::move( *resource ); // the styles and the painter hold this one
    } else {
        font = std::move( resource );
    }
    baked_at = pixels_per_unit;
    return true;
}

bool Stage::Drawing::bake_again( files::FileSystem &files, float pixels_per_unit )
{
    if( baked_at <= 0.0F || font == nullptr ) {
        return false;
    }
    // The texture the font draws from is swapped with it; the old one is
    // freed here, between frames, as no draw is queued in the batch.
    return bake_font( files, pixels_per_unit );
}

bool Stage::Drawing::load_font( files::FileSystem &files, std::string &why )
{
    const std::string path = std::string( skin_directory ) + "/default.fnt";
    const files::FileTextResult text = files.internal( path ).read_string();
    if( !text.has_value() ) {
        why = path + " could not be read";
        return false;
    }
    graphics::BitmapFont bitmap;
    if( const graphics::BitmapFontResult parsed = bitmap.load( *text ); !parsed.has_value() ) {
        why = path + " line " + std::to_string( parsed.error().at ) + ": " + parsed.error().what();
        return false;
    }
    // A skin packs the font's page into its atlas, under the page file's stem.
    std::vector<graphics::TextureRegion> pages;
    for( const graphics::BitmapFontPage &page : bitmap.pages() ) {
        const graphics::AtlasRegion *packed = atlas.find_region( region_name_of( page.file ) );
        if( packed == nullptr ) {
            why = "the font's page is not in the atlas: " + page.file;
            return false;
        }
        pages.push_back( packed->region() );
    }
    font = std::make_shared<gui::FontResource>( "default.fnt", std::move( bitmap ),
                                                std::move( pages ) );
    if( !font->resolved() ) {
        why = path + ": the font did not resolve";
        return false;
    }
    return true;
}

bool Stage::Drawing::load( files::FileSystem &files, float pixels_per_unit,
                           const gui::Tokens &tokens, std::string &why )
{
    const std::string directory( skin_directory );
    if( !atlas.load( files.internal( directory + "/uiskin.atlas" ) ) ) {
        why = directory + "/uiskin.atlas could not be loaded";
        return false;
    }
    if( !bake_font( files, pixels_per_unit ) && !load_font( files, why ) ) {
        return false;
    }
    const files::FileTextResult json = files.internal( directory + "/uiskin.json" ).read_string();
    if( !json.has_value() ) {
        why = directory + "/uiskin.json could not be read";
        return false;
    }
    gui::SkinLoadReport report;
    const auto drawables = [this]( std::string_view name ) {
        return gui::resolve_atlas_drawable( atlas, name );
    };
    const auto fonts = [this]( std::string_view, std::string_view ) { return font; };
    if( !gui::load_libgdx_skin( ui.skin(), *json, drawables, fonts, report ) ) {
        why = directory + "/uiskin.json:";
        for( const gui::SkinLoadIssue &issue : report.issues ) {
            if( issue.severity == gui::SkinLoadSeverity::error ) {
                why += " " + issue.message;
                break;
            }
        }
        return false;
    }
    if( !batch.initialize() ) {
        why = "the sprite batch could not be made";
        return false;
    }
    // The look, over the atlas skin: every style drawn from the tokens
    // (gui::apply_tokens), the atlas keeping the font and what tokens do not
    // name. The default look is sqterm's dark palette (set_look: another).
    return restyle( tokens, why );
}

bool Stage::Drawing::restyle( const gui::Tokens &tokens, std::string &why )
{
    const gui::TokenArt art = gui::make_token_art( tokens );
    auto made = std::make_unique<graphics::Texture>();
    if( !made->create_rgba(
            art.width, art.height, art.pixels.data(),
            { graphics::TextureRecoveryPolicy::RetainPixels, nullptr, nullptr } ) ) {
        why = "the look's art could not be made into a texture";
        return false;
    }
    made->set_filter( graphics::TextureFilter::Linear, graphics::TextureFilter::Linear );
    gui::apply_tokens( ui.skin(), tokens, gui::token_regions( *made, art ) );
    if( look != nullptr ) {
        earlier_looks.push_back( std::move( look ) );
    }
    look = std::move( made );
    return true;
}

Stage::Stage( messaging::TelegraphUi &telegraph ) noexcept
    : telegraph_( telegraph )
{
    for( Pane &pane : panes_ ) {
        pane.stage = this;
    }
}

Stage::~Stage() = default;

gui::Ui *Stage::ui() noexcept
{
    return drawing_ != nullptr ? &drawing_->ui : nullptr;
}

void Stage::show_keyboard( bool shown )
{
    if( drawing_ != nullptr ) {
        drawing_->ui.show_keyboard( shown );
    }
}

void Stage::toggle_keyboard()
{
    if( drawing_ != nullptr ) {
        drawing_->ui.toggle_keyboard();
    }
}

bool Stage::focus( gui::Widget &widget )
{
    return drawing_ != nullptr && drawing_->ui.focus( widget );
}

bool Stage::keyboard_shown() noexcept
{
    return drawing_ != nullptr && drawing_->ui.keyboard_shown();
}

void Stage::say( const char *format, ... ) noexcept
{
    std::array<char, 256> line{};
    va_list arguments;
    va_start( arguments, format );
    const int written = std::vsnprintf( line.data(), line.size(), format, arguments );
    va_end( arguments );
    if( written < 0 ) {
        return;
    }
    const auto length = std::min( static_cast<std::size_t>( written ), line.size() - 1 );
    report_( std::string_view( line.data(), length ) );
}

// --- the window ------------------------------------------------------------

float Stage::pixels_per_unit() const noexcept
{
    return logical_width_ > 0.0F ? static_cast<float>( pixel_width_ ) / logical_width_ : 0.0F;
}

void Stage::on_surface( SurfaceHook hook, void *context ) noexcept
{
    surface_hook_ = hook;
    surface_context_ = hook != nullptr ? context : nullptr;
}

void Stage::after_next_frame( FrameHook hook, void *context ) noexcept
{
    frame_hook_ = hook;
    frame_context_ = hook != nullptr ? context : nullptr;
}

bool Stage::on_files_moved( FilesMoved moved, void *context ) noexcept
{
    for( auto &[told, with] : files_moved_ ) {
        if( told == moved && with == context ) {
            return true;
        }
        if( told == nullptr ) {
            told = moved;
            with = context;
            return true;
        }
    }
    return false;
}

void Stage::attach( app::Runtime &runtime )
{
    const files::FileSystem *before = files_;
    files_ = &runtime.files;
    if( before != nullptr && before != files_ ) {
        for( const auto &[told, with] : files_moved_ ) {
            if( told != nullptr ) {
                told( with, *files_ );
            }
        }
    }
    if( zoom_steps_ == 0 ) {
        read_zoom(); // once a process: the last one's, or 100
    }
    keep_shown(); // a window made again without a detach: what it showed is kept
    unbind_all();
    drawing_.reset();
    failed_ = false;
    // The one allocation a window makes here, besides what the skin holds:
    // the skin's pieces, the batch, the camera, the painter, the widgets,
    // and the scratch a C++ screen writes into. The widgets hold standard
    // containers, whose sizes are the library's: libc++'s, everywhere since
    // 2026-11-02 (64-bit; libstdc++ made it 184 more). 1760 since 12.6b: the
    // fingers a pinch follows (104) and the Ui's pinch owner (8); 1800 since
    // the skin's touchpad styles (40).
    // 1.35.0: 17880, its nodes' extras (64 of 6 bytes) and the Layout's span of them (16).
    // 1.36.0: 18664, its nodes' class rules (64 of 12 bytes) and the Layout's span of them (16).
    static_assert( sizeof( Drawing::Scratch ) == 18664 );
    static_assert( sizeof( Binding ) == 32 );
    static_assert( sizeof( ListBinding ) == 160 );
    static_assert( sizeof( Kept ) == 148 );
    static_assert( max_lists <= 4, "Binding::list is two bits" );
    constexpr std::size_t tables = sizeof( Drawing::Scratch ) + max_bindings * 32 + max_lists * 160;
    // 1.10.0: 1912, the Ui's popups (64) and the skin's choice styles (40).
    // 1.11.0: 1968, the Ui's text input host (16) and the skin's number field styles (40).
    // 1.13.0: 2008, the skin's help marker styles (40).
    // 1.16.0: 2048, the skin's tabbed pane styles (40).
    // 1.17.0: 2056, the window's size classes in the Ui's root (2, padded to 8).
    // 1.18.0: 2096, the skin's drawer styles (40).
    // 1.28.0: 2112, the Ui's root told when a subtree leaves (16).
    // 1.30.0: 2152, the skin's card styles (40).
    // 1.33.0: 2160, when a pinch began (8): a two-finger tap is quick.
    // 1.54.0: 2168, the baked font's page (8).
    // 1.56.0: 2208, the skin's code styles (40).
    // 1.59.0: 2232, the looks drawn before (24).
    // 1.65.0: 2352, what the frames drew (88), the Ui's signature and what
    // left the screen (24), and its root's next frame (8).
    // 1.66.0: 2392, the skin's tree styles (40).
    // 1.67.0: 2432, the skin's context menu styles (40).
    // 1.69.0, later: 2416, a close waiting for the input marked on its popup,
    // where the Ui kept an optional index (16).
    // 2026-12-16: 2424, the skin's reduce motion (1, padded to 8).
    // 2026-12-18: 2432, the atlas texture's native context (8): a texture
    // that outlived its activity knows to upload again.
    // 2026-12-22: 2440, the Ui's root holds the clipboard (8): text fields'
    // Copy, Cut and Paste find it.
    // 2026-12-23: 2456, what the screen shown takes Back for, and its
    // context (16; plugin Sprint 6b).
    // 1.79.0: 2480, who asked for the widgets' pictures (16), and the units
    // a dp is in the Ui's root (4, padded to 8).
    static_assert( sizeof( Drawing ) == 2480 + tables );
    // The skin is compiled in: the app's own files are not read for it.
    files::FileSystem &skin = skin_files_ != nullptr ? *skin_files_ : default_skin_files();
    std::string why;
    // The window's density, as resize will make it: the font is baked at it.
    const int short_pixels =
        std::min( runtime.graphics.pixel_width(), runtime.graphics.pixel_height() );
    const float side = logical_short_side * 100.0F / static_cast<float>( zoom() );
    const float pixels_per_unit =
        short_pixels > 0 ? static_cast<float>( short_pixels ) / side : 1.0F;
    auto drawing = std::make_unique<Drawing>( skin, pixels_per_unit, look(), why );
    if( !drawing->loaded ) {
        failed_ = true;
        say( "stage: the skin did not load: %s", why.c_str() );
        return;
    }
    drawing_ = std::move( drawing );
    drawing_->ui.skin().reduce_motion = reduce_motion_;
    drawing_->ui.set_text_input_service( text_input_ );
    drawing_->ui.set_clipboard_service( clipboard_ );
    resize( runtime.graphics.pixel_width(), runtime.graphics.pixel_height() );
    show_top();
}

void Stage::set_look( const gui::Tokens &tokens )
{
    look_ = std::make_unique<gui::Tokens>( tokens );
    if( drawing_ == nullptr ) {
        return; // the next window's
    }
    std::string why;
    if( !drawing_->restyle( tokens, why ) ) {
        say( "stage: the look did not change: %s", why.c_str() );
        return;
    }
    // Measured again in the new look's sizes (its padding, its touch), and
    // drawn again whole: the ground behind the screen is the look's too.
    if( gui::Widget *content = drawing_->ui.content() ) {
        content->invalidate_tree();
    }
    drawing_->redraw.whole = true;
}

void Stage::set_reduce_motion( bool on ) noexcept
{
    if( on == reduce_motion_ ) {
        return;
    }
    reduce_motion_ = on;
    if( drawing_ == nullptr ) {
        return; // the next window's
    }
    drawing_->ui.skin().reduce_motion = on;
    if( gui::Widget *content = drawing_->ui.content() ) {
        content->invalidate_tree(); // laid out again, each reads it there
    }
}

void Stage::detach() noexcept
{
    // What the screen and its panes show is kept for the next window; the
    // cache may let their values go; then the panes' windows go too.
    keep_shown();
    unbind_all();
    drawing_.reset();
    for( Pane &pane : panes_ ) {
        pane.frame = nullptr;
    }
}

void Stage::clear() noexcept
{
    depth_ = 0;
    pending_count_ = 0;
    broken_ = false;
    leave_ = false;
    background_ = false;
    screens_.fill( {} );
    kept_.fill( {} );
    drop_panes();
    // The added screens and custom makers stay: they are the app's for the
    // process (static entries and function pointers), adding one again is a
    // no-op, and an owner kept for the process, as start_settings' Settings
    // or a game's own, adds them only once. Cleared, the next launch's
    // Settings showed "no custom type settings_view" (Dec 2026).
    if( drawing_ != nullptr ) {
        show_top();
    }
}

void Stage::set_clipboard( app::ClipboardService *service ) noexcept
{
    clipboard_ = service;
    if( gui::Ui *widgets = ui() ) {
        widgets->set_clipboard_service( service ); // its text fields' Copy, Cut and Paste
    }
}

void Stage::set_text_input_service( app::TextInputService *service ) noexcept
{
    text_input_ = service;
    if( gui::Ui *widgets = ui() ) {
        widgets->set_text_input_service( service );
    }
}

void Stage::resize( int pixel_width, int pixel_height ) noexcept
{
    pixel_width_ = pixel_width;
    pixel_height_ = pixel_height;
    const float width = static_cast<float>( pixel_width );
    const float height = static_cast<float>( pixel_height );
    // Zoomed in, the shorter side has fewer units, and each is bigger.
    const float side = logical_short_side * 100.0F / static_cast<float>( zoom() );
    if( pixel_width <= 0 || pixel_height <= 0 ) {
        logical_width_ = side;
        logical_height_ = side * 16.0F / 9.0F;
    } else if( width <= height ) {
        logical_width_ = side;
        logical_height_ = side * height / width;
    } else {
        logical_width_ = side * width / height;
        logical_height_ = side;
    }
    if( drawing_ == nullptr ) {
        return;
    }
    drawing_->camera.set_viewport( logical_width_, logical_height_ );
    // set_viewport leaves the position: centring it puts (0,0) at the top left.
    drawing_->camera.set_position( logical_width_ * 0.5F, logical_height_ * 0.5F );
    drawing_->camera.update();
    drawing_->painter.set_viewport( logical_width_, logical_height_, pixel_width, pixel_height );
    drawing_->ui.resize( logical_width_, logical_height_ );
    drawing_->redraw.whole = true;
    set_safe_area( safe_area_ );
}

void Stage::settle() noexcept
{
    bake_font_again();
    // A rotation brings a size and new insets, often one call each: laid
    // out once, with both, and nothing built again.
    if( layout_due_ ) {
        lay_out();
    }
}

float Stage::font_baked_at() const noexcept
{
    return drawing_ != nullptr ? drawing_->baked_at : 0.0F;
}

void Stage::bake_font_again() noexcept
{
    // A new zoom or window size: the font is baked again at the new pixels
    // to a unit, so text stays sharp with no restart. Not while a pinch
    // zooms or a finger holds a widget (Settings' Zoom slider dragged): a
    // bake is a few milliseconds, so it waits for the finger to lift, and
    // the text is drawn scaled until then. Not for a change under a
    // hundredth, which no one sees.
    if( drawing_ == nullptr || drawing_->baked_at <= 0.0F || drawing_->pinch.pinching ||
        drawing_->ui.held() ) {
        return;
    }
    const float now = pixels_per_unit();
    const float was = drawing_->baked_at;
    if( now <= 0.0F || std::abs( now - was ) <= was * 0.01F ) {
        return;
    }
    files::FileSystem &skin = skin_files_ != nullptr ? *skin_files_ : default_skin_files();
    if( !drawing_->bake_again( skin, now ) ) {
        drawing_->baked_at = now; // tried once at this size; the font stays as it was
        return;
    }
    // Measured again with the new glyphs, and drawn again whole.
    if( gui::Widget *content = drawing_->ui.content() ) {
        content->invalidate_tree();
    }
    drawing_->redraw.whole = true;
}

void Stage::set_safe_area( const app::SafeArea &area ) noexcept
{
    safe_area_ = area;
    gui::Ui *widgets = ui();
    if( widgets == nullptr || pixel_width_ <= 0 || pixel_height_ <= 0 ) {
        return;
    }
    // Measured in pixels; the widgets live in logical units.
    const float x = logical_width_ / static_cast<float>( pixel_width_ );
    const float y = logical_height_ / static_cast<float>( pixel_height_ );
    const float left = static_cast<float>( area.left ) * x;
    const float top = static_cast<float>( area.top ) * y;
    const float right = static_cast<float>( area.right ) * x;
    const float bottom = static_cast<float>( area.bottom ) * y;
    widgets->set_safe_area( gui::Insets{ left, top, right, bottom } );
    classify();
    layout_due_ = true;
}

void Stage::set_density( int dots_per_inch ) noexcept
{
    density_ = static_cast<std::uint16_t>( std::clamp( dots_per_inch, 0, 4000 ) );
    classify();
}

gui::LayoutClass Stage::layout_class() noexcept
{
    gui::Ui *widgets = ui();
    return widgets != nullptr ? widgets->layout_class() : gui::LayoutClass{};
}

void Stage::classify() noexcept
{
    gui::Ui *widgets = ui();
    if( widgets == nullptr || pixel_width_ <= 0 || pixel_height_ <= 0 ) {
        return;
    }
    // In dp, a 160th of an inch, from the density: squared's own units make
    // every shorter side 720, so a tablet would read as a big phone. Not told
    // the density: a phone's, its shorter side 400 dp.
    const auto shorter = static_cast<float>( std::min( pixel_width_, pixel_height_ ) );
    const float dp = density_ > 0 ? 160.0F / static_cast<float>( density_ ) : 400.0F / shorter;
    const auto across = static_cast<float>( pixel_width_ - safe_area_.left - safe_area_.right );
    const auto down = static_cast<float>( pixel_height_ - safe_area_.top - safe_area_.bottom );
    widgets->set_layout_class(
        gui::layout_class_for( std::max( 0.0F, across ) * dp, std::max( 0.0F, down ) * dp ) );
    if( const float pixels = pixels_per_unit(); pixels > 0.0F ) {
        widgets->set_units_per_dp( 1.0F / ( dp * pixels ) );
    }
}

void Stage::surface_created( graphics::Context &graphics ) noexcept
{
    if( drawing_ == nullptr ) {
        return;
    }
    // A first context loses nothing, and restore() knows it.
    if( !drawing_->atlas.restore( graphics ) || !drawing_->batch.restore( graphics ) ||
        ( drawing_->look && !drawing_->look->restore( graphics ) ) ) {
        say( "stage: the skin's textures did not come back" );
    }
    // The app's own textures, before its widgets are made again over them.
    if( surface_hook_ != nullptr ) {
        surface_hook_( surface_context_, graphics );
    }
    resize( graphics.pixel_width(), graphics.pixel_height() );
    if( !graphics.resources_preserved() ) {
        keep_shown(); // the screen is built again: its scrolls and edit with it
        show_top();
    }
}

// --- frames ----------------------------------------------------------------

bool Stage::event( const app::Event &event )
{
    using Type = app::Event::Type;
    gui::Ui *widgets = ui();
    if( widgets == nullptr ) {
        return false;
    }
    if( event.type == Type::Resize ) {
        return true; // the platform calls resize() with the pixels
    }
    settle(); // a finger lands where the widgets are now
    app::Event translated = event;
    if( is_pointer( event.type ) && pixel_width_ > 0 && pixel_height_ > 0 ) {
        translated.x = event.x * logical_width_ / static_cast<float>( pixel_width_ );
        translated.y = event.y * logical_height_ / static_cast<float>( pixel_height_ );
    }
    if( event.type == Type::Pause ) {
        end_pinch(); // the fingers' ups may never come
        drawing_->pinch = {};
    }
    // Android's Back comes twice: a cancel as it goes down, which closes the
    // popup on top, then the request as it comes up. One press, one step back.
    const std::size_t popups = widgets->count();
    if( event.type == Type::KeyDown ) {
        back_closed_ = false; // another press
    }
    if( event.type == Type::BackRequested && back_closed_ ) {
        back_closed_ = false;
        return true;
    }
    dispatching_ = true;
    // Two fingers are a pinch: the widget under them takes it, or the UI zooms.
    const bool handled = pinched( event ) || widgets->event( translated ) ||
                         ( event.type == Type::BackRequested && popups > 0 &&
                           widgets->navigation( app::Navigation::cancel ) );
    if( event.type == Type::NavigationInput && event.navigation == app::Navigation::cancel ) {
        back_closed_ = widgets->count() < popups;
    }
    dispatching_ = false;
    flush();
    if( handled ) {
        return true;
    }
    if( event.type == Type::BackRequested ) {
        return back();
    }
    return false;
}

// --- the pinch (12.6b) ------------------------------------------------------

int Stage::zoom() const noexcept
{
    return ( zoom_steps_ == 0 ? unzoomed_steps : static_cast<int>( zoom_steps_ ) ) * zoom_step;
}

void Stage::set_zoom( int percent ) noexcept
{
    const int clamped = std::clamp( percent, zoom_least(), zoom_most() );
    zoom_to( ( clamped + zoom_step / 2 ) / zoom_step );
    keep_zoom();
}

void Stage::set_zoom_range( int least, int most ) noexcept
{
    const auto steps = []( int percent ) {
        return ( std::clamp( percent, least_zoom, most_zoom ) + zoom_step / 2 ) / zoom_step;
    };
    int low = steps( least );
    int high = steps( most );
    if( low > high ) {
        std::swap( low, high );
    }
    least_steps_ = static_cast<std::uint8_t>( static_cast<unsigned>( low ) & 0x3FU );
    most_steps_ = static_cast<std::uint8_t>( static_cast<unsigned>( high ) & 0x3FU );
    if( zoom_steps_ == 0 ) {
        return; // not read yet: read_zoom keeps to the range
    }
    const int now = zoom() / zoom_step;
    if( now < low || now > high ) {
        zoom_to( std::clamp( now, low, high ) );
        keep_zoom();
    }
}

void Stage::pinch_zoom( bool on ) noexcept
{
    no_pinch_ = on ? 0U : 1U;
    if( on || drawing_ == nullptr ) {
        return;
    }
    // Off during a pinch: it ends here, and its fingers reach nothing until
    // they are lifted (the first one's press was cancelled as it began).
    Drawing::Pinch &pinch = drawing_->pinch;
    if( pinch.pinching ) {
        end_pinch();
        pinch.swallowing = pinch.count > 0;
    } else if( !pinch.swallowing ) {
        pinch.count = 0; // one finger down: the widgets have it, as they will
    }
}

void Stage::zoom_to( int steps ) noexcept
{
    const int clamped =
        std::clamp( steps, static_cast<int>( least_steps_ ), static_cast<int>( most_steps_ ) );
    if( clamped == static_cast<int>( zoom_steps_ ) ) {
        return;
    }
    zoom_steps_ = static_cast<std::uint8_t>( static_cast<unsigned>( clamped ) & 0x7FU );
    // The logical size from the new zoom; laid out once, at the next event or frame.
    resize( pixel_width_, pixel_height_ );
}

void Stage::read_zoom() noexcept
{
    int steps = unzoomed_steps;
    if( files_ != nullptr ) {
        const files::FileReadResult read = files_->read( files::FileType::Local, zoom_file );
        if( read.has_value() ) {
            const auto *text = reinterpret_cast<const char *>( read->data() );
            int percent = 0;
            const auto parsed = std::from_chars( text, text + read->size(), percent );
            if( parsed.ec == std::errc{} ) {
                const int clamped = std::clamp( percent, zoom_least(), zoom_most() );
                steps = ( clamped + zoom_step / 2 ) / zoom_step;
            } else {
                say( "stage: %s holds no zoom: 100%%", zoom_file.data() );
            }
        }
    }
    zoom_steps_ = static_cast<std::uint8_t>( static_cast<unsigned>( steps ) & 0x7FU );
}

void Stage::keep_zoom() noexcept
{
    if( files_ == nullptr ) {
        return;
    }
    std::array<char, 8> text{};
    const auto written = std::to_chars( text.data(), text.data() + text.size() - 1, zoom() );
    *written.ptr = '\n';
    const auto size = static_cast<std::size_t>( written.ptr + 1 - text.data() );
    const files::FileResult kept = files_->write_atomically(
        files::FileType::Local, zoom_file, std::as_bytes( std::span( text.data(), size ) ) );
    if( !kept.has_value() && kept.error().code != files::FileErrorCode::NotSupported ) {
        say( "stage: the zoom could not be kept: %s", kept.error().what() );
    }
}

bool Stage::pinched( const app::Event &event ) noexcept
{
    using Type = app::Event::Type;
    if( drawing_ == nullptr || !is_pointer( event.type ) || pixel_width_ <= 0 ||
        pixel_height_ <= 0 ) {
        return false;
    }
    // Off: none, but the fingers of a pinch it ended, until they are lifted.
    if( no_pinch_ != 0 && !drawing_->pinch.swallowing ) {
        return false;
    }
    using Finger = Drawing::Pinch::Finger;
    Drawing::Pinch &pinch = drawing_->pinch;
    const auto down = std::span( pinch.down ).first( pinch.count );
    const auto found = std::ranges::find( down, event.pointer_id, &Finger::id );
    Finger *finger = found != down.end() ? &*found : nullptr;
    const bool ours =
        pinch.pinching && ( event.pointer_id == pinch.first || event.pointer_id == pinch.second );
    const float to_x = logical_width_ / static_cast<float>( pixel_width_ );
    const float to_y = logical_height_ / static_cast<float>( pixel_height_ );

    if( event.type == Type::PointerDown ) {
        if( finger == nullptr && pinch.count < pinch.down.size() ) {
            finger = &pinch.down[pinch.count++];
        }
        if( finger != nullptr ) {
            *finger = { event.pointer_id, event.x, event.y };
        }
        if( pinch.pinching || pinch.swallowing ) {
            return true; // a third finger
        }
        if( pinch.count != 2 ) {
            return false;
        }
        // The second finger: a pinch, unless what the first is on keeps its
        // fingers (two pads held at once): then a press of its own.
        const Finger first = pinch.down[0];
        const Finger second = pinch.down[1];
        if( drawing_->ui.keeps_fingers( first.x * to_x, first.y * to_y ) ) {
            return false;
        }
        // A pinch. The first one's press ends without a click.
        pinch.pinching = true;
        pinch.zooming = false;
        pinch.first = first.id;
        pinch.second = second.id;
        pinch.span = std::hypot( second.x - first.x, second.y - first.y );
        pinch.scale = 1.0F;
        pinch.middle_x = ( first.x + second.x ) * 0.5F * to_x;
        pinch.middle_y = ( first.y + second.y ) * 0.5F * to_y;
        pinch.start_steps = static_cast<std::uint8_t>( zoom() / zoom_step );
        pinch.began = std::chrono::steady_clock::now();
        gui::Ui &widgets = drawing_->ui;
        static_cast<void>( widgets.pointer( gui::PointerAction::cancel, first.x * to_x,
                                            first.y * to_y, 0, first.id ) );
        pinch.claimed =
            widgets.pinch( { gui::PinchPhase::begin, 1.0F, pinch.middle_x, pinch.middle_y } );
        return true;
    }

    if( event.type == Type::PointerMove ) {
        if( finger != nullptr ) {
            finger->x = event.x;
            finger->y = event.y;
        }
        if( !ours ) {
            return pinch.pinching || pinch.swallowing;
        }
        const auto a = std::ranges::find( down, pinch.first, &Finger::id );
        const auto b = std::ranges::find( down, pinch.second, &Finger::id );
        if( a == down.end() || b == down.end() ) {
            return true;
        }
        const float distance = std::hypot( b->x - a->x, b->y - a->y );
        pinch.middle_x = ( a->x + b->x ) * 0.5F * to_x;
        pinch.middle_y = ( a->y + b->y ) * 0.5F * to_y;
        if( !pinch.zooming ) {
            const float slop =
                pinch_slop * static_cast<float>( std::min( pixel_width_, pixel_height_ ) );
            if( std::abs( distance - pinch.span ) <= slop ) {
                return true;
            }
            // Past the slop: the scale is from here, so it starts at 1, no jump.
            pinch.zooming = true;
            pinch.span = std::max( distance, 1.0F );
            return true;
        }
        pinch.scale = distance / pinch.span;
        if( pinch.claimed ) {
            static_cast<void>( drawing_->ui.pinch(
                { gui::PinchPhase::change, pinch.scale, pinch.middle_x, pinch.middle_y } ) );
        } else {
            const float steps = static_cast<float>( pinch.start_steps ) * pinch.scale;
            zoom_to( static_cast<int>( std::lround( steps ) ) );
        }
        return true;
    }

    // Up: a finger leaves.
    if( finger != nullptr ) {
        *finger = pinch.down[pinch.count - 1];
        --pinch.count;
    }
    if( ours ) {
        end_pinch();
        pinch.swallowing = pinch.count > 0; // the other finger drags nothing
        return true;
    }
    if( pinch.swallowing ) {
        pinch.swallowing = pinch.count > 0;
        return true;
    }
    return pinch.pinching;
}

void Stage::end_pinch() noexcept
{
    if( drawing_ == nullptr || !drawing_->pinch.pinching ) {
        return;
    }
    Drawing::Pinch &pinch = drawing_->pinch;
    pinch.pinching = false;
    const bool zoomed = pinch.zooming;
    pinch.zooming = false;
    // Two fingers down and up again, quickly, never pinched: a tap, the app's.
    constexpr auto tap_time = std::chrono::milliseconds( 400 );
    if( !pinch.claimed && !zoomed && two_finger_tap_ != nullptr &&
        std::chrono::steady_clock::now() - pinch.began < tap_time ) {
        two_finger_tap_( two_finger_tap_context_, pinch.middle_x, pinch.middle_y );
    }
    if( pinch.claimed ) {
        pinch.claimed = false;
        static_cast<void>( drawing_->ui.pinch(
            { gui::PinchPhase::end, pinch.scale, pinch.middle_x, pinch.middle_y } ) );
    } else if( zoom() / zoom_step != pinch.start_steps ) {
        keep_zoom(); // once a pinch, as the fingers lift
    }
}

void Stage::update( std::chrono::nanoseconds delta ) noexcept
{
    // Each state the model sent goes to the widgets that show it, as it comes.
    struct Showing final
    {
            Stage *stage;
            void state( const messaging::Received &received ) noexcept
            {
                stage->changed( received );
            }
    };
    settle(); // a list knows its height before it asks for rows
    Showing showing{ this };
    static_cast<void>( telegraph_.drain( showing ) );
    ask_views();
    send_edits();
    if( gui::Ui *widgets = ui() ) {
        // A widget's act() can ask to navigate (a play view that follows
        // the model to another screen): the screen it is on must outlive
        // the call, so the change waits for the end of the update, as one
        // asked for during an event does.
        const bool was = dispatching_;
        dispatching_ = true;
        widgets->update( std::chrono::duration<double>( delta ).count() );
        dispatching_ = was;
        if( !was ) {
            flush();
        }
    }
}

bool Stage::prepare_frame() noexcept
{
    if( failed_ || broken_ || drawing_ == nullptr ) {
        return true; // the dark red, drawn each frame
    }
    // What changed since the last frame is laid out again: a bound label's
    // new text, a list scrolled. Nothing, when nothing did.
    settle();
    Drawing::Redraw &redraw = drawing_->redraw;
    drawing_->ui.layout( drawing_->painter );
    redraw.area = drawing_->ui.sign( drawing_->painter );
    redraw.prepared = true;
    const bool changed = redraw.area.width > 0.0F && redraw.area.height > 0.0F;
    redraw.drew = changed || redraw.whole;
    return redraw.drew;
}

void Stage::render( graphics::Context &graphics ) noexcept
{
    if( failed_ || broken_ || drawing_ == nullptr ) {
        graphics.clear( dark_red );
        return;
    }
    Drawing::Redraw &redraw = drawing_->redraw;
    if( drawing_->pictures != nullptr ) {
        take_pictures( graphics );
        redraw.whole = true; // over what they left in the buffer
    }
    if( !redraw.prepared ) {
        static_cast<void>( prepare_frame() );
    }
    redraw.prepared = false;
    const int width = graphics.pixel_width();
    const int height = graphics.pixel_height();
    if( graphics.generation() != redraw.generation || width != redraw.pixel_width ||
        height != redraw.pixel_height ) {
        redraw.whole = true; // a new surface, or a new size
        redraw.generation = graphics.generation();
        redraw.pixel_width = width;
        redraw.pixel_height = height;
    }
    const PixelBox screen{ 0, 0, width, height };
    // What changed, out to whole pixels.
    PixelBox changed = screen;
    if( !redraw.whole && logical_width_ > 0.0F && logical_height_ > 0.0F ) {
        const float sx = static_cast<float>( width ) / logical_width_;
        const float sy = static_cast<float>( height ) / logical_height_;
        const gui::Rectangle &area = redraw.area;
        const int left = std::max( 0, static_cast<int>( std::floor( area.x * sx ) ) );
        const int top = std::max( 0, static_cast<int>( std::floor( area.y * sy ) ) );
        const int right =
            std::min( width, static_cast<int>( std::ceil( ( area.x + area.width ) * sx ) ) );
        const int bottom =
            std::min( height, static_cast<int>( std::ceil( ( area.y + area.height ) * sy ) ) );
        changed = right > left && bottom > top ? PixelBox{ left, top, right - left, bottom - top }
                                               : PixelBox{};
    }
    // The buffer drawn into holds a frame `age` old: what changed since then
    // is drawn again too. Unknown, or older than what is kept: all of it.
    const int age = graphics.buffer_age();
    PixelBox drawn = changed;
    if( redraw.whole || age <= 0 || age - 1 > redraw.history ) {
        drawn = screen;
    } else {
        for( int i = 0; i + 1 < age; ++i ) {
            drawn = union_of( drawn, redraw.drawn.at( static_cast<std::size_t>( i ) ) );
        }
    }
    std::rotate( redraw.drawn.rbegin(), redraw.drawn.rbegin() + 1, redraw.drawn.rend() );
    redraw.drawn.front() = changed;
    redraw.history = static_cast<std::uint8_t>(
        std::min<std::size_t>( redraw.history + 1U, redraw.drawn.size() ) );
    redraw.whole = false;
    if( nothing_in( drawn ) ) {
        return; // the buffer already shows this frame
    }
    if( !nothing_in( changed ) && !( changed.width == width && changed.height == height ) ) {
        graphics.set_damage( changed.x, changed.y, changed.width, changed.height );
    }
    const bool all = drawn.width == width && drawn.height == height;
    // Behind every screen, the look's: what shows where a screen draws nothing.
    const graphics::Color ground = look_ != nullptr ? look_->screen : gui::Tokens{}.screen;
    if( all ) {
        graphics.clear( ground );
    } else {
        graphics.clear_area( ground, drawn.x, drawn.y, drawn.width, drawn.height );
    }
    exclude_gestures();
    if( !drawing_->batch.begin( drawing_->camera ) ) {
        return;
    }
    if( all || width <= 0 || height <= 0 ) {
        drawing_->ui.paint( drawing_->painter );
    } else {
        // Back to logical units: the whole pixels cleared.
        const float x = logical_width_ / static_cast<float>( width );
        const float y = logical_height_ / static_cast<float>( height );
        const gui::Rectangle area{ static_cast<float>( drawn.x ) * x,
                                   static_cast<float>( drawn.y ) * y,
                                   static_cast<float>( drawn.width ) * x,
                                   static_cast<float>( drawn.height ) * y };
        drawing_->ui.paint( drawing_->painter, area );
    }
    drawing_->batch.end();
    if( frame_hook_ != nullptr ) {
        // Forgotten first: the hook may ask for the next frame again.
        const FrameHook hook = std::exchange( frame_hook_, nullptr );
        void *const context = std::exchange( frame_context_, nullptr );
        hook( context );
    }
}

bool Stage::picture_widgets( PicturesHook hook, void *context ) noexcept
{
    if( drawing_ == nullptr ) {
        return false;
    }
    drawing_->pictures = hook;
    drawing_->pictures_context = context;
    redraw_all(); // a frame comes, whatever has changed
    return true;
}

namespace
{

/// A widget one of the app's own types made, and where its parent is.
struct OwnWidget final
{
        const gui::Widget *widget = nullptr;
        float parent_x = 0.0F;
        float parent_y = 0.0F;
};

/// The first shown widget of each custom type under `actor`, by its type.
void find_own( const gui::Actor &actor, float x, float y, std::map<std::uint8_t, OwnWidget> &out )
{
    if( !actor.visible() ) {
        return;
    }
    if( const auto *widget = gui::actor_cast<gui::Widget>( &actor ) ) {
        const std::uint8_t type = gui::detail::MadeAs::of( *widget );
        if( type != 0 && widget->width() >= 1.0F && widget->height() >= 1.0F ) {
            out.try_emplace( type, OwnWidget{ widget, x, y } );
        }
    }
    if( const auto *group = gui::actor_cast<gui::Group>( &actor ) ) {
        for( std::size_t i = 0; i < group->child_count(); ++i ) {
            find_own( *group->child_at( i ), x + actor.x(), y + actor.y(), out );
        }
    }
}

/// What was drawn, from it on black and on white: the more a pixel differs
/// between the two, the less of it there is. Shrunk by whole pixels to fit.
void see_through( std::span<const std::uint8_t> on_black, std::span<const std::uint8_t> on_white,
                  int width, int height, WidgetPicture &out )
{
    const int step = ( std::max( width, height ) + picture_side - 1 ) / picture_side;
    out.width = std::max( 1, width / step );
    out.height = std::max( 1, height / step );
    out.rgba.assign( static_cast<std::size_t>( out.width ) * static_cast<std::size_t>( out.height ) *
                         4,
                     0 );
    for( int y = 0; y < out.height; ++y ) {
        for( int x = 0; x < out.width; ++x ) {
            std::array<int, 3> lit{};
            int apart = 0;
            int count = 0;
            for( int v = y * step; v < std::min( height, ( y + 1 ) * step ); ++v ) {
                for( int u = x * step; u < std::min( width, ( x + 1 ) * step ); ++u ) {
                    const auto at = ( static_cast<std::size_t>( v ) *
                                          static_cast<std::size_t>( width ) +
                                      static_cast<std::size_t>( u ) ) *
                                    4;
                    for( std::size_t c = 0; c < 3; ++c ) {
                        lit[c] += on_black[at + c];
                        apart += on_white[at + c] - on_black[at + c];
                    }
                    ++count;
                }
            }
            const float alpha =
                1.0F - std::clamp( static_cast<float>( apart ) /
                                       ( 3.0F * 255.0F * static_cast<float>( count ) ),
                                   0.0F, 1.0F );
            const auto to = ( static_cast<std::size_t>( y ) * static_cast<std::size_t>( out.width ) +
                              static_cast<std::size_t>( x ) ) *
                            4;
            if( alpha * 255.0F < 1.0F ) {
                continue;
            }
            for( std::size_t c = 0; c < 3; ++c ) {
                out.rgba[to + c] = static_cast<std::uint8_t>(
                    std::clamp( static_cast<float>( lit[c] ) / static_cast<float>( count ) / alpha,
                                0.0F, 255.0F ) );
            }
            out.rgba[to + 3] = static_cast<std::uint8_t>( ( alpha * 255.0F ) + 0.5F );
        }
    }
}

} // namespace

void Stage::take_pictures( graphics::Context &graphics ) noexcept
{
    const PicturesHook hook = std::exchange( drawing_->pictures, nullptr );
    void *const context = std::exchange( drawing_->pictures_context, nullptr );
    std::map<std::uint8_t, OwnWidget> found;
    gui::Ui &widgets = drawing_->ui;
    if( const gui::Widget *content = widgets.content() ) {
        find_own( *content, 0.0F, 0.0F, found );
    }
    for( const Pane &pane : panes_ ) {
        if( pane.frame != nullptr ) {
            find_own( *pane.frame, 0.0F, 0.0F, found );
        }
    }
    const float scale = pixels_per_unit();
    std::vector<WidgetPicture> pictures;
    for( const auto &[type, own] : found ) {
        const float x = own.parent_x + own.widget->x();
        const float y = own.parent_y + own.widget->y();
        const int left = std::max( 0, static_cast<int>( std::floor( x * scale ) ) );
        const int top = std::max( 0, static_cast<int>( std::floor( y * scale ) ) );
        const int right =
            std::min( graphics.pixel_width(),
                      static_cast<int>( std::ceil( ( x + own.widget->width() ) * scale ) ) );
        const int bottom =
            std::min( graphics.pixel_height(),
                      static_cast<int>( std::ceil( ( y + own.widget->height() ) * scale ) ) );
        if( right <= left || bottom <= top ) {
            continue; // off the screen
        }
        const auto bytes = static_cast<std::size_t>( right - left ) *
                           static_cast<std::size_t>( bottom - top ) * 4;
        std::array<std::vector<std::uint8_t>, 2> drawn;
        bool read = true;
        for( std::size_t pass = 0; pass < drawn.size() && read; ++pass ) {
            drawn[pass].resize( bytes );
            graphics.clear( pass == 0 ? graphics::Color{ 0.0F, 0.0F, 0.0F, 1.0F } : graphics::Color::white() );
            if( !drawing_->batch.begin( drawing_->camera ) ) {
                read = false;
                break;
            }
            gui::paint_tree( *own.widget, drawing_->painter, widgets.skin(), own.parent_x,
                             own.parent_y );
            drawing_->batch.end();
            read = graphics.read_pixels( left, top, right - left, bottom - top, drawn[pass] );
        }
        if( !read ) {
            break; // this backend cannot
        }
        WidgetPicture &one = pictures.emplace_back();
        one.name = customs_[type - 1U].name;
        one.across = own.widget->width();
        one.down = own.widget->height();
        see_through( drawn[0], drawn[1], right - left, bottom - top, one );
    }
    if( hook != nullptr ) {
        hook( context, pictures );
    }
}

std::chrono::nanoseconds Stage::idle_wait() noexcept
{
    using std::chrono::nanoseconds;
    if( failed_ || broken_ || drawing_ == nullptr ) {
        return nanoseconds::max(); // nothing moves until an event
    }
    // A frame drew: one more, for what it set going (rows asked for, a
    // layout a paint wanted). Anything still to send or apply: at once.
    const Drawing::Redraw &redraw = drawing_->redraw;
    if( layout_due_ || pending_count_ > 0 || redraw.drew || redraw.whole ) {
        return nanoseconds::zero();
    }
    for( const ListBinding &list : drawing_->lists ) {
        if( list.reset_unsent || list.view_unsent ) {
            return nanoseconds::zero();
        }
    }
    for( const Binding &binding : drawing_->bindings ) {
        if( binding.sending ) {
            return nanoseconds::zero();
        }
    }
    using Clock = std::chrono::steady_clock;
    const Clock::time_point due = drawing_->ui.frame_due();
    if( due == Clock::time_point::max() ) {
        return nanoseconds::max();
    }
    const Clock::time_point now = Clock::now();
    return due <= now ? nanoseconds::zero() : std::chrono::duration_cast<nanoseconds>( due - now );
}

void Stage::redraw_all() noexcept
{
    if( drawing_ != nullptr ) {
        drawing_->redraw.whole = true;
    }
}

// --- the stack -------------------------------------------------------------

const gui::Layout *Stage::find( std::string_view name ) noexcept
{
    const std::span<const gui::Layout *const> all = layouts::all();
    const auto found = std::lower_bound( all.begin(), all.end(), name, named_below );
    if( found == all.end() || ( *found )->name() != name ) {
        return nullptr;
    }
    return *found;
}

bool Stage::push( const gui::Layout &layout ) noexcept
{
    // A name is said with its size beside it, in the same call: the view
    // ends where it says, not at a '\0'.
    const std::string_view name = name_of( layout );
    if( layout.kind() == gui::LayoutKind::pane ) {
        say( "stage: push %.*s: a pane: open it", static_cast<int>( name.size() ), name.data() );
        return false;
    }
    if( depth() >= max_depth ) {
        say( "stage: push %.*s: the stack holds %zu screens", static_cast<int>( name.size() ),
             name.data(), max_depth );
        return false;
    }
    change( { gui::TapKind::push, top_pane, { &layout, nullptr } } );
    return true;
}

bool Stage::push_screen( const detail::ScreenEntry &screen ) noexcept
{
    if( depth() >= max_depth ) {
        say( "stage: push %.*s: the stack holds %zu screens",
             static_cast<int>( screen.name.size() ), screen.name.data(), max_depth );
        return false;
    }
    change( { gui::TapKind::push, top_pane, { nullptr, &screen } } );
    return true;
}

bool Stage::replace( const gui::Layout &layout ) noexcept
{
    const std::string_view name = name_of( layout );
    if( layout.kind() == gui::LayoutKind::pane ) {
        say( "stage: replace %.*s: a pane: open it", static_cast<int>( name.size() ), name.data() );
        return false;
    }
    change( { gui::TapKind::replace, top_pane, { &layout, nullptr } } );
    return true;
}

bool Stage::back() noexcept
{
    const Counts counts = after();
    // The screen first, once no pane is over it: a tab of its own it closes.
    if( counts.panes == 0 && drawing_ != nullptr && drawing_->back_hook != nullptr &&
        drawing_->back_hook( drawing_->back_context ) ) {
        return true;
    }
    if( counts.panes == 0 && counts.depth <= 1 ) {
        return false;
    }
    change( { gui::TapKind::back, top_pane, {} } );
    return true;
}

void Stage::take_back( BackHook hook, void *context ) noexcept
{
    if( drawing_ != nullptr ) {
        drawing_->back_hook = hook;
        drawing_->back_context = context;
    }
}

bool Stage::open( const gui::Layout &layout ) noexcept
{
    const std::string_view name = name_of( layout );
    if( layout.kind() != gui::LayoutKind::pane ) {
        say( "stage: open %.*s: a screen: push it", static_cast<int>( name.size() ), name.data() );
        return false;
    }
    if( after().depth == 0 ) {
        // Refused now, not when it applies: true would say a pane opened.
        say( "stage: open %.*s: no screen to open a pane over", static_cast<int>( name.size() ),
             name.data() );
        return false;
    }
    if( after().panes >= max_panes ) {
        say( "stage: open %.*s: %zu panes are open already", static_cast<int>( name.size() ),
             name.data(), max_panes );
        return false;
    }
    change( { gui::TapKind::open, top_pane, { &layout, nullptr } } );
    return true;
}

bool Stage::open_screen( const detail::ScreenEntry &screen ) noexcept
{
    if( after().depth == 0 ) {
        say( "stage: open %.*s: no screen to open a pane over",
             static_cast<int>( screen.name.size() ), screen.name.data() );
        return false;
    }
    if( after().panes >= max_panes ) {
        say( "stage: open %.*s: %zu panes are open already", static_cast<int>( screen.name.size() ),
             screen.name.data(), max_panes );
        return false;
    }
    change( { gui::TapKind::open, top_pane, { nullptr, &screen } } );
    return true;
}

bool Stage::close() noexcept
{
    if( after().panes == 0 ) {
        return false;
    }
    change( { gui::TapKind::close, top_pane, {} } );
    return true;
}

Stage::Counts Stage::after() const noexcept
{
    Counts counts{ depth_, pane_count_ };
    for( std::size_t i = 0; i < pending_count_; ++i ) {
        switch( pending_[i].kind ) {
            case gui::TapKind::push:
                ++counts.depth;
                counts.panes = 0;
                break;
            case gui::TapKind::replace:
                counts.depth = std::max<std::size_t>( counts.depth, 1 );
                counts.panes = 0;
                break;
            case gui::TapKind::back:
                if( counts.panes > 0 ) {
                    --counts.panes;
                } else if( counts.depth > 1 ) {
                    --counts.depth;
                }
                break;
            case gui::TapKind::open:
                counts.panes = std::min( counts.panes + 1, max_panes );
                break;
            case gui::TapKind::close:
                counts.panes = counts.panes > 0 ? counts.panes - 1 : 0;
                break;
            default:
                break;
        }
    }
    return counts;
}

std::size_t Stage::depth() const noexcept
{
    return after().depth;
}

std::size_t Stage::panes() const noexcept
{
    return after().panes;
}

const gui::Layout *Stage::top() const noexcept
{
    if( depth_ == 0 ) {
        return nullptr;
    }
    const Shown &shown = screens_[depth_ - 1];
    if( shown.layout != nullptr ) {
        return shown.layout;
    }
    return drawing_ != nullptr ? &drawing_->scratch.written : nullptr;
}

std::string_view Stage::top_name() const noexcept
{
    if( depth_ == 0 ) {
        return {};
    }
    const Shown &shown = screens_[depth_ - 1];
    return shown.layout != nullptr ? shown.layout->name() : shown.screen->name;
}

std::string_view Stage::pane_name() const noexcept
{
    const Pane *pane = top_pane_slot();
    if( pane == nullptr ) {
        return {};
    }
    return pane->shown.layout != nullptr ? pane->shown.layout->name() : pane->shown.screen->name;
}

bool Stage::pane_open( std::string_view name ) const noexcept
{
    const auto named = [name]( const Shown &shown ) {
        const std::string_view its = shown.layout != nullptr   ? shown.layout->name()
                                     : shown.screen != nullptr ? shown.screen->name
                                                               : std::string_view{};
        return !name.empty() && its == name;
    };
    // The open panes, lowest first, as their order says; then what waits.
    std::array<bool, max_panes> is{};
    std::size_t count = 0;
    for( std::uint8_t order = 1; order <= pane_count_; ++order ) {
        for( const Pane &pane : panes_ ) {
            if( pane.order == order && count < is.size() ) {
                is[count++] = named( pane.shown );
            }
        }
    }
    for( std::size_t i = 0; i < pending_count_; ++i ) {
        const Change &change = pending_[i];
        switch( change.kind ) {
            case gui::TapKind::push:
            case gui::TapKind::replace:
                count = 0;
                break;
            case gui::TapKind::back:
            case gui::TapKind::close:
                if( count > 0 ) {
                    --count; // the top one (a close of another slot is rare: counted as the top)
                }
                break;
            case gui::TapKind::open:
                if( count < is.size() ) {
                    is[count++] = named( change.shown );
                }
                break;
            default:
                break;
        }
    }
    return std::any_of( is.begin(), is.begin() + static_cast<std::ptrdiff_t>( count ),
                        []( bool b ) { return b; } );
}

std::size_t Stage::names( std::span<std::string_view> out ) const noexcept
{
    std::size_t count = 0;
    const auto put = [&out, &count]( std::string_view name ) {
        if( count < out.size() ) {
            out[count] = name;
        }
        ++count;
    };
    for( const gui::Layout *layout : layouts::all() ) {
        put( layout->name() );
    }
    for( std::size_t i = 0; i < added_count_; ++i ) {
        put( added_[i]->name );
    }
    return count;
}

bool Stage::visit( std::string_view name ) noexcept
{
    const Shown to = resolve( name );
    if( to.layout != nullptr ) {
        return to.layout->kind() == gui::LayoutKind::pane ? open( *to.layout ) : push( *to.layout );
    }
    if( to.screen != nullptr ) {
        return push_screen( *to.screen );
    }
    missed();
    say( "stage: visit %.*s: no layout or added screen is called that",
         static_cast<int>( name.size() ), name.data() );
    return false;
}

// --- names -----------------------------------------------------------------

const detail::ScreenEntry *Stage::added( std::string_view name ) const noexcept
{
    for( std::size_t i = 0; i < added_count_; ++i ) {
        if( added_[i]->name == name ) {
            return added_[i];
        }
    }
    return nullptr;
}

Stage::Shown Stage::resolve( std::string_view name ) const noexcept
{
    if( const gui::Layout *layout = find( name ) ) {
        return { layout, nullptr };
    }
    return { nullptr, added( name ) };
}

bool Stage::add_screen( const detail::ScreenEntry &screen ) noexcept
{
    const auto name_size = static_cast<int>( screen.name.size() );
    const char *name = screen.name.data();
    if( !messaging::valid_name( screen.name ) ) {
        say( "stage: add %.*s: not a name: lowercase words, digits and _", name_size, name );
        return false;
    }
    if( const detail::ScreenEntry *there = added( screen.name ) ) {
        if( there == &screen ) {
            return true;
        }
        say( "stage: add %.*s: another screen has that name", name_size, name );
        return false;
    }
    if( find( screen.name ) != nullptr ) {
        say( "stage: add %.*s: a layout file has that name", name_size, name );
        return false;
    }
    if( added_count_ == max_added ) {
        say( "stage: add %.*s: %zu screens are added already", name_size, name, max_added );
        return false;
    }
    added_[added_count_++] = &screen;
    return true;
}

bool Stage::custom( std::string_view name, CustomMaker make ) noexcept
{
    if( name.empty() || make == nullptr ) {
        say( "stage: custom %.*s: a name and a maker", static_cast<int>( name.size() ),
             name.data() );
        return false;
    }
    for( std::size_t i = 0; i < custom_count_; ++i ) {
        if( customs_[i].name == name ) {
            if( customs_[i].make == make ) {
                return true;
            }
            say( "stage: custom %.*s: another maker has that name", static_cast<int>( name.size() ),
                 name.data() );
            return false;
        }
    }
    if( std::size_t{ custom_count_ } + tree_count_ == max_added ) {
        say( "stage: custom %.*s: %zu types are there already", static_cast<int>( name.size() ),
             name.data(), max_added );
        return false;
    }
    customs_[custom_count_].name = name;
    customs_[custom_count_].make = make;
    ++custom_count_;
    return true;
}

bool Stage::tree( std::string_view name, gui::TreeModel &model ) noexcept
{
    const std::size_t past = customs_.size() - tree_count_; // the first of them, from the back
    const auto trees = std::span( customs_ ).subspan( past );
    const auto found = std::ranges::find( trees, name, &Custom::name );
    if( found != trees.end() ) {
        found->model = &model;
        return true;
    }
    if( name.empty() || past == custom_count_ ) {
        say( "stage: tree %.*s: %s", static_cast<int>( name.size() ), name.data(),
             name.empty() ? "a name and a model" : "no room for another" );
        return false;
    }
    customs_[past - 1].name = name;
    customs_[past - 1].model = &model;
    ++tree_count_;
    return true;
}

void Stage::check_screens() noexcept
{
    for( const std::string_view name : layouts::screens() ) {
        if( added( name ) == nullptr ) {
            say( "stage: names.json lists the screen %.*s, and it is not added: "
                 "app.stage.add<...>() in squared_main",
                 static_cast<int>( name.size() ), name.data() );
        }
    }
}

// --- the stack -------------------------------------------------------------

void Stage::change( Change change ) noexcept
{
    if( !dispatching_ ) {
        apply( change );
        return;
    }
    if( pending_count_ == pending_.size() ) {
        say( "stage: more than %zu navigations in one event; the rest are dropped",
             pending_.size() );
        return;
    }
    pending_[pending_count_++] = change;
}

void Stage::apply( Change change ) noexcept
{
    switch( change.kind ) {
        case gui::TapKind::push:
            if( depth_ == max_depth ) {
                say( "stage: push: the stack holds %zu screens", max_depth );
                return;
            }
            keep_shown(); // the screen beneath keeps where it was
            kept_[depth_] = {};
            screens_[depth_++] = change.shown;
            break;
        case gui::TapKind::replace:
            if( depth_ == 0 ) {
                depth_ = 1;
            }
            screens_[depth_ - 1] = change.shown;
            kept_[depth_ - 1] = {};
            break;
        case gui::TapKind::back:
            if( Pane *pane = top_pane_slot() ) {
                close_pane( *pane ); // the back button closes the top pane first
                return;
            }
            if( depth_ <= 1 ) {
                return;
            }
            kept_[depth_ - 1] = {};
            screens_[--depth_] = {};
            break;
        case gui::TapKind::open:
            open_pane( change.shown );
            return;
        case gui::TapKind::close:
            if( change.pane == top_pane ) {
                if( Pane *pane = top_pane_slot() ) {
                    close_pane( *pane );
                }
            } else if( change.pane < panes_.size() && panes_[change.pane].order != 0 ) {
                close_pane( panes_[change.pane] );
            }
            return;
        default:
            return;
    }
    // A screen left takes its panes with it.
    drop_panes();
    show_top();
}

void Stage::flush() noexcept
{
    // Taken first: a change can ask for another, which then waits for none.
    std::array<Change, 4> changes = pending_;
    const std::size_t count = pending_count_;
    pending_count_ = 0;
    for( std::size_t i = 0; i < count; ++i ) {
        apply( changes[i] );
    }
}

void Stage::show_top() noexcept
{
    broken_ = false;
    gui::Ui *widgets = ui();
    if( widgets == nullptr ) {
        return;
    }
    auto table = std::make_unique<gui::Table>();
    gui::Table &root = *table;
    // The old screen's widgets go: what took Back with them. The new one's
    // own widget sets it again as it is built.
    take_back( nullptr, nullptr );
    // The bound widgets go with the old content, and the panes' windows: the
    // ones that stay are built again below.
    unbind_all();
    static_cast<void>( widgets->set_content( std::move( table ) ) );
    for( Pane &pane : panes_ ) {
        pane.frame = nullptr;
    }
    if( depth_ == 0 ) {
        return;
    }
    const Shown &shown = screens_[depth_ - 1];
    if( shown.screen != nullptr ) {
        write( *shown.screen, gui::LayoutKind::screen );
    }
    const gui::Layout *layout = top();
    gui::LayoutHooks hooks;
    hooks.tapped = &Stage::tapped;
    hooks.bound = &Stage::bound;
    hooks.custom = &Stage::made;
    hooks.tree = &Stage::model_of;
    hooks.listed = &Stage::listed;
    // Icons only when the app gave a source: without one they are not drawn.
    hooks.icon = icon_source_ != nullptr ? &Stage::icon : nullptr;
    hooks.context = this;
    const gui::LayoutCheck check = gui::instantiate( *layout, root, widgets->skin(), hooks );
    broken_ = !built( *layout, check );
    for( std::uint8_t order = 1; order <= pane_count_; ++order ) {
        for( Pane &pane : panes_ ) {
            if( pane.order == order ) {
                build_pane( pane );
            }
        }
    }
    size_lists();
    lay_out();
    // A screen that comes back is where it was: laid out first, so a scroll
    // pane knows how far it scrolls; then again, for what moved.
    put_back();
    lay_out();
}

bool Stage::built( const gui::Layout &layout, gui::LayoutCheck check ) noexcept
{
    if( check.ok() ) {
        return true;
    }
    const std::string_view name = name_of( layout );
    const std::string_view problem = gui::problem_text( check.problem );
    say( "stage: %.*s: %.*s (node %u)", static_cast<int>( name.size() ), name.data(),
         static_cast<int>( problem.size() ), problem.data(), static_cast<unsigned>( check.node ) );
    return builds_short( check.problem );
}

void Stage::write( const detail::ScreenEntry &screen, gui::LayoutKind kind ) noexcept
{
    Drawing::Scratch &scratch = drawing_->scratch;
    gui::LayoutWriter writer( scratch.nodes, scratch.text, scratch.numbers, scratch.extras,
                              scratch.rules, screen.name, kind );
    writer.set_pane( screen.pane );
    writer.set_pane_title( screen.title );
    screen.build( writer );
    if( !writer.complete() ) {
        say( "stage: %.*s: not all of it was written: a call was refused, or the scratch "
             "(%zu nodes, %zu bytes of text, %zu numbers, %zu extras) is full",
             static_cast<int>( screen.name.size() ), screen.name.data(), scratch_nodes,
             scratch_text, scratch_numbers, scratch_extras );
    }
    scratch.written = writer.layout();
}

void Stage::set_system_gestures( app::SystemGestureService *service ) noexcept
{
    gestures_ = service;
    excluded_count_ = 0xFF; // none told yet: the next frame tells it what there is
}

void Stage::exclude_gestures() noexcept
{
    gui::Ui *widgets = ui();
    if( gestures_ == nullptr || widgets == nullptr || widgets->content() == nullptr ||
        pixel_width_ <= 0 || pixel_height_ <= 0 || logical_width_ <= 0.0F ) {
        return;
    }
    // Each drawer's tag, where a finger pulls it from the edge: the back
    // gesture would take that pull without this.
    const float sx = static_cast<float>( pixel_width_ ) / logical_width_;
    const float sy = static_cast<float>( pixel_height_ ) / logical_height_;
    const auto px = []( float v ) {
        return static_cast<std::int16_t>( std::clamp( std::lround( v ), 0L, 32767L ) );
    };
    std::array<app::PixelRect, 4> found{};
    std::size_t count = 0;
    const auto visit = [&]( const auto &self, gui::Actor &actor ) -> void {
        if( !actor.visible() ) {
            return;
        }
        if( const auto *drawer = gui::actor_cast<gui::Drawer>( &actor ) ) {
            const gui::Rectangle area = drawer->tag_area();
            if( area.width > 0.0F && count < found.size() ) {
                const gui::Rectangle at = gui::root_bounds( *drawer );
                found.at( count ) = { px( ( at.x + area.x ) * sx ), px( ( at.y + area.y ) * sy ),
                                      px( area.width * sx ), px( area.height * sy ) };
                ++count;
            }
        }
        if( auto *group = gui::actor_cast<gui::Group>( &actor ) ) {
            for( std::size_t i = 0; i < group->child_count(); ++i ) {
                self( self, *group->child_at( i ) );
            }
        }
    };
    visit( visit, *widgets->content() );
    const bool same =
        excluded_count_ == count &&
        std::equal( found.begin(), found.begin() + static_cast<std::ptrdiff_t>( count ),
                    excluded_.begin() );
    if( same ) {
        return;
    }
    excluded_ = found;
    excluded_count_ = static_cast<std::uint8_t>( count );
    gestures_->exclude_gestures( std::span<const app::PixelRect>( found.data(), count ) );
}

void Stage::lay_out() noexcept
{
    gui::Ui *widgets = ui();
    if( widgets != nullptr && widgets->content() != nullptr ) {
        place_panes();
        widgets->layout( drawing_->painter );
    }
    layout_due_ = false;
}

// --- what is kept ----------------------------------------------------------

void Stage::low_memory() noexcept
{
    // Screens beneath the top hold no widgets: nothing of theirs to let go.
    // The frame's scratch (the widgets' working sizes) gives its pages back
    // at the next frame.
    trim_scratch();
}

void Stage::keep_shown() noexcept
{
    gui::Ui *widgets = ui();
    if( widgets == nullptr || widgets->content() == nullptr ) {
        return; // nothing built: what was kept stays
    }
    if( depth_ != 0 ) {
        Kept &kept = kept_[depth_ - 1];
        kept = {};
        Keeping<Kept> keeping{ kept };
        walk( *widgets->content(), keeping );
    }
    for( Pane &pane : panes_ ) {
        if( pane.order != 0 && pane.frame != nullptr ) {
            pane.kept = {};
            Keeping<Kept> keeping{ pane.kept };
            walk( pane.frame->content_table(), keeping );
        }
    }
}

void Stage::put_back() noexcept
{
    gui::Ui *widgets = ui();
    if( widgets == nullptr || widgets->content() == nullptr || depth_ == 0 ) {
        return;
    }
    // What is kept is put back while it is shown; kept again when it is left.
    Putting<Kept> putting{ kept_[depth_ - 1] };
    walk( *widgets->content(), putting );
    for( Pane &pane : panes_ ) {
        if( pane.order != 0 && pane.frame != nullptr ) {
            Putting<Kept> pane_putting{ pane.kept };
            walk( pane.frame->content_table(), pane_putting );
        }
    }
}

std::string_view Stage::name_of_shown( Shown shown ) const noexcept
{
    if( shown.layout != nullptr ) {
        return shown.layout->name();
    }
    return shown.screen != nullptr ? shown.screen->name : std::string_view{};
}

std::size_t Stage::save( std::span<char> out ) noexcept
{
    if( depth_ == 0 ) {
        return 0;
    }
    keep_shown();
    // Each by its name, which must find it again: else none is kept.
    const auto found = [this]( Shown shown ) noexcept {
        const Shown again = resolve( name_of_shown( shown ) );
        return again.layout == shown.layout && again.screen == shown.screen;
    };
    LineWriter writer( out );
    writer.text( saved_header );
    writer.text( "\n" );
    const auto line = [&writer]( std::string_view kind, std::string_view name, const Kept &kept ) {
        writer.text( kind );
        writer.text( " " );
        writer.text( name );
        writer.text( " " );
        writer.number( kept.scrolls );
        for( std::size_t i = 0; i < kept.scrolls; ++i ) {
            writer.text( " " );
            writer.number( std::lround( kept.scroll[i] ) );
        }
        if( kept.field == Kept::no_field ) {
            writer.text( " - -\n" );
            return;
        }
        writer.text( " " );
        writer.number( kept.field );
        writer.text( " x" ); // the edit as hex: "x" alone is an empty one
        writer.hex( { kept.text.data(), kept.text_length } );
        writer.text( "\n" );
    };
    for( std::size_t i = 0; i < depth_; ++i ) {
        const std::string_view name = name_of_shown( screens_[i] );
        if( !found( screens_[i] ) ) {
            missed();
            say( "stage: the screens are not kept: %.*s is not found by its name (a layout "
                 "file, or app.stage.add<...>())",
                 static_cast<int>( name.size() ), name.data() );
            return 0;
        }
        line( "screen", name, kept_[i] );
    }
    for( std::uint8_t order = 1; order <= pane_count_; ++order ) {
        for( const Pane &pane : panes_ ) {
            if( pane.order != order ) {
                continue;
            }
            const std::string_view name = name_of_shown( pane.shown );
            if( !found( pane.shown ) ) {
                missed();
                say( "stage: the screens are not kept: the pane %.*s is not found by its name",
                     static_cast<int>( name.size() ), name.data() );
                return 0;
            }
            line( "pane", name, pane.kept );
        }
    }
    if( writer.full() ) {
        say( "stage: the screens are not kept: more than %zu bytes", out.size() );
        return 0;
    }
    return writer.written().size();
}

bool Stage::restore( std::string_view saved ) noexcept
{
    std::array<Shown, max_depth> screens{};
    std::array<Kept, max_depth> kept{};
    std::array<Shown, max_panes> panes{};
    std::array<Kept, max_panes> panes_kept{};
    std::size_t depth = 0;
    std::size_t pane_count = 0;
    std::size_t number = 0;
    const char *problem = nullptr;

    // One line: `screen <name> <scrolls> <each> <field> <edit>`, or `pane ...`.
    const auto read = [&]( std::string_view line ) noexcept -> const char * {
        const std::string_view kind = take_word( line );
        const bool screen = kind == "screen";
        if( !screen && kind != "pane" ) {
            return "not a screen or a pane";
        }
        if( screen && pane_count != 0 ) {
            return "a screen after a pane";
        }
        if( screen ? depth == max_depth : pane_count == max_panes ) {
            return screen ? "more screens than the stack holds" : "more panes than open at once";
        }
        const std::string_view name = take_word( line );
        const Shown shown = resolve( name );
        if( shown.layout == nullptr && shown.screen == nullptr ) {
            return "no layout or added screen is called that";
        }
        const gui::LayoutKind wanted = screen ? gui::LayoutKind::screen : gui::LayoutKind::pane;
        if( shown.layout != nullptr && shown.layout->kind() != wanted ) {
            return screen ? "a pane where a screen was" : "a screen where a pane was";
        }
        Kept here;
        const std::optional<std::int64_t> scrolls = whole( take_word( line ), 0, kept_scrolls );
        if( !scrolls ) {
            return "not a count of scrolls";
        }
        here.scrolls = static_cast<std::uint8_t>( *scrolls );
        for( std::size_t i = 0; i < here.scrolls; ++i ) {
            const std::optional<std::int64_t> offset = whole( take_word( line ), 0, 1 << 24 );
            if( !offset ) {
                return "not a scroll";
            }
            here.scroll[i] = static_cast<float>( *offset );
        }
        const std::string_view field = take_word( line );
        const std::string_view edit = take_word( line );
        if( field == "-" && edit == "-" ) {
            here.field = Kept::no_field;
        } else {
            const std::optional<std::int64_t> at = whole( field, 0, Kept::no_field - 1 );
            const std::size_t digits = edit.size() - 1;
            if( !at || edit.empty() || edit.front() != 'x' || digits % 2 != 0 ||
                digits / 2 > kept_text ) {
                return "not an edit";
            }
            for( std::size_t i = 0; i < digits / 2; ++i ) {
                const int high = hex_digit( edit[1 + 2 * i] );
                const int low = hex_digit( edit[2 + 2 * i] );
                if( high < 0 || low < 0 ) {
                    return "not an edit";
                }
                here.text[i] = static_cast<char>( high * 16 + low );
            }
            here.field = static_cast<std::uint8_t>( *at );
            here.text_length = static_cast<std::uint8_t>( digits / 2 );
        }
        if( !line.empty() ) {
            return "more on the line than a screen keeps";
        }
        if( screen ) {
            screens[depth] = shown;
            kept[depth++] = here;
        } else {
            panes[pane_count] = shown;
            panes_kept[pane_count++] = here;
        }
        return nullptr;
    };

    std::string_view rest = saved;
    while( problem == nullptr && !rest.empty() ) {
        const std::size_t end = rest.find( '\n' );
        const std::string_view line = rest.substr( 0, end );
        rest = end == std::string_view::npos ? std::string_view{} : rest.substr( end + 1 );
        if( number++ == 0 ) {
            problem = line == saved_header ? nullptr : "not a saved stack, or another form";
        } else {
            problem = read( line );
        }
    }
    if( problem == nullptr && depth == 0 ) {
        problem = "no screen";
    }
    if( problem != nullptr ) {
        say( "stage: the screens kept were not shown again: line %zu: %s", number, problem );
        return false;
    }

    pending_count_ = 0;
    drop_panes();
    screens_ = screens;
    kept_ = kept;
    depth_ = static_cast<std::uint8_t>( depth );
    for( std::size_t i = 0; i < pane_count; ++i ) {
        panes_[i].shown = panes[i];
        panes_[i].order = static_cast<std::uint8_t>( i + 1 );
        panes_[i].kept = panes_kept[i];
    }
    pane_count_ = static_cast<std::uint8_t>( pane_count );
    show_top();
    return true;
}

void Stage::describe( app::Report out ) noexcept
{
    keep_shown(); // as it is now
    std::array<char, 256> storage{};
    const auto said = [&out, &storage]( const auto &write ) {
        LineWriter line( storage );
        write( line );
        out( line.written() );
    };
    const auto kept_text_of = []( LineWriter &line, const Kept &kept ) {
        for( std::size_t i = 0; i < kept.scrolls; ++i ) {
            line.text( i == 0 ? "  scroll " : " " );
            line.number( std::lround( kept.scroll[i] ) );
        }
        if( kept.field != Kept::no_field ) {
            line.text( "  edit in text field " );
            line.number( kept.field );
            line.text( ", " );
            line.number( kept.text_length );
            line.text( " bytes" );
        }
    };
    said( [this]( LineWriter &line ) {
        line.text( "screens: " );
        line.number( depth_ );
        line.text( ", panes: " );
        line.number( pane_count_ );
        line.text( keep_screens_ ? "; kept in the background" : "; not kept (keep_screens off)" );
    } );
    for( std::size_t i = 0; i < depth_; ++i ) {
        said( [&]( LineWriter &line ) {
            line.text( "  " );
            line.number( static_cast<std::int64_t>( i + 1 ) );
            line.text( " " );
            line.text( name_of_shown( screens_[i] ) );
            kept_text_of( line, kept_[i] );
        } );
    }
    for( std::uint8_t order = 1; order <= pane_count_; ++order ) {
        for( const Pane &pane : panes_ ) {
            if( pane.order != order ) {
                continue;
            }
            said( [&]( LineWriter &line ) {
                line.text( "  pane " );
                line.text( name_of_shown( pane.shown ) );
                line.text( " (" );
                line.text( gui::pane_place_name( pane.place ) );
                line.text( ")" );
                kept_text_of( line, pane.kept );
            } );
        }
    }
    said( [this]( LineWriter &line ) {
        line.text( "bound: " );
        line.number( static_cast<std::int64_t>( bindings() ) );
        line.text( " values, " );
        line.number( static_cast<std::int64_t>( lists() ) );
        line.text( " lists; frame scratch: " );
        line.number( static_cast<std::int64_t>( scratch().peak() / 1024 ) );
        line.text( " KB used at most this frame, " );
        line.number( static_cast<std::int64_t>( scratch().committed() / 1024 ) );
        line.text( " KB held" );
    } );
}

std::vector<gui::TextReader::Text> Stage::texts()
{
    if( drawing_ == nullptr || logical_width_ <= 0.0F || logical_height_ <= 0.0F ) {
        return {};
    }
    gui::TextReader reader( drawing_->painter );
    drawing_->ui.paint( reader );
    std::vector<gui::TextReader::Text> out = reader.texts();
    const float sx = static_cast<float>( drawing_->redraw.pixel_width ) / logical_width_;
    const float sy = static_cast<float>( drawing_->redraw.pixel_height ) / logical_height_;
    for( gui::TextReader::Text &text : out ) {
        text.area = { text.area.x * sx, text.area.y * sy, text.area.width * sx,
                      text.area.height * sy };
    }
    return out;
}

void Stage::read( app::Report out )
{
    if( drawing_ == nullptr ) {
        out( "0 0" ); // no window: nothing to read
        return;
    }
    out( std::format( "{} {}", drawing_->redraw.pixel_width, drawing_->redraw.pixel_height ) );
    // A Console line's worth, cut between characters.
    constexpr std::size_t most = 200;
    for( const gui::TextReader::Text &text : texts() ) {
        std::string_view words = text.text;
        if( words.size() > most ) {
            std::size_t end = most;
            while( end > 0 && ( static_cast<unsigned char>( words[end] ) & 0xC0U ) == 0x80U ) {
                --end;
            }
            words = words.substr( 0, end );
        }
        out( std::format( "{:.0f} {:.0f} {:.0f} {:.0f} {}", text.area.x, text.area.y,
                          text.area.width, text.area.height, words ) );
    }
}

// --- panes -----------------------------------------------------------------

Stage::Pane *Stage::top_pane_slot() noexcept
{
    for( Pane &pane : panes_ ) {
        if( pane.order != 0 && pane.order == pane_count_ ) {
            return &pane;
        }
    }
    return nullptr;
}

const Stage::Pane *Stage::top_pane_slot() const noexcept
{
    for( const Pane &pane : panes_ ) {
        if( pane.order != 0 && pane.order == pane_count_ ) {
            return &pane;
        }
    }
    return nullptr;
}

void Stage::open_pane( Shown shown ) noexcept
{
    if( depth_ == 0 ) {
        say( "stage: open: no screen to open a pane over" );
        return;
    }
    for( Pane &pane : panes_ ) {
        if( pane.order != 0 ) {
            continue;
        }
        pane.shown = shown;
        pane.order = ++pane_count_;
        pane.kept = {};
        build_pane( pane );
        size_lists();
        lay_out();
        return;
    }
    say( "stage: open: %zu panes are open already", max_panes );
}

void Stage::build_pane( Pane &pane ) noexcept
{
    gui::Ui *widgets = ui();
    if( widgets == nullptr ) {
        return; // built when the window comes
    }
    if( pane.shown.screen != nullptr ) {
        write( *pane.shown.screen, gui::LayoutKind::pane );
    }
    const gui::Layout *layout = pane.shown.layout;
    if( layout == nullptr ) {
        layout = &drawing_->scratch.written;
    }
    // Over a modal pane every pane is modal too: what is beneath one takes
    // no taps, so a pane over it would take none either.
    bool modal = layout->pane().modal;
    for( const Pane &below : panes_ ) {
        if( below.order != 0 && below.order < pane.order && below.frame != nullptr ) {
            modal = modal || below.frame->modal();
        }
    }
    // The skin's pane frame: its background; a title bar when the layout
    // gives a title or a close button (which closes this pane).
    auto frame = std::make_unique<gui::PaneFrame>( "pane" );
    frame->set_modal( modal );
    frame->set_title( std::string( layout->text( layout->pane().title ) ) );
    if( layout->pane().close ) {
        frame->set_on_close( &Stage::closed_by_button, &pane );
    }
    gui::LayoutHooks hooks;
    hooks.tapped = &Stage::tapped_in_pane;
    hooks.bound = &Stage::bound_in_pane;
    hooks.custom = &Stage::made_in_pane;
    hooks.tree = &Stage::model_of_pane;
    hooks.listed = &Stage::listed_in_pane;
    hooks.icon = icon_source_ != nullptr ? &Stage::icon_in_pane : nullptr;
    hooks.context = &pane;
    gui::Table &table = frame->content_table();
    const gui::LayoutCheck check = gui::instantiate( *layout, table, widgets->skin(), hooks );
    // A pane that did not build still opens, empty, so back closes it.
    static_cast<void>( built( *layout, check ) );
    pane.place = layout->pane().place;
    pane.fit = layout->pane().fit;
    pane.frame = &widgets->show_pane( std::move( frame ) );
}

void Stage::close_pane( Pane &pane ) noexcept
{
    unbind_owner( static_cast<std::uint8_t>( &pane - panes_.data() ) );
    if( pane.frame != nullptr ) {
        if( gui::Ui *widgets = ui() ) {
            widgets->close_pane( *pane.frame ); // frees its widgets
        }
    }
    for( Pane &other : panes_ ) {
        if( other.order > pane.order ) {
            --other.order;
        }
    }
    --pane_count_;
    pane.shown = {};
    pane.frame = nullptr;
    pane.order = 0;
    pane.kept = {};
}

void Stage::drop_panes() noexcept
{
    // Their windows, if built, go with the screen's content.
    for( Pane &pane : panes_ ) {
        pane.shown = {};
        pane.frame = nullptr;
        pane.order = 0;
        pane.kept = {};
    }
    pane_count_ = 0;
}

namespace
{

/// A pane's share of the safe area, unless it fits what it holds: in the
/// middle, across and down; at a side, across; at the top or bottom, down.
constexpr float pane_share_across = 0.9F;
constexpr float pane_share_down = 0.8F;
constexpr float pane_share_side = 0.85F;
constexpr float pane_share_edge = 0.5F;

} // namespace

void Stage::place_panes() noexcept
{
    gui::Ui &widgets = drawing_->ui;
    const gui::Insets safe = widgets.safe_area();
    const float left = safe.left;
    const float top = safe.top;
    const float across = std::max( 0.0F, logical_width_ - safe.left - safe.right );
    const float down = std::max( 0.0F, logical_height_ - safe.top - safe.bottom );
    for( Pane &pane : panes_ ) {
        if( pane.frame == nullptr ) {
            continue;
        }
        gui::PaneFrame &frame = *pane.frame;
        // A share of the screen, whatever the pane holds, so it never grows
        // with its content (a folder's files, a list): what may not fit is in
        // a scroll or a list, and the zoom makes it all larger. A pane that
        // fits (a confirmation) takes what it holds.
        gui::Size wanted{ across * pane_share_across, down * pane_share_down };
        if( pane.fit ) {
            wanted = frame.size_hints( drawing_->painter, widgets.skin() ).preferred;
        } else if( pane.place == gui::PanePlace::left || pane.place == gui::PanePlace::right ) {
            wanted.width = across * pane_share_side;
        } else if( pane.place == gui::PanePlace::top || pane.place == gui::PanePlace::bottom ) {
            wanted.height = down * pane_share_edge;
        }
        float width = std::min( wanted.width, across );
        float height = std::min( wanted.height, down );
        float x = left + ( across - width ) * 0.5F;
        float y = top + ( down - height ) * 0.5F;
        switch( pane.place ) {
            case gui::PanePlace::center:
                break;
            case gui::PanePlace::left:
            case gui::PanePlace::right:
                x = pane.place == gui::PanePlace::left ? left : left + across - width;
                y = top;
                height = down;
                break;
            case gui::PanePlace::top:
            case gui::PanePlace::bottom:
                x = left;
                y = pane.place == gui::PanePlace::top ? top : top + down - height;
                width = across;
                break;
        }
        frame.set_bounds( x, y, width, height );
        frame.invalidate_layout();
    }
}

// --- bound widgets ---------------------------------------------------------

std::size_t Stage::bindings() const noexcept
{
    if( drawing_ == nullptr ) {
        return 0;
    }
    std::size_t count = 0;
    for( const Binding &binding : drawing_->bindings ) {
        count += binding.widget != nullptr ? 1 : 0;
    }
    return count;
}

void Stage::bound( void *context, const gui::Layout &layout, const gui::LayoutNode &node,
                   gui::Widget &widget ) noexcept
{
    auto &stage = *static_cast<Stage *>( context );
    static_cast<void>( stage.bind( screen_owner, layout, node, widget, { node.bind, 0 } ) );
}

void Stage::bound_in_pane( void *context, const gui::Layout &layout, const gui::LayoutNode &node,
                           gui::Widget &widget ) noexcept
{
    Pane &pane = *static_cast<Pane *>( context );
    const auto slot = static_cast<std::uint8_t>( &pane - pane.stage->panes_.data() );
    static_cast<void>( pane.stage->bind( slot, layout, node, widget, { node.bind, 0 } ) );
}

void Stage::bound_in_row( void *context, const gui::Layout &layout, const gui::LayoutNode &node,
                          gui::Widget &widget ) noexcept
{
    ListBinding &shown = list_of_row( context );
    Stage &stage = *shown.stage;
    const std::size_t slot = shown.list->slot_of( *static_cast<gui::Table *>( context ) );
    // A value of the row's item, at its uid (0 until the row has one), or one of its own.
    std::uint32_t uid = 0;
    if( node.row_uid && slot < shown.list->rows_built() ) {
        uid = stage.uid_at( shown, shown.list->row_at( slot ) );
    }
    const messaging::Address address{ node.bind, uid };
    const auto owner = static_cast<std::uint8_t>( slot );
    Binding *bound = stage.bind( owner, layout, node, widget, address );
    if( bound != nullptr ) {
        bound->in_row = true;
        bound->row_uid = node.row_uid;
        const auto list = static_cast<unsigned>( &shown - stage.drawing_->lists.data() );
        bound->list = static_cast<std::uint8_t>( list & 3U ); // max_lists: two bits
    }
}

namespace
{

/// The widget that has the value: a joystick or a track pad whose tap sends a
/// line is inside the widget that keeps the line.
[[nodiscard]] gui::Widget *bound_widget( gui::NodeType type, gui::Widget &widget ) noexcept
{
    gui::Widget *inner = nullptr;
    if( type == gui::NodeType::joystick ) {
        inner = gui::actor_cast<gui::Joystick>( &widget );
    } else if( type == gui::NodeType::track_pad ) {
        inner = gui::actor_cast<gui::TrackPad>( &widget );
    }
    return inner != nullptr ? inner : &widget;
}

} // namespace

Stage::Binding *Stage::bind( std::uint8_t owner, const gui::Layout &layout,
                             const gui::LayoutNode &node, gui::Widget &widget,
                             messaging::Address address ) noexcept
{
    Binding *slot = nullptr;
    for( Binding &binding : drawing_->bindings ) {
        if( binding.widget == nullptr ) {
            slot = &binding;
            break;
        }
    }
    if( slot == nullptr ) {
        if( !bindings_full_ ) {
            const std::string_view name = name_of( layout );
            say( "stage: %.*s: more than %zu bound values; the rest show their own text",
                 static_cast<int>( name.size() ), name.data(), max_bindings );
            bindings_full_ = true;
        }
        return nullptr;
    }
    *slot = {};
    slot->address = address;
    slot->widget = bound_widget( node.type, widget );
    slot->type = node.type;
    slot->value = node.value;
    slot->owner = owner;
    slot->sends_set = node.sends_set;
    // A row's item's value with no item yet (uid 0) is not an address.
    const bool addressed = !node.row_uid || address.uid != 0;
    // The widgets' callbacks are std::function (the gui's, from before):
    // two pointers fit in its own storage, so this allocates nothing.
    const auto toggled = [this, &widget]( bool on ) { edited( widget, on ); };
    const auto moved = [this, &widget]( float value ) { edited( widget, value ); };
    if( node.sends_set ) {
        switch( node.type ) {
            case gui::NodeType::check_box:
                static_cast<gui::CheckBox &>( widget ).set_on_change( toggled );
                break;
            case gui::NodeType::slider:
                static_cast<gui::Slider &>( widget ).set_on_change( moved );
                break;
            case gui::NodeType::text_field:
                static_cast<gui::TextField &>( widget ).set_on_commit( &Stage::committed, this );
                break;
            case gui::NodeType::choice:
                static_cast<gui::Choice &>( widget ).set_on_change( &Stage::chosen, this );
                break;
            case gui::NodeType::number_field:
                static_cast<gui::NumberField &>( widget ).set_on_change( &Stage::numbered, this );
                break;
            case gui::NodeType::toggle:
                static_cast<gui::ToggleButton &>( widget ).set_on_change( toggled );
                break;
            case gui::NodeType::radio:
                static_cast<gui::RadioGroup &>( widget ).set_on_change( &Stage::picked, this );
                break;
            case gui::NodeType::text_area:
                static_cast<gui::TextArea &>( widget ).set_on_change( &Stage::written, this );
                break;
            case gui::NodeType::search_bar:
                static_cast<gui::SearchBar &>( widget ).set_on_change( &Stage::searched, this );
                break;
            case gui::NodeType::joystick:
                static_cast<gui::Joystick *>( slot->widget )->set_on_change( &Stage::leaned, this );
                break;
            case gui::NodeType::track_pad:
                static_cast<gui::TrackPad *>( slot->widget )->set_on_change( &Stage::rubbed, this );
                break;
            default:
                break;
        }
    }
    if( !addressed ) {
        return slot;
    }
    // Its value stays in the cache while it is shown.
    static_cast<void>( telegraph_.bind( slot->address ) );
    if( const std::optional<messaging::CachedValue> now = telegraph_.find( slot->address ) ) {
        show( *slot, now->telegram, now->data );
    }
    return slot;
}

void Stage::unbind( Binding &binding ) noexcept
{
    if( !binding.row_uid || binding.address.uid != 0 ) {
        telegraph_.unbind( binding.address );
    }
    binding = {};
}

void Stage::unbind_all() noexcept
{
    if( drawing_ == nullptr ) {
        return;
    }
    for( Binding &binding : drawing_->bindings ) {
        if( binding.widget != nullptr ) {
            unbind( binding );
        }
    }
    bindings_full_ = false;
    drop_lists( screen_owner, true );
}

void Stage::unbind_owner( std::uint8_t owner ) noexcept
{
    if( drawing_ == nullptr ) {
        return;
    }
    for( Binding &binding : drawing_->bindings ) {
        if( binding.widget == nullptr ) {
            continue;
        }
        // A row's binding belongs to its list's owner.
        bool owned = binding.owner == owner;
        if( binding.in_row ) {
            owned = drawing_->lists[binding.list].owner == owner;
        }
        if( owned ) {
            unbind( binding );
        }
    }
    drop_lists( owner, false );
}

bool Stage::held( const Binding &binding ) noexcept
{
    switch( binding.type ) {
        case gui::NodeType::slider:
            return static_cast<const gui::Slider *>( binding.widget )->dragging();
        case gui::NodeType::choice: // its list open: the user's still
            return static_cast<const gui::Choice *>( binding.widget )->is_open();
        case gui::NodeType::number_field: { // dragged, or typed
            const auto *field = static_cast<const gui::NumberField *>( binding.widget );
            return field->dragging() || field->editing();
        }
        case gui::NodeType::text_field: {
            // An edit put back is the user's still, focused or not.
            const auto *field = static_cast<const gui::TextField *>( binding.widget );
            return field->focused() || field->edited();
        }
        case gui::NodeType::search_bar:
            return static_cast<gui::SearchBar *>( binding.widget )->field().focused();
        case gui::NodeType::text_area:
            return ui() != nullptr && ui()->focused() == binding.widget;
        case gui::NodeType::track_pad:
            return static_cast<const gui::TrackPad *>( binding.widget )->touched();
        default:
            return false;
    }
}

void Stage::show( Binding &binding, const messaging::Telegram &telegram,
                  std::span<const std::byte> data ) noexcept
{
    if( telegram.type() != binding.value ) {
        return; // not the type it was bound as: a model's key and names.json disagree
    }
    binding.stale = false;
    // A value's text, when it is not text already: the longest, four floats.
    std::array<char, 128> scratch{};
    std::string_view text;
    switch( binding.type ) {
        case gui::NodeType::label:
        case gui::NodeType::text_field:
        case gui::NodeType::choice:
        case gui::NodeType::radio:
        case gui::NodeType::text_area:
        case gui::NodeType::selectable_text:
        case gui::NodeType::search_bar:
            text = text_of( telegram, data, scratch );
            break;
        default:
            break;
    }
    // The widgets tell of changes made here as of the user's: not sent back.
    applying_ = true;
    switch( binding.type ) {
        case gui::NodeType::label:
            static_cast<gui::Label *>( binding.widget )->set_text( text );
            break;
        case gui::NodeType::check_box:
            static_cast<gui::CheckBox *>( binding.widget )->set_checked( telegram.as_boolean() );
            break;
        case gui::NodeType::slider:
            static_cast<gui::Slider *>( binding.widget )->set_value( number_of( telegram ) );
            break;
        case gui::NodeType::progress_bar:
            static_cast<gui::ProgressBar *>( binding.widget )->set_value( number_of( telegram ) );
            break;
        case gui::NodeType::number_field:
            static_cast<gui::NumberField *>( binding.widget )->set_value( number_of( telegram ) );
            break;
        case gui::NodeType::text_field:
            static_cast<gui::TextField *>( binding.widget )->set_text( text );
            break;
        case gui::NodeType::choice:
        case gui::NodeType::radio: {
            // The item's index, or the item; one it does not have: none.
            const auto pick = [&]( auto &one ) {
                std::size_t index = one.none;
                if( binding.value == messaging::ValueType::integer ) {
                    const std::int64_t at = telegram.as_integer();
                    index = at >= 0 ? static_cast<std::size_t>( at ) : one.none;
                } else {
                    const auto found = std::ranges::find( one.items(), text );
                    if( found != one.items().end() ) {
                        index = static_cast<std::size_t>( found - one.items().begin() );
                    }
                }
                one.set_selected( index );
            };
            if( binding.type == gui::NodeType::choice ) {
                pick( *static_cast<gui::Choice *>( binding.widget ) );
            } else {
                pick( *static_cast<gui::RadioGroup *>( binding.widget ) );
            }
            break;
        }
        case gui::NodeType::toggle:
            static_cast<gui::ToggleButton *>( binding.widget )
                ->set_checked( telegram.as_boolean() );
            break;
        case gui::NodeType::text_area:
            if( auto &area = *static_cast<gui::TextArea *>( binding.widget );
                area.text() != text ) {
                area.set_text( text ); // its caret kept while the words are its own
            }
            break;
        case gui::NodeType::selectable_text:
            static_cast<gui::SelectableText *>( binding.widget )->set_text( text );
            break;
        case gui::NodeType::search_bar:
            static_cast<gui::SearchBar *>( binding.widget )->set_text( text );
            break;
        case gui::NodeType::track_pad: {
            const std::array<float, 4> at = telegram.as_floats();
            static_cast<gui::TrackPad *>( binding.widget )->set_moved( at[0], at[1] );
            break;
        }
        default:
            break;
    }
    applying_ = false;
}

void Stage::blank( Binding &binding ) noexcept
{
    // A row whose item has not come: nothing, until it does.
    applying_ = true;
    constexpr float lowest = std::numeric_limits<float>::lowest(); // the widget's minimum
    switch( binding.type ) {
        case gui::NodeType::label:
            static_cast<gui::Label *>( binding.widget )->set_text( {} );
            break;
        case gui::NodeType::check_box:
            static_cast<gui::CheckBox *>( binding.widget )->set_checked( false );
            break;
        case gui::NodeType::slider:
            static_cast<gui::Slider *>( binding.widget )->set_value( lowest );
            break;
        case gui::NodeType::progress_bar:
            static_cast<gui::ProgressBar *>( binding.widget )->set_value( lowest );
            break;
        case gui::NodeType::number_field:
            static_cast<gui::NumberField *>( binding.widget )->set_value( lowest );
            break;
        case gui::NodeType::text_field:
            static_cast<gui::TextField *>( binding.widget )->set_text( {} );
            break;
        case gui::NodeType::choice:
            static_cast<gui::Choice *>( binding.widget )->set_selected( gui::Choice::none );
            break;
        case gui::NodeType::radio:
            static_cast<gui::RadioGroup *>( binding.widget )->set_selected( gui::RadioGroup::none );
            break;
        case gui::NodeType::toggle:
            static_cast<gui::ToggleButton *>( binding.widget )->set_checked( false );
            break;
        case gui::NodeType::text_area:
            static_cast<gui::TextArea *>( binding.widget )->set_text( {} );
            break;
        case gui::NodeType::selectable_text:
            static_cast<gui::SelectableText *>( binding.widget )->set_text( {} );
            break;
        case gui::NodeType::search_bar:
            static_cast<gui::SearchBar *>( binding.widget )->set_text( {} );
            break;
        default:
            break;
    }
    applying_ = false;
}

void Stage::changed( const messaging::Received &received ) noexcept
{
    if( drawing_ == nullptr ) {
        return;
    }
    // A list's count, or a row's item: the list and the cache follow.
    list_state( received );
    // Shown from the cache, which has it now: its text is where its
    // reference says, which a telegram straight from the ring's is not.
    const messaging::Address address = received.telegram.address();
    std::optional<messaging::CachedValue> now;
    for( Binding &binding : drawing_->bindings ) {
        if( binding.widget == nullptr || !( binding.address == address ) ) {
            continue;
        }
        if( held( binding ) ) {
            binding.stale = true; // the user has it: shown when they let go
            continue;
        }
        if( !now ) {
            now = telegraph_.find( address );
        }
        if( now ) {
            show( binding, now->telegram, now->data );
        }
    }
}

Stage::Binding *Stage::binding_of( const gui::Widget &widget ) noexcept
{
    if( drawing_ == nullptr ) {
        return nullptr;
    }
    for( Binding &binding : drawing_->bindings ) {
        if( binding.widget == &widget ) {
            // A row's widget whose row has no item yet has nowhere to send.
            const bool addressed = !binding.row_uid || binding.address.uid != 0;
            return addressed ? &binding : nullptr;
        }
    }
    return nullptr;
}

void Stage::edited( gui::Widget &widget, bool on ) noexcept
{
    Binding *binding = applying_ ? nullptr : binding_of( widget );
    if( binding == nullptr || !binding->sends_set ) {
        return;
    }
    set( messaging::Telegram::boolean( messaging::Verb::set, binding->address, on ), {} );
}

void Stage::edited( gui::Widget &widget, float value ) noexcept
{
    Binding *binding = applying_ ? nullptr : binding_of( widget );
    if( binding == nullptr || !binding->sends_set ) {
        return;
    }
    // A drag moves many times a frame: the frame sends the last.
    binding->pending = value;
    binding->sending = true;
}

void Stage::committed( void *context, gui::TextField &field ) noexcept
{
    static_cast<Stage *>( context )->edited( field );
}

void Stage::edited( gui::TextField &field ) noexcept
{
    Binding *binding = applying_ ? nullptr : binding_of( field );
    if( binding == nullptr || !binding->sends_set ) {
        return;
    }
    send_text( *binding, field.text() );
}

void Stage::chosen( void *context, gui::Choice &choice, std::size_t index ) noexcept
{
    auto &stage = *static_cast<Stage *>( context );
    Binding *binding = stage.applying_ ? nullptr : stage.binding_of( choice );
    if( binding == nullptr || !binding->sends_set || index == gui::Choice::none ) {
        return;
    }
    if( binding->value == messaging::ValueType::integer ) {
        stage.edited( choice, static_cast<float>( index ) );
    } else {
        stage.send_text( *binding, choice.items()[index] );
    }
}

void Stage::picked( void *context, gui::RadioGroup &group, std::size_t index ) noexcept
{
    auto &stage = *static_cast<Stage *>( context );
    Binding *binding = stage.applying_ ? nullptr : stage.binding_of( group );
    if( binding == nullptr || !binding->sends_set || index == gui::RadioGroup::none ) {
        return;
    }
    if( binding->value == messaging::ValueType::integer ) {
        stage.edited( group, static_cast<float>( index ) );
    } else {
        stage.send_text( *binding, group.items()[index] );
    }
}

void Stage::written( void *context, gui::TextArea &area ) noexcept
{
    auto &stage = *static_cast<Stage *>( context );
    Binding *binding = stage.applying_ ? nullptr : stage.binding_of( area );
    if( binding != nullptr && binding->sends_set ) {
        stage.send_text( *binding, area.text() );
    }
}

void Stage::searched( void *context, gui::SearchBar &bar ) noexcept
{
    auto &stage = *static_cast<Stage *>( context );
    Binding *binding = stage.applying_ ? nullptr : stage.binding_of( bar );
    if( binding != nullptr && binding->sends_set ) {
        stage.send_text( *binding, bar.text() );
    }
}

void Stage::send_place( const gui::Widget &widget, float x, float y ) noexcept
{
    const Binding *binding = applying_ ? nullptr : binding_of( widget );
    if( binding != nullptr && binding->sends_set ) {
        const std::array<float, 2> at{ x, y };
        set( messaging::Telegram::floats( messaging::Verb::set, binding->address, at ), {} );
    }
}

void Stage::leaned( void *context, gui::Joystick &stick, float x, float y ) noexcept
{
    static_cast<Stage *>( context )->send_place( stick, x, y );
}

void Stage::rubbed( void *context, gui::TrackPad &pad ) noexcept
{
    static_cast<Stage *>( context )->send_place( pad, pad.moved_x(), pad.moved_y() );
}

void Stage::numbered( void *context, gui::NumberField &field, double value ) noexcept
{
    // As a slider's: the frame sends the last of a drag.
    static_cast<Stage *>( context )->edited( field, static_cast<float>( value ) );
}

void Stage::send_text( Binding &binding, std::string_view text ) noexcept
{
    std::array<std::byte, 1024> storage{};
    messaging::TelegramData data( storage );
    const auto *bytes = reinterpret_cast<const std::byte *>( text.data() );
    const std::optional<messaging::DataRef> where = data.append( { bytes, text.size() } );
    if( !where ) {
        say( "stage: an edit was not sent: more than %zu bytes of text", storage.size() );
        return;
    }
    const messaging::ValueType type = messaging::ValueType::text;
    set( messaging::Telegram::data( messaging::Verb::set, binding.address, type, *where ),
         data.bytes() );
}

void Stage::send_edits() noexcept
{
    if( drawing_ == nullptr ) {
        return;
    }
    for( Binding &binding : drawing_->bindings ) {
        if( binding.widget == nullptr ) {
            continue;
        }
        if( binding.sending ) {
            binding.sending = false;
            const messaging::Verb verb = messaging::Verb::set;
            if( binding.value == messaging::ValueType::integer ) {
                const auto whole = static_cast<std::int64_t>( std::lround( binding.pending ) );
                set( messaging::Telegram::integer( verb, binding.address, whole ), {} );
            } else {
                const auto number = static_cast<double>( binding.pending );
                set( messaging::Telegram::number( verb, binding.address, number ), {} );
            }
        }
        // Let go: the model's latest value is shown.
        if( binding.stale && !held( binding ) ) {
            const std::optional<messaging::CachedValue> now = telegraph_.find( binding.address );
            if( now ) {
                show( binding, now->telegram, now->data );
            }
        }
    }
}

// --- lists -----------------------------------------------------------------

std::size_t Stage::lists() const noexcept
{
    if( drawing_ == nullptr ) {
        return 0;
    }
    std::size_t count = 0;
    for( const ListBinding &shown : drawing_->lists ) {
        count += shown.list != nullptr ? 1 : 0;
    }
    return count;
}

void Stage::listed( void *context, const gui::Layout &layout, const gui::LayoutNode &node,
                    gui::List &list ) noexcept
{
    static_cast<Stage *>( context )->add_list( screen_owner, layout, node, list );
}

void Stage::listed_in_pane( void *context, const gui::Layout &layout, const gui::LayoutNode &node,
                            gui::List &list ) noexcept
{
    Pane &pane = *static_cast<Pane *>( context );
    const auto slot = static_cast<std::uint8_t>( &pane - pane.stage->panes_.data() );
    pane.stage->add_list( slot, layout, node, list );
}

Stage::ListBinding &Stage::list_of_row( void *context ) noexcept
{
    // A row's hooks have its table as their context; its list, the binding.
    const auto &row = *static_cast<const gui::Table *>( context );
    const auto *list = gui::actor_cast<gui::List>( row.parent() );
    return *static_cast<ListBinding *>( list->owner() );
}

void Stage::add_list( std::uint8_t owner, const gui::Layout &layout, const gui::LayoutNode &node,
                      gui::List &list ) noexcept
{
    const std::string_view name = name_of( layout );
    const std::string_view rows = layout.text( node.bind_text );
    ListBinding *free = nullptr;
    for( ListBinding &shown : drawing_->lists ) {
        if( shown.list != nullptr && shown.rows == node.bind ) {
            // The model keeps one view of a list: one widget shows it.
            say( "stage: %.*s: %.*s is shown already; this one stays empty",
                 static_cast<int>( name.size() ), name.data(), static_cast<int>( rows.size() ),
                 rows.data() );
            list.set_row_hooks( {}, nullptr );
            return;
        }
        if( shown.list == nullptr && free == nullptr ) {
            free = &shown;
        }
    }
    if( free == nullptr ) {
        say( "stage: %.*s: more than %zu lists; the rest stay empty",
             static_cast<int>( name.size() ), name.data(), max_lists );
        list.set_row_hooks( {}, nullptr );
        return;
    }
    ListBinding &shown = *free;
    shown = ListBinding{};
    shown.stage = this;
    shown.list = &list;
    shown.rows = node.bind;
    shown.count = messaging::Name::from_id( messaging::name_hash( ".count", node.bind.id ) );
    shown.owner = owner;
    // The values a row shows of its item: kept in the cache for every row asked for.
    const gui::Layout row = list.row();
    for( const gui::LayoutNode &inside : row.nodes() ) {
        if( !inside.row_uid || inside.bind.id == 0 ) {
            continue;
        }
        const auto end = shown.values.begin() + shown.value_count;
        if( std::find( shown.values.begin(), end, inside.bind ) != end ) {
            continue;
        }
        if( shown.value_count == max_row_values ) {
            say( "stage: %.*s: a row of %.*s shows more than %zu of its item's values",
                 static_cast<int>( name.size() ), name.data(), static_cast<int>( rows.size() ),
                 rows.data(), max_row_values );
            break;
        }
        shown.values[shown.value_count++] = inside.bind;
    }
    gui::LayoutHooks hooks;
    hooks.tapped = &Stage::tapped_in_row;
    hooks.tapped_row = &Stage::tapped_row_uid;
    hooks.bound = &Stage::bound_in_row;
    hooks.custom = &Stage::made_in_row;
    hooks.icon = icon_source_ != nullptr ? &Stage::icon_in_row : nullptr;
    list.set_row_hooks( hooks, &shown );
    list.set_on_row( &Stage::row_shown, &shown );
    // Its count stays in the cache while it is shown.
    static_cast<void>( telegraph_.bind( { shown.count, 0 } ) );
    const std::optional<messaging::CachedValue> count = telegraph_.find( { shown.count, 0 } );
    if( count ) {
        const std::uint32_t rows_now = rows_of( count->telegram.as_integer() );
        list.set_count( rows_now );
        shown.window.set_count( rows_now );
    }
    // A new widget knows nothing: the model sends all of it again, from the count.
    const messaging::SendResult reset = telegraph_.reset_view( shown.rows, rows );
    shown.reset_unsent = reset != messaging::SendResult::sent;
}

void Stage::drop_list( ListBinding &shown ) noexcept
{
    telegraph_.unbind( { shown.count, 0 } );
    for( std::uint32_t i = 0; i < shown.asked.rows; ++i ) {
        const std::uint32_t row = shown.asked.first + i;
        telegraph_.unbind( { shown.rows, row } );
        if( shown.kept.empty() ) {
            continue; // no row asked for has kept an item yet
        }
        const std::uint32_t kept = shown.kept[row % shown.kept.size()];
        if( kept != 0 ) {
            keep_item( shown, kept, false );
        }
    }
    shown = ListBinding{};
}

void Stage::drop_lists( std::uint8_t owner, bool every ) noexcept
{
    if( drawing_ == nullptr ) {
        return;
    }
    for( ListBinding &shown : drawing_->lists ) {
        if( shown.list != nullptr && ( every || shown.owner == owner ) ) {
            drop_list( shown );
        }
    }
}

std::uint32_t Stage::uid_at( const ListBinding &shown, std::uint32_t index ) const noexcept
{
    if( index == gui::List::no_row ) {
        return 0;
    }
    const std::optional<messaging::CachedValue> row = telegraph_.find( { shown.rows, index } );
    if( !row || row->telegram.type() != messaging::ValueType::integer ) {
        return 0;
    }
    const std::int64_t uid = row->telegram.as_integer();
    return uid > 0 && uid <= UINT32_MAX ? static_cast<std::uint32_t>( uid ) : 0;
}

void Stage::keep_item( ListBinding &shown, std::uint32_t uid, bool keep ) noexcept
{
    for( std::size_t i = 0; i < shown.value_count; ++i ) {
        const messaging::Address value{ shown.values[i], uid };
        if( keep ) {
            static_cast<void>( telegraph_.bind( value ) );
        } else {
            telegraph_.unbind( value );
        }
    }
}

void Stage::row_shown( void *context, gui::List & /*list*/, std::size_t slot,
                       std::uint32_t /*index*/ ) noexcept
{
    ListBinding &shown = *static_cast<ListBinding *>( context );
    shown.stage->show_row( shown, slot );
}

void Stage::show_row( ListBinding &shown, std::size_t slot ) noexcept
{
    const auto list = static_cast<std::uint8_t>( &shown - drawing_->lists.data() );
    const std::uint32_t uid = uid_at( shown, shown.list->row_at( slot ) );
    for( Binding &binding : drawing_->bindings ) {
        const bool here = binding.widget != nullptr && binding.in_row && binding.list == list;
        if( !here || binding.owner != slot || !binding.row_uid ) {
            continue;
        }
        if( binding.address.uid == uid && uid != 0 ) {
            continue;
        }
        // Another item: its values, from the cache, or nothing until they come.
        if( binding.address.uid != 0 ) {
            telegraph_.unbind( binding.address );
        }
        binding.address.uid = uid;
        binding.stale = false;
        std::optional<messaging::CachedValue> now;
        if( uid != 0 ) {
            static_cast<void>( telegraph_.bind( binding.address ) );
            now = telegraph_.find( binding.address );
        }
        if( now ) {
            show( binding, now->telegram, now->data );
        } else {
            blank( binding );
        }
    }
}

void Stage::list_state( const messaging::Received &received ) noexcept
{
    const messaging::Address address = received.telegram.address();
    const bool integer = received.telegram.type() == messaging::ValueType::integer;
    for( ListBinding &shown : drawing_->lists ) {
        if( shown.list == nullptr || !integer ) {
            continue;
        }
        const std::int64_t value = received.telegram.as_integer();
        if( address.name == shown.count && address.uid == 0 ) {
            const std::uint32_t count = rows_of( value );
            shown.list->set_count( count );
            shown.window.set_count( count );
            return;
        }
        if( address.name != shown.rows ) {
            continue;
        }
        // Row `address.uid` shows the item `value`: the cache keeps its values
        // while the row is asked for, the new before the old let go.
        const std::uint32_t row = address.uid;
        const std::uint32_t uid = rows_of( value );
        const bool asked = row >= shown.asked.first && row - shown.asked.first < shown.asked.rows;
        if( asked && !shown.kept.empty() ) {
            std::uint32_t &kept = shown.kept[row % shown.kept.size()];
            if( kept != uid ) {
                keep_item( shown, uid, true );
                if( kept != 0 ) {
                    keep_item( shown, kept, false );
                }
                kept = uid;
            }
        }
        const std::size_t slot = shown.list->slot_showing( row );
        if( slot < shown.list->rows_built() ) {
            show_row( shown, slot );
        }
        return;
    }
}

void Stage::size_lists() noexcept
{
    if( drawing_ == nullptr ) {
        return;
    }
    // When a screen or pane is built, not in a frame: each new list's rows
    // and their items' values in at most half the cache, shared by the lists
    // shown. Its buffer is its one allocation, made here (7.8: a frame made
    // it, once the list had a height).
    const std::size_t shown_lists = lists();
    for( ListBinding &shown : drawing_->lists ) {
        if( shown.list == nullptr || !shown.kept.empty() ) {
            continue;
        }
        const std::size_t per_row = 1 + shown.value_count;
        const std::size_t room = messaging::telegraph_size::cache / 2 / shown_lists;
        const std::size_t view = messaging::telegraph_size::list_view;
        const std::size_t most = std::clamp<std::size_t>( room / per_row, 1, view );
        shown.window = messaging::ListWindow( static_cast<std::uint32_t>( most ) );
        shown.window.set_count( shown.list->count() );
        shown.kept.assign( most, 0 );
        // Its rows, as many as the screen could show: a pane has a share of
        // the screen whatever it holds, so the list may grow into it when its
        // count comes, and a frame builds nothing.
        shown.list->reserve_rows( drawing_->painter, drawing_->ui.skin(), logical_height_ );
    }
}

void Stage::ask_views() noexcept
{
    if( drawing_ == nullptr ) {
        return;
    }
    for( ListBinding &shown : drawing_->lists ) {
        if( shown.list != nullptr ) {
            ask_view( shown );
        }
    }
}

void Stage::ask_view( ListBinding &shown ) noexcept
{
    const std::string_view rows_text{};
    if( shown.reset_unsent ) {
        const messaging::SendResult sent = telegraph_.reset_view( shown.rows, rows_text );
        shown.reset_unsent = sent != messaging::SendResult::sent;
        return;
    }
    const gui::List &list = *shown.list;
    const std::uint32_t screen = list.rows_on_screen();
    if( screen == 0 ) {
        return; // not laid out yet
    }
    if( shown.kept.empty() ) {
        return; // sized when it was built: size_lists()
    }
    const std::size_t most = shown.kept.size();
    if( most < screen && !shown.told_short ) {
        shown.told_short = true;
        say( "stage: a list shows %u rows; the cache keeps %zu of them: raise TELEGRAPH_CACHE",
             static_cast<unsigned>( screen ), most );
    }
    const std::optional<messaging::RowSpan> span = shown.window.visible( list.first_row(), screen );
    if( !span && !shown.view_unsent ) {
        return;
    }
    const messaging::RowSpan want = span ? *span : shown.window.window();
    const auto inside = []( messaging::RowSpan rows, std::uint32_t row ) noexcept {
        return row >= rows.first && row - rows.first < rows.rows;
    };
    // The rows no longer asked for let go, and their items' values.
    for( std::uint32_t i = 0; i < shown.asked.rows; ++i ) {
        const std::uint32_t row = shown.asked.first + i;
        if( inside( want, row ) ) {
            continue;
        }
        telegraph_.unbind( { shown.rows, row } );
        std::uint32_t &kept = shown.kept[row % shown.kept.size()];
        if( kept != 0 ) {
            keep_item( shown, kept, false );
            kept = 0;
        }
    }
    // The new ones kept, so their answers have room when they come.
    for( std::uint32_t i = 0; i < want.rows; ++i ) {
        const std::uint32_t row = want.first + i;
        if( !inside( shown.asked, row ) ) {
            static_cast<void>( telegraph_.bind( { shown.rows, row } ) );
        }
    }
    shown.asked = want;
    if( want.rows == 0 ) {
        shown.view_unsent = false;
        return;
    }
    const messaging::SendResult sent = telegraph_.view( shown.rows, rows_text, want );
    shown.view_unsent = sent != messaging::SendResult::sent;
}

void Stage::set( const messaging::Telegram &telegram, std::span<const std::byte> data ) noexcept
{
    const messaging::SendResult sent = telegraph_.send( telegram, data );
    if( sent == messaging::SendResult::full || sent == messaging::SendResult::too_large ) {
        say( "stage: an edit was not sent: the Telegraph had no room" );
    }
}

// --- taps ------------------------------------------------------------------

void Stage::tapped( void *context, std::string_view line ) noexcept
{
    static_cast<Stage *>( context )->tap( line );
}

void Stage::tapped_in_pane( void *context, std::string_view line ) noexcept
{
    Pane &pane = *static_cast<Pane *>( context );
    Stage &stage = *pane.stage;
    if( gui::read_tap( line ).kind != gui::TapKind::close ) {
        stage.tap( line );
        return;
    }
    // This pane, whichever is on top.
    const auto slot = static_cast<std::uint8_t>( &pane - stage.panes_.data() );
    stage.change( { gui::TapKind::close, slot, {} } );
}

void Stage::closed_by_button( void *context ) noexcept
{
    // As a `close` tap in it: this pane, once the tap is done.
    Pane &pane = *static_cast<Pane *>( context );
    Stage &stage = *pane.stage;
    const auto slot = static_cast<std::uint8_t>( &pane - stage.panes_.data() );
    stage.change( { gui::TapKind::close, slot, {} } );
}

std::unique_ptr<gui::Widget> Stage::made_in_pane( void *context, std::string_view name )
{
    return made( static_cast<Pane *>( context )->stage, name );
}

void Stage::tapped_in_row( void *context, std::string_view line ) noexcept
{
    // A row's own tap, as its list's screen or pane takes it.
    const ListBinding &shown = list_of_row( context );
    Stage &stage = *shown.stage;
    if( shown.owner == screen_owner ) {
        tapped( &stage, line );
    } else {
        tapped_in_pane( &stage.panes_[shown.owner], line );
    }
}

void Stage::tapped_row_uid( void *context, std::string_view line ) noexcept
{
    const ListBinding &shown = list_of_row( context );
    Stage &stage = *shown.stage;
    const std::size_t slot = shown.list->slot_of( *static_cast<const gui::Table *>( context ) );
    std::uint32_t uid = 0;
    if( slot < shown.list->rows_built() ) {
        uid = stage.uid_at( shown, shown.list->row_at( slot ) );
    }
    if( uid == 0 ) {
        stage.say( "stage: tap %.*s: its row's item has not come yet; not sent",
                   static_cast<int>( line.size() ), line.data() );
        return;
    }
    stage.send( line, uid );
}

std::unique_ptr<gui::Widget> Stage::made_in_row( void *context, std::string_view name )
{
    return made( list_of_row( context ).stage, name );
}

void Stage::set_icons( IconSource source, void *context ) noexcept
{
    icon_source_ = source;
    icon_context_ = context;
}

gui::DrawablePtr Stage::icon_named( std::string_view name ) const
{
    return icon_source_ != nullptr ? icon_source_( icon_context_, name ) : nullptr;
}

gui::DrawablePtr Stage::icon( void *context, std::string_view name )
{
    const auto &stage = *static_cast<Stage *>( context );
    return stage.icon_source_ != nullptr ? stage.icon_source_( stage.icon_context_, name )
                                         : nullptr;
}

gui::DrawablePtr Stage::icon_in_pane( void *context, std::string_view name )
{
    return icon( static_cast<Pane *>( context )->stage, name );
}

gui::DrawablePtr Stage::icon_in_row( void *context, std::string_view name )
{
    return icon( list_of_row( context ).stage, name );
}

std::unique_ptr<gui::Widget> Stage::made( void *context, std::string_view name )
{
    auto &stage = *static_cast<Stage *>( context );
    for( std::size_t i = 0; i < stage.custom_count_; ++i ) {
        if( stage.customs_[i].name == name ) {
            std::unique_ptr<gui::Widget> widget = stage.customs_[i].make( stage );
            if( widget != nullptr ) {
                gui::detail::MadeAs::set( *widget, static_cast<std::uint8_t>( i + 1 ) );
            }
            return widget;
        }
    }
    stage.missed();
    stage.say( "stage: no custom type %.*s: nothing registered it (Stage::custom, in "
               "squared_main or the start of the module that owns it)",
               static_cast<int>( name.size() ), name.data() );
    return nullptr;
}

gui::TreeModel *Stage::model_of( void *context, std::string_view name )
{
    auto &stage = *static_cast<Stage *>( context );
    const auto trees =
        std::span( stage.customs_ ).last( stage.tree_count_ );
    if( const auto found = std::ranges::find( trees, name, &Custom::name ); found != trees.end() ) {
        return found->model;
    }
    stage.missed();
    stage.say( "stage: no tree %.*s: nothing gave its model (Stage::tree, in squared_main or the "
               "start of the module that owns it)",
               static_cast<int>( name.size() ), name.data() );
    return nullptr;
}

gui::TreeModel *Stage::model_of_pane( void *context, std::string_view name )
{
    return model_of( static_cast<Pane *>( context )->stage, name );
}

void Stage::missed() noexcept
{
    if( missing_ < 255 ) {
        ++missing_;
    }
}

void Stage::tap( std::string_view line ) noexcept
{
    const gui::Tap read = gui::read_tap( line );
    switch( read.kind ) {
        case gui::TapKind::telegram:
            send( line );
            return;
        case gui::TapKind::push:
        case gui::TapKind::replace: {
            const Shown to = resolve( read.target );
            if( to.layout == nullptr && to.screen == nullptr ) {
                missed();
                say( "stage: tap %.*s: no layout or added screen is called that",
                     static_cast<int>( line.size() ), line.data() );
                return;
            }
            if( read.kind == gui::TapKind::replace && to.layout != nullptr ) {
                static_cast<void>( replace( *to.layout ) );
            } else if( read.kind == gui::TapKind::replace ) {
                change( { gui::TapKind::replace, top_pane, to } );
            } else if( to.layout != nullptr ) {
                static_cast<void>( push( *to.layout ) );
            } else {
                static_cast<void>( push_screen( *to.screen ) );
            }
            return;
        }
        case gui::TapKind::back:
            // At the root, what the back button does there: to the background.
            if( !back() ) {
                background_ = true;
            }
            return;
        case gui::TapKind::quit:
            leave_ = true;
            return;
        case gui::TapKind::open: {
            const Shown to = resolve( read.target );
            if( to.layout != nullptr ) {
                static_cast<void>( open( *to.layout ) );
            } else if( to.screen != nullptr ) {
                static_cast<void>( open_screen( *to.screen ) );
            } else {
                missed();
                say( "stage: tap %.*s: no layout or added screen is called that",
                     static_cast<int>( line.size() ), line.data() );
            }
            return;
        }
        case gui::TapKind::close:
            // A pane's own close comes through tapped_in_pane.
            say( "stage: tap close: this is a screen, not a pane" );
            return;
        case gui::TapKind::none:
        case gui::TapKind::invalid:
            say( "stage: tap %.*s: not a tap", static_cast<int>( line.size() ), line.data() );
            return;
    }
}

void Stage::send( std::string_view line, std::uint32_t uid ) noexcept
{
    std::array<std::byte, 1024> storage{};
    messaging::TelegramData data( storage );
    const std::optional<messaging::Telegram> read = messaging::read_telegram( line, data );
    if( !read.has_value() ) {
        say( "stage: tap %.*s: not a telegram", static_cast<int>( line.size() ), line.data() );
        return;
    }
    // In a list's row, to the row's item.
    const messaging::Telegram telegram = uid != 0 ? read->with_uid( uid ) : *read;
    const messaging::SendResult sent = telegraph_.send( telegram, data.bytes() );
    if( sent == messaging::SendResult::full || sent == messaging::SendResult::too_large ) {
        say( "stage: tap %.*s: the Telegraph had no room; not sent",
             static_cast<int>( line.size() ), line.data() );
    }
}

} // namespace sq
