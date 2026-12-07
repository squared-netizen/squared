export module sq.gui:group;

export import :actor;
import std;

export namespace sq::gui
{

/** @brief Actor that owns children in deterministic insertion order. */
class Group : public Actor
{
    public:
        /** @brief Identifier published for actor_cast<Group>(). */
        static constexpr ActorInterfaceId actor_interface_id = 0x47'52'50'01U;

        Group() = default;
        ~Group() override;

        // Children point back at their parent, so a group is never copied or moved.
        Group( const Group & ) = delete;
        Group &operator=( const Group & ) = delete;
        Group( Group && ) = delete;
        Group &operator=( Group && ) = delete;

        /**
     * @brief Publish the Group interface to actor_cast().
     * @param id Identifier of the requested interface.
     * @return This group for the Group identifier, otherwise the base answer.
     */
        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Actor::actor_interface( id );
        }

        /**
     * @brief Publish the Group interface to actor_cast(), read-only.
     * @param id Identifier of the requested interface.
     * @return This group for the Group identifier, otherwise the base answer.
     */
        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Actor::actor_interface( id );
        }

        void act( double delta_seconds ) override;
        [[nodiscard]] Actor *hit( float local_x, float local_y,
                                  bool require_touchable = true ) noexcept override;

        /**
     * @brief Transfer ownership of one unparented actor into this group.
     * @param actor The actor to adopt; must not already have a parent.
     * @return Reference to the adopted actor.
     */
        Actor &add_actor( std::unique_ptr<Actor> actor );

        /**
     * @brief Remove an immediate child and return its ownership.
     * @param actor An immediate child actor to detach.
     * @return The detached actor, or null when it is not an immediate child.
     */
        [[nodiscard]] std::unique_ptr<Actor> remove_actor( Actor &actor ) noexcept;

        /** @brief Destroy all immediate children. */
        void clear() noexcept;

        /**
     * @brief Count immediate children.
     * @return Number of immediate children owned by this group.
     */
        [[nodiscard]] std::size_t child_count() const noexcept;

        /**
     * @brief Return the child at an insertion-order index.
     * @param index Zero-based child index.
     * @return The child, or null when the index is out of range.
     */
        [[nodiscard]] Actor *child_at( std::size_t index ) noexcept;

        /**
     * @brief Return the child at an insertion-order index, read-only.
     * @param index Zero-based child index.
     * @return The child, or null when the index is out of range.
     */
        [[nodiscard]] const Actor *child_at( std::size_t index ) const noexcept;

    protected:
        /**
         * @brief `subtree` is leaving the tree (removed, or cleared away):
         * told before it goes, from the group it leaves up to the root,
         * whose holder forgets what it points at in it (the Ui: the focus,
         * a finger's capture, a pinch). A group passes it on up.
         */
        virtual void subtree_leaving( const Actor &subtree ) noexcept;

    private:
        std::vector<std::unique_ptr<Actor>> children_;
};

} // namespace sq::gui
