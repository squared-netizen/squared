export module sq.gui:src.detail.ui;

export import :skin;
export import :src.detail.actor_root;
export import :src.detail.pane_frame;
export import :popups;
export import :src.insets;
export import :src.pinch_event;
export import :src.pointer_action;
export import :src.rectangle;
export import :src.tooltip_config;
export import :widget;
import sq.app;
import std;

export namespace sq::gui
{
class Actor;
} // namespace sq::gui

export namespace sq::gui
{

class Painter;

/**
 * @brief Owns one widget tree and consumes the framework application event type.
 *
 * The Ui owns the actor root, one content widget, and the panes open over it.
 * All input enters through event(), pointer(), and the key/text entry points.
 * Not thread-safe; one thread must drive it.
 *
 * Internal (7.7): the Stage holds one per window; an app reaches widgets
 * through `sq::Stage`.
 */
class Ui final : public Popups, public TextInputHost
{
    public:
        /**
     * @brief Construct a user interface.
     * @param width Initial virtual width in logical pixels.
     * @param height Initial virtual height in logical pixels.
     * @param skin Skin styling every widget; copied into the Ui.
     */
        Ui( float width, float height, Skin skin = {} );

        /**
     * @brief Replace the full-screen content widget.
     * @param content Widget to adopt; ownership transfers to the Ui.
     * @return Reference to the adopted content widget.
     */
        Widget &set_content( std::unique_ptr<Widget> content );

        /**
     * @brief Show a pane over the content, above the panes already shown.
     * Its owner places it (`set_bounds`); one with no size takes its
     * preferred size at the next layout. A modal one takes the focus.
     * @param pane Pane to adopt; ownership transfers to the Ui.
     * @return Reference to the shown pane.
     */
        PaneFrame &show_pane( std::unique_ptr<PaneFrame> pane );

        /** @brief Its popups closed first: each one's `closed` is told. */
        ~Ui();

        // Popups: what a widget opens over everything (popups_of).
        Widget *open( Widget &owner, std::unique_ptr<Widget> popup, Rectangle anchor,
                      PopupPlace place = PopupPlace::below, Closed closed = nullptr,
                      void *context = nullptr ) override;
        void close( Widget &popup ) override;
        [[nodiscard]] bool is_open( const Widget &popup ) const noexcept override;
        [[nodiscard]] std::size_t count() const noexcept override { return popups_.size(); }
        // TextInputHost: a focused widget's wish for text, changed.
        void text_input_changed( Widget &widget ) override;

        [[nodiscard]] Widget *top() noexcept override
        {
            return popups_.empty() ? nullptr : popups_.back().widget;
        }

        /**
     * @brief Close a pane now, freeing it and its widgets; the focus goes
     * back to where it was before the pane took it.
     * @param pane Pane currently shown by this Ui.
     */
        void close_pane( PaneFrame &pane );

        /**
     * @brief Count the panes shown.
     * @return Number of open panes.
     */
        [[nodiscard]] std::size_t pane_count() const noexcept { return overlays_.size(); }

        /**
     * @brief Access the content widget.
     * @return Pointer to the content widget, or null when unset.
     */
        [[nodiscard]] Widget *content() noexcept { return content_; }

        /**
     * @brief Access the content widget, read-only.
     * @return Pointer to the content widget, or null when unset.
     */
        [[nodiscard]] const Widget *content() const noexcept { return content_; }

        /**
     * @brief Keep the content inside the part of the screen the user can see.
     *
     * A phone draws the interface edge to edge, so the status bar, the
     * navigation bar and a camera cut-out sit on top of it. Insets move the
     * content's rectangle in from each edge; panes are placed by their
     * owner, who reads the insets too.
     *
     * @param insets Distance to keep clear on each side, in logical units.
     * Negative or non-finite values count as zero, and insets larger than the
     * viewport leave the content empty rather than inverted.
     * @note Survives resize() and set_content(); call it again only when the
     * bars change.
     */
        void set_safe_area( Insets insets ) noexcept;

        /**
     * @brief Report the insets last given to set_safe_area().
     * @return The sanitized insets; all zero until one is set.
     */
        [[nodiscard]] Insets safe_area() const noexcept { return safe_area_; }

        /**
     * @brief The window's size classes (dp, from the screen's density: the
     * Stage's), which every widget in the tree reads with `layout_class_of`.
     * A change lays the content out again; the widgets and their state stay.
     */
        void set_layout_class( LayoutClass classes );
        /** @brief How many logical units a dp is (`units_per_dp`), as the window is zoomed. */
        void set_units_per_dp( float units );
        [[nodiscard]] LayoutClass layout_class() const noexcept { return root_.layout_class(); }

        /**
     * @brief Resize the virtual viewport.
     * @param width New width in logical pixels.
     * @param height New height in logical pixels.
     */
        void resize( float width, float height );

