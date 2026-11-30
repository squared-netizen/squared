export module sq.term:mouse_bytes;

import sq.keys;
import std;
import :terminal_modes;

export namespace sq::term
{

/** @brief A mouse button, or a wheel's step (a wheel is a button that is only pressed). */
enum class MouseButton : std::uint8_t {
    left,
    middle,
    right,
    wheel_up,
    wheel_down,
    wheel_left,
    wheel_right,
    /** No button: motion with none held (`MouseTracking::motion` only). */
    none,
};

/** @brief What happened to it. */
enum class MouseChange : std::uint8_t {
    press,
    release,
    motion,
};

/** @brief The bytes one mouse event sends; empty when the program did not ask for it. */
struct MouseBytes
{
        std::array<char, 31> bytes{};
        std::uint8_t size = 0;

        [[nodiscard]] std::string_view view() const noexcept { return { bytes.data(), size }; }
        [[nodiscard]] bool empty() const noexcept { return size == 0; }
};

/**
 * @brief The bytes a mouse event sends, as xterm sends them, at a cell
 * (`column`, `row` from 0): nothing when the program's mouse tracking does
 * not take it (`TerminalModes::mouse`: X10 takes presses alone and no
 * modifiers; 1000 presses and releases; 1002 motion with a button held;
 * 1003 any motion). A wheel's step is a press with no release. In SGR's
 * form (`CSI ? 1006 h`) `CSI < b ; x ; y M` (`m` on a release), otherwise
 * `CSI M` and three bytes, each 32 more than its number, which cannot say a
 * cell past column or row 223: such an event sends nothing.
 *
 * The button's number is xterm's: left 0, middle 1, right 2, the release of
 * any 3 (outside SGR), wheel up and down 64 and 65, left and right 66 and
 * 67; motion adds 32; Shift 4, Alt (Meta) 8, Ctrl 16.
 */
[[nodiscard]] MouseBytes mouse_bytes( MouseChange change, MouseButton button, std::uint16_t column,
                                      std::uint16_t row, app::KeyModifiers modifiers,
                                      TerminalModes modes ) noexcept;

} // namespace sq::term
