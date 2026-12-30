export module sq.gui:layout_view;

export import :instantiate;
export import :layout;
export import :layout_class;
export import :src.rectangle;
export import :src.size;
export import :widget;
import sq.function;
import sq.graphics;
import std;

export namespace sq::gui
{

namespace detail
{
class ClassScope;
}

class List;
class Painter;
class Skin;
class Table;
struct PinchEvent;
struct PointerEvent;

/**
 * @brief A layout shown as its widgets, for an editor: built as a screen
 * would build it, but nothing in it acts. It is laid out on a screen of its
 * own size (`set_design_size`), seen through a camera that pans and zooms,
 * and a node is selected by touching it or by a pointer steered from
 * elsewhere (a `TrackPad`); the selected node is outlined.
 *
 * Two kinds of units: the view's, as for any widget (what a touch and the
 * pointer are in), and the design's, the layout's own (what its widgets are
 * laid out in). The camera maps one to the other.
 *
 * Taps send nothing (no hook hears them), and the widgets never see a
 * pointer: the view takes every one. One finger dragged pans; one lifted
 * without moving selects what was under it; a second tap on it `opens` it; a
 * pinch zooms. With `set_hold_to_grab`, only a node held still first is
 * dragged, so a pan never moves one. A list shows `list_rows` rows. The
 * layout need only outlive `show`.
 */
class LayoutView final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x4C'56'45'57U;

        /// No node: nothing selected, or nothing there.
        static constexpr std::size_t none = std::numeric_limits<std::size_t>::max();

        /// Rows a list shows in the preview.
        static constexpr std::uint32_t list_rows = 3;
        /// What each `space` (an empty cell) asks for here, to be seen and
        /// dropped on; in the app it asks for nothing.
        static constexpr Size space_size{ 48.0F, 48.0F };

        /// How far the camera zooms, out and in.
        static constexpr float minimum_zoom = 0.1F;
        static constexpr float maximum_zoom = 16.0F;

        /// Further than this a finger moves, in view units, and it pans: no selecting.
        static constexpr float tap_slop = 10.0F;

        /// What the view shows: the design point at its top-left, and view units a design unit.
        struct Camera
        {
                float x = 0.0F;
                float y = 0.0F;
                float zoom = 1.0F;
        };

        struct Colors
        {
                /// Around the screen.
                graphics::Color backdrop = graphics::Color::from_rgba8( 0x3C, 0x3C, 0x3C );
                /// The screen the layout is on, behind its widgets.
                graphics::Color screen = graphics::Color::from_rgba8( 0x14, 0x10, 0x24 );
                /// Around the selected node.
                graphics::Color outline = graphics::Color::from_rgba8( 0xFF, 0x2E, 0x97 );
                /// Around each cell, in a blueprint.
                graphics::Color cell = graphics::Color::from_rgba8( 0x7A, 0x9C, 0xFF, 0xB0 );
                /// The pointer.
                graphics::Color pointer = graphics::Color::from_rgba8( 0xC8, 0xFF, 0x00 );
                /// Each empty cell (`space`): a checkerboard of these two, a
                /// place in the editor that is nothing in the app.
                graphics::Color space = graphics::Color::from_rgba8( 0x6E, 0x64, 0x96, 0x80 );
                graphics::Color space_alt = graphics::Color::from_rgba8( 0x3A, 0x32, 0x58, 0x80 );
                /// The screen in preview: what an app's Stage clears it to.
                graphics::Color preview_screen{
                    .red = 0.25F, .green = 0.25F, .blue = 0.28F, .alpha = 1.0F
                };
        };

        /// How long a finger is held still on a node before the hold counts (`set_hold_to_grab`).
        static constexpr double hold_seconds = 0.4;
        /// Two taps on a node within this are one double tap (`set_on_open`).
        static constexpr double double_tap_seconds = 0.35;

        /// What a grab is doing (`set_on_grab`).
        enum class GrabPhase : std::uint8_t { begin, move, drop, cancel };

