export module sq.gui:track_pad;

export import :src.size;
export import :widget;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
struct PointerEvent;

/**
 * @brief A laptop's track pad: what a finger moves on it moves something
 * else as far (times `speed`), wherever the finger started, and a tap on it
 * is a click. For a pointer steered from below what it points at.
 */
class TrackPad final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x54'50'41'44U;

        /// Further than this from where it went down, a finger moves: no tap.
        static constexpr float tap_slop = 10.0F;

        /// Taps closer together than this count as one double (or triple) tap.
        static constexpr double multi_tap_seconds = 0.3;

        /// The finger moved: by how much, times `speed`, right and down positive.
        using Moved = void ( * )( void *context, float dx, float dy ) noexcept;

        /// It moved: where it is now (`moved_x`, `moved_y`) (1.79.0).
        using Changed = void ( * )( void *context, TrackPad &pad ) noexcept;

        /// A tap, as it ends: 1, or 2 for the second of a double tap, and so on.
        using Tapped = void ( * )( void *context, int taps ) noexcept;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        void set_on_move( Moved moved, void *context ) noexcept
        {
            moved_ = moved;
            moved_context_ = context;
        }

        void set_on_change( Changed changed, void *context ) noexcept
        {
            changed_ = changed;
            changed_context_ = context;
        }

        /// How far fingers have moved it in all, times `speed`: a value it
        /// edits, as a slider's is.
        [[nodiscard]] float moved_x() const noexcept { return moved_x_; }
        [[nodiscard]] float moved_y() const noexcept { return moved_y_; }
        /// Go on from there; nothing is told.
        void set_moved( float x, float y ) noexcept
        {
            moved_x_ = x;
            moved_y_ = y;
        }

        void set_on_tap( Tapped tapped, void *context ) noexcept
        {
            tapped_ = tapped;
            tapped_context_ = context;
        }

        /// What a finger's movement is multiplied by (1.5 at first).
        void set_speed( float speed ) noexcept { speed_ = speed; }

        [[nodiscard]] float speed() const noexcept { return speed_; }

        /// Whether a finger is on it.
        [[nodiscard]] bool touched() const noexcept { return pointer_.has_value(); }

        void set_style( std::string style ) { style_ = std::move( style ); }

        [[nodiscard]] Size minimum_size( Painter &, const Skin &skin ) const override;

        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;

        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;

        bool pointer_event( const PointerEvent &event ) override;
        /// A drag on it moves the pad: a scroll pane around it leaves it.
        [[nodiscard]] bool keeps_drag( float, float ) const noexcept override { return true; }

        void act( double delta_seconds ) override;

    private:
        std::string style_{ "default" };
        Moved moved_ = nullptr;
        void *moved_context_ = nullptr;
        Changed changed_ = nullptr;
        void *changed_context_ = nullptr;
        float moved_x_ = 0.0F; ///< in all
        float moved_y_ = 0.0F;
        Tapped tapped_ = nullptr;
        void *tapped_context_ = nullptr;
        float speed_ = 1.5F;
        std::optional<std::int64_t> pointer_;
        float down_x_ = 0.0F; ///< where the finger went down
        float down_y_ = 0.0F;
        float last_x_ = 0.0F; ///< where it was last
        float last_y_ = 0.0F;
        bool moved_far_ = false; ///< past tap_slop: no tap
        double clock_ = 0.0;     ///< seconds, from act
        double last_tap_ = -1.0; ///< when the last tap ended
        int taps_ = 0;           ///< taps in a row so far
};

} // namespace sq::gui
