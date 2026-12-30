export module sq.gui:swipe_key;

export import :src.size;
export import :widget;
import sq.graphics;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
struct PointerEvent;

/**
 * @brief A key that is nine keys: a tap is its centre's, a swipe one of
 * eight directions', 0 north and on clockwise. A game's action keys and a
 * phone keyboard's long-press letters work this way.
 *
 * It shows a label for the centre and one for each direction that has one,
 * laid out so they never meet: the centre's in the middle, cut with "…" to
 * the room the edge labels leave it, and each direction's at its edge or
 * corner, drawn smaller (`edge_scale`) and smaller still when it would not
 * fit its third of the key. A swipe is a drag of at least `swipe_share` of
 * the key's shorter side; while it is dragged, the direction it would choose
 * is drawn in the skin's text colour and the rest muted. Held still for
 * `hold` seconds, it shows its edge labels full size in place of the centre's
 * (what each swipe does), and a let-go then chooses nothing; a swipe from
 * there still chooses. A key with nothing in its corners has four ways, each a
 * quarter of the turn, so no swipe falls between two (1.79.0). It is told what was chosen (`set_on_chosen`): -1 for
 * the tap, or the direction.
 *
 * Its background is a button style's (`set_style`, "default" at first):
 * pressed while a finger is on it.
 */
class SwipeKey final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x53'57'4B'59U; // "SWKY"

        /// Told what was chosen: -1 the tap, else the direction (0 north, clockwise).
        using Chosen = void ( * )( void *context, int direction ) noexcept;

        /// Seconds held still that show every label full size.
        static constexpr double hold = 0.4;
        /// The drag that makes a swipe: this share of the shorter side.
        static constexpr float swipe_share = 0.25F;
        /// The edge labels' size beside the centre's.
        static constexpr float edge_scale = 0.6F;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }
        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        explicit SwipeKey( std::string centre = {} );

        /// A direction's label (0 north, clockwise, to 7), or the centre's (-1).
        void set_label( int direction, std::string text );
        [[nodiscard]] const std::string &label( int direction ) const noexcept;

        void set_on_chosen( Chosen chosen, void *context ) noexcept
        {
            chosen_ = chosen;
            chosen_context_ = context;
        }

        void set_style( std::string style );
        /// The edge labels' size beside the centre's, 0.3 to 1 (`edge_scale` at first).
        void set_edge_labels( float scale ) noexcept;

        /// Whether a finger is on it.
        [[nodiscard]] bool pressed() const noexcept { return pointer_.has_value(); }
        /// Whether it is held still: every label shown full size.
        [[nodiscard]] bool showing_all() const noexcept { return showing_all_; }
        /// The direction a let-go would choose now: -1 the tap, -2 nothing.
        [[nodiscard]] int pending() const noexcept;

        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;
        bool pointer_event( const PointerEvent &event ) override;
        /// A drag on it is its swipe: a scroll pane around it leaves it.
        [[nodiscard]] bool keeps_drag( float, float ) const noexcept override { return true; }
        /// A finger on it keeps a second from pinching: two thumbs, two controls held at once.
        [[nodiscard]] bool keeps_fingers( float, float ) const override { return true; }
        void act( double delta_seconds ) override;

    private:
        /// The direction of a drag from where the finger came down; -1 short of a swipe.
        [[nodiscard]] int swiped() const noexcept;

        std::array<std::string, 9> labels_; ///< the centre's, then each direction's
        std::string style_{ "default" };
        float edge_labels_ = edge_scale;
        Chosen chosen_ = nullptr;
        void *chosen_context_ = nullptr;
        std::optional<std::int64_t> pointer_;
        float down_x_ = 0.0F;
        float down_y_ = 0.0F;
        float at_x_ = 0.0F;
        float at_y_ = 0.0F;
        double held_for_ = 0.0;
        bool showing_all_ = false;
        mutable graphics::GlyphLayout glyphs_; ///< the scaled labels' layout, kept between frames
};

} // namespace sq::gui
