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
 * screen. It asks for one line of room; laid out narrower, it wraps, and
 * from then on it asks for the lines it made: its height (a row's), or its
 * width (a column's), is theirs, so a Table or ScrollPane gives it room for
 * all of them. Its width is known only once it is laid out, so a layout
 * that makes more lines (or fewer) has its parent lay it out again the next
 * frame (act).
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

        /** @brief Along: the widest (row) or tallest (column) widget, which
         *  must fit alone; across: as preferred_size. */
        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        /** @brief Along: every widget on one line. Across: one line until it
         *  is laid out, then the lines it makes in the room it has. */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        void layout( Painter &painter, const Skin &skin ) override;
        /** @brief Laid out again, when its last layout made more lines or fewer
         *  than it had asked its parent for. */
        void act( double delta_seconds ) override;

    private:
        struct Wrapped
        {
                float along = 0.0F;  ///< the longest line
                float across = 0.0F; ///< the lines, and the spacing between them
                std::size_t lines = 0;
        };
        struct Spot
        {
                std::size_t child = 0; ///< its index among the children
                float along = 0.0F;
                float line_at = 0.0F;
                Size size;
        };
        /** @brief Its widgets in lines `room` long; where each goes, into
         *  `spots` when given. */
        Wrapped wrap( Painter &painter, const Skin &skin, float room,
                      std::vector<Spot> *spots = nullptr ) const;
        /** @brief The room along a line, once laid out (0 until then). */
        [[nodiscard]] float room() const noexcept;

        Direction direction_;
        float spacing_ = 4.0F;
        std::size_t lines_ = 0;
        float across_ = 0.0F; ///< what its last layout made across
        bool laid_out_ = false;
        bool relayout_ = false;
};

} // namespace sq::gui
