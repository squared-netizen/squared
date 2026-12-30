export module sq.gui:drawer;

export import :layout_class;
export import :src.rectangle;
export import :src.size;
export import :widget;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
struct PointerEvent;

/**
 * @brief A panel that waits at an edge behind a small tag: quiet by default.
 *
 * Closed, the drawer shows only its tag (a small button with an arrow) and
 * every other touch passes through to what is beneath it. A tap on the tag,
 * or a pull on it, opens the panel; the tag is gone while it is open. A swipe
 * toward the edge on the panel's own background, or a tap beside the panel,
 * closes it, and the tag comes back. Nothing opens by an edge swipe, so the
 * system's back gesture never fights it. Pinned (a tablet has room), the panel
 * stays open beside what it would cover, with no shade and no tag.
 *
 * It fills its parent (a Stack over the content, say); its panel is as wide
 * as the content asks, at most `DrawerStyle::share` of it.
 */
class Drawer final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x44'52'57'52U; // "DRWR"

        enum class Edge : std::uint8_t { left, right };

        /// Opened (true) or closed (false), by a touch or by `open` / `close`.
        using Changed = void ( * )( void *context, Drawer &drawer, bool open ) noexcept;

        explicit Drawer( Edge edge = Edge::left );

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /** @brief What the panel holds; the previous one is given back. Null: nothing. */
        std::unique_ptr<Widget> set_content( std::unique_ptr<Widget> content );
        [[nodiscard]] Widget *content() const noexcept { return content_; }

        [[nodiscard]] Edge edge() const noexcept { return edge_; }

        /** @brief Open or close it, sliding (`act` moves it); told, if it changed. */
        void open() noexcept;
        void close() noexcept;
        /** @brief Open, or opening (the tag is gone). */
        [[nodiscard]] bool is_open() const noexcept { return open_; }
        /** @brief How far out the panel is: 0 closed, 1 open. */
        [[nodiscard]] float progress() const noexcept { return progress_; }

        /** @brief Pinned: always open, beside the content, no shade, no tag. */
        void set_pinned( bool pinned ) noexcept;
        [[nodiscard]] bool pinned() const noexcept { return pinned_; }

        /**
         * @brief Pinned whenever the window is at least this wide (its
         * `layout_class_of` width), and a drawer behind its tag below it:
         * `set_pin_from( WidthClass::expanded )` keeps it beside the work on
         * a tablet. Decided at each layout; nothing: never by itself.
         */
        void set_pin_from( std::optional<WidthClass> from ) noexcept;
        [[nodiscard]] std::optional<WidthClass> pin_from() const noexcept { return pin_from_; }

        /** @brief Where the tag sits along the edge: 0 at the top, 1 at the bottom (0.5). */
        void set_tag_position( float along ) noexcept;

        /**
         * @brief Whether it has a tag at all (true). Without one a button of
         * the screen's own opens it (`open`), and its edge is the screen's
         * (1.79.0).
         */
        void set_tag_shown( bool shown ) noexcept;
        [[nodiscard]] bool tag_shown() const noexcept { return tag_shown_; }

        void set_on_change( Changed changed, void *context ) noexcept
        {
            changed_ = changed;
            changed_context_ = context;
        }

        void set_style( std::string style );
        [[nodiscard]] const std::string &style() const noexcept { return style_; }

        /** @brief The tag as drawn, and as touched (at least the touch size); empty while open. */
        [[nodiscard]] Rectangle tag_bounds() const noexcept;
        [[nodiscard]] Rectangle tag_touch_bounds() const noexcept;
        /** @brief Where the tag is touched when it shows, open or not; empty when pinned. */
        [[nodiscard]] Rectangle tag_area() const noexcept;
        /** @brief The panel where it is now (after a layout). */
        [[nodiscard]] Rectangle panel_bounds() const noexcept;

        [[nodiscard]] Actor *hit( float local_x, float local_y,
                                  bool require_touchable = true ) noexcept override;
        void act( double delta_seconds ) override;
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        void layout( Painter &painter, const Skin &skin ) override;
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;
        bool pointer_event( const PointerEvent &event ) override;

    private:
        void set_open( bool open ) noexcept;
        void place_panel() noexcept;

        Widget *content_ = nullptr;
        std::string style_{ "default" };
        Changed changed_ = nullptr;
        void *changed_context_ = nullptr;
        Edge edge_;
        std::optional<WidthClass> pin_from_;
        bool open_ = false;
        bool pinned_ = false;
        bool tag_shown_ = true;
        float progress_ = 0.0F;
        float tag_along_ = 0.5F;
        /// From the last layout: the panel's width, the speed, the tag's drawn
        /// and touched sizes.
        float panel_width_ = 0.0F;
        float speed_ = 8.0F;
        Size tag_size_{ 14.0F, 40.0F };
        float touch_ = 48.0F;
        /// A finger on the tag (pulling it out), on the shade, or on the panel.
        enum class Held : std::uint8_t { none, tag, shade, panel };
        Held held_ = Held::none;
        std::int64_t finger_ = 0;
        float down_x_ = 0.0F;
        float down_y_ = 0.0F;
        bool moved_ = false;
};

} // namespace sq::gui
