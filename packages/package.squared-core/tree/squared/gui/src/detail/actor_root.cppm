export module sq.gui:src.detail.actor_root;

export import :actor;
export import :group;
export import :layout_class;
export import :popups;
export import :text_input_host;
import sq.app;
import std;

export namespace sq::gui
{

class InputEvent;

/**
 * @brief The group at a tree's root: a Group that knows the popups of the Ui
 * that holds it, which `popups_of` finds from any actor beneath it.
 */
class RootGroup final : public Group
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x52'4F'4F'54U;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Group::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Group::actor_interface( id );
        }

        /** @brief The Ui's popups, or null. */
        Popups *popups = nullptr;
        /** @brief The Ui's text input, or null. */
        TextInputHost *text_input = nullptr;
        /** @brief The platform's clipboard (`clipboard_of`), or null. */
        app::ClipboardService *clipboard = nullptr;
        /** @brief The window's size classes (`layout_class_of`). */
        LayoutClass layout_class{};
        /** @brief How many logical units a dp is (`units_per_dp`). */
        float units_per_dp = 1.0F;
        /** @brief Keys moved the focus last, not a touch (`focus_visible`). */
        bool focus_visible = false;

        /** @brief Told when a subtree leaves the tree, before it goes. */
        using Leaving = void ( * )( void *context, const Actor &subtree ) noexcept;
        Leaving leaving = nullptr;
        void *leaving_context = nullptr;

        /** @brief The clock a frame is asked for by (`Widget::request_frame_in`). */
        using FrameClock = std::chrono::steady_clock;
        /**
         * @brief The soonest a widget asked for a frame: `max()` when none
         * did. Kept until it comes: the Ui forgets it at the frame that is
         * due (`Ui::update`), and a widget that wants more asks again then.
         */
        FrameClock::time_point frame_due = FrameClock::time_point::max();

        /** @brief A frame `seconds` from now, or sooner if one is asked for already. */
        void ask_frame_in( double seconds ) noexcept
        {
            // Not a number, or less than nothing: now. An hour at most: a
            // frame asked for further off is asked for again before then.
            constexpr double longest = 3600.0;
            const double wait = seconds > 0.0 ? std::min( seconds, longest ) : 0.0;
            const FrameClock::time_point due =
                FrameClock::now() + std::chrono::duration_cast<FrameClock::duration>(
                                        std::chrono::duration<double>( wait ) );
            frame_due = std::min( frame_due, due );
        }

    protected:
        void subtree_leaving( const Actor &subtree ) noexcept override
        {
            if( leaving != nullptr ) {
                leaving( leaving_context, subtree );
            }
        }
};

/**
 * @brief The root of the widget tree the Ui holds: its group, hit testing,
 * and input's capture, target and bubble phases. Internal: an app reaches
 * widgets through `sq::Stage` (was `gui::Stage` until 7.7, renamed so the one
 * Stage is the app's).
 */
class ActorRoot
{
    public:
        /**
     * @brief Construct a root with a logical viewport.
     * @param width Initial logical width.
     * @param height Initial logical height.
     */
        ActorRoot( float width, float height ) noexcept;

        /**
     * @brief Update the logical viewport dimensions.
     * @param width New logical width.
     * @param height New logical height.
     */
        void resize( float width, float height ) noexcept;

        /**
     * @brief Advance the entire hierarchy by one frame.
     * @param delta_seconds Elapsed domain time in seconds.
     */
        void act( double delta_seconds );

        /**
     * @brief Adopt an actor into the root group.
     * @param actor The unparented actor to own.
     * @return Reference to the adopted actor.
     */
        [[nodiscard]] Actor &add_actor( std::unique_ptr<Actor> actor );

        /**
     * @brief Hit-test the hierarchy in root coordinates.
     * @param stage_x Horizontal position in stage logical units.
     * @param stage_y Vertical position in stage logical units.
     * @param require_touchable Ignore actors whose touchable flag is false.
     * @return The deepest qualifying actor, or null.
     */
        [[nodiscard]] Actor *hit( float stage_x, float stage_y,
                                  bool require_touchable = true ) noexcept;

        /**
     * @brief Route input through capture, target, and bubble phases.
     *
     * When target is null, pointer events use root hit testing. Other event
     * types require an explicit target.
     *
     * @param event The event to dispatch.
     * @param target Explicit dispatch target, or null for pointer hit testing.
     * @return `true` when the event was handled.
     */
        [[nodiscard]] bool dispatch_input( InputEvent &event, Actor *target = nullptr );

        /**
     * @brief Access the root group.
     * @return Reference to the root group owning every top-level actor.
     */
        [[nodiscard]] Group &root() noexcept { return root_; }

        /**
     * @brief Access the root group, read-only.
     * @return Reference to the root group owning every top-level actor.
     */
        [[nodiscard]] const Group &root() const noexcept { return root_; }

        /** @brief Let the tree's actors find `popups` (`popups_of`). */
        void set_popups( Popups *popups ) noexcept { root_.popups = popups; }

        /** @brief Keys moved the focus (true), or a touch (false): `focus_visible`. */
        void set_focus_visible( bool visible ) noexcept { root_.focus_visible = visible; }

        /** @brief Be told when a subtree leaves the tree (Group::remove_actor, clear). */
        void set_leaving( RootGroup::Leaving leaving, void *context ) noexcept
        {
            root_.leaving = leaving;
            root_.leaving_context = context;
        }

        /** @brief Let the tree's actors find `host` (`text_input_host_of`). */
        void set_text_input_host( TextInputHost *host ) noexcept { root_.text_input = host; }

        /** @brief Let the tree's actors find the clipboard (`clipboard_of`). */
        void set_clipboard( app::ClipboardService *clipboard ) noexcept
        {
            root_.clipboard = clipboard;
        }

        /** @brief The window's size classes, for the tree's actors (`layout_class_of`). */
        void set_layout_class( LayoutClass classes ) noexcept { root_.layout_class = classes; }
        [[nodiscard]] LayoutClass layout_class() const noexcept { return root_.layout_class; }
        void set_units_per_dp( float units ) noexcept { root_.units_per_dp = units; }
        [[nodiscard]] float units_per_dp() const noexcept { return root_.units_per_dp; }

        /** @brief A frame `seconds` from now (`Widget::request_frame_in`). */
        void ask_frame_in( double seconds ) noexcept { root_.ask_frame_in( seconds ); }

        /** @brief The soonest frame asked for; `max()` when none is. */
        [[nodiscard]] RootGroup::FrameClock::time_point frame_due() const noexcept
        {
            return root_.frame_due;
        }

        /** @brief Forget the frame asked for if it is due by `now`: this is it. */
        void frame_came( RootGroup::FrameClock::time_point now ) noexcept
        {
            if( root_.frame_due <= now ) {
                root_.frame_due = RootGroup::FrameClock::time_point::max();
            }
        }

    private:
        RootGroup root_;
};

namespace detail
{

/**
 * @brief The root of widgets kept outside the window's tree (a LayoutView's
 * layout): the size classes they are laid out for, which `layout_class_of`
 * reads at the top of their tree as it reads a RootGroup's (1.36.0).
 */
class ClassScope final : public Group
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x43'4C'53'53U;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Group::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Group::actor_interface( id );
        }

        LayoutClass layout_class{};
        /** @brief How many logical units a dp is (`units_per_dp`). */
        float units_per_dp = 1.0F;
};

} // namespace detail

} // namespace sq::gui
