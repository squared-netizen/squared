export module sq.gui:space;

export import :src.size;
export import :widget;

export namespace sq::gui
{

class Painter;
class Skin;

/**
 * @brief An empty cell: it shows nothing and takes no touch, and keeps its
 * place in a table (libGDX's `table.add()`). A layout file's `"type":
 * "space"`; `pad`, `grow`, `span` and the other cell keys say how big its
 * cell is. An editor gives it a size of its own (`LayoutHooks::space`) so it
 * can be seen and a widget dropped on it.
 */
class Space final : public Widget
{
    public:
        /** @brief Its interface id, for actor_cast. */
        static constexpr ActorInterfaceId actor_interface_id = 0x53'50'41'43U;

        /**
     * @brief Construct a space.
     * @param size What it asks for; none in an app.
     */
        explicit Space( Size size = {} ) noexcept;

        /** @brief Its size: the one it was made with. */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;

        /** @brief Nothing. */
        void paint( Painter &, const Skin &, float, float ) const override;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

    private:
        Size size_;
};

} // namespace sq::gui
