export module sq.gui:layout_class;

export import :actor;
import std;

export namespace sq::gui
{

/**
 * @brief How wide the window is, as Android's window size classes count it
 * (dp, a 160th of an inch): compact under 600 (a phone held upright),
 * medium 600 to 840 (a phone on its side, an unfolded foldable), expanded
 * 840 and up (a tablet, a desktop window).
 */
enum class WidthClass : std::uint8_t { compact, medium, expanded };

/** @brief How tall: compact under 480 dp (a phone on its side), medium to 900, expanded above. */
enum class HeightClass : std::uint8_t { compact, medium, expanded };

/**
 * @brief The window's size classes. Not squared's logical units: those make
 * every screen's shorter side 720, so a tablet would read as a big phone.
 * The Stage measures the window in dp, after the safe area, and a widget
 * asks `layout_class_of( *this )` in its layout.
 */
struct LayoutClass final
{
        WidthClass width = WidthClass::compact;
        HeightClass height = HeightClass::medium;

        friend constexpr bool operator==( const LayoutClass &,
                                          const LayoutClass & ) noexcept = default;
};

/// The breakpoints, in dp (Android's, from its window size classes).
inline constexpr float medium_width_dp = 600.0F;
inline constexpr float expanded_width_dp = 840.0F;
inline constexpr float medium_height_dp = 480.0F;
inline constexpr float expanded_height_dp = 900.0F;

/** @brief The classes of a window `width_dp` by `height_dp`. */
[[nodiscard]] constexpr LayoutClass layout_class_for( float width_dp, float height_dp ) noexcept
{
    LayoutClass out;
    out.width = width_dp >= expanded_width_dp ? WidthClass::expanded
                : width_dp >= medium_width_dp ? WidthClass::medium
                                              : WidthClass::compact;
    out.height = height_dp >= expanded_height_dp ? HeightClass::expanded
                 : height_dp >= medium_height_dp ? HeightClass::medium
                                                 : HeightClass::compact;
    return out;
}

/** @brief The classes of the window `actor` is in: its Ui's; the default outside one. */
[[nodiscard]] LayoutClass layout_class_of( const Actor &actor ) noexcept;

/// What a finger reliably hits, in dp: 48, 9 mm on any screen (Android's and
/// the web's guidance; Apple's 44 points).
inline constexpr float finger_dp = 48.0F;

/**
 * @brief How many of the units `actor` is laid out in make one dp, a 160th
 * of an inch, as the window is zoomed now (1.79.0). squared's units shrink
 * with the zoom and with a wide screen's height, a finger does not: a
 * control a thumb needs is `finger_dp * units_per_dp( *this )` across, asked
 * in `layout` or `preferred_size`. 1 outside a window. Told a new one, the
 * tree is laid out again.
 */
[[nodiscard]] float units_per_dp( const Actor &actor ) noexcept;

/**
 * @brief Whether a focused widget beneath `actor`'s root draws its focus
 * ring: only when keys moved the focus (Tab, the arrows, a controller's
 * navigation), never a touch, as the web's `:focus-visible`. A button tapped
 * is focused, and looks as it did. False in a tree of its own.
 */
[[nodiscard]] bool focus_visible( const Actor &actor ) noexcept;

/** @brief "compact", "medium" or "expanded": a layout file's word for a class. */
[[nodiscard]] std::string_view width_class_name( WidthClass width ) noexcept;

} // namespace sq::gui