        /**
         * @brief Told as the selected node is dragged (a finger down on it and
         * moved): `begin`, `move`s, then `drop` where it was let go, or
         * `cancel`; (`x`, `y`) where the finger is, in view units.
         */
        using Grabbed = void ( * )( void *context, GrabPhase phase, std::size_t node, float x,
                                    float y ) noexcept;

        /// Told when the selection changes by a touch or `select_at_pointer`: the node, or `none`.
        using Selected = void ( * )( void *context, std::size_t node ) noexcept;

        LayoutView();
        ~LayoutView() override;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /**
         * @brief Show `layout`, in place of what was shown; nothing selected,
         * and the camera fitting the screen into the view at the next layout.
         * Of `hooks`, `custom`, `icon` and `tree` are used; without `tree`, a
         * `tree` node shows a few rows of its own.
         * @return What `instantiate` says: a layout that fails `check` shows nothing.
         */
        LayoutCheck show( const Layout &layout, const Skin &skin, const LayoutHooks &hooks = {} );

        /**
         * @brief Draw and lay out the layout in `skin`, not the one the view
         * is itself drawn in: an editor in its own look shows an app in the
         * app's (`LookSkin`). Theirs, and outlives its use here; nullptr, the
         * default, is the view's own (1.79.0).
         */
        void set_skin( const Skin *skin ) noexcept;

        /// Show nothing; nothing selected.
        void clear_layout();

        /**
         * @brief Preview: the layout as the app shows it. Empty cells take
         * no room, the screen is the app's colour, and nothing is outlined,
         * selected or pointed at; a drag still pans and a pinch zooms. Taken
         * at the next `show` (empty cells' room is the build's).
         */
        void set_preview( bool preview ) noexcept { preview_ = preview; }
        [[nodiscard]] bool preview() const noexcept { return preview_; }

        /// Tell `grabbed` as the selected node is dragged (a drag that starts
        /// anywhere in it, over a node it holds too); null: a drag pans.
        void set_on_grab( Grabbed grabbed, void *context ) noexcept
        {
            on_grab_ = grabbed;
            on_grab_context_ = context;
        }

        /**
         * @brief A drag moves a node only when it was held still first
         * (`hold_seconds`), so a pan or a scroll that starts on the selected
         * node never moves it (1.75.0). The hold selects the node under the
         * finger; dragged from then on, it is grabbed (`begin` is told once the
         * finger moves past the slop); lifted with no drag, it is a press
         * (`set_on_press`). Off, a drag that starts on the selected node grabs
         * it at once.
         */
        void set_hold_to_grab( bool on ) noexcept { hold_to_grab_ = on; }
        [[nodiscard]] bool hold_to_grab() const noexcept { return hold_to_grab_; }
        /// Whether a node is held (its hold has counted) and not dragged yet.
        [[nodiscard]] bool holding() const noexcept { return held_; }

        /// Told a node, and where the finger is in view units.
        using Pressed = void ( * )( void *context, std::size_t node, float x, float y ) noexcept;
        /// Tell `press` when a node is held and let go where it was: where an
        /// editor opens its menu (what a right-click opens).
        void set_on_press( Pressed press, void *context ) noexcept
        {
            on_press_ = press;
            on_press_context_ = context;
        }
        /// Tell `open` when a node is tapped twice.
        void set_on_open( Pressed open, void *context ) noexcept
        {
            on_open_ = open;
            on_open_context_ = context;
        }

        /// Whether a node is being dragged.
        [[nodiscard]] bool grabbing() const noexcept { return grabbing_; }

        /// Nodes of the layout shown.
        [[nodiscard]] std::size_t node_count() const noexcept { return widgets_.size(); }

        /// The widget node `node` became, or nullptr (a list's row's nodes have none).
        [[nodiscard]] Widget *widget_of( std::size_t node ) const noexcept;

        // --- the screen and the camera ---------------------------------------

        /// The screen the layout is laid out on, in design units; zero: the view's size.
        void set_design_size( Size size ) noexcept;

