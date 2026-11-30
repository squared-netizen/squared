export module sq.term:terminal_modes;

import std;

export namespace sq::term
{

/**
 * @brief Which mouse events a program asked to be sent (xterm's mouse
 * tracking, one at a time: the last set wins).
 */
enum class MouseTracking : std::uint8_t {
    /** None: the terminal's owner keeps the mouse (selection, scrolling). */
    none,
    /** `CSI ? 9 h` (X10): a button's press, no modifiers. */
    press,
    /** `CSI ? 1000 h`: presses and releases (a wheel: presses only). */
    click,
    /** `CSI ? 1002 h`: those, and motion while a button is held. */
    drag,
    /** `CSI ? 1003 h`: those, and every motion. */
    motion,
};

/**
 * @brief The modes a program has set that change what the terminal's owner
 * does: how keys are sent, whether the cursor is drawn, how a paste is sent.
 *
 * ECMA-48 modes and the DEC and xterm ones sqterm takes (decided 2026-11-02:
 * the alternate screen, scroll regions, cursor keys and visibility,
 * bracketed paste; 2026-11-30: mouse tracking, its SGR encoding, and
 * alternate scroll, for a full-screen program's touch scrolling).
 */
struct TerminalModes
{
        /** DECCKM (`CSI ? 1 h`): cursor keys send `ESC O A`, not `CSI A`. */
        bool application_cursor_keys : 1 = false;
        /** DECTCEM (`CSI ? 25 l` hides it). */
        bool cursor_visible : 1 = true;
        /** `CSI ? 2004 h`: a paste is sent between `CSI 200 ~` and `CSI 201 ~`. */
        bool bracketed_paste : 1 = false;
        /** `CSI ? 1049 h` (or 47, 1047): the second screen, which has no scrollback. */
        bool alternate_screen : 1 = false;
        /** DECAWM (`CSI ? 7 l` turns it off): a character past the last column goes to the next line. */
        bool autowrap : 1 = true;
        /** IRM (`CSI 4 h`, ECMA-48): a character pushes the rest of the line right. */
        bool insert : 1 = false;
        /** `CSI ? 1006 h`: mouse events in SGR's form (`CSI < b ; x ; y M`), any size of screen. */
        bool mouse_sgr : 1 = false;
        /**
         * `CSI ? 1007 l` turns it off: on the alternate screen, with no mouse
         * tracking, a scroll is sent as cursor keys (a pager's or an
         * editor's lines move; the screen has no scrollback to show). On by
         * default, as in VTE, iTerm2 and Termux.
         */
        bool alternate_scroll : 1 = true;
        /** What mouse events are sent (`CSI ? 9 / 1000 / 1002 / 1003 h`). */
        MouseTracking mouse : 3 = MouseTracking::none;

        friend constexpr bool operator==( TerminalModes, TerminalModes ) noexcept = default;
};

} // namespace sq::term
