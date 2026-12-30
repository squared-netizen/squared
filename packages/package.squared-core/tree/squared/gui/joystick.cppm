export module sq.gui:joystick;

export import :src.size;
export import :widget;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
struct PointerEvent;

/**
 * @brief A knob dragged from the centre: a rate, for as long as it is held.
 * Pushed halfway right, whatever it moves goes right at half speed, every
 * frame, until it is let go and springs back.
 *
 * Where the knob is reads as two numbers, right and down positive, inside the
 * unit circle; within the dead zone of the centre both are zero.
 *
 * With motion reduced (the skin's `reduce_motion`), it is told in steps
 * instead of every frame: at once with a step's worth, then every
 * `reduced_step` seconds with the time since. What it moves jumps the same
 * distance it would have glided.
 *
 * **As a pad** (`set_directions`, 4 or 8): a button and a pad at once, as a
 * game's directional pad is. The knob points one of N directions, 0 north
 * and on clockwise; out of the dead zone it steps (`set_on_step`) at once,
 * again each time the finger slides into another direction, and, held in
 * one, after `repeat_delay` and then each `repeat_interval` seconds. A tap
 * in the dead zone is a tap (`set_on_tap`); held there a `long_press`, it is
 * told so once (`set_on_long_press`). Each direction and the centre may carry
 * a label, drawn around the knob.
 */
class Joystick final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x4A'4F'59'53U;

        /**
         * @brief Told each frame the knob is out of the dead zone: where it is
         * and the frame's length, so `x * speed * seconds` is how far to go.
         */
        using Held = void ( * )( void *context, float x, float y, double seconds ) noexcept;

        /// With motion reduced: seconds between the steps it is told in.
        static constexpr double reduced_step = 0.4;

        /// As a pad: told a step in `direction` (0 north, clockwise, of
        /// `directions()`), a repeat or not.
        using Step = void ( * )( void *context, int direction, bool repeat ) noexcept;
        /// Where it is held, each time that changes: (0, 0) in the dead zone,
        /// and as it is let go (1.79.0).
        using Changed = void ( * )( void *context, Joystick &stick, float x, float y ) noexcept;
        /// A tap in the dead zone; as a pad, a long press there.
        using Touched = void ( * )( void *context ) noexcept;

        /// As a pad: seconds held in a direction before the first repeat.
        static constexpr double default_repeat_delay = 0.3;
        /// As a pad: seconds between repeats after it.
        static constexpr double default_repeat_interval = 0.15;
        /// As a pad: seconds held in the dead zone that make a long press.
        static constexpr double long_press = 0.4;
        /// As a pad: how far past its edge, a share of a direction's
        /// slice, the knob may go before the pointed direction changes
        /// (a thumb on the line between two does not flip between them).
        static constexpr float direction_hold = 0.25F;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        void set_on_held( Held held, void *context ) noexcept
        {
            held_ = held;
            held_context_ = context;
        }

        void set_on_change( Changed changed, void *context ) noexcept
        {
            changed_ = changed;
            changed_context_ = context;
        }

        /// The dead zone's radius, a fraction of the knob's travel (0.1 at first).
        void set_dead_zone( float fraction ) noexcept;

        /// A pad of `count` directions (4 or 8); 0, the default: a rate only.
        void set_directions( int count ) noexcept;
        [[nodiscard]] int directions() const noexcept { return directions_; }
        void set_on_step( Step step, void *context ) noexcept
        {
            step_ = step;
            step_context_ = context;
        }
        void set_on_tap( Touched tap, void *context ) noexcept
        {
            tap_ = tap;
            tap_context_ = context;
        }
        void set_on_long_press( Touched press, void *context ) noexcept
        {
            long_press_ = press;
            long_press_context_ = context;
        }
        /// As a pad: when repeats start and how often they come (seconds).
        void set_repeat( double delay, double interval ) noexcept;
        /// As a pad: the direction pointed now, -1 in the dead zone or let go.
        [[nodiscard]] int direction() const noexcept { return direction_; }
        /// As a pad: a direction's label (`direction` of `directions()`), or
        /// the centre's (-1); empty: none.
        void set_label( int direction, std::string text );
        [[nodiscard]] const std::string &label( int direction ) const noexcept;

        [[nodiscard]] float dead_zone() const noexcept { return dead_zone_; }

        /// Right of the centre, -1 to 1; zero in the dead zone or when let go.
        [[nodiscard]] float knob_x() const noexcept;

        /// Below the centre, -1 to 1; zero in the dead zone or when let go.
        [[nodiscard]] float knob_y() const noexcept;

        /// Whether a finger holds the knob.
        [[nodiscard]] bool held() const noexcept { return pointer_.has_value(); }

        void set_style( std::string style ) { style_ = std::move( style ); }

        [[nodiscard]] Size minimum_size( Painter &, const Skin &skin ) const override;

        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;

        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;

        /// Takes the skin's `reduce_motion`: told in steps, or every frame.
        void layout( Painter &painter, const Skin &skin ) override;

        bool pointer_event( const PointerEvent &event ) override;
        /// A drag on it moves its stick: a scroll pane around it leaves it.
        [[nodiscard]] bool keeps_drag( float, float ) const noexcept override { return true; }
        /// A finger on it keeps a second from pinching: two thumbs, two controls held at once.
        [[nodiscard]] bool keeps_fingers( float, float ) const override { return true; }

        void act( double delta_seconds ) override;

    private:
        /// The knob's travel from the centre, in logical units.
        [[nodiscard]] float travel() const noexcept;
        [[nodiscard]] bool outside_dead_zone() const noexcept;
        /// As a pad: the knob still within the held direction's margin.
        [[nodiscard]] bool holds_direction() const noexcept;
        void drag_to( float x, float y ) noexcept;
        /// As a pad: the direction the knob points, -1 in the dead zone.
        [[nodiscard]] int pointed() const noexcept;
        /// As a pad: after the knob moved, a step if it points anew.
        void point() noexcept;
        /// Tell `changed_` where it is, if that is news.
        void tell() noexcept;

        std::string style_{ "default" };
        Held held_ = nullptr;
        void *held_context_ = nullptr;
        Changed changed_ = nullptr;
        void *changed_context_ = nullptr;
        float told_x_ = 0.0F; ///< what `changed_` was last told
        float told_y_ = 0.0F;
        std::optional<std::int64_t> pointer_;
        float dead_zone_ = 0.1F;
        float knob_x_ = 0.0F; ///< inside the unit circle, dead zone or not
        float knob_y_ = 0.0F;
        double since_step_ = 0.0;  ///< with motion reduced: since it was last told
        bool stepped_ = false;     ///< told once since the knob left the dead zone
        bool steps_ = false;       ///< motion reduced: told in steps
        int directions_ = 0;       ///< as a pad: how many; 0, a rate
        int direction_ = -1;       ///< as a pad: pointed now
        bool left_centre_ = false; ///< out of the dead zone since the finger came down
        bool long_pressed_ = false;
        double held_for_ = 0.0; ///< as a pad: since down, or since it pointed anew
        bool repeating_ = false;
        double repeat_delay_ = default_repeat_delay;
        double repeat_interval_ = default_repeat_interval;
        Step step_ = nullptr;
        void *step_context_ = nullptr;
        Touched tap_ = nullptr;
        void *tap_context_ = nullptr;
        Touched long_press_ = nullptr;
        void *long_press_context_ = nullptr;
        std::array<std::string, 9> labels_; ///< the centre's, then each direction's
};

} // namespace sq::gui