        /// The size classes the layout is laid out for, its widgets' (`layout_class_of`,
        /// a layout's `"when"`): an editor's phone, small tablet and big one side by
        /// side. None: the window's (1.36.0).
        void set_layout_class( std::optional<LayoutClass> classes ) noexcept;
        /// How many units a dp is on the screen shown (`units_per_dp`); 0: as in this window.
        void set_units_per_dp( float units ) noexcept;
        [[nodiscard]] std::optional<LayoutClass> layout_class() const noexcept { return classes_; }

        /// The screen's size as laid out.
        [[nodiscard]] Size design_size() const noexcept;

        [[nodiscard]] const Camera &camera() const noexcept { return camera_; }

        /// Look through `camera`, its zoom kept between the bounds.
        void set_camera( Camera camera ) noexcept;

        /// Move what is shown by (`dx`, `dy`) view units, as a finger drags it.
        void pan( float dx, float dy ) noexcept;

        /// Zoom by `factor`, the view point (`x`, `y`) staying where it is.
        void zoom_by( float factor, float x, float y ) noexcept;

        /// The whole screen, as large as fits, centred.
        void fit() noexcept;

        /**
         * @brief The screen as wide as the view, its top at the view's: a
         * phone's upright screen in a view wider than tall, large enough to
         * read and touch (1.75.0). The whole of it when it is no taller than
         * the view then.
         */
        void fit_width() noexcept;

        /**
         * @brief Pan, and no more than it must, so node `node` is in the view
         * (its top left, when it is larger): for one selected elsewhere, in
         * an outline. The camera stays when it is in the view already.
         */
        void reveal( std::size_t node ) noexcept;

        // --- finding nodes ---------------------------------------------------

        /// The deepest node at (`x`, `y`), in view units, or `none`.
        [[nodiscard]] std::size_t node_at( float x, float y ) const noexcept;

        /// Where node `node`'s widget is on the screen, in design units; all zero when none.
        [[nodiscard]] Rectangle design_bounds_of( std::size_t node ) const noexcept;

        /// Where node `node`'s widget is seen, in view units; all zero when none.
        [[nodiscard]] Rectangle bounds_of( std::size_t node ) const noexcept;

        // --- cells -----------------------------------------------------------

        /// Told a node in a table's cell, and the cell's room in view units.
        using CellVisit = FunctionRef<void( std::size_t node, const Rectangle &cell )>;

        /**
         * @brief Every table cell's room, as laid out now: the columns and the
         * row the node sits in, wider than the node when it is smaller than
         * its cell. Measured again each time: for an editor that shows what is
         * selected, not for every frame of an app.
         */
        void each_cell( Painter &painter, const Skin &skin, CellVisit visit ) const;

        /**
         * @brief Blueprint: every table's cells outlined over the layout, in
         * `Colors::cell`, so its rows, columns and spans are seen (1.75.0).
         */
        void set_blueprint( bool on ) noexcept { blueprint_ = on; }
        [[nodiscard]] bool blueprint() const noexcept { return blueprint_; }

        // --- selecting -------------------------------------------------------

        [[nodiscard]] std::size_t selected() const noexcept { return selected_; }

        /// Select `node` (or `none`); the hook is not told.
        void select( std::size_t node ) noexcept;

        void set_on_select( Selected selected, void *context ) noexcept
        {
            on_select_ = selected;
            on_select_context_ = context;
        }

        // --- the pointer -----------------------------------------------------

        /// Show the pointer (at the view's centre the first time) or hide it.
        void set_pointer_shown( bool shown ) noexcept;

        [[nodiscard]] bool pointer_shown() const noexcept { return pointer_shown_; }

        /// Put the pointer at (`x`, `y`), view units, kept inside the view.
        void set_pointer( float x, float y ) noexcept;

        /// Move the pointer by (`dx`, `dy`) view units (a `TrackPad`'s movement).
        void move_pointer( float dx, float dy ) noexcept;