        /**
     * @brief Advance time-based state: actors' `act`, tooltips.
     * @param delta_seconds Elapsed time in seconds; non-negative.
     * @throws Any exception raised by a tooltip factory, or
     * std::invalid_argument when a factory returns a parented widget.
     */
        void update( double delta_seconds );

        /**
     * @brief Validate layout of every visible widget.
     * @param painter Painter used for measurement.
     */
        void layout( Painter &painter );

        /**
     * @brief Paint the content and every open overlay.
     * @param painter Painter receiving all drawing.
     */
        void paint( Painter &painter ) const;

        /**
     * @brief What changed on the screen since the last call: each widget on
     * the screen is painted into a hash of what it draws, and one that draws
     * differently, or came, went, moved or asked to (`Widget::repaint`), is
     * part of the answer. Call after layout(), once a frame. Allocates
     * nothing; draws nothing.
     * @param measure Painter that measures text, as layout()'s.
     * @return The area to draw again, in logical units; empty (no width)
     * when nothing changed, the whole window at the first call, after
     * repaint_all(), a resize or a modal pane shown or closed.
     */
        [[nodiscard]] Rectangle sign( Painter &measure );

        /**
     * @brief Paint only what is in `area`, clipped to it: the widgets on the
     * screen at the last sign() that meet it. The rest of the picture is
     * the last frame's.
     * @param painter Painter receiving the drawing.
     * @param area What sign() said changed (or more), in logical units.
     */
        void paint( Painter &painter, const Rectangle &area ) const;

        /** @brief The next sign() answers the whole window. */
        void repaint_all() noexcept { repaint_all_ = true; }

        /**
     * @brief When a frame is wanted next (`Widget::request_frame_in`, a
     * tooltip's delay): `time_point::max()` when nothing waits on time.
     */
        [[nodiscard]] std::chrono::steady_clock::time_point frame_due() const noexcept
        {
            return root_.frame_due();
        }

        /**
     * @brief Consume one framework application event.
     * @param event Event to translate and dispatch.
     * @return true when the Ui handled the event.
     */
        bool event( const app::Event &event );

        /**
     * @brief Inject a pointer input.
     * @param action Pointer action being reported.
     * @param x Horizontal position in logical pixels.
     * @param y Vertical position in logical pixels.
     * @param button Button index; zero for the primary button.
     * @param pointer_id Stable identifier for the pointer contact.
     * @return true when some widget handled the event.
     */
        bool pointer( PointerAction action, float x, float y, int button = 0,
                      std::int64_t pointer_id = 0 );

        /**
     * @brief Offer a two-finger pinch to the widgets (the Stage recognises
     * it). At `begin`, to the enabled widget under the middle, then to its
     * parents, until one's `Widget::pinch` takes it; the rest of the pinch
     * goes to that one, its middle made local to it.
     * @param event The pinch, its middle in logical units from the top left.
     * @return true when a widget has the pinch (at `end`: had it).
     */
        bool pinch( const PinchEvent &event );

        /**
     * @brief Whether the widget under (`x`, `y`), or one of its parents,
     * keeps a second finger from pinching (`Widget::keeps_fingers`): the
     * Stage asks before it makes two fingers a pinch.
     */
        [[nodiscard]] bool keeps_fingers( float x, float y ) noexcept;

        /**
     * @brief Whether a pointer is held on a widget that took it (a slider
     * dragged, a list scrolled): its press is not over. The Stage leaves
     * work that would stall the drag (baking the font again) until it is.
     */
        [[nodiscard]] bool held() const noexcept { return !captures_.empty(); }

        /**
     * @brief Dispatch a key-down event.
     * @param key Portable key name.
     * @param modifiers Modifier state at the time of the event.
     * @return true when the focused widget handled the key.
     */
        bool key_down( app::Key key, app::KeyModifiers modifiers = {} );

        /**
     * @brief Dispatch a key-up event.
     * @param key Portable key name.
     * @param modifiers Modifier state at the time of the event.
     * @return true when the focused widget handled the key.
     */
        bool key_up( app::Key key, app::KeyModifiers modifiers = {} );

        /**
     * @brief Dispatch a navigation action, including focus moves.
     * @param navigation Semantic navigation action.
     * @param input_device_id Source device identifier.
     * @return true when the navigation was handled.
     */
        bool navigation( app::Navigation navigation, std::int32_t input_device_id = 0 );

        /**
     * @brief Forward committed text to the focused widget: as
     * `Widget::text_input`, or with Ctrl, Alt or Meta held as `Widget::key_text`.
     * @param text Committed UTF-8 text.
     * @param modifiers The modifiers held when a key typed it.
     * @return true when the focused widget handled the text.
     */
        bool text_input( std::string_view text, app::KeyModifiers modifiers = {} );

