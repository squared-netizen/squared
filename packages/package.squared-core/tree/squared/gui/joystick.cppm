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

        /// The dead zone's radius, a fraction of the knob's travel (0.1 at first).
        void set_dead_zone( float fraction ) noexcept;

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

        void act( double delta_seconds ) override;

    private:
        /// The knob's travel from the centre, in logical units.
        [[nodiscard]] float travel() const noexcept;
        [[nodiscard]] bool outside_dead_zone() const noexcept;
        void drag_to( float x, float y ) noexcept;

        std::string style_{ "default" };
        Held held_ = nullptr;
        void *held_context_ = nullptr;
        std::optional<std::int64_t> pointer_;
        float dead_zone_ = 0.1F;
        float knob_x_ = 0.0F; ///< inside the unit circle, dead zone or not
        float knob_y_ = 0.0F;
        double since_step_ = 0.0; ///< with motion reduced: since it was last told
        bool stepped_ = false;    ///< told once since the knob left the dead zone
        bool steps_ = false;      ///< motion reduced: told in steps
};

} // namespace sq::gui