        [[nodiscard]] float pointer_x() const noexcept { return pointer_x_; }
        [[nodiscard]] float pointer_y() const noexcept { return pointer_y_; }

        /// Select the node under the pointer, telling the hook if it changed.
        std::size_t select_at_pointer() noexcept;

        // --- looks -----------------------------------------------------------

        void set_colors( const Colors &colors ) noexcept { colors_ = colors; }

        [[nodiscard]] const Colors &colors() const noexcept { return colors_; }

        // --- a widget --------------------------------------------------------

        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;

        void layout( Painter &painter, const Skin &skin ) override;

        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;

        void act( double delta_seconds ) override;

        /// Every pointer in the view is the view's: its widgets see none.
        [[nodiscard]] Actor *hit( float local_x, float local_y,
                                  bool require_touchable = true ) noexcept override;

        bool pointer_event( const PointerEvent &event ) override;
        /// A drag on it moves the view: a scroll pane around it leaves it.
        [[nodiscard]] bool keeps_drag( float, float ) const noexcept override { return true; }

        bool pinch( const PinchEvent &event ) override;

    private:
        mutable graphics::GlyphLayout
            glyphs_; ///< its text's layout through the camera, kept between frames
        static void made( void *context, const Layout &layout, std::size_t node,
                          Widget &widget ) noexcept;
        static std::unique_ptr<Widget> custom( void *context, std::string_view name );
        static DrawablePtr icon( void *context, std::string_view name );
        static void listed( void *context, const Layout &layout, const LayoutNode &node,
                            List &list ) noexcept;

        /// Select `node`, telling the hook if it changed.
        void choose( std::size_t node ) noexcept;
        /// `on_grab_` told `phase`, of the selected node.
        void tell_grab( GrabPhase phase, float x, float y ) noexcept;

        /// The root the layout's widgets hang from, outside the tree: their size
        /// classes (`layout_class_of`), the view's own or the window's.
        std::unique_ptr<detail::ClassScope> scope_;
        Table *content_ = nullptr;         ///< the layout's widgets, in scope_
        const Skin *skin_ = nullptr;       ///< the layout's own look; null: the view's
        float units_per_dp_ = 0.0F;        ///< the shown screen's; 0: the window's
        const Layout *building_ = nullptr; ///< the layout `show` builds, while it does
        LayoutHooks given_{};              ///< the caller's, for `custom`
        std::vector<Widget *> widgets_;    ///< by node
        std::vector<std::size_t> spaces_;  ///< the `space` nodes, outlined
        std::size_t selected_ = none;
        Selected on_select_ = nullptr;
        void *on_select_context_ = nullptr;
        Size design_size_{};
        std::optional<LayoutClass> classes_;
        Camera camera_{};
        bool fit_pending_ = true;
        bool pointer_shown_ = false;
        bool pointer_placed_ = false;
        float pointer_x_ = 0.0F;
        float pointer_y_ = 0.0F;
        std::optional<std::int64_t> finger_;
        float finger_down_x_ = 0.0F;
        float finger_down_y_ = 0.0F;
        float finger_x_ = 0.0F;
        float finger_y_ = 0.0F;
        bool panning_ = false;
        /// The finger went down on the selected node: a drag moves it.
        bool on_selected_ = false;
        bool grabbing_ = false;
        bool preview_ = false;
        bool blueprint_ = false;
        bool hold_to_grab_ = false;
        /// The finger has been still long enough: the node under it is held.
        bool held_ = false;
        double held_for_ = 0.0;                                 ///< since the finger went down
        double since_tap_ = std::numeric_limits<double>::max(); ///< since the last tap
        std::size_t last_tap_ = none;                           ///< the node it was on
        Pressed on_press_ = nullptr;
        void *on_press_context_ = nullptr;
        Pressed on_open_ = nullptr;
        void *on_open_context_ = nullptr;
        Grabbed on_grab_ = nullptr;
        void *on_grab_context_ = nullptr;
        float pinch_scale_ = 1.0F; ///< the pinch's scale so far
        Colors colors_{};
};

} // namespace sq::gui