        /**
     * @brief Forward composition updates to the focused widget.
     * @param text Current composition text.
     * @param start Start offset of the composition span.
     * @param length Length of the composition span.
     * @return true when the focused widget handled the composition.
     */
        bool text_editing( std::string_view text, int start, int length );

        /**
     * @brief Install the platform text-input boundary.
     * @param service Non-owning service; may be null to disable. Must outlive
     * the Ui while set.
     */
        void set_text_input_service( app::TextInputService *service ) noexcept;

        /**
     * @brief Install the platform clipboard, for the tree's text fields
     * (`clipboard_of`). Non-owning; may be null. Must outlive the Ui while set.
     */
        void set_clipboard_service( app::ClipboardService *service ) noexcept
        {
            root_.set_clipboard( service );
        }

        /**
     * @brief Clear keyboard focus to no widget.
     */
        void clear_focus();

        /**
         * @brief Give `widget` the focus, as a tap or Tab would (the keyboard
         * comes with it when it takes text and keyboard_on_focus()): a form
         * moving on to its next field.
         * @return false, and the focus left where it is, when `widget` is not
         * one Tab could reach: not shown here, not focusable, or outside the
         * modal pane that is up.
         */
        bool focus( Widget &widget ) override;

        // Popups: closes held, as during a tap.
        void hold_closes() noexcept override;
        void release_closes() override;

        /**
     * @brief Read the focused widget.
     * @return Focused widget, or null when none is focused.
     */
        [[nodiscard]] Widget *focused() noexcept { return focused_; }

        /**
         * @brief The soft keyboard up or away, for the focused widget that
         * takes text; text input stays on either way. For a widget whose
         * keyboard_on_focus() is false.
         */
        void show_keyboard( bool shown ) override;
        /** @brief Up if it is away, away if it is up. */
        void toggle_keyboard();
        /** @brief Whether the soft keyboard is up, as the platform knows it. */
        [[nodiscard]] bool keyboard_shown() const noexcept;

        /**
     * @brief Replace tooltip timing and placement policy.
     * @param config Finite, non-negative delays and distances.
     * @throws std::invalid_argument when any value is negative or non-finite.
     */
        void set_tooltip_config( TooltipConfig config );

        /** @brief Return the active tooltip policy.
     * @return Reference valid for the lifetime of this Ui.
     */
        [[nodiscard]] const TooltipConfig &tooltip_config() const noexcept
        {
            return tooltip_config_;
        }

        /** @brief Return true while a tooltip subtree is attached to the root.
     * @return true between materialization and dismissal.
     */
        [[nodiscard]] bool tooltip_visible() const noexcept { return tooltip_widget_ != nullptr; }

        /** @brief Return the widget whose tooltip is visible, or null.
     * @return Non-owning pointer invalidated when its owning tree is removed.
     */
        [[nodiscard]] const Widget *tooltip_owner() const noexcept { return tooltip_owner_; }

        /**
     * @brief Return the visible tooltip rectangle in root coordinates.
     * @return Bounds after layout, or no value when no tooltip is attached.
     */
        [[nodiscard]] std::optional<Rectangle> tooltip_bounds() const noexcept
        {
            if( !tooltip_widget_ ) {
                return std::nullopt;
            }
            return Rectangle{ tooltip_widget_->x(), tooltip_widget_->y(), tooltip_widget_->width(),
                              tooltip_widget_->height() };
        }

        /**
     * @brief Access the skin, read-only.
     * @return Reference to the Ui's skin.
     */
        [[nodiscard]] const Skin &skin() const noexcept { return skin_; }

        /**
     * @brief Access the skin for mutation.
     * @return Reference to the Ui's skin.
     */
        [[nodiscard]] Skin &skin() noexcept { return skin_; }

