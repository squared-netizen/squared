export module sq.gui:audit;

export import :layout;
export import :layout_class;
export import :skin;
export import :src.rectangle;
export import :src.size;
import sq.graphics;
import std;

export namespace sq::gui
{

class Painter;
class Widget;

/** @brief What an audit found wrong (`audit`, `audit_skin`). */
enum class AuditKind : std::uint8_t {
    small_target,      ///< something to tap smaller than the skin's touch size
    low_contrast,      ///< text on its ground under WCAG AA's 4.5:1
    exit_out_of_reach, ///< back, close or quit in a phone's top third
    off_screen,        ///< past the screen's side, or its foot where nothing scrolls
};

/** @brief One finding: what, where, and the words a tool shows. */
struct AuditFinding final
{
        static constexpr std::size_t no_node = std::numeric_limits<std::size_t>::max();

        AuditKind kind = AuditKind::small_target;
        /// The layout's node it is about; `no_node` for the skin's colours.
        std::size_t node = no_node;
        /// Where it is, in the root's units (the screen's for audit_layout).
        Rectangle at{};
        /// What a person reads: "the button "Save" is 40 by 32; 48 is the least".
        std::string what;
};

/** @brief WCAG AA's least contrast for text: 4.5 to 1. */
inline constexpr float minimum_contrast = 4.5F;

/**
 * @brief Two colours' contrast as WCAG 2 counts it, 1 (the same) to 21
 * (black on white): their relative luminances, the lighter first, each plus
 * 0.05, divided. Alpha is not counted: the colours as drawn, opaque.
 */
[[nodiscard]] float contrast_ratio( graphics::Color a, graphics::Color b ) noexcept;

/**
 * @brief The skin's text on its grounds, each under `minimum_contrast` a
 * finding: text and muted text on the surface, the default label style's
 * colours on it, and the default button's and text field's text on the
 * control colour. Its tokens' colours: a skin of images is drawn from more
 * than these, and a person's eye is the last check.
 */
[[nodiscard]] std::vector<AuditFinding> audit_skin( const Skin &skin );

/**
 * @brief A layout's widgets, built and laid out (`widgets[i]` node i's, as
 * `LayoutHooks::made` hands them; null for none), checked in a `screen`
 * this size in classes `classes`:
 *
 * - **small_target**: a button, check box, choice, number or text field,
 *   slider or help marker, shown, narrower or shorter than the skin's
 *   `minimum_touch_size`;
 * - **exit_out_of_reach**: on a screen (not a pane) in a compact width held
 *   upright, a button whose tap is `back`, `close` or `quit` with its middle
 *   in the top third, where a thumb does not reach;
 * - **off_screen**: any shown widget reaching past the screen's left or right
 *   (nothing scrolls sideways), or past its top or foot when no scroll pane
 *   or list holds it: only the outermost, not each widget inside it.
 *
 * Positions are summed up the widgets' parents, so they are the root's.
 */
[[nodiscard]] std::vector<AuditFinding> audit( const Layout &layout,
                                               std::span<Widget *const> widgets, const Skin &skin,
                                               Size screen, LayoutClass classes );

/**
 * @brief `layout` built (`instantiate`), laid out at `screen` in `classes`
 * (its `when` applied as on a window of that size), and audited: what a
 * tool calls with a layout file (`sqgui check`). `painter` measures text;
 * an app's custom nodes are empty places (their cells' keys kept). A layout
 * that does not build (`check` fails) has no findings: check it first.
 */
[[nodiscard]] std::vector<AuditFinding> audit_layout( const Layout &layout, const Skin &skin,
                                                      Painter &painter, Size screen,
                                                      LayoutClass classes );

} // namespace sq::gui
