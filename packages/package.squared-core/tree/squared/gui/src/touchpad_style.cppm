export module sq.gui:src.touchpad_style;

export import :src.drawable_ptr;

export namespace sq::gui
{

/**
 * @brief How a `Joystick` and a `TrackPad` look: libGDX's
 * `Touchpad$TouchpadStyle`, so a skin written for it styles both.
 */
struct TouchpadStyle
{
        /// Behind the whole pad.
        DrawablePtr background;
        /// The joystick's knob; on a track pad, where the finger is. None: not drawn.
        DrawablePtr knob;
        /// The smallest side a pad is given, in logical units.
        float minimum_size{ 120.0F };
};

} // namespace sq::gui