    private:
        /// What sign() paints into: a hash of the calls (defined in ui.cpp).
        class Signer;
        [[nodiscard]] Widget *widget_at( float x, float y ) noexcept;
        static void paint_tree( const Actor &, Painter &, const Skin &, float, float );
        /// sign()'s walk: each visible widget inside `clip` hashed, what
        /// changed added to `changed`.
        static void sign_tree( Actor &actor, Signer &signer, const Skin &skin, float parent_x,
                               float parent_y, const Rectangle &clip, Rectangle &changed );
        /// The widgets in `actor` drawn at the last sign(), gone from the
        /// screen: their areas added to `changed`.
        static void unpaint( Actor &actor, Rectangle &changed ) noexcept;
        /// paint( painter, area )'s walk.
        static void paint_within( const Actor &actor, Painter &painter, const Skin &skin,
                                  float parent_x, float parent_y, const Rectangle &area );
        void update_tooltips( double elapsed );
        /// A frame when the tooltip waited for is due.
        void ask_tooltip_frame() noexcept;
        void set_focus( Widget *widget );
        bool focus_next( bool reverse );
        bool focus_direction( app::Key direction );
        [[nodiscard]] std::vector<Widget *> focusable_widgets();
        static void collect_focusable( Actor &actor, std::vector<Widget *> &result );
        static void stage_position( const Actor &actor, float &x, float &y ) noexcept;
        [[nodiscard]] Widget *tooltip_owner_for( Widget *target ) const noexcept;
        [[nodiscard]] bool tooltip_owner_allowed( const Widget *owner ) const noexcept;
        void arm_focus_tooltip( Widget *owner ) noexcept;
        void show_tooltip( Widget &owner, bool pointer_anchor );
        void hide_tooltip() noexcept;
        void reset_tooltip_candidates() noexcept;
        void layout_tooltip( Painter &painter );
        static void make_subtree_untouchable( Actor &actor ) noexcept;
        [[nodiscard]] PaneFrame *top_modal() noexcept;
        [[nodiscard]] const PaneFrame *top_modal() const noexcept;
        [[nodiscard]] static bool is_descendant_of( const Actor *actor,
                                                    const Actor *ancestor ) noexcept;

        ActorRoot root_;
        Skin skin_;
        void place_content() noexcept;

        Widget *content_{ nullptr };
        Insets safe_area_{};
        Widget *focused_{ nullptr };
        /// A pointer's widget, from its down to its up, and where it went down.
        struct Capture
        {
                Widget *widget;
                float down_x;
                float down_y;
        };
        std::unordered_map<std::int64_t, Capture> captures_;
        /// The widget a pinch goes to, from its begin to its end.
        Widget *pinch_owner_{ nullptr };
        app::TextInputService *text_input_service_{ nullptr };
        struct Overlay
        {
                PaneFrame *pane;
                Widget *previous_focus;
        };
        std::vector<Overlay> overlays_;
        struct Popup
        {
                Widget *widget;
                Widget *owner;
                Closed closed;
                void *context;
                Rectangle anchor;
                PopupPlace place;
                /// Asked to close while input was delivered: closed after it.
                bool closing;
        };
        /// Open popups, the last on top; above every pane.
        std::vector<Popup> popups_;
        /// Forget what in `subtree` the Ui points at: focus, captures,
        /// tooltips, a pinch. Before it is freed.
        void forget( const Actor &subtree ) noexcept;
        /// Close the popups from `first` up, the top one first.
        void close_popups_from( std::size_t first );
        /// Close popup `index` alone (those above it stay), freeing it.
        void remove_popup( std::size_t index );
        /// Close the popups whose owner is in `subtree`.
        void close_popups_of( const Actor &subtree );
        /// The popup `actor` is in, by index, or none.
        [[nodiscard]] std::optional<std::size_t> popup_holding( const Actor *actor ) const noexcept;
        void place_popup( Popup &popup, Painter &painter );
        /// The popup on top when it takes keys itself (focusable: a context
        /// menu), or null: while it is open the keys are its, whatever has
        /// the focus, which keeps it (and the soft keyboard stays as it was).
        [[nodiscard]] Widget *key_popup() noexcept;
        /// While input is dispatched a popup is not freed (its widgets may be
        /// the ones handling it): a close asked for then waits for the end
        /// (`Popup::closing`). A popup the handler opened after asking stays
        /// (a choice opening the next step), unless its owner is in one that
        /// goes.
        int dispatching_ = 0;
        /// Dispatch `event` to `target`; the closes asked for meanwhile after.
        bool dispatch( InputEvent &event, Actor *target );
        /// The closes asked for while input was delivered, now it has been.
        void close_waiting();
        TooltipConfig tooltip_config_;
        Widget *hover_tooltip_owner_{ nullptr };
        double hover_tooltip_elapsed_{ 0.0 };
        Widget *press_tooltip_owner_{ nullptr };
        double press_tooltip_elapsed_{ 0.0 };
        std::int64_t press_tooltip_pointer_id_{ 0 };
        float press_start_x_{ 0.0F };
        float press_start_y_{ 0.0F };
        bool press_tooltip_active_{ false };
        Widget *focus_tooltip_owner_{ nullptr };
        double focus_tooltip_elapsed_{ 0.0 };
        float tooltip_anchor_x_{ 0.0F };
        float tooltip_anchor_y_{ 0.0F };
        bool tooltip_pointer_anchor_{ false };
        /// The next sign() answers the whole window (in the padding above).
        bool repaint_all_{ true };
        Widget *tooltip_owner_{ nullptr };
        Widget *tooltip_widget_{ nullptr };
        /// What the Ui draws itself (its size, a modal pane's dimming), hashed.
        std::uint64_t signature_{ 0 };
        /// Where widgets taken out of the tree were drawn: changed at the next sign().
        Rectangle pending_{};
};

} // namespace sq::gui
