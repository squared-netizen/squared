export module sq.gui:flow;

export import :src.size;
export import :widget;
import std;

export namespace sq::gui
{

class Painter;
class Skin;

/**
 * @brief Widgets in a row that wraps to the next (or a column that wraps to
 * the next): each at its preferred size, as many as fit, then a new line.
 * Tool buttons fit any width this way, with no code that measures the
 * screen. It asks for one line of room; laid out narrower, it wraps.
 */
class Flow final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x46'4C'4F'57U; // "FLOW"

        enum class Direction : std::uint8_t { row, column };

        explicit Flow( Direction direction = Direction::row ) noexcept
            : direction_( direction )
        {}

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /** @brief A widget after the others; null: nothing added. */
        Widget *add( std::unique_ptr<Widget> child );

        void set_direction( Direction direction ) noexcept;
        [[nodiscard]] Direction direction() const noexcept { return direction_; }

        /** @brief Between widgets, and between lines, in logical units (4). */
        void set_spacing( float spacing ) noexcept;
        [[nodiscard]] float spacing() const noexcept { return spacing_; }

        /** @brief How many lines the last layout made. */
        [[nodiscard]] std::size_t lines() const noexcept { return lines_; }

        /** @brief The widest (row) or tallest (column) widget: it must fit alone. */
        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        /** @brief Every widget on one line. */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        void layout( Painter &painter, const Skin &skin ) override;

    private:
        Direction direction_;
        float spacing_ = 4.0F;
        std::size_t lines_ = 0;
};

} // namespace sq::gui
